#include "lighting_scene.slang"
#define IMOQ_LIGHTING
#include "mesh.slang"

[[vk::binding(0, 3)]] Sampler2D surfaceMap;

static const bool kSimpleProbes = (kFeatures & DrawFeature::SimpleProbes) != 0u;
static const bool kOpaqueScenery = kScenery && !kAlphaTest && !kHdrAlphaBlend && !kHdrAdditive && !kHdrLinearBlend;

struct SunPush {
    float4x4 viewProj;
};
PUSH_CONSTANTS ConstantBuffer<SunPush> sunPush;

[shader("vertex")]
float4 vs_sun(float3 position : POSITION) : SV_Position
{
    return mul(sunPush.viewProj, float4(position, 1.0));
}

hfloat Sample_Sun(Sampler2DShadow map, float2 uv, float depth, float texel)
{
    return kCompact ? hfloat(map.SampleCmpLevelZero(uv, depth))
        : scene.qualityParams.z >= 3.0 ? Sample_Shadow_Tent9(map, uv, depth, texel, kOpaqueScenery)
        : Sample_Shadow_Tent4(map, uv, depth, texel);
}

hfloat Sun_Visibility_H(float3 position, float3 normal, hfloat face, bool is_soft_fringe, bool is_actor)
{
    if (scene.direction.w < 0.5) {
        return hfloat(1.0);
    }
    float ndl = saturate(dot(normal, scene.direction.xyz));
    float sin_slope = sqrt(max(1.0 - ndl * ndl, 0.0));
    float term_extra = is_actor ? (0.45 * sin_slope * sin_slope) : 0.0;

    hfloat vis_near = hfloat(1.0);
    hfloat near_weight = hfloat(0.0);
    if (scene.fillDirection.w > 0.5 && face < hfloat(1.0)) {
        float near_texel = scene.dynamicBounds.w * 2.0 * scene.fillColor.w;
        float near_z_span = max(scene.nearMeta.x, 400.0);
        float3 near_biased = position + normal * ((0.22 + 0.95 * sin_slope + term_extra) * near_texel);
        float3 clip = mul(scene.sunDynamicView, float4(near_biased, 1.0)).xyz;
        float2 uv = clip.xy * 0.5 + 0.5;
        if (In_Shadow_Map(uv, clip.z, 0.005)) {
            float depth = clip.z - (0.70 + 1.20 * sin_slope) / near_z_span;
            vis_near = Sample_Sun(sunDynamicDepth, uv, depth, scene.fillColor.w);
            if (is_soft_fringe) {
                vis_near = lerp(hfloat(1.0), vis_near, hfloat(0.35));
            }
            near_weight = (hfloat(1.0) - face) * Near_Shadow_Weight(uv);
        }
    }

    bool low_shadow = scene.qualityParams.z < 1.5;
    if (!low_shadow && near_weight >= hfloat(0.999)) {
        return vis_near;
    }

    hfloat vis_far = hfloat(1.0);
    float far_texel = scene.center.w * 2.0 * scene.sun.w;
    float far_z_span = max(scene.camForward.w, 800.0);
    float3 far_biased = position + normal * ((0.35 + 1.15 * sin_slope + term_extra) * far_texel);
    float3 clip = mul(scene.sunStaticView, float4(far_biased, 1.0)).xyz;
    float2 uv = clip.xy * 0.5 + 0.5;
    if (In_Shadow_Map(uv, clip.z)) {
        float depth = clip.z - (1.60 + 2.20 * sin_slope) / far_z_span;
        vis_far = Sample_Sun(sunStaticDepth, uv, depth, scene.sun.w);
    }
    return Blend_Shadows(vis_far, vis_near, near_weight, low_shadow);
}

hfloat Sample_Probe_Chebyshev_H(uint probe_idx, float3 probe_to_pos)
{
    float norm_dist = length(probe_to_pos);
    float2 oct = Oct_Encode(probe_to_pos) * 0.5 + 0.5;
    float2 base = float2(Probe_Tile(probe_idx) * kOctTile) + 1.0;
    float2 pixel = float2(base.x + oct.x * kOctInner, base.y + oct.y * kOctInner);
    float2 uv = pixel / float2(kOctCols * kOctTile, kOctRows * kOctTile);
    hfloat2 moments = hfloat2(probeDepthOct.SampleLevel(uv, 0).rg);
    hfloat mean = moments.x;
    hfloat variance = max(moments.y - mean * mean, hfloat(0.0025));
    hfloat diff = norm_dist < 0.05 ? hfloat(0.0) : max(hfloat(0.0), hfloat(norm_dist) - mean);
    hfloat cheb = variance / (variance + diff * diff);
    return cheb < hfloat(0.15) ? (cheb * cheb * cheb * hfloat(1.0 / (0.15 * 0.15))) : cheb;
}

