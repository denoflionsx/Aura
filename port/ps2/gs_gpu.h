// The GPU renderer (docs/modernization.md, milestone 5 stage 2): SDL_GPU draws the primitives
// gs.cpp parses, into a render target per frame buffer, and gs.cpp's CPU rasterizer is off (or,
// IMOQ_GPU_RASTER_OFF=0, draws too: shadowing). GS memory's pages are tracked (who wrote them
// last): what reads GS memory gets the GPU's drawing read back first, and at each buffer swap the
// displayed buffer is read back into the display snapshot, so the read-out and the screenshots
// are unchanged code. IMOQ_GS_BACKEND=gpu (--gs-backend gpu).
//
// All calls come from the thread that runs GS commands, in order.
#pragma once

#include <cstdint>
#include <vector>

namespace gs::gpu {

// A vertex as gs.cpp keeps it: window coordinates in 1/16 pixel, Z, color, STQ, UV in 1/16 texel.
struct Vtx {
    int x, y;
    uint32_t z;
    uint8_t r, g, b, a;
    float s, t, q;
    int u, v;
    uint8_t f;
};

// The GS state a primitive draws with (gs.cpp's Ctx, resolved).
struct State {
    bool iip, tme, fge, abe, fst;
    uint32_t fbp, fbw, fpsm, fbmsk; // FBP in 256-byte blocks
    uint32_t zbp, zpsm;
    bool zmsk;
    int scx0, scx1, scy0, scy1;
    bool ate, date, datm, zte;
    uint32_t atst, aref, afail, ztst;
    uint32_t a_a, a_b, a_c, a_d, a_fix;
    bool pabe, fba, colclamp;
    uint32_t scanmsk;
    uint32_t tbp, tbw, tpsm; // the texture's place in GS memory (TEX0)
    uint64_t texa;
    uint32_t tw, th; // log2
    bool tcc;
    uint32_t tfx, wms, wmt, minu, maxu, minv, maxv;
    bool bilinear;
    uint32_t fogcol;
    const uint32_t* texels; // the texture as A8B8G8R8, (1 << tw) x (1 << th); read during the call
    bool from_target;       // samples_target said yes: the GPU reads the texture from its targets
    uint64_t tex_key;       // names these texels (gs.cpp's decode), 0 when unnamed; texels may be
                            // null when has_texture(tex_key)
};

// Whether the texels named `key` are on the GPU already (State::tex_key).
bool has_texture(uint64_t key);

// Whether a primitive with this state samples a render target the GPU drew (a frame buffer
// read as a texture at its own base and width): then gs.cpp needn't read its texels.
bool samples_target(const State& s);

// IMOQ_GS_BACKEND=gpu: creates the device. Returns whether the renderer is active.
bool init();
bool active();

// Reads `w` x `h` pixels of a frame buffer from GS memory as A8B8G8R8, once the CPU rasterizer's
// queued work is done (gs.cpp): what a new or overwritten render target starts from.
using FillFn = void (*)(uint32_t psm, uint32_t bp, uint32_t bw, int w, int h, uint32_t* out);
void set_fill(FillFn fn);

// Writes `w` x `h` pixels of a buffer (raw values in its format) into GS memory: what the GPU
// drew, read back for what reads GS memory (gs.cpp).
// keep_uploaded: a page an upload wrote part of since (page_patch) keeps those words.
using StoreFn = void (*)(uint32_t psm, uint32_t bp, uint32_t bw, int w, int h, const uint32_t* px, bool keep_uploaded);
void set_store(StoreFn fn);

// The CPU rasterizer doesn't draw (unless IMOQ_GPU_RASTER_OFF=0, shadowing): GS memory gets what
// the GPU drew only when something reads it (memory_stale, sync_memory).
bool raster_off();
// Whether GS memory lacks what the GPU drew into this 8 KB page.
bool memory_stale(uint32_t page);
// Reads those pages back from the GPU into GS memory (a wait for the GPU).
void sync_memory(const std::vector<uint32_t>& pages);
// An upload is about to write part of a page a target drew (32-bit both), which memory lacks: the
// page becomes mixed (the upload's words in memory, the rest on the GPU), merged only when
// something needs it. 0: not possible (read it back first), 1: newly mixed, 2: mixed already.
int page_patch(uint32_t page);

// A primitive (gs.cpp's Prim: 0 point .. 6 sprite) with its vertices (1, 2 or 3).
void prim(const State& s, int type, const Vtx* v);

// GS memory written outside drawing (an image transfer), its 8 KB pages first..last: render
// targets over them start again from memory.
void vram_written(uint32_t first_page, uint32_t last_page);

// The frame buffer at `bp` (blocks), `bw` wide: its top-left `w` x `h` pixels as A8B8G8R8, after
// everything queued is drawn. False when the GPU never drew it.
bool read_frame(uint32_t bp, uint32_t bw, int w, int h, std::vector<uint32_t>& out);

// Counters for dump_stats.
void dump_stats();

// The displayed frame without waiting (the CPU rasterizer off): at a buffer swap the parse
// thread queues downloads of the displayed buffers' rectangles (queue_display: false when a
// buffer isn't a target the GPU drew); the host takes the newest finished one (latest_display,
// any thread), with the registers queue_display was given.
struct DisplayRegion {
    uint32_t bp, bw, psm;
    int x, y, w, h; // in the buffer's pixels
};
bool queue_display(const DisplayRegion* regions, int n, const uint64_t* priv);
struct DisplayFrame {
    std::vector<DisplayRegion> regions;
    std::vector<std::vector<uint32_t>> px; // per region, (w x h) times the scale squared, A8B8G8R8
    int scale = 1;                         // the GPU's resolution over the GS's
    uint64_t priv[0x80];
    uint64_t seq = 0;
};
bool latest_display(DisplayFrame& out);

// Totals since start, for the overlay (any thread). False when the renderer is off.
struct Stats {
    const char* driver;
    bool raster_off;
    uint64_t prims, flushes, tex_uploads;
    uint64_t pages_from_memory, pages_copied, pages_read_back, conversions, snapshots;
    uint64_t read_frame_ns; // the displayed frame read back at each swap
};
bool stats(Stats& out);

} // namespace gs::gpu
