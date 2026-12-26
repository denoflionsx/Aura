#include "fullscreen.slang"
#include "lighting_common.slang"

struct VolPush {
    float4 eye;         // xyz = world camera, w = shelter
    float4 sunDir;      // xyz = to sun, w = static shadow valid
    float4 sunCol;      // rgb = scatter color (skybox-tuned), w = dynamic shadow valid
    float4 screenInfo;  // xy = inverse effect size, zw = inverse scene size
    float4 params;      // y = godrayQuality, z = shaft end depth, w = filter (0=H, 1=V, 2=shafts)
};

PUSH_CONSTANTS ConstantBuffer<VolPush> pc;
[[vk::binding(0, 0)]] Sampler2D uSceneColor;
[[vk::binding(1, 0)]] Sampler2D uSceneDepth;
[[vk::binding(2, 0)]] Sampler2D uAuxInput;
[[vk::binding(3, 0)]] Sampler2DShadow uSunStaticDepth;
[[vk::binding(4, 0)]] Sampler2DShadow uSunDynamicDepth;
[[vk::binding(5, 0)]] ConstantBuffer<LightingHeader> uLightHdr;
[[vk::binding(6, 0)]] Sampler3D uShaftVol;

float3 Reconstruct_World(float2 uv, float ndc_z)
{
    float4 clip = float4(uv * 2.0 - 1.0, ndc_z, 1.0);
    float4 world = mul(uLightHdr.invViewProj, clip);
    return world.xyz / max(abs(world.w), 1e-6);
}

float3 Reconstruct_World_Cols(float4 c0, float4 c1, float4 c2, float4 c3, float2 uv, float ndc_z)
{
    float2 ndc = uv * 2.0 - 1.0;
    float4 world = c3 + ndc.x * c0 + ndc.y * c1 + ndc_z * c2;
    return world.xyz / max(abs(world.w), 1e-6);
}

uint Horizon_Mask(hfloat sine)
{
    hfloat x = saturate(sine);
    // Approximate asin for a 16-sector horizon mask.
    hfloat angle = hfloat(1.5707288) - sqrt(max(hfloat(1.0) - x, hfloat(0.0))) * (hfloat(1.5707288) + x * (hfloat(-0.2121144) + x * hfloat(0.0742610)));
    uint sector = uint(round(float(angle) * (32.0 / 3.14159265)));
    return 0xffffffffu << min(sector, 16u);
}

// Start at quarter resolution, then reduce reversed depth.
[shader("fragment")]
float fs_hiz_down(VSOut input) : SV_Target0
{
    if (pc.params.w < 0.5) {
        float2 uv = input.pos.xy * pc.screenInfo.xy;
        return uSceneDepth.SampleLevel(uv, 0.0).r;
    }
    int2 base = int2(input.pos.xy) * 2;
    float2 guv = (float2(base) + 1.0) * pc.screenInfo.xy;
    float4 d = uSceneDepth.GatherRed(guv);
    return max(max(d.x, d.y), max(d.z, d.w));
}

