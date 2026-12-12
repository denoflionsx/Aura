// Full-resolution stencil shadow volumes (Slang):
// Pass 1 (vs_volume / fs_volume): Renders extruded shadow volume geometry into S8 stencil buffer
//                                 (depth-fail Carmack's Reverse or depth-pass increment/decrement).
// Pass 2 (vs_composite / fs_composite): Full-screen shadow tint over stenciled pixels.
#include "bindings.slang"

struct ShadowVolumePush {
    float4x4 mvp;
    float4   extrudeVec; // xyz = shadowVector * shadowLength in local space, w = vertexScale
};

PUSH_CONSTANTS ConstantBuffer<ShadowVolumePush> sv;

struct ShadowVSIn {
    float3 pos     : POSITION; // xyz in local shadow mesh space
    float  extrude : TEXCOORD0; // 0.0 = near cap vertex, 1.0 = extruded far vertex
};

[shader("vertex")]
float4 vs_volume(ShadowVSIn input) : SV_Position
{
    float3 p = input.pos * sv.extrudeVec.w + sv.extrudeVec.xyz * input.extrude;
    return CLIP_Y(mul(sv.mvp, float4(p, 1.0)));
}

[shader("fragment")]
float4 fs_volume() : SV_Target0
{
    // Color writes are disabled during stencil volume pass.
    return float4(0.0, 0.0, 0.0, 0.0);
}

struct CompositePush {
    float4 shadowColor; // rgb = tint (0,0,0), a = shadow alpha (0..1)
};

PUSH_CONSTANTS ConstantBuffer<CompositePush> cp;

[shader("vertex")]
float4 vs_composite(uint vid : SV_VertexID) : SV_Position
{
    float2 p = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    return CLIP_Y(float4(p, 0.0, 1.0));
}

[shader("fragment")]
float4 fs_composite() : SV_Target0
{
    return cp.shadowColor;
}
