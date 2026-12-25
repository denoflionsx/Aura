// Texture replacement from texture packs: see tex_replace.cpp.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gs::texrep {

// An imported texture's large image (gltf.cpp writes it beside the texture, "hd" in ccs.json): the
// replacement of the texture whose game image (an indexed PNG on disk, `bits` 4 or 8) is
// texture_png, read from hd_png (on disk) when first drawn. False (why) when texture_png doesn't read.
bool add_hd(const std::string& texture_png, const std::string& hd_png, uint32_t bits, std::string* why);

struct SurfaceMap {
    uint32_t Width, Height;
    std::vector<uint32_t> Pixels;
};

constexpr uint64_t Content_Hash(uint64_t id)
{
    return (id * 0x9e3779b97f4a7c15ull) ^ 0x4844544558000001ull;
}

using ImageReserve = std::function<void(uint32_t, uint32_t, bool, uint64_t, std::weak_ptr<const std::vector<uint32_t>>)>;
void Set_Texture_Reserve(ImageReserve reserve);

// Whether texture packs are available and enabled.
bool active();

// Takes a title logo's pixels (512x256, 4 bits, as the game uploads them) as one that Aura's logo is
// drawn over, beside the US, European and Japanese ones known by key.
void add_logo(const uint8_t* pixels);

// Whether a texture of this size could have a replacement: a pack's, or the title's logo (Aura's,
// built in). False for nearly all of them without packs, whose indices needn't be hashed then.
bool may_replace_size(uint32_t w, uint32_t h, uint32_t bits);
void Wait_For_Surfaces();

// Base mip and upload-order CLUT, as loaded from CCS.
bool Preload_Surface(uint32_t width, uint32_t height, uint32_t bits, const uint8_t* pixels, const uint32_t* colors);

// Lock-free fast filter: false means definitely no whole or region replacement for this texture.
bool may_have_replacement(uint64_t key, uint32_t w, uint32_t h, uint32_t bits);

// Lock-free check: true if any region replacement exists for textures of this size and bit depth.
bool has_regions_for(uint32_t w, uint32_t h, uint32_t bits);

// Monotonic counter incremented whenever a background PNG finishes decoding.
uint64_t ready_generation();

// Retry a pending lookup once its file or regions are ready.
bool ready(uint64_t key);

// Pixels cover (width * Scale) by (height * Scale). While pending, poll ready(Id).
struct Replacement {
    std::shared_ptr<const std::vector<uint32_t>> Pixels;
    std::shared_ptr<const std::vector<uint8_t>> Toon;
    std::shared_ptr<const SurfaceMap> Surface;
    uint64_t Id = 0;
    int Scale = 1;
    bool Pending = false;
    bool IgnoresPalette = false;
};

Replacement lookup(uint64_t key, uint32_t width, uint32_t height, uint32_t bits, const uint8_t* indices, const uint32_t* palette, bool toon = false);

} // namespace gs::texrep
