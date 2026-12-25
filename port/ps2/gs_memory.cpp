// GS local memory in its native swizzled layouts. Memory is 512 pages of 8 KB; a page
// holds 32 blocks of 256 bytes, each block 4 columns of 64 bytes. The block order within a
// page and the pixel order within a block depend on the storage mode, which matters
// because games write an image in one mode and read it in another (CLUTs, 8-bit textures
// uploaded as PSMCT32, render targets reused as textures). Tables follow the GS User's
// Manual layout as reproduced by PCSX2 (GSTables.cpp).
#include "ps2/gs_internal.h"
#include "ps2/gs_layout.h"

#include "ps2/ps2_log.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>

namespace gs::detail {

alignas(64) uint32_t g_vram[kVramBytes / 4];
uint32_t g_page_gen[kPages];
uint64_t g_clut_hash;

namespace {

// Writes bump their page's generation so cached decoded textures notice changes.
template <bool Touch>
inline uint32_t& touch_word(uint32_t w)
{
    if (Touch) {
        g_page_gen[w >> 11]++;
    }
    return g_vram[w];
}

template <bool Touch>
inline uint16_t& touch_half(uint32_t h)
{
    if (Touch) {
        g_page_gen[h >> 12]++;
    }
    return reinterpret_cast<uint16_t*>(g_vram)[h];
}

template <bool Touch>
inline uint8_t& touch_byte(uint32_t b)
{
    if (Touch) {
        g_page_gen[b >> 13]++;
    }
    return reinterpret_cast<uint8_t*>(g_vram)[b];
}

// ---- Transfers ----

struct Transfer {
    bool active = false;
    uint32_t bp = 0, bw = 0, psm = 0;
    uint32_t x0 = 0, y0 = 0, w = 0, h = 0;
    uint32_t x = 0, y = 0;
    int bpp = 32;
    uint64_t bitbuf = 0;
    int nbits = 0;
} g_trx;


// ---- CLUT ----

// 1 KB, as 512 halfwords: a 32-bit entry i keeps its low half at [i] and high half at [i + 256].
uint16_t g_clut[512];

void rehash_clut()
{
    uint64_t h = 1469598103934665603ull;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(g_clut);
    for (size_t i = 0; i < sizeof(g_clut); i += 8) {
        uint64_t v;
        std::memcpy(&v, p + i, 8);
        h = (h ^ v) * 1099511628211ull;
        // Fold the top bits down: bit 63 (an entry's alpha bit 7) otherwise only reaches the hash's bit 63 and can cancel.
        h ^= h >> 32;
    }
    g_clut_hash = h;
}
uint32_t g_cbp0 = ~0u, g_cbp1 = ~0u;

} // namespace

void clut_state_get(ClutState& s)
{
    std::memcpy(s.clut, g_clut, sizeof g_clut);
    s.cbp0 = g_cbp0;
    s.cbp1 = g_cbp1;
    s.hash = g_clut_hash;
}

void clut_state_set(const ClutState& s)
{
    std::memcpy(g_clut, s.clut, sizeof g_clut);
    g_cbp0 = s.cbp0;
    g_cbp1 = s.cbp1;
    g_clut_hash = s.hash;
}

bool is_16bit(uint32_t psm)
{
    return transfer_bpp(psm) == 16;
}

uint32_t word_ct32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    return word32(kBlock32, bp, bw, x, y);
}

uint32_t pixel_nibbles(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int& count)
{
    switch (psm) {
    case PSMCT32: count = 8; return word32(kBlock32, bp, bw, x, y) * 8;
    case PSMCT24: count = 6; return word32(kBlock32, bp, bw, x, y) * 8;
    case PSMZ32: count = 8; return word32(kBlock32Z, bp, bw, x, y) * 8;
    case PSMZ24: count = 6; return word32(kBlock32Z, bp, bw, x, y) * 8;
    case PSMCT16: count = 4; return half16(kBlock16, bp, bw, x, y) * 4;
    case PSMCT16S: count = 4; return half16(kBlock16S, bp, bw, x, y) * 4;
    case PSMZ16: count = 4; return half16(kBlock16Z, bp, bw, x, y) * 4;
    case PSMZ16S: count = 4; return half16(kBlock16SZ, bp, bw, x, y) * 4;
    case PSMT8: count = 2; return byte8(bp, bw, x, y) * 2;
    case PSMT4: count = 1; return nibble4(bp, bw, x, y);
    case PSMT8H: count = 2; return word32(kBlock32, bp, bw, x, y) * 8 + 6;
    case PSMT4HL: count = 1; return word32(kBlock32, bp, bw, x, y) * 8 + 6;
    case PSMT4HH: count = 1; return word32(kBlock32, bp, bw, x, y) * 8 + 7;
    default: count = 8; return word32(kBlock32, bp, bw, x, y) * 8;
    }
}

