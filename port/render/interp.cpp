// Crack-free high-FPS transform, camera, and skeletal interpolation.
#include "render/interp.h"

#include <algorithm>
#include <cmath>

namespace render {

namespace {

bool Invert_Mat4(const Mat4& m, Mat4& out)
{
    float inv[16];
    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];

    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];

    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];

    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11] - m[4]*m[3]*m[9]  - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10] + m[4]*m[2]*m[9]  + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(std::fabs(det) > 1e-12f)) {
        return false;
    }
    const float inv_det = 1.0f / det;
    for (int index = 0; index < 16; ++index) {
        out[index] = inv[index] * inv_det;
    }
    return true;
}

struct Quat { float x = 0, y = 0, z = 0, w = 1; };
struct Trs { float tx = 0, ty = 0, tz = 0, sx = 1, sy = 1, sz = 1; Quat q; bool valid = true; };

inline float len3(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

Quat norm_quat(Quat q)
{
    float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return n > 1e-8f ? Quat { q.x / n, q.y / n, q.z / n, q.w / n } : q;
}

Quat mat3_to_quat(float m00, float m01, float m02, float m10, float m11, float m12, float m20, float m21, float m22)
{
    Quat q;
    float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        float s = std::sqrt(tr + 1.0f) * 2.0f;
        q = { (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s };
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m00 - m11 - m22)) * 2.0f;
        q = { 0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s };
    } else if (m11 > m22) {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m11 - m00 - m22)) * 2.0f;
        q = { (m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s };
    } else {
        float s = std::sqrt(std::max(1e-12f, 1.0f + m22 - m00 - m11)) * 2.0f;
        q = { (m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s };
    }
    return norm_quat(q);
}

Quat slerp(Quat a, Quat b, float t)
{
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (dot < 0.0f) { dot = -dot; b = { -b.x, -b.y, -b.z, -b.w }; }
    if (dot > 0.9995f) return norm_quat({ lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t), lerpf(a.w, b.w, t) });
    float th0 = std::acos(std::clamp(dot, -1.0f, 1.0f)), th = th0 * t, s1 = std::sin(th) / std::sin(th0);
    float s0 = std::cos(th) - dot * s1;
    return { s0 * a.x + s1 * b.x, s0 * a.y + s1 * b.y, s0 * a.z + s1 * b.z, s0 * a.w + s1 * b.w };
}

Trs decompose_trs(const Mat4& m)
{
    Trs r;
    r.tx = m[12]; r.ty = m[13]; r.tz = m[14];
    r.sx = len3(m[0], m[1], m[2]); r.sy = len3(m[4], m[5], m[6]); r.sz = len3(m[8], m[9], m[10]);
    if (r.sx < 1e-6f || r.sy < 1e-6f || r.sz < 1e-6f) { r.valid = false; return r; }
    float det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]);
    if (det < 0.0f) r.sx = -r.sx;
    r.q = mat3_to_quat(m[0] / r.sx, m[4] / r.sy, m[8] / r.sz, m[1] / r.sx, m[5] / r.sy, m[9] / r.sz, m[2] / r.sx, m[6] / r.sy, m[10] / r.sz);
    return r;
}

Mat4 compose_trs(const Trs& r)
{
    float xx = r.q.x * r.q.x, yy = r.q.y * r.q.y, zz = r.q.z * r.q.z;
    float xy = r.q.x * r.q.y, xz = r.q.x * r.q.z, yz = r.q.y * r.q.z;
    float wx = r.q.w * r.q.x, wy = r.q.w * r.q.y, wz = r.q.w * r.q.z;
    return {
        (1.0f - 2.0f * (yy + zz)) * r.sx, (2.0f * (xy + wz)) * r.sx, (2.0f * (xz - wy)) * r.sx, 0.0f,
        (2.0f * (xy - wz)) * r.sy, (1.0f - 2.0f * (xx + zz)) * r.sy, (2.0f * (yz + wx)) * r.sy, 0.0f,
        (2.0f * (xz + wy)) * r.sz, (2.0f * (yz - wx)) * r.sz, (1.0f - 2.0f * (xx + yy)) * r.sz, 0.0f,
        r.tx, r.ty, r.tz, 1.0f
    };
}

bool invert_affine(const Mat4& m, Mat4& out)
{
    float a00 = m[0], a10 = m[1], a20 = m[2], a01 = m[4], a11 = m[5], a21 = m[6], a02 = m[8], a12 = m[9], a22 = m[10];
    float c00 = a11 * a22 - a12 * a21, c01 = a02 * a21 - a01 * a22, c02 = a01 * a12 - a02 * a11;
    float det = a00 * c00 + a10 * c01 + a20 * c02;
    if (std::fabs(det) < 1e-12f) return false;
    float inv = 1.0f / det;
    float c10 = a12 * a20 - a10 * a22, c11 = a00 * a22 - a02 * a20, c12 = a02 * a10 - a00 * a12;
    float c20 = a10 * a21 - a11 * a20, c21 = a01 * a20 - a00 * a21, c22 = a00 * a11 - a01 * a10;
    out = {
        c00 * inv, c10 * inv, c20 * inv, 0.0f,
        c01 * inv, c11 * inv, c21 * inv, 0.0f,
        c02 * inv, c12 * inv, c22 * inv, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    for (int r = 0; r < 3; r++) out[12 + r] = -(out[r] * m[12] + out[4 + r] * m[13] + out[8 + r] * m[14]);
    return true;
}

bool is_camera_pose_cut(const Mat4& a, const Mat4& b)
{
    float dx = b[12] - a[12], dy = b[13] - a[13], dz = b[14] - a[14];
    if (dx * dx + dy * dy + dz * dz > 1200.0f * 1200.0f) return true;
    for (int col = 0; col < 3; col++) {
        int i = col * 4;
        float la = len3(a[i], a[i + 1], a[i + 2]), lb = len3(b[i], b[i + 1], b[i + 2]);
        if (la < 1e-6f || lb < 1e-6f || (a[i] * b[i] + a[i + 1] * b[i + 1] + a[i + 2] * b[i + 2]) / (la * lb) < 0.35f)
            return true;
    }
    return false;
}

template <typename T>
void index_prev(const std::vector<T>& src, std::unordered_map<const void*, const T*>& dst)
{
    dst.reserve(src.size());
    for (const auto& item : src) {
        if (item.instance_id) {
            dst[item.instance_id] = &item;
        }
    }
}

} // namespace