// Four visibility slices with min-gradient normals.
[shader("fragment")]
float4 fs_ssilvb(VSOut input) : SV_Target0
{
    int2 pix = int2(input.pos.xy);
    float2 q_texel = pc.screenInfo.xy;
    float2 center = input.pos.xy * q_texel;
    float depth = uSceneDepth.Load(int3(pix, 0)).r;
    if (depth <= 1e-5) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }

    float4 c0 = mul(uLightHdr.invViewProj, float4(1.0, 0.0, 0.0, 0.0));
    float4 c1 = mul(uLightHdr.invViewProj, float4(0.0, 1.0, 0.0, 0.0));
    float4 c2 = mul(uLightHdr.invViewProj, float4(0.0, 0.0, 1.0, 0.0));
    float4 c3 = mul(uLightHdr.invViewProj, float4(0.0, 0.0, 0.0, 1.0));

    float3 center_w = Reconstruct_World_Cols(c0, c1, c2, c3, center, depth);
    float3 view_v = pc.eye.xyz - center_w;
    float cam_dist = length(view_v);
    if (cam_dist >= 3200.0 || cam_dist < 1.0) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    float fog_vis = 1.0;
    if (uLightHdr.sceneFogColor.a > 0.5) {
        float w_eye = max(dot(center_w - pc.eye.xyz, uLightHdr.camForward.xyz), 0.0);
        fog_vis = Scene_Visibility(uLightHdr.sceneFogParams, w_eye);
        if (fog_vis < 0.05) {
            return float4(0.0, 0.0, 0.0, 1.0);
        }
    }
    float3 view_dir = view_v / cam_dist;

    // 5-tap min-gradient normal on quarter-res Hi-Z mip 0 (eliminates dark foreground silhouette halos).
    float dl = uSceneDepth.SampleLevel(center - float2(q_texel.x, 0.0), 0.0).r;
    float dr = uSceneDepth.SampleLevel(center + float2(q_texel.x, 0.0), 0.0).r;
    float du = uSceneDepth.SampleLevel(center - float2(0.0, q_texel.y), 0.0).r;
    float dd = uSceneDepth.SampleLevel(center + float2(0.0, q_texel.y), 0.0).r;
    bool use_r = abs(dr - depth) < abs(dl - depth);
    bool use_d = abs(dd - depth) < abs(du - depth);
    float3 dx_w = Reconstruct_World_Cols(c0, c1, c2, c3, center + float2(use_r ? q_texel.x : -q_texel.x, 0.0), use_r ? dr : dl) - center_w;
    float3 dy_w = Reconstruct_World_Cols(c0, c1, c2, c3, center + float2(0.0, use_d ? q_texel.y : -q_texel.y), use_d ? dd : du) - center_w;
    float3 normal = Safe_Normal(cross(dx_w, dy_w));
    if (dot(normal, view_dir) < 0.0) {
        normal = -normal;
    }

    const int kSteps = 4;
    const float kThickness = 110.0;
    float radius = clamp(22.0 / cam_dist, 0.0075, 0.035);
    float2 uv_radius = float2(pc.screenInfo.z / pc.screenInfo.w, 1.0) * radius;
    float px_radius = max(uv_radius.x / q_texel.x, uv_radius.y / q_texel.y);

    hfloat occ_total = hfloat(0.0);
    hfloat3 bounce_total = kBlack;

    [loop]
    for (int slice = 0; slice < 4; ++slice) {
        float2 slice_dir = (slice == 0) ? float2(1.0, 0.0)
            : (slice == 1) ? float2(0.70710678, 0.70710678)
            : (slice == 2) ? float2(0.0, 1.0)
            : float2(-0.70710678, 0.70710678);
        float2 dir_2d = slice_dir * uv_radius;
        [loop]
        for (int side = -1; side <= 1; side += 2) {
            uint bitmask = 0u;
            [loop]
            for (int step = 1; step <= kSteps; ++step) {
                float frac_step = (float(step) - 0.35) * (1.0 / float(kSteps));
                float2 sample_uv = center + dir_2d * (float(side) * frac_step);
                if (any(sample_uv < 0.001) || any(sample_uv > 0.999)) {
                    continue;
                }
                float mip = clamp(floor(log2(max(px_radius * frac_step * 0.5, 1.0))), 0.0, 3.0);
                float sd = uSceneDepth.SampleLevel(sample_uv, mip).r;
                if (sd <= 1e-5) {
                    continue;
                }
                float3 sample_w = Reconstruct_World_Cols(c0, c1, c2, c3, sample_uv, sd);
                float3 delta = sample_w - center_w;
                float height = dot(delta, normal);
                float distance_sq = dot(delta, delta);
                if (height <= 0.0 || distance_sq < 16.0 || distance_sq > 520.0 * 520.0) {
                    continue;
                }
                float3 delta_back = delta - view_dir * kThickness;
                hfloat front_sin = hfloat(height * rsqrt(distance_sq));
                uint front = Horizon_Mask(front_sin);
                uint back = Horizon_Mask(hfloat(dot(Safe_Normal(delta_back), normal)));
                uint added = (front ^ back) & ~bitmask;
                if (added != 0u) {
                    bitmask |= added;
                    // Cosine-weighted hemisphere contribution.
                    hfloat weight = hfloat(float(countbits(added)) * (1.0 / 32.0)) * (hfloat(0.35) + hfloat(0.65) * front_sin);
                    float3 raw_col = uSceneColor.SampleLevel(sample_uv, 0).rgb;
                    hfloat3 sample_col = min(hfloat3(raw_col), hfloat3(hfloat(4.0)));
                    hfloat falloff = hfloat(1.0 - smoothstep(140.0, 520.0, sqrt(distance_sq)));
                    bounce_total += sample_col * (weight * falloff);
                }
            }
            occ_total += hfloat(float(countbits(bitmask)) * (1.0 / 32.0));
        }
    }

    hfloat dist_fade = hfloat((1.0 - smoothstep(1400.0, 3200.0, cam_dist)) * (fog_vis * fog_vis));
    hfloat ao = hfloat(1.0) - saturate(occ_total * hfloat(0.25)) * hfloat(0.48) * dist_fade;
    hfloat3 bounce = (bounce_total * hfloat(0.25)) * hfloat(0.46) * dist_fade;
    return float4(float3(bounce), float(ao));
}