void Sample_GI_Probes(float3 position, float3 normal, out hfloat3 probe_irr, out hfloat ao, out hfloat gi_weight, out float3 dom_dir)
{
    probe_irr = kBlack;
    ao = hfloat(1.0);
    gi_weight = hfloat(0.0);
    dom_dir = scene.direction.xyz;
    if (scene.qualityParams.y < 0.5) {
        return;
    }

    float3 bias_pos = position + normal * (0.35 * scene.origin.w);
    float3 grid_pos = (bias_pos - scene.origin.xyz) / scene.origin.w - 0.5;
    float3 grid_size = float3(kProbeX, kProbeY, kProbeZ);
    float3 edge = grid_size * 0.5 - abs(position - scene.center.xyz) / scene.origin.w;
    hfloat border_fade = hfloat(smoothstep(0.0, 1.5, min(edge.x, min(edge.y, edge.z))));

    if (border_fade <= hfloat(0.0)) {
        return;
    }
    hfloat4 luma_sh;
    hfloat4 chroma_z;
    hfloat probe_ao;
    if (kCompact || kSimpleProbes) {
        float3 uvw = (clamp(grid_pos, 0.0, grid_size - 1.001) + 0.5) / grid_size;
        luma_sh = hfloat4(probeLumaSH.SampleLevel(uvw, 0));
        chroma_z = hfloat4(probeChromaZ.SampleLevel(uvw, 0));
        probe_ao = hfloat(probeAO.SampleLevel(uvw, 0).r);
    }
    else {
        // Weight neighboring probes by facing and visibility ([loop] bounds register pressure).
        float3 clamped = clamp(grid_pos, 0.0, grid_size - 1.001);
        int3 base = int3(floor(clamped));
        hfloat3 alpha = hfloat3(clamped - float3(base));
        float3 delta = grid_pos - float3(base);
        hfloat4 acc_luma = hfloat4(hfloat(0.0));
        hfloat4 acc_chroma = hfloat4(hfloat(0.0));
        hfloat acc_ao = hfloat(0.0);
        hfloat sum_w = hfloat(0.0);
        [loop]
        for (int corner = 0; corner < 8; ++corner) {
            int3 offset = int3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
            int3 p = base + offset;
            hfloat3 tri = lerp(hfloat(1.0) - alpha, alpha, hfloat3(offset));
            hfloat w = tri.x * tri.y * tri.z;

            float3 to_surface = delta - float3(offset);
            float3 to_probe = normal * 0.35 - to_surface;
            float dist_sq = dot(to_probe, to_probe);
            float3 direction = dist_sq * scene.origin.w * scene.origin.w > 1e-8 ? to_probe * rsqrt(dist_sq) : normal;
            hfloat facing = saturate(hfloat(0.5 * dot(direction, normal) + 0.5));
            uint probe_idx = uint(p.x + p.y * kProbeX + p.z * (kProbeX * kProbeY));
            w *= (facing * facing + hfloat(0.08)) * Sample_Probe_Chebyshev_H(probe_idx, to_surface);
            if (w > hfloat(1e-4)) {
                acc_luma += hfloat4(probeLumaSH.Load(int4(p, 0))) * w;
                acc_chroma += hfloat4(probeChromaZ.Load(int4(p, 0))) * w;
                acc_ao += hfloat(probeAO.Load(int4(p, 0)).r) * w;
                sum_w += w;
            }
        }
        if (sum_w <= hfloat(1e-4)) {
            return;
        }
        hfloat inv_w = hfloat(1.0) / sum_w;
        luma_sh = acc_luma * inv_w;
        chroma_z = acc_chroma * inv_w;
        probe_ao = acc_ao * inv_w;
    }

    probe_irr = Evaluate_Probe_YCoCg_H(luma_sh, chroma_z, hfloat3(normal));
    gi_weight = border_fade;
    ao = lerp(hfloat(1.0), saturate(probe_ao), border_fade);
    if (!kCompact) {
        float3 l1 = float3(luma_sh.yzw);
        dom_dir = dot(l1, l1) > 1e-8 ? Safe_Normal(l1) : scene.direction.xyz;
    }
}

// Only the strongest capsule shadow counts for each actor.
hfloat Capsule_Visibility_H(float3 position, float3 normal, float3 dom_dir, uint self_actor_id)
{
    uint cap_count = uint(scene.qualityParams.w);
    if (cap_count == 0u || scene.qualityParams.z < 0.5) {
        return hfloat(1.0);
    }
    float2 tile_f = (position.xy - scene.origin.xy) / (scene.origin.w * float(kProbeX) / float(kCapsuleTiles));
    bool in_bounds = all(tile_f >= 0.0) && all(tile_f < float(kCapsuleTiles));
    int2 tile = in_bounds ? int2(tile_f) : int2(0, 0);
    uint tx_base = uint(tile.x) * kCapsuleWords;
    uint ty_base = uint(kCapsuleTiles + tile.y) * kCapsuleWords;

    hfloat total_vis = hfloat(1.0);
    hfloat cur_actor_occ = hfloat(0.0);
    uint cur_actor = 0xFFFFFFFFu;
    hfloat3 occ_dir = kBlack;
    bool have_occ_dir = false;

    [loop]
    for (uint word = 0u; word < kCapsuleWords; ++word) {
        if (word * 32u >= cap_count) {
            break;
        }
        uint bits = in_bounds ? (dyn[0].capsuleMasks[tx_base + word] & dyn[0].capsuleMasks[ty_base + word]) : 0u;
        uint wbits = WaveActiveBitOr(bits);
        if (wbits == 0u) {
            continue;
        }
        if (!have_occ_dir) {
            occ_dir = hfloat3(Safe_Normal(lerp(normal, dom_dir, 0.35)));
            have_occ_dir = true;
        }
        while (wbits != 0u) {
            uint bit_idx = firstbitlow(wbits);
            wbits &= wbits - 1u;
            uint index = word * 32u + bit_idx;
            CapsuleGpu cap = dyn[0].capsules[index];
            if ((bits & (1u << bit_idx)) == 0u) {
                continue;
            }
            uint actor_id = asuint(cap.pointB.w);
            if (self_actor_id != 0u && actor_id == self_actor_id) {
                continue;
            }
            if (actor_id != cur_actor) {
                total_vis *= (hfloat(1.0) - cur_actor_occ);
                cur_actor_occ = hfloat(0.0);
                cur_actor = actor_id;
            }
            float3 ab = cap.pointB.xyz - cap.pointA.xyz;
            float ab_len_sq = max(dot(ab, ab), 1e-4);
            float t = saturate(dot(position - cap.pointA.xyz, ab) / ab_len_sq);
            float3 closest = cap.pointA.xyz + ab * t;
            float3 to_cap = closest - position;
            float dist_sq = max(dot(to_cap, to_cap), 1.0);
            float r = cap.pointA.w;
            float r_sq = r * r;
            if (dist_sq >= (kCapsuleReach * kCapsuleReach) * r_sq) {
                continue;
            }
            float inv_d = rsqrt(dist_sq);
            hfloat3 dir = hfloat3(to_cap * inv_d);
            hfloat ndc = saturate(dot(occ_dir, dir));
            hfloat sin_sq = saturate(hfloat(r_sq / dist_sq));
            hfloat solid_frac = hfloat(1.0) - sqrt(max(hfloat(1.0) - sin_sq, hfloat(0.0)));
            hfloat dist_fade = hfloat(1.0 - smoothstep(1.2 * r, kCapsuleReach * r, 1.0 / inv_d));
            hfloat occ = min(saturate(ndc * solid_frac * hfloat(0.85) * dist_fade), hfloat(0.48));
            cur_actor_occ = max(cur_actor_occ, occ);
        }
    }
    total_vis *= (hfloat(1.0) - cur_actor_occ);
    return saturate(total_vis);
}

