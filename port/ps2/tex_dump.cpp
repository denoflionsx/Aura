// Texture dumping (--dump-textures DIR, IMOQ_TEX_DUMP=DIR): every paletted texture the game draws
// with, written once as an indexed PNG named by its key, for higher-resolution replacements
// (docs/modernization.md: texture replacement).
//
// The key is a hash of the texture's indices, its size and its depth (4 or 8 bits), not of its
// palette: the same image under another palette (Kite's recolours, other players' looks, palette
// animations) is the same texture, so one replacement serves every palette it's drawn with. The PNG
// holds the indices with the first palette it was seen with (alpha 0-128 as 0-255), so it shows as
// the game drew it and keeps its indices for an indexed replacement. index.tsv beside the PNGs
// lists each with its size, format, where in GS memory it was first seen and the host frame.
//
// Called from the texture cache (gs.cpp: texture_lookup) on the GS thread; the PNGs are written by
// a thread of their own. Textures in memory the GPU renderer drew into (an offscreen effect read as
// a texture) aren't textures the game has: left out.
#include "include/pc_frames.h"
#include "ps2/tex_dump.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/zip.h"

#include <cstddef>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif


namespace gs::texdump {

namespace {

struct Job {
    uint64_t key;
    uint32_t w, h, bits, psm, tbp, cbp;
    long frame;
    std::vector<uint8_t> indices; // one per texel
    uint32_t palette[256];
};

std::mutex g_m;
std::condition_variable g_cv;
std::deque<Job> g_jobs;
std::unordered_set<uint64_t> g_seen;
std::filesystem::path g_dir;
bool g_started = false;
size_t g_written = 0;
constexpr size_t kQueueMax = 256; // (a burst of new textures beyond it waits for the next sighting)

const std::string& dir_setting()
{
    static const std::string d = [] {
        const char* e = std::getenv("IMOQ_TEX_DUMP");
        return std::string(e && *e && std::strcmp(e, "0") != 0 ? e : "");
    }();
    return d;
}

uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0)
{
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) {
                v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            }
            table[i] = v;
        }
        made = true;
    }
    c = ~c;
    for (size_t i = 0; i < n; i++) {
        c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    }
    return ~c;
}

void be32(std::vector<uint8_t>& o, uint32_t v)
{
    for (int k = 3; k >= 0; k--) {
        o.push_back(static_cast<uint8_t>(v >> (8 * k)));
    }
}

void chunk(std::vector<uint8_t>& png, const char* tag, const std::vector<uint8_t>& data)
{
    be32(png, static_cast<uint32_t>(data.size()));
    size_t at = png.size();
    png.insert(png.end(), tag, tag + 4);
    png.insert(png.end(), data.begin(), data.end());
    be32(png, crc32(&png[at], png.size() - at));
}

// zlib: deflated with miniz when the build has it, else stored blocks.
std::vector<uint8_t> zlib(const std::vector<uint8_t>& raw)
{
#ifdef IMOQ_HAVE_MINIZ
    {
        mz_ulong len = mz_compressBound(static_cast<mz_ulong>(raw.size()));
        std::vector<uint8_t> d(len);
        if (mz_compress2(d.data(), &len, raw.data(), static_cast<mz_ulong>(raw.size()), 6) == MZ_OK) {
            d.resize(len);
            return d;
        }
    }
#endif
    std::vector<uint8_t> z = { 0x78, 0x01 };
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
    be32(z, (b << 16) | a);
    return z;
}

// An 8-bit indexed PNG (a 4-bit texture's indices are under 16: its palette has 16 entries).
bool write_png(const std::filesystem::path& path, const Job& j)
{
    int colors = j.bits == 4 ? 16 : 256;
    std::vector<uint8_t> png = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    std::vector<uint8_t> ihdr;
    be32(ihdr, j.w);
    be32(ihdr, j.h);
    ihdr.insert(ihdr.end(), { 8, 3, 0, 0, 0 }); // 8 bits, indexed
    chunk(png, "IHDR", ihdr);
    std::vector<uint8_t> plte, trns;
    for (int i = 0; i < colors; i++) {
        uint32_t c = j.palette[i];
        plte.push_back(static_cast<uint8_t>(c));
        plte.push_back(static_cast<uint8_t>(c >> 8));
        plte.push_back(static_cast<uint8_t>(c >> 16));
        uint32_t a = c >> 24;
        trns.push_back(static_cast<uint8_t>(a >= 128 ? 255 : (a * 255 + 64) / 128)); // (the GS's 0-128)
    }
    chunk(png, "PLTE", plte);
    chunk(png, "tRNS", trns);
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(j.w + 1) * j.h);
    for (uint32_t y = 0; y < j.h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), j.indices.begin() + static_cast<std::ptrdiff_t>(y * j.w), j.indices.begin() + static_cast<std::ptrdiff_t>((y + 1) * j.w));
    }
    chunk(png, "IDAT", zlib(raw));
    chunk(png, "IEND", {});
    std::FILE* f = ps2::open_file(path, "wb");
    if (!f) {
        return false;
    }
    bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
    std::fclose(f);
    return ok;
}

