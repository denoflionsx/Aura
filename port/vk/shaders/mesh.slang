// Native 3D mesh shader (Slang, column-major matrices):
// Static + GPU-skinned (mc03m/mc03b/mc04), exact PS2 VU1 lighting, fog, TFX/TCC,
// alpha test + AFAIL=FB_ONLY 2-pass fringes, FIX alpha, and native-res water refraction.
#include "bindings.slang"

struct DrawUniforms {
    float4x4 mvp;           // Local -> Vulkan Clip Space (Reverse-Z: near=1, far=0)
    float4x4 lightNormal;   // Rows 0..2: -light directions in local space (VU0 NormalLightMatrix * LW)
    float4x4 lightColor;    // Cols 0..2: light RGB, Col 3: ambient RGB
    float4   fogParams;     // x=fogMin, y=fogMax, z=fogB, w=fogA
    float4   fogColor;      // rgb in [0..1], a=fogEnable (0 or 1)
    float4   matParams;     // x=transparency, y=aref (0..1), z=uvOffU, w=uvOffV
    float4   texSize;       // xy=texel size (w,h), zw=viewport size (w,h)
    float4   blendParams;   // x=fixAlpha [0..1] when FLAG_USE_FIX_ALPHA set
    float4   regionClamp;   // x=MINU, y=MAXU, z=MINV, w=MAXV (GS CLAMP_1 region params in texels)
    uint     flags;         // bit 0: lit, bit 1: textured, bits 2..3: tfx (0..3), bit 4: waterRefract,
                            // bit 5: normalNonUniformScale (mc04), bit 6: noVertexColor, bits 7..9: atst,
                            // bit 10: afailPass, bit 11: alphaTestEnable, bit 12: tcc (RGBA vs RGB),
                            // bit 13: skinned (clamp light at 255 vs 128), bit 14: useFixAlpha,
                            // bits 15..16: wms (0..3), bits 17..18: wmt (0..3), bit 19: skipZeroAlpha
    uint     boneOffset;    // Offset into boneMatrices SSBO
    uint     infOffset;     // Offset into influences SSBO (for vs_skinned)
    uint     vertOffset;    // Offset into skinnedVerts SSBO (for vs_skinned)
};

struct BoneMatrix {
    float4x4 mat;
};

struct SkinInfluence {
    float4 posWeight;  // xyz = bone-local position, w = weight
    float4 normBone;   // xyz = bone-local normal, w = asfloat(boneIndex)
};

struct SkinnedVertMeta {
    uint   firstInf;
    uint   infCount;
    float2 uv;
    uint   color; // RGBA8 packed
    uint   pad;
};

[[vk::binding(0, 0)]] ConstantBuffer<DrawUniforms> uDraw;
[[vk::binding(1, 0)]] StructuredBuffer<BoneMatrix> uBones;
[[vk::binding(2, 0)]] StructuredBuffer<SkinInfluence> uInfluences;
[[vk::binding(3, 0)]] StructuredBuffer<SkinnedVertMeta> uSkinVerts;
TEXTURE_0(1) Sampler2D uTex;

struct StaticVSIn {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float4 color  : COLOR0;
    float2 uv     : TEXCOORD0;
};

struct VSOut {
    float4 pos       : SV_Position;
    float4 color     : COLOR0;
    float2 uv        : TEXCOORD0;
    float  fogFactor : TEXCOORD1;
};

static const uint FLAG_LIT           = 1u << 0;
static const uint FLAG_TEXTURED      = 1u << 1;
static const uint FLAG_WATER         = 1u << 4;
static const uint FLAG_MC04          = 1u << 5;
static const uint FLAG_NO_VCOL       = 1u << 6;
static const uint FLAG_AFAIL_PASS    = 1u << 10;
static const uint FLAG_ATEST         = 1u << 11;
static const uint FLAG_TCC           = 1u << 12;
static const uint FLAG_SKINNED         = 1u << 13;
static const uint FLAG_USE_FIX_ALPHA   = 1u << 14;
static const uint FLAG_SKIP_ZERO_ALPHA = 1u << 19;

static const float PS2_HALF    = 128.0 / 255.0;
static const float PS2_DOUBLE  = 255.0 / 128.0;

float4 unpack_rgba8(uint c)
{
    return float4(
        float((c >>  0) & 0xFFu) / 255.0,
        float((c >>  8) & 0xFFu) / 255.0,
        float((c >> 16) & 0xFFu) / 255.0,
        float((c >> 24) & 0xFFu) / 255.0
    );
}

