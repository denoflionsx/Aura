// Crack-free high-framerate transform, camera, and skeletal interpolation.
#include "render/interp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace render {

namespace {

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

struct Trs {
    float tx = 0, ty = 0, tz = 0;
    float sx = 1, sy = 1, sz = 1;
    Quat q;
    bool valid = true;
};

float len3(float x, float y, float z)
{
    return std::sqrt(x * x + y * y + z * z);
}

Quat mat3_to_quat(float m00, float m01, float m02,
                  float m10, float m11, float m12,
                  float m20, float m21, float m22)
{
    Quat q;
    float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    }
    else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m00 - m11 - m22)) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    }
    else if (m11 > m22) {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m11 - m00 - m22)) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    }
    else {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m22 - m00 - m11)) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n > 1e-8f) {
        q.x /= n; q.y /= n; q.z /= n; q.w /= n;
    }
    return q;
}

Quat slerp(Quat a, Quat b, float t)
{
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (dot < 0.0f) {
        dot = -dot;
        b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w;
    }
    if (dot > 0.9995f) {
        Quat r {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        };
        float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        if (n > 1e-8f) { r.x /= n; r.y /= n; r.z /= n; r.w /= n; }
        return r;
    }
    float theta0 = std::acos(std::clamp(dot, -1.0f, 1.0f));
    float theta = theta0 * t;
    float sin_theta = std::sin(theta);
    float sin_theta0 = std::sin(theta0);
    float s0 = std::cos(theta) - dot * sin_theta / sin_theta0;
    float s1 = sin_theta / sin_theta0;
    return { s0 * a.x + s1 * b.x, s0 * a.y + s1 * b.y, s0 * a.z + s1 * b.z, s0 * a.w + s1 * b.w };
}

Trs decompose_trs(const Mat4& m)
{
    Trs r;
    r.tx = m[12]; r.ty = m[13]; r.tz = m[14];
    r.sx = len3(m[0], m[1], m[2]);
    r.sy = len3(m[4], m[5], m[6]);
    r.sz = len3(m[8], m[9], m[10]);

    if (r.sx < 1e-6f || r.sy < 1e-6f || r.sz < 1e-6f) {
        r.valid = false;
        return r;
    }
    // Check handedness (negative determinant -> flip sx)
    float det = m[0] * (m[5] * m[10] - m[6] * m[9])
              - m[4] * (m[1] * m[10] - m[2] * m[9])
              + m[8] * (m[1] * m[6]  - m[2] * m[5]);
    if (det < 0.0f) {
        r.sx = -r.sx;
    }

    // Column-major m[col*4 + row]: r00=m[0]/sx, r10=m[1]/sx, r20=m[2]/sx
    float r00 = m[0] / r.sx, r10 = m[1] / r.sx, r20 = m[2] / r.sx;
    float r01 = m[4] / r.sy, r11 = m[5] / r.sy, r21 = m[6] / r.sy;
    float r02 = m[8] / r.sz, r12 = m[9] / r.sz, r22 = m[10] / r.sz;
    r.q = mat3_to_quat(r00, r01, r02, r10, r11, r12, r20, r21, r22);
    return r;
}

Mat4 compose_trs(const Trs& r)
{
    float xx = r.q.x * r.q.x, yy = r.q.y * r.q.y, zz = r.q.z * r.q.z;
    float xy = r.q.x * r.q.y, xz = r.q.x * r.q.z, yz = r.q.y * r.q.z;
    float wx = r.q.w * r.q.x, wy = r.q.w * r.q.y, wz = r.q.w * r.q.z;

    Mat4 m {};
    m[0]  = (1.0f - 2.0f * (yy + zz)) * r.sx;
    m[1]  = (2.0f * (xy + wz)) * r.sx;
    m[2]  = (2.0f * (xz - wy)) * r.sx;
    m[3]  = 0.0f;

    m[4]  = (2.0f * (xy - wz)) * r.sy;
    m[5]  = (1.0f - 2.0f * (xx + zz)) * r.sy;
    m[6]  = (2.0f * (yz + wx)) * r.sy;
    m[7]  = 0.0f;

    m[8]  = (2.0f * (xz + wy)) * r.sz;
    m[9]  = (2.0f * (yz - wx)) * r.sz;
    m[10] = (1.0f - 2.0f * (xx + yy)) * r.sz;
    m[11] = 0.0f;

    m[12] = r.tx;
    m[13] = r.ty;
    m[14] = r.tz;
    m[15] = 1.0f;
    return m;
}

