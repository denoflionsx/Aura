// The GPU renderer (gs_gpu.h). Shaders: port/ps2/shaders/gs.vert, gs.frag.
#include "ps2/gs_gpu.h"

#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "render/scene_capture.h"

#include <atomic>
#include <algorithm>
#include <deque>
#include <mutex>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstring>

#ifndef IMOQ_GPU

namespace gs::gpu {
bool init()
{
    if (const char* e = std::getenv("IMOQ_GS_BACKEND"); !render::vk_active() && e && std::strcmp(e, "gpu") == 0) {
        ps2_log("[gpu] this build has no GPU renderer (configure with glslangValidator installed)");
    }
    return false;
}
bool active()
{
    return false;
}
void set_fill(FillFn)
{
}
void set_store(StoreFn)
{
}
bool raster_off()
{
    return false;
}
bool stats(Stats&)
{
    return false;
}
bool queue_display(const DisplayCompose&, const uint64_t*, bool, bool)
{
    return false;
}
bool display_behind()
{
    return false;
}
void publish_display()
{
}
void set_interp_dump(bool)
{
}
void replay_begin()
{
}
void replay_end()
{
}
void set_show_time(int64_t)
{
}
void set_display_rate(float)
{
}
float display_rate()
{
    return 60.0f;
}
bool presenting()
{
    return false;
}
bool latest_display(DisplayFrame&)
{
    return false;
}
bool wait_display(DisplayFrame&)
{
    return false;
}
SDL_GPUDevice* device()
{
    return nullptr;
}
void set_presenting(bool)
{
}
std::recursive_mutex& record_lock()
{
    static std::recursive_mutex m;
    return m;
}
bool draw_ambient(SDL_GPUCommandBuffer*, SDL_GPUTexture*, SDL_GPUTexture*, int, int, int, float)
{
    return false;
}
bool acquire_display(DisplayImage&)
{
    return false;
}
void release_display(const DisplayImage&)
{
}
bool memory_stale(uint32_t)
{
    return false;
}
void sync_memory(const std::vector<uint32_t>&)
{
}
int page_patch(uint32_t)
{
    return 0;
}
void prim(const State&, int, const Vtx*)
{
}
void triangles(const State&, const Vtx*, size_t)
{
}
bool has_texture(uint64_t)
{
    return false;
}
bool samples_target(const State&)
{
    return false;
}
void vram_written(uint32_t, uint32_t)
{
}
bool read_frame(uint32_t, uint32_t, int, int, std::vector<uint32_t>&)
{
    return false;
}
void dump_stats()
{
}
} // namespace gs::gpu

#else

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <memory>
#include <unordered_map>

#include "color_from_depth_frag.h"
#include "display_frag.h"
#include "ambient_frag.h"
#include "depth_from_color_frag.h"
#include "fullscreen_vert.h"
#include "gs_frag.h"
#include "gs_vert.h"

namespace gs::gpu {

namespace {

constexpr int kTargetHeight = 1024; // render targets' rows (the GS addresses up to 2048)
// Render targets and depth targets at g_scale times the GS's resolution (--gpu-scale,
// IMOQ_GPU_SCALE): every rectangle the renderer keeps is in GS pixels, scaled where it meets the GPU.
int g_scale = 1;

// A coordinate in 1/16 pixel to its pixel (floor, as >> 4 on the GS's fixed point).
int px16(float v)
{
    return v == v ? static_cast<int>(std::floor(std::clamp(v / 16.0f, -1e9f, 1e9f))) : 0; // (inf, NaN: no int holds them)
}

// A rectangle of GS pixels enlarged to the scale (nearest).
std::vector<uint32_t> upscaled(const uint32_t* px, int w, int h)
{
    int s = g_scale;
    std::vector<uint32_t> out(static_cast<size_t>(w) * s * h * s);
    for (int y = 0; y < h * s; y++) {
        const uint32_t* row = px + static_cast<size_t>(y / s) * w;
        uint32_t* o = out.data() + static_cast<size_t>(y) * w * s;
        for (int x = 0; x < w * s; x++) {
            o[x] = row[x / s];
        }
    }
    return out;
}

// A scaled rectangle back to GS pixels: each one's top-left sample (where the GS samples).
void downscaled(std::vector<uint32_t>& px, int w, int h)
{
    int s = g_scale;
    if (s == 1) {
        return;
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            px[static_cast<size_t>(y) * w + x] = px[static_cast<size_t>(y) * s * w * s + static_cast<size_t>(x) * s];
        }
    }
    px.resize(static_cast<size_t>(w) * h);
}

struct GpuVertex {
    float pos[4]; // x, y, z, fog
    float col[4];
    float tex[3];
};

struct DrawUniforms {
    int32_t tex[4];
    int32_t wrap[4];
    int32_t test[4];
    int32_t outp[4];
    float fogcol[4];
};

struct Texture {
    SDL_GPUTexture* tex = nullptr;
    int w = 0, h = 0;
    uint64_t last_frame = 0;
    int scale = 1;  // a texture pack's replacement: texels per the game's texel (sampled at this scale)
    int levels = 1; // ... and its mipmaps: each half the one before, down to the game's size
};

struct Target {
    SDL_GPUTexture* tex = nullptr;
    uint32_t bp = 0, bw = 0, psm = 0;
    int w = 0, h = kTargetHeight;
    int rows = 0;      // rows drawn so far (primitives' bounds): the memory it keeps in sync
    // The generation of each of its pages (row by row, bw a row) it holds: current when that's the
    // page's generation now (g_page_gen).
    std::vector<uint32_t> seen;
    uint64_t version = 0; // bumped by every primitive drawn into it
    uint64_t last_frame = 0; // the displayed frame it was last drawn into or read at (evict_idle)
    // Copies sampled as textures, one per size (w << 16 | h), each as of a version.
    struct Snap {
        Texture tex;
        uint64_t version = ~0ull;
    };
    std::map<uint32_t, Snap> snaps;
};

struct Depth {
    SDL_GPUTexture* tex = nullptr;
    uint32_t bp = 0, bw = 0, psm = 0;
    int w = 0;
    int rows = 0;      // rows used so far (primitives' bounds): the memory it keeps in sync
    bool stale = true; // to be loaded from GS memory before it's used (as a target is)
    bool loaded = false; // from memory once (rows past what a conversion covers keep that)
    uint64_t last_frame = 0;
};

struct Draw {
    Target* target;
    Depth* depth;
    uint32_t pipe;
    DrawUniforms u;
    SDL_Rect scissor;
    Texture* tex;
    uint32_t first, count;
    Target* copy_src = nullptr;  // a copy rather than a draw: copy_src's (sx, sy) into copy_to's (dx, dy)
    SDL_GPUTexture* copy_to = nullptr;
    SDL_GPUTexture* copy_from = nullptr; // (or from this texture: a replay's backups, either way)
    int sx = 0, sy = 0, dx = 0, dy = 0, cw = 0, ch = 0;
    Target* depth_src = nullptr; // a conversion rather than a draw: depth from this colour target
    Depth* color_src = nullptr;  // or a target's page from a depth target's: target's (dx, dy) from (sx, sy)
};

struct Upload {
    Texture* tex;
    std::vector<uint32_t> data;
    int level = 0, w = 0, h = 0; // a mipmap level's (0: the texture's own size)
};

// Consecutive primitives with the same state make one batch, each of whose passes (the alpha
// test's, the blend's) is drawn once over all of them.
struct PassDraw {
    uint32_t pipe;
    DrawUniforms u;
};
struct Batch {
    Target* target = nullptr;
    Depth* depth = nullptr;
    Texture* tex = nullptr;
    SDL_Rect scissor {};
    PassDraw passes[4];
    int npass = 0;
    uint32_t first = 0, count = 0;
};

SDL_GPUDevice* g_dev;
// Recording and submitting command buffers, on the GS thread and the host's (record_lock): SDL_GPU
// cleans up finished command buffers from whichever thread waits (the overlay's SDL_WaitForGPUIdle),
// which crashed lavapipe while the other thread recorded.
std::recursive_mutex g_record_m;
bool g_active;
FillFn g_fill;
SDL_GPUShader* g_vs;
SDL_GPUShader* g_fs;
SDL_GPUGraphicsPipeline* g_depth_conv; // depth_from_color.frag
SDL_GPUGraphicsPipeline* g_color_conv; // color_from_depth.frag
SDL_GPUGraphicsPipeline* g_display_pipe; // display.frag
SDL_GPUSampler* g_sampler;
Texture g_dummy_tex;
std::map<uint64_t, std::unique_ptr<Target>> g_targets; // by bp | bw << 32
// GS memory's 8 KB pages: a generation bumped by every write, and the target whose drawing wrote
// it last (null: memory has it, a transfer's or the CPU rasterizer's).
constexpr uint32_t kGsPages = 512;
uint32_t g_page_gen[kGsPages];
Target* g_page_owner[kGsPages];
Depth* g_page_depth[kGsPages];   // the depth target that wrote its Z last (the owner then null)
uint32_t g_page_mem_gen[kGsPages]; // the generation GS memory holds (== g_page_gen: current)
bool g_page_shared[kGsPages];      // copied from its writer since (another target, a conversion, memory)
bool g_page_mixed[kGsPages];       // an upload wrote part of it over the owner's drawing (page_patch)
bool g_raster_off;                 // the CPU rasterizer doesn't draw (unless IMOQ_GPU_SHADOW=1)
StoreFn g_store;
const char* g_driver = "";
std::map<uint64_t, std::unique_ptr<Depth>> g_depths;   // by zbp | bw << 32
std::unordered_map<uint64_t, std::unique_ptr<Texture>> g_textures; // by contents
std::unordered_map<uint64_t, uint64_t> g_tex_names;                // State::tex_key -> contents hash
std::unordered_map<uint32_t, SDL_GPUGraphicsPipeline*> g_pipes;
std::vector<GpuVertex> g_verts;
std::vector<Draw> g_draws;
std::vector<Upload> g_uploads;
Batch g_batch;
SDL_GPUBuffer* g_vbuf;
uint32_t g_vbuf_size;
SDL_GPUTransferBuffer* g_up;
uint32_t g_up_size;
uint64_t g_big_uploads; // uploads too large for the shared buffer, each with its own
uint64_t g_frame_waits; // times the renderer waited for the GPU to catch up (queue_display)
SDL_GPUTransferBuffer* g_down;
uint32_t g_down_size;
uint64_t g_frame;
// Counters.
int g_snap_tol = std::getenv("IMOQ_GPU_SNAPCHECK_TOL") ? std::atoi(std::getenv("IMOQ_GPU_SNAPCHECK_TOL")) : 8;
std::map<std::string, std::array<uint64_t, 2>> g_snap_checks; // IMOQ_GPU_SNAPCHECK: snapshots checked, differing
// Time spent (IMOQ_GPU_TIMES=1, dump_stats): 0 prim, 1 ensure, 2 flush, 3 sync_pages, 4 samples_target, 5 read_frame.
std::atomic<uint64_t> g_time_ns[6]; // (read by the overlay: atomics)
struct Timed {
    int which;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    explicit Timed(int w) : which(w) {}
    ~Timed() { g_time_ns[which] += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()); }
};
// Counters (dump_stats, and the overlay through stats(): atomics).
std::atomic<uint64_t> g_page_copies;       // pages a target took from another target over the same memory
std::atomic<uint64_t> g_pages_overwritten; // pages a primitive replaced whole, not loaded
std::atomic<uint64_t> g_pages_patched;     // pages an upload wrote part of, merged later if at all
std::atomic<uint64_t> g_pages_synced;      // pages read back into GS memory
uint64_t g_mixed_kept; // a target's own mixed pages kept as they are (ensure)
std::atomic<uint64_t> g_page_converts;     // target pages converted from a depth target's Z
// GPU work (debugging: IMOQ_GPU_WORK): render passes, draw calls, pixels copied, converted, rasterized (at 1x), bytes moved
std::atomic<uint64_t> g_passes, g_draw_calls, g_copy_px, g_conv_px, g_fill_px, g_up_bytes, g_down_bytes;
std::atomic<uint64_t> g_prims, g_flushes, g_tex_uploads, g_target_loads, g_snapshots, g_depth_loads, g_depth_converts;
uint64_t g_unsupported[8]; // DATE, SCANMSK, blend approximations, partial FBMSK, C = Ad, factor > 1, lines/points

void say_once(int what, const char* msg)
{
    if (g_unsupported[what]++ == 0) {
        ps2_log("[gpu] %s (approximated from here on)", msg);
    }
}

// ---- pipelines ----

// A pipeline key: blend (5 bits: 0 off, else a mode), the color write mask (4), the depth test
// (2: off, always, gequal, greater; plus never), depth write (1), whether a depth target (1).
enum Blend : uint32_t {
    B_OFF,
    B_KEEP_DST,         // writes nothing of the color
    B_ZERO,             // writes 0
    B_SA_ISA,           // Cs*f + Cd*(1-f)
    B_SA_SA_SUB,        // (Cs - Cd)*f
    B_SA_ONE,           // Cs*f + Cd
    B_SA_ZERO,          // Cs*f
    B_ISA_SA,           // Cs*(1-f) + Cd*f
    B_SA_SA_RSUB,       // (Cd - Cs)*f
    B_ONE_SA,           // Cs + Cd*f
    B_ZERO_SA,          // Cd*f
    B_SA_ONE_RSUB,      // Cd - Cs*f
    B_ISA_ZERO,         // Cs*(1-f)
    B_ONE_SA_SUB,       // Cs - Cd*f
    B_ZERO_ISA,         // Cd*(1-f)
    B_COUNT
};

uint32_t pipe_key(uint32_t blend, uint32_t mask, uint32_t ztest, bool zwrite, bool has_depth, bool dst_alpha)
{
    return blend | (mask << 5) | (ztest << 9) | (zwrite ? 1u << 12 : 0) | (has_depth ? 1u << 13 : 0) | (dst_alpha ? 1u << 14 : 0);
}

SDL_GPUGraphicsPipeline* pipeline(uint32_t key)
{
    auto it = g_pipes.find(key);
    if (it != g_pipes.end()) {
        return it->second;
    }
    uint32_t blend = key & 31, mask = (key >> 5) & 15, ztest = (key >> 9) & 7;
    bool zwrite = (key >> 12) & 1, has_depth = (key >> 13) & 1, dst_alpha = (key >> 14) & 1;
    SDL_GPUBlendFactor F = dst_alpha ? SDL_GPU_BLENDFACTOR_DST_ALPHA : SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    SDL_GPUBlendFactor IF = dst_alpha ? SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    const SDL_GPUBlendFactor ONE = SDL_GPU_BLENDFACTOR_ONE, ZERO = SDL_GPU_BLENDFACTOR_ZERO;
    SDL_GPUColorTargetBlendState bs {};
    bs.enable_blend = blend != B_OFF;
    bs.color_blend_op = SDL_GPU_BLENDOP_ADD;
    bs.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    bs.src_alpha_blendfactor = ONE;
    bs.dst_alpha_blendfactor = ZERO;
    struct M {
        SDL_GPUBlendFactor s, d;
        SDL_GPUBlendOp op;
    } m { ONE, ZERO, SDL_GPU_BLENDOP_ADD };
    switch (blend) {
    case B_KEEP_DST: m = { ZERO, ONE, SDL_GPU_BLENDOP_ADD }; break;
    case B_ZERO: m = { ZERO, ZERO, SDL_GPU_BLENDOP_ADD }; break;
    case B_SA_ISA: m = { F, IF, SDL_GPU_BLENDOP_ADD }; break;
    case B_SA_SA_SUB: m = { F, F, SDL_GPU_BLENDOP_SUBTRACT }; break;
    case B_SA_ONE: m = { F, ONE, SDL_GPU_BLENDOP_ADD }; break;
    case B_SA_ZERO: m = { F, ZERO, SDL_GPU_BLENDOP_ADD }; break;
    case B_ISA_SA: m = { IF, F, SDL_GPU_BLENDOP_ADD }; break;
    case B_SA_SA_RSUB: m = { F, F, SDL_GPU_BLENDOP_REVERSE_SUBTRACT }; break;
    case B_ONE_SA: m = { ONE, F, SDL_GPU_BLENDOP_ADD }; break;
    case B_ZERO_SA: m = { ZERO, F, SDL_GPU_BLENDOP_ADD }; break;
    case B_SA_ONE_RSUB: m = { F, ONE, SDL_GPU_BLENDOP_REVERSE_SUBTRACT }; break;
    case B_ISA_ZERO: m = { IF, ZERO, SDL_GPU_BLENDOP_ADD }; break;
    case B_ONE_SA_SUB: m = { ONE, F, SDL_GPU_BLENDOP_SUBTRACT }; break;
    case B_ZERO_ISA: m = { ZERO, IF, SDL_GPU_BLENDOP_ADD }; break;
    default: break;
    }
    bs.src_color_blendfactor = m.s;
    bs.dst_color_blendfactor = m.d;
    bs.color_blend_op = m.op;
    bs.enable_color_write_mask = true;
    bs.color_write_mask = static_cast<SDL_GPUColorComponentFlags>(mask);

    SDL_GPUColorTargetDescription ct {};
    ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ct.blend_state = bs;

    SDL_GPUVertexBufferDescription vb {};
    vb.slot = 0;
    vb.pitch = sizeof(GpuVertex);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute attrs[3] {};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, pos) };
    attrs[1] = { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, col) };
    attrs[2] = { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(GpuVertex, tex) };

    SDL_GPUGraphicsPipelineCreateInfo info {};
    info.vertex_shader = g_vs;
    info.fragment_shader = g_fs;
    info.vertex_input_state.vertex_buffer_descriptions = &vb;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attrs;
    info.vertex_input_state.num_vertex_attributes = 3;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    if (has_depth) {
        static const SDL_GPUCompareOp ops[5] = { SDL_GPU_COMPAREOP_ALWAYS, SDL_GPU_COMPAREOP_ALWAYS, SDL_GPU_COMPAREOP_GREATER_OR_EQUAL,
            SDL_GPU_COMPAREOP_GREATER, SDL_GPU_COMPAREOP_NEVER };
        info.depth_stencil_state.enable_depth_test = ztest != 0;
        info.depth_stencil_state.enable_depth_write = zwrite;
        info.depth_stencil_state.compare_op = ops[std::min<uint32_t>(ztest, 4)];
    }
    info.target_info.color_target_descriptions = &ct;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = has_depth;
    info.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(g_dev, &info);
    if (!p) {
        ps2_log("[gpu] pipeline %#x: %s", key, SDL_GetError());
    }
    g_pipes[key] = p;
    return p;
}

