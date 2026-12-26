// Bake static visibility, then relight and gather on scene changes.
#include "lighting_common.slang"

struct BvhNodeGpu {
    float4 minBounds; // xyz = min, w = asfloat(leftOrFirstTri)
    float4 maxBounds; // xyz = max, w = asfloat(rightOrTriCount) -- triCount > 0 indicates leaf
};

struct BvhTriGpu {
    float4 v0; // xyz = p0, w = asfloat(surfelIndex)
    float4 e1;
    float4 e2; // xyz = p2 - p0, w = unused
};

struct SurfelStaticGpu {
    float4 posArea;    // xyz = centroid, w = area
    float4 normalMeta; // xyz = unit normal, w = asfloat(albedoRGBA8)
};

struct BakeParams {
    uint surfelCount;
    uint nodeCount;
    uint triCount;
    uint flags;
    float4 doorCenter[4]; // xyz = center, w = active (0 or 1)
    float4 doorHalf[4];   // xyz = halfExtent, w = unused
    float4 translation;
};

[[vk::constant_id(0)]] const uint kBakeSpec = 0u;
static const bool kBake32Ray = (kBakeSpec & 1u) != 0u;
static const bool kBakeNoOct = (kBakeSpec & 2u) != 0u;

[[vk::binding(0, 0)]] ConstantBuffer<LightingHeader> hdr;
[[vk::binding(1, 0)]] StructuredBuffer<LightingDynamic> dyn;
[[vk::binding(2, 0)]] ConstantBuffer<BakeParams> bake;
[[vk::binding(3, 0)]] StructuredBuffer<BvhNodeGpu> bvhNodes;
[[vk::binding(4, 0)]] StructuredBuffer<BvhTriGpu> bvhTris;
[[vk::binding(5, 0)]] StructuredBuffer<SurfelStaticGpu> surfels;
[[vk::binding(6, 0)]] RWStructuredBuffer<uint> surfelLinks;     // surfelCount * kSurfelLinks (idx16 | weight12 | door4)
[[vk::binding(7, 0)]] RWStructuredBuffer<float4> surfelSkyVis;  // surfelCount
[[vk::binding(8, 0)]] RWStructuredBuffer<uint2> probeLinks;     // kProbeCount * kProbeLinks (x: idx16|weight12|door4, y: packed oct dir)
[[vk::binding(9, 0)]] RWStructuredBuffer<float4> probeSkyVis;   // kProbeCount (L0, L1x, L1y, L1z)
[[vk::binding(10, 0)]] RWStructuredBuffer<float4> surfelDirect; // surfelCount
[[vk::binding(11, 0)]] RWStructuredBuffer<float4> surfelRadIn;  // surfelCount
[[vk::binding(12, 0)]] RWStructuredBuffer<float4> surfelRadOut; // surfelCount
[[vk::binding(13, 0)]] StructuredBuffer<uint> probeOrder;
[[vk::binding(14, 0)]] Sampler2DShadow sunStaticDepth;
[[vk::binding(15, 0)]] [[vk::image_format("rgba16f")]] RWTexture3D<float4> probeLumaSH;
[[vk::binding(16, 0)]] [[vk::image_format("rgba16f")]] RWTexture3D<float4> probeChromaZ;
#ifdef IMOQ_WIDE_PROBES
[[vk::binding(17, 0)]] [[vk::image_format("rgba8")]]   RWTexture3D<float4> probeAO;
[[vk::binding(18, 0)]] [[vk::image_format("rgba16f")]] RWTexture2D<float4> probeDepthOct;
#else
[[vk::binding(17, 0)]] [[vk::image_format("r8")]]      RWTexture3D<float>  probeAO;
[[vk::binding(18, 0)]] [[vk::image_format("rg16f")]]   RWTexture2D<float2> probeDepthOct;
#endif
[[vk::binding(19, 0)]] [[vk::image_format("rgba8")]]   RWTexture3D<float4> shaftVol;

