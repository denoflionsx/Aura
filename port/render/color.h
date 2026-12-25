#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace render {

inline float Luminance(const float color[3])
{
    return 0.2126f * color[0] + 0.7152f * color[1] + 0.0722f * color[2];
}

inline float Peak(const float color[3])
{
    return std::max({ color[0], color[1], color[2] });
}

inline void Srgb_To_Linear(const float source[3], float destination[3])
{
    for (int channel = 0; channel < 3; ++channel) {
        const float value = std::max(source[channel], 0.0f);
        destination[channel] = value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
    }
}

inline void Unpack_RGB(uint32_t color, float rgb[3])
{
    for (int channel = 0; channel < 3; ++channel) {
        rgb[channel] = ((color >> (8 * channel)) & 255u) / 255.0f;
    }
}

inline void Unpack_Linear_RGB(uint32_t color, float rgb[3])
{
    Unpack_RGB(color, rgb);
    Srgb_To_Linear(rgb, rgb);
}

} // namespace render
