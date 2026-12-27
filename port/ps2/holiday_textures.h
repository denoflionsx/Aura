// The towns' textures in the holidays' seasons: see holiday_textures.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace gs::holiday {

// Whether a texture of this size could be one the season changes (false out of season).
bool may_paint_size(uint32_t w, uint32_t h, uint32_t bits);

// Whether the season changes the texture of this key (tex_dump.h).
bool paints(uint64_t key, uint32_t w, uint32_t h, uint32_t bits);

// The season's version of it, (w * *scale) x (h * *scale): painted over `over` (a texture pack's,
// at *scale) or, null, over the texture itself (idx, palette), enlarged (*scale is set).
std::shared_ptr<std::vector<uint32_t>> paint(uint64_t key, uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* palette, const std::vector<uint32_t>* over, int* scale);

// The mean colour of the season's version of a game texture in memory (idx, and its palette as the
// GS has it stored), for lighting that goes by a texture's colours; 0 if the season leaves it as it is.
uint32_t painted_mean(uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* stored_palette);

// A decoration's own full-size texture, a PNG (upright; the decorations' file holds a small one of
// this key). False for any other texture.
bool prop_png(uint64_t key, std::vector<uint8_t>* png);

// And when this key is the crisis towns' version of it: that texture (px, pw x ph) corrupted as the
// small one (idx, palette) is. Both have their bottom row first.
void corrupt(uint64_t key, std::vector<uint32_t>& px, uint32_t pw, uint32_t ph, uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* palette);

} // namespace gs::holiday
