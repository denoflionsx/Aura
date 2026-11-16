// paraLLEl-GS backend library (parallel_gs.dll / libparallel_gs.so): the C API of pgs_api.h
// over paraLLEl-GS. The game loads it at run time (port/ps2/gs_parallel.cpp), so paraLLEl-GS
// (LGPLv3+) stays a separate, replaceable library.
#include "pgs_api.h"

#include "context.hpp"
#include "device.hpp"
#include "gs_interface.hpp"
#include "logging.hpp"
#include "thread_id.hpp"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

using namespace Vulkan;
using namespace ParallelGS;

void emit(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// Granite logs device setup at length; keep warnings and errors only.
struct QuietLog : Util::LoggingInterface {
    bool log(const char* tag, const char* fmt, va_list va) override
    {
        static const bool log_stalls = std::getenv("IMOQ_PGS_LOG_STALLS") != nullptr;
        if (std::strncmp(tag, "[INFO]", 6) == 0 || (!log_stalls && std::strstr(fmt, "Stalled compile"))) {
            return true; // setup chatter; shaders compiled on first use (IMOQ_PGS_LOG_STALLS=1 logs them)
        }
        char buf[512];
        std::vsnprintf(buf, sizeof(buf), fmt, va);
        size_t n = std::strlen(buf);
        while (n && buf[n - 1] == '\n') {
            buf[--n] = 0;
        }
        emit("%s%s", tag, buf);
        return true;
    }
};

pgs_log_fn g_log_fn;

void emit(const char* fmt, ...)
{
    if (!g_log_fn) {
        return;
    }
    char buf[600];
    va_list va;
    va_start(va, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    g_log_fn(buf);
}

struct Readback {
    BufferHandle buffer;
    Fence fence;
    uint32_t width = 0, height = 0;
    bool pending = false;
};

struct Backend {
    Context ctx;
    Device device;
    GSInterface gs;
    VSyncInfo vsync_info = {};
    Readback slots[3];
    int next_slot = 0;
    std::mutex m; // record/vsync callers (one thread normally; several with IMOQ_GS_SYNC_PARSE)
    std::mutex frame_m;
    std::vector<uint32_t> frame;
    int frame_w = 0, frame_h = 0;
    bool have_frame = false;
    // Pipeline hints (see pgs_init): the file, the hints it and the built-in list hold, and
    // how many paraLLEl-GS had recorded when it was last written.
    std::string hint_path;
    std::vector<uint32_t> hints;
    size_t hints_saved = 0;
    uint32_t vsyncs = 0;
};

QuietLog g_log;
Backend* g_backend;

// ---- Pipeline hints ----

// Compute pipelines this game makes paraLLEl-GS compile while rendering (recorded with
// IMOQ_PGS_LOG_STALLS=1 from a run with an empty driver cache): primed at start-up even on
// the first run. Words per hint as in GSRenderer::record_pipeline_hint.
constexpr size_t kHintWords = 12;
#include "pgs_default_hints.inc"

constexpr uint32_t kHintMagic = 0x31485047; // "GPH1"

std::vector<uint32_t> load_hints(const std::string& path)
{
    std::vector<uint32_t> words;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        uint32_t head[2] = {};
        if (std::fread(head, 4, 2, f) == 2 && head[0] == kHintMagic && head[1] < (1u << 20) && head[1] % kHintWords == 0) {
            words.resize(head[1]);
            if (std::fread(words.data(), 4, words.size(), f) != words.size()) {
                words.clear();
            }
        }
        std::fclose(f);
    }
    return words;
}

void save_hints(const std::string& path, const std::vector<uint32_t>& words)
{
    std::string tmp = path + ".tmp";
    if (std::FILE* f = std::fopen(tmp.c_str(), "wb")) {
        uint32_t head[2] = { kHintMagic, static_cast<uint32_t>(words.size()) };
        bool ok = std::fwrite(head, 4, 2, f) == 2 && std::fwrite(words.data(), 4, words.size(), f) == words.size();
        ok = std::fclose(f) == 0 && ok;
        std::remove(path.c_str());
        if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
            std::remove(tmp.c_str());
        }
    }
}

// Appends the hints of `add` that `words` lacks.
void merge_hints(std::vector<uint32_t>& words, const uint32_t* add, size_t n)
{
    for (size_t i = 0; i + kHintWords <= n; i += kHintWords) {
        bool known = false;
        for (size_t j = 0; j + kHintWords <= words.size() && !known; j += kHintWords) {
            known = std::memcmp(&words[j], add + i, kHintWords * 4) == 0;
        }
        if (!known) {
            words.insert(words.end(), add + i, add + i + kHintWords);
        }
    }
}

