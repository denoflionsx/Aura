#pragma once

#include "host/settings.h"
#include "render/draw_flags.h"
#include "render/scene_ir.h"

#include <algorithm>
#include <cmath>

namespace render {

// GS ALPHA modes match the pipeline tables in both backends.
struct DrawState {
    uint8_t Blend;
    bool Fixed;
    float Alpha;
    bool TestAlpha = false;
    bool WriteDepth = false;
    bool ColorPass = false;
    bool SkipZero = false;

    uint32_t Color_Flags() const
    {
        return DrawFlag::ColorPass | (SkipZero ? DrawFlag::SkipZero : 0u);
    }
};

inline uint8_t Blend_Mode(uint64_t alpha)
{
    const unsigned a = alpha & 3u;
    const unsigned b = (alpha >> 2) & 3u;
    const unsigned d = (alpha >> 6) & 3u;
    if (a == b && d < 2) {
        return d ? 5 : 0; // destination or source
    }
    if (a == 0 && b == 2 && d == 1) {
        return 2; // add
    }
    if ((a == 2 && b == 0 && d == 1) || (a == 1 && b == 0 && d == 2)) {
        return 3; // subtract
    }
    if (a == 1 && b == 2 && d == 0) {
        return 4; // Cd * F + Cs
    }
    if (a == 0 && b == 1 && d == 2) {
        return 6; // (Cs - Cd) * F
    }
    if ((alpha & 255u) == 0x64 && (alpha & (0x80ull << 32))) {
        return 0; // fixed alpha >= 1
    }
    return 1;
}

inline DrawState Decode_Draw(const MaterialState& material, bool allow_depth = true)
{
    DrawState state { 0, false, 1.0f };
    if (material.prim & 0x40u) {
        state.Blend = Blend_Mode(material.alpha);
        state.Fixed = ((material.alpha >> 4) & 3u) == 2u;
        if (state.Fixed) {
            state.Alpha = std::min(1.0f, ((material.alpha >> 32) & 255u) / 128.0f);
        }
    }
    state.WriteDepth = allow_depth && material.Writes_Depth();
    const unsigned test = material.test;
    const unsigned comparison = (test >> 1) & 7u;
    if (!(test & 1u) || comparison == 1 || (comparison == 5 && !(test & 0xff0u))) {
        return state;
    }
    // FB_ONLY and RGB_ONLY still write color on failure.
    if (test & (1u << 12)) {
        if (!comparison || !state.WriteDepth) {
            state.WriteDepth = false;
            return state;
        }
        state.ColorPass = true;
        state.SkipZero = !state.Fixed && state.Blend >= 1 && state.Blend <= 3;
    }
    state.TestAlpha = true;
    return state;
}

inline void Decode_Clamp(uint64_t clamp, float region[4])
{
    for (unsigned index = 0; index < 4; ++index) {
        region[index] = static_cast<float>((clamp >> (4 + 10 * index)) & 0x3ffu);
    }
}

inline bool Uses_Clamp(uint64_t axis)
{
    return (axis & 3u) == 1u || (axis & 3u) == 2u;
}

inline int Sampler_Filter(host::TextureFilterMode mode, uint64_t tex1)
{
    if (mode == host::TextureFilterMode::ClassicPS2) {
        return (tex1 & (1u << 5)) ? 2 : 3;
    }
    return std::clamp(static_cast<int>(mode), 0, 3);
}

inline uint64_t Texture_Clamp(const MaterialState& material, bool unit_u, bool unit_v)
{
    uint64_t clamp = material.clamp;
    if (!(clamp & 3u) && unit_u && std::fabs(material.uv_offset[0]) < 1e-5f) {
        clamp |= 1u;
    }
    if (!(clamp & 12u) && unit_v && std::fabs(material.uv_offset[1]) < 1e-5f) {
        clamp |= 4u;
    }
    return clamp;
}

inline uint32_t Model_Flags(uint32_t model_type)
{
    return (model_type & DrawFlag::Lit) | ((model_type & 0x200u) ? DrawFlag::NoVertexColor : 0u);
}

inline uint32_t Skin_Flags(uint32_t bone_flag)
{
    return DrawFlag::Lit | DrawFlag::Skinned | (bone_flag ? DrawFlag::Mc04 : 0u);
}

inline uint32_t Material_Flags(const MaterialState& material, bool alpha_test, bool fixed)
{
    return (material.Textured() ? DrawFlag::Textured : 0u)
        | (static_cast<uint32_t>((material.tex0 >> 35) & 3u) << DrawFlag::TextureShift)
        | (((material.tex0 >> 34) & 1u) ? DrawFlag::TextureAlpha : 0u)
        | (alpha_test ? DrawFlag::AlphaTest : 0u)
        | (static_cast<uint32_t>((material.test >> 1) & 7u) << DrawFlag::AlphaShift)
        | (fixed ? DrawFlag::FixedAlpha : 0u)
        | (static_cast<uint32_t>(material.clamp & 15u) << DrawFlag::ClampShift);
}

struct MeshMaterial {
    float Opacity, AlphaReference, Offset[2];
    float RegionClamp[4];
    float TextureSize[2], FixedAlpha;
    uint32_t Flags;
};

inline MeshMaterial Mesh_Parameters(const MaterialState& material, bool alpha_test, bool fixed = false)
{
    MeshMaterial parameters {
        material.transparency, ((material.test >> 4) & 0xffu) / 255.0f, { material.uv_offset[0], material.uv_offset[1] },
        {}, { static_cast<float>(material.Texture_Size(0)), static_cast<float>(material.Texture_Size(1)) }, 0.0f,
        Material_Flags(material, alpha_test, fixed) | (material.fb_sample == 1u ? DrawFlag::Water : 0u)
    };
    Decode_Clamp(material.clamp, parameters.RegionClamp);
    return parameters;
}

struct UiPush {
    float texSize[2], dstSize[2];
    int32_t filterMode;
    uint32_t flags;
    float aref, fixAlpha, regionClamp[4];
};

inline UiPush Ui_Parameters(const MaterialState& material, const DrawState& state, uint32_t width, uint32_t height, float target_width, float target_height, int filter)
{
    UiPush push {
        { static_cast<float>(width), static_cast<float>(height) }, { target_width, target_height }, filter,
        Material_Flags(material, state.TestAlpha, state.Fixed), ((material.test >> 4) & 0xffu) / 255.0f, state.Alpha, {}
    };
    Decode_Clamp(material.clamp, push.regionClamp);
    return push;
}

} // namespace render
