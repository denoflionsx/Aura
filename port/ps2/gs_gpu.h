// The GPU renderer (docs/modernization.md, milestone 5 stage 2): SDL_GPU draws the primitives
// gs.cpp parses, into a render target per frame buffer, and gs.cpp's CPU rasterizer is off (or,
// IMOQ_GPU_SHADOW=1, draws too: shadowing). GS memory's pages are tracked (who wrote them
// last): what reads GS memory gets the GPU's drawing read back first. At each buffer swap the
// displayed frame is composed on the GPU (queue_display), and the SDL host presents it from its
// texture through the same device (headless: downloaded). IMOQ_GS_BACKEND=gpu (--gs-backend gpu).
//
// All calls come from the thread that runs GS commands, in order (but for the presenting ones,
// device, acquire_display and release_display: the host's thread).
#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include <mutex>
#include <vector>

struct SDL_GPUDevice;
struct SDL_GPUTexture;
struct SDL_GPUCommandBuffer;

namespace gs::gpu {

// A vertex: window coordinates in 1/16 pixel (from the GS's fixed point, or full precision from
// a render record drawn directly), Z (in the Z buffer's units, unclamped), color, STQ, UV in
// 1/16 texel.
struct Vtx {
    float x, y;
    double z;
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
    // A texture pack's replacement for the texels (tex_replace.h): (1 << tw) * hires_scale square
    // texels, named hires_id; drawn in their place at that scale.
    std::shared_ptr<const std::vector<uint32_t>> hires;
    int hires_scale = 1;
    uint64_t hires_id = 0;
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

// The CPU rasterizer doesn't draw (unless IMOQ_GPU_SHADOW=1, shadowing): GS memory gets what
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
// n triangles (3 vertices each) with the same state, at once (a render record drawn directly).
void triangles(const State& s, const Vtx* v, size_t n);

// GS memory written outside drawing (an image transfer), its 8 KB pages first..last: render
// targets over them start again from memory.
void vram_written(uint32_t first_page, uint32_t last_page);

// The frame buffer at `bp` (blocks), `bw` wide: its top-left `w` x `h` pixels as A8B8G8R8, after
// everything queued is drawn. False when the GPU never drew it.
bool read_frame(uint32_t bp, uint32_t bw, int w, int h, std::vector<uint32_t>& out);

// Counters for dump_stats.
void dump_stats();

// The displayed frame without waiting (the CPU rasterizer off): at a buffer swap the parse
// thread composes what the read circuits show (gs.cpp's read-out: circuit 1 blended over circuit
// 2 or the background) from the targets the displayed buffers are, into a display texture
// (queue_display: false when a buffer isn't a target the GPU drew). The host either presents
// that texture itself (set_presenting, acquire_display) or takes the newest finished download of
// it (latest_display, any thread), with the registers queue_display was given.
struct DisplayRegion {
    uint32_t bp, bw, psm;
    int x, y, w, h; // in the buffer's pixels
};
struct DisplayCompose {
    bool on[2];               // circuit 1, circuit 2
    DisplayRegion region[2];  // the rectangle each reads (the same one for both when they share it)
    int ox[2], oy[2];         // the circuit's pixel (0, 0) within its region
    int c1_dx, c1_dy;         // circuit 1's place on circuit 2 (in GS pixels)
    int c1_w, c1_h;           // circuit 1's displayed size
    int w, h;                 // the image, in GS pixels
    bool half;                // field mode reading frames (SMODE2 FFMD): half the rows
    bool slbg, mmod;
    int alp;
    uint32_t bg;              // 0xBBGGRR
};
// hold: composed but not presented until publish_display (an interpolated frame goes first).
// interp: an interpolated frame (it never displaces a frame the game drew that waits to be shown).
bool queue_display(const DisplayCompose& c, const uint64_t* priv, bool hold = false, bool interp = false);
// A frame the game drew is still waiting to be shown (an interpolated one now would be late).
bool display_behind();
void publish_display();
// IMOQ_INTERP_DUMP's writing on or off (port/main.cpp turns it on at IMOQ_INTERP_DUMP_AFTER's game
// frame, a buffer swap count, for tools/interp_studio.py; on from the start without it).
void set_interp_dump(bool on);
// Around --interp's replays of a frame (gs.cpp interp_finish): what they draw into the targets is
// put back as it was after (each target copied aside the first time the replay touches it).
void replay_begin();
void replay_end();
// The show time of the frames composed next (steady clock, ns; 0: due at once): an interpolated
// group spreads its frames over the game frame's time (milestone 4). The display's refresh rate
// (the host's; how many frames between two are worth drawing).
void set_show_time(int64_t ns);
void set_display_rate(float hz);
float display_rate();
bool presenting();
struct DisplayFrame {
    std::vector<uint32_t> px; // w x h, A8B8G8R8, alpha 255
    int w = 0, h = 0;         // at the GPU's scale
    uint64_t priv[0x80];
    uint64_t seq = 0;
};
bool latest_display(DisplayFrame& out);
// Debugging (IMOQ_GPU_DISPLAY_CHECK): the frame queue_display just composed, waited for.
bool wait_display(DisplayFrame& out);

// Presenting from the GPU (host_sdl.cpp). device(): the renderer's device, created on the first
// call when the GPU renderer is chosen (IMOQ_GS_BACKEND=gpu, an IMOQ_GPU build), else null; the
// host claims its window with it. set_presenting(true): the host shows display textures, so
// nothing is downloaded. acquire_display: the newest composed frame, which the parse thread
// leaves alone until release_display (after the host submitted the commands that read it).
SDL_GPUDevice* device();
void set_presenting(bool on);
// Held by the host while it records and submits its own command buffers.
std::recursive_mutex& record_lock();
// The host's "ambient mode" (port/host/host_sdl.cpp): `src` (a tiny copy of the frame) stretched
// over the whole `target` (w x h, in `fmt`: the swapchain's), filtered and dimmed by `bright`, as
// a render pass of `cmd` that clears it. False when it can't (no pipeline): the bars stay black.
bool draw_ambient(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* src, SDL_GPUTexture* target, int fmt, int w, int h, float bright); // (fmt: an SDL_GPUTextureFormat)
struct DisplayImage {
    SDL_GPUTexture* tex = nullptr;
    int w = 0, h = 0;
    uint64_t seq = 0;
    int slot = -1;
};
bool acquire_display(DisplayImage& out);
void release_display(const DisplayImage& img);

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
