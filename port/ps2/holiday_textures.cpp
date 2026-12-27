// The towns' textures in the holidays' seasons (Aura Settings, System, Holiday decorations): snow on
// Mac Anu's streets, roofs and ledges, its gold banners green, and a colder sky; on Dun Loireag's
// grass, cliffs and straw roofs, under a pale sky; on Carmina Gadelica's streets and ledges, its
// night sky as it is; on Fort Ouph's terraces, domes and trees, its sunset gone grey;
// in square blocks on Net Slum's heaps, its sunset gone grey too.
//
// Nothing here holds a picture: each texture is known by its key (tex_dump.h) and painted over as
// it is first drawn, whatever draws it. A texture pack's replacement is painted just as the game's
// own texture is, at its own size, so a pack stays in use (tex_replace.cpp asks for this last).
// Where snow lies is worked out from the game's texture, so it's the same with any pack.
#include "ps2/holiday_textures.h"

#include "include/pc_holiday.h"
#include "ps2/memory.h"
#include "ps2/tex_dump.h"
#include "render/scene_capture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "ps2/holiday_props.inc" // (tools/make_holiday_set.py)

namespace gs::holiday {

namespace {

enum class Surface {
    Roofs, Street, Banks, Planks, Ledges, Banners, Sky, // Mac Anu's
    Grass, Cliff, Rock, Thatch, GateSteps, GateFloor, Shop, Boards, Fence, TileRoof, DaySky, // Dun Loireag's
    Plaza, Parapet, Coping, CityRoof, ShopTop, // Carmina Gadelica's
    Dome, TopDome, Trees, // Fort Ouph's
    Junk, // Net Slum's
};

struct Painted {
    uint64_t key, crisis; // the texture's, and the one the crisis town has instead (0: left as it is)
    uint16_t w, h;
    Surface surface;
};

// TOWN01.CCS's and TOWN01D.CCS's (the crisis town's).
constexpr Painted kWinter[] = {
    { 0xbb97e952c258c54bull, 0x252b41fa374ead9bull, 256, 256, Surface::Roofs },   // sr1roo1
    { 0x57d16ebf9371d62cull, 0xf75d0ba29c81f021ull, 256, 256, Surface::Street },  // sr1roa1
    { 0xe5185a2c5510af9cull, 0x69e99e016943acafull, 256, 256, Surface::Banks },   // sr1roa2
    { 0x777ebf88b79985feull, 0x94badfe8aa8672f2ull, 256, 256, Surface::Planks },  // sr1roa3
    { 0x3c2e89a0a56e50acull, 0x0c2215ee919d70d3ull, 256, 256, Surface::Ledges },  // sr1etc1
    { 0x26c3abf7ef632ce6ull, 0xaa60db08a32c92b8ull, 256, 256, Surface::Ledges },  // sr1etc2
    { 0x91e2bae0472fae94ull, 0x6b3a36e0d8e1497aull, 256, 256, Surface::Ledges },  // sr1sho1
    { 0xa51acb48c6640dfaull, 0xb14792cdc5d4f2d7ull, 256, 256, Surface::Ledges },  // sr1sho2
    { 0xd8af4ec83c6c070aull, 0xdd60e15105a3b3aaull, 256, 256, Surface::Ledges },  // sr1cas1
    { 0x6c4fa6fac63cf69dull, 0x3ebd34edf2876974ull, 256, 256, Surface::Ledges },  // sr1tow1
    { 0xc689d18f7fd5036bull, 0, 256, 256, Surface::Banners }, // sr1obj2_1
    { 0x86689570c9b1655aull, 0, 512, 256, Surface::Sky },     // sr1sky1
    // TOWN02.CCS's and TOWN02D.CCS's
    { 0x1e5ad680b0ef92e6ull, 0xca000a14c39cfbebull, 128, 128, Surface::Grass },     // sr2flo_1, sr2obj2_1
    { 0xe934a8d276d60c93ull, 0x91b2f278dd6fd350ull, 128, 128, Surface::Grass },     // sr2flo_2
    { 0x7d4a71d1ce998219ull, 0x323df46eeaaa0ee8ull, 128, 128, Surface::Grass },     // sr2flo_3
    { 0x76b7ba7bd737f8aaull, 0x32788eb8a056847cull, 128, 128, Surface::Grass },     // sr2flo_4
    { 0x8d48ef30069b0410ull, 0x1c1ba1bf7eeae81full, 256, 128, Surface::Grass },     // sr2flo_8
    { 0x4d1ddbd0c2e187aeull, 0x0d8ebada9c8cb4c3ull, 256, 256, Surface::Cliff },     // sr2flo_5
    { 0x392afe101c0c3e0dull, 0xdfb96ed4242e6c0dull, 256, 256, Surface::Cliff },     // sr2obj2_4
    { 0xc903f8cf7206b6a4ull, 0xd38f0724dfceed4bull, 256, 128, Surface::Rock },      // sr2flo_7
    { 0xac984dbf957124caull, 0x7e8975da26a0a39aull, 256, 128, Surface::Rock },      // sr2obj2_2
    { 0xda5fe80e31dff87full, 0x7b4979f64b3cfc96ull, 256, 128, Surface::Rock },      // sr2obj2_3
    { 0x94e77d184247ec7cull, 0x0d282f34e12feeb5ull, 256, 256, Surface::Rock },      // sr2obj2_5
    { 0xd5357c4c1d12052eull, 0x97392959988f6e7full, 256, 256, Surface::Thatch },    // sr2flo_6
    { 0x2d0ee80fb371afa3ull, 0xbfd1914a306cdadeull, 256, 256, Surface::Thatch },    // sr2obj2_6
    { 0x23141dca763a0b8dull, 0xbca122b33345aa9eull, 256, 256, Surface::GateSteps }, // sr2flo_a
    { 0x624a4eefcc10b9baull, 0x9329d0531906c637ull, 256, 256, Surface::GateFloor }, // sr2flo_9
    { 0x87e5f824d7158c78ull, 0x68371475eb41a92cull, 256, 256, Surface::Shop },      // sr2obj_1
    { 0xd3d5a8ce9ed3d7b6ull, 0x22cf748b3592ea4full, 256, 256, Surface::Ledges },    // sr2obj_2
    { 0x24c7282c141b43aaull, 0xd7882730867c4511ull, 256, 256, Surface::Boards },    // sr2obj_4
    { 0xafe7ccbf85c257dcull, 0x4db88d1794af37a2ull, 256, 256, Surface::Fence },     // sr2obj_5
    { 0x15e14cfb4bc3e6b6ull, 0x366b7e883ada8fe7ull, 256, 256, Surface::TileRoof },  // sr2obj_6
    { 0x7c48d47d7f29700eull, 0, 512, 256, Surface::DaySky },    // sr2bac_1
    // TOWN03.CCS's and TOWN03D.CCS's
    { 0x7fb590e7e08589b4ull, 0x18730caebbbd6867ull, 256, 256, Surface::Street }, // sr3flo4
    { 0xfc4bca35a78e9257ull, 0x2bea025bb4feb55aull, 256, 256, Surface::Plaza }, // sr3flo6
    { 0x6442794723b8d1ccull, 0x3373ebbae7aed072ull, 256, 256, Surface::GateFloor }, // sr3flo5
    { 0x012acc95056cd9b8ull, 0x9330baff3e337badull, 256, 256, Surface::Parapet }, // sr3flo3
    { 0x33a61144a5c6558aull, 0x7855e16d72dd41d2ull, 256, 256, Surface::Coping }, // sr3flo1
    { 0xe56a6108be16a969ull, 0x380d31ebf9314e8cull, 256, 256, Surface::Coping }, // sr3flo2
    { 0x547e8af1fcf58929ull, 0x951a72a45f350034ull, 256, 256, Surface::CityRoof }, // sr3obj1
    { 0x4f10a75f67561db0ull, 0x6e99360076047034ull, 256, 256, Surface::ShopTop }, // sr3obj2
    { 0x4c0fe31f90e57a80ull, 0x74bf685eafe92b02ull, 256, 256, Surface::Ledges }, // sr3obj3
    { 0x51d3d6ea56c9bd16ull, 0xbfc30fa3e1c23f75ull, 256, 256, Surface::Ledges }, // sr3obj4
    { 0x70a3e7325b85acb0ull, 0x849866d83a8d7bc0ull, 256, 256, Surface::Ledges }, // sr3obja
    { 0x4f7fe53e4ddb2d0aull, 0xae5d511ab3e3ca2cull, 256, 256, Surface::Ledges }, // sr3objb
    { 0xa71908a1c8190fd5ull, 0xf393164a3ef215baull, 256, 256, Surface::Ledges }, // sr3objc
    { 0xa43aed82cb42bd40ull, 0x6a74edc6f37dfbffull, 256, 256, Surface::Ledges }, // sr3objd
    { 0x6b4ecbfdb5393e38ull, 0x14ca0bf9fd95cc9cull, 256, 256, Surface::Ledges }, // sr3obje
    { 0xdd6bd2220cf0e728ull, 0x56d4755fd35dbf08ull, 256, 256, Surface::Ledges }, // sr3objf
    // TOWN04.CCS's and TOWN04D.CCS's
    { 0x25c6643e06a024dbull, 0x51e22e9769fdc2f0ull, 256, 256, Surface::Street }, // sr4flo4
    { 0x7ffed5ad492ed3f2ull, 0x58b7b899934c5215ull, 256, 256, Surface::Street }, // sr4flo6
    { 0xbf7012449ce041b7ull, 0xba98fb7198949d9bull, 256, 256, Surface::GateFloor }, // sr4flo5
    { 0x06d42827f18f0d45ull, 0x92c1ef9296ff8d00ull, 256, 256, Surface::Coping }, // sr4flo1
    { 0xe36724613dc2870dull, 0x798ec8cc872da80aull, 256, 256, Surface::Coping }, // sr4flo2
    { 0xc2133fc26821aeefull, 0x558deac271d5dd77ull, 256, 256, Surface::Coping }, // sr4flo3
    { 0xdeee28b8fd3027a8ull, 0x93de0d07cb8da332ull, 256, 256, Surface::Dome }, // sr4obj1
    { 0xf817b82d77afa5ccull, 0xde9d34922a6205baull, 256, 256, Surface::Dome }, // sr4obja
    { 0xd20a5023c5012e8eull, 0xed0a95d4d66b1832ull, 256, 256, Surface::TopDome }, // sr4objd
    { 0x63e5e0fc52fa1bc0ull, 0x843c246c05e9d153ull, 256, 256, Surface::Trees }, // sr4obj3
    { 0x68323eb7177341b9ull, 0x6627789f1b04a2c1ull, 256, 256, Surface::Ledges }, // sr4obj2
    { 0x6ba81093e3299080ull, 0x5decf9ff04d7644bull, 256, 256, Surface::Ledges }, // sr4obj4
    { 0xf62278887e9a4d14ull, 0x1cc1d4ee22166ebdull, 256, 256, Surface::Ledges }, // sr4obj5
    { 0x2c156980a23dd086ull, 0x07a21a27433c9fa5ull, 256, 256, Surface::Ledges }, // sr4obj6
    { 0x9e7cbd51cfba29c0ull, 0xbea34d00cab64829ull, 256, 256, Surface::Ledges }, // sr4objb
    { 0x0a97e484d86f5158ull, 0x3edf9a9e0a9280dbull, 256, 256, Surface::Ledges }, // sr4objc
    { 0x3c1284d863b40162ull, 0, 512, 256, Surface::Sky }, // sr4bac1
    // TOWN05.CCS's (which has no corrupted one)
    { 0x8fa5933fee9d762eull, 0, 256, 256, Surface::Junk }, // sr5flo1
    { 0xb4a605eff4d62215ull, 0, 256, 256, Surface::Junk }, // sr5flo2
    { 0xd4362455bcd4d993ull, 0, 256, 256, Surface::Junk }, // sr5flo3
    { 0xaa168fc608be2ee4ull, 0, 256, 256, Surface::Junk }, // sr5flo4
    { 0x348f7c2c5865b128ull, 0, 256, 256, Surface::Junk }, // sr5flo5
    { 0x3abcf52f116631f4ull, 0, 256, 256, Surface::Junk }, // sr5flo6
    { 0x3db9b9cc1f339b3dull, 0, 256, 256, Surface::Ledges }, // sr5obj1
    { 0x7b1927fef6c0fe26ull, 0, 256, 256, Surface::Ledges }, // sr5obj2
    { 0x1f2f9bd68f17f2baull, 0, 256, 256, Surface::Ledges }, // sr5obj3
    { 0x6aab5412a48b4210ull, 0, 256, 256, Surface::Ledges }, // sr5obj4
    { 0xdc73165c164e25bcull, 0, 256, 256, Surface::Ledges }, // sr5obj5
    { 0xbf468c53d5373d57ull, 0, 256, 256, Surface::Ledges }, // sr5obj6
    { 0x369d537ac2743ae0ull, 0, 256, 256, Surface::Ledges }, // sr5oba1
    { 0xcaf563f5d1778ba1ull, 0, 256, 256, Surface::Ledges }, // sr5oba3
    { 0x3f344180c39b3ccaull, 0, 512, 512, Surface::Sky }, // sr5bac1
};

bool winter()
{
    static const bool on = imoq_holiday() == PC_HOLIDAY_WINTER;
    return on;
}

const Painted* find(uint64_t key, uint32_t w, uint32_t h)
{
    for (const Painted& p : kWinter) {
        if ((p.key == key || (p.crisis && p.crisis == key)) && p.w == w && p.h == h) {
            return &p;
        }
    }
    return nullptr;
}

// What burns through the crisis towns' textures, code in holes, is fiery where everything else has
// turned blue-green: how much of each texel is that or its charred rim (0 to 1).
std::vector<float> burns(const uint8_t* idx, const uint32_t* palette, int w, int h)
{
    const int reach = h >= 256 ? 5 : 4;
    std::vector<float> out(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint32_t c = palette[idx[static_cast<size_t>(y) * w + x]];
            const uint32_t r = c & 0xFFu, b = c >> 16 & 0xFFu;
            if (r <= 170 || b * 20 >= r * 7) {
                continue;
            }
            for (int j = -reach; j <= reach; j++) {
                for (int i = -reach; i <= reach; i++) {
                    float& o = out[static_cast<size_t>((y + j + h) % h) * w + (x + i + w) % w];
                    o = std::max(o, std::min(1.0f, (static_cast<float>(reach) + 0.5f - std::hypot(static_cast<float>(i), static_cast<float>(j))) / 2.0f));
                }
            }
        }
    }
    return out;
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

