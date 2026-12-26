#include "ps2/png.h"
#include "ps2/zip.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace ps2 {

namespace {

using Bytes = std::vector<uint8_t>;
constexpr uint8_t kSignature[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };

uint32_t Read_Big(const uint8_t* data)
{
    return static_cast<uint32_t>(data[0]) << 24 | data[1] << 16 | data[2] << 8 | data[3];
}

void Write_Big(Bytes& bytes, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<uint8_t>(value >> shift));
    }
}

uint32_t To_GS(uint32_t color)
{
    return (color & 0xffffff) | ((((color >> 24) * 128u + 127u) / 255u) << 24);
}

// Unfilter in place. The first row has an implicit row of zeroes above it.
bool Unfilter(uint8_t filter, uint8_t* row, const uint8_t* above, size_t stride, size_t step)
{
    switch (filter) {
    case 0:
        break;
    case 1:
        for (size_t index = step; index < stride; ++index) {
            row[index] += row[index - step];
        }
        break;
    case 2:
        for (size_t index = 0; index < stride; ++index) {
            row[index] += above[index];
        }
        break;
    case 3:
        for (size_t index = 0; index < step; ++index) {
            row[index] += above[index] / 2;
        }
        for (size_t index = step; index < stride; ++index) {
            row[index] += (row[index - step] + above[index]) / 2;
        }
        break;
    case 4:
        for (size_t index = 0; index < step; ++index) {
            row[index] += above[index];
        }
        for (size_t index = step; index < stride; ++index) {
            const int left = row[index - step], up = above[index], corner = above[index - step];
            const int a = std::abs(up - corner), b = std::abs(left - corner), c = std::abs(left + up - 2 * corner);
            row[index] += c < std::min(a, b) ? corner : a <= b ? left : up;
        }
        break;
    default:
        return false;
    }
    return true;
}

#ifndef IMOQ_HAVE_MINIZ
uint32_t Checksum(const uint8_t* p, size_t n, uint32_t c = 0)
{
    static constexpr auto table = [] {
        std::array<uint32_t, 256> values {};
        for (uint32_t index = 0; index < values.size(); ++index) {
            uint32_t value = index;
            for (int bit = 0; bit < 8; ++bit) {
                value = value & 1 ? 0xEDB88320u ^ (value >> 1) : value >> 1;
            }
            values[index] = value;
        }
        return values;
    }();
    c = ~c;
    for (size_t i = 0; i < n; i++) {
        c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    }
    return ~c;
}
#endif

void Chunk(Bytes& png, const char* tag, const Bytes& data)
{
    Write_Big(png, static_cast<uint32_t>(data.size()));
    const size_t start = png.size();
    png.insert(png.end(), tag, tag + 4);
    png.insert(png.end(), data.begin(), data.end());
#ifdef IMOQ_HAVE_MINIZ
    Write_Big(png, static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, &png[start], png.size() - start)));
#else
    Write_Big(png, Checksum(&png[start], png.size() - start));
#endif
}

// zlib: deflated with miniz when the build has it, else stored blocks.
Bytes zlib(const Bytes& raw)
{
#ifdef IMOQ_HAVE_MINIZ
    {
        mz_ulong len = mz_compressBound(static_cast<mz_ulong>(raw.size()));
        Bytes d(len);
        if (mz_compress2(d.data(), &len, raw.data(), static_cast<mz_ulong>(raw.size()), 6) == MZ_OK) {
            d.resize(len);
            return d;
        }
    }
#endif
    Bytes z = { 0x78, 0x01 };
    size_t at = 0;
    do {
        size_t n = std::min<size_t>(65535, raw.size() - at);
        z.push_back(at + n == raw.size() ? 1 : 0);
        z.push_back(static_cast<uint8_t>(n));
        z.push_back(static_cast<uint8_t>(n >> 8));
        z.push_back(static_cast<uint8_t>(~n));
        z.push_back(static_cast<uint8_t>(~n >> 8));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + n));
        at += n;
    } while (at < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    Write_Big(z, (b << 16) | a);
    return z;
}

