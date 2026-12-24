// Texture replacement (docs/modernization.md: texture replacement): higher-resolution textures
// from texture packs, drawn by the GPU renderer in place of the game's.
//
// A pack is PNGs in a mod (folder or zip), textures/<key>.png, named by the key --dump-textures
// names textures by (tex_dump.h: a hash of the texture's indices, size and depth). A replacement
// is the original's size times a whole factor (2, 3, 4 ... 8) on both sides, in either form:
//   - indexed (a palette PNG, 8 bits or fewer a pixel): its indices drawn through the palette the
//     game draws the texture with, so recolours, other players' looks and palette animations still
//     work. Its own palette is ignored (keep the dump's to edit in it). A 4-bit texture's indices
//     are taken modulo 16.
//   - colour (RGB or RGBA, 8 bits a channel): drawn as it is, whatever palette the game uses (alpha
//     255 is the GS's full 128).
// PNGs are decoded in the background when their texture is first drawn (the game's own meanwhile),
// and the colours a palette makes are kept for reuse, within a memory budget. A PNG that doesn't
// read, or whose size isn't a whole multiple, is logged and left out. IMOQ_TEX_REPLACE=0 turns
// packs off.
//
// A mod's imported textures bring their own (add_hd): a texture made from a larger image than GS
// memory holds keeps that image beside it, a colour replacement of the texture the game uploads.
// Where the game recolours its palette (looks, recolours), each pixel moves by what its texel's
// palette entry moved by, so the large image keeps the recolour.
#include "ps2/tex_replace.h"

#include "ps2/cdvd.h"
#include "ps2/holiday_textures.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/tex_dump.h"

#include "ps2/title_logo.inc" // (tools/make_title_logo.py)

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <list>
#include <map>
#include <set>
#include <mutex>
#include <thread>
#include <unordered_map>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

extern "C" int imoq_title_logo(); // port/host/config_file.cpp: PC Settings' Title logo

namespace gs::texrep {

namespace {

// ---- Aura's logo on the title screen ----

// The four volumes' logos (TITLE1-4.CCS's TEX_xgttit00-03), by texdump::key, the US and European
// discs' and then the Japanese ones' (add_logo adds the Korean): Aura's is drawn in their place, over
// a texture pack's too (an HD pack has the game's own logos enlarged); with the setting on Original,
// the pack's or the game's is.
constexpr uint32_t kLogoW = 512, kLogoH = 256, kLogoBits = 4;
constexpr uint64_t kLogoKeys[] = { 0x2aa0b49f7efb24d8ull, 0x1dd02cc8223afe9dull, 0x23b13e17693c40dbull, 0x1d9743a7d2404417ull,
    0x90a8d5b613825f30ull, 0x0a97774e2b159de1ull, 0xb654cfbfd8b03398ull, 0xab4c672dbb889e4aull };
std::atomic<uint64_t> g_more_logos[4]; // (added while the game runs: 0 is a free place)

bool logo_on()
{
    static const bool on = imoq_title_logo() != 0; // (read when the game starts)
    return on;
}

bool logo_size(uint32_t w, uint32_t h, uint32_t bits)
{
    return w == kLogoW && h == kLogoH && bits == kLogoBits && logo_on();
}

bool is_logo(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    if (!logo_size(w, h, bits)) {
        return false;
    }
    return std::find(std::begin(kLogoKeys), std::end(kLogoKeys), key) != std::end(kLogoKeys)
        || std::any_of(std::begin(g_more_logos), std::end(g_more_logos), [&](const auto& more) { return more.load(std::memory_order_acquire) == key; });
}

struct Image {
    uint32_t w = 0, h = 0;
    bool indexed = false;
    std::vector<uint8_t> idx;    // indexed: one per pixel
    std::vector<uint32_t> rgba;  // colour: A8B8G8R8, alpha in the GS's 0-128
    std::vector<uint32_t> palette; // indexed: its PLTE's colours (A8B8G8R8, alpha 0)
};

enum class St { Unloaded, Loading, Ready, Failed };
struct Entry {
    std::string path;
    St st = St::Unloaded;
    std::shared_ptr<const Image> img;
    size_t bytes = 0; // what img holds (the image budget)
    std::list<uint64_t>::iterator lru_it; // in g_img_lru, while Ready
    // add_hd's: path is a file on disk, and the texture it replaces as the game's file holds it
    // (indices and palette colours), for the recolours.
    bool host = false;
    std::vector<uint8_t> base_idx;
    std::vector<uint32_t> base_rgb;
};

std::mutex g_m;
std::condition_variable g_cv;
std::unordered_map<uint64_t, Entry> g_index; // by key
std::list<uint64_t> g_img_lru;               // the Ready ones' keys, most recently used first
std::deque<uint64_t> g_queue;                // to decode
bool g_indexed = false, g_worker = false;
std::atomic<bool> g_index_ready { false };
std::atomic<uint64_t> g_ready_gen { 0 };
// Immutable after index_locked(): sorted keys for lock-free fast negative checks.
std::vector<uint64_t> g_whole_keys;
std::vector<uint64_t> g_region_size_keys;
// Colours made from a replacement and a palette: by (key, palette), least recently used dropped
// past the budget.
struct Made {
    uint64_t id;
    std::shared_ptr<const std::vector<uint32_t>> px;
    size_t bytes; // what it holds of the budget (a colour replacement's are its image's)
};
std::list<Made> g_lru;
std::unordered_map<uint64_t, std::list<Made>::iterator> g_made;
size_t g_made_bytes = 0;
constexpr size_t kMadeBudget = 384u << 20;
size_t g_used = 0;

bool turned_off()
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_TEX_REPLACE");
        return e && *e == '0';
    }();
    return off;
}

