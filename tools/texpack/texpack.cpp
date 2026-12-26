// prepare pads RGB and alpha separately. finish crops the upscale and reapplies local indices.
// --rgba on both passes keeps full colour for every texture/palette pair.
#include "ps2/png.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {

using Image = ps2::PngImage;

Bytes Read(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return {};
    }
    const auto size = static_cast<std::streamoff>(file.tellg());
    if (size <= 0) {
        return {};
    }
    Bytes bytes(static_cast<size_t>(size));
    if (!file.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return bytes;
}

bool Read_Png(const fs::path& path, Image& image, std::string& error, Image::Mode mode = Image::Mode::Color)
{
    const auto data = Read(path);
    return image.Decode(data.data(), data.size(), 16384, mode, error);
}

bool Write(const fs::path& path, const Bytes& data)
{
    auto staging = path;
    staging += ".new";
    std::ofstream file(staging, std::ios::binary);
    if (!file) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    file.close();
    std::error_code error;
    if (file) {
        fs::rename(staging, path, error);
        if (!error) {
            return true;
        }
    }
    fs::remove(staging, error);
    return false;
}

fs::path Texture_Name(const fs::path& path)
{
    auto stem = path.stem().string();
    return stem.size() == 33 && stem[16] == '-' ? fs::path(stem.substr(0, 16) + ".png") : path.filename();
}

template <class Fn> void each_file(const fs::path& dir, bool rgba, Fn&& fn)
{
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().extension() == ".png") {
            files.push_back(e.path());
        }
    }
    std::sort(files.begin(), files.end());
    if (!rgba) {
        files.erase(std::unique(files.begin(), files.end(), [](const auto& left, const auto& right) {
            return Texture_Name(left) == Texture_Name(right);
        }), files.end());
    }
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

int prepare(const fs::path& dump, const fs::path& work, int pad, bool rgba)
{
    fs::create_directories(work / "rgb");
    fs::create_directories(work / "alpha");
    std::atomic<int> made { 0 }, alpha { 0 }, failed { 0 }, changed { 0 }, clamped { 0 };
    each_file(dump, rgba, [&](const fs::path& p) {
        Image im;
        std::string why;
        if (!Read_Png(p, im, why, Image::Mode::Indexed)) {
            std::fprintf(stderr, "%s: %s: left out\n", p.filename().string().c_str(), why.c_str());
            failed++;
            return;
        }
        auto pixel = [&](uint32_t x, uint32_t y) {
            return reinterpret_cast<const uint8_t*>(&im.Palette[im.Indices[static_cast<size_t>(y) * im.Width + x]]);
        };
        // Compare the seam to a sample of internal edges on each axis.
        auto diff = [&](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
            const auto* a = pixel(x0, y0);
            const auto* b = pixel(x1, y1);
            return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) + std::abs(a[3] - b[3]);
        };
        auto tiles = [&](bool horizontal) {
            uint32_t n = horizontal ? im.Width : im.Height, m = horizontal ? im.Height : im.Width;
            if (n < 4) {
                return false;
            }
            const auto step = std::max(1u, n / 16);
            double edge = 0, inner = 0;
            for (uint32_t k = 0; k < m; k++) {
                edge += horizontal ? diff(0, k, n - 1, k) : diff(k, 0, k, n - 1);
                for (uint32_t j = 1; j < n; j += step) {
                    inner += horizontal ? diff(j - 1, k, j, k) : diff(k, j - 1, k, j);
                }
            }
            inner /= (n - 1 + step - 1) / step;
            return edge <= inner * 1.5 + m;
        };
        bool wrap_x = tiles(true), wrap_y = tiles(false);
        auto src = [&](int64_t c, uint32_t n, bool wrap) {
            if (wrap) {
                return static_cast<uint32_t>(((c % n) + n) % n);
            }
            return static_cast<uint32_t>(std::clamp<int64_t>(c, 0, n - 1));
        };
        uint32_t pw = im.Width + 2 * pad, ph = im.Height + 2 * pad;
        const bool transparent = std::any_of(im.Indices.begin(), im.Indices.end(), [&](uint8_t index) { return (im.Palette[index] >> 24) != 255; });
        Bytes rgb(static_cast<size_t>(pw) * ph * 3), grey(transparent ? rgb.size() : 0);
        for (uint32_t y = 0; y < ph; y++) {
            uint32_t sy = src(static_cast<int64_t>(y) - pad, im.Height, wrap_y);
            for (uint32_t x = 0; x < pw; x++) {
                uint32_t sx = src(static_cast<int64_t>(x) - pad, im.Width, wrap_x);
                const auto* c = pixel(sx, sy);
                const size_t offset = (static_cast<size_t>(y) * pw + x) * 3;
                std::copy_n(c, 3, rgb.data() + offset);
                if (transparent) {
                    std::fill_n(grey.data() + offset, 3, c[3]);
                }
            }
        }
        // Invalidate only the upscales whose input changed.
        auto update = [&](const char* part, const Bytes& pixels) {
            const auto file = work / part / p.filename();
            const auto output = work / (std::string("out-") + part) / p.filename();
            std::error_code error;
            if (pixels.empty()) {
                fs::remove(file, error);
            }
            else {
                const auto png = ps2::Encode_Png(pw, ph, 3, pixels);
                if (Read(file) == png) {
                    return true;
                }
                if (!Write(file, png)) {
                    return false;
                }
                ++changed;
            }
            if (!error) {
                fs::remove(output, error);
            }
            return !error;
        };
        alpha += transparent;
        if (!update("rgb", rgb) || !update("alpha", grey)) {
            std::fprintf(stderr, "%s: failed to update workspace\n", p.filename().string().c_str());
            ++failed;
            return;
        }
        if (!wrap_x || !wrap_y) {
            clamped++;
        }
        made++;
    });
    if (!(std::ofstream(work / "pad.txt") << pad << std::endl)) {
        std::fprintf(stderr, "could not write pad.txt\n");
        return 1;
    }
    std::printf("%d prepared (%d with transparency, %d not tiling on an axis: edges repeated there), %d new or changed, %d left out, padding %d\n", made.load(),
        alpha.load(), clamped.load(), changed.load(), failed.load(), pad);
    return failed ? 1 : 0;
}