const char* psm_name(uint32_t psm)
{
    switch (psm) {
    case 0x13: return "T8";
    case 0x14: return "T4";
    case 0x1b: return "T8H";
    case 0x24: return "T4HL";
    case 0x2c: return "T4HH";
    default: return "?";
    }
}

void writer()
{
    ps2::HostAllocScope host;
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> lock(g_m);
            g_cv.wait(lock, [] { return !g_jobs.empty(); });
            j = std::move(g_jobs.front());
            g_jobs.pop_front();
        }
        char name[64];
        std::snprintf(name, sizeof name, "%016llx.png", static_cast<unsigned long long>(j.key));
        std::filesystem::path path = g_dir / name;
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            continue; // (an earlier run's)
        }
        if (!write_png(path, j)) {
            ps2_log("[texdump] %s can't be written", path.u8string().c_str());
            continue;
        }
        if (std::FILE* f = ps2::open_file(g_dir / "index.tsv", "ab")) {
            std::fprintf(f, "%s\t%ux%u\t%s\ttbp %04x cbp %04x\tframe %ld\n", name, j.w, j.h, psm_name(j.psm), j.tbp, j.cbp, j.frame);
            std::fclose(f);
        }
        size_t n;
        {
            std::lock_guard<std::mutex> lock(g_m);
            n = ++g_written;
        }
        if (n % 100 == 0) {
            ps2_log("[texdump] %zu textures written to %s", n, g_dir.u8string().c_str());
        }
    }
}

} // namespace

bool write_now(const std::filesystem::path& dir, uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* indices, const uint32_t* palette,
    const std::string& where)
{
    char name[64];
    std::snprintf(name, sizeof name, "%016llx.png", static_cast<unsigned long long>(key));
    std::filesystem::path path = dir / name;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        return false;
    }
    Job j;
    j.key = key;
    j.w = w;
    j.h = h;
    j.bits = bits;
    j.indices.assign(indices, indices + static_cast<size_t>(w) * h);
    std::memcpy(j.palette, palette, sizeof j.palette);
    if (!write_png(path, j)) {
        return false;
    }
    if (std::FILE* f = ps2::open_file(dir / "index.tsv", "ab")) {
        std::fprintf(f, "%s\t%ux%u\t%s\t%s\n", name, w, h, bits == 8 ? "T8" : "T4", where.c_str());
        std::fclose(f);
    }
    return true;
}

bool enabled()
{
    return !dir_setting().empty();
}

uint64_t key(uint32_t bits, uint32_t w, uint32_t h, const uint8_t* indices)
{
    uint64_t a = 0xcbf29ce484222325ull ^ (static_cast<uint64_t>(bits) << 40 | static_cast<uint64_t>(w) << 20 | h);
    uint64_t b = 0x9e3779b97f4a7c15ull;
    size_t n = static_cast<size_t>(w) * h;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        std::memcpy(&v, indices + i, 8);
        a = (a ^ v) * 0x100000001b3ull;
        b = (b + v) * 0xff51afd7ed558ccdull;
        b ^= b >> 31;
    }
    for (; i < n; i++) {
        a = (a ^ indices[i]) * 0x100000001b3ull;
    }
    return a ^ (b >> 17) ^ (b << 9);
}

void note(uint32_t psm, uint32_t tbp, uint32_t cbp, uint32_t w, uint32_t h, const uint32_t* raw, const uint32_t* palette)
{
    if (!enabled() || w == 0 || h == 0 || w > 1024 || h > 1024) {
        return;
    }
    ps2::HostAllocScope host;
    uint32_t bits = psm == 0x13 || psm == 0x1b ? 8 : 4;
    size_t n = static_cast<size_t>(w) * h;
    thread_local std::vector<uint8_t> idx;
    idx.resize(n);
    for (size_t i = 0; i < n; i++) {
        idx[i] = static_cast<uint8_t>(raw[i] & (bits == 8 ? 0xFF : 0x0F));
    }
    uint64_t k = key(bits, w, h, idx.data());
    std::lock_guard<std::mutex> lock(g_m);
    if (g_seen.count(k) || g_jobs.size() >= kQueueMax) {
        return;
    }
    if (!g_started) {
        g_started = true;
        g_dir = std::filesystem::u8path(dir_setting());
        std::error_code ec;
        std::filesystem::create_directories(g_dir, ec);
        ps2_log("[texdump] dumping the game's textures to %s (each once, by its key)", std::filesystem::absolute(g_dir, ec).u8string().c_str());
        std::thread(writer).detach(); // (lives as long as the game)
    }
    g_seen.insert(k);
    Job j;
    j.key = k;
    j.w = w;
    j.h = h;
    j.bits = bits;
    j.psm = psm;
    j.tbp = tbp;
    j.cbp = cbp;
    j.frame = gHostFrame.load();
    j.indices = idx;
    std::memcpy(j.palette, palette, sizeof j.palette);
    g_jobs.push_back(std::move(j));
    g_cv.notify_one();
}

} // namespace gs::texdump