    // One size of it alone, n cells across (a power of two): what a larger texture has room for.
    static float cells(float x, float y, int n)
    {
        const float gx = x * static_cast<float>(n) / 256.0f, gy = y * static_cast<float>(n) / 256.0f;
        const float fx = std::floor(gx), fy = std::floor(gy);
        const int x0 = static_cast<int>(fx) & (n - 1), y0 = static_cast<int>(fy) & (n - 1), x1 = (x0 + 1) & (n - 1), y1 = (y0 + 1) & (n - 1);
        float u = gx - fx, v = gy - fy;
        u *= u * (3 - 2 * u);
        v *= v * (3 - 2 * v);
        const float a = cell(x0, y0) + (cell(x1, y0) - cell(x0, y0)) * u, b = cell(x0, y1) + (cell(x1, y1) - cell(x0, y1)) * u;
        return a + (b - a) * v;
    }

private:
    static float cell(int x, int y)
    {
        uint32_t v = static_cast<uint32_t>(x) * 0x8da6b343u ^ static_cast<uint32_t>(y) * 0xd8163841u;
        v = (v ^ v >> 15) * 0x2c1b3c6du;
        v = (v ^ v >> 12) * 0x297a2d39u;
        return static_cast<float>((v ^ v >> 15) >> 8) / 16777216.0f;
    }

