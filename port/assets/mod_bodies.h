// What bodies.json gives the rest of the program besides numbers and names: a body's portrait.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace assets {

// A mod body's portrait laid out as the game's (menu/XWIN_F00.CCS): 128x128 with the face in its
// round frame. Rows are stored from the bottom up and alpha is the GS's (128 opaque), as there.
struct BodyPortrait {
    static constexpr int kSize = 128, kScale = 4;
    std::vector<uint8_t> indices;                       // kSize x kSize
    std::vector<uint32_t> palette;                      // 256 colours
    std::shared_ptr<const std::vector<uint32_t>> large; // the same picture, kScale times as large
};

// Mod body i's (0: body 18), read on first use; null when it has none or it doesn't read.
const BodyPortrait* mod_body_portrait(int i);

// Shared looks (looks.h: kPortrait): the square around the round frame, kPortraitShared a side, RGBA rows
// from the top, and a portrait made from one. Nothing outside the frame is kept, whatever is sent.
constexpr int kPortraitShared = 328;
constexpr size_t kPortraitBytes = static_cast<size_t>(kPortraitShared) * kPortraitShared * 4;
std::vector<uint8_t> portrait_pixels(const BodyPortrait& p);
std::unique_ptr<BodyPortrait> portrait_from(const uint8_t* rgba); // (kPortraitBytes of it)
void portrait_drop(const BodyPortrait& p);                        // one from portrait_from is let go

} // namespace assets
