// Mod bodies' portraits ("portrait" in bodies.json): any PNG, its middle square fitted to the round
// frame of the game's own (TEX_xwin_f00 ...), with a 256-colour copy for the game's texture and a
// large one the renderer draws in its place (tex_replace.h: add_picture).
#include "assets/mod_bodies.h"

#include "ps2/memory.h"
#include "ps2/png.h"
#include "ps2/ps2_log.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>

namespace assets {

std::filesystem::path mod_body_portrait_file(int i); // mod_bodies.cpp

namespace {

constexpr int kSize = BodyPortrait::kSize, kScale = BodyPortrait::kScale;
// The frame in the game's portraits: a circle whose top is cut off (the name goes there).
constexpr float kCentreX = 43.0f, kCentreY = 47.0f, kRadius = 41.0f, kTop = 12.0f;

struct Color {
    float r = 0, g = 0, b = 0, a = 0; // (premultiplied, 0-255)
};

Color texel(const ps2::PngImage& image, int x, int y)
{
    x = std::clamp(x, 0, static_cast<int>(image.Width) - 1);
    y = std::clamp(y, 0, static_cast<int>(image.Height) - 1);
    const uint32_t c = image.Pixels[static_cast<size_t>(y) * image.Width + x];
    const float a = static_cast<float>(c >> 24);
    return { (c & 0xFF) * a / 255.0f, ((c >> 8) & 0xFF) * a / 255.0f, ((c >> 16) & 0xFF) * a / 255.0f, a };
}

void add(Color& sum, const Color& c, float weight)
{
    sum.r += c.r * weight;
    sum.g += c.g * weight;
    sum.b += c.b * weight;
    sum.a += c.a * weight;
}

Color sample(const ps2::PngImage& image, float x, float y)
{
    x -= 0.5f;
    y -= 0.5f;
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    Color c;
    add(c, texel(image, x0, y0), (1 - fx) * (1 - fy));
    add(c, texel(image, x0 + 1, y0), fx * (1 - fy));
    add(c, texel(image, x0, y0 + 1), (1 - fx) * fy);
    add(c, texel(image, x0 + 1, y0 + 1), fx * fy);
    return c;
}

uint32_t to_gs(const Color& c) // (straight colours again)
{
    if (c.a < 1.0f) {
        return 0;
    }
    auto channel = [&](float v) { return static_cast<uint32_t>(std::clamp(v * 255.0f / c.a + 0.5f, 0.0f, 255.0f)); };
    return channel(c.r) | channel(c.g) << 8 | channel(c.b) << 16 | static_cast<uint32_t>(c.a * 128.0f / 255.0f + 0.5f) << 24;
}

// The picture in its frame, kScale times the size, rows from the top.
std::vector<Color> framed(const ps2::PngImage& image)
{
    const int size = kSize * kScale;
    std::vector<Color> out(static_cast<size_t>(size) * size);
    const float side = static_cast<float>(std::min(image.Width, image.Height));
    const float left = (image.Width - side) / 2, top = (image.Height - side) / 2;
    const float step = side / (2 * kRadius * kScale);
    // (as many samples across as the picture has texels there: a large one isn't thinned out)
    const int n = std::clamp(static_cast<int>(std::ceil(step)), 2, 16);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            Color sum;
            for (int k = 0; k < n * n; k++) {
                const float px = x + (k % n + 0.5f) / n, py = y + (k / n + 0.5f) / n;
                const float dx = px / kScale - kCentreX, dy = py / kScale - kCentreY;
                if (dx * dx + dy * dy <= kRadius * kRadius && py >= kTop * kScale) {
                    add(sum, sample(image, left + (px - (kCentreX - kRadius) * kScale) * step, top + (py - (kCentreY - kRadius) * kScale) * step), 1.0f / (n * n));
                }
            }
            out[static_cast<size_t>(y) * size + x] = sum;
        }
    }
    return out;
}