// Carry the game's per-model light color through relighting without baking its diffuse ramp in again.
hfloat3 Light_Tint_H(hfloat3 original)
{
    hfloat peak = Peak_H(original);
    hfloat3 tint = original / max(peak, hfloat(0.05));
    return lerp(kWhite, tint * tint, smoothstep(hfloat(0.025), hfloat(0.22), peak) * hfloat(0.9));
}

hfloat3 Metal_Bands(float3 position, float3 normal, float3 halfway, float u, float gloss, float width, hfloat polish, hfloat3 paint)
{
    // Follow the long axis of the UV island even when a limb turns.
    float dx = ddx(u);
    float dy = ddy(u);
    float3 dpdx = ddx(position);
    float3 dpdy = ddy(position);
    float steel = smoothstep(0.50, 0.68, float(polish));
    float strip = smoothstep(0.94, 0.996, float(polish));
    float plate = smoothstep(0.75, 0.82, float(polish)) * (1.0 - strip);
    float3 along = dpdx * dy - dpdy * dx;
    along = Safe_Normal(along - dot(normal, along) * normal);
    float tilt = dot(halfway, along);
    float lobe = gloss + tilt * tilt * (0.41 * strip - 0.86 * plate);
    float edge = 0.925 + 0.039 * strip;
    float3 center = edge + float3(-0.19, 0.0, 0.024);
    float3 spread = max(width, float3(0.049, 0.019, 0.011));
    float3 bands = smoothstep(center - spread, center + spread, lobe);
    float shine = dot(bands, float3(0.13, 0.43, 0.38));
    hfloat energy = hfloat(shine * (0.21 + 0.79 * steel)) * polish;
    hfloat peak = Peak_H(paint);
    hfloat3 reflected = lerp(hfloat3(hfloat(0.76)), paint / max(hfloat(0.25), peak), hfloat(0.76));
    return reflected * energy;
}

hfloat Lens_Highlight(float lens, float3 halfway)
{
    // The blue channel on skin stores corneal height. Avoid lighting a constant patch.
    float2 slope = float2(ddx(lens), ddy(lens));
    float gradient = dot(slope, slope);
    if (lens <= 0.45 || gradient < 1e-9) {
        return hfloat(0.0);
    }
    float3 right = Safe_Normal(mul(scene.invViewProj, float4(1, 0, 0, 0)).xyz);
    float3 down = Safe_Normal(mul(scene.invViewProj, float4(0, 1, 0, 0)).xyz);
    float2 offset = -slope * sqrt(saturate(1.0 - lens) / gradient);
    float2 delta = offset - 0.76 * float2(dot(halfway, right), dot(halfway, down));
    float width = min(0.09, sqrt(gradient));
    float pin = 1.0 - smoothstep(0.068 - 0.44 * width, 0.15 + width, dot(delta, delta));
    return hfloat(1.9 * pin * smoothstep(0.45, 0.73, lens));
}

hfloat3 Hair_Streak(uint style, float3 halfway, float3 head_data, float3 head_up, float3 head_side, hfloat groove)
{
    // The 2x2 swatch beside each brush gives its linear RGB and brow height.
    float4 swatch = brush.GatherGreen(float2(249.0, 5.0 + 2.0 * float(style)) / 256.0).wzxy;
    float side = dot(halfway, head_side);
    float height = head_data.z - 0.215 * dot(halfway, head_up) - 0.0073 * side * head_data.y;
    float2 strand = float2(0.022 * (head_data.y - 7.5 * side), (height - swatch.a) * 2.4 + float(groove) * 0.105);
    float2 ribbon = (float2(style % 5u, style / 5u) + clamp(strand, -0.48, 0.48) + 0.5) * (float2(48, 24) / 256.0);
    hfloat dab = hfloat(brush.Sample(ribbon).g) * (all(abs(strand) < 0.438) ? hfloat(1.0) : hfloat(0.0));
    return hfloat3(swatch.rgb) * (dab * (hfloat(1.0) + groove));
}

// Positive values mark hair, negative values accent cloth.
hfloat Costume_Detail(uint tags, float2 uv)
{
    uint tile = ((tags >> 16) & 255u) - 1u;
    float2 xy = (float2(tile & 3u, (tile >> 2) & 3u) + clamp(uv, 0.004, 0.996)) * 0.25;
    return hfloat(costumes.Sample(xy)[tile >> 4] * 2.0 - 256.0 / 255.0);
}

// Use the constant probe term to keep the cel ramp independent of the normal.
hfloat3 Toon_Bounce(float3 position)
{
    hfloat3 bounce = kBlack;
    if (scene.qualityParams.y > 0.0) {
        float3 grid = (position - scene.origin.xyz) / scene.origin.w;
        float3 uvw = saturate(grid / float3(kProbeX, kProbeY, kProbeZ));
        hfloat y0 = hfloat(probeLumaSH.SampleLevel(uvw, 0).x);
        hfloat2 ch = hfloat2(probeChromaZ.SampleLevel(uvw, 0).xy);
        bounce = YCoCg_To_Rgb_H(y0, ch.x, ch.y);
    }
    return bounce;
}

hfloat Hair_Glints(float3 normal, float3 halfway, float gloss, float shift)
{
    float3 tangent = Safe_Normal(float3(0.0, 0.0, 1.0) - normal * normal.z);
    float tilt = dot(tangent, halfway);
    float primary = 1.0 - smoothstep(0.052, 0.20, abs(tilt + (shift - 0.10) * gloss));
    float secondary = 1.0 - smoothstep(0.04, 0.32, abs(tilt + (shift + 0.18) * gloss));
    return hfloat(0.49 * primary + 0.19 * secondary);
}

