#include "material.slang"

struct DrawUniforms {
    float4x4 mvp;
#ifdef IMOQ_WGSL
    float4x4 lightNormal;
    float4x4 lightColor;
    float4   fogParams;
    float4   fogColor;      // w enables fog
    float4   viewport;
#else
    float4x4 world;
    float4   lightDir0;     // light rows, w = inverse head extent
    float4   lightDir1;
    float4   lightDir2;
    float4   actorCenter;   // w = bone + 1 or static face axis (+1 X, -1 Z)
    float4x4 lightColor;
#endif
    float4   matParams;     // opacity, alpha reference, UV offset
    float4   regionClamp;
    float2   texSize;
    float    fixedAlpha;
    uint     flags;
#ifndef IMOQ_WGSL
    uint     lightingTags;
#endif
};

#ifndef IMOQ_WGSL
struct CameraUniforms {
    float4x4 viewProj;      // World -> Clip
    float4   fogParams;     // x=fogMin, y=fogMax, z=fogB, w=fogA
    float4   fogColor;      // rgb in [0..1]
    float4   viewport;      // xy=viewport size (w,h)
};
#endif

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
#ifndef IMOQ_WGSL
[[vk::binding(4, 0)]] ConstantBuffer<CameraUniforms> uCamera;
#endif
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
#ifdef IMOQ_LIGHTING
    float3 worldPosition : TEXCOORD2;
    float3 normal : TEXCOORD3;
    float3 detail : TEXCOORD4; // face weight and hair coordinates, or baked fade
    float3 fogColor : TEXCOORD5;
    nointerpolation float3 headUp : TEXCOORD6;
    nointerpolation float3 headSide : TEXCOORD7;
#endif
};

static const float PS2_HALF = 128.0 / 255.0;

float4 unpack_rgba8(uint color)
{
    return float4((color >> uint4(0, 8, 16, 24)) & 255u) / 255.0;
}

// Remove object scale from each VU1 light row.
float3 Light_Row(float3 light)
{
    float squared = dot(light, light);
    if (squared > 1e-8) {
        light *= rsqrt(squared);
    }
    return light;
}

float3 compute_ps2_lighting(float3 n, bool isSkinned)
{
#ifdef IMOQ_WGSL
    float3 l0 = uDraw.lightNormal[0].xyz;
    float3 l1 = uDraw.lightNormal[1].xyz;
    float3 l2 = uDraw.lightNormal[2].xyz;
#else
    float3 l0 = uDraw.lightDir0.xyz;
    float3 l1 = uDraw.lightDir1.xyz;
    float3 l2 = uDraw.lightDir2.xyz;
#endif
    float3 dots = max(0.0, float3(dot(Light_Row(l0), n), dot(Light_Row(l1), n), dot(Light_Row(l2), n)));
    float3 c = mul(uDraw.lightColor, float4(dots, 1.0)).rgb;
    float maxLit = isSkinned ? 1.0 : PS2_HALF;
    return clamp(c * PS2_HALF, 0.0, maxLit);
}

float compute_fog(float wEye)
{
#ifdef IMOQ_WGSL
    if (uDraw.fogColor.a < 0.5) {
        return 1.0;
    }
    float f = clamp(uDraw.fogParams.z + wEye * uDraw.fogParams.w, uDraw.fogParams.x, uDraw.fogParams.y);
#else
    if ((uDraw.flags & DrawFlag::Fog) == 0u) {
        return 1.0;
    }
    float f = clamp(uCamera.fogParams.z + wEye * uCamera.fogParams.w, uCamera.fogParams.x, uCamera.fogParams.y);
#endif
    return saturate(f / 255.0);
}

#ifdef IMOQ_LIGHTING
static const bool kPreWorldNormal = kScenery || kToonActor;
static const bool kHeightFog = (kFeatures & DrawFeature::HeightFog) != 0u;
static const bool kActorFog = kToonActor && kHdrTarget && kHeightFog;

float3 World_Normal_Fast(float3x3 world, float3 normal)
{
    float3x3 basis = transpose(world);
    float3 scale = float3(dot(basis[0], basis[0]), dot(basis[1], basis[1]), dot(basis[2], basis[2]));
    return Safe_Normal(mul(world, normal / max(scale, 1e-8)));
}

float3 Actor_Fog_Color(float3 position)
{
    return kActorFog ? float3(Fog_Color_Linear(position, Srgb_To_Linear_H(hfloat3(uCamera.fogColor.rgb)), scene)) : 0.0;
}