uint32_t read_pixel_in(const uint32_t* mem, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    const uint16_t* mem16 = reinterpret_cast<const uint16_t*>(mem);
    const uint8_t* mem8 = reinterpret_cast<const uint8_t*>(mem);
    switch (psm) {
    case PSMCT32:
        return mem[word32(kBlock32, bp, bw, x, y)];
    case PSMCT24:
        return mem[word32(kBlock32, bp, bw, x, y)] & 0xffffff;
    case PSMZ32:
        return mem[word32(kBlock32Z, bp, bw, x, y)];
    case PSMZ24:
        return mem[word32(kBlock32Z, bp, bw, x, y)] & 0xffffff;
    case PSMCT16:
        return mem16[half16(kBlock16, bp, bw, x, y)];
    case PSMCT16S:
        return mem16[half16(kBlock16S, bp, bw, x, y)];
    case PSMZ16:
        return mem16[half16(kBlock16Z, bp, bw, x, y)];
    case PSMZ16S:
        return mem16[half16(kBlock16SZ, bp, bw, x, y)];
    case PSMT8:
        return mem8[byte8(bp, bw, x, y)];
    case PSMT4: {
        uint32_t n = nibble4(bp, bw, x, y);
        return (mem8[n >> 1] >> ((n & 1) * 4)) & 15;
    }
    case PSMT8H:
        return mem[word32(kBlock32, bp, bw, x, y)] >> 24;
    case PSMT4HL:
        return (mem[word32(kBlock32, bp, bw, x, y)] >> 24) & 15;
    case PSMT4HH:
        return mem[word32(kBlock32, bp, bw, x, y)] >> 28;
    default:
        return mem[word32(kBlock32, bp, bw, x, y)];
    }
}

uint32_t read_pixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    return read_pixel_in(g_vram, psm, bp, bw, x, y);
}

template <bool Touch>
inline void write_pixel_impl(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value)
{
    switch (psm) {
    case PSMCT32:
        touch_word<Touch>(word32(kBlock32, bp, bw, x, y)) = value;
        break;
    case PSMCT24: {
        uint32_t& w = touch_word<Touch>(word32(kBlock32, bp, bw, x, y));
        w = (w & 0xff000000u) | (value & 0xffffff);
        break;
    }
    case PSMZ32:
        touch_word<Touch>(word32(kBlock32Z, bp, bw, x, y)) = value;
        break;
    case PSMZ24: {
        uint32_t& w = touch_word<Touch>(word32(kBlock32Z, bp, bw, x, y));
        w = (w & 0xff000000u) | (value & 0xffffff);
        break;
    }
    case PSMCT16:
        touch_half<Touch>(half16(kBlock16, bp, bw, x, y)) = static_cast<uint16_t>(value);
        break;
    case PSMCT16S:
        touch_half<Touch>(half16(kBlock16S, bp, bw, x, y)) = static_cast<uint16_t>(value);
        break;
    case PSMZ16:
        touch_half<Touch>(half16(kBlock16Z, bp, bw, x, y)) = static_cast<uint16_t>(value);
        break;
    case PSMZ16S:
        touch_half<Touch>(half16(kBlock16SZ, bp, bw, x, y)) = static_cast<uint16_t>(value);
        break;
    case PSMT8:
        touch_byte<Touch>(byte8(bp, bw, x, y)) = static_cast<uint8_t>(value);
        break;
    case PSMT4: {
        uint32_t n = nibble4(bp, bw, x, y);
        uint8_t& b = touch_byte<Touch>(n >> 1);
        int sh = (n & 1) * 4;
        b = static_cast<uint8_t>((b & ~(15 << sh)) | ((value & 15) << sh));
        break;
    }
    case PSMT8H: {
        uint32_t& w = touch_word<Touch>(word32(kBlock32, bp, bw, x, y));
        w = (w & 0x00ffffffu) | (value << 24);
        break;
    }
    case PSMT4HL: {
        uint32_t& w = touch_word<Touch>(word32(kBlock32, bp, bw, x, y));
        w = (w & 0xf0ffffffu) | ((value & 15) << 24);
        break;
    }
    case PSMT4HH: {
        uint32_t& w = touch_word<Touch>(word32(kBlock32, bp, bw, x, y));
        w = (w & 0x0fffffffu) | ((value & 15) << 28);
        break;
    }
    default:
        touch_word<Touch>(word32(kBlock32, bp, bw, x, y)) = value;
        break;
    }
}

void write_pixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value)
{
    write_pixel_impl<true>(psm, bp, bw, x, y, value);
}

void write_pixel_raw(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value)
{
    write_pixel_impl<false>(psm, bp, bw, x, y, value);
}

// Calls f(page) for every page a rectangle of a buffer can occupy.
template <typename F>
void for_rect_pages(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, F f)
{
    int bpp = transfer_bpp(psm);
    bool high = psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
    int pw = (bpp >= 16 || high) ? 64 : 128;
    int ph = (bpp == 32 || bpp == 24 || high) ? 32 : bpp == 4 ? 128 : 64;
    int stride = std::max(1, static_cast<int>(bw) * 64 / pw);
    uint32_t base = bp / 32;
    // A buffer not starting on a page boundary spills into the next page.
    int extra = (bp % 32) ? 1 : 0;
    for (int r = std::max(0, y0) / ph; r <= y1 / ph; r++) {
        for (int col = std::max(0, x0) / pw; col <= x1 / pw + extra; col++) {
            f((base + static_cast<uint32_t>(r * stride + col)) % kPages);
        }
    }
}