// ---- PNG (non-interlaced; indexed of 1-8 bits, grey, grey + alpha, RGB, RGBA of 8 bits) ----

uint32_t rbe32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

bool decode_png(const std::vector<uint8_t>& d, Image* out, std::string* why)
{
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    if (d.size() < 8 || std::memcmp(d.data(), sig, 8) != 0) {
        *why = "not a PNG";
        return false;
    }
    uint32_t w = 0, h = 0;
    int depth = 0, type = -1, interlace = 0;
    std::vector<uint8_t> idat;
    size_t at = 8;
    while (at + 12 <= d.size()) {
        uint32_t n = rbe32(&d[at]);
        if (n > d.size() - at - 12) {
            *why = "cut short";
            return false;
        }
        const uint8_t* tag = &d[at + 4];
        const uint8_t* c = &d[at + 8];
        if (!std::memcmp(tag, "IHDR", 4) && n >= 13) {
            w = rbe32(c);
            h = rbe32(c + 4);
            depth = c[8];
            type = c[9];
            interlace = c[12];
        }
        else if (!std::memcmp(tag, "PLTE", 4)) {
            for (uint32_t i = 0; i + 3 <= n && out->palette.size() < 256; i += 3) {
                out->palette.push_back(static_cast<uint32_t>(c[i]) | static_cast<uint32_t>(c[i + 1]) << 8 | static_cast<uint32_t>(c[i + 2]) << 16);
            }
        }
        else if (!std::memcmp(tag, "IDAT", 4)) {
            idat.insert(idat.end(), c, c + n);
        }
        else if (!std::memcmp(tag, "IEND", 4)) {
            break;
        }
        at += 12 + n;
    }
    if (!w || !h || w > 8192 || h > 8192) {
        *why = "no size, or larger than 8192";
        return false;
    }
    if (interlace) {
        *why = "interlaced (save it without)";
        return false;
    }
    int channels = type == 3 ? 1 : type == 0 ? 1 : type == 4 ? 2 : type == 2 ? 3 : type == 6 ? 4 : 0;
    bool ok_depth = type == 3 ? (depth == 1 || depth == 2 || depth == 4 || depth == 8) : depth == 8;
    if (!channels || !ok_depth) {
        *why = "an unsupported colour type or depth (indexed, or 8 bits a channel)";
        return false;
    }
    size_t bpp_bits = static_cast<size_t>(channels) * depth;
    size_t stride = (w * bpp_bits + 7) / 8;
    size_t need = (stride + 1) * h;
    std::vector<uint8_t> raw(need);
#ifdef IMOQ_HAVE_MINIZ
    mz_ulong len = static_cast<mz_ulong>(need);
    if (mz_uncompress(raw.data(), &len, idat.data(), static_cast<mz_ulong>(idat.size())) != MZ_OK || len != need) {
        *why = "its image data doesn't inflate";
        return false;
    }
#else
    *why = "this build can't inflate PNGs";
    return false;
#endif
    size_t bpp = std::max<size_t>(1, bpp_bits / 8);
    std::vector<uint8_t> prev(stride, 0), cur(stride);
    out->w = w;
    out->h = h;
    out->indexed = type == 3;
    if (out->indexed) {
        out->idx.resize(static_cast<size_t>(w) * h);
    }
    else {
        out->rgba.resize(static_cast<size_t>(w) * h);
    }
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* row = &raw[y * (stride + 1)];
        uint8_t f = row[0];
        const uint8_t* src_row = row + 1;
        uint8_t* dst_row = cur.data();
        const uint8_t* prv_row = prev.data();
        switch (f) {
        case 0:
            std::memcpy(dst_row, src_row, stride);
            break;
        case 1:
            for (size_t i = 0; i < bpp; i++) dst_row[i] = src_row[i];
            for (size_t i = bpp; i < stride; i++) dst_row[i] = static_cast<uint8_t>(src_row[i] + dst_row[i - bpp]);
            break;
        case 2:
            for (size_t i = 0; i < stride; i++) dst_row[i] = static_cast<uint8_t>(src_row[i] + prv_row[i]);
            break;
        case 3:
            for (size_t i = 0; i < bpp; i++) dst_row[i] = static_cast<uint8_t>(src_row[i] + (prv_row[i] >> 1));
            for (size_t i = bpp; i < stride; i++) dst_row[i] = static_cast<uint8_t>(src_row[i] + ((static_cast<int>(dst_row[i - bpp]) + prv_row[i]) >> 1));
            break;
        case 4:
            for (size_t i = 0; i < bpp; i++) dst_row[i] = static_cast<uint8_t>(src_row[i] + prv_row[i]);
            for (size_t i = bpp; i < stride; i++) {
                int a = dst_row[i - bpp], b = prv_row[i], c = prv_row[i - bpp];
                int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                dst_row[i] = static_cast<uint8_t>(src_row[i] + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c));
            }
            break;
        default:
            *why = "a bad row filter";
            return false;
        }
        if (out->indexed) {
            uint8_t* dst_idx = &out->idx[static_cast<size_t>(y) * w];
            if (depth == 8) {
                std::memcpy(dst_idx, dst_row, w);
            } else if (depth == 4) {
                for (uint32_t px = 0; px < w; px++) {
                    dst_idx[px] = static_cast<uint8_t>((dst_row[px >> 1] >> ((px & 1u) ? 0 : 4)) & 0xFu);
                }
            } else {
                const uint32_t mask = (1u << depth) - 1u;
                for (uint32_t px = 0; px < w; px++) {
                    size_t bit = px * static_cast<size_t>(depth);
                    dst_idx[px] = static_cast<uint8_t>((dst_row[bit >> 3] >> (8 - depth - (bit & 7))) & mask);
                }
            }
        } else {
            uint32_t* dst_px = &out->rgba[static_cast<size_t>(y) * w];
            if (channels == 4) {
                for (uint32_t px = 0; px < w; px++) {
                    const uint8_t* p = &dst_row[px * 4];
                    dst_px[px] = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
                        | (static_cast<uint32_t>(p[2]) << 16) | (((static_cast<uint32_t>(p[3]) * 128u + 127u) / 255u) << 24);
                }
            } else if (channels == 3) {
                for (uint32_t px = 0; px < w; px++) {
                    const uint8_t* p = &dst_row[px * 3];
                    dst_px[px] = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
                        | (static_cast<uint32_t>(p[2]) << 16) | (128u << 24);
                }
            } else {
                for (uint32_t px = 0; px < w; px++) {
                    const uint8_t* p = &dst_row[px * channels];
                    uint32_t g = p[0];
                    uint32_t al = channels == 2 ? p[1] : 255u;
                    dst_px[px] = g | (g << 8) | (g << 16) | (((al * 128u + 127u) / 255u) << 24);
                }
            }
        }
        std::swap(prev, cur);
    }
    // Fully transparent pixels take the mean colour of their opaque neighbours (one pass), so a
    // cutout's mipmaps and filtering don't pull in the PNG's hidden colour as a halo.
    if (!out->indexed && channels != 3 && w > 1 && h > 1) {
        if (std::any_of(out->rgba.begin(), out->rgba.end(), [](uint32_t px) { return (px >> 24) == 0; })) {
            std::vector<uint32_t> bled = out->rgba;
            for (uint32_t y = 0; y < h; y++) {
                const uint32_t y0 = y ? y - 1 : 0, y1 = (y + 1 < h) ? y + 1 : h - 1;
                for (uint32_t x = 0; x < w; x++) {
                    size_t o = static_cast<size_t>(y) * w + x;
                    if ((out->rgba[o] >> 24) != 0) continue;
                    const uint32_t x0 = x ? x - 1 : 0, x1 = (x + 1 < w) ? x + 1 : w - 1;
                    uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
                    for (uint32_t ny = y0; ny <= y1; ny++) {
                        const uint32_t* nr = &out->rgba[static_cast<size_t>(ny) * w];
                        for (uint32_t nx = x0; nx <= x1; nx++) {
                            uint32_t c = nr[nx];
                            if (c >> 24) {
                                sr += c & 0xFFu; sg += (c >> 8) & 0xFFu; sb += (c >> 16) & 0xFFu;
                                cnt++;
                            }
                        }
                    }
                    if (cnt) {
                        bled[o] = (sr / cnt) | ((sg / cnt) << 8) | ((sb / cnt) << 16);
                    }
                }
            }
            out->rgba.swap(bled);
        }
    }
    return true;
}

