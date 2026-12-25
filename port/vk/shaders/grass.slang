#include "lighting_common.slang"
#include "../../render/draw_flags.h"
#include "grass_common.slang"

[[vk::binding(0, 0)]] StructuredBuffer<VisibleGrassGpu> visibleGrass;
[[vk::binding(1, 0)]] ConstantBuffer<LightingHeader> scene;
[[vk::binding(2, 0)]] Sampler2DShadow sunStaticDepth;
[[vk::binding(3, 0)]] Sampler2DShadow sunDynamicDepth;
[[vk::binding(4, 0)]] Sampler2D clouds;
[[vk::binding(5, 0)]] Sampler3D shafts;
[[vk::binding(6, 0)]] Sampler3D probeLumaSH;
[[vk::binding(8, 0)]] Sampler2D brush;
[[vk::constant_id(0)]] const uint kFeatures = 0u;
static const uint kBucket      = (kFeatures >> kGrassBucketShift) & 7u;
static const bool kStalks      = kBucket == kStalkMesh;
static const bool kGround      = kBucket == kGroundMesh;
static const bool kHdrTarget   = (kFeatures & DrawFeature::HdrTarget) != 0u;

PUSH_CONSTANTS ConstantBuffer<GrassDrawPush> push;

struct GrassVaryings {
    float4 position : SV_Position;
    float4 litEdge : TEXCOORD0;
    float3 sheen : TEXCOORD1;
};

// Reuse the turf triangles as a seven-sided fan.
float3 Debris(uint vertex, GrassKind kind, float2 axis, float2 slope, float2 tilt, float variation, float broad, float3 view, inout float3 color)
{
    static const uint ring[12] = { 7, 0, 1, 1, 2, 3, 3, 4, 5, 5, 6, 0 };
    static const float3 leaf[8] = {
        float3(-1.32, -0.08, 0), float3(-0.72, -0.09, 0.03), float3(-0.19, -0.56, 0), float3(0.45, -0.38, 0.09),
        float3(1.12, 0.18, 0.18), float3(-0.14, 0.57, 0.10), float3(-0.72, 0.05, 0.03), float3(0.03, 0.01, 0.28)
    };
    static const float3 pinna[8] = {
        float3(-1.64, -0.05, 0.02), float3(-0.95, -0.24, 0.03), float3(-0.48, -0.27, 0.01), float3(0.53, -0.18, 0),
        float3(1.63, 0.26, 0.27), float3(0.04, 0.21, 0.15), float3(-0.99, 0.09, 0.05), float3(-0.17, -0.04, 0.24)
    };
    static const float3 stone[8] = {
        float3(-1, -0.20, 0), float3(-0.30, -0.84, 0), float3(0.51, -0.62, 0), float3(0.93, -0.25, 0),
        float3(0.87, 0.46, 0), float3(0.19, 0.85, 0), float3(-0.68, 0.78, 0), float3(0.10, -0.12, 0.66)
    };
    static const float3 bark[8] = {
        float3(-1, -0.08, 0), float3(-0.58, -0.32, 0.01), float3(-0.33, -0.39, 0.09), float3(0.73, -0.25, 0.03),
        float3(1, 0.19, 0.02), float3(0.66, 0.18, 0.14), float3(-0.74, 0.27, 0), float3(-0.12, 0.08, 0.20)
    };
    static const float3 shell[9] = {
        float3(-0.82, -0.38, 0.02), float3(-0.23, -0.87, 0.12), float3(0.36, -0.92, 0),
        float3(0.96, -0.38, 0.13), float3(0.96, 0.38, 0), float3(0.36, 0.92, 0.13),
        float3(-0.23, 0.87, 0), float3(-0.82, 0.38, 0.11), float3(-0.74, 0, 0.18)
    };
    uint index = ring[vertex];
    float shape = frac(variation * 17.19);
    float size = 5.4 + 6.5 * variation;
    float3 local;
    if (kind == GrassKind::Mote) {
        float3 side = normalize(abs(view.z) < 0.95 ? float3(-view.y, view.x, 0.0) : float3(0.0, view.z, -view.y));
        float2 point = stone[index].xy;
        color = float3(1.0, 0.95, 0.70);
        return (side * point.x + cross(view, side) * point.y) * (0.48 + 0.47 * variation);
    }
    float3 tint = color;
    if (kind == GrassKind::FallingLeaf) {
        local = broad < 0.25 ? pinna[index] : leaf[index];
        slope = 0.0;
        size *= 1.04;
        tint = lerp(color, float3(1.0, 0.74, 0.11), shape * shape * 0.57);
    }
    else if (kind == GrassKind::Leaf && broad < 0.5) {
        local = pinna[index];
        tint = lerp(float3(0.64, 0.34, 0.12), float3(0.96, 0.75, 0.33), shape);
    }
    else if (kind == GrassKind::Leaf) {
        local = leaf[index];
        local.y *= 0.69 + 0.52 * shape;
        tint = shape > 0.52 ? float3(0.52, 0.71, 0.23) : float3(0.86, 0.32 + 0.74 * shape, 0.09 + 0.08 * shape);
    }
    else if (kind == GrassKind::Chip) {
        local = bark[index];
        tint = float3(0.66, 0.43, 0.21);
    }
    else if (kind == GrassKind::Shell) {
        local = shell[vertex == 0u ? 8u : vertex == 11u ? 7u : index];
        float3 pigment = lerp(float3(0.98, 0.47, 0.25), float3(0.86, 0.86, 0.83), shape);
        color = pigment * (vertex == 0u ? 0.68 : local.z > 0.10 ? 0.38 : 1.17);
        size *= 0.88;
    }
    else {
        local = stone[index];
        local.y *= 0.68 + 0.36 * shape;
        local.x += (shape - 0.5) * local.y;
        local.z *= 0.63 + 0.64 * shape;
        tint = lerp(color, float3(0.42, 0.40, 0.38), 0.30 + 0.49 * shape);
        size *= 0.32 + 0.69 * shape * shape;
    }
    if (tilt.x != 0.0) {
        local.xz = tilt.y * local.xz + tilt.x * float2(local.z, -local.x);
    }
    float2 direction = axis * local.x + float2(-axis.y, axis.x) * local.y;
    if (kind != GrassKind::Shell) {
        float light = dot(direction, push.lightDirViewport.xy);
        color = lerp(color, tint, 0.77) * (vertex == 0u ? 1.13 : 0.60 + 0.32 * light);
    }
    float2 offset = direction * size;
    return float3(offset, dot(offset, slope) + size * (0.01 + local.z));
}