// The GS blend (A - B) * C / 128 + D as a pipeline blend, C delivered as the source alpha (or the
// destination's). Modes that need a factor of 1 + C fall back to the nearest.
uint32_t blend_mode(uint32_t a, uint32_t b, uint32_t d)
{
    a = std::min(a, 2u);
    b = std::min(b, 2u);
    d = std::min(d, 2u);
    if (a == b) {
        return d == 0 ? B_OFF : d == 1 ? B_KEEP_DST : B_ZERO;
    }
    const uint32_t S = 0, D = 1, Z = 2;
    auto is = [&](uint32_t aa, uint32_t bb, uint32_t dd) { return a == aa && b == bb && d == dd; };
    if (is(S, D, D)) return B_SA_ISA;
    if (is(S, D, Z)) return B_SA_SA_SUB;
    if (is(S, Z, D)) return B_SA_ONE;
    if (is(S, Z, Z)) return B_SA_ZERO;
    if (is(D, S, S)) return B_ISA_SA;
    if (is(D, S, Z)) return B_SA_SA_RSUB;
    if (is(D, Z, S)) return B_ONE_SA;
    if (is(D, Z, Z)) return B_ZERO_SA;
    if (is(Z, S, D)) return B_SA_ONE_RSUB;
    if (is(Z, S, S)) return B_ISA_ZERO;
    if (is(Z, S, Z)) return B_ZERO;
    if (is(Z, D, S)) return B_ONE_SA_SUB;
    if (is(Z, D, D)) return B_ZERO_ISA;
    if (is(Z, D, Z)) return B_ZERO;
    say_once(2, "a blend needing a factor 1 + C");
    return d == S ? B_OFF : d == D ? B_KEEP_DST : B_ZERO;
}

// ---- resources ----

SDL_GPUTexture* make_texture(int w, int h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage, int levels = 1)
{
    SDL_GPUTextureCreateInfo ti {};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = fmt;
    ti.usage = usage;
    ti.width = static_cast<Uint32>(w);
    ti.height = static_cast<Uint32>(h);
    ti.layer_count_or_depth = 1;
    ti.num_levels = static_cast<Uint32>(std::max(levels, 1));
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* t = SDL_CreateGPUTexture(g_dev, &ti);
    if (!t) {
        ps2_log("[gpu] texture %dx%d: %s", w, h, SDL_GetError());
    }
    return t;
}

// Uploads go through a transfer buffer mapped with cycling: while the GPU still reads one, SDL
// gives the map another copy behind the same handle and keeps every copy until the buffer goes.
// So the shared one stays small (kUpKeep) and is let go now and then (frame_done), and a larger
// upload (a depth target's load, pages at a high scale) gets one of its own, let go once it's
// submitted (done_with_upload: SDL frees it when the GPU is through). Before, one buffer grew to the
// largest upload ever made and kept a copy of that size for every upload in flight at once: a
// loading zone's burst of them at 3x or 4x held gigabytes.
constexpr uint32_t kUpKeep = 8u << 20;

void ensure_upload(uint32_t bytes)
{
    if (g_up_size >= bytes) {
        return;
    }
    if (g_up) {
        SDL_ReleaseGPUTransferBuffer(g_dev, g_up);
    }
    g_up_size = std::min(std::max(bytes, g_up_size * 2), std::max(bytes, kUpKeep));
    SDL_GPUTransferBufferCreateInfo ti {};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = g_up_size;
    g_up = SDL_CreateGPUTransferBuffer(g_dev, &ti);
    if (!g_up) {
        g_up_size = 0; // (tried again next time; map_transfer reports it)
    }
}

// A transfer buffer for `bytes`: the shared one, or one of the upload's own.
SDL_GPUTransferBuffer* upload_buffer(uint32_t bytes)
{
    if (bytes <= kUpKeep) {
        ensure_upload(bytes);
        return g_up;
    }
    SDL_GPUTransferBufferCreateInfo ti {};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = bytes;
    g_big_uploads++;
    return SDL_CreateGPUTransferBuffer(g_dev, &ti);
}

void done_with_upload(SDL_GPUTransferBuffer* buf)
{
    if (buf && buf != g_up) {
        SDL_ReleaseGPUTransferBuffer(g_dev, buf);
    }
}

// A transfer buffer mapped, or null (logged once) when it couldn't be made or mapped (the GPU's
// memory is out): the caller drops that copy instead of writing through null.
void* map_transfer(SDL_GPUTransferBuffer* buf, bool cycle)
{
    void* p = buf ? SDL_MapGPUTransferBuffer(g_dev, buf, cycle) : nullptr;
    static bool logged = false;
    if (!p && !logged) {
        logged = true;
        ps2_log("[gpu] a transfer buffer can't be %s: %s", buf ? "mapped" : "made", SDL_GetError());
    }
    return p;
}

// Uploads `w` x `h` A8B8G8R8 pixels into a texture now (its own command buffer, in order).
void upload_now(SDL_GPUTexture* tex, const uint32_t* px, int w, int h)
{
    uint32_t bytes = static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 4;
    SDL_GPUTransferBuffer* up = upload_buffer(bytes);
    void* p = map_transfer(up, true);
    if (!p) {
        done_with_upload(up);
        return;
    }
    std::memcpy(p, px, bytes);
    SDL_UnmapGPUTransferBuffer(g_dev, up);
    std::unique_lock<std::recursive_mutex> rec(g_record_m);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src {};
    src.transfer_buffer = up;
    src.pixels_per_row = static_cast<Uint32>(w);
    src.rows_per_layer = static_cast<Uint32>(h);
    SDL_GPUTextureRegion dst {};
    dst.texture = tex;
    dst.w = static_cast<Uint32>(w);
    dst.h = static_cast<Uint32>(h);
    dst.d = 1;
    SDL_UploadToGPUTexture(cp, &src, &dst, false);
    SDL_EndGPUCopyPass(cp);
    SDL_SubmitGPUCommandBuffer(cmd);
    done_with_upload(up);
    g_up_bytes += bytes;
}

struct PageUpload {
    int x, y;
    std::vector<uint32_t> px;
};

// Several w x h rectangles of a texture, in one copy pass.
void upload_pages(SDL_GPUTexture* tex, int w, int h, const std::vector<PageUpload>& ups)
{
    uint32_t each = static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 4;
    SDL_GPUTransferBuffer* up = upload_buffer(each * static_cast<uint32_t>(ups.size()));
    uint8_t* p = static_cast<uint8_t*>(map_transfer(up, true));
    if (!p) {
        done_with_upload(up);
        return;
    }
    for (size_t i = 0; i < ups.size(); i++) {
        std::memcpy(p + i * each, ups[i].px.data(), each);
    }
    SDL_UnmapGPUTransferBuffer(g_dev, up);
    g_up_bytes += each * ups.size();
    std::unique_lock<std::recursive_mutex> rec(g_record_m);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    for (size_t i = 0; i < ups.size(); i++) {
        SDL_GPUTextureTransferInfo src {};
        src.transfer_buffer = up;
        src.offset = static_cast<Uint32>(i * each);
        src.pixels_per_row = static_cast<Uint32>(w);
        src.rows_per_layer = static_cast<Uint32>(h);
        SDL_GPUTextureRegion dst {};
        dst.texture = tex;
        dst.x = static_cast<Uint32>(ups[i].x);
        dst.y = static_cast<Uint32>(ups[i].y);
        dst.w = static_cast<Uint32>(w);
        dst.h = static_cast<Uint32>(h);
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
    }
    SDL_EndGPUCopyPass(cp);
    SDL_SubmitGPUCommandBuffer(cmd);
    done_with_upload(up);
}

void flush();
void emit_batch();

// Frames between (--interp) replay a frame's commands into the game's own targets: what they
// draw mustn't stay there (the game's next frames, and anything composed from the targets, would
// see a frame between). From replay_begin to replay_end, each target or depth target is copied
// aside the first time the replay touches it (a copy queued before its drawing), and put back
// after (queued after the frame between is composed), its bookkeeping with it; the page tables
// are saved and restored whole.
struct TargetSave {
    SDL_GPUTexture* backup = nullptr;
    uint32_t psm = 0;
    int rows = 0;
    std::vector<uint32_t> seen;
};
struct DepthSave {
    SDL_GPUTexture* backup = nullptr;
    int rows = 0;
    bool stale = false, loaded = false;
};
bool g_replay;
std::unordered_map<Target*, TargetSave> g_target_saves;
std::unordered_map<Depth*, DepthSave> g_depth_saves;
std::unordered_map<const void*, SDL_GPUTexture*> g_backup_tex; // (kept for the next replay; released with their surface)
struct PageTables {
    uint32_t gen[kGsPages], mem_gen[kGsPages];
    Target* owner[kGsPages];
    Depth* depth[kGsPages];
    bool shared[kGsPages], mixed[kGsPages];
};
PageTables g_pages_saved;

SDL_GPUTexture* backup_for(const void* surface, int w, int h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage)
{
    SDL_GPUTexture*& b = g_backup_tex[surface];
    if (!b) {
        b = make_texture(w, h, fmt, usage);
    }
    return b;
}

void release_backup(const void* surface)
{
    auto it = g_backup_tex.find(surface);
    if (it != g_backup_tex.end()) {
        if (it->second) {
            SDL_ReleaseGPUTexture(g_dev, it->second);
        }
        g_backup_tex.erase(it);
    }
}

void queue_copy(SDL_GPUTexture* from, SDL_GPUTexture* to, int w, int h)
{
    emit_batch(); // (in order with the drawing queued so far)
    Draw c {};
    c.copy_from = from;
    c.copy_to = to;
    c.cw = w;
    c.ch = h;
    g_draws.push_back(c);
}

