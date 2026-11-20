// Graphics Synthesizer model: 4 MiB local memory, the GIF packet parser, and
// the display read-out. This is the "interpret GS packets" route from
// docs/porting-plan.md; rasterization is minimal and grows from here.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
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