// Only choose indices used nearby. Equal colours might animate differently.
uint8_t Local_Index(const Image& image, uint32_t x, uint32_t y, const uint8_t* rgb, uint8_t alpha)
{
    auto distance = [&](uint8_t index) {
        const auto* color = reinterpret_cast<const uint8_t*>(&image.Palette[index]);
        int red = rgb[0] - color[0], green = rgb[1] - color[1], blue = rgb[2] - color[2], opacity = alpha - color[3];
        return 3 * red * red + 6 * green * green + blue * blue + 10 * opacity * opacity;
    };
    uint8_t best = image.Indices[y * image.Width + x];
    int error = distance(best);
    for (uint32_t row = y ? y - 1 : 0; error && row <= std::min(y + 1, image.Height - 1); ++row) {
        for (uint32_t column = x ? x - 1 : 0; column <= std::min(x + 1, image.Width - 1); ++column) {
            const auto index = image.Indices[row * image.Width + column];
            const int candidate = distance(index);
            if (candidate < error) {
                best = index;
                error = candidate;
            }
        }
    }
    return best;
}

int finish(const fs::path& dump, const fs::path& work, const fs::path& pack, bool rgba, int want_scale)
{
    int pad;
    if (!(std::ifstream(work / "pad.txt") >> pad) || pad < 0 || pad > 64) {
        pad = 16;
    }
    fs::create_directories(pack / "textures");
    std::atomic<int> made { 0 }, failed { 0 }, missing { 0 };
    each_file(dump, rgba, [&](const fs::path& p) {
        Image orig, up, upa;
        std::string why;
        fs::path out_rgb = work / "out-rgb" / p.filename();
        if (!fs::exists(out_rgb)) {
            missing++;
            return;
        }
        if (!Read_Png(p, orig, why, Image::Mode::Indexed) || !Read_Png(out_rgb, up, why)) {
            std::fprintf(stderr, "%s: %s: left out\n", p.filename().string().c_str(), why.c_str());
            failed++;
            return;
        }
        const auto width = orig.Width + 2 * pad;
        const auto height = orig.Height + 2 * pad;
        const auto scale = up.Scale_For(width, height);
        if (!scale || (want_scale && static_cast<int>(scale) != want_scale)) {
            std::fprintf(stderr, "%s: the upscaled image is %ux%u, not a whole multiple (up to 8) of the padded %ux%u: left out\n", p.filename().string().c_str(),
                up.Width, up.Height, width, height);
            failed++;
            return;
        }
        fs::path out_a = work / "out-alpha" / p.filename();
        const bool have_alpha = fs::exists(out_a);
        if (have_alpha && (!Read_Png(out_a, upa, why) || upa.Width != up.Width || upa.Height != up.Height)) {
            std::fprintf(stderr, "%s: %s: left out\n", out_a.string().c_str(), why.empty() ? "alpha size differs from RGB" : why.c_str());
            failed++;
            return;
        }
        uint32_t w = orig.Width * scale, h = orig.Height * scale, off = pad * scale;
        const int channels = rgba ? 4 : 1;
        Bytes pixels(static_cast<size_t>(w) * h * channels);
        for (uint32_t y = 0; y < h; ++y) {
            for (uint32_t x = 0; x < w; ++x) {
                const size_t source = static_cast<size_t>(y + off) * up.Width + x + off;
                const size_t target = static_cast<size_t>(y) * w + x;
                const auto* rgb = reinterpret_cast<const uint8_t*>(&up.Pixels[source]);
                const auto original = orig.Indices[(y / scale) * orig.Width + x / scale];
                const auto opacity = static_cast<uint8_t>(have_alpha ? upa.Pixels[source] : orig.Palette[original] >> 24);
                if (rgba) {
                    std::copy_n(rgb, 3, pixels.data() + target * 4);
                    pixels[target * 4 + 3] = opacity;
                }
                else {
                    pixels[target] = Local_Index(orig, x / scale, y / scale, rgb, opacity);
                }
            }
        }
        const auto file = pack / "textures" / (rgba ? p.filename() : Texture_Name(p));
        if (rgba) {
            orig.Palette.clear();
        }
        if (!Write(file, ps2::Encode_Png(w, h, channels, pixels, orig.Palette))) {
            std::fprintf(stderr, "%s: failed to write replacement\n", p.filename().string().c_str());
            failed++;
            return;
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
        bool rgba = flag("--rgba");
        if (a.size() == 3) {
            return prepare(a[1], a[2], std::clamp(pad, 0, 64), rgba);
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
        "usage: imoq_texpack prepare DUMP WORK [--rgba] [--pad N]\n"
        "       imoq_texpack finish DUMP WORK PACK [--rgba] [--scale S]\n"
        "(tools/make_texture_pack.sh runs these with an upscaler between)\n");
    return 2;
}
