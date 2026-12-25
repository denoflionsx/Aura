#include "include/pc_artwork.h"
#include "include/pc_vk_render.h"
#include "render/geometry.h"
#include "render/grass.h"
#include "vk/shaders/lighting_constants.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <string_view>

namespace render {
namespace {

static_assert(static_cast<uint32_t>(GrassKind::FallingLeaf) <= kGrassKindMask);

GrassKind Kind(const GrassRoot& root)
{
    return static_cast<GrassKind>((root.Seed >> kGrassKindShift) & kGrassKindMask);
}

bool Is_Field(Ground ground)
{
    return ground == Ground::Meadow || ground == Ground::Mushroom;
}

bool Is_Wooded(Ground ground)
{
    return ground == Ground::Woods || ground == Ground::Moss || ground == Ground::Mushroom;
}

bool Is_Rocky(Ground surface)
{
    return surface == Ground::Bank || surface == Ground::Ruins || surface == Ground::Shrub;
}

bool Is_Palm(const PcVkGround& ground, Ground surface)
{
    return ground.Tree && (surface == Ground::Beach || (surface == Ground::Sand && ground.Name[6] == 'd'));
}

Ground Material(const PcVkGround& ground)
{
    if (!ground.Name) {
        return Ground::Bare;
    }
    const std::string_view name(ground.Name);
    const auto group = name.substr(0, 11);
    const auto atlas = [&](std::string_view prefix, std::string_view variants) {
        return group == prefix && variants.find(name.back()) != std::string_view::npos;
    };
    if (ground.Spring && (name == "TEX_sfcobj1_1" || name == "TEX_sfdobj1_1" || name == "TEX_sfkobj1_1")) {
        return Ground::Shore;
    }
    if (ground.Tree && name == "TEX_sfdobj1_1") {
        return Ground::Beach;
    }
    if (group == "TEX_sfpflo_") {
        return Ground::Meadow;
    }
    if (group == "TEX_sfmflo_") {
        return Ground::Mushroom;
    }
    if (name == "TEX_sfpobj_2" || name == "TEX_sfpobj2_2" || name == "TEX_sfmobj1_1" || name == "TEX_sfmobj2_1") {
        return Ground::Verge;
    }
    if (atlas("TEX_sfkflo_", "2367")) {
        return Ground::Moss;
    }
    if (name == "TEX_sfiflo_5") {
        return Ground::Shrub;
    }
    if (group == "TEX_sfcflo_") {
        return name.back() >= '5' && name.back() <= '7' ? Ground::Desert : Ground::Sand;
    }
    if (group == "TEX_sfdflo_") {
        return name.back() >= '5' ? Ground::Beach : Ground::Sand;
    }
    if (atlas("TEX_sfiflo_", "23678")) {
        return Ground::Gravel;
    }
    if (atlas("TEX_sfgflo_", "4568")) {
        return Ground::Snow;
    }
    if (ground.Width == 64 && atlas("TEX_sd400f0", "01236789")) {
        return Ground::Woods;
    }
    if (atlas("TEX_sr2flo_", "12348") || name == "TEX_sr2obj2_1" ||
        name == "TEX_sr6flo_3" || name == "TEX_sr6obj_3" || name == "TEX_sr6obj_4") {
        return Ground::Bank;
    }
    if (name == "TEX_sr3flo6" || name == "TEX_sr4flo6" || name == "TEX_sr5flo6") {
        return Ground::Pen;
    }
    if (name == "TEX_se3_3fl1") {
        return Ground::Ruins;
    }
    if (name == "TEX_se3_5ob2_2") {
        return Ground::Fence;
    }
    // Plant only on the ground sections of models that also contain vegetation cards.
    if (name == "TEX_sfcobj1_1" || name == "TEX_sfcobj2_1" || name == "TEX_sfdobj1_1" || name == "TEX_sfdobj2_1" ||
        name == "TEX_sfgobj_8" || name == "TEX_sfgobj2_4" || name == "TEX_sfhobj1_1" || name == "TEX_sfhobj2_1" ||
        name == "TEX_sfiobj1_1" || name == "TEX_sfiobj2_1" || name == "TEX_sfkobj1_1" || name == "TEX_sfkobj2_1") {
        return Ground::Tufts;
    }
    return Ground::Bare;
}

uint32_t Hash(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

uint32_t Pack_Snorm(float value)
{
    const int quantized = static_cast<int>(std::round(std::clamp(value, -1.0f, 1.0f) * 127.0f));
    return static_cast<uint8_t>(quantized);
}

uint32_t Pack_Slope(float x, float y)
{
    return Pack_Snorm(x / 1.5f) | (Pack_Snorm(y / 1.5f) << 8);
}

uint32_t Wrap(int value, int period)
{
    if (period && (value < 0 || value >= period)) {
        value %= period;
        if (value < 0) {
            value += period;
        }
    }
    return static_cast<uint32_t>(value);
}

// Periodic, sine-shaped patches, phase in turns.
float Patch_Wave(float phase)
{
    phase -= std::floor(phase + 0.5f);
    const float arc = phase * (8.0f - 16.0f * std::abs(phase));
    return arc * (0.775f + 0.225f * std::abs(arc));
}

// Jittered sites 1.5 m apart, periodic at field boundaries.
uint32_t Clump(float x, float y, int chips, uint32_t field_seed, float& weight)
{
    x /= 150.0f;
    y /= 150.0f;
    const int left = static_cast<int>(std::floor(x));
    const int bottom = static_cast<int>(std::floor(y));
    const int period = chips * 8;
    float closest = 1.0f;
    uint32_t clump = 0;
    for (int row = bottom; row <= bottom + 1; ++row) {
        const uint32_t line = Wrap(row, period) * 0x9e3779b9u ^ field_seed ^ 0x72ab3f17u;
        for (int column = left; column <= left + 1; ++column) {
            const uint32_t seed = Hash(Wrap(column, period) * 0x85ebca6bu ^ line);
            const float dx = x - column + (seed & 255u) * 0.0014f - 0.18f;
            const float dy = y - row + ((seed >> 8) & 255u) * 0.0014f - 0.18f;
            const float squared = dx * dx + dy * dy;
            if (squared < closest) {
                closest = squared;
                clump = seed;
            }
        }
    }
    weight = std::max(0.0f, 1.0f - 2.3f * closest);
    return clump;
}

bool Meadow_Color(int red, int green, int blue, bool hacked)
{
    return hacked ? green - red > 55 : green - red > -16 && green - blue > 39;
}

bool Grassy(const PcVkGround& ground, Ground surface, float u, float v, int red, int green, int blue)
{
    switch (surface) {
    case Ground::Meadow:
    case Ground::Mushroom:
    case Ground::Verge:
        return Meadow_Color(red, green, blue, ground.Hacked);
    case Ground::Moss:
        return green - blue > 27;
    case Ground::Shrub:
        return green - red > (ground.Hacked ? 60 : -18);
    case Ground::Desert:
        return ground.Hacked ? green - blue > 31 && green - red > 37 : green - blue > 60 && red <= green + 8;
    case Ground::Woods:
        return green > 38 && (blue < green || green > red + 20);
    case Ground::Snow:
        return ground.Hacked ? green > red + 48 && blue > green + 6 && green < 189 : green < 178;
    case Ground::Gravel:
        return ground.Hacked ? green > red + 40 && green < 139 && blue > green - 23 : red < 134;
    case Ground::Tufts:
    case Ground::Shore:
    case Ground::Sand:
    case Ground::Beach:
    case Ground::Bank:
        return true;
    case Ground::Pen:
        if (std::min(red, green) - blue <= 44 && !(green - red > 50 && green - blue > 18)) {
            return false;
        }
        if (ground.Name[6] == '3') {
            return u > 0.16f && u < 0.50f && v > 0.5f && v < 0.90f;
        }
        if (ground.Name[6] == '4') {
            return u < 0.405f && v < 0.395f && u + v < 0.60f;
        }
        return u > 0.04f && u < 0.97f && v > 0.07f && v < 0.78f;
    case Ground::Ruins:
        return green - red > 8 && green - blue > 12;
    case Ground::Fence:
        return u > 0.5f && v > 0.5f && green - blue > 55;
    default:
        return false;
    }
}

constexpr uint64_t kGrassColor = 1ull << 48;
constexpr uint64_t kTransparent = 1ull << 56;

uint32_t Sample(const PcVkGround& ground, Ground& surface, float u, float v, const uint64_t* palette)
{
    u -= std::floor(u);
    v -= std::floor(v);
    const int width = static_cast<int>(ground.Width);
    const int height = static_cast<int>(ground.Height);
    const int x = static_cast<int>(u * width);
    const int y = static_cast<int>(v * height);
    auto sample = [&](int step, uint64_t filter) {
        const int columns[] = { std::max(0, x - step), std::min(x, width - 1), std::min(x + step, width - 1) };
        uint64_t sum = 0;
        for (int row : { y - step, y, y + step }) {
            const auto* line = ground.Pixels + std::clamp(row, 0, height - 1) * width;
            for (int column : columns) {
                const uint64_t color = palette[line[column]];
                if (!filter || (color & filter)) {
                    sum += color;
                }
            }
        }
        return sum;
    };
    uint64_t total = sample(2, 0);
    if (total >= kTransparent) {
        return 0;
    }
    int red = (total & 0xffff) / 9;
    int green = ((total >> 16) & 0xffff) / 9;
    int blue = ((total >> 32) & 0xffff) / 9;
    // The two desert flowers are painted into the sand. Hacked maps also have gold lettering.
    if (surface == Ground::Desert && ((ground.Name[11] == '5' && blue > green - 13 && blue > 92 && red > 97 && green < 140)
        || (ground.Name[11] == '7' && green - blue > 76 && red > 151 && green > 150))) {
        surface = Ground::Bloom;
    }
    else if (surface == Ground::Mushroom && !ground.Hacked && (ground.Name[11] == '7' || ground.Name[11] == '8') && red - green > 69) {
        surface = Ground::Waxcap;
    }
    else if (ground.Hacked && (green - red < 22 || green < 54)) {
        return 0;
    }
    else if (!Grassy(ground, surface, u, v, red, green, blue)) {
        if (surface == Ground::Desert) {
            surface = Ground::Sand;
        }
        else if (Is_Field(surface)) {
            surface = Ground::Path;
        }
        else {
            return 0;
        }
    }
    // Filter litter out of the tint without widening the planting mask.
    if (Is_Field(surface)) {
        total = sample(12, kGrassColor);
        const int count = 3 + static_cast<int>(total >> 48);
        red = (red * 3 + static_cast<int>(total & 0xffff)) / count;
        green = (green * 3 + static_cast<int>((total >> 16) & 0xffff)) / count;
        blue = (blue * 3 + static_cast<int>((total >> 32) & 0xffff)) / count;
    }
    return static_cast<uint32_t>(red | (green << 8) | (blue << 16));
}

template<typename Sample>
float Smooth_Noise(float x, float y, Sample sample)
{
    const int left = static_cast<int>(std::floor(x));
    const int bottom = static_cast<int>(std::floor(y));
    auto smooth = [](float t) {
        return t * t * (3.0f - 2.0f * t);
    };
    const float blend = smooth(x - left);
    const float a = sample(left, bottom) * (1.0f - blend) + sample(left + 1, bottom) * blend;
    const float b = sample(left, bottom + 1) * (1.0f - blend) + sample(left + 1, bottom + 1) * blend;
    return a + (b - a) * smooth(y - bottom);
}

float Wind_Noise(float x, float y, int cells)
{
    x *= cells;
    y *= cells;
    return Smooth_Noise(x, y, [&](int column, int row) {
        const uint32_t bits = Hash((column % cells) + (row % cells) * 131u + cells * 163u);
        return (bits & 1u ? x - column : column - x) + (bits & 2u ? y - row : row - y);
    });
}

// Independent 6 m patches with a field-wide abundance bias per species.
float Colony(float x, float y, int period, uint32_t seed)
{
    x += (seed & 255u) / 256.0f;
    y += ((seed >> 8) & 255u) / 256.0f;
    const float noise = Smooth_Noise(x, y, [&](int column, int row) {
        return (Hash(Wrap(column, period) * 0x85ebca6bu ^ Wrap(row, period) * 0x9e3779b9u ^ seed) >> 24) / 255.0f;
    });
    const float abundance = ((seed >> 24) / 255.0f - 0.5f) * 0.21f;
    return std::clamp((noise + abundance - 0.68f) * 5.0f, 0.0f, 1.0f);
}

struct PlantSite {
    const PcVkGround& Source;
    Ground Surface;
    uint32_t Choice;
    bool Shade, Verge;
    float Variation;

    GrassKind Patch_Species(float patch_x, float patch_y, float& height) const;
    std::optional<GrassKind> Ground_Detail(Ground cover, uint32_t color, float weight, float& height) const;
};

GrassKind PlantSite::Patch_Species(float patch_x, float patch_y, float& height) const
{
    GrassKind kind = GrassKind::Turf;
    const bool field = Is_Field(Surface);
    const bool woods = Is_Wooded(Surface);
    const bool bank = Surface == Ground::Bank;
    const bool blooms = bank || field || Surface == Ground::Woods || Surface == Ground::Pen || Surface == Ground::Verge || Surface == Ground::Ruins;
    const bool cool = Source.Hacked || woods || Shade;
    // Overlapping species compete by roll / probability.
    float best = 1.0f;
    auto plant = [&](GrassKind species, float scatter, float peak) {
        const uint32_t channel = Hash(Source.FieldSeed ^ (static_cast<uint32_t>(species) * 0x9e3779b9u));
        const float roll = (Hash(Choice ^ channel) >> 16) / 65536.0f;
        if (roll >= peak * best) {
            return;
        }
        const float probability = scatter + (peak - scatter) * Colony(patch_x, patch_y, Source.FieldChips * 2, channel);
        if (roll < probability * best) {
            best = roll / probability;
            kind = species;
        }
    };
    if (bank) {
        plant(GrassKind::Cotton, 0.008f, 0.44f);
    }
    if (blooms) {
        if (!Verge && !cool) {
            plant(GrassKind::Sunburst, 0.003f, 0.17f);
        }
        plant(cool || Verge ? GrassKind::Violet : GrassKind::CreamFlower, 0.009f, Verge ? 0.78f : 0.59f);
        plant(cool ? GrassKind::CreamFlower : GrassKind::GoldFlower, 0.009f, Verge ? 0.74f : 0.54f);
    }
    if ((Shade || woods || bank) && Verge) {
        plant(GrassKind::Sorrel, 0.036f, 0.83f);
    }
    if (bank || (field && height > 37.0f)) {
        plant(GrassKind::SeedHead, 0.024f, 0.36f);
    }
    if (kind == GrassKind::Cotton) {
        height = 38.0f + 26.0f * Variation;
    }
    else if (kind == GrassKind::Sorrel) {
        height = 7.0f + 8.0f * Variation;
    }
    else if (kind == GrassKind::SeedHead) {
        height += 8.0f + 13.0f * Variation;
    }
    else if (Grass_Stalk(kind)) {
        height += Verge ? 2.0f + 6.0f * Variation : 3.5f + 15.0f * Variation;
        if (kind == GrassKind::Sunburst) {
            height += 14.0f;
        }
    }
    return kind;
}

std::optional<GrassKind> PlantSite::Ground_Detail(Ground cover, uint32_t color, float weight, float& height) const
{
    const float chance = (Choice >> 24) / 256.0f;
    const bool woods = Is_Wooded(Surface);
    if (cover == Ground::Shore || (Source.Spring && chance < 0.23f)) {
        return Choice & 1u ? GrassKind::Shell : GrassKind::Stone;
    }
    if (cover == Ground::Bloom) {
        height = 16.0f + 14.0f * Variation;
        return Source.Name[11] == '5' ? GrassKind::Mallow : GrassKind::GoldFlower;
    }
    if (cover == Ground::Path) {
        height = 5.0f + 6.0f * Variation;
        if (chance < 0.10f) {
            return woods ? GrassKind::Leaf : GrassKind::Stone;
        }
        if (weight < 0.30f || (color & 255u) > ((color >> 8) & 255u) + 32u) {
            return std::nullopt;
        }
        return GrassKind::Turf;
    }
    if (cover == Ground::Snow || cover == Ground::Gravel) {
        return GrassKind::Stone;
    }
    if (cover == Ground::Sand || cover == Ground::Beach) {
        const bool palm = Is_Palm(Source, Surface);
        if (chance > 0.032f + (palm || cover == Ground::Beach ? 0.20f : 0.13f) * weight) {
            return std::nullopt;
        }
        if (palm && (Choice & 2u)) {
            return GrassKind::Leaf;
        }
        if (chance < 0.018f) {
            return GrassKind::Mote;
        }
        return cover == Ground::Beach && (Choice & 1u) ? GrassKind::Shell : GrassKind::Stone;
    }
    if (Surface == Ground::Woods && chance < 0.013f) {
        return GrassKind::FallingLeaf;
    }
    if (chance < 0.026f) {
        return GrassKind::Mote;
    }
    if ((Shade || woods) && chance < (Shade ? 0.32f : 0.17f)) {
        return (Choice & 3u) == 0u ? GrassKind::Chip : GrassKind::Leaf;
    }
    if (Surface == Ground::Pen && chance < 0.22f) {
        return GrassKind::Chip;
    }
    const float threshold = Is_Rocky(Surface) ? 0.18f : Verge ? 0.11f : 0.04f;
    return chance < threshold ? GrassKind::Stone : GrassKind::Turf;
}

uint32_t Root_Color(uint32_t color, const float tint[3], bool short_grass, float vigor, float sweep)
{
    constexpr float shift[] = { 0.069f, 0.012f, -0.054f };
    const float retained = short_grass ? 0.60f : 0.45f;
    uint32_t paint = 0;
    for (int channel = 0; channel < 3; ++channel) {
        const float value = static_cast<float>((color >> (channel * 8)) & 255u);
        const float factor = (1.0f + retained * (tint[channel] - 1.0f)) * (1.0f + vigor * (channel == 0 ? 0.14f : 0.08f) + sweep * shift[channel]);
        paint |= static_cast<uint32_t>(std::min(255.0f, value * factor + 0.5f)) << (channel * 8);
    }
    return paint;
}

uint32_t Baked_Occlusion(const float* tint, float up, float canopy)
{
    const float vcol_luma = 0.299f * tint[0] + 0.587f * tint[1] + 0.114f * tint[2];
    const float crevice_occ = std::clamp((0.92f - vcol_luma) * 0.75f, 0.0f, 0.45f);
    const float slope_occ = std::clamp((1.0f - up) * 0.65f, 0.0f, 0.20f);
    const float total_occ = std::clamp(std::max(canopy, crevice_occ) + 0.5f * slope_occ, 0.0f, 1.0f);
    return static_cast<uint32_t>(total_occ * 31.0f + 0.5f);
}

struct CellRange {
    float Low, High, Origin;
    int First, Last;

    CellRange(float a, float b, float c, float span, float spacing)
    {
        Low = std::min({ a, b, c });
        High = std::max({ a, b, c });
        Origin = span > 0.0f ? std::floor(Low / span) * span : 0.0f;
        First = static_cast<int>(std::floor((Low - Origin) / spacing));
        Last = static_cast<int>(std::floor((High - Origin) / spacing));
    }

    bool Near(float value, float reach) const
    {
        return value >= Low - reach && value <= High + reach;
    }
};

struct Barycentric {
    float A, B, C;

    bool Inside(bool edge_a, bool edge_b, bool edge_c) const
    {
        return (A > 0 || (A == 0 && edge_a)) && (B > 0 || (B == 0 && edge_b)) && (C > 0 || (C == 0 && edge_c));
    }

    float Blend(float a, float b, float c) const
    {
        return A * a + B * b + C * c;
    }
};

uint32_t Pack_Cell(uint32_t column, uint32_t row, uint32_t cell, uint32_t seed, uint32_t clump)
{
    // Thin alternating blocks at long range.
    const uint32_t alternate = ((column ^ row) >> 1u) & 1u;
    const uint32_t turn = (seed >> 16) & 255u;
    const uint32_t rotation = cell ? turn : (turn & ~1u) | alternate;
    return rotation | ((clump >> 8) & 0x7f00u) | (cell << kGrassCellShift);
}

uint32_t Root_Normal(const SurfaceVertex* triangle, Barycentric weights, float& up)
{
    float normal[3];
    for (int axis = 0; axis < 3; ++axis) {
        normal[axis] = weights.Blend(triangle[0].Normal[axis], triangle[1].Normal[axis], triangle[2].Normal[axis]);
    }
    Normalize_Or_Up(normal, 1e-4f);
    if (normal[2] < 0.0f) {
        for (float& component : normal) {
            component = -component;
        }
    }
    up = normal[2];
    return (Pack_Snorm(normal[0]) << 16) | (Pack_Snorm(normal[1]) << 24);
}

} // namespace

bool Grass_Surface(const PcVkGround& ground)
{
    return Material(ground) != Ground::Bare;
}

// Stable triangles on the animated spring, sampled after the game's water morph.
void Lighting::Float_Leaves(const StaticMeshCmd& water, const StaticVertex* vertices)
{
    const uint32_t faces = water.dynamic_vert_count / 3;
    LeafCount = 0;
    for (uint32_t index = 0; index < faces && LeafCount < Leaves.size(); ++index) {
        const uint32_t hash = Hash(SpringSeed ^ (index * 0x9e3779b9u));
        const auto* triangle = vertices + (hash % faces) * 3;
        const auto& a = triangle[0];
        const auto& b = triangle[1];
        const auto& c = triangle[2];
        const float x = (a.px + b.px + c.px) / 3.0f;
        const float y = (a.py + b.py + c.py) / 3.0f;
        if (x * x + y * y > 330.0f * 330.0f) {
            continue;
        }
        const float world_x = water.local_world[12] + x, world_y = water.local_world[13] + y;
        if (std::any_of(Leaves.begin(), Leaves.begin() + LeafCount, [&](const SpringLeaf& leaf) {
            return std::abs(leaf.Position[0] - world_x) < 37.0f && std::abs(leaf.Position[1] - world_y) < 37.0f;
        })) {
            continue;
        }
        const float area = (b.px - a.px) * (c.py - a.py) - (c.px - a.px) * (b.py - a.py);
        if (std::abs(area) < 1.0f) {
            continue;
        }
        const float dx = ((b.pz - a.pz) * (c.py - a.py) - (c.pz - a.pz) * (b.py - a.py)) / area;
        const float dy = ((c.pz - a.pz) * (b.px - a.px) - (b.pz - a.pz) * (c.px - a.px)) / area;
        const float z = (a.pz + b.pz + c.pz) / 3.0f + water.local_world[14] + 0.36f;
        Leaves[LeafCount++] = { { world_x, world_y, z }, Pack_Slope(dx, dy) | (hash & 0xffff0000u) };
    }
}

uint32_t SceneGeometry::Grass_At(const float* position) const
{
    constexpr float radius = 27.0f;
    uint32_t color = 0;
    float nearest = radius * radius;
    for (const auto& range : Ranges) {
        const auto* grass = range.Grass.get();
        if (!grass || position[0] < range.Min[0] - radius || position[0] > range.Max[0] + radius ||
            position[1] < range.Min[1] - radius || position[1] > range.Max[1] + radius) {
            continue;
        }
        const float x = position[0] - range.World[12] + grass->Origin[0];
        const float y = position[1] - range.World[13] + grass->Origin[1];
        for (const auto& group : grass->Groups) {
            if (std::abs(x - group.Center[0]) > group.Extent[0] + radius || std::abs(y - group.Center[1]) > group.Extent[1] + radius) {
                continue;
            }
            for (uint32_t index = group.First; index < group.First + group.Blades; ++index) {
                const auto& root = grass->Roots[index];
                const float dx = x - root.Position[0], dy = y - root.Position[1], dz = position[2] - root.Position[2];
                const float distance = dx * dx + dy * dy + dz * dz;
                if (distance < nearest) {
                    color = root.Color;
                    nearest = distance;
                }
            }
        }
    }
    return color;
}

uint32_t Lighting::Air_Particles(AirParticle* output, const float* eye, float tick, float wind) const
{
    auto visibility = [&](float x, float y, float start, float end) {
        const float dx = x - eye[0], dy = y - eye[1];
        return std::clamp((end * end - dx * dx - dy * dy) / (end * end - start * start), 0.0f, 1.0f);
    };
    uint32_t count = 0;
    for (const auto& step : Steps) {
        const float age = tick - step.Tick;
        if (step.Strength <= 0.0f || age < 0.0f || age >= 22.0f) {
            continue;
        }
        const float x = FieldSpan ? eye[0] + std::remainder(step.Position[0] - eye[0], FieldSpan) : step.Position[0];
        const float y = FieldSpan ? eye[1] + std::remainder(step.Position[1] - eye[1], FieldSpan) : step.Position[1];
        const float fade = visibility(x, y, 1600.0f, 2250.0f);
        if (fade == 0.0f) {
            continue;
        }
        // Material codes from ccEffPawSmoke and the field's default footstep sound.
        const auto surface = step.Surface;
        const bool water = Rain > 0.0f;
        const bool planks = surface == 0x70C0E0 || surface == 0x60B0D0;
        const bool dust = !planks && surface != 0x8080F0 && surface != 0xC0D000 && surface != 0xB0C000;
        const bool powder = surface == 0xE0E0E0 || surface == 0xC0C0C0 || surface == 0xD0D0D0;
        const bool sand = surface == 0x90B0C0;
        const bool hot = surface == 0x20F0;
        const bool grit = sand || surface == 0x6040 || surface == 0x405060;
        const bool grass = step.Grass && !water && !powder && !planks && !sand && !hot;
        const float lift = grass ? 20.0f + (step.Grass >> 24) * 0.42f : water ? 31.0f : hot ? 41.0f : grit || powder ? 24.0f : 12.0f;
        const uint32_t pieces = grass || water || powder ? kFragments : grit ? 6 : 3;
        for (uint32_t index = 0; index < pieces; ++index) {
            const uint32_t seed = Hash(static_cast<uint32_t>(step.Tick) * 311u + index);
            const float a = (seed & 255u) / 255.0f;
            const float b = ((seed >> 8) & 255u) / 255.0f;
            const float spin = (seed >> 24) / 255.0f;
            const float t = age / (grass ? 13.0f + 9.0f * spin : 8.0f + 7.0f * spin);
            if (t >= 1.0f) {
                continue;
            }
            const float alpha = fade * step.Strength * std::min(1.0f, 2.6f * (1.0f - t));
            const bool wash = dust && !grass && !water && index == 0;
            const float turn = step.Angle * (1.0f / 6.2831853f) + 0.5f + (a - 0.5f) * (wash ? 0.20f : 0.80f);
            const float travel = (wash ? 4.0f + (45.0f + 16.0f * b) * t : (6.0f + 103.0f * t) * (0.3f + 0.75f * b)) * step.Strength;
            const float arc = wash ? 0.40f + 0.95f * t : 4.0f * t * (1.0f - t) * (0.55f + 0.54f * spin);
            const float z = step.Position[2] + 3.0f + lift * arc * step.Strength;
            auto& piece = output[count++];
            piece = { { x + travel * Patch_Wave(turn), y - travel * Patch_Wave(turn + 0.25f), z }, 0.86f + 1.07f * b,
                { 0.86f, 0.67f, 0.42f, 0.48f * alpha }, a * 6.28f + 9.0f * t * (spin - 0.5f), 1.0f, 0.42f, 0.0f };
            if (grass) {
                for (int channel = 0; channel < 3; ++channel) {
                    const float pigment = ((step.Grass >> (8 * channel)) & 255u) / 255.0f;
                    piece.Color[channel] = pigment * pigment * (0.94f + 0.88f * b);
                }
                piece.Color[1] *= 1.16f;
                piece.Aspect = 2.3f + 1.6f * b;
                piece.Color[3] = alpha;
                piece.Hardness = 1.0f;
                piece.WindDrift = 14.0f * t;
            }
            else if (water || powder) {
                piece.Color[0] = 0.71f;
                piece.Color[1] = 0.91f;
                piece.Color[2] = 1.0f;
                piece.Aspect = water ? 1.75f : 1.0f;
            }
            else if (hot) {
                piece.Color[0] = 2.4f;
                piece.Color[1] = 0.36f;
                piece.Color[2] = 0.024f;
            }
            else if (planks) {
                piece.Color[3] *= 0.48f;
                piece.Radius *= 0.75f;
            }
            if (wash) {
                piece.Radius = 7.0f + (21.0f + 11.0f * a) * std::sqrt(t);
                piece.Position[2] += 0.30f * piece.Radius;
                piece.Aspect = 0.78f + 0.40f * spin;
                piece.Angle = (b - 0.5f) * 1.75f + 1.4f * t * (spin - 0.5f);
                piece.Color[3] = 0.36f * alpha * std::min(1.0f, 8.0f * t);
                // Negative values encode the dab and its hardness.
                piece.Hardness = -0.14f - static_cast<float>((seed >> 16) & (hot ? 3u : 2u));
                piece.WindDrift = 19.0f * t;
            }
        }
    }
    for (uint32_t index = 0; index < Branches.size() && count < kParticleLimit; ++index) {
        const auto& branch = Branches[index];
        const float fade = visibility(branch[0], branch[1], 2000.0f, 3200.0f);
        if (fade == 0.0f) {
            continue;
        }
        const auto seed = Hash(index + 13u);
        const float size = (seed & 255u) / 255.0f;
        const float phase = tick * (0.0042f + 0.0024f * size) + (seed >> 8) / 16777216.0f;
        const float t = phase - std::floor(phase);
        const float swing = Patch_Wave(t * 3.0f + size);
        const float tilt = Patch_Wave(t * 3.0f + size + 0.25f);
        const float width = 1.0f - 0.62f * tilt * tilt;
        const float flow = wind * t * (150.0f + 175.0f * size);
        const float x = branch[0] + WindDirection[0] * flow + 54.0f * swing;
        const float y = branch[1] + WindDirection[1] * flow + 52.0f * Patch_Wave(t * 2.0f);
        const float z = branch[2] - Leaf_Fall(t, swing, tilt) * (380.0f + 197.0f * size);
        const float alpha = fade * std::min(1.0f, 6.0f * std::min(t, 1.0f - t));
        output[count++] = { { x, y, z }, (6.0f + 2.7f * size) * width, { 0.12f + 0.54f * size, 0.62f, 0.045f, alpha },
            9.0f * t + swing, 1.62f / width, 1.0f, 44.0f };
    }
    return count;
}

void GrassBatch::Group()
{
    static std::atomic<uint64_t> sNextBatchId { 1u };
    BatchId = sNextBatchId.fetch_add(1u, std::memory_order_relaxed);
    Groups.clear();
    if (Roots.empty()) {
        return;
    }
    // Keep groups small enough that a nearby corner can't promote a whole hillside.
    auto split = [&](auto&& self, auto first, auto last) -> void {
        float low[3] { 1e30f, 1e30f, 1e30f }, high[3] { -1e30f, -1e30f, -1e30f };
        for (auto root = first; root != last; ++root) {
            Expand_Bounds(low, high, root->Position);
        }
        const int longest = high[0] - low[0] > high[1] - low[1] ? 0 : 1;
        if (last - first > 160 && high[longest] - low[longest] > 600.0f) {
            const float center = (low[longest] + high[longest]) * 0.5f;
            const auto middle = std::partition(first, last, [&](const GrassRoot& root) { return root.Position[longest] < center; });
            self(self, first, middle);
            self(self, middle, last);
            return;
        }
        const auto detail = std::partition(first, last, [](const GrassRoot& root) { return Kind(root) == GrassKind::Blade; });
        const auto ground = std::partition(detail, last, [](const GrassRoot& root) { return Grass_Stalk(Kind(root)); });
        // Pack the distant survivors first to drop the remaining blades before dispatch.
        const auto middle = std::partition(first, detail, [](const GrassRoot& root) { return Grass_Middle_Cell((root.Seed >> kGrassCellShift) & 3u); });
        const auto sparse = std::partition(first, middle, [](const GrassRoot& root) { return ((root.Seed >> kGrassCellShift) & 3u) == 0u; });
        const auto distant = std::partition(first, sparse, [](const GrassRoot& root) { return (root.Seed & 1u) == 0u; });
        const auto litter = std::partition(ground, last, [](const GrassRoot& root) { return Grass_Litter(Kind(root)); });
        GrassGroup group {};
        group.First = static_cast<uint32_t>(first - Roots.begin());
        group.Blades = static_cast<uint32_t>(detail - first);
        group.Stalks = static_cast<uint32_t>(ground - detail);
        group.Turf = static_cast<uint32_t>(last - ground);
        group.Litter = static_cast<uint32_t>(litter - ground);
        group.Canopy = std::any_of(ground, litter, [](const GrassRoot& root) { return Kind(root) == GrassKind::FallingLeaf; });
        group.MiddleBlades = static_cast<uint32_t>(middle - first);
        group.SparseBlades = static_cast<uint32_t>(sparse - first);
        group.DistantBlades = static_cast<uint32_t>(distant - first);
        for (int axis = 0; axis < 3; ++axis) {
            group.Center[axis] = (high[axis] + low[axis]) * 0.5f;
            group.Extent[axis] = (high[axis] - low[axis]) * 0.5f;
        }
        Groups.push_back(group);
    };
    split(split, Roots.begin(), Roots.end());
}

const MaterialState& Grass_Wind()
{
    static const auto material = [] {
        constexpr int size = 128;
        auto texture = std::make_shared<DecodedTexture>();
        texture->width = texture->height = size;
        texture->rgba.reserve(size * size * 4);
        auto pack = [](float value) { return static_cast<uint8_t>(std::clamp(128.0f + 127.0f * value, 0.0f, 255.0f)); };
        for (int row = 0; row < size; ++row) {
            for (int column = 0; column < size; ++column) {
                auto noise = [&](int cells) { return Wind_Noise(static_cast<float>(column) / size, static_cast<float>(row) / size, cells); };
                const float gust = noise(5) + 0.38f * noise(11);
                const float crosswind = noise(8);
                const float phase = (column * 3 + row) * (6.2831853f / size) + 1.9f * gust;
                const float wave = 0.62f * std::sin(phase) + 0.38f * std::sin(2.0f * phase + crosswind);
                texture->rgba.insert(texture->rgba.end(), { pack(gust), pack(crosswind), pack(noise(26)), pack(wave) });
            }
        }
        texture->content_hash = 14695981039346656037ull;
        for (uint8_t byte : texture->rgba) {
            texture->content_hash = (texture->content_hash ^ byte) * 1099511628211ull;
        }
        MaterialState result;
        result.decoded_tex = texture;
        return result;
    }();
    return material;
}

GrassLayer::GrassLayer(const PcVkGround& source) : ground(source), surface(Material(source))
{
    if (surface == Ground::Bare) {
        return;
    }
    // Unswizzle once. Sum RGB and two masks with one add per texel.
    for (int entry = 0; entry < 256; ++entry) {
        const uint32_t color = ground.Palette[PC_PaletteSlot(entry)];
        const int red = color & 255, green = (color >> 8) & 255, blue = (color >> 16) & 255;
        const uint64_t rgb = red | (green << 16) | (static_cast<uint64_t>(blue) << 32);
        const uint64_t mask = Meadow_Color(red, green, blue, ground.Hacked) ? kGrassColor : 0;
        palette[entry] = (color >> 24) < 96 ? kTransparent : rgb | mask;
    }
}

void GrassLayer::Plant(
    std::vector<GrassRoot>& roots, const SurfaceVertex* triangle, unsigned index, const uint8_t* colors, int density_percent,
    const std::vector<GrassPatch>& patches, const std::vector<GrassClearing>& clearings
)
{
    if (surface == Ground::Bare || density_percent <= 0) {
        return;
    }
    const float* a = triangle[0].Position;
    const float* b = triangle[1].Position;
    const float* c = triangle[2].Position;
    float face[3];
    Face_Normal(face, a, b, c);
    const float area = face[2];

    // Spring rims and submerged basins share a material.
    if (std::abs(area) < 1.0f || (ground.Spring && (a[2] != 0.0f || b[2] != 0.0f || c[2] != 0.0f))) {
        return;
    }

    // Assign shared edges by winding.
    auto owns = [&](const float* start, const float* end) {
        return (start[1] < end[1] || (start[1] == end[1] && start[0] < end[0])) == (area > 0.0f);
    };
    const bool edge_a = owns(b, c), edge_b = owns(c, a), edge_c = owns(a, b);
    const uint32_t packed_slope = Pack_Slope(-face[0] / area, -face[1] / area);

    // Match the strip winding in PC_VkLightSurface.
    const unsigned first = index - 2;
    const unsigned second = (index & 1u) ? index : index - 1;
    const unsigned third = (index & 1u) ? index - 1 : index;

    const bool palm = Is_Palm(ground, surface);
    const bool field = Is_Field(surface);
    const bool canopy = palm || (ground.Tree && field);
    const float canopy_radius = palm ? 335.0f : 504.0f;
    const uint32_t leaf_width = palm ? 3u : 12u;
    const uint32_t blade_width = Is_Wooded(surface) ? 14u : Is_Rocky(surface) ? 2u : 8u;
    const bool short_grass = surface == Ground::Woods || surface == Ground::Ruins || surface == Ground::Moss || surface == Ground::Verge;
    const bool sparse = surface == Ground::Gravel || surface == Ground::Snow || surface == Ground::Shore || surface == Ground::Sand || surface == Ground::Beach;

    constexpr float chip = 1200.0f;
    constexpr float phase = 1.0f / chip;
    const float scale = std::sqrt(density_percent * 0.01f);
    const int density = 2 * static_cast<int>((short_grass ? 19 : 20) * scale + 0.5f);
    const float spacing = chip / density;
    const float field_phase = phase / (ground.FieldChips ? ground.FieldChips : 8);
    const float offset = (Hash(ground.FieldSeed) & 255u) * (1.0f / 256.0f);
    if (field && ground.FieldChips && !roots.capacity()) {
        roots.reserve(density * density);
    }

    // Wrap before interpolation so shared edges give identical UVs and heights.
    const int period = ground.FieldChips * density;
    const float span = ground.FieldChips * chip;
    const CellRange columns(a[0], b[0], c[0], span, spacing);
    const CellRange rows(a[1], b[1], c[1], span, spacing);

    constexpr float patch_radius = 62.0f, patch_variation = 0.16f;
    constexpr float reach = patch_radius + patch_variation * 255.0f;
    nearby.clear();
    for (const auto& plant : patches) {
        if (columns.Near(plant[0], reach) && rows.Near(plant[1], reach)) {
            nearby.push_back({ plant[0] - columns.Origin, plant[1] - rows.Origin, plant[2] });
        }
    }
    if (surface == Ground::Tufts && nearby.empty()) {
        return;
    }

    for (int row = rows.First; row <= rows.Last; ++row) {
        const uint32_t wrapped_row = Wrap(row, period);
        for (int column = columns.First; column <= columns.Last; ++column) {
            // Reserve one cell per 2x2 block for turf or litter.
            const uint32_t wrapped_column = Wrap(column, period);
            const uint32_t block = Hash((wrapped_column & ~1u) ^ ((wrapped_row & ~1u) * 0x27d4eb2du));
            const uint32_t cell = ((column & 1) | ((row & 1) << 1)) ^ (block & 3u);
            const uint32_t seed = Hash(wrapped_column * 0x9e3779b9u ^ wrapped_row * 0x85ebca6bu ^ ground.FieldSeed);
            const bool detail = cell == 1u;
            const uint32_t choice = detail ? Hash(seed ^ 0x68179c25u) : 0u;
            const float chance = (choice >> 24) / 256.0f;
            const bool needs_tuft = surface == Ground::Tufts || (sparse && (!detail || chance >= 0.24f));
            if (needs_tuft && nearby.empty()) {
                continue;
            }
            const float x = spacing * (column + 0.06f + (seed & 255u) * (0.88f / 255.0f));
            const float y = spacing * (row + 0.06f + ((seed >> 8) & 255u) * (0.88f / 255.0f));

            // Evaluate all three edges directly so both owners get the same rounded result.
            const float ax = a[0] - columns.Origin - x, ay = a[1] - rows.Origin - y;
            const float bx = b[0] - columns.Origin - x, by = b[1] - rows.Origin - y;
            const float cx = c[0] - columns.Origin - x, cy = c[1] - rows.Origin - y;
            const Barycentric weights { (bx * cy - by * cx) / area, (cx * ay - cy * ax) / area, (ax * by - ay * bx) / area };
            if (!weights.Inside(edge_a, edge_b, edge_c)) {
                continue;
            }
            const float z = weights.Blend(a[2], b[2], c[2]) + (ground.Quadrant >= 0 ? 2.5f : 0.0f);

            float canopy_distance_sq = 0.0f;
            if (canopy) {
                const float dx = x - (std::floor(x / chip) + 0.5f) * chip;
                const float dy = y - (std::floor(y / chip) + 0.5f) * chip;
                canopy_distance_sq = dx * dx + dy * dy;
            }

            const float radius = patch_radius + patch_variation * (seed >> 24);
            const bool tuft = std::any_of(nearby.begin(), nearby.end(), [&](const GrassPatch& plant) {
                const float dx = plant[0] - x, dy = plant[1] - y;
                return std::abs(plant[2] - z) < 24.0f && dx * dx + dy * dy < radius * radius;
            });
            if (!tuft && needs_tuft) {
                continue;
            }

            auto interpolate = [&](const auto* values, int stride, int channel) {
                return weights.Blend(values[first * stride + channel], values[second * stride + channel], values[third * stride + channel]);
            };
            Ground cover = tuft ? Ground::Tufts : surface;
            const float u = interpolate(ground.Coordinates, 2, 0) / 256.0f;
            const float v = interpolate(ground.Coordinates, 2, 1) / 256.0f;
            const uint32_t color = Sample(ground, cover, u, v, palette);
            if (!color) {
                continue;
            }

            // A tree can drop leaves on a path without requiring plantable grass.
            if (canopy && detail && chance < 0.066f && canopy_distance_sq < canopy_radius * canopy_radius) {
                const uint32_t pigment = palm ? 0x185A90ADu : surface == Ground::Mushroom ? 0x182263D5u : 0x182BA26Fu;
                const uint32_t flags = (seed & 32767u) | (leaf_width << kGrassBreadthShift) | (static_cast<uint32_t>(GrassKind::FallingLeaf) << kGrassKindShift);
                roots.push_back({ { x + columns.Origin, y + rows.Origin, z }, pigment, flags, packed_slope });
            }

            const bool path = cover == Ground::Path || cover == Ground::Sand || cover == Ground::Beach;
            if ((!detail && (path || cover == Ground::Bloom)) || (path && chance >= 0.24f)) {
                continue;
            }

            const float variation = (seed >> 24) / 255.0f;
            float weight;
            const uint32_t clump = Clump(x, y, ground.FieldChips, ground.FieldSeed, weight);
            const float vigor = weight * ((clump >> 24) / 255.0f - 0.35f);

            float sweep = 0.0f, patch = 0.0f;
            if (tuft || (!sparse && !path)) {
                const float warp = Patch_Wave((13 * x + 7 * y) * field_phase + offset) * (1.0f / 6.2831853f);
                sweep = Patch_Wave((5 * x - 9 * y) * field_phase + 1.6f * warp + offset);
                patch = Patch_Wave((x + 2 * y) * phase + warp) * Patch_Wave((2 * x - y) * phase + 1.6f * warp);
            }

            float tint[3];
            for (int channel = 0; channel < 3; ++channel) {
                tint[channel] = interpolate(colors, 4, channel) / 128.0f;
            }
            const uint32_t paint = Root_Color(color, tint, short_grass || tuft, vigor, field && !path ? sweep : 0.0f);

            float height;
            float canopy_occ = 0.0f;
            float growth_limit = 1.0f;
            if (field && !tuft && !path) {
                const float foliage = static_cast<float>((paint >> 8) & 255u);
                const float growth = std::clamp(0.58f + (foliage - 130.0f) * 0.003f + patch * 0.59f + vigor * 0.35f, 0.0f, 1.0f);
                height = (18.0f + (surface == Ground::Meadow ? 59.0f : 38.0f) * growth) * (0.86f + 0.28f * variation);
                if (ground.Tree) {
                    growth_limit = std::clamp((canopy_distance_sq - 40000.0f) / 160000.0f + 0.18f * patch, 0.0f, 1.0f);
                    canopy_occ = (1.0f - growth_limit) * 0.42f;
                }
                for (const auto& clearing : clearings) {
                    const float dx = x - (clearing.X - columns.Origin), dy = y - (clearing.Y - rows.Origin);
                    const float margin = std::sqrt(dx * dx + dy * dy) - clearing.Radius;
                    const float edge = (margin + 110.0f + 95.0f * patch + 120.0f * vigor + 80.0f * (variation - 0.5f)) / 390.0f;
                    growth_limit = std::min(growth_limit, std::max(0.0f, edge));
                }
                height = (10.0f + 9.0f * variation) * (1.0f - growth_limit) + height * growth_limit;
            }
            else {
                height = (short_grass || tuft ? 13.0f : 24.0f) * (0.61f + 0.71f * variation + 0.35f * patch + 0.34f * vigor);
            }
            if (cover == Ground::Pen) {
                height *= 0.64f;
            }

            GrassKind kind = GrassKind::Blade;
            if (cover == Ground::Waxcap) {
                kind = GrassKind::Waxcap;
                height = 10.0f + 11.0f * variation;
            }
            else if (detail) {
                const bool shade = canopy_occ > 0.08f || surface == Ground::Woods || surface == Ground::Moss;
                const bool verge = height < 26.0f || growth_limit < 0.55f;
                const PlantSite site { ground, surface, choice, shade, verge, variation };
                const auto species = site.Ground_Detail(cover, color, weight, height);
                if (!species) {
                    continue;
                }
                kind = *species;
                if (kind == GrassKind::Turf && !path && !tuft && growth_limit > 0.16f) {
                    const float patch_x = x / 600.0f + 0.20f * sweep;
                    const float patch_y = y / 600.0f + 0.14f * patch;
                    kind = site.Patch_Species(patch_x, patch_y, height);
                }
                if (kind == GrassKind::Turf) {
                    height = std::min(height * 0.86f, 16.0f + 16.0f * variation);
                }
            }

            float up;
            const uint32_t normal = packed_slope | Root_Normal(triangle, weights, up);
            const uint32_t baked_occ = Baked_Occlusion(tint, up, canopy_occ);
            const uint32_t width = field && !tuft ? (clump >> 4) & 15u : blade_width;
            const uint32_t breadth = kind == GrassKind::Leaf ? leaf_width : width;
            const uint32_t flags = Pack_Cell(wrapped_column, wrapped_row, cell, seed, clump)
                | (breadth << kGrassBreadthShift) | (static_cast<uint32_t>(kind) << kGrassKindShift)
                | (baked_occ << kGrassAoShift) | (static_cast<uint32_t>(tuft) << kGrassTuftShift);
            const uint32_t size = std::min(255u, static_cast<uint32_t>(height * 2.0f));
            roots.push_back({ { x + columns.Origin, y + rows.Origin, z }, paint | (size << 24), flags, normal });
        }
    }
}

} // namespace render
