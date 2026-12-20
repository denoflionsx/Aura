// The towns' textures in the holidays' seasons (PC Settings, Display, Holiday decorations): snow on
// Mac Anu's streets, roofs and ledges, its gold banners green, and a colder sky.
//
// Nothing here holds a picture: each texture is known by its key (tex_dump.h) and painted over as
// it is first drawn, whatever draws it. A texture pack's replacement is painted just as the game's
// own texture is, at its own size, so a pack stays in use (tex_replace.cpp asks for this last).
// Where snow lies is worked out from the game's texture, so it's the same with any pack.
#include "ps2/holiday_textures.h"

#include "include/pc_holiday.h"
#include "render/scene_capture.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "ps2/holiday_props.inc" // (tools/make_holiday_set.py)

namespace gs::holiday {

namespace {

enum class Surface { Roofs, Street, Banks, Planks, Ledges, Banners, Sky };

struct Painted {
    uint64_t key;
    uint16_t w, h;
    Surface surface;
};

// TOWN01.CCS's (the crisis town's, TOWN01D.CCS, are others, and stay as they are).
constexpr Painted kWinter[] = {
    { 0xbb97e952c258c54bull, 256, 256, Surface::Roofs },   // sr1roo1
    { 0x57d16ebf9371d62cull, 256, 256, Surface::Street },  // sr1roa1
    { 0xe5185a2c5510af9cull, 256, 256, Surface::Banks },   // sr1roa2
    { 0x777ebf88b79985feull, 256, 256, Surface::Planks },  // sr1roa3
    { 0x3c2e89a0a56e50acull, 256, 256, Surface::Ledges },  // sr1etc1
    { 0x26c3abf7ef632ce6ull, 256, 256, Surface::Ledges },  // sr1etc2
    { 0x91e2bae0472fae94ull, 256, 256, Surface::Ledges },  // sr1sho1
    { 0xa51acb48c6640dfaull, 256, 256, Surface::Ledges },  // sr1sho2
    { 0xd8af4ec83c6c070aull, 256, 256, Surface::Ledges },  // sr1cas1
    { 0x6c4fa6fac63cf69dull, 256, 256, Surface::Ledges },  // sr1tow1
    { 0xc689d18f7fd5036bull, 256, 256, Surface::Banners }, // sr1obj2_1
    { 0x86689570c9b1655aull, 512, 256, Surface::Sky },     // sr1sky1
};

bool winter()
{
    static const bool on = imoq_holiday() == PC_HOLIDAY_WINTER;
    return on;
}

const Painted* find(uint64_t key, uint32_t w, uint32_t h)
{
    for (const Painted& p : kWinter) {
        if (p.key == key && p.w == w && p.h == h) {
            return &p;
        }
    }
    return nullptr;
}

float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

// Five sizes of noise over 256 x 256 texels, meeting at the edges (0 to 1, mostly near 0.5).
class Noise {
public:
    Noise()
    {
        uint32_t s = 0x9E3779B9u;
        for (int o = 0; o < 5; o++) {
            int n = 4 << o;
            m_grid[o].resize(static_cast<size_t>(n) * n);
            for (float& v : m_grid[o]) {
                s ^= s << 13;
                s ^= s >> 17;
                s ^= s << 5;
                v = static_cast<float>(s >> 8) / 16777216.0f;
            }
        }
    }
    float at(float x, float y) const
    {
        static constexpr float kWeight[5] = { 0.4f, 0.25f, 0.17f, 0.1f, 0.08f };
        float sum = 0;
        for (int o = 0; o < 5; o++) {
            int n = 4 << o;
            float gx = x * static_cast<float>(n) / 256.0f, gy = y * static_cast<float>(n) / 256.0f;
            float fx = std::floor(gx), fy = std::floor(gy);
            int x0 = static_cast<int>(fx) & (n - 1), y0 = static_cast<int>(fy) & (n - 1), x1 = (x0 + 1) & (n - 1), y1 = (y0 + 1) & (n - 1);
            fx = gx - fx;
            fy = gy - fy;
            fx *= fx * (3 - 2 * fx);
            fy *= fy * (3 - 2 * fy);
            const float* g = m_grid[o].data();
            float a = g[y0 * n + x0] + (g[y0 * n + x1] - g[y0 * n + x0]) * fx, b = g[y1 * n + x0] + (g[y1 * n + x1] - g[y1 * n + x0]) * fx;
            sum += kWeight[o] * (a + (b - a) * fy);
        }
        return sum;
    }

private:
    std::array<std::vector<float>, 5> m_grid;
};

float channel(uint32_t c, int k)
{
    return static_cast<float>(c >> (8 * k) & 0xFFu);
}

float light(uint32_t c)
{
    return (channel(c, 0) + channel(c, 1) + channel(c, 2)) / 3.0f;
}

uint32_t colour(float r, float g, float b, uint32_t alpha_of)
{
    auto c = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 255.0f)); };
    return c(r) | c(g) << 8 | c(b) << 16 | (alpha_of & 0xFF000000u);
}

