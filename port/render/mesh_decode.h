// The GPU renderers' mesh and texture preparation, shared by the native Vulkan renderer
// (port/vk/vk_assets.cpp) and the web build's WebGPU one (port/web/wgpu_renderer.cpp): skinned
// meshes and shadow volumes parsed from the game's csBoneData, and textures' mipmaps.
#pragma once

#include "render/scene_ir.h"

#include <array>
#include <cstdint>
#include <vector>

namespace render {

// VU adds 0x7fff to the signed flag before testing the ADC bit.
constexpr bool Skip_Triangle(int8_t flag)
{
    return flag > 0;
}

struct SkinInfluenceGpu {
    float px, py, pz, weight, nx, ny, nz;
    uint32_t bone_index;
};
static_assert(sizeof(SkinInfluenceGpu) == 32, "aligned GPU influence");

struct SkinnedVertMetaGpu {
    uint32_t first_inf, inf_count;
    float u, v;
    uint32_t rgba, pad;
};
static_assert(sizeof(SkinnedVertMetaGpu) == 24, "aligned GPU skinned vert meta");

struct ShadowFace { float v[3][3]; uint32_t normal_idx; };
struct ShadowEdge { float v[2][3]; uint32_t n0, n1; };
struct ShadowTopology {
    std::vector<std::array<float, 3>> normals;
    std::vector<ShadowFace> faces;
    std::vector<ShadowEdge> edges;
};

struct ShadowVolumeVertex { float px, py, pz, extrude; };
static_assert(sizeof(ShadowVolumeVertex) == 16, "packed shadow volume vertex");

// Decode_Mmat02's csBoneData (mc03b multi-bone or mc03m single-bone) as the skinning shader's
// arrays: influences, vertices, and the strip's triangles.
bool parse_skinned_cs_bone_data(const SkinnedMeshCmd& m,
    std::vector<SkinInfluenceGpu>& out_infs, std::vector<SkinnedVertMetaGpu>& out_verts, std::vector<uint32_t>& out_indices);

void Skin_UV_Range(const std::vector<SkinnedVertMetaGpu>& vertices, bool& unit_u, bool& unit_v);

bool Compute_Head_Bone_Bounds(const std::vector<SkinInfluenceGpu>& influences, uint32_t head_bone,
    float out_center[3], float out_inv_extent[3]);

// Pre-bake 50-degree creased smooth normals for dummy-normal static triangles and spherical foliage normals.
void Bake_Static_Mesh_Normals(StaticVertex* vertices, size_t vertex_count, const int8_t* tri_signs,
    bool is_lit, bool is_foliage);

// A shadow volume's faces and silhouette edges.
bool parse_shadow_cs_bone_data(const ShadowVolumeCmd& s, ShadowTopology& out);

// The volume's triangles for a light direction (caps and the silhouette's sides).
void build_shadow_vertices(const ShadowTopology& mesh, const float light_normal[3], bool flip_winding,
    std::vector<ShadowVolumeVertex>& out_verts);

// Contiguous RGBA8 subresources, from the base image down to 1x1.
struct MipChain {
    static constexpr uint32_t MaxLevels = 16;
    struct Level {
        uint32_t Width, Height;
        size_t Offset;
    };

    Level Levels[MaxLevels];
    uint32_t Count = 0;
    size_t Bytes = 0;

    MipChain(uint32_t width, uint32_t height, bool mipmaps = true);
    void Build(const uint8_t* rgba, std::vector<uint8_t>& pixels, bool uniform_alpha = false, bool omit_base = false) const;
};

} // namespace render