float Shaft_Fog(float depth)
{
    return uLightHdr.sceneFogColor.a > 0.5 ? smoothstep(0.03, 0.48, Scene_Visibility(uLightHdr.sceneFogParams, depth)) : 1.0;
}

// Intersect the next two planes of each brush family. Both end weights vanish before the pair advances.
float Shaft_Strokes(float3 ray, float forward_depth, float near_start, float ray_len, float3 inv_grid)
{
    float4 a = uLightHdr.strokePlanes[0];
    float4 b = uLightHdr.strokePlanes[1];
    float2 origin = float2(a.w, b.w);
    float2 delta = float2(dot(a.xyz, ray), dot(b.xyz, ray));
    float2 first = frac(-sign(delta) * (origin + near_start * delta - float2(0.16, 0.42)));
    float2 rate = abs(delta) * kStrokeSpacing;
    float2 spacing = kStrokeSpacing / max(rate, 0.001);
    float ink = 0.0;
    [unroll]
    for (int layer = 0; layer < 4; ++layer) {
        int side = layer & 1;
        float travel = first[side] + float(layer >> 1);
        float t = near_start + travel * spacing[side];
        float along = origin[1 - side] + t * delta[1 - side];
        float height = pc.eye.z + ray.z * t;
        float2 stamp = float2(2.0 * along, height / 3350.0) + float2(0.09, 0.12) + float2(0.48, 0.42) * float(side);
        float lod = log2(max(1.0, t * (600.0 / kStrokeSpacing) * pc.screenInfo.y / max(rate[side], 0.17)));
        float weight = smoothstep(near_start, 970.0, t) * (1.0 - smoothstep(2600.0, kShaftRange, t));
        weight *= smoothstep(0.0, 400.0, ray_len - t) * (1.0 - smoothstep(1.12, 2.0, travel));
        weight *= smoothstep(0.03, 0.28, rate[side]) * Shaft_Fog(t * forward_depth);
        float3 grid = (pc.eye.xyz + ray * t - uLightHdr.origin.xyz) * inv_grid;
        if (weight > 0.0 && all(grid > 0.0) && all(grid < 1.0)) {
            float edge = uShaftVol.SampleLevel(grid, 0).a;
            ink += (uAuxInput.SampleLevel(stamp, lod).b - 0.109) * weight * edge;
        }
    }
    return ink;
}

hfloat3 Shaft_Color(float3 ray, out hfloat strength)
{
    hfloat3 sky_ray = hfloat3(Sample_Sky_Direction(uLightHdr, ray));
    hfloat sky_peak = Peak_H(sky_ray);
    hfloat3 base_tint = hfloat3(pc.sunCol.rgb);
    hfloat3 sky_norm = sky_peak > hfloat(1e-3) ? (sky_ray / sky_peak) : base_tint;

    hfloat base_peak = Peak_H(base_tint);
    hfloat3 base_norm = base_peak > hfloat(1e-3) ? (base_tint / base_peak) : kWhite;

    hfloat3 ray_hue = lerp(base_norm, sky_norm, uLightHdr.skyAzimuth[0].w > 0.01 ? hfloat(0.45) : hfloat(0.0));
    hfloat ray_luma = dot(ray_hue, kLuma709Half);
    ray_hue = max(lerp(hfloat3(ray_luma), ray_hue, hfloat(1.18)), kBlack);
    hfloat hue_peak = Peak_H(ray_hue);
    strength = smoothstep(hfloat(0.05), hfloat(0.35), base_peak);
    return (hue_peak > hfloat(1e-4) ? (ray_hue / hue_peak) : base_norm) * clamp(base_peak, hfloat(0.08), hfloat(1.05));
}

float Phase_Lobe(float cosine, float asymmetry, float limit)
{
    float d = max(1.0 - asymmetry * cosine, limit);
    return ((1.0 - asymmetry * asymmetry) / (4.0 * 3.14159265)) / (d * d);
}

