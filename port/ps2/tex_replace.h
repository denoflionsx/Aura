// Texture replacement from texture packs: see tex_replace.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gs::texrep {

// An imported texture's large image (gltf.cpp writes it beside the texture, "hd" in ccs.json): the
// replacement of the texture whose game image (an indexed PNG on disk, `bits` 4 or 8) is
// texture_png, read from hd_png (on disk) when first drawn. False (why) when texture_png doesn't read.
bool add_hd(const std::string& texture_png, const std::string& hd_png, uint32_t bits, std::string* why);

// Whether any mod has a texture pack (textures/<key>.png) and packs aren't off.
bool active();

// Takes a title logo's pixels (512x256, 4 bits, as the game uploads them) as one that Aura's logo is
// drawn over, beside the US, European and Japanese ones known by key.
void add_logo(const uint8_t* pixels);

// Whether a texture of this size could have a replacement: a pack's, or the title's logo (Aura's,
// built in). False for nearly all of them without packs, whose indices needn't be hashed then.
bool may_replace_size(uint32_t w, uint32_t h, uint32_t bits);

// Lock-free fast filter: false means definitely no whole or region replacement for this texture.
bool may_have_replacement(uint64_t key, uint32_t w, uint32_t h, uint32_t bits);

// Lock-free check: true if any region replacement exists for textures of this size and bit depth.
bool has_regions_for(uint32_t w, uint32_t h, uint32_t bits);

// Monotonic counter incremented whenever a background PNG finishes decoding.
uint64_t ready_generation();

// Whether what a pending lookup of texture key waited for is decoded now (it can be made again).
bool ready(uint64_t key);

// The replacement for a texture of key `key` (tex_dump.h), w x h, 4 or 8 bits, its indices `idx`
// (one byte each, for region replacements), drawn with `palette` (256 A8B8G8R8): its colours,
// (w * scale) x (h * scale), and an id naming them (key, palette, regions); null when there's
// none, or (pending) while a PNG it needs is still being decoded.
std::shared_ptr<const std::vector<uint32_t>> lookup(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* idx, const uint32_t* palette, int* scale,
    uint64_t* id, bool* pending, bool* ignores_palette = nullptr);

} // namespace gs::texrep
