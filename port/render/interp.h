// Crack-free high-framerate transform, camera, and skeletal interpolation (Phase 5).
// Eliminates all world cracks by computing a single shared interpolated VP(t) per camera
// and applying exact TRS (pos lerp + quat slerp + scale lerp) to matched InstanceIDs and bones.
#pragma once

#include "render/scene_ir.h"

#include <unordered_map>
#include <unordered_set>

namespace render {

struct InterpContext {
    float alpha = 1.0f; // Interpolation factor in [0, 1] (1.0 = snap to curr)
    bool enabled = false;

    // Shared interpolated View-Projection (Vulkan NDC Reverse-Z) per camera_id.
    // Every adjacent static world chunk uses the EXACT same Mat4 -> zero cracks/seams!
    std::unordered_map<uint64_t, Mat4> camera_vp;
    std::unordered_set<uint64_t> cut_cameras;

    // Previous-frame lookup tables keyed by exact InstanceID (ccObj*).
    std::unordered_map<uint64_t, const StaticMeshCmd*> prev_static;
    std::unordered_map<uint64_t, const SkinnedMeshCmd*> prev_skinned;
    std::unordered_map<uint64_t, const ShadowVolumeCmd*> prev_shadow;
    const RenderFrame* prev_frame = nullptr;

    bool is_camera_cut(uint64_t camera_id) const
    {
        return cut_cameras.find(camera_id) != cut_cameras.end();
    }
};

// Build shared camera VP(t) matrices and InstanceID lookup maps for this display frame.
// Automatically detects camera cuts / teleports and snaps alpha -> 1.0 to avoid smear.
void build_interp_context(const RenderFrame* prev, const RenderFrame& curr, float alpha, bool enable_interp, InterpContext& out);

// Convert PS2 GS view_screen * world_view into Vulkan clip space (Reverse-Z: near=1, far=0).
Mat4 build_vk_vp(const Mat4& world_view, const Mat4& view_screen, float screen_w, float screen_h);

// Multiply column-major 4x4 matrices: out = a * b.
Mat4 mul_mat4(const Mat4& a, const Mat4& b);

// TRS interpolation between two affine 4x4 matrices (pos lerp + quat slerp + scale lerp).
Mat4 interp_trs(const Mat4& a, const Mat4& b, float t);

// Resolve interpolated local_world for a static/skinned/shadow object (or curr if unmatched/teleported).
Mat4 resolve_object_matrix(const InterpContext& ctx, uint64_t instance_id, const Mat4& curr_lw, const Mat4* prev_lw,
    uint64_t camera_id = 0);

// Resolve interpolated bone matrices for a skinned character.
void resolve_bones(const InterpContext& ctx, const SkinnedMeshCmd& curr, const RenderFrame& curr_frame,
    std::vector<Mat4>& out_bones);

} // namespace render