float3 Shade_Toon(VSOut input, float3 normal, hfloat3 paint, hfloat3 stage, float2 surface_uv, bool textured)
{
    float3 position = input.worldPosition;
    uint tags = uDraw.lightingTags;
    bool staged = (uDraw.flags & DrawFlag::Staged) != 0u;
    bool mapped = (uDraw.flags & DrawFlag::Surface) != 0u;
    hfloat4 surface = hfloat4(hfloat(0.0));
    if (mapped) {
        surface = hfloat4(surfaceMap.SampleGrad(surface_uv, ddx(input.uv), ddy(input.uv)));
    }

    hfloat3 incident;
    hfloat3 local = Local_Lights_FS_H(position, normal, false, true, incident);
    float3 view = Safe_Normal(scene.eye.xyz - position);
    hfloat cloud = Cloud_Visibility_H(scene, clouds, position);
    hfloat sun_vis = Sun_Visibility_H(position, normal, hfloat(0.0), false, true);
    hfloat visibility = lerp(sun_vis, hfloat(1.0), hfloat(scene.eye.w));

    bool enemy = (tags & MeshFlag::Enemy) != 0u;
    bool metal = (tags & MeshFlag::Metal) != 0u;
    bool hair_tag = (tags & MeshFlag::Hair) != 0u;
    bool costume = !metal && (tags >> 16) != 0u && (uint(scene.qualityParams.x + 0.5) & kCostumeAtlas) != 0u;
    bool head = (tags & MeshFlag::FaceHead) != 0u && !enemy;
    hfloat face = hfloat(saturate(input.detail.x));
    hfloat detail = costume && !mapped ? Costume_Detail(tags, input.uv) : hfloat(0.0);
    // Surface controls are linear weights. A neutral alpha (128) leaves the ramp in place.
    // Skin and hair share unit coverage. The excess emits into the scene before bloom.
    hfloat emission = max(surface.r + surface.g - hfloat(1.0), hfloat(0.0));
    hfloat hair = mapped ? surface.g - emission : saturate(detail) * hfloat(smoothstep(0.0, 0.16, input.detail.z));
    hfloat skin = mapped ? surface.r - emission : face * smoothstep(hfloat(0.025), hfloat(0.17), paint.r - paint.b) * smoothstep(hfloat(0.15), hfloat(0.44), paint.g);
    hfloat polish = mapped ? surface.b * (hfloat(1.0) - skin) : (metal ? hfloat(1.0) : hfloat(0.0));
    hfloat relief = mapped ? surface.a - hfloat(128.0 / 255.0) : hfloat(0.0);

    float3 light = scene.direction.xyz;
    float ndl = dot(normal, light);
    hfloat cast = smoothstep(hfloat(0.31), hfloat(0.58), visibility);
    hfloat portrait = mapped ? skin * face : face;
    float u_ramp = saturate(ndl * 0.5 + 0.5 + 0.44 * float(relief) + 0.01 * float(portrait)) * float(lerp(cast, hfloat(1.0), portrait));
    float crown = head ? 1.0 : smoothstep(0.0, 0.18, input.detail.x);
    float row = 2.0 - max(crown, float(hair)) - float(skin * (hfloat(1.0) - hair));
    if (mapped) {
        row = max(0.0, 2.0 - 2.0 * float(skin) - float(hair)) + float(polish * (hfloat(1.0) - max(skin, hair)));
    }
    else {
        row = metal ? 3.0 : hair_tag ? 1.0 : row;
    }
    float row_v = (0.5 + row) / kCelRows;
    hfloat4 ramp = hfloat4(celRampLut.SampleLevel(float2(u_ramp, row_v), 0.0));
    // Let a fringe cast across the face without thresholding its shadow twice.
    hfloat4 shade = hfloat4(float4(0.34, 0.28, 0.34, 0.0));
    ramp = lerp(ramp, min(ramp, shade), portrait * (hfloat(1.0) - visibility));
    hfloat band = ramp.a;

    hfloat3 bounce = Toon_Bounce(position);
    hfloat3 key = hfloat3(scene.sun.rgb) * (hfloat(1.0) - hfloat(0.52) * hfloat(scene.eye.w));
    hfloat3 fill_light = hfloat3(scene.fillColor.rgb) * hfloat(0.22);
    hfloat3 fill = hfloat3(scene.ambient.rgb) * hfloat(0.72) + bounce * hfloat(0.28) + fill_light;
    hfloat3 lighting = fill * lerp(hfloat(0.84), hfloat(1.0), band) + key * ramp.rgb * lerp(hfloat(1.0), cloud, band);
    lighting *= Sun_Shadow_Scale_H(visibility);
    // Shelter softens the key. Keep facial features legible in its reflected light.
    lighting += (staged ? kBlack : local) + hfloat3(scene.sun.rgb) * hfloat(scene.eye.w) * (hfloat(0.055) + portrait * hfloat(0.16));
    hfloat lightness = dot(lighting, hfloat3(float3(0.31, 0.52, 0.17)));
    lighting = lerp(lighting, hfloat3(lightness), portrait * hfloat(0.25));
    // The animated per-actor light matrix already includes local fill.
    if (staged) {
        lighting = lerp(lighting * Light_Tint_H(stage), stage * stage, hfloat(0.68));
    }
    lighting *= hfloat(1.0) + hfloat(0.41) * min(relief, hfloat(0.0));

    hfloat3 albedo = Srgb_To_Linear_H(paint);
    hfloat gray = dot(albedo, hfloat3(float3(0.24, 0.67, 0.09)));
    hfloat saturation = mapped ? hfloat(0.036) * (hfloat(1.0) - skin) : hfloat(0.10) - hfloat(0.08) * face;
    albedo = max(albedo + (albedo - gray) * saturation, albedo * hfloat(0.76));

    // Fit one reflection to the visible lights.
    hfloat3 direct = key * (cast * cloud);
    float3 direction = light * float(Toon_Luminance(direct)) + scene.fillDirection.xyz * float(Toon_Luminance(fill_light)) + float3(incident);
    float power = length(direction);
    direction /= max(power, 0.0001);
    hfloat3 radiance = direct + local + fill_light;
    radiance *= saturate(hfloat(power) / max(Toon_Luminance(radiance), hfloat(0.001)));
    float spec_ndl = dot(normal, direction);
    float3 halfway = Safe_Normal(direction + view);
    float gloss = dot(normal, halfway);
    float width = clamp(0.5 * fwidth(gloss), 0.008, 0.08);
    hfloat bright = hfloat(smoothstep(-0.05, 0.27, spec_ndl));
    hfloat3 spec_color = kBlack;
    if (mapped || metal) {
        spec_color = Metal_Bands(position, normal, halfway, input.uv.x, gloss, width, polish, paint) * (bright * (hfloat(1.0) - hair));
    }
    if (costume) {
        lighting *= hfloat(1.0) + min(detail, hfloat(0.0)) * (hfloat(0.27) - hfloat(0.16) * band);
    }
    if (costume && (tags >> 24) != 0u) {
        uint style = (tags >> 24) - 1u;
        hfloat groove = mapped ? (polish - hfloat(0.47)) * hair : hfloat(0.0);
        hfloat lobe = hfloat(smoothstep(0.21, 0.86, gloss)) * bright;
        hfloat strength = lobe * hair * (hfloat(0.55) - hfloat(0.34) * gray);
        spec_color += Hair_Streak(style, halfway, input.detail, input.headUp, input.headSide, groove) * strength;
    }
    else if ((mapped && hair > hfloat(0.02)) || hair_tag || (!textured && !enemy && face > hfloat(0.25) && skin < hfloat(0.15))) {
        float shift = mapped ? 0.34 * (float(polish) - 0.47) : 0.08 * sin(input.uv.x * 48.0);
        hfloat chroma = Peak_H(paint) - min(paint.r, min(paint.g, paint.b));
        hfloat region = mapped ? hair * hair : hair_tag ? hfloat(1.0) : smoothstep(hfloat(0.25), hfloat(0.8), face) * smoothstep(hfloat(0.16), hfloat(0.32), chroma);
        hfloat3 tint = lerp(albedo, kWhite, hfloat(0.34));
        spec_color += tint * (Hair_Glints(normal, halfway, gloss, shift) * bright * region);
    }
    else if (enemy && !mapped && !metal) {
        hfloat highlight = hfloat(0.12 * smoothstep(0.954 - width, 0.954 + width, gloss));
        spec_color = (hfloat(0.55) + hfloat(0.65) * albedo) * (highlight * bright);
    }

    hfloat ink = smoothstep(hfloat(0.035), hfloat(0.29), Peak_H(paint));
    hfloat ndv = hfloat(abs(dot(normal, view)));
    hfloat f = hfloat(1.0) - ndv;
    hfloat fresnel = f * f * f;
    hfloat rim = fresnel * smoothstep(hfloat(0.02), hfloat(0.45), hfloat(spec_ndl)) * saturate(hfloat(0.85) - hfloat(dot(view, direction)));
    hfloat3 spec_hdr = (spec_color + (hfloat(0.55) + hfloat(0.65) * albedo) * (hfloat(0.24) * rim)) * radiance * ink;
    if (mapped) {
        spec_hdr += (radiance * bright + fill * hfloat(0.35)) * Lens_Highlight(float(surface.b * skin), halfway);
    }
    hfloat3 total_hdr = max(albedo * lighting, kBlack) + spec_hdr;
    total_hdr += albedo * (hfloat(3.5) * emission);
    return kHdrTarget ? float3(total_hdr) : float3(Linear_To_Srgb_H(Tonemap_Anime_H(total_hdr)));
}

