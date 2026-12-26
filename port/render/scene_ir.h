// Immutable per-game-frame high-level Scene IR consumed by the Vulkan renderer and interpolator.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace render {

struct DecodedTexture {
    uint64_t content_hash = 0;
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba; // width * height * 4 (PS2 0..128 alpha preserved)
    std::shared_ptr<const std::vector<uint32_t>> rgba_shared; // a texture pack's pixels, shared with it (rgba stays empty)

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

// The three light directions as vectors, for the mesh shader. Some phone drivers (Adreno) read a
// matrix's columns where a shader asks for its rows, so the rows are picked out here.
inline void light_rows(const Mat4& m, float (&rows)[3][4])
{
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 4; col++) rows[row][col] = m[4 * col + row];
}

struct ScissorRect {
    int32_t x0 = 0, y0 = 0, x1 = 512, y1 = 448;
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
    uint8_t fb_sample = 0; // 0=texture, 1=water, 2=current scene, 3=previous tick
    std::shared_ptr<const DecodedTexture> decoded_tex;
};

struct StaticMeshCmd {
    const void* instance_id = nullptr;
    const void* camera_id = nullptr;
    const void* mesh_key = nullptr;
    Mat4 local_world {}, light_normal {}, light_color {};
    float fog[4] = {};
    uint32_t fog_color = 0;
    float vertex_scale = 1.0f;
    uint32_t vertex_num = 0, model_type = 0;
    bool dynamic_verts = false;
    MaterialState mat {};
    ScissorRect scissor {};
    uint32_t dynamic_first_vert = 0, dynamic_vert_count = 0;
    bool dyn_uv_unit_u = false, dyn_uv_unit_v = false;
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
    int8_t head = -1; // a portrait's slot (its view is a heads layer's, port/game/heads.cpp): drawn into the heads picture, not the scene
};

struct SkinnedMeshCmd {
    const void* instance_id = nullptr;
    const void* camera_id = nullptr;
    const void* mesh_key = nullptr;
    Mat4 local_world {}, light_normal {}, light_color {};
    float fog[4] = {};
    uint32_t fog_color = 0;
    uint32_t vertex_num = 0, offset_num = 0, bone_flag = 0;
    uint32_t bone_first = 0, bone_count = 0;
    MaterialState mat {};
    ScissorRect scissor {};
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
    int8_t head = -1; // (as StaticMeshCmd's)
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
};

struct DrawCommand {
    CommandKind kind = CommandKind::StaticMesh;
    uint32_t index = 0;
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
        cameras.clear(); commands.clear(); static_meshes.clear(); skinned_meshes.clear();
        shadow_volumes.clear(); dynamic_prims.clear(); post_fx.clear();
        bone_pool.clear(); dynamic_verts.clear(); ui_verts.clear(); invalidated_meshes.clear();
    }

    const CameraState* find_camera(const void* id) const
    {
        for (const auto& c : cameras) if (c.camera_id == id) return &c;
        return nullptr;
    }
};

} // namespace render
