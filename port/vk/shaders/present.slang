// Swapchain presentation shader (Slang):
// - Sharp Bilinear / Bilinear / Nearest upscaling
// - Optional Classic PS2 CRTC 1-scanline vertical anti-flicker blend
// - YouTube-style Ambient Mode backdrop (or Classic black bars) outside fixed-aspect picture rect
#include "bindings.slang"

struct PresentPush {
    float4 dstRect;     // x, y, w, h in normalized swapchain coordinates [0..1]
    float2 srcSize;     // source image size in pixels
    float2 dstSize;     // destination picture rect size in swapchain pixels
    int    filterMode;  // 0 = Sharp Bilinear, 1 = Bilinear, 2 = Nearest
    int    backdropMode;// 0 = Ambient Mode, 1 = Black Bars
    float  antiFlicker; // 0.0 = Off (default), 1.0 = Classic PS2 1-scanline blend
    float  ambientGain; // Ambient glow brightness multiplier
};

PUSH_CONSTANTS ConstantBuffer<PresentPush> pc;
TEXTURE_0(0) Sampler2D uSceneTex;
TEXTURE_1(0) Sampler2D uAmbientTex;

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

float2 compute_sharp_bilinear_uv(float2 uv, float2 texSize, float2 outSize)
{
    float2 texel = uv * texSize;
    float2 texelFloored = floor(texel);
    float2 s = frac(texel);

    // Optimal integer prescale factor so each texel gets crisp centers and subpixel-accurate edges
    float2 scale = max(float2(1.0, 1.0), floor(outSize / max(texSize, float2(1.0, 1.0))));
    float2 regionRange = 0.5 - 0.5 / scale;

    // Remap [0..1] inside texel so flat center has zero blur and border spans exactly 1 output pixel
    float2 centerDist = s - 0.5;
    float2 f = (centerDist - clamp(centerDist, -regionRange, regionRange)) * scale + 0.5;
    return (texelFloored + f) / texSize;
}

float3 sample_scene(float2 uv)
{
    if (pc.filterMode == 2) {
        // Nearest-neighbor (sample texel center)
        float2 nuv = (floor(uv * pc.srcSize) + 0.5) / pc.srcSize;
        return uSceneTex.Sample(nuv).rgb;
    }
    if (pc.filterMode == 0) {
        // Sharp bilinear
        float2 suv = compute_sharp_bilinear_uv(uv, pc.srcSize, pc.dstSize);
        return uSceneTex.Sample(suv).rgb;
    }
    // Standard bilinear
    return uSceneTex.Sample(uv).rgb;
}

[shader("fragment")]
float4 fs_main(VSOut input) : SV_Target0
{
    float2 rel = (input.uv - pc.dstRect.xy) / max(pc.dstRect.zw, float2(1e-5, 1e-5));
    bool inside = (rel.x >= 0.0 && rel.x <= 1.0 && rel.y >= 0.0 && rel.y <= 1.0);

    if (inside) {
        float3 col = sample_scene(rel);
        if (pc.antiFlicker > 0.5) {
            // Classic PS2 CRTC 2-tap vertical anti-flicker (1 PS2 scanline = 1/448)
            float2 shifted = float2(rel.x, clamp(rel.y + 1.0 / 448.0, 0.0, 1.0));
            float3 col2 = sample_scene(shifted);
            col = lerp(col, col2, 0.5);
        }
        return float4(col, 1.0);
    }

    if (pc.backdropMode == 1) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }

    // YouTube-style Ambient Mode backdrop: soft blurred glow derived from the active picture
    // Map screen UV into a slightly zoomed ambient texture so edges radiate smoothly outward.
    float2 ambUV = saturate(rel);
    float3 glow = uAmbientTex.Sample(ambUV).rgb;

    // Gentle distance falloff & subtle edge vignette
    float2 d = max(max(-rel, rel - 1.0), float2(0.0, 0.0));
    float edgeDist = length(d);
    float falloff = exp(-edgeDist * 1.15);
    float2 vig = input.uv * 2.0 - 1.0;
    float vignette = saturate(1.0 - dot(vig, vig) * 0.28);

    // Soft dark border shadow right at the seam for crisp separation between picture & glow
    float seam = smoothstep(0.0, 0.015, edgeDist);
    float3 ambient = glow * pc.ambientGain * (0.45 + 0.55 * falloff) * vignette * (0.65 + 0.35 * seam);
    return float4(ambient, 1.0);
}