// Four neighbours of a w x h picture around (x, y), texels' centres at whole numbers, its edges meeting.
struct Blend {
    size_t at[4];
    float part[4];
    Blend(float x, float y, int w, int h)
    {
        float fx = std::floor(x), fy = std::floor(y);
        int x0 = (static_cast<int>(fx) + w) % w, y0 = (static_cast<int>(fy) + h) % h, x1 = (x0 + 1) % w, y1 = (y0 + 1) % h;
        fx = x - fx;
        fy = y - fy;
        at[0] = static_cast<size_t>(y0) * w + x0;
        at[1] = static_cast<size_t>(y0) * w + x1;
        at[2] = static_cast<size_t>(y1) * w + x0;
        at[3] = static_cast<size_t>(y1) * w + x1;
        part[0] = (1 - fx) * (1 - fy);
        part[1] = fx * (1 - fy);
        part[2] = (1 - fx) * fy;
        part[3] = fx * fy;
    }
    float of(const std::vector<float>& v) const
    {
        return v[at[0]] * part[0] + v[at[1]] * part[1] + v[at[2]] * part[2] + v[at[3]] * part[3];
    }
};

} // namespace

bool may_paint_size(uint32_t w, uint32_t h, uint32_t bits)
{
    return bits == 8 && h == 256 && (w == 256 || w == 512) && winter();
}

bool paints(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    return may_paint_size(w, h, bits) && (find(key, w, h) || (w == 256 && prop_png(key, nullptr)));
}

bool prop_png(uint64_t key, std::vector<uint8_t>* png)
{
    for (const auto& p : kHolidayProps) {
        if (p.key == key) {
            if (png) {
                png->assign(p.glb + p.at, p.glb + p.at + p.size);
            }
            return true;
        }
    }
    return false;
}