float3 compute_ps2_lighting(float3 n, bool isSkinned)
{
    // PS2 VU1 lighting (mc_SetMatrix / mc03m / mc03b):
    //   Each of the 3 light direction rows in lightNormal is normalized before dotting with n
    //   so non-unit object scale in local_world never blows out or dims lighting!
    float3 l0 = uDraw.lightNormal[0].xyz;
    float3 l1 = uDraw.lightNormal[1].xyz;
    float3 l2 = uDraw.lightNormal[2].xyz;
    float len0 = dot(l0, l0);
    float len1 = dot(l1, l1);
    float len2 = dot(l2, l2);
    if (len0 > 1e-8) l0 *= rsqrt(len0);
    if (len1 > 1e-8) l1 *= rsqrt(len1);
    if (len2 > 1e-8) l2 *= rsqrt(len2);

    float3 dots = max(float3(0.0, 0.0, 0.0), float3(dot(l0, n), dot(l1, n), dot(l2, n)));
    float3 c = mul(uDraw.lightColor, float4(dots, 1.0)).rgb;
    float maxLit = isSkinned ? 1.0 : PS2_HALF;
    return clamp(c * PS2_HALF, 0.0, maxLit);
}

float compute_fog(float wEye)
{
    if (uDraw.fogColor.a < 0.5) {
        return 1.0;
    }
    float f = clamp(uDraw.fogParams.z + wEye * uDraw.fogParams.w, uDraw.fogParams.x, uDraw.fogParams.y);
    return saturate(f / 255.0);
}

[shader("vertex")]
VSOut vs_static(StaticVSIn input)
{
    VSOut o;
    float4 clip = mul(uDraw.mvp, float4(input.pos, 1.0));
    o.pos = clip;

    float4 col;
    if ((uDraw.flags & FLAG_LIT) != 0u) {
        float nLen = length(input.normal);
        float3 nNorm = (nLen > 1e-5) ? (input.normal / nLen) : float3(0.0, 0.0, 0.0);
        float3 rgb = compute_ps2_lighting(nNorm, false);
        col = float4(rgb, PS2_HALF * uDraw.matParams.x);
    } else if ((uDraw.flags & FLAG_NO_VCOL) != 0u) {
        col = float4(PS2_HALF, PS2_HALF, PS2_HALF, PS2_HALF * uDraw.matParams.x);
    } else {
        col = float4(input.color.rgb, input.color.a * uDraw.matParams.x);
    }
    o.color = col;
    o.uv = input.uv + uDraw.matParams.zw;
    o.fogFactor = compute_fog(clip.w);
    FLIP_CLIP_Y(o.pos);
    return o;
}

[shader("vertex")]
VSOut vs_skinned(uint vid : SV_VertexID)
{
    VSOut o;
    SkinnedVertMeta meta = uSkinVerts[uDraw.vertOffset + vid];

    float3 pos = float3(0.0, 0.0, 0.0);
    float3 nrm = float3(0.0, 0.0, 0.0);

    for (uint i = 0u; i < meta.infCount; i++) {
        SkinInfluence inf = uInfluences[uDraw.infOffset + meta.firstInf + i];
        uint boneIdx = asuint(inf.normBone.w);
        float4x4 bm = uBones[uDraw.boneOffset + boneIdx].mat;
        float w = inf.posWeight.w;

        float3 p = mul(bm, float4(inf.posWeight.xyz, 1.0)).xyz;
        pos += p * w;

        float3 n = mul((float3x3)bm, inf.normBone.xyz);
        if ((uDraw.flags & FLAG_MC04) != 0u) {
            float lenSq = max(dot(n, n), 1e-6);
            n *= rsqrt(lenSq);
        }
        nrm += n * w;
    }

    float4 clip = mul(uDraw.mvp, float4(pos, 1.0));
    o.pos = clip;

    float nLen = length(nrm);
    float3 nNorm = (nLen > 1e-5) ? (nrm / nLen) : float3(0.0, 0.0, 0.0);

    float4 col;
    if ((uDraw.flags & FLAG_LIT) != 0u) {
        float3 rgb = compute_ps2_lighting(nNorm, true);
        col = float4(rgb, PS2_HALF * uDraw.matParams.x);
    } else {
        float4 vc = unpack_rgba8(meta.color);
        col = float4(vc.rgb, vc.a * uDraw.matParams.x);
    }

    o.color = col;
    o.uv = meta.uv + uDraw.matParams.zw;
    o.fogFactor = compute_fog(clip.w);
    FLIP_CLIP_Y(o.pos);
    return o;
}

