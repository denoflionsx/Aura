// imoq_texpack: a texture pack from a texture dump and an upscaler (docs/modernization.md: texture
// replacement; tools/make_texture_pack.sh runs the whole thing).
//
//   imoq_texpack prepare DUMP WORK [--pad N]
//       Each indexed PNG of DUMP (--dump-textures, --dump-all-textures) as WORK/rgb/<name>.png, its
//       colours through its palette, padded by N pixels (default 16) on each side, so the upscaler
//       sees past its edges: on an axis where its opposite edges match (it tiles, as a wall or a
//       floor does) with the texture wrapped round, else with its edge pixels repeated (a panel
//       drawn beside another, a sprite: wrapping would put the far side at the join). When it has
//       transparency, its alpha too as WORK/alpha/<name>.png (grey, padded likewise): upscalers
//       made for photos take colour only. An upscaled image whose input changed is removed, so
//       only those are upscaled again.
//   imoq_texpack finish DUMP WORK PACK [--rgba] [--scale S]
//       Each upscaled WORK/out-rgb/<name>.png (and WORK/out-alpha/<name>.png) back: the padding cut
//       off, the colours mapped to the nearest of the texture's palette (an indexed PNG, so the game
//       draws it through the palette it uses: recolours, other players' looks and palette animations
//       still work) or, with --rgba, kept as they are; written to PACK/textures/<name>.png. The
//       scale is the upscaled image's over the padded original (S if given, checked).
#include <miniz.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {

struct Image {
    uint32_t w = 0, h = 0;
    int channels = 0;             // 1 indexed (idx), 3 RGB or 4 RGBA (px, 8 bits a channel)
    Bytes idx, px;
    std::vector<std::array<uint8_t, 4>> palette; // indexed: RGBA (tRNS's alpha, 255 without)
};

uint32_t rbe32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
void be32(Bytes& o, uint32_t v)
{
    for (int k = 3; k >= 0; k--) {
        o.push_back(static_cast<uint8_t>(v >> (8 * k)));
    }
}

