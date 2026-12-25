#include "../../render/draw_flags.h"
#include "fullscreen.slang"
#include "lighting_common.slang"
#include "dof_common.slang"

struct UberPush {
    float2 invScene;
    float2 invVol;
    float2 invDof;
    float2 invShafts;
    float4 sunRimDir;     // xy = pixel offset along projected sun, z = backlit rim strength, w = ink outline strength
    float4 sunRimColor;   // rgb = linear backlit sun rim color, w = outline step px
    float2 cameraProj;    // view Z = y / (depth - x)
    int2   sceneSize;     // viewport dimensions in pixels
    float  bloomStrength;
    float  focusZ;
    float  farZ;
    float  maxRadius;
    float  dofStrength;
    float  projA;
    float  projB;
    int    dofMode;
};

[[vk::constant_id(0)]] const uint kUberFlags = 0u;
static const bool kHasSsilvb = (kUberFlags & PostFeature::Contact) != 0u;
static const bool kHasDof = (kUberFlags & PostFeature::Dof) != 0u;
static const bool kDofPainterly = (kUberFlags & PostFeature::Painterly) != 0u;
static const bool kDofSampleZero = (kUberFlags & PostFeature::SampleZero) != 0u;

PUSH_CONSTANTS ConstantBuffer<UberPush> pc;
[[vk::binding(0, 0)]] Sampler2D uSceneHdr;
[[vk::binding(1, 0)]] Sampler2D uSceneDepth;
[[vk::binding(2, 0)]] Sampler2D uVolShafts;
[[vk::binding(3, 0)]] Sampler2D uBloom;
[[vk::binding(4, 0)]] Sampler2D uDofFiltered;
[[vk::binding(5, 0)]] Sampler2D uVolSsilvb;
[[vk::binding(6, 0)]] Sampler2D uVolDepth;
[[vk::binding(7, 0)]] [[vk::image_format("unknown")]] Texture2D<uint4> uSceneStencil;

float Compute_Coc(float depth)
{
    return Circle_Of_Confusion(depth, pc.projA, pc.projB, pc.focusZ, pc.farZ, pc.dofMode);
}

// Thin objects and gaps can miss all four rays. Estimate the change in lit path length.
hfloat4 Correct_Shaft_Depth(hfloat4 shafts, float depth, float sample_depth)
{
    float mismatch = abs(depth - sample_depth) / max(max(depth, sample_depth), 1e-4);
    if (mismatch <= 0.02 || pc.cameraProj.y <= 0.0) {
        return shafts;
    }
    float2 distance = pc.cameraProj.y / max(float2(depth, sample_depth) - pc.cameraProj.x, 1e-6);
    float2 path = clamp(distance - 500.0, 0.0, 3000.0);
    float scale = min(path.x / max(path.y, 1.0), 1.35);
    hfloat change = hfloat((scale - 1.0) * smoothstep(0.02, 0.085, mismatch));
    return shafts + (shafts - hfloat4(float4(0.0, 0.0, 0.0, 1.0))) * change;
}

hfloat4 Upsample_Volume(Sampler2D volume, float2 uv, float depth, float2 texel, bool shafts)
{
    hfloat4 bilinear = hfloat4(volume.SampleLevel(uv, 0.0));
    if (shafts && Peak_H(bilinear.rgb) < hfloat(1e-4) && bilinear.a > hfloat(0.999)) {
        return bilinear;
    }
    float2 fcoord = uv / texel - 0.5;
    float2 base = floor(fcoord);
    float2 f = fcoord - base;
    float2 uv00 = saturate((base + float2(0.5, 0.5)) * texel);
    float2 uv10 = saturate((base + float2(1.5, 0.5)) * texel);
    float2 uv01 = saturate((base + float2(0.5, 1.5)) * texel);
    float2 uv11 = saturate((base + float2(1.5, 1.5)) * texel);
    float4 depths;
    if (shafts && texel.x < pc.invVol.x) {
        depths = float4(uSceneDepth.SampleLevel(uv00, 0).r, uSceneDepth.SampleLevel(uv10, 0).r,
                        uSceneDepth.SampleLevel(uv01, 0).r, uSceneDepth.SampleLevel(uv11, 0).r);
    }
    else {
        depths = uVolDepth.GatherRed(uv).wzxy;
    }
    if (shafts) {
        float far_depth = max(kShaftMinDepth, pc.cameraProj.x + pc.cameraProj.y / kShaftRange);
        depths = max(depths, far_depth);
        depth = max(depth, far_depth);
    }
    float4 difference = abs(depths - depth) / max(max(depth, depths), 1e-4);
    if (all(difference < 0.012)) {
        return bilinear;
    }

    float2 opposite = 1.0 - f;
    hfloat4 spatial = hfloat4(float4(opposite.x, f.x, opposite.x, f.x) * float4(opposite.y, opposite.y, f.y, f.y));
    hfloat4 range = hfloat(1.0) / (hfloat(1.0) + hfloat4(difference * difference) * hfloat(shafts ? 4096.0 : 1200.0));
    hfloat4 weights = spatial * range;
    hfloat total = weights.x + weights.y + weights.z + weights.w;
    hfloat4 origin = shafts ? bilinear : hfloat4(hfloat(0.0));
    hfloat4 sum = (hfloat4(volume.SampleLevel(uv00, 0.0)) - origin) * weights.x
                + (hfloat4(volume.SampleLevel(uv10, 0.0)) - origin) * weights.y
                + (hfloat4(volume.SampleLevel(uv01, 0.0)) - origin) * weights.z
                + (hfloat4(volume.SampleLevel(uv11, 0.0)) - origin) * weights.w;
    hfloat4 result = origin + sum / total;
    return shafts ? Correct_Shaft_Depth(result, depth, dot(depths, float4(weights)) / float(total)) : result;
}

