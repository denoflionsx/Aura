#pragma once
#include "bindings.slang"
#include "lighting_constants.h"

static const float3 kLuma709 = float3(0.2126, 0.7152, 0.0722);
static const hfloat3 kLuma709Half = hfloat3(kLuma709);

uint2 Probe_Tile(uint index)
{
    return uint2(index % kOctCols, index / kOctCols);
}

struct LightGpu {
    float4 position; // xyz = world pos, w = falloff end
    float4 color;    // rgb = color * intensity, w = falloff start
    float4 axis;     // xyz = spot/cylinder axis, w = type (0=omni, 2=cylinder, 3=spot)
    float4 cone;     // x = inner, y = outer, z = shadow strength, w = local shadow slot (-1 if none)
};

struct CapsuleGpu {
    float4 pointA; // xyz = endpoint A, w = radius
    float4 pointB; // xyz = endpoint B, w = asfloat(actorId)
};

struct LightingHeader {
    float4x4 sunStaticView;
    float4x4 sunDynamicView;
    float4x4 invViewProj;
    float4 origin;          // xyz = probe lattice origin, w = probe spacing
    float4 center;          // xyz = scene center, w = sun static radius
    float4 direction;       // xyz = unit sun direction (to sun), w = static shadow enabled (0 or 1)
    float4 sun;             // rgb = game lighting coefficients, w = 1 / sunStaticSize
    float4 sunLinear;       // rgb = fog and shaft scattering
    float4 fillDirection;   // xyz = secondary distant light direction, w = dynamic shadow enabled (0 or 1)
    float4 fillColor;       // rgb = secondary distant radiance, w = 1 / sunDynamicSize
    float4 ambient;         // rgb = linear ambient, w = active light count
    float4 eye;             // xyz = interpolated world camera position, w = shelter [0..1]
    float4 skyShR;          // amplitude, direction / 2
    float4 skyShG;
    float4 skyShB;
    float4 skyBase, skyPower;
    float4 skyZenith;       // rgb = sky zenith linear, w = sky weight valid [0..1]
    float4 skyHorizon;      // rgb = sky horizon linear, w = floorZ
    float4 dynamicBounds;   // xyz = dynamic shadow center, w = dynamic shadow radius
    float4 fogParams;       // x = fogMode (0..1), y = heightFalloff, z = godrayMode (0..3), w = delightStrength
    float4 qualityParams;   // flags, GI quality, shadow quality, capsule count
    float4 doorOpenness;    // x..w = openness [0..1] for room doors 0..3
    float4 sceneFogColor;   // rgb = active PS2 fog color (linear), w = fog enabled (0 or 1)
    float4 sceneFogParams;  // x = fogMin, y = fogMax, z = fogB, w = fogA
    float4 camForward;      // xyz = unit camera forward, w = staticZSpan
    float4 nearMeta;        // x = nearZSpan, y = fogExtinction, zw = cloud alpha floor and scale
    float4 cloudProjection[2];
    float4 field;           // unsnapped center, draw distance, inverse grass range
    float4 skyAzimuth[8];   // Prebaked 8-sector directional skybox glow (linear RGB, w = valid)
    float4 localShadowPos[kMaxLocalShadows];    // xyz = pos, w = radius
    float4 localShadowParams[kMaxLocalShadows]; // x = invAtlasW, y = invAtlasH, z = faceSize, w = nearPlane
    float4 strokePlanes[2]; // xyz = normal, w = eye offset in cycles
    float4 hatchAxis[3];    // XY, YZ, XZ
    float4 lightMin, lightScale;
};

struct LightingDynamic {
    LightGpu lights[kMaxLights];
    uint lightMasks[3 * kLightSlices * kLightWords];
    CapsuleGpu capsules[kMaxCapsules];
    uint capsuleMasks[2 * kCapsuleTiles * kCapsuleWords];
    float4 grassContacts[kGrassContacts]; // xyz, radius
    float grassStrength[kGrassContacts];
};

uint3 Light_Slices(LightingHeader header, float3 position)
{
    float3 cell = (position - header.lightMin.xyz) * header.lightScale.xyz;
    uint3 slice = uint3(clamp(cell, 0.0, float(kLightSlices - 1)));
    return (slice + uint3(0, kLightSlices, 2 * kLightSlices)) * kLightWords;
}