bool read_png(const fs::path& path, Image* im, std::string* why)
{
    std::ifstream f(path, std::ios::binary);
    Bytes d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 8 || std::memcmp(d.data(), "\x89PNG\r\n\x1a\n", 8) != 0) {
        *why = "not a PNG";
        return false;
    }
    int depth = 0, type = -1, interlace = 0;
    Bytes idat, plte, trns;
    for (size_t at = 8; at + 12 <= d.size();) {
        uint32_t n = rbe32(&d[at]);
        if (n > d.size() - at - 12) {
            break;
        }
        const char* t = reinterpret_cast<const char*>(&d[at + 4]);
        const uint8_t* c = &d[at + 8];
        if (!std::memcmp(t, "IHDR", 4)) {
            im->w = rbe32(c);
            im->h = rbe32(c + 4);
            depth = c[8];
            type = c[9];
            interlace = c[12];
        }
        else if (!std::memcmp(t, "PLTE", 4)) {
            plte.assign(c, c + n);
        }
        else if (!std::memcmp(t, "tRNS", 4)) {
            trns.assign(c, c + n);
        }
        else if (!std::memcmp(t, "IDAT", 4)) {
            idat.insert(idat.end(), c, c + n);
        }
        at += 12 + n;
    }
    int ch = type == 3 ? 1 : type == 0 ? 1 : type == 4 ? 2 : type == 2 ? 3 : type == 6 ? 4 : 0;
    if (!ch || depth != 8 || interlace || !im->w || !im->h || im->w > 16384 || im->h > 16384) {
        *why = "not an 8-bit non-interlaced indexed, grey, RGB or RGBA PNG";
        return false;
    }
    size_t stride = static_cast<size_t>(im->w) * ch;
    Bytes raw((stride + 1) * im->h);
    mz_ulong len = static_cast<mz_ulong>(raw.size());
    if (mz_uncompress(raw.data(), &len, idat.data(), static_cast<mz_ulong>(idat.size())) != MZ_OK || len != raw.size()) {
        *why = "its image data doesn't inflate";
        return false;
    }
    Bytes prev(stride, 0), cur(stride);
    Bytes all(stride * im->h);
    for (uint32_t y = 0; y < im->h; y++) {
        const uint8_t* row = &raw[y * (stride + 1)];
        uint8_t filter = row[0];
        for (size_t i = 0; i < stride; i++) {
            int a = i >= static_cast<size_t>(ch) ? cur[i - ch] : 0, b = prev[i], c = i >= static_cast<size_t>(ch) ? prev[i - ch] : 0;
            int x = row[1 + i];
            switch (filter) {
            case 1: x += a; break;
            case 2: x += b; break;
            case 3: x += (a + b) / 2; break;
            case 4: {
                int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                x += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                break;
            }
            default: break;
            }
            cur[i] = static_cast<uint8_t>(x);
        }
        std::memcpy(&all[y * stride], cur.data(), stride);
        std::swap(prev, cur);
    }
    if (type == 3) {
        im->channels = 1;
        im->idx = std::move(all);
        for (size_t i = 0; i + 2 < plte.size(); i += 3) {
            size_t k = i / 3;
            im->palette.push_back({ plte[i], plte[i + 1], plte[i + 2], static_cast<uint8_t>(k < trns.size() ? trns[k] : 255) });
        }
        return true;
    }
    // Grey, grey + alpha, RGB, RGBA -> RGB or RGBA.
    im->channels = ch == 2 || ch == 4 ? 4 : 3;
    im->px.resize(static_cast<size_t>(im->w) * im->h * im->channels);
    for (size_t i = 0; i < static_cast<size_t>(im->w) * im->h; i++) {
        const uint8_t* s = &all[i * ch];
        uint8_t* o = &im->px[i * im->channels];
        if (ch <= 2) {
            o[0] = o[1] = o[2] = s[0];
            if (ch == 2) {
                o[3] = s[1];
            }
        }
        else {
            std::memcpy(o, s, im->channels);
        }
    }
    return true;
}

void chunk(Bytes& png, const char* tag, const Bytes& data)
{
    be32(png, static_cast<uint32_t>(data.size()));
    size_t at = png.size();
    png.insert(png.end(), tag, tag + 4);
    png.insert(png.end(), data.begin(), data.end());
    be32(png, static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, &png[at], png.size() - at)));
}

// rows: w * channels bytes each (channels 1 with a palette, 1 grey without, 3, 4).
bool write_png(const fs::path& path, uint32_t w, uint32_t h, int channels, const Bytes& data, const std::vector<std::array<uint8_t, 4>>* palette)
{
    Bytes png = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' }, ih;
    be32(ih, w);
    be32(ih, h);
    ih.push_back(8);
    ih.push_back(static_cast<uint8_t>(palette ? 3 : channels == 1 ? 0 : channels == 3 ? 2 : 6));
    ih.insert(ih.end(), { 0, 0, 0 });
    chunk(png, "IHDR", ih);
    if (palette) {
        Bytes plte, trns;
        bool any = false;
        for (const auto& c : *palette) {
            plte.insert(plte.end(), { c[0], c[1], c[2] });
            trns.push_back(c[3]);
            any |= c[3] != 255;
        }
        chunk(png, "PLTE", plte);
        if (any) {
            chunk(png, "tRNS", trns);
        }
    }
    size_t stride = static_cast<size_t>(w) * channels;
    Bytes raw;
    raw.reserve((stride + 1) * h);
    for (uint32_t y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), data.begin() + static_cast<long>(y * stride), data.begin() + static_cast<long>((y + 1) * stride));
    }
    mz_ulong len = mz_compressBound(static_cast<mz_ulong>(raw.size()));
    Bytes z(len);
    if (mz_compress2(z.data(), &len, raw.data(), static_cast<mz_ulong>(raw.size()), 6) != MZ_OK) {
        return false;
    }
    z.resize(len);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", {});
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(f);
}

