// The GPU renderers' mesh and texture preparation, shared by the native Vulkan renderer
// (port/vk/vk_assets.cpp) and the web build's WebGPU one (port/web/wgpu_renderer.cpp): skinned
// meshes and shadow volumes parsed from the game's csBoneData, and textures' mipmaps.
#pragma once

#include "render/scene_ir.h"

#include <array>
#include <cstdint>
#include <vector>

namespace render {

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

// A shadow volume's faces and silhouette edges.
bool parse_shadow_cs_bone_data(const ShadowVolumeCmd& s, ShadowTopology& out);

// The volume's triangles for a light direction (caps and the silhouette's sides).
void build_shadow_vertices(const ShadowTopology& mesh, const float light_normal[3], bool flip_winding,
    std::vector<ShadowVolumeVertex>& out_verts);

// The number of mipmap levels of a w x h texture (16 at most).
uint32_t mip_level_count(uint32_t w, uint32_t h);

// The RGBA8 texture and its mipmaps, one after the other (each level half the last, at least 1x1),
// made with an alpha-weighted box filter: transparent texels don't darken their neighbours.
// levels[i] = { width, height, byte offset into out }.
struct MipLevel { uint32_t w, h; size_t offset; };
void build_mip_chain(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t levels,
    std::vector<uint8_t>& out, MipLevel* out_levels);

} // namespace render
