// Immutable per-game-frame high-level Scene IR consumed by the Vulkan renderer and interpolator.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace gs::texrep {
struct SurfaceMap;
}

namespace render {

struct DecodedTexture {
    uint64_t content_hash = 0;
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba; // width * height * 4 (PS2 0..128 alpha preserved)
    std::shared_ptr<const std::vector<uint32_t>> rgba_shared; // a texture pack's pixels, shared with it (rgba stays empty)
    std::shared_ptr<const std::vector<uint8_t>> Toon;
    std::shared_ptr<const gs::texrep::SurfaceMap> Surface;

    const uint8_t* pixels() const
    {
        return rgba_shared ? reinterpret_cast<const uint8_t*>(rgba_shared->data()) : rgba.data();
    }
    bool empty() const
    {
        return rgba_shared ? rgba_shared->empty() : rgba.empty();
    }
};

using Mat4 = std::array<float, 16>; // Column-major 4x4 (VU0 sceVu0FMATRIX layout)

// Some mobile drivers read matrix rows as columns.
inline void light_rows(const Mat4& matrix, float (&rows)[3][4])
{
    for (unsigned row = 0; row < 3; ++row) {
        for (unsigned column = 0; column < 4; ++column) {
            rows[row][column] = matrix[4 * column + row];
        }
    }
}

struct ScissorRect {
    int32_t x0 = 0, y0 = 0, x1 = 512, y1 = 448;

    bool Empty() const
    {
        return x1 <= x0 || y1 <= y0;
    }

    bool operator==(const ScissorRect& other) const
    {
        return x0 == other.x0 && y0 == other.y0 && x1 == other.x1 && y1 == other.y1;
    }
};

struct CameraState {
    const void* camera_id = nullptr;
    Mat4 world_view {}, view_screen {};
    float screen_w = 512.0f, screen_h = 448.0f;
};

struct StaticVertex {
    float px, py, pz, nx, ny, nz;
    uint32_t rgba;
    float u, v;
};
static_assert(sizeof(StaticVertex) == 36, "packed static vertex");

struct UiVertex {
    float x, y, z, u, v;
    uint32_t rgba;
    float uv_min_u, uv_min_v, uv_max_u, uv_max_v; // Per-sprite UV clamp bounds (+-1e9 = unclamped)
};
static_assert(sizeof(UiVertex) == 40, "packed UI vertex");

enum class CommandKind : uint8_t {
    StaticMesh = 0,
    SkinnedMesh = 1,
    ShadowVolume = 2,
    DynamicPrim = 3,
    PostFx = 4,
};

struct MaterialState {
    uint64_t tex0 = 0, tex1 = 0, clamp = 0, alpha = 0, test = 0, zbuf = 0;
    uint32_t prim = 0;
    float transparency = 1.0f;
    float uv_offset[2] = {};
    float camera_opacity = 1.0f;
    uint8_t fb_sample = 0; // 0=texture, 1=water, 2=current scene, 3=previous tick
    std::shared_ptr<const DecodedTexture> decoded_tex;

    bool Textured() const
    {
        return prim & 0x10u;
    }

    bool Uses_Fog() const
    {
        return prim & 0x20u;
    }

    uint32_t Texture_Size(unsigned axis) const
    {
        return 1u << std::min<uint32_t>((tex0 >> (26 + 4 * axis)) & 15u, 10u);
    }

    bool Tests_Depth() const
    {
        return (test & 0x10000u) && ((test >> 17) & 3u) != 1u;
    }

