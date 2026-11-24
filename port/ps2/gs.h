// Graphics Synthesizer model: 4 MiB local memory, the GIF packet parser, and
// the display read-out. This is the "interpret GS packets" route from
// docs/porting-plan.md; rasterization is minimal and grows from here.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace gs {

void reset();

// Privileged registers (0x12000000 block): PMODE, DISPFB, DISPLAY, BGCOLOR, CSR...
enum PrivReg {
    PMODE = 0x00,
    SMODE2 = 0x02,
    DISPFB1 = 0x07,
    DISPLAY1 = 0x08,
    DISPFB2 = 0x09,
    DISPLAY2 = 0x0a,
    BGCOLOR = 0x0e,
    CSR = 0x40,
    IMR = 0x41,
};
void write_priv(int reg, uint64_t value);
uint64_t read_priv(int reg);

// General registers (A+D addresses).
void write_reg(int addr, uint64_t value);

// Consumes GIF packets (tags + data) on PATH3 (the GIF DMA channel). `qwc` is in
// 128-bit quadwords; a packet may continue in the next call.
void gif_transfer(const void* data, size_t qwc);
// The same for a given path: 2 is VIF1 DIRECT/DIRECTHL, 3 is GIF DMA.
void gif_path(int path, const void* data, size_t qwc);
// Ends a transfer on `path`: a DMA transfer always finishes on a packet boundary, so any
// packet left open is dropped (and logged) instead of swallowing the next one.
void gif_path_end(int path);
// PATH1: XGKICK sends the packet at quadword `addr` of VU1 data memory, up to its EOP.
// Renders a capture made with IMOQ_GS_CAPTURE and prints its time and a VRAM hash.
bool replay_capture(const char* path);

// Captures the next 60 vsyncs to gs_capture_<game frame>.bin in the working directory.
void request_capture();
// Total time callers have spent waiting for the rasterizer threads (ms).
double raster_wait_ms();
void gif_kick_path1(const void* vu_mem, uint32_t mem_qwc, uint32_t addr);

// Render records drawn directly (docs/modernization.md, milestone 5 stage 2 step 4): a native
// executor's strip handed over in full precision rather than as a GIF packet of fixed-point
// vertices, when the GPU renderer draws alone (IMOQ_DIRECT_DRAW=0: the packets, to compare).
// x, y: window coordinates in 1/16 pixel before XYOFFSET (what XYZ2 would hold), z in the Z
// buffer's units; adc: XYZ3 (no drawing kick); given: which of FOG (1), RGBAQ (2) and ST (4)
// the packet set (the rest as the GS registers stand). In order with the GS packets around it.
struct DirectVertex {
    float x, y, z;
    float s, t, q;
    uint8_t r, g, b, a, f, adc, given, pad;
};
static_assert(sizeof(DirectVertex) == 32, "two quadwords");
bool direct_draws();
// prim < 0: PRIM as it is (the strip goes on); else written first, as a GIF tag's PRE does.
void draw_strip(int64_t prim, const DirectVertex* v, size_t n);

