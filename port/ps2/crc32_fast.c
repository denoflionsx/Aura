/* CRC-32 (zip's) eight bytes at a time ("slice-by-8"), for miniz (USE_EXTERNAL_MZCRC): its own
   reads one byte per table lookup, and the base archive checksums several gigabytes on one thread. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static uint32_t g_table[8][256];

__attribute__((constructor)) static void build_tables(void) /* (at load: no thread races to build it) */
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) {
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        g_table[0][i] = c;
    }
    for (uint32_t i = 0; i < 256; i++) {
        for (int t = 1; t < 8; t++) {
            g_table[t][i] = (g_table[t - 1][i] >> 8) ^ g_table[0][g_table[t - 1][i] & 0xFF];
        }
    }
}

unsigned long mz_crc32(unsigned long crc, const unsigned char* ptr, size_t len)
{
    if (!ptr) {
        return 0; /* (zlib's: the initial value) */
    }
    uint32_t c = ~(uint32_t)crc;
    while (len && ((uintptr_t)ptr & 7)) {
        c = g_table[0][(c ^ *ptr++) & 0xFF] ^ (c >> 8);
        len--;
    }
    while (len >= 8) {
        uint32_t a, b;
        memcpy(&a, ptr, 4);
        memcpy(&b, ptr + 4, 4);
        a ^= c; /* (little-endian: the targets are x64) */
        c = g_table[7][a & 0xFF] ^ g_table[6][(a >> 8) & 0xFF] ^ g_table[5][(a >> 16) & 0xFF] ^ g_table[4][a >> 24]
            ^ g_table[3][b & 0xFF] ^ g_table[2][(b >> 8) & 0xFF] ^ g_table[1][(b >> 16) & 0xFF] ^ g_table[0][b >> 24];
        ptr += 8;
        len -= 8;
    }
    while (len--) {
        c = g_table[0][(c ^ *ptr++) & 0xFF] ^ (c >> 8);
    }
    return ~c;
}