void replay_touch(Target* t)
{
    if (!g_replay || !t || !t->tex || g_target_saves.count(t)) {
        return;
    }
    TargetSave& sv = g_target_saves[t];
    sv.backup = backup_for(t, t->w * g_scale, t->h * g_scale, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    sv.psm = t->psm;
    sv.rows = t->rows;
    sv.seen = t->seen;
    if (sv.backup) {
        queue_copy(t->tex, sv.backup, t->w * g_scale, t->h * g_scale);
    }
}

void replay_touch(Depth* d)
{
    if (!g_replay || !d || !d->tex || g_depth_saves.count(d)) {
        return;
    }
    DepthSave& sv = g_depth_saves[d];
    sv.backup = backup_for(d, d->w * g_scale, kTargetHeight * g_scale, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    sv.rows = d->rows;
    sv.stale = d->stale;
    sv.loaded = d->loaded;
    if (sv.backup) {
        queue_copy(d->tex, sv.backup, d->w * g_scale, kTargetHeight * g_scale);
    }
}

bool same_pages(uint32_t a, uint32_t b);
void sync_pages(const std::vector<uint32_t>& pages, const char* why);

Target* target(uint32_t bp, uint32_t bw, uint32_t psm)
{
    uint64_t key = bp | (static_cast<uint64_t>(bw) << 32);
    std::unique_ptr<Target>& t = g_targets[key];
    replay_touch(t.get()); // (before anything of it changes)
    if (t && !same_pages(t->psm, psm)) {
        // The same buffer drawn in another format (its pages lay pixels out differently): what it
        // holds goes to memory, and it starts again from there in the new one.
        std::vector<uint32_t> owned;
        for (uint32_t pg = 0; pg < kGsPages; pg++) {
            if (g_page_owner[pg] == t.get()) {
                owned.push_back(pg);
            }
        }
        sync_pages(owned, "a target drawn in another format");
        for (uint32_t pg : owned) {
            g_page_owner[pg] = nullptr;
            g_page_mixed[pg] = false;
        }
        t->psm = psm;
        t->seen.clear();
        t->rows = 0;
        t->version++;
    }
    if (!t) {
        t = std::make_unique<Target>();
        t->bp = bp;
        t->bw = bw;
        t->psm = psm;
        t->w = static_cast<int>(std::max(bw, 1u) * 64);
        t->tex = make_texture(t->w * g_scale, t->h * g_scale, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }
    t->last_frame = g_frame;
    replay_touch(t.get());
    if (t->seen.empty()) {
        uint32_t ph = (psm == 2 || psm == 0xa || psm == 0x32 || psm == 0x3a) ? 64 : 32;
        t->seen.assign(static_cast<size_t>(std::max(bw, 1u)) * (kTargetHeight / ph), ~0u); // nothing current yet
    }
    return t.get();
}

uint32_t page_rows(uint32_t psm)
{
    return (psm == 2 || psm == 0xa || psm == 0x32 || psm == 0x3a) ? 64 : 32;
}

// Formats whose pages hold the same bytes in the same places (a page copies between them as is).
bool same_pages(uint32_t a, uint32_t b)
{
    auto is32 = [](uint32_t p) { return p == 0 || p == 1 || p == 0x30 || p == 0x31; };
    return a == b || (is32(a) && is32(b));
}

// Page n of a target (rows of bw pages): its global page and its top-left pixel.
uint32_t target_page(const Target& t, size_t n)
{
    return (t.bp / 32 + static_cast<uint32_t>(n)) % kGsPages;
}

bool page_current(const Target& t, uint32_t pg)
{
    uint32_t n = (pg + kGsPages - t.bp / 32 % kGsPages) % kGsPages;
    return n < t.seen.size() && t.seen[n] == g_page_gen[pg];
}

void download_regions(SDL_GPUTexture* tex, const std::vector<SDL_Rect>& rects, std::vector<std::vector<uint32_t>>& out);
double z_scale(uint32_t zpsm);

// GS memory brought up to date for these pages: the ones a target or a depth target wrote last
// are read back from the GPU (a wait for it) and stored in GS memory's layout.
std::map<std::string, uint64_t> g_sync_reasons; // pages read back into memory, by why (dump_stats)
void sync_pages(const std::vector<uint32_t>& pages, const char* why)
{
    Timed timed_(3);
    struct Item {
        uint32_t pg;
        Target* t;
        Depth* d;
        SDL_Rect r;
    };
    std::vector<Item> items;
    for (uint32_t pg : pages) {
        pg %= kGsPages;
        if (g_page_mem_gen[pg] == g_page_gen[pg]) {
            continue;
        }
        Item it { pg, g_page_owner[pg], g_page_depth[pg], {} };
        g_sync_reasons[std::string(why) + (it.t && it.t->tex && (page_current(*it.t, pg) || g_page_mixed[pg]) ? ", from a target" : it.d && it.d->tex && !it.d->stale ? ", from a depth target" : ", nothing to read")]++;
        if (it.t && it.t->tex && (page_current(*it.t, pg) || g_page_mixed[pg])) {
            uint32_t n = (pg + kGsPages - it.t->bp / 32 % kGsPages) % kGsPages, bw = std::max(it.t->bw, 1u), ph = page_rows(it.t->psm);
            it.r = { static_cast<int>(n % bw * 64), static_cast<int>(n / bw * ph), 64, static_cast<int>(ph) };
            it.d = nullptr;
        }
        else if (it.d && it.d->tex && !it.d->stale) {
            uint32_t n = (pg + kGsPages - it.d->bp / 32 % kGsPages) % kGsPages, bw = std::max(it.d->bw, 1u), ph = page_rows(it.d->psm);
            it.r = { static_cast<int>(n % bw * 64), static_cast<int>(n / bw * ph), 64, static_cast<int>(ph) };
            it.t = nullptr;
            if (it.r.y + it.r.h > kTargetHeight) {
                g_page_mem_gen[pg] = g_page_gen[pg];
                continue;
            }
        }
        else {
            g_page_mem_gen[pg] = g_page_gen[pg]; // nothing on the GPU has it: memory is what there is
            continue;
        }
        items.push_back(it);
    }
    if (items.empty() || !g_store) {
        return;
    }
    flush();
    // Grouped by surface, one download each.
    for (size_t i = 0; i < items.size();) {
        size_t j = i;
        std::vector<SDL_Rect> rects;
        while (j < items.size() && items[j].t == items[i].t && items[j].d == items[i].d) {
            rects.push_back(items[j].r);
            j++;
        }
        for (SDL_Rect& r : rects) {
            r = { r.x * g_scale, r.y * g_scale, r.w * g_scale, r.h * g_scale };
        }
        std::vector<std::vector<uint32_t>> px;
        download_regions(items[i].t ? items[i].t->tex : items[i].d->tex, rects, px);
        for (size_t k = i; k < j; k++) {
            downscaled(px[k - i], items[k].r.w, items[k].r.h);
        }
        for (size_t k = i; k < j; k++) {
            const Item& it = items[k];
            std::vector<uint32_t>& v = px[k - i];
            uint32_t psm;
            if (it.t) {
                psm = it.t->psm;
                if (psm == 2 || psm == 0xa || psm == 0x32 || psm == 0x3a) { // 16-bit: back to 5:5:5:1
                    for (uint32_t& c : v) {
                        c = ((c >> 3) & 0x1f) | (((c >> 11) & 0x1f) << 5) | (((c >> 19) & 0x1f) << 10) | ((c >> 31) << 15);
                    }
                }
            }
            else {
                psm = it.d->psm;
                double zs = z_scale(psm);
                double zmax = psm == 0x30 ? 4294967295.0 : psm == 0x31 ? 16777215.0 : 65535.0;
                for (uint32_t& c : v) {
                    float f;
                    std::memcpy(&f, &c, 4);
                    c = static_cast<uint32_t>(std::clamp(std::round(static_cast<double>(f) / zs), 0.0, zmax));
                }
            }
            g_store(psm, it.pg * 32, 1, it.r.w, it.r.h, v.data(), g_page_mixed[it.pg]); // the page alone, as a buffer one page wide
            if (g_page_mixed[it.pg]) { // merged: memory has it all now, the target lacks the upload
                g_page_mixed[it.pg] = false;
                g_page_owner[it.pg] = nullptr;
            }
            g_page_mem_gen[it.pg] = g_page_gen[it.pg];
            g_page_shared[it.pg] = true;
            g_pages_synced++;
        }
        i = j;
    }
}

// Whether a depth target holds page pg as the Z a colour target of format psm reads there.
bool depth_page_usable(const Depth& d, uint32_t pg, uint32_t psm, uint32_t ph)
{
    if (!d.tex || d.stale || d.psm != psm || page_rows(d.psm) != ph) {
        return false;
    }
    uint32_t nd = (pg + kGsPages - d.bp / 32 % kGsPages) % kGsPages, dbw = std::max(d.bw, 1u);
    return nd / dbw * ph + ph <= static_cast<uint32_t>(kTargetHeight);
}

// Brings rows y0..y1 of a target up to date, page by page: a page another target drew last is
// copied from it on the GPU (in drawing order), one a transfer or the CPU rasterizer wrote is
// read from memory (after the CPU rasterizer's queued work: a wait).
void ensure(Target* t, int y0, int y1)
{
    Timed timed_(1);
    if (!t->tex) {
        return;
    }
    replay_touch(t); // (its pages brought up to date: a write)
    uint32_t ph = page_rows(t->psm), bw = std::max(t->bw, 1u);
    y0 = std::max(y0, 0);
    y1 = std::min(y1, t->h - 1);
    if (y1 < y0) {
        return;
    }
    std::vector<size_t> from_memory;
    for (uint32_t r = static_cast<uint32_t>(y0) / ph; r <= static_cast<uint32_t>(y1) / ph; r++) {
        for (uint32_t c = 0; c < bw; c++) {
            size_t n = static_cast<size_t>(r) * bw + c;
            uint32_t pg = target_page(*t, n);
            if (t->seen[n] == g_page_gen[pg]) {
                continue;
            }
            Target* o = g_page_owner[pg];
            static const bool reload_mixed = [] {
                const char* e = std::getenv("IMOQ_GPU_MIXED_RELOAD"); // IMOQ_GPU_MIXED_RELOAD=1: a target reloads its pages an upload wrote part of (merged in memory)
                return e && *e == '1';
            }();
            if (o == t && g_page_mixed[pg] && !reload_mixed) {
                // An upload wrote part of the target's own page (a palette beside an offscreen
                // buffer): the target keeps drawing on what it holds. The upload's words stay in
                // memory and its data (what reads them uses: gs.cpp's held_cover), and the page
                // stays mixed, so a read-back still merges them.
                t->seen[n] = g_page_gen[pg];
                g_mixed_kept++;
                continue;
            }
            if (o && o != t && o->tex && same_pages(o->psm, t->psm) && page_current(*o, pg)) {
                uint32_t no = (pg + kGsPages - o->bp / 32 % kGsPages) % kGsPages;
                uint32_t obw = std::max(o->bw, 1u);
                emit_batch();
                Draw cp {};
                cp.copy_src = o;
                cp.copy_to = t->tex;
                cp.sx = static_cast<int>(no % obw * 64) * g_scale;
                cp.sy = static_cast<int>(no / obw * ph) * g_scale;
                cp.dx = static_cast<int>(c * 64) * g_scale;
                cp.dy = static_cast<int>(r * ph) * g_scale;
                cp.cw = 64 * g_scale;
                cp.ch = static_cast<int>(ph) * g_scale;
                g_draws.push_back(cp);
                t->seen[n] = g_page_gen[pg];
                t->version++; // (its snapshots are behind)
                g_page_shared[pg] = true;
                g_page_copies++;
            }
            else if (!o && g_page_depth[pg] && g_color_conv && depth_page_usable(*g_page_depth[pg], pg, t->psm, ph)) {
                // Z a depth target wrote: converted into the target's page on the GPU.
                Depth* dd = g_page_depth[pg];
                uint32_t nd = (pg + kGsPages - dd->bp / 32 % kGsPages) % kGsPages, dbw = std::max(dd->bw, 1u);
                emit_batch();
                Draw cv {};
                cv.color_src = dd;
                cv.target = t;
                cv.sx = static_cast<int>(nd % dbw * 64) * g_scale;
                cv.sy = static_cast<int>(nd / dbw * ph) * g_scale;
                cv.dx = static_cast<int>(c * 64) * g_scale;
                cv.dy = static_cast<int>(r * ph) * g_scale;
                cv.cw = 64 * g_scale;
                cv.ch = static_cast<int>(ph) * g_scale;
                g_draws.push_back(cv);
                t->seen[n] = g_page_gen[pg];
                t->version++;
                g_page_shared[pg] = true;
                g_page_converts++;
            }
            else {
                from_memory.push_back(n);
            }
        }
    }
    if (from_memory.empty() || !g_fill) {
        return;
    }
    if (g_raster_off) {
        std::vector<uint32_t> pgs;
        for (size_t n : from_memory) {
            pgs.push_back(target_page(*t, n));
        }
        sync_pages(pgs, "a target loading pages from memory"); // (Z a depth target wrote, which memory lacks)
    }
    flush();
    std::vector<uint32_t> px(static_cast<size_t>(64) * ph);
    std::vector<PageUpload> ups;
    ups.reserve(from_memory.size());
    for (size_t n : from_memory) {
        uint32_t pg = target_page(*t, n);
        g_fill(t->psm, pg * 32, 1, 64, static_cast<int>(ph), px.data()); // the page alone, as a buffer one page wide
        ups.push_back({ static_cast<int>(n % bw * 64) * g_scale, static_cast<int>(n / bw * ph) * g_scale, g_scale > 1 ? upscaled(px.data(), 64, static_cast<int>(ph)) : px });
        t->seen[n] = g_page_gen[pg];
    }
    upload_pages(t->tex, 64 * g_scale, static_cast<int>(ph) * g_scale, ups);
    t->version++;
    g_target_loads += ups.size();
}

// A primitive that writes every pixel it covers outright (no blending, alpha or depth test, or
// write mask): the target's pages wholly inside it (a sprite's rectangle, a triangle's three
// edges) are taken as current without loading them, since it replaces them.
void overwritten(Target* t, const State& s, int type, const Vtx* v)
{
    bool opaque = !(s.abe) && !(s.ate && s.atst != 1) && !(s.zte && s.ztst != 1) && s.fbmsk == 0 && !s.date && s.scanmsk < 2;
    if (!opaque || (type != 6 && type < 3)) {
        return;
    }
    uint32_t ph = page_rows(t->psm), bw = std::max(t->bw, 1u);
    // Pixel centres are integer positions (the GS samples there); a tile is covered when the
    // primitive covers its four corner pixels and lies in the scissor.
    auto inside = [&](int px, int py) {
        if (px < s.scx0 || px > s.scx1 || py < s.scy0 || py > s.scy1) {
            return false;
        }
        int x = px * 16, y = py * 16;
        if (type == 6) {
            int x0 = std::min(v[0].x, v[1].x), x1 = std::max(v[0].x, v[1].x), y0 = std::min(v[0].y, v[1].y), y1 = std::max(v[0].y, v[1].y);
            return x >= x0 && x < x1 && y >= y0 && y < y1;
        }
        double e[3];
        for (int i = 0; i < 3; i++) {
            const Vtx& a = v[i];
            const Vtx& b = v[(i + 1) % 3];
            e[i] = static_cast<double>(b.x - a.x) * (y - a.y) - static_cast<double>(b.y - a.y) * (x - a.x);
        }
        // (strictly inside: an edge pixel may go to the neighbouring triangle)
        return (e[0] > 0 && e[1] > 0 && e[2] > 0) || (e[0] < 0 && e[1] < 0 && e[2] < 0);
    };
    int nv = type == 6 ? 2 : 3;
    int by0 = px16(v[0].y), by1 = by0, bx0 = px16(v[0].x), bx1 = bx0;
    for (int i = 1; i < nv; i++) {
        by0 = std::min(by0, px16(v[i].y));
        by1 = std::max(by1, px16(v[i].y));
        bx0 = std::min(bx0, px16(v[i].x));
        bx1 = std::max(bx1, px16(v[i].x));
    }
    by0 = std::max(by0, 0);
    bx0 = std::max(bx0, 0);
    by1 = std::min(by1, t->h - 1);
    bx1 = std::min(bx1, t->w - 1);
    for (int r = by0 / static_cast<int>(ph); r <= by1 / static_cast<int>(ph); r++) {
        for (int c = bx0 / 64; c <= bx1 / 64 && c < static_cast<int>(bw); c++) {
            int x0 = c * 64, y0 = r * static_cast<int>(ph), x1 = x0 + 63, y1 = y0 + static_cast<int>(ph) - 1;
            if (inside(x0, y0) && inside(x1, y0) && inside(x0, y1) && inside(x1, y1)) {
                size_t n = static_cast<size_t>(r) * bw + static_cast<size_t>(c);
                t->seen[n] = g_page_gen[target_page(*t, n)];
                g_pages_overwritten++;
            }
        }
    }
}

// A primitive drew rows y0..y1 of a target: those pages are now its own.
void target_wrote(Target* t, int y0, int y1)
{
    uint32_t ph = page_rows(t->psm), bw = std::max(t->bw, 1u);
    for (uint32_t r = static_cast<uint32_t>(y0) / ph; r <= static_cast<uint32_t>(y1) / ph; r++) {
        for (uint32_t c = 0; c < bw; c++) {
            size_t n = static_cast<size_t>(r) * bw + c;
            uint32_t pg = target_page(*t, n);
            // A new generation unless it's this target's already and nothing took a copy since
            // (whatever took one is behind now).
            g_page_mixed[pg] = false; // (ensure merged it, or the primitive replaces it)
            if (g_page_owner[pg] != t || t->seen[n] != g_page_gen[pg] || g_page_shared[pg]) {
                g_page_shared[pg] = false;
                g_page_gen[pg]++;
                g_page_owner[pg] = t;
                g_page_depth[pg] = nullptr;
                t->seen[n] = g_page_gen[pg];
                if (!g_raster_off) {
                    g_page_mem_gen[pg] = g_page_gen[pg]; // (the CPU rasterizer draws it too)
                }
            }
        }
    }
}

double z_scale(uint32_t zpsm)
{
    return zpsm == 0x30 ? 1.0 / 4294967296.0 : zpsm == 0x31 ? 1.0 / 16777216.0 : 1.0 / 65536.0;
}

// A Z buffer's depth target. Like a frame buffer's, it starts from GS memory (what the CPU
// rasterizer and transfers left there; the game also draws Z buffers as colour, e.g. a scene's
// depth downscaled for shadow volumes) and reloads when something else writes its memory.
// Whether a Z buffer in zpsm can be converted from a colour target drawn in psm over the same
// memory (shaders/depth_from_color.frag: the bytes as they lie): drawn in the Z format itself, or
// in CT32 (the same layout and all four bytes), or for Z24 in CT24 (the three it keeps).
bool depth_from(uint32_t psm, uint32_t zpsm)
{
    if (zpsm == 0x30) {
        return psm == 0x30 || psm == 0x00;
    }
    if (zpsm == 0x31) {
        return psm == 0x31 || psm == 0x00 || psm == 0x01;
    }
    return false;
}

Depth* depth(uint32_t zbp, uint32_t bw, uint32_t zpsm)
{
    uint64_t key = zbp | (static_cast<uint64_t>(bw) << 32);
    std::unique_ptr<Depth>& d = g_depths[key];
    if (!d) {
        d = std::make_unique<Depth>();
        d->bp = zbp;
        d->bw = bw;
        d->psm = zpsm;
        d->w = static_cast<int>(std::max(bw, 1u) * 64);
        d->tex = make_texture(d->w * g_scale, kTargetHeight * g_scale, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }
    d->last_frame = g_frame;
    replay_touch(d.get());
    if (d->stale && d->tex && g_depth_conv && d->loaded) {
        // Drawn as colour since (and no transfer over it): converted on the GPU, in order.
        auto it = g_targets.find(key);
        Target* t = it != g_targets.end() ? it->second.get() : nullptr;
        if (t && depth_from(t->psm, zpsm) && t->rows >= d->rows && t->tex) {
            ensure(t, 0, std::max(t->rows, 1) - 1);
            emit_batch();
            Draw c {};
            c.depth_src = t;
            c.depth = d.get();
            g_draws.push_back(c);
            d->stale = false;
            g_depth_converts++;
        }
    }
    if (d->stale && d->tex && g_fill) {
        // A load: what memory holds, then (below) each page a colour target in a layout of its own
        // drew last converted over it on the GPU from where it lies in that target, so those pages
        // needn't be read back first.
        uint32_t ph = page_rows(zpsm), dbw = std::max(bw, 1u);
        std::vector<std::pair<uint32_t, Target*>> conv; // (page of the depth target, the colour target)
        std::vector<uint32_t> pgs;
        for (uint32_t n = 0; n < dbw * (kTargetHeight / ph); n++) {
            uint32_t pg = (zbp / 32 + n) % kGsPages;
            Target* o = g_page_owner[pg];
            if (g_depth_conv && o && o->tex && depth_from(o->psm, zpsm) && page_current(*o, pg)) {
                conv.push_back({ n, o });
            }
            else {
                pgs.push_back(pg);
            }
        }
        if (g_raster_off) {
            sync_pages(pgs, "a depth target loading what the GPU drew"); // (what the GPU drew there, which memory lacks)
        }
        flush();
        d->loaded = true;
        d->psm = zpsm;
        std::vector<uint32_t> px(static_cast<size_t>(d->w) * kTargetHeight);
        g_fill(zpsm, zbp, bw, d->w, kTargetHeight, px.data());
        double zs = z_scale(zpsm);
        for (uint32_t& v : px) {
            float f = static_cast<float>(static_cast<double>(v) * zs);
            std::memcpy(&v, &f, 4);
        }
        if (g_scale > 1) {
            px = upscaled(px.data(), d->w, kTargetHeight);
        }
        upload_now(d->tex, px.data(), d->w * g_scale, kTargetHeight * g_scale);
        d->stale = false;
        g_depth_loads++;
        for (const auto& [n, o] : conv) {
            uint32_t pg = (zbp / 32 + n) % kGsPages;
            uint32_t no = (pg + kGsPages - o->bp / 32 % kGsPages) % kGsPages, obw = std::max(o->bw, 1u);
            emit_batch();
            Draw c {};
            c.depth_src = o;
            c.depth = d.get();
            c.sx = static_cast<int>(no % obw * 64) * g_scale;
            c.sy = static_cast<int>(no / obw * ph) * g_scale;
            c.dx = static_cast<int>(n % dbw * 64) * g_scale;
            c.dy = static_cast<int>(n / dbw * ph) * g_scale;
            c.cw = 64 * g_scale;
            c.ch = static_cast<int>(ph) * g_scale;
            g_draws.push_back(c);
            g_depth_converts++;
        }
    }
    return d.get();
}

uint64_t hash_texels(const uint32_t* p, size_t n, int w, int h)
{
    uint64_t h64 = 1469598103934665603ull ^ (static_cast<uint64_t>(w) << 40) ^ (static_cast<uint64_t>(h) << 20);
    for (size_t i = 0; i < n; i++) {
        h64 = (h64 ^ p[i]) * 1099511628211ull;
    }
    return h64;
}

Texture* texture(const uint32_t* texels, int w, int h, uint64_t* hash_out)
{
    size_t n = static_cast<size_t>(w) * h;
    uint64_t key = hash_texels(texels, n, w, h);
    *hash_out = key;
    std::unique_ptr<Texture>& t = g_textures[key];
    if (!t) {
        t = std::make_unique<Texture>();
        t->w = w;
        t->h = h;
        t->tex = make_texture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        g_uploads.push_back({ t.get(), std::vector<uint32_t>(texels, texels + n) });
        g_tex_uploads++;
    }
    t->last_frame = g_frame;
    return t.get();
}

// A texture pack's replacement (State::hires): kept by its id (its key and palette), not hashed.
Texture* replacement_texture(const State& s, uint64_t* hash_out)
{
    int sc = std::max(s.hires_scale, 1), w = (1 << s.tw) * sc, h = (1 << s.th) * sc;
    uint64_t key = s.hires_id ^ 0x5eed5eed00000000ull;
    *hash_out = key;
    std::unique_ptr<Texture>& t = g_textures[key];
    if (!t) {
        t = std::make_unique<Texture>();
        t->w = w;
        t->h = h;
        t->scale = sc;
        // Mipmaps (the shader picks one by the texels a pixel spans): halved while the scale halves
        // evenly, down to the game's own size (whose texture never had any: the GS's aren't modelled).
        int levels = 1;
        for (int k = sc; k % 2 == 0; k /= 2) {
            levels++;
        }
        t->levels = levels;
        t->tex = make_texture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, levels);
        std::vector<uint32_t> level(s.hires->begin(), s.hires->end());
        int lw = w, lh = h;
        for (int l = 0; l < levels; l++) {
            if (l) {
                // A 2x2 box: each channel (the GS's alpha 0-128 too) averaged, rounded.
                int nw = lw / 2, nh = lh / 2;
                std::vector<uint32_t> next(static_cast<size_t>(nw) * nh);
                for (int y = 0; y < nh; y++) {
                    for (int x = 0; x < nw; x++) {
                        const uint32_t* a = &level[static_cast<size_t>(y * 2) * lw + x * 2];
                        const uint32_t* b = a + lw;
                        uint32_t o = 0;
                        for (int c = 0; c < 32; c += 8) {
                            uint32_t sum = ((a[0] >> c) & 0xff) + ((a[1] >> c) & 0xff) + ((b[0] >> c) & 0xff) + ((b[1] >> c) & 0xff);
                            o |= ((sum + 2) / 4) << c;
                        }
                        next[static_cast<size_t>(y) * nw + x] = o;
                    }
                }
                level.swap(next);
                lw = nw;
                lh = nh;
            }
            g_uploads.push_back({ t.get(), level, l, lw, lh });
        }
        g_tex_uploads++;
    }
    t->last_frame = g_frame;
    return t.get();
}

// ---- drawing ----

GpuVertex vertex(const State& s, const Vtx& v, const Vtx& color_from, float zscale)
{
    GpuVertex o {};
    o.pos[0] = static_cast<float>(v.x) / 16.0f * static_cast<float>(g_scale);
    o.pos[1] = static_cast<float>(v.y) / 16.0f * static_cast<float>(g_scale);
    double zmax = s.zpsm == 0x30 ? 4294967295.0 : s.zpsm == 0x31 ? 16777215.0 : 65535.0;
    o.pos[2] = static_cast<float>(std::clamp(v.z, 0.0, zmax) * zscale);
    o.pos[3] = static_cast<float>(v.f);
    o.col[0] = color_from.r;
    o.col[1] = color_from.g;
    o.col[2] = color_from.b;
    o.col[3] = color_from.a;
    if (s.fst) {
        o.tex[0] = static_cast<float>(v.u) / 16.0f;
        o.tex[1] = static_cast<float>(v.v) / 16.0f;
        o.tex[2] = 1.0f;
    }
    else {
        o.tex[0] = v.s;
        o.tex[1] = v.t;
        o.tex[2] = v.q;
    }
    return o;
}

void add_draw(Target* t, Depth* d, uint32_t pipe, const DrawUniforms& u, const SDL_Rect& sc, Texture* tex, uint32_t first, uint32_t count)
{
    if (!g_draws.empty()) {
        Draw& last = g_draws.back();
        if (last.target == t && last.depth == d && last.pipe == pipe && last.tex == tex && last.first + last.count == first &&
            std::memcmp(&last.u, &u, sizeof u) == 0 && std::memcmp(&last.scissor, &sc, sizeof sc) == 0) {
            last.count += count;
            return;
        }
    }
    g_draws.push_back({ t, d, pipe, u, sc, tex, first, count });
}

void emit_batch()
{
    for (int p = 0; p < g_batch.npass; p++) {
        add_draw(g_batch.target, g_batch.depth, g_batch.passes[p].pipe, g_batch.passes[p].u, g_batch.scissor, g_batch.tex, g_batch.first, g_batch.count);
    }
    g_batch.npass = 0;
    g_batch.count = 0;
}

void batch_add(Target* t, Depth* d, Texture* tex, const SDL_Rect& sc, const PassDraw* passes, int npass, uint32_t first, uint32_t count)
{
    bool same = g_batch.count && g_batch.target == t && g_batch.depth == d && g_batch.tex == tex && g_batch.first + g_batch.count == first &&
        std::memcmp(&g_batch.scissor, &sc, sizeof sc) == 0 && g_batch.npass == npass;
    for (int p = 0; same && p < npass; p++) {
        same = g_batch.passes[p].pipe == passes[p].pipe && std::memcmp(&g_batch.passes[p].u, &passes[p].u, sizeof(DrawUniforms)) == 0;
    }
    if (same) {
        g_batch.count += count;
        return;
    }
    emit_batch();
    g_batch.target = t;
    g_batch.depth = d;
    g_batch.tex = tex;
    g_batch.scissor = sc;
    g_batch.npass = npass;
    for (int p = 0; p < npass; p++) {
        g_batch.passes[p] = passes[p];
    }
    g_batch.first = first;
    g_batch.count = count;
}

// Rectangles of a texture (a target's, a depth target's), 4 bytes a pixel, after everything
// queued: one copy pass, then a wait for the GPU.
void download_regions(SDL_GPUTexture* tex, const std::vector<SDL_Rect>& rects, std::vector<std::vector<uint32_t>>& out)
{
    flush();
    uint32_t bytes = 0;
    for (const SDL_Rect& r : rects) {
        bytes += static_cast<uint32_t>(r.w * r.h * 4);
    }
    if (g_down_size < bytes) {
        if (g_down) {
            SDL_ReleaseGPUTransferBuffer(g_dev, g_down);
        }
        g_down_size = bytes;
        SDL_GPUTransferBufferCreateInfo ti {};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        ti.size = g_down_size;
        g_down = SDL_CreateGPUTransferBuffer(g_dev, &ti);
        if (!g_down) {
            g_down_size = 0;
        }
    }
    out.resize(rects.size());
    for (size_t i = 0; i < rects.size(); i++) {
        out[i].assign(static_cast<size_t>(rects[i].w) * rects[i].h, 0);
    }
    if (!g_down) {
        map_transfer(nullptr, false); // (logs it; the regions read as black)
        return;
    }
    g_down_bytes += bytes;
    // Held through the wait too: a wait cleans up finished command buffers, which mustn't happen
    // while the other thread records (see g_record_m).
    std::lock_guard<std::recursive_mutex> rec(g_record_m);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    uint32_t off = 0;
    for (const SDL_Rect& r : rects) {
        SDL_GPUTextureRegion src {};
        src.texture = tex;
        src.x = static_cast<Uint32>(r.x);
        src.y = static_cast<Uint32>(r.y);
        src.w = static_cast<Uint32>(r.w);
        src.h = static_cast<Uint32>(r.h);
        src.d = 1;
        SDL_GPUTextureTransferInfo dst {};
        dst.transfer_buffer = g_down;
        dst.offset = off;
        dst.pixels_per_row = static_cast<Uint32>(r.w);
        dst.rows_per_layer = static_cast<Uint32>(r.h);
        SDL_DownloadFromGPUTexture(cp, &src, &dst);
        off += static_cast<uint32_t>(r.w * r.h * 4);
    }
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(g_dev, true, &fence, 1);
        SDL_ReleaseGPUFence(g_dev, fence);
    }
    const uint8_t* p = fence ? static_cast<const uint8_t*>(map_transfer(g_down, false)) : nullptr;
    if (!p) {
        return;
    }
    off = 0;
    for (size_t i = 0; i < rects.size(); i++) {
        size_t n = static_cast<size_t>(rects[i].w) * rects[i].h;
        std::memcpy(out[i].data(), p + off, n * 4);
        off += static_cast<uint32_t>(n * 4);
    }
    SDL_UnmapGPUTransferBuffer(g_dev, g_down);
}

// The target's top-left w x h as A8B8G8R8 (after everything queued: flushes and waits).
void download(Target& t, int w, int h, std::vector<uint32_t>& out)
{
    w = std::min(w, t.w);
    h = std::min(h, t.h);
    std::vector<std::vector<uint32_t>> px;
    download_regions(t.tex, { SDL_Rect { 0, 0, w * g_scale, h * g_scale } }, px);
    downscaled(px[0], w, h);
    out = std::move(px[0]);
}

// The 8 KB pages a target's rows y0..y1 lie in: [first, end), whole rows of pages.
void target_pages(const Target& t, int y0, int y1, uint32_t& first, uint32_t& end)
{
    uint32_t ph = (t.psm == 2 || t.psm == 0xa || t.psm == 0x32 || t.psm == 0x3a) ? 64 : 32;
    uint32_t bw = std::max(t.bw, 1u);
    first = t.bp / 32 + static_cast<uint32_t>(y0) / ph * bw;
    end = t.bp / 32 + (static_cast<uint32_t>(y1) / ph + 1) * bw;
}

// Memory a depth target keeps was written otherwise (colour drawn over it, a transfer, another
// Z buffer): it reloads before it's used again.
void depths_written(uint32_t first, uint32_t end, const Depth* except_depth)
{
    for (auto& kv : g_depths) {
        Depth& d = *kv.second;
        if (&d == except_depth || d.rows == 0 || d.stale) {
            continue;
        }
        uint32_t ph = page_rows(d.psm), bw = std::max(d.bw, 1u);
        uint32_t df = d.bp / 32, de = d.bp / 32 + ((static_cast<uint32_t>(d.rows) - 1) / ph + 1) * bw;
        if (first < de && df < end) {
            d.stale = true;
        }
    }
}

// Pages first..end-1 written outside the colour targets (a transfer; Z, which the CPU rasterizer
// writes too): memory has them now.
// Pages first..end-1 written by a transfer: memory has them now.
void memory_written(uint32_t first, uint32_t end)
{
    for (uint32_t p = first; p < end; p++) {
        uint32_t pg = p % kGsPages;
        g_page_gen[pg]++;
        g_page_owner[pg] = nullptr;
        g_page_depth[pg] = nullptr;
        g_page_mixed[pg] = false;
        g_page_mem_gen[pg] = g_page_gen[pg];
    }
    depths_written(first, end, nullptr);
}

// Z written into pages first..end-1 by a depth target (memory has it only while the CPU
// rasterizer draws too).
void depth_wrote(Depth* d, uint32_t first, uint32_t end)
{
    for (uint32_t p = first; p < end; p++) {
        uint32_t pg = p % kGsPages;
        if (g_page_depth[pg] != d || g_page_owner[pg] || g_page_shared[pg] || g_page_mem_gen[pg] == g_page_gen[pg]) {
            g_page_shared[pg] = false;
            g_page_mixed[pg] = false;
            g_page_gen[pg]++;
            g_page_owner[pg] = nullptr;
            g_page_depth[pg] = d;
            if (!g_raster_off) {
                g_page_mem_gen[pg] = g_page_gen[pg];
            }
        }
    }
    depths_written(first, end, d);
}

// A texture the GPU reads from its targets (samples_target said so): the target at its base
// and width.
Target* sampled_target(const State& s)
{
    if (!s.from_target) {
        return nullptr;
    }
    auto it = g_targets.find(s.tbp | (static_cast<uint64_t>(s.tbw) << 32));
    return it != g_targets.end() && it->second->tex ? it->second.get() : nullptr;
}

// The target's top-left w x h as a texture, as it stands now in drawing order: a copy queued
// after the drawing so far (once per version of the target), so the texture is never the
// target being drawn into.
Texture* snapshot(Target* t, int w, int h)
{
    // (never flushes: the calling primitive's vertices are queued already)
    t->last_frame = g_frame;
    Target::Snap& sn = t->snaps[static_cast<uint32_t>(w) << 16 | static_cast<uint32_t>(h)];
    if (!sn.tex.tex) {
        sn.tex.w = w;
        sn.tex.h = h;
        sn.tex.tex = make_texture(w * g_scale, h * g_scale, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }
    if (sn.version != t->version) {
        static const bool check = std::getenv("IMOQ_GPU_SNAPCHECK") != nullptr;
        if (check && g_fill) {
            // Debugging: the GPU's target against GS memory (the CPU rasterizer's) at this point.
            std::vector<uint32_t> gpu, cpu(static_cast<size_t>(w) * h);
            download(*t, w, h, gpu);
            g_fill(t->psm, t->bp, t->bw, w, h, cpu.data());
            size_t bad = 0, bad_alpha = 0;
            int cw = std::min(w, t->w), chh = std::min({ h, t->h, std::getenv("IMOQ_GPU_SNAPCHECK_ROWS") ? std::atoi(std::getenv("IMOQ_GPU_SNAPCHECK_ROWS")) : 1 << 30 });
            for (int y = 0; y < chh; y++) {
                for (int x = 0; x < cw; x++) {
                    uint32_t a = gpu[static_cast<size_t>(y) * cw + x], b = cpu[static_cast<size_t>(y) * w + x];
                    int worst = 0;
                    for (int k = 0; k < 24; k += 8) {
                        worst = std::max(worst, std::abs(static_cast<int>((a >> k) & 0xff) - static_cast<int>((b >> k) & 0xff)));
                    }
                    bad += worst > g_snap_tol;
                    bad_alpha += t->psm == 0 && std::abs(static_cast<int>(a >> 24) - static_cast<int>(b >> 24)) > g_snap_tol;
                }
            }
            {
                char key[64];
                std::snprintf(key, sizeof key, "%05x/%u/%02x %dx%d", t->bp, t->bw, t->psm, w, h);
                auto& c = g_snap_checks[key];
                c[0]++;
                c[1] += bad || bad_alpha;
            }
            static int logged;
            const char* only = std::getenv("IMOQ_GPU_SNAPCHECK_SIZE"); // e.g. 128x128: log and dump only that size
            char size[24];
            std::snprintf(size, sizeof size, "%dx%d", w, h);
            bool ignore = only && std::strcmp(only, size) != 0;
            if ((bad || bad_alpha) && !ignore && logged < 40) {
                logged++;
                ps2_log("[gpu] snapshot of %05x/%u/%02x %dx%d (version %llu): %zu pixels differ in color, %zu in alpha", t->bp, t->bw, t->psm, w, h,
                    static_cast<unsigned long long>(t->version), bad, bad_alpha);
                if (logged <= 3) {
                    char name[64];
                    for (int which = 0; which < 2; which++) {
                        std::snprintf(name, sizeof name, "snap%d_%s.ppm", logged, which ? "cpu" : "gpu");
                        if (std::FILE* f = std::fopen(name, "wb")) {
                            std::fprintf(f, "P6\n%d %d\n255\n", cw * 2, chh);
                            for (int y = 0; y < chh; y++) {
                                for (int half = 0; half < 2; half++) {
                                    for (int x = 0; x < cw; x++) {
                                        uint32_t v = which ? cpu[static_cast<size_t>(y) * w + x] : gpu[static_cast<size_t>(y) * cw + x];
                                        unsigned char px[3];
                                        if (half == 0) {
                                            px[0] = static_cast<unsigned char>(v);
                                            px[1] = static_cast<unsigned char>(v >> 8);
                                            px[2] = static_cast<unsigned char>(v >> 16);
                                        }
                                        else {
                                            px[0] = px[1] = px[2] = static_cast<unsigned char>(std::min(255u, (v >> 24) * 2));
                                        }
                                        std::fwrite(px, 1, 3, f);
                                    }
                                }
                            }
                            std::fclose(f);
                        }
                    }
                }
            }
        }
        emit_batch();
        Draw c {};
        c.copy_src = t;
        c.copy_to = sn.tex.tex;
        c.cw = std::min(w, t->w) * g_scale;
        c.ch = std::min(h, t->h) * g_scale;
        g_draws.push_back(c);
        sn.version = t->version;
        g_snapshots++;
    }
    return &sn.tex;
}

void collect_display(bool wait_all);

void flush()
{
    Timed timed_(2);
    collect_display(false); // (downloads finished meanwhile: the host gets them sooner)
    emit_batch();
    if (g_draws.empty() && g_uploads.empty()) {
        return;
    }
    g_flushes++;
    uint32_t vbytes = static_cast<uint32_t>(g_verts.size() * sizeof(GpuVertex));
    uint32_t tbytes = 0;
    for (const Upload& up : g_uploads) {
        tbytes += static_cast<uint32_t>(up.data.size() * 4);
    }
    if (vbytes > g_vbuf_size) {
        if (g_vbuf) {
            SDL_ReleaseGPUBuffer(g_dev, g_vbuf);
        }
        g_vbuf_size = std::max(vbytes, g_vbuf_size * 2);
        SDL_GPUBufferCreateInfo bi {};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = g_vbuf_size;
        g_vbuf = SDL_CreateGPUBuffer(g_dev, &bi);
    }
    SDL_GPUTransferBuffer* tbuf = upload_buffer(vbytes + tbytes + 16);
    uint8_t* p = static_cast<uint8_t*>(map_transfer(tbuf, true));
    if (!p || !g_vbuf) {
        if (p) {
            SDL_UnmapGPUTransferBuffer(g_dev, tbuf);
        }
        if (!g_vbuf) {
            g_vbuf_size = 0;
        }
        g_draws.clear();
        g_verts.clear();
        g_uploads.clear();
        done_with_upload(tbuf);
        return;
    }
    std::memcpy(p, g_verts.data(), vbytes);
    uint32_t off = vbytes;
    for (const Upload& up : g_uploads) {
        std::memcpy(p + off, up.data.data(), up.data.size() * 4);
        off += static_cast<uint32_t>(up.data.size() * 4);
    }
    SDL_UnmapGPUTransferBuffer(g_dev, tbuf);
    g_up_bytes += vbytes + tbytes;

    std::unique_lock<std::recursive_mutex> rec(g_record_m);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    if (vbytes) {
        SDL_GPUTransferBufferLocation src { tbuf, 0 };
        SDL_GPUBufferRegion dst { g_vbuf, 0, vbytes };
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
    }
    off = vbytes;
    for (const Upload& up : g_uploads) {
        int uw = up.w ? up.w : up.tex->w, uh = up.h ? up.h : up.tex->h;
        SDL_GPUTextureTransferInfo src {};
        src.transfer_buffer = tbuf;
        src.offset = off;
        src.pixels_per_row = static_cast<Uint32>(uw);
        src.rows_per_layer = static_cast<Uint32>(uh);
        SDL_GPUTextureRegion dst {};
        dst.texture = up.tex->tex;
        dst.mip_level = static_cast<Uint32>(up.level);
        dst.w = static_cast<Uint32>(uw);
        dst.h = static_cast<Uint32>(uh);
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
        off += static_cast<uint32_t>(up.data.size() * 4);
    }
    SDL_EndGPUCopyPass(cp);

    size_t i = 0;
    while (i < g_draws.size()) {
        if (g_draws[i].color_src) {
            const Draw& c = g_draws[i++];
            SDL_GPUColorTargetInfo ct {};
            ct.texture = c.target->tex;
            ct.load_op = SDL_GPU_LOADOP_LOAD;
            ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_GPUViewport vp { 0, 0, static_cast<float>(c.target->w * g_scale), static_cast<float>(c.target->h * g_scale), 0.0f, 1.0f };
            SDL_SetGPUViewport(rp, &vp);
            SDL_Rect sc { c.dx, c.dy, c.cw, c.ch };
            SDL_SetGPUScissor(rp, &sc);
            SDL_BindGPUGraphicsPipeline(rp, g_color_conv);
            SDL_GPUTextureSamplerBinding sb { c.color_src->tex, g_sampler };
            SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
            int32_t p[4] = { c.sx - c.dx, c.sy - c.dy, c.color_src->psm == 0x30 ? 32 : c.color_src->psm == 0x31 ? 24 : 16, 0 };
            SDL_PushGPUFragmentUniformData(cmd, 0, p, sizeof p);
            SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
            g_passes++;
            g_conv_px += static_cast<uint64_t>(c.cw) * c.ch;
            continue;
        }
        if (g_draws[i].depth_src) {
            const Draw& c = g_draws[i++];
            SDL_GPUDepthStencilTargetInfo dt {};
            dt.texture = c.depth->tex;
            dt.load_op = SDL_GPU_LOADOP_LOAD;
            dt.store_op = SDL_GPU_STOREOP_STORE;
            dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, nullptr, 0, &dt);
            int rows = std::min(c.depth_src->rows, kTargetHeight);
            SDL_GPUViewport vp { 0, 0, static_cast<float>(c.depth->w * g_scale), static_cast<float>(kTargetHeight * g_scale), 0.0f, 1.0f };
            SDL_SetGPUViewport(rp, &vp);
            // The rows the colour target keeps, at the same place; or (cw set) one page, from where
            // it lies in the colour target (another width: its pages elsewhere).
            SDL_Rect sc = c.cw ? SDL_Rect { c.dx, c.dy, c.cw, c.ch } : SDL_Rect { 0, 0, std::min(c.depth->w, c.depth_src->w) * g_scale, rows * g_scale };
            SDL_SetGPUScissor(rp, &sc);
            SDL_BindGPUGraphicsPipeline(rp, g_depth_conv);
            SDL_GPUTextureSamplerBinding sb { c.depth_src->tex, g_sampler };
            SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
            float p[4] = { static_cast<float>(z_scale(c.depth->psm)), c.depth->psm == 0x31 ? 1.0f : 0.0f, c.cw ? static_cast<float>(c.sx - c.dx) : 0.0f,
                c.cw ? static_cast<float>(c.sy - c.dy) : 0.0f };
            SDL_PushGPUFragmentUniformData(cmd, 0, p, sizeof p);
            SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
            g_passes++;
            g_conv_px += static_cast<uint64_t>(sc.w) * sc.h;
            continue;
        }
        if (g_draws[i].copy_src || g_draws[i].copy_from) {
            SDL_GPUCopyPass* cpy = SDL_BeginGPUCopyPass(cmd);
            for (; i < g_draws.size() && (g_draws[i].copy_src || g_draws[i].copy_from); i++) {
                const Draw& c = g_draws[i];
                SDL_GPUTextureLocation from {};
                from.texture = c.copy_src ? c.copy_src->tex : c.copy_from;
                from.x = static_cast<Uint32>(c.sx);
                from.y = static_cast<Uint32>(c.sy);
                SDL_GPUTextureLocation to {};
                to.texture = c.copy_to;
                to.x = static_cast<Uint32>(c.dx);
                to.y = static_cast<Uint32>(c.dy);
                SDL_CopyGPUTextureToTexture(cpy, &from, &to, static_cast<Uint32>(c.cw), static_cast<Uint32>(c.ch), 1, false);
                g_copy_px += static_cast<uint64_t>(c.cw) * c.ch;
            }
            SDL_EndGPUCopyPass(cpy);
            continue;
        }
        Target* t = g_draws[i].target;
        Depth* d = g_draws[i].depth;
        SDL_GPUColorTargetInfo ct {};
        ct.texture = t->tex;
        ct.load_op = SDL_GPU_LOADOP_LOAD;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo dt {};
        if (d) {
            dt.texture = d->tex;
            dt.load_op = SDL_GPU_LOADOP_LOAD;
            dt.clear_depth = 0.0f;
            dt.store_op = SDL_GPU_STOREOP_STORE;
            dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        }
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, d ? &dt : nullptr);
        SDL_GPUViewport vp { 0, 0, static_cast<float>(t->w * g_scale), static_cast<float>(t->h * g_scale), 0.0f, 1.0f };
        SDL_SetGPUViewport(rp, &vp);
        SDL_GPUBufferBinding vbind { g_vbuf, 0 };
        SDL_BindGPUVertexBuffers(rp, 0, &vbind, 1);
        float size[4] = { static_cast<float>(t->w * g_scale), static_cast<float>(t->h * g_scale), 0, 0 };
        SDL_PushGPUVertexUniformData(cmd, 0, size, sizeof size);
        uint32_t bound = ~0u;
        for (; i < g_draws.size() && !g_draws[i].copy_src && !g_draws[i].copy_from && !g_draws[i].depth_src && !g_draws[i].color_src && g_draws[i].target == t && g_draws[i].depth == d; i++) {
            const Draw& dr = g_draws[i];
            if (dr.pipe != bound) {
                SDL_GPUGraphicsPipeline* gp = pipeline(dr.pipe);
                if (!gp) {
                    continue;
                }
                SDL_BindGPUGraphicsPipeline(rp, gp);
                bound = dr.pipe;
            }
            SDL_SetGPUScissor(rp, &dr.scissor);
            Texture* tx = dr.tex ? dr.tex : &g_dummy_tex;
            SDL_GPUTextureSamplerBinding sb { tx->tex, g_sampler };
            SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &dr.u, sizeof dr.u);
            SDL_DrawGPUPrimitives(rp, dr.count, 1, dr.first, 0);
            g_draw_calls++;
            static const bool work = std::getenv("IMOQ_GPU_WORK") != nullptr;
            if (work) {
                // triangles' area, clipped to the scissor roughly (by their bounds), at 1x
                double area = 0;
                for (uint32_t k = dr.first; k + 2 < dr.first + dr.count; k += 3) {
                    const float* a = g_verts[k].pos;
                    const float* b = g_verts[k + 1].pos;
                    const float* c = g_verts[k + 2].pos;
                    double full = std::abs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) * 0.5;
                    double bx0 = std::max<double>(std::min({ a[0], b[0], c[0] }), dr.scissor.x), bx1 = std::min<double>(std::max({ a[0], b[0], c[0] }), dr.scissor.x + dr.scissor.w);
                    double by0 = std::max<double>(std::min({ a[1], b[1], c[1] }), dr.scissor.y), by1 = std::min<double>(std::max({ a[1], b[1], c[1] }), dr.scissor.y + dr.scissor.h);
                    double box = std::max(0.0, bx1 - bx0) * std::max(0.0, by1 - by0);
                    area += std::min(full, box);
                }
                g_fill_px += static_cast<uint64_t>(area / (g_scale * g_scale));
            }
        }
        SDL_EndGPURenderPass(rp);
        g_passes++;
    }
    SDL_SubmitGPUCommandBuffer(cmd);
    done_with_upload(tbuf);
    g_draws.clear();
    g_verts.clear();
    g_uploads.clear();
}

} // namespace