uint Light_Mask(StructuredBuffer<LightingDynamic> data, uint3 slice, uint word)
{
    return data[0].lightMasks[slice.x + word] & data[0].lightMasks[slice.y + word] & data[0].lightMasks[slice.z + word];
}

uint Wave_Union(uint bits)
{
#ifdef IMOQ_NO_SUBGROUP
    return bits;
#else
    return WaveActiveBitOr(bits);
#endif
}

float Scene_Visibility(float4 fog, float distance)
{
    return saturate(clamp(fog.z + distance * fog.w, fog.x, fog.y) / 255.0);
}

hfloat Sun_Shadow_Scale_H(hfloat visibility)
{
    return lerp(hfloat(0.95), hfloat(1.0), visibility);
}

hfloat Cloud_Visibility_H(LightingHeader hdr, Sampler2D layer, float3 position)
{
    if (hdr.nearMeta.w <= 0.0) {
        return hfloat(1.0);
    }
    float4 point = float4(position, 1.0);
    float2 uv = float2(dot(hdr.cloudProjection[0], point), dot(hdr.cloudProjection[1], point));
    hfloat density = (hfloat(layer.SampleLevel(uv, 1.0).a) - hfloat(hdr.nearMeta.z)) * hfloat(hdr.nearMeta.w);
    return hfloat(1.0) - hfloat(0.45) * smoothstep(hfloat(0.12), hfloat(0.70), density);
}

float3 Safe_Normal(float3 normal)
{
    return normal * rsqrt(max(dot(normal, normal), 1e-10));
}

// Compress highlights while retaining hue.
hfloat3 Tone_Neutral_Soft_H(hfloat3 color)
{
    const hfloat start = hfloat(0.80);
    hfloat peak = Peak_H(color);
    if (peak <= start) {
        return color;
    }
    const hfloat d = hfloat(1.0) - start;
    hfloat new_peak = hfloat(1.0) - (d * d) / (peak + d - start);
    color *= new_peak / max(peak, hfloat(1e-4));
    hfloat g = hfloat(1.0) / (hfloat(0.15) * (peak - new_peak) + hfloat(1.0));
    return lerp(hfloat3(new_peak, new_peak, new_peak), color, g);
}

// Octahedral coordinates in [-1, 1].
float2 Oct_Encode(float3 n)
{
    n /= (abs(n.x) + abs(n.y) + abs(n.z) + 1e-7);
    if (n.z < 0.0) {
        float2 sign_not_zero = float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
        n.xy = (1.0 - abs(n.yx)) * sign_not_zero;
    }
    return n.xy;
}

float3 Oct_Decode(float2 oct)
{
    float3 n = float3(oct.x, oct.y, 1.0 - abs(oct.x) - abs(oct.y));
    if (n.z < 0.0) {
        float2 sign_not_zero = float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
        n.xy = (1.0 - abs(n.yx)) * sign_not_zero;
    }
    return Safe_Normal(n);
}

hfloat Evaluate_L1_Irradiance_H(hfloat4 sh, hfloat3 normal)
{
    hfloat r0 = max(sh.x, hfloat(0.0));
    hfloat3 r1 = sh.yzw;
    hfloat len_sq = dot(r1, r1);
    if (r0 <= hfloat(1e-4) || len_sq <= hfloat(1e-4)) {
        return r0;
    }
    hfloat inv_len = rsqrt(len_sq);
    hfloat len = len_sq * inv_len;
    hfloat ratio = saturate(len / r0);
    hfloat q = hfloat(0.5) * (hfloat(1.0) + dot(r1, normal) * inv_len);
    hfloat p = hfloat(1.0) + hfloat(2.0) * ratio;
    hfloat a = (hfloat(1.0) - ratio) / (hfloat(1.0) + ratio);
    return r0 * (a + hfloat(4.0) * ratio * pow(max(q, hfloat(1e-4)), p));
}

