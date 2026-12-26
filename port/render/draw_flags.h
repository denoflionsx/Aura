#pragma once

#ifdef __cplusplus
#include <cstdint>
#endif

// Per-draw flags shared by UI and mesh materials.
namespace DrawFlag {
static const uint32_t Lit = 1u << 0;
static const uint32_t Textured = 1u << 1;
static const uint32_t TextureShift = 2;
static const uint32_t Water = 1u << 4;
static const uint32_t Mc04 = 1u << 5;
static const uint32_t NoVertexColor = 1u << 6;
static const uint32_t AlphaShift = 7;
static const uint32_t ColorPass = 1u << 10;
static const uint32_t AlphaTest = 1u << 11;
static const uint32_t TextureAlpha = 1u << 12;
static const uint32_t Skinned = 1u << 13;
static const uint32_t FixedAlpha = 1u << 14;
static const uint32_t ClampShift = 15;
static const uint32_t SkipZero = 1u << 19;
static const uint32_t Fog = 1u << 21;
static const uint32_t HdrTexture = 1u << 22;
static const uint32_t Surface = 1u << 23;
static const uint32_t Staged = 1u << 24;
static const uint32_t ActorBlend = 1u << 25;
}

// Vulkan specialization constant 0. Bit 2 selects a different feature for UI draws.
namespace DrawFeature {
static const uint32_t NoTest = 1u << 0;
static const uint32_t Modulate = 1u << 1;
static const uint32_t SharpEffect = 1u << 2;
static const uint32_t Lit = 1u << 2;
static const uint32_t Compact = 1u << 3;
static const uint32_t Grass = 1u << 4;
static const uint32_t DepthOnly = 1u << 6;
static const uint32_t CutoutDepth = DepthOnly | (1u << 5);
static const uint32_t Scenery = 1u << 7;
static const uint32_t SimpleProbes = 1u << 10;
static const uint32_t HeightFog = 1u << 11;
static const uint32_t HdrTarget = 1u << 12;
static const uint32_t HdrAdditive = 1u << 13;
static const uint32_t HdrLinearBlend = 1u << 14;
static const uint32_t HdrAlphaBlend = 1u << 15;
static const uint32_t FogOnly = 1u << 16;
static const uint32_t ToonActor = 1u << 17;
static const uint32_t Opaque = 1u << 18; // Explicit depth shaders only.
}

namespace MeshFlag {
static const uint32_t BakedField = 1u << 0;
static const uint32_t FaceHead = 1u << 1;
static const uint32_t Banner = 1u << 2;
static const uint32_t Dynamic = 1u << 3;
static const uint32_t SoftFringe = 1u << 4;
static const uint32_t Water = 1u << 5;
static const uint32_t FogOnly = 1u << 6;
static const uint32_t BlendAdd = 1u << 7;
static const uint32_t Sky = 1u << 8;
static const uint32_t Actor = 1u << 9;
static const uint32_t Hair = 1u << 10;
static const uint32_t Metal = 1u << 11;
static const uint32_t Enemy = 1u << 12;
static const uint32_t Foliage = 1u << 13;
static const uint32_t FadingProp = 1u << 14;
static const uint32_t HeadLocal = 1u << 15;

#ifdef __cplusplus
// Toon actors reuse the capsule ID for mask and hairstyle indices.
constexpr uint32_t Costume(uint32_t mask, uint32_t hair)
{
    return (mask << 16) | (hair << 24);
}
#endif
}

namespace PostFeature {
static const uint32_t Contact = 1u << 0;
static const uint32_t Dof = 1u << 1;
static const uint32_t Painterly = 1u << 2;
static const uint32_t SampleZero = 1u << 3;
}