SDL_GPUDevice* device()
{
    static bool tried = false;
    if (g_dev || tried) {
        return g_dev;
    }
    tried = true;
    const char* e = std::getenv("IMOQ_GS_BACKEND");
    if (!e || std::strcmp(e, "gpu") != 0 || ps2::server_mode()) { // (a dedicated server draws nothing: no device, whatever imoq.ini says)
        return nullptr;
    }
    ps2::HostAllocScope host_alloc;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        // Headless: SDL's offscreen video driver still gives a GPU device.
        if (!std::getenv("SDL_VIDEO_DRIVER")) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        }
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            ps2_log("[gpu] SDL video: %s", SDL_GetError());
            return nullptr;
        }
    }
    g_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, std::getenv("IMOQ_GPU_DEBUG") != nullptr, nullptr);
    if (!g_dev) {
        ps2_log("[gpu] no GPU device: %s", SDL_GetError());
    }
    return g_dev;
}

bool init()
{
    const char* e = std::getenv("IMOQ_GS_BACKEND");
    if (!e || std::strcmp(e, "gpu") != 0) {
        return false;
    }
    ps2::HostAllocScope host_alloc;
    if (!device()) {
        return false;
    }
    SDL_GPUShaderCreateInfo si {};
    si.code = kGs_vert;
    si.code_size = sizeof kGs_vert;
    si.entrypoint = "main";
    si.format = SDL_GPU_SHADERFORMAT_SPIRV;
    si.stage = SDL_GPU_SHADERSTAGE_VERTEX;
    si.num_uniform_buffers = 1;
    g_vs = SDL_CreateGPUShader(g_dev, &si);
    si.code = kGs_frag;
    si.code_size = sizeof kGs_frag;
    si.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    si.num_samplers = 1;
    si.num_uniform_buffers = 1;
    g_fs = SDL_CreateGPUShader(g_dev, &si);
    if (!g_vs || !g_fs) {
        ps2_log("[gpu] shaders: %s", SDL_GetError());
        return false;
    }
    {
        // The colour-to-depth conversion: a full-target triangle writing depth only.
        SDL_GPUShaderCreateInfo ci {};
        ci.entrypoint = "main";
        ci.format = SDL_GPU_SHADERFORMAT_SPIRV;
        ci.code = kFullscreen_vert;
        ci.code_size = sizeof kFullscreen_vert;
        ci.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        SDL_GPUShader* vs = SDL_CreateGPUShader(g_dev, &ci);
        ci.code = kDepth_from_color_frag;
        ci.code_size = sizeof kDepth_from_color_frag;
        ci.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        ci.num_samplers = 1;
        ci.num_uniform_buffers = 1;
        SDL_GPUShader* fs = SDL_CreateGPUShader(g_dev, &ci);
        if (vs && fs) {
            SDL_GPUGraphicsPipelineCreateInfo pi {};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
            pi.depth_stencil_state.enable_depth_test = true;
            pi.depth_stencil_state.enable_depth_write = true;
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
            pi.target_info.num_color_targets = 0;
            pi.target_info.has_depth_stencil_target = true;
            pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
            g_depth_conv = SDL_CreateGPUGraphicsPipeline(g_dev, &pi);
        }
        if (!g_depth_conv) {
            ps2_log("[gpu] the depth conversion pipeline: %s (depth loads from memory instead)", SDL_GetError());
        }
        ci.code = kColor_from_depth_frag;
        ci.code_size = sizeof kColor_from_depth_frag;
        SDL_GPUShader* fs2 = SDL_CreateGPUShader(g_dev, &ci);
        if (vs && fs2) {
            SDL_GPUColorTargetDescription ctd {};
            ctd.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            SDL_GPUGraphicsPipelineCreateInfo pi {};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs2;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            g_color_conv = SDL_CreateGPUGraphicsPipeline(g_dev, &pi);
        }
        // The displayed frame's composition (compose_display): two circuits' samplers.
        ci.code = kDisplay_frag;
        ci.code_size = sizeof kDisplay_frag;
        ci.num_samplers = 2;
        SDL_GPUShader* fs3 = SDL_CreateGPUShader(g_dev, &ci);
        if (vs && fs3) {
            SDL_GPUColorTargetDescription ctd {};
            ctd.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            SDL_GPUGraphicsPipelineCreateInfo pi {};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs3;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            g_display_pipe = SDL_CreateGPUGraphicsPipeline(g_dev, &pi);
        }
        if (!g_display_pipe) {
            ps2_log("[gpu] the display pipeline: %s (the display through GS memory)", SDL_GetError());
        }
        if (fs3) {
            SDL_ReleaseGPUShader(g_dev, fs3);
        }
        if (fs2) {
            SDL_ReleaseGPUShader(g_dev, fs2);
        }
        if (vs) {
            SDL_ReleaseGPUShader(g_dev, vs);
        }
        if (fs) {
            SDL_ReleaseGPUShader(g_dev, fs);
        }
    }
    SDL_GPUSamplerCreateInfo smp {};
    smp.min_filter = SDL_GPU_FILTER_NEAREST;
    smp.mag_filter = SDL_GPU_FILTER_NEAREST;
    smp.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    smp.address_mode_u = smp.address_mode_v = smp.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    g_sampler = SDL_CreateGPUSampler(g_dev, &smp);
    g_dummy_tex.w = g_dummy_tex.h = 1;
    g_dummy_tex.tex = make_texture(1, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    uint32_t white = 0xffffffffu;
    upload_now(g_dummy_tex.tex, &white, 1, 1);
    {
        const char* e = std::getenv("IMOQ_GPU_SCALE"); // (--gpu-scale)
        // 2x by default: the picture paraLLEl-GS's default (4x super-sampling) gave; 1x, the PS2's own
        // resolution stretched to the window, looked fuzzy beside it.
        g_scale = std::clamp(e && *e && std::strcmp(e, "auto") != 0 ? std::atoi(e) : 2, 1, 4); // (auto: the host makes it a number from the window; headless, 2)
    }
    // The CPU rasterizer is off unless IMOQ_GPU_SHADOW=1 (shadowing: it draws too, GS memory stays
    // exact, for comparisons; IMOQ_GPU_RASTER_OFF=0, the older name, does the same).
    {
        const char* shadow = std::getenv("IMOQ_GPU_SHADOW");
        const char* off = std::getenv("IMOQ_GPU_RASTER_OFF");
        g_raster_off = !((shadow && *shadow && std::strcmp(shadow, "0") != 0) || (off && std::strcmp(off, "0") == 0));
    }
    g_driver = SDL_GetGPUDeviceDriver(g_dev);
    ps2_log("[gpu] SDL_GPU renderer on %s (%s), %dx the GS's resolution", g_driver, g_raster_off ? "the CPU rasterizer off" : "shadowing the CPU rasterizer", g_scale);
    g_active = true;
    return true;
}

bool active()
{
    return g_active;
}

bool has_texture(uint64_t key)
{
    if (!key) {
        return false;
    }
    auto it = g_tex_names.find(key);
    return it != g_tex_names.end() && g_textures.count(it->second);
}

// A 32-bit texture (colour or Z) read from the GPU's targets rather than GS memory: one a
// target drew whole (a frame buffer read as a texture), or any whose pages the GPU wrote and
// memory lacks (the CPU rasterizer off). The target at its base and width is brought up to date
// for its rows (pages copied from the targets that drew them, Z converted from depth targets).
namespace {

// Targets and depth targets nothing drew into or read for a while (a scene's buffers after it's
// left) go: the pages they wrote last read back into memory first, their textures released
// (SDL_GPU keeps one until the command buffers using it are done).
void evict_idle()
{
    constexpr uint64_t kIdle = 600;
    std::set<const void*> idle;
    for (auto& kv : g_targets) {
        if (g_frame - kv.second->last_frame > kIdle) {
            idle.insert(kv.second.get());
        }
    }
    for (auto& kv : g_depths) {
        if (g_frame - kv.second->last_frame > kIdle) {
            idle.insert(kv.second.get());
        }
    }
    if (idle.empty()) {
        return;
    }
    flush(); // (no queued draw refers to them)
    std::vector<uint32_t> owned;
    for (uint32_t pg = 0; pg < kGsPages; pg++) {
        if (idle.count(g_page_owner[pg]) || idle.count(g_page_depth[pg])) {
            owned.push_back(pg);
        }
    }
    if (!owned.empty() && !g_store) {
        return; // (nowhere to keep what they hold)
    }
    sync_pages(owned, "idle targets evicted");
    for (uint32_t pg : owned) {
        if (idle.count(g_page_owner[pg])) {
            g_page_owner[pg] = nullptr;
            g_page_mixed[pg] = false;
        }
        if (idle.count(g_page_depth[pg])) {
            g_page_depth[pg] = nullptr;
        }
    }
    for (auto it = g_targets.begin(); it != g_targets.end();) {
        if (!idle.count(it->second.get())) {
            ++it;
            continue;
        }
        for (auto& sn : it->second->snaps) {
            if (sn.second.tex.tex) {
                SDL_ReleaseGPUTexture(g_dev, sn.second.tex.tex);
            }
        }
        if (it->second->tex) {
            SDL_ReleaseGPUTexture(g_dev, it->second->tex);
        }
        release_backup(it->second.get());
        it = g_targets.erase(it);
    }
    for (auto it = g_depths.begin(); it != g_depths.end();) {
        if (!idle.count(it->second.get())) {
            ++it;
            continue;
        }
        if (it->second->tex) {
            SDL_ReleaseGPUTexture(g_dev, it->second->tex);
        }
        release_backup(it->second.get());
        it = g_depths.erase(it);
    }
}

// A displayed frame: textures unused for a while go.
void frame_done()
{
    g_frame++;
    for (auto tit = g_textures.begin(); tit != g_textures.end();) {
        if (g_frame - tit->second->last_frame > 120) {
            SDL_ReleaseGPUTexture(g_dev, tit->second->tex);
            tit = g_textures.erase(tit);
        }
        else {
            ++tit;
        }
    }
    if (g_frame % 1800 == 0 && g_up) {
        SDL_ReleaseGPUTransferBuffer(g_dev, g_up); // (and every copy SDL cycled behind it: ensure_upload)
        g_up = nullptr;
        g_up_size = 0;
    }
    if (g_frame % 1800 == 0) {
        // What the renderer holds, and the process's memory, in the log now and then: a session that
        // grows shows which part does (GPU memory a driver keeps in RAM counts in the process's).
        uint64_t tb = 0, sb = 0, db = 0, xb = 0;
        size_t snaps = 0;
        uint64_t s2 = static_cast<uint64_t>(g_scale) * g_scale * 4;
        for (auto& kv : g_targets) {
            tb += static_cast<uint64_t>(kv.second->w) * kv.second->h * s2;
            for (auto& sn : kv.second->snaps) {
                snaps++;
                sb += static_cast<uint64_t>(sn.second.tex.w) * sn.second.tex.h * s2;
            }
        }
        for (auto& kv : g_depths) {
            db += static_cast<uint64_t>(kv.second->w) * kTargetHeight * s2;
        }
        for (auto& kv : g_textures) {
            xb += static_cast<uint64_t>(kv.second->w) * kv.second->h * 4 * (kv.second->levels > 1 ? 4 : 3) / 3;
        }
        ps2_log("[mem] frame %llu: process %llu MB; targets %zu (%llu MB), their copies %zu (%llu MB), depth %zu (%llu MB), textures %zu (%llu MB), replay copies %zu; uploads too large for the shared buffer so far %llu; waits for the GPU %llu",
            static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(ps2::process_memory() >> 20), g_targets.size(),
            static_cast<unsigned long long>(tb >> 20), snaps, static_cast<unsigned long long>(sb >> 20), g_depths.size(), static_cast<unsigned long long>(db >> 20),
            g_textures.size(), static_cast<unsigned long long>(xb >> 20), g_backup_tex.size(), static_cast<unsigned long long>(g_big_uploads), static_cast<unsigned long long>(g_frame_waits));
    }
    if (g_frame % 120 == 0) {
        evict_idle();
        for (auto nit = g_tex_names.begin(); nit != g_tex_names.end();) {
            nit = g_textures.count(nit->second) ? std::next(nit) : g_tex_names.erase(nit);
        }
    }
}

// ---- the displayed frame ----

struct DisplaySlot {
    SDL_GPUTexture* tex = nullptr;        // the composed frame (tw x th; w x h of it used)
    int tw = 0, th = 0, w = 0, h = 0;
    SDL_GPUTransferBuffer* buf = nullptr; // its download, when the host doesn't present it
    uint32_t size = 0;
    SDL_GPUFence* fence = nullptr;
    uint64_t priv[0x80] = {};
    uint64_t seq = 0;
    bool held = false;                    // the host is presenting it (g_display_m)
    bool shown = false;                   // presented at least once (g_display_m)
    bool interp = false;                  // an interpolated frame (milestone 4)
    int64_t show_at = 0;                  // when it's due (steady clock, ns; 0: at once)
};
DisplaySlot g_slots[12];
uint64_t g_display_seq;
std::mutex g_display_m;        // the slots' flags, g_present, g_held_slot, g_display_latest
// What the host presents, in order (g_display_m): the front one until a later one comes, each at
// least once (an interpolated frame, then the frame it leads to: milestone 4).
std::deque<int> g_present;
int g_held_slot = -1;          // composed, published later (publish_display)

bool slot_busy(int i)
{
    return g_slots[i].held || g_held_slot == i || std::find(g_present.begin(), g_present.end(), i) != g_present.end();
}

int64_t g_show_at = 0;            // the show time the next frames composed get (set_show_time)
std::atomic<float> g_display_hz { 60.0f };

// Into the present queue, due at show_at (0: at once). A frame due at once that the game drew:
// frames not yet shown give way to it (the newest wins), unless it follows them (after). An
// interpolated frame never displaces a drawn one: when one still waits to be shown, it's dropped.
bool present_push(int i, bool after, bool interp, int64_t show_at)
{
    if (interp) {
        for (int k : g_present) {
            if (!g_slots[k].shown && !g_slots[k].interp) {
                return false;
            }
        }
    }
    if (!after && !show_at) {
        while (g_present.size() > 1 && !g_slots[g_present.back()].shown) {
            g_present.pop_back();
        }
        if (g_present.size() == 1 && !g_slots[g_present.front()].shown) {
            g_present.pop_back();
        }
    }
    g_slots[i].shown = false;
    g_slots[i].interp = interp;
    g_slots[i].show_at = show_at;
    g_present.push_back(i);
    while (g_present.size() > 10) {
        g_present.pop_front();
    }
    return true;
}
DisplayFrame g_display_latest; // the newest finished download (g_display_m)
std::atomic<bool> g_presenting;

// IMOQ_INTERP_DUMP=DIR (debugging --interp without a window): every finished download written as
// DIR/<seq>-<i|d>.ppm, i an interpolated frame, d one the game drew. Headless, the host reads only
// the newest download, and a drawn frame always follows its interpolated one at once.
std::atomic<bool> g_interp_dump_on { std::getenv("IMOQ_INTERP_DUMP_AFTER") == nullptr };

void dump_slot(DisplaySlot& s)
{
    if (!g_interp_dump_on.load(std::memory_order_relaxed)) {
        return;
    }
    static const char* dir = std::getenv("IMOQ_INTERP_DUMP");
    static const uint64_t from = std::getenv("IMOQ_INTERP_DUMP_FROM") ? std::strtoull(std::getenv("IMOQ_INTERP_DUMP_FROM"), nullptr, 10) : 0; // (the first seq written)
    if (!dir || !*dir || !s.buf || s.w <= 0 || s.h <= 0 || s.seq < from) {
        return;
    }
    const uint8_t* p = static_cast<const uint8_t*>(map_transfer(s.buf, false));
    if (!p) {
        return;
    }
    char path[1024];
    std::snprintf(path, sizeof(path), "%s/%06llu-%c.ppm", dir, static_cast<unsigned long long>(s.seq), s.interp ? 'i' : 'd');
    if (std::getenv("IMOQ_REPLAY_LOG")) {
        ps2_log("[gpu] dumped %06llu-%c", static_cast<unsigned long long>(s.seq), s.interp ? 'i' : 'd');
    }
    if (std::FILE* f = std::fopen(path, "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", s.w, s.h);
        std::vector<uint8_t> row(static_cast<size_t>(s.w) * 3);
        for (int y = 0; y < s.h; y++) {
            for (int x = 0; x < s.w; x++) {
                const uint8_t* q = p + (static_cast<size_t>(y) * s.w + x) * 4;
                row[x * 3 + 0] = q[0];
                row[x * 3 + 1] = q[1];
                row[x * 3 + 2] = q[2];
            }
            std::fwrite(row.data(), 1, row.size(), f);
        }
        std::fclose(f);
    }
    SDL_UnmapGPUTransferBuffer(g_dev, s.buf);
}

// Finished downloads into g_display_latest (parse thread).
void collect_display(bool wait_all)
{
    DisplaySlot* newest = nullptr;
    for (DisplaySlot& s : g_slots) {
        if (!s.fence) {
            continue;
        }
        if (wait_all) {
            std::lock_guard<std::recursive_mutex> rec(g_record_m); // (a wait cleans up command buffers)
            SDL_WaitForGPUFences(g_dev, true, &s.fence, 1);
        }
        if (!SDL_QueryGPUFence(g_dev, s.fence)) {
            continue;
        }
        SDL_ReleaseGPUFence(g_dev, s.fence);
        s.fence = nullptr;
        dump_slot(s);
        if (!newest || s.seq > newest->seq) {
            newest = &s;
        }
    }
    if (!newest) {
        return;
    }
    std::lock_guard<std::mutex> lk(g_display_m);
    if (newest->seq <= g_display_latest.seq) {
        return;
    }
    const uint8_t* p = static_cast<const uint8_t*>(map_transfer(newest->buf, false));
    if (!p) {
        return;
    }
    size_t n = static_cast<size_t>(newest->w) * newest->h;
    g_display_latest.px.resize(n);
    std::memcpy(g_display_latest.px.data(), p, n * 4);
    SDL_UnmapGPUTransferBuffer(g_dev, newest->buf);
    g_display_latest.w = newest->w;
    g_display_latest.h = newest->h;
    std::memcpy(g_display_latest.priv, newest->priv, sizeof(newest->priv));
    g_display_latest.seq = newest->seq;
}

} // namespace

constexpr size_t kFramesAhead = 3;
std::deque<SDL_GPUFence*> g_frame_fences; // presented frames' composition, oldest first

bool queue_display(const DisplayCompose& c, const uint64_t* priv, bool hold, bool interp)
{
    ps2::HostAllocScope host_alloc;
    Timed timed_(5);
    if (!g_display_pipe) {
        return false;
    }
    {
        // At most kFramesAhead displayed frames' work ahead of the GPU. A presented frame isn't
        // downloaded, so nothing else waits for it: a GPU slower than the game (a high scale on a
        // modest one) had frames pile up without end, each holding what it uses (its uploads' buffers,
        // the textures released meanwhile), and the process grew by gigabytes on a quiet screen.
        std::unique_lock<std::recursive_mutex> lk(g_record_m); // (fence waits too: SDL cleans up from the waiting thread)
        while (!g_frame_fences.empty() && SDL_QueryGPUFence(g_dev, g_frame_fences.front())) {
            SDL_ReleaseGPUFence(g_dev, g_frame_fences.front());
            g_frame_fences.pop_front();
        }
        while (g_frame_fences.size() >= kFramesAhead) {
            SDL_GPUFence* f = g_frame_fences.front();
            SDL_WaitForGPUFences(g_dev, true, &f, 1);
            SDL_ReleaseGPUFence(g_dev, f);
            g_frame_fences.pop_front();
            g_frame_waits++;
        }
    }
    const int sc = g_scale;
    Target* ts[2] = {};
    for (int k = 0; k < 2; k++) {
        if (!c.on[k]) {
            continue;
        }
        const DisplayRegion& r = c.region[k];
        auto it = g_targets.find(r.bp | (static_cast<uint64_t>(r.bw) << 32));
        static const bool log = std::getenv("IMOQ_REPLAY_LOG") != nullptr;
        if (log) {
            static int n;
            if (n++ % 20 == 0) {
                ps2_log("[gpu] display reads %05x/%u%s", r.bp, r.bw, it == g_targets.end() ? " (no target)" : "");
            }
        }
        if (it == g_targets.end() || !it->second->tex || it->second->rows == 0 || r.x + r.w > it->second->w || r.y + r.h > it->second->h || r.w <= 0 || r.h <= 0) {
            return false;
        }
        ensure(it->second.get(), r.y, r.y + r.h - 1);
        it->second->last_frame = g_frame; // (shown: kept, drawn into or not)
        ts[k] = it->second.get();
    }
    int w = c.w * sc, h = c.h * sc;
    if (c.half) {
        h /= 2;
    }
    if ((!ts[0] && !ts[1]) || w <= 0 || h <= 0 || w > 2048 * sc || h > 2048 * sc) {
        return false;
    }
    collect_display(false);
    // A slot the host doesn't hold and no download is pending on, the oldest (one with a pending
    // download waited for otherwise).
    DisplaySlot* slot = nullptr;
    for (int pass = 0; pass < 2 && !slot; pass++) {
        if (pass == 1) {
            collect_display(true);
        }
        std::lock_guard<std::mutex> lk(g_display_m);
        for (DisplaySlot& s : g_slots) {
            if (!slot_busy(static_cast<int>(&s - g_slots)) && !s.fence && (!slot || s.seq < slot->seq)) {
                slot = &s;
            }
        }
    }
    if (!slot) {
        return false;
    }
    flush();
    if (!slot->tex || slot->tw != w || slot->th != h) {
        if (slot->tex) {
            SDL_ReleaseGPUTexture(g_dev, slot->tex);
        }
        slot->tex = make_texture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        slot->tw = w;
        slot->th = h;
        if (!slot->tex) {
            return false;
        }
    }
    bool download = !g_presenting.load(std::memory_order_relaxed);
    uint32_t bytes = static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 4;
    if (download && slot->size < bytes) {
        if (slot->buf) {
            SDL_ReleaseGPUTransferBuffer(g_dev, slot->buf);
        }
        SDL_GPUTransferBufferCreateInfo ti {};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        ti.size = bytes;
        slot->buf = SDL_CreateGPUTransferBuffer(g_dev, &ti);
        slot->size = slot->buf ? bytes : 0;
    }
    download = download && slot->buf; // (none made: drawn, not read back)
    std::unique_lock<std::recursive_mutex> rec(g_record_m);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    {
        SDL_GPUColorTargetInfo ct {};
        ct.texture = slot->tex;
        ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_GPUViewport vp { 0, 0, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f };
        SDL_SetGPUViewport(rp, &vp);
        SDL_BindGPUGraphicsPipeline(rp, g_display_pipe);
        SDL_GPUTextureSamplerBinding sb[2] = { { ts[0] ? ts[0]->tex : g_dummy_tex.tex, g_sampler }, { ts[1] ? ts[1]->tex : g_dummy_tex.tex, g_sampler } };
        SDL_BindGPUFragmentSamplers(rp, 0, sb, 2);
        const DisplayRegion& r1 = c.region[0];
        const DisplayRegion& r2 = c.region[1];
        int flags = (ts[0] ? 1 : 0) | (ts[1] ? 2 : 0) | (c.slbg ? 4 : 0) | (c.mmod ? 8 : 0) | (ts[0] && r1.psm == 1 ? 16 : 0) | (ts[1] && r2.psm == 1 ? 32 : 0);
        int32_t u[20] = {
            flags, c.alp, static_cast<int32_t>(c.bg & 0xffffff), 0,
            r1.x * sc, r1.y * sc, c.ox[0] * sc, c.oy[0] * sc,
            r1.w * sc, r1.h * sc, c.c1_dx * sc, c.c1_dy * sc,
            r2.x * sc, r2.y * sc, c.ox[1] * sc, c.oy[1] * sc,
            r2.w * sc, r2.h * sc, c.c1_w * sc, c.c1_h * sc,
        };
        SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof u);
        SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
        SDL_EndGPURenderPass(rp);
        g_passes++;
    }
    if (download) {
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion src {};
        src.texture = slot->tex;
        src.w = static_cast<Uint32>(w);
        src.h = static_cast<Uint32>(h);
        src.d = 1;
        SDL_GPUTextureTransferInfo dst {};
        dst.transfer_buffer = slot->buf;
        dst.pixels_per_row = static_cast<Uint32>(w);
        dst.rows_per_layer = static_cast<Uint32>(h);
        SDL_DownloadFromGPUTexture(cp, &src, &dst);
        SDL_EndGPUCopyPass(cp);
        g_down_bytes += bytes;
        slot->fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    }
    else if (SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd)) {
        g_frame_fences.push_back(f); // (its frame's work done when this is: one queue, in order)
    }
    {
        std::lock_guard<std::mutex> lk(g_display_m);
        slot->w = w;
        slot->h = h;
        std::memcpy(slot->priv, priv, sizeof(slot->priv));
        slot->seq = ++g_display_seq;
        slot->interp = interp; // (present_push sets it too; a download keeps it for IMOQ_INTERP_DUMP)
        if (!download) {
            if (hold) {
                g_held_slot = static_cast<int>(slot - g_slots);
            }
            else {
                present_push(static_cast<int>(slot - g_slots), false, interp, g_show_at);
            }
        }
    }
    frame_done();
    return true;
}

