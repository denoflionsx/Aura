// Packs use textures/<key>.png or <key>-<palette>.png (tex_dump.h). Specific pairs win.
// RGB(A) supplies the final colours. Indexed PNGs follow the live palette.
// Decoded PNGs and palette expansions have separate LRU budgets.
#include "ps2/tex_replace.h"

#include "include/pc_artwork.h"
#include "ps2/cdvd.h"
#include "ps2/gs_internal.h"
#include "ps2/holiday_textures.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/tex_dump.h"
#include "ps2/png.h"
#include "render/toon_palette.h"

#include "ps2/title_logo.inc" // (tools/make_title_logo.py)

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <list>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

extern "C" int imoq_title_logo(); // port/host/config_file.cpp: Aura Settings' Title logo

namespace gs::texrep {

namespace {

// US, European and Japanese title logos. add_logo registers Korean variants.
constexpr uint32_t kLogoW = 512, kLogoH = 256, kLogoBits = 4, kLogoScale = 4;
constexpr uint64_t kLogoKeys[] = { 0x2aa0b49f7efb24d8ull, 0x1dd02cc8223afe9dull, 0x23b13e17693c40dbull, 0x1d9743a7d2404417ull,
    0x90a8d5b613825f30ull, 0x0a97774e2b159de1ull, 0xb654cfbfd8b03398ull, 0xab4c672dbb889e4aull };
std::atomic<uint64_t> g_more_logos[4]; // (added while the game runs: 0 is a free place)

bool logo_size(uint32_t w, uint32_t h, uint32_t bits)
{
    static const bool enabled = imoq_title_logo() != 0;
    return enabled && w == kLogoW && h == kLogoH && bits == kLogoBits;
}

bool is_logo(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    if (!logo_size(w, h, bits)) {
        return false;
    }
    return std::find(std::begin(kLogoKeys), std::end(kLogoKeys), key) != std::end(kLogoKeys)
        || std::any_of(std::begin(g_more_logos), std::end(g_more_logos), [&](const auto& more) { return more.load(std::memory_order_acquire) == key; });
}

// add_picture's, kept until removed as often as added
struct Picture {
    uint32_t width, height, bits;
    int scale;
    std::shared_ptr<const std::vector<uint32_t>> pixels;
    int users;
};
std::mutex g_pictures_m;
std::unordered_map<uint64_t, Picture> g_pictures;
std::atomic<bool> g_has_pictures { false };

bool picture_size(uint32_t w, uint32_t h, uint32_t bits)
{
    if (!g_has_pictures.load(std::memory_order_acquire)) {
        return false;
    }
    std::lock_guard lock(g_pictures_m);
    return std::any_of(g_pictures.begin(), g_pictures.end(), [&](const auto& p) { return p.second.width == w && p.second.height == h && p.second.bits == bits; });
}

Replacement picture(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    Replacement image;
    if (!g_has_pictures.load(std::memory_order_acquire)) {
        return image;
    }
    std::lock_guard lock(g_pictures_m);
    auto p = g_pictures.find(key);
    if (p != g_pictures.end() && p->second.width == w && p->second.height == h && p->second.bits == bits) {
        image.Pixels = p->second.pixels;
        image.Scale = p->second.scale;
        image.Id = key ^ 0x504943545552ull;
        image.IgnoresPalette = true;
    }
    return image;
}

struct Image : ps2::PngImage {
    uint32_t Scale = 0;
    std::shared_ptr<const SurfaceMap> Surface;
};

enum class State { Unloaded, Loading, Ready, Failed };
struct Entry {
    std::string path;
    State state = State::Unloaded;
    std::shared_ptr<const Image> img;
    size_t bytes = 0;
    std::list<uint64_t>::iterator lru_it;
    // Loose HD imports retain the original pixels for palette changes.
    bool host = false;
    bool has_surface = false;
    std::vector<uint8_t> base_idx;
    std::vector<uint32_t> base_palette;
};

struct Request {
    uint64_t Key;
    Entry* File; // Entries stay in the index and are immutable while loading.
    uint32_t Width, Height;
    bool Toon;
    std::vector<uint32_t> Palette;
};

struct Region {
    uint32_t x, y, w, h;
    uint64_t key, id;
};

struct Expansion {
    uint64_t Id;
    std::shared_ptr<const std::vector<uint32_t>> Pixels;
    std::shared_ptr<const std::vector<uint8_t>> Toon;
    int Scale;
    size_t Bytes;
};

struct Variant {
    uint64_t Palette, Id;
};

using Variants = std::vector<Variant>;

// Release the renderer only after all in-flight reservations finish.
std::mutex sReserveMutex;
ImageReserve sReserve;

std::mutex g_m;
std::condition_variable g_cv;
std::condition_variable sSurfacesReady;
uint32_t sPendingSurfaces = 0;
std::unordered_map<uint64_t, Entry> g_index;
// Immutable once published. Late HD imports only change g_index.
std::unordered_map<uint64_t, Variants> sTextures;
std::unordered_map<uint64_t, std::vector<Region>> g_regions;
std::unordered_map<uint64_t, std::vector<uint64_t>> g_waits;
std::deque<Request> g_queue;
bool g_worker = false;
std::atomic<uint64_t> g_ready_gen { 0 };

std::atomic<int> g_active { -1 };
std::atomic<bool> g_late_hd { false };

constexpr size_t kImageBudget = 512u << 20;
constexpr size_t kMadeBudget = 384u << 20;
size_t g_img_bytes = 0;
size_t g_made_bytes = 0;
std::list<uint64_t> g_img_lru;
std::list<Expansion> g_lru;
std::unordered_map<uint64_t, std::list<Expansion>::iterator> g_made;

bool turned_off()
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_TEX_REPLACE");
        return e && *e == '0';
    }();
    return off;
}

