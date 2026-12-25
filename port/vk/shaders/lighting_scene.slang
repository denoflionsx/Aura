#include "lighting_common.slang"
#include "material.slang"

static const bool kCompact = (kFeatures & DrawFeature::Compact) != 0u;

[[vk::binding(0, 2)]] ConstantBuffer<LightingHeader> scene;
[[vk::binding(1, 2)]] StructuredBuffer<LightingDynamic> dyn;
[[vk::binding(2, 2)]] Sampler2DShadow sunStaticDepth;
[[vk::binding(3, 2)]] Sampler2DShadow sunDynamicDepth;
[[vk::binding(4, 2)]] Sampler2DShadow localShadowAtlas;
[[vk::binding(5, 2)]] Sampler3D probeLumaSH;
[[vk::binding(6, 2)]] Sampler3D probeChromaZ;
[[vk::binding(7, 2)]] Sampler3D probeAO;
[[vk::binding(8, 2)]] Sampler2D probeDepthOct;
[[vk::binding(9, 2)]] Sampler2D clouds;
[[vk::binding(10, 2)]] Sampler2D celRampLut;
[[vk::binding(11, 2)]] Sampler2D brush;
[[vk::binding(12, 2)]] Sampler2D costumes;

hfloat Toon_Luminance(hfloat3 radiance)
{
    return dot(radiance, hfloat3(float3(0.25, 0.60, 0.15)));
}

hfloat3 Local_Direct_H(LightGpu light, float3 position, float3 normal, bool wrap_diffuse, hfloat vis, bool soften, bool toon, inout hfloat3 direction)
{
    hfloat3 color = Evaluate_Local_Light_H(light, position, normal, wrap_diffuse, vis, soften, toon);
    if (toon) {
        float3 incident = light.axis.w > 0.0 ? -light.axis.xyz : light.position.xyz - position;
        direction += hfloat3(Safe_Normal(incident)) * Toon_Luminance(color);
    }
    return color;
}

hfloat3 Local_Lights_Word_Scalar_H(float3 position, float3 normal, uint word, uint bits, uint wave_bits, bool wrap_diffuse, bool toon, inout hfloat3 direction)
{
    hfloat3 total = kBlack;
    while (wave_bits != 0u) {
        uint bit_idx = firstbitlow(wave_bits);
        wave_bits &= wave_bits - 1u;
        uint index = word * 32u + bit_idx;
        LightGpu light = dyn[0].lights[index];
        if ((bits & (1u << bit_idx)) == 0u) {
            continue;
        }
        hfloat vis = hfloat(1.0);
        int shadow_slot = int(light.cone.w);
        if (!kCompact && shadow_slot >= 0 && shadow_slot < kMaxLocalShadows && scene.qualityParams.z >= 2.0) {
            float3 delta = position - light.position.xyz;
            if (dot(delta, delta) >= light.position.w * light.position.w) {
                continue;
            }
            vis = hfloat(lerp(1.0, Sample_Local_Cube_Shadow(localShadowAtlas, scene, shadow_slot, delta), light.cone.z));
        }
        total += Local_Direct_H(light, position, normal, wrap_diffuse, vis, !kCompact, toon, direction);
    }
    return total;
}

hfloat3 Local_Lights_FS_H(float3 position, float3 normal, bool wrap_diffuse, bool toon, out hfloat3 direction)
{
    direction = kBlack;
    hfloat3 total = kBlack;
    uint count = uint(scene.ambient.w);
    if (count == 0u) {
        return total;
    }
    // For a few point lights, skip the tile masks, subgroup reduction and cone tests.
    if (kCompact && scene.lightScale.w > 0.0) {
        [loop]
        for (uint index = 0u; index < count; ++index) {
            LightGpu light = dyn[0].lights[index];
            light.axis.w = 0.0;
            total += Local_Direct_H(light, position, normal, wrap_diffuse, hfloat(1.0), false, toon, direction);
        }
        return total;
    }
    uint3 slice = Light_Slices(scene, position);
    [loop]
    for (uint word = 0u; word < kLightWords; ++word) {
        if (word * 32u >= count) {
            break;
        }
        uint bits = Light_Mask(dyn, slice, word);
        uint wbits = WaveActiveBitOr(bits);
        if (wbits != 0u) {
            total += Local_Lights_Word_Scalar_H(position, normal, word, bits, wbits, wrap_diffuse, toon, direction);
        }
    }
    return total;
}
