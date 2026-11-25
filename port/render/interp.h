// Crack-free high-FPS transform, camera, and skeletal interpolation.
#pragma once

#include "render/scene_ir.h"

#include <unordered_map>
#include <utility>
#include <vector>

namespace render {

struct InterpContext {
    float alpha = 1.0f;
    bool enabled = false;
    std::vector<std::pair<uint64_t, Mat4>> camera_vp;
    std::vector<uint64_t> cut_cameras;
    std::unordered_map<uint64_t, const StaticMeshCmd*> prev_static;
    std::unordered_map<uint64_t, const SkinnedMeshCmd*> prev_skinned;
    std::unordered_map<uint64_t, const ShadowVolumeCmd*> prev_shadow;
    const RenderFrame* prev_frame = nullptr;

    const Mat4* find_camera_vp(uint64_t id) const
    {
        for (const auto& [k, m] : camera_vp) if (k == id) return &m;
        return nullptr;
    }
    bool is_camera_cut(uint64_t id) const
    {
        for (uint64_t c : cut_cameras) if (c == id) return true;
        return false;
    }
};

void build_interp_context(const RenderFrame* prev, const RenderFrame& curr, float alpha, bool enable_interp, InterpContext& out);
Mat4 build_vk_vp(const Mat4& world_view, const Mat4& view_screen, float screen_w, float screen_h);
Mat4 mul_mat4(const Mat4& a, const Mat4& b);
Mat4 interp_trs(const Mat4& a, const Mat4& b, float t);
Mat4 resolve_object_matrix(const InterpContext& ctx, uint64_t instance_id, const Mat4& curr_lw, const Mat4* prev_lw, uint64_t camera_id = 0);
void resolve_bones(const InterpContext& ctx, const SkinnedMeshCmd& curr, const RenderFrame& curr_frame, std::vector<Mat4>& out_bones);

} // namespace render