[shader("fragment")]
float4 fs_godrays(VSOut input) : SV_Target0
{
    int quality = int(pc.params.y + 0.5);
    if (quality <= 0 || pc.sunDir.w < 0.5 || pc.eye.w > 0.9) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    float2 uv = input.pos.xy * pc.screenInfo.xy;
    float depth = uSceneDepth.SampleLevel(uv, 0).r;
    float3 far_w = Reconstruct_World(uv, max(depth, kShaftMinDepth));
    float3 ray_vec = far_w - pc.eye.xyz;
    float raw_len = length(ray_vec);
    const float near_start = 240.0;
    float ray_len = min(raw_len, kShaftRange);
    if (ray_len <= near_start) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    float3 ray_dir = ray_vec / max(raw_len, 1e-4);

    float cos_theta = dot(ray_dir, pc.sunDir.xyz);
    float cone = smoothstep(0.08, 0.88, cos_theta);
    if (cone <= 1e-4) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    float forward = Phase_Lobe(cos_theta, 0.74, 0.10);
    float wide = Phase_Lobe(cos_theta, 0.42, 0.16);
    float raw_phase = (forward * 0.70 + wide * 0.30) * 1.15 * cone;
    hfloat phase = hfloat(0.68 * (1.0 - exp(-raw_phase / 0.68)));

    // Each 2x2 footprint covers all four quarters of a step.
    uint2 pixel = uint2(input.pos.xy);
    float offset = 0.125 + 0.5 * float((pixel.x ^ pixel.y) & 1u) + 0.25 * float(pixel.y & 1u);
    int steps = quality == 1 ? 8 : quality == 2 ? 12 : quality == 3 ? 16 : 24;
    float step_len = (ray_len - near_start) / float(steps);
    float3 inv_grid = 1.0 / max(uLightHdr.origin.w * float3(kProbeX, kProbeY, kProbeZ), float3(1.0, 1.0, 1.0));
    float forward_depth = max(dot(ray_dir, uLightHdr.camForward.xyz), 0.15);
    bool dynamic_shadows = quality >= 3 && pc.sunCol.w > 0.5;
    float3 shadow_start = mul(uLightHdr.sunStaticView, float4(pc.eye.xyz, 1.0)).xyz;
    float3 shadow_step = mul(uLightHdr.sunStaticView, float4(ray_dir, 0.0)).xyz;

    float optical_step = clamp(uLightHdr.nearMeta.y, 0.00018, 0.00044) * step_len;
    hfloat trans = hfloat(1.0);
    hfloat beam_sum = hfloat(0.0);
    hfloat trough_sum = hfloat(0.0);

    for (int step = 0; step < steps; ++step) {
        float t = near_start + (float(step) + offset) * step_len;
        float3 p = pc.eye.xyz + ray_dir * t;
        float3 uvw = (p - uLightHdr.origin.xyz) * inv_grid;
        if (any(uvw <= 0.0) || any(uvw >= 1.0)) {
            continue;
        }
        hfloat4 sv = hfloat4(uShaftVol.SampleLevel(uvw, 0));
        hfloat near_ramp = hfloat(smoothstep(near_start, 1050.0, t));
        hfloat far_fade = hfloat(1.0 - smoothstep(2600.0, kShaftRange, t));
        hfloat envelope = near_ramp * far_fade * hfloat(Shaft_Fog(t * forward_depth));
        hfloat visibility = smoothstep(hfloat(0.27), hfloat(0.73), sv.r);
        if (quality >= 3) {
            float3 clip = shadow_start + shadow_step * t;
            float lit = uSunStaticDepth.SampleCmpLevelZero(clip.xy * 0.5 + 0.5, clip.z);
            visibility = lerp(visibility, hfloat(lit), hfloat(0.89));
        }
        hfloat shaft = visibility * sv.g * envelope * hfloat(1.25);
        hfloat trough = (hfloat(1.0) - visibility) * sv.b * envelope * hfloat(1.40);

        if (dynamic_shadows && visibility > hfloat(0.05) && (shaft > hfloat(1e-4) || trough > hfloat(1e-4))) {
            float3 clip_d = mul(uLightHdr.sunDynamicView, float4(p, 1.0)).xyz;
            float2 uv_d = clip_d.xy * 0.5 + 0.5;
            if (In_Shadow_Map(uv_d, clip_d.z, 0.01)) {
                hfloat dvis = hfloat(uSunDynamicDepth.SampleCmpLevelZero(uv_d, clip_d.z));
                shaft *= dvis;
                trough = max(trough, visibility * (hfloat(1.0) - dvis) * envelope * hfloat(0.65));
            }
        }
        // (1 - exp(-tau)) / tau without cancellation on short rays.
        float tau = optical_step * (0.20 + 0.80 * float(max(shaft, trough)));
        float integral = 1.0 - tau * (0.5 - tau / 6.0);
        hfloat weight = trans * hfloat(optical_step * integral);
        beam_sum += shaft * weight;
        trough_sum += trough * weight;
        trans *= hfloat(1.0) - hfloat(0.45 * tau * integral) * shaft;
    }

    hfloat ray_strength;
    hfloat3 color = Shaft_Color(ray_dir, ray_strength);
    hfloat open_sky = hfloat(1.0 - pc.eye.w);
    float key = smoothstep(0.27, 0.80, float(beam_sum) / max(float(beam_sum + trough_sum), 0.001));
    float fade = smoothstep(0.12, 0.25, pc.sunDir.z) * (1.0 - smoothstep(0.94, 1.0, pc.sunDir.z));
    float marked = float(beam_sum);
    if ((uint(uLightHdr.qualityParams.x + 0.5) & kStylizedStreaks) != 0u && marked * fade > 0.0) {
        marked *= 1.0 + 0.67 * fade * Shaft_Strokes(ray_dir, forward_depth, near_start, ray_len, inv_grid);
    }
    float raw_beam = marked * float(phase * open_sky) * (0.98 + 2.13 * key);
    float raw_trough = float(trough_sum * phase * open_sky * ray_strength) * (2.48 - 0.53 * key);
    float beam = 0.64 * (1.0 - exp(-raw_beam / 0.64));
    float trough = 0.78 * (1.0 - exp(-raw_trough / 0.78));
    float beam_trans = exp(-beam * 0.17 - trough * 0.47);
    float3 scatter = float3(color) * (beam * 0.85);
    return float4(scatter, beam_trans);
}