void rect_pages(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, PageSet& out)
{
    for_rect_pages(psm, bp, bw, x0, y0, x1, y1, [&](uint32_t pg) { out.set(pg); });
}

uint64_t hash_rect_pages(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    uint64_t sig = 14695981039346656037ull;
    for_rect_pages(psm, bp, bw, x0, y0, x1, y1, [&](uint32_t pg) {
        sig = (sig ^ ((static_cast<uint64_t>(pg) << 32) | g_page_gen[pg])) * 1099511628211ull;
    });
    return sig;
}

void touch_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    for_rect_pages(psm, bp, bw, x0, y0, x1, y1, [](uint32_t pg) { g_page_gen[pg]++; });
}


void transfer_start(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, uint32_t dir)
{
    uint32_t w = static_cast<uint32_t>(bits(trxreg, 0, 12));
    uint32_t h = static_cast<uint32_t>(bits(trxreg, 32, 12));
    if (dir == 0) { // host -> local
        g_trx = Transfer {};
        g_trx.bp = static_cast<uint32_t>(bits(bitbltbuf, 32, 14));
        g_trx.bw = static_cast<uint32_t>(bits(bitbltbuf, 48, 6));
        g_trx.psm = static_cast<uint32_t>(bits(bitbltbuf, 56, 6));
        g_trx.x0 = g_trx.x = static_cast<uint32_t>(bits(trxpos, 32, 11));
        g_trx.y0 = g_trx.y = static_cast<uint32_t>(bits(trxpos, 48, 11));
        g_trx.w = w;
        g_trx.h = h;
        g_trx.bpp = transfer_bpp(g_trx.psm);
        g_trx.active = w && h;
        if (g_trx.active) {
            touch_rect(g_trx.psm, g_trx.bp, g_trx.bw, static_cast<int>(g_trx.x0), static_cast<int>(g_trx.y0), static_cast<int>(g_trx.x0 + w - 1),
                static_cast<int>(g_trx.y0 + h - 1));
        }
        static long trace_left = [] {
            const char* e = std::getenv("IMOQ_TRACE_TRX");
            return e ? std::atol(e) : 0L;
        }();
        if (trace_left > 0) {
            trace_left--;
            ps2_log("[gs] upload dbp %x dbw %u dpsm %02x at %u,%u size %ux%u", g_trx.bp, g_trx.bw, g_trx.psm, g_trx.x0, g_trx.y0, w, h);
        }
        return;
    }
    if (dir == 2) { // local -> local
        uint32_t sbp = static_cast<uint32_t>(bits(bitbltbuf, 0, 14));
        uint32_t sbw = static_cast<uint32_t>(bits(bitbltbuf, 16, 6));
        uint32_t spsm = static_cast<uint32_t>(bits(bitbltbuf, 24, 6));
        uint32_t dbp = static_cast<uint32_t>(bits(bitbltbuf, 32, 14));
        uint32_t dbw = static_cast<uint32_t>(bits(bitbltbuf, 48, 6));
        uint32_t dpsm = static_cast<uint32_t>(bits(bitbltbuf, 56, 6));
        uint32_t sx = static_cast<uint32_t>(bits(trxpos, 0, 11));
        uint32_t sy = static_cast<uint32_t>(bits(trxpos, 16, 11));
        uint32_t dx = static_cast<uint32_t>(bits(trxpos, 32, 11));
        uint32_t dy = static_cast<uint32_t>(bits(trxpos, 48, 11));
        if (transfer_bpp(spsm) != transfer_bpp(dpsm)) {
            PS2_UNIMPLEMENTED("GS local->local transfer between pixel sizes");
        }
        // Through a temporary, so overlapping copies read the source before it changes.
        static uint32_t tmp[2048 * 2048 / 4];
        if (static_cast<size_t>(w) * h > sizeof(tmp) / sizeof(tmp[0])) {
            return;
        }
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                tmp[y * w + x] = read_pixel(spsm, sbp, sbw, (sx + x) & 2047, (sy + y) & 2047);
            }
        }
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                write_pixel(dpsm, dbp, dbw, (dx + x) & 2047, (dy + y) & 2047, tmp[y * w + x]);
            }
        }
        return;
    }
    if (dir == 1) {
        PS2_UNIMPLEMENTED("GS local->host transfers");
    }
}

// Row runs: pixels x..x+n-1 of row y, with x + n <= 2048. Within a row, each 16-pixel
// (8-bit) or 8-pixel (32-bit) group lies in one block, so the block address is computed
// once per group and each pixel only looks up its column offset.
inline uint32_t block8_base(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 7) + (y >> 6) * (bw >> 1);
    return (bp + page * 32 + kBlock8[(y >> 4) & 3][(x >> 4) & 7]) * 256;
}