// Fully transparent pixels take the mean colour of their opaque neighbours (one pass), so a
// cutout's mipmaps and filtering don't pull in the PNG's hidden colour as a halo.
void bleed_transparent_rgb(std::vector<uint32_t>& rgba, uint32_t w, uint32_t h)
{
    if (w <= 1 || h <= 1 || rgba.size() < static_cast<size_t>(w) * h) {
        return;
    }
    if (!std::any_of(rgba.begin(), rgba.end(), [](uint32_t px) { return (px >> 24) == 0; })) {
        return;
    }
    // Written pixels keep zero alpha and cannot contribute to later taps.
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t y0 = y ? y - 1 : 0, y1 = (y + 1 < h) ? y + 1 : h - 1;
        for (uint32_t x = 0; x < w; x++) {
            const size_t o = static_cast<size_t>(y) * w + x;
            if ((rgba[o] >> 24) != 0) {
                continue;
            }
            const uint32_t x0 = x ? x - 1 : 0, x1 = (x + 1 < w) ? x + 1 : w - 1;
            uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
            for (uint32_t ny = y0; ny <= y1; ny++) {
                const uint32_t* nr = &rgba[static_cast<size_t>(ny) * w];
                for (uint32_t nx = x0; nx <= x1; nx++) {
                    uint32_t c = nr[nx];
                    if (c >> 24) {
                        sr += c & 0xFFu; sg += (c >> 8) & 0xFFu; sb += (c >> 16) & 0xFFu;
                        cnt++;
                    }
                }
            }
            if (cnt) {
                rgba[o] = (sr / cnt) | ((sg / cnt) << 8) | ((sb / cnt) << 16);
            }
        }
    }
}

bool Decode_Texture(Image& image, const uint8_t* data, size_t size, std::string& error)
{
    if (!image.Decode(data, size, 8192, Image::Mode::Texture, error)) {
        return false;
    }
    if (image.AlphaChannel) {
        bleed_transparent_rgb(image.Pixels, image.Width, image.Height);
    }
    return true;
}

bool read_host_file(const std::string& path, std::vector<uint8_t>* out)
{
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0 || static_cast<uint64_t>(size) > SIZE_MAX) {
        return false;
    }
    out->resize(static_cast<size_t>(size));
    file.seekg(0);
    return file.read(reinterpret_cast<char*>(out->data()), static_cast<std::streamsize>(size)).good();
}

// Imported PNGs are upright. CCS stores rows bottom first.
template <typename T>
void flip_rows(T* px, uint32_t w, uint32_t h)
{
    for (uint32_t y = 0; y < h / 2; y++) {
        std::swap_ranges(px + static_cast<size_t>(y) * w, px + static_cast<size_t>(y + 1) * w, px + static_cast<size_t>(h - 1 - y) * w);
    }
}

constexpr uint64_t kImageTag = 0x7e7ull;
constexpr uint64_t kImportTag = 0x4844ull;

uint64_t Image_Id(uint64_t key)
{
    return (key * 0x9e3779b97f4a7c15ull) ^ kImageTag;
}

std::shared_ptr<std::vector<uint32_t>> Expand(const Image& image, const uint32_t* palette, uint8_t mask)
{
    auto pixels = std::make_shared<std::vector<uint32_t>>(image.Indices.size());
    for (size_t index = 0; index < image.Indices.size(); index++) {
        (*pixels)[index] = palette[image.Indices[index] & mask];
    }
    bleed_transparent_rgb(*pixels, image.Width, image.Height);
    return pixels;
}

bool Cached(Replacement& image)
{
    auto entry = g_made.find(image.Id);
    if (entry == g_made.end()) {
        return false;
    }
    auto item = entry->second;
    g_lru.splice(g_lru.begin(), g_lru, item);
    image.Pixels = item->Pixels;
    image.Toon = item->Toon;
    image.Scale = item->Scale;
    return true;
}

