// Resource bindings, shared by the shaders. Vulkan (SPIR-V) uses push constants and combined image
// samplers. The web build's WebGPU (WGSL, compiled with -DIMOQ_WGSL: docs/web.md) has neither:
// push constants become a uniform buffer in group 1 (after the textures' group 0; the mesh
// shader, the only one with two groups, has none), and each combined sampler becomes a texture at
// binding 2n and its sampler at 2n + 1 (Slang splits it), so neighbours don't overlap.
#pragma once

// CLIP_Y / FLIP_CLIP_Y(v): a vertex shader's clip position (an expression / a statement on a variable). WebGPU's y points up where Vulkan's points down (the
// viewport, scissors and texture coordinates both put y down), so the WGSL flips it.
#ifdef IMOQ_WGSL
#define CLIP_Y(p) ((p) * float4(1.0, -1.0, 1.0, 1.0))
#define FLIP_CLIP_Y(v) v.y = -v.y
#define PUSH_CONSTANTS [[vk::binding(0, 1)]]
#define TEXTURE_0(set) [[vk::binding(0, set)]]
#define TEXTURE_1(set) [[vk::binding(2, set)]]
#define TEXTURE_2(set) [[vk::binding(4, set)]]
#else
#define CLIP_Y(p) (p)
#define FLIP_CLIP_Y(v)
#define PUSH_CONSTANTS [[vk::push_constant]]
#define TEXTURE_0(set) [[vk::binding(0, set)]]
#define TEXTURE_1(set) [[vk::binding(1, set)]]
#define TEXTURE_2(set) [[vk::binding(2, set)]]
#endif

// Vulkan specializes the mesh and UI fragment shaders per pipeline.
#ifdef IMOQ_WGSL
static const uint kFeatures = 0;
#else
[[vk::constant_id(0)]] const uint kFeatures = 0;
#endif
static const bool kAlphaTest = (kFeatures & 1u) == 0;
static const bool kModulate = (kFeatures & 2u) != 0;