Mat4 mul_mat4(const Mat4& a, const Mat4& b)
{
    Mat4 r {};
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            r[c * 4 + row] = a[row] * b[c * 4] + a[4 + row] * b[c * 4 + 1] + a[8 + row] * b[c * 4 + 2] + a[12 + row] * b[c * 4 + 3];
    return r;
}

Mat4 build_vk_vp(const Mat4& world_view, const Mat4& view_screen, float screen_w, float screen_h)
{
    float inv_hw = 2.0f / std::max(1.0f, screen_w), inv_hh = 2.0f / std::max(1.0f, screen_h);
    Mat4 gs_to_ndc {};
    gs_to_ndc[0] = inv_hw; gs_to_ndc[5] = inv_hh; gs_to_ndc[10] = 1.0f / 268435456.0f;
    gs_to_ndc[12] = -2048.0f * inv_hw; gs_to_ndc[13] = -2048.0f * inv_hh; gs_to_ndc[15] = 1.0f;
    return mul_mat4(mul_mat4(gs_to_ndc, view_screen), world_view);
}

Mat4 interp_trs(const Mat4& a, const Mat4& b, float t)
{
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    Trs ta = decompose_trs(a), tb = decompose_trs(b);
    if (!ta.valid || !tb.valid) return b;
    return compose_trs({
        lerpf(ta.tx, tb.tx, t), lerpf(ta.ty, tb.ty, t), lerpf(ta.tz, tb.tz, t),
        lerpf(ta.sx, tb.sx, t), lerpf(ta.sy, tb.sy, t), lerpf(ta.sz, tb.sz, t),
        slerp(ta.q, tb.q, t), true
    });
}

void build_interp_context(const RenderFrame* prev, const RenderFrame& curr, float alpha, bool enable_interp, InterpContext& out)
{
    out.camera_vp.clear(); out.cut_cameras.clear();
    out.prev_static.clear(); out.prev_skinned.clear(); out.prev_shadow.clear();
    out.prev_frame = prev;

    alpha = std::clamp(alpha, 0.0f, 1.0f);
    bool active = enable_interp && prev != nullptr && alpha < 0.999f;
    out.enabled = active;
    out.alpha = active ? alpha : 1.0f;

    out.inverse_view_projection = {};
    for (const auto& cc : curr.cameras) {
        Mat4 wv = cc.world_view, vs = cc.view_screen;
        if (active) {
            if (const CameraState* pc = prev->find_camera(cc.camera_id)) {
                Mat4 cam_a {}, cam_b {}, wv_t {};
                if (invert_affine(pc->world_view, cam_a) && invert_affine(cc.world_view, cam_b) && !is_camera_pose_cut(cam_a, cam_b)) {
                    if (invert_affine(interp_trs(cam_a, cam_b, alpha), wv_t)) wv = wv_t;
                    for (int i = 0; i < 16; i++) vs[i] = lerpf(pc->view_screen[i], cc.view_screen[i], alpha);
                } else {
                    out.cut_cameras.push_back(cc.camera_id);
                }
            }
        }
        out.camera_vp.push_back({ cc.camera_id, build_vk_vp(wv, vs, cc.screen_w, cc.screen_h) });
        if (cc.camera_id == curr.lighting.Camera) {
            out.lighting_view = wv;
            Invert_Mat4(out.camera_vp.back().second, out.inverse_view_projection);
        }
    }

    if (active) {
        index_prev(prev->static_meshes, out.prev_static);
        index_prev(prev->skinned_meshes, out.prev_skinned);
        index_prev(prev->shadow_volumes, out.prev_shadow);
    }
}

void resolve_bones(const InterpContext& ctx, const SkinnedMeshCmd& curr, const RenderFrame& curr_frame, std::vector<Mat4>& out_bones)
{
    out_bones.resize(curr.bone_count);
    const SkinnedMeshCmd* prev_cmd = nullptr;
    if (ctx.enabled && ctx.prev_frame && curr.instance_id && !ctx.is_camera_cut(curr.camera_id)) {
        if (auto it = ctx.prev_skinned.find(curr.instance_id); it != ctx.prev_skinned.end() && it->second->bone_count == curr.bone_count)
            prev_cmd = it->second;
    }
    for (uint32_t i = 0; i < curr.bone_count; i++) {
        const Mat4& cb = curr_frame.bone_pool[curr.bone_first + i];
        out_bones[i] = prev_cmd ? interp_trs(ctx.prev_frame->bone_pool[prev_cmd->bone_first + i], cb, ctx.alpha) : cb;
    }
}

} // namespace render