    std::array<std::vector<float>, 5> m_grid;
};

// Snow close to, for a texture pack's larger textures: where its soft edges break into clumps and
// specks, and its drifts, grain and crystals. One picture, kSize across for 256 texels, that every
// texture's snow takes; its edges meet, as Noise's do.
class FineSnow {
public:
    FineSnow()
        : m_texels(static_cast<size_t>(kSize) * kSize)
    {
        const Noise noise;
        // (half of it slantwise, or its cells would show as a weave)
        auto turned = [](float x, float y, int n) { return 0.5f + 0.7f * (Noise::cells(x, y, n) + Noise::cells(x + y + 9.0f, y - x, n) - 1.0f); };
        // Low drifts across the wind, which blows a little down the picture.
        std::vector<float> height(m_texels.size());
        for (int y = 0; y < kSize; y++) {
            for (int x = 0; x < kSize; x++) {
                const float tx = static_cast<float>(x) * kTexel, ty = static_cast<float>(y) * kTexel;
                height[static_cast<size_t>(y) * kSize + x] = noise.at(tx + ty, ty * 3.0f - tx) * 2.6f + turned(tx, ty, 64) * 0.22f;
            }
        }
        for (int y = 0; y < kSize; y++) {
            for (int x = 0; x < kSize; x++) {
                const float tx = static_cast<float>(x) * kTexel, ty = static_cast<float>(y) * kTexel;
                auto at = [&](int dx, int dy) { return height[static_cast<size_t>((y + dy) & (kSize - 1)) * kSize + ((x + dx) & (kSize - 1))]; };
                const float crumb = turned(tx, ty, 256), grain = Noise::cells(tx, ty, 1024);
                // Lit from the upper left.
                float light = std::clamp((at(5, 5) - at(-5, -5)) * 42.0f, -15.0f, 9.0f) + 9.0f * (crumb - 0.5f) + 8.0f * (grain - 0.5f);
                if (grain > 0.985f) { // a crystal catching the light
                    light += 16.0f;
                }
                const float edge = 0.7f * (turned(tx, ty, 32) - 0.5f) + 0.5f * (turned(tx, ty, 128) - 0.5f) + 0.3f * (crumb - 0.5f);
                m_texels[static_cast<size_t>(y) * kSize + x] = { static_cast<int8_t>(std::clamp(edge * 120.0f, -127.0f, 127.0f)), static_cast<int8_t>(std::clamp(light * 3.0f, -127.0f, 127.0f)) };
            }
        }
    }
    // `amount` of snow at (x, y) of 256 x 256 texels, over ground as light as `under` (0 to 1), and
    // how much lighter or darker, in colour steps, it is there.
    float at(float x, float y, float amount, float under, float& light) const
    {
        const int px = static_cast<int>(std::lround(x / kTexel)) & (kSize - 1), py = static_cast<int>(std::lround(y / kTexel)) & (kSize - 1);
        const Texel& t = m_texels[static_cast<size_t>(py) * kSize + px];
        light = static_cast<float>(t.light) / 3.0f;
        // (it stays longest between what stands out)
        const float level = 0.5f + static_cast<float>(t.edge) / 120.0f + 0.25f * (under - 0.5f);
        return 0.3f * amount + 0.7f * clamp01((amount - level) * 5.0f + 0.5f) * std::min(1.0f, 0.75f + 0.5f * amount);
    }

private:
    static constexpr int kSize = 1024;
    static constexpr float kTexel = 256.0f / kSize;
    struct Texel {
        int8_t edge, light;
    };
    std::vector<Texel> m_texels;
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
    return bits == 8 && winter() && ((w == 256 && h == 256) || std::any_of(std::begin(kWinter), std::end(kWinter), [&](const Painted& p) { return p.w == w && p.h == h; }));
}

bool paints(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    return may_paint_size(w, h, bits) && (find(key, w, h) || (w == 256 && prop_png(key, nullptr)));
}

bool prop_png(uint64_t key, std::vector<uint8_t>* png)
{
    for (const auto& p : kHolidayProps) {
        if (p.key == key || p.second == key) {
            if (png) {
                png->assign(p.glb + p.at, p.glb + p.at + p.size);
            }
            return true;
        }
    }
    return false;
}

void corrupt(uint64_t key, std::vector<uint32_t>& px, uint32_t pw, uint32_t ph, uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* palette)
{
    const auto* prop = std::find_if(std::begin(kHolidayProps), std::end(kHolidayProps), [key](const auto& p) { return p.second == key; });
    if (prop == std::end(kHolidayProps)) {
        return;
    }
    if (prop->glb == imoq_holiday_hat) { // Grandpa's: its red cloth green (tools/make_holiday_set.py: green)
        for (uint32_t& c : px) {
            const float r = channel(c, 0), g = channel(c, 1), b = channel(c, 2);
            const float k = std::clamp((r - std::max(g, b)) / std::max(r, 1.0f) * 3 - 0.6f, 0.0f, 1.0f);
            c = colour(r + (0.12f * r + 0.3f * g - r) * k, g + (0.5f * r + 0.3f * g - g) * k, b + (0.16f * r + 0.5f * b - b) * k, c);
        }
        return;
    }
    const std::vector<float> burn = burns(idx, palette, static_cast<int>(w), static_cast<int>(h));
    const float s = static_cast<float>(pw) / static_cast<float>(w);
    for (uint32_t y = 0; y < ph; y++) {
        for (uint32_t x = 0; x < pw; x++) {
            uint32_t& c = px[static_cast<size_t>(y) * pw + x];
            const float r = channel(c, 0), g = channel(c, 1), b = channel(c, 2);
            const uint32_t small = palette[idx[static_cast<size_t>(y * h / ph) * w + x * w / pw]];
            const float m = Blend((static_cast<float>(x) + 0.5f) / s - 0.5f, (static_cast<float>(y) + 0.5f) / s - 0.5f, static_cast<int>(w), static_cast<int>(h)).of(burn);
            auto mix = [m](float own, float burnt) { return own + (burnt - own) * m; };
            c = colour(mix(0.60f * r + 0.05f * g, channel(small, 0)), mix(0.92f * g + 0.10f * b, channel(small, 1)), mix(8 + 0.75f * b + 0.30f * g, channel(small, 2)), c); // (tools/make_holiday_set.py: corrupted)
        }
    }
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
    if (p->surface == Surface::Ledges || p->surface == Surface::Shop || p->surface == Surface::Parapet || p->surface == Surface::Coping || p->surface == Surface::CityRoof || p->surface == Surface::ShopTop || p->surface == Surface::Dome || p->surface == Surface::TopDome || p->surface == Surface::Trees || p->surface == Surface::Fence || p->surface == Surface::TileRoof || p->surface == Surface::Rock || p->surface == Surface::Cliff || p->surface == Surface::Thatch) {
        ledge.resize(texels);
        for (int y = 0; y < ih; y++) {
            int above = std::min(y + 3, ih - 1);
            for (int x = 0; x < iw; x++) {
                float me = lum[static_cast<size_t>(y) * w + x];
                ledge[static_cast<size_t>(y) * w + x] = std::clamp((me - lum[static_cast<size_t>(above) * w + x] - 14.0f) / 34.0f, 0.0f, 0.9f) * (me > 70.0f ? 1.0f : 0.5f);
            }
        }
    }

    const bool crisis = p->crisis == key;
    const std::vector<float> burn = crisis ? burns(idx, palette, iw, ih) : std::vector<float>();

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
            if (p->surface == Surface::DaySky) { // high, thin cloud: pale, a little blue left overhead
                const float up = clamp01(1.0f - y / 200.0f), t = clamp01(l / 210.0f), n = noise.at(x * 0.5f, y * 2.0f) - 0.5f;
                const float v = 168 + 52 * t - 46 * up + 60 * n * up;
                (*out)[at] = colour(v * 0.93f, v * 0.99f, v * 1.0f + 18 + 8 * up, c);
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

            // (the same at every edge, whatever the size: the small ones tile too)
            const float n = w >= 256 && h >= 256 ? noise.at(x, y) : noise.at(x * 256.0f / static_cast<float>(w), y * 256.0f / static_cast<float>(h));
            const float dark = clamp01((78.0f - near.of(lum)) / 16.0f); // (joints between stones: snow stays there)
            auto street = [&] { return std::clamp((n - 0.36f) * 6.0f + 0.35f * dark, 0.12f, 0.96f); };
            // (bare patches stay off a tile's edges: the next one's differ)
            const float edge = std::min({ x, static_cast<float>(iw - 1) - x, y, static_cast<float>(ih - 1) - y }) / static_cast<float>(ih);
            auto grass = [&] { return std::clamp(0.9f * clamp01(1.0f - edge * 9.0f) + (n - 0.30f) * 7.0f + 0.5f - 1.1f * clamp01((92.0f - near.of(lum)) / 50.0f), 0.12f, 0.97f); };
            auto brow = [&](float rows) { return std::clamp((rows * (0.7f + 1.4f * (n - 0.2f)) - y) / 7.0f, 0.0f, 0.95f); };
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
            case Surface::Grass: // deep, the darkest tufts through it
                snow = grass();
                tint = 22.0f * (n - 0.5f);
                break;
            case Surface::Cliff: // its brow, then only where the rock juts out
                snow = std::max(brow(30.0f), near.of(ledge) * 0.8f * clamp01((150.0f - y) / 60.0f));
                break;
            case Surface::Rock: // (the grass at its foot)
                snow = std::max({ brow(0.13f * static_cast<float>(ih)), near.of(ledge) * 0.8f, std::clamp((y - 0.92f * static_cast<float>(ih) + 20.0f * (n - 0.5f)) / 8.0f, 0.0f, 0.85f) });
                break;
            case Surface::Thatch: // the straw's upper third is the roof, the painted wall under it
                snow = y < 93.0f ? std::clamp((n - 0.30f) * 6.0f + (l - 110.0f) / 160.0f, 0.0f, 0.95f) : near.of(ledge) * 0.7f;
                tint = 14.0f * (n - 0.5f);
                break;
            case Surface::GateSteps: // masonry, and grass along the bottom
                snow = y > 188.0f ? grass() : std::clamp((n - 0.42f) * 5.0f + 0.3f * dark, 0.0f, 0.8f);
                break;
            case Surface::GateFloor: // swept: the circle stays clear
                snow = std::clamp((n - 0.5f) * 5.0f, 0.0f, 0.75f) * clamp01((std::hypot(x - 127.5f, y - 127.5f) - 96.0f) / 22.0f);
                break;
            case Surface::Shop: // (the ground before the shops is this texture's upper left)
                snow = y < 112.0f && x < 127.5f ? std::clamp((n - 0.36f) * 6.0f, 0.1f, 0.92f) : near.of(ledge) * 0.6f;
                break;
            case Surface::Boards: // (the bridges' planks are this texture's right half)
                snow = x >= 127.5f && y < 192.0f ? std::clamp((n - 0.36f) * 4.0f, 0.05f, 0.88f) * clamp01((l - 24.0f) / 30.0f) : 0.0f;
                tint = 22.0f * (n - 0.5f);
                break;
            case Surface::Fence:
                snow = x >= 191.5f ? std::clamp((n - 0.42f) * 4.0f, 0.0f, 0.8f) : near.of(ledge) * 0.7f;
                break;
            case Surface::TileRoof:
                snow = y < 45.0f && x < 127.5f ? std::clamp((n - 0.30f) * 6.0f, 0.0f, 0.95f) : near.of(ledge) * 0.7f;
                break;
            case Surface::Plaza: // (the coloured stones' pattern shows through)
                snow = street() * (1.0f - 0.75f * clamp01((std::max({ r, g, b }) - std::min({ r, g, b }) - 34.0f) / 40.0f));
                tint = 26.0f * (n - 0.5f);
                break;
            case Surface::Parapet: { // the tops of the pillars and walls
                const bool top = (x >= 224.5f && y < 32.5f) || (x >= 118.5f && x < 127.5f) || (x >= 68.5f && x < 91.0f && y >= 26.5f && y < 41.0f);
                snow = top ? std::clamp((n - 0.28f) * 6.0f, 0.35f, 0.95f) : near.of(ledge) * 0.7f;
                break;
            }
            case Surface::Coping: // the walls' tops are this texture's first rows; a little hangs over
                snow = std::max(y < 8.5f ? std::clamp((n - 0.26f) * 6.0f, 0.4f, 0.95f) : brow(12.0f), near.of(ledge) * 0.7f);
                break;
            case Surface::CityRoof: // (tiles, this texture's right)
                snow = x >= 160.5f && y >= 48.5f && y < 113.5f ? std::clamp((n - 0.30f) * 6.0f, 0.0f, 0.95f) : near.of(ledge) * 0.7f;
                break;
            case Surface::ShopTop:
                snow = x < 127.5f && y < 31.5f ? std::clamp((n - 0.26f) * 6.0f, 0.2f, 0.95f) : near.of(ledge) * 0.7f;
                break;
            case Surface::Dome: // the domes' stones, least where they steepen into walls
                snow = std::max(std::clamp((n - 0.32f) * 6.0f, 0.1f, 0.95f) * clamp01((104.0f - y) / 40.0f), near.of(ledge) * 0.7f);
                break;
            case Surface::TopDome: // (the great dome, flattest at this texture's last rows)
                snow = std::max(std::clamp((n - 0.30f) * 6.0f, 0.1f, 0.95f) * clamp01((y - 110.0f) / 70.0f), near.of(ledge) * 0.7f);
                break;
            case Surface::Trees: // (the leaves are this texture's lower left)
                snow = x < 63.5f && y >= 127.5f ? std::clamp((l - 70.0f) / 70.0f + (n - 0.5f) * 3.0f, 0.0f, 0.9f) : near.of(ledge) * 0.6f;
                break;
            case Surface::Junk: { // broken data: it lies in the same square blocks as the pictures do
                const float block = noise.at(std::floor(x / 8.0f) * 8.0f + 4.0f, std::floor(y / 8.0f) * 8.0f + 4.0f);
                snow = std::clamp((block * 0.7f + n * 0.3f - 0.44f) * 12.0f, 0.0f, 0.9f) * (0.7f + 0.3f * clamp01(l / 60.0f));
                tint = 22.0f * (n - 0.5f);
                break;
            }
            default:
                snow = near.of(ledge);
                break;
            }
            if (s > 2 && snow > 0.02f && p->surface != Surface::Junk) {
                static const FineSnow fine;
                float shade;
                snow = fine.at(x * 256.0f / static_cast<float>(w), y * 256.0f / static_cast<float>(h), snow, l / 255.0f, shade);
                tint += shade - 4.0f; // (room for its lights)
            }
            if (crisis) { // the same snow, turned as the town is, burnt through where the town is
                snow *= 1.0f - near.of(burn);
                const float k = 0.78f + 0.3f * l / 255.0f;
                (*out)[at] = colour(r + ((158 + tint) * k - r) * snow, g + ((222 + tint) * k - g) * snow, b + ((238 + tint) * k - b) * snow, c);
                continue;
            }
            const float k = 0.82f + 0.3f * l / 255.0f; // (what's under still shows in it)
            (*out)[at] = colour(r + ((226 + tint) * k - r) * snow, g + ((236 + tint) * k - g) * snow, b + ((254 + tint) * k - b) * snow, c);
        }
    }
    *scale = s;
    return out;
}

