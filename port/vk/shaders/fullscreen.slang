#include "bindings.slang"

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

[shader("vertex")]
VSOut vs_main(uint vid : SV_VulkanVertexID)
{
    VSOut o;
    float2 p = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    o.pos = float4(p, 0.0, 1.0);
    o.uv  = p * 0.5 + 0.5;
    FLIP_CLIP_Y(o.pos);
    return o;
}