float3 Blossom(uint vertex, uint seed, GrassKind kind, float2 axis, float2 across, float3 stem, float height, float width, inout float3 color, inout float eye)
{
    float variation = 0.81 + 0.38 * frac(float(seed & 255u) * 0.078);
    bool plume = kind == GrassKind::SeedHead || kind == GrassKind::Cotton;
    if (vertex >= 20u) {
        bool lower = vertex < 23u;
        uint corner = vertex - (lower ? 20u : 23u);
        float leaf = min(15.0 * width, height * 0.38);
        float3 base = stem * (height * (lower ? 0.31 : 0.62));
        float2 leafAxis = lower ? axis : Direction(seed + 107u);
        color *= 0.81 + 0.23 * float(corner);
        if (corner == 2u) {
            return base + float3(leafAxis, 0.63) * leaf;
        }
        float span = plume ? 0.057 : 0.114;
        return base + (stem * 2.0 + float3(-leafAxis.y, leafAxis.x, 0.65) * 1.6) * (span * leaf * float(corner));
    }

    float3 top = stem * height;
    if (plume) {
        static const float2 spike[16] = {
            float2(0, 0), float2(0, 0.62), float2(-0.50, 0.39), float2(-0.27, 0.24),
            float2(-1, 0.23), float2(-0.70, 0.06), float2(-0.29, 0.02), float2(-0.94, -0.10),
            float2(-0.77, -0.25), float2(0, -0.46), float2(0.77, -0.27), float2(0.97, -0.11),
            float2(0.38, -0.01), float2(1, 0.13), float2(0.36, 0.14), float2(0.55, 0.31)
        };
        bool cotton = kind == GrassKind::Cotton;
        bool sage = !cotton && ((seed >> 8u) & 3u) == 0u;
        float2 point = spike[vertex - 4u];
        float span = point.x;
        if (sage) {
            color = lerp(float3(0.22, 0.32, 0.52), float3(0.61, 0.78, 1.0), saturate((abs(span) - 0.28) * 1.70));
            if (point.y > 0.41) {
                color = float3(0.47, 0.64, 0.30);
            }
        }
        else {
            span = 0.45 * span + sign(span) * (cotton ? 0.61 : 0.41);
            if (cotton) {
                span *= 1.05 - 1.45 * point.y * point.y;
            }
            color = lerp(float3(0.80, 0.56, 0.13), cotton ? float3(1.0, 1.0, 0.98) : float3(1.0, 0.95, 0.68), saturate(point.y + (cotton ? 0.94 : 0.50)));
        }
        float2 fold = across * span + axis * (0.70 * point.y) + float2(-axis.y, axis.x) * (0.56 * abs(span));
        float3 offset = float3(fold * (cotton ? 5.4 : sage ? 3.3 : 2.5), 0.0) + stem * point.y * (cotton ? 9.0 : 19.0);
        return top + offset * (variation * width);
    }

    // RGB paint, radius and cup depth for the five-petal rosettes.
    static const float4 petals[5] = {
        float4(1, 0.96, 0.29, 5.9), float4(1, 0.99, 0.94, 6.3), float4(0.68, 0.50, 1, 5.2), float4(1, 0.85, 0.05, 9), float4(1, 0.57, 0.73, 6)
    };
    static const float4 centers[5] = {
        float4(0.87, 0.45, 0.03, 0.54), float4(0.92, 0.76, 0.16, 0.39), float4(1, 0.91, 0.64, 0.47), float4(0.92, 0.49, 0.06, 0.06), float4(0.39, 0.08, 0.23, 0.80)
    };
    uint flower = uint(kind) - uint(GrassKind::GoldFlower);
    bool sunburst = kind == GrassKind::Sunburst;
    if (vertex == 4u) {
        eye = sunburst ? 2.24 : 0.0;
        color = centers[flower].rgb;
        return top;
    }
    uint corner = (vertex - 5u) % 3u;
    bool rounded = kind == GrassKind::Violet || kind == GrassKind::Mallow;
    float radius = corner == 0u ? (rounded ? 0.72 : 0.58) : (corner == 1u ? 1.0 : 0.95);
    uint angle = (vertex - 5u) * 17u;
    if (sunburst) {
        radius = (vertex & 1u) == 0u || vertex == 19u ? 1.0 : 0.78;
        eye = 2.24 - 7.64 * radius;
    }
    else {
        angle += corner == 0u ? 0u : corner == 1u ? -2u : 2u;
    }
    float2 rim = Direction(seed + angle) * radius;
    float cup = centers[flower].w * radius * (corner == 1u ? 0.89 : 1.0);
    cup += dot(rim, Direction(seed >> 7u) * 0.23 + axis * 0.32 - stem.xy * 0.53);
    color = petals[flower].rgb;
    if (sunburst) {
        color.g = lerp(0.37, 0.94, smoothstep(0.84, 1.11, variation));
        cup -= 0.31 * radius - (radius < 1.0 ? 0.03 : 0.0);
        color *= 0.33 + 0.67 * radius;
    }
    else if (corner == 0u) {
        color *= 0.84;
    }
    float size = petals[flower].w * variation * lerp(0.44, 1.0, smoothstep(11.0, 44.0, height));
    return top + float3(rim, cup) * (size * width);
}