void Remember(const Replacement& image, bool owns_pixels = true)
{
    const size_t bytes = (owns_pixels ? image.Pixels->size() * 4 : 0) + (image.Toon ? image.Toon->size() : 0);
    g_lru.push_front({ image.Id, image.Pixels, image.Toon, image.Scale, bytes });
    g_made[image.Id] = g_lru.begin();
    g_made_bytes += bytes;
    while (g_made_bytes > kMadeBudget && g_lru.size() > 1) {
        const auto& old = g_lru.back();
        g_made_bytes -= old.Bytes;
        g_made.erase(old.Id);
        g_lru.pop_back();
    }
}

void Drop_Image(uint64_t key, Entry& entry)
{
    if (entry.state != State::Ready) {
        return;
    }
    g_img_bytes -= entry.bytes;
    g_img_lru.erase(entry.lru_it);
    // An RGB expansion aliases the decoded image.
    if (auto item = g_made.find(Image_Id(key)); item != g_made.end()) {
        g_made_bytes -= item->second->Bytes;
        g_lru.erase(item->second);
        g_made.erase(item);
    }
    entry.img.reset();
    entry.state = State::Unloaded;
}

// NAME.png and an import's NAME.hd.png both have NAME.surface.png.
std::string Surface_Path(const std::string& path)
{
    const bool large = path.size() > 7 && path.compare(path.size() - 7, 7, ".hd.png") == 0;
    return path.substr(0, path.size() - (large ? 7 : 4)) + ".surface.png";
}

std::shared_ptr<const SurfaceMap> Read_Surface(const Request& request)
{
    const auto path = Surface_Path(request.File->path);
    ps2::PngImage map;
    std::vector<uint8_t> bytes;
    std::string why;
    const bool host = request.File->host;
    if (!(host ? read_host_file(path, &bytes) : ps2::cdvd_read_file(path, &bytes)) || !map.Decode(bytes.data(), bytes.size(), 8192, Image::Mode::Surface, why) || !map.Scale_For(request.Width, request.Height)) {
        ps2_log("[texpack] %s: %s", path.c_str(), why.empty() ? "missing or invalid scale" : why.c_str());
        return nullptr;
    }
    if (host) {
        flip_rows(map.Pixels.data(), map.Width, map.Height); // (as its picture)
    }
    return std::make_shared<SurfaceMap>(SurfaceMap{ map.Width, map.Height, std::move(map.Pixels) });
}

Replacement Prepare_Image(const Request& request, const std::shared_ptr<Image>& image)
{
    Replacement result;
    if (request.File->has_surface) {
        image->Surface = Read_Surface(request);
    }
    const auto& palette = request.Palette;
    if (palette.empty()) {
        return result;
    }
    result.Scale = image->Scale;
    result.Id = Image_Id(request.Key);
    if (image->Indexed()) {
        result.Id ^= texdump::Palette_Key(palette.data(), palette.size());
        result.Pixels = Expand(*image, palette.data(), static_cast<uint8_t>(palette.size() - 1));
    }
    else {
        result.Pixels = { image, &image->Pixels };
    }
    const bool flatten = request.Toon && !image->Surface;
    if (flatten) {
        auto toon = std::make_shared<std::vector<uint8_t>>();
        render::Toon_Palette(reinterpret_cast<const uint8_t*>(result.Pixels->data()), result.Pixels->size() * 4, *toon);
        result.Toon = std::move(toon);
    }
    std::lock_guard lock(sReserveMutex);
    if (sReserve) {
        std::weak_ptr<const std::vector<uint32_t>> preload;
        if (!flatten) {
            preload = result.Pixels;
        }
        sReserve(image->Width, image->Height, flatten, Content_Hash(result.Id), preload);
        if (request.Toon && image->Surface) {
            sReserve(image->Surface->Width, image->Surface->Height, false, 0, {});
        }
    }
    return result;
}

bool Load_Image(const Request& request, Image& image)
{
    const Entry& entry = *request.File;
    std::vector<uint8_t> bytes;
    std::string why;
    if (!(entry.host ? read_host_file(entry.path, &bytes) : ps2::cdvd_read_file(entry.path, &bytes))) {
        why = "cannot read file";
    }
    else if (Decode_Texture(image, bytes.data(), bytes.size(), why)) {
        image.Scale = image.Scale_For(request.Width, request.Height);
        if (!image.Scale) {
            why = "expected a 1x to 8x integer scale";
        }
        else if (entry.host && image.Indexed()) {
            why = "expected a colour image";
        }
        else {
            if (entry.host) {
                flip_rows(image.Pixels.data(), image.Width, image.Height);
            }
            return true;
        }
    }
    ps2_log("[texpack] %s: %s: left out", entry.path.c_str(), why.c_str());
    return false;
}