extern size_t g_img_bytes;
void trim_images_locked();

bool read_host_file(const std::string& path, std::vector<uint8_t>* out)
{
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) {
        return false;
    }
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// An image's rows bottom first (add_hd's PNGs are upright; textures are uploaded as a CCS file
// holds them, bottom row first).
template <typename T>
void flip_rows(T* px, uint32_t w, uint32_t h)
{
    for (uint32_t y = 0; y < h / 2; y++) {
        std::swap_ranges(px + static_cast<size_t>(y) * w, px + static_cast<size_t>(y + 1) * w, px + static_cast<size_t>(h - 1 - y) * w);
    }
}

std::atomic<bool> g_late_hd { false }; // add_hd after the index was made: not in g_whole_keys
std::atomic<int> g_active { -1 };

void worker()
{
    ps2::HostAllocScope host;
    for (;;) {
        uint64_t key;
        std::string path;
        bool host = false;
        {
            std::unique_lock<std::mutex> lock(g_m);
            g_cv.wait(lock, [] { return !g_queue.empty(); });
            key = g_queue.front();
            g_queue.pop_front();
            path = g_index[key].path;
            host = g_index[key].host;
        }
        auto img = std::make_shared<Image>();
        std::vector<uint8_t> bytes;
        std::string why;
        bool ok = (host ? read_host_file(path, &bytes) : ps2::cdvd_read_file(path, &bytes)) && decode_png(bytes, img.get(), &why);
        if (ok && host) {
            flip_rows(img->rgba.data(), img->w, img->h); // (upright, as the texture it replaces is uploaded)
        }
        if (!ok && why.empty()) {
            why = "doesn't read";
        }
        std::lock_guard<std::mutex> lock(g_m);
        Entry& e = g_index[key];
        if (ok) {
            e.img = img;
            e.st = St::Ready;
            e.bytes = img->idx.size() + img->rgba.size() * 4;
            g_img_bytes += e.bytes;
            g_img_lru.push_front(key);
            e.lru_it = g_img_lru.begin();
            trim_images_locked();
        }
        else {
            e.st = St::Failed;
            ps2_log("[texpack] %s: %s: left out", path.c_str(), why.c_str());
        }
        g_ready_gen.fetch_add(1, std::memory_order_release);
    }
}