float4 Apply_Min_Width_Floor(float4 clipCenter, float4 clipSide, float side, float minHalfPx)
{
    float4 clipPos = clipCenter + side * clipSide;
    if (abs(side) > 0.5 && minHalfPx > 0.0 && clipCenter.w > 1e-4 && clipPos.w > 1e-4) {
        float2 radius = (clipSide.xy - clipCenter.xy * (clipSide.w / clipCenter.w)) * push.lightDirViewport.zw;
        if (dot(radius, radius) < 1e-10) {
            radius = float2(1e-5, 0.0);
        }
        float scale = minHalfPx * clipPos.w * rsqrt(dot(radius, radius));
        clipPos.xy += side * radius * max(scale - 1.0, 0.0) / push.lightDirViewport.zw;
    }
    return clipPos;
}

// Break equal-depth ties independently of compaction order.
float4 Root_Depth(float4 clip, uint attr, uint blade)
{
    uint bits = (attr ^ blade) * 0x9e3779b9u;
    float bias = float(bits >> 24u) * 2.5e-6;
    clip.z = min(clip.z * (1.0 + bias), max(clip.w * 0.999999, clip.z));
    return clip;
}

float3 Air_Lighting(float3 position, float3 delta, out float exposure, out float sun, out float opening)
{
    float3 grid = (position - scene.origin.xyz) / max(scene.origin.w, 1.0) / float3(kProbeX, kProbeY, kProbeZ);
    float3 border = min(grid, 1.0 - grid);
    float inside = saturate(16.0 * min(border.x, min(border.y, border.z)));
    float sky = 1.0 - scene.eye.w;
    float visibility = float(Grass_Shadow(scene, sunStaticDepth, sunDynamicDepth, position));
    float cloud = float(Cloud_Visibility_H(scene, clouds, position));
    float power = cloud * sky * saturate(dot(scene.sun.rgb, float3(0.5, 0.9, 0.3)));
    sun = visibility * power;
    float bounce = scene.qualityParams.y > 0.0 ? max(0.0, probeLumaSH.SampleLevel(grid, 0).r) * inside : 0.0;
    float distance = max(length(delta), 1.0);
    float beam = 0.0;
    if (any(push.sunSpacing.rgb > 0.0) && inside > 0.0) {
        float2 shaft = shafts.SampleLevel(grid, 0).rg;
        float cone = smoothstep(0.08, 0.88, dot(delta, scene.direction.xyz) / distance);
        float lit = lerp(smoothstep(0.27, 0.73, shaft.r), visibility, scene.fogParams.z >= 3.0 ? 0.89 : 0.0);
        beam = power * inside * shaft.g * lit * cone * smoothstep(240.0, 1050.0, distance);
    }
    opening = smoothstep(0.0, 0.30, beam);
    exposure = saturate(0.74 * sun + 1.52 * bounce + opening);
    float3 light = 0.23 + 0.68 * scene.ambient.rgb + 0.8 * bounce + scene.sun.rgb * (0.23 + 0.67 * sun);
    return lerp(float3(0.09, 0.56, 0.56), light, push.fogColorMisc.w) + 1.35 * beam * push.sunSpacing.rgb;
}