uint Hash_U32(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

float3 Unpack_Rgb8(uint packed)
{
    return float3(float(packed & 255u), float((packed >> 8) & 255u), float((packed >> 16) & 255u)) * (1.0 / 255.0);
}

uint Pack_Oct_Dir(float3 dir)
{
    float2 oct = Oct_Encode(dir) * 0.5 + 0.5;
    uint2 bits = uint2(clamp(oct * 65535.0 + 0.5, 0.0, 65535.0));
    return bits.x | (bits.y << 16);
}

float3 Unpack_Oct_Dir(uint packed)
{
    float2 oct = float2(float(packed & 65535u), float(packed >> 16)) * (2.0 / 65535.0) - 1.0;
    return Oct_Decode(oct);
}

bool Ray_Box_Hit_Fma(float3 neg_orig_inv, float3 inv_dir, float3 box_min, float3 box_max, float max_t, out float t_near)
{
    float3 t0 = box_min * inv_dir + neg_orig_inv;
    float3 t1 = box_max * inv_dir + neg_orig_inv;
    float3 tmin = min(t0, t1);
    float3 tmax = max(t0, t1);
    t_near = max(max(tmin.x, tmin.y), max(tmin.z, 0.0));
    float t_far = min(min(tmax.x, tmax.y), min(tmax.z, max_t));
    return t_far >= t_near;
}

uint Ray_Door_Mask(float3 origin, float3 inv_dir, float hit_t)
{
    float3 neg_orig_inv = -origin * inv_dir;
    uint mask = 0u;
    [unroll]
    for (int slot = 0; slot < 4; ++slot) {
        if (bake.doorCenter[slot].w < 0.5) {
            continue;
        }
        float3 bmin = bake.doorCenter[slot].xyz - bake.doorHalf[slot].xyz;
        float3 bmax = bake.doorCenter[slot].xyz + bake.doorHalf[slot].xyz;
        float tn;
        if (Ray_Box_Hit_Fma(neg_orig_inv, inv_dir, bmin, bmax, hit_t, tn)) {
            mask |= (1u << uint(slot));
        }
    }
    return mask;
}

struct RayHit {
    float t;
    uint surfelIndex;
    bool hit;
};

static const uint kOffKey = 0;
static const uint kOffRank = kOffKey + 64;
static const uint kOffSky = kOffRank + 64;
static const uint kOffDepth = kOffSky + 4 * 64;
static const uint kOffOct = kOffDepth + 4 * 64;

// Reuse the BVH stack for link and depth reductions.
groupshared uint gsShared[kBvhStackMax * 64];

void Store_Ray(uint offset, float4 value)
{
    gsShared[offset] = asuint(value.x);
    gsShared[offset + 64] = asuint(value.y);
    gsShared[offset + 128] = asuint(value.z);
    gsShared[offset + 192] = asuint(value.w);
}

float4 Load_Ray(uint offset)
{
    return asfloat(uint4(gsShared[offset], gsShared[offset + 64], gsShared[offset + 128], gsShared[offset + 192]));
}

void Store_Oct(uint index, float2 moments)
{
    uint offset = kOffOct + index * 2;
    gsShared[offset] = asuint(moments.x);
    gsShared[offset + 1] = asuint(moments.y);
}

float2 Load_Oct(uint index)
{
    uint offset = kOffOct + index * 2;
    return float2(asfloat(gsShared[offset]), asfloat(gsShared[offset + 1]));
}

// Local shadows stop at the first hit. Baking needs the closest hit.
RayHit Trace_BVH<let any_hit : bool>(uint lane, float3 origin, float3 dir, float limit)
{
    RayHit best = { limit, 0xFFFFu, false };
    if (bake.nodeCount == 0u || bake.triCount == 0u) {
        return best;
    }

    float3 inv_dir = 1.0 / select(dir >= 0.0, max(dir, 1e-7), min(dir, -1e-7));
    float3 neg_orig_inv = -origin * inv_dir;
    BvhNodeGpu node = bvhNodes[0];
    float near_t;
    if (!Ray_Box_Hit_Fma(neg_orig_inv, inv_dir, node.minBounds.xyz, node.maxBounds.xyz, best.t, near_t)) {
        return best;
    }

    uint depth = 0;
    for (;;) {
        uint first = asuint(node.minBounds.w);
        int count = asint(node.maxBounds.w);
        if (count > 0) {
            for (uint index = first; index < first + uint(count); ++index) {
                BvhTriGpu tri = bvhTris[index];
                float3 p = cross(dir, tri.e2.xyz);
                float det = dot(tri.e1.xyz, p);
                if (abs(det) < 1e-7) {
                    continue;
                }
                float inv_det = 1.0 / det;
                float3 offset = origin - tri.v0.xyz;
                float u = dot(offset, p) * inv_det;
                if (u < 0.0 || u > 1.0) {
                    continue;
                }
                float3 q = cross(offset, tri.e1.xyz);
                float v = dot(dir, q) * inv_det;
                if (v < 0.0 || u + v > 1.0) {
                    continue;
                }
                float t = dot(tri.e2.xyz, q) * inv_det;
                if (t > 2.0 && t < best.t) {
                    best.t = t;
                    best.surfelIndex = asuint(tri.v0.w);
                    best.hit = true;
                    if (any_hit) {
                        return best;
                    }
                }
            }
        }
        else {
            uint second = uint(-count);
            BvhNodeGpu left = bvhNodes[first];
            BvhNodeGpu right = bvhNodes[second];
            float left_t, right_t;
            bool hit_left = Ray_Box_Hit_Fma(neg_orig_inv, inv_dir, left.minBounds.xyz, left.maxBounds.xyz, best.t, left_t);
            bool hit_right = Ray_Box_Hit_Fma(neg_orig_inv, inv_dir, right.minBounds.xyz, right.maxBounds.xyz, best.t, right_t);
            if (hit_left || hit_right) {
                bool left_near = hit_left && (!hit_right || left_t < right_t);
                if (hit_left && hit_right) {
                    gsShared[depth++ * 64u + lane] = left_near ? second : first;
                }
                node = left_near ? left : right;
                continue;
            }
        }
        // A closer hit may have pruned a deferred child.
        do {
            if (depth == 0u) {
                return best;
            }
            node = bvhNodes[gsShared[--depth * 64u + lane]];
        } while (!any_hit && !Ray_Box_Hit_Fma(neg_orig_inv, inv_dir, node.minBounds.xyz, node.maxBounds.xyz, best.t, near_t));
    }
}

static const float kGoldenAngle = 2.39996323;

int3 Probe_Coordinates(uint index)
{
    return int3(index % kProbeX, (index / kProbeX) % kProbeY, index / (kProbeX * kProbeY));
}

// Back faces occlude without reflecting energy.
uint Link_Key(RayHit hit, float3 origin, float3 dir)
{
    if (hit.surfelIndex >= bake.surfelCount) {
        return 0xFFFFu;
    }
    if (dot(surfels[hit.surfelIndex].normalMeta.xyz, dir) >= 0.05) {
        return 0xFFFFu;
    }
    float3 inverse = 1.0 / select(abs(dir) > 1e-7, dir, float3(1e-7));
    return hit.surfelIndex | (Ray_Door_Mask(origin, inverse, hit.t) << 28);
}

// Low 16 bits name the surfel. The next 12 store its weight, then four door bits.
uint Pack_Link(uint key, float weight)
{
    return key | (uint(saturate(weight) * 4095.0 + 0.5) << 16);
}

float Link_Weight(uint entry)
{
    return float((entry >> 16) & 0xFFFu) * (1.0 / 4095.0);
}

void Build_Basis(float3 normal, out float3 tangent, out float3 bitangent)
{
    float3 up = abs(normal.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    tangent = Safe_Normal(cross(up, normal));
    bitangent = cross(normal, tangent);
}

float Door_Transmission(uint door_mask)
{
    if (door_mask == 0u) {
        return 1.0;
    }
    float4 open = select((door_mask & uint4(1, 2, 4, 8)) != 0u, hdr.doorOpenness, float4(1.0));
    return open.x * open.y * open.z * open.w;
}

float Ray_Rotation(float3 position)
{
    uint3 cell = asuint(int3(floor(position)));
    return float(Hash_U32(cell.x ^ (cell.y * 7919u) ^ (cell.z * 104729u)) & 4095u) * (6.2831853 / 4096.0);
}

// One group traces 64 rays for one element or 32 each for two elements.
// An unused half of the last group must still participate in every barrier.
void Gather_Links<let rays : uint, let probe : bool>(uint lane, uint index, bool valid, uint key, float4 sky, float4 depth)
{
    uint ray = lane % rays;
    uint first = lane - ray;
    GroupMemoryBarrierWithGroupSync(); // Finished with the aliased BVH stack.
    gsShared[kOffKey + lane] = key;
    Store_Ray(kOffSky + lane, sky);
    if (probe) {
        Store_Ray(kOffDepth + lane, depth);
    }
    GroupMemoryBarrierWithGroupSync();

    [unroll]
    for (uint stride = rays / 2; stride > 0; stride >>= 1) {
        if (ray < stride) {
            Store_Ray(kOffSky + lane, Load_Ray(kOffSky + lane) + Load_Ray(kOffSky + lane + stride));
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (valid && ray == 0) {
        if (probe) {
            probeSkyVis[index] = Load_Ray(kOffSky + first);
        }
        else {
            surfelSkyVis[index] = Load_Ray(kOffSky + first);
        }
    }

    // The first ray to each surface owns its link.
    uint hits = 0;
    float3 direction = 0.0;
    if (key != 0xFFFFu) {
        uint owner = ray;
        for (uint other = 0; other < rays; ++other) {
            if (gsShared[kOffKey + first + other] != key) {
                continue;
            }
            owner = min(owner, other);
            ++hits;
            if (probe) {
                direction += Load_Ray(kOffDepth + first + other).xyz * (1.0 / float(rays));
            }
        }
        if (ray != owner) {
            hits = 0;
        }
    }

    // Count repeated hits in the low half and single hits in the high half.
    uint rank = hits > 1 ? 1u : hits == 1 ? 0x10000u : 0u;
    gsShared[kOffRank + lane] = rank;
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint stride = 1; stride < rays; stride <<= 1) {
        if (ray >= stride) {
            rank += gsShared[kOffRank + lane - stride];
        }
        GroupMemoryBarrierWithGroupSync();
        gsShared[kOffRank + lane] = rank;
        GroupMemoryBarrierWithGroupSync();
    }
    if (!valid) {
        return;
    }

    uint totals = gsShared[kOffRank + first + rays - 1];
    uint repeated = totals & 0xFFFFu;
    uint written = repeated + (totals >> 16);
    uint capacity = probe ? kProbeLinks : kSurfelLinks;
    uint base = index * capacity;
    uint slot = hits > 1 ? rank & 0xFFFFu : repeated + (rank >> 16);
    if (hits != 0 && slot <= capacity) {
        uint link = Pack_Link(key, float(hits) * (1.0 / float(rays)));
        if (probe) {
            probeLinks[base + slot - 1] = uint2(link, Pack_Oct_Dir(Safe_Normal(direction)));
        }
        else {
            surfelLinks[base + slot - 1] = link;
        }
    }
    for (uint offset = ray; offset < capacity; offset += rays) {
        if (offset >= written) {
            if (probe) {
                probeLinks[base + offset] = uint2(0xFFFFu, 0u);
            }
            else {
                surfelLinks[base + offset] = 0xFFFFu;
            }
        }
    }
}

void Bake_Surfel<let rays : uint>(uint group, uint lane)
{
    uint index = group * (64u / rays) + lane / rays;
    bool valid = index < bake.surfelCount;
    uint key = 0xFFFFu;
    float4 sky = 0.0;
    if (valid) {
        SurfelStaticGpu surface = surfels[index];
        float3 origin = surface.posArea.xyz + surface.normalMeta.xyz * 6.0;
        float3 normal = Safe_Normal(surface.normalMeta.xyz);
        float3 tangent, bitangent;
        Build_Basis(normal, tangent, bitangent);

        float rotation = Ray_Rotation(surface.posArea.xyz);
        float ray = float(lane % rays);
        float u = (ray + 0.5) / float(rays);
        float sin_theta = sqrt(u);
        float cos_theta = sqrt(max(1.0 - u, 0.0));
        float phi = ray * kGoldenAngle + rotation;
        float3 dir = Safe_Normal(tangent * (cos(phi) * sin_theta) + bitangent * (sin(phi) * sin_theta) + normal * cos_theta);
        RayHit hit = Trace_BVH<false>(lane, origin, dir, max(hdr.origin.w * 20.0, 4000.0));
        if (!hit.hit) {
            sky = float4(1.0, dir) * (1.0 / float(rays));
        }
        else if (hit.surfelIndex != index) {
            key = Link_Key(hit, origin, dir);
        }
    }
    Gather_Links<rays, false>(lane, index, valid, key, sky, 0.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cs_bake_surfels(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    if (kBake32Ray) {
        Bake_Surfel<32>(gid.x, gtid.x);
    }
    else {
        Bake_Surfel<64>(gid.x, gtid.x);
    }
}

void Write_Oct_Texel(uint probe, uint base, uint texel)
{
    int2 pixel = int2(texel % kOctTile, texel / kOctTile);
    int2 cell = pixel - 1;
    int2 source = clamp(cell, 0, kOctInner - 1);
    // Reflect across the opposite axis at each folded edge.
    source = select(cell.yx != source.yx, kOctInner - 1 - source, source);
    int2 tile = int2(Probe_Tile(probe));
    float2 moments = Load_Oct(base + uint(source.y * kOctInner + source.x));
#ifdef IMOQ_WIDE_PROBES
    probeDepthOct[tile * kOctTile + pixel] = float4(moments, 0, 0);
#else
    probeDepthOct[tile * kOctTile + pixel] = moments;
#endif
}

void Bake_Probe<let rays : uint>(uint group, uint lane)
{
    uint batch = lane / rays;
    uint ray = lane % rays;
    uint index = group * (64u / rays) + batch;
    bool valid = index < (bake.flags >> 16);
    uint probe_index = 0;
    float depth_clamp = hdr.origin.w * 2.25;
    uint key = 0xFFFFu;
    float4 sky = 0.0;
    float4 depth = 0.0;
    if (valid) {
        probe_index = probeOrder[index];
        float3 origin = hdr.origin.xyz + (float3(Probe_Coordinates(probe_index)) + 0.5) * hdr.origin.w;
        float rotation = Ray_Rotation(origin);
        float z = 1.0 - 2.0 * (float(ray) + 0.5) / float(rays);
        float radius = sqrt(max(1.0 - z * z, 0.0));
        float phi = float(ray) * kGoldenAngle + rotation;
        float3 dir = float3(cos(phi) * radius, sin(phi) * radius, z);
        RayHit hit = Trace_BVH<false>(lane, origin, dir, max(hdr.origin.w * 16.0, 3200.0));
        depth = float4(dir, hit.hit ? min(hit.t, depth_clamp) : depth_clamp);
        if (hit.hit) {
            key = Link_Key(hit, origin, dir);
        }
        else if (dir.z > 0.0) {
            sky = float4(1.0, dir) * (1.0 / float(rays));
        }
    }
    Gather_Links<rays, true>(lane, index, valid, key, sky, depth);
    if (kBakeNoOct || hdr.qualityParams.y < 2.0) {
        return;
    }

    const uint cells = kOctInner * kOctInner;
    uint oct_base = batch * cells;
    if (valid) {
        float scale = 1.0 / max(hdr.origin.w, 1.0);
        for (uint cell = ray; cell < cells; cell += rays) {
            float2 center = float2(cell % kOctInner, cell / kOctInner) + 0.5;
            float3 cell_dir = Oct_Decode(center * (2.0 / float(kOctInner)) - 1.0);
            float sum = 0.0, sum_squared = 0.0, weight = 0.0;
            for (uint sample = 0; sample < rays; ++sample) {
                float4 sample_depth = Load_Ray(kOffDepth + batch * rays + sample);
                float c = max(dot(cell_dir, sample_depth.xyz), 0.0);
                float c2 = c * c;
                float c4 = c2 * c2;
                float w = c4 * c4;
                if (w > 1e-4) {
                    sum += sample_depth.w * w;
                    sum_squared += (sample_depth.w * sample_depth.w) * w;
                    weight += w;
                }
            }
            float inverse = weight > 1e-5 ? 1.0 / weight : 0.0;
            float mean = inverse > 0.0 ? sum * inverse : depth_clamp;
            float second = inverse > 0.0 ? sum_squared * inverse : depth_clamp * depth_clamp;
            Store_Oct(oct_base + cell, float2(mean * scale, second * scale * scale));
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (valid) {
        for (uint texel = ray; texel < kOctTile * kOctTile; texel += rays) {
            Write_Oct_Texel(probe_index, oct_base, texel);
        }
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cs_bake_probes(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    if (kBake32Ray) {
        Bake_Probe<32>(gid.x, gtid.x);
    }
    else {
        Bake_Probe<64>(gid.x, gtid.x);
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cs_relight_surfels(uint3 tid : SV_DispatchThreadID, uint3 gtid : SV_GroupThreadID)
{
    uint surfel_idx = tid.x;
    if (surfel_idx >= bake.surfelCount) {
        return;
    }
    SurfelStaticGpu s = surfels[surfel_idx];
    float3 pos = s.posArea.xyz + bake.translation.xyz;
    float3 normal = Safe_Normal(s.normalMeta.xyz);
    float3 albedo = min(Srgb_To_Linear(Unpack_Rgb8(asuint(s.normalMeta.w))), float3(0.85, 0.85, 0.85));

    float3 incident = 0.0;

    float ndl = saturate(dot(normal, hdr.direction.xyz));
    if (ndl > 0.0) {
        float vis = 1.0;
        if (hdr.direction.w > 0.5) {
            float texel = hdr.center.w * 2.0 * hdr.sun.w;
            float3 clip = mul(hdr.sunStaticView, float4(pos + normal * (1.8 * texel), 1.0)).xyz;
            float2 uv = clip.xy * 0.5 + 0.5;
            if (In_Shadow_Map(uv, clip.z)) {
                vis = sunStaticDepth.SampleCmpLevelZero(uv, clip.z - 0.00025);
            }
        }
        incident += hdr.sun.rgb * (ndl * vis * lerp(1.0, 0.45, hdr.eye.w));
    }

    float fill_ndl = saturate(dot(normal, hdr.fillDirection.xyz));
    if (fill_ndl > 0.0) {
        incident += hdr.fillColor.rgb * (fill_ndl * 0.55);
    }

    float4 sky_vis = (bake.flags & uint(kBakeFlagField)) != 0u ? float4(1.0, normal) : surfelSkyVis[surfel_idx];
    float sky_open = saturate(sky_vis.x);
    float3 sky_dir = sky_vis.x > 1e-4 ? Safe_Normal(sky_vis.yzw) : normal;
    incident += Evaluate_Sky_SH(hdr, sky_dir) * (sky_open * (1.0 - hdr.eye.w) * 0.85);
    if (hdr.eye.w > 0.01) {
        incident += hdr.ambient.rgb * (0.28 * hdr.eye.w);
    }

    uint3 slice = Light_Slices(hdr, pos);
    bool trace_local = hdr.qualityParams.y >= 2.0 && bake.nodeCount > 0u;
    uint light_count = uint(hdr.ambient.w);
    [loop]
    for (uint word = 0u; word < kLightWords; ++word) {
        if (word * 32u >= light_count) {
            break;
        }
        uint bits = Light_Mask(dyn, slice, word);
        while (bits != 0u) {
            uint index = word * 32u + firstbitlow(bits);
            bits &= bits - 1u;
            LightGpu light = dyn[0].lights[index];
            float3 contrib = float3(Evaluate_Local_Light_H(light, pos, normal, false, hfloat(1.0)));
            if (dot(contrib, contrib) > 1e-5) {
                if (trace_local && light.axis.w == 0.0) {
                    float3 to_light = light.position.xyz - pos;
                    float dist = length(to_light);
                    if (dist > 15.0 && Trace_BVH<true>(gtid.x, s.posArea.xyz + normal * 8.0, to_light / dist, dist - 10.0).hit) {
                        contrib = 0.0;
                    }
                }
                incident += contrib * 1.25;
            }
        }
    }

    float3 outgoing = albedo * incident;
    surfelRadIn[surfel_idx] = float4(outgoing, 1.0);
    if ((bake.flags & uint(kBakeFlagField)) == 0u) {
        surfelDirect[surfel_idx] = float4(outgoing, 1.0);
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cs_bounce_surfels(uint3 tid : SV_DispatchThreadID)
{
    uint surfel_idx = tid.x;
    if (surfel_idx >= bake.surfelCount) {
        return;
    }
    SurfelStaticGpu s = surfels[surfel_idx];
    float3 albedo = min(Srgb_To_Linear(Unpack_Rgb8(asuint(s.normalMeta.w))), float3(0.85, 0.85, 0.85));
    float3 bounced = 0.0;

    uint base = surfel_idx * kSurfelLinks;
    for (uint index = 0u; index < kSurfelLinks; ++index) {
        uint entry = surfelLinks[base + index];
        uint target = entry & 0xFFFFu;
        if (target >= bake.surfelCount) {
            break;
        }
        float weight = Link_Weight(entry);
        float trans = Door_Transmission(entry >> 28);
        if (trans > 1e-4) {
            bounced += surfelRadIn[target].rgb * (weight * trans);
        }
    }
    float3 total = surfelDirect[surfel_idx].rgb + albedo * bounced * 1.15;
    surfelRadOut[surfel_idx] = float4(total, 1.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cs_gather_probes(uint3 tid : SV_DispatchThreadID)
{
    uint slot = tid.x;
    if (slot >= kProbeCount) {
        return;
    }
    bool field = (bake.flags & uint(kBakeFlagField)) != 0u;
    uint probe_idx = field ? slot : probeOrder[slot];
    if (probe_idx >= kProbeCount) {
        return;
    }
    int3 coord = Probe_Coordinates(probe_idx);

    float4 sh_r = 0.0;
    float4 sh_g = 0.0;
    float4 sh_b = 0.0;
    float total_bounce_w = 0.0;

    float3 position = hdr.origin.xyz + (float3(coord) + 0.5) * hdr.origin.w;
    // Empty cells see the open sky and have no bounce links.
    bool active = !field && slot < (bake.flags >> 16u);
    uint count = field ? 25u : active ? kProbeLinks : 0u;
    for (uint index = 0u; index < count; ++index) {
        uint target;
        float eff_w;
        float3 dir;
        if (field) {
            // Project neighboring ground patches by their solid angle.
            int2 cell = coord.xy + int2(index % 5u, index / 5u) - 2;
            if (any(cell < 0) || any(cell >= int2(kProbeX, kProbeY))) {
                continue;
            }
            target = cell.y * kProbeX + cell.x;
            SurfelStaticGpu patch = surfels[target];
            float3 delta = patch.posArea.xyz - position;
            float area = min(patch.posArea.w, hdr.origin.w * hdr.origin.w);
            float distance2 = max(1.0, dot(delta, delta));
            dir = delta * rsqrt(distance2);
            eff_w = area * saturate(-dot(dir, patch.normalMeta.xyz)) / (12.56637 * distance2 + 2.0 * area);
        }
        else {
            uint2 entry = probeLinks[slot * kProbeLinks + index];
            target = entry.x & 0xFFFFu;
            if (target >= bake.surfelCount) {
                break;
            }
            eff_w = Link_Weight(entry.x) * Door_Transmission(entry.x >> 28);
            dir = Unpack_Oct_Dir(entry.y);
        }
        if (eff_w <= 1e-5) {
            continue;
        }
        float3 rad = surfelRadIn[target].rgb;
        float4 basis = float4(1.0, dir) * eff_w;
        sh_r += basis * rad.r;
        sh_g += basis * rad.g;
        sh_b += basis * rad.b;
        total_bounce_w += eff_w;
    }

    float4 sky_vis = float4(0.5, 0.0, 0.0, 0.25);
    if (active) {
        sky_vis = probeSkyVis[slot];
    }
    float sky_open = saturate(sky_vis.x);
    if (sky_open > 0.0 && hdr.eye.w < 0.95) {
        float3 sky_dir = Safe_Normal(sky_vis.yzw);
        float3 sky_col = Evaluate_Sky_SH(hdr, sky_dir) * (sky_open * 0.36 * (1.0 - hdr.eye.w));
        // Only the upward hemisphere contributes. Retain the angular spread under cover.
        float3 direction = lerp(sky_vis.yzw / sky_open, sky_dir, saturate(2.0 * sky_open));
        float4 sky_basis = float4(1.0, direction);
        sh_r += sky_basis * sky_col.r;
        sh_g += sky_basis * sky_col.g;
        sh_b += sky_basis * sky_col.b;
    }

    float ao = saturate(0.10 + sky_open * 0.70 + saturate(1.0 - total_bounce_w * 0.65) * 0.20);
    if (hdr.eye.w > 0.5) {
        ao = saturate(0.45 + (1.0 - saturate(total_bounce_w * 0.55)) * 0.55);
    }

    // Encode linear YCoCg L1 SH: full 3D dipole for luma + Z chromaticity dipole for sky/ground contrast.
    float4 sh_co = 0.5 * (sh_r - sh_b);
    float4 sh_t  = sh_b + sh_co;
    float4 sh_cg = 0.5 * (sh_g - sh_t);
    float4 sh_y  = sh_t + sh_cg;

    probeLumaSH[coord] = sh_y;
    probeChromaZ[coord] = float4(sh_co.x, sh_cg.x, sh_co.w, sh_cg.w);
    probeAO[coord] = ao;
}

// Bake volumetric visibility in the static shadow projection.
[shader("compute")]
[numthreads(4, 4, 4)]
void cs_bake_shafts(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= kShaftX || tid.y >= kShaftY || tid.z >= kShaftZ) {
        return;
    }
    if (hdr.direction.w < 0.5 || hdr.eye.w > 0.9) {
        shaftVol[int3(tid)] = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }
    float3 uvw = (float3(tid) + 0.5) / float3(kShaftX, kShaftY, kShaftZ);
    float3 grid_extent = hdr.origin.w * float3(kProbeX, kProbeY, kProbeZ);
    float3 world_pos = hdr.origin.xyz + uvw * grid_extent;

    float3 clip = mul(hdr.sunStaticView, float4(world_pos, 1.0)).xyz;
    float2 uv = clip.xy * 0.5 + 0.5;
    if (any(uv <= 0.005) || any(uv >= 0.995) || clip.z < 0.0 || clip.z > 1.0) {
        shaftVol[int3(tid)] = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }
    float depth = clip.z;
    // Filter the center and neighborhood separately to keep narrow gaps in the shadow map.
    static const float2 kOffsets[4] = {
        float2(1, 0), float2(0, 1), float2(-1, 0), float2(0, -1)
    };
    float center_vis = 0.0;
    float sum_vis = 0.0;
    float edge_vis = 0.0;
    // Below the ray, compare at the same world height so a lit floor can't paint streaks.
    float slope = 2.0 * hdr.center.w * length(hdr.direction.xy) / (max(hdr.direction.z, 0.12) * hdr.camForward.w);
    [unroll]
    for (int index = 0; index < 4; ++index) {
        float2 axis = kOffsets[index];
        float2 diagonal = float2(axis.x - axis.y, axis.x + axis.y);
        center_vis += sunStaticDepth.SampleCmpLevelZero(uv + 0.0025 * diagonal, depth);
        float2 side = saturate(uv + 0.010 * axis);
        float2 corner = saturate(uv + 0.018 * diagonal);
        float side_vis = sunStaticDepth.SampleCmpLevelZero(side, depth);
        float corner_vis = sunStaticDepth.SampleCmpLevelZero(corner, depth);
        sum_vis += side_vis + corner_vis + sunStaticDepth.SampleCmpLevelZero(saturate(uv + 0.042 * axis), depth);
        edge_vis += axis.y > 0.0 ? sunStaticDepth.SampleCmpLevelZero(side, depth - 0.010 * slope) : side_vis;
        edge_vis += diagonal.y > 0.0 ? sunStaticDepth.SampleCmpLevelZero(corner, depth - 0.018 * slope) : corner_vis;
    }
    center_vis *= 0.25;
    float avg_vis = (center_vis + sum_vis) * (1.0 / 13.0);
    float height_dens = exp(-max(world_pos.z - hdr.skyHorizon.w, 0.0) * 0.00042);
    float shaft_contrast = smoothstep(0.03, 0.52, 1.0 - avg_vis);
    float shadow_trough = smoothstep(0.05, 0.55, avg_vis);
    float edge = smoothstep(0.02, 0.20, center_vis - edge_vis * 0.125);
    shaftVol[int3(tid)] = float4(center_vis, shaft_contrast * height_dens, shadow_trough * height_dens, edge);
}
