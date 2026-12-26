#pragma once

#include "host/settings.h"
#include "include/pc_vk_render.h"
#include "render/scene_ir.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace render {

struct PresentPush { float dstRect[4], srcSize[2], dstSize[2]; int32_t filterMode, backdropMode; float antiFlicker, ambientGain; };
struct AmbientPush { float direction[2], param0, param1; };
struct ShadowVolumePush { Mat4 Mvp; float Extrude[4]; };
struct PostPush { float color[4], params0[4], params1[4]; };

inline PostPush Shadow_Tint(int alpha, bool hdr)
{
    float opacity = std::clamp(alpha / 288.0f, 0.0f, 0.65f);
    if (hdr) {
        opacity = 1.0f - std::pow(1.0f - opacity, 2.2f);
    }
    return { { 0, 0, 0, opacity }, {}, {} };
}

inline bool Reverses_Winding(const Mat4& world)
{
    const float determinant = world[0] * (world[5] * world[10] - world[6] * world[9]) - world[4] * (world[1] * world[10] - world[2] * world[9])
        + world[8] * (world[1] * world[6] - world[2] * world[5]);
    return determinant < 0.0f;
}

inline ShadowVolumePush Shadow_Parameters(const Mat4& mvp, const ShadowVolumeCmd& shadow)
{
    const float scale = shadow.vertex_scale;
    const auto& direction = shadow.shadow_vector;
    return { mvp, { direction[0] * scale, direction[1] * scale, direction[2] * scale, scale } };
}

inline bool Next_Effect(const RenderFrame& frame, size_t position, PcVkPostFxKind kind)
{
    if (position + 1 >= frame.commands.size()) {
        return false;
    }
    const auto& next = frame.commands[position + 1];
    return next.kind == CommandKind::PostFx && frame.post_fx[next.index].kind == kind;
}

inline uint32_t Reflex_Blend(const PostFxCmd& effect)
{
    return effect.blend_type == 1 || effect.blend_type == 2 ? effect.blend_type : 0;
}

inline PostPush Post_Parameters(const PostFxCmd& effect, float seed = 0.0f)
{
    const uint32_t color = effect.color;
    PostPush push {
        { (color & 255u) / 255.0f, ((color >> 8) & 255u) / 255.0f, ((color >> 16) & 255u) / 255.0f, std::min(1.0f, (color >> 24) / 128.0f) },
        {}, {}
    };
    if (effect.kind == PC_VK_POSTFX_REFLEX) {
        push.params0[0] = 0.5f + effect.cx * 0.5f;
        push.params0[1] = 0.5f + effect.cy * 0.5f;
        push.params0[2] = std::fabs(effect.sx) > 1e-4f ? effect.sx : 1.0f;
        push.params0[3] = std::fabs(effect.sy) > 1e-4f ? effect.sy : 1.0f;
        push.params1[0] = std::sin(effect.roll);
        push.params1[1] = std::cos(effect.roll);
        push.params1[2] = effect.ox / 512.0f;
        push.params1[3] = effect.oy / 448.0f;
    }
    else if (effect.kind == PC_VK_POSTFX_NOISE) {
        push.params0[0] = seed;
        push.params0[1] = effect.ox > 1e-4f ? effect.ox : 0.025f;
        push.params0[2] = effect.oy;
    }
    return push;
}

struct DofPush {
    float InvRes[2], InvScene[2], FocusZ, FarZ, MaxRadius, Strength, ProjA, ProjB;
    host::DofMode Mode;
    uint32_t SampleZero = 0;
};

inline std::pair<uint32_t, uint32_t> Dof_Target_Size(uint32_t width, uint32_t height)
{
    return { std::max(1u, width / 2), std::max(1u, height / 2) };
}

inline DofPush Build_Dof(const RenderFrame& frame, size_t& position, host::DofMode mode, uint32_t width, uint32_t height)
{
    const auto& effect = frame.post_fx[frame.commands[position].index];
    const bool painterly = mode == host::DofMode::Painterly;
    const bool field_ramp = painterly && !effect.fog_end;
    float focus = std::max(100.0f, effect.z_pos);
    float end = effect.fog_end > 0.0f ? effect.fog_end : focus * (field_ramp ? 2.0f : 2.5f);
    float strength = std::min(1.0f, (effect.color >> 24) / 128.0f);

    // Repeated PS2 layers accumulate alpha. Painterly also combines focal ranges.
    bool merged_layer = false;
    while (Next_Effect(frame, position, PC_VK_POSTFX_DOF)) {
        const auto& next = frame.post_fx[frame.commands[position + 1].index];
        if (next.proj_a != effect.proj_a || next.proj_b != effect.proj_b) {
            break;
        }
        const float alpha = std::min(1.0f, (next.color >> 24) / 128.0f);
        if (next.z_pos == effect.z_pos && next.fog_end == effect.fog_end) {
            strength += alpha * (1.0f - strength);
        }
        else {
            const bool compatible = field_ramp ? !next.fog_end : (next.fog_end > 0.0f || next.z_pos > focus);
            if (!painterly || !compatible || !(next.scissor == effect.scissor)) {
                break;
            }
            end = std::max(field_ramp && !merged_layer ? focus : end, next.fog_end > 0.0f ? next.fog_end : next.z_pos);
            focus = std::max(100.0f, std::min(focus, next.z_pos));
            strength = std::min(1.0f, strength + alpha);
            merged_layer = true;
        }
        ++position;
    }
    if (field_ramp) {
        focus *= 1.2f;
        end *= 1.5f;
    }
    else if (painterly) {
        const float span = end - focus;
        focus += span * 0.35f;
        end = std::max(end + span * 0.55f, focus * 3.0f);
    }
    float projection_a = effect.proj_a, projection_b = effect.proj_b;
    if (projection_a > 0.5f && projection_b < 0.5f) {
        std::swap(projection_a, projection_b);
    }
    const auto [columns, rows] = Dof_Target_Size(width, height);
    const float radius = painterly ? rows * 0.00185f :
        (mode == host::DofMode::Classic ? 4.0f : 6.0f) * std::clamp(rows / 224.0f, 1.0f, 4.0f);
    strength = std::round(strength * 128.0f) / 128.0f;
    return { { 1.0f / columns, 1.0f / rows }, { 1.0f / width, 1.0f / height }, focus, end, radius, strength, projection_a, projection_b, mode };
}

} // namespace render