void Outline_Actor(inout hfloat3 hdr, int3 pixel, float depth, bool have_depth)
{
    uint ink = uSceneStencil.Load(pixel).r >> kShadowBits;
    if (ink == 0u) {
        return;
    }
    float actor_depth = have_depth ? depth : uSceneDepth.Load(pixel).r;
    if (actor_depth <= 1e-6) {
        return;
    }
    float depth_denom = max(actor_depth - pc.cameraProj.x, 1e-5);
    float z_eye = pc.cameraProj.y / depth_denom;
    hfloat opacity = hfloat(float(ink) / kInkMax);
    hfloat ink_fade = opacity * hfloat(1.0 - smoothstep(1200.0, 3200.0, z_eye));
    hfloat rim_fade = opacity * hfloat(1.0 - smoothstep(1400.0, 3600.0, z_eye));
    int2 last = pc.sceneSize - int2(1, 1);

    hfloat rim_edge = hfloat(0.0);
    if (pc.sunRimDir.z > 1e-3 && rim_fade > hfloat(1e-3)) {
        float2 offset = float2(pixel.xy) + pc.sunRimDir.xy;
        float2 f = frac(offset);
        float4 depths = uSceneDepth.GatherRed((floor(offset) + 1.0) * pc.invScene).wzxy;
        float4 gap = (actor_depth - depths) / depth_denom;
        float4 edge = smoothstep(0.06, 0.21, gap);
        rim_edge = hfloat(lerp(lerp(edge.x, edge.y, f.x), lerp(edge.z, edge.w, f.x), f.y));
    }

    if (pc.sunRimDir.w > 1e-3 && ink_fade > hfloat(1e-3)) {
        int step_px = max(1, int(round(pc.sunRimColor.w)));
        float left = uSceneDepth.Load(int3(max(pixel.x - step_px, 0), pixel.y, 0)).r;
        float right = uSceneDepth.Load(int3(min(pixel.x + step_px, last.x), pixel.y, 0)).r;
        float up = uSceneDepth.Load(int3(pixel.x, max(pixel.y - step_px, 0), 0)).r;
        float down = uSceneDepth.Load(int3(pixel.x, min(pixel.y + step_px, last.y), 0)).r;
        float nearest = min(min(left, right), min(up, down));
        float gap = (actor_depth - nearest) / depth_denom;
        hfloat ink_edge = hfloat(smoothstep(0.032, 0.118, gap));
        // The depth edge can fall inside a soft strand. Trace the visible edge.
        if (max(ink_edge, rim_edge) > hfloat(0.0)) {
            int2 dx = int2(left < right ? -step_px : step_px, 0);
            int2 dy = int2(0, up < down ? -step_px : step_px);
            int2 offset = min(left, right) < min(up, down) ? dx : dy;
            hfloat3 adjacent = hfloat3(uSceneHdr.Load(int3(clamp(pixel.xy + offset, int2(0), last), 0)).rgb);
            hfloat3 delta = abs(hdr - adjacent);
            hfloat contrast = dot(delta, kWhite) / (dot(hdr + adjacent, kWhite) + hfloat(0.10));
            hfloat weight = lerp(hfloat(0.22), hfloat(1.0), smoothstep(hfloat(0.04), hfloat(0.29), contrast));
            ink_edge *= weight;
            rim_edge *= weight;
        }
        hfloat weight = ink_edge * ink_fade * hfloat(pc.sunRimDir.w) * (hfloat(1.0) - hfloat(0.65) * rim_edge);
        hfloat3 base = saturate(hdr);
        hfloat3 ink_color = base * base * hfloat(0.28);
        hdr = lerp(hdr, ink_color, weight);
    }

    if (rim_edge > hfloat(1e-3)) {
        hfloat peak = max(hfloat(0.1), Peak_H(hdr));
        hfloat3 tint = lerp(kWhite, sqrt(saturate(hdr / peak)), hfloat(0.77));
        hfloat value = hfloat(0.36) + hfloat(0.66) * smoothstep(hfloat(0.06), hfloat(0.46), peak);
        hdr += value * tint * hfloat3(pc.sunRimColor.rgb) * (rim_edge * rim_fade * hfloat(pc.sunRimDir.z));
    }
}