hfloat3 YCoCg_To_Rgb_H(hfloat Y, hfloat Co, hfloat Cg)
{
    hfloat y = max(Y, hfloat(0.0));
    hfloat cg = clamp(Cg, -y, y);
    hfloat max_co = y - cg;
    hfloat co = clamp(Co, -max_co, max_co);
    hfloat t = y - cg;
    return hfloat3(t + co, y + cg, t - co);
}

hfloat3 Evaluate_Probe_YCoCg_H(hfloat4 luma_sh, hfloat4 chroma_z, hfloat3 normal)
{
    hfloat y_eval = Evaluate_L1_Irradiance_H(luma_sh, normal);
    hfloat y_denom = max(luma_sh.x + luma_sh.w * normal.z, max(luma_sh.x * hfloat(0.15), hfloat(1e-4)));
    hfloat scale = y_eval / y_denom;
    hfloat co = (chroma_z.x + chroma_z.z * normal.z) * scale;
    hfloat cg = (chroma_z.y + chroma_z.w * normal.z) * scale;
    return YCoCg_To_Rgb_H(y_eval, co, cg);
}

hfloat3 Evaluate_Sky_SH_H(LightingHeader hdr, hfloat3 normal)
{
    hfloat3 amb = hfloat3(hdr.ambient.rgb);
    hfloat3 hemi_amb = amb * (hfloat(0.60) + hfloat(0.40) * saturate(normal.z * hfloat(0.5) + hfloat(0.5)));
    bool use_skybox = (uint(hdr.qualityParams.x + 0.5) & kSkyboxAmbient) != 0u;
    if (use_skybox && hdr.skyZenith.w > 0.01 && hdr.eye.w < 0.85) {
        hfloat3 q = hfloat(0.5) + hfloat3(
            dot(hfloat3(hdr.skyShR.yzw), normal),
            dot(hfloat3(hdr.skyShG.yzw), normal),
            dot(hfloat3(hdr.skyShB.yzw), normal)
        );
        hfloat3 scale = hfloat3(float3(hdr.skyShR.x, hdr.skyShG.x, hdr.skyShB.x));
        hfloat3 sky = hfloat3(hdr.skyBase.rgb) + scale * pow(max(q, hfloat3(hfloat(1e-4))), hfloat3(hdr.skyPower.rgb));
        hfloat up_w = saturate(normal.z * hfloat(0.5) + hfloat(0.5));
        hfloat3 sky_tinted = lerp(hemi_amb, max(sky, hemi_amb * hfloat(0.78)), hfloat(0.55) + hfloat(0.35) * up_w);
        return lerp(sky_tinted, hemi_amb, hfloat(hdr.eye.w));
    }
    return hemi_amb;
}

float3 Evaluate_Sky_SH(LightingHeader hdr, float3 normal)
{
    return float3(Evaluate_Sky_SH_H(hdr, hfloat3(normal)));
}

float3 Sample_Sky_Direction(LightingHeader hdr, float3 dir)
{
    if (hdr.skyAzimuth[0].w > 0.01) {
        float az_f = (atan2(dir.y, dir.x) + 3.14159265) * (8.0 / 6.2831853) - 0.5;
        int b0 = int(floor(az_f)) & 7;
        int b1 = (b0 + 1) & 7;
        float t = frac(az_f);
        float3 horiz = lerp(hdr.skyAzimuth[b0].rgb, hdr.skyAzimuth[b1].rgb, t);
        float up = saturate(dir.z * 1.25);
        return lerp(horiz, hdr.skyZenith.rgb, up * 0.55);
    }
    return Evaluate_Sky_SH(hdr, dir);
}

hfloat3 Multi_Bounce_AO_H(hfloat ao, hfloat3 albedo)
{
    hfloat3 a = hfloat(2.0404) * albedo - hfloat(0.3324);
    hfloat3 b = hfloat(-4.7951) * albedo + hfloat(0.6417);
    hfloat3 c = hfloat(2.7552) * albedo + hfloat(0.6903);
    hfloat x = saturate(ao);
    return max(hfloat3(x, x, x), ((x * a + b) * x + c) * x);
}

bool In_Shadow_Map(float2 uv, float depth, float border = 0.0)
{
    return all(uv >= border) && all(uv <= 1.0 - border) && depth >= 0.0 && depth <= 1.0;
}

