// Ambient Mode backdrop pipeline (Slang):
// Pass 1 (fs_downsample): 4x4 box downsample from active scene into 64x36 buffer + gentle saturation boost
// Pass 2 (fs_blur):       Separable 9-tap Gaussian blur (run H then V)
// Pass 3 (fs_temporal):   Exponential temporal smoothing so glow breathes calmly on cuts
#include "bindings.slang"

struct AmbientPush {
    float2 direction; // (1/w, 0) or (0, 1/h) for blur; unused for downsample/temporal
    float  param0;    // blur radius multiplier or temporal blend alpha
    float  param1;    // saturation boost
};

PUSH_CONSTANTS ConstantBuffer<AmbientPush> pc;
TEXTURE_0(0) Sampler2D uTex0;
TEXTURE_1(0) Sampler2D uTex1;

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

float3 boost_saturation(float3 c, float sat)
{
    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
    return saturate(lerp(float3(luma, luma, luma), c, sat));
}

[shader("fragment")]
float4 fs_downsample(VSOut input) : SV_Target0
{
    // 4-tap rotated box filter for clean 64x36 downsample
    float2 off = pc.direction; // (1 / 64, 1 / 36)
    float3 c = 0.25 * (
        uTex0.Sample(input.uv + float2(-off.x, -off.y) * 0.35).rgb +
        uTex0.Sample(input.uv + float2( off.x, -off.y) * 0.35).rgb +
        uTex0.Sample(input.uv + float2(-off.x,  off.y) * 0.35).rgb +
        uTex0.Sample(input.uv + float2( off.x,  off.y) * 0.35).rgb
    );
    c = boost_saturation(c, pc.param1);
    return float4(c, 1.0);
}

[shader("fragment")]
float4 fs_blur(VSOut input) : SV_Target0
{
    static const float weights[5] = { 0.22702703, 0.19459459, 0.12162162, 0.05405405, 0.01621622 };
    float2 stepUV = pc.direction * pc.param0;
    float3 acc = uTex0.Sample(input.uv).rgb * weights[0];
    for (int i = 1; i < 5; i++) {
        float2 o = stepUV * float(i);
        acc += uTex0.Sample(saturate(input.uv + o)).rgb * weights[i];
        acc += uTex0.Sample(saturate(input.uv - o)).rgb * weights[i];
    }
    return float4(acc, 1.0);
}

[shader("fragment")]
float4 fs_temporal(VSOut input) : SV_Target0
{
    float3 curr = uTex0.Sample(input.uv).rgb;
    float3 prev = uTex1.Sample(input.uv).rgb;
    float3 outCol = lerp(prev, curr, pc.param0);
    return float4(outCol, 1.0);
}