inline uint32_t block32_base(const uint8_t (*bt)[8], uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 6) + (y >> 5) * bw;
    return (bp + page * 32 + bt[(y >> 3) & 3][(x >> 3) & 7]) * 64;
}

void write_row8(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, const uint8_t* src, uint32_t n)
{
    uint8_t* mem8 = reinterpret_cast<uint8_t*>(g_vram);
    const uint8_t* col = kCol.c8[y & 15];
    while (n) {
        uint32_t base = block8_base(bp, bw, x, y);
        for (uint32_t k = x & 15; k < 16 && n; k++, n--, x++) {
            mem8[(base + col[k]) & (kVramBytes - 1)] = *src++;
        }
    }
}

void write_row32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, const uint32_t* src, uint32_t n)
{
    const uint8_t* col = kCol.c32[y & 7];
    while (n) {
        uint32_t base = block32_base(kBlock32, bp, bw, x, y);
        for (uint32_t k = x & 7; k < 8 && n; k++, n--, x++) {
            g_vram[(base + col[k]) & (kVramWords - 1)] = *src++;
        }
    }
}

// Writes the transfer's pixels in its storage mode; the destination's pages were bumped
// once when the transfer started.
template <uint32_t Psm>
void transfer_run(Transfer& t, const uint32_t* words, size_t count)
{
    constexpr int bpp = transfer_bpp(Psm);
    if constexpr (Psm == PSMT8 || Psm == PSMCT32) {
        // Whole pixels per word: copy row runs (no partial pixel is ever buffered).
        if (t.nbits == 0 && t.x0 + t.w <= 2048) {
            constexpr uint32_t per_word = Psm == PSMT8 ? 4 : 1;
            const uint8_t* src8 = reinterpret_cast<const uint8_t*>(words);
            uint32_t left = static_cast<uint32_t>(count) * per_word;
            while (left && t.active) {
                uint32_t n = std::min(left, t.x0 + t.w - t.x);
                if (Psm == PSMT8) {
                    write_row8(t.bp, t.bw, t.x, t.y & 2047, src8, n);
                    src8 += n;
                }
                else {
                    write_row32(t.bp, t.bw, t.x, t.y & 2047, reinterpret_cast<const uint32_t*>(src8), n);
                    src8 += n * 4;
                }
                left -= n;
                t.x += n;
                if (t.x >= t.x0 + t.w) {
                    t.x = t.x0;
                    if (++t.y >= t.y0 + t.h) {
                        t.active = false;
                    }
                }
            }
            return;
        }
    }
    uint64_t buf = t.bitbuf;
    int nbits = t.nbits;
    const uint64_t mask = (1ull << bpp) - 1;
    for (size_t i = 0; i < count && t.active; i++) {
        buf |= static_cast<uint64_t>(words[i]) << nbits;
        nbits += 32;
        while (nbits >= bpp) {
            write_pixel_impl<false>(Psm, t.bp, t.bw, t.x & 2047, t.y & 2047, static_cast<uint32_t>(buf & mask));
            buf >>= bpp;
            nbits -= bpp;
            if (++t.x >= t.x0 + t.w) {
                t.x = t.x0;
                if (++t.y >= t.y0 + t.h) {
                    t.active = false;
                    break;
                }
            }
        }
    }
    t.bitbuf = buf;
    t.nbits = nbits;
}

void transfer_run_any(Transfer& t, const uint32_t* words, size_t count)
{
    if (!t.active) {
        return;
    }
    switch (t.psm) {
    case PSMCT32: transfer_run<PSMCT32>(t, words, count); break;
    case PSMCT24: transfer_run<PSMCT24>(t, words, count); break;
    case PSMCT16: transfer_run<PSMCT16>(t, words, count); break;
    case PSMCT16S: transfer_run<PSMCT16S>(t, words, count); break;
    case PSMT8: transfer_run<PSMT8>(t, words, count); break;
    case PSMT4: transfer_run<PSMT4>(t, words, count); break;
    case PSMT8H: transfer_run<PSMT8H>(t, words, count); break;
    case PSMT4HL: transfer_run<PSMT4HL>(t, words, count); break;
    case PSMT4HH: transfer_run<PSMT4HH>(t, words, count); break;
    case PSMZ32: transfer_run<PSMZ32>(t, words, count); break;
    case PSMZ24: transfer_run<PSMZ24>(t, words, count); break;
    case PSMZ16: transfer_run<PSMZ16>(t, words, count); break;
    case PSMZ16S: transfer_run<PSMZ16S>(t, words, count); break;
    default: transfer_run<PSMCT32>(t, words, count); break;
    }
}

void transfer_data(const uint32_t* words, size_t count)
{
    transfer_run_any(g_trx, words, count);
}