hfloat Near_Shadow_Weight(float2 uv)
{
    float2 edge = min(uv, 1.0 - uv);
    return hfloat(smoothstep(0.005, 0.08, min(edge.x, edge.y)));
}

// Low quality keeps static casters in the far map.
hfloat Blend_Shadows(hfloat distant, hfloat local, hfloat weight, bool low)
{
    return low ? min(distant, lerp(hfloat(1.0), local, weight)) : lerp(distant, local, weight);
}

// Four bilinear comparisons cover a 3x3 kernel, nine cover 5x5.
hfloat Sample_Shadow_Tent4(Sampler2DShadow map, float2 uv, float depth, float inv_size)
{
    float2 texel_pos = uv / inv_size + 0.5;
    float2 base = floor(texel_pos);
    float2 f = texel_pos - base;
    float2 uw = float2(3.0 - 2.0 * f.x, 1.0 + 2.0 * f.x);
    float2 vw = float2(3.0 - 2.0 * f.y, 1.0 + 2.0 * f.y);
    float2 u = float2((2.0 - f.x) / uw.x - 1.0, f.x / uw.y + 1.0);
    float2 v = float2((2.0 - f.y) / vw.x - 1.0, f.y / vw.y + 1.0);
    float2 origin = (base - 0.5) * inv_size;

    hfloat2 huw = hfloat2(uw);
    hfloat2 hvw = hfloat2(vw);
    hfloat sum = huw.x * hvw.x * hfloat(map.SampleCmpLevelZero(origin + float2(u.x, v.x) * inv_size, depth));
    sum += huw.y * hvw.x * hfloat(map.SampleCmpLevelZero(origin + float2(u.y, v.x) * inv_size, depth));
    sum += huw.x * hvw.y * hfloat(map.SampleCmpLevelZero(origin + float2(u.x, v.y) * inv_size, depth));
    sum += huw.y * hvw.y * hfloat(map.SampleCmpLevelZero(origin + float2(u.y, v.y) * inv_size, depth));
    return sum * hfloat(1.0 / 16.0);
}

hfloat Sample_Shadow_Tent9(Sampler2DShadow map, float2 uv, float depth, float inv_size, bool binomial)
{
    float2 texel_pos = uv / inv_size + 0.5;
    float2 base = floor(texel_pos);
    float2 f = texel_pos - base;
    // Pair adjacent taps of [1 4 6 4 1] on opaque scenery, [1 3 4 3 1] elsewhere.
    float side = binomial ? 4.0 : 3.0;
    float middle = binomial ? 6.0 : 4.0;
    float3 uw = float3(1.0 + side - side * f.x, side + middle, 1.0 + side * f.x);
    float3 vw = float3(1.0 + side - side * f.y, side + middle, 1.0 + side * f.y);
    float2 left = side - (side - 1.0) * f;
    float2 center = side + (middle - side) * f;
    float3 u = float3(left.x / uw.x - 2.0, center.x / uw.y, f.x / uw.z + 2.0);
    float3 v = float3(left.y / vw.x - 2.0, center.y / vw.y, f.y / vw.z + 2.0);
    float2 origin = (base - 0.5) * inv_size;

    hfloat3 huw = hfloat3(uw);
    hfloat3 hvw = hfloat3(vw);
    hfloat sum = hfloat(0.0);
    [loop]
    for (int row = 0; row < 3; ++row) {
        float vr = (row == 0) ? v.x : (row == 1) ? v.y : v.z;
        hfloat wr = (row == 0) ? hvw.x : (row == 1) ? hvw.y : hvw.z;
        float vy = origin.y + vr * inv_size;
        hfloat row_sum = huw.x * hfloat(map.SampleCmpLevelZero(float2(origin.x + u.x * inv_size, vy), depth))
                       + huw.y * hfloat(map.SampleCmpLevelZero(float2(origin.x + u.y * inv_size, vy), depth))
                       + huw.z * hfloat(map.SampleCmpLevelZero(float2(origin.x + u.z * inv_size, vy), depth));
        sum += row_sum * wr;
    }
    return sum * hfloat(binomial ? 1.0 / 256.0 : 1.0 / 144.0);
}