std::shared_ptr<std::vector<uint32_t>> paint(uint64_t key, uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* palette, const std::vector<uint32_t>* over, int* scale)
{
    const Painted* p = find(key, w, h);
    if (!p || !idx || !palette) {
        return nullptr;
    }
    static const Noise noise;
    const int iw = static_cast<int>(w), ih = static_cast<int>(h), s = over ? *scale : 2;
    const size_t texels = static_cast<size_t>(w) * h;

    // What the game's own texture says: how light each texel is and, for ledges, the snow on it: on
    // what catches the light under something darker (mouldings, sills). The rows are bottom first.
    std::vector<float> lum(texels), ledge;
    for (size_t i = 0; i < texels; i++) {
        lum[i] = light(palette[idx[i]]);
    }
    if (p->surface == Surface::Ledges) {
        ledge.resize(texels);
        for (int y = 0; y < ih; y++) {
            int above = std::min(y + 3, ih - 1);
            for (int x = 0; x < iw; x++) {
                float me = lum[static_cast<size_t>(y) * w + x];
                ledge[static_cast<size_t>(y) * w + x] = std::clamp((me - lum[static_cast<size_t>(above) * w + x] - 14.0f) / 34.0f, 0.0f, 0.9f) * (me > 70.0f ? 1.0f : 0.5f);
            }
        }
    }

    auto out = std::make_shared<std::vector<uint32_t>>(texels * s * s);
    for (int oy = 0; oy < ih * s; oy++) {
        const float ty = (static_cast<float>(oy) + 0.5f) / static_cast<float>(s) - 0.5f; // in texels, from the bottom
        const float y = static_cast<float>(ih - 1) - ty;                                 // ... from the top
        for (int ox = 0; ox < iw * s; ox++) {
            const size_t at = static_cast<size_t>(oy) * iw * s + ox;
            const float x = (static_cast<float>(ox) + 0.5f) / static_cast<float>(s) - 0.5f;
            const Blend near(x, ty, iw, ih);
            uint32_t c;
            if (over) {
                c = (*over)[at];
            }
            else {
                float rgb[3] = {};
                for (int n = 0; n < 4; n++) {
                    for (int k = 0; k < 3; k++) {
                        rgb[k] += channel(palette[idx[near.at[n]]], k) * near.part[n];
                    }
                }
                c = colour(rgb[0] + 0.5f, rgb[1] + 0.5f, rgb[2] + 0.5f, palette[idx[static_cast<size_t>(oy / s) * w + ox / s]]);
            }
            const float r = channel(c, 0), g = channel(c, 1), b = channel(c, 2), l = (r + g + b) / 3.0f;

            if (p->surface == Surface::Sky) { // the sunset's clouds kept, its orange nearly gone
                const float t = clamp01(l / 200.0f);
                auto mix = [t](float lo, float mid, float hi) { return t < 0.5f ? lo + (mid - lo) * t * 2 : mid + (hi - mid) * (t * 2 - 1); };
                (*out)[at] = colour(mix(38, 104, 236) * 0.84f + r * 0.16f, mix(44, 114, 222) * 0.84f + g * 0.16f, mix(72, 150, 222) * 0.84f + b * 0.16f, c);
                continue;
            }
            if (p->surface == Surface::Banners) { // green cloth, its signs pale
                if (y < 63.5f && x >= 59.5f && x < 191.5f) {
                    const float sign = clamp01((104.0f - l) / 18.0f);
                    c = colour(l * 0.25f + (215 - l * 0.55f) * sign, l * 0.62f + (205 - l * 0.9f) * sign, l * 0.30f + (170 - l * 0.6f) * sign, c);
                }
                (*out)[at] = c;
                continue;
            }

            const float n = noise.at(x, y);
            const float dark = clamp01((78.0f - near.of(lum)) / 16.0f); // (joints between stones: snow stays there)
            auto street = [&] { return std::clamp((n - 0.36f) * 6.0f + 0.35f * dark, 0.12f, 0.96f); };
            float snow = 0, tint = 0;
            switch (p->surface) {
            case Surface::Roofs: // each course of tiles whitest at its upper edge
                snow = std::clamp((n - 0.30f) * 5.0f + 0.45f - 0.55f * (y / 16.0f - std::floor(y / 16.0f)), 0.0f, 0.97f);
                tint = 14.0f * (n - 0.5f);
                break;
            case Surface::Street:
                snow = street();
                tint = 26.0f * (n - 0.5f);
                break;
            case Surface::Banks: // grass, mossy stone and the canal's walls
                if (y >= 127.5f && x < 127.5f) {
                    snow = std::clamp((n - 0.28f) * 6.0f, 0.0f, 0.95f);
                }
                else if (y < 39.5f) {
                    snow = std::clamp((n - 0.45f) * 4.0f, 0.0f, 0.6f);
                }
                else if (y >= 127.5f && y < 164.5f) {
                    snow = std::clamp((n - 0.5f) * 5.0f, 0.0f, 0.8f);
                }
                break;
            case Surface::Planks: // (the bridge's planks are this texture's lower left)
                snow = y >= 115.5f && x < 127.5f ? std::clamp((n - 0.34f) * 4.0f, 0.1f, 0.92f) : street();
                tint = 26.0f * (n - 0.5f);
                break;
            default:
                snow = near.of(ledge);
                break;
            }
            const float k = 0.82f + 0.3f * l / 255.0f; // (what's under still shows in it)
            (*out)[at] = colour(r + ((226 + tint) * k - r) * snow, g + ((236 + tint) * k - g) * snow, b + ((254 + tint) * k - b) * snow, c);
        }
    }
    *scale = s;
    return out;
}

} // namespace gs::holiday

// Whether the renderer in use draws painted textures: the Vulkan one does.
bool PC_HolidayPaints()
{
    return render::vk_active();
}