Transfer make_upload(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg)
{
    Transfer t;
    t.bp = static_cast<uint32_t>(bits(bitbltbuf, 32, 14));
    t.bw = static_cast<uint32_t>(bits(bitbltbuf, 48, 6));
    t.psm = static_cast<uint32_t>(bits(bitbltbuf, 56, 6));
    t.x0 = t.x = static_cast<uint32_t>(bits(trxpos, 32, 11));
    t.y0 = t.y = static_cast<uint32_t>(bits(trxpos, 48, 11));
    t.w = static_cast<uint32_t>(bits(trxreg, 0, 12));
    t.h = static_cast<uint32_t>(bits(trxreg, 32, 12));
    t.bpp = transfer_bpp(t.psm);
    t.active = t.w && t.h;
    return t;
}

void upload_touch(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg)
{
    Transfer t = make_upload(bitbltbuf, trxpos, trxreg);
    if (t.active) {
        touch_rect(t.psm, t.bp, t.bw, static_cast<int>(t.x0), static_cast<int>(t.y0), static_cast<int>(t.x0 + t.w - 1), static_cast<int>(t.y0 + t.h - 1));
    }
}

size_t upload_words(uint64_t bitbltbuf, uint64_t trxreg)
{
    Transfer t = make_upload(bitbltbuf, 0, trxreg);
    return (static_cast<size_t>(t.w) * t.h * static_cast<size_t>(t.bpp) + 31) / 32;
}

// A PSMT8 column interleaves rows 0/2 and 1/3. byte8 accounts for the alternating 32-byte swap.
static void Upload_Columns_8(const Transfer& transfer, const uint8_t* source)
{
    using Row = uint8_t __attribute__((ext_vector_type(16)));
    auto store = [](uint32_t address, Row packed) {
        auto* destination = reinterpret_cast<uint8_t*>(g_vram) + address;
        std::memcpy(destination, &packed, 8);
        std::memcpy(destination + 16, reinterpret_cast<const uint8_t*>(&packed) + 8, 8);
    };
    for (uint32_t y = 0; y < transfer.h; y += 4) {
        for (uint32_t x = 0; x < transfer.w; x += 16) {
            const auto base = byte8(transfer.bp, transfer.bw, transfer.x0 + x, (transfer.y0 + y) & 2047);
            for (uint32_t pair = 0; pair < 2; ++pair) {
                const auto* row = source + (y + pair) * transfer.w + x;
                Row upper, lower;
                std::memcpy(&upper, row, 16);
                std::memcpy(&lower, row + 2 * transfer.w, 16);
                const auto address = base + pair * 8;
                store(address, __builtin_shufflevector(upper, lower, 0, 20, 8, 28, 1, 21, 9, 29, 2, 22, 10, 30, 3, 23, 11, 31));
                store(address ^ 32u, __builtin_shufflevector(upper, lower, 4, 16, 12, 24, 5, 17, 13, 25, 6, 18, 14, 26, 7, 19, 15, 27));
            }
        }
    }
}

void upload_apply(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, const uint32_t* words, size_t count)
{
    Transfer t = make_upload(bitbltbuf, trxpos, trxreg);
    if (t.psm == PSMT8 && t.active && (t.x0 | t.w) % 16 == 0 && (t.y0 | t.h) % 4 == 0 && t.x0 + t.w <= 2048 && count >= t.w * t.h / 4) {
        Upload_Columns_8(t, reinterpret_cast<const uint8_t*>(words));
        return;
    }
    transfer_run_any(t, words, count);
}

void Decode_Linear(uint32_t psm, uint32_t stride, uint32_t width, uint32_t height, const uint8_t* source, const uint32_t* palette, uint64_t texa, uint32_t* pixels)
{
    if (stride == width) {
        width *= height;
        height = 1;
    }
    const auto depth = Palette_Depth(psm);
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t offset = y * stride;
        if (depth == 8) {
            const auto* row = source + offset;
            for (uint32_t x = 0; x < width; ++x) {
                pixels[x] = palette[row[x]];
            }
        }
        else if (depth == 4) {
            uint32_t x = 0;
            if (offset & 1) {
                pixels[x++] = palette[source[offset >> 1] >> 4];
            }
            for (; x + 1 < width; x += 2) {
                const auto pair = source[(offset + x) >> 1];
                pixels[x] = palette[pair & 15];
                pixels[x + 1] = palette[pair >> 4];
            }
            if (x < width) {
                pixels[x] = palette[source[(offset + x) >> 1] & 15];
            }
        }
        else if (psm == PSMCT32) {
            std::memcpy(pixels, source + offset * 4, width * 4);
        }
        else {
            const auto* row = reinterpret_cast<const uint16_t*>(source) + offset;
            for (uint32_t x = 0; x < width; ++x) {
                pixels[x] = expand16(row[x], texa);
            }
        }
        pixels += width;
    }
}