GrassVaryings Air_Particle(uint vertex, uint index)
{
    float2 corner = float2((vertex & 1u) != 0u ? 1.0 : -1.0, vertex < 2u ? -1.0 : 1.0);
    float2 viewport = push.lightDirViewport.zw;
    float3 light;
    float4 color, clip;
    float hardness;
    uint dab = 0u;
    float2 offset = corner;
    float time = push.sunSpacing.w;
    float2 wind = push.fogColorMisc.xy;
    float span = push.fogColorMisc.z;
    float rain = push.lightDirViewport.y;
    float windPhase = Wind_Phase(time, rain);
    if (index < kGrassMotes) {
        AirKind kind = AirKind(int(push.lightDirViewport.x));
        uint bits = (index + 173u) * 0x7feb352du;
        bits = (bits ^ (bits >> 15u)) * 0x846ca68bu;
        bits ^= bits >> 16u;
        float4 seed = float4(uint4(bits, bits >> 8u, bits >> 16u, bits >> 24u) & 255u) * (1.0 / 256.0);
        bool soft = (bits & 7u) == 0u;
        bool local = index < kGrassMotes / 3;
        bool close = index >= kGrassMotes * 2 / 3;
        bool ash = local && kind == AirKind::Ash;
        bool sand = local && kind == AirKind::Sand;
        bool spores = local && kind == AirKind::Spores;
        float phase = time * (0.42 + seed.w * 0.53) + seed.w * 295.0;
        float flow = sand ? 142.0 : ash ? 60.0 : local ? 42.0 : 14.0;
        float3 drift = float3(wind * flow, ash ? 85.0 : local ? 17.0 : -7.0) * (time * (0.4 + seed.w));
        drift += float3(16.0 * sin(phase), 12.0 * cos(phase), 17.0 * cos(phase * 1.3));

        // Wrap whole periods at field seams. Hide the recycled edges of the volume.
        float3 period = float3(span, span, 1024.0);
        if (close) {
            period *= 0.5;
        }
        float3 cell = frac(seed.xyz + (drift - push.eyeWidth.xyz) / period + 0.5) - 0.5;
        float3 delta = cell * period;
        delta.xy += Air_Drift((push.eyeWidth.xy + delta.xy) / span, wind, windPhase) * (local ? 28.0 : 15.0);
        float fade = saturate(2.8 - 11.2 * max(dot(cell.xy, cell.xy), cell.z * cell.z));
        fade *= saturate((dot(delta, delta) - 19600.0) / 70000.0);
        float alpha = fade * (0.33 + 0.24 * sin(phase * 1.7)) * (1.0 - 0.88 * rain);
        float3 position = push.eyeWidth.xyz + delta;
        clip = mul(push.viewProj, float4(position, 1.0));
        if (alpha <= 0.0 || any(abs(clip.xy) > 1.03 * clip.w)) {
            GrassVaryings hidden = (GrassVaryings)0;
            hidden.position = float4(0, 0, 0, 1);
            return hidden;
        }

        float exposure, sun, opening;
        light = Air_Lighting(position, delta, exposure, sun, opening);
        float sky = 1.0 - scene.eye.w;
        float rank = frac(float(index) * 0.618034);
        float density = 0.57 - 0.20 * sky + 0.42 * exposure + 0.30 * opening;
        float focus = ash || spores || soft ? 0.0 : opening * smoothstep(0.38, 0.90, rank);
        alpha *= smoothstep(rank - 0.18, rank + 0.18, ash || spores ? 0.82 + 0.18 * exposure : density);
        alpha *= 0.70 - 0.05 * sun + 0.46 * exposure + 0.20 * opening + 0.62 * focus;
        float depth = max(0.0, clip.w);
        float size = (0.55 + 1.05 * seed.w) * push.eyeWidth.w;
        // Preserve angular size until the particle becomes subpixel.
        float projected = soft ? clamp(3.2 * size, 0.0044 * depth, 0.013 * depth)
                               : clamp(size, 0.0030 * depth, 0.0045 * depth);
        float scale = float((bits ^ (bits >> 11u)) & 255u) / 255.0;
        offset *= max(projected * (0.67 + scale * scale), depth / viewport.y) * lerp(1.24, 0.94, exposure);
        hardness = soft ? 0.12 * exposure : 0.10 + 0.39 * exposure + 0.11 * focus;
        color = float4(1.0, 0.91, 0.63, saturate(alpha) * (soft ? 0.29 : 1.0));
        if (ash) {
            color.rgb = float3(1.0, 0.24, 0.032);
            light += 1.35;
        }
        else if (spores) {
            color.rgb = float3(0.48, 0.91, 1.0);
            light += 0.55;
            offset *= 1.4;
        }
        else if (kind == AirKind::Snow || rain > 0.0) {
            color.rgb = float3(0.78, 0.91, 1.0);
        }
        else if (sand) {
            color.rgb = float3(1.0, 0.73, 0.41);
        }
        if (!spores && kind != AirKind::Snow) {
            float angle = phase * 0.21 + seed.y * 6.28;
            float2 axis = float2(cos(angle), sin(angle));
            if (ash || sand) {
                float2 velocity = mul((float3x3)push.viewProj, float3(wind * flow, ash ? 85.0 : 17.0)).xy;
                velocity.x *= viewport.x / viewport.y;
                axis = Safe_Normal(float3(velocity + axis * 6.0, 0.0)).xy;
            }
            offset = (offset.x * axis + offset.y * float2(-axis.y, axis.x)) * (soft ? 1.38 : 1.92);
            dab = ash ? 3u : sand ? 1u : (bits >> 5) & 3u;
            // Negative hardness selects a brush imprint. Leave a soft wash on unfocused motes.
            hardness = soft ? -0.04 : -0.34 - 0.54 * exposure - 0.12 * focus;
        }
        float luma = dot(color.rgb, kLuma709);
        color.rgb = lerp(luma.xxx, color.rgb, lerp(spores || ash ? 0.82 : 0.46, 1.0, exposure));
    }
    else {
        VisibleGrassGpu piece = visibleGrass[index - kGrassMotes];
        color = asfloat(piece.geomPacked);
        float4 shape = asfloat(piece.lightPacked);
        float2 axis = float2(cos(shape.x), sin(shape.x));
        dab = uint(max(-shape.z, 0.0));
        hardness = shape.z + float(dab);
        float3 position = piece.posHeight.xyz;
        if (shape.w > 0.0) {
            position.xy += Air_Drift(position.xy / span, wind, windPhase) * shape.w;
        }
        clip = mul(push.viewProj, float4(position, 1.0));
        float2 extent = max(piece.posHeight.w * push.eyeWidth.w * float2(1.0, shape.y), 1.05 * clip.w / viewport.y);
        offset = corner.x * extent.x * axis + corner.y * extent.y * float2(-axis.y, axis.x);
        float sun = float(Grass_Shadow(scene, sunStaticDepth, sunDynamicDepth, position) * Cloud_Visibility_H(scene, clouds, position));
        light = 0.28 + (0.18 + 0.43 * sun) * scene.sun.rgb + 0.54 * scene.ambient.rgb;
    }
    if (hardness < 0.0) {
        corner = (float2(dab, 3.0) + 0.5 + 0.49 * corner) * 0.25;
    }
    clip.xy += offset * float2(viewport.y / viewport.x, 1.0);
    float3 lit = color.rgb * light;
    GrassVaryings particle;
    particle.position = clip;
    particle.litEdge = float4(kHdrTarget ? lit : float3(Linear_To_Srgb_H(hfloat3(lit))), color.a);
    particle.sheen = float3(corner, hardness);
    return particle;
}