float Sample_Local_Cube_Shadow(Sampler2DShadow atlas, LightingHeader hdr, int slot, float3 light_to_pos)
{
    float3 dir = light_to_pos;
    float3 ad = abs(dir);
    int face = 0;
    float2 st = 0.0;
    float major = 1.0;
    if (ad.x >= ad.y && ad.x >= ad.z) {
        major = ad.x;
        if (dir.x >= 0.0) { face = 0; st = float2(-dir.z, -dir.y); }
        else              { face = 1; st = float2( dir.z, -dir.y); }
    }
    else if (ad.y >= ad.z) {
        major = ad.y;
        if (dir.y >= 0.0) { face = 2; st = float2( dir.x,  dir.z); }
        else              { face = 3; st = float2( dir.x, -dir.z); }
    }
    else {
        major = ad.z;
        if (dir.z >= 0.0) { face = 4; st = float2( dir.x, -dir.y); }
        else              { face = 5; st = float2(-dir.x, -dir.y); }
    }
    float radius = hdr.localShadowPos[slot].w;
    float near_plane = hdr.localShadowParams[slot].w;
    if (major <= near_plane || major >= radius) {
        return 1.0;
    }
    float2 face_uv = clamp((st / major) * 0.5 + 0.5, 0.02, 0.98);
    float face_size = hdr.localShadowParams[slot].z;
    float2 inv_atlas = hdr.localShadowParams[slot].xy;
    float2 uv = (float2(float(face), float(slot)) * face_size + face_uv * face_size) * inv_atlas;
    float depth = saturate((radius / max(radius - near_plane, 1.0)) * (1.0 - near_plane / major)) - 0.004;
    float2 d = inv_atlas * 0.75;
    float vis = atlas.SampleCmpLevelZero(uv + float2(-d.x, -d.y), depth) +
                atlas.SampleCmpLevelZero(uv + float2( d.x, -d.y), depth) +
                atlas.SampleCmpLevelZero(uv + float2(-d.x,  d.y), depth) +
                atlas.SampleCmpLevelZero(uv + float2( d.x,  d.y), depth);
    return vis * 0.25;
}

// Keep the sun as the only hard band across a face.
hfloat Toon_Fill(hfloat cosine)
{
    return hfloat(0.74) * smoothstep(hfloat(0.03), hfloat(0.76), cosine);
}

hfloat3 Evaluate_Local_Light_H(LightGpu light, float3 position, float3 normal, bool wrap_diffuse, hfloat shadow_vis, bool area_soften = true, bool toon = false)
{
    float3 offset = light.position.xyz - position;
    float radius = light.position.w;
    if (light.axis.w > 0.0) {
        float3 axis = Safe_Normal(light.axis.xyz);
        float depth = -dot(offset, axis);
        float2 cone = light.cone.xy * (light.axis.w == 3.0 ? depth : 1.0);
        if (depth <= 0.0 || (radius > 0.0 && depth >= radius)) {
            return kBlack;
        }
        float radial = length(offset + axis * depth);
        hfloat falloff = hfloat(1.0 - smoothstep(cone.x, max(cone.x + 0.001, cone.y), radial));
        if (radius > 0.0) {
            falloff *= hfloat(1.0 - smoothstep(min(light.color.w, radius * 0.99), radius, depth));
        }
        hfloat raw_ndl = hfloat(-dot(normal, axis));
        hfloat ndl = wrap_diffuse ? saturate((raw_ndl + hfloat(0.25)) * hfloat(1.0 / 1.25)) : saturate(raw_ndl);
        if (toon) {
            ndl = Toon_Fill(ndl);
        }
        return hfloat3(light.color.rgb) * (ndl * falloff * hfloat(0.55) * shadow_vis);
    }
    float dist_sq = dot(offset, offset);
    float radius_sq = radius * radius;
    if (dist_sq >= radius_sq) {
        return kBlack;
    }
    float dist = sqrt(dist_sq);
    hfloat falloff = hfloat(1.0 - smoothstep(min(light.color.w, radius * 0.99), radius, dist));
    float height = dot(normal, offset);
    float inv_dist = 1.0 / max(dist, 1.0);
    hfloat cosine = saturate(hfloat(height * inv_dist));
    if (area_soften) {
        float extent = radius * 0.20;
        float frac_w = saturate(0.5 + 0.5 * height / max(extent, 1.0));
        cosine = hfloat(max(height, extent * frac_w * frac_w) / max(dist, extent));
    }
    if (wrap_diffuse) {
        cosine = max(cosine, saturate((hfloat(height * inv_dist) + hfloat(0.25)) * hfloat(1.0 / 1.25)) * hfloat(0.85));
    }
    hfloat dist_atten = hfloat(1.0) / (hfloat(1.0) + hfloat(0.75) * hfloat(dist_sq / max(radius_sq, 1.0)));
    if (toon) {
        cosine = Toon_Fill(cosine);
    }
    return hfloat3(light.color.rgb) * (falloff * cosine * shadow_vis * dist_atten);
}