uint32_t painted_mean(uint32_t w, uint32_t h, const uint8_t* idx, const uint32_t* stored_palette)
{
    if (!idx || !stored_palette || !may_paint_size(w, h, 8)) {
        return 0;
    }
    ps2::HostAllocScope host;
    // Asked for every surface, every frame: known by its address, as long as a few of its texels and
    // its colours are the same (another town's can take its place).
    struct Known {
        uint64_t check;
        uint32_t mean;
    };
    static std::unordered_map<const uint8_t*, Known> known;
    const size_t texels = static_cast<size_t>(w) * h;
    uint64_t check = static_cast<uint64_t>(w) << 32 | h;
    auto mix = [&check](const void* at) {
        uint64_t v;
        std::memcpy(&v, at, sizeof v);
        check = (check ^ v) * 0x100000001b3ull;
        check ^= check >> 29;
    };
    for (size_t i = 0; i < 64; i++) {
        mix(idx + texels / 64 * i);
        mix(stored_palette + i * 4);
    }
    auto [entry, first] = known.try_emplace(idx);
    if (!first && entry->second.check == check) {
        return entry->second.mean;
    }
    entry->second = { check, 0 };
    const uint64_t key = texdump::key(8, w, h, idx);
    if (!find(key, w, h)) {
        return 0;
    }
    uint32_t palette[256];
    for (uint32_t i = 0; i < 256; i++) { // (stored in CSM1's order)
        palette[i] = stored_palette[(i & 0xE7) | (i & 8) << 1 | (i & 16) >> 1];
    }
    std::vector<uint32_t> own(texels);
    for (size_t i = 0; i < texels; i++) {
        own[i] = palette[idx[i]];
    }
    int scale = 1;
    const auto painted = paint(key, w, h, idx, palette, &own, &scale);
    uint64_t sum[3] {}, weight = 0;
    for (const uint32_t c : *painted) {
        const uint32_t alpha = c >> 24;
        weight += alpha;
        for (int k = 0; k < 3; k++) {
            sum[k] += static_cast<uint64_t>(alpha) * (c >> (8 * k) & 0xFFu);
        }
    }
    if (weight) {
        entry->second.mean = static_cast<uint32_t>(sum[0] / weight) | static_cast<uint32_t>(sum[1] / weight) << 8 | static_cast<uint32_t>(sum[2] / weight) << 16 | 0x80000000u;
    }
    return entry->second.mean;
}

} // namespace gs::holiday

// Whether the renderer in use draws painted textures: the Vulkan one does.
bool PC_HolidayPaints()
{
    return render::vk_active();
}