// Padded, periodic brush tiles. The alpha channel adds shorter strokes in deep shade.
hfloat2 Shadow_Marks(float3 position, float3 normal, float2 tile)
{
    float3 n = abs(normal);
    bool floor = n.z > max(n.x, n.y);
    bool side = n.x > n.y;
    float2 point = floor ? position.xy : side ? position.yz : position.xz;
    float2 along = floor ? scene.hatchAxis[0].xy : side ? scene.hatchAxis[1].xy : scene.hatchAxis[2].xy;
    float2 uv = float2(dot(point, float2(-along.y, along.x)), dot(point, along));
    float2 coord = frac(uv) * (7.0 / 16.0) + 0.03125 + 0.5 * tile;
    return hfloat2(brush.SampleGrad(coord, ddx(uv) * (7.0 / 16.0), ddy(uv) * (7.0 / 16.0)).ra) - hfloat(128.0 / 255.0);
}

struct SurfaceLight {
    hfloat3 ambient, sky, bounce, local, sun, fill;
    hfloat capsule, ao, sunVisibility, visibility, cloud, shelter, shade;
    hfloat cosine, ndl, fillNdl, ambientWeight, sunLuma;
};

hfloat3 Shade_Lit(SurfaceLight light, hfloat3 tex_srgb, hfloat3 vertex, hfloat face, bool scatter_skin, bool fringe)
{
    hfloat3 albedo = Srgb_To_Linear_H(tex_srgb);
    hfloat3 ps2_lin = Srgb_To_Linear_H(saturate(vertex));

    hfloat3 direct_sun = light.sun * (light.ndl * light.visibility * light.cloud * lerp(hfloat(1.05), hfloat(0.72), light.shelter));
    hfloat3 direct_fill = light.fill * (light.fillNdl * hfloat(0.42) * lerp(hfloat(0.60), hfloat(1.0), light.visibility));

    hfloat3 outdoor_amb = max(light.sky * hfloat(0.22), light.ambient * lerp(hfloat(0.45), hfloat(0.88), light.ambientWeight));
    hfloat3 tint = Light_Tint_H(vertex);
    hfloat3 amb_term = lerp(outdoor_amb, max(light.ambient, hfloat(0.115) * tint), light.shelter);
    hfloat combined_ao = min(light.ao, light.capsule);
    hfloat3 ao_multi = Multi_Bounce_AO_H(lerp(hfloat(1.0), combined_ao, hfloat(fringe ? 0.35 : 0.80)), albedo);
    hfloat3 indirect = (amb_term + light.bounce * hfloat(0.90)) * ao_multi;

    hfloat3 scatter = kBlack;
    if (scatter_skin && !fringe) {
        hfloat diff_ndl = (light.cosine - hfloat(0.06)) * hfloat(4.2);
        hfloat band = exp(-(diff_ndl * diff_ndl)) * light.visibility * light.cloud * (hfloat(1.0) - light.shelter);
        hfloat3 warm_tint = lerp(hfloat3(float3(1.0, 0.65, 0.45)), light.sun, hfloat(0.45));
        scatter = warm_tint * (band * lerp(hfloat(0.09), hfloat(0.14), face));
    }

    // Retain hit flashes and additional cutscene lights.
    hfloat3 model_unshadowed = light.sun * light.ndl + direct_fill + light.local + light.ambient;
    hfloat3 extra_ps2 = max(ps2_lin - model_unshadowed, kBlack) * hfloat(0.65);

    return albedo * ((direct_sun + direct_fill + indirect) * tint * light.shade + light.local + scatter + extra_ps2);
}