hfloat Depth_Weight(float a, float b)
{
    float difference = abs(a - b) / max(max(a, b), 1e-4);
    return exp(hfloat(-45.0 * difference));
}

// Filter differences to preserve near-unit transmittance in half precision.
hfloat4 Filter_Shafts(float2 pixel, hfloat4 center, float center_depth, int2 last)
{
    center_depth = max(center_depth, pc.params.z);
    hfloat4 sum = hfloat4(hfloat(0.0));
    hfloat total = hfloat(4.0);
    [unroll]
    for (int row = -1; row <= 1; ++row) {
        [unroll]
        for (int column = -1; column <= 1; ++column) {
            if (row == 0 && column == 0) {
                continue;
            }
            float2 uv = (pixel + float2(column, row)) * pc.screenInfo.xy;
            float depth = max(uSceneDepth.SampleLevel(uv, 0).r, pc.params.z);
            hfloat weight = hfloat(row == 0 || column == 0 ? 2.0 : 1.0) * Depth_Weight(depth, center_depth);
            int2 neighbor = clamp(int2(pixel) + int2(column, row), int2(0), last);
            sum += (hfloat4(uAuxInput.Load(int3(neighbor, 0))) - center) * weight;
            total += weight;
        }
    }
    return center + sum / total;
}

[shader("fragment")]
float4 fs_bilateral(VSOut input) : SV_Target0
{
    int2 pixel = int2(input.pos.xy);
    hfloat4 center = hfloat4(uAuxInput.Load(int3(pixel, 0)));
    float center_d = uSceneDepth.SampleLevel(input.pos.xy * pc.screenInfo.xy, 0).r;
    int2 last = int2(round(1.0 / pc.screenInfo.xy)) - 1;
    if (pc.params.w == 2.0) {
        return float4(Filter_Shafts(input.pos.xy, center, center_d, last));
    }

    int2 axis = pc.params.w < 0.5 ? int2(1, 0) : int2(0, 1);
    static const float kSpatial[5] = { 0.0625, 0.25, 0.375, 0.25, 0.0625 };
    hfloat4 sum = center * hfloat(kSpatial[2]);
    hfloat total_w = hfloat(kSpatial[2]);

    [unroll]
    for (int offset = -2; offset <= 2; ++offset) {
        if (offset == 0) {
            continue;
        }
        int2 neighbor = clamp(pixel + axis * offset, int2(0), last);
        hfloat4 tap = hfloat4(uAuxInput.Load(int3(neighbor, 0)));
        float tap_d = uSceneDepth.SampleLevel((float2(neighbor) + 0.5) * pc.screenInfo.xy, 0).r;
        hfloat w = hfloat(kSpatial[offset + 2]) * Depth_Weight(center_d, tap_d);
        sum += tap * w;
        total_w += w;
    }
    return float4(sum / max(total_w, hfloat(1e-4)));
}