const uint8_t* Unpack_Indices(const uint8_t* source, uint32_t width, uint32_t height, uint32_t stride, uint32_t bits, std::vector<uint8_t>& scratch)
{
    if (bits == 8 && stride == width) {
        return source;
    }
    scratch.resize(width * height);
    for (uint32_t y = 0; y < height; ++y) {
        auto* row = scratch.data() + y * width;
        if (bits == 8) {
            std::memcpy(row, source + y * stride, width);
        }
        else {
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t index = y * stride + x;
                row[x] = (source[index >> 1] >> ((index & 1) * 4)) & 15;
            }
        }
    }
    return scratch.data();
}

// Decode each 16-texel span with one block lookup.
template <class Store>
static void Read_T8(uint32_t bp, uint32_t bw, uint32_t width, uint32_t height, Store store)
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(g_vram);
    for (uint32_t y = 0; y < height; ++y) {
        const auto* column = kCol.c8[y & 15];
        for (uint32_t x = 0; x < width; x += 16) {
            const auto base = block8_base(bp, bw, x & 2047, y & 2047);
            for (uint32_t index = 0; index < std::min(16u, width - x); ++index) {
                store(bytes[(base + column[index]) & (kVramBytes - 1)]);
            }
        }
    }
}

const uint8_t* Read_Indices(uint64_t tex0, uint32_t width, uint32_t height, const uint8_t* source, uint32_t stride)
{
    thread_local std::vector<uint8_t> indices;
    const auto psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    if (source) {
        return Unpack_Indices(source, width, height, stride, Palette_Depth(psm), indices);
    }
    const auto base = static_cast<uint32_t>(bits(tex0, 0, 14));
    const auto buffer_width = static_cast<uint32_t>(bits(tex0, 14, 6));
    indices.resize(width * height);
    auto* out = indices.data();
    if (psm == PSMT8) {
        Read_T8(base, buffer_width, width, height, [&](uint8_t index) { *out++ = index; });
    }
    else {
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                *out++ = static_cast<uint8_t>(read_pixel(psm, base, buffer_width, x, y));
            }
        }
    }
    return indices.data();
}

template <uint32_t Psm>
void decode_run(uint32_t tbp, uint32_t tbw, uint32_t w, uint32_t h, const uint32_t* palette, uint64_t texa, uint32_t* out)
{
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t raw = read_pixel_in(g_vram, Psm, tbp, tbw, x & 2047, y & 2047);
            uint32_t c;
            if (Psm == PSMCT32 || Psm == PSMZ32) {
                c = raw;
            }
            else if (Psm == PSMCT24 || Psm == PSMZ24) {
                uint32_t a = (bits(texa, 15, 1) && raw == 0) ? 0 : static_cast<uint32_t>(bits(texa, 0, 8));
                c = raw | (a << 24);
            }
            else if (Psm == PSMCT16 || Psm == PSMCT16S || Psm == PSMZ16 || Psm == PSMZ16S) {
                c = expand16(raw, texa);
            }
            else {
                c = palette[raw];
            }
            *out++ = c;
        }
    }
}

void texture_palette(uint64_t tex0, uint64_t texa, uint32_t* palette)
{
    if (const auto depth = Palette_Depth(bits(tex0, 20, 6))) {
        for (uint32_t index = 0; index < (1u << depth); ++index) {
            palette[index] = clut_lookup(tex0, index, texa);
        }
    }
}

void decode_texture(uint64_t tex0, uint64_t texa, uint32_t w, uint32_t h, uint32_t* out)
{
    uint32_t palette[256];
    texture_palette(tex0, texa, palette);
    decode_texture_with(tex0, texa, w, h, palette, out);
}

void decode_texture_with(uint64_t tex0, uint64_t texa, uint32_t w, uint32_t h, const uint32_t* palette, uint32_t* out)
{
    uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
    uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    switch (psm) {
    case PSMCT32: decode_run<PSMCT32>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMCT24: decode_run<PSMCT24>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMCT16: decode_run<PSMCT16>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMCT16S: decode_run<PSMCT16S>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMT8: Read_T8(tbp, tbw, w, h, [&](uint8_t index) { *out++ = palette[index]; }); break;
    case PSMT4: decode_run<PSMT4>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMT8H: decode_run<PSMT8H>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMT4HL: decode_run<PSMT4HL>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMT4HH: decode_run<PSMT4HH>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMZ32: decode_run<PSMZ32>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMZ24: decode_run<PSMZ24>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMZ16: decode_run<PSMZ16>(tbp, tbw, w, h, palette, texa, out); break;
    case PSMZ16S: decode_run<PSMZ16S>(tbp, tbw, w, h, palette, texa, out); break;
    default: decode_run<PSMCT32>(tbp, tbw, w, h, palette, texa, out); break;
    }
}