void worker()
{
    ps2::HostAllocScope host;
    for (;;) {
        Request request;
        {
            std::unique_lock lock(g_m);
            g_cv.wait(lock, [] { return !g_queue.empty(); });
            request = std::move(g_queue.front());
            g_queue.pop_front();
        }

        auto image = std::make_shared<Image>();
        const bool loaded = Load_Image(request, *image);
        auto result = loaded ? Prepare_Image(request, image) : Replacement{};

        std::lock_guard lock(g_m);
        Entry& entry = *request.File;
        if (loaded) {
            if ((image->Indexed() || result.Toon) && result.Pixels && !g_made.count(result.Id)) {
                Remember(result, image->Indexed());
            }
            entry.bytes = image->Indices.size() + image->Pixels.size() * 4;
            if (image->Surface) {
                entry.bytes += image->Surface->Pixels.size() * 4;
            }
            entry.img = std::move(image);
            entry.state = State::Ready;
            g_img_bytes += entry.bytes;
            g_img_lru.push_front(request.Key);
            entry.lru_it = g_img_lru.begin();
            while (g_img_bytes > kImageBudget && g_img_lru.size() > 1) {
                const auto key = g_img_lru.back();
                Drop_Image(key, g_index.at(key));
            }
        }
        else {
            entry.state = State::Failed;
        }
        g_ready_gen.fetch_add(1, std::memory_order_release);
        if (entry.has_surface && --sPendingSurfaces == 0) {
            sSurfacesReady.notify_all();
        }
    }
}

uint64_t size_key(uint32_t w, uint32_t h, uint32_t bits)
{
    return static_cast<uint64_t>(w) << 32 | static_cast<uint64_t>(h) << 8 | bits;
}

bool Parse_Key(const char* name, uint64_t& value)
{
    const auto result = std::from_chars(name, name + 16, value, 16);
    return result.ec == std::errc() && result.ptr == name + 16;
}

void index_locked()
{
    if (g_active.load(std::memory_order_relaxed) >= 0) {
        return;
    }
    size_t regions = 0;
    for (const auto& [key, entry] : g_index) {
        sTextures.try_emplace(key);
    }
    const auto paths = ps2::cdvd_mod_paths("textures/");
    for (const std::string& p : paths) {
        const auto name = p.substr(p.rfind('/') + 1);
        const bool pair = name.size() == 37 && name[16] == '-';
        if ((name.size() == 20 || pair) && name.compare(name.size() - 4, 4, ".png") == 0) {
            uint64_t texture, palette;
            if (Parse_Key(name.data(), texture) && (!pair || Parse_Key(name.data() + 17, palette))) {
                auto& variants = sTextures[texture];
                uint64_t id = texture;
                if (pair) {
                    id = (Image_Id(texture) ^ palette) * 0xff51afd7ed558ccdull;
                    variants.push_back({ palette, id });
                }
                auto& entry = g_index[id];
                if (!entry.host) {
                    entry.path = p;
                    entry.has_surface = std::binary_search(paths.begin(), paths.end(), Surface_Path(p));
                }
            }
            continue;
        }
        unsigned W, H, bits, x, y, w, h;
        unsigned long long key;
        char tail[8] = {};
        if (std::sscanf(name.c_str(), "r%ux%ub%u_%u_%u_%ux%u_%16llx%7s", &W, &H, &bits, &x, &y, &w, &h, &key, tail) == 9 && std::strcmp(tail, ".png") == 0 &&
            (bits == 4 || bits == 8) && w && h && W <= 1024 && H <= 1024 && w <= W && h <= H && x <= W - w && y <= H - h) {
            uint64_t id = (key * 0x9e3779b97f4a7c15ull) ^ (static_cast<uint64_t>(x) << 48 | static_cast<uint64_t>(y) << 32 | w << 16 | h) ^ 0x52454749ull;
            g_index[id].path = p;
            g_regions[size_key(W, H, bits)].push_back({ x, y, w, h, key, id });
            regions++;
        }
    }
    if (!g_index.empty()) {
        ps2_log("[texpack] %zu replacement textures in the mods' texture packs (%zu of them regions)", g_index.size(), regions);
    }
    g_active.store(!g_index.empty(), std::memory_order_release);
}

State Request_Image(uint64_t id, Entry& e, uint32_t width, uint32_t height, const uint32_t* palette = nullptr, int count = 0, bool toon = false)
{
    if (e.state == State::Unloaded) {
        e.state = State::Loading;
        if (e.has_surface) {
            ++sPendingSurfaces;
        }
        g_queue.push_back({ id, &e, width, height, toon, {} });
        if (palette && !e.host) {
            g_queue.back().Palette.assign(palette, palette + count);
        }
        if (!g_worker) {
            g_worker = true;
            unsigned n = std::clamp(std::thread::hardware_concurrency() / 2u, 2u, 4u);
            for (unsigned i = 0; i < n; i++) {
                std::thread(worker).detach();
            }
        }
        g_cv.notify_one();
    }
    else if (e.state == State::Ready) {
        g_img_lru.splice(g_img_lru.begin(), g_img_lru, e.lru_it);
    }
    return e.state;
}

