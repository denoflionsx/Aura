#pragma once
#include "bindings.slang"
#include "lighting_constants.h"

[[vk::binding(7, 0)]] Sampler2D windField;

// A central difference puts peak velocity near the strongest bend.
float2 Air_Drift(float2 uv, float2 wind, float phase)
{
    float2 direction = wind * rsqrt(max(dot(wind, wind), 1e-6));
    float4 front = windField.SampleLevel(uv - direction * (phase - 0.055), 0.0);
    float4 back = windField.SampleLevel(uv - direction * (phase + 0.055), 0.0);
    float4 gust = front - back;
    return wind * (gust.x + 0.45 * gust.w) + float2(-wind.y, wind.x) * (0.67 * gust.y);
}

struct GrassRootGpu {
    float2 xy;          // world cm
    float  z;
    uint   colorHeight; // R8G8B8 sRGB ground color | H8 = min(255u, uint(height * 2.0f))
    uint   attr;        // [0..7] var | [8..14] clump | [15..18] breadth | [19..23] kind
                        // [24..25] cell2x2 | [26..30] bakedOcc(5b) | [31] tuft
    uint   normSlope;   // [0..7] slopeX(snorm8) | [8..15] slopeY(snorm8) | [16..23] nX | [24..31] nY
};

struct VisibleGroupGpu {
    float4 tintFade;     // rgb = ground tint multiplier, w = ground fade
    uint   rootOffset;   // start root index in GrassRootGpu arena
    uint   countFlags;   // low byte = root count, bit 8 = local lights, bit 9 = floating leaves
    uint   contactsMask; // 32-bit active GrassContacts mask for this group
    uint   offsetMeters; // half2, field wrap
};

struct VisibleGrassGpu {
    float4 posHeight;   // xyz = world root cm, w = faded height_cm
    uint4  geomPacked;  // .x = attr
                        // .y = Pack_Half2(leanPush.xy)
                        // .z = pushZ and flutter, distant width scale or detail specular
                        // .w = slopeXY(snorm8x2, 0..15) | (dofCoc_u8 << 16) | (Blades: fogAmt_u8, Detail: detailFade_u8 << 24)
    uint4  lightPacked; // Blades: litRoot.rgb, litTip.rgb, specGain, bladeFade
                        // Detail: directIrrad.rgb, indirectIrrad.rgb, groundColorRGB8 | (fogAmt_u8 << 24)
};

struct GrassCullParams {
    float4x4 viewProj;
    float4   player;         // xyz = player world cm, w = radius
    float4   wind;           // x = gust phase, y = 1 / draw distance, z = width, w = strength
    float4   flow;           // xy = wind direction, zw = ripple offset
    float4   misc;           // x = spacing, y = windFrequency, z = rain, w = frustumMarginZ
    float4   frustumMargin;  // xy = frustumMarginXY, z = dofFocusZ, w = dofFarZ
    float4   dofProj;        // x = projA, y = projB, z = dofMode, w = dofStrength
    uint4    bucketCap03;    // max capacity for buckets 0..3
    uint     groundCap;
    uint     padding;
    uint     hasClouds;
    float    fogLimit;
    uint4    leaves[kSpringLeaves];
};

struct GrassDrawPush {
    float4x4 viewProj;
    float4   eyeWidth;         // xyz eye, w blade width or focal scale
    float4   sunSpacing;       // rgb light, w spacing or time
    float4   fogColorMisc;     // fog RGB and pixel scale or wind.xy, period, daylight
    float4   lightDirViewport; // xy sun direction or air type and rain, zw half viewport
};

hfloat Grass_Shadow(LightingHeader scene, Sampler2DShadow sunStaticDepth, Sampler2DShadow sunDynamicDepth, float3 shadePos)
{
    hfloat shadow = hfloat(1.0);
    if (scene.direction.w > 0.5 || scene.fillDirection.w > 0.5) {
        bool low_shadow = scene.qualityParams.z < 1.5;
        hfloat vis_near = hfloat(1.0);
        hfloat near_weight = hfloat(0.0);
        if (scene.fillDirection.w > 0.5) {
            float near_z_span = max(scene.nearMeta.x, 400.0);
            float3 sc = mul(scene.sunDynamicView, float4(shadePos, 1.0)).xyz;
            float2 suv = sc.xy * 0.5 + 0.5;
            if (In_Shadow_Map(suv, sc.z, 0.005)) {
                vis_near = hfloat(sunDynamicDepth.SampleCmpLevelZero(suv, sc.z - 2.5 / near_z_span));
                near_weight = Near_Shadow_Weight(suv);
            }
        }
        if (!low_shadow && near_weight >= hfloat(0.999)) {
            shadow = vis_near;
        }
        else {
            hfloat vis_far = hfloat(1.0);
            if (scene.direction.w > 0.5) {
                float far_z_span = max(scene.camForward.w, 800.0);
                float3 fc = mul(scene.sunStaticView, float4(shadePos, 1.0)).xyz;
                float2 fuv = fc.xy * 0.5 + 0.5;
                if (In_Shadow_Map(fuv, fc.z)) {
                    vis_far = hfloat(sunStaticDepth.SampleCmpLevelZero(fuv, fc.z - 6.0 / far_z_span));
                }
            }
            shadow = Blend_Shadows(vis_far, vis_near, near_weight, low_shadow);
        }
    }
    return shadow;
}

uint Pack_Half2(hfloat2 v)
{
#ifdef IMOQ_FP32
    return packHalf2x16(v);
#else
    return bit_cast<uint>(v);
#endif
}

hfloat2 Unpack_Half2(uint u)
{
#ifdef IMOQ_FP32
    return unpackHalf2x16ToFloat(u);
#else
    return bit_cast<hfloat2>(u);
#endif
}

GrassKind Grass_Kind(uint attr)
{
    return GrassKind((attr >> kGrassKindShift) & kGrassKindMask);
}

float Unpack_Snorm8(uint packed, uint shift)
{
    int v = int((packed >> shift) << 24u) >> 24;
    return float(v) * (1.0 / 127.0);
}

float2 Ground_Slope(uint packed)
{
    return float2(Unpack_Snorm8(packed, 0u), Unpack_Snorm8(packed, 8u)) * 1.5;
}

float2 Direction(uint seed)
{
    float angle = float(seed & 255u) * (6.2831853 / 256.0);
    return float2(cos(angle), sin(angle));
}

// Perpendicular to the projected stalk, even when looking straight down.
float2 Blade_Width(float3 view, float2 bend)
{
    float2 projected = view.xy - bend * view.z;
    return float2(-projected.y, projected.x) * rsqrt(max(dot(projected, projected), 0.27));
}
