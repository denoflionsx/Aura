// Resource bindings, shared by the shaders. Vulkan (SPIR-V) uses push constants and combined image
// samplers. The web build's WebGPU (WGSL, compiled with -DIMOQ_WGSL: docs/web.md) has neither:
// push constants become a uniform buffer in group 1 (after the textures' group 0; the mesh
// shader, the only one with two groups, has none), and each combined sampler becomes a texture at
// binding 2n and its sampler at 2n + 1 (Slang splits it), so neighbours don't overlap.
#pragma once

// CLIP_Y / FLIP_CLIP_Y(v): a vertex shader's clip position (an expression / a statement on a variable). WebGPU's y points up where Vulkan's points down (the
// viewport, scissors and texture coordinates both put y down), so the WGSL flips it.
#ifdef IMOQ_WGSL
#define CLIP_Y(p) ((p) * float4(1.0, -1.0, 1.0, 1.0))
#define FLIP_CLIP_Y(v) v.y = -v.y
#define PUSH_CONSTANTS [[vk::binding(0, 1)]]
#define TEXTURE_0(set) [[vk::binding(0, set)]]
#define TEXTURE_1(set) [[vk::binding(2, set)]]
#define TEXTURE_2(set) [[vk::binding(4, set)]]
#else
#define CLIP_Y(p) (p)
#define FLIP_CLIP_Y(v)
#define PUSH_CONSTANTS [[vk::push_constant]]
#define TEXTURE_0(set) [[vk::binding(0, set)]]
#define TEXTURE_1(set) [[vk::binding(1, set)]]
#define TEXTURE_2(set) [[vk::binding(2, set)]]
#endif

#if defined(IMOQ_WGSL) || defined(IMOQ_FP32)
typedef float  hfloat;
typedef float2 hfloat2;
typedef float3 hfloat3;
typedef float4 hfloat4;
#else
typedef half  hfloat;
typedef half2 hfloat2;
typedef half3 hfloat3;
typedef half4 hfloat4;
#endif

static const hfloat3 kBlack = hfloat3(hfloat(0.0));
static const hfloat3 kWhite = hfloat3(hfloat(1.0));

#ifndef IMOQ_WGSL
hfloat Peak_H(hfloat3 color)
{
    return max(color.r, max(color.g, color.b));
}

hfloat3 Srgb_To_Linear_H(hfloat3 value)
{
    hfloat3 clamped = max(value, kBlack);
    return lerp(clamped * hfloat(1.0 / 12.92), pow((clamped + hfloat(0.055)) * hfloat(1.0 / 1.055), hfloat(2.4)), step(hfloat(0.04045), clamped));
}

hfloat3 Linear_To_Srgb_H(hfloat3 value)
{
    hfloat3 clamped = max(value, kBlack);
    hfloat3 low = hfloat(12.92) * clamped;
    hfloat3 high = hfloat(1.055) * pow(max(clamped, hfloat3(hfloat(1e-4))), hfloat(1.0 / 2.4)) - hfloat(0.055);
    return saturate(lerp(low, high, step(hfloat(0.0031308), clamped)));
}

float3 Srgb_To_Linear(float3 value)
{
    return float3(Srgb_To_Linear_H(hfloat3(value)));
}

float3 Linear_To_Srgb(float3 value)
{
    return float3(Linear_To_Srgb_H(hfloat3(value)));
}

// Preserve hue while compressing highlights above 0.78.
hfloat3 Tonemap_Anime_H(hfloat3 color)
{
    color = clamp(color, kBlack, hfloat3(hfloat(6.0)));
    hfloat peak = Peak_H(color);
    if (peak <= hfloat(0.78)) {
        return color;
    }
    hfloat t = peak - hfloat(0.78);
    hfloat new_peak = hfloat(0.78) + (hfloat(0.22) * t) / (hfloat(0.22) + hfloat(0.9578544) * t);
    return color * (new_peak / peak);
}

float3 Tonemap_Anime(float3 color)
{
    color = clamp(color, 0.0, 6.0);
    float peak = max(color.r, max(color.g, color.b));
    if (peak <= 0.78) {
        return color;
    }
    float t = peak - 0.78;
    float new_peak = 0.78 + (0.22 * t) / (0.22 + 0.957854406 * t);
    return color * (new_peak / peak);
}

hfloat3 Inv_Tonemap_Anime_H(hfloat3 y)
{
    y = saturate(y);
    hfloat yp = Peak_H(y);
    if (yp <= hfloat(0.78)) {
        return y;
    }
    hfloat dy = yp - hfloat(0.78);
    hfloat denom = max(hfloat(0.22) - hfloat(0.9578544) * dy, hfloat(1e-4));
    hfloat peak = min(hfloat(0.78) + (hfloat(0.22) * dy) / denom, hfloat(6.0));
    return y * (peak / yp);
}

hfloat3 Srgb_To_Hdr_Surface_H(hfloat3 srgb)
{
    return Inv_Tonemap_Anime_H(Srgb_To_Linear_H(srgb));
}

float3 Srgb_To_Hdr_Surface(float3 srgb)
{
    return float3(Srgb_To_Hdr_Surface_H(hfloat3(srgb)));
}

// Keep translucent alpha-blended sprites linear while preserving opaque whites.
hfloat3 Srgb_To_Hdr_Alpha_H(hfloat3 srgb, hfloat alpha)
{
    hfloat3 lin = Srgb_To_Linear_H(srgb);
    hfloat opaque_w = smoothstep(hfloat(0.95), hfloat(0.995), alpha);
    return lerp(lin, Inv_Tonemap_Anime_H(lin), opaque_w);
}

// Calibrated linear additive: keeps soft mist crisp while giving bright cores HDR bloom energy.
hfloat3 Srgb_To_Hdr_Additive_H(hfloat3 srgb, hfloat alpha)
{
    hfloat3 lin = Srgb_To_Linear_H(srgb);
    hfloat peak = Peak_H(lin);
    hfloat core = smoothstep(hfloat(0.65), hfloat(0.98), peak) * smoothstep(hfloat(0.45), hfloat(0.90), alpha);
    return lin * (hfloat(0.85) + hfloat(1.15) * core);
}
#endif