    bool Writes_Depth() const
    {
        return !(zbuf & (1ull << 32));
    }
};

struct MeshCmd {
    const void* instance_id = nullptr;
    const void* camera_id = nullptr;
    const void* mesh_key = nullptr;
    Mat4 local_world {}, light_normal {}, light_color {};
    float fog[4] = {};
    uint32_t fog_color = 0;
    uint32_t vertex_num = 0;
    int8_t head = -1; // Portrait slot.
    MaterialState mat {};
    ScissorRect scissor {};
};

struct StaticMeshCmd : MeshCmd {
    float vertex_scale = 1.0f;
    uint32_t model_type = 0;
    bool dynamic_verts = false;
    uint32_t dynamic_first_vert = 0, dynamic_vert_count = 0;
    bool dyn_uv_unit_u = false, dyn_uv_unit_v = false;
    uint32_t QuadRevision = 0;
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
};

struct SkinnedMeshCmd : MeshCmd {
    uint32_t offset_num = 0, bone_flag = 0;
    uint32_t bone_first = 0, bone_count = 0;
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
};

struct ShadowVolumeCmd {
    const void* instance_id = nullptr;
    const void* camera_id = nullptr;
    const void* mesh_key = nullptr;
    Mat4 local_world {};
    float light_normal[4] = {}, shadow_vector[4] = {};
    float vertex_scale = 1.0f;
    int shadow_type = 1, shadow_alpha = 64;
    uint32_t normal_count = 0;
    ScissorRect scissor {};
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
};

struct DynamicPrimCmd {
    uint32_t first_vert = 0, vert_count = 0;
    bool is_lines = false, is_2d = true;
    MaterialState mat {};
    ScissorRect scissor {};
    bool map = false; // the minimap layer's (between its tags, syslayer.cpp): also drawn into the map picture
};

struct PostFxCmd {
    int kind = 0, blend_type = 0, page = 0;
    uint32_t color = 0;
    float z_pos = 3000.0f;
    float cx = 0, cy = 0, sx = 1, sy = 1, ox = 0, oy = 0, roll = 0;
    float proj_a = 0, proj_b = 1;
    ScissorRect scissor {};
    float fog_end = 0.0f;
};

struct DrawCommand {
    CommandKind kind = CommandKind::StaticMesh;
    uint32_t index = 0;
};

struct SurfaceVertex {
    float Position[3];
    float Normal[3];
    uint32_t Albedo; // sRGB bounce color
};

struct Light {
    float Position[4], Color[4]; // w = falloff end, start
    float Axis[4], Cone[4]; // w = type, cone = inner and outer radius or tangent
};

struct DoorState {
    float Center[3] {};
    float HalfExtent[3] {};
    float Openness = 1.0f;
    bool Active = false;
};

struct SkyProbe {
    float ShR[4] {};
    float ShG[4] {};
    float ShB[4] {};
    float Zenith[3] {};
    float Horizon[3] {};
    float DirRgb[16][3] {}; // 8 azimuth sectors x 2 elevation bands (horizon / upper dome)
    float DirWeight[16] {};
    float Weight = 0.0f;
    float ZenithWeight = 0.0f;
    float HorizonWeight = 0.0f;
};

struct MeshTag {
    const void* Mesh = nullptr;
    uint32_t Flags = 0;
    int32_t HeadBone = -1;
};

struct GrassRoot {
    float Position[3];
    uint32_t Color;
    uint32_t Seed;
    uint32_t NormSlope = 0u;
};
static_assert(sizeof(GrassRoot) == 24, "packed grass root");

struct SpringLeaf {
    float Position[3];
    uint32_t SlopeSeed;
};

struct GrassStep {
    float Position[3], Tick;
    float Angle, Strength;
    uint32_t Surface, Grass = 0;
};

struct AirParticle {
    float Position[3], Radius;
    float Color[4];
    float Angle, Aspect, Hardness, WindDrift;
};
static_assert(sizeof(AirParticle) == 48);

struct GrassGroup {
    uint32_t First, Blades, Stalks, Turf, MiddleBlades, SparseBlades, DistantBlades, Litter;
    float Center[3], Extent[3];
    bool Canopy;
};

struct GrassBatch {
    uint64_t BatchId = 0;
    float Origin[2] {};
    std::vector<GrassRoot> Roots;
    std::vector<GrassGroup> Groups;

    void Group();
};

using GrassPatch = std::array<float, 3>;
const MaterialState& Grass_Wind();

struct SurfaceRange {
    const void* MeshKey = nullptr;
    uint32_t FirstVert = 0;
    uint32_t VertCount = 0;
    Mat4 World {};
    uint64_t Signature = 0;
    std::shared_ptr<const GrassBatch> Grass;
    float Bounds[4] {};
    float Min[3] {}, Max[3] {};
    float GroundRgb[3] {};
};

struct SceneGeometry {
    std::vector<SurfaceVertex> Vertices;
    std::vector<SurfaceRange> Ranges;
    uint32_t Grass_At(const float* position) const;
};

struct DynamicCasterRef {
    const void* MeshKey = nullptr;
    Mat4 World {};
};

struct Lighting {
    uint64_t SceneKey = 0;
    const void* Camera = nullptr;
    float Ambient[3] {}, Direction[3] {}, Sun[3] {};
    float FillDirection[3] {}, FillColor[3] {};
    float Center[3] {}, Spacing = 0.0f, FloorZ = 0.0f;
    float Shelter = 0.0f;
    bool Stream = false;
    float Player[4] {};
    struct GrassActor {
        const void* Key;
        std::array<float, 4> Position;
    };
    std::vector<GrassActor> GrassActors;
    int FieldType = -1;
    static constexpr uint32_t kFragments = 8, kSteps = 16;
    static constexpr uint32_t kParticleLimit = kSteps * kFragments + 64;
    std::vector<GrassPatch> Branches;
    std::array<GrassStep, kSteps> Steps {};
    uint32_t Air_Particles(AirParticle* output, const float* eye, float tick, float wind = 1.0f) const;
    const void* Spring = nullptr;
    uint32_t SpringSeed = 0, LeafCount = 0;
    std::array<SpringLeaf, 8> Leaves {};
    void Float_Leaves(const StaticMeshCmd& water, const StaticVertex* vertices);
    static constexpr std::array<float, 2> kDefaultWind { 0.943f, 0.333f };
    std::array<float, 2> WindDirection = kDefaultWind;
    float WindHeight = std::numeric_limits<float>::lowest();
    float WindTime = 0.0f;
    float Rain = 0.0f;
    float FieldSpan = 0.0f;
    float Field[4] {};
    SkyProbe Sky {};
    const void* Cloud = nullptr;
    float CloudHeight = 0.0f;
    float CloudOrigin[2] {};
    float CloudProjection[2][4] {};
    float CloudScroll = 0.0f;
    DoorState Doors[4] {};
    std::vector<const void*> Backdrops;
    struct Face {
        const void* Mesh;
        float Center[3], InverseExtent[3];
        bool Upright;
    };
    std::vector<Face> Faces;
    std::vector<MeshTag> MeshTags;
    std::vector<Light> Lights;
    std::shared_ptr<const SceneGeometry> Geometry;
    std::vector<DynamicCasterRef> DynamicCasters;