struct DrawRoot {
    float3 position;
    float height;
    uint attr;
    float2 lean;
    float push;
    float flutter;
    float widthScale;
    float2 slope;
    float coc;
    float fade;
    float fog;
    float3 view;
    float distance;
    float lod;
    float overhead;
    float variation;
    float breadth;
    hfloat3 lightA; // Blade root or direct light
    hfloat3 lightB; // Blade tip or indirect light
    hfloat specular;
    float3 turf;
};

DrawRoot Decode_Root(VisibleGrassGpu instance)
{
    DrawRoot root;
    root.position = instance.posHeight.xyz;
    root.height = instance.posHeight.w;
    root.attr = instance.geomPacked.x;
    root.lean = float2(Unpack_Half2(instance.geomPacked.y));
    float2 bend = float2(Unpack_Half2(instance.geomPacked.z));
    root.push = bend.x;
    root.flutter = kBucket == kDistantBlades ? 0.0 : bend.y;
    root.widthScale = kBucket == kDistantBlades ? bend.y : 1.0;
    uint packed = instance.geomPacked.w;
    root.slope = Ground_Slope(packed);
    root.coc = float((packed >> 16u) & 255u) * (1.0 / 255.0);

    float3 eye = push.eyeWidth.xyz - root.position;
    root.distance = length(eye);
    root.view = eye / max(root.distance, 1.0);
    root.lod = length(eye * float3(1.0, 1.0, kGrassLodHeight));
    root.overhead = smoothstep(0.38, 0.96, root.view.z);
    root.variation = float(root.attr & 255u) * (1.0 / 255.0);
    root.breadth = float((root.attr >> kGrassBreadthShift) & 15u) * (1.0 / 15.0);

    hfloat2 middle = Unpack_Half2(instance.lightPacked.y);
    root.lightA = hfloat3(Unpack_Half2(instance.lightPacked.x), middle.x);
    root.lightB = hfloat3(middle.y, Unpack_Half2(instance.lightPacked.z));
    uint last = instance.lightPacked.w;
    if (kStalks || kGround) {
        root.specular = hfloat(bend.y);
        root.fade = float(packed >> 24u) * (1.0 / 255.0);
        root.turf = float3((last >> uint3(0u, 8u, 16u)) & 255u) * (1.0 / 255.0);
        root.fog = float(last >> 24u) * (1.0 / 255.0);
    }
    else {
        hfloat2 specFade = Unpack_Half2(last);
        root.specular = specFade.x;
        root.fade = float(specFade.y);
        root.turf = 0.0;
        root.fog = float(packed >> 24u) * (1.0 / 255.0);
    }
    return root;
}

