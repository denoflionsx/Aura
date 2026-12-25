// Internals shared by the GS model's files: local memory in its native layouts
// (gs_memory.cpp) and the drawing pipeline (gs.cpp).
#pragma once

#include <bitset>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>

namespace gs::detail {

constexpr uint32_t kVramBytes = 4u << 20;

// Pixel storage modes (PSM fields).
enum Psm : uint32_t {
    PSMCT32 = 0x00,
    PSMCT24 = 0x01,
    PSMCT16 = 0x02,
    PSMCT16S = 0x0a,
    PSMT8 = 0x13,
    PSMT4 = 0x14,
    PSMT8H = 0x1b,
    PSMT4HL = 0x24,
    PSMT4HH = 0x2c,
    PSMZ32 = 0x30,
    PSMZ24 = 0x31,
    PSMZ16 = 0x32,
    PSMZ16S = 0x3a,
};

constexpr uint32_t Palette_Depth(uint32_t psm)
{
    if (psm == PSMT8 || psm == PSMT8H) {
        return 8;
    }
    return psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH ? 4 : 0;
}

extern uint32_t g_vram[kVramBytes / 4];

// Write generation per 8 KB page, bumped by every local-memory write (texture cache).
constexpr uint32_t kPages = kVramBytes / 8192;
extern uint32_t g_page_gen[kPages];
// Hash of the CLUT buffer's contents, updated on each load.
extern uint64_t g_clut_hash;
// The CLUT buffer and its load state, saved and put back (IMOQ_CLUT_CHECK loads both ways).
struct ClutState {
    uint16_t clut[512];
    uint32_t cbp0, cbp1;
    uint64_t hash;
};
void clut_state_get(ClutState& s);
void clut_state_set(const ClutState& s);

inline uint64_t bits(uint64_t v, int lo, int n)
{
    return (v >> lo) & ((n == 64) ? ~0ull : ((1ull << n) - 1));
}

// Bits per pixel of a storage mode as transferred (24 for PSMCT24/Z24).
constexpr int transfer_bpp(uint32_t psm)
{
    if (psm == PSMCT24 || psm == PSMZ24) {
        return 24;
    }
    if (psm == PSMCT16 || psm == PSMCT16S || psm == PSMZ16 || psm == PSMZ16S) {
        return 16;
    }
    const auto depth = Palette_Depth(psm);
    return depth ? depth : 32;
}

bool is_16bit(uint32_t psm);

// Raw stored value of pixel (x, y) in a buffer at block `bp` (256-byte units) with width
// `bw` (64-pixel units): 32/24/16 bits of color or depth, or a CLUT index.
uint32_t read_pixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y);
// The same from a copy of local memory (the display read-out works on a snapshot).
uint32_t read_pixel_in(const uint32_t* mem, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y);
void write_pixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value);
// Without the page-generation bump: the rasterizer bumps whole rectangles when it queues a
// primitive (touch_rect), so worker threads never update the counters.
void write_pixel_raw(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value);
void touch_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);
using PageSet = std::bitset<kPages>;
constexpr uint32_t kBlocks = kVramBytes / 256;
using BlockSet = std::bitset<kBlocks>;
// Adds the 256-byte blocks a rectangle of a buffer occupies (fine-grained overlap tests).
void rect_blocks(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, BlockSet& out);
// The same blocks in visiting order (a block may repeat when the rectangle wraps).
// rect_blocks, each block's write serial set to `value` too (serial: one per 256-byte block).
void rect_blocks_mark(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, BlockSet& out, uint32_t* serial, uint32_t value);
void rect_block_list(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, std::vector<uint32_t>& out);
// Adds the pages a rectangle of a buffer can occupy.
void rect_pages(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, PageSet& out);
// A hash of the generations (g_page_gen) of the pages a rectangle occupies: it changes when any of them is written.
uint64_t hash_rect_pages(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);

// PSMCT32 word index, for the display read-out and fast paths.
uint32_t word_ct32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y);
// Where pixel (x, y) of a buffer lies in local memory, in 4-bit units: its first nibble and how
// many it spans (32-bit 8, 24-bit 6, 16-bit 4, 8-bit 2, 4-bit 1; the high formats their bits).
// The memory unit's registers (the CLUT buffer, a transfer in progress), saved and restored around
// a replayed frame (milestone 4's interpolated frames).
void save_unit_state(std::vector<uint8_t>& out);
void load_unit_state(const std::vector<uint8_t>& in);
uint32_t pixel_nibbles(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int& count);

// Image transfers (BITBLTBUF/TRXPOS/TRXREG/TRXDIR).
void transfer_start(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, uint32_t dir);
void transfer_data(const uint32_t* words, size_t count);

// CLUT buffer: loads per TEX0.CLD (or TEX2) and looks entries up as A8B8G8R8.
void clut_load(uint64_t tex0, uint64_t texclut);
// The same reading the entries through `read` (psm, bp, bw, x, y) instead of local memory.
void clut_load_with(uint64_t tex0, uint64_t texclut, const std::function<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>& read);
uint32_t clut_lookup(uint64_t tex0, uint32_t index, uint64_t texa);

// One byte per index, borrowing contiguous 8-bit input when possible.
const uint8_t* Unpack_Indices(const uint8_t* source, uint32_t width, uint32_t height, uint32_t stride, uint32_t bits, std::vector<uint8_t>& scratch);
// Read a linear upload or swizzled VRAM. Scratch is valid until the next read on this thread.
const uint8_t* Read_Indices(uint64_t tex0, uint32_t width, uint32_t height, const uint8_t* source, uint32_t stride);
void Decode_Linear(uint32_t psm, uint32_t stride, uint32_t width, uint32_t height, const uint8_t* source, const uint32_t* palette, uint64_t texa, uint32_t* pixels);

// Decodes a whole (w x h) texture to A8B8G8R8 (TEX0 format, CLUT buffer, TEXA).
void decode_texture(uint64_t tex0, uint64_t texa, uint32_t w, uint32_t h, uint32_t* out);
// The same in two steps: the palette from the CLUT buffer now, the texels later (the
// rasterizer queues decodes of memory that queued drawing is still writing).
void texture_palette(uint64_t tex0, uint64_t texa, uint32_t* palette); // 256 entries
void decode_texture_with(uint64_t tex0, uint64_t texa, uint32_t w, uint32_t h, const uint32_t* palette, uint32_t* out);

// Host -> local uploads applied later, in drawing order: bump the destination's page
// generations now, count the 32-bit words the upload takes, write it when its turn comes.
void upload_touch(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg);
size_t upload_words(uint64_t bitbltbuf, uint64_t trxreg);
void upload_apply(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, const uint32_t* words, size_t count);

// 16-bit color (5:5:5:1) to A8B8G8R8 using TEXA's alpha rules, and back.
uint32_t expand16(uint32_t c, uint64_t texa);
uint32_t pack16(uint32_t rgba);

// Raw copies of local memory, the CLUT buffer and an in-progress host transfer
// (GS capture/replay, port/ps2/gs.cpp).
void save_memory_state(std::FILE* f);
bool load_memory_state(std::FILE* f);

} // namespace gs::detail
