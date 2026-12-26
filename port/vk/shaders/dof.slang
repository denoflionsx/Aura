// Filter at reduced resolution, composite with full-resolution depth.
#include "fullscreen.slang"
#include "dof_common.slang"

struct DofPush {
    float2 invRes;
    float2 invScene;
    float  focusZ;
    float  farZ;
    float  maxRadius;
    float  strength;
    float  projA;
    float  projB;
    int    mode;
    uint   sampleZero;
};

PUSH_CONSTANTS ConstantBuffer<DofPush> pc;
TEXTURE_0(0) Sampler2D uSceneColor;
TEXTURE_1(0) Sampler2D uDepthTex;
TEXTURE_2(0) Sampler2D uFiltered;

float Compute_Coc(float depth)
{
    return Circle_Of_Confusion(depth, pc.projA, pc.projB, pc.focusZ, pc.farZ, pc.mode);
}

float3 Sample_Dof_Source(float2 uv)
{
    float3 c = uSceneColor.SampleLevel(uv, 0.0).rgb;
#ifndef IMOQ_WGSL
    if (pc.mode != 3 && (pc.sampleZero & 2u) != 0u) {
        return Linear_To_Srgb(Tonemap_Anime(c));
    }
#endif
    return c;
}

[shader("fragment")]
float4 fs_coc_down(VSOut input) : SV_Target0
{
    float2 uv = input.pos.xy * pc.invRes;
    // Match each bilinear tap to its own four depths. Keep the sky between blades.
    float2 extent = pc.invScene;
    float2 opposite = float2(extent.x, -extent.y);
    float4 depth = float4(
        Nearest_Depth(uDepthTex, uv - extent),
        Nearest_Depth(uDepthTex, uv + opposite),
        Nearest_Depth(uDepthTex, uv - opposite),
        Nearest_Depth(uDepthTex, uv + extent)
    );
    float start = pc.mode == 1 ? pc.focusZ * 0.98 : pc.focusZ;
    float4 weights = 1.0 - step(pc.projA + pc.projB / start, depth);
    float count = dot(weights, 1.0);
    if (count == 0.0) {
        return 0.0;
    }
    depth *= weights;
    float coc = Compute_Coc(max(max(depth.x, depth.y), max(depth.z, depth.w)));
    if (pc.mode == 3 && count == 4.0) {
        extent *= clamp(0.75 * Brush_Scale(coc, pc.maxRadius), 0.5, 1.0);
        opposite = float2(extent.x, -extent.y);
    }
    float3 color = Sample_Dof_Source(uv - extent) * weights.x;
    color += Sample_Dof_Source(uv + opposite) * weights.y;
    color += Sample_Dof_Source(uv - opposite) * weights.z;
    color += Sample_Dof_Source(uv + extent) * weights.w;
    float weight = pc.mode == 3 ? sqrt(coc) : coc;
#ifndef IMOQ_WGSL
    // Preserve subpixel highlights by averaging in linear light before painting.
    if (pc.mode == 3 && (pc.sampleZero & 2u) != 0u) {
        return float4(Linear_To_Srgb(Tonemap_Anime(color / count)) * weight, weight);
    }
#endif
    return float4(color * (weight / count), weight);
}

// Rotate the four samples so a thin line cannot fall between both pairs.
float4 Brush_Sample(float2 uv, float2 radius)
{
    if (radius.y == 0.0) {
        return uSceneColor.SampleLevel(uv, 0.0);
    }
    float2 opposite = radius * float2(0.39, -0.15);
    radius *= float2(0.15, 0.39);
    return 0.25 * (uSceneColor.SampleLevel(uv - radius, 0.0) + uSceneColor.SampleLevel(uv + radius, 0.0) +
                   uSceneColor.SampleLevel(uv - opposite, 0.0) + uSceneColor.SampleLevel(uv + opposite, 0.0));
}

