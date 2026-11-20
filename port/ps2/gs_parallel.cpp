// Loads the paraLLEl-GS backend library at run time (see gs_parallel.h, and the library's C
// API in port/gs_parallel/pgs_api.h). Without the library, or with IMOQ_GS_BACKEND=builtin,
// the built-in GS renderer draws.
#include "ps2/gs_parallel.h"

#include "ps2/ps2_log.h"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>

#include "ps2/dynlib.h"
#include "ps2/ps2.h"

#include <string>

namespace gs::pgs {
namespace {

constexpr int kApiVersion = 2; // PGS_API_VERSION

using VersionFn = int (*)();
using InitFn = int (*)(int, void (*)(const char*), const char*);
using RecordFn = void (*)(int, int, const void*, uint32_t);
using VsyncFn = void (*)();
using LatestFn = size_t (*)(uint32_t*, size_t, int*, int*);

RecordFn g_record;
VsyncFn g_vsync;
LatestFn g_latest;
std::atomic<bool> g_active { false };

void log_line(const char* line)
{
    ps2_log("[pgs] %s", line);
}

} // namespace

bool init()
{
    const char* want = std::getenv("IMOQ_GS_BACKEND");
    if (want && !*want) {
        want = nullptr;
    }
    if (want && (std::strcmp(want, "builtin") == 0 || std::strcmp(want, "gpu") == 0)) {
        return false; // (gpu: gs_gpu.cpp, over the built-in renderer)
    }
    if (want && std::strcmp(want, "parallel") != 0) {
        ps2_log("[pgs] unknown IMOQ_GS_BACKEND '%s' (builtin or parallel); trying parallel", want);
    }
    void* lib = ps2::dynlib_open("parallel_gs");
    if (!lib) {
        ps2_log("[pgs] %s not found; using the built-in GS renderer", ps2::dynlib_file("parallel_gs"));
        return false;
    }
    auto version = reinterpret_cast<VersionFn>(ps2::dynlib_symbol(lib, "pgs_api_version"));
    auto init_fn = reinterpret_cast<InitFn>(ps2::dynlib_symbol(lib, "pgs_init"));
    g_record = reinterpret_cast<RecordFn>(ps2::dynlib_symbol(lib, "pgs_record"));
    g_vsync = reinterpret_cast<VsyncFn>(ps2::dynlib_symbol(lib, "pgs_vsync"));
    g_latest = reinterpret_cast<LatestFn>(ps2::dynlib_symbol(lib, "pgs_latest"));
    if (!version || !init_fn || !g_record || !g_vsync || !g_latest || version() != kApiVersion) {
        ps2_log("[pgs] %s is not a matching build (API %d expected); using the built-in GS renderer", ps2::dynlib_file("parallel_gs"), kApiVersion);
        return false;
    }
    // Widescreen compresses 2D (text) horizontally: 4x super-sampling with its high-resolution
    // scanout keeps it legible, so it is the default there.
    int ss = std::getenv("IMOQ_PGS_SS") ? std::atoi(std::getenv("IMOQ_PGS_SS")) : ps2::widescreen() ? 4 : 1;
    std::string cache = ps2::exe_dir() + "pgs_pipelines.bin";
    if (!init_fn(ss, log_line, cache.c_str())) {
        ps2_log("[pgs] using the built-in GS renderer");
        return false;
    }
    g_active = true;
    return true;
}

bool active()
{
    return g_active.load(std::memory_order_relaxed);
}

void record(int type, int path, const void* data, uint32_t bytes)
{
    if (active()) {
        g_record(type, path, data, bytes);
    }
}

void vsync()
{
    if (active()) {
        g_vsync();
    }
}

bool latest(std::vector<uint32_t>& rgba, int& width, int& height)
{
    if (!active()) {
        return false;
    }
    int w = 0, h = 0;
    size_t n = g_latest(nullptr, 0, &w, &h);
    if (!n) {
        return false;
    }
    rgba.resize(n);
    n = g_latest(rgba.data(), rgba.size(), &w, &h); // the frame may have changed size since
    if (!n || n > rgba.size()) {
        return false;
    }
    rgba.resize(n);
    width = w;
    height = h;
    return true;
}

} // namespace gs::pgs