hfloat4 Filter_Dof(float2 uv, float depth)
{
    float coc = Compute_Coc(depth);
    if (coc > 0.0 && kDofSampleZero) {
        coc = Compute_Coc(max(depth, Focus_Depth(uSceneDepth, uv, pc.invScene, true)));
    }
    if (coc <= 0.0) {
        return hfloat4(hfloat(0.0));
    }
    if (kDofPainterly) {
        float4 paint = Reconstruct_Paint(uDofFiltered, uv, pc.invDof, coc, pc.maxRadius);
        return hfloat4(hfloat3(paint.rgb), hfloat(pc.dofStrength * paint.a));
    }
    hfloat4 blur = hfloat4(uDofFiltered.SampleLevel(uv, 0.0));
    hfloat opacity = hfloat(saturate(coc * pc.dofStrength)) * smoothstep(hfloat(0.0), hfloat(0.08), blur.a);
    return hfloat4(blur.rgb / max(blur.a, hfloat(0.001)), opacity);
}

[shader("fragment")]
float4 fs_uber_post(VSOut input) : SV_Target0
{
    float2 uv = input.pos.xy * pc.invScene;
    int3 pixel = int3(int2(input.pos.xy), 0);
    hfloat3 hdr = hfloat3(uSceneHdr.Load(pixel).rgb);
    bool has_shafts = pc.invShafts.x > 0.0;
    bool have_depth = kHasDof || kHasSsilvb || has_shafts;
    float depth = have_depth ? uSceneDepth.Load(pixel).r : 0.0;

    if (pc.sunRimDir.w > 0.0) {
        Outline_Actor(hdr, pixel, depth, have_depth);
    }

    if (kHasDof) {
        hfloat4 filtered = Filter_Dof(uv, depth);
        if (filtered.a > hfloat(1e-4)) {
            hfloat3 raw_srgb = Linear_To_Srgb_H(Tonemap_Anime_H(hdr));
            hfloat3 delta = (filtered.rgb - raw_srgb) * filtered.a;
            hfloat3 blended_srgb = raw_srgb + delta;
            if (!kHasSsilvb && !has_shafts && pc.bloomStrength <= 0.0) {
                return float4(float3(blended_srgb), 1.0);
            }
            // Preserve flat colors through the HDR round trip.
            if (!kDofPainterly || any(abs(delta) > hfloat(0.5 / 255.0))) {
                hdr = Srgb_To_Hdr_Surface_H(blended_srgb);
            }
        }
    }

    if (kHasSsilvb) {
        hfloat4 contact = Upsample_Volume(uVolSsilvb, uv, depth, pc.invVol, false);
        hfloat3 ao_multi = Multi_Bounce_AO_H(contact.a, saturate(hdr));
        hdr = hdr * ao_multi + contact.rgb * (hfloat(0.25) + hfloat(0.75) * saturate(hdr));
    }

    if (has_shafts) {
        hfloat4 shafts = Upsample_Volume(uVolShafts, uv, depth, pc.invShafts, true);
        hdr = hdr * shafts.a + shafts.rgb;
    }

    if (pc.bloomStrength > 0.0) {
        hfloat3 bloom = hfloat3(uBloom.SampleLevel(uv, 0.0).rgb);
        hdr += bloom * hfloat(pc.bloomStrength);
    }

    hfloat3 srgb = Linear_To_Srgb_H(Tonemap_Anime_H(hdr));
    return float4(float3(srgb), 1.0);
}