// Writes the hints once paraLLEl-GS has recorded new ones.
void update_hints(Backend& b)
{
    std::vector<uint32_t> recorded;
    size_t n = b.gs.get_pipeline_hints(recorded);
    if (n == b.hints_saved || b.hint_path.empty()) {
        return;
    }
    b.hints_saved = n;
    size_t before = b.hints.size();
    merge_hints(b.hints, recorded.data(), recorded.size());
    if (b.hints.size() != before) {
        save_hints(b.hint_path, b.hints);
    }
}

void set_priv(GSInterface& gs, uint64_t reg, uint64_t value)
{
    // The port numbers privileged registers by address / 16; paraLLEl-GS keeps each in a
    // 16-byte slot. CSR and IMR stay with the port's GS (event bits, resets).
    if (reg < 0x10) {
        gs.get_priv_register_state().qwords_lo[reg * 2] = value;
    }
}

// Granite keeps a thread index and a logging hook per thread; every thread that touches the
// device (init, then the GS thread) registers as index 0. Calls are serialized by Backend::m.
void attach_thread()
{
    static thread_local bool attached = false;
    if (!attached) {
        attached = true;
        Util::register_thread_index(0);
        Util::set_thread_logging_interface(&g_log);
    }
}

// Copies finished readbacks into the shared frame (the newest wins).
void collect(Backend& b, bool wait)
{
    for (int i = 0; i < 3; i++) {
        int s = (b.next_slot + i) % 3; // oldest first
        Readback& r = b.slots[s];
        if (!r.pending) {
            continue;
        }
        if (!r.fence->wait_timeout(wait ? UINT64_MAX : 0)) {
            continue;
        }
        r.pending = false;
        r.fence.reset();
        const uint32_t* px = static_cast<const uint32_t*>(b.device.map_host_buffer(*r.buffer, MEMORY_ACCESS_READ_BIT));
        std::lock_guard<std::mutex> lk(b.frame_m);
        b.frame.resize(static_cast<size_t>(r.width) * r.height);
        for (size_t k = 0; k < b.frame.size(); k++) {
            b.frame[k] = px[k] | 0xff000000u;
        }
        b.frame_w = static_cast<int>(r.width);
        b.frame_h = static_cast<int>(r.height);
        b.have_frame = true;
    }
}

} // namespace

extern "C" {

int pgs_api_version(void)
{
    return PGS_API_VERSION;
}

int pgs_init(int super_sampling, pgs_log_fn log, const char* pipeline_cache)
{
    g_log_fn = log;
    if (g_backend) {
        return 1;
    }
    attach_thread();
    if (!Context::init_loader(nullptr)) {
        emit("no Vulkan loader");
        return 0;
    }
    auto* b = new Backend;
    if (!b->ctx.init_instance_and_device(nullptr, 0, nullptr, 0, CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT)) {
        emit("no usable Vulkan device");
        delete b;
        return 0;
    }
    b->device.set_context(b->ctx);
    b->device.init_frame_contexts(12); // the GS cycles through many memory contexts per frame
    GSOptions opts = {};
    switch (super_sampling) {
    case 2: opts.super_sampling = SuperSampling::X2; break;
    case 4: opts.super_sampling = SuperSampling::X4; break;
    case 8: opts.super_sampling = SuperSampling::X8; break;
    case 16: opts.super_sampling = SuperSampling::X16; break;
    default: opts.super_sampling = SuperSampling::X1; break;
    }
    // Pipelines this game is known to need, then the ones a previous run had to compile.
    b->hints.assign(kDefaultHints, kDefaultHints + sizeof(kDefaultHints) / sizeof(kDefaultHints[0]) / kHintWords * kHintWords);
    if (pipeline_cache) {
        b->hint_path = pipeline_cache;
        std::vector<uint32_t> saved = load_hints(b->hint_path);
        merge_hints(b->hints, saved.data(), saved.size());
    }
    opts.pipeline_hints = b->hints.data();
    opts.pipeline_hint_words = b->hints.size();
    if (!b->gs.init(&b->device, opts)) {
        emit("paraLLEl-GS failed to start");
        delete b;
        return 0;
    }
    if (!std::getenv("IMOQ_PGS_NO_PREWAIT")) {
        // paraLLEl-GS builds its shader variants on background threads from init(), the hinted
        // ones first. Waiting for those here (the game is still booting, the screen black)
        // keeps their first uses from compiling mid-frame; the rest follow in the background.
        // Instant once the driver has cached them.
        auto t0 = std::chrono::steady_clock::now();
        b->gs.wait_pipeline_precompilation(true);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 300) {
            emit("built %zu known shader variants in %.1f s (first run, or after a driver update)", b->hints.size() / kHintWords, ms / 1000);
        }
    }
    // The game never sets SMODE1 through the port; scanout timing needs it. NTSC, as
    // sceGsResetGraph sets it.
    SMODE1Bits m = {};
    m.RC = 4;
    m.LC = 32;
    m.T1248 = 1;
    m.CMOD = SMODE1Bits::CMOD_NTSC;
    m.PRST = 1;
    m.SINT = 1;
    m.SPML = 4;
    m.CLKSEL = 1;
    m.NVCK = 1;
    m.SLCK2 = 1;
    m.VCKSEL = 1;
    b->gs.get_priv_register_state().smode1 = m;
    const char* ws_sprites = std::getenv("IMOQ_WS_SPRITES"); // =0: keep single-sampled sprites (comparison)
    if (const char* ws = std::getenv("IMOQ_WIDESCREEN"); ws && *ws && *ws != '0' && !(ws_sprites && ws_sprites[0] == '0')) {
        // The widescreen layout draws 2D (text) compressed horizontally: super-sample sprites so
        // letters keep all their strokes.
        Hacks hacks;
        hacks.supersample_sprites = true;
        b->gs.set_hacks(hacks);
    }

    VSyncInfo& vs = b->vsync_info;
    vs.dst_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    vs.dst_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    vs.dst_access = VK_ACCESS_2_TRANSFER_READ_BIT;
    vs.adapt_to_internal_horizontal_resolution = true;
    vs.force_progressive = true;
    vs.anti_blur = true;
    // With 4x super-sampling or more, scan out at twice the resolution from the samples: more
    // detail where the image is stretched (widescreen) or scaled up.
    vs.high_resolution_scanout = super_sampling >= 4;

    emit("paraLLEl-GS on %s (%dx super-sampling)", b->device.get_gpu_properties().deviceName, static_cast<int>(opts.super_sampling));
    g_backend = b;
    return 1;
}

