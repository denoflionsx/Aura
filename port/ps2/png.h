#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ps2 {

struct PngImage {
    uint32_t Width = 0, Height = 0;
    bool AlphaChannel = false;
    std::vector<uint8_t> Indices;
    std::vector<uint32_t> Pixels, Palette;

    enum class Mode { Color, Indexed, Texture, Surface };

    bool Indexed() const
    {
        return !Indices.empty();
    }

    // Texture packs accept a uniform integer scale of 1x to 8x.
    uint32_t Scale_For(uint32_t width, uint32_t height) const
    {
        const uint32_t scale = width ? Width / width : 0;
        return scale <= 8 && Width == width * scale && Height == height * scale ? scale : 0;
    }

    // Color expands indices. Texture preserves indices and uses GS alpha. Surface requires RGBA.
    bool Decode(const uint8_t* data, size_t size, uint32_t limit, Mode mode, std::string& error);
};

std::vector<uint8_t> Encode_Png(uint32_t width, uint32_t height, int channels, const std::vector<uint8_t>& pixels,
    const std::vector<uint32_t>& palette = {}, bool gs_alpha = false);

} // namespace ps2