// Preserve the imported image's edge alpha when the game fades its palette.
void Recolour(Replacement& image, const Entry& entry, uint32_t width, const uint32_t* palette, int colors)
{
    const Image& img = *entry.img;
    const auto& base = entry.base_palette;
    const int count = std::min(colors, static_cast<int>(base.size()));
    if (std::equal(base.begin(), base.begin() + count, palette)) {
        image.Pixels = { entry.img, &img.Pixels };
        return;
    }
    image.Id ^= texdump::Palette_Key(palette, colors) ^ kImageTag ^ kImportTag;
    if (Cached(image)) {
        return;
    }
    struct Change {
        int Color[3] {};
        float Opacity = 1;
        uint32_t Reveal = 0;
    } changes[256];
    for (int index = 0; index < count; ++index) {
        auto& change = changes[index];
        for (int channel = 0; channel < 3; ++channel) {
            int shift = channel * 8;
            change.Color[channel] = static_cast<int>((palette[index] >> shift) & 255) - static_cast<int>((base[index] >> shift) & 255);
        }
        const uint32_t from = base[index] >> 24;
        const uint32_t to = palette[index] >> 24;
        if (from) {
            change.Opacity = static_cast<float>(to) / from;
        }
        else if (to) {
            change.Reveal = to;
        }
    }
    auto v = std::make_shared<std::vector<uint32_t>>(img.Pixels.size());
    for (uint32_t y = 0; y < img.Height; y++) {
        const uint8_t* texel = &entry.base_idx[static_cast<size_t>(y / img.Scale) * width];
        const uint32_t* in = &img.Pixels[static_cast<size_t>(y) * img.Width];
        uint32_t* out = &(*v)[static_cast<size_t>(y) * img.Width];
        for (uint32_t x = 0; x < img.Width; x++) {
            const auto& change = changes[texel[x / img.Scale] & (colors - 1)];
            uint32_t alpha = change.Reveal ? change.Reveal : static_cast<uint32_t>((in[x] >> 24) * change.Opacity + 0.5f);
            uint32_t r = std::min(alpha, 128u) << 24;
            for (int channel = 0; channel < 3; ++channel) {
                const int value = static_cast<int>((in[x] >> (8 * channel)) & 255) + change.Color[channel];
                r |= static_cast<uint32_t>(std::clamp(value, 0, 255)) << (8 * channel);
            }
            out[x] = r;
        }
    }
    image.Pixels = std::move(v);
    Remember(image);
}

Replacement Title_Logo()
{
    static bool failed = false;
    if (failed) {
        return {};
    }
    Replacement logo;
    logo.Id = 0x417572614C6F676Full;
    logo.Scale = kLogoScale;
    logo.IgnoresPalette = true;
    if (Cached(logo)) {
        return logo;
    }
    auto img = std::make_shared<Image>();
    std::string why;
    if (!Decode_Texture(*img, kTitleLogoPng, sizeof kTitleLogoPng, why) || img->Indexed() || img->Scale_For(kLogoW, kLogoH) != kLogoScale) {
        ps2_log("[texpack] the title's Aura logo doesn't decode (%s): the game's is drawn", why.c_str());
        failed = true;
        return {};
    }
    ps2_log("[texpack] the title's logo is Aura's (Aura Settings, System, Title logo)");
    logo.Pixels = { img, &img->Pixels };
    Remember(logo);
    return logo;
}

} // namespace

bool Load_Atlas(const char* path, uint32_t width, uint32_t height, ps2::PngImage& image)
{
    std::vector<uint8_t> bytes;
    if (turned_off() || !ps2::cdvd_read_file(path, &bytes)) {
        return false;
    }
    std::string error;
    if (!image.Decode(bytes.data(), bytes.size(), 8 * std::max(width, height), Image::Mode::Texture, error) || image.Indexed() || !image.Scale_For(width, height)) {
        ps2_log("[texpack] %s: expected a 1x to 8x colour atlas (%ux%u)", path, width, height);
        return false;
    }
    return true;
}