void pgs_record(int type, int path, const void* data, uint32_t bytes)
{
    Backend* b = g_backend;
    if (!b) {
        return;
    }
    std::lock_guard<std::mutex> lk(b->m);
    attach_thread();
    switch (type) {
    case 1: // GIF
        b->gs.gif_transfer(static_cast<uint32_t>(path), data, bytes);
        break;
    case 2: { // PRIV
        uint64_t rec[2];
        std::memcpy(rec, data, sizeof(rec));
        set_priv(b->gs, rec[0], rec[1]);
        break;
    }
    case 3: // PATH_END
        b->gs.get_gif_path(static_cast<uint32_t>(path & 3)) = {};
        break;
    case 4: // KICK
        b->gs.get_gif_path(1) = {};
        break;
    default:
        break;
    }
}

void pgs_vsync(void)
{
    Backend* b = g_backend;
    if (!b) {
        return;
    }
    std::lock_guard<std::mutex> lk(b->m);
    attach_thread();
    collect(*b, false);
    b->gs.flush(); // vsync() expects everything pending to be submitted
    static uint32_t phase;
    b->vsync_info.phase = phase++ & 1;
    ScanoutResult r = b->gs.vsync(b->vsync_info);
    if (std::getenv("IMOQ_PGS_TRACE_SCANOUT")) {
        static int n;
        if (n++ % 120 == 0) {
            emit("scanout: image %p %ux%u format %d", static_cast<void*>(r.image.get()), r.image ? r.image->get_width() : 0, r.image ? r.image->get_height() : 0,
                r.image ? static_cast<int>(r.image->get_format()) : -1);
        }
    }
    Readback& slot = b->slots[b->next_slot];
    if (r.image && !slot.pending) {
        uint32_t w = r.image->get_width(), h = r.image->get_height();
        if (!slot.buffer || slot.width != w || slot.height != h) {
            BufferCreateInfo info = {};
            info.size = static_cast<VkDeviceSize>(w) * h * 4;
            info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            info.domain = BufferDomain::CachedHost;
            slot.buffer = b->device.create_buffer(info);
            slot.width = w;
            slot.height = h;
        }
        auto cmd = b->device.request_command_buffer();
        cmd->copy_image_to_buffer(*slot.buffer, *r.image, 0, {}, { w, h, 1 }, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 });
        cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
        b->device.submit(cmd, &slot.fence);
        slot.pending = true;
        b->next_slot = (b->next_slot + 1) % 3;
    }
    b->device.next_frame_context();
    if (++b->vsyncs % 300 == 0) {
        update_hints(*b); // every 5 s: any pipeline that had to be compiled while rendering
    }
}

size_t pgs_latest(uint32_t* dst, size_t capacity, int* width, int* height)
{
    Backend* b = g_backend;
    if (!b) {
        return 0;
    }
    std::lock_guard<std::mutex> lk(b->frame_m);
    if (!b->have_frame) {
        return 0;
    }
    *width = b->frame_w;
    *height = b->frame_h;
    if (dst && capacity >= b->frame.size()) {
        std::memcpy(dst, b->frame.data(), b->frame.size() * sizeof(uint32_t));
    }
    return b->frame.size();
}

} // extern "C"