float3 Head_Normal_Ellipsoid(float3 local_pos, float3 local_normal, out float face)
{
    float3 inv_ext = float3(uDraw.lightDir0.w, uDraw.lightDir1.w, uDraw.lightDir2.w);
    float3 rel = (local_pos - uDraw.actorCenter.xyz) * inv_ext;
    float3 rounded = Safe_Normal(rel);
    // Normalize the front-face mask to local +X up, +Y forward.
    if (uDraw.actorCenter.w < 0.0) {
        rel.xy = float2(rel.z, -rel.y);
    }
    face = smoothstep(-0.12, 0.35, rel.y) * (1.0 - smoothstep(0.55, 0.95, rel.x));
    float n_len = length(local_normal);
    float3 unit_n = n_len > 1e-5 ? (local_normal / n_len) : rounded;
    if (kToonActor) {
        // Flatten the cheeks towards the front while preserving the cut of the hair.
        float3 front = uDraw.actorCenter.w < 0.0 ? float3(0.84, -0.14, 0.74) : float3(0.74, 0.14, 0.84);
        float3 dome = float3(rounded.x * front.x, rounded.y + front.y, rounded.z * front.z);
        return Safe_Normal(lerp(unit_n, lerp(rounded, dome, face), 0.43 + face * 0.49));
    }
    return Safe_Normal(lerp(unit_n, rounded, 0.72 + face * 0.10));
}

void Hair_Coordinates(inout VSOut result, float3 local, float3 up, float3 side)
{
    float2 offset = local.yz - uDraw.actorCenter.yz;
    result.detail.yz = float2(offset.y, (local.x + 4.5 - 0.12 * min(0.0, offset.x)) / 26.0);
    result.headUp = Safe_Normal(mul((float3x3)uDraw.world, up));
    result.headSide = Safe_Normal(mul((float3x3)uDraw.world, side));
}
#endif

float3 Vertex_Normal(float3 n)
{
    float len = length(n);
    return len > 1e-5 ? n / len : 0.0;
}

float4 Lit_Vertex(float3 normal, bool skinned)
{
#ifdef IMOQ_LIGHTING
    float3 color = float3(PS2_HALF);
    if (kToonActor && (uDraw.flags & DrawFlag::Staged) != 0u) {
        color = compute_ps2_lighting(skinned ? normal : Safe_Normal(normal), skinned);
    }
#else
    float3 color = compute_ps2_lighting(skinned ? normal : Vertex_Normal(normal), skinned);
#endif
    return float4(color, PS2_HALF * uDraw.matParams.x);
}

[shader("vertex")]
VSOut vs_static(StaticVSIn input)
{
    VSOut o;
    float4 clip = mul(uDraw.mvp, float4(input.pos, 1.0));
    o.pos = clip;

    if ((uDraw.flags & DrawFlag::Lit) != 0u) {
        o.color = Lit_Vertex(input.normal, false);
    }
    else if ((uDraw.flags & DrawFlag::NoVertexColor) != 0u) {
        o.color = float4(PS2_HALF, PS2_HALF, PS2_HALF, PS2_HALF * uDraw.matParams.x);
    }
    else {
        o.color = float4(input.color.rgb, input.color.a * uDraw.matParams.x);
    }
    o.uv = input.uv + uDraw.matParams.zw;
#ifdef IMOQ_LIGHTING
    o.worldPosition = mul(uDraw.world, float4(input.pos, 1.0)).xyz;
    o.fogColor = Actor_Fog_Color(o.worldPosition);
    o.detail = 0.0;
    o.headUp = o.headSide = 0.0;
    float3 v_normal = input.normal;
    if (kScenery) {
        // Interpolate the painted fade into unlit openings before lifting shadows.
        o.detail.x = smoothstep(0.0, 32.0 / 255.0, max(o.color.r, max(o.color.g, o.color.b)));
    }
    else if (uDraw.actorCenter.w != 0.0
        && (uint(scene.qualityParams.x + 0.5) & (kSoftActors | kToonActors)) != 0u && uDraw.lightDir0.w > 0.0) {
        v_normal = Head_Normal_Ellipsoid(input.pos, v_normal, o.detail.x);
        if (kToonActor && (uDraw.lightingTags >> 24) != 0u) {
            Hair_Coordinates(o, input.pos, float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0));
        }
    }
    o.normal = kPreWorldNormal ? World_Normal_Fast((float3x3)uDraw.world, v_normal) : v_normal;
#endif
    o.fogFactor = compute_fog(clip.w);
    FLIP_CLIP_Y(o.pos);
    return o;
}