// Exponential height fog in Z-up coordinates.
float Height_Fog_Amount(float3 to_pos, float ps2_fog_factor, LightingHeader hdr)
{
    float base_fog = saturate(1.0 - ps2_fog_factor);
    if (hdr.fogParams.x < 0.5) {
        return base_fog;
    }
    if (ps2_fog_factor >= 0.9999 || dot(to_pos, to_pos) < 1.0) {
        return 0.0;
    }
    float floor_z = hdr.skyHorizon.w;
    float falloff = max(hdr.fogParams.y, 0.00025);
    float cam_h = max(hdr.eye.z - floor_z, -2000.0);
    float exponent_cam = clamp(-falloff * cam_h, -40.0, 12.0);
    float x = falloff * to_pos.z;
    float height_integral;
    if (abs(x) < 1e-3) {
        height_integral = 1.0 - 0.5 * x + (x * x) * (1.0 / 6.0);
    }
    else {
        height_integral = (1.0 - exp(-clamp(x, -40.0, 40.0))) / x;
    }
    float height_density = exp(exponent_cam) * max(height_integral, 0.0);
    float height_exp = lerp(2.05, 1.08, saturate(height_density)) + (hdr.fogParams.z > 0.5 ? 0.16 : 0.0);
    return pow(base_fog, height_exp);
}

float Fog_Scattering(float cosine, float shelter)
{
    const float k = 0.74;
    float denom = max(1.0 - k * cosine, 0.09);
    float phase = (1.0 - k * k) / (4.0 * 3.14159265 * denom * denom);
    return saturate(phase * 0.32) * smoothstep(0.15, 0.88, cosine) * (1.0 - shelter);
}

// Match the horizon in the target color space.
float3 Fog_Color_Srgb(float3 world_pos, float3 fog_srgb, float amount, LightingHeader hdr)
{
    if (hdr.fogParams.x < 0.5 || amount <= 0.0) {
        return fog_srgb;
    }
    float3 view_dir = normalize(world_pos - hdr.eye.xyz);
    float ps2_srgb_lum = dot(fog_srgb, kLuma709);
    if (hdr.skyZenith.w > 0.01 && hdr.eye.w < 0.5 && ps2_srgb_lum > 0.02) {
        float3 sky_h_srgb = Linear_To_Srgb(hdr.skyHorizon.rgb);
        float sky_lum = max(dot(sky_h_srgb, kLuma709), 0.02);
        float3 sky_matched = saturate(sky_h_srgb * (ps2_srgb_lum / sky_lum));
        fog_srgb = lerp(fog_srgb, sky_matched, 0.06 * (1.0 - hdr.eye.w) * smoothstep(0.02, 0.16, ps2_srgb_lum));
    }
    float cos_theta = dot(view_dir, hdr.direction.xyz);
    if (hdr.eye.w < 0.85 && cos_theta > 0.15) {
        float3 fog_lin = Srgb_To_Linear(fog_srgb);
        float fog_lin_lum = dot(fog_lin, kLuma709);
        float albedo_scale = smoothstep(0.003, 0.075, fog_lin_lum);
        if (albedo_scale > 1e-4) {
            float scatter = Fog_Scattering(cos_theta, hdr.eye.w);
            float scatter_gain = hdr.fogParams.z > 0.5 ? 0.14 : 0.26;
            float3 sky_dir_col = Sample_Sky_Direction(hdr, view_dir);
            float3 scatter_tint = sky_dir_col * (0.30 + 0.70 * hdr.sunLinear.rgb);
            float st_lum = dot(scatter_tint, kLuma709);
            scatter_tint = max(lerp(float3(st_lum, st_lum, st_lum), scatter_tint, 1.30), 0.0);
            fog_srgb = Linear_To_Srgb(saturate(fog_lin + scatter_tint * (scatter * scatter_gain * albedo_scale * 0.75)));
        }
    }
    return fog_srgb;
}

