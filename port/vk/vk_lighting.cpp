#include "vk/vk_renderer.h"

#include "include/pc_vk_render.h"
#include "ps2/ps2_log.h"
#include "ps2/zip.h"
#include "render/color.h"
#include "render/geometry.h"
#include "render/visibility.h"
#include "vk/shaders/lighting_constants.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace vk {

using render::Luminance;
using render::Peak;

namespace {

static_assert(kOctCols * kOctRows == kProbeCount);
static_assert(kProbeCount <= UINT16_MAX);
constexpr uint32_t kOctAtlasW = kOctCols * kOctTile;
constexpr uint32_t kOctAtlasH = kOctRows * kOctTile;
constexpr uint32_t kSurfelsPerLevel = 2048;
constexpr uint32_t kMaxSurfelsCap = kSurfelsPerLevel * static_cast<uint32_t>(host::LightingQuality::Ultra);
constexpr VkPipelineStageFlags kGraphicsReaders = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
constexpr VkPipelineStageFlags kLightingReaders = kGraphicsReaders | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
constexpr uint32_t kCacheMagic = 0x49474D49u; // "IMGI"
constexpr uint32_t kCacheVersion = 5u;
constexpr size_t kBakeLruSlots = 8u;
constexpr float kRecoveryTicks = 21.0f;
constexpr uint32_t kGrassArenaInitRoots = 131072u;
constexpr uint32_t kGrassVisibleInit = 32768u;
constexpr uint32_t kGrassVisibleMax = 524288u;
static_assert(kGrassContacts == 32); // One bit per contact.

struct VisibleGroupGpu {
    float TintFade[4];
    uint32_t RootOffset;
    uint32_t CountFlags;
    uint32_t ContactsMask;
    uint32_t OffsetMeters;
};
static_assert(sizeof(VisibleGroupGpu) == 32);

struct GrassCullParams {
    render::Mat4 ViewProj;
    float Player[4];
    float Wind[4];
    float Flow[4];
    float Misc[4];
    float FrustumMargin[4];
    float DofProj[4];
    uint32_t BucketCap[kGrassBuckets];
    uint32_t Padding;
    uint32_t HasClouds;
    float FogLimit;
    std::array<render::SpringLeaf, kSpringLeaves> Leaves;
};
static_assert(sizeof(GrassCullParams) == 192 + kSpringLeaves * 16);

struct GrassDrawPush {
    render::Mat4 ViewProj;
    float EyeWidth[4];
    float SunSpacing[4];
    float FogColorMisc[4];
    float LightDirViewport[4];
};
static_assert(sizeof(GrassDrawPush) == 128);
static_assert(sizeof(VkDrawIndexedIndirectCommand) == 20);

constexpr uint16_t kGrassIndices[] = {
    // Two diamonds and three shorter blades.
    0, 1, 2,  1, 3, 2,  8, 9, 10,  9, 11, 10,
    16, 17, 20,  24, 25, 28,  32, 33, 36,
    0, 1, 4,  8, 9, 12,
    0, 1, 4,
    // Tapered stem, five petals, two leaves.
    0, 1, 2,  1, 3, 2,
    4, 5, 6,  4, 6, 7,  4, 7, 8,  4, 8, 9,  4, 9, 10,
    4, 10, 11,  4, 11, 12,  4, 12, 13,  4, 13, 14,  4, 14, 15,
    4, 15, 16,  4, 16, 17,  4, 17, 18,  4, 18, 19,  4, 19, 5,
    20, 21, 22,  23, 24, 25,
    // Shared center for three leaflets and a stem, or a seven-sided fan.
    0, 1, 2,  0, 3, 4,  0, 4, 5,  0, 6, 7,  0, 7, 8,  0, 9, 10,  0, 10, 11
};
constexpr uint32_t kGrassIndexStart[] = { 0, 21, 27, 30, 87, 108 };
static_assert(*std::max_element(std::begin(kGrassIndices), std::end(kGrassIndices)) < kGrassVertexStride);
static_assert(kGrassVisibleMax <= INT32_MAX / kGrassVertexStride);
static_assert(sizeof(kGrassIndices) % 4 == 0);
static_assert(std::size(kGrassIndexStart) == kGrassBuckets + 1);
static_assert(std::size(kGrassIndices) == kGrassIndexStart[kGrassBuckets]);

using LightGpu = render::Light;
static_assert(sizeof(LightGpu) == 64);

struct CapsuleGpu {
    float PointA[3], Radius;
    float PointB[3];
    uint32_t Actor;
};
static_assert(sizeof(CapsuleGpu) == 32);

struct LightingHeader {
    render::Mat4 SunStaticView;
    render::Mat4 SunDynamicView;
    render::Mat4 InvViewProj;
    float Origin[4];
    float Center[4];
    float Direction[4];
    float Sun[4];
    float SunLinear[4];
    float FillDirection[4];
    float FillColor[4];
    float Ambient[4];
    float Eye[4];
    float SkyShR[4];
    float SkyShG[4];
    float SkyShB[4];
    float SkyBase[4], SkyPower[4];
    float SkyZenith[4];
    float SkyHorizon[4];
    float DynamicBounds[4];
    float FogParams[4];
    float QualityParams[4];
    float DoorOpenness[4];
    float SceneFogColor[4];
    float SceneFogParams[4];
    float CamForward[4];
    float NearMeta[4];
    float CloudProjection[2][4];
    float Field[4];
    float SkyAzimuth[8][4];
    float LocalShadowPos[kMaxLocalShadows][4];
    float LocalShadowParams[kMaxLocalShadows][4];
    float StrokePlanes[2][4];
    float HatchAxis[3][4];
    float LightMin[4];
    float LightScale[4];
};
static_assert(sizeof(LightingHeader) <= 16384);

struct LightingDynamic {
    LightGpu Lights[kMaxLights];
    uint32_t LightMasks[3 * kLightSlices][kLightWords];
    CapsuleGpu Capsules[kMaxCapsules];
    uint32_t CapsuleMasks[2 * kCapsuleTiles][kCapsuleWords];
    float GrassContacts[kGrassContacts][4];
    float GrassStrength[kGrassContacts];
};

struct BakeParams {
    uint32_t SurfelCount;
    uint32_t NodeCount;
    uint32_t TriCount;
    uint32_t Flags;
    float DoorCenter[4][4];
    float DoorHalf[4][4];
    float Translation[4];
};

static_assert(sizeof(BakeParams) == 160);

struct VolPush {
    float Eye[4];
    float SunDir[4];
    float SunCol[4];
    float ScreenInfo[4];
    float Params[4];
};
static_assert(sizeof(VolPush) == 80);

struct CacheHeader {
    uint32_t Magic;
    uint32_t Version;
    uint64_t SceneKey;
    uint64_t GeomHash;
    float Origin[4];
    uint32_t SurfelCount;
    uint16_t ProbeCount;
    uint8_t DepthPairs;
    uint8_t AutoRoofFlag;
};
static_assert(sizeof(CacheHeader) == 48);

float Smoothstep_F(float edge0, float edge1, float value)
{
    const float t = std::clamp((value - edge0) / std::max(edge1 - edge0, 1e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint16_t Float_To_Half(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int32_t exponent = static_cast<int32_t>((bits >> 23) & 0xFFu) - 127;
    const uint32_t mantissa = bits & 0x7FFFFFu;
    if (exponent <= -15) {
        return static_cast<uint16_t>(sign);
    }
    if (exponent >= 16) {
        return static_cast<uint16_t>(sign | 0x7BFFu);
    }
    const uint32_t half_exp = static_cast<uint32_t>(exponent + 15) << 10;
    const uint32_t half_man = (mantissa + 0x1000u) >> 13;
    return static_cast<uint16_t>(sign | (half_exp + half_man));
}

void Generate_Cel_Ramp_Lut(uint16_t* out_rgba16f)
{
    struct Ramp {
        float Shadow[3];
        float Center, Width, Warmth;
        float Lift, Start, End;
    };
    constexpr Ramp ramps[] {
        { { 0.308f, 0.221f, 0.262f }, 0.511f, 0.123f, 0.011f, 0.091f, 0.21f, 0.46f }, // Skin
        { { 0.177f, 0.181f, 0.260f }, 0.547f, 0.094f, 0.005f, 0.085f, 0.29f, 0.48f }, // Hair
        { { 0.163f, 0.191f, 0.257f }, 0.568f, 0.104f, 0.004f, 0.110f, 0.28f, 0.46f }, // Cloth
        { { 0.118f, 0.141f, 0.226f }, 0.560f, 0.069f, 0.000f, 0.120f, 0.69f, 0.94f }, // Metal
    };
    static_assert(std::size(ramps) + 1 == kCelRows);
    for (uint32_t row = 0; row < kCelRows; ++row) {
        for (uint32_t column = 0; column < kCelWidth; ++column) {
            const float u = (static_cast<float>(column) + 0.5f) / kCelWidth;
            const float floor = 0.92f + 0.08f * std::clamp(u / 0.35f, 0.0f, 1.0f);
            auto color = [&](float shadow, float blend) {
                const float low = shadow * floor;
                *out_rgba16f++ = Float_To_Half(low + (1.0f - low) * blend);
            };
            if (row == 4) {
                color(0.16f, Smoothstep_F(0.38f, 0.56f, u));
                color(0.22f, Smoothstep_F(0.35f, 0.55f, u));
                color(0.20f, Smoothstep_F(0.45f, 0.62f, u));
                *out_rgba16f++ = Float_To_Half(Smoothstep_F(0.42f, 0.58f, u));
                continue;
            }
            const auto& ramp = ramps[row];
            const float lift = ramp.Lift * Smoothstep_F(ramp.Start, ramp.End, u);
            auto band = [&](float offset) {
                const float center = ramp.Center + offset * ramp.Warmth;
                return Smoothstep_F(center - 0.5f * ramp.Width, center + 0.5f * ramp.Width, u);
            };
            color(ramp.Shadow[0], lift + (1.0f - ramp.Lift) * band(-1.0f));
            color(ramp.Shadow[1], lift + (1.0f - ramp.Lift) * band(0.0f));
            color(ramp.Shadow[2], lift + (1.0f - ramp.Lift) * band(0.8f));
            *out_rgba16f++ = Float_To_Half(band(0.0f));
        }
    }
}

float Saturation(const float color[3])
{
    const float peak = Peak(color);
    return peak > 1e-4f ? (peak - std::min({ color[0], color[1], color[2] })) / peak : 0.0f;
}

void Normalize_Direction(float output[3], const float input[3])
{
    std::copy_n(input, 3, output);
    render::Normalize_Or_Up(output);
}

render::Mat4 Build_Ortho_Light(const float dir[3], const float center[3], float radius, float z_min, float z_max, uint32_t map_size)
{
    const float horiz = std::hypot(dir[0], dir[1]);
    const float right[3] = { horiz > 1e-5f ? dir[1] / horiz : 1.0f, horiz > 1e-5f ? -dir[0] / horiz : 0.0f, 0.0f };
    const float up[3] = { -dir[2] * right[1], dir[2] * right[0], dir[0] * right[1] - dir[1] * right[0] };
    const float inv_z = 1.0f / std::max(z_max - z_min, 64.0f);

    render::Mat4 matrix {};
    for (int axis = 0; axis < 3; ++axis) {
        matrix[4 * axis + 0] = right[axis] / radius;
        matrix[4 * axis + 1] = up[axis] / radius;
        matrix[4 * axis + 2] = -dir[axis] * inv_z;
    }
    const float half_size = static_cast<float>(map_size) * 0.5f;
    for (int row = 0; row < 2; ++row) {
        const float shift = matrix[row] * center[0] + matrix[row + 4] * center[1] + matrix[row + 8] * center[2];
        matrix[12 + row] = -std::round(shift * half_size) / half_size;
    }
    // Map [z_min, z_max] along -dir into Vulkan depth [0, 1].
    matrix[14] = -z_min * inv_z;
    matrix[15] = 1.0f;
    return matrix;
}

render::Mat4 Build_Cube_Face_VP(const float pos[3], int face, float near_plane, float far_plane)
{
    static constexpr float kForward[6][3] = {
        {  1, 0, 0 }, { -1, 0, 0 }, { 0,  1, 0 }, { 0, -1, 0 }, { 0, 0,  1 }, { 0, 0, -1 }
    };
    static constexpr float kRight[6][3] = {
        { 0, 0, -1 }, { 0, 0,  1 }, { 1, 0, 0 }, {  1, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 }
    };
    static constexpr float kDown[6][3] = {
        { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 }
    };
    const float* f = kForward[face];
    const float* r = kRight[face];
    const float* d = kDown[face];

    render::Mat4 view {};
    for (int axis = 0; axis < 3; ++axis) {
        view[4 * axis + 0] = r[axis];
        view[4 * axis + 1] = d[axis];
        view[4 * axis + 2] = f[axis];
    }
    view[12] = -render::Dot3(r, pos);
    view[13] = -render::Dot3(d, pos);
    view[14] = -render::Dot3(f, pos);
    view[15] = 1.0f;

    render::Mat4 proj {};
    proj[0] = 1.0f;
    proj[5] = 1.0f;
    const float q = far_plane / std::max(far_plane - near_plane, 1.0f);
    proj[10] = q;
    proj[11] = 1.0f;
    proj[14] = -q * near_plane;
    return render::mul_mat4(proj, view);
}

std::filesystem::path Lighting_Cache_Path(uint64_t scene_key, uint64_t geom_hash, uint32_t max_surfels)
{
    char name[96];
    std::snprintf(name, sizeof(name), "%016llx_%016llx_%u.gi",
        static_cast<unsigned long long>(scene_key), static_cast<unsigned long long>(geom_hash), max_surfels);
    return render::Lighting_Cache_Directory() / name;
}

// Cuts can replace the entire set. Read ahead only for this scene and GI quality.
void Prefetch_Cutscene_Bakes(const std::filesystem::path& current, const std::atomic<bool>* cancel)
{
    const auto name = current.filename().native();
    const auto prefix = name.substr(0, name.find('_') + 1);
    const auto quality = name.rfind('_');
    const auto suffix = name.substr(quality);
    // A stream can accumulate more bakes over several visits than it writes in one.
    size_t remaining = 128u * 1024u * 1024u;
    std::error_code error;
    std::vector<char> buffer(256 * 1024);
    std::filesystem::directory_iterator entry(current.parent_path(), error), end;
    for (; !error && entry != end && remaining && !*cancel; entry.increment(error)) {
        const auto candidate = entry->path().filename().native();
        if (candidate.size() != name.size() || candidate == name || candidate.compare(0, prefix.size(), prefix) || candidate.compare(quality, suffix.size(), suffix)) {
            continue;
        }
        if (!std::filesystem::is_regular_file(entry->symlink_status(error))) {
            continue;
        }
        std::ifstream file(entry->path(), std::ios::binary);
        while (file && remaining && !*cancel) {
            file.read(buffer.data(), static_cast<std::streamsize>(std::min(remaining, buffer.size())));
            remaining -= static_cast<size_t>(file.gcount());
        }
    }
}

void Finish_Lighting_Upload(VkCommandBuffer command)
{
    VkMemoryBarrier barrier { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT };
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}

const render::SceneGeometry& Scene_Geometry(const render::Lighting& scene)
{
    static const render::SceneGeometry empty;
    return scene.Geometry ? *scene.Geometry : empty;
}

// A moving set keeps its visibility if every part undergoes the same translation.
bool Set_Translation(const render::SceneGeometry& baked, const render::SceneGeometry& current, float* offset, float spacing)
{
    if (baked.Ranges.empty() || baked.Ranges.size() != current.Ranges.size()) {
        return false;
    }
    float delta[3];
    for (int axis = 0; axis < 3; ++axis) {
        delta[axis] = current.Ranges.front().World[12 + axis] - baked.Ranges.front().World[12 + axis];
        if (std::abs(delta[axis]) > spacing) {
            return false;
        }
    }
    for (size_t index = 0; index < baked.Ranges.size(); ++index) {
        const auto& before = baked.Ranges[index];
        const auto& after = current.Ranges[index];
        if (before.Signature != after.Signature || before.VertCount != after.VertCount || !std::equal(before.World.begin(), before.World.begin() + 12, after.World.begin())) {
            return false;
        }
        for (int axis = 0; axis < 3; ++axis) {
            if (after.World[12 + axis] - before.World[12 + axis] != delta[axis]) {
                return false;
            }
        }
    }
    std::copy_n(delta, 3, offset);
    return true;
}

bool Shadow_Cutout(const render::MaterialState& material, const CachedTexture* texture, bool full_alpha)
{
    if (!texture || texture->MinAlpha >= 245 || !material.Textured() || !(material.test & 1u) || ((material.test >> 1) & 7u) == 1u) {
        return false;
    }
    return !full_alpha || material.transparency != 1.0f || texture->MinAlpha < 128 || ((material.test >> 4) & 0xFFu) > 126;
}

bool Casts_Shadow(const render::MaterialState& material)
{
    if (material.transparency < 0.5f || material.fb_sample || !material.Writes_Depth() || (material.test & 15u) == 1u) {
        return false;
    }
    if (material.prim & 0x40u) {
        const unsigned a = material.alpha & 3u;
        const unsigned b = (material.alpha >> 2) & 3u;
        const unsigned d = (material.alpha >> 6) & 3u;
        if ((b == 2 && d == 1) || (a == 1 && b == 0 && d == 2)) {
            return false;
        }
    }
    return true;
}

struct ShadowMaterial {
    render::MeshMaterial Uniforms;
    uint64_t Clamp;
    uint64_t Tex1;

    ShadowMaterial(const render::MaterialState& material, uint32_t type, bool cutout)
        : Uniforms(render::Mesh_Parameters(material, cutout)), Clamp(material.clamp), Tex1(material.tex1)
    {
        Uniforms.Flags |= render::Model_Flags(type);
    }
};

} // namespace

struct Renderer::LightingState {
    uint32_t LocalFaceSize = 0;
    uint32_t GiQuality = 0;
    uint8_t DepthPairs = 1;

    // Shadow maps
    RenderTarget SunStaticDepth {};
    RenderTarget SunDynamicDepth {};
    RenderTarget LocalShadowAtlas {};

    RenderTarget ProbeLumaSH {};
    RenderTarget ProbeChromaZ {};
    RenderTarget ProbeAO {};
    RenderTarget ShaftVol3D {};
    RenderTarget ProbeDepthOct {};
    RenderTarget CelRampLut {};

    struct GrassSpan {
        uint32_t Offset = 0, Count = 0;
        bool Active = false;
    };

    GpuBuffer StaticVertBuf {};
    GpuBuffer GrassRootArena {};
    std::unordered_map<uint64_t, GrassSpan> GrassPatches;
    std::vector<GrassSpan> GrassFreeList;
    GpuBuffer GrassIbo {};
    GpuBuffer GrassVisibleBuf[kMaxFramesInFlight] {};
    GpuBuffer GrassIndirectBuf[kMaxFramesInFlight] {};
    VkImageView CurCloudView = VK_NULL_HANDLE;
    StagingSlice CurDynSlice {};
    uint32_t GrassBuckets = 0;
    struct CoarseGrassGroup {
        VisibleGroupGpu Chunk;
        const render::GrassGroup* Group;
        float LodMin;
        float LodMax;
        float DistMin;
    };
    std::vector<CoarseGrassGroup> GrassVisibleGroups;
    std::vector<VisibleGroupGpu> GrassChunks;
    GpuBuffer BvhNodesBuf {};
    GpuBuffer BvhTrisBuf {};
    GpuBuffer SurfelsBuf {};
    GpuBuffer SurfelLinksBuf {};
    GpuBuffer SurfelSkyVisBuf {};
    GpuBuffer ProbeLinksBuf {};
    GpuBuffer ProbeSkyVisBuf {};
    GpuBuffer ProbeOrderBuf {};
    GpuBuffer SurfelDirectBuf {};
    GpuBuffer SurfelRadA {};
    GpuBuffer SurfelRadB {};
    uint32_t SurfelCount = 0;
    uint32_t ActiveProbeCount = 0;
    uint32_t NodeCount = 0;
    uint32_t TriCount = 0;
    uint32_t StaticVertCount = 0;
    bool Bake32Ray = false;

    struct CacheBlock {
        VkBuffer Buffer;
        VkDeviceSize Size;
    };
    std::array<CacheBlock, 6> Cache_Blocks(const CacheHeader& header) const
    {
        return {{
            { SurfelsBuf.buffer, header.SurfelCount * sizeof(render::Surfel) },
            { SurfelLinksBuf.buffer, header.SurfelCount * kSurfelLinks * sizeof(uint32_t) },
            { SurfelSkyVisBuf.buffer, header.SurfelCount * sizeof(float) * 4 },
            { ProbeOrderBuf.buffer, ProbeOrderBuf.size },
            { ProbeLinksBuf.buffer, header.ProbeCount * kProbeLinks * sizeof(uint32_t) * 2 },
            { ProbeSkyVisBuf.buffer, header.ProbeCount * sizeof(float) * 4 }
        }};
    }
    size_t Cache_Bytes(const CacheHeader& header) const
    {
        size_t bytes = header.DepthPairs * kOctAtlasW * kOctAtlasH * 4;
        for (const auto& block : Cache_Blocks(header)) {
            bytes += block.Size;
        }
        return bytes;
    }

    struct BakeLruEntry {
        CacheHeader Header {};
        uint32_t MaxSurfels = 0;
        std::vector<uint8_t> Blob;
    };
    struct ReadbackSlot {
        GpuBuffer Buf {};
        void* Mapped = nullptr;
        size_t Size = 0;
        uint32_t MaxSurfels = 0;
        CacheHeader Header {};
        std::filesystem::path Path;
    };
    std::vector<BakeLruEntry> BakeLru;
    ReadbackSlot Readbacks[kMaxFramesInFlight] {};
    size_t SceneCacheBytes = 0;
    std::atomic<bool> CancelPrefetch { false };
    std::future<void> Prefetch;

    static constexpr uint32_t kHizMips = 4u;
    RenderTarget Shafts {};
    RenderTarget Indirect {};
    RenderTarget VolHizDepth {};
    VkImageView VolHizMipViews[kHizMips] {};
    VkFramebuffer VolHizFbs[kHizMips] {};
    uint32_t VolHizMipCount = 0;
    bool VolFailed = false;

    std::shared_ptr<const render::SceneGeometry> Geometry;
    std::shared_ptr<const render::SceneGeometry> BakeGeometry;
    float BakeOrigin[4] {};
    uint64_t SurfaceHash = 0;
    float GeometryMin[3] {};
    float GeometryMax[3] {};
    uint64_t StaticGeomHash = 0;
    uint64_t LastSceneKey = 0;
    uint64_t DynamicLightHash = 0;
    uint64_t StaticShadowRev = 0;
    render::Mat4 CachedSunStaticView {};
    bool StaticSunValid = false;
    bool ShaftVolValid = false;
    bool ShaftsVisible = false;
    bool SuppressStencils = false;
    bool StaticBakeValid = false;
    bool ProbesValid = false;
    float AutoRoofShelter = 0.0f;

    struct CasterMaterial {
        ShadowMaterial Material;
        TextureKey Key;
    };
    struct Caster {
        const CachedStaticMesh* Mesh = nullptr;
        const ShadowMaterial* Material = nullptr;
        const CachedTexture* Cutout = nullptr;
    };
    uint64_t CutoutSceneKey = 0;
    const void* CutoutCamera = nullptr;
    std::unordered_map<const void*, CasterMaterial> KnownCutoutMeshes, KnownDynamicMeshes;
    std::unordered_map<const void*, Caster> ActiveCutouts, MovingCasters;
    std::unordered_map<const void*, TextureKey> KnownSkyTextures;
    struct Ground {
        float Color[3] { -1.0f };
        float Fade = 0.0f;
    };
    struct GrassDraw {
        const render::SurfaceRange* Range;
        Ground* Surface;
        const GrassSpan* Roots;
    };
    std::unordered_map<const void*, Ground> Surfaces;
    std::vector<GrassDraw> GrassDraws;
    uint64_t UploadedCasterHash = 0;

    LightingHeader CurHeader {};
    StagingSlice CurHeaderSlice {};
    float Player[4] {};
    float WindTime = 0.0f;
    VkImageView Wind = VK_NULL_HANDLE;
    struct Footprint {
        std::array<float, 4> Position;
        float Tick;
    };
    std::vector<Footprint> Trail;
    std::vector<Footprint> Contacts;
    uint64_t GrassScene = 0;
    float GodrayColor[3] {};
    uint32_t SceneFogColorPacked = 0;
    std::unordered_map<const void*, uint32_t> ActorIdMap;
    struct ActorCluster {
        render::MeshBounds Bounds;
        float Center[3];
    };
    std::vector<ActorCluster> Actors;

    void Save_Readback(VmaAllocator allocator, uint32_t frame_index);
    bool Load_Bake(bool allow_disk);
    std::vector<uint8_t>& Store_Bake(const CacheHeader& header, uint32_t max_surfels);
    void Cull_Grass_Groups(GrassCullParams& params, const render::Lighting& scene, float distance);
    uint32_t Build_Grass_Chunks(GrassCullParams& params, const render::Lighting& scene);
    void Merge_Grass_Spans();
    bool Alloc_Grass_Span(uint32_t count, GrassSpan& out);
    void Update_Geometry(Renderer& renderer, VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene);
    void Upload_Grass(Renderer& renderer, VkCommandBuffer command, uint32_t frame_index, const std::vector<const render::GrassBatch*>& pending, uint32_t remaining);
    bool Prepare_Bake(const render::Lighting& scene, uint32_t quality, BakeParams& bake);
    uint64_t Relight_Hash(uint64_t lights, const BakeParams& bake, const host::RenderSettings& settings) const;
    void Set_Sun(const render::Lighting& scene, uint32_t shadow_quality);
    void Set_View(const render::Lighting& scene, const render::InterpContext& view, uint32_t shadow_quality);
    void Set_Fog(const render::RenderFrame& frame);
    void Update_Tracks(const render::Lighting& scene, const render::Lighting* previous, float alpha);
    void Set_Sky(AssetCache& assets, const render::Lighting& scene, const host::RenderSettings& settings);
    void Set_Godray_Color();
    uint32_t Set_Lights(LightingDynamic& dyn, const render::Lighting& scene, uint32_t shadow_quality, uint64_t& lights_hash);
    uint32_t Cluster_Actor(const float center[3]);
    void Gather_Capsules(LightingDynamic& dyn, AssetCache& assets, const render::RenderFrame& frame, const render::InterpContext& context);
};

bool Renderer::ComputeLayout::Create(VkDevice device, std::initializer_list<uint32_t> slots, uint32_t buffers, uint32_t samplers)
{
    if (slots.size() > std::size(Bindings)) {
        return false;
    }
    BufferCount = buffers;
    for (uint32_t slot : slots) {
        const auto type = slot < buffers ? (slot == 0 || slot == 2 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER)
            : slot < buffers + samplers ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        Bindings[Count++] = { slot, type, 1, VK_SHADER_STAGE_COMPUTE_BIT };
    }
    VkDescriptorSetLayoutCreateInfo info { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, Count, Bindings };
    VkPipelineLayoutCreateInfo pipeline { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &Set };
    return vkCreateDescriptorSetLayout(device, &info, nullptr, &Set) == VK_SUCCESS && vkCreatePipelineLayout(device, &pipeline, nullptr, &Pipeline) == VK_SUCCESS;
}

void Renderer::ComputeLayout::Write(VkDevice device, VkDescriptorSet set, const VkDescriptorBufferInfo* buffers, const VkDescriptorImageInfo* images) const
{
    VkWriteDescriptorSet writes[kCapacity];
    for (uint32_t index = 0; index < Count; ++index) {
        const auto& entry = Bindings[index];
        const auto slot = entry.binding;
        writes[index] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, slot, 0, 1, entry.descriptorType,
            slot < BufferCount ? nullptr : &images[slot - BufferCount], slot < BufferCount ? &buffers[slot] : nullptr };
    }
    vkUpdateDescriptorSets(device, Count, writes, 0, nullptr);
}

bool Renderer::Create_Lighting_Layouts()
{
    auto* st = &lighting_pipelines_;
    VkDevice device = ctx_.device();
    constexpr VkFormat depth_fmt = VK_FORMAT_D16_UNORM;
    VkAttachmentDescription depth_att { 0, depth_fmt, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
        VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkAttachmentReference depth_ref { 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass {};
    subpass.pDepthStencilAttachment = &depth_ref;
    VkRenderPassCreateInfo rpci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &depth_att, 1, &subpass };
    if (vkCreateRenderPass(device, &rpci, nullptr, &st->DepthPass) != VK_SUCCESS) {
        return false;
    }

    VkSamplerCreateInfo sci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.minFilter = sci.magFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE;
    sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateSampler(device, &sci, nullptr, &st->ShadowSampler) != VK_SUCCESS) {
        return false;
    }

    VkPushConstantRange sun_pcr { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(render::Mat4) };
    VkPipelineLayoutCreateInfo sun_plci { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 0, nullptr, 1, &sun_pcr };
    if (vkCreatePipelineLayout(device, &sun_plci, nullptr, &st->PlSunStatic) != VK_SUCCESS) {
        return false;
    }

    // Keep the shader binding numbers, but count only the resources used by each pass.
    if (!st->Bake.Create(device, { 0, 2, 3, 4, 5, 6, 7, 8, 9, 13, 18 }) ||
        !st->Direct.Create(device, { 0, 1, 2, 3, 4, 5, 7, 10, 11, 14, 19 }) ||
        !st->Bounce.Create(device, { 0, 2, 5, 6, 8, 9, 10, 11, 12, 13, 15, 16, 17 }) ||
        !st->Grass.Create(device, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 }, 7, 8)) {
        return false;
    }

    if (!Create_Color_Pass(st->VolHizPass, VK_FORMAT_R32_SFLOAT)) {
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[7];
    for (uint32_t index = 0; index < std::size(bindings); ++index) {
        const auto type = index == 5 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[index] = { index, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT };
    }
    const VkDescriptorSetLayoutCreateInfo layout { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, std::size(bindings), bindings };
    const VkPushConstantRange push { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VolPush) };
    const VkPipelineLayoutCreateInfo pipeline { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &st->VolLayout, 1, &push };
    return vkCreateDescriptorSetLayout(device, &layout, nullptr, &st->VolLayout) == VK_SUCCESS
        && vkCreatePipelineLayout(device, &pipeline, nullptr, &st->PlVol) == VK_SUCCESS;
}

bool Renderer::Shadow_Pipeline(VkPipeline& pipeline, ShaderId shader, bool cutout)
{
    if (pipeline || !caps_.ModernLighting) {
        return pipeline != VK_NULL_HANDLE;
    }
    const auto raster = Rasterization(ctx_.enabled_features().depthClamp);
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, VK_SAMPLE_COUNT_1_BIT };
    VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS;