[shader("vertex")]
VSOut vs_skinned(uint vid : SV_VulkanVertexID)
{
    VSOut o;
    SkinnedVertMeta meta = uSkinVerts[vid];

    float3 pos = float3(0.0, 0.0, 0.0);
    float3 nrm = float3(0.0, 0.0, 0.0);
#ifdef IMOQ_LIGHTING
    o.detail = 0.0;
    o.headUp = o.headSide = 0.0;
    uint head_bone = uint(uDraw.actorCenter.w) - 1u;
    bool smooth_head = uDraw.actorCenter.w > 0.0
        && ((uint(scene.qualityParams.x + 0.5) & (kSoftActors | kToonActors)) != 0u)
        && (uDraw.lightDir0.w > 0.0);
#endif

    for (uint i = 0u; i < meta.infCount; i++) {
        SkinInfluence inf = uInfluences[meta.firstInf + i];
        uint boneIdx = asuint(inf.normBone.w);
        float4x4 bm = uBones[boneIdx].mat;
        float w = inf.posWeight.w;

        float3 p = mul(bm, float4(inf.posWeight.xyz, 1.0)).xyz;
        pos += p * w;

        float3 local_normal = inf.normBone.xyz;
#ifdef IMOQ_LIGHTING
        if (smooth_head && boneIdx == head_bone) {
            float face_w;
            local_normal = Head_Normal_Ellipsoid(inf.posWeight.xyz, local_normal, face_w);
            o.detail.x += face_w * w;
        }
#endif
        float3 n = mul((float3x3)bm, local_normal);
        if ((uDraw.flags & DrawFlag::Mc04) != 0u) {
            float lenSq = max(dot(n, n), 1e-6);
            n *= rsqrt(lenSq);
        }
        nrm += n * w;
    }

#ifdef IMOQ_LIGHTING
    // Project after skinning so locks on auxiliary joints share a single band.
    if (kToonActor && smooth_head && (uDraw.lightingTags >> 24) != 0u) {
        float4x4 head = uBones[head_bone].mat;
        float3 origin = mul(head, float4(0.0, 0.0, 0.0, 1.0)).xyz;
        float3x3 basis = (float3x3)head;
        Hair_Coordinates(o, mul(pos - origin, basis), mul(basis, float3(1.0, 0.0, 0.0)), mul(basis, float3(0.0, 0.0, 1.0)));
    }
#endif
    float4 clip = mul(uDraw.mvp, float4(pos, 1.0));
    o.pos = clip;

    float3 normal = Vertex_Normal(nrm);
    if ((uDraw.flags & DrawFlag::Lit) != 0u) {
        o.color = Lit_Vertex(normal, true);
    }
    else {
        o.color = unpack_rgba8(meta.color);
        o.color.a *= uDraw.matParams.x;
    }
    o.uv = meta.uv + uDraw.matParams.zw;
#ifdef IMOQ_LIGHTING
    o.worldPosition = mul(uDraw.world, float4(pos, 1.0)).xyz;
    o.fogColor = Actor_Fog_Color(o.worldPosition);
    o.normal = kPreWorldNormal ? World_Normal_Fast((float3x3)uDraw.world, normal) : normal;
#endif
    o.fogFactor = compute_fog(clip.w);
    FLIP_CLIP_Y(o.pos);
    return o;
}

#ifndef IMOQ_WGSL
float3 Hdr_Color(float3 rgb, inout float opacity, bool attenuate)
{
    hfloat3 color = hfloat3(rgb);
    hfloat alpha = hfloat(opacity);
    if ((uDraw.flags & DrawFlag::ActorBlend) != 0u) {
        // Approximate the game's display-space blends on a linear target.
        if (kHdrAlphaBlend) {
            hfloat value = Peak_H(color);
            opacity *= 1.0 - float((hfloat(1.0) - alpha) * (value - hfloat(0.20)) / (value + hfloat(0.20)));
            return float3(Srgb_To_Hdr_Alpha_H(color, alpha));
        }
        if (kHdrAdditive) {
            return float3(color * (hfloat(0.60) + color * alpha));
        }
        // Cs + Cd * F scales the destination instead of the source.
        opacity *= opacity;
        return float3(color * (color + hfloat(0.60) * alpha));
    }
    if (!attenuate) {
        return float3(kHdrAlphaBlend ? Srgb_To_Hdr_Alpha_H(color, alpha) : Srgb_To_Hdr_Surface_H(color));
    }
    if ((uDraw.flags & DrawFlag::Staged) != 0u) {
        // Match the game's display-space additions and subtractions on the linear target.
        return float3(color * (kHdrAdditive ? hfloat(0.39) + color * hfloat(0.52) : hfloat(0.48) + color * hfloat(0.83)));
    }
    return float3(kHdrAdditive ? Srgb_To_Hdr_Additive_H(color, alpha) : Srgb_To_Linear_H(color));
}
#endif

float4 Sample_Mesh(float2 uv, out float2 surface_uv)
{
    uint wms = (uDraw.flags >> DrawFlag::ClampShift) & 3u;
    uint wmt = (uDraw.flags >> (DrawFlag::ClampShift + 2)) & 3u;
    if ((wms >= 2u || wmt >= 2u) && all(uDraw.texSize > 1.0)) {
        surface_uv = Clamp_UV(uv, uDraw.texSize, wms, wmt, uDraw.regionClamp);
        return uTex.SampleGrad(surface_uv, ddx(uv), ddy(uv));
    }
    surface_uv = uv;
    return uTex.Sample(uv);
}

