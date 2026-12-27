// Texture replacement from texture packs: see tex_replace.cpp.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps2 { struct PngImage; }

namespace gs::texrep {

// Imported HD textures retain the original indices for palette changes.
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
bool Load_Atlas(const char* path, uint32_t width, uint32_t height, ps2::PngImage& image);

// Register a packed 512x256, 4-bit title logo.
void add_logo(const uint8_t* pixels);

// A picture made while the game runs, drawn for the texture with this key (tex_dump.h) whether or
// not there are texture packs: Scale times its size, laid out and with alpha as a texture's.
void add_picture(uint64_t key, uint32_t width, uint32_t height, uint32_t bits, int scale, std::shared_ptr<const std::vector<uint32_t>> pixels);
void remove_picture(uint64_t key); // (one of the times it was added)

// Check size before hashing the index data.
bool may_replace_size(uint32_t w, uint32_t h, uint32_t bits);

// Base mip and upload-order CLUT, as loaded from CCS.
bool Preload_Surface(uint32_t width, uint32_t height, uint32_t bits, const uint8_t* pixels, const uint32_t* colors);
void Wait_For_Surfaces();

bool may_have_replacement(uint64_t key, uint32_t w, uint32_t h, uint32_t bits);
bool has_regions_for(uint32_t w, uint32_t h, uint32_t bits);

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
