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
    std::vector<std::pair<const void*, Mat4>> camera_vp;
    Mat4 lighting_view {}, inverse_view_projection {};
    std::vector<const void*> cut_cameras;
    std::unordered_map<const void*, const StaticMeshCmd*> prev_static;
    std::unordered_map<const void*, const SkinnedMeshCmd*> prev_skinned;
    std::unordered_map<const void*, const ShadowVolumeCmd*> prev_shadow;
    const RenderFrame* prev_frame = nullptr;

    const Mat4* find_camera_vp(const void* id) const
    {
        for (const auto& [camera, matrix] : camera_vp) {
            if (camera == id) {
                return &matrix;
            }
        }
        return nullptr;
    }
    bool is_camera_cut(const void* id) const
    {
        for (const void* camera : cut_cameras) {
            if (camera == id) {
                return true;
            }
        }
        return false;
    }
};

void build_interp_context(const RenderFrame* prev, const RenderFrame& curr, float alpha, bool enable_interp, InterpContext& out);
Mat4 build_vk_vp(const Mat4& world_view, const Mat4& view_screen, float screen_w, float screen_h);
Mat4 mul_mat4(const Mat4& a, const Mat4& b);
Mat4 interp_trs(const Mat4& a, const Mat4& b, float t);
template <typename Command>
Mat4 Object_Matrix(const InterpContext& context, const std::unordered_map<const void*, const Command*>& previous, const Command& command)
{
    const auto& current = command.local_world;
    if (!context.enabled || !command.instance_id || (command.camera_id && context.is_camera_cut(command.camera_id))) {
        return current;
    }
    const auto found = previous.find(command.instance_id);
    if (found == previous.end()) {
        return current;
    }
    const auto& prior = found->second->local_world;
    const float x = current[12] - prior[12];
    const float y = current[13] - prior[13];
    const float z = current[14] - prior[14];
    return x * x + y * y + z * z > 1200.0f * 1200.0f ? current : interp_trs(prior, current, context.alpha);
}

void resolve_bones(const InterpContext& ctx, const SkinnedMeshCmd& curr, const RenderFrame& curr_frame, std::vector<Mat4>& out_bones);

} // namespace render