    const bool world = shader == SH_SUN_STATIC;
    const bool skinned = shader == SH_SUN_SKINNED;
    const VkShaderModule vertex = Shader(shader);
    const VkShaderModule fragment = cutout ? Shader(ctx_.discard_keeps_depth() ? SH_SHADOW_DEPTH : SH_SUN_CUTOUT) : VK_NULL_HANDLE;
    const VkPipelineShaderStageCreateInfo stages[] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertex, "main" },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragment, "main" }
    };
    const uint32_t stride = world ? 3 * sizeof(float) : sizeof(render::StaticVertex);
    const VkVertexInputBindingDescription binding { 0, stride, VK_VERTEX_INPUT_RATE_VERTEX };
    const VkVertexInputAttributeDescription attributes[] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24 },
        { 3, 0, VK_FORMAT_R32G32_SFLOAT, 28 }
    };
    const VkPipelineVertexInputStateCreateInfo input {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, skinned ? 0u : 1u, &binding, skinned ? 0u : world ? 1u : 3u, attributes
    };
    const VkGraphicsPipelineCreateInfo info {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, cutout ? 2u : 1u, stages, &input, &kTriangles, nullptr, &kViewport, &raster, &ms,
        &ds, nullptr, &kDynamicViewport, world ? lighting_pipelines_.PlSunStatic : pl_mesh_, lighting_pipelines_.DepthPass
    };
    if (!Compile(pipeline, info)) {
        Disable(caps_.ModernLighting, "shadow pipeline");
        return false;
    }
    return true;
}

bool Renderer::Compute_Pipeline(VkPipeline& pipeline, ShaderId shader, const ComputeLayout& layout, uint32_t flags)
{
    if (pipeline || !caps_.ModernLighting) {
        return pipeline != VK_NULL_HANDLE;
    }
    const VkSpecializationMapEntry entry { 0, 0, sizeof(flags) };
    const VkSpecializationInfo spec { 1, &entry, sizeof(flags), &flags };
    VkComputePipelineCreateInfo info { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    info.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, Shader(shader), "main", flags ? &spec : nullptr };
    info.layout = layout.Pipeline;
    const auto build = [&] {
        return vkCreateComputePipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &info, nullptr, &pipeline) == VK_SUCCESS;
    };
    if (!info.stage.module || !Compile(build)) {
        Disable(caps_.ModernLighting, "lighting compute pipeline");
        return false;
    }
    return true;
}