float3 Stem_Direction(float2 bend, float pushZ)
{
    return float3(bend, 1.0 - pushZ * 0.82) * rsqrt(1.0 + dot(bend, bend));
}

float3 Ground_Cover(uint vertex, DrawRoot root, GrassKind kind, float2 axis, float width, inout float3 color, out float t, out float ridge)
{
    ridge = 0.0;
    float2 other = float2(-axis.y, axis.x);
    bool cap = kind == GrassKind::Waxcap;
    bool sprout = cap || kind == GrassKind::Sorrel;
    bool stem = vertex < 3u;
    uint blade = stem ? 0u : (vertex - 3u) / 3u;
    uint corner = stem ? 0u : (vertex - 3u) % 3u;
    float2 outward = blade == 0u ? axis : (blade == 1u ? other : -other) * 0.866 - axis * 0.50;
    float2 bend = (cap ? 0.24 : 1.0) * root.lean + (sprout ? 0.0 : 0.68 + 0.36 * root.breadth) * (stem ? -axis : outward);
    float3 stemDir = Stem_Direction(bend, root.push);
    float side = float(corner) - 1.0;
    float3 offset;
    if (sprout) {
        t = stem && vertex != 0u ? 0.0 : 1.0;
        offset = stemDir * (root.height * t);
        if (t == 0.0) {
            float halfWidth = cap ? root.height * 0.078 : width * 0.33;
            offset.xy += Blade_Width(root.view, bend) * (vertex == 1u ? -halfWidth : halfWidth);
        }
        else if (!stem && cap) {
            float2 rim = Direction(root.attr + (blade * 2u + corner) % 6u * 43u);
            offset += float3(rim * (0.39 + 0.20 * root.breadth), -0.27 + 0.10 * dot(axis, rim)) * root.height;
        }
        else if (!stem) {
            float2 wing = float2(-outward.y, outward.x);
            offset += float3(outward * (0.71 + 0.26 * abs(side)) + wing * (0.60 * side), 0.15 + 0.18 * abs(side)) * (5.6 + 1.8 * root.variation) * width;
        }
        if (cap) {
            color = stem ? (vertex == 0u ? float3(1.0, 0.77, 0.32) : float3(0.80, 0.52, 0.28)) : float3(0.92, 0.07 + 0.28 * root.breadth, 0.04);
        }
        else {
            color = lerp(color, float3(0.39, 0.64, 0.19), 0.40) * (stem ? 0.61 : 1.06 + side * 0.16);
        }
    }
    else {
        t = stem ? (vertex == 2u ? 1.0 : 0.0) : 1.0 - 0.69 * abs(side);
        float span = stem ? (vertex == 1u ? 1.8 : 0.0) : side;
        float taper = min(1.0, 0.24 + 0.018 * root.height + 0.45 * smoothstep(float(kGrassNear), float(kGrassMiddle), root.lod));
        float spread = (1.65 + 0.89 * root.breadth + 1.07 * root.overhead) * width * taper;
        offset = stemDir * (root.height * t);
        offset.xy += Blade_Width(root.view, bend) * (span * spread);
        color *= lerp(0.68, 1.22, t);
        ridge = span;
    }
    offset.z -= min(1.0, root.height * 0.09);
    return offset;
}

GrassVaryings Detail_Vertex(uint vertex, DrawRoot root)
{
    GrassKind kind = Grass_Kind(root.attr);
    float3 color = root.turf;
    float2 axis = Direction(root.attr);
    float width = push.eyeWidth.w * (kStalks ? sqrt(root.fade) : root.fade);
    float t = 0.0;
    float ridge = 0.0;
    float vDiffuse = 1.0;
    float eye = 0.0;
    float4 clipPos;

    if (kStalks) {
        color = lerp(color, float3(0.16, 0.38, 0.12), 0.67);
        float2 across = Blade_Width(root.view, root.lean);
        float3 stem = Stem_Direction(root.lean, root.push);
        t = vertex < 2u ? 0.0 : 1.0;
        if (vertex < 4u) {
            float side = (vertex & 1u) == 0u ? -1.0 : 1.0;
            float3 center = root.position + stem * (root.height * t) - float3(0.0, 0.0, 2.0);
            float3 sideVec = float3(across * (width * lerp(0.58, 0.27, t)), 0.0);
            float minHalfPx = (0.49 - 0.21 * t + 0.37 * root.coc) * smoothstep(0.0, 0.30, root.fade);
            clipPos = Apply_Min_Width_Floor(mul(push.viewProj, float4(center, 1.0)), mul(push.viewProj, float4(sideVec, 0.0)), side, minHalfPx);
            vDiffuse = lerp(0.64, 0.97, t);
        }
        else {
            float3 disp = Blossom(vertex, root.attr, kind, axis, across, stem, root.height, width, color, eye);
            vDiffuse = vertex < 20u ? 1.13 : 0.91;
            disp.z -= 2.0;
            clipPos = mul(push.viewProj, float4(root.position + disp, 1.0));
        }
        color = lerp(root.turf, color, root.fade);
        eye *= root.fade;
    }
    else if (kind >= GrassKind::Leaf) {
        float3 offset = Debris(vertex, kind, axis, root.slope, root.lean, root.variation, root.breadth, root.view, color);
        clipPos = mul(push.viewProj, float4(root.position + offset * root.fade, 1.0));
    }
    else {
        float3 offset = Ground_Cover(vertex, root, kind, axis, width, color, t, ridge);
        vDiffuse = lerp(0.77, 1.10, t);
        clipPos = mul(push.viewProj, float4(root.position + offset, 1.0));
    }
    hfloat3 albedo = Srgb_To_Linear_H(hfloat3(saturate(color)));
    hfloat3 litLin = albedo * (root.lightB + root.lightA * hfloat(vDiffuse)) * hfloat(1.0 + 0.11 * ridge);
    float3 finalColor;
    if (kHdrTarget) {
        finalColor = Blend_Fog_Hdr_Lin(float3(max(litLin, kBlack)), hfloat3(push.fogColorMisc.rgb), root.fog);
    }
    else {
        finalColor = lerp(float3(Linear_To_Srgb_H(Tone_Neutral_Soft_H(litLin))), push.fogColorMisc.rgb, root.fog);
    }
    hfloat3 specRgb = hfloat3(push.sunSpacing.rgb) * (hfloat3(float3(0.78, 0.78, 0.71)) + albedo * hfloat(0.35));
    GrassVaryings output;
    output.position = Root_Depth(clipPos, root.attr, 19u);
    output.litEdge = float4(finalColor + float3(specRgb * root.specular * hfloat(t * root.fade * 0.74)), eye);
    output.sheen = 0.0;
    return output;
}