void Unpack_Row(const uint8_t* source, uint8_t* target, uint32_t width, uint32_t depth)
{
    if (depth == 8) {
        std::memcpy(target, source, width);
        return;
    }
    if (depth == 4) {
        for (uint32_t x = 0; x < width; ++x) {
            target[x] = (source[x / 2] >> ((x & 1) ? 0 : 4)) & 15;
        }
        return;
    }
    const uint32_t mask = (1u << depth) - 1;
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t bit = x * depth;
        target[x] = (source[bit / 8] >> (8 - depth - bit % 8)) & mask;
    }
}

} // namespace

bool PngImage::Decode(const uint8_t* data, size_t size, uint32_t limit, Mode mode, std::string& error)
{
    if (size < sizeof(kSignature) || std::memcmp(data, kSignature, sizeof(kSignature)) != 0) {
        error = "not a PNG";
        return false;
    }
    Width = Height = 0;
    Palette.clear();
    Indices.clear();
    Pixels.clear();
    uint8_t depth = 0, type = 0, interlace = 0;
    Bytes packed;
    packed.reserve(size);
    for (size_t offset = sizeof(kSignature); size - offset >= 12;) {
        const size_t count = Read_Big(data + offset);
        if (count > size - offset - 12) {
            error = "short PNG chunk";
            return false;
        }
        const std::string_view tag(reinterpret_cast<const char*>(data + offset + 4), 4);
        const auto* bytes = data + offset + 8;
        offset += 12 + count;
        if (tag == "IHDR" && count == 13) {
            Width = Read_Big(bytes);
            Height = Read_Big(bytes + 4);
            depth = bytes[8];
            type = bytes[9];
            interlace = bytes[12];
        }
        else if (tag == "PLTE" && type == 3) {
            for (size_t index = 0; index + 3 <= count && Palette.size() < 256; index += 3) {
                Palette.push_back(0xff000000u | bytes[index] | (bytes[index + 1] << 8) | (bytes[index + 2] << 16));
            }
        }
        else if (tag == "tRNS") {
            for (size_t index = 0; index < count && index < Palette.size(); ++index) {
                Palette[index] = (Palette[index] & 0xffffff) | (static_cast<uint32_t>(bytes[index]) << 24);
            }
        }
        else if (tag == "IDAT") {
            packed.insert(packed.end(), bytes, bytes + count);
        }
        else if (tag == "IEND") {
            break;
        }
    }
    if (!Width || !Height || Width > limit || Height > limit) {
        error = "invalid size or larger than " + std::to_string(limit);
        return false;
    }
    constexpr uint8_t kChannels[] = { 1, 0, 3, 1, 2, 0, 4 }; // PNG color type
    const int channels = type < std::size(kChannels) ? kChannels[type] : 0;
    const bool indexed = type == 3;
    const bool packed_indices = indexed && (depth == 1 || depth == 2 || depth == 4);
    if (!channels || interlace || (depth != 8 && !packed_indices)) {
        error = "expected a non-interlaced indexed or 8-bit per channel PNG";
        return false;
    }
    if (mode == Mode::Surface && type != 6) {
        error = "expected an RGBA surface map";
        return false;
    }
    if (mode == Mode::Indexed && !indexed) {
        error = "expected an indexed PNG";
        return false;
    }

    const size_t stride = (static_cast<size_t>(Width) * channels * depth + 7) / 8;
    const size_t bytes = (stride + 1) * Height;
    std::unique_ptr<uint8_t[]> raw(new uint8_t[bytes]);
    if (!Inflate(packed.data(), packed.size(), raw.get(), bytes, true)) {
        error = "image data doesn't inflate";
        return false;
    }
    AlphaChannel = type == 4 || type == 6;
    const bool keep_indices = indexed && mode != Mode::Color;
    const size_t count = static_cast<size_t>(Width) * Height;
    if (keep_indices) {
        Indices.resize(count);
        if (mode == Mode::Texture) {
            std::transform(Palette.begin(), Palette.end(), Palette.begin(), To_GS);
        }
    }
    else {
        Pixels.resize(count);
    }

    const Bytes zero(stride);
    const uint8_t* previous = zero.data();
    Bytes indices;
    if (indexed && !keep_indices) {
        indices.resize(Width);
    }
    for (uint32_t y = 0; y < Height; ++y) {
        auto* line = raw.get() + y * (stride + 1);
        auto* row = line + 1;
        if (!Unfilter(*line, row, previous, stride, channels)) {
            error = "invalid PNG filter";
            return false;
        }
        previous = row;
        const size_t start = static_cast<size_t>(y) * Width;
        if (keep_indices) {
            Unpack_Row(row, Indices.data() + start, Width, depth);
            continue;
        }
        auto* pixels = Pixels.data() + start;
        if (indexed) {
            Unpack_Row(row, indices.data(), Width, depth);
            for (uint32_t x = 0; x < Width; ++x) {
                pixels[x] = indices[x] < Palette.size() ? Palette[indices[x]] : 0xff000000u;
            }
        }
        else if (channels == 4 && mode == Mode::Texture) {
            for (uint32_t x = 0; x < Width; ++x) {
                uint32_t color;
                std::memcpy(&color, row + x * 4, 4);
                pixels[x] = To_GS(color);
            }
        }
        else if (channels == 4) {
            std::memcpy(pixels, row, stride);
        }
        else if (channels == 3) {
            const uint32_t alpha = mode == Mode::Texture ? 0x80000000u : 0xff000000u;
            for (uint32_t x = 0; x < Width; ++x) {
                const auto* rgb = row + x * 3;
                pixels[x] = alpha | rgb[0] | (rgb[1] << 8) | (rgb[2] << 16);
            }
        }
        else {
            for (uint32_t x = 0; x < Width; ++x) {
                const auto* gray = row + x * channels;
                const uint32_t alpha = channels == 2 ? gray[1] : 255;
                const auto color = gray[0] * 0x010101u | (alpha << 24);
                pixels[x] = mode == Mode::Texture ? To_GS(color) : color;
            }
        }
    }
    if (mode == Mode::Indexed && *std::max_element(Indices.begin(), Indices.end()) >= Palette.size()) {
        error = "missing palette entry";
        return false;
    }
    return true;
}