void set_interp_dump(bool on)
{
    g_interp_dump_on = on;
}

void replay_begin()
{
    if (!g_active) {
        return;
    }
    emit_batch();
    std::memcpy(g_pages_saved.gen, g_page_gen, sizeof g_page_gen);
    std::memcpy(g_pages_saved.mem_gen, g_page_mem_gen, sizeof g_page_mem_gen);
    std::memcpy(g_pages_saved.owner, g_page_owner, sizeof g_page_owner);
    std::memcpy(g_pages_saved.depth, g_page_depth, sizeof g_page_depth);
    std::memcpy(g_pages_saved.shared, g_page_shared, sizeof g_page_shared);
    std::memcpy(g_pages_saved.mixed, g_page_mixed, sizeof g_page_mixed);
    g_target_saves.clear();
    g_depth_saves.clear();
    g_replay = true;
}

void replay_end()
{
    if (!g_replay) {
        return;
    }
    g_replay = false;
    emit_batch();
    static const bool log = std::getenv("IMOQ_REPLAY_LOG") != nullptr; // (debugging: what each replay put back)
    if (log) {
        std::string line;
        for (auto& [t, sv] : g_target_saves) {
            char b[64];
            std::snprintf(b, sizeof b, " %05x/%u%s", t->bp, t->bw, sv.backup ? "" : "(no backup)");
            line += b;
        }
        ps2_log("[gpu] replay put back %zu targets:%s; %zu depth targets", g_target_saves.size(), line.c_str(), g_depth_saves.size());
    }
    for (auto& [t, sv] : g_target_saves) {
        if (sv.backup) {
            queue_copy(sv.backup, t->tex, t->w * g_scale, t->h * g_scale);
        }
        t->psm = sv.psm;
        t->rows = sv.rows;
        t->seen = std::move(sv.seen);
        t->version++; // (past every version the replay made: no snapshot taken during it is current)
    }
    for (auto& [d, sv] : g_depth_saves) {
        if (sv.backup) {
            queue_copy(sv.backup, d->tex, d->w * g_scale, kTargetHeight * g_scale);
        }
        d->rows = sv.rows;
        d->stale = sv.stale;
        d->loaded = sv.loaded;
    }
    std::memcpy(g_page_gen, g_pages_saved.gen, sizeof g_page_gen);
    std::memcpy(g_page_mem_gen, g_pages_saved.mem_gen, sizeof g_page_mem_gen);
    std::memcpy(g_page_owner, g_pages_saved.owner, sizeof g_page_owner);
    std::memcpy(g_page_depth, g_pages_saved.depth, sizeof g_page_depth);
    std::memcpy(g_page_shared, g_pages_saved.shared, sizeof g_page_shared);
    std::memcpy(g_page_mixed, g_pages_saved.mixed, sizeof g_page_mixed);
    g_target_saves.clear();
    g_depth_saves.clear();
}

