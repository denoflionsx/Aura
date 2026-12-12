// Fast half-res depth-aware Circle-of-Confusion Gathered Bokeh DoF (Slang):
// Replaces PS2's fuzzy 256x128 & 128x64 downsample overlays with crisp foreground separation
// and smooth golden-angle bokeh blur, plus an optional Classic mode.
#include "bindings.slang"

struct DofPush {
    float2 invRes;     // 1.0 / target resolution
    float  focusZ;     // Eye-space distance where blur begins (e.g. 3000.0)
    float  farZ;       // Eye-space distance of max blur (e.g. 9000.0)
    float  maxRadius;  // Max bokeh radius in half-res pixels
    float  strength;   // Overall DoF opacity [0..1]
    float  projA;      // Depth linearization A: z_eye = projB / (ndcZ - projA)
    float  projB;      // Depth linearization B
    int    mode;       // 0 = Modern CoC Bokeh, 1 = Classic PS2 step approximation
    int    pad0;
};

PUSH_CONSTANTS ConstantBuffer<DofPush> pc;
TEXTURE_0(0) Sampler2D uSceneColor;
TEXTURE_1(0) Sampler2D uDepthTex;
TEXTURE_2(0) Sampler2D uHalfBokeh;

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

[shader("vertex")]
VSOut vs_main(uint vid : SV_VertexID)
{
    VSOut o;
    float2 p = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    o.pos = float4(p, 0.0, 1.0);
    o.uv  = p * 0.5 + 0.5;
    FLIP_CLIP_Y(o.pos);
    return o;
}

float linearize_depth(float ndcZ)
{
    // Reverse-Z: ndcZ = projA + projB / z_eye  =>  z_eye = projB / max(ndcZ - projA, 1e-6)
    float denom = max(ndcZ - pc.projA, 1e-6);
    return clamp(pc.projB / denom, 0.0, 1e7);
}

float compute_coc(float zEye)
{
    if (pc.mode == 1) {
        // Classic PS2 two-band step approximation (layer 1 at focusZ, layer 2 at farZ)
        float c1 = smoothstep(pc.focusZ * 0.98, pc.focusZ * 1.05, zEye) * 0.55;
        float c2 = smoothstep(pc.farZ * 0.98, pc.farZ * 1.05, zEye) * 0.45;
        return saturate(c1 + c2);
    }
    // Modern smooth CoC ramp
    return smoothstep(pc.focusZ, max(pc.farZ, pc.focusZ + 1.0), zEye);
}

// Pass 1: Half-res downsample + CoC packing (rgb = pre-weighted color, a = CoC)
[shader("fragment")]
float4 fs_coc_down(VSOut input) : SV_Target0
{
    float2 o = pc.invRes * 0.5;
    float2 uv0 = input.uv + float2(-o.x, -o.y);
    float2 uv1 = input.uv + float2( o.x, -o.y);
    float2 uv2 = input.uv + float2(-o.x,  o.y);
    float2 uv3 = input.uv + float2( o.x,  o.y);

    float3 c0 = uSceneColor.Sample(uv0).rgb;
    float3 c1 = uSceneColor.Sample(uv1).rgb;
    float3 c2 = uSceneColor.Sample(uv2).rgb;
    float3 c3 = uSceneColor.Sample(uv3).rgb;

    float coc0 = compute_coc(linearize_depth(uDepthTex.Sample(uv0).r));
    float coc1 = compute_coc(linearize_depth(uDepthTex.Sample(uv1).r));
    float coc2 = compute_coc(linearize_depth(uDepthTex.Sample(uv2).r));
    float coc3 = compute_coc(linearize_depth(uDepthTex.Sample(uv3).r));

    // Weight color by CoC so crisp foreground pixels don't bleed into the blurred background buffer
    float w0 = coc0 + 0.01;
    float w1 = coc1 + 0.01;
    float w2 = coc2 + 0.01;
    float w3 = coc3 + 0.01;
    float3 avgCol = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3) / (w0 + w1 + w2 + w3);
    float avgCoc = 0.25 * (coc0 + coc1 + coc2 + coc3);
    return float4(avgCol, avgCoc);
}

// Pass 2: 16-tap Vogel-disk gathered Bokeh at half-res (fast & artifact-free)
[shader("fragment")]
float4 fs_bokeh(VSOut input) : SV_Target0
{
    float4 center = uSceneColor.Sample(input.uv); // bound to half-res CoC texture in pass 2
    float centerCoc = center.a;
    if (centerCoc < 0.01) {
        return center;
    }

    float3 acc = center.rgb;
    float totalW = 1.0;
    float radius = centerCoc * pc.maxRadius;

    static const int kTaps = 16;
    static const float kGoldenAngle = 2.39996323;

    for (int i = 0; i < kTaps; i++) {
        float r = sqrt((float(i) + 0.5) / float(kTaps)) * radius;
        float theta = float(i) * kGoldenAngle;
        float2 offset = float2(cos(theta), sin(theta)) * r * pc.invRes;
        float4 tap = uSceneColor.Sample(saturate(input.uv + offset));

        // Reject sharp foreground samples leaking into out-of-focus background
        float w = smoothstep(0.0, centerCoc + 0.05, tap.a);
        acc += tap.rgb * w;
        totalW += w;
    }

    return float4(acc / totalW, centerCoc);
}

// Pass 3: Full-res depth-aware composite
[shader("fragment")]
float4 fs_composite(VSOut input) : SV_Target0
{
    float3 sharp = uSceneColor.Sample(input.uv).rgb;
    float depth = uDepthTex.Sample(input.uv).r;
    float coc = compute_coc(linearize_depth(depth));

    float4 bokeh = uHalfBokeh.Sample(input.uv);
    float blend = saturate(coc * pc.strength);
    float3 finalCol = lerp(sharp, bokeh.rgb, blend);
    return float4(finalCol, 1.0);
}