Bytes Encode_Png(uint32_t width, uint32_t height, int channels, const Bytes& pixels, const std::vector<uint32_t>& palette, bool gs_alpha)
{
    Bytes png(std::begin(kSignature), std::end(kSignature)), header;
    Write_Big(header, width);
    Write_Big(header, height);
    const uint8_t type = !palette.empty() ? 3 : channels == 1 ? 0 : channels == 3 ? 2 : 6;
    header.insert(header.end(), { 8, type, 0, 0, 0 });
    Chunk(png, "IHDR", header);
    if (!palette.empty()) {
        Bytes colors, alpha;
        for (uint32_t color : palette) {
            colors.push_back(static_cast<uint8_t>(color));
            colors.push_back(static_cast<uint8_t>(color >> 8));
            colors.push_back(static_cast<uint8_t>(color >> 16));
            uint32_t opacity = color >> 24;
            if (gs_alpha) {
                opacity = std::min((opacity * 255 + 64) / 128, 255u);
            }
            alpha.push_back(static_cast<uint8_t>(opacity));
        }
        Chunk(png, "PLTE", colors);
        if (gs_alpha || std::any_of(alpha.begin(), alpha.end(), [](uint8_t value) { return value != 255; })) {
            Chunk(png, "tRNS", alpha);
        }
    }
    const size_t stride = static_cast<size_t>(width) * channels;
    Bytes raw;
    raw.reserve((stride + 1) * height);
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        const auto* row = pixels.data() + y * stride;
        raw.insert(raw.end(), row, row + stride);
    }
    Chunk(png, "IDAT", zlib(raw));
    Chunk(png, "IEND", {});
    return png;
}

} // namespace ps2