bool latest_display(DisplayFrame& out)
{
    std::lock_guard<std::mutex> lk(g_display_m);
    if (!g_display_latest.seq) {
        return false;
    }
    if (out.seq != g_display_latest.seq) {
        out = g_display_latest;
    }
    return true;
}

bool wait_display(DisplayFrame& out)
{
    collect_display(true);
    return latest_display(out);
}

void set_presenting(bool on)
{
    g_presenting = on;
}

std::recursive_mutex& record_lock()
{
    return g_record_m;
}

bool draw_ambient(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* src, SDL_GPUTexture* target, int fmt_int, int w, int h, float bright)
{
    SDL_GPUTextureFormat fmt = static_cast<SDL_GPUTextureFormat>(fmt_int);
    static SDL_GPUGraphicsPipeline* pipe;
    static SDL_GPUTextureFormat pipe_fmt = SDL_GPU_TEXTUREFORMAT_INVALID;
    static SDL_GPUSampler* linear;
    if (!g_dev || !src || !target || w <= 0 || h <= 0) {
        return false;
    }
    if (!pipe || pipe_fmt != fmt) {
        if (pipe) {
            SDL_ReleaseGPUGraphicsPipeline(g_dev, pipe);
            pipe = nullptr;
        }
        SDL_GPUShaderCreateInfo ci {};
        ci.entrypoint = "main";
        ci.format = SDL_GPU_SHADERFORMAT_SPIRV;
        ci.code = kFullscreen_vert;
        ci.code_size = sizeof kFullscreen_vert;
        ci.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        SDL_GPUShader* vs = SDL_CreateGPUShader(g_dev, &ci);
        ci.code = kAmbient_frag;
        ci.code_size = sizeof kAmbient_frag;
        ci.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        ci.num_samplers = 1;
        ci.num_uniform_buffers = 1;
        SDL_GPUShader* fs = SDL_CreateGPUShader(g_dev, &ci);
        if (vs && fs) {
            SDL_GPUColorTargetDescription ctd {};
            ctd.format = fmt;
            SDL_GPUGraphicsPipelineCreateInfo pi {};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            pipe = SDL_CreateGPUGraphicsPipeline(g_dev, &pi);
            pipe_fmt = fmt;
        }
        if (vs) {
            SDL_ReleaseGPUShader(g_dev, vs);
        }
        if (fs) {
            SDL_ReleaseGPUShader(g_dev, fs);
        }
        if (!pipe) {
            static bool said;
            if (!said) {
                said = true;
                ps2_log("[gpu] the ambient background's pipeline: %s (black bars instead)", SDL_GetError());
            }
            return false;
        }
    }
    if (!linear) {
        SDL_GPUSamplerCreateInfo si {};
        si.min_filter = SDL_GPU_FILTER_LINEAR;
        si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        si.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        linear = SDL_CreateGPUSampler(g_dev, &si);
        if (!linear) {
            return false;
        }
    }
    SDL_GPUColorTargetInfo ct {};
    ct.texture = target;
    ct.load_op = SDL_GPU_LOADOP_CLEAR;
    ct.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(rp, pipe);
    SDL_GPUTextureSamplerBinding sb { src, linear };
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    float p[4] = { static_cast<float>(w), static_cast<float>(h), bright, 0.0f };
    SDL_PushGPUFragmentUniformData(cmd, 0, p, sizeof p);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    return true;
}