// The palette's places dealt out by the picture itself: the renderer knows a picture by its indices
// alone, and two plain ones in different colours would have the same.
void shuffle(BodyPortrait& p, const std::vector<uint32_t>& picture)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t c : picture) {
        h = (h ^ c) * 0x100000001b3ull;
    }
    std::array<uint8_t, 256> to;
    for (int i = 0; i < 256; i++) {
        to[i] = static_cast<uint8_t>(i);
    }
    for (int i = 255; i > 1; i--) { // (0 stays the see-through one)
        h = (h ^ (h >> 29)) * 0xbf58476d1ce4e5b9ull + 1;
        std::swap(to[i], to[1 + (h >> 32) % i]);
    }
    std::vector<uint32_t> palette(256);
    for (int i = 0; i < 256; i++) {
        palette[to[i]] = p.palette[i];
    }
    p.palette = std::move(palette);
    for (uint8_t& i : p.indices) {
        i = to[i];
    }
}

// At most 256 colours for these texels (median cut), 0 the see-through one.
void quantize(const std::vector<uint32_t>& texels, BodyPortrait& p)
{
    using Channels = std::array<uint8_t, 4>;
    auto split = [](uint32_t c) { return Channels { static_cast<uint8_t>(c), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 24) }; };
    std::vector<uint32_t> seen;
    for (size_t i = 0; i < texels.size(); i++) {
        if (texels[i] >> 24) {
            seen.push_back(static_cast<uint32_t>(i));
        }
    }
    struct Box {
        size_t from, to;
        int channel, range;
    };
    auto box = [&](size_t from, size_t to) {
        Channels lo { 255, 255, 255, 255 }, hi {};
        for (size_t i = from; i < to; i++) {
            const Channels c = split(texels[seen[i]]);
            for (int k = 0; k < 4; k++) {
                lo[k] = std::min(lo[k], c[k]);
                hi[k] = std::max(hi[k], c[k]);
            }
        }
        Box b { from, to, 0, -1 };
        for (int k = 0; k < 4; k++) {
            if (hi[k] - lo[k] > b.range) {
                b.range = hi[k] - lo[k];
                b.channel = k;
            }
        }
        return b;
    };
    p.palette.assign(256, 0);
    p.indices.assign(texels.size(), 0);
    if (seen.empty()) {
        return;
    }
    std::vector<Box> boxes { box(0, seen.size()) };
    while (boxes.size() < 255) {
        auto widest = std::max_element(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.range < b.range; });
        if (widest->range <= 0) {
            break;
        }
        const Box b = *widest;
        std::sort(seen.begin() + b.from, seen.begin() + b.to, [&](uint32_t i, uint32_t j) {
            const uint8_t ci = split(texels[i])[b.channel], cj = split(texels[j])[b.channel];
            return ci != cj ? ci < cj : i < j;
        });
        const size_t middle = b.from + (b.to - b.from) / 2;
        *widest = box(b.from, middle);
        boxes.push_back(box(middle, b.to));
    }
    for (size_t k = 0; k < boxes.size(); k++) {
        std::array<size_t, 4> sum {};
        const size_t count = boxes[k].to - boxes[k].from;
        for (size_t i = boxes[k].from; i < boxes[k].to; i++) {
            const Channels c = split(texels[seen[i]]);
            for (int n = 0; n < 4; n++) {
                sum[n] += c[n];
            }
            p.indices[seen[i]] = static_cast<uint8_t>(k + 1);
        }
        for (int n = 0; n < 4; n++) {
            p.palette[k + 1] |= static_cast<uint32_t>((sum[n] + count / 2) / count) << (8 * n);
        }
    }
}

// The game's small copy of a large picture, and both in place.
std::unique_ptr<BodyPortrait> finish(std::shared_ptr<std::vector<uint32_t>> large)
{
    const int size = kSize * kScale;
    std::vector<uint32_t> small(static_cast<size_t>(kSize) * kSize);
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            Color sum;
            for (int k = 0; k < kScale * kScale; k++) {
                const uint32_t c = (*large)[static_cast<size_t>(y * kScale + k / kScale) * size + x * kScale + k % kScale];
                const float a = static_cast<float>(c >> 24) * 255.0f / 128.0f;
                add(sum, { (c & 0xFF) * a / 255.0f, ((c >> 8) & 0xFF) * a / 255.0f, ((c >> 16) & 0xFF) * a / 255.0f, a }, 1.0f / (kScale * kScale));
            }
            small[static_cast<size_t>(y) * kSize + x] = to_gs(sum);
        }
    }
    auto p = std::make_unique<BodyPortrait>();
    quantize(small, *p);
    shuffle(*p, *large);
    p->large = std::move(large);
    gs::texrep::add_picture(gs::texdump::key(8, kSize, kSize, p->indices.data()), kSize, kSize, 8, kScale, p->large);
    return p;
}