// A region replacement: a rectangle of textures of one size and depth whose indices there hash to
// `key`, drawn over the rest of the texture enlarged (a page the game writes text into beside a
// font's glyphs: the glyphs replaced, the text the game's).
struct Region {
    uint32_t x, y, w, h;
    uint64_t key, id;
};
std::unordered_map<uint64_t, std::vector<Region>> g_regions; // by texture size and depth (size_key)
std::unordered_map<uint64_t, std::vector<uint64_t>> g_waits;  // a texture's key -> the files it waits for
size_t g_img_bytes = 0;
constexpr size_t kImageBudget = 512u << 20; // decoded PNGs kept (the least recently used dropped, decoded again when needed)

uint64_t size_key(uint32_t w, uint32_t h, uint32_t bits)
{
    return static_cast<uint64_t>(w) << 32 | static_cast<uint64_t>(h) << 8 | bits;
}

// The index of the packs' PNGs, made at the first use (the mods are mounted by then):
// <key>.png, a whole texture; r<W>x<H>b<bits>_<x>_<y>_<w>x<h>_<key>.png, a region of a W x H texture
// (tools/texture_region.py names them).
void index_locked()
{
    if (g_indexed) {
        return;
    }
    g_indexed = true;
    size_t regions = 0;
    for (const std::string& p : ps2::cdvd_mod_paths("textures/")) {
        size_t slash = p.rfind('/');
        std::string name = p.substr(slash + 1);
        if (name.size() == 20 && name.compare(16, 4, ".png") == 0) {
            char* end = nullptr;
            uint64_t key = std::strtoull(name.substr(0, 16).c_str(), &end, 16);
            if (end && *end == 0) {
                g_index[key].path = p;
            }
            continue;
        }
        unsigned W, H, bits, x, y, w, h;
        unsigned long long key;
        char tail[8] = {};
        if (std::sscanf(name.c_str(), "r%ux%ub%u_%u_%u_%ux%u_%16llx%7s", &W, &H, &bits, &x, &y, &w, &h, &key, tail) == 9 && std::strcmp(tail, ".png") == 0 &&
            (bits == 4 || bits == 8) && w && h && x + w <= W && y + h <= H && W <= 1024 && H <= 1024) {
            uint64_t id = (key * 0x9e3779b97f4a7c15ull) ^ (static_cast<uint64_t>(x) << 48 | static_cast<uint64_t>(y) << 32 | w << 16 | h) ^ 0x52454749ull;
            g_index[id].path = p;
            g_regions[size_key(W, H, bits)].push_back({ x, y, w, h, key, id });
            regions++;
        }
    }
    if (!g_index.empty()) {
        ps2_log("[texpack] %zu replacement textures in the mods' texture packs (%zu of them regions)", g_index.size(), regions);
    }
    g_whole_keys.reserve(g_index.size());
    for (const auto& [k, _] : g_index) {
        g_whole_keys.push_back(k);
    }
    std::sort(g_whole_keys.begin(), g_whole_keys.end());
    g_region_size_keys.reserve(g_regions.size());
    for (const auto& [sk, _] : g_regions) {
        g_region_size_keys.push_back(sk);
    }
    std::sort(g_region_size_keys.begin(), g_region_size_keys.end());
    g_index_ready.store(true, std::memory_order_release);
}

