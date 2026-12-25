#include "fullscreen.slang"
#include "lighting_common.slang"

struct BloomPush {
    float2 invSrc;
    float  threshold;
    float  knee;
    float4 tint; // rgb = halation tint, w = filter scale
};

PUSH_CONSTANTS ConstantBuffer<BloomPush> pc;
[[vk::binding(0, 0)]] Sampler2D uSrc;
[[vk::binding(1, 0)]] Sampler2D uSceneDepth;
[[vk::binding(2, 0)]] ConstantBuffer<LightingHeader> uLightHdr;

hfloat4 Highlight(int2 pixel, hfloat mask)
{
    hfloat threshold = hfloat(pc.threshold);
    hfloat knee = hfloat(pc.knee);
    hfloat3 c = hfloat3(uSrc.Load(int3(pixel, 0)).rgb);
    c = clamp(c, kBlack, hfloat3(hfloat(8.0)));
    hfloat peak = Peak_H(c);
    hfloat soft = clamp(peak - (threshold - knee), hfloat(0.0), hfloat(2.0) * knee);
    soft = (soft * soft) / max(hfloat(4.0) * knee, hfloat(1e-4));
    hfloat contrib = max(peak - threshold, soft) / max(peak, hfloat(1e-4));
    c *= contrib;
    hfloat weight = (hfloat(1.0) / (hfloat(1.0) + dot(c, kLuma709Half))) * mask;
    return hfloat4(c * weight, weight);
}

[shader("fragment")]
float4 fs_prefilter(VSOut input) : SV_Target0
{
    // Use exact 2x2 quads in GatherRed order.
    int2 base = int2(input.pos.xy) * 2;
    float2 gather_uv = (float2(base) + 1.0) * pc.invSrc;
    float4 depths = uSceneDepth.GatherRed(gather_uv);
    if (all(depths <= kShaftMinDepth)) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    hfloat4 mask = hfloat4(depths > kShaftMinDepth);
    if (uLightHdr.sceneFogColor.a > 0.5) {
        float4 p0 = mul(uLightHdr.invViewProj, float4(gather_uv * 2.0 - 1.0, 0.0, 1.0));
        float4 pz = mul(uLightHdr.invViewProj, float4(0.0, 0.0, 1.0, 0.0));
        float3 forward = uLightHdr.camForward.xyz;
        float4 projected = dot(p0.xyz, forward) + depths * dot(pz.xyz, forward);
        float4 distance = max(projected / max(abs(p0.w + depths * pz.w), 1e-6) - dot(uLightHdr.eye.xyz, forward), 0.0);
        float4 fog = uLightHdr.sceneFogParams;
        float4 visibility = saturate(clamp(fog.z + distance * fog.w, fog.x, fog.y) / 255.0);
        mask *= hfloat4(smoothstep(0.35, 0.78, visibility));
        if (all(mask <= hfloat(1e-4))) {
            return float4(0.0, 0.0, 0.0, 1.0);
        }
    }

    hfloat4 sum = Highlight(base + int2(0, 1), mask.x);
    sum += Highlight(base + int2(1, 1), mask.y);
    sum += Highlight(base + int2(1, 0), mask.z);
    sum += Highlight(base, mask.w);
    hfloat coverage = (mask.x + mask.y + mask.z + mask.w) * hfloat(0.25);
    hfloat3 result = sum.w > hfloat(1e-4) ? (sum.rgb / sum.w) * coverage : kBlack;
    return float4(float3(result), 1.0);
}

[shader("fragment")]
float4 fs_down(VSOut input) : SV_Target0
{
    float2 o = pc.invSrc * pc.tint.w;
    hfloat3 sum = hfloat3(uSrc.SampleLevel(input.uv, 0.0).rgb) * hfloat(4.0);
    sum += hfloat3(uSrc.SampleLevel(input.uv - o, 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + o, 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2(o.x, -o.y), 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2(-o.x, o.y), 0.0).rgb);
    return float4(float3(sum * hfloat(0.125)), 1.0);
}

[shader("fragment")]
float4 fs_up(VSOut input) : SV_Target0
{
    float2 o = pc.invSrc * pc.tint.w;
    hfloat3 sum = hfloat3(uSrc.SampleLevel(input.uv + float2(-o.x * 2.0, 0.0), 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2(-o.x,  o.y), 0.0).rgb) * hfloat(2.0);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2( 0.0,  o.y * 2.0), 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2( o.x,  o.y), 0.0).rgb) * hfloat(2.0);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2( o.x * 2.0, 0.0), 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2( o.x, -o.y), 0.0).rgb) * hfloat(2.0);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2( 0.0, -o.y * 2.0), 0.0).rgb);
    sum += hfloat3(uSrc.SampleLevel(input.uv + float2(-o.x, -o.y), 0.0).rgb) * hfloat(2.0);
    return float4(float3((sum * hfloat(1.0 / 12.0)) * hfloat3(pc.tint.rgb)), 1.0);
}
