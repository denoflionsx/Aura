// Extrude shadow volumes into the stencil buffer.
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