uint64_t hash_palette(const uint32_t* palette, int n)
{
    uint64_t h = 0x84222325cbf29ce4ull;
    for (int i = 0; i < n; i++) {
        h = (h ^ palette[i]) * 0x100000001b3ull;
    }
    return h;
}


// Asks for a file's PNG (decoded in the background); its state.
St request_locked(uint64_t id)
{
    Entry& e = g_index[id];
    if (e.st == St::Unloaded) {
        e.st = St::Loading;
        g_queue.push_back(id);
        if (!g_worker) {
            g_worker = true;
            unsigned n = std::clamp(std::thread::hardware_concurrency() / 2u, 2u, 4u);
            for (unsigned i = 0; i < n; i++) {
                std::thread(worker).detach(); // (lives as long as the game)
            }
        }
        g_cv.notify_one();
    }
    return e.st;
}

// The made id of a whole colour (RGB/RGBA) replacement: the image's own pixels, whatever palette.
uint64_t colour_made_id(uint64_t key)
{
    return (key * 0x9e3779b97f4a7c15ull) ^ 0x7e7ull;
}

// The decoded PNGs within their budget: the least recently used dropped (decoded again when asked).
void trim_images_locked()
{
    while (g_img_bytes > kImageBudget && !g_img_lru.empty()) {
        uint64_t id = g_img_lru.back();
        Entry& oldest = g_index[id];
        g_img_lru.pop_back();
        if (oldest.st != St::Ready) continue; // (scale_of left it out since)
        g_img_bytes -= oldest.bytes;
        if (!oldest.img->indexed) {
            // A colour image's made entry is the image itself (counted here, not there): it goes
            // too, or the pixels stayed alive past this budget and were decoded a second time.
            if (auto m = g_made.find(colour_made_id(id)); m != g_made.end()) {
                g_made_bytes -= m->second->bytes;
                g_lru.erase(m->second);
                g_made.erase(m);
            }
        }
        oldest.img.reset();
        oldest.bytes = 0;
        oldest.st = St::Unloaded;
    }
}

// The image's scale over a w x h original, or 0 (logged, left out) when it isn't a whole factor.
uint32_t scale_of(Entry& e, uint32_t w, uint32_t h)
{
    const Image& img = *e.img;
    uint32_t s = w ? img.w / w : 0;
    if (!s || s > 8 || img.w != w * s || img.h != h * s) {
        ps2_log("[texpack] %s is %ux%u: not %ux%u times a whole factor (up to 8): left out", e.path.c_str(), img.w, img.h, w, h);
        e.st = St::Failed;
        e.img.reset();
        return 0;
    }
    return s;
}

std::shared_ptr<const std::vector<uint32_t>> remember_locked(uint64_t made_id, std::shared_ptr<const std::vector<uint32_t>> px, size_t bytes)
{
    g_lru.push_front({ made_id, px, bytes });
    g_made[made_id] = g_lru.begin();
    g_made_bytes += bytes;
    while (g_made_bytes > kMadeBudget && g_lru.size() > 1) {
        const Made& old = g_lru.back();
        g_made_bytes -= old.bytes;
        g_made.erase(old.id);
        g_lru.pop_back();
    }
    return px;
}

