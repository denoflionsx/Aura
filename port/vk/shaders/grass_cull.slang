// Cull and light roots, then compact by mesh.
#include "lighting_common.slang"
#include "grass_common.slang"
#include "dof_common.slang"

struct DrawIndexedIndirectCmd {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

[[vk::binding(0, 0)]] ConstantBuffer<LightingHeader> scene;
[[vk::binding(1, 0)]] StructuredBuffer<LightingDynamic> dyn;
[[vk::binding(2, 0)]] ConstantBuffer<GrassCullParams> cull;
[[vk::binding(3, 0)]] StructuredBuffer<GrassRootGpu> grassRoots;
[[vk::binding(4, 0)]] StructuredBuffer<VisibleGroupGpu> visibleGroups;
[[vk::binding(5, 0)]] RWStructuredBuffer<VisibleGrassGpu> visibleGrass;
[[vk::binding(6, 0)]] RWStructuredBuffer<DrawIndexedIndirectCmd> indirect;
[[vk::binding(8, 0)]] Sampler2DShadow sunStaticDepth;
[[vk::binding(9, 0)]] Sampler2DShadow sunDynamicDepth;
[[vk::binding(10, 0)]] Sampler3D probeLumaSH;
[[vk::binding(11, 0)]] Sampler3D probeChromaZ;
[[vk::binding(12, 0)]] Sampler3D probeAO;
[[vk::binding(13, 0)]] Sampler2D clouds;
[[vk::binding(14, 0)]] Sampler2D celRampLut;

float4 Gust(float2 position)
{
    float2 uv = position * cull.misc.y;
    float4 wind = windField.SampleLevel(uv - cull.wind.x * cull.flow.xy, 0.0);
    float4 ripple = windField.SampleLevel(uv * 2.0 - cull.flow.zw, 0.0);
    return (lerp(wind, ripple, float4(0.18, 0.42, 0.77, 0.24)) * 2.0 - 1.0) * cull.wind.w;
}

float4 Contact_Push(float3 root, uint contactsMask)
{
    float4 push = 0.0; // XY scatter, Z flattening, W leaf lift
    for (uint mask = contactsMask; mask != 0u; mask &= mask - 1u) {
        uint index = firstbitlow(mask);
        float4 contact = dyn[0].grassContacts[index];
        float3 delta = root - contact.xyz;
        float d = dot(delta, delta) / max(contact.w * contact.w, 1.0);
        if (d < 1.0) {
            float strength = dyn[0].grassStrength[index];
            float overlap = 1.0 - smoothstep(0.05, 1.0, d);
            float amount = strength * overlap;
            push.w = max(push.w, overlap * Leaf_Lift(strength));
            push.xy += delta.xy * rsqrt(max(dot(delta.xy, delta.xy), 36.0)) * amount;
            push.z = max(push.z, amount);
        }
    }
    push.xy *= rsqrt(max(1.0, dot(push.xy, push.xy)));
    return push;
}

float3 Part_Grass(float3 root, float height, float distance, uint contactsMask)
{
    float3 push = Contact_Push(root, contactsMask).xyz;
    if (distance >= float(kGrassGroundEnd) || cull.player.w <= 0.0) {
        return push;
    }
    float3 target = cull.player.xyz + float3(0.0, 0.0, 16.0);
    float3 ray = scene.eye.xyz - target;
    float along = saturate(dot(root.xy - target.xy, ray.xy) / max(dot(ray.xy, ray.xy), 1.0));
    float3 offset = root - (target + along * ray);
    float overlap = smoothstep(-15.0, 30.0, offset.z + height) * (1.0 - smoothstep(20.0, 65.0, offset.z));
    float elevation = ray.z * rsqrt(max(dot(ray, ray), 1.0));
    float clearance = overlap * (1.0 - smoothstep(15.0, 58.0, length(offset.xy)));
    clearance *= (1.0 - smoothstep(0.65, 0.98, elevation)) * (1.0 - smoothstep(float(kGrassNear), float(kGrassGroundEnd), distance));
    push.xy += offset.xy * rsqrt(max(dot(offset.xy, offset.xy), 64.0)) * clearance;
    push.z = max(push.z, clearance);
    return push;
}

hfloat3 Local_Lights_CS_H(bool active, float3 position, float3 normal)
{
    hfloat3 total = kBlack;
    uint count = uint(scene.ambient.w);
    if (count == 0u) {
        return total;
    }
    uint3 slice = Light_Slices(scene, position);
    for (uint word = 0u; word * 32u < count; ++word) {
        uint bits = active ? Light_Mask(dyn, slice, word) : 0u;
        uint wave_bits = Wave_Union(bits);
        while (wave_bits != 0u) {
            uint bit_idx = firstbitlow(wave_bits);
            wave_bits &= wave_bits - 1u;
            uint index = word * 32u + bit_idx;
            LightGpu light = dyn[0].lights[index];
            if ((bits & (1u << bit_idx)) != 0u) {
                total += Evaluate_Local_Light_H(light, position, normal, true, hfloat(1.0), true, false);
            }
        }
    }
    return total;
}

struct CulledRoot {
    float3 position;
    float3 shadePosition;
    float3 normal;
    uint colorHeight;
    uint attr;
    uint normSlope;
    uint bucket;
    float height;
    float lod;
    float width;
    float range;
    float fieldDistance;
    hfloat2 lean;
    hfloat push;
    hfloat3 noise; // Gust X, Z, W
    hfloat fade;
    hfloat coc;
    hfloat ps2Fog;
};

GrassRootGpu Load_Root(VisibleGroupGpu group, uint lane)
{
    if ((group.countFlags & kGrassLeaves) == 0u) {
        return grassRoots[group.rootOffset + lane];
    }
    GrassRootGpu root;
    uint4 leaf = cull.leaves[lane];
    root.xy = asfloat(leaf.xy);
    root.z = asfloat(leaf.z);
    root.colorHeight = 0x18499794u;
    root.attr = (leaf.w >> 17u) | (12u << kGrassBreadthShift) | (uint(GrassKind::Leaf) << kGrassKindShift);
    root.normSlope = leaf.w & 0xffffu;
    return root;
}

// Share the projected width of retiring blades among the survivors.
float Thin_Blades(uint attr, float lod, out float width)
{
    uint cell = (attr >> kGrassCellShift) & 3u;
    float phase = float((attr >> 8u) & 127u);
    float first = saturate((lod + phase - kGrassThinStart) / (kGrassThinEnd - kGrassThinStart));
    first *= first;
    float staggered = lod + 12.0 * phase;
    float second = smoothstep(4800.0, kGrassSparseEnd, staggered);
    float last = smoothstep(kGrassSparseEnd, kGrassDistantEnd, staggered);
    float retire = !Grass_Middle_Cell(cell) ? first : cell == 3u ? second : last * float(attr & 1u);
    width = 1.0 + 0.40 * first + 0.95 * second + last;
    return 1.0 - retire;
}

float Detail_Fade(GrassKind kind, uint attr, float height, float distance, float lod)
{
    float size = float(attr & 255u) / 255.0;
    if (Grass_Stalk(kind)) {
        float scale = smoothstep(11.0, 47.0, height);
        float end = lerp(2270.0, float(kGrassDetailEnd), scale) * (0.87 + 0.13 * size);
        return 1.0 - smoothstep(0.53 * end, end, distance);
    }
    if (kind == GrassKind::FallingLeaf) {
        return 1.0 - smoothstep(1900.0, float(kGrassDetailEnd), distance);
    }
    if (Grass_Litter(kind)) {
        return 1.0 - smoothstep(1000.0 + size * 640.0, float(kGrassDetailEnd) * (0.58 + 0.42 * size), distance);
    }
    float end = float(kGrassGroundEnd) * (0.78 + 0.22 * size);
    return 1.0 - smoothstep(0.52 * end, end, lod);
}

float Move_Litter(GrassKind kind, uint attr, uint normSlope, uint contactsMask, inout float3 pos, inout float fade)
{
    if (kind >= GrassKind::Mote) {
        float seed = float(attr & 32767u) / 32768.0;
        float drift = frac(cull.wind.x * (1.7 + seed) + frac(seed * 127.3));
        bool leaf = kind == GrassKind::FallingLeaf;
        float flutter = (drift * (leaf ? 3.0 : 2.0) + seed) * 6.2831853;
        float2 spin = float2(cos(flutter), sin(flutter));
        float2 glide = leaf ? Direction(attr) : float2(-cull.flow.y, cull.flow.x);
        float2 breeze = cull.flow.xy * min(cull.wind.w, 1.0);
        float2 travel = breeze * ((drift - 0.5) * (leaf ? 238.0 : 100.0)) + glide * (spin.y * 32.0);
        travel += Air_Drift((pos.xy + travel) * cull.misc.y, breeze, cull.wind.x) * (leaf ? 48.0 : 22.0);
        pos.xy += travel;
        float canopy = ((attr >> kGrassBreadthShift) & 15u) < 4u ? 358.0 : 530.0;
        pos.z += leaf ? (1.0 - Leaf_Fall(drift, spin.y, spin.x)) * (canopy + 144.0 * seed) : 66.0 + 168.0 * drift + 12.0 * spin.x;
        pos.z += max(0.0, dot(travel, Ground_Slope(normSlope)));
        fade *= smoothstep(0.0, 0.14, min(drift, 1.0 - drift)) * smoothstep(140.0, 290.0, length(scene.eye.xyz - pos));
        fade *= leaf ? 1.0 : 1.0 - cull.misc.z;
        return leaf ? 0.93 * spin.x : 0.0;
    }
    if (kind == GrassKind::Leaf && contactsMask != 0u) {
        float4 contact = Contact_Push(pos, contactsMask);
        float size = float(attr & 255u) / 255.0;
        float2 scatter = contact.xy * (12.0 + 16.0 * size);
        float lift = contact.w * (1.0 - 0.78 * cull.misc.z);
        pos += float3(scatter, dot(scatter, Ground_Slope(normSlope)) + lift * (12.0 + 18.0 * size));
        return lift * ((attr & 256u) != 0u ? 0.92 : -0.92);
    }
    return 0.0;
}

float Root_Height(uint colorHeight)
{
    return float(colorHeight >> 24u) * 0.5;
}

void Bend_Plant(inout CulledRoot root, float distance, uint contactsMask)
{
    float3 pos = root.position;
    uint attr = root.attr;
    float4 noise = (cull.wind.w > 0.0) ? Gust(pos.xy) : float4(0.0, 0.0, 0.0, 0.0);
    float3 push = (contactsMask != 0u || distance < float(kGrassGroundEnd))
        ? Part_Grass(pos, root.height, distance, contactsMask)
        : float3(0.0, 0.0, 0.0);
    float meadow = smoothstep(13.0, 56.0, Root_Height(root.colorHeight));
    float broad = float((attr >> kGrassBreadthShift) & 15u) * (1.0 / 15.0);
    float2 clumpDir = Direction(attr >> 7u);
    float gust = cull.wind.w + 1.18 * noise.x + 0.53 * noise.w;
    float2 side = float2(-cull.flow.y, cull.flow.x);
    float2 windVec = cull.flow.xy * (0.525 * gust) + side * (0.41 * noise.y);
    float2 lean = windVec * (0.46 + 0.39 * meadow + 0.31 * broad) + clumpDir * 0.12 + push.xy;
    lean += root.normal.xy * (0.21 * meadow);
    if (Grass_Stalk(Grass_Kind(attr))) {
        lean += Direction(attr) * (0.10 + 0.14 * noise.z);
    }
    root.lean = hfloat2(clamp(lean, -32.0, 32.0));
    root.push = hfloat(push.z);
    root.noise = hfloat3(noise.xzw);
    root.shadePosition += float3(lean * (root.height * 0.35), root.height * 0.45);
}

bool Cull_Root(VisibleGroupGpu group, uint lane, out CulledRoot root)
{
    root = (CulledRoot)0;
    if (lane >= (group.countFlags & 255u)) {
        return false;
    }
    GrassRootGpu r = Load_Root(group, lane);
    float3 pos = float3(r.xy, r.z);
    pos.xy += float2(Unpack_Half2(group.offsetMeters)) * 100.0;
    GrassKind kind = Grass_Kind(r.attr);
    float length_cm = Root_Height(r.colorHeight);
    float3 eyeVec = scene.eye.xyz - pos;
    float distance = length(eyeVec);
    root.fieldDistance = length(pos.xy - scene.field.xy);
    root.range = max(distance * cull.wind.y, root.fieldDistance * scene.field.w);
    float lod = length(eyeVec * float3(1.0, 1.0, kGrassLodHeight));
    float fade = sqrt(saturate(group.tintFade.w)) * (1.0 - smoothstep(0.70, 1.0, root.range));
    float thin = 1.0;
    float leafTilt = 0.0;
    if (kind == GrassKind::Blade) {
        root.bucket = lod < kGrassNear ? kNearBlades : lod < kGrassMiddle ? kMiddleBlades : kDistantBlades;
        if (root.bucket == kDistantBlades) {
            thin = Thin_Blades(r.attr, lod, root.width);
        }
    }
    else {
        root.bucket = Grass_Stalk(kind) ? kStalkMesh : kGroundMesh;
        fade *= Detail_Fade(kind, r.attr, length_cm, distance, lod);
        if (kind >= GrassKind::Leaf && fade > 0.0) {
            leafTilt = Move_Litter(kind, r.attr, r.normSlope, group.contactsMask, pos, fade);
        }
    }

    float4 clip = mul(cull.viewProj, float4(pos, 1.0));
    float spread = (root.bucket == kDistantBlades ? 48.0 : 28.0) * cull.wind.z * cull.misc.x;
    float radius = 25.0 + max(length_cm * 1.5, spread);
    bool inFrustum = (clip.w + radius * cull.misc.w >= 0.0)
        && !any(abs(clip.xy) > clip.w + radius * cull.frustumMargin.xy);
    fade *= smoothstep(0.0, kGrassFogFade, cull.fogLimit - clip.w);
    if (!inFrustum || fade <= 0.002 || thin <= 0.002) {
        return false;
    }

    root.position = pos;
    root.colorHeight = r.colorHeight;
    root.attr = r.attr;
    root.normSlope = r.normSlope;
    root.lod = lod;
    root.fade = hfloat(fade * thin);
    if (cull.dofProj.w > 0.0 && clip.w > 1e-4) {
        float depth = saturate(clip.z / clip.w);
        int mode = int(cull.dofProj.z + 0.5);
        root.coc = hfloat(Circle_Of_Confusion(depth, cull.dofProj.x, cull.dofProj.y, cull.frustumMargin.z, cull.frustumMargin.w, mode) * cull.dofProj.w);
    }
    root.ps2Fog = hfloat(scene.sceneFogColor.w > 0.0 ? Scene_Visibility(scene.sceneFogParams, clip.w) : 1.0);

    float2 nXY = float2(Unpack_Snorm8(r.normSlope, 16u), Unpack_Snorm8(r.normSlope, 24u));
    root.normal = float3(nXY, sqrt(max(0.0, 1.0 - dot(nXY, nXY))));
    if (kind == GrassKind::FallingLeaf || leafTilt != 0.0) {
        float upright = sqrt(1.0 - leafTilt * leafTilt);
        root.lean = hfloat2(hfloat(leafTilt), hfloat(upright));
        float2 bank = Direction(r.attr) * leafTilt;
        root.normal = kind == GrassKind::FallingLeaf ? float3(bank, upright) : Safe_Normal(root.normal * upright + float3(bank, 0.0));
    }

    root.height = length_cm * (kind == GrassKind::Waxcap ? sqrt(fade) : 1.0);
    if ((r.attr >> kGrassTuftShift) != 0u && scene.direction.w > 0.5) {
        float3 sh = mul(scene.sunStaticView, float4(pos + float3(0.0, 0.0, 9.0), 1.0)).xyz;
        float2 shUv = sh.xy * 0.5 + 0.5;
        if (In_Shadow_Map(shUv, sh.z)) {
            root.height *= 0.86 + 0.31 * sunStaticDepth.SampleCmpLevelZero(shUv, sh.z);
        }
    }
    root.shadePosition = pos;
    if (kind < GrassKind::Leaf) {
        Bend_Plant(root, distance, group.contactsMask);
    }
    return true;
}

hfloat3 Grass_GI(float3 shadePos, float3 normal, out hfloat ao)
{
    ao = hfloat(1.0);
    if (scene.qualityParams.y < 1.0) {
        return kBlack;
    }
    float3 grid_size = float3(kProbeX, kProbeY, kProbeZ);
    float invSpacing = 1.0 / max(scene.origin.w, 1.0);
    float3 edge = grid_size * 0.5 - abs(shadePos - scene.center.xyz) * invSpacing;
    hfloat border_fade = hfloat(smoothstep(0.0, 1.5, min(edge.x, min(edge.y, edge.z))));
    if (border_fade <= hfloat(0.0)) {
        return kBlack;
    }
    float3 p = (shadePos - scene.origin.xyz) * invSpacing + float3(0.0, 0.0, 0.12);
    float3 uvw = (clamp(p - 0.5, 0.0, grid_size - 1.001) + 0.5) / grid_size;
    hfloat4 luma = hfloat4(probeLumaSH.SampleLevel(uvw, 0.0));
    hfloat4 ch = hfloat4(probeChromaZ.SampleLevel(uvw, 0.0));
    hfloat pao = hfloat(probeAO.SampleLevel(uvw, 0.0).r);
    ao = lerp(hfloat(1.0), saturate(pao), border_fade);
    return Evaluate_Probe_YCoCg_H(luma, ch, hfloat3(normal)) * border_fade;
}

uint3 Pack_Lighting(float3 first, float3 second)
{
    hfloat3 a = hfloat3(clamp(first, 0.0, 64.0));
    hfloat3 b = hfloat3(clamp(second, 0.0, 64.0));
    return uint3(Pack_Half2(a.rg), Pack_Half2(hfloat2(a.b, b.r)), Pack_Half2(b.gb));
}

uint Pack_Byte(float value)
{
    return uint(clamp(value * 255.0 + 0.5, 0.0, 255.0));
}

hfloat Grass_Sheen(CulledRoot root, float3 clumpN, float3 viewDir, float farFac, hfloat maxSun, hfloat shadow, hfloat cloud, float3 groundSrgb, out hfloat wetTip)
{
    wetTip = hfloat(0.0);
    if (Grass_Kind(root.attr) >= GrassKind::Leaf) {
        return hfloat(0.0);
    }
    float3 lightDir = scene.direction.xyz;
    float2 slope = Ground_Slope(root.normSlope);
    float meadow = smoothstep(13.0, 56.0, Root_Height(root.colorHeight));
    float rain = cull.misc.z;
    hfloat gloss = hfloat((0.20 + 0.80 * meadow) * (1.0 - saturate(scene.eye.w * 1.8)));
    float fresnel = 1.0 - saturate(dot(clumpN, viewDir));
    hfloat waveH = max(hfloat(0.0), hfloat(0.63) + hfloat(0.66) * root.noise.z + hfloat(0.23) * root.noise.x);
    hfloat wet = hfloat(rain) * gloss * hfloat(max(fresnel * fresnel, 0.08));

    float3 halfVec = Safe_Normal(lightDir + viewDir);
    float backlitRibbon = -dot(viewDir.xy, lightDir.xy) * rsqrt(max(dot(lightDir.xy, lightDir.xy), 0.05));
    float ribbon = smoothstep(0.60, 1.02, backlitRibbon + 0.08 * float(root.noise.x) - 0.22 * dot(viewDir.xy, slope));
    float glint = smoothstep(0.92, 0.996, dot(clumpN, halfVec) + 0.028 * float(root.noise.y) * (1.0 - farFac));
    float streak = ribbon * float(waveH);
    float intensity = lerp(4.8, 1.65, smoothstep(float(kGrassNear), float(kGrassMiddle), root.lod));
    float sheenF = streak * 0.78 + glint * (0.32 + streak * intensity);
    if (rain > 0.0) {
        sheenF += float(wet) * (0.4 + float(waveH)) * 1.8;
        wetTip = wet * (hfloat(0.58) + waveH);
    }
    hfloat sunIntensity = smoothstep(hfloat(0.12), hfloat(0.85), maxSun);
    if (scene.skyZenith.w > 0.0) {
        float daylight = dot(scene.skyZenith.rgb, float3(0.21, 0.72, 0.07));
        sunIntensity *= hfloat(lerp(0.21, 1.0, smoothstep(0.025, 0.17, daylight)));
    }
    hfloat colorGate = smoothstep(hfloat(0.05), hfloat(0.48), hfloat(max(groundSrgb.g, groundSrgb.r)));
    hfloat rangeAtten = hfloat(1.0 - smoothstep(0.37, 0.95, root.range));
    hfloat specGain = hfloat(sheenF) * gloss * shadow * sqrt(max(cloud, hfloat(0.0))) * sunIntensity * colorGate * rangeAtten;
    return specGain * (hfloat(1.0) - hfloat(0.85) * root.coc);
}

VisibleGrassGpu Light_Root(CulledRoot root, float3 tint, hfloat3 localLight)
{
    GrassKind kind = Grass_Kind(root.attr);
    uint3 rgb = (root.colorHeight >> uint3(0u, 8u, 16u)) & 255u;
    float3 groundSrgb = saturate(float3(rgb) * (1.0 / 255.0) * tint);
    float3 shadePos = root.shadePosition;
    hfloat shadow = Grass_Shadow(scene, sunStaticDepth, sunDynamicDepth, shadePos);
    hfloat shade = Sun_Shadow_Scale_H(lerp(shadow, hfloat(1.0), hfloat(scene.eye.w)));
    hfloat probe_ao;
    hfloat3 bounce = Grass_GI(shadePos, root.normal, probe_ao);
    hfloat cloud = (cull.hasClouds != 0u) ? Cloud_Visibility_H(scene, clouds, shadePos) : hfloat(1.0);
    hfloat direct = shadow * cloud;
    hfloat bakedAo = hfloat(1.0) - hfloat(float((root.attr >> kGrassAoShift) & 31u) * (0.48 / 31.0));
    hfloat ao = bakedAo * lerp(hfloat(0.68), hfloat(1.0), probe_ao);

    float3 lightDir = scene.direction.xyz;
    float3 eyeVec = scene.eye.xyz - root.position;
    float3 viewDir = eyeVec / max(length(eyeVec), 1.0);
    float farFac = smoothstep(float(kGrassNear), 2470.0, root.lod);
    float3 clumpN = kind >= GrassKind::Leaf ? root.normal : Safe_Normal(root.normal + float3(lerp(0.28, 0.08, farFac) * float2(root.lean), 0.0));
    float facing = dot(clumpN, lightDir);
    hfloat ndl = saturate(hfloat(lightDir.z * 0.72 + facing * 0.45));
    float u_ramp = saturate(facing * 0.5 + 0.5) * float(shadow);
    hfloat4 celRamp = hfloat4(celRampLut.SampleLevel(float2(u_ramp, 4.5 / kCelRows), 0.0));

    hfloat3 sunRgb = hfloat3(scene.sun.rgb);
    hfloat maxSun = Peak_H(sunRgb);
    hfloat3 indirectBase = max(hfloat3(scene.ambient.rgb) * hfloat(0.50), hfloat3(scene.skyZenith.rgb) * hfloat(0.08)) + bounce * hfloat(0.62);
    hfloat3 fill = hfloat3(scene.fillColor.rgb) * (saturate(hfloat(scene.fillDirection.z)) * hfloat(0.20));
    hfloat floor_v = lerp(hfloat(0.28), hfloat(0.83), saturate(hfloat(scene.eye.w) * hfloat(2.0)));

    hfloat3 shadeTip = max((indirectBase + fill) * lerp(ao, hfloat(1.0), hfloat(0.55)), hfloat3(floor_v))
        * lerp(hfloat3(float3(0.90, 0.96, 1.06)), kWhite, celRamp.a);
    hfloat3 directTerm = sunRgb * lerp(hfloat3(ndl), celRamp.rgb, hfloat(0.45)) * direct;

    float rain = cull.misc.z;
    hfloat wetTip;
    hfloat specGain = Grass_Sheen(root, clumpN, viewDir, farFac, maxSun, shadow, cloud, groundSrgb, wetTip);

    float fogAmt = Height_Fog_Amount(shadePos - scene.eye.xyz, float(root.ps2Fog), scene);
    specGain *= hfloat(1.0 - fogAmt);

    uint fogByte = Pack_Byte(fogAmt);
    VisibleGrassGpu packed;
    packed.posHeight = float4(root.position, root.height);
    packed.geomPacked.x = root.attr;
    packed.geomPacked.y = Pack_Half2(root.lean);
    packed.geomPacked.w = (root.normSlope & 0xffffu) | (Pack_Byte(float(root.coc)) << 16u);

    if (kind == GrassKind::Blade) {
        float backlit = saturate(-dot(viewDir, lightDir) * 0.65 + 0.35);
        hfloat sss = hfloat(backlit * backlit * backlit) * direct * hfloat(0.31);
        hfloat3 sssGlow = sunRgb * hfloat3(float3(1.06, 1.04, 0.52)) * sss;

        hfloat3 shadeRoot = max((indirectBase + fill) * (ao * hfloat(0.84)), hfloat3(floor_v * hfloat(0.82)))
            * lerp(hfloat3(float3(0.86, 0.92, 1.06)), kWhite, celRamp.a);
        hfloat sunFloorW = direct * smoothstep(hfloat(0.02), hfloat(0.35), maxSun);
        hfloat3 irradRoot = max(shadeRoot + directTerm * hfloat(0.84), hfloat3(lerp(floor_v * hfloat(0.82), hfloat(0.72), sunFloorW))) * shade + localLight;
        hfloat3 irradTip = max(shadeTip + directTerm, hfloat3(lerp(floor_v, hfloat(0.87), sunFloorW))) * shade + localLight;
        float sun = float(sunFloorW);
        float3 rootColor = groundSrgb * float3(0.89 + 0.05 * sun, 1.02, 1.00);
        float3 tipColor = groundSrgb * float3(1.03 + 0.10 * sun, 1.16, 1.08 - 0.05 * sun);
        hfloat3 rootAlbedo = Srgb_To_Linear_H(hfloat3(saturate(rootColor)));
        hfloat3 tipAlbedo = Srgb_To_Linear_H(hfloat3(saturate(tipColor)));
        hfloat3 litRoot = max(rootAlbedo * irradRoot, kBlack);
        hfloat3 litTip = max(tipAlbedo * (irradTip + sssGlow), kBlack);
        if (rain > 0.0) {
            hfloat3 skyWet = max(hfloat3(scene.skyHorizon.rgb), hfloat3(scene.ambient.rgb));
            hfloat dryScale = hfloat(1.0) - hfloat(0.10 * rain);
            litRoot *= dryScale;
            litTip = litTip * dryScale + skyWet * wetTip;
        }

        hfloat merge = hfloat(smoothstep(0.48, 0.95, root.range));
        hfloat3 terrain = Srgb_To_Linear_H(hfloat3(groundSrgb)) * lerp(irradRoot, irradTip, hfloat(0.54));
        if (scene.field.z > 9600.0) {
            terrain = lerp(terrain, Srgb_To_Hdr_Surface_H(hfloat3(groundSrgb)), hfloat(smoothstep(7500.0, 9300.0, root.fieldDistance)));
        }
        litRoot = lerp(litRoot, terrain, merge);
        litTip = lerp(litTip, terrain, merge);

        hfloat3 fogLin = kBlack;
        if (fogAmt > 1e-4) {
            fogLin = Fog_Color_Linear(shadePos, hfloat3(scene.sceneFogColor.rgb), scene);
        }
        float3 litRootF = Blend_Fog_Hdr_Lin(float3(litRoot), fogLin, fogAmt);
        float3 litTipF = Blend_Fog_Hdr_Lin(float3(litTip), fogLin, fogAmt);
        packed.geomPacked.z = Pack_Half2(hfloat2(root.push, root.bucket == kDistantBlades ? hfloat(root.width) : root.noise.y));
        packed.geomPacked.w |= fogByte << 24u;
        packed.lightPacked.xyz = Pack_Lighting(litRootF, litTipF);
        packed.lightPacked.w = Pack_Half2(hfloat2(clamp(specGain, hfloat(0.0), hfloat(32.0)), root.fade));
    }
    else {
        // Keep direct and indirect light separate for flowers and debris.
        hfloat detailSpec = specGain * (Grass_Stalk(kind) ? hfloat(0.12) : hfloat(0.45));
        hfloat3 directIrrad = directTerm * shade;
        hfloat3 indirectIrrad = max(shadeTip, hfloat3(floor_v)) * shade + localLight;
        if (rain > 0.0) {
            hfloat dryScale = hfloat(1.0) - hfloat(0.08 * rain);
            directIrrad *= dryScale;
            indirectIrrad *= dryScale;
        }

        uint3 ground = uint3(clamp(groundSrgb * 255.0 + 0.5, 0.0, 255.0));
        packed.geomPacked.z = Pack_Half2(hfloat2(root.push, clamp(detailSpec, hfloat(0.0), hfloat(32.0))));
        packed.geomPacked.w |= Pack_Byte(float(root.fade)) << 24u;
        packed.lightPacked.xyz = Pack_Lighting(float3(directIrrad), float3(indirectIrrad));
        packed.lightPacked.w = ground.r | (ground.g << 8u) | (ground.b << 16u) | (fogByte << 24u);
    }
    return packed;
}

// One atomic reservation per active mesh in the wave.
void Emit_Root(bool visible, uint bucket, VisibleGrassGpu packed)
{
    uint activeBuckets = Wave_Union(visible ? (1u << bucket) : 0u);
    while (activeBuckets != 0u) {
        uint mesh = firstbitlow(activeBuckets);
        activeBuckets &= activeBuckets - 1u;
        bool selected = visible && (bucket == mesh);
#ifdef IMOQ_NO_SUBGROUP
        uint offset = 0u;
        uint count = 1u;
#else
        uint offset = WavePrefixCountBits(selected);
        uint count = WaveActiveCountBits(selected);
#endif
        uint cap = mesh == kGroundMesh ? cull.groundCap : cull.bucketCap03[min(mesh, 3u)];
        uint base = 0u;
        if (selected && offset == 0u) {
            InterlockedAdd(indirect[mesh].instanceCount, count, base);
            if (base + count > cap) {
                InterlockedMin(indirect[mesh].instanceCount, cap);
            }
        }
        base = Wave_Union(base);
        if (selected && (base + offset) < cap) {
            visibleGrass[uint(indirect[mesh].vertexOffset) / kGrassVertexStride + base + offset] = packed;
        }
    }
}

[shader("compute")]
[numthreads(kGrassChunk, 1, 1)]
void cs_cull_grass(uint3 groupId : SV_GroupID, uint lane : SV_GroupIndex)
{
    VisibleGroupGpu group = visibleGroups[groupId.x];
    CulledRoot root;
    bool visible = Cull_Root(group, lane, root);

    // Culled lanes still participate in both wave reductions.
    hfloat3 local = kBlack;
    if ((group.countFlags & kGrassLocalLights) != 0u) {
        local = Local_Lights_CS_H(visible, root.shadePosition, root.normal);
    }
    VisibleGrassGpu packed = (VisibleGrassGpu)0;
    if (visible) {
        packed = Light_Root(root, group.tintFade.rgb, local);
    }
    Emit_Root(visible, root.bucket, packed);
}