float4 Paint(float2 uv, float4 center)
{
    float weight = center.a;
    if (weight <= 0.0) {
        return 0.0;
    }
    float scale = Brush_Scale(weight * weight, pc.maxRadius);
    const float spacing = 2.0 / 3.0;
    float2 step = pc.invRes * lerp(min(scale, 1.0), scale, spacing * spacing);
    float2 radius = pc.invRes * (sqrt(max(0.0, scale * scale - 1.0)) * spacing);
    float3 core = center.rgb / max(weight, 0.001);
    if (radius.y > 0.0) {
        center = lerp(Brush_Sample(uv, radius), center, 0.375);
    }
    center.rgb /= max(center.a, 0.001);
    float isolation = 0.0;
    float isolation_scale = 1.0 / max(0.25, 0.75 - weight);
    float threshold = 0.16 * min(1.0, scale);
    float3 peak = center.rgb;
    float3 bottom = center.rgb;
    float3 sum = 0.0;
    static const float2 offsets[6] = {
        float2(0.0, -1.8), float2(-1.5, -0.9), float2(1.5, -0.9),
        float2(0.0,  1.8), float2(-1.5,  0.9), float2(1.5,  0.9)
    };
    [unroll]
    for (int index = 0; index < 6; ++index) {
        float4 tap = Brush_Sample(uv + offsets[index] * step, radius);
        float gap = tap.a - weight;
        isolation += saturate((gap - threshold) * isolation_scale);
        // Fade mixed taps continuously to avoid a second edge at depth breaks.
        float agreement = 1.0 / (max(tap.a, weight) * (1.0 + 5.0 * abs(gap)));
        float3 delta = (tap.rgb - center.rgb * tap.a) * agreement;
        float3 color = center.rgb + delta;
        peak = max(peak, color);
        bottom = min(bottom, color);
        sum += delta;
    }
    float center_weight = lerp(4.5, 1.5, kBrushSoftness);
    float3 mean = center.rgb + sum / (center_weight + 6.0);
    float3 range = peak - bottom;
    float3 spread = max(peak, core) - min(bottom, core);
    float contrast = max(max(spread.x, spread.y), spread.z);
    // Spread supported peaks without amplifying isolated highlights.
    float3 low = 0.2 * range, high = 0.6 * range + 0.001;
    float3 support = smoothstep(low, high, mean - bottom);
    float3 paint = lerp(mean, peak, (1.0 - 0.5 * kBrushSoftness) * support * (1.0 - smoothstep(0.04, 0.16, contrast)));
    // Keep isolated specks within the reconstruction footprint.
    float3 mask = smoothstep(0.06, 0.10, mean);
    paint = max(lerp(core, paint, mask), 0.8 * core);
    // Suppress unsupported foreground flecks, keeping continuous silhouettes.
    float coverage = weight * (1.0 - smoothstep(2.65, 3.25, isolation));
    return float4(paint * coverage, coverage);
}

[shader("fragment")]
float4 fs_bokeh(VSOut input) : SV_Target0
{
    float2 uv = input.pos.xy * pc.invRes;
    float4 center = uSceneColor.SampleLevel(uv, 0.0);
    if (pc.mode == 3) {
        return Paint(uv, center);
    }
    float centerCoc = center.a;
    if (centerCoc < 0.01) {
        return center;
    }

    float3 acc = center.rgb;
    float totalW = centerCoc;
    float radius = centerCoc * pc.maxRadius;

    static const int kTaps = 16;
    static const float kGoldenAngle = 2.39996323;

    [loop]
    for (int i = 0; i < kTaps; i++) {
        float r = sqrt((float(i) + 0.5) / float(kTaps)) * radius;
        float theta = float(i) * kGoldenAngle;
        float2 offset = float2(cos(theta), sin(theta)) * r * pc.invRes;
        float4 tap = uSceneColor.SampleLevel(saturate(uv + offset), 0.0);

        // Reject sharp foreground samples leaking into out-of-focus background
        float w = smoothstep(0.0, centerCoc + 0.05, tap.a);
        acc += tap.rgb * w;
        totalW += tap.a * w;
    }

    return float4(acc * (centerCoc / totalW), centerCoc);
}

[shader("fragment")]
float4 fs_paint(VSOut input) : SV_Target0
{
    float2 uv = input.pos.xy * pc.invScene;
    float depth = Focus_Depth(uDepthTex, uv, pc.invScene, (pc.sampleZero & 1u) != 0u);
    float coc = Compute_Coc(depth);
    if (coc <= 0.0) {
        return 0.0;
    }
    float4 paint = Reconstruct_Paint(uFiltered, uv, pc.invRes, coc, pc.maxRadius);
    return float4(paint.rgb, pc.strength * paint.a);
}

[shader("fragment")]
float4 fs_composite(VSOut input) : SV_Target0
{
    float2 uv = input.pos.xy * pc.invScene;
#ifdef IMOQ_WGSL
    float3 sharp = uSceneColor.SampleLevel(uv, 0.0).rgb;
#else
    float3 sharp = uSceneColor.Load(int3(int2(input.pos.xy), 0)).rgb;
#endif
    float coc = Compute_Coc(Focus_Depth(uDepthTex, uv, pc.invScene, (pc.sampleZero & 1u) != 0u));
    if (coc <= 0.0) {
        return float4(sharp, 1.0);
    }
    float4 bokeh = uFiltered.SampleLevel(uv, 0.0);
    float blend = saturate(min(coc, bokeh.a * 4.0) * pc.strength);
    return float4(lerp(sharp, bokeh.rgb / max(bokeh.a, 0.001), blend), 1.0);
}