// An imported texture's large image (add_hd), drawn with the palette the game draws the texture
// with: the image itself while that palette is the file's own, else each pixel moved by what its
// texel's entry moved by (a recolour keeps the image's detail). Never palette-free for the caller
// (*ignores_palette stays false), so a later recolour is drawn too.
std::shared_ptr<const std::vector<uint32_t>> hd_locked(uint64_t key, Entry& e, uint32_t w, uint32_t h, uint32_t s, const uint32_t* palette, int ncol, uint8_t mask,
    int* scale, uint64_t* id)
{
    const Image& img = *e.img;
    int delta[256][3] = {};
    bool moved = false;
    for (int i = 0; i < ncol && i < static_cast<int>(e.base_rgb.size()); i++) {
        for (int k = 0; k < 3; k++) {
            delta[i][k] = static_cast<int>((palette[i] >> (8 * k)) & 0xFFu) - static_cast<int>((e.base_rgb[i] >> (8 * k)) & 0xFFu);
            moved |= delta[i][k] != 0;
        }
    }
    *scale = static_cast<int>(s);
    if (!moved) {
        *id = colour_made_id(key);
        if (auto m = g_made.find(*id); m != g_made.end()) {
            g_lru.splice(g_lru.begin(), g_lru, m->second);
            return m->second->px;
        }
        if (++g_used == 1) {
            ps2_log("[texpack] drawing replacement textures (the first %ux%u at %ux)", w, h, s);
        }
        return remember_locked(*id, std::shared_ptr<const std::vector<uint32_t>>(e.img, &e.img->rgba), 0);
    }
    *id = (key * 0x9e3779b97f4a7c15ull ^ hash_palette(palette, ncol)) ^ 0x4844ull;
    if (auto m = g_made.find(*id); m != g_made.end()) {
        g_lru.splice(g_lru.begin(), g_lru, m->second);
        return m->second->px;
    }
    if (++g_used == 1) {
        ps2_log("[texpack] drawing replacement textures (the first %ux%u at %ux, recoloured)", w, h, s);
    }
    auto v = std::make_shared<std::vector<uint32_t>>(img.rgba.size());
    for (uint32_t y = 0; y < img.h; y++) {
        const uint8_t* texel = &e.base_idx[static_cast<size_t>(y / s) * w];
        const uint32_t* in = &img.rgba[static_cast<size_t>(y) * img.w];
        uint32_t* out = &(*v)[static_cast<size_t>(y) * img.w];
        for (uint32_t x = 0; x < img.w; x++) {
            const int* d = delta[texel[x / s] & mask];
            uint32_t c = in[x], r = c & 0xFF000000u;
            for (int k = 0; k < 3; k++) {
                r |= static_cast<uint32_t>(std::clamp(static_cast<int>((c >> (8 * k)) & 0xFFu) + d[k], 0, 255)) << (8 * k);
            }
            out[x] = r;
        }
    }
    return remember_locked(*id, v, v->size() * 4);
}

// Aura's logo, decoded when the title screen first draws it (one image for the four volumes).
std::shared_ptr<const std::vector<uint32_t>> logo_locked(int* scale, uint64_t* id)
{
    constexpr uint64_t kId = 0x417572614C6F676Full;
    static bool failed = false;
    if (failed) {
        return nullptr;
    }
    *id = kId;
    *scale = 4;
    if (auto m = g_made.find(kId); m != g_made.end()) {
        g_lru.splice(g_lru.begin(), g_lru, m->second);
        return m->second->px;
    }
    auto img = std::make_shared<Image>();
    std::string why;
    if (!decode_png(std::vector<uint8_t>(std::begin(kTitleLogoPng), std::end(kTitleLogoPng)), img.get(), &why) || img->indexed || img->w != kLogoW * 4 || img->h != kLogoH * 4) {
        ps2_log("[texpack] the title's Aura logo doesn't decode (%s): the game's is drawn", why.c_str());
        failed = true;
        return nullptr;
    }
    ps2_log("[texpack] the title's logo is Aura's (PC Settings, Display, Title logo)");
    return remember_locked(kId, std::shared_ptr<const std::vector<uint32_t>>(img, &img->rgba), img->rgba.size() * 4);
}

} // namespace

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
    if (!read_host_file(texture_png, &bytes) || !decode_png(bytes, &base, &err) || !base.indexed) {
        *why = texture_png + ": " + (err.empty() ? std::string("not an indexed PNG that reads") : err);
        return false;
    }
    if (bits == 4) {
        for (uint8_t& i : base.idx) i &= 0x0F;
    }
    flip_rows(base.idx.data(), base.w, base.h); // (a CCS file holds its textures bottom row first)
    uint64_t key = texdump::key(bits, base.w, base.h, base.idx.data());
    if (std::getenv("IMOQ_TEXREP_TRACE")) {
        ps2_log("[texpack] trace: %s replaces %016llx %ux%u %u-bit", hd_png.c_str(), static_cast<unsigned long long>(key), base.w, base.h, bits);
    }
    std::lock_guard<std::mutex> lock(g_m);
    Entry& e = g_index[key];
    if (e.host && e.path == hd_png) {
        return true; // (registered by an earlier pack of the same folder)
    }
    if (e.st == St::Ready) { // (another image registered for it before: dropped)
        g_img_bytes -= e.bytes;
        g_img_lru.erase(e.lru_it);
    }
    if (e.st == St::Loading) {
        return true; // (being decoded for what was registered first; that stays)
    }
    if (auto m = g_made.find(colour_made_id(key)); m != g_made.end()) {
        g_made_bytes -= m->second->bytes;
        g_lru.erase(m->second);
        g_made.erase(m);
    }
    e = Entry {};
    e.path = hd_png;
    e.host = true;
    e.base_idx = std::move(base.idx);
    e.base_rgb = std::move(base.palette);
    if (g_indexed) {
        g_late_hd.store(true, std::memory_order_release); // (not in the index's sorted keys)
        g_active.store(1, std::memory_order_release);
    }
    else {
        g_active.store(-1, std::memory_order_release); // (active() makes the index, with this in it)
    }
    return true;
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
    v = g_index.empty() ? 0 : 1;
    g_active.store(v, std::memory_order_release);
    return v != 0;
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