hfloat3 Baked_Shadow(SurfaceLight light, hfloat sunlight)
{
    hfloat outdoor_sun_share = saturate(light.sunLuma * hfloat(1.1)) * (hfloat(1.0) - light.shelter);
    hfloat use_sky_tint = hfloat((uint(scene.qualityParams.x + 0.5) & kSkyboxAmbient) != 0u ? scene.skyZenith.w : 0.0);
    hfloat3 amb_ratio = clamp(light.ambient / max(light.sun + light.ambient, hfloat3(hfloat(0.12))), hfloat(0.18), hfloat(0.68));
    hfloat3 sky_shadow = clamp(light.sky * hfloat(0.42) + hfloat3(float3(0.12, 0.13, 0.16)), hfloat(0.18), hfloat(0.40));
    hfloat3 shadow_tint = max(lerp(hfloat3(float3(0.24, 0.26, 0.30)), sky_shadow, use_sky_tint), amb_ratio * lerp(hfloat(0.55), hfloat(0.92), light.ambientWeight));
    hfloat3 sun_shadow_mod = lerp(shadow_tint, kWhite, sunlight);
    hfloat shadow_weight = outdoor_sun_share * (hfloat(1.0) - light.shelter) * saturate(light.ndl * hfloat(2.2) + hfloat(0.15));
    return lerp(kWhite, sun_shadow_mod, shadow_weight) * light.shade;
}

hfloat3 Shade_Baked(SurfaceLight light, hfloat3 base_srgb, hfloat3 tex_srgb, hfloat3 vertex, uint tags, bool textured, bool banner, hfloat fade)
{
    hfloat sunlight = light.sunVisibility * light.cloud;
    hfloat3 base = Srgb_To_Linear_H(base_srgb);
    hfloat3 tex = textured ? Srgb_To_Linear_H(tex_srgb) : kWhite;
    hfloat3 vertex_color = textured ? Srgb_To_Linear_H(saturate(vertex)) : base;
    hfloat peak = Peak_H(vertex);
    hfloat vertex_luma = dot(vertex_color, kLuma709Half);
    hfloat tex_luma = dot(tex, kLuma709Half);

    hfloat vertex_mask = kScenery ? fade * fade : smoothstep(hfloat(0.0004), hfloat(0.0025), vertex_luma);
    hfloat texture_mask = textured ? smoothstep(hfloat(0.003), hfloat(0.018), tex_luma) : vertex_mask;

    hfloat capsule = lerp(light.capsule, hfloat(1.0), light.sunVisibility * (hfloat(1.0) - light.shelter) * hfloat(0.45));
    hfloat combined_ao = min(light.ao, capsule);
    hfloat3 direct_mod = Baked_Shadow(light, sunlight);

    hfloat canopy = hfloat(4.0) * light.shelter * (hfloat(1.0) - light.shelter);
    hfloat3 baked_ao = Multi_Bounce_AO_H(lerp(hfloat(1.0), combined_ao, hfloat(0.75) - hfloat(0.40) * canopy), base);
    hfloat3 bounce_albedo = max(base, tex * hfloat(0.50)) * texture_mask * vertex_mask;
    // The vertex colors already include sky illumination.
    hfloat3 extra_gi = max(light.bounce - light.sky * (hfloat(0.30) * (hfloat(1.0) - light.shelter)), kBlack);
    hfloat3 baked_color = base * direct_mod * baked_ao + bounce_albedo * (extra_gi * (hfloat(0.85) * light.shade) + light.local);

    bool field = (tags & MeshFlag::BakedField) != 0u;
    hfloat baked = hfloat(field ? 0.90 : 0.74);
    hfloat painted = smoothstep(hfloat(0.08), hfloat(0.42), peak - min(vertex.r, min(vertex.g, vertex.b)));
    hfloat relight = hfloat(scene.fogParams.w) * baked * (hfloat(1.0) - light.shelter) * (hfloat(1.0) - light.shelter) * (hfloat(1.0) - hfloat(0.76) * painted);
    relight *= hfloat(1.0) - smoothstep(hfloat(1.35), hfloat(1.75), peak);
    hfloat3 relit_color = baked_color;
    if (relight > hfloat(0.01)) {
        hfloat chroma_conf = smoothstep(hfloat(0.015), hfloat(0.06), vertex_luma);
        hfloat3 vc_chroma = lerp(kWhite, clamp(vertex_color / max(vertex_luma, hfloat(1e-4)), hfloat(0.22), hfloat(2.8)), chroma_conf);
        hfloat3 delit_albedo = textured
            ? (tex * lerp(kWhite, vc_chroma, hfloat(0.86)) * vertex_mask)
            : (vc_chroma * pow(max(vertex_luma, hfloat(1e-4)), hfloat(0.28)) * vertex_mask);

        hfloat3 sky_amb = max(light.sky * hfloat(0.10), light.ambient * lerp(hfloat(0.18), hfloat(0.74), light.ambientWeight)) + hfloat3(float3(0.012, 0.012, 0.016));
        hfloat3 direct_delit = lerp(light.sun, hfloat3(light.sunLuma), painted) * (light.ndl * sunlight * hfloat(1.25))
            + light.fill * (light.fillNdl * hfloat(0.18) * lerp(hfloat(0.55), hfloat(1.0), light.sunVisibility));
        hfloat3 relit_ao = Multi_Bounce_AO_H(combined_ao, delit_albedo);
        hfloat ref_peak = max(dot(light.sun + light.sky * hfloat(0.32) + sky_amb, kLuma709Half), hfloat(0.35));
        hfloat exposure_guard = clamp(hfloat(0.95) / ref_peak, hfloat(0.78), hfloat(1.45)) * light.shade;
        relit_color = delit_albedo * ((direct_delit + sky_amb * relit_ao + light.bounce * hfloat(0.90) * relit_ao) * exposure_guard + light.local);
    }

    hfloat3 transmit = kBlack;
    if (banner) {
        transmit = max(base, tex * hfloat(0.65)) * light.sun * (saturate(-light.cosine) * sunlight * (hfloat(1.0) - light.shelter) * hfloat(0.42));
    }
    else if ((tags & MeshFlag::Foliage) != 0u) {
        // Warm sunlit canopy translucency.
        transmit = max(base, tex * hfloat(0.65)) * light.sun * hfloat3(float3(1.10, 1.05, 0.72))
            * (saturate(-light.cosine * hfloat(0.7) + hfloat(0.3)) * sunlight * (hfloat(1.0) - light.shelter) * hfloat(0.22));
    }

    hfloat3 result = lerp(baked_color, relit_color, relight) + transmit;
    // Relight baked terrain primarily in luminance. Keep colored local lights.
    if (field) {
        hfloat original = dot(base, kLuma709Half);
        hfloat relative = dot(result, kLuma709Half) / max(original, hfloat(0.004));
        hfloat lift = hfloat(0.42) * sunlight * smoothstep(hfloat(0.14), hfloat(0.55), light.ndl);
        hfloat keep = hfloat(0.68) * smoothstep(hfloat(0.005), hfloat(0.03), original) / (hfloat(1.0) + hfloat(6.0) * dot(light.local, kLuma709Half));
        result = lerp(result, base * lerp(relative, hfloat(1.0), lift), keep);
    }
    return result;
}

