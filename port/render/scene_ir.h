// Immutable per-game-frame high-level Scene IR consumed by the Vulkan renderer and interpolator.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace render {

// Immutable decoded PS2 texture (RGBA8 with PS2 0..128 alpha preserved) resolved at capture time.
struct DecodedTexture {
    uint64_t cache_id = 0;      // Unique monotonic ID for Vulkan GPU texture cache lookup
    uint64_t content_hash = 0;  // Hash of decoded RGBA8 pixels (deduplicates identical textures)
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;  // Tightly packed width * height * 4 (A8B8G8R8 / RGBA8)
};

using Mat4 = std::array<float, 16>; // Column-major 4x4 (matches VU0 sceVu0FMATRIX layout)

struct ScissorRect {
    int32_t x0 = 0, y0 = 0, x1 = 512, y1 = 448;
};

struct CameraState {
    uint64_t camera_id = 0;
    Mat4 world_view {};
    Mat4 view_screen {};
    float screen_w = 512.0f;
    float screen_h = 448.0f;
    bool valid = false;
};

struct StaticVertex {
    float px, py, pz;
    float nx, ny, nz;
    uint32_t rgba; // R8G8B8A8
    float u, v;
};
static_assert(sizeof(StaticVertex) == 36, "packed static vertex");

struct UiVertex {
    float x, y, z; // NDC x, y and Reverse-Z [0..1]
    float u, v;
    uint32_t rgba; // R8G8B8A8
    float uv_min_u, uv_min_v, uv_max_u, uv_max_v; // Per-sprite UV clamp bounds (unclamped = +-1e9)
};
static_assert(sizeof(UiVertex) == 40, "packed UI vertex");

enum class CommandKind : uint8_t {
    StaticMesh = 0,
    SkinnedMesh = 1,
    ShadowVolume = 2,
    ShadowComposite = 3,
    DynamicPrim = 4, // Raw GIF strips/sprites/lines/effects captured in exact layer order
    PostFx = 5,
};

struct MaterialState {
    uint64_t tex_key = 0;
    uint64_t clut_key = 0;
    uint64_t tex0 = 0;
    uint64_t tex1 = 0;
    uint64_t clamp = 0;
    uint64_t alpha = 0;
    uint64_t test = 0;
    uint64_t zbuf = 0;
    uint32_t prim = 0;
    float transparency = 1.0f;
    float uv_offset[2] = { 0.0f, 0.0f };
    bool is_water_refract = false;
    std::shared_ptr<const DecodedTexture> decoded_tex;
};

struct StaticMeshCmd {
    uint64_t instance_id = 0;
    uint64_t camera_id = 0;
    uint64_t mesh_key = 0;
    Mat4 local_world {};
    Mat4 light_normal {};
    Mat4 light_color {};
    float fog[4] = {};
    uint32_t fog_color = 0;
    float vertex_scale = 1.0f;
    uint32_t vertex_num = 0;
    uint32_t model_type = 0;
    bool dynamic_verts = false;
    MaterialState mat {};
    ScissorRect scissor {};

    // Source pointers (valid during capture; dynamic meshes copy vertices into dynamic_verts_pool)
    uint32_t dynamic_first_vert = 0;
    uint32_t dynamic_vert_count = 0;
    bool dyn_uv_unit_u = false;
    bool dyn_uv_unit_v = false;
    // Immutable source pointers for static mesh cache build on first use
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
};

struct SkinnedMeshCmd {
    uint64_t instance_id = 0;
    uint64_t camera_id = 0;
    uint64_t mesh_key = 0;
    Mat4 local_world {};
    Mat4 light_normal {};
    Mat4 light_color {};
    float fog[4] = {};
    uint32_t fog_color = 0;
    uint32_t vertex_num = 0;
    uint32_t offset_num = 0;
    uint32_t bone_flag = 0;
    uint32_t bone_first = 0; // Index into RenderFrame::bone_pool
    uint32_t bone_count = 0;
    MaterialState mat {};
    ScissorRect scissor {};
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
};

struct ShadowVolumeCmd {
    uint64_t instance_id = 0;
    uint64_t camera_id = 0;
    uint64_t mesh_key = 0;
    Mat4 local_world {};
    float light_normal[4] = {};
    float shadow_vector[4] = {};
    float vertex_scale = 1.0f;
    int shadow_type = 1;
    int shadow_alpha = 64;
    uint32_t normal_count = 0;
    ScissorRect scissor {};
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
};

struct DynamicPrimCmd {
    uint32_t first_vert = 0; // Index into RenderFrame::ui_verts
    uint32_t vert_count = 0;
    bool is_lines = false;
    bool is_2d = true;
    MaterialState mat {};
    ScissorRect scissor {};
};

struct PostFxCmd {
    int kind = 0; // PcVkPostFxKind
    int blend_type = 0;
    uint32_t color = 0;
    float z_pos = 3000.0f;
    float cx = 0.0f, cy = 0.0f;
    float sx = 1.0f, sy = 1.0f;
    float ox = 0.0f, oy = 0.0f;
    float roll = 0.0f;
    float proj_a = 0.0f, proj_b = 1.0f;
    ScissorRect scissor {};
};

struct DrawCommand {
    CommandKind kind = CommandKind::StaticMesh;
    uint32_t index = 0; // Index into corresponding typed array in RenderFrame
};

struct RenderFrame {
    uint64_t frame_id = 0;
    int screen_w = 512;
    int screen_h = 448;
    uint32_t clear_rgba = 0xFF000000u;
    bool has_3d = false;
    bool has_shadows = false;
    int max_shadow_alpha = 0;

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
    std::vector<uint64_t> invalidated_meshes;

    void clear()
    {
        cameras.clear();
        commands.clear();
        static_meshes.clear();
        skinned_meshes.clear();
        shadow_volumes.clear();
        dynamic_prims.clear();
        post_fx.clear();
        bone_pool.clear();
        dynamic_verts.clear();
        ui_verts.clear();
        invalidated_meshes.clear();
        has_3d = false;
        has_shadows = false;
        max_shadow_alpha = 0;
    }

    const CameraState* find_camera(uint64_t id) const
    {
        for (const auto& c : cameras) {
            if (c.camera_id == id) return &c;
        }
        return nullptr;
    }
};

} // namespace render