bool may_replace_size(uint32_t w, uint32_t h, uint32_t bits)
{
    return active() || holiday::may_paint_size(w, h, bits) || (!turned_off() && logo_size(w, h, bits));
}

bool may_have_replacement(uint64_t key, uint32_t w, uint32_t h, uint32_t bits)
{
    if (holiday::paints(key, w, h, bits) || (!turned_off() && is_logo(key, w, h, bits))) return true;
    if (!g_index_ready.load(std::memory_order_acquire) && !active()) return false;
    static const bool trace = std::getenv("IMOQ_TEXREP_TRACE") != nullptr;
    if (trace && w >= 256 && h >= 256) {
        static std::mutex m;
        static std::set<uint64_t> seen;
        std::lock_guard<std::mutex> lock(m);
        if (seen.insert(key).second) {
            ps2_log("[texpack] trace: %016llx %ux%u %u-bit", static_cast<unsigned long long>(key), w, h, bits);
        }
    }
    if (std::binary_search(g_whole_keys.begin(), g_whole_keys.end(), key) || has_regions_for(w, h, bits)) {
        return true;
    }
    if (g_late_hd.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lock(g_m);
        return g_index.count(key) != 0;
    }
    return false;
}

bool has_regions_for(uint32_t w, uint32_t h, uint32_t bits)
{
    if (!g_index_ready.load(std::memory_order_acquire) && !active()) return false;
    return std::binary_search(g_region_size_keys.begin(), g_region_size_keys.end(), size_key(w, h, bits));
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
        return false;
    }
    for (uint64_t id : w->second) {
        auto it = g_index.find(id);
        if (it != g_index.end() && it->second.st == St::Loading) {
            return false;
        }
    }
    g_waits.erase(w);
    return true;
}

static std::shared_ptr<const std::vector<uint32_t>> lookup_locked(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* idx, const uint32_t* palette, int* scale,
    uint64_t* id, bool* pending, bool* ignores_palette)
{
    index_locked();
    int ncol = bits == 4 ? 16 : 256;
    uint8_t mask = bits == 4 ? 0x0F : 0xFF;
    if (is_logo(key, w, h, bits)) {
        if (auto logo = logo_locked(scale, id)) {
            if (ignores_palette) *ignores_palette = true;
            return logo;
        }
    }
    // The whole texture's replacement first.
    auto it = g_index.find(key);
    if (it != g_index.end()) {
        St st = request_locked(key);
        if (st == St::Loading) {
            *pending = true;
            g_waits[key] = { key };
            return nullptr;
        }
        if (st == St::Ready) {
            Entry& e = it->second;
            g_img_lru.splice(g_img_lru.begin(), g_img_lru, e.lru_it);
            uint32_t s = scale_of(e, w, h);
            if (s) {
                const Image& img = *e.img;
                if (!e.base_idx.empty() && !img.indexed) {
                    return hd_locked(key, e, w, h, s, palette, ncol, mask, scale, id);
                }
                if (ignores_palette) *ignores_palette = !img.indexed;
                uint64_t made_id = img.indexed ? (key * 0x9e3779b97f4a7c15ull ^ hash_palette(palette, ncol)) ^ 0x7e7ull : colour_made_id(key);
                *scale = static_cast<int>(s);
                *id = made_id;
                auto m = g_made.find(made_id);
                if (m != g_made.end()) {
                    g_lru.splice(g_lru.begin(), g_lru, m->second);
                    return m->second->px;
                }
                if (++g_used == 1) {
                    ps2_log("[texpack] drawing replacement textures (the first %ux%u at %ux)", w, h, s);
                }
                if (!img.indexed) {
                    return remember_locked(made_id, std::shared_ptr<const std::vector<uint32_t>>(e.img, &e.img->rgba), 0); // (the image's own)
                }
                auto v = std::make_shared<std::vector<uint32_t>>(img.idx.size());
                for (size_t i = 0; i < img.idx.size(); i++) {
                    (*v)[i] = palette[img.idx[i] & mask];
                }
                return remember_locked(made_id, v, v->size() * 4);
            }
        }
    }
    // Regions: those of this size and depth whose indices match, drawn over the texture enlarged.
    auto rs = g_regions.find(size_key(w, h, bits));
    if (rs == g_regions.end() || !idx) {
        return nullptr;
    }
    uint64_t pal = hash_palette(palette, ncol);
    std::vector<const Region*> hit;
    std::vector<uint8_t> part;
    for (const Region& r : rs->second) {
        part.resize(static_cast<size_t>(r.w) * r.h);
        for (uint32_t y = 0; y < r.h; y++) {
            std::memcpy(&part[static_cast<size_t>(y) * r.w], idx + static_cast<size_t>(r.y + y) * w + r.x, r.w);
        }
        if (texdump::key(bits, r.w, r.h, part.data()) == r.key && g_index[r.id].st != St::Failed) {
            hit.push_back(&r);
        }
    }
    if (hit.empty()) {
        return nullptr;
    }
    bool loading = false;
    std::vector<uint64_t> waits;
    for (const Region* r : hit) {
        waits.push_back(r->id);
        loading |= request_locked(r->id) == St::Loading;
    }
    if (loading) {
        *pending = true;
        g_waits[key] = waits;
        return nullptr;
    }
    uint32_t s = 0;
    uint64_t made_id = key * 0x9e3779b97f4a7c15ull ^ pal ^ 0x5245ull;
    std::vector<std::pair<const Region*, Entry*>> use;
    for (const Region* r : hit) {
        Entry& e = g_index[r->id];
        if (e.st != St::Ready) {
            continue;
        }
        g_img_lru.splice(g_img_lru.begin(), g_img_lru, e.lru_it);
        uint32_t rs_ = scale_of(e, r->w, r->h);
        if (!rs_ || (s && rs_ != s)) {
            continue; // (all a texture's regions at one scale: the first's)
        }
        s = rs_;
        use.push_back({ r, &e });
        made_id = (made_id ^ r->id) * 0x100000001b3ull;
    }
    if (!s) {
        return nullptr;
    }
    *scale = static_cast<int>(s);
    *id = made_id;
    auto m = g_made.find(made_id);
    if (m != g_made.end()) {
        g_lru.splice(g_lru.begin(), g_lru, m->second);
        return m->second->px;
    }
    uint32_t sw = w * s, sh = h * s;
    auto v = std::make_shared<std::vector<uint32_t>>(static_cast<size_t>(sw) * sh);
    for (uint32_t y = 0; y < sh; y++) { // the texture, enlarged
        const uint8_t* row = idx + static_cast<size_t>(y / s) * w;
        uint32_t* out = &(*v)[static_cast<size_t>(y) * sw];
        for (uint32_t x = 0; x < sw; x++) {
            out[x] = palette[row[x / s] & mask];
        }
    }
    for (const auto& [r, e] : use) { // its regions' replacements over it
        const Image& img = *e->img;
        for (uint32_t y = 0; y < img.h; y++) {
            uint32_t* out = &(*v)[static_cast<size_t>(r->y * s + y) * sw + r->x * s];
            for (uint32_t x = 0; x < img.w; x++) {
                size_t k = static_cast<size_t>(y) * img.w + x;
                out[x] = img.indexed ? palette[img.idx[k] & mask] : img.rgba[k];
            }
        }
    }
    if (++g_used == 1) {
        ps2_log("[texpack] drawing replacement textures (the first %ux%u at %ux, by region)", w, h, s);
    }
    return remember_locked(made_id, v, v->size() * 4);
}