// Approximate the game's display-space fog blend without a full sRGB round trip.
float3 Blend_Fog_Hdr_Lin(float3 lit_hdr, hfloat3 fog_lin, float fog_amt, hfloat inv_tonemap_w = hfloat(1.0))
{
    if (fog_amt <= 1e-4) {
        return lit_hdr;
    }
    hfloat amount = hfloat(fog_amt);
    hfloat3 lit = hfloat3(max(lit_hdr, 0.0));
    hfloat3 linear_mix = lerp(lit, fog_lin, amount);
    if (inv_tonemap_w <= hfloat(1e-3)) {
        return float3(linear_mix);
    }
    hfloat3 display = Tonemap_Anime_H(lit);
    hfloat visibility = hfloat(1.0) - amount;
    // Squared lerp of square roots, expanded to preserve both endpoints at FP16.
    hfloat3 mixed = display * (visibility * visibility) + fog_lin * (amount * amount) + sqrt(display * fog_lin) * (hfloat(2.0) * visibility * amount);
    return float3(lerp(linear_mix, Inv_Tonemap_Anime_H(mixed), inv_tonemap_w));
}

hfloat3 Fog_Color_Linear(float3 world_pos, hfloat3 fog_lin, LightingHeader hdr)
{
    float3 to_pos = world_pos - hdr.eye.xyz;
    float dist_sq = dot(to_pos, to_pos);
    if (hdr.fogParams.x >= 0.5 && dist_sq >= 1.0) {
        hfloat fog_lin_lum = dot(fog_lin, kLuma709Half);
        if (hdr.skyZenith.w > 0.01 && hdr.eye.w < 0.5 && fog_lin_lum > hfloat(0.002)) {
            hfloat3 sky_h_lin = max(hfloat3(hdr.skyHorizon.rgb), kBlack);
            hfloat sky_lum = max(dot(sky_h_lin, kLuma709Half), hfloat(0.002));
            hfloat3 sky_matched = saturate(sky_h_lin * (fog_lin_lum / sky_lum));
            fog_lin = lerp(fog_lin, sky_matched, hfloat(0.06 * (1.0 - hdr.eye.w)) * smoothstep(hfloat(0.002), hfloat(0.022), fog_lin_lum));
        }
        if (hdr.eye.w < 0.85) {
            float3 view_dir = to_pos * rsqrt(dist_sq);
            float cos_theta = dot(view_dir, hdr.direction.xyz);
            hfloat albedo_scale = smoothstep(hfloat(0.003), hfloat(0.075), fog_lin_lum);
            if (cos_theta > 0.15 && albedo_scale > hfloat(1e-4)) {
                hfloat scatter = hfloat(Fog_Scattering(cos_theta, hdr.eye.w));
                    hfloat scatter_gain = hfloat(hdr.fogParams.z > 0.5 ? 0.14 : 0.26);
                    hfloat3 sky_dir_col = hfloat3(Sample_Sky_Direction(hdr, view_dir));
                    hfloat3 scatter_tint = sky_dir_col * (hfloat(0.30) + hfloat(0.70) * hfloat3(hdr.sunLinear.rgb));
                    hfloat st_lum = dot(scatter_tint, kLuma709Half);
                    scatter_tint = max(lerp(hfloat3(st_lum), scatter_tint, hfloat(1.30)), kBlack);
                fog_lin = saturate(fog_lin + scatter_tint * (scatter * scatter_gain * albedo_scale * hfloat(0.75)));
            }
        }
    }
    return fog_lin;
}