std::unique_ptr<BodyPortrait> read(const std::filesystem::path& file)
{
    std::ifstream f(file, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    ps2::PngImage image;
    std::string why;
    if (bytes.empty() || !image.Decode(bytes.data(), bytes.size(), 4096, ps2::PngImage::Mode::Color, why)) {
        ps2_log("[bodies] %s: the portrait doesn't read (%s): its base's is shown", file.u8string().c_str(), bytes.empty() ? "no such file" : why.c_str());
        return nullptr;
    }
    const std::vector<Color> picture = framed(image);
    const int size = kSize * kScale;
    auto large = std::make_shared<std::vector<uint32_t>>(picture.size());
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            (*large)[static_cast<size_t>(size - 1 - y) * size + x] = to_gs(picture[static_cast<size_t>(y) * size + x]);
        }
    }
    ps2_log("[bodies] portrait %s (%ux%u)", file.u8string().c_str(), image.Width, image.Height);
    return finish(std::move(large));
}

// Where the frame's square is in the large picture (rows from the top).
constexpr int kLeft = static_cast<int>((kCentreX - kRadius) * kScale), kUpper = static_cast<int>((kCentreY - kRadius) * kScale);
static_assert(kPortraitShared == static_cast<int>(2 * kRadius * kScale));

} // namespace

const BodyPortrait* mod_body_portrait(int i)
{
    static std::mutex m;
    static std::map<int, std::unique_ptr<BodyPortrait>> portraits;
    ps2::HostAllocScope host;
    std::lock_guard lock(m);
    if (auto known = portraits.find(i); known != portraits.end()) {
        return known->second.get();
    }
    const auto file = mod_body_portrait_file(i);
    return (portraits[i] = file.empty() ? nullptr : read(file)).get();
}

std::vector<uint8_t> portrait_pixels(const BodyPortrait& p)
{
    const int size = kSize * kScale;
    std::vector<uint8_t> out;
    out.reserve(kPortraitBytes);
    for (int y = 0; y < kPortraitShared; y++) {
        for (int x = 0; x < kPortraitShared; x++) {
            const uint32_t c = (*p.large)[static_cast<size_t>(size - 1 - kUpper - y) * size + kLeft + x];
            for (int k = 0; k < 4; k++) {
                out.push_back(static_cast<uint8_t>(c >> (8 * k)));
            }
        }
    }
    return out;
}

std::unique_ptr<BodyPortrait> portrait_from(const uint8_t* rgba)
{
    const int size = kSize * kScale;
    auto large = std::make_shared<std::vector<uint32_t>>(static_cast<size_t>(size) * size);
    const float middle = kPortraitShared / 2.0f, reach = middle + 1; // (a pixel more: the edge is soft)
    for (int y = 0; y < kPortraitShared; y++) {
        for (int x = 0; x < kPortraitShared; x++, rgba += 4) {
            const float dx = x + 0.5f - middle, dy = y + 0.5f - middle;
            if (dx * dx + dy * dy > reach * reach || kUpper + y < static_cast<int>(kTop * kScale) || !rgba[3]) {
                continue;
            }
            (*large)[static_cast<size_t>(size - 1 - kUpper - y) * size + kLeft + x] =
                rgba[0] | rgba[1] << 8 | rgba[2] << 16 | static_cast<uint32_t>(std::min<uint8_t>(rgba[3], 128)) << 24;
        }
    }
    return finish(std::move(large));
}

void portrait_drop(const BodyPortrait& p)
{
    gs::texrep::remove_picture(gs::texdump::key(8, kSize, kSize, p.indices.data()));
}

} // namespace assets

// port/game/body.cpp: mod body i's portrait as the game's textures hold theirs; 0 if it has none.
extern "C" int imoq_mod_body_portrait(int i, const unsigned char** indices, const unsigned int** palette)
{
    const assets::BodyPortrait* p = assets::mod_body_portrait(i);
    if (!p) {
        return 0;
    }
    *indices = p->indices.data();
    *palette = p->palette.data();
    return 1;
}
