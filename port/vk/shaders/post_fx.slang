#include "fullscreen.slang"

struct PostPush {
    float4 color;      // rgba tint / alpha
    float4 params0;    // reflex: xy = center UV, z = scaleX, w = scaleY | noise: x = time/seed, y = intensity
    float4 params1;    // reflex: x = sin(roll), y = cos(roll), z = offX, w = offY
};

PUSH_CONSTANTS ConstantBuffer<PostPush> pc;
TEXTURE_0(0) Sampler2D uSceneColor;

#ifdef IMOQ_WGSL
static const uint kPostHdr = 0u;
#else
[[vk::constant_id(0)]] const uint kPostHdr = 0u;
#endif

#ifndef IMOQ_WGSL
[shader("fragment")]
float4 fs_restore(VSOut input) : SV_Target0
{
    return uSceneColor.Sample(input.uv);
}
#endif

[shader("fragment")]
float4 fs_shadow() : SV_Target0
{
    return pc.color;
}

[shader("fragment")]
float4 fs_reflex(VSOut input) : SV_Target0
{
    float2 p = input.uv - pc.params0.xy;
    float2 scaled = p / max(pc.params0.zw, float2(1e-4, 1e-4));
    float s = pc.params1.x;
    float c = pc.params1.y;
    float2 rot = float2(scaled.x * c - scaled.y * s, scaled.x * s + scaled.y * c);
    float2 sampleUV = saturate(rot + pc.params0.xy - pc.params1.zw);
    float3 tex_col = uSceneColor.Sample(sampleUV).rgb;
    float3 tint = pc.color.rgb * 2.0;
#ifndef IMOQ_WGSL
    if (kPostHdr == 1u) {
        return float4(Srgb_To_Hdr_Surface(saturate(tex_col * tint)), saturate(pc.color.a));
    }
    if (kPostHdr == 2u) {
        return float4(max(tex_col * Srgb_To_Linear(saturate(tint)), float3(0.0, 0.0, 0.0)), saturate(pc.color.a));
    }
#endif
    return float4(saturate(tex_col * tint), saturate(pc.color.a));
}

float hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

[shader("fragment")]
float4 fs_noise(VSOut input) : SV_Target0
{
    // Scanline horizontal displacement matching ccRasterNoize (neutral 0x80 = 1.0x)
    float lineY = floor(input.uv.y * 224.0);
    float n = hash12(float2(lineY, pc.params0.x + pc.params0.z));
    float shift = (n - 0.5) * 2.0 * pc.params0.y;
    float3 col = uSceneColor.Sample(saturate(input.uv + float2(shift, 0.0))).rgb;
    return float4(saturate(col * pc.color.rgb * 2.0), saturate(pc.color.a));
}

[shader("fragment")]
float4 fs_invert(VSOut input) : SV_Target0
{
    float3 col = uSceneColor.Sample(input.uv).rgb;
    return float4(saturate(1.0 - col), saturate(pc.color.a));
}