GrassVaryings Blade_Vertex(uint vertex, DrawRoot root)
{
    uint blade = kBucket == kDistantBlades ? 0u : vertex >> 3u;
    uint corner = vertex & 7u;

    // Taper the outgoing blade before changing topology.
    float seed = frac(root.variation * 27.3 + float(blade) * 0.618);
    float scale = 1.0;
    if (kBucket == kNearBlades && blade >= 2u) {
        scale = 1.0 - smoothstep(270.0 + 150.0 * seed, float(kGrassNear) - 125.0 * (1.0 - seed), root.lod);
    }
    else if (kBucket == kMiddleBlades && blade == 1u) {
        scale = 1.0 - smoothstep(float(kGrassNear) + 80.0 * seed, float(kGrassMiddle) - 163.0 * (1.0 - seed), root.lod);
    }

    bool diamond = kBucket == kNearBlades && blade < 2u;
    float flex = 0.0;
    float t = corner < 4u ? 0.0 : 1.0;
    float side = t == 1.0 ? 0.0 : float(corner & 1u) * 2.0 - 1.0;
    if (diamond) {
        flex = 1.0 - smoothstep(350.0, float(kGrassNear), root.lod);
        t = corner == 0u ? 0.0 : corner == 3u ? 1.0 : flex * (0.26 + 0.16 * seed);
        side = corner == 1u ? -1.0 : corner == 2u ? 1.0 : 0.0;
    }
    float2 outward = Direction(root.attr + blade * 103u);
    float2 axis = float2(-outward.y, outward.x);
    float middle = kBucket == kDistantBlades ? 1.0 : smoothstep(485.0, float(kGrassMiddle), root.lod);
    float farFactor = smoothstep(1.0, 1.4, root.widthScale);

    float lower = kBucket == kNearBlades && blade > 1u ? 1.0 : 0.0;
    float spread = 0.09 + 0.23 * seed + 0.085 * root.breadth + 0.18 * lower + 0.61 * root.overhead;
    float2 bend = root.lean + outward * spread;
    float2 across = Blade_Width(root.view, bend);
    float align = dot(across, axis);
    float facing = clamp(align * 4.0, -1.0, 1.0);
    float edgeOn = 1.0 - abs(align);
    float2 direction = lerp(across, axis * facing, (0.25 - t * 0.19 * flex) * (1.0 - middle));
    float width = push.eyeWidth.w * root.fade * scale * (1.0 + 0.60 * (1.0 - flex) * (1.0 - middle) * (1.0 - lower));
    float taper = min(1.0, 0.17 + 0.020 * root.height + 0.15 * middle);
    float profile = lerp(0.80 + 0.20 * taper, 1.0, middle);
    float breadth = (2.23 + 1.30 * seed + 0.64 * root.breadth + 0.37 * lower + middle * 3.30) * (1.0 + 0.32 * edgeOn);
    breadth *= root.widthScale * lerp(1.0, push.sunSpacing.w, farFactor);
    if (diamond) {
        profile = lerp(profile, 1.04 + 0.48 * root.breadth, flex);
    }
    float halfW = breadth * width * taper * profile * (1.0 + root.overhead * 0.48);

    float cosine = rsqrt(1.0 + dot(bend, bend));
    float arc = t * (1.0 - t) * flex * (0.75 + 0.53 * root.breadth);
    float rise = t + arc * (1.0 - cosine);
    float curve = t - arc * cosine;
    float h = root.height * (0.91 + seed * 0.40 - lower * 0.08 + 0.18 * farFactor + 0.11 * (root.widthScale - 1.0));
    h *= smoothstep(0.0, 0.18, scale * root.fade) * cosine * (0.82 + 0.18 * cosine);
    float2 base = outward * (7.0 + 9.0 * seed + 4.0 * lower) * taper;
    float2 tipBend = bend + axis * ((root.flutter * (0.09 + seed * 0.18) * (1.0 - middle) + (root.breadth - 0.5) * 0.20) * (1.0 - (1.0 - t) * flex));

    float3 centerDisp = float3(base + tipBend * (h * curve), dot(root.slope, base) + rise * h * (1.0 - root.push * 0.78) - 2.0);
    if (kBucket != kNearBlades) {
        float minHalfPx = (lerp(0.75, 1.20, farFactor) * root.widthScale + 0.90 * root.coc) * saturate(1.8 * scale * root.fade);
        halfW = max(halfW, minHalfPx * middle * root.distance * push.fogColorMisc.w);
    }
    float2 offset = direction * (side * halfW);
    float4 clipPos = mul(push.viewProj, float4(root.position + centerDisp + float3(offset, dot(root.slope, offset)), 1.0));

    float fogKeep = (1.0 - root.fog) * (1.0 - root.fog) * root.fade;
    // Shift the glint to the sun-facing edge, tapering towards the tip.
    float facingSun = dot(across, push.lightDirViewport.xy) + (0.18 + 0.22 * seed) * align;
    float edge = side * clamp(6.0 * facingSun, -1.0, 1.0);
    float rim = 0.85 * t + edge * (1.0 - t) * (1.0 + 0.73 * t * flex);
    hfloat3 lit = lerp(root.lightA, root.lightB, hfloat(t * (0.60 + 0.40 * scale * root.fade)));
    lit += hfloat(fogKeep) * (lit * hfloat(0.085 * (seed - 0.5)) + root.lightA * hfloat((0.12 * edge - 0.44 * (1.0 - taper)) * (1.0 - t)));
    hfloat3 sheen = hfloat3(push.sunSpacing.rgb) * (hfloat3(float3(0.72, 0.68, 0.59)) + saturate(root.lightB) * hfloat(0.47));
    GrassVaryings output;
    output.position = Root_Depth(clipPos, root.attr, blade * 53u);
    output.litEdge = float4(float3(lit), rim);
    output.sheen = float3(sheen * root.specular * hfloat((0.25 + 0.75 * t) * scale * root.fade));
    return output;
}