bool alpha_test_pass(float a, float aref, uint atst)
{
    int ai = int(floor(a * 255.0 + 0.5));
    int ri = int(floor(aref * 255.0 + 0.5));
    switch (atst) {
    case 0u: return false;    // NEVER
    case 1u: return true;     // ALWAYS
    case 2u: return ai <  ri; // LESS
    case 3u: return ai <= ri; // LEQUAL
    case 4u: return ai == ri; // EQUAL
    case 5u: return ai >= ri; // GEQUAL
    case 6u: return ai >  ri; // GREATER
    case 7u: return ai != ri; // NOTEQUAL
    default: return true;
    }
}

float2 apply_gs_region_clamp(float2 uv, float2 texSize, uint wms, uint wmt, float4 rc)
{
    float2 outUV = uv;
    if (wms == 2u) { // REGION_CLAMP
        outUV.x = clamp(uv.x, (rc.x + 0.5) / texSize.x, (rc.y + 0.5) / texSize.x);
    } else if (wms == 3u) { // REGION_REPEAT
        float tx = uv.x * texSize.x;
        int ix = (int(floor(tx)) & int(rc.x)) | int(rc.y);
        outUV.x = (float(ix) + frac(tx)) / texSize.x;
    }
    if (wmt == 2u) { // REGION_CLAMP
        outUV.y = clamp(uv.y, (rc.z + 0.5) / texSize.y, (rc.w + 0.5) / texSize.y);
    } else if (wmt == 3u) { // REGION_REPEAT
        float ty = uv.y * texSize.y;
        int iy = (int(floor(ty)) & int(rc.z)) | int(rc.w);
        outUV.y = (float(iy) + frac(ty)) / texSize.y;
    }
    return outUV;
}

[shader("fragment")]
float4 fs_main(VSOut input) : SV_Target0
{
    float4 outCol = input.color;

    if (kModulate) {
        outCol = saturate(uTex.Sample(input.uv) * input.color * PS2_DOUBLE);
    }
    else if ((uDraw.flags & FLAG_TEXTURED) != 0u) {
        float2 uv = input.uv;
        float4 tex;
        if ((uDraw.flags & FLAG_WATER) != 0u) {
            uv = input.pos.xy / max(uDraw.texSize.zw, float2(1.0, 1.0));
            tex = uTex.Sample(uv);
        } else {
            uint wms = (uDraw.flags >> 15) & 3u;
            uint wmt = (uDraw.flags >> 17) & 3u;
            if ((wms >= 2u || wmt >= 2u) && uDraw.texSize.x > 1.0 && uDraw.texSize.y > 1.0) {
                float2 dx = ddx(uv);
                float2 dy = ddy(uv);
                float2 cuv = apply_gs_region_clamp(uv, uDraw.texSize.xy, wms, wmt, uDraw.regionClamp);
                tex = uTex.SampleGrad(cuv, dx, dy);
            } else {
                tex = uTex.Sample(uv);
            }
        }
        uint tfx = (uDraw.flags >> 2) & 3u;
        bool tcc = (uDraw.flags & FLAG_TCC) != 0u;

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

    // Alpha test + 2-pass AFAIL=FB_ONLY soft-fringe handling
    if (kAlphaTest && (uDraw.flags & FLAG_ATEST) != 0u) {
        uint atst = kModulate ? 5u : (uDraw.flags >> 7) & 7u;
        bool pass = alpha_test_pass(outCol.a, uDraw.matParams.y, atst);
        if ((uDraw.flags & FLAG_AFAIL_PASS) != 0u) {
            if (pass || (((uDraw.flags & FLAG_SKIP_ZERO_ALPHA) != 0u) && outCol.a < (1.0 / 255.0))) {
                discard;
            }
        } else {
            if (!pass) {
                discard;
            }
        }
    }

    // PS2 linear fog blend
    if (uDraw.fogColor.a > 0.5) {
        outCol.rgb = lerp(uDraw.fogColor.rgb, outCol.rgb, input.fogFactor);
    }

    float blendAlpha = !kModulate && ((uDraw.flags & FLAG_USE_FIX_ALPHA) != 0u)
        ? uDraw.blendParams.x
        : saturate(outCol.a * PS2_DOUBLE);
    return float4(outCol.rgb, blendAlpha);
}
