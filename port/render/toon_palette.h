#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace render {

// Group nearby paint colors once, before mip generation. Preserve the ink and alpha.
inline void Toon_Palette(const uint8_t* source, size_t bytes, std::vector<uint8_t>& pixels)
{
    struct Swatch {
        float Red, Green, Blue, Weight;
    };
    auto bin = [](const uint8_t* pixel) {
        return (pixel[0] >> 5) | ((pixel[1] >> 5) << 3) | ((pixel[2] >> 5) << 6);
    };
    Swatch palette[512] {};
    for (size_t offset = 0; offset < bytes; offset += 4) {
        const auto* pixel = source + offset;
        if (pixel[3]) {
            auto& sample = palette[bin(pixel)];
            sample.Red += pixel[0];
            sample.Green += pixel[1];
            sample.Blue += pixel[2];
            sample.Weight += 1.0f;
        }
    }
    int occupied[512], count = 0;
    for (int index = 0; index < 512; ++index) {
        auto& sample = palette[index];
        if (sample.Weight) {
            occupied[count++] = index;
            sample.Red /= sample.Weight;
            sample.Green /= sample.Weight;
            sample.Blue /= sample.Weight;
            sample.Weight = std::sqrt(sample.Weight);
        }
    }
    Swatch ramp[512] {};
    for (int slot = 0; slot < count; ++slot) {
        const int index = occupied[slot];
        const auto& base = palette[index];
        auto& mean = ramp[index];
        mean = base;
        for (int pass = 0; pass < 3; ++pass) {
            Swatch sum {};
            for (int neighbor = 0; neighbor < count; ++neighbor) {
                const auto& sample = palette[occupied[neighbor]];
                const float red = mean.Red - sample.Red, green = mean.Green - sample.Green, blue = mean.Blue - sample.Blue;
                const float luma = red + green + blue;
                const float distance = 2.0f * (red * red + green * green + blue * blue) - 0.54f * luma * luma;
                const float falloff = std::max(1.0f - distance / (53.0f * 53.0f), 0.0f);
                const float weight = falloff * falloff * sample.Weight;
                sum.Red += sample.Red * weight;
                sum.Green += sample.Green * weight;
                sum.Blue += sample.Blue * weight;
                sum.Weight += weight;
            }
            if (sum.Weight > 0.0f) {
                mean = { sum.Red / sum.Weight, sum.Green / sum.Weight, sum.Blue / sum.Weight, 0.0f };
            }
        }
        // Warm gradients cross the seam between body and face materials.
        const float warm = std::clamp((base.Red - base.Blue - 6.0f) / 29.0f, 0.0f, 1.0f);
        const float light = std::clamp((base.Green - 50.0f) / 47.0f, 0.0f, 1.0f);
        const float brightness = std::clamp((std::max({ base.Red, base.Green, base.Blue }) - 33.0f) / 58.0f, 0.0f, 1.0f);
        mean.Weight = 0.80f * brightness * (1.0f - warm * light);
    }
    pixels.resize(bytes);
    for (size_t offset = 0; offset < bytes; offset += 4) {
        const auto& mean = ramp[bin(source + offset)];
        auto channel = [&](float value, float target) {
            return static_cast<uint8_t>(value + mean.Weight * (target - value) + 0.5f);
        };
        pixels[offset] = channel(source[offset], mean.Red);
        pixels[offset + 1] = channel(source[offset + 1], mean.Green);
        pixels[offset + 2] = channel(source[offset + 2], mean.Blue);
        pixels[offset + 3] = source[offset + 3];
    }
}

} // namespace render
