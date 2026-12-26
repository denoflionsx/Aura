#include "material.slang"

struct UiPush {
    float2 texSize;     // Texture dimensions in pixels (0 if untextured)
    float2 dstSize;     // Target viewport dimensions in pixels
    int    filterMode;  // 0 sharp bilinear, 1 bilinear, 2 nearest, 3 replacement mips
    uint   flags;
    float  aref;        // Alpha test threshold [0..1]
    float  fixAlpha;
    float4 regionClamp; // x=MINU, y=MAXU, z=MINV, w=MAXV (GS CLAMP_1 in texels)
};

PUSH_CONSTANTS ConstantBuffer<UiPush> pc;
TEXTURE_0(0) Sampler2D uTex;

struct VSIn {
    float3 pos      : POSITION;  // xy in NDC [-1..1], z in Reverse-Z [0..1]
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
    float4 uvBounds : TEXCOORD1; // Per-sprite UV clamp [minU, minV, maxU, maxV] (unclamped = +-1e9)
};

struct VSOut {
    float4 pos      : SV_Position;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
    float4 uvBounds : TEXCOORD1;
};

static const bool kSharpEffect = (kFeatures & DrawFeature::SharpEffect) != 0;

[shader("vertex")]
VSOut vs_main(VSIn input)
{
    VSOut o;
    o.pos      = float4(input.pos, 1.0);
    o.uv       = input.uv;
    o.color    = input.color;
    o.uvBounds = input.uvBounds;
    FLIP_CLIP_Y(o.pos);
    return o;
}

float2 sharp_uv(float2 uv, float2 texSize)
{
    float2 texel = uv * texSize;
    float2 texelFloored = floor(texel);
    float2 s = frac(texel);
    float2 fw = max(fwidth(texel), float2(1e-4, 1e-4));
    float2 scale = max(float2(1.0, 1.0), 1.0 / fw);
    float2 regionRange = 0.5 - 0.5 / scale;
    float2 centerDist = s - 0.5;
    float2 f = (centerDist - clamp(centerDist, -regionRange, regionRange)) * scale + 0.5;
    return (texelFloored + f) / texSize;
}

float4 Shade(VSOut input, out bool failed)
{
    failed = false;
    float4 outCol = input.color;

    bool hdr = kHdrTarget && (pc.flags & DrawFlag::HdrTexture) != 0u;
    if (kModulate || (pc.flags & DrawFlag::Textured) != 0u) {
        float2 tsz = max(pc.texSize, float2(1.0, 1.0));
        uint wms = kModulate ? 0u : (pc.flags >> DrawFlag::ClampShift) & 3u;
        uint wmt = kModulate ? 0u : (pc.flags >> (DrawFlag::ClampShift + 2)) & 3u;
        float2 baseUV = Clamp_UV(input.uv, tsz, wms, wmt, pc.regionClamp, input.uvBounds);

        float4 tex;
#ifndef IMOQ_WGSL
        // Minify high-resolution UI pages without changing derivatives at atlas boundaries.
        if (pc.filterMode == 3) {
            tex = uTex.SampleGrad(baseUV, ddx(input.uv), ddy(input.uv));
        }
        else
#endif
        if (kSharpEffect) {
            tex = uTex.SampleLevel(sharp_uv(input.uv, pc.texSize), 0.0);
        }
        else if (pc.filterMode == 2) {
            float2 nuv = (floor(baseUV * tsz) + 0.5) / tsz;
            nuv = Clamp_UV(nuv, tsz, wms, wmt, pc.regionClamp, input.uvBounds);
            tex = uTex.SampleLevel(nuv, 0.0);
        }
        else if (pc.filterMode == 0 && pc.texSize.x > 1.0 && pc.texSize.y > 1.0) {
            float2 suv = sharp_uv(input.uv, tsz);
            suv = Clamp_UV(suv, tsz, wms, wmt, pc.regionClamp, input.uvBounds);
            tex = uTex.SampleLevel(suv, 0.0);
        }
        else {
            tex = uTex.SampleLevel(baseUV, 0.0);
        }

        outCol = Apply_Texture(tex, input.color, pc.flags, hdr, false);
    }

    if (kAlphaTest && (pc.flags & DrawFlag::AlphaTest) != 0u) {
        failed = Fails_Alpha_Test(outCol.a, pc.aref, pc.flags);
    }
    else if ((pc.flags & DrawFlag::SkipZero) != 0u && outCol.a < (1.0 / 255.0)) {
        outCol.a = 0.0;
    }

    float blendAlpha = Blend_Alpha(outCol.a, pc.fixAlpha, pc.flags);
#ifndef IMOQ_WGSL
    if (kHdrTarget && !hdr) {
        if (kHdrAdditive) {
            outCol.rgb = float3(Srgb_To_Hdr_Additive_H(hfloat3(outCol.rgb), hfloat(blendAlpha)));
        }
        else if (kHdrLinearBlend) {
            outCol.rgb = float3(Srgb_To_Linear_H(hfloat3(outCol.rgb)));
        }
        else if (kHdrAlphaBlend) {
            outCol.rgb = float3(Srgb_To_Hdr_Alpha_H(hfloat3(outCol.rgb), hfloat(blendAlpha)));
        }
        else {
            outCol.rgb = float3(Srgb_To_Hdr_Surface_H(hfloat3(outCol.rgb)));
        }
    }
#endif
    return float4(outCol.rgb, blendAlpha);
}

[shader("fragment")]
float4 fs_main(VSOut input) : SV_Target0
{
    bool failed;
    float4 color = Shade(input, failed);
    if (failed) {
        discard;
    }
    return color;
}

[shader("fragment")]
DepthOut fs_depth(VSOut input)
{
    bool failed;
    float4 color = Shade(input, failed);
    return Depth_Out(color, input.pos.z, failed);
}