bool add_hd(const std::string& texture_png, const std::string& hd_png, uint32_t bits, std::string* why)
{
    if (turned_off()) {
        *why = "texture packs are off (IMOQ_TEX_REPLACE=0)";
        return false;
    }
    ps2::HostAllocScope host;
    std::vector<uint8_t> bytes;
    Image base;
    std::string err;
    if (!read_host_file(texture_png, &bytes) || !Decode_Texture(base, bytes.data(), bytes.size(), err) || !base.Indexed()) {
        *why = texture_png + ": " + (err.empty() ? std::string("not an indexed PNG that reads") : err);
        return false;
    }
    if (bits == 4) {
        for (auto& index : base.Indices) {
            index &= 15;
        }
    }
    flip_rows(base.Indices.data(), base.Width, base.Height);
    uint64_t key = texdump::key(bits, base.Width, base.Height, base.Indices.data());
    if (std::getenv("IMOQ_TEXREP_TRACE")) {
        ps2_log("[texpack] trace: %s replaces %016llx %ux%u %u-bit", hd_png.c_str(), static_cast<unsigned long long>(key), base.Width, base.Height, bits);
    }
    std::lock_guard<std::mutex> lock(g_m);
    Entry& e = g_index[key];
    if ((e.host && e.path == hd_png) || e.state == State::Loading) {
        return true;
    }
    Drop_Image(key, e);
    e = Entry {};
    e.path = hd_png;
    e.host = true;
    std::error_code ec;
    e.has_surface = std::filesystem::is_regular_file(std::filesystem::u8path(Surface_Path(hd_png)), ec);
    e.base_idx = std::move(base.Indices);
    e.base_palette = std::move(base.Palette);
    if (g_active.load(std::memory_order_relaxed) >= 0) {
        g_late_hd.store(true, std::memory_order_release);
        g_active.store(1, std::memory_order_release);
    }
    return true;
}

void Set_Texture_Reserve(ImageReserve reserve)
{
    std::lock_guard lock(sReserveMutex);
    sReserve = std::move(reserve);
}

bool active()
{
    if (turned_off()) {
        return false;
    }
    int v = g_active.load(std::memory_order_acquire);
    if (v >= 0) {
        return v != 0;
    }
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_m);
    index_locked();
    return !g_index.empty();
}

void add_logo(const uint8_t* pixels)
{
    std::vector<uint8_t> idx(kLogoW * kLogoH);
    for (size_t i = 0; i < idx.size(); i++) {
        idx[i] = (pixels[i / 2] >> (i % 2 * 4)) & 0x0F;
    }
    const uint64_t key = texdump::key(kLogoBits, kLogoW, kLogoH, idx.data());
    for (auto& more : g_more_logos) {
        uint64_t none = 0;
        if (more.compare_exchange_strong(none, key, std::memory_order_acq_rel) || none == key) {
            return;
        }
    }
}

void add_picture(uint64_t key, uint32_t width, uint32_t height, uint32_t bits, int scale, std::shared_ptr<const std::vector<uint32_t>> pixels)
{
    ps2::HostAllocScope host;
    std::lock_guard lock(g_pictures_m);
    const auto known = g_pictures.find(key);
    const int users = known == g_pictures.end() ? 0 : known->second.users;
    g_pictures[key] = { width, height, bits, scale, std::move(pixels), users + 1 };
    g_has_pictures.store(true, std::memory_order_release);
}

void remove_picture(uint64_t key)
{
    ps2::HostAllocScope host;
    std::lock_guard lock(g_pictures_m);
    const auto p = g_pictures.find(key);
    if (p != g_pictures.end() && --p->second.users <= 0) {
        g_pictures.erase(p);
    }
}

bool may_replace_size(uint32_t w, uint32_t h, uint32_t bits)
{
    return active() || holiday::may_paint_size(w, h, bits) || (!turned_off() && (logo_size(w, h, bits) || picture_size(w, h, bits)));
}

struct Selection {
    uint64_t Id;
    const Variants* Pairs;
    uint64_t PaletteKey;
};

static Selection Select_Image(uint64_t key, const uint32_t* palette, int count)
{
    const auto found = sTextures.find(key);
    if (found == sTextures.end() || found->second.empty()) {
        return { key, nullptr, 0 };
    }
    const auto hash = texdump::Palette_Key(palette, count);
    for (const auto& variant : found->second) {
        if (variant.Palette == hash) {
            return { variant.Id, &found->second, hash };
        }
    }
    return { key, &found->second, hash };
}

bool Preload_Surface(uint32_t width, uint32_t height, uint32_t bits, const uint8_t* pixels, const uint32_t* colors)
{
    if (!active() || (bits != 4 && bits != 8) || !pixels || !colors || !width || !height || width > 1024 || height > 1024) {
        return false;
    }
    ps2::HostAllocScope host;
    std::vector<uint8_t> unpacked;
    pixels = detail::Unpack_Indices(pixels, width, height, width, bits, unpacked);
    const auto key = texdump::key(bits, width, height, pixels);
    if (!sTextures.count(key)) {
        return false;
    }
    uint32_t palette[256];
    if (bits == 8) {
        for (uint32_t index = 0; index < 256; ++index) {
            palette[index] = colors[PC_PaletteSlot(index)];
        }
        colors = palette;
    }
    const auto selection = Select_Image(key, colors, 1 << bits);
    const auto selected = selection.Id;
    std::lock_guard lock(g_m);
    const auto entry = g_index.find(selected);
    if (entry == g_index.end()) {
        return false;
    }
    const bool surface = entry->second.has_surface;
    if (Request_Image(selected, entry->second, width, height, colors, 1 << bits, surface) == State::Failed) {
        return false;
    }
    // Only the active palette needs a GPU upload.
    if (surface && selection.Pairs && selection.Pairs->size() > 1) {
        for (const auto& variant : *selection.Pairs) {
            auto& other = g_index.at(variant.Id);
            if (variant.Id != selected && other.has_surface) {
                Request_Image(variant.Id, other, width, height);
            }
        }
        if (auto fallback = g_index.find(key); fallback != g_index.end() && selected != key) {
            Request_Image(key, fallback->second, width, height);
        }
    }
    return true;
}

