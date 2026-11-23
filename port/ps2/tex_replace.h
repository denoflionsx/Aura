// Texture replacement from texture packs: see tex_replace.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace gs::texrep {

// Whether any mod has a texture pack (textures/<key>.png) and packs aren't off.
bool active();

// Whether what a pending lookup of texture key waited for is decoded now (it can be made again).
bool ready(uint64_t key);

// The replacement for a texture of key `key` (tex_dump.h), w x h, 4 or 8 bits, its indices `idx`
// (one byte each, for region replacements), drawn with `palette` (256 A8B8G8R8): its colours,
// (w * scale) x (h * scale), and an id naming them (key, palette, regions); null when there's
// none, or (pending) while a PNG it needs is still being decoded.
std::shared_ptr<const std::vector<uint32_t>> lookup(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* idx, const uint32_t* palette, int* scale,
    uint64_t* id, bool* pending);

} // namespace gs::texrep