hfloat Hatch_Shadow(SurfaceLight light, float3 position, float3 normal, hfloat3 color, hfloat3 tex_srgb, uint tags, bool banner)
{
    bool terrain = (tags & MeshFlag::BakedField) != 0u;
    bool foliage = (tags & MeshFlag::Foliage) != 0u;
    bool dry = foliage || (tags & MeshFlag::Dynamic) != 0u;
    float2 tile = banner ? float2(1, 1) : dry ? float2(0, 1) : terrain ? float2(1, 0) : float2(0, 0);
    hfloat2 marks = Shadow_Marks(position, normal, tile);
    hfloat value = dot(color, kLuma709Half);
    hfloat shadow = hfloat(1.0) - smoothstep(hfloat(0.10), hfloat(0.80), light.visibility);
    shadow *= hfloat(1.0) - smoothstep(hfloat(0.064), hfloat(0.36), value);
    shadow *= hfloat(1.0) - saturate(hfloat(4.0) * dot(light.local, kLuma709Half));
    hfloat deep = shadow * (hfloat(1.0) - smoothstep(hfloat(0.012), hfloat(0.13), value * min(light.capsule, light.ao)));
    hfloat warm = smoothstep(hfloat(0.06), hfloat(0.28), tex_srgb.r - tex_srgb.b);
    hfloat stroke = marks.x + marks.y * deep * (hfloat(0.82) - hfloat(0.59) * warm);
    return hfloat(1.0) + stroke * shadow * (foliage ? hfloat(0.40) : hfloat(0.72));
}

float3 Shade_Modern(VSOut input, float3 normal, hfloat3 base_srgb, hfloat3 tex_srgb, hfloat3 vertex, bool lit, bool textured)
{
    float3 position = input.worldPosition;
    uint tags = uDraw.lightingTags;
    uint flags = uint(scene.qualityParams.x + 0.5);
    bool stylized_actors = (flags & kSoftActors) != 0u;
    bool banner = !kScenery && (tags & MeshFlag::Banner) != 0u;
    bool fringe = kAlphaTest && (tags & MeshFlag::SoftFringe) != 0u;
    uint actor_id = kScenery ? 0u : (tags >> 16);
    bool actor = !kScenery && (tags & MeshFlag::Actor) != 0u;

    if (actor && !lit) {
        return kHdrTarget ? float3(Srgb_To_Hdr_Surface_H(base_srgb)) : float3(base_srgb);
    }

    if ((banner || fringe) && dot(normal, scene.eye.xyz - position) < 0.0) {
        normal = -normal;
    }

    hfloat face = kScenery ? hfloat(0.0) : hfloat((tags & MeshFlag::FaceHead) != 0u ? 1.0 : smoothstep(0.0, 0.18, input.detail.x));
    bool wrap_diffuse = stylized_actors && (lit || face > hfloat(0.0));
    SurfaceLight light;
    // Evaluate local lights before the probe samples to limit register pressure.
    hfloat3 unused;
    light.local = Local_Lights_FS_H(position, normal, wrap_diffuse, false, unused);

    hfloat3 probe;
    hfloat gi_weight;
    float3 dominant;
    Sample_GI_Probes(position, normal, probe, light.ao, gi_weight, dominant);

    light.capsule = !kCompact ? Capsule_Visibility_H(position, normal, dominant, lit ? actor_id : 0u) : hfloat(1.0);
    light.sunVisibility = Sun_Visibility_H(position, normal, face, fringe, actor || lit);
    light.cloud = Cloud_Visibility_H(scene, clouds, position);
    light.ambient = hfloat3(scene.ambient.rgb);
    light.sun = hfloat3(scene.sun.rgb);
    light.fill = hfloat3(scene.fillColor.rgb);
    light.shelter = hfloat(scene.eye.w);
    light.sky = Evaluate_Sky_SH_H(scene, hfloat3(normal));
    light.bounce = (scene.qualityParams.y < 0.5)
        ? (light.sky * lerp(hfloat(0.36), hfloat(0.30), light.shelter))
        : lerp(light.sky * (hfloat(0.36) * (hfloat(1.0) - light.shelter)), probe, gi_weight);

    light.cosine = dot(hfloat3(normal), hfloat3(scene.direction.xyz));
    hfloat wrap = lerp(hfloat(1.0 / 1.12), hfloat(1.0 / 1.25), face);
    light.ndl = wrap_diffuse ? saturate(hfloat(1.0) + (light.cosine - hfloat(1.0)) * wrap) : saturate(light.cosine);
    light.fillNdl = saturate(dot(hfloat3(normal), hfloat3(scene.fillDirection.xyz)));
    light.sunLuma = dot(light.sun, kLuma709Half);
    hfloat ambient_luma = dot(light.ambient, kLuma709Half);
    light.ambientWeight = saturate(ambient_luma / max(ambient_luma + light.sunLuma * hfloat(0.65), hfloat(0.05)));
    light.visibility = lerp(light.sunVisibility, hfloat(1.0), light.shelter);
    light.shade = Sun_Shadow_Scale_H(light.visibility);

    hfloat3 result;
    if (lit) {
        result = Shade_Lit(light, tex_srgb, vertex, face, stylized_actors, fringe);
    }
    else {
        result = Shade_Baked(light, base_srgb, tex_srgb, vertex, tags, textured, banner, hfloat(input.detail.x));
    }
    if ((flags & kShadowHatching) != 0u && !actor && !fringe && scene.direction.w >= 0.5) {
        result *= Hatch_Shadow(light, position, normal, result, tex_srgb, tags, banner);
    }
    result = max(result, kBlack);
    return kHdrTarget ? float3(result) : float3(Linear_To_Srgb_H(Tonemap_Anime_H(result)));
}

