// Native 2D UI, sprite, font, kanji, mask & fade shader (Slang).
// Supports Sharp Bilinear (fwidth-adaptive), Bilinear, Classic Nearest, PS2 TFX/TCC, ATST, and FIX alpha.
#include "bindings.slang"

struct UiPush {
    float2 texSize;     // Texture dimensions in pixels (0 if untextured)
    float2 dstSize;     // Target viewport dimensions in pixels
    int    filterMode;  // 0 = Sharp Bilinear, 1 = Bilinear, 2 = Nearest
    uint   flags;       // bit 0: textured, bits 1..2: tfx, bit 3: tcc, bit 4: alphaTest,
                        // bits 5..7: atst, bit 8: useFixAlpha, bits 9..10: wms, bits 11..12: wmt,
                        // bit 13: afailPass, bit 14: skipZeroAlpha
    float  aref;        // Alpha test threshold [0..1]
    float  fixAlpha;    // Fixed blend alpha [0..1] when bit 8 set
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

static const bool kSharpEffect = (kFeatures & 4u) != 0;
static const float PS2_DOUBLE = 255.0 / 128.0;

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

float2 clamp_ui_uv(float2 uv, float2 texSize, float4 uvBounds, uint wms, uint wmt, float4 rc)
{
    float2 outUV = uv;
    if (wms == 2u) {
        outUV.x = clamp(uv.x, (rc.x + 0.5) / texSize.x, (rc.y + 0.5) / texSize.x);
    } else if (wms == 3u) {
        float tx = uv.x * texSize.x;
        int ix = (int(floor(tx)) & int(rc.x)) | int(rc.y);
        outUV.x = (float(ix) + frac(tx)) / texSize.x;
    } else if (uvBounds.z >= uvBounds.x) {
        outUV.x = clamp(uv.x, uvBounds.x, uvBounds.z);
    }

    if (wmt == 2u) {
        outUV.y = clamp(uv.y, (rc.z + 0.5) / texSize.y, (rc.w + 0.5) / texSize.y);
    } else if (wmt == 3u) {
        float ty = uv.y * texSize.y;
        int iy = (int(floor(ty)) & int(rc.z)) | int(rc.w);
        outUV.y = (float(iy) + frac(ty)) / texSize.y;
    } else if (uvBounds.w >= uvBounds.y) {
        outUV.y = clamp(uv.y, uvBounds.y, uvBounds.w);
    }
    return outUV;
}

bool alpha_test_pass(float a, float aref, uint atst)
{
    int ai = int(floor(a * 255.0 + 0.5));
    int ri = int(floor(aref * 255.0 + 0.5));
    switch (atst) {
    case 0u: return false;
    case 1u: return true;
    case 2u: return ai <  ri;
    case 3u: return ai <= ri;
    case 4u: return ai == ri;
    case 5u: return ai >= ri;
    case 6u: return ai >  ri;
    case 7u: return ai != ri;
    default: return true;
    }
}

[shader("fragment")]
float4 fs_main(VSOut input) : SV_Target0
{
    float4 outCol = input.color;

    if (kModulate || (pc.flags & 1u) != 0u) {
        float2 tsz = max(pc.texSize, float2(1.0, 1.0));
        uint wms = kModulate ? 0u : (pc.flags >> 9) & 3u;
        uint wmt = kModulate ? 0u : (pc.flags >> 11) & 3u;
        float2 baseUV = clamp_ui_uv(input.uv, tsz, input.uvBounds, wms, wmt, pc.regionClamp);

        float4 tex;
        if (kSharpEffect) {
            tex = uTex.SampleLevel(sharp_uv(input.uv, pc.texSize), 0.0);
        }
        else if (pc.filterMode == 2) {
            float2 nuv = (floor(baseUV * tsz) + 0.5) / tsz;
            nuv = clamp_ui_uv(nuv, tsz, input.uvBounds, wms, wmt, pc.regionClamp);
            tex = uTex.SampleLevel(nuv, 0.0);
        } else if (pc.filterMode == 0 && pc.texSize.x > 1.0 && pc.texSize.y > 1.0) {
            float2 suv = sharp_uv(input.uv, tsz);
            suv = clamp_ui_uv(suv, tsz, input.uvBounds, wms, wmt, pc.regionClamp);
            tex = uTex.SampleLevel(suv, 0.0);
        } else {
            tex = uTex.SampleLevel(baseUV, 0.0);
        }

        uint tfx = kModulate ? 0u : (pc.flags >> 1) & 3u;
        bool tcc = kModulate || ((pc.flags >> 3) & 1u) != 0u;

        if (tfx == 0u) { // MODULATE
            outCol.rgb = saturate(tex.rgb * input.color.rgb * PS2_DOUBLE);
            outCol.a   = tcc ? saturate(tex.a * input.color.a * PS2_DOUBLE) : input.color.a;
        } else if (tfx == 1u) { // DECAL
            outCol.rgb = tex.rgb;
            outCol.a   = tcc ? tex.a : input.color.a;
        } else if (tfx == 2u) { // HIGHLIGHT
            outCol.rgb = saturate(tex.rgb * input.color.rgb * PS2_DOUBLE + input.color.a);
            outCol.a   = tcc ? saturate(tex.a + input.color.a) : input.color.a;
        } else { // HIGHLIGHT2
            outCol.rgb = saturate(tex.rgb * input.color.rgb * PS2_DOUBLE + input.color.a);
            outCol.a   = tcc ? tex.a : input.color.a;
        }
    }

    if (kAlphaTest && (pc.flags & (1u << 4)) != 0u) {
        uint atst = kModulate ? 5u : (pc.flags >> 5) & 7u;
        bool pass = alpha_test_pass(outCol.a, pc.aref, atst);
        if ((pc.flags & (1u << 13)) != 0u) {
            if (pass || (((pc.flags & (1u << 14)) != 0u) && outCol.a < (1.0 / 255.0))) {
                discard;
            }
        } else if (!pass) {
            discard;
        }
    }

    if (!kAlphaTest && (pc.flags & (1u << 14)) != 0u && outCol.a < (1.0 / 255.0)) {
        outCol.a = 0.0;
    }

    float blendAlpha = !kModulate && ((pc.flags & (1u << 8)) != 0u)
        ? pc.fixAlpha
        : saturate(outCol.a * PS2_DOUBLE);
    return float4(outCol.rgb, blendAlpha);
}