bool invert_affine(const Mat4& m, Mat4& out)
{
    float a00 = m[0], a10 = m[1], a20 = m[2];
    float a01 = m[4], a11 = m[5], a21 = m[6];
    float a02 = m[8], a12 = m[9], a22 = m[10];

    float c00 = a11 * a22 - a12 * a21;
    float c01 = a02 * a21 - a01 * a22;
    float c02 = a01 * a12 - a02 * a11;

    float det = a00 * c00 + a10 * c01 + a20 * c02;
    if (std::fabs(det) < 1e-12f) {
        return false;
    }
    float inv_det = 1.0f / det;

    float c10 = a12 * a20 - a10 * a22;
    float c11 = a00 * a22 - a02 * a20;
    float c12 = a02 * a10 - a00 * a12;

    float c20 = a10 * a21 - a11 * a20;
    float c21 = a01 * a20 - a00 * a21;
    float c22 = a00 * a11 - a01 * a10;

    out[0]  = c00 * inv_det; out[1]  = c10 * inv_det; out[2]  = c20 * inv_det; out[3]  = 0.0f;
    out[4]  = c01 * inv_det; out[5]  = c11 * inv_det; out[6]  = c21 * inv_det; out[7]  = 0.0f;
    out[8]  = c02 * inv_det; out[9]  = c12 * inv_det; out[10] = c22 * inv_det; out[11] = 0.0f;

    float tx = m[12], ty = m[13], tz = m[14];
    out[12] = -(out[0] * tx + out[4] * ty + out[8]  * tz);
    out[13] = -(out[1] * tx + out[5] * ty + out[9]  * tz);
    out[14] = -(out[2] * tx + out[6] * ty + out[10] * tz);
    out[15] = 1.0f;
    return true;
}

bool is_camera_pose_cut(const Mat4& cam_world_a, const Mat4& cam_world_b)
{
    // Compare TRUE world-space camera eye position (not world_view's -R*eye, which swings by |eye|*dtheta
    // when turning in large Field/Dungeon coordinates!).
    float dx = cam_world_b[12] - cam_world_a[12];
    float dy = cam_world_b[13] - cam_world_a[13];
    float dz = cam_world_b[14] - cam_world_a[14];
    float dist_sq = dx * dx + dy * dy + dz * dz;
    if (dist_sq > 1200.0f * 1200.0f) {
        return true;
    }
    // Check normalized camera basis axes (~70 deg single-tick snap catches cutscene cuts while
    // allowing smooth interpolation during fast mouse/stick turns).
    auto axis_dot = [](const Mat4& a, const Mat4& b, int col) {
        int i = col * 4;
        float la = len3(a[i], a[i + 1], a[i + 2]);
        float lb = len3(b[i], b[i + 1], b[i + 2]);
        if (la < 1e-6f || lb < 1e-6f) return 0.0f;
        return (a[i] * b[i] + a[i + 1] * b[i + 1] + a[i + 2] * b[i + 2]) / (la * lb);
    };
    if (axis_dot(cam_world_a, cam_world_b, 0) < 0.35f
        || axis_dot(cam_world_a, cam_world_b, 1) < 0.35f
        || axis_dot(cam_world_a, cam_world_b, 2) < 0.35f) {
        return true;
    }
    return false;
}

} // namespace

Mat4 mul_mat4(const Mat4& a, const Mat4& b)
{
    Mat4 r {};
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            r[col * 4 + row] = a[0 * 4 + row] * b[col * 4 + 0]
                             + a[1 * 4 + row] * b[col * 4 + 1]
                             + a[2 * 4 + row] * b[col * 4 + 2]
                             + a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    return r;
}

Mat4 build_vk_vp(const Mat4& world_view, const Mat4& view_screen, float screen_w, float screen_h)
{
    // PS2 world_screen maps world -> homogeneous GS coords:
    //   x_gs = clip_gs.x / clip_gs.w  in [2048 - screen_w/2, 2048 + screen_w/2]
    //   y_gs = clip_gs.y / clip_gs.w  in [2048 - screen_h/2, 2048 + screen_h/2]
    //   z_gs = clip_gs.z / clip_gs.w  in [1, 268435456] (ccView::zmax = 2^28, already Reverse-Z!)
    // GS_to_NDC converts GS homogeneous coords directly into Vulkan NDC (Y-down, Reverse-Z [0..1]):
    float inv_hw = 2.0f / std::max(1.0f, screen_w);
    float inv_hh = 2.0f / std::max(1.0f, screen_h);
    constexpr float kInvZMax = 1.0f / 268435456.0f;

    Mat4 gs_to_ndc {};
    gs_to_ndc[0]  = inv_hw;
    gs_to_ndc[5]  = inv_hh;
    gs_to_ndc[10] = kInvZMax;
    gs_to_ndc[12] = -2048.0f * inv_hw;
    gs_to_ndc[13] = -2048.0f * inv_hh;
    gs_to_ndc[15] = 1.0f;

    Mat4 proj_vk = mul_mat4(gs_to_ndc, view_screen);
    return mul_mat4(proj_vk, world_view);
}

Mat4 interp_trs(const Mat4& a, const Mat4& b, float t)
{
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    Trs ta = decompose_trs(a);
    Trs tb = decompose_trs(b);
    if (!ta.valid || !tb.valid) {
        return b;
    }
    Trs r;
    r.tx = ta.tx + (tb.tx - ta.tx) * t;
    r.ty = ta.ty + (tb.ty - ta.ty) * t;
    r.tz = ta.tz + (tb.tz - ta.tz) * t;
    r.sx = ta.sx + (tb.sx - ta.sx) * t;
    r.sy = ta.sy + (tb.sy - ta.sy) * t;
    r.sz = ta.sz + (tb.sz - ta.sz) * t;
    r.q = slerp(ta.q, tb.q, t);
    return compose_trs(r);
}