void Wait_For_Surfaces()
{
    std::unique_lock lock(g_m);
    sSurfacesReady.wait_for(lock, std::chrono::milliseconds(500), [] { return sPendingSurfaces == 0; });
}

bool may_have_replacement(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    if (holiday::paints(key, w, h, bits) || (!turned_off() && (is_logo(key, w, h, bits) || picture(key, w, h, bits).Pixels))) {
        return true;
    }
    if (!active()) {
        return false;
    }
    static const bool trace = std::getenv("IMOQ_TEXREP_TRACE") != nullptr;
    if (trace && w >= 256 && h >= 256) {
        static std::mutex m;
        static std::set<uint64_t> seen;
        std::lock_guard<std::mutex> lock(m);
        if (seen.insert(key).second) {
            ps2_log("[texpack] trace: %016llx %ux%u %u-bit", static_cast<unsigned long long>(key), w, h, bits);
        }
    }
    if (sTextures.count(key) || g_regions.count(size_key(w, h, bits))) {
        return true;
    }
    if (g_late_hd.load(std::memory_order_acquire)) {
        std::lock_guard lock(g_m);
        return g_index.count(key) != 0;
    }
    return false;
}

bool has_regions_for(uint32_t w, uint32_t h, uint32_t bits)
{
    return active() && g_regions.count(size_key(w, h, bits));
}

uint64_t ready_generation()
{
    return g_ready_gen.load(std::memory_order_acquire);
}

bool ready(uint64_t key)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto w = g_waits.find(key);
    if (w == g_waits.end()) {
        auto entry = g_index.find(key);
        return entry == g_index.end() || entry->second.state != State::Loading;
    }
    for (uint64_t id : w->second) {
        auto it = g_index.find(id);
        if (it != g_index.end() && it->second.state == State::Loading) {
            return false;
        }
    }
    g_waits.erase(w);
    return true;
}

static Replacement Whole_Image(const Selection& selection, uint32_t width, uint32_t height, const uint32_t* palette, int colors, bool toon)
{
    const auto id = selection.Id;
    auto file = g_index.find(id);
    if (file == g_index.end()) {
        return {};
    }
    auto& entry = file->second;
    Replacement image;
    const auto state = Request_Image(id, entry, width, height, palette, colors, toon);
    if (state == State::Loading) {
        image.Id = id;
        image.Pending = true;
        return image;
    }
    if (state != State::Ready) {
        return {};
    }
    image.Scale = entry.img->Scale;
    image.Id = Image_Id(id);
    image.Surface = entry.img->Surface;
    if (entry.host) {
        Recolour(image, entry, width, palette, colors);
        return image;
    }

    const auto& source = entry.img;
    if (source->Indexed()) {
        image.Id ^= selection.Pairs ? selection.PaletteKey : texdump::Palette_Key(palette, colors);
        if (!Cached(image)) {
            image.Pixels = Expand(*source, palette, static_cast<uint8_t>(colors - 1));
            Remember(image);
        }
    }
    else {
        image.IgnoresPalette = !selection.Pairs;
        if (!toon || image.Surface || !Cached(image)) {
            image.Pixels = { source, &source->Pixels };
        }
    }
    return image;
}