    bool Project_Cloud(const StaticMeshCmd& mesh);

    bool Is_Backdrop(const void* mesh) const
    {
        return std::find(Backdrops.begin(), Backdrops.end(), mesh) != Backdrops.end();
    }

    bool Is_Field() const
    {
        return (SceneKey >> 63) != 0;
    }

    void Clear()
    {
        SceneKey = 0;
        Camera = nullptr;
        std::fill_n(Ambient, 3, 0.0f);
        std::fill_n(Direction, 3, 0.0f);
        std::fill_n(Sun, 3, 0.0f);
        std::fill_n(FillDirection, 3, 0.0f);
        std::fill_n(FillColor, 3, 0.0f);
        std::fill_n(Center, 3, 0.0f);
        Spacing = 0.0f;
        FloorZ = 0.0f;
        Shelter = 0.0f;
        Stream = false;
        Player[3] = 0.0f;
        GrassActors.clear();
        Branches.clear();
        FieldType = -1;
        Steps = {};
        Spring = nullptr;
        LeafCount = 0;
        WindDirection = kDefaultWind;
        WindHeight = std::numeric_limits<float>::lowest();
        Rain = 0.0f;
        FieldSpan = 0.0f;
        std::fill_n(Field, 4, 0.0f);
        Sky = {};
        Cloud = nullptr;
        CloudHeight = 0.0f;
        for (auto& door : Doors) {
            door = {};
        }
        Backdrops.clear();
        Faces.clear();
        MeshTags.clear();
        Lights.clear();
        Geometry.reset();
        DynamicCasters.clear();
    }
};

struct RenderFrame {
    uint64_t frame_id = 0;
    uint32_t tick_id = 0; // the game tick this frame was drawn in
    int screen_w = 512, screen_h = 448;
    uint32_t clear_rgba = 0xFF000000u;
    // UI mods' map picture (game.map / ui.map_image): the minimap layer's rectangle (its scissor),
    // whether any of its draws are in this frame, and whether they stay off the screen (a mod hides
    // the game's map and draws the picture itself).
    ScissorRect map_rect {};
    bool has_map = false, map_offscreen = false;
    // UI mods' portraits (character.portrait: the party's heads, port/game/heads.cpp): whether any
    // head is in this frame.
    bool has_heads = false;

    Lighting lighting;
    std::vector<CameraState> cameras;
    std::vector<DrawCommand> commands;
    std::vector<StaticMeshCmd> static_meshes;
    std::vector<SkinnedMeshCmd> skinned_meshes;
    std::vector<ShadowVolumeCmd> shadow_volumes;
    std::vector<DynamicPrimCmd> dynamic_prims;
    std::vector<PostFxCmd> post_fx;
    std::vector<Mat4> bone_pool;
    std::vector<StaticVertex> dynamic_verts;
    std::vector<UiVertex> ui_verts;
    std::vector<const void*> invalidated_meshes;

    void clear()
    {
        map_rect = {};
        has_map = false;
        map_offscreen = false;
        has_heads = false;
        lighting.Clear();
        cameras.clear(); commands.clear(); static_meshes.clear(); skinned_meshes.clear();
        shadow_volumes.clear(); dynamic_prims.clear(); post_fx.clear();
        bone_pool.clear(); dynamic_verts.clear(); ui_verts.clear(); invalidated_meshes.clear();
    }

    const MeshCmd* Mesh(const DrawCommand& draw) const
    {
        if (draw.kind == CommandKind::StaticMesh) {
            return &static_meshes[draw.index];
        }
        if (draw.kind == CommandKind::SkinnedMesh) {
            return &skinned_meshes[draw.index];
        }
        return nullptr;
    }

    const CameraState* find_camera(const void* id) const
    {
        for (const auto& c : cameras) if (c.camera_id == id) return &c;
        return nullptr;
    }
};

} // namespace render
