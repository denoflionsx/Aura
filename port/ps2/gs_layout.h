// GS local memory layouts: block and column tables and the swizzled address of a pixel
// for each storage mode (shared by gs_memory.cpp and the rasterizer in gs.cpp, so the
// rasterizer's per-pixel accesses inline). See gs_memory.cpp for the layout notes.
#pragma once

#include "ps2/gs_internal.h"

#include <cstdint>

namespace gs::detail {

inline constexpr uint32_t kVramWords = kVramBytes / 4;

inline constexpr uint8_t kBlock32[4][8] = {
    { 0, 1, 4, 5, 16, 17, 20, 21 },
    { 2, 3, 6, 7, 18, 19, 22, 23 },
    { 8, 9, 12, 13, 24, 25, 28, 29 },
    { 10, 11, 14, 15, 26, 27, 30, 31 },
};
inline constexpr uint8_t kBlock32Z[4][8] = {
    { 24, 25, 28, 29, 8, 9, 12, 13 },
    { 26, 27, 30, 31, 10, 11, 14, 15 },
    { 16, 17, 20, 21, 0, 1, 4, 5 },
    { 18, 19, 22, 23, 2, 3, 6, 7 },
};
inline constexpr uint8_t kBlock16[8][4] = {
    { 0, 2, 8, 10 }, { 1, 3, 9, 11 }, { 4, 6, 12, 14 }, { 5, 7, 13, 15 },
    { 16, 18, 24, 26 }, { 17, 19, 25, 27 }, { 20, 22, 28, 30 }, { 21, 23, 29, 31 },
};
inline constexpr uint8_t kBlock16S[8][4] = {
    { 0, 2, 16, 18 }, { 1, 3, 17, 19 }, { 8, 10, 24, 26 }, { 9, 11, 25, 27 },
    { 4, 6, 20, 22 }, { 5, 7, 21, 23 }, { 12, 14, 28, 30 }, { 13, 15, 29, 31 },
};
inline constexpr uint8_t kBlock16Z[8][4] = {
    { 24, 26, 16, 18 }, { 25, 27, 17, 19 }, { 28, 30, 20, 22 }, { 29, 31, 21, 23 },
    { 8, 10, 0, 2 }, { 9, 11, 1, 3 }, { 12, 14, 4, 6 }, { 13, 15, 5, 7 },
};
inline constexpr uint8_t kBlock16SZ[8][4] = {
    { 24, 26, 8, 10 }, { 25, 27, 9, 11 }, { 16, 18, 0, 2 }, { 17, 19, 1, 3 },
    { 28, 30, 12, 14 }, { 29, 31, 13, 15 }, { 20, 22, 4, 6 }, { 21, 23, 5, 7 },
};
inline constexpr uint8_t kBlock8[4][8] = {
    { 0, 1, 4, 5, 16, 17, 20, 21 },
    { 2, 3, 6, 7, 18, 19, 22, 23 },
    { 8, 9, 12, 13, 24, 25, 28, 29 },
    { 10, 11, 14, 15, 26, 27, 30, 31 },
};
inline constexpr uint8_t kBlock4[8][4] = {
    { 0, 2, 8, 10 }, { 1, 3, 9, 11 }, { 4, 6, 12, 14 }, { 5, 7, 13, 15 },
    { 16, 18, 24, 26 }, { 17, 19, 25, 27 }, { 20, 22, 28, 30 }, { 21, 23, 29, 31 },
};

// Pixel offsets within a block: words (32-bit), halfwords (16), bytes (8), nibbles (4).
struct ColumnTables {
    uint8_t c32[8][8];
    uint8_t c16[8][16];
    uint8_t c8[16][16];
    uint16_t c4[16][32];

    ColumnTables()
    {
        static const uint8_t row32[2][8] = { { 0, 1, 4, 5, 8, 9, 12, 13 }, { 2, 3, 6, 7, 10, 11, 14, 15 } };
        static const uint8_t row16[16] = { 0, 2, 8, 10, 16, 18, 24, 26, 1, 3, 9, 11, 17, 19, 25, 27 };
        static const uint8_t row8[16] = { 0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54 };
        static const uint8_t row4[32] = { 0, 8, 32, 40, 64, 72, 96, 104, 2, 10, 34, 42, 66, 74, 98, 106,
            4, 12, 36, 44, 68, 76, 100, 108, 6, 14, 38, 46, 70, 78, 102, 110 };
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                c32[y][x] = static_cast<uint8_t>((y >> 1) * 16 + row32[y & 1][x]);
            }
            for (int x = 0; x < 16; x++) {
                c16[y][x] = static_cast<uint8_t>((y >> 1) * 32 + (y & 1) * 4 + row16[x]);
            }
        }
        // 8- and 4-bit columns are 4 rows; rows 2-3 of even columns (and 0-1 of odd ones)
        // take the other half of each 8-pixel group and the next byte (nibble) lane.
        for (int y = 0; y < 16; y++) {
            int col = y >> 2;
            int r = y & 3;
            int swap = ((r >> 1) ^ (col & 1)) ? 4 : 0;
            for (int x = 0; x < 16; x++) {
                c8[y][x] = static_cast<uint8_t>(col * 64 + (r >> 1) + (r & 1) * 8 + row8[x ^ swap]);
            }
            for (int x = 0; x < 32; x++) {
                c4[y][x] = static_cast<uint16_t>(col * 128 + (r >> 1) + (r & 1) * 16 + row4[x ^ swap]);
            }
        }
    }
};
inline const ColumnTables kCol;

inline uint32_t word32(const uint8_t (*bt)[8], uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 6) + (y >> 5) * bw;
    uint32_t blk = bp + page * 32 + bt[(y >> 3) & 3][(x >> 3) & 7];
    return (blk * 64 + kCol.c32[y & 7][x & 7]) & (kVramWords - 1);
}

inline uint32_t half16(const uint8_t (*bt)[4], uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 6) + (y >> 6) * bw;
    uint32_t blk = bp + page * 32 + bt[(y >> 3) & 7][(x >> 4) & 3];
    return (blk * 128 + kCol.c16[y & 7][x & 15]) & (kVramBytes / 2 - 1);
}

inline uint32_t byte8(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 7) + (y >> 6) * (bw >> 1);
    uint32_t blk = bp + page * 32 + kBlock8[(y >> 4) & 3][(x >> 4) & 7];
    return (blk * 256 + kCol.c8[y & 15][x & 15]) & (kVramBytes - 1);
}

inline uint32_t nibble4(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 7) + (y >> 7) * (bw >> 1);
    uint32_t blk = bp + page * 32 + kBlock4[(y >> 4) & 7][(x >> 5) & 3];
    return (blk * 512 + kCol.c4[y & 15][x & 31]) & (kVramBytes * 2 - 1);
}

} // namespace gs::detail