static Replacement Regions(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* indices, const uint32_t* palette)
{
    const auto regions = g_regions.find(size_key(w, h, bits));
    if (!indices || regions == g_regions.end()) {
        return {};
    }

    std::vector<uint8_t> part;
    std::vector<uint64_t> waits;
    std::vector<std::pair<const Region*, const Image*>> matches;
    uint32_t scale = 0;
    const Region* previous = nullptr;
    uint64_t hash = 0;
    for (const auto& region : regions->second) {
        auto& entry = g_index.at(region.id);
        if (entry.state == State::Failed) {
            continue;
        }
        if (!previous || previous->x != region.x || previous->y != region.y || previous->w != region.w || previous->h != region.h) {
            part.resize(static_cast<size_t>(region.w) * region.h);
            for (uint32_t y = 0; y < region.h; ++y) {
                std::memcpy(part.data() + y * region.w, indices + (region.y + y) * w + region.x, region.w);
            }
            hash = texdump::key(bits, region.w, region.h, part.data());
            previous = &region;
        }
        if (hash != region.key) {
            continue;
        }
        if (Request_Image(region.id, entry, region.w, region.h) == State::Loading) {
            waits.push_back(region.id);
        }
        else if (!scale || scale == entry.img->Scale) {
            scale = entry.img->Scale;
            matches.emplace_back(&region, entry.img.get());
        }
    }
    Replacement image;
    if (!waits.empty()) {
        image.Pending = true;
        image.Id = key;
        g_waits[key] = std::move(waits);
        return image;
    }
    if (!scale) {
        return {};
    }
    image.Scale = scale;
    image.Id = key * 0x9e3779b97f4a7c15ull ^ texdump::Palette_Key(palette, 1 << bits) ^ 0x5245ull;
    for (const auto& [region, source] : matches) {
        image.Id = (image.Id ^ region->id) * 0x100000001b3ull;
    }
    if (Cached(image)) {
        return image;
    }
    const uint8_t mask = bits == 4 ? 0x0F : 0xFF;
    uint32_t sw = w * scale, sh = h * scale;
    auto v = std::make_shared<std::vector<uint32_t>>(static_cast<size_t>(sw) * sh);
    for (uint32_t y = 0; y < sh; y++) { // the texture, enlarged
        const uint8_t* row = indices + static_cast<size_t>(y / scale) * w;
        uint32_t* out = &(*v)[static_cast<size_t>(y) * sw];
        for (uint32_t x = 0; x < sw; x++) {
            out[x] = palette[row[x / scale] & mask];
        }
    }
    for (const auto& [r, source] : matches) { // its regions' replacements over it
        const Image& img = *source;
        for (uint32_t y = 0; y < img.Height; y++) {
            uint32_t* out = &(*v)[static_cast<size_t>(r->y * scale + y) * sw + r->x * scale];
            for (uint32_t x = 0; x < img.Width; x++) {
                size_t k = static_cast<size_t>(y) * img.Width + x;
                out[x] = img.Indexed() ? palette[img.Indices[k] & mask] : img.Pixels[k];
            }
        }
    }
    image.Pixels = std::move(v);
    Remember(image);
    return image;
}

static Replacement Lookup_Pack(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* indices, const uint32_t* palette, bool toon)
{
    if (is_logo(key, w, h, bits)) {
        if (auto logo = Title_Logo(); logo.Pixels) {
            return logo;
        }
    }
    if (auto own = picture(key, w, h, bits); own.Pixels) {
        return own;
    }
    const int colors = 1 << bits;
    auto selection = Select_Image(key, palette, colors);
    auto image = Whole_Image(selection, w, h, palette, colors, toon);
    if (!image.Pixels && !image.Pending && selection.Id != key) {
        selection.Id = key;
        image = Whole_Image(selection, w, h, palette, colors, toon);
    }
    if (image.Pixels || image.Pending) {
        return image;
    }
    return Regions(key, w, h, bits, indices, palette);
}

Replacement lookup(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* idx, const uint32_t* palette, bool toon)
{
    ps2::HostAllocScope host;
    std::lock_guard lock(g_m);
    Replacement image;
    if (!turned_off()) {
        index_locked();
        image = Lookup_Pack(key, w, h, bits, idx, palette, toon);
    }
    if (image.Pending || !idx || !holiday::paints(key, w, h, bits)) {
        return image;
    }

    const auto base = image.Pixels ? image.Id : key ^ texdump::Palette_Key(palette, 1 << bits);
    Replacement painted;
    painted.Id = (base ^ 0x484F4C49444159ull) * 0x9e3779b97f4a7c15ull;
    painted.Surface = image.Surface;
    painted.IgnoresPalette = image.IgnoresPalette;
    if (Cached(painted)) {
        return painted;
    }
    if (std::vector<uint8_t> png; !image.Pixels && holiday::prop_png(key, &png)) {
        auto source = std::make_shared<Image>();
        std::string why;
        if (!Decode_Texture(*source, png.data(), png.size(), why) || source->Indexed() || source->Width % w || source->Width / w != source->Height / h || source->Height % h) {
            ps2_log("[holiday] a decoration's texture doesn't decode (%s): its small one is drawn", why.c_str());
            return {};
        }
        flip_rows(source->Pixels.data(), source->Width, source->Height);
        holiday::corrupt(key, source->Pixels, source->Width, source->Height, w, h, idx, palette);
        painted.Scale = static_cast<int>(source->Width / w);
        painted.Pixels = { source, &source->Pixels };
    }
    else {
        painted.Scale = image.Scale;
        painted.Pixels = holiday::paint(key, w, h, idx, palette, image.Pixels.get(), &painted.Scale);
    }
    if (!painted.Pixels) {
        return image;
    }
    Remember(painted);
    return painted;
}

} // namespace gs::texrep