float4 Shade(VSOut input, out bool failed)
{
    failed = false;
#ifdef IMOQ_LIGHTING
    uint lighting_tags = uDraw.lightingTags;
    float3 normal = Safe_Normal(input.normal);
    bool lit = !kScenery && (uDraw.flags & DrawFlag::Lit) != 0u;
    if (lit && !kToonActor) {
        input.color.rgb = compute_ps2_lighting(normal, (uDraw.flags & DrawFlag::Skinned) != 0u);
    }
    if (!kPreWorldNormal && !kFogOnly) {
        normal = World_Normal_Fast((float3x3)uDraw.world, normal);
    }
#endif
    float4 outCol = input.color;
    float4 tex = input.color;
    float2 surface_uv = input.uv;
    bool water = !kModulate && !kScenery && !kToonActor && (uDraw.flags & DrawFlag::Water) != 0u;
    if (kModulate) {
        tex = uTex.Sample(input.uv);
        outCol = saturate(tex * input.color * PS2_DOUBLE);
    }
    else if ((uDraw.flags & DrawFlag::Textured) != 0u) {
        if (water) {
#ifdef IMOQ_WGSL
            float2 viewport = uDraw.viewport.xy;
#else
            float2 viewport = uCamera.viewport.xy;
#endif
            tex = uTex.Sample(input.pos.xy / max(viewport, float2(1.0, 1.0)));
        }
        else {
            tex = Sample_Mesh(input.uv, surface_uv);
        }
        bool hdr = kHdrTarget && !kScenery && !kToonActor && (uDraw.flags & (DrawFlag::Water | DrawFlag::HdrTexture)) != 0u;
        outCol = Apply_Texture(tex, input.color, uDraw.flags, hdr, true);
    }

    if (kAlphaTest && (uDraw.flags & DrawFlag::AlphaTest) != 0u) {
        failed = Fails_Alpha_Test(outCol.a, uDraw.matParams.y, uDraw.flags);
    }
    outCol.a = Blend_Alpha(outCol.a, uDraw.fixedAlpha, uDraw.flags);

#ifdef IMOQ_WGSL
    bool fog_enable = uDraw.fogColor.a > 0.5;
    float3 fog_rgb = uDraw.fogColor.rgb;
#else
    bool fog_enable = (uDraw.flags & DrawFlag::Fog) != 0u;
    float3 fog_rgb = uCamera.fogColor.rgb;
#endif
#ifdef IMOQ_LIGHTING
    bool attenuate = kHdrAdditive || kHdrLinearBlend || (!kScenery && (lighting_tags & MeshFlag::BlendAdd) != 0u);
    if (!kFogOnly && (kScenery || kToonActor || (lighting_tags & MeshFlag::FogOnly) == 0u)) {
        outCol.rgb = Light_Mesh(input, normal, lit, outCol.rgb, tex.rgb, surface_uv);
    }
    else if (kHdrTarget && !water) {
        outCol.rgb = Hdr_Color(outCol.rgb, outCol.a, attenuate);
    }
    if (fog_enable) {
        Fog_Mesh(input, outCol, water, attenuate, tex.rgb);
    }
#else
#ifndef IMOQ_WGSL
    if (kHdrTarget) {
        bool attenuate = kHdrAdditive || kHdrLinearBlend;
        bool sampled = (uDraw.flags & (DrawFlag::Water | DrawFlag::HdrTexture)) != 0u;
        if (fog_enable) {
            if (attenuate && (uDraw.flags & DrawFlag::Staged) == 0u) {
                outCol.a *= input.fogFactor;
            }
            else if (sampled && !attenuate) {
                float amount = saturate(1.0 - input.fogFactor);
                if (amount > 1e-4) {
                    hfloat3 fog = Srgb_To_Linear_H(hfloat3(fog_rgb));
                    hfloat3 display = Tonemap_Anime_H(hfloat3(max(outCol.rgb, 0.0)));
                    outCol.rgb = float3(Inv_Tonemap_Anime_H(lerp(display, fog, hfloat(amount))));
                }
            }
            else {
                outCol.rgb = lerp(fog_rgb, outCol.rgb, input.fogFactor);
            }
        }
        if (!sampled) {
            outCol.rgb = Hdr_Color(outCol.rgb, outCol.a, attenuate);
        }
    }
    else
#endif
    if (fog_enable) {
        outCol.rgb = lerp(fog_rgb, outCol.rgb, input.fogFactor);
    }
#endif
    return outCol;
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
