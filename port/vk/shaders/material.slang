#pragma once
#include "bindings.slang"
#include "../../render/draw_flags.h"

// Vulkan specializes the mesh and UI fragment shaders per pipeline.
#ifdef IMOQ_WGSL
static const uint kFeatures = 0;
#else
[[vk::constant_id(0)]] const uint kFeatures = 0;
#endif
static const bool kAlphaTest = (kFeatures & DrawFeature::NoTest) == 0;
static const bool kModulate = (kFeatures & DrawFeature::Modulate) != 0;
static const bool kOpaque = (kFeatures & DrawFeature::Opaque) != 0;
static const bool kHdrTarget = (kFeatures & DrawFeature::HdrTarget) != 0;
static const bool kHdrAdditive = (kFeatures & DrawFeature::HdrAdditive) != 0;
static const bool kHdrLinearBlend = (kFeatures & DrawFeature::HdrLinearBlend) != 0;
static const bool kHdrAlphaBlend = (kFeatures & DrawFeature::HdrAlphaBlend) != 0;
static const bool kFogOnly = (kFeatures & DrawFeature::FogOnly) != 0;
static const bool kToonActor = (kFeatures & DrawFeature::ToonActor) != 0;
static const bool kScenery = (kFeatures & DrawFeature::Scenery) != 0;

static const float PS2_DOUBLE = 255.0 / 128.0;

float Clamp_Coordinate(float uv, float size, uint mode, float2 region, float2 bounds)
{
    if (mode == 2u) { // REGION_CLAMP
        return clamp(uv, (region.x + 0.5) / size, (region.y + 0.5) / size);
    }
    if (mode == 3u) { // REGION_REPEAT
        float texel = uv * size;
        int index = (int(floor(texel)) & int(region.x)) | int(region.y);
        return (float(index) + frac(texel)) / size;
    }
    return bounds.y >= bounds.x ? clamp(uv, bounds.x, bounds.y) : uv;
}

float2 Clamp_UV(float2 uv, float2 size, uint wms, uint wmt, float4 region, float4 bounds = float4(1, 1, 0, 0))
{
    return float2(
        Clamp_Coordinate(uv.x, size.x, wms, region.xy, bounds.xz),
        Clamp_Coordinate(uv.y, size.y, wmt, region.zw, bounds.yw)
    );
}

float4 Apply_Texture(float4 tex, float4 color, uint flags, bool hdr, bool highlight)
{
    uint tfx = (flags >> DrawFlag::TextureShift) & 3u;
    bool tcc = (flags & DrawFlag::TextureAlpha) != 0u;
#ifndef IMOQ_WGSL
    if (hdr) {
        if (tfx == 1u) {
            return float4(tex.rgb, tcc ? tex.a : color.a);
        }
        float3 rgb = tex.rgb * Srgb_To_Linear(saturate(color.rgb * PS2_DOUBLE));
        if (highlight && tfx >= 2u) {
            rgb += Srgb_To_Linear(color.aaa);
        }
        return float4(rgb, tcc ? saturate(tex.a * color.a * PS2_DOUBLE) : color.a);
    }
#endif
    if (kModulate || tfx == 0u) {
        float4 product = saturate(tex * color * PS2_DOUBLE);
        return float4(product.rgb, kModulate || tcc ? product.a : color.a);
    }
    if (tfx == 1u) { // DECAL
        return float4(tex.rgb, tcc ? tex.a : color.a);
    }
    // HIGHLIGHT and HIGHLIGHT2 differ only in alpha.
    float3 rgb = saturate(tex.rgb * color.rgb * PS2_DOUBLE + color.a);
    float alpha = tfx == 2u ? saturate(tex.a + color.a) : tex.a;
    return float4(rgb, tcc ? alpha : color.a);
}

bool Alpha_Test_Pass(float a, float aref, uint atst)
{
    int ai = int(floor(a * 255.0 + 0.5));
    int ri = int(floor(aref * 255.0 + 0.5));
    switch (atst) {
    case 0u: return false;    // NEVER
    case 1u: return true;     // ALWAYS
    case 2u: return ai <  ri; // LESS
    case 3u: return ai <= ri; // LEQUAL
    case 4u: return ai == ri; // EQUAL
    case 5u: return ai >= ri; // GEQUAL
    case 6u: return ai >  ri; // GREATER
    case 7u: return ai != ri; // NOTEQUAL
    default: return true;
    }
}

bool Fails_Alpha_Test(float alpha, float reference, uint flags)
{
    uint comparison = (flags >> DrawFlag::AlphaShift) & 7u;
    bool pass = Alpha_Test_Pass(alpha, reference, kModulate ? 5u : comparison);
    if ((flags & DrawFlag::ColorPass) != 0u) {
        return pass || ((flags & DrawFlag::SkipZero) != 0u && alpha < (1.0 / 255.0));
    }
    return !pass;
}

float Blend_Alpha(float alpha, float fixedAlpha, uint flags)
{
    return !kModulate && (flags & DrawFlag::FixedAlpha) != 0u ? fixedAlpha : saturate(alpha * PS2_DOUBLE);
}

// On PowerVR, discarded fragments can still write depth. Fail the reverse-Z test instead.
struct DepthOut {
    float4 color : SV_Target0;
    float  depth : SV_Depth;
};

DepthOut Depth_Out(float4 color, float depth, bool failed)
{
    DepthOut o;
    o.color = float4(color.rgb, failed ? 0.0 : kOpaque ? 1.0 : color.a);
    o.depth = failed ? 0.0 : depth;
    return o;
}