template <class Fn> void each_file(const fs::path& dir, Fn&& fn)
{
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().extension() == ".png") {
            files.push_back(e.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::atomic<size_t> next { 0 }, done { 0 };
    std::vector<std::thread> threads;
    unsigned n = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned t = 0; t < n; t++) {
        threads.emplace_back([&] {
            for (size_t i; (i = next++) < files.size();) {
                fn(files[i]);
                size_t d = ++done;
                if (d % 500 == 0) {
                    std::fprintf(stderr, "%zu / %zu\n", d, files.size());
                }
            }
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
}

int prepare(const fs::path& dump, const fs::path& work, int pad)
{
    fs::create_directories(work / "rgb");
    fs::create_directories(work / "alpha");
    std::atomic<int> made { 0 }, alpha { 0 }, failed { 0 }, changed { 0 }, clamped { 0 };
    each_file(dump, [&](const fs::path& p) {
        Image im;
        std::string why;
        if (!read_png(p, &im, &why) || im.channels != 1) {
            std::fprintf(stderr, "%s: %s: left out\n", p.filename().string().c_str(), why.empty() ? "not indexed" : why.c_str());
            failed++;
            return;
        }
        // Whether the texture tiles on each axis: its edge rows (columns) as alike as its rows next
        // to each other are, on average.
        auto colour = [&](uint32_t x, uint32_t y) {
            uint8_t i = im.idx[static_cast<size_t>(y) * im.w + x];
            return i < im.palette.size() ? im.palette[i] : std::array<uint8_t, 4> { 0, 0, 0, 255 };
        };
        auto diff = [&](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
            auto a = colour(x0, y0), b = colour(x1, y1);
            return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) + std::abs(a[3] - b[3]);
        };
        auto tiles = [&](bool horizontal) {
            uint32_t n = horizontal ? im.w : im.h, m = horizontal ? im.h : im.w;
            if (n < 4) {
                return false;
            }
            double edge = 0, inner = 0;
            for (uint32_t k = 0; k < m; k++) {
                edge += horizontal ? diff(0, k, n - 1, k) : diff(k, 0, k, n - 1);
                for (uint32_t j = 1; j < n; j += std::max(1u, n / 16)) {
                    inner += horizontal ? diff(j - 1, k, j, k) : diff(k, j - 1, k, j);
                }
            }
            inner /= (n - 1 + std::max(1u, n / 16) - 1) / std::max(1u, n / 16);
            return edge <= inner * 1.5 + m;
        };
        bool wrap_x = tiles(true), wrap_y = tiles(false);
        auto src = [&](int64_t c, uint32_t n, bool wrap) {
            if (wrap) {
                return static_cast<uint32_t>(((c % n) + n) % n);
            }
            return static_cast<uint32_t>(std::clamp<int64_t>(c, 0, n - 1));
        };
        uint32_t pw = im.w + 2 * pad, ph = im.h + 2 * pad;
        Bytes rgb(static_cast<size_t>(pw) * ph * 3), a(static_cast<size_t>(pw) * ph);
        bool transparent = false;
        for (uint32_t y = 0; y < ph; y++) {
            uint32_t sy = src(static_cast<int64_t>(y) - pad, im.h, wrap_y);
            for (uint32_t x = 0; x < pw; x++) {
                uint32_t sx = src(static_cast<int64_t>(x) - pad, im.w, wrap_x);
                uint8_t i = im.idx[static_cast<size_t>(sy) * im.w + sx];
                std::array<uint8_t, 4> c = i < im.palette.size() ? im.palette[i] : std::array<uint8_t, 4> { 0, 0, 0, 255 };
                size_t o = static_cast<size_t>(y) * pw + x;
                rgb[o * 3] = c[0];
                rgb[o * 3 + 1] = c[1];
                rgb[o * 3 + 2] = c[2];
                a[o] = c[3];
                transparent |= c[3] != 255;
            }
        }
        // Written only when it changed, its upscaled image dropped then (to be made again).
        auto put = [&](const char* part, const Bytes& px) {
            fs::path to = work / part / p.filename();
            fs::path tmp = to;
            tmp += ".new";
            write_png(tmp, pw, ph, 3, px, nullptr);
            std::ifstream x(to, std::ios::binary), y(tmp, std::ios::binary);
            Bytes old((std::istreambuf_iterator<char>(x)), {}), now((std::istreambuf_iterator<char>(y)), {});
            x.close();
            y.close();
            std::error_code ec;
            if (old == now) {
                fs::remove(tmp, ec);
                return;
            }
            fs::rename(tmp, to, ec);
            fs::remove(work / (std::string("out-") + part) / p.filename(), ec);
            changed++;
        };
        put("rgb", rgb);
        if (transparent) {
            Bytes grey(a.size() * 3);
            for (size_t i = 0; i < a.size(); i++) {
                grey[i * 3] = grey[i * 3 + 1] = grey[i * 3 + 2] = a[i];
            }
            put("alpha", grey);
            alpha++;
        }
        if (!wrap_x || !wrap_y) {
            clamped++;
        }
        made++;
    });
    std::FILE* f = std::fopen((work / "pad.txt").string().c_str(), "w");
    if (f) {
        std::fprintf(f, "%d\n", pad);
        std::fclose(f);
    }
    std::printf("%d prepared (%d with transparency, %d not tiling on an axis: edges repeated there), %d new or changed, %d left out, padding %d\n", made.load(),
        alpha.load(), clamped.load(), changed.load(), failed.load(), pad);
    return failed ? 1 : 0;
}

// Nearest palette entry to an RGBA colour: by a perceptual weighting (green most, then red), with
// alpha weighed as much as all three (a texel's transparency must stay what the game had).
struct Nearest {
    const std::vector<std::array<uint8_t, 4>>& pal;
    std::unordered_map<uint32_t, uint8_t> cache;
    uint8_t find(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        uint32_t key = static_cast<uint32_t>(r) | g << 8 | b << 16 | static_cast<uint32_t>(a) << 24;
        auto it = cache.find(key);
        if (it != cache.end()) {
            return it->second;
        }
        long best = -1;
        uint8_t bi = 0;
        for (size_t i = 0; i < pal.size(); i++) {
            long dr = r - pal[i][0], dg = g - pal[i][1], db = b - pal[i][2], da = a - pal[i][3];
            long d = 3 * dr * dr + 6 * dg * dg + 1 * db * db + 10 * da * da;
            if (best < 0 || d < best) {
                best = d;
                bi = static_cast<uint8_t>(i);
            }
        }
        if (cache.size() < (1u << 20)) {
            cache[key] = bi;
        }
        return bi;
    }
};

int finish(const fs::path& dump, const fs::path& work, const fs::path& pack, bool rgba, int want_scale)
{
    int pad = 16;
    if (std::FILE* f = std::fopen((work / "pad.txt").string().c_str(), "r")) {
        if (std::fscanf(f, "%d", &pad) != 1) {
            pad = 16;
        }
        std::fclose(f);
    }
    fs::create_directories(pack / "textures");
    std::atomic<int> made { 0 }, failed { 0 }, missing { 0 };
    each_file(dump, [&](const fs::path& p) {
        Image orig, up, upa;
        std::string why;
        fs::path out_rgb = work / "out-rgb" / p.filename();
        if (!fs::exists(out_rgb)) {
            missing++;
            return;
        }
        if (!read_png(p, &orig, &why) || orig.channels != 1 || !read_png(out_rgb, &up, &why) || up.channels < 3) {
            std::fprintf(stderr, "%s: %s: left out\n", p.filename().string().c_str(), why.c_str());
            failed++;
            return;
        }
        uint32_t pw = orig.w + 2 * pad;
        uint32_t s = up.w / pw;
        if (!s || up.w != pw * s || up.h != (orig.h + 2 * pad) * s || (want_scale && static_cast<int>(s) != want_scale) || s > 8) {
            std::fprintf(stderr, "%s: the upscaled image is %ux%u, not a whole multiple (up to 8) of the padded %ux%u: left out\n", p.filename().string().c_str(),
                up.w, up.h, pw, orig.h + 2 * pad);
            failed++;
            return;
        }
        fs::path out_a = work / "out-alpha" / p.filename();
        bool have_alpha = fs::exists(out_a) && read_png(out_a, &upa, &why) && upa.w == up.w && upa.h == up.h;
        uint32_t w = orig.w * s, h = orig.h * s, off = pad * s;
        // The original's alpha where no upscaled alpha came (an opaque texture's: 255 throughout).
        auto alpha_at = [&](uint32_t x, uint32_t y) -> uint8_t {
            if (have_alpha) {
                return upa.px[(static_cast<size_t>(y + off) * up.w + x + off) * upa.channels];
            }
            uint8_t i = orig.idx[static_cast<size_t>(y / s) * orig.w + x / s];
            return i < orig.palette.size() ? orig.palette[i][3] : 255;
        };
        if (rgba) {
            Bytes px(static_cast<size_t>(w) * h * 4);
            for (uint32_t y = 0; y < h; y++) {
                for (uint32_t x = 0; x < w; x++) {
                    const uint8_t* c = &up.px[(static_cast<size_t>(y + off) * up.w + x + off) * up.channels];
                    uint8_t* o = &px[(static_cast<size_t>(y) * w + x) * 4];
                    o[0] = c[0];
                    o[1] = c[1];
                    o[2] = c[2];
                    o[3] = alpha_at(x, y);
                }
            }
            write_png(pack / "textures" / p.filename(), w, h, 4, px, nullptr);
        }
        else {
            Nearest near { orig.palette, {} };
            Bytes idx(static_cast<size_t>(w) * h);
            for (uint32_t y = 0; y < h; y++) {
                for (uint32_t x = 0; x < w; x++) {
                    const uint8_t* c = &up.px[(static_cast<size_t>(y + off) * up.w + x + off) * up.channels];
                    idx[static_cast<size_t>(y) * w + x] = near.find(c[0], c[1], c[2], alpha_at(x, y));
                }
            }
            write_png(pack / "textures" / p.filename(), w, h, 1, idx, &orig.palette);
        }
        made++;
    });
    std::printf("%d written to %s, %d left out, %d not upscaled\n", made.load(), (pack / "textures").string().c_str(), failed.load(), missing.load());
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> a(argv + 1, argv + argc);
    auto opt = [&](const char* name, int def) {
        for (size_t i = 0; i + 1 < a.size(); i++) {
            if (a[i] == name) {
                int v = std::atoi(a[i + 1].c_str());
                a.erase(a.begin() + static_cast<long>(i), a.begin() + static_cast<long>(i) + 2);
                return v;
            }
        }
        return def;
    };
    auto flag = [&](const char* name) {
        auto it = std::find(a.begin(), a.end(), name);
        if (it == a.end()) {
            return false;
        }
        a.erase(it);
        return true;
    };
    if (!a.empty() && a[0] == "prepare") {
        int pad = opt("--pad", 16);
        if (a.size() == 3) {
            return prepare(a[1], a[2], std::clamp(pad, 0, 64));
        }
    }
    if (!a.empty() && a[0] == "finish") {
        bool rgba = flag("--rgba");
        int scale = opt("--scale", 0);
        if (a.size() == 4) {
            return finish(a[1], a[2], a[3], rgba, scale);
        }
    }
    std::fprintf(stderr,
        "usage: imoq_texpack prepare DUMP WORK [--pad N]\n"
        "       imoq_texpack finish DUMP WORK PACK [--rgba] [--scale S]\n"
        "(tools/make_texture_pack.sh runs these with an upscaler between)\n");
    return 2;
}
