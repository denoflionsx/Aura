// Full-res post-processing effects (Slang):
// - Radial / transform feedback blur (SetReflex / ccBufferSampling type 0)
// - Raster scanline noise (ccRasterNoize)
// - Color inversion (ccBufferReverce)
#include "bindings.slang"

struct PostPush {
    float4 color;      // rgba tint / alpha
    float4 params0;    // reflex: xy = center UV, z = scaleX, w = scaleY | noise: x = time/seed, y = intensity
    float4 params1;    // reflex: x = sin(roll), y = cos(roll), z = offX, w = offY
};

PUSH_CONSTANTS ConstantBuffer<PostPush> pc;
TEXTURE_0(0) Sampler2D uSceneColor;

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

[shader("fragment")]
float4 fs_reflex(VSOut input) : SV_Target0
{
    float2 p = input.uv - pc.params0.xy;
    float2 scaled = p / max(pc.params0.zw, float2(1e-4, 1e-4));
    float s = pc.params1.x;
    float c = pc.params1.y;
    float2 rot = float2(scaled.x * c - scaled.y * s, scaled.x * s + scaled.y * c);
    float2 sampleUV = saturate(rot + pc.params0.xy - pc.params1.zw);
    float3 col = uSceneColor.Sample(sampleUV).rgb * pc.color.rgb * 2.0;
    return float4(saturate(col), saturate(pc.color.a));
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
