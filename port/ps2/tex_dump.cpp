// Dump in GS order, with the exact palette seen at draw time.
#include "include/pc_frames.h"
#include "ps2/tex_dump.h"

#include "ps2/gs_internal.h"
#include "ps2/memory.h"
#include "ps2/png.h"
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
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace gs::texdump {

namespace {

struct Job {
    std::string name;
    uint32_t w = 0, h = 0;
    uint64_t tex0 = 0;
    long frame = 0;
    std::vector<uint8_t> indices; // one per texel
    std::vector<uint32_t> palette;
};

std::mutex g_m;
std::condition_variable g_cv;
std::deque<Job> g_jobs;
std::set<std::pair<uint64_t, uint64_t>> g_seen;
std::thread sWriter;
bool sFinished = false;
std::filesystem::path g_dir;
constexpr size_t kQueueMax = 256;

const std::string& dir_setting()
{
    static const std::string d = [] {
        const char* e = std::getenv("IMOQ_TEX_DUMP");
        return std::string(e && *e && std::strcmp(e, "0") != 0 ? e : "");
    }();
    return d;
}

const char* psm_name(uint32_t psm)
{
    switch (psm) {
    case detail::PSMT8: return "T8";
    case detail::PSMT4: return "T4";
    case detail::PSMT8H: return "T8H";
    case detail::PSMT4HL: return "T4HL";
    case detail::PSMT4HH: return "T4HH";
    default: return "?";
    }
}

void writer()
{
    ps2::HostAllocScope host;
    size_t written = 0;
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> lock(g_m);
            g_cv.wait(lock, [] { return sFinished || !g_jobs.empty(); });
            if (g_jobs.empty()) {
                return;
            }
            j = std::move(g_jobs.front());
            g_jobs.pop_front();
            g_cv.notify_all();
        }
        const auto format = static_cast<uint32_t>(detail::bits(j.tex0, 20, 6));
        if (!write_now(g_dir / j.name, j.w, j.h, j.indices, j.palette)) {
            continue;
        }
        if (std::FILE* f = ps2::open_file(g_dir / "runtime.tsv", "ab")) {
            const auto base = static_cast<unsigned>(detail::bits(j.tex0, 0, 14));
            const auto palette = static_cast<unsigned>(detail::bits(j.tex0, 37, 14));
            std::fprintf(f, "%s\t%ux%u\t%s\ttbp %04x cbp %04x\tframe %ld\n", j.name.c_str(), j.w, j.h, psm_name(format), base, palette, j.frame);
            std::fclose(f);
        }
        if (++written % 100 == 0) {
            ps2_log("[texdump] %zu textures written to %s", written, g_dir.u8string().c_str());
        }
    }
}

} // namespace

void Finish()
{
    {
        std::lock_guard lock(g_m);
        sFinished = true;
    }
    g_cv.notify_all();
    if (sWriter.joinable()) {
        sWriter.join();
    }
}

uint64_t Palette_Key(const uint32_t* palette, size_t count)
{
    uint64_t hash = 0x84222325cbf29ce4ull;
    for (size_t index = 0; index < count; ++index) {
        hash = (hash ^ palette[index]) * 0x100000001b3ull;
    }
    return hash;
}

std::string Pair_Name(uint64_t texture, uint64_t palette)
{
    char name[38];
    std::snprintf(name, sizeof name, "%016llx-%016llx.png", static_cast<unsigned long long>(texture), static_cast<unsigned long long>(palette));
    return name;
}

bool write_now(const std::filesystem::path& path, uint32_t w, uint32_t h, const std::vector<uint8_t>& indices, const std::vector<uint32_t>& palette)
{
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        return false;
    }
    const auto png = ps2::Encode_Png(w, h, 1, indices, palette, true);
    bool written = false;
    if (auto* file = ps2::open_file(path, "wb")) {
        const auto bytes = std::fwrite(png.data(), 1, png.size(), file);
        written = std::fclose(file) == 0 && bytes == png.size();
        if (!written) {
            std::filesystem::remove(path, ec);
        }
    }
    if (!written) {
        ps2_log("[texdump] %s can't be written", path.u8string().c_str());
        return false;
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

void note(uint64_t texture, uint64_t tex0, uint32_t w, uint32_t h, const uint8_t* indices, const uint32_t* palette)
{
    ps2::HostAllocScope host;
    const auto depth = detail::Palette_Depth(detail::bits(tex0, 20, 6));
    const uint64_t colors = Palette_Key(palette, 1u << depth);
    std::unique_lock lock(g_m);
    if (!g_seen.emplace(texture, colors).second) {
        return;
    }
    g_cv.wait(lock, [] { return sFinished || g_jobs.size() < kQueueMax; });
    if (sFinished) {
        return;
    }
    if (!sWriter.joinable()) {
        g_dir = std::filesystem::u8path(dir_setting());
        std::error_code error;
        std::filesystem::create_directories(g_dir, error);
        ps2_log("[texdump] dumping texture and palette pairs to %s", std::filesystem::absolute(g_dir, error).u8string().c_str());
        sWriter = std::thread(writer);
    }
    auto& job = g_jobs.emplace_back();
    job.name = Pair_Name(texture, colors);
    job.w = w;
    job.h = h;
    job.tex0 = tex0;
    job.frame = gHostFrame.load();
    job.indices.assign(indices, indices + static_cast<size_t>(w) * h);
    job.palette.assign(palette, palette + (1u << depth));
    g_cv.notify_all();
}

} // namespace gs::texdump