bool acquire_display(DisplayImage& out)
{
    std::lock_guard<std::mutex> lk(g_display_m);
    // The newest frame that's due: those before it are past (shown or not).
    int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    while (g_present.size() > 1 && g_slots[g_present[1]].show_at <= now) {
        g_present.pop_front();
    }
    if (g_present.empty()) {
        return false;
    }
    int i = g_present.front();
    DisplaySlot& s = g_slots[i];
    if (s.show_at > now && !s.shown) {
        return false; // (not due yet: what's on screen stays)
    }
    s.held = true;
    s.shown = true;
    out = { s.tex, s.w, s.h, s.seq, i };
    return true;
}

void set_show_time(int64_t ns)
{
    g_show_at = ns;
}

void set_display_rate(float hz)
{
    g_display_hz = hz;
}

float display_rate()
{
    static const float forced = std::getenv("IMOQ_DISPLAY_HZ") ? static_cast<float>(std::atof(std::getenv("IMOQ_DISPLAY_HZ"))) : 0.0f; // (testing)
    return forced > 1.0f ? forced : g_display_hz.load();
}

void publish_display()
{
    std::lock_guard<std::mutex> lk(g_display_m);
    if (g_held_slot >= 0) {
        present_push(g_held_slot, true, false, g_show_at);
        g_held_slot = -1;
    }
}

bool presenting()
{
    return g_presenting.load(std::memory_order_relaxed);
}

bool display_behind()
{
    std::lock_guard<std::mutex> lk(g_display_m);
    for (int k : g_present) {
        if (!g_slots[k].shown && !g_slots[k].interp) {
            return true;
        }
    }
    return false;
}

void release_display(const DisplayImage& img)
{
    if (img.slot < 0) {
        return;
    }
    std::lock_guard<std::mutex> lk(g_display_m);
    g_slots[img.slot].held = false;
}

bool samples_target(const State& s)
{
    Timed timed_(4);
    static const bool off = std::getenv("IMOQ_GPU_NO_SNAPSHOTS") != nullptr; // (comparisons)
    bool tex32 = s.tpsm == 0 || s.tpsm == 1 || s.tpsm == 0x30 || s.tpsm == 0x31;
    if (!s.tme || !tex32 || off) {
        return false;
    }
    ps2::HostAllocScope host_alloc;
    int w = 1 << s.tw, h = 1 << s.th;
    auto it = g_targets.find(s.tbp | (static_cast<uint64_t>(s.tbw) << 32));
    Target* t = it != g_targets.end() ? it->second.get() : nullptr;
    bool from_gpu = t && t->tex && h <= t->rows && w <= t->w && same_pages(t->psm, s.tpsm);
    if (!from_gpu) {
        uint32_t bw = std::max(s.tbw, 1u);
        for (uint32_t r = 0; r < static_cast<uint32_t>(h + 31) / 32 && !from_gpu; r++) {
            for (uint32_t c = 0; c < std::min(bw, static_cast<uint32_t>(w + 63) / 64) && !from_gpu; c++) {
                uint32_t pg = (s.tbp / 32 + r * bw + c) % kGsPages;
                from_gpu = g_page_mem_gen[pg] != g_page_gen[pg];
            }
        }
    }
    if (!from_gpu) {
        return false;
    }
    if (!t) {
        t = target(s.tbp, s.tbw, s.tpsm == 1 ? 0 : s.tpsm);
    }
    if (!t->tex || w > t->w || !same_pages(t->psm, s.tpsm)) {
        return false;
    }
    ensure(t, 0, h - 1);
    return true;
}

void set_fill(FillFn fn)
{
    g_fill = fn;
}

void set_store(StoreFn fn)
{
    g_store = fn;
}

bool raster_off()
{
    return g_raster_off;
}

bool stats(Stats& out)
{
    if (!g_active) {
        return false;
    }
    out.driver = g_driver;
    out.raster_off = g_raster_off;
    out.prims = g_prims;
    out.flushes = g_flushes;
    out.tex_uploads = g_tex_uploads;
    out.pages_from_memory = g_target_loads + g_depth_loads;
    out.pages_copied = g_page_copies;
    out.pages_read_back = g_pages_synced;
    out.conversions = g_page_converts + g_depth_converts;
    out.snapshots = g_snapshots;
    out.read_frame_ns = g_time_ns[5];
    return true;
}

bool memory_stale(uint32_t page)
{
    page %= kGsPages;
    return g_page_mem_gen[page] != g_page_gen[page];
}

void sync_memory(const std::vector<uint32_t>& pages)
{
    ps2::HostAllocScope host_alloc;
    sync_pages(pages, "a read from memory (gs.cpp)");
}

