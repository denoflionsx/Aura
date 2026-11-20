// The GPU renderer (gs_gpu.h). Shaders: port/ps2/shaders/gs.vert, gs.frag.
#include "ps2/gs_gpu.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstdlib>
#include <cstring>

#ifndef IMOQ_GPU

namespace gs::gpu {
bool init()
{
    if (const char* e = std::getenv("IMOQ_GS_BACKEND"); e && std::strcmp(e, "gpu") == 0) {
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
void prim(const State&, int, const Vtx*)
{
}
bool has_texture(uint64_t)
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
#include <map>
#include <memory>
#include <unordered_map>

#include "gs_frag.h"
#include "gs_vert.h"

namespace gs::gpu {

namespace {

constexpr int kTargetHeight = 1024; // render targets' rows (the GS addresses up to 2048)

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

struct Target {
    SDL_GPUTexture* tex = nullptr;
    uint32_t bp = 0, bw = 0, psm = 0;
    int w = 0, h = kTargetHeight;
    int rows = 0;      // rows drawn so far (the scissor's), for which pages it covers
    bool stale = true; // to be loaded from GS memory before it's drawn
};

struct Depth {
    SDL_GPUTexture* tex = nullptr;
    bool fresh = true; // cleared on its first pass
};

struct Texture {
    SDL_GPUTexture* tex = nullptr;
    int w = 0, h = 0;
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
};

struct Upload {
    Texture* tex;
    std::vector<uint32_t> data;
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
bool g_active;
FillFn g_fill;
SDL_GPUShader* g_vs;
SDL_GPUShader* g_fs;
SDL_GPUSampler* g_sampler;
Texture g_dummy_tex;
std::map<uint64_t, std::unique_ptr<Target>> g_targets; // by bp | bw << 32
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
SDL_GPUTransferBuffer* g_down;
uint32_t g_down_size;
uint64_t g_frame;
// Counters.
uint64_t g_prims, g_flushes, g_tex_uploads, g_target_loads;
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

SDL_GPUTexture* make_texture(int w, int h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage)
{
    SDL_GPUTextureCreateInfo ti {};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = fmt;
    ti.usage = usage;
    ti.width = static_cast<Uint32>(w);
    ti.height = static_cast<Uint32>(h);
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* t = SDL_CreateGPUTexture(g_dev, &ti);
    if (!t) {
        ps2_log("[gpu] texture %dx%d: %s", w, h, SDL_GetError());
    }
    return t;
}

void ensure_upload(uint32_t bytes)
{
    if (g_up_size >= bytes) {
        return;
    }
    if (g_up) {
        SDL_ReleaseGPUTransferBuffer(g_dev, g_up);
    }
    g_up_size = std::max(bytes, g_up_size * 2);
    SDL_GPUTransferBufferCreateInfo ti {};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = g_up_size;
    g_up = SDL_CreateGPUTransferBuffer(g_dev, &ti);
}

// Uploads `w` x `h` A8B8G8R8 pixels into a texture now (its own command buffer, in order).
void upload_now(SDL_GPUTexture* tex, const uint32_t* px, int w, int h)
{
    uint32_t bytes = static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 4;
    ensure_upload(bytes);
    void* p = SDL_MapGPUTransferBuffer(g_dev, g_up, true);
    std::memcpy(p, px, bytes);
    SDL_UnmapGPUTransferBuffer(g_dev, g_up);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src {};
    src.transfer_buffer = g_up;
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
}

void flush();

Target* target(uint32_t bp, uint32_t bw, uint32_t psm)
{
    uint64_t key = bp | (static_cast<uint64_t>(bw) << 32);
    std::unique_ptr<Target>& t = g_targets[key];
    if (!t) {
        t = std::make_unique<Target>();
        t->bp = bp;
        t->bw = bw;
        t->psm = psm;
        t->w = static_cast<int>(std::max(bw, 1u) * 64);
        t->tex = make_texture(t->w, t->h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }
    if (t->stale && t->tex && g_fill) {
        // From GS memory: what the CPU rasterizer and the transfers left there, after the
        // GPU's own queued drawing (which memory already holds).
        flush();
        std::vector<uint32_t> px(static_cast<size_t>(t->w) * t->h);
        g_fill(psm, bp, bw, t->w, t->h, px.data());
        upload_now(t->tex, px.data(), t->w, t->h);
        t->stale = false;
        g_target_loads++;
    }
    return t.get();
}

Depth* depth(uint32_t zbp, uint32_t bw)
{
    uint64_t key = zbp | (static_cast<uint64_t>(bw) << 32);
    std::unique_ptr<Depth>& d = g_depths[key];
    if (!d) {
        d = std::make_unique<Depth>();
        d->tex = make_texture(static_cast<int>(std::max(bw, 1u) * 64), kTargetHeight, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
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

// ---- drawing ----

GpuVertex vertex(const State& s, const Vtx& v, const Vtx& color_from, float zscale)
{
    GpuVertex o {};
    o.pos[0] = static_cast<float>(v.x) / 16.0f;
    o.pos[1] = static_cast<float>(v.y) / 16.0f;
    uint32_t zmax = s.zpsm == 0x30 ? 0xffffffffu : s.zpsm == 0x31 ? 0xffffffu : 0xffffu;
    o.pos[2] = static_cast<float>(static_cast<double>(std::min(v.z, zmax)) * zscale);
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

void flush()
{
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
    ensure_upload(vbytes + tbytes + 16);
    uint8_t* p = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(g_dev, g_up, true));
    std::memcpy(p, g_verts.data(), vbytes);
    uint32_t off = vbytes;
    for (const Upload& up : g_uploads) {
        std::memcpy(p + off, up.data.data(), up.data.size() * 4);
        off += static_cast<uint32_t>(up.data.size() * 4);
    }
    SDL_UnmapGPUTransferBuffer(g_dev, g_up);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    if (vbytes) {
        SDL_GPUTransferBufferLocation src { g_up, 0 };
        SDL_GPUBufferRegion dst { g_vbuf, 0, vbytes };
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
    }
    off = vbytes;
    for (const Upload& up : g_uploads) {
        SDL_GPUTextureTransferInfo src {};
        src.transfer_buffer = g_up;
        src.offset = off;
        src.pixels_per_row = static_cast<Uint32>(up.tex->w);
        src.rows_per_layer = static_cast<Uint32>(up.tex->h);
        SDL_GPUTextureRegion dst {};
        dst.texture = up.tex->tex;
        dst.w = static_cast<Uint32>(up.tex->w);
        dst.h = static_cast<Uint32>(up.tex->h);
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
        off += static_cast<uint32_t>(up.data.size() * 4);
    }
    SDL_EndGPUCopyPass(cp);

    size_t i = 0;
    while (i < g_draws.size()) {
        Target* t = g_draws[i].target;
        Depth* d = g_draws[i].depth;
        SDL_GPUColorTargetInfo ct {};
        ct.texture = t->tex;
        ct.load_op = SDL_GPU_LOADOP_LOAD;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo dt {};
        if (d) {
            dt.texture = d->tex;
            dt.load_op = d->fresh ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
            dt.clear_depth = 0.0f;
            dt.store_op = SDL_GPU_STOREOP_STORE;
            dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
            d->fresh = false;
        }
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, d ? &dt : nullptr);
        SDL_GPUViewport vp { 0, 0, static_cast<float>(t->w), static_cast<float>(t->h), 0.0f, 1.0f };
        SDL_SetGPUViewport(rp, &vp);
        SDL_GPUBufferBinding vbind { g_vbuf, 0 };
        SDL_BindGPUVertexBuffers(rp, 0, &vbind, 1);
        float size[4] = { static_cast<float>(t->w), static_cast<float>(t->h), 0, 0 };
        SDL_PushGPUVertexUniformData(cmd, 0, size, sizeof size);
        uint32_t bound = ~0u;
        for (; i < g_draws.size() && g_draws[i].target == t && g_draws[i].depth == d; i++) {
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
        }
        SDL_EndGPURenderPass(rp);
    }
    SDL_SubmitGPUCommandBuffer(cmd);
    g_draws.clear();
    g_verts.clear();
    g_uploads.clear();
}

} // namespace

bool init()
{
    const char* e = std::getenv("IMOQ_GS_BACKEND");
    if (!e || std::strcmp(e, "gpu") != 0) {
        return false;
    }
    ps2::HostAllocScope host_alloc;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        // Headless: SDL's offscreen video driver still gives a GPU device.
        if (!std::getenv("SDL_VIDEO_DRIVER")) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        }
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            ps2_log("[gpu] SDL video: %s", SDL_GetError());
            return false;
        }
    }
    g_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, std::getenv("IMOQ_GPU_DEBUG") != nullptr, nullptr);
    if (!g_dev) {
        ps2_log("[gpu] no GPU device: %s", SDL_GetError());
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
    ps2_log("[gpu] SDL_GPU renderer on %s (shadowing the CPU rasterizer)", SDL_GetGPUDeviceDriver(g_dev));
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

void set_fill(FillFn fn)
{
    g_fill = fn;
}

void prim(const State& s, int type, const Vtx* v)
{
    ps2::HostAllocScope host_alloc;
    g_prims++;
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
    t->rows = std::max(t->rows, std::min(s.scy1 + 1, t->h));
    Depth* d = s.zte ? depth(s.zbp, s.fbw) : nullptr;
    double zscale = s.zpsm == 0x30 ? 1.0 / 4294967296.0 : s.zpsm == 0x31 ? 1.0 / 16777216.0 : 1.0 / 65536.0;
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
        for (int i = 0; i < 3; i++) {
            g_verts.push_back(vertex(s, v[i], s.iip ? v[i] : v[2], static_cast<float>(zscale)));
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
    uint32_t count = static_cast<uint32_t>(g_verts.size()) - first;

    Texture* tex = nullptr;
    DrawUniforms u {};
    u.tex[0] = 1 << s.tw;
    u.tex[1] = 1 << s.th;
    u.tex[2] = static_cast<int32_t>(s.tfx);
    u.tex[3] = (s.tme ? 1 : 0) | (s.tcc ? 2 : 0) | (s.fst ? 4 : 0) | (s.fge ? 8 : 0) | (s.bilinear ? 16 : 0) | (s.iip && type != 6 ? 32 : 0);
    if (s.tme && s.tex_key && !s.texels) {
        auto it = g_textures.find(g_tex_names[s.tex_key]);
        tex = it->second.get(); // has_texture() said so
        tex->last_frame = g_frame;
    }
    else if (s.tme && s.texels) {
        uint64_t hash = 0;
        tex = texture(s.texels, 1 << s.tw, 1 << s.th, &hash);
        if (s.tex_key) {
            g_tex_names[s.tex_key] = hash;
        }
    }
    else if (s.tme) {
        u.tex[3] &= ~1;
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
    SDL_Rect sc { sx0, sy0, sx1 - sx0, sy1 - sy0 };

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
    batch_add(t, d, tex, sc, out, nout, first, count);
}

void vram_written(uint32_t first_page, uint32_t last_page)
{
    // A target's pages: its width in pages (64 pixels each) by the rows drawn (32 a page).
    for (auto& kv : g_targets) {
        Target& t = *kv.second;
        uint32_t p0 = t.bp / 32;
        uint32_t p1 = p0 + std::max(t.bw, 1u) * ((static_cast<uint32_t>(t.rows) + 31) / 32);
        if (first_page < p1 && last_page >= p0) {
            t.stale = true;
        }
    }
}

bool read_frame(uint32_t bp, uint32_t bw, int w, int h, std::vector<uint32_t>& out)
{
    ps2::HostAllocScope host_alloc;
    auto it = g_targets.find(bp | (static_cast<uint64_t>(bw) << 32));
    if (it == g_targets.end() || !it->second->tex || it->second->stale) {
        flush();
        return false;
    }
    Target& t = *it->second;
    flush();
    w = std::min(w, t.w);
    h = std::min(h, t.h);
    uint32_t bytes = static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 4;
    if (g_down_size < bytes) {
        if (g_down) {
            SDL_ReleaseGPUTransferBuffer(g_dev, g_down);
        }
        g_down_size = bytes;
        SDL_GPUTransferBufferCreateInfo ti {};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        ti.size = g_down_size;
        g_down = SDL_CreateGPUTransferBuffer(g_dev, &ti);
    }
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_dev);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src {};
    src.texture = t.tex;
    src.w = static_cast<Uint32>(w);
    src.h = static_cast<Uint32>(h);
    src.d = 1;
    SDL_GPUTextureTransferInfo dst {};
    dst.transfer_buffer = g_down;
    dst.pixels_per_row = static_cast<Uint32>(w);
    dst.rows_per_layer = static_cast<Uint32>(h);
    SDL_DownloadFromGPUTexture(cp, &src, &dst);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    SDL_WaitForGPUFences(g_dev, true, &fence, 1);
    SDL_ReleaseGPUFence(g_dev, fence);
    out.resize(static_cast<size_t>(w) * h);
    const void* p = SDL_MapGPUTransferBuffer(g_dev, g_down, false);
    std::memcpy(out.data(), p, bytes);
    SDL_UnmapGPUTransferBuffer(g_dev, g_down);
    // Textures unused for a while go.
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
    if (g_frame % 120 == 0) {
        for (auto nit = g_tex_names.begin(); nit != g_tex_names.end();) {
            nit = g_textures.count(nit->second) ? std::next(nit) : g_tex_names.erase(nit);
        }
    }
    return true;
}

void dump_stats()
{
    if (!g_active) {
        return;
    }
    ps2_log("[gpu] %llu primitives, %llu flushes, %llu texture uploads (%zu kept), %llu render target loads, %zu pipelines",
        static_cast<unsigned long long>(g_prims), static_cast<unsigned long long>(g_flushes), static_cast<unsigned long long>(g_tex_uploads), g_textures.size(),
        static_cast<unsigned long long>(g_target_loads), g_pipes.size());
}

} // namespace gs::gpu

#endif