void build_interp_context(const RenderFrame* prev, const RenderFrame& curr, float alpha, bool enable_interp, InterpContext& out)
{
    out.camera_vp.clear();
    out.cut_cameras.clear();
    out.prev_static.clear();
    out.prev_skinned.clear();
    out.prev_shadow.clear();
    out.prev_frame = prev;

    alpha = std::clamp(alpha, 0.0f, 1.0f);
    bool active = enable_interp && prev != nullptr && alpha < 0.999f;

    out.enabled = active;
    out.alpha = active ? alpha : 1.0f;

    // Compute ONE shared VP(t) per camera_id so all adjacent static world chunks transform identically.
    // Invert world_view -> camera-to-world pose before cut detection & TRS interpolation, then re-invert
    // so rotating far from world origin (Field/Dungeon) never triggers false cuts or parabolic drift!
    for (const auto& cc : curr.cameras) {
        Mat4 wv = cc.world_view;
        Mat4 vs = cc.view_screen;
        if (active) {
            if (const CameraState* pc = prev->find_camera(cc.camera_id)) {
                Mat4 cam_a {}, cam_b {};
                if (invert_affine(pc->world_view, cam_a) && invert_affine(cc.world_view, cam_b)) {
                    if (is_camera_pose_cut(cam_a, cam_b)) {
                        out.cut_cameras.insert(cc.camera_id);
                    }
                    else {
                        Mat4 cam_t = interp_trs(cam_a, cam_b, alpha);
                        Mat4 wv_t {};
                        if (invert_affine(cam_t, wv_t)) {
                            wv = wv_t;
                        }
                        // Smoothly lerp projection (FOV / zoom) elements
                        for (int i = 0; i < 16; i++) {
                            vs[i] = pc->view_screen[i] + (cc.view_screen[i] - pc->view_screen[i]) * alpha;
                        }
                    }
                }
                else {
                    out.cut_cameras.insert(cc.camera_id);
                }
            }
        }
        out.camera_vp[cc.camera_id] = build_vk_vp(wv, vs, cc.screen_w, cc.screen_h);
    }

    if (active) {
        out.prev_static.reserve(prev->static_meshes.size());
        for (const auto& m : prev->static_meshes) {
            if (m.instance_id != 0) {
                out.prev_static[m.instance_id] = &m;
            }
        }
        out.prev_skinned.reserve(prev->skinned_meshes.size());
        for (const auto& s : prev->skinned_meshes) {
            if (s.instance_id != 0) {
                out.prev_skinned[s.instance_id] = &s;
            }
        }
        out.prev_shadow.reserve(prev->shadow_volumes.size());
        for (const auto& sh : prev->shadow_volumes) {
            if (sh.instance_id != 0) {
                out.prev_shadow[sh.instance_id] = &sh;
            }
        }
    }
}

Mat4 resolve_object_matrix(const InterpContext& ctx, uint64_t instance_id, const Mat4& curr_lw, const Mat4* prev_lw,
    uint64_t camera_id)
{
    if (!ctx.enabled || instance_id == 0 || !prev_lw || (camera_id != 0 && ctx.is_camera_cut(camera_id))) {
        return curr_lw;
    }
    // Teleport guard: if object moved > 1200 units in a single tick, snap.
    float dx = curr_lw[12] - (*prev_lw)[12];
    float dy = curr_lw[13] - (*prev_lw)[13];
    float dz = curr_lw[14] - (*prev_lw)[14];
    if (dx * dx + dy * dy + dz * dz > 1200.0f * 1200.0f) {
        return curr_lw;
    }
    return interp_trs(*prev_lw, curr_lw, ctx.alpha);
}

void resolve_bones(const InterpContext& ctx, const SkinnedMeshCmd& curr, const RenderFrame& curr_frame,
    std::vector<Mat4>& out_bones)
{
    out_bones.resize(curr.bone_count);
    const SkinnedMeshCmd* prev_cmd = nullptr;
    if (ctx.enabled && ctx.prev_frame && curr.instance_id != 0 && !ctx.is_camera_cut(curr.camera_id)) {
        auto it = ctx.prev_skinned.find(curr.instance_id);
        if (it != ctx.prev_skinned.end() && it->second->bone_count == curr.bone_count) {
            prev_cmd = it->second;
        }
    }

    for (uint32_t i = 0; i < curr.bone_count; i++) {
        const Mat4& cb = curr_frame.bone_pool[curr.bone_first + i];
        if (prev_cmd) {
            const Mat4& pb = ctx.prev_frame->bone_pool[prev_cmd->bone_first + i];
            out_bones[i] = interp_trs(pb, cb, ctx.alpha);
        }
        else {
            out_bones[i] = cb;
        }
    }
}

} // namespace render