uint32_t expand16(uint32_t c, uint64_t texa)
{
    uint32_t r = (c & 0x1f) << 3;
    uint32_t g = ((c >> 5) & 0x1f) << 3;
    uint32_t b = ((c >> 10) & 0x1f) << 3;
    uint32_t a;
    if (c & 0x8000) {
        a = static_cast<uint32_t>(bits(texa, 32, 8));
    }
    else {
        a = (bits(texa, 15, 1) && (c & 0x7fff) == 0) ? 0 : static_cast<uint32_t>(bits(texa, 0, 8));
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}

uint32_t pack16(uint32_t rgba)
{
    return ((rgba >> 3) & 0x1f) | (((rgba >> 11) & 0x1f) << 5) | (((rgba >> 19) & 0x1f) << 10) | ((rgba >> 31) << 15);
}

template <typename ReadFn>
void clut_load_impl(uint64_t tex0, uint64_t texclut, ReadFn&& read_pixel)
{
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t cpsm = static_cast<uint32_t>(bits(tex0, 51, 4));
    uint32_t csm = static_cast<uint32_t>(bits(tex0, 55, 1));
    uint32_t csa = static_cast<uint32_t>(bits(tex0, 56, 5));
    uint32_t cld = static_cast<uint32_t>(bits(tex0, 61, 3));
    const auto depth = Palette_Depth(psm);
    if (!depth) {
        return;
    }
    const bool t8 = depth == 8;
    const uint32_t count = 1u << depth;
    switch (cld) {
    case 0:
        return;
    case 1:
        break;
    case 2:
        g_cbp0 = cbp;
        break;
    case 3:
        g_cbp1 = cbp;
        break;
    case 4:
        if (g_cbp0 == cbp) {
            return;
        }
        g_cbp0 = cbp;
        break;
    case 5:
        if (g_cbp1 == cbp) {
            return;
        }
        g_cbp1 = cbp;
        break;
    default:
        return;
    }
    static const bool trace_clut = std::getenv("IMOQ_TRACE_CLUT") != nullptr;
    if (trace_clut) {
        ps2_log("[gs] clut load cbp %x cpsm %x csm %u csa %u cld %u (%s)", cbp, cpsm, csm, csa, cld, t8 ? "T8" : "T4");
    }
    if (csm) {
        // CSM2: 16-bit entries in a row of a PSMCT16 buffer, at (COU*16, COV) with width CBW.
        uint32_t cbw = static_cast<uint32_t>(bits(texclut, 0, 6));
        uint32_t cou = static_cast<uint32_t>(bits(texclut, 6, 6)) * 16;
        uint32_t cov = static_cast<uint32_t>(bits(texclut, 12, 10));
        uint32_t fmt = cpsm == PSMCT16S ? PSMCT16S : PSMCT16;
        for (uint32_t i = 0; i < count; i++) {
            g_clut[(csa * 16 + i) & 511] = static_cast<uint16_t>(read_pixel(fmt, cbp, cbw, (cou + i) & 2047, cov & 2047));
        }
        rehash_clut();
        return;
    }
    // Each 16-color CSM1 group is an 8x2 column, ordered left then right.
    const bool c32 = cpsm == PSMCT32 || cpsm == PSMCT24;
    for (uint32_t group = 0; group < count; group += 16) {
        const uint32_t x = (group & 16) / 2;
        const uint32_t y = (group / 32) * 2;
        if (c32) {
            const auto slot = t8 ? group : (csa & 15) * 16;
            for (uint32_t entry = 0; entry < 16; ++entry) {
                const auto color = read_pixel(PSMCT32, cbp, 1, x + (entry & 7), y + (entry >> 3));
                g_clut[slot + entry] = static_cast<uint16_t>(color);
                g_clut[slot + entry + 256] = static_cast<uint16_t>(color >> 16);
            }
        }
        else {
            const auto slot = (csa * 16 + group) & 511;
            const auto format = cpsm == PSMCT16S ? PSMCT16S : PSMCT16;
            for (uint32_t entry = 0; entry < 16; ++entry) {
                g_clut[slot + entry] = static_cast<uint16_t>(read_pixel(format, cbp, 1, x + (entry & 7), y + (entry >> 3)));
            }
        }
    }
    rehash_clut();
    static int dump_left = std::getenv("IMOQ_TRACE_CLUT") ? 6 : 0;
    if (dump_left > 0 && t8 && c32 && cbp == 0x39e8) {
        dump_left--;
        char line[1200];
        int len = 0;
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t e = g_clut[i] | (static_cast<uint32_t>(g_clut[i + 256]) << 16);
            len += std::snprintf(line + len, sizeof(line) - len, "%06x ", e & 0xffffff);
        }
        ps2_log("[gs] clut 39e8 entries 0-63 (bbggrr): %s", line);
    }
}

void clut_load(uint64_t tex0, uint64_t texclut)
{
    clut_load_impl(tex0, texclut, [](uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) {
        return read_pixel(psm, bp, bw, x, y);
    });
}

void clut_load_with(uint64_t tex0, uint64_t texclut, const std::function<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>& read_pixel)
{
    clut_load_impl(tex0, texclut, read_pixel);
}