[shader("vertex")]
GrassVaryings vs_main(uint vertex : SV_VulkanVertexID, uint instanceId : SV_VulkanInstanceID)
{
    if (kBucket == kGrassAir) {
        return Air_Particle(vertex, instanceId);
    }
    uint vertexId = vertex % kGrassVertexStride;
    DrawRoot root = Decode_Root(visibleGrass[vertex / kGrassVertexStride + instanceId]);
    if (kStalks || kGround) {
        return Detail_Vertex(vertexId, root);
    }
    return Blade_Vertex(vertexId, root);
}

[shader("fragment")]
[earlydepthstencil]
float4 fs_main(GrassVaryings input) : SV_Target0
{
    if (kBucket == kGrassAir) {
        float2 uv = input.sheen.xy;
        if (input.sheen.z < 0.0) {
            float2 p = frac(4.0 * uv) * 2.0 - 1.0;
            float wash = saturate(1.0 - dot(p, p));
            float dab = brush.SampleBias(uv, -0.3).g;
            float ink = lerp(0.72 * wash, 1.24 * dab, saturate(0.63 - input.sheen.z)) * wash;
            float weight = lerp(ink, smoothstep(0.04, 0.65, ink), -input.sheen.z);
            return float4(input.litEdge.rgb, input.litEdge.a * weight);
        }
        if (input.sheen.z > 0.95) {
            float spine = uv.x + 0.34 * (uv.y * uv.y - 0.5);
            float edge = saturate(5.0 * (0.92 - abs(spine) - abs(uv.y + 0.12) * 0.93));
            return float4(input.litEdge.rgb * (spine < 0.0 ? 0.71 : 1.21), input.litEdge.a * edge);
        }
        float r = dot(uv, uv);
        float falloff = saturate((1.0 - r) / max(1.0 - input.sheen.z, 0.02));
        return float4(input.litEdge.rgb, input.litEdge.a * falloff * falloff);
    }
    if (kGround) {
        return float4(input.litEdge.xyz, 1.0);
    }
    if (kStalks) {
        return float4(input.litEdge.xyz * (1.0 - 0.90 * saturate(input.litEdge.w)), 1.0);
    }
    hfloat edge = saturate(hfloat(input.litEdge.w) * hfloat(2.47) - hfloat(1.19));
    hfloat3 color = hfloat3(input.litEdge.rgb) + hfloat3(input.sheen) * (hfloat(0.019) + hfloat(1.64) * edge * edge);
    return float4(float3(color), 1.0);
}