bool Renderer::Create_Lighting(uint32_t sun_static_size, uint32_t sun_dynamic_size, uint32_t local_face_size)
{
    auto* st = new LightingState();
    lighting_state_ = st;
    st->LocalFaceSize = local_face_size;

    VmaAllocator allocator = ctx_.allocator();

    constexpr VkFormat depth_fmt = VK_FORMAT_D16_UNORM;
    auto create_depth = [&](RenderTarget& target, uint32_t width, uint32_t height) {
        constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        return create_target(target, width, height, depth_fmt, VK_SAMPLE_COUNT_1_BIT, usage, VK_IMAGE_ASPECT_DEPTH_BIT)
            && create_fb(lighting_pipelines_.DepthPass, &target.view, 1, width, height, target.framebuffer);
    };
    if (!create_depth(st->SunStaticDepth, sun_static_size, sun_static_size) ||
        !create_depth(st->SunDynamicDepth, sun_dynamic_size, sun_dynamic_size) ||
        !create_depth(st->LocalShadowAtlas, local_face_size * 6, local_face_size * kMaxLocalShadows)) {
        return false;
    }

    constexpr VkImageUsageFlags probe_usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkFormat ao = ctx_.wide_probes() ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8_UNORM;
    const VkFormat moments = ctx_.wide_probes() ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R16G16_SFLOAT;
    st->DepthPairs = ctx_.wide_probes() ? 2 : 1;
    if (!create_target(st->ProbeLumaSH, kProbeX, kProbeY, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, probe_usage, VK_IMAGE_ASPECT_COLOR_BIT, kProbeZ) ||
        !create_target(st->ProbeChromaZ, kProbeX, kProbeY, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, probe_usage, VK_IMAGE_ASPECT_COLOR_BIT, kProbeZ) ||
        !create_target(st->ProbeAO, kProbeX, kProbeY, ao, VK_SAMPLE_COUNT_1_BIT, probe_usage, VK_IMAGE_ASPECT_COLOR_BIT, kProbeZ)) {
        return false;
    }
    constexpr VkImageUsageFlags depth_usage = probe_usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    constexpr VkImageUsageFlags lut_usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!create_target(st->ShaftVol3D, kShaftX, kShaftY, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, probe_usage, VK_IMAGE_ASPECT_COLOR_BIT, kShaftZ) ||
        !create_target(st->ProbeDepthOct, kOctAtlasW, kOctAtlasH, moments, VK_SAMPLE_COUNT_1_BIT, depth_usage, VK_IMAGE_ASPECT_COLOR_BIT) ||
        !create_target(st->CelRampLut, kCelWidth, kCelRows, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, lut_usage, VK_IMAGE_ASPECT_COLOR_BIT)) {
        return false;
    }

    constexpr VkBufferUsageFlags ssbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    auto storage = [&](GpuBuffer& buffer, VkDeviceSize size) {
        return buffer.Create(allocator, size, ssbo);
    };
    constexpr auto color_size = 4 * sizeof(float);
    if (!storage(st->SurfelsBuf, kMaxSurfelsCap * sizeof(render::Surfel)) ||
        !storage(st->SurfelLinksBuf, kMaxSurfelsCap * kSurfelLinks * sizeof(uint32_t)) ||
        !storage(st->SurfelSkyVisBuf, kMaxSurfelsCap * color_size) ||
        !storage(st->ProbeLinksBuf, kProbeCount * kProbeLinks * sizeof(uint32_t) * 2) ||
        !storage(st->ProbeSkyVisBuf, kProbeCount * color_size) ||
        !storage(st->ProbeOrderBuf, kProbeCount * sizeof(uint32_t)) ||
        !storage(st->SurfelDirectBuf, kMaxSurfelsCap * color_size) ||
        !storage(st->SurfelRadA, kMaxSurfelsCap * color_size) ||
        !storage(st->SurfelRadB, kMaxSurfelsCap * color_size)) {
        return false;
    }

    if (!st->GrassIbo.Create(allocator, sizeof(kGrassIndices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT)) {
        return false;
    }
    constexpr auto indirect = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    for (auto& buffer : st->GrassIndirectBuf) {
        if (!buffer.Create(allocator, kGrassBuckets * sizeof(VkDrawIndexedIndirectCommand), indirect)) {
            return false;
        }
    }

    GpuBuffer lut_stage;
    void* lut_mapped;
    constexpr VkDeviceSize lut_bytes = kCelWidth * kCelRows * 4u * sizeof(uint16_t);
    if (!lut_stage.Create(allocator, lut_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &lut_mapped)) {
        return false;
    }
    Generate_Cel_Ramp_Lut(static_cast<uint16_t*>(lut_mapped));
    vmaFlushAllocation(allocator, lut_stage.alloc, 0, lut_bytes);

    const bool ready = ctx_.submit_immediate([&](VkCommandBuffer cmd) {
        for (auto* target : { &st->SunStaticDepth, &st->SunDynamicDepth, &st->LocalShadowAtlas }) {
            Begin_Shadow(cmd, *target);
            End_Shadow(cmd, *target);
        }

        VkImageSubresourceRange range { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkClearColorValue zero {{ 0.0f, 0.0f, 0.0f, 0.0f }};
        VkClearColorValue meta_clear {{ 1.0f, 0.0f, 0.0f, 1.0f }};
        VkClearColorValue depth_clear {{ 4.0f, 16.0f, 0.0f, 0.0f }};
        auto init_color = [&](VkImage img, const VkClearColorValue& col) {
            transition_image(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
            vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &range);
            transition_image(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TRANSFER_BIT, kLightingReaders, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
        };
        init_color(st->ProbeLumaSH.image, zero);
        init_color(st->ProbeChromaZ.image, zero);
        init_color(st->ProbeAO.image, meta_clear);
        meta_clear.float32[3] = 0.0f;
        init_color(st->ShaftVol3D.image, meta_clear);
        init_color(st->ProbeDepthOct.image, depth_clear);

        transition_image(cmd, st->CelRampLut.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy lut_copy { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { kCelWidth, kCelRows, 1u } };
        vkCmdCopyBufferToImage(cmd, lut_stage.buffer, st->CelRampLut.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &lut_copy);
        transition_image(cmd, st->CelRampLut.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

        // Upload immutable TRIANGLE_LIST grass index buffer once.
        vkCmdUpdateBuffer(cmd, st->GrassIbo.buffer, 0, sizeof(kGrassIndices), kGrassIndices);
        VkBufferMemoryBarrier ibo_bar { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_INDEX_READ_BIT,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, st->GrassIbo.buffer, 0, sizeof(kGrassIndices) };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 0, nullptr, 1, &ibo_bar, 0, nullptr);
    });
    lut_stage.Destroy(allocator);
    return ready;
}

void Renderer::Destroy_Lighting_Targets()
{
    auto* st = lighting_state_;
    if (!st) {
        return;
    }
    for (uint32_t mip = 0; mip < st->VolHizMipCount; ++mip) {
        Destroy_Framebuffer(st->VolHizFbs[mip]);
        vkDestroyImageView(ctx_.device(), st->VolHizMipViews[mip], nullptr);
        st->VolHizMipViews[mip] = VK_NULL_HANDLE;
    }
    st->VolHizMipCount = 0;
    st->VolFailed = false;
    destroy_target(st->VolHizDepth);
    destroy_target(st->Shafts);
    destroy_target(st->Indirect);
}

void Renderer::Destroy_Lighting_Pipelines()
{
    auto* st = &lighting_pipelines_;
    VkDevice device = ctx_.device();
    for (VkPipeline pipeline : {
        st->SunStaticPipe, st->SunSkinnedPipe, st->SunSkinnedCutoutPipe, st->SunDynamicPipe, st->SunCutoutPipe,
        st->CsRelightSurfels, st->CsBounceSurfels, st->CsGatherProbes, st->CsBakeShafts, st->CsCullGrass,
        st->PipeHizDown, st->PipeSsilvb, st->PipeGodrays, st->PipeBilateral
    }) {
        vkDestroyPipeline(device, pipeline, nullptr);
    }
    for (VkPipeline pipeline : st->CsBakeSurfels) {
        vkDestroyPipeline(device, pipeline, nullptr);
    }
    for (VkPipeline pipeline : st->CsBakeProbes) {
        vkDestroyPipeline(device, pipeline, nullptr);
    }
    vkDestroyRenderPass(device, st->DepthPass, nullptr);
    vkDestroyRenderPass(device, st->VolHizPass, nullptr);
    vkDestroySampler(device, st->ShadowSampler, nullptr);
    for (VkPipelineLayout layout : { st->PlSunStatic, st->PlVol }) {
        vkDestroyPipelineLayout(device, layout, nullptr);
    }
    for (const auto* layout : { &st->Bake, &st->Direct, &st->Bounce, &st->Grass }) {
        vkDestroyPipelineLayout(device, layout->Pipeline, nullptr);
        vkDestroyDescriptorSetLayout(device, layout->Set, nullptr);
    }
    vkDestroyDescriptorSetLayout(device, st->VolLayout, nullptr);
    lighting_pipelines_ = {};
}

void Renderer::Destroy_Lighting()
{
    auto* st = lighting_state_;
    if (!st) {
        return;
    }
    st->CancelPrefetch = true;
    VmaAllocator allocator = ctx_.allocator();

    Destroy_Lighting_Targets();

    for (auto* target : {
        &st->SunStaticDepth, &st->SunDynamicDepth, &st->LocalShadowAtlas, &st->ProbeDepthOct,
        &st->ProbeLumaSH, &st->ProbeChromaZ, &st->ProbeAO, &st->ShaftVol3D, &st->CelRampLut
    }) {
        destroy_target(*target);
    }

    for (uint32_t fi = 0; fi < kMaxFramesInFlight; ++fi) {
        st->GrassVisibleBuf[fi].Destroy(allocator);
        st->GrassIndirectBuf[fi].Destroy(allocator);
        st->Readbacks[fi].Buf.Destroy(allocator);
    }
    for (auto* buffer : {
        &st->StaticVertBuf, &st->GrassRootArena, &st->GrassIbo, &st->BvhNodesBuf, &st->BvhTrisBuf, &st->SurfelsBuf, &st->SurfelLinksBuf, &st->SurfelSkyVisBuf,
        &st->ProbeLinksBuf, &st->ProbeSkyVisBuf, &st->ProbeOrderBuf,
        &st->SurfelDirectBuf, &st->SurfelRadA, &st->SurfelRadB
    }) {
        buffer->Destroy(allocator);
    }

    delete st;
    lighting_state_ = nullptr;
}

static float Field_Delta(float delta, float span)
{
    return span > 0.0f && std::abs(delta) > 0.5f * span ? delta - std::copysign(span, delta) : delta;
}

void Renderer::LightingState::Update_Tracks(const render::Lighting& scene, const render::Lighting* previous, float alpha)
{
    if (scene.SceneKey != GrassScene || GrassPatches.empty() || (!Trail.empty() && WindTime < Trail.back().Tick)) {
        Trail.clear();
        GrassScene = scene.SceneKey;
    }
    Contacts.clear();
    if (GrassPatches.empty()) {
        return;
    }
    auto wrap = [&](std::array<float, 4>& point) {
        for (int axis = 0; axis < 2; ++axis) {
            point[axis] = CurHeader.Eye[axis] + Field_Delta(point[axis] - CurHeader.Eye[axis], scene.FieldSpan);
        }
    };
    if (Player[3]) {
        Contacts.push_back({ { Player[0], Player[1], Player[2], Player[3] }, WindTime });
    }
    for (const auto& actor : scene.GrassActors) {
        auto point = actor.Position;
        wrap(point);
        const float dx = point[0] - CurHeader.Eye[0], dy = point[1] - CurHeader.Eye[1];
        if (dx * dx + dy * dy > 3200.0f * 3200.0f) {
            continue;
        }
        if (previous) {
            for (const auto& prior : previous->GrassActors) {
                if (prior.Key == actor.Key) {
                    for (int axis = 0; axis < 3; ++axis) {
                        point[axis] += Field_Delta(prior.Position[axis] - point[axis], axis < 2 ? scene.FieldSpan : 0.0f) * (1.0f - alpha);
                    }
                    break;
                }
            }
        }
        Contacts.push_back({ point, WindTime });
        if (Contacts.size() == kGrassContacts) {
            break;
        }
    }
    Trail.erase(std::remove_if(Trail.begin(), Trail.end(), [&](const Footprint& step) {
        return WindTime - step.Tick >= kRecoveryTicks;
    }), Trail.end());
    const size_t actors = Contacts.size();
    for (auto step = Trail.rbegin(); step != Trail.rend() && Contacts.size() < kGrassContacts; ++step) {
        auto& point = step->Position;
        wrap(point);
        const bool covered = std::any_of(Contacts.begin(), Contacts.end(), [&](const Footprint& contact) {
            const auto& other = contact.Position;
            const float dx = point[0] - other[0], dy = point[1] - other[1], dz = point[2] - other[2];
            return dx * dx + dy * dy + dz * dz < 28.0f * 28.0f;
        });
        if (!covered) {
            Contacts.push_back(*step);
        }
    }
    if (Trail.empty() || WindTime - Trail.back().Tick >= 2.0f) {
        Trail.insert(Trail.end(), Contacts.begin(), Contacts.begin() + actors);
    }
}

static float Wind_Period(float span)
{
    return span > 0.0f ? span / std::max(1.0f, std::round(span / 4800.0f)) : 4800.0f;
}

void Renderer::LightingState::Cull_Grass_Groups(GrassCullParams& params, const render::Lighting& scene, float distance)
{
    const auto& eye = CurHeader.Eye;
    const auto& view = params.ViewProj;
    auto row_length = [&](int row) {
        return std::sqrt(view[row] * view[row] + view[row + 4] * view[row + 4] + view[row + 8] * view[row + 8] + 1.0f);
    };
    params.FrustumMargin[0] = row_length(0);
    params.FrustumMargin[1] = row_length(1);
    params.Misc[3] = row_length(3);
    // Allow two meters for swaying tips before tapering completely fogged silhouettes.
    const auto& fog = CurHeader.SceneFogParams;
    params.FogLimit = 1e30f;
    if (CurHeader.SceneFogColor[3] > 0.0f && fog[0] <= 0.0f && fog[3] < 0.0f) {
        params.FogLimit = std::max(0.0f, -fog[2] / fog[3]) + 200.0f + kGrassFogFade;
    }

    auto& visible = GrassVisibleGroups;
    visible.clear();
    visible.reserve(GrassPatches.size() * 2u);
    for (const auto& draw : GrassDraws) {
        const auto& ground = *draw.Surface;
        if (!draw.Roots->Count || ground.Fade <= 0.0f) {
            continue;
        }
        const auto& range = *draw.Range;
        float tint_fade[4] { 1.0f, 1.0f, 1.0f, ground.Fade };
        if (ground.Color[0] >= 0.0f) {
            for (int axis = 0; axis < 3; ++axis) {
                const float ratio = (ground.Color[axis] + 0.002f) / (range.GroundRgb[axis] + 0.002f);
                tint_fade[axis] = std::clamp(std::sqrt(ratio), 0.34f, 3.0f);
            }
        }
        const float x = range.World[12] - range.Grass->Origin[0];
        const float y = range.World[13] - range.Grass->Origin[1];
        const uint32_t offset = Float_To_Half(x * 0.01f) | (static_cast<uint32_t>(Float_To_Half(y * 0.01f)) << 16);
        for (const auto& group : range.Grass->Groups) {
            const float center[] { group.Center[0] + x, group.Center[1] + y, group.Center[2] };
            auto squared = [&](const float* point, float height_scale = 1.0f) {
                float result = 0.0f;
                for (int axis = 0; axis < 3; ++axis) {
                    const float delta = std::max(0.0f, std::abs(point[axis] - center[axis]) - group.Extent[axis]);
                    result += delta * delta * (axis == 2 ? height_scale * height_scale : 1.0f);
                }
                return result;
            };
            const float dist_sq = squared(eye);
            if (dist_sq >= distance * distance) {
                continue;
            }
            const float margin = group.Canopy && dist_sq < kGrassDetailEnd * kGrassDetailEnd ? 700.0f : 200.0f;
            auto clip = [&](int row) {
                return view[row] * center[0] + view[row + 4] * center[1] + view[row + 8] * center[2] + view[12 + row];
            };
            const float depth = clip(3);
            if (depth > params.FogLimit) {
                const float radius = std::abs(view[3]) * group.Extent[0] + std::abs(view[7]) * group.Extent[1] + std::abs(view[11]) * group.Extent[2];
                if (depth - radius > params.FogLimit + margin) {
                    continue;
                }
            }
            // Project the box onto the nearer side plane, w +/- x or w +/- y.
            auto outside = [&](int row) {
                const float projected = clip(row);
                const float sign = std::copysign(1.0f, projected);
                float extent = 0.0f;
                for (int axis = 0; axis < 3; ++axis) {
                    extent += std::abs(view[4 * axis + row] - sign * view[4 * axis + 3]) * group.Extent[axis];
                }
                return std::abs(projected) > depth + extent + margin * params.FrustumMargin[row];
            };
            if (outside(0) || outside(1)) {
                continue;
            }
            uint32_t contacts_mask = 0u;
            for (size_t index = 0; index < Contacts.size(); ++index) {
                const auto& point = Contacts[index].Position;
                if (squared(point.data()) <= point[3] * point[3]) {
                    contacts_mask |= 1u << index;
                }
            }
            const bool has_local = std::any_of(scene.Lights.begin(), scene.Lights.end(), [&](const render::Light& light) {
                const float radius = light.Position[3] + margin;
                return light.Axis[3] != 0.0f || squared(light.Position) < radius * radius;
            });
            const float lod_min = std::sqrt(squared(eye, kGrassLodHeight));
            float lod_max_sq = 0.0f;
            for (int axis = 0; axis < 3; ++axis) {
                const float far_d = std::abs(eye[axis] - center[axis]) + group.Extent[axis];
                lod_max_sq += far_d * far_d * (axis == 2 ? kGrassLodHeight * kGrassLodHeight : 1.0f);
            }
            auto& entry = visible.emplace_back();
            std::copy_n(tint_fade, 4, entry.Chunk.TintFade);
            entry.Chunk.RootOffset = draw.Roots->Offset + group.First;
            entry.Chunk.CountFlags = has_local ? kGrassLocalLights : 0u;
            entry.Chunk.ContactsMask = contacts_mask;
            entry.Chunk.OffsetMeters = offset;
            entry.Group = &group;
            entry.LodMin = lod_min;
            entry.LodMax = std::sqrt(lod_max_sq);
            entry.DistMin = std::sqrt(dist_sq);
        }
    }
    // Draw near groups first for early depth rejection.
    std::sort(visible.begin(), visible.end(), [](const CoarseGrassGroup& a, const CoarseGrassGroup& b) {
        return a.LodMin < b.LodMin;
    });
}

uint32_t Renderer::LightingState::Build_Grass_Chunks(GrassCullParams& params, const render::Lighting& scene)
{
    auto& chunks = GrassChunks;
    chunks.clear();
    chunks.reserve(GrassVisibleGroups.size() * 3);
    uint32_t total = 0u;
    auto push_chunks = [&](const VisibleGroupGpu& chunk, uint32_t offset, uint32_t count) {
        for (uint32_t done = 0u; done < count; done += kGrassChunk) {
            auto& part = chunks.emplace_back(chunk);
            part.RootOffset += offset + done;
            part.CountFlags |= std::min<uint32_t>(kGrassChunk, count - done);
        }
    };
    for (const auto& entry : GrassVisibleGroups) {
        const auto& group = *entry.Group;
        uint32_t add[kGrassBuckets] {};
        if (group.Blades) {
            if (entry.LodMin < kGrassNear + 1.0f) {
                add[kNearBlades] = group.Blades;
            }
            if (entry.LodMax >= kGrassNear - 1.0f && entry.LodMin < kGrassMiddle + 1.0f) {
                add[kMiddleBlades] = group.Blades;
            }
            if (entry.LodMax >= kGrassMiddle - 1.0f) {
                add[kDistantBlades] = entry.LodMin < kGrassThinEnd + 1.0f ? group.Blades
                    : entry.LodMin < kGrassSparseEnd + 1.0f ? group.MiddleBlades
                    : entry.LodMin < kGrassDistantEnd + 1.0f ? group.SparseBlades : group.DistantBlades;
            }
        }
        if (entry.DistMin < kGrassDetailEnd + 1.0f) {
            add[kStalkMesh] = group.Stalks;
            add[kGroundMesh] = group.Litter;
        }
        if (entry.LodMin < kGrassGroundEnd + 1.0f) {
            add[kGroundMesh] = group.Turf;
        }
        const uint32_t add_total = std::accumulate(std::begin(add), std::end(add), 0u);
        if (total + add_total > kGrassVisibleMax) {
            break;
        }
        for (int bucket = 0; bucket < kGrassBuckets; ++bucket) {
            params.BucketCap[bucket] += add[bucket];
        }
        total += add_total;
        const uint32_t blades = std::max({ add[kNearBlades], add[kMiddleBlades], add[kDistantBlades] });
        const uint32_t stalks = add[kStalkMesh];
        const uint32_t ground = add[kGroundMesh];
        if (blades == group.Blades && stalks == group.Stalks) {
            push_chunks(entry.Chunk, 0u, blades + stalks + ground);
        }
        else {
            push_chunks(entry.Chunk, 0u, blades);
            push_chunks(entry.Chunk, group.Blades, stalks);
            push_chunks(entry.Chunk, group.Blades + group.Stalks, ground);
        }
    }
    if (scene.LeafCount && total + scene.LeafCount <= kGrassVisibleMax) {
        params.Leaves = scene.Leaves;
        chunks.push_back({ { 1.0f, 1.0f, 1.0f, 1.0f }, 0u, scene.LeafCount | kGrassLeaves, 0u, 0u });
        params.BucketCap[kGroundMesh] += scene.LeafCount;
        total += scene.LeafCount;
    }
    return total;
}

void Renderer::Dispatch_Grass_Cull(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame,
                                   const host::RenderSettings& settings)
{
    auto* st = lighting_state_;
    if (!st) {
        return;
    }
    st->GrassBuckets = 0;
    const auto& scene = frame.lighting;
    const auto* matrix = ictx_.find_camera_vp(scene.Camera);
    if (!settings.lighting_grass || !matrix || !scene.Geometry || st->GrassPatches.empty()
        || !st->GrassRootArena.buffer || !st->CurHeaderSlice.buffer || !st->CurDynSlice.buffer) {
        return;
    }

    const float distance = settings.grass_distance * 100.0f;
    const auto& chunks = st->GrassChunks;
    GrassCullParams params {};
    params.ViewProj = *matrix;
    st->Cull_Grass_Groups(params, scene, distance);
    const auto total = st->Build_Grass_Chunks(params, scene);
    if (chunks.empty()) {
        return;
    }

    constexpr VkDeviceSize stride = 48; // VisibleGrassGpu
    auto& instances = st->GrassVisibleBuf[frame_index];
    if (instances.size < total * stride) {
        const auto capacity = std::clamp(total + total / 4, kGrassVisibleInit, kGrassVisibleMax);
        if (!assets_.Reserve_Buffer(instances, capacity * stride, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) {
            return;
        }
    }

    VkDrawIndexedIndirectCommand indirect[kGrassBuckets] {};
    uint32_t first_instance = 0, buckets = 0;
    for (uint32_t bucket = 0; bucket < kGrassBuckets; ++bucket) {
        const int32_t offset = static_cast<int32_t>(first_instance * kGrassVertexStride);
        const auto start = kGrassIndexStart[bucket];
        indirect[bucket] = { kGrassIndexStart[bucket + 1] - start, 0, start, offset, 0 };
        first_instance += params.BucketCap[bucket];
        if (params.BucketCap[bucket]) {
            buckets |= 1u << bucket;
        }
    }
    vkCmdUpdateBuffer(command, st->GrassIndirectBuf[frame_index].buffer, 0, sizeof(indirect), indirect);

    std::copy_n(st->Player, 4, params.Player);
    const float seconds = (st->WindTime / 30.0f) * (1.0f + 0.65f * scene.Rain);
    const auto [x, y] = scene.WindDirection;
    params.Flow[0] = x;
    params.Flow[1] = y;
    params.Flow[2] = seconds * (0.075f * x + 0.064f * y);
    params.Flow[3] = seconds * (0.075f * y - 0.064f * x);
    params.Wind[0] = Wind_Phase(st->WindTime / 30.0f, scene.Rain);
    params.Wind[1] = 1.0f / distance;
    params.Wind[2] = settings.grass_width * 0.01f;
    params.Wind[3] = (settings.grass_wind * 0.01f) * (1.0f + 0.27f * scene.Rain);
    params.Misc[0] = std::sqrt(100.0f / settings.grass_density);
    params.Misc[1] = 1.0f / Wind_Period(scene.FieldSpan);
    params.Misc[2] = scene.Rain;
    params.HasClouds = st->CurHeader.NearMeta[3] > 0.0f;
    if (settings.dof_mode != host::DofMode::Off) {
        for (size_t index = 0; index < frame.commands.size(); ++index) {
            const auto& draw = frame.commands[index];
            if (draw.kind != render::CommandKind::PostFx || frame.post_fx[draw.index].kind != PC_VK_POSTFX_DOF) {
                continue;
            }
            const auto dof = render::Build_Dof(frame, index, settings.dof_mode, scene_w_, scene_h_);
            if (dof.Strength > 0.0f) {
                params.FrustumMargin[2] = dof.FocusZ;
                params.FrustumMargin[3] = dof.FarZ;
                params.DofProj[0] = dof.ProjA;
                params.DofProj[1] = dof.ProjB;
                params.DofProj[2] = static_cast<float>(dof.Mode);
                params.DofProj[3] = dof.Strength;
                break;
            }
        }
    }

    const auto params_slice = staging_.alloc(frame_index, sizeof(params), ubo_align_);
    const VkDeviceSize group_bytes = chunks.size() * sizeof(VisibleGroupGpu);
    const auto groups_slice = staging_.alloc(frame_index, group_bytes, ssbo_align_);
    if (!params_slice.mapped || !groups_slice.mapped) {
        return;
    }
    std::memcpy(params_slice.mapped, &params, sizeof(params));
    std::memcpy(groups_slice.mapped, chunks.data(), static_cast<size_t>(group_bytes));

    auto& pipes = lighting_pipelines_;
    if (!Compute_Pipeline(pipes.CsCullGrass, SH_GRASS_CULL, pipes.Grass)) {
        return;
    }
    VkDescriptorSet cs_set = alloc_frame_set(frame_index, pipes.Grass.Set);
    if (!cs_set) {
        return;
    }
    const auto linear = assets_.linear_clamp_sampler();
    const auto trilinear = assets_.get_sampler(host::TextureFilterMode::Trilinear, 0, 0);
    const VkDescriptorBufferInfo buffers[] {
        { st->CurHeaderSlice.buffer, st->CurHeaderSlice.offset, sizeof(LightingHeader) },
        { st->CurDynSlice.buffer, st->CurDynSlice.offset, sizeof(LightingDynamic) },
        { params_slice.buffer, params_slice.offset, sizeof(GrassCullParams) },
        st->GrassRootArena.Descriptor(),
        { groups_slice.buffer, groups_slice.offset, group_bytes },
        instances.Descriptor(),
        st->GrassIndirectBuf[frame_index].Descriptor()
    };
    const VkDescriptorImageInfo images[] {
        { trilinear, st->Wind, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lighting_pipelines_.ShadowSampler, st->SunStaticDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lighting_pipelines_.ShadowSampler, st->SunDynamicDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeLumaSH.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeChromaZ.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeAO.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { trilinear, st->CurCloudView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->CelRampLut.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    };
    pipes.Grass.Write(ctx_.device(), cs_set, buffers, images);

    VkMemoryBarrier pre_cs { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT };
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &pre_cs, 0, nullptr, 0, nullptr);

    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipes.CsCullGrass);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipes.Grass.Pipeline, 0, 1, &cs_set, 0, nullptr);
    vkCmdDispatch(command, static_cast<uint32_t>(chunks.size()), 1, 1);

    VkMemoryBarrier post_cs { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT,
        VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT };
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &post_cs, 0, nullptr, 0, nullptr);
    st->GrassBuckets = buckets;
}

void Renderer::Draw_Grass(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame,
                          const host::RenderSettings& settings, TargetPass pass_kind, uint32_t& draws)
{
    const auto* st = lighting_state_;
    const auto* matrix = ictx_.find_camera_vp(frame.lighting.Camera);
    const auto& scene = frame.lighting;
    const bool air = settings.lighting_dust && scene.Player[3] > 0.0f && !scene.Stream;
    if (!st || !matrix || !st->GrassIbo.buffer || (!st->GrassBuckets && !air)) {
        return;
    }

    auto bind = [&](VkDescriptorBufferInfo info) {
        VkDescriptorSet draw_set = alloc_frame_set(frame_index, set_layout_grass_draw_);
        if (!draw_set) {
            return false;
        }
        const auto header = Lighting_Header_Buffer();
        const auto linear = assets_.linear_clamp_sampler();
        const auto shadow = lighting_pipelines_.ShadowSampler;
        const auto clouds = assets_.get_sampler(host::TextureFilterMode::Trilinear, 0, 0);
        const VkDescriptorImageInfo images[] {
            { shadow, st->SunStaticDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { shadow, st->SunDynamicDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { clouds, st->CurCloudView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { linear, st->ShaftVol3D.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { linear, st->ProbeLumaSH.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { clouds, st->Wind, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { clouds, assets_.Brushes(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
        };
        VkWriteDescriptorSet writes[2 + std::size(images)] {
            { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, draw_set, 0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &info },
            { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, draw_set, 1, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &header }
        };
        Write_Images(draw_set, writes, images, std::size(images), 2);
        vkUpdateDescriptorSets(ctx_.device(), std::size(writes), writes, 0, nullptr);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_grass_draw_, 0, 1, &draw_set, 0, nullptr);
        return true;
    };

    const auto& hdr = st->CurHeader;
    GrassDrawPush push {};
    push.ViewProj = *matrix;
    std::copy_n(hdr.Eye, 3, push.EyeWidth);
    push.EyeWidth[3] = settings.grass_width * 0.0114f;
    std::copy_n(hdr.Sun, 3, push.SunSpacing);
    push.SunSpacing[3] = std::sqrt(100.0f / settings.grass_density);
    float fog_lin[3] { std::max(0.0f, hdr.SceneFogColor[0]), std::max(0.0f, hdr.SceneFogColor[1]), std::max(0.0f, hdr.SceneFogColor[2]) };
    if (hdr.FogParams[0] > 0.5f && hdr.SkyZenith[3] > 0.01f && hdr.Eye[3] < 0.5f) {
        const float fog_lum = Luminance(fog_lin);
        if (fog_lum > 0.002f) {
            const float sky_h[3] { std::max(0.0f, hdr.SkyHorizon[0]), std::max(0.0f, hdr.SkyHorizon[1]), std::max(0.0f, hdr.SkyHorizon[2]) };
            const float sky_lum = std::max(Luminance(sky_h), 0.002f);
            const float t = std::clamp((fog_lum - 0.002f) / 0.020f, 0.0f, 1.0f);
            const float blend = 0.06f * (1.0f - hdr.Eye[3]) * t * t * (3.0f - 2.0f * t);
            for (int ch = 0; ch < 3; ++ch) {
                const float sky_m = std::clamp(sky_h[ch] * (fog_lum / sky_lum), 0.0f, 1.0f);
                fog_lin[ch] += (sky_m - fog_lin[ch]) * blend;
            }
        }
    }
    for (int ch = 0; ch < 3; ++ch) {
        const float lin = fog_lin[ch];
        push.FogColorMisc[ch] = passes_[pass_kind].Hdr ? lin : (lin <= 0.0031308f ? 12.92f * lin : 1.055f * std::pow(lin, 1.0f / 2.4f) - 0.055f);
    }
    const auto& view = *matrix;
    const float projection = std::sqrt(view[1] * view[1] + view[5] * view[5] + view[9] * view[9]);
    push.FogColorMisc[3] = 2.0f / std::max(projection * scene_h_, 1.0f);
    push.LightDirViewport[0] = hdr.Direction[0];
    push.LightDirViewport[1] = hdr.Direction[1];
    push.LightDirViewport[2] = 0.5f * static_cast<float>(scene_w_);
    push.LightDirViewport[3] = 0.5f * static_cast<float>(scene_h_);

    const VkRect2D scissor { {}, { scene_w_, scene_h_ } };
    vkCmdSetScissor(command, 0, 1, &scissor);
    vkCmdBindIndexBuffer(command, st->GrassIbo.buffer, 0, VK_INDEX_TYPE_UINT16);
    const auto& visible = st->GrassVisibleBuf[frame_index];
    if (st->GrassBuckets && bind(visible.Descriptor())) {
        vkCmdPushConstants(command, pl_grass_draw_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        const VkBuffer ind_buf = st->GrassIndirectBuf[frame_index].buffer;
        for (uint32_t bucket = 0; bucket < kGrassBuckets; ++bucket) {
            if (!(st->GrassBuckets & (1u << bucket))) {
                continue;
            }
            const uint32_t features = DrawFeature::Grass | (bucket << kGrassBucketShift);
            if (auto pipeline = Get_Draw_Pipeline(DrawType::StaticMesh, 0, true, true, features, pass_kind)) {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                vkCmdDrawIndexedIndirect(command, ind_buf, bucket * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
                ++draws;
            }
        }
    }
    if (air) {
        const auto data = staging_.alloc(frame_index, render::Lighting::kParticleLimit * sizeof(render::AirParticle), ssbo_align_);
        if (!data.mapped) {
            return;
        }
        const float breeze = settings.grass_wind * 0.01f * (1.0f - 0.7f * scene.Shelter);
        const auto count = scene.Air_Particles(static_cast<render::AirParticle*>(data.mapped), hdr.Eye, st->WindTime, breeze);
        if (!bind({ data.buffer, data.offset, std::max(1u, count) * sizeof(render::AirParticle) })) {
            return;
        }
        for (int channel = 0; channel < 3; ++channel) {
            push.SunSpacing[channel] = st->ShaftsVisible && st->ShaftVolValid ? st->GodrayColor[channel] : 0.0f;
        }
        push.SunSpacing[3] = st->WindTime / 30.0f;
        push.FogColorMisc[0] = scene.WindDirection[0] * breeze;
        push.FogColorMisc[1] = scene.WindDirection[1] * breeze;
        push.FogColorMisc[2] = Wind_Period(scene.FieldSpan);
        push.FogColorMisc[3] = hdr.SkyZenith[3] > 0.0f ? std::clamp(hdr.SkyZenith[1] * 8.0f, 0.0f, 1.0f) : 0.62f;
        const int field = scene.FieldType;
        const auto kind = field == 0 || field == 1 ? AirKind::Ash
                        : field == 2 || field == 3 ? AirKind::Sand
                        : field == 5 || field == 6 ? AirKind::Snow
                        : field == 9 ? AirKind::Spores : AirKind::Dust;
        push.LightDirViewport[0] = static_cast<float>(kind);
        push.LightDirViewport[1] = scene.Rain;
        push.EyeWidth[3] = projection;
        vkCmdPushConstants(command, pl_grass_draw_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        const uint32_t features = DrawFeature::Grass | (kGrassAir << kGrassBucketShift);
        if (auto pipeline = Get_Draw_Pipeline(DrawType::StaticMesh, 1, true, false, features, pass_kind)) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            const bool wet = scene.Rain > 0.0f || kind == AirKind::Snow;
            const bool dense = scene.Shelter > 0.0f || field == 8 || field == 9;
            const bool sparse = field < 0 && !dense;
            const uint32_t first = wet ? kGrassMotes * 2 / 3 : dense ? 0 : sparse ? kGrassMotes / 2 : kGrassMotes / 6;
            vkCmdDrawIndexed(command, 6, kGrassMotes - first + count, 0, 0, first);
            ++draws;
        }
    }
}

bool Renderer::Lighting_Suppresses_Stencils() const
{
    return lighting_state_ && lighting_state_->SuppressStencils;
}

void Renderer::Lighting_Actor_Rim_Params(const render::RenderFrame& frame, float out_dir[4], float out_color[4]) const
{
    std::fill_n(out_dir, 4, 0.0f);
    std::fill_n(out_color, 4, 0.0f);
    if (!lighting_state_) {
        return;
    }
    const auto& hdr = lighting_state_->CurHeader;
    const auto* camera = frame.find_camera(frame.lighting.Camera);
    float scale_x = 1.0f;
    float scale_y = -1.0f;
    if (camera) {
        const auto& vs = camera->view_screen;
        scale_x = vs[0] / std::max(1.0f, camera->screen_w);
        scale_y = vs[5] / std::max(1.0f, camera->screen_h);
    }

    const auto& view = ictx_.lighting_view;
    const float sx = view[0] * hdr.Direction[0] + view[4] * hdr.Direction[1] + view[8] * hdr.Direction[2];
    const float sy = view[1] * hdr.Direction[0] + view[5] * hdr.Direction[1] + view[9] * hdr.Direction[2];
    const float sz = view[2] * hdr.Direction[0] + view[6] * hdr.Direction[1] + view[10] * hdr.Direction[2];
    float dx = sx * scale_x;
    float dy = sy * scale_y;
    const float len = std::hypot(dx, dy);
    if (len > 1e-4f) {
        dx /= len;
        dy /= len;
    }
    else {
        dx = 0.0f;
        dy = -1.0f;
    }
    const float rim_px = std::max(1.0f, scene_h_ / 540.0f);
    out_dir[0] = dx * rim_px;
    out_dir[1] = dy * rim_px;

    const float shelter = hdr.Eye[3];
    if (Peak(hdr.Sun) > 0.02f && shelter < 0.90f) {
        const float backlit = 0.16f + 0.84f * std::clamp((sz + 0.86f) * 0.68f, 0.0f, 1.0f);
        out_dir[2] = (1.0f - 0.65f * shelter) * backlit * 0.80f;
    }
    out_dir[3] = 0.72f;

    for (int channel = 0; channel < 3; ++channel) {
        out_color[channel] = std::max(hdr.Sun[channel], 0.0f) * 1.15f + std::max(hdr.SkyHorizon[channel], 0.0f) * 0.15f;
    }
    if (const float peak = Peak(out_color); peak > 2.2f) {
        for (int channel = 0; channel < 3; ++channel) {
            out_color[channel] *= 2.2f / peak;
        }
    }
    out_color[3] = std::clamp(std::round(scene_h_ / 1080.0f), 1.0f, 2.0f);
}

VkDescriptorBufferInfo Renderer::Lighting_Header_Buffer() const
{
    if (!lighting_state_ || !lighting_state_->CurHeaderSlice.buffer) {
        return {};
    }
    return { lighting_state_->CurHeaderSlice.buffer, lighting_state_->CurHeaderSlice.offset, sizeof(LightingHeader) };
}

static bool Shafts_In_View(const LightingHeader& hdr)
{
    // Reject only when the entire view frustum faces away from the sun.
    const auto& inverse = hdr.InvViewProj;
    float projection[4] {};
    for (int column = 0; column < 4; ++column) {
        const auto* point = &inverse[column * 4];
        for (int axis = 0; axis < 3; ++axis) {
            projection[column] += hdr.Direction[axis] * (point[axis] - hdr.Eye[axis] * point[3]);
        }
    }
    const float min_w = inverse[15] - std::abs(inverse[3]) - std::abs(inverse[7]) + std::min(inverse[11], inverse[11] * kShaftMinDepth);
    const float farthest = projection[3] + std::abs(projection[0]) + std::abs(projection[1]) + std::max(projection[2], projection[2] * kShaftMinDepth);
    return min_w <= 1e-6f || farthest > 0.0f;
}

Renderer::MeshLighting Renderer::Mesh_Lighting(const void* key) const
{
    const auto found = mesh_tags_.find(key);
    return found == mesh_tags_.end() ? MeshLighting{} : found->second;
}

uint32_t Renderer::Lookup_Mesh_Lighting_Tags(uint32_t packed, const void* instance_id, const CachedSkinnedMesh* skinned, const float* world_pos, bool toon) const
{
    const uint32_t tags = packed & 0xffffu;
    if (toon && (tags & MeshFlag::Actor)) {
        return !skinned || skinned->HasHeadBounds ? packed : packed & 0x00ffffffu;
    }
    if (!lighting_state_ || (!skinned && !(tags & MeshFlag::FaceHead))) {
        return tags;
    }
    uint32_t actor_id = 0;
    if (skinned && instance_id) {
        if (auto it = lighting_state_->ActorIdMap.find(instance_id); it != lighting_state_->ActorIdMap.end()) {
            actor_id = it->second;
        }
    }
    if (!actor_id) {
        float best_sq = 185.0f * 185.0f;
        for (size_t index = 0; index < lighting_state_->Actors.size(); ++index) {
            const float* root = lighting_state_->Actors[index].Center;
            const float dx = world_pos[0] - root[0];
            const float dy = world_pos[1] - root[1];
            const float dz = world_pos[2] + (skinned ? 70.0f : 0.0f) - root[2];
            const float distance_squared = dx * dx + dy * dy + dz * dz;
            if (distance_squared < best_sq) {
                best_sq = distance_squared;
                actor_id = static_cast<uint32_t>(index + 1);
            }
        }
    }
    return tags | (actor_id << 16);
}

bool Renderer::Get_Scene_Fog(float out_params[4], uint32_t& out_color) const
{
    if (!lighting_state_ || lighting_state_->CurHeader.SceneFogColor[3] == 0.0f) {
        return false;
    }
    std::copy_n(lighting_state_->CurHeader.SceneFogParams, 4, out_params);
    out_color = lighting_state_->SceneFogColorPacked;
    return true;
}

void Renderer::Reorient_Stencil_Shadow(
    const render::RenderFrame& frame, const render::Mat4& world, float light_normal[4], float shadow_vector[4], int& shadow_alpha
) const
{
    if (!lighting_state_ || frame.lighting.Lights.empty()) {
        return;
    }
    // Point stencil shadows away from the strongest nearby local light.
    const float actor_pos[3] = { world[12], world[13], world[14] + 60.0f };
    float best_power = 0.0f;
    float best_dir[3] = {};
    for (const auto& light : frame.lighting.Lights) {
        if (light.Axis[3] > 0.0f) {
            continue;
        }
        const float dx = actor_pos[0] - light.Position[0];
        const float dy = actor_pos[1] - light.Position[1];
        const float dz = actor_pos[2] - light.Position[2];
        const float dist_sq = dx * dx + dy * dy + dz * dz;
        const float radius = std::max(light.Position[3], 100.0f);
        if (dist_sq >= radius * radius || dist_sq < 16.0f) {
            continue;
        }
        const float lum = Luminance(light.Color);
        const float distance = std::sqrt(dist_sq);
        const float atten = 1.0f - distance / radius;
        const float power = lum * atten * atten;
        if (power > best_power) {
            best_power = power;
            const float inv_d = 1.0f / distance;
            best_dir[0] = dx * inv_d;
            best_dir[1] = dy * inv_d;
            best_dir[2] = std::min(dz * inv_d, -0.45f);
        }
    }
    if (best_power > 0.02f) {
        render::Normalize(best_dir, 0.0f);
        const float length = std::clamp(render::Length3(shadow_vector), 200.0f, 650.0f);
        for (int axis = 0; axis < 3; ++axis) {
            const float* basis = &world[4 * axis];
            const float squared = render::Dot3(basis, basis);
            const float inverse = squared > 1e-6f ? 1.0f / std::sqrt(squared) : 1.0f;
            const float local_dir = render::Dot3(basis, best_dir) * inverse;
            shadow_vector[axis] = local_dir * length;
            light_normal[axis] = -local_dir;
        }
        shadow_alpha = std::clamp(static_cast<int>(shadow_alpha * std::clamp(0.45f + best_power * 1.4f, 0.35f, 1.0f)), 16, 80);
    }
}

std::vector<uint8_t>& Renderer::LightingState::Store_Bake(const CacheHeader& header, uint32_t max_surfels)
{
    auto entry = std::find_if(BakeLru.begin(), BakeLru.end(), [&](const BakeLruEntry& item) {
        return item.Header.SceneKey == header.SceneKey && item.Header.GeomHash == header.GeomHash && item.MaxSurfels == max_surfels;
    });
    if (entry != BakeLru.end()) {
        std::rotate(entry, entry + 1, BakeLru.end());
    }
    else if (BakeLru.size() == kBakeLruSlots) {
        std::rotate(BakeLru.begin(), BakeLru.begin() + 1, BakeLru.end());
    }
    else {
        BakeLru.emplace_back();
    }
    auto& result = BakeLru.back();
    result.Header = header;
    result.MaxSurfels = max_surfels;
    result.Blob.resize(Cache_Bytes(header));
    return result.Blob;
}

// The newest bake is always last, including disk hits.
bool Renderer::LightingState::Load_Bake(bool allow_disk)
{
    const uint32_t max_surfels = GiQuality * kSurfelsPerLevel;
    auto matches = [&](const CacheHeader& header) {
        return header.Magic == kCacheMagic && header.Version == kCacheVersion && header.SceneKey == LastSceneKey && header.GeomHash == StaticGeomHash
            && header.DepthPairs == (GiQuality >= 2 ? DepthPairs : 0) && header.SurfelCount && header.SurfelCount <= max_surfels && header.ProbeCount <= kProbeCount
            && !std::memcmp(header.Origin, CurHeader.Origin, sizeof(header.Origin));
    };
    for (auto entry = BakeLru.end(); entry != BakeLru.begin();) {
        --entry;
        if (entry->MaxSurfels == max_surfels && matches(entry->Header)) {
            std::rotate(entry, entry + 1, BakeLru.end());
            return true;
        }
    }
    if (!allow_disk) {
        return false;
    }
    const auto path = Lighting_Cache_Path(LastSceneKey, StaticGeomHash, max_surfels);
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file(ps2::open_file(path, "rb"), &std::fclose);
    CacheHeader saved;
    if (!file || std::fread(&saved, sizeof(saved), 1, file.get()) != 1 || !matches(saved)) {
        return false;
    }
    auto& blob = Store_Bake(saved, max_surfels);
    if (std::fread(blob.data(), blob.size(), 1, file.get()) != 1) {
        BakeLru.pop_back();
        return false;
    }
    return true;
}

void Renderer::LightingState::Save_Readback(VmaAllocator allocator, uint32_t frame_index)
{
    auto& slot = Readbacks[frame_index];
    // The frame slot fence covers this readback.
    if (!slot.Size) {
        return;
    }
    vmaInvalidateAllocation(allocator, slot.Buf.alloc, 0, slot.Size);
    auto& blob = Store_Bake(slot.Header, slot.MaxSurfels);
    std::memcpy(blob.data(), slot.Mapped, slot.Size);
    if (!slot.Path.empty()) {
        render::Write_Lighting_Cache(slot.Path, &slot.Header, sizeof(slot.Header), blob.data(), blob.size());
    }
    slot.Size = 0;
}

void Renderer::LightingState::Merge_Grass_Spans()
{
    if (GrassFreeList.size() < 2) {
        return;
    }
    std::sort(GrassFreeList.begin(), GrassFreeList.end(), [](const GrassSpan& a, const GrassSpan& b) { return a.Offset < b.Offset; });
    size_t out = 0u;
    for (size_t idx = 1u; idx < GrassFreeList.size(); ++idx) {
        if (GrassFreeList[out].Offset + GrassFreeList[out].Count == GrassFreeList[idx].Offset) {
            GrassFreeList[out].Count += GrassFreeList[idx].Count;
        }
        else {
            GrassFreeList[++out] = GrassFreeList[idx];
        }
    }
    GrassFreeList.resize(out + 1u);
}

bool Renderer::LightingState::Alloc_Grass_Span(uint32_t count, GrassSpan& out)
{
    for (auto it = GrassFreeList.begin(); it != GrassFreeList.end(); ++it) {
        if (it->Count >= count) {
            out = { it->Offset, count };
            if (it->Count == count) {
                GrassFreeList.erase(it);
            }
            else {
                it->Offset += count;
                it->Count -= count;
            }
            return true;
        }
    }
    return false;
}

void Renderer::LightingState::Update_Geometry(Renderer& renderer, VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene)
{
    Geometry = scene.Geometry;
    const auto& geometry = Scene_Geometry(scene);
    std::fill_n(GeometryMin, 3, 1e30f);
    std::fill_n(GeometryMax, 3, -1e30f);
    auto include = [&](const float* low, const float* high) {
        for (int axis = 0; axis < 3; ++axis) {
            GeometryMin[axis] = std::min(GeometryMin[axis], low[axis]);
            GeometryMax[axis] = std::max(GeometryMax[axis], high[axis]);
        }
    };
    if (scene.Is_Field() && scene.FieldSpan > 0.0f && !geometry.Ranges.empty()) {
        // Scrolling fields use the captured mesh signatures and have no disk bake.
        SurfaceHash = render::kHashSeed;
        for (const auto& range : geometry.Ranges) {
            if (range.VertCount) {
                include(range.Min, range.Max);
                SurfaceHash = render::Hash_Bytes(SurfaceHash ^ range.Signature, range.World.data(), sizeof(range.World));
            }
        }
    }
    else {
        for (const auto& vertex : geometry.Vertices) {
            include(vertex.Position, vertex.Position);
        }
        SurfaceHash = render::Hash_Bytes(render::kHashSeed, geometry.Vertices.data(), geometry.Vertices.size() * sizeof(render::SurfaceVertex));
    }

    Surfaces.clear();
    GrassDraws.clear();
    std::vector<const render::GrassBatch*> pending;
    uint32_t remaining = 0;
    for (const auto& range : geometry.Ranges) {
        if (!range.MeshKey) {
            continue;
        }
        auto& ground = Surfaces[range.MeshKey];
        const auto* batch = range.Grass.get();
        if (!batch || batch->Roots.empty()) {
            continue;
        }
        // Several field tiles can share a batch. Regrouping the roots changes its ID.
        auto& span = GrassPatches[batch->BatchId];
        if (!span.Active && !span.Count) {
            pending.push_back(batch);
            remaining += static_cast<uint32_t>(batch->Roots.size());
        }
        span.Active = true;
        GrassDraws.push_back({ &range, &ground, &span });
    }
    for (auto entry = GrassPatches.begin(); entry != GrassPatches.end();) {
        auto& span = entry->second;
        if (span.Active) {
            span.Active = false;
            ++entry;
        }
        else {
            if (span.Count) {
                GrassFreeList.push_back(span);
            }
            entry = GrassPatches.erase(entry);
        }
    }
    if (!pending.empty()) {
        Upload_Grass(renderer, command, frame_index, pending, remaining);
    }
}

void Renderer::LightingState::Upload_Grass(
    Renderer& renderer, VkCommandBuffer command, uint32_t frame_index, const std::vector<const render::GrassBatch*>& pending, uint32_t remaining
)
{
    const auto slice = renderer.staging_.alloc(frame_index, remaining * sizeof(render::GrassRoot), 16);
    if (!slice.mapped) {
        return;
    }
    if (GrassRootArena.buffer) {
        // Finish culling and prior uploads before reusing or copying roots.
        VkBufferMemoryBarrier reuse { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, GrassRootArena.buffer, 0, VK_WHOLE_SIZE };
        vkCmdPipelineBarrier(
            command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &reuse, 0, nullptr
        );
        Merge_Grass_Spans();
    }

    auto grow_arena = [&] {
        const auto capacity = static_cast<uint32_t>(GrassRootArena.size / sizeof(render::GrassRoot));
        const uint32_t needed = capacity + remaining;
        const uint32_t raw_cap = std::max(kGrassArenaInitRoots, needed + needed / 4u);
        const uint32_t new_cap = (raw_cap + 4095u) & ~4095u;
        GpuBuffer new_buf {};
        constexpr VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (!new_buf.Create(renderer.ctx_.allocator(), new_cap * sizeof(render::GrassRoot), usage)) {
            return false;
        }
        if (GrassRootArena.buffer) {
            VkBufferCopy cp { 0, 0, GrassRootArena.size };
            vkCmdCopyBuffer(command, GrassRootArena.buffer, new_buf.buffer, 1, &cp);
            renderer.assets_.retire_buffer(GrassRootArena);
            VkMemoryBarrier bar { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT };
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &bar, 0, nullptr, 0, nullptr);
        }
        GrassFreeList.push_back({ capacity, new_cap - capacity });
        Merge_Grass_Spans();
        GrassRootArena = new_buf;
        return true;
    };

    // Stage once, then copy into the final arena after any growth.
    std::vector<VkBufferCopy> copies;
    copies.reserve(pending.size());
    VkDeviceSize offset = 0;
    for (const auto* batch : pending) {
        const uint32_t count = static_cast<uint32_t>(batch->Roots.size());
        auto& span = GrassPatches.at(batch->BatchId);
        if (!Alloc_Grass_Span(count, span) && (!grow_arena() || !Alloc_Grass_Span(count, span))) {
            break;
        }
        remaining -= count;
        const VkDeviceSize bytes = count * sizeof(render::GrassRoot);
        const VkDeviceSize destination = span.Offset * sizeof(render::GrassRoot);
        std::memcpy(static_cast<uint8_t*>(slice.mapped) + offset, batch->Roots.data(), bytes);
        if (!copies.empty() && copies.back().dstOffset + copies.back().size == destination) {
            copies.back().size += bytes;
        }
        else {
            copies.push_back({ slice.offset + offset, destination, bytes });
        }
        offset += bytes;
    }
    if (!copies.empty()) {
        vkCmdCopyBuffer(command, slice.buffer, GrassRootArena.buffer, static_cast<uint32_t>(copies.size()), copies.data());
    }
}

void Renderer::LightingState::Set_Sun(const render::Lighting& scene, uint32_t shadow_quality)
{
    auto& hdr = CurHeader;
    const float shelter = scene.Stream ? std::max(scene.Shelter, AutoRoofShelter) : scene.Shelter;
    const float power = hdr.Sun[0] + hdr.Sun[1] + hdr.Sun[2];
    const bool active = shadow_quality && shelter < 0.99f && power > 1e-4f && Geometry && !Geometry->Vertices.empty();
    hdr.Eye[3] = shelter;
    hdr.Direction[3] = hdr.FillDirection[3] = active ? 1.0f : 0.0f;
    SuppressStencils = active && shadow_quality >= 2;
}

void Renderer::LightingState::Set_View(const render::Lighting& scene, const render::InterpContext& view, uint32_t shadow_quality)
{
    auto& hdr = CurHeader;
    const bool field = scene.Is_Field();
    const bool has_geometry = Geometry && !Geometry->Vertices.empty();
    float center[3] { scene.Center[0], scene.Center[1], scene.Center[2] };
    float spacing = scene.Spacing;
    if (!spacing && has_geometry) {
        for (int axis = 0; axis < 3; ++axis) {
            center[axis] = 0.5f * (GeometryMin[axis] + GeometryMax[axis]);
            spacing = std::max(spacing, (GeometryMax[axis] - GeometryMin[axis]) / static_cast<float>((axis == 2 ? kProbeZ : kProbeX) - 2));
        }
    }
    // Snap the probe grid in world space.
    const float probe_spacing = field ? spacing * 2.0f : std::max(100.0f, std::ceil((spacing * (56.0f / static_cast<float>(kProbeX))) / 25.0f) * 25.0f);
    float sun_radius = std::max(spacing > 0.0f ? spacing * 32.0f : probe_spacing * 18.0f, 1200.0f);
    if (has_geometry) {
        float extent[3];
        for (int axis = 0; axis < 3; ++axis) {
            extent[axis] = std::max(std::fabs(GeometryMax[axis] - center[axis]), std::fabs(center[axis] - GeometryMin[axis]));
        }
        sun_radius = std::clamp(render::Length3(extent) + 250.0f, 900.0f, sun_radius);
    }

    hdr.InvViewProj = view.inverse_view_projection;

    const auto& view_mat = view.lighting_view;
    const float forward[3] { view_mat[2], view_mat[6], view_mat[10] };
    for (int axis = 0; axis < 3; ++axis) {
        const auto* col = &view_mat[4 * axis];
        hdr.Eye[axis] = -render::Dot3(col, &view_mat[12]);
        center[axis] = std::round(center[axis] / probe_spacing) * probe_spacing;
        hdr.Center[axis] = center[axis];
        hdr.Origin[axis] = center[axis] - probe_spacing * static_cast<float>(axis == 2 ? kProbeZ : kProbeX) * 0.5f;
        hdr.Sun[axis] = scene.Sun[axis];
        hdr.FillColor[axis] = scene.FillColor[axis];
    }
    render::Srgb_To_Linear(scene.Sun, hdr.SunLinear);
    render::Srgb_To_Linear(scene.Ambient, hdr.Ambient);
    std::copy_n(scene.Player, 4, Player);
    WindTime = scene.WindTime;
    if (field) {
        std::copy_n(scene.Field, 4, hdr.Field);
    }
    const auto* previous = view.enabled && view.prev_frame && view.prev_frame->lighting.SceneKey == scene.SceneKey && !view.is_camera_cut(scene.Camera)
        ? &view.prev_frame->lighting : nullptr;
    if (previous) {
        WindTime += (previous->WindTime - WindTime) * (1.0f - view.alpha);
        if (Player[3] && previous->Player[3]) {
            for (int axis = 0; axis < 3; ++axis) {
                Player[axis] += Field_Delta(previous->Player[axis] - Player[axis], axis < 2 ? scene.FieldSpan : 0.0f) * (1.0f - view.alpha);
            }
        }
        if (field) {
            for (int axis = 0; axis < 2; ++axis) {
                hdr.Field[axis] += Field_Delta(previous->Field[axis] - hdr.Field[axis], scene.FieldSpan) * (1.0f - view.alpha);
            }
        }
    }
    Update_Tracks(scene, previous, view.alpha);
    Normalize_Direction(hdr.CamForward, forward);
    Normalize_Direction(hdr.Direction, scene.Direction);
    Normalize_Direction(hdr.FillDirection, scene.FillDirection);

    // Whole cycles survive field wrap.
    const auto* sun = hdr.Direction;
    const float horizontal = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1]);
    const auto periodic = [&](float rate) {
        return scene.FieldSpan > 0.0f ? std::round(rate * scene.FieldSpan) / scene.FieldSpan : rate;
    };
    // Project the cast direction onto the three receiver planes.
    const auto hatch = [&](float* axis, float along, float up) {
        const float length = std::sqrt(along * along + up * up);
        const float rate = 1.0f / 330.0f;
        axis[0] = periodic(length > 0.001f ? along * rate / length : 0.0f);
        axis[1] = periodic(length > 0.001f ? up * rate / length : rate);
    };
    hatch(hdr.HatchAxis[0], sun[0], sun[1]);
    hatch(hdr.HatchAxis[1], sun[1], sun[2]);
    hatch(hdr.HatchAxis[2], sun[0], sun[2]);
    if (sun[2] > 0.12f && horizontal > 0.001f) {
        const float x = -sun[1] / horizontal;
        const float y = sun[0] / horizontal;
        auto plane = [&](float* axis, float across, float down) {
            axis[0] = periodic((across * x + down * y * sun[2]) / kStrokeSpacing);
            axis[1] = periodic((across * y - down * x * sun[2]) / kStrokeSpacing);
            axis[2] = -(axis[0] * sun[0] + axis[1] * sun[1]) / sun[2];
            axis[3] = render::Dot3(hdr.Eye, axis);
        };
        plane(hdr.StrokePlanes[0], 0.58f, 0.82f);
        plane(hdr.StrokePlanes[1], -0.82f, 0.58f);
    }

    if (scene.SceneKey != LastSceneKey || !has_geometry) {
        AutoRoofShelter = 0.0f;
    }
    if (!has_geometry) {
        StaticVertCount = 0;
        UploadedCasterHash = 0;
        SurfelCount = 0;
        StaticBakeValid = false;
        ProbesValid = false;
    }
    Set_Sun(scene, shadow_quality);
    hdr.Origin[3] = probe_spacing;
    hdr.Center[3] = sun_radius;
    hdr.Sun[3] = 1.0f / static_cast<float>(SunStaticDepth.width);
    hdr.FillColor[3] = 1.0f / static_cast<float>(SunDynamicDepth.width);

    float z_min = -sun_radius * 2.0f;
    float z_max = sun_radius * 2.0f;
    if (has_geometry) {
        z_min = z_max = 0.0f;
        for (int axis = 0; axis < 3; ++axis) {
            const float low = -GeometryMin[axis] * hdr.Direction[axis];
            const float high = -GeometryMax[axis] * hdr.Direction[axis];
            z_min += std::min(low, high);
            z_max += std::max(low, high);
        }
        z_min -= 450.0f;
        z_max += 650.0f;
    }
    const float static_z_span = std::max(z_max - z_min, 64.0f);
    hdr.CamForward[3] = static_z_span;
    hdr.SunStaticView = Build_Ortho_Light(hdr.Direction, center, sun_radius, z_min, z_max, SunStaticDepth.width);

    constexpr float near_radii[] = { 720.0f, 720.0f, 900.0f, 1050.0f, 1200.0f };
    const float near_radius = near_radii[shadow_quality];
    auto& near_center = hdr.DynamicBounds;
    for (int axis = 0; axis < 3; ++axis) {
        near_center[axis] = hdr.Eye[axis] + hdr.CamForward[axis] * (near_radius * (axis == 2 ? 0.15f : 0.25f));
    }
    // Only the near cascade contains actors. Keep the player inside its full-strength region.
    if (Player[3] && SuppressStencils) {
        const float distance = std::hypot(near_center[0] - Player[0], near_center[1] - Player[1], near_center[2] - Player[2]);
        const float limit = near_radius * 0.60f;
        if (distance > limit) {
            for (int axis = 0; axis < 3; ++axis) {
                near_center[axis] = Player[axis] + (near_center[axis] - Player[axis]) * (limit / distance);
            }
        }
    }
    near_center[3] = near_radius;
    const float near_z_center = -render::Dot3(near_center, hdr.Direction);
    // Include distant casters between the sun and the near cascade, quantized to 64 cm to prevent Z-shimmer.
    const float caster_max = std::max(near_z_center + near_radius + 450.0f, std::min(z_max, near_z_center + 1600.0f));
    const float near_min = std::floor(std::min(z_min, near_z_center - 1600.0f) / 64.0f) * 64.0f;
    const float near_max = std::ceil(std::max(near_min + 64.0f, caster_max) / 64.0f) * 64.0f;
    hdr.NearMeta[0] = std::max(near_max - near_min, 64.0f);
    hdr.SunDynamicView = Build_Ortho_Light(hdr.Direction, near_center, near_radius, near_min, near_max, SunDynamicDepth.width);
}

void Renderer::LightingState::Set_Fog(const render::RenderFrame& frame)
{
    auto& hdr = CurHeader;
    auto capture = [&](const auto& meshes) {
        for (const auto& mesh : meshes) {
            if (mesh.head >= 0 || mesh.camera_id != frame.lighting.Camera || !mesh.mat.Uses_Fog() || mesh.mat.fb_sample) {
                continue;
            }
            std::copy_n(mesh.fog, 4, hdr.SceneFogParams);
            SceneFogColorPacked = mesh.fog_color;
            render::Unpack_Linear_RGB(mesh.fog_color, hdr.SceneFogColor);
            hdr.SceneFogColor[3] = 1.0f;
            return true;
        }
        return false;
    };
    hdr.NearMeta[1] = capture(frame.static_meshes) || capture(frame.skinned_meshes)
        ? std::clamp(std::fabs(hdr.SceneFogParams[3]) * (2.0f / 255.0f), 0.00020f, 0.00042f)
        : 0.00026f;
}

void Renderer::LightingState::Set_Sky(AssetCache& assets, const render::Lighting& scene, const host::RenderSettings& settings)
{
    auto& hdr = CurHeader;
    float sky_tex_bright[3] {};
    float sky_tex_avg[3] {};
    float bright_weight = 0.0f;
    float average_weight = 0.0f;
    for (const auto& entry : KnownSkyTextures) {
        const auto* tex = assets.find_texture(entry.second);
        if (!tex) {
            continue;
        }
        const float saturation = Saturation(tex->BrightRgb);
        const float bright_luma = Luminance(tex->BrightRgb);
        const float average_luma = Luminance(tex->AvgRgb);
        if (bright_luma > 1e-4f) {
            const float w = bright_luma * (0.35f + 2.0f * saturation * saturation);
            for (int ch = 0; ch < 3; ++ch) {
                sky_tex_bright[ch] += tex->BrightRgb[ch] * w;
            }
            bright_weight += w;
        }
        if (average_luma > 1e-4f) {
            for (int ch = 0; ch < 3; ++ch) {
                sky_tex_avg[ch] += tex->AvgRgb[ch];
            }
            average_weight += 1.0f;
        }
    }
    const bool has_sky_tex = bright_weight > 1e-4f && average_weight > 0.5f;
    if (has_sky_tex) {
        for (int ch = 0; ch < 3; ++ch) {
            sky_tex_bright[ch] /= bright_weight;
            sky_tex_avg[ch] /= average_weight;
        }
    }

    if (scene.Sky.Weight > 1e-4f) {
        const float inv_w = 1.0f / scene.Sky.Weight;
        for (int coeff = 0; coeff < 4; ++coeff) {
            const float scale = coeff == 0 ? inv_w : (inv_w * 1.6f);
            hdr.SkyShR[coeff] = scene.Sky.ShR[coeff] * scale;
            hdr.SkyShG[coeff] = scene.Sky.ShG[coeff] * scale;
            hdr.SkyShB[coeff] = scene.Sky.ShB[coeff] * scale;
        }
        const float inv_z = scene.Sky.ZenithWeight > 1e-4f ? 1.0f / scene.Sky.ZenithWeight : 0.0f;
        const float inv_h = scene.Sky.HorizonWeight > 1e-4f ? 1.0f / scene.Sky.HorizonWeight : 0.0f;
        const float sky_dc[3] = { hdr.SkyShR[0], hdr.SkyShG[0], hdr.SkyShB[0] };
        for (int ch = 0; ch < 3; ++ch) {
            hdr.SkyZenith[ch] = inv_z > 0.0f ? scene.Sky.Zenith[ch] * inv_z : sky_dc[ch];
            hdr.SkyHorizon[ch] = inv_h > 0.0f ? scene.Sky.Horizon[ch] * inv_h : hdr.SkyZenith[ch];
        }
        hdr.SkyZenith[3] = 1.0f;
    }
    float* channels[] = { hdr.SkyShR, hdr.SkyShG, hdr.SkyShB };
    if (has_sky_tex && (hdr.SkyZenith[3] < 0.5f || Saturation(hdr.SkyHorizon) < 0.08f)) {
        for (int channel = 0; channel < 3; ++channel) {
            channels[channel][0] = sky_tex_avg[channel];
            std::fill_n(channels[channel] + 1, 3, 0.0f);
            hdr.SkyZenith[channel] = sky_tex_avg[channel];
            hdr.SkyHorizon[channel] = sky_tex_bright[channel];
        }
        hdr.SkyZenith[3] = 1.0f;
    }
    // Precompute the sky terms that don't depend on the surface normal.
    for (int channel = 0; channel < 3; ++channel) {
        auto* sh = channels[channel];
        const float length = render::Length3(sh + 1);
        const float dc = std::max(sh[0], 0.0f);
        const float ratio = length > 1e-6f && dc > 1e-6f ? std::min(length / dc, 1.0f) : 0.0f;
        hdr.SkyBase[channel] = dc * (1.0f - ratio) / (1.0f + ratio);
        hdr.SkyPower[channel] = 1.0f + 2.0f * ratio;
        sh[0] = 4.0f * dc * ratio;
        for (int axis = 1; axis < 4; ++axis) {
            sh[axis] *= 0.5f / std::max(length, 1e-6f);
        }
    }
    hdr.SkyHorizon[3] = scene.FloorZ;

    if (hdr.SkyZenith[3] == 0.0f || (settings.lighting_fog == host::LightingQuality::Off && settings.lighting_godrays == host::LightingQuality::Off)) {
        return;
    }
    // Combine the horizon and upper sky in eight azimuth sectors.
    const float texture_saturation = has_sky_tex ? Saturation(sky_tex_bright) : 0.0f;
    for (int az = 0; az < 8; ++az) {
        auto& color = hdr.SkyAzimuth[az];
        float weight = 0.0f;
        for (int row = 0; row < 2; ++row) {
            const int index = row * 8 + az;
            if (scene.Sky.DirWeight[index] <= 1e-4f) {
                continue;
            }
            const float scale = row == 0 ? 0.70f : 0.30f;
            for (int channel = 0; channel < 3; ++channel) {
                color[channel] += (scene.Sky.DirRgb[index][channel] / scene.Sky.DirWeight[index]) * scale;
            }
            weight += scale;
        }
        if (weight > 0.0f) {
            for (int channel = 0; channel < 3; ++channel) {
                color[channel] /= weight;
            }
        }
        else {
            std::copy_n(has_sky_tex ? sky_tex_bright : hdr.SkyHorizon, 3, color);
        }
        if (has_sky_tex) {
            const float saturation = Saturation(color);
            const float blend = texture_saturation > saturation + 0.06f ? 0.78f : (saturation > 0.14f ? 0.50f : 0.85f);
            for (int channel = 0; channel < 3; ++channel) {
                color[channel] = sky_tex_bright[channel] * blend + color[channel] * (1.0f - blend);
            }
        }
        color[3] = 1.0f;
    }
}

void Renderer::LightingState::Set_Godray_Color()
{
    const auto& hdr = CurHeader;
    const bool has_sky = hdr.SkyZenith[3] > 0.0f;
    const bool has_fog = hdr.SceneFogColor[3] > 0.0f;
    const auto& sun_lin = hdr.SunLinear;
    float sky_sun[3] {};
    float sky_sun_w = 0.0f;
    if (has_sky) {
        for (int az = 0; az < 8; ++az) {
            const float a = (static_cast<float>(az) + 0.5f) * (6.2831853f / 8.0f) - 3.14159265f;
            const float align = std::cos(a) * hdr.Direction[0] + std::sin(a) * hdr.Direction[1];
            const float w = std::pow(std::max(align, 0.0f), 3.0f) + 0.02f;
            for (int ch = 0; ch < 3; ++ch) {
                sky_sun[ch] += hdr.SkyAzimuth[az][ch] * w;
            }
            sky_sun_w += w;
        }
        for (int ch = 0; ch < 3; ++ch) {
            sky_sun[ch] /= std::max(sky_sun_w, 1e-4f);
        }
    }
    const float sun_peak = Peak(sun_lin);
    const float sky_peak = Peak(sky_sun);
    float medium_col[3] = { 1.0f, 1.0f, 1.0f };
    if (has_sky && sky_peak > 1e-3f) {
        for (int ch = 0; ch < 3; ++ch) {
            medium_col[ch] = sky_sun[ch] / sky_peak;
        }
    }
    const float fog_lum = has_fog ? Luminance(hdr.SceneFogColor) : 0.20f;
    if (has_fog && hdr.Eye[3] < 0.85f) {
        const float fp = Peak(hdr.SceneFogColor);
        const float f_chroma = Saturation(hdr.SceneFogColor);
        if (fp > 0.02f) {
            const float fog_w = (has_sky && sky_peak > 1e-3f) ? (0.08f + 0.14f * f_chroma) : 0.70f;
            for (int ch = 0; ch < 3; ++ch) {
                const float fn = hdr.SceneFogColor[ch] / fp;
                medium_col[ch] = medium_col[ch] * (1.0f - fog_w) + fn * fog_w;
            }
        }
    }
    float final_ray[3] {};
    const float inv_sun = 1.0f / std::max(sun_peak, 0.15f);
    for (int ch = 0; ch < 3; ++ch) {
        const float sun_n = sun_lin[ch] * inv_sun;
        final_ray[ch] = medium_col[ch] * (0.40f + 0.60f * sun_n);
    }
    const float ray_luma = Luminance(final_ray);
    for (int ch = 0; ch < 3; ++ch) {
        final_ray[ch] = std::max(0.0f, ray_luma + (final_ray[ch] - ray_luma) * 1.28f);
    }
    const float final_peak = Peak(final_ray);
    const float light_lum = std::max(sun_peak, sky_peak * 0.85f);
    const float fog_energy = has_fog
        ? (0.16f + 0.84f * std::clamp((fog_lum - 0.004f) / 0.065f, 0.0f, 1.0f))
        : 1.0f;
    const float ray_power = std::clamp(light_lum * fog_energy, 0.08f, 1.05f);
    for (int ch = 0; ch < 3; ++ch) {
        GodrayColor[ch] = (final_peak > 1e-4f ? (final_ray[ch] / final_peak) : 1.0f) * ray_power;
    }
}

uint32_t Renderer::LightingState::Set_Lights(LightingDynamic& dyn, const render::Lighting& scene, uint32_t shadow_quality, uint64_t& lights_hash)
{
    auto& hdr = CurHeader;
    for (size_t index = 0; index < Contacts.size(); ++index) {
        const auto& contact = Contacts[index];
        std::copy_n(contact.Position.begin(), 4, dyn.GrassContacts[index]);
        const float age = (WindTime - contact.Tick) / kRecoveryTicks;
        dyn.GrassStrength[index] = 1.0f - age * age * (3.0f - 2.0f * age);
    }
    // Keep tile accumulation and radiosity independent of camera-ranked shadow slots.
    const uint32_t light_count = static_cast<uint32_t>(std::min<size_t>(scene.Lights.size(), kMaxLights));
    hdr.Ambient[3] = static_cast<float>(light_count);
    const uint32_t max_local_slots = shadow_quality >= 3 ? kMaxLocalShadows : shadow_quality == 2 ? 2u : 0u;
    auto power = [&](uint32_t index) {
        const auto& source = scene.Lights[index];
        const auto* color = source.Color;
        const float dx = source.Position[0] - hdr.Eye[0];
        const float dy = source.Position[1] - hdr.Eye[1];
        const float dz = source.Position[2] - hdr.Eye[2];
        return Luminance(color) / (1.0f + (dx * dx + dy * dy + dz * dz) / (1800.0f * 1800.0f));
    };
    std::vector<uint32_t> selected;
    if (scene.Lights.size() > kMaxLights) {
        selected.resize(scene.Lights.size());
        std::iota(selected.begin(), selected.end(), 0u);
        std::partial_sort(selected.begin(), selected.begin() + kMaxLights, selected.end(), [&](uint32_t left, uint32_t right) {
            return power(left) > power(right);
        });
        std::sort(selected.begin(), selected.begin() + kMaxLights);
    }
    // Fit the masks to the lights. A single probe cell can span an entire cutscene.
    float maximum[3] {};
    bool bounded = false;
    bool few_point_lights = light_count <= 6;
    std::array<std::pair<float, uint32_t>, kMaxLocalShadows + 1> ranked {};
    for (uint32_t destination = 0; destination < light_count; ++destination) {
        const uint32_t source = selected.empty() ? destination : selected[destination];
        const auto& src = scene.Lights[source];
        auto& dst = dyn.Lights[destination];
        dst = src;
        dst.Cone[3] = -1.0f;
        if (src.Axis[3] != 0.0f) {
            few_point_lights = false;
            continue;
        }
        if (max_local_slots && src.Position[3] >= 180.0f) {
            auto score = std::make_pair(power(source), destination);
            for (auto& candidate : ranked) {
                if (score.first > candidate.first) {
                    std::swap(score, candidate);
                }
            }
        }

        for (int axis = 0; axis < 3; ++axis) {
            const float low = src.Position[axis] - src.Position[3];
            const float high = src.Position[axis] + src.Position[3];
            hdr.LightMin[axis] = bounded ? std::min(hdr.LightMin[axis], low) : low;
            maximum[axis] = bounded ? std::max(maximum[axis], high) : high;
        }
        bounded = true;
    }
    hdr.LightScale[3] = few_point_lights ? 1.0f : 0.0f;

    for (int axis = 0; axis < 3; ++axis) {
        const float scale = static_cast<float>(kLightSlices) / std::max(maximum[axis] - hdr.LightMin[axis], 1.0f);
        hdr.LightScale[axis] = scale;
        auto slice = [&](float value) {
            const float offset = (value - hdr.LightMin[axis]) * scale;
            return static_cast<int>(std::clamp(offset, 0.0f, static_cast<float>(kLightSlices - 1)));
        };
        for (uint32_t index = 0; index < light_count; ++index) {
            const auto& light = dyn.Lights[index];
            const float radius = light.Position[3] + 0.125f;
            const bool point = light.Axis[3] == 0.0f;
            const int first = point ? slice(light.Position[axis] - radius) : 0;
            const int last = point ? slice(light.Position[axis] + radius) : kLightSlices - 1;
            for (int bin = first; bin <= last; ++bin) {
                dyn.LightMasks[axis * kLightSlices + bin][index / 32] |= 1u << (index % 32);
            }
        }
    }

    lights_hash = render::Hash_Bytes(render::kHashSeed, dyn.Lights, light_count * sizeof(LightGpu));
    uint32_t active_local_shadows = 0;
    const float cutoff = ranked[max_local_slots].first;
    while (active_local_shadows < max_local_slots && ranked[active_local_shadows].first > cutoff) {
        const uint32_t slot = active_local_shadows++;
        const auto [score, index] = ranked[slot];
        auto& light = dyn.Lights[index];
        light.Cone[2] = std::min(1.0f, 6.0f * (score - cutoff) / score);
        light.Cone[3] = static_cast<float>(slot);
        std::copy_n(light.Position, 4, hdr.LocalShadowPos[slot]);
        hdr.LocalShadowParams[slot][0] = 1.0f / static_cast<float>(LocalShadowAtlas.width);
        hdr.LocalShadowParams[slot][1] = 1.0f / static_cast<float>(LocalShadowAtlas.height);
        hdr.LocalShadowParams[slot][2] = static_cast<float>(LocalFaceSize);
        hdr.LocalShadowParams[slot][3] = 24.0f;
    }
    return active_local_shadows;
}

// Fit limb capsules to shadow meshes.
// Group adjacent shadow parts for self-occlusion rejection.
uint32_t Renderer::LightingState::Cluster_Actor(const float center[3])
{
    size_t index = 0;
    for (; index < Actors.size(); ++index) {
        const auto& actor = Actors[index];
        const float dx = center[0] - actor.Center[0];
        const float dy = center[1] - actor.Center[1];
        if (dx * dx + dy * dy < 165.0f * 165.0f && center[2] >= actor.Bounds.Low[2] - 260.0f && center[2] <= actor.Bounds.High[2] + 260.0f) {
            break;
        }
    }
    if (index == Actors.size()) {
        Actors.emplace_back();
    }
    auto& actor = Actors[index];
    auto& bounds = actor.Bounds;
    render::Expand_Bounds(bounds.Low, bounds.High, center);
    for (int axis = 0; axis < 3; ++axis) {
        actor.Center[axis] = 0.5f * (bounds.Low[axis] + bounds.High[axis]);
    }
    return static_cast<uint32_t>(index + 1);
}

void Renderer::LightingState::Gather_Capsules(LightingDynamic& dyn, AssetCache& assets, const render::RenderFrame& frame, const render::InterpContext& context)
{
    auto& hdr = CurHeader;
    const float tile_span = hdr.Origin[3] * static_cast<float>(kProbeX) / static_cast<float>(kCapsuleTiles);
    uint32_t count = 0;

    for (const auto& part : frame.shadow_volumes) {
        if (part.camera_id != frame.lighting.Camera || part.shadow_alpha <= 0) {
            continue;
        }
        const auto* mesh = assets.get_shadow_mesh(part);
        if (!mesh || !mesh->HasCapsule) {
            continue;
        }
        const auto world = render::Object_Matrix(context, context.prev_shadow, part);
        const float scale_sum = render::Length3(&world[0]) + render::Length3(&world[4]) + render::Length3(&world[8]);
        const float avg_scale = scale_sum * part.vertex_scale * (1.0f / 3.0f);
        if (!(mesh->LocalTrace * avg_scale * avg_scale > 4.0f)) {
            continue;
        }

        float center[3] {};
        float axis_v[3] {};
        for (int axis = 0; axis < 3; ++axis) {
            center[axis] = world[12 + axis] + part.vertex_scale * (
                world[axis] * mesh->LocalCenter[0] + world[axis + 4] * mesh->LocalCenter[1] + world[axis + 8] * mesh->LocalCenter[2]
            );
            axis_v[axis] = part.vertex_scale * (
                world[axis] * mesh->LocalAxis[0] + world[axis + 4] * mesh->LocalAxis[1] + world[axis + 8] * mesh->LocalAxis[2]
            );
        }
        const float axis_scale = render::Length3(axis_v);
        render::Normalize_Or_Up(axis_v);
        const float perp_scale = std::max(0.0f, 1.5f * avg_scale - 0.5f * axis_scale);
        const float radius = std::clamp(mesh->LocalPerpRms * perp_scale * 1.15f, 8.0f, 65.0f);
        const float half_seg = std::max(0.0f, mesh->LocalHalfSpan * axis_scale - radius * 0.5f);
        const float mid_t = mesh->LocalMidT * axis_scale;

        const uint32_t actor_id = Cluster_Actor(center);
        if (part.instance_id) {
            ActorIdMap[part.instance_id] = actor_id;
        }

        auto& cap = dyn.Capsules[count];
        for (int axis = 0; axis < 3; ++axis) {
            cap.PointA[axis] = center[axis] + axis_v[axis] * (mid_t - half_seg);
            cap.PointB[axis] = center[axis] + axis_v[axis] * (mid_t + half_seg);
        }
        cap.Radius = radius;
        cap.Actor = actor_id;

        auto tile_idx = [&](int axis, float sign) {
            const float end = sign < 0.0f ? std::min(cap.PointA[axis], cap.PointB[axis]) : std::max(cap.PointA[axis], cap.PointB[axis]);
            return static_cast<int>(std::floor((end + sign * kCapsuleReach * radius - hdr.Origin[axis]) / tile_span));
        };
        const int left = std::max(0, tile_idx(0, -1.0f));
        const int right = std::min(kCapsuleTiles - 1, tile_idx(0, 1.0f));
        const int top = std::max(0, tile_idx(1, -1.0f));
        const int bottom = std::min(kCapsuleTiles - 1, tile_idx(1, 1.0f));
        if (left <= right && top <= bottom) {
            const uint32_t word = count / 32u;
            const uint32_t bit = 1u << (count % 32u);
            for (int column = left; column <= right; ++column) {
                dyn.CapsuleMasks[column][word] |= bit;
            }
            for (int row = top; row <= bottom; ++row) {
                dyn.CapsuleMasks[kCapsuleTiles + row][word] |= bit;
            }
            if (++count == kMaxCapsules) {
                break;
            }
        }
    }

    hdr.QualityParams[3] = static_cast<float>(count);
}

// The dome follows the player. Keep its casting layer aligned with the world-space shadow.
void Renderer::Set_Cloud_Offset(DrawUniforms& draw, const render::Lighting& scene, const render::Mat4& world) const
{
    const auto& header = lighting_state_->CurHeader;
    if (header.NearMeta[3] <= 0.0f) {
        return;
    }
    const float x = world[12] - scene.CloudOrigin[0];
    const float y = world[13] - scene.CloudOrigin[1];
    for (int axis = 0; axis < 2; ++axis) {
        const auto& row = scene.CloudProjection[axis];
        const float scroll = header.CloudProjection[axis][3] - row[3];
        draw.Material.Offset[axis] = scroll + row[0] * x + row[1] * y;
    }
}

VkImageView Renderer::Update_Lighting_Textures(const render::RenderFrame& frame, uint32_t shadow_quality)
{
    auto* st = lighting_state_;
    auto& hdr = st->CurHeader;
    const auto& scene = frame.lighting;
    if (st->CutoutSceneKey != scene.SceneKey || (scene.SceneKey == 0 && st->CutoutCamera != scene.Camera)) {
        st->CutoutSceneKey = scene.SceneKey;
        st->CutoutCamera = scene.Camera;
        st->KnownCutoutMeshes.clear();
        st->KnownDynamicMeshes.clear();
        st->KnownSkyTextures.clear();
        st->UploadedCasterHash = 0;
    }

    for (const auto& draw : st->GrassDraws) {
        draw.Surface->Fade = scene.Is_Field() ? 0.0f : 1.0f;
    }
    VkImageView cloud = assets_.white_texture().view;
    // Retain sky texture colors when the dome leaves the frustum.
    for (size_t index = 0; index < frame.static_meshes.size(); ++index) {
        const auto& m = frame.static_meshes[index];
        if (m.head >= 0 || m.camera_id != scene.Camera || !m.mesh_key || !m.mat.Textured() || m.mat.fb_sample || !static_tex_[index]) {
            continue;
        }
        if (!st->GrassPatches.empty()) {
            if (auto ground = st->Surfaces.find(m.mesh_key); ground != st->Surfaces.end()) {
                ground->second.Fade = m.mat.transparency;
                if (m.mat.decoded_tex && m.mat.decoded_tex->rgba_shared) {
                    static_tex_[index]->Sample_Colors(m.mat);
                    std::copy_n(static_tex_[index]->AvgRgb, 3, ground->second.Color);
                }
                else {
                    ground->second.Color[0] = -1.0f;
                }
            }
        }
        if (m.mesh_key == scene.Cloud && shadow_quality && hdr.Direction[2] > 0.0f) {
            const auto* layer = static_tex_[index];
            cloud = layer->view;
            std::memcpy(hdr.CloudProjection, scene.CloudProjection, sizeof(hdr.CloudProjection));
            hdr.CloudProjection[0][3] += m.mat.uv_offset[0];
            hdr.CloudProjection[1][3] += scene.CloudScroll;
            if (ictx_.enabled && ictx_.prev_frame && ictx_.prev_frame->lighting.Cloud == scene.Cloud && ictx_.prev_frame->lighting.SceneKey == scene.SceneKey) {
                const float delta = scene.CloudScroll - ictx_.prev_frame->lighting.CloudScroll;
                hdr.CloudProjection[1][3] -= (delta - std::round(delta)) * (1.0f - ictx_.alpha);
            }
            hdr.NearMeta[2] = layer->MinAlpha / 255.0f;
            hdr.NearMeta[3] = m.mat.transparency * std::min(8.0f, 320.0f / std::max(1, layer->MaxAlpha - layer->MinAlpha));
        }
        if (!(Mesh_Lighting(m.mesh_key).Flags & MeshFlag::Sky)) {
            continue;
        }
        const auto* tex = static_tex_[index];
        if (tex->content_hash && tex->width && tex->height) {
            tex->Sample_Colors(m.mat);
            st->KnownSkyTextures[m.mesh_key] = { tex->content_hash, tex->width, tex->height };
        }
    }
    return cloud;
}

bool Renderer::Update_Shadow_Casters(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, bool bake)
{
    auto* st = lighting_state_;
    const auto& scene = frame.lighting;
    // Remember off-camera material bindings across camera turns.
    auto& moving = st->MovingCasters;
    moving.clear();
    for (const auto& caster : scene.DynamicCasters) {
        if (caster.MeshKey) {
            moving.try_emplace(caster.MeshKey);
        }
    }
    for (size_t index = 0; index < frame.static_meshes.size(); ++index) {
        const auto& m = frame.static_meshes[index];
        if (m.head >= 0 || m.camera_id != scene.Camera || m.dynamic_verts || !m.mesh_key || !Casts_Shadow(m.mat)) {
            continue;
        }
        const auto* tex = static_tex_[index];
        const TextureKey key = tex && tex->width && tex->height ? TextureKey { tex->content_hash, tex->width, tex->height } : TextureKey {};
        if (key.content_hash && tex->MinAlpha < 120 && m.mat.Textured() && st->Surfaces.count(m.mesh_key)) {
            st->KnownCutoutMeshes.insert_or_assign(m.mesh_key, LightingState::CasterMaterial { { m.mat, m.model_type, true }, key });
        }
        else if (moving.count(m.mesh_key)) {
            const bool cutout = key.content_hash && Shadow_Cutout(m.mat, tex, m.model_type & 0x201u);
            st->KnownDynamicMeshes.insert_or_assign(m.mesh_key, LightingState::CasterMaterial { { m.mat, m.model_type, cutout }, cutout ? key : TextureKey {} });
        }
    }

    // Resolve once for all cascades and cube faces.
    auto resolve = [&](const void* key, const LightingState::CasterMaterial& source) {
        const auto* mesh = assets_.find_static_mesh(key);
        const auto* texture = mesh && source.Key.content_hash ? assets_.find_texture(source.Key) : nullptr;
        return LightingState::Caster { mesh, &source.Material, texture };
    };
    for (auto& [key, caster] : moving) {
        const auto found = st->KnownDynamicMeshes.find(key);
        if (found != st->KnownDynamicMeshes.end()) {
            const auto& info = found->second;
            caster = resolve(key, info);
            if (!caster.Mesh || !caster.Mesh->vertex_count || (info.Key.content_hash && !caster.Cutout)) {
                caster.Material = nullptr;
            }
        }
    }
    uint64_t caster_hash = st->SurfaceHash;
    st->ActiveCutouts.clear();
    for (const auto& [key, info] : st->KnownCutoutMeshes) {
        if (st->Surfaces.count(key)) {
            const auto caster = resolve(key, info);
            if (caster.Cutout) {
                st->ActiveCutouts.emplace(key, caster);
                caster_hash ^= render::Hash_Bytes(info.Key.content_hash, &key, sizeof(key));
            }
        }
    }
    const auto& geometry = Scene_Geometry(scene);
    const bool upload = caster_hash != st->UploadedCasterHash;
    if (geometry.Vertices.empty() || (!upload && !bake)) {
        return true;
    }
    // Static geometry and GI uploads overwrite buffers shared across frames.
    constexpr auto stages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto writes = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    VkMemoryBarrier reuse { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, writes, writes };
    vkCmdPipelineBarrier(command, stages | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, stages, 0, 1, &reuse, 0, nullptr, 0, nullptr);
    if (!upload) {
        return true;
    }

    auto vertices = staging_.alloc(frame_index, geometry.Vertices.size() * 3 * sizeof(float), 16);
    if (!vertices.mapped) {
        return false;
    }
    float* position = static_cast<float*>(vertices.mapped);
    auto append_range = [&](uint32_t first, uint32_t count) {
        const size_t end = std::min<size_t>(static_cast<size_t>(first) + count, geometry.Vertices.size());
        for (size_t index = first; index < end; ++index) {
            position = std::copy_n(geometry.Vertices[index].Position, 3, position);
        }
    };
    if (st->ActiveCutouts.empty()) {
        append_range(0, static_cast<uint32_t>(geometry.Vertices.size()));
    }
    else {
        uint32_t first = 0;
        for (const auto& range : geometry.Ranges) {
            if (st->ActiveCutouts.count(range.MeshKey)) {
                append_range(first, range.FirstVert - first);
                first = range.FirstVert + range.VertCount;
            }
        }
        append_range(first, static_cast<uint32_t>(geometry.Vertices.size()));
    }
    const size_t upload_count = (position - static_cast<float*>(vertices.mapped)) / 3;
    const size_t upload_bytes = upload_count * 3 * sizeof(float);
    if (upload_bytes > 0) {
        if (!assets_.Reserve_Buffer(st->StaticVertBuf, upload_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT)) {
            return false;
        }
        VkBufferCopy vcopy { vertices.offset, 0, upload_bytes };
        vkCmdCopyBuffer(command, vertices.buffer, st->StaticVertBuf.buffer, 1, &vcopy);
        VkBufferMemoryBarrier vb { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, st->StaticVertBuf.buffer, 0, upload_bytes };
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 0, nullptr, 1, &vb, 0, nullptr);
    }
    st->StaticVertCount = static_cast<uint32_t>(upload_count);
    st->UploadedCasterHash = caster_hash;
    st->StaticSunValid = false;
    st->ShaftVolValid = false;
    return true;
}

void Renderer::Begin_Shadow(VkCommandBuffer command, const RenderTarget& target)
{
    transition_image(
        command, target.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        kLightingReaders, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
    );
    VkClearValue clear {};
    clear.depthStencil.depth = 1.0f;
    VkRenderPassBeginInfo pass { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, lighting_pipelines_.DepthPass, target.framebuffer,
        { {}, { target.width, target.height } }, 1, &clear };
    vkCmdBeginRenderPass(command, &pass, VK_SUBPASS_CONTENTS_INLINE);
}

void Renderer::End_Shadow(VkCommandBuffer command, const RenderTarget& target)
{
    vkCmdEndRenderPass(command);
    transition_image(
        command, target.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, kLightingReaders, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT
    );
}

struct Renderer::ShadowView {
    const render::Mat4& Projection;
    const float* Center = nullptr;
    const float* Axis = nullptr;

    bool Local() const
    {
        return Center && !Axis;
    }

    // Near sunlight uses a cylinder. Local lights use a sphere.
    bool Inside(const float* position, float radius) const
    {
        float delta[3] { position[0] - Center[0], position[1] - Center[1], position[2] - Center[2] };
        if (Axis) {
            const float along = render::Dot3(delta, Axis);
            for (int axis = 0; axis < 3; ++axis) {
                delta[axis] -= along * Axis[axis];
            }
        }
        return render::Dot3(delta, delta) <= radius * radius;
    }

    bool Intersects(const render::SurfaceRange& range) const
    {
        return !Center || !range.Bounds[3] || Inside(range.Bounds, range.Bounds[3] + (Axis ? Center[3] + 450.0f : Center[3]));
    }

    bool Contains(const render::Mat4& world) const
    {
        return !Center || Inside(&world[12], Axis ? Center[3] + 450.0f : std::max(Center[3], 120.0f) + 220.0f);
    }
};

void Renderer::Draw_Shadow_World(VkCommandBuffer command, const ShadowView& view, const render::SceneGeometry& geometry)
{
    const auto* st = lighting_state_;
    const auto& projection = view.Projection;
    if (!st->StaticVertCount || !Shadow_Pipeline(lighting_pipelines_.SunStaticPipe, SH_SUN_STATIC, false)) {
        return;
    }

    float planes[6][4];
    if (view.Local()) {
        for (int index = 0; index < 6; ++index) {
            auto& plane = planes[index];
            const int row = index / 2;
            const float sign = (index & 1) ? -1.0f : 1.0f;
            for (int column = 0; column < 4; ++column) {
                const float value = projection[column * 4 + row];
                plane[column] = index == 4 ? value : projection[column * 4 + 3] + sign * value;
            }
            const float length = render::Length3(plane);
            const float scale = length > 1e-6f ? 1.0f / length : 0.0f;
            for (float& value : plane) {
                value *= scale;
            }
        }
    }
    auto visible = [&](const render::SurfaceRange& range) {
        if (!view.Intersects(range)) {
            return false;
        }
        if (view.Local() && range.Bounds[3]) {
            for (const auto& plane : planes) {
                if (render::Dot3(plane, range.Bounds) + plane[3] < -range.Bounds[3]) {
                    return false;
                }
            }
        }
        return true;
    };
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, lighting_pipelines_.SunStaticPipe);
    vkCmdPushConstants(command, lighting_pipelines_.PlSunStatic, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(projection), projection.data());
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command, 0, 1, &st->StaticVertBuf.buffer, &offset);
    uint32_t first = 0;
    if (view.Center) {
        uint32_t skipped = 0;
        for (const auto& range : geometry.Ranges) {
            if (st->ActiveCutouts.count(range.MeshKey)) {
                skipped += range.VertCount;
            }
            else if (!visible(range)) {
                const uint32_t end = range.FirstVert - skipped;
                if (end > first) {
                    vkCmdDraw(command, end - first, 1, first, 0);
                }
                first = end + range.VertCount;
            }
        }
    }
    if (first < st->StaticVertCount) {
        vkCmdDraw(command, st->StaticVertCount - first, 1, first, 0);
    }
}

void Renderer::Draw_Shadow_Casters(
    VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings, const ShadowView& view
)
{
    const auto* st = lighting_state_;
    const auto& scene = frame.lighting;
    const auto& geometry = Scene_Geometry(scene);
    const auto& light_vp = view.Projection;
    const bool field = scene.Is_Field();
    const bool use_cutout = static_cast<uint32_t>(settings.lighting_shadows) >= 2;
    const bool draw_dynamic = view.Local() || (view.Axis && use_cutout);
    const bool draw_static_cutouts = !view.Axis || use_cutout;
    VkPipeline active = VK_NULL_HANDLE;
    auto bind_caster = [&](const render::Mat4& mvp, const ShadowMaterial& material, const CachedTexture* cutout,
                           const CachedSkinnedMesh* skinned = nullptr, const StagingSlice& bones = {}, VkDeviceSize bone_bytes = 0) {
        DrawUniforms uniforms {};
        uniforms.Mvp = mvp;
        uniforms.Material = material.Uniforms;
        auto& pipes = lighting_pipelines_;
        auto& pipeline = skinned ? (cutout ? pipes.SunSkinnedCutoutPipe : pipes.SunSkinnedPipe) : (cutout ? pipes.SunCutoutPipe : pipes.SunDynamicPipe);
        if (!pipeline && !Shadow_Pipeline(pipeline, skinned ? SH_SUN_SKINNED : SH_SUN_DYNAMIC, cutout != nullptr)) {
            return false;
        }
        if (pipeline != active) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            active = pipeline;
        }
        if (!Bind_Mesh(command, frame_index, uniforms, {}, skinned, bones, bone_bytes)) {
            return false;
        }
        if (cutout) {
            const auto sampler = assets_.get_sampler(settings.texture_filter, material.Clamp, material.Tex1);
            const auto texture = get_tex_set(frame_index, cutout->view, sampler);
            if (!texture) {
                return false;
            }
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_mesh_, 1, 1, &texture, 0, nullptr);
        }
        return true;
    };

    if (draw_dynamic) {
        for (size_t index = 0; index < frame.skinned_meshes.size(); ++index) {
            const auto& sk = frame.skinned_meshes[index];
            if (sk.head >= 0 || sk.camera_id != scene.Camera || !Casts_Shadow(sk.mat) || (Mesh_Lighting(sk.mesh_key).Flags & MeshFlag::FogOnly)) {
                continue;
            }
            const CachedSkinnedMesh* cm = resolved_skinned_[index];
            if (!cm || !cm->index_count) {
                continue;
            }
            const auto world = render::Object_Matrix(ictx_, ictx_.prev_skinned, sk);
            if (!view.Contains(world)) {
                continue;
            }
            const auto bslice = Stage_Bones(frame_index, frame, index);
            const VkDeviceSize bbytes = std::max(sk.bone_count, 1u) * sizeof(render::Mat4);
            if (!bslice.mapped) {
                continue;
            }
            const bool cutout = use_cutout && Shadow_Cutout(sk.mat, skinned_tex_[index], true);
            if (!bind_caster(render::mul_mat4(light_vp, world), { sk.mat, 0, cutout }, cutout ? skinned_tex_[index] : nullptr, cm, bslice, bbytes)) {
                continue;
            }
            vkCmdBindIndexBuffer(command, cm->ibo.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(command, cm->index_count, 1, 0, 0, 0);
        }
    }

    auto draw_mesh = [&](const CachedStaticMesh* mesh, const render::Mat4& world, const ShadowMaterial& material, const CachedTexture* cutout) {
        const float clip_padding = view.Local() ? 1.0f : 0.001f;
        const auto mvp = render::mul_mat4(light_vp, world);
        if (!mesh || !mesh->vertex_count || Outside_View(mvp, *mesh, clip_padding)) {
            return;
        }
        if (!bind_caster(mvp, material, cutout)) {
            return;
        }
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(command, 0, 1, &mesh->vbo.buffer, &offset);
        vkCmdDraw(command, mesh->vertex_count, 1, 0, 0);
    };

    if (draw_static_cutouts && !st->ActiveCutouts.empty()) {
        for (const auto& range : geometry.Ranges) {
            if (const auto found = st->ActiveCutouts.find(range.MeshKey); found != st->ActiveCutouts.end() && view.Intersects(range)) {
                const auto& caster = found->second;
                draw_mesh(caster.Mesh, range.World, *caster.Material, caster.Cutout);
            }
        }
    }

    // Low keeps character stencils but still draws moving field props.
    const bool draw_moving = draw_dynamic || (field && view.Axis);
    if (draw_moving) {
        for (const auto& entry : scene.DynamicCasters) {
            const auto found = st->MovingCasters.find(entry.MeshKey);
            if (found != st->MovingCasters.end() && found->second.Material && view.Contains(entry.World)) {
                const auto& caster = found->second;
                draw_mesh(caster.Mesh, entry.World, *caster.Material, caster.Cutout);
            }
        }
    }


    // Visible casters missing from the scene capture.
    for (size_t index = 0; index < frame.static_meshes.size(); ++index) {
        const auto& m = frame.static_meshes[index];
        if (m.head >= 0 || m.camera_id != scene.Camera || m.dynamic_verts || !Casts_Shadow(m.mat) || scene.Is_Backdrop(m.mesh_key) || st->ActiveCutouts.count(m.mesh_key)) {
            continue;
        }
        if (draw_moving) {
            const auto found = st->MovingCasters.find(m.mesh_key);
            if (found != st->MovingCasters.end() && found->second.Material) {
                continue;
            }
        }
        const uint32_t tags = Mesh_Lighting(m.mesh_key).Flags;
        if (tags & MeshFlag::FogOnly) {
            continue;
        }
        const bool is_dynamic = (tags & (MeshFlag::Dynamic | MeshFlag::Banner)) != 0u || (m.model_type & 1u) != 0u;
        const bool is_static_cutout = draw_static_cutouts && !is_dynamic && m.mat.Textured() && static_tex_[index] && static_tex_[index]->MinAlpha < 120;
        if (!is_static_cutout && !(draw_dynamic && is_dynamic)) {
            continue;
        }
        const CachedStaticMesh* cm = resolved_static_[index];
        if (!cm || !cm->vertex_count) {
            continue;
        }
        const auto world = render::Object_Matrix(ictx_, ictx_.prev_static, m);
        if ((!is_static_cutout || (field && scene.Field[2] > 9600.0f)) && !view.Contains(world)) {
            continue;
        }
        const bool cutout = is_static_cutout || (use_cutout && Shadow_Cutout(m.mat, static_tex_[index], (m.model_type & 0x201u) || cm->UniformAlpha == 128));
        draw_mesh(cm, world, { m.mat, m.model_type, cutout }, cutout ? static_tex_[index] : nullptr);
    }
}

void Renderer::Draw_Lighting_Shadows(
    VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings, uint32_t shadow_count
)
{
    auto* st = lighting_state_;
    const auto& hdr = st->CurHeader;
    const auto& scene = frame.lighting;
    const auto& geometry = Scene_Geometry(scene);
    const uint32_t shadow_quality = static_cast<uint32_t>(settings.lighting_shadows);
    const ShadowView near_view { hdr.SunDynamicView, hdr.DynamicBounds, hdr.Direction };
    const bool field = scene.Is_Field();
    auto draw_cascade = [&](const RenderTarget& target, const ShadowView& view) {
        VkRect2D bounds { {}, { target.width, target.height } };
        Begin_Shadow(command, target);
        VkViewport viewport { 0, 0, static_cast<float>(target.width), static_cast<float>(target.height), 0.0f, 1.0f };
        vkCmdSetViewport(command, 0, 1, &viewport);
        vkCmdSetScissor(command, 0, 1, &bounds);
        if (!view.Axis || shadow_quality >= 2) {
            Draw_Shadow_World(command, view, geometry);
        }
        Draw_Shadow_Casters(command, frame_index, frame, settings, view);
        End_Shadow(command, target);
    };

    const bool sun_active = hdr.Direction[3] > 0.0f;
    const bool sun_view_changed = std::memcmp(st->CachedSunStaticView.data(), hdr.SunStaticView.data(), sizeof(render::Mat4)) != 0;
    if (sun_view_changed) {
        st->ShaftVolValid = false;
    }
    if (sun_active && (!st->StaticSunValid || sun_view_changed) &&
        ((st->StaticVertBuf.buffer && st->StaticVertCount > 0) || !st->ActiveCutouts.empty())) {
        draw_cascade(st->SunStaticDepth, { hdr.SunStaticView });
        st->CachedSunStaticView = hdr.SunStaticView;
        st->StaticSunValid = true;
        st->ShaftVolValid = false;
        ++st->StaticShadowRev;
    }
    if (sun_active) {
        bool run_near = shadow_quality >= 2;
        if (!run_near && field) {
            for (const auto& caster : scene.DynamicCasters) {
                const auto found = st->MovingCasters.find(caster.MeshKey);
                const auto* mesh = found != st->MovingCasters.end() ? found->second.Mesh : nullptr;
                if (mesh && mesh->vertex_count && near_view.Contains(caster.World)) {
                    run_near = true;
                    break;
                }
            }
        }
        if (run_near) {
            draw_cascade(st->SunDynamicDepth, near_view);
        }
        else {
            st->CurHeader.FillDirection[3] = 0.0f;
        }
    }

    if (shadow_count) {
        Begin_Shadow(command, st->LocalShadowAtlas);
        for (uint32_t slot = 0; slot < shadow_count; ++slot) {
            const auto& position = hdr.LocalShadowPos[slot];
            const float radius = std::max(position[3], 120.0f);
            for (int face = 0; face < 6; ++face) {
                VkViewport vp { static_cast<float>(face * st->LocalFaceSize), static_cast<float>(slot * st->LocalFaceSize),
                    static_cast<float>(st->LocalFaceSize), static_cast<float>(st->LocalFaceSize), 0.0f, 1.0f };
                VkRect2D sc { { static_cast<int32_t>(face * st->LocalFaceSize), static_cast<int32_t>(slot * st->LocalFaceSize) },
                    { st->LocalFaceSize, st->LocalFaceSize } };
                vkCmdSetViewport(command, 0, 1, &vp);
                vkCmdSetScissor(command, 0, 1, &sc);
                const auto face_vp = Build_Cube_Face_VP(position, face, 24.0f, radius);
                const ShadowView view { face_vp, position };
                Draw_Shadow_World(command, view, geometry);
                Draw_Shadow_Casters(command, frame_index, frame, settings, view);
            }
        }
        End_Shadow(command, st->LocalShadowAtlas);
    }
}

VkDescriptorSet Renderer::Create_Lighting_Set(uint32_t frame_index)
{
    const auto* st = lighting_state_;
    const auto& header = st->CurHeaderSlice;
    const auto& dynamic = st->CurDynSlice;
    VkDescriptorSet set = alloc_frame_set(frame_index, lighting_layout_);
    if (!set) {
        return VK_NULL_HANDLE;
    }
    VkDescriptorBufferInfo b_hdr { header.buffer, header.offset, sizeof(LightingHeader) };
    VkDescriptorBufferInfo b_dyn { dynamic.buffer, dynamic.offset, sizeof(LightingDynamic) };
    const auto linear = assets_.linear_clamp_sampler();
    const auto trilinear = assets_.get_sampler(host::TextureFilterMode::Trilinear, 0, 0);
    const VkDescriptorImageInfo images[] = {
        { lighting_pipelines_.ShadowSampler, st->SunStaticDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lighting_pipelines_.ShadowSampler, st->SunDynamicDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lighting_pipelines_.ShadowSampler, st->LocalShadowAtlas.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeLumaSH.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeChromaZ.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeAO.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->ProbeDepthOct.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { trilinear, st->CurCloudView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, st->CelRampLut.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { trilinear, assets_.Brushes(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { linear, assets_.Costumes(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    };
    VkWriteDescriptorSet writes[2 + std::size(images)] {
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &b_hdr },
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &b_dyn }
    };
    Write_Images(set, writes, images, std::size(images), 2);
    vkUpdateDescriptorSets(ctx_.device(), std::size(writes), writes, 0, nullptr);
    return set;
}

bool Renderer::Upload_Bake_Geometry(VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene, bool bvh_only)
{
    auto* st = lighting_state_;
    auto& hdr = st->CurHeader;
    const auto& geometry = Scene_Geometry(scene);
    if (scene.Is_Field()) {
        st->SurfelCount = kProbeX * kProbeY;
        const size_t size = st->SurfelCount * sizeof(render::Surfel);
        const auto upload = staging_.alloc(frame_index, size, 16);
        if (!upload.mapped) {
            return false;
        }
        render::Build_Field_Surfels(geometry.Vertices, hdr.Origin, static_cast<render::Surfel*>(upload.mapped));
        VkBufferCopy region { upload.offset, 0, size };
        vkCmdCopyBuffer(command, upload.buffer, st->SurfelsBuf.buffer, 1, &region);
        Finish_Lighting_Upload(command);
        return true;
    }

    const uint32_t max_surfels = bvh_only ? 0u : st->GiQuality * kSurfelsPerLevel;
    const auto& source = bvh_only && st->BakeGeometry ? *st->BakeGeometry : geometry;
    const auto mesh = render::Build_Visibility(source.Vertices, hdr.Origin[3], max_surfels);
    st->NodeCount = static_cast<uint32_t>(mesh.Nodes.size());
    st->TriCount = static_cast<uint32_t>(mesh.Triangles.size());
    std::vector<uint32_t> probe_order;
    if (mesh.Nodes.empty()) {
        return true;
    }
    if (!bvh_only) {
        st->SurfelCount = static_cast<uint32_t>(mesh.Surfels.size());
        st->AutoRoofShelter = (scene.Stream && scene.Shelter < 0.85f)
            ? mesh.Roof_Shelter(hdr.Center, scene.FloorZ, hdr.Center[3])
            : 0.0f;
        probe_order.resize(kProbeCount);
        st->ActiveProbeCount = mesh.Order_Probes(hdr.Origin, scene.FloorZ, st->GeometryMax[2], probe_order.data());
    }

    const size_t node_bytes = mesh.Nodes.size() * sizeof(render::BvhNode);
    const size_t triangle_bytes = mesh.Triangles.size() * sizeof(render::BvhTriangle);
    const size_t surfel_bytes = mesh.Surfels.size() * sizeof(render::Surfel);
    const size_t order_bytes = probe_order.size() * sizeof(uint32_t);
    constexpr auto storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (!assets_.Reserve_Buffer(st->BvhNodesBuf, node_bytes, storage) || !assets_.Reserve_Buffer(st->BvhTrisBuf, triangle_bytes, storage)) {
        return false;
    }
    auto upload = staging_.alloc(frame_index, node_bytes + triangle_bytes + surfel_bytes + order_bytes, 16);
    if (!upload.mapped) {
        return false;
    }
    VkDeviceSize offset = 0;
    auto copy = [&](const GpuBuffer& buffer, const void* data, VkDeviceSize size) {
        if (!size) {
            return;
        }
        std::memcpy(static_cast<uint8_t*>(upload.mapped) + offset, data, size);
        VkBufferCopy region { upload.offset + offset, 0, size };
        vkCmdCopyBuffer(command, upload.buffer, buffer.buffer, 1, &region);
        offset += size;
    };
    copy(st->BvhNodesBuf, mesh.Nodes.data(), node_bytes);
    copy(st->BvhTrisBuf, mesh.Triangles.data(), triangle_bytes);
    copy(st->SurfelsBuf, mesh.Surfels.data(), surfel_bytes);
    copy(st->ProbeOrderBuf, probe_order.data(), order_bytes);
    return true;
}

bool Renderer::Upload_Cached_Bake(VkCommandBuffer command, uint32_t frame_index)
{
    auto* st = lighting_state_;
    const auto& entry = st->BakeLru.back();
    const auto& header = entry.Header;
    const bool has_depth = header.DepthPairs != 0;

    st->SurfelCount = header.SurfelCount;
    st->ActiveProbeCount = header.ProbeCount;
    st->AutoRoofShelter = header.AutoRoofFlag ? 1.0f : 0.0f;

    auto data = staging_.alloc(frame_index, entry.Blob.size(), 16);
    if (!data.mapped) {
        return false;
    }
    std::memcpy(data.mapped, entry.Blob.data(), entry.Blob.size());
    VkDeviceSize offset = data.offset;
    for (const auto& block : st->Cache_Blocks(header)) {
        if (!block.Size) {
            continue;
        }
        VkBufferCopy region { offset, 0, block.Size };
        vkCmdCopyBuffer(command, data.buffer, block.Buffer, 1, &region);
        offset += block.Size;
    }
    if (has_depth) {
        transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region { offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { kOctAtlasW, kOctAtlasH, 1 } };
        vkCmdCopyBufferToImage(command, data.buffer, st->ProbeDepthOct.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    }

    Finish_Lighting_Upload(command);
    return true;
}

bool Renderer::Bake_Visibility(VkCommandBuffer command, uint32_t frame_index, VkDescriptorSet set, bool write_disk)
{
    auto* st = lighting_state_;
    const auto& hdr = st->CurHeader;
    const uint32_t max_surfels = st->GiQuality * kSurfelsPerLevel;
    const bool store_depth = st->GiQuality >= 2;
    const CacheHeader header { kCacheMagic, kCacheVersion, st->LastSceneKey, st->StaticGeomHash,
        { hdr.Origin[0], hdr.Origin[1], hdr.Origin[2], hdr.Origin[3] }, st->SurfelCount, static_cast<uint16_t>(st->ActiveProbeCount),
        static_cast<uint8_t>(store_depth ? st->DepthPairs : 0), static_cast<uint8_t>(st->AutoRoofShelter > 0.5f) };
    Finish_Lighting_Upload(command);
    auto& pipelines = lighting_pipelines_;
    const uint32_t variant = st->Bake32Ray ? 1u : 0u;
    const uint32_t probe = store_depth ? variant : 2u;
    if (!set || !Compute_Pipeline(pipelines.CsBakeSurfels[variant], SH_CS_BAKE_SURFELS, pipelines.Bake, variant) ||
        (st->ActiveProbeCount && !Compute_Pipeline(pipelines.CsBakeProbes[probe], SH_CS_BAKE_PROBES, pipelines.Bake, store_depth ? variant : 3u))) {
        return false;
    }

    const bool clear_oct = store_depth && st->ActiveProbeCount < kProbeCount;
    if (clear_oct) {
        transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        const VkClearColorValue far_clear { { 2.25f, 2.25f * 2.25f, 0.0f, 0.0f } };
        const VkImageSubresourceRange oct_range { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(command, st->ProbeDepthOct.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far_clear, 1, &oct_range);
        transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    }
    else {
        transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.Bake.Pipeline, 0, 1, &set, 0, nullptr);
    auto dispatch = [&](VkPipeline pipeline, uint32_t count) {
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vkCmdDispatch(command, st->Bake32Ray ? (count + 1u) / 2u : count, 1, 1);
    };
    dispatch(pipelines.CsBakeSurfels[variant], st->SurfelCount);
    if (st->ActiveProbeCount > 0u) {
        dispatch(pipelines.CsBakeProbes[probe], st->ActiveProbeCount);
    }

    const VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkMemoryBarrier baked { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT };
    vkCmdPipelineBarrier(command, stages, stages, 0, 1, &baked, 0, nullptr, 0, nullptr);

    auto& slot = st->Readbacks[frame_index];
    if (!slot.Size) {
        const auto total = st->Cache_Bytes(header);
        if (slot.Buf.size < total) {
            slot.Buf.Destroy(ctx_.allocator());
            slot.Buf.Create(ctx_.allocator(), total, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &slot.Mapped);
        }
        if (slot.Mapped) {
            VkDeviceSize offset = 0;
            for (const auto& block : st->Cache_Blocks(header)) {
                if (!block.Size) {
                    continue;
                }
                VkBufferCopy region { 0, offset, block.Size };
                vkCmdCopyBuffer(command, block.Buffer, slot.Buf.buffer, 1, &region);
                offset += block.Size;
            }
            if (store_depth) {
                VkBufferImageCopy region { offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { kOctAtlasW, kOctAtlasH, 1 } };
                vkCmdCopyImageToBuffer(command, st->ProbeDepthOct.image, VK_IMAGE_LAYOUT_GENERAL, slot.Buf.buffer, 1, &region);
            }
            VkMemoryBarrier host { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr, 0, nullptr);
            slot.Size = total;
            slot.MaxSurfels = max_surfels;
            slot.Header = header;
            slot.Path.clear();
            const size_t budget = (store_depth ? 96u : 32u) * 1024u * 1024u;
            if (write_disk && st->SceneCacheBytes + total <= budget) {
                slot.Path = Lighting_Cache_Path(header.SceneKey, header.GeomHash, max_surfels);
                st->SceneCacheBytes += total;
            }
        }
    }
    transition_image(command, st->ProbeDepthOct.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    return true;
}

struct Renderer::LightingDispatch {
    BakeParams Bake {};
    StagingSlice Uniform {};
};

VkDescriptorSet Renderer::Compute_Set(uint32_t frame_index, LightingDispatch& dispatch, const ComputeLayout& layout, bool reverse)
{
    const auto* st = lighting_state_;
    auto& params = dispatch.Uniform;
    if (!params.mapped) {
        params = staging_.alloc(frame_index, sizeof(BakeParams), ubo_align_);
        if (!params.mapped) {
            return VK_NULL_HANDLE;
        }
        auto& bake = dispatch.Bake;
        bake.SurfelCount = st->SurfelCount;
        bake.NodeCount = st->NodeCount;
        bake.TriCount = st->TriCount;
        bake.Flags |= st->ActiveProbeCount << 16u;
        std::memcpy(params.mapped, &bake, sizeof(bake));
    }
    const auto& header = st->CurHeaderSlice;
    const auto& dynamic = st->CurDynSlice;
    VkDescriptorSet set = alloc_frame_set(frame_index, layout.Set);
    if (!set) {
        return VK_NULL_HANDLE;
    }
    auto buffer_info = [&](const GpuBuffer& buffer) -> VkDescriptorBufferInfo {
        return (buffer.buffer ? buffer : dummy_ssbo_).Descriptor();
    };
    VkDescriptorBufferInfo buffers[] = {
        { header.buffer, header.offset, sizeof(LightingHeader) },
        { dynamic.buffer, dynamic.offset, sizeof(LightingDynamic) },
        { params.buffer, params.offset, sizeof(BakeParams) },
        buffer_info(st->BvhNodesBuf), buffer_info(st->BvhTrisBuf), buffer_info(st->SurfelsBuf), buffer_info(st->SurfelLinksBuf),
        buffer_info(st->SurfelSkyVisBuf), buffer_info(st->ProbeLinksBuf), buffer_info(st->ProbeSkyVisBuf), buffer_info(st->SurfelDirectBuf),
        buffer_info(reverse ? st->SurfelRadB : st->SurfelRadA),
        buffer_info(reverse ? st->SurfelRadA : st->SurfelRadB), buffer_info(st->ProbeOrderBuf)
    };
    VkDescriptorImageInfo images[] = {
        { lighting_pipelines_.ShadowSampler, st->SunStaticDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { VK_NULL_HANDLE, st->ProbeLumaSH.view, VK_IMAGE_LAYOUT_GENERAL },
        { VK_NULL_HANDLE, st->ProbeChromaZ.view, VK_IMAGE_LAYOUT_GENERAL },
        { VK_NULL_HANDLE, st->ProbeAO.view, VK_IMAGE_LAYOUT_GENERAL },
        { VK_NULL_HANDLE, st->ProbeDepthOct.view, VK_IMAGE_LAYOUT_GENERAL },
        { VK_NULL_HANDLE, st->ShaftVol3D.view, VK_IMAGE_LAYOUT_GENERAL }
    };
    layout.Write(ctx_.device(), set, buffers, images);
    return set;
}

void Renderer::Configure_Lighting(const host::RenderSettings& settings, bool has_camera)
{
    const bool enabled = settings.modern_lighting && caps_.ModernLighting;
    if (enabled && !has_camera) {
        return;
    }
    const uint32_t quality = enabled ? std::max(1u, static_cast<uint32_t>(settings.lighting_shadows)) : 0u;
    if (quality == lighting_quality_) {
        return;
    }
    lighting_quality_ = quality;
    if (lighting_state_) {
        vkDeviceWaitIdle(ctx_.device());
        Destroy_Lighting();
    }
    if (!enabled) {
        return;
    }
    if (!lighting_pipelines_.DepthPass && !Create_Lighting_Layouts()) {
        Destroy_Lighting_Pipelines();
        Disable(caps_.ModernLighting, "lighting layouts");
        return;
    }
    constexpr uint32_t far_sizes[] = { 0, 1024, 2048, 2048, 4096 };
    constexpr uint32_t near_sizes[] = { 0, 1024, 1536, 2048, 4096 };
    constexpr uint32_t local_sizes[] = { 0, 256, 256, 384, 512 };
    if (!Create_Lighting(far_sizes[quality], near_sizes[quality], local_sizes[quality])) {
        Destroy_Lighting();
        Disable(caps_.ModernLighting, "lighting resources");
    }
}

bool Renderer::LightingState::Prepare_Bake(const render::Lighting& scene, uint32_t quality, BakeParams& bake)
{
    auto& hdr = CurHeader;
    const bool moving_set = scene.Stream && !scene.Spacing && quality &&
        std::none_of(std::begin(scene.Doors), std::end(scene.Doors), [](const auto& door) { return door.Active; });
    const bool valid = StaticBakeValid && GiQuality == quality && scene.SceneKey == LastSceneKey;
    const bool translated = valid && moving_set && BakeGeometry
        && scene.Geometry != BakeGeometry && Set_Translation(*BakeGeometry, Scene_Geometry(scene), bake.Translation, BakeOrigin[3]);
    if (translated) {
        hdr.Origin[3] = BakeOrigin[3];
        for (int axis = 0; axis < 3; ++axis) {
            hdr.Origin[axis] = BakeOrigin[axis] + bake.Translation[axis];
            hdr.Center[axis] = hdr.Origin[axis] + hdr.Origin[3] * static_cast<float>(axis == 2 ? kProbeZ : kProbeX) * 0.5f;
        }
    }

    Bake32Ray = quality >= 1 && quality <= 2;
    const uint32_t bake_cfg = Bake32Ray;
    uint64_t geometry_hash = render::Hash_Bytes(SurfaceHash, hdr.Origin, sizeof(hdr.Origin));
    geometry_hash = render::Hash_Bytes(geometry_hash, &bake_cfg, sizeof(bake_cfg));
    for (uint32_t slot = 0; slot < std::size(scene.Doors); ++slot) {
        const auto& door = scene.Doors[slot];
        hdr.DoorOpenness[slot] = door.Active ? door.Openness : 1.0f;
        if (door.Active) {
            std::copy_n(door.Center, 3, bake.DoorCenter[slot]);
            bake.DoorCenter[slot][3] = 1.0f;
            std::copy_n(door.HalfExtent, 3, bake.DoorHalf[slot]);
            geometry_hash = render::Hash_Bytes(geometry_hash, &slot, sizeof(slot));
            geometry_hash = render::Hash_Bytes(geometry_hash, door.Center, sizeof(door.Center));
            geometry_hash = render::Hash_Bytes(geometry_hash, door.HalfExtent, sizeof(door.HalfExtent));
        }
    }
    if (translated) {
        StaticGeomHash = geometry_hash;
    }
    if ((valid && StaticGeomHash == geometry_hash) || !Geometry || Geometry->Vertices.empty()) {
        return false;
    }
    BakeGeometry = moving_set ? scene.Geometry : nullptr;
    std::copy_n(hdr.Origin, 4, BakeOrigin);
    StaticGeomHash = geometry_hash;
    GiQuality = quality;
    StaticBakeValid = false;
    SurfelCount = ActiveProbeCount = NodeCount = TriCount = 0;
    return true;
}

uint64_t Renderer::LightingState::Relight_Hash(uint64_t lights, const BakeParams& bake, const host::RenderSettings& settings) const
{
    const auto& hdr = CurHeader;
    auto include = [&](const auto& value) {
        lights = render::Hash_Bytes(lights, &value, sizeof(value));
    };
    include(StaticShadowRev);
    include(bake.Translation);
    include(GiQuality);
    include(settings.lighting_skybox_ambient);
    include(hdr.Direction);
    include(hdr.Sun);
    lights = render::Hash_Bytes(lights, hdr.FillDirection, 3 * sizeof(float));
    include(hdr.FillColor);
    include(hdr.Ambient);
    include(hdr.Eye[3]);
    include(hdr.SkyShR);
    include(hdr.SkyShG);
    include(hdr.SkyShB);
    include(hdr.SkyBase);
    include(hdr.SkyPower);
    include(hdr.DoorOpenness);
    return lights;
}

void Renderer::Relight_Probes(VkCommandBuffer command, VkDescriptorSet direct, VkDescriptorSet input, VkDescriptorSet output, uint32_t bounces)
{
    const auto& state = *lighting_state_;
    const auto& pipelines = lighting_pipelines_;
    constexpr auto compute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr auto read = VK_ACCESS_SHADER_READ_BIT;
    constexpr auto write = VK_ACCESS_SHADER_WRITE_BIT;
    const VkMemoryBarrier radiance { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, write, read | write };
    VkImageMemoryBarrier probes[3] {};
    probes[0].image = state.ProbeLumaSH.image;
    probes[1].image = state.ProbeChromaZ.image;
    probes[2].image = state.ProbeAO.image;
    for (auto& probe : probes) {
        probe.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        probe.srcQueueFamilyIndex = probe.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        probe.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        probe.dstAccessMask = write;
        probe.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        probe.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    }
    vkCmdPipelineBarrier(command, kLightingReaders, compute, 0, 1, &radiance, 0, nullptr, std::size(probes), probes);

    // Direct light seeds each solve. Swap radiance buffers after every bounce.
    const auto groups = (state.SurfelCount + 63u) / 64u;
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.CsRelightSurfels);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.Direct.Pipeline, 0, 1, &direct, 0, nullptr);
    vkCmdDispatch(command, groups, 1, 1);
    vkCmdPipelineBarrier(command, compute, compute, 0, 1, &radiance, 0, nullptr, 0, nullptr);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.Bounce.Pipeline, 0, 1, &input, 0, nullptr);
    if (bounces) {
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.CsBounceSurfels);
    }
    for (uint32_t step = 0; step < bounces; ++step) {
        vkCmdDispatch(command, groups, 1, 1);
        vkCmdPipelineBarrier(command, compute, compute, 0, 1, &radiance, 0, nullptr, 0, nullptr);
        std::swap(input, output);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.Bounce.Pipeline, 0, 1, &input, 0, nullptr);
    }
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines.CsGatherProbes);
    vkCmdDispatch(command, (kProbeCount + 63u) / 64u, 1, 1);
    for (auto& probe : probes) {
        probe.srcAccessMask = write;
        probe.dstAccessMask = read;
        probe.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        probe.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    vkCmdPipelineBarrier(command, compute, kLightingReaders, 0, 0, nullptr, 0, nullptr, std::size(probes), probes);
}

bool Renderer::Bake_Scene(VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene, LightingDispatch& dispatch, bool allow_disk)
{
    auto* st = lighting_state_;
    const bool new_scene = st->LastSceneKey != scene.SceneKey;
    if (new_scene) {
        st->CancelPrefetch = true;
        st->SceneCacheBytes = 0;
    }
    st->LastSceneKey = scene.SceneKey;
    if (!st->GiQuality) {
        return true;
    }

    if (!scene.Is_Field() && st->Load_Bake(allow_disk)) {
        if (new_scene && scene.Stream && allow_disk && (!st->Prefetch.valid() || st->Prefetch.wait_for(std::chrono::seconds{}) != std::future_status::timeout)) {
            st->CancelPrefetch = false;
            const auto path = Lighting_Cache_Path(scene.SceneKey, st->StaticGeomHash, st->GiQuality * kSurfelsPerLevel);
            st->Prefetch = std::async(Prefetch_Cutscene_Bakes, path, &st->CancelPrefetch);
        }
        return Upload_Cached_Bake(command, frame_index);
    }
    if (!Upload_Bake_Geometry(command, frame_index, scene, false)) {
        return false;
    }
    if (scene.Is_Field() || !st->SurfelCount) {
        return true;
    }
    return Bake_Visibility(command, frame_index, Compute_Set(frame_index, dispatch, lighting_pipelines_.Bake), allow_disk);
}

VkDescriptorSet Renderer::Prepare_Lighting(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings)
{
    const auto& scene = frame.lighting;
    const auto* camera = frame.find_camera(scene.Camera);
    const auto& geometry = Scene_Geometry(scene);
    const bool direct_only = scene.Stream && (!scene.Lights.empty() || scene.Sun[0] || scene.Sun[1] || scene.Sun[2]);
    if (!caps_.ModernLighting || !settings.modern_lighting || !camera || !scene.Camera || (geometry.Vertices.empty() && !direct_only)) {
        return VK_NULL_HANDLE;
    }

    const uint32_t shadow_quality = static_cast<uint32_t>(settings.lighting_shadows);
    assets_.Load_Atlases(command, frame_index);
    const bool field = scene.Is_Field();
    const uint32_t gi_quality = !geometry.Vertices.empty() ? static_cast<uint32_t>(settings.lighting_gi) : 0u;
    auto* st = lighting_state_;

    st->Save_Readback(ctx_.allocator(), frame_index);
    if (!frame.frame_id || st->Geometry != scene.Geometry) {
        st->Update_Geometry(*this, command, frame_index, scene);
    }

    auto& hdr = st->CurHeader;
    hdr = {};
    LightingDynamic dyn {};
    LightingDispatch dispatch;
    dispatch.Bake.Flags = field ? kBakeFlagField : 0u;
    st->Set_View(scene, ictx_, shadow_quality);
    const bool bake_scene = st->Prepare_Bake(scene, gi_quality, dispatch.Bake);
    st->Set_Fog(frame);

    st->CurCloudView = Update_Lighting_Textures(frame, shadow_quality);
    st->Wind = (settings.lighting_grass || settings.lighting_dust) && settings.grass_wind
        ? assets_.get_texture(command, frame_index, render::Grass_Wind(), false).view : assets_.white_texture().view;
    st->Set_Sky(assets_, scene, settings);

    const uint32_t direct_flags = (settings.actor_shading == host::ActorShading::Soft ? kSoftActors : 0)
        | (settings.actor_shading == host::ActorShading::Toon ? kToonActors : 0)
        | (settings.lighting_skybox_ambient ? kSkyboxAmbient : 0)
        | (settings.lighting_hatching ? kShadowHatching : 0)
        | (settings.lighting_streaks ? kStylizedStreaks : 0)
        | (assets_.Has_Costumes() ? kCostumeAtlas : 0);
    hdr.FogParams[0] = static_cast<float>(settings.lighting_fog);
    hdr.FogParams[1] = 0.00055f;
    hdr.FogParams[2] = static_cast<float>(settings.lighting_godrays);
    hdr.FogParams[3] = settings.lighting_delight_vertices ? 1.0f : 0.0f;
    hdr.QualityParams[0] = static_cast<float>(direct_flags);
    hdr.QualityParams[1] = static_cast<float>(field && gi_quality ? 1u : gi_quality);
    hdr.QualityParams[2] = static_cast<float>(shadow_quality);

    uint64_t lights_hash;
    const uint32_t shadow_count = st->Set_Lights(dyn, scene, shadow_quality, lights_hash);
    st->ActorIdMap.clear();
    st->Actors.clear();
    if (shadow_quality >= 2 || (shadow_quality && gi_quality >= 2)) {
        st->Gather_Capsules(dyn, assets_, frame, ictx_);
    }

    auto hdr_slice = staging_.alloc(frame_index, sizeof(LightingHeader), ubo_align_);
    auto dyn_slice = staging_.alloc(frame_index, sizeof(LightingDynamic), ssbo_align_);
    if (!hdr_slice.mapped || !dyn_slice.mapped) {
        return VK_NULL_HANDLE;
    }
    std::memcpy(dyn_slice.mapped, &dyn, sizeof(LightingDynamic));
    st->CurHeaderSlice = hdr_slice;
    st->CurDynSlice = dyn_slice;

    if (!Update_Shadow_Casters(command, frame_index, frame, bake_scene && gi_quality)) {
        return VK_NULL_HANDLE;
    }

    if (bake_scene) {
        if (!Bake_Scene(command, frame_index, scene, dispatch, settings.lighting_prebake_cache && scene.SceneKey)) {
            return VK_NULL_HANDLE;
        }
        if (scene.Stream) {
            st->Set_Sun(scene, shadow_quality);
        }
        st->StaticBakeValid = true;
        st->StaticSunValid = false;
        st->ShaftVolValid = false;
        st->ProbesValid = false;
    }

    // A point light can first appear several frames after a cache hit.
    if (!field && gi_quality >= 2 && st->SurfelCount && !st->NodeCount &&
        std::any_of(scene.Lights.begin(), scene.Lights.end(), [](const auto& light) { return light.Axis[3] == 0.0f; })) {
        if (!Upload_Bake_Geometry(command, frame_index, scene, true)) {
            st->StaticBakeValid = false;
            return VK_NULL_HANDLE;
        }
        Finish_Lighting_Upload(command);
    }

    Draw_Lighting_Shadows(command, frame_index, frame, settings, shadow_count);
    if (!caps_.ModernLighting) {
        return VK_NULL_HANDLE;
    }

    const bool shafts = settings.lighting_godrays != host::LightingQuality::Off && hdr.Direction[3] > 0.5f && hdr.Eye[3] < 0.9f;
    st->ShaftsVisible = shafts && Shafts_In_View(hdr);
    if (st->ShaftsVisible) {
        st->Set_Godray_Color();
    }
    const bool run_shafts = st->ShaftsVisible && !st->ShaftVolValid;
    const bool indirect = gi_quality && st->SurfelCount;
    const auto hash = indirect ? st->Relight_Hash(lights_hash, dispatch.Bake, settings) : 0;
    const bool relight = indirect && (!st->ProbesValid || st->DynamicLightHash != hash);
    if (run_shafts || relight) {
        auto& pipes = lighting_pipelines_;
        const auto direct = Compute_Set(frame_index, dispatch, pipes.Direct);
        if (!direct) {
            return VK_NULL_HANDLE;
        }
        if (run_shafts) {
            if (!Compute_Pipeline(pipes.CsBakeShafts, SH_CS_BAKE_SHAFTS, pipes.Direct)) {
                return VK_NULL_HANDLE;
            }
            transition_image(command, st->ShaftVol3D.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                kGraphicsReaders, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipes.Direct.Pipeline, 0, 1, &direct, 0, nullptr);
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipes.CsBakeShafts);
            vkCmdDispatch(command, kShaftX / 4u, kShaftY / 4u, kShaftZ / 4u);
            transition_image(command, st->ShaftVol3D.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, kGraphicsReaders, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
            st->ShaftVolValid = true;
        }
        if (relight) {
            const uint32_t bounces = field ? 0 : gi_quality;
            const auto input = Compute_Set(frame_index, dispatch, pipes.Bounce);
            const auto output = bounces ? Compute_Set(frame_index, dispatch, pipes.Bounce, true) : input;
            if (!input || !output || !Compute_Pipeline(pipes.CsRelightSurfels, SH_CS_RELIGHT_SURFELS, pipes.Direct) ||
                (bounces && !Compute_Pipeline(pipes.CsBounceSurfels, SH_CS_BOUNCE_SURFELS, pipes.Bounce)) ||
                !Compute_Pipeline(pipes.CsGatherProbes, SH_CS_GATHER_PROBES, pipes.Bounce)) {
                return VK_NULL_HANDLE;
            }
            Relight_Probes(command, direct, input, output, bounces);
            st->DynamicLightHash = hash;
            st->ProbesValid = true;
        }
    }

    if (!st->ProbesValid && gi_quality) {
        hdr.QualityParams[1] = 0.0f;
    }
    std::memcpy(hdr_slice.mapped, &hdr, sizeof(hdr));
    return Create_Lighting_Set(frame_index);
}

bool Renderer::Create_Depth_Pyramid(uint32_t width, uint32_t height)
{
    auto& state = *lighting_state_;
    constexpr auto usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    uint32_t levels = 1;
    while (levels < LightingState::kHizMips && std::max(width, height) >> levels) {
        ++levels;
    }
    if (!create_target(state.VolHizDepth, width, height, VK_FORMAT_R32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, usage, VK_IMAGE_ASPECT_COLOR_BIT, 1, 0, levels)) {
        return false;
    }
    state.VolHizMipCount = levels;
    for (uint32_t mip = 0; mip < levels; ++mip) {
        auto& view = state.VolHizMipViews[mip];
        VkImageViewCreateInfo info { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, state.VolHizDepth.image,
            VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R32_SFLOAT, {}, { VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1 } };
        if (vkCreateImageView(ctx_.device(), &info, nullptr, &view) != VK_SUCCESS
            || !create_fb(lighting_pipelines_.VolHizPass, &view, 1, width, height, state.VolHizFbs[mip])) {
            return false;
        }
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
    }
    return true;
}

Renderer::VolOutput Renderer::Run_Lighting_Post_Passes(VkCommandBuffer command, uint32_t frame_index, const host::RenderSettings& settings)
{
    auto& pipes = lighting_pipelines_;
    VolOutput result {};
    auto* st = lighting_state_;
    if (!caps_.ModernLighting || !st || st->VolFailed || !scene_depth_only_view_ || !st->CurHeaderSlice.buffer) {
        return result;
    }
    const bool do_ssilvb = settings.lighting_gi == host::LightingQuality::Ultra;
    const bool do_godrays = st->ShaftsVisible;
    if (!do_ssilvb && !do_godrays) {
        return result;
    }

    const bool ultra = settings.lighting_godrays == host::LightingQuality::Ultra;
    const bool need_pyramid = do_ssilvb || !ultra;
    if ((need_pyramid && !Create_Fullscreen_Pipeline(SH_VOL_HIZ_DOWN, pipes.PlVol, pipes.VolHizPass, 0, pipes.PipeHizDown)) ||
        (do_ssilvb && !Create_Fullscreen_Pipeline(SH_VOL_SSILVB, pipes.PlVol, rp_rgba16f_, 0, pipes.PipeSsilvb)) ||
        (do_godrays && !Create_Fullscreen_Pipeline(SH_VOL_GODRAYS, pipes.PlVol, rp_rgba16f_, 0, pipes.PipeGodrays)) ||
        !Create_Fullscreen_Pipeline(SH_VOL_BILATERAL, pipes.PlVol, rp_rgba16f_, 0, pipes.PipeBilateral)) {
        Disable(caps_.ModernLighting, "volumetric pipeline");
        return result;
    }
    const uint32_t vw = std::max(1u, scene_w_ / 4u);
    const uint32_t vh = std::max(1u, scene_h_ / 4u);
    const uint32_t shaft_width = ultra ? post_scratch_.width : vw;
    const uint32_t shaft_height = ultra ? post_scratch_.height : vh;
    auto& shafts = st->Shafts;
    auto& indirect = st->Indirect;
    if (do_godrays && shafts.image && (shafts.width != shaft_width || shafts.height != shaft_height)) {
        vkDeviceWaitIdle(ctx_.device());
        destroy_target(shafts);
    }
    constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
    if ((need_pyramid && !st->VolHizDepth.image && !Create_Depth_Pyramid(vw, vh))
        || (do_ssilvb && !indirect.image && !Create_Filter_Target(indirect, vw, vh, rp_rgba16f_, format))
        || (do_godrays && !shafts.image && !Create_Filter_Target(shafts, shaft_width, shaft_height, rp_rgba16f_, format))) {
        Destroy_Lighting_Targets();
        st->VolFailed = true;
        ps2_log("[vk] failed to create %ux%u lighting targets", shaft_width, shaft_height);
        return result;
    }

    const auto& hdr = st->CurHeader;
    const auto linear = assets_.linear_clamp_sampler();
    const auto scene = scene_hdr_1x_.view;
    auto bind = [&](VkImageView depth, VkImageView input) {
        const auto layout = depth == scene_depth_only_view_ ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorSet ds = alloc_frame_set(frame_index, pipes.VolLayout);
        if (!ds) {
            return false;
        }
        const auto sampler = input == assets_.Brushes() ? assets_.get_sampler(host::TextureFilterMode::Trilinear, 0, 0) : linear;
        const VkDescriptorImageInfo images[] {
            { linear, scene, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { assets_.nearest_clamp_sampler(), depth, layout },
            { sampler, input, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { pipes.ShadowSampler, st->SunStaticDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { pipes.ShadowSampler, st->SunDynamicDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
        };
        const auto header = Lighting_Header_Buffer();
        const VkDescriptorImageInfo shafts { linear, st->ShaftVol3D.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet writes[7];
        Write_Images(ds, writes, images, std::size(images));
        writes[5] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 5, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &header };
        writes[6] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 6, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &shafts };
        vkUpdateDescriptorSets(ctx_.device(), std::size(writes), writes, 0, nullptr);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipes.PlVol, 0, 1, &ds, 0, nullptr);
        return true;
    };

    VolPush push {};
    std::copy_n(hdr.Eye, 4, push.Eye);
    std::copy_n(hdr.Direction, 4, push.SunDir);
    std::copy_n(st->GodrayColor, 3, push.SunCol);
    push.SunCol[3] = hdr.FillDirection[3];
    push.ScreenInfo[2] = 1.0f / static_cast<float>(scene_w_);
    push.ScreenInfo[3] = 1.0f / static_cast<float>(scene_h_);
    push.Params[1] = static_cast<float>(settings.lighting_godrays);
    const auto& inverse = hdr.InvViewProj;
    push.Params[2] = inverse[11] > 0.0f ? std::max(kShaftMinDepth, (1.0f / kShaftRange - inverse[15]) / inverse[11]) : kShaftMinDepth;

    // Half-resolution shafts sample scene depth directly. Only indirect light uses the coarser mips.
    if (need_pyramid) {
        uint32_t width = vw, height = vh;
        const uint32_t levels = do_ssilvb ? st->VolHizMipCount : 1u;
        for (uint32_t mip = 0; mip < levels; ++mip) {
            if (!bind(mip ? st->VolHizMipViews[mip - 1] : scene_depth_only_view_, scene)) {
                return {};
            }
            push.ScreenInfo[0] = 1.0f / static_cast<float>(width);
            push.ScreenInfo[1] = 1.0f / static_cast<float>(height);
            push.Params[3] = mip ? 1.0f : 0.0f;
            width = std::max(1u, vw >> mip);
            height = std::max(1u, vh >> mip);
            transition_color(command, st->VolHizDepth.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, mip);
            draw_fullscreen(command, pipes.VolHizPass, st->VolHizFbs[mip], width, height, pipes.PipeHizDown, pipes.PlVol, &push, sizeof(push));
            transition_color(command, st->VolHizDepth.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, mip);
        }
        result.DepthView = st->VolHizMipViews[0];
    }

    // DoF has finished reading the half-size scratch image.
    auto pass = [&](const RenderTarget& target, VkPipeline pipeline, VkImageView depth, VkImageView input, float mode) {
        if (!bind(depth, input)) {
            return false;
        }
        const uint32_t width = mode == 2.0f ? shaft_width : vw;
        const uint32_t height = mode == 2.0f ? shaft_height : vh;
        push.ScreenInfo[0] = 1.0f / static_cast<float>(width);
        push.ScreenInfo[1] = 1.0f / static_cast<float>(height);
        push.Params[3] = mode;
        transition_color(command, target.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        draw_fullscreen(command, rp_rgba16f_, target.framebuffer, width, height, pipeline, pipes.PlVol, &push, sizeof(push));
        transition_color(command, target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return true;
    };

    if (do_ssilvb && pass(indirect, pipes.PipeSsilvb, st->VolHizDepth.view, scene, 0.0f)
        && pass(post_scratch_, pipes.PipeBilateral, result.DepthView, indirect.view, 0.0f)
        && pass(indirect, pipes.PipeBilateral, result.DepthView, post_scratch_.view, 1.0f)) {
        result.Ssilvb = indirect.view;
    }
    const auto shaft_depth = ultra ? scene_depth_only_view_ : result.DepthView;
    if (do_godrays && pass(post_scratch_, pipes.PipeGodrays, shaft_depth, assets_.Brushes(), 2.0f)
        && pass(shafts, pipes.PipeBilateral, shaft_depth, post_scratch_.view, 2.0f)) {
        result.Shafts = &shafts;
    }
    result.Width = vw;
    result.Height = vh;
    return result;
}

} // namespace vk
