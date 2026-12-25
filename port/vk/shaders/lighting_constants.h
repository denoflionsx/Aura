#pragma once

// Shared by C++ and Slang.
static const int kProbeX = 32;
static const int kProbeY = 32;
static const int kProbeZ = 12;
static const int kProbeCount = kProbeX * kProbeY * kProbeZ;
static const int kOctInner = 6;
static const int kOctTile = kOctInner + 2;
static const int kOctCols = 128;
static const int kOctRows = kProbeCount / kOctCols;
static const int kShaftX = 64;
static const int kShaftY = 64;
static const int kShaftZ = 24;
static const float kShaftMinDepth = 0.0008f;
static const float kShaftRange = 4800.0f;
static const float kStrokeSpacing = 1530.0f;
static const int kSurfelLinks = 48;
static const int kProbeLinks = 24;
static const int kLightSlices = 48;
// Low bits count overlapping stencil shadows. The upper bits encode toon outline opacity.
static const int kShadowBits = 5;
static const int kInkMax = (1 << (8 - kShadowBits)) - 1;
static const int kCapsuleTiles = 192;
static const float kCapsuleReach = 3.2f;
static const int kMaxLights = 128;
static const int kMaxCapsules = 128;
static const int kLightWords = (kMaxLights + 31) / 32;
static const int kCapsuleWords = (kMaxCapsules + 31) / 32;
static const int kMaxLocalShadows = 4;
static const int kBakeFlagField = 1;
static const int kBvhStackMax = 18;

static const int kSoftActors = 1;
static const int kSkyboxAmbient = 2;
static const int kShadowHatching = 4;
static const int kToonActors = 8;
static const int kStylizedStreaks = 16;
static const int kCostumeAtlas = 32;
static const int kCelRows = 5;
static const int kCelWidth = 128;

static const float kGrassLodHeight = 0.54f; // Keep bends visible from above.
static const int kGrassNear = 645;
static const int kGrassMiddle = 1340;
static const int kGrassThinStart = 1800;
static const int kGrassThinEnd = 3200;
static const int kGrassSparseEnd = 7200;
static const int kGrassDistantEnd = 9500;
static const int kGrassFogFade = 200;
static const int kGrassDetailEnd = 3200;
static const int kGrassGroundEnd = 1400;
static const int kNearBlades = 0;
static const int kMiddleBlades = 1;
static const int kDistantBlades = 2;
static const int kStalkMesh = 3;
static const int kGroundMesh = 4;
static const int kGrassBuckets = kGroundMesh + 1;
static const int kGrassChunk = 64;
static const int kGrassLocalLights = 1 << 8;
static const int kGrassLeaves = 1 << 9;
static const int kGrassAir = kGrassBuckets;
static const int kGrassMotes = 2304;
static const int kGrassBucketShift = 8; // Draw key bits 8-10.
// High vertex bits address the instance range without drawIndirectFirstInstance.
static const int kGrassVertexStride = 64;
static const int kGrassContacts = 32;
static const int kSpringLeaves = 8;
static const int kGrassBreadthShift = 15;
static const int kGrassKindShift = 19;
static const int kGrassCellShift = 24;
static const int kGrassKindMask = (1 << (kGrassCellShift - kGrassKindShift)) - 1;
static const int kGrassAoShift = 26;
static const int kGrassTuftShift = 31;

inline bool Grass_Middle_Cell(int cell)
{
    return cell == 0 || cell == 3;
}

enum class AirKind { Dust, Ash, Sand, Snow, Spores };

inline float Wind_Phase(float seconds, float rain)
{
    return seconds * (1.0f + 0.65f * rain) * 0.072f;
}

// Three swings per fall. Descend faster edge-on.
inline float Leaf_Fall(float cycle, float swing, float tilt)
{
    return cycle + 0.12f * cycle * (1.0f - cycle) * swing * tilt;
}

// Lift peaks as a footprint fades to 3/4 strength. No lift at rest.
inline float Leaf_Lift(float strength)
{
    return (256.0f / 27.0f) * strength * strength * strength * (1.0f - strength);
}

enum class GrassKind {
    Blade, Turf, Sorrel, Waxcap, GoldFlower, CreamFlower, Violet, Sunburst, Mallow, Cotton, SeedHead, Leaf, Chip, Stone, Shell, Mote, FallingLeaf
};

inline bool Grass_Stalk(GrassKind kind)
{
    return kind >= GrassKind::GoldFlower && kind <= GrassKind::SeedHead;
}

inline bool Grass_Litter(GrassKind kind)
{
    return (kind >= GrassKind::Leaf && kind <= GrassKind::Shell) || kind == GrassKind::FallingLeaf;
}