std::shared_ptr<const std::vector<uint32_t>> lookup(uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* idx, const uint32_t* palette, int* scale,
    uint64_t* id, bool* pending, bool* ignores_palette)
{
    *pending = false;
    if (ignores_palette) *ignores_palette = false;
    if (!may_have_replacement(key, w, h, bits)) {
        return nullptr;
    }
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_m);
    auto px = turned_off() ? nullptr : lookup_locked(key, w, h, bits, idx, palette, scale, id, pending, ignores_palette);
    if (*pending || !idx || !holiday::paints(key, w, h, bits)) {
        return px;
    }
    // In season, snow and the like go over whichever it is, the pack's or the game's (null).
    uint64_t painted = ((px ? *id : key ^ hash_palette(palette, 256)) ^ 0x484F4C49444159ull) * 0x9e3779b97f4a7c15ull;
    if (auto m = g_made.find(painted); m != g_made.end()) {
        g_lru.splice(g_lru.begin(), g_lru, m->second);
        if (!px) *scale = static_cast<int>(std::lround(std::sqrt(static_cast<double>(m->second->px->size()) / (static_cast<double>(w) * h))));
        *id = painted;
        return m->second->px;
    }
    std::shared_ptr<std::vector<uint32_t>> v;
    if (std::vector<uint8_t> png; !px && holiday::prop_png(key, &png)) {
        auto img = std::make_shared<Image>();
        std::string why;
        if (!decode_png(png, img.get(), &why) || img->indexed || img->w % w || img->w / w != img->h / h || img->h % h) {
            ps2_log("[holiday] a decoration's texture doesn't decode (%s): its small one is drawn", why.c_str());
            return nullptr;
        }
        flip_rows(img->rgba.data(), img->w, img->h);
        holiday::corrupt(key, img->rgba, img->w, img->h, w, h, idx, palette);
        *scale = static_cast<int>(img->w / w);
        v = std::shared_ptr<std::vector<uint32_t>>(img, &img->rgba);
    }
    else {
        v = holiday::paint(key, w, h, idx, palette, px.get(), scale);
    }
    if (!v) {
        return px;
    }
    *id = painted;
    return remember_locked(painted, v, v->size() * 4);
}

} // namespace gs::texrep