uint32_t clut_lookup(uint64_t tex0, uint32_t index, uint64_t texa)
{
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t cpsm = static_cast<uint32_t>(bits(tex0, 51, 4));
    uint32_t csa = static_cast<uint32_t>(bits(tex0, 56, 5));
    const bool t4 = Palette_Depth(psm) == 4;
    if (cpsm == PSMCT32 || cpsm == PSMCT24) {
        uint32_t slot = (t4 ? (csa & 15) * 16 + index : index) & 255;
        return g_clut[slot] | (static_cast<uint32_t>(g_clut[slot + 256]) << 16);
    }
    uint32_t slot = (csa * 16 + index) & 511;
    return expand16(g_clut[slot], texa);
}

template <class Fn> void for_rect_blocks(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, Fn&& fn)
{
    int bpp = transfer_bpp(psm);
    int bw_px = bpp >= 24 ? 8 : bpp == 16 ? 16 : bpp == 8 ? 16 : 32; // block size in pixels
    int bh_px = bpp >= 24 ? 8 : bpp == 16 ? 8 : 16;
    for (int y = std::max(0, y0) & ~(bh_px - 1); y <= y1; y += bh_px) {
        for (int x = std::max(0, x0) & ~(bw_px - 1); x <= x1; x += bw_px) {
            uint32_t ux = static_cast<uint32_t>(x) & 2047, uy = static_cast<uint32_t>(y) & 2047;
            uint32_t block;
            switch (bpp) {
            case 32: case 24: block = word32(psm == PSMZ32 || psm == PSMZ24 ? kBlock32Z : kBlock32, bp, bw, ux, uy) >> 6; break;
            case 16: block = half16(psm == PSMCT16S ? kBlock16S : psm == PSMZ16 ? kBlock16Z : psm == PSMZ16S ? kBlock16SZ : kBlock16, bp, bw, ux, uy) >> 7; break;
            case 8: block = byte8(bp, bw, ux, uy) >> 8; break;
            default: block = nibble4(bp, bw, ux, uy) >> 9; break;
            }
            fn(block % kBlocks);
        }
    }
}

void rect_blocks(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, BlockSet& out)
{
    for_rect_blocks(psm, bp, bw, x0, y0, x1, y1, [&](uint32_t b) { out.set(b); });
}

void rect_blocks_mark(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, BlockSet& out, uint32_t* serial, uint32_t value)
{
    for_rect_blocks(psm, bp, bw, x0, y0, x1, y1, [&](uint32_t b) {
        out.set(b);
        serial[b] = value;
    });
}

void rect_block_list(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, std::vector<uint32_t>& out)
{
    out.clear();
    for_rect_blocks(psm, bp, bw, x0, y0, x1, y1, [&](uint32_t b) { out.push_back(b); });
}

void save_memory_state(std::FILE* f)
{
    std::fwrite(g_vram, sizeof(g_vram), 1, f);
    std::fwrite(g_clut, sizeof(g_clut), 1, f);
    std::fwrite(&g_clut_hash, sizeof(g_clut_hash), 1, f);
    std::fwrite(&g_trx, sizeof(g_trx), 1, f);
}

void save_unit_state(std::vector<uint8_t>& out)
{
    out.resize(sizeof(g_clut) + sizeof(g_clut_hash) + sizeof(g_trx) + 2 * sizeof(uint32_t));
    uint8_t* p = out.data();
    std::memcpy(p, g_clut, sizeof(g_clut));
    p += sizeof(g_clut);
    std::memcpy(p, &g_clut_hash, sizeof(g_clut_hash));
    p += sizeof(g_clut_hash);
    std::memcpy(p, &g_trx, sizeof(g_trx));
    p += sizeof(g_trx);
    std::memcpy(p, &g_cbp0, sizeof(uint32_t));
    std::memcpy(p + 4, &g_cbp1, sizeof(uint32_t));
}

void load_unit_state(const std::vector<uint8_t>& in)
{
    if (in.size() != sizeof(g_clut) + sizeof(g_clut_hash) + sizeof(g_trx) + 2 * sizeof(uint32_t)) {
        return;
    }
    const uint8_t* p = in.data();
    std::memcpy(g_clut, p, sizeof(g_clut));
    p += sizeof(g_clut);
    std::memcpy(&g_clut_hash, p, sizeof(g_clut_hash));
    p += sizeof(g_clut_hash);
    std::memcpy(&g_trx, p, sizeof(g_trx));
    p += sizeof(g_trx);
    std::memcpy(&g_cbp0, p, sizeof(uint32_t));
    std::memcpy(&g_cbp1, p + 4, sizeof(uint32_t));
}

bool load_memory_state(std::FILE* f)
{
    bool ok = std::fread(g_vram, sizeof(g_vram), 1, f) == 1;
    ok = ok && std::fread(g_clut, sizeof(g_clut), 1, f) == 1;
    ok = ok && std::fread(&g_clut_hash, sizeof(g_clut_hash), 1, f) == 1;
    ok = ok && std::fread(&g_trx, sizeof(g_trx), 1, f) == 1;
    for (uint32_t& g : g_page_gen) {
        g++; // invalidate anything decoded from the old contents
    }
    return ok;
}

} // namespace gs::detail