float3 Light_Mesh(VSOut input, float3 normal, bool lit, float3 color, float3 tex, float2 surface_uv)
{
    uint tags = uDraw.lightingTags;
    hfloat3 vertex = hfloat3(input.color.rgb * PS2_DOUBLE);
    bool textured = kModulate || (uDraw.flags & DrawFlag::Textured) != 0u;
    hfloat3 albedo = textured ? hfloat3(tex) : kWhite;
    if (kToonActor) {
        return Shade_Toon(input, normal, lit ? albedo : hfloat3(color), lit ? vertex : kWhite, surface_uv, textured);
    }

    float distant = 0.0;
    if ((tags & MeshFlag::BakedField) != 0u && scene.field.z > 9600.0) {
        distant = smoothstep(7500.0, 9300.0, length(input.worldPosition.xy - scene.field.xy));
    }
    float3 shaded = color;
    if (distant < 1.0) {
        shaded = Shade_Modern(input, normal, hfloat3(color), albedo, vertex, lit, textured);
    }
    if (distant > 0.0) {
        float3 base = kHdrTarget ? Srgb_To_Hdr_Surface(color) : color;
        shaded = distant < 1.0 ? lerp(shaded, base, distant) : base;
    }
    return shaded;
}

void Fog_Mesh(VSOut input, inout float4 color, bool water, bool attenuate, float3 refraction)
{
    float3 fog_rgb = uCamera.fogColor.rgb;
    float amount = kHeightFog ? Height_Fog_Amount(input.worldPosition - scene.eye.xyz, input.fogFactor, scene) : saturate(1.0 - input.fogFactor);
    if (!kActorFog && (water || attenuate)) {
        // Refracted color already includes fog.
        if (water) {
            color.rgb = lerp(color.rgb, refraction, amount);
        }
        color.a *= 1.0 - amount;
    }
    else if (!kHdrTarget) {
        float3 fog = kHeightFog ? Fog_Color_Srgb(input.worldPosition, fog_rgb, amount, scene) : fog_rgb;
        color.rgb = lerp(color.rgb, fog, amount);
    }
    else if (amount > 1e-4) {
        hfloat weight = kHdrAlphaBlend ? smoothstep(hfloat(0.95), hfloat(0.995), hfloat(color.a)) : hfloat(1.0);
        hfloat3 fog = Srgb_To_Linear_H(hfloat3(fog_rgb));
        if (kActorFog) {
            fog = hfloat3(input.fogColor);
        }
        else if (kHeightFog) {
            fog = Fog_Color_Linear(input.worldPosition, fog, scene);
        }
        color.rgb = Blend_Fog_Hdr_Lin(color.rgb, fog, amount, weight);
    }
}

struct ShadowCutoutVSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
    float  alpha : TEXCOORD1;
};

[shader("vertex")]
ShadowCutoutVSOut vs_sun_skinned(uint vid : SV_VulkanVertexID)
{
    SkinnedVertMeta meta = uSkinVerts[vid];
    float3 pos = float3(0.0, 0.0, 0.0);
    for (uint index = 0u; index < meta.infCount; ++index) {
        SkinInfluence inf = uInfluences[meta.firstInf + index];
        uint bone_idx = asuint(inf.normBone.w);
        float4x4 bm = uBones[bone_idx].mat;
        pos += mul(bm, float4(inf.posWeight.xyz, 1.0)).xyz * inf.posWeight.w;
    }
    ShadowCutoutVSOut o;
    o.pos = mul(uDraw.mvp, float4(pos, 1.0));
    o.uv = meta.uv + uDraw.matParams.zw;
    o.alpha = PS2_HALF * uDraw.matParams.x;
    return o;
}

[shader("vertex")]
ShadowCutoutVSOut vs_sun_dynamic(StaticVSIn input)
{
    ShadowCutoutVSOut o;
    o.pos = mul(uDraw.mvp, float4(input.pos, 1.0));
    o.uv = input.uv + uDraw.matParams.zw;
    o.alpha = ((uDraw.flags & (DrawFlag::Lit | DrawFlag::NoVertexColor)) != 0u ? PS2_HALF : input.color.a) * uDraw.matParams.x;
    return o;
}

bool Cutout_Pass(ShadowCutoutVSOut input)
{
    if ((uDraw.flags & DrawFlag::Textured) != 0u && (uDraw.flags & DrawFlag::AlphaTest) != 0u) {
        float2 uv;
        float4 tex = Sample_Mesh(input.uv, uv);
        float a = saturate(tex.a * input.alpha * PS2_DOUBLE);
        // Match the rounded GS alpha test for actor depth and color.
        float threshold = (uDraw.flags & DrawFlag::Skinned) != 0u ? uDraw.matParams.y - 0.5 / 255.0 : max(uDraw.matParams.y, 0.22);
        return a >= threshold;
    }
    return true;
}

[shader("fragment")]
void fs_sun_cutout(ShadowCutoutVSOut input)
{
    if (!Cutout_Pass(input)) {
        discard;
    }
}

[shader("fragment")]
float fs_cutout_depth(ShadowCutoutVSOut input) : SV_Depth
{
    return Cutout_Pass(input) ? input.pos.z : 0.0;
}

[shader("fragment")]
float fs_shadow_depth(ShadowCutoutVSOut input) : SV_Depth
{
    return Cutout_Pass(input) ? input.pos.z : 1.0;
}