int page_patch(uint32_t page)
{
    page %= kGsPages;
    Target* t = g_page_owner[page];
    auto is32 = [](uint32_t p) { return p == 0 || p == 1 || p == 0x30 || p == 0x31; };
    if (!t || !t->tex || !is32(t->psm) || (!g_page_mixed[page] && !page_current(*t, page))) {
        return 0;
    }
    int r = g_page_mixed[page] ? 2 : 1;
    g_page_mixed[page] = true;
    g_page_gen[page]++; // (the target lacks the upload: not current; memory lacks the rest)
    depths_written(page, page + 1, nullptr);
    g_pages_patched++;
    return r;
}

// count primitives of one type with the same state (triangles: count x 3 vertices; any other
// type one): the target's pages, the depth target, the texture and the passes worked out once,
// the vertices batched together.
void prims(const State& s, int type, const Vtx* v, size_t count)
{
    Timed timed_(0);
    ps2::HostAllocScope host_alloc;
    if (type < 3) {
        count = 1;
    }
    g_prims += count;
    if (s.date) {
        say_once(0, "destination alpha test (DATE)");
    }
    if (s.scanmsk >= 2) {
        say_once(1, "SCANMSK");
    }
    Target* t = target(s.fbp, s.fbw, s.fpsm);
    if (!t->tex) {
        return;
    }
    // A frame buffer it samples, as it stands before this primitive draws (gs.cpp asked
    // samples_target already, which made it current), and before its vertices are queued.
    Target* src = s.tme && !s.texels && !s.tex_key ? sampled_target(s) : nullptr;
    Texture* snap_tex = src ? snapshot(src, 1 << s.tw, 1 << s.th) : nullptr;
    {
        // The rows this primitive can write (its bounds in the scissor): brought up to date, then
        // its own (other targets take those pages from it; depth targets over them reload).
        size_t nv = (type == 6 || type == 1 || type == 2 ? 2 : type == 0 ? 1 : 3) * count;
        int by0 = px16(v[0].y), by1 = by0;
        for (size_t i = 1; i < nv; i++) {
            by0 = std::min(by0, px16(v[i].y));
            by1 = std::max(by1, px16(v[i].y));
        }
        int y0 = std::max({ by0, s.scy0, 0 }), y1 = std::min({ by1 + 1, s.scy1, t->h - 1 });
        if (y0 <= y1) {
            for (size_t k = 0; k < count; k++) {
                overwritten(t, s, type, v + k * 3); // pages it replaces whole needn't be brought up to date
            }
            ensure(t, y0, y1); // (what it draws over, and blends with)
            t->rows = std::max(t->rows, y1 + 1);
            target_wrote(t, y0, y1);
            uint32_t pf, pe;
            target_pages(*t, y0, y1, pf, pe);
            depths_written(pf, pe, nullptr);
        }
    }
    t->version++; // (after choosing the snapshot: what it samples is from before this primitive)
    // A depth target only when Z matters: a test other than ALWAYS, or Z written.
    bool needs_depth = s.zte && (s.ztst != 1 || !s.zmsk);
    Depth* d = needs_depth ? depth(s.zbp, s.fbw, s.zpsm) : nullptr;
    if (d) {
        size_t nv = (type == 6 || type == 1 || type == 2 ? 2 : type == 0 ? 1 : 3) * count;
        int by0 = px16(v[0].y), by1 = by0;
        for (size_t i = 1; i < nv; i++) {
            by0 = std::min(by0, px16(v[i].y));
            by1 = std::max(by1, px16(v[i].y));
        }
        int y0 = std::max({ by0, s.scy0, 0 }), y1 = std::min({ by1 + 1, s.scy1, kTargetHeight - 1 });
        if (y0 <= y1) {
            d->rows = std::max(d->rows, y1 + 1);
            if (!s.zmsk) { // its Z writes: targets over that memory reload
                uint32_t ph = page_rows(s.zpsm), bw = std::max(s.fbw, 1u);
                depth_wrote(d, s.zbp / 32 + static_cast<uint32_t>(y0) / ph * bw, s.zbp / 32 + (static_cast<uint32_t>(y1) / ph + 1) * bw);
            }
        }
    }
    double zscale = z_scale(s.zpsm);
    // The triangles (a sprite: two, its color, Z and fog from the second vertex; a line or a
    // point: approximated by a one-pixel quad).
    uint32_t first = static_cast<uint32_t>(g_verts.size());
    if (type == 6) {
        const Vtx& a = v[0];
        const Vtx& b = v[1];
        Vtx c00 = b, c10 = b, c01 = b, c11 = b;
        c00.x = a.x;
        c00.y = a.y;
        c00.u = a.u;
        c00.v = a.v;
        c00.s = a.s;
        c00.t = a.t;
        c10.y = a.y;
        c10.v = a.v;
        c10.t = a.t;
        c01.x = a.x;
        c01.u = a.u;
        c01.s = a.s;
        const Vtx* quad[6] = { &c00, &c10, &c01, &c10, &c11, &c01 };
        for (const Vtx* q : quad) {
            g_verts.push_back(vertex(s, *q, b, static_cast<float>(zscale)));
        }
    }
    else if (type >= 3) {
        for (size_t k = 0; k < count; k++) {
            const Vtx* tv = v + k * 3;
            for (int i = 0; i < 3; i++) {
                g_verts.push_back(vertex(s, tv[i], s.iip ? tv[i] : tv[2], static_cast<float>(zscale)));
            }
        }
    }
    else {
        say_once(6, "points and lines (one-pixel quads)");
        const Vtx& a = v[0];
        const Vtx& b = type == 0 ? v[0] : v[1];
        Vtx q[4] = { a, a, b, b };
        bool horiz = std::abs(b.x - a.x) >= std::abs(b.y - a.y);
        if (horiz) {
            q[1].y += 16;
            q[3].y += 16;
        }
        else {
            q[1].x += 16;
            q[3].x += 16;
        }
        if (type == 0) {
            q[2].x += 16;
            q[3].x += 16;
            q[3].y += 16;
            q[1].x = a.x;
            q[1].y = a.y + 16;
        }
        const int idx[6] = { 0, 1, 2, 1, 3, 2 };
        for (int i : idx) {
            g_verts.push_back(vertex(s, q[i], b, static_cast<float>(zscale)));
        }
    }
    uint32_t nverts = static_cast<uint32_t>(g_verts.size()) - first;

    Texture* tex = nullptr;
    DrawUniforms u {};
    u.tex[0] = 1 << s.tw;
    u.tex[1] = 1 << s.th;
    u.tex[2] = static_cast<int32_t>(s.tfx);
    u.tex[3] = (s.tme ? 1 : 0) | (s.tcc ? 2 : 0) | (s.fst ? 4 : 0) | (s.fge ? 8 : 0) | (s.bilinear ? 16 : 0) | (s.iip && type != 6 ? 32 : 0);
    if (src) {
        tex = snap_tex;
        u.fogcol[3] = static_cast<float>(g_scale); // (a render target: sampled at the scale)
        if (s.tpsm == 1 || s.tpsm == 0x31) { // 24-bit: the alpha from TEXA
            u.outp[3] = 1 | static_cast<int32_t>((s.texa & 0xff) << 8) | static_cast<int32_t>(((s.texa >> 15) & 1) << 16);
        }
    }
    else if (s.tme && s.tex_key && !s.texels) {
        auto it = g_textures.find(g_tex_names[s.tex_key]);
        tex = it->second.get(); // has_texture() said so
        tex->last_frame = g_frame;
    }
    else if (s.tme && s.texels) {
        uint64_t hash = 0;
        bool hires = s.hires && s.hires->size() == static_cast<size_t>(1 << s.tw) * (1 << s.th) * s.hires_scale * s.hires_scale;
        tex = hires ? replacement_texture(s, &hash) : texture(s.texels, 1 << s.tw, 1 << s.th, &hash);
        if (s.tex_key) {
            g_tex_names[s.tex_key] = hash;
        }
    }
    else if (s.tme) {
        u.tex[3] &= ~1;
    }
    if (tex && !src && tex->scale > 1) {
        u.fogcol[3] = static_cast<float>(tex->scale); // (a texture pack's: sampled at its scale)
        u.tex[3] |= std::min(tex->levels, 15) << 8;  // (and its mipmaps)
    }
    u.wrap[0] = static_cast<int32_t>(s.wms);
    u.wrap[1] = static_cast<int32_t>(s.wmt);
    u.wrap[2] = static_cast<int32_t>(s.minu | (s.maxu << 16));
    u.wrap[3] = static_cast<int32_t>(s.minv | (s.maxv << 16));
    u.fogcol[0] = static_cast<float>(s.fogcol & 0xff);
    u.fogcol[1] = static_cast<float>((s.fogcol >> 8) & 0xff);
    u.fogcol[2] = static_cast<float>((s.fogcol >> 16) & 0xff);
    u.outp[1] = static_cast<int32_t>(s.a_fix);
    u.outp[2] = s.fba ? 1 : 0;

    // Write masks: FBMSK's whole bytes; a partial byte keeps the channel.
    uint32_t mask = 0;
    for (int c = 0; c < 4; c++) {
        uint32_t m = (s.fbmsk >> (8 * c)) & 0xff;
        if (m != 0xff) {
            mask |= 1u << c;
        }
        if (m != 0 && m != 0xff) {
            say_once(3, "a partial FBMSK byte");
        }
    }
    uint32_t ztest = !s.zte ? 0 : s.ztst == 0 ? 4 : s.ztst;
    bool zwrite = s.zte && !s.zmsk;
    // The scissor, inside the target (Vulkan wants it there).
    int sx0 = std::clamp(s.scx0, 0, t->w), sy0 = std::clamp(s.scy0, 0, t->h);
    int sx1 = std::clamp(s.scx1 + 1, 0, t->w), sy1 = std::clamp(s.scy1 + 1, 0, t->h);
    if (sx1 <= sx0 || sy1 <= sy0) {
        g_verts.resize(first);
        return;
    }
    SDL_Rect sc { sx0 * g_scale, sy0 * g_scale, (sx1 - sx0) * g_scale, (sy1 - sy0) * g_scale };

    // The alpha test: the passing pixels as drawn, the failing ones per AFAIL (KEEP: none).
    bool testing = s.ate && s.atst != 1;
    struct Pass {
        int which; // 0 all, 1 passing, 2 failing
        uint32_t mask;
        bool zwrite;
    } passes[2];
    int npass = 0;
    if (!testing) {
        passes[npass++] = { 0, mask, zwrite };
    }
    else {
        passes[npass++] = { 1, mask, zwrite };
        if (s.afail == 1) {
            passes[npass++] = { 2, mask, false };
        }
        else if (s.afail == 2) {
            passes[npass++] = { 2, 0, zwrite };
        }
        else if (s.afail == 3) {
            passes[npass++] = { 2, mask & 7, false };
        }
    }
    bool blending = s.abe && !s.pabe;
    if (s.abe && s.pabe) {
        say_once(2, "PABE (blending per pixel's alpha MSB)");
        blending = true;
    }
    uint32_t bmode = blending ? blend_mode(s.a_a, s.a_b, s.a_d) : B_OFF;
    bool dst_alpha = blending && s.a_c == 1;
    if (dst_alpha) {
        say_once(4, "a blend by the destination alpha");
    }
    PassDraw out[4];
    int nout = 0;
    for (int p = 0; p < npass; p++) {
        Pass& ps = passes[p];
        u.test[0] = testing ? 1 : 0;
        u.test[1] = static_cast<int32_t>(s.atst);
        u.test[2] = static_cast<int32_t>(s.aref);
        u.test[3] = ps.which;
        if (bmode == B_OFF) {
            u.outp[0] = 0;
            out[nout++] = PassDraw { pipe_key(B_OFF, ps.mask, ztest, ps.zwrite, d != nullptr, false), u };
            continue;
        }
        // Blending: the color with the factor as its alpha, the stored alpha in its own pass
        // (first, unless the factor is the destination's alpha), depth written once.
        DrawUniforms ua = u;
        ua.outp[0] = 0;
        DrawUniforms uc = u;
        uc.outp[0] = s.a_c == 2 ? 2 : 1;
        uint32_t cmask = ps.mask & 7, amask = ps.mask & 8;
        if (!dst_alpha) {
            if (amask) {
                out[nout++] = PassDraw { pipe_key(B_OFF, amask, ztest, false, d != nullptr, false), ua };
            }
            out[nout++] = PassDraw { pipe_key(bmode, cmask, ztest, ps.zwrite, d != nullptr, false), uc };
        }
        else {
            out[nout++] = PassDraw { pipe_key(bmode, cmask, ztest, ps.zwrite, d != nullptr, true), uc };
            if (amask) {
                out[nout++] = PassDraw { pipe_key(B_OFF, amask, ps.zwrite ? 2 : ztest, false, d != nullptr, false), ua };
            }
        }
    }
    batch_add(t, d, tex, sc, out, nout, first, nverts);
}

void prim(const State& s, int type, const Vtx* v)
{
    prims(s, type, v, 1);
}

void triangles(const State& s, const Vtx* v, size_t n)
{
    if (n) {
        prims(s, 3, v, n);
    }
}

void vram_written(uint32_t first_page, uint32_t last_page)
{
    memory_written(first_page, last_page + 1);
}

bool read_frame(uint32_t bp, uint32_t bw, int w, int h, std::vector<uint32_t>& out)
{
    Timed timed_(5);
    ps2::HostAllocScope host_alloc;
    auto it = g_targets.find(bp | (static_cast<uint64_t>(bw) << 32));
    if (it == g_targets.end() || !it->second->tex || it->second->rows == 0) {
        flush();
        return false;
    }
    ensure(it->second.get(), 0, h - 1);
    it->second->last_frame = g_frame;
    flush();
    download(*it->second, w, h, out);
    frame_done();
    return true;
}

void dump_stats()
{
    if (g_active) {
        ps2_log("[gpu] time (ms): prim %.0f (ensure %.0f, flush %.0f, read back %.0f), samples_target %.0f, read_frame %.0f, over %llu frames", g_time_ns[0] / 1e6, g_time_ns[1] / 1e6,
            g_time_ns[2] / 1e6, g_time_ns[3] / 1e6, g_time_ns[4] / 1e6, g_time_ns[5] / 1e6, static_cast<unsigned long long>(g_frame));
    }
    for (auto& [k, c] : g_snap_checks) {
        ps2_log("[gpu] snapshots of %s: %llu checked, %llu differ", k.c_str(), static_cast<unsigned long long>(c[0]), static_cast<unsigned long long>(c[1]));
    }
    if (!g_active) {
        return;
    }
    ps2_log("[gpu] targets' own pages an upload wrote part of, kept: %llu", static_cast<unsigned long long>(g_mixed_kept));
    for (const auto& [k, n] : g_sync_reasons) {
        ps2_log("[gpu] pages read back into memory for %s: %llu", k.c_str(), static_cast<unsigned long long>(n));
    }
    ps2_log("[gpu] %llu primitives, %llu flushes, %llu texture uploads (%zu kept), %llu target pages from memory, %llu from other targets, %llu overwritten, %llu patched, %llu pages read back into memory, %llu converted from Z, %llu depth loads, %llu depth conversions, %llu target snapshots, %zu pipelines",
        static_cast<unsigned long long>(g_prims), static_cast<unsigned long long>(g_flushes), static_cast<unsigned long long>(g_tex_uploads), g_textures.size(),
        static_cast<unsigned long long>(g_target_loads), static_cast<unsigned long long>(g_page_copies), static_cast<unsigned long long>(g_pages_overwritten), static_cast<unsigned long long>(g_pages_patched), static_cast<unsigned long long>(g_pages_synced), static_cast<unsigned long long>(g_page_converts), static_cast<unsigned long long>(g_depth_loads), static_cast<unsigned long long>(g_depth_converts), static_cast<unsigned long long>(g_snapshots), g_pipes.size());
    double f = g_frame ? static_cast<double>(g_frame) : 1.0;
    ps2_log("[gpu] work per frame: %.0f render passes, %.0f draw calls, %.0f kpx copied, %.0f kpx converted, %.0f kpx rasterized at 1x%s, %.2f MB uploaded, %.2f MB downloaded (%dx)",
        g_passes / f, g_draw_calls / f, g_copy_px / f / 1000, g_conv_px / f / 1000, g_fill_px / f / 1000, std::getenv("IMOQ_GPU_WORK") ? "" : " (IMOQ_GPU_WORK unset)",
        g_up_bytes / f / 1e6, g_down_bytes / f / 1e6, g_scale);
}

} // namespace gs::gpu

#endif