// Uploads by identity (docs/modernization.md, milestone 5 stage 2 step 4; pc_render.h's
// PcTexUpload): a host -> local transfer of `data` (BITBLTBUF's destination, TRXPOS 0, TRXREG),
// in order with the GS packets around it. GS memory isn't written until something reads it
// there; a texture the upload covers is decoded from its data, once per distinct `data` (the
// caller keeps one shared copy per content, so the pointer names the content). False from
// identity_uploads(): send the packets (no GPU renderer drawing alone, a capture, a check).
// Interpolated frames at the record level (milestone 4, port/ps2/render_native.cpp): the strips a
// static mesh record draws carry its tag (set_strip_tag on the DMA thread, 0: none), and the strips
// it would draw halfway between the frame before's matrix and its own follow them (draw_alt); the
// GS's replay of the frame draws those in place of the tagged ones. interp_records(): wanted.
void set_strip_tag(uint32_t tag);
struct AltStrip {
    int64_t prim;
    uint32_t first, n; // in the vertices
};
void draw_alt(uint32_t tag, const std::vector<AltStrip>& strips, const std::vector<DirectVertex>& verts);
bool interp_records();
// A static mesh as interpolated frames draw it at any fraction (draw_hmesh, milestone 4): its
// vertices in model space with what the executor gave each (colour, ST over Q and Q's base, the
// strip break), the frame before's local-to-screen matrix and this frame's, its fog. The replay
// blends the matrices, transforms, clips at the near plane and draws triangles, in place of the
// record's strips (they carry its tag).
struct HMeshVertex {
    float x, y, z;
    float s, t, qb;
    uint8_t r, g, b, a, adc, pad[3];
};
static_assert(sizeof(HMeshVertex) == 32, "two quadwords");
struct HMeshHead {
    float prev[4][4], cur[4][4];
    float fog[4]; // min, max, B, A (fogB + w * fogA, clamped)
    int64_t prim; // PRIM (the type made triangles when drawn); < 0: PRIM as the GS has it
    uint64_t n;
    int64_t skinned; // 1: SMeshVertex, not HMeshVertex (draw_smesh); the matrices unused
    int64_t camera;  // 1: what prev and cur are made of follows, and the frames between move the camera
    // prev/cur = viewScreen x worldView x localWorld (column vectors), the frame before's and this one's
    float lw[2][4][4], wv[2][4][4], vs[2][4][4];
};
static_assert(sizeof(HMeshHead) % 16 == 0, "quadwords");
void draw_hmesh(uint32_t tag, const HMeshHead& head, const HMeshVertex* v);
// A skinned model's strip the same way (draw_smesh): each vertex's position in clip space as the
// frame before drew it and as this one does (its bones moved it between), blended at the fraction,
// then clipped and divided as a static mesh's; FOG as the GS has it (the model's, one value).
struct SMeshVertex {
    float prev[4], cur[4];
    float s, t, qb;
    uint8_t r, g, b, a, adc, pad[3];
    float pad2[3];
};
static_assert(sizeof(SMeshVertex) == 64, "four quadwords");
void draw_smesh(uint32_t tag, const HMeshHead& head, const SMeshVertex* v);

bool identity_uploads();
void upload_identity(uint64_t bitbltbuf, uint64_t trxreg, std::shared_ptr<const std::vector<uint32_t>> data);
// Checking (port/ps2/render_native.cpp, IMOQ_NATIVE_CHECK): while a sink is set, PATH1 kicks
// and PATH2 data go to it instead of the GS. Only for code on the thread that sets it.
struct GifSink {
    virtual void kick_begin(const void* vu_mem, uint32_t mem_qwc, uint32_t addr) = 0;
    virtual bool kick_step(uint32_t qwc) = 0;
    virtual void path(int path, const void* data, size_t qwc) = 0;
};
void set_gif_sink(GifSink* sink);
// The same in steps, as the GIF reads it while VU1 runs on: begin, then send up to `qwc`
// more quadwords per step. gif_kick_step returns true once the packet is complete.
void gif_kick_begin(const void* vu_mem, uint32_t mem_qwc, uint32_t addr);
bool gif_kick_step(uint32_t qwc);

// Converts the displayed framebuffer to RGBA8. Returns false when the display is off, or
// when the rasterizer has not finished the displayed frame by `deadline` (the caller keeps
// showing the previous image rather than delaying the next vblank).
bool read_display(std::vector<uint32_t>& rgba, int& width, int& height,
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max());

// GS packets queue for the parse thread. The calling thread may batch its commands
// (parse_batching(true): the DMA thread); parse_flush publishes them (end of a chain).
void parse_batching(bool on);
void parse_flush();

// Clears CSR event bits (the game writes 1s to acknowledge them).
void csr_clear(uint64_t bits);

// The host loop's vblank: the display's side (a capture's frame mark, paraLLEl-GS's frame); without
// the GS lock.
void vsync();
// The game's side of a vblank: CSR.FIELD toggled and VSINT set, returning the new field; on the
// game's thread as it takes the vblank, just before the handlers (kernel_set_vblank_hook).
int field_flip();

// PSMCT32 word address of pixel (x, y) in a buffer at `bp` (256-byte units), width `bw` (64-pixel units).
uint32_t addr_psmct32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y);

uint32_t* vram32();

// Logs activity counters and display registers (debugging).
void dump_stats();

} // namespace gs
