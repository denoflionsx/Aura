// Binary data the game links from its own executable: the VU0 init display list and
// microcode, and the two English font sheets (IMOQ_Decomp's `vu/` databin segments).
// They are game data, never committed, so the PC build reserves the symbols here and
// fills them at startup from SLUS_202.67 on the user's disc.
#include "ps2/cdvd.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <cstdint>
#include <cstring>
#include <vector>

// Same order and sizes as the retail image: system.cpp sizes the display list as
// ccInitDL_dsmE - ccInitDL_dsmS, so those two stay adjacent. In .bss, which is
// DMA-addressable (see memory.h).
#ifdef __EMSCRIPTEN__
// The web build: wasm's assembler wants a named section and each data symbol's size.
__asm__(".section .bss.imoq_exec,\"\",@\n"
        ".p2align 4\n"
        ".globl ccInitDL_dsmS\n"
        "ccInitDL_dsmS:\n"
        ".skip 0x3B10\n"
        ".size ccInitDL_dsmS, 0x3B10\n"
        ".globl ccInitDL_dsmE\n"
        ".globl mcVu0_Top\n"
        "ccInitDL_dsmE:\n"
        "mcVu0_Top:\n"
        ".skip 0x2F0\n"
        ".size ccInitDL_dsmE, 0x2F0\n"
        ".size mcVu0_Top, 0x2F0\n"
        ".p2align 4\n"
        ".globl ef12x20\n"
        "ef12x20:\n"
        ".skip 0x3480\n"
        ".size ef12x20, 0x3480\n"
        ".globl ef8x16\n"
        "ef8x16:\n"
        ".skip 0x1C00\n"
        ".size ef8x16, 0x1C00\n");
#else
__asm__(".bss\n"
        ".balign 16\n"
        ".globl ccInitDL_dsmS\n"
        "ccInitDL_dsmS:\n"
#ifdef _MSC_VER
        ".globl \"?ccInitDL_dsmS@@3IA\"\n"
        "\"?ccInitDL_dsmS@@3IA\":\n"
#endif
        ".space 0x3B10\n"
        ".globl ccInitDL_dsmE\n"
        ".globl mcVu0_Top\n"
        "ccInitDL_dsmE:\n"
        "mcVu0_Top:\n" // the VIF0 packet starts where the display list ends
#ifdef _MSC_VER
        ".globl \"?ccInitDL_dsmE@@3IA\"\n"
        ".globl \"?mcVu0_Top@@3IA\"\n"
        "\"?ccInitDL_dsmE@@3IA\":\n"
        "\"?mcVu0_Top@@3IA\":\n"
#endif
        ".space 0x2F0\n"
        ".balign 16\n"
        ".globl ef12x20\n"
        "ef12x20:\n"
#ifdef _MSC_VER
        ".globl \"?ef12x20@@3PADA\"\n"
        "\"?ef12x20@@3PADA\":\n"
#endif
        ".space 0x3480\n"
        ".globl ef8x16\n"
        "ef8x16:\n"
#ifdef _MSC_VER
        ".globl \"?ef8x16@@3PADA\"\n"
        "\"?ef8x16@@3PADA\":\n"
#endif
        ".space 0x1C00\n"
        ".text\n");
#endif

#ifdef IMOQ_BUILD_GAME
extern "C" {
extern unsigned char ccInitDL_dsmS[];
extern unsigned char ccInitDL_dsmE[];
extern unsigned char ef12x20[];
extern unsigned char ef8x16[];
}

namespace {

constexpr uint32_t kSectorSize = 2048;
constexpr uint32_t kMainAddress = 0x100000; // the main load image's base address

struct Asset {
    const char* name;
    unsigned char* dst;
    uint32_t image_offset; // within the main load image (Splat's ROM offset)
    uint32_t size;
};

const Asset kAssets[] = {
    { "ccInitDL_dsmS", ccInitDL_dsmS, 0xDAC80, 0x3B10 },
    { "ccInitDL_dsmE", ccInitDL_dsmE, 0xDE790, 0x2F0 },
    { "ef12x20", ef12x20, 0x1F2180, 0x3480 },
    { "ef8x16", ef8x16, 0x1F5600, 0x1C00 },
};

uint16_t le16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// Reads `size` bytes at byte `offset` of a disc file starting at `lsn`.
bool read_file(uint32_t lsn, uint32_t file_size, uint32_t offset, uint32_t size, void* dst)
{
    if (offset + size > file_size) {
        return false;
    }
    uint32_t first = offset / kSectorSize;
    uint32_t last = (offset + size + kSectorSize - 1) / kSectorSize;
    std::vector<uint8_t> buf((last - first) * kSectorSize);
    if (!ps2::cdvd_read_sectors(lsn + first, last - first, buf.data())) {
        return false;
    }
    std::memcpy(dst, buf.data() + (offset - first * kSectorSize), size);
    return true;
}

} // namespace

namespace ps2 {

// The same bytes in Quarantine's SLUS_205.64 (the four-volume game's executable), at these file
// offsets: it has no section headers to find them by.
const Asset kQuarantineAssets[] = {
    { "ccInitDL_dsmS", ccInitDL_dsmS, 0xEF400, 0x3B10 },
    { "ccInitDL_dsmE", ccInitDL_dsmE, 0xF2F10, 0x2F0 },
    { "ef12x20", ef12x20, 0xF3200, 0x3480 },
    { "ef8x16", ef8x16, 0xF6680, 0x1C00 },
};

// The Japanese Vol. 1/2 cutscene tables as the first launch built their banks (STREAM/STRJP.TBL:
// port/assets/jp_banks.cpp): u16 stream, u16 row, u32 offset, size and unpacked size per row.
extern "C" int PC_SetJpStreamRow(int code, int row, unsigned int ofs, unsigned int size, unsigned int gzip);
void load_jp_stream_tables()
{
    uint32_t lsn, file_size;
    if (!cdvd_find("\\STREAM\\STRJP.TBL;1", &lsn, &file_size) || !file_size || file_size % 16) {
        return;
    }
    std::vector<uint8_t> t(file_size);
    if (!read_file(lsn, file_size, 0, file_size, t.data())) {
        return;
    }
    int n = 0;
    for (size_t at = 0; at + 16 <= t.size(); at += 16) {
        n += PC_SetJpStreamRow(le16(&t[at]), le16(&t[at + 2]), le32(&t[at + 4]), le32(&t[at + 8]), le32(&t[at + 12]));
    }
    ps2_log("[assets] the Japanese cutscene tables: %d rows from STRJP.TBL", n);
}

bool load_executable_assets()
{
    load_jp_stream_tables();
    uint32_t lsn;
    uint32_t file_size;
    if (cdvd_find("\\SLUS_205.64;1", &lsn, &file_size)) {
        for (const Asset& a : kQuarantineAssets) {
            if (!read_file(lsn, file_size, a.image_offset, a.size, a.dst)) {
                ps2_log("[assets] could not read %s from SLUS_205.64", a.name);
                return false;
            }
        }
        ps2_log("[assets] loaded the VU0 init list and fonts from SLUS_205.64");
        return true;
    }
    if (!cdvd_find("\\SLUS_202.67;1", &lsn, &file_size)) {
        ps2_log("[assets] SLUS_202.67 not found on the disc (USA release required)");
        return false;
    }

    // ELF32 header -> section headers -> the section named "main".
    uint8_t eh[0x34];
    if (!read_file(lsn, file_size, 0, sizeof(eh), eh) || std::memcmp(eh, "\x7F" "ELF\x01\x01", 6) != 0) {
        ps2_log("[assets] SLUS_202.67 is not a little-endian ELF32 file");
        return false;
    }
    uint32_t shoff = le32(eh + 0x20);
    uint16_t shentsize = le16(eh + 0x2E);
    uint16_t shnum = le16(eh + 0x30);
    uint16_t shstrndx = le16(eh + 0x32);
    if (shentsize < 0x28 || shstrndx >= shnum) {
        ps2_log("[assets] SLUS_202.67 has an unexpected section table");
        return false;
    }
    std::vector<uint8_t> sh(static_cast<size_t>(shentsize) * shnum);
    if (!read_file(lsn, file_size, shoff, static_cast<uint32_t>(sh.size()), sh.data())) {
        return false;
    }
    const uint8_t* strsec = &sh[static_cast<size_t>(shstrndx) * shentsize];
    std::vector<char> names(le32(strsec + 0x14) + 1, '\0');
    if (!read_file(lsn, file_size, le32(strsec + 0x10), le32(strsec + 0x14), names.data())) {
        return false;
    }
    uint32_t main_offset = 0;
    uint32_t main_size = 0;
    bool found = false;
    for (uint16_t i = 0; i < shnum; i++) {
        const uint8_t* s = &sh[static_cast<size_t>(i) * shentsize];
        uint32_t name = le32(s);
        if (name < names.size() && std::strcmp(&names[name], "main") == 0 && le32(s + 0x0C) == kMainAddress) {
            main_offset = le32(s + 0x10);
            main_size = le32(s + 0x14);
            found = true;
            break;
        }
    }
    if (!found) {
        ps2_log("[assets] SLUS_202.67 has no main section at 0x%X", kMainAddress);
        return false;
    }

    for (const Asset& a : kAssets) {
        if (a.image_offset + a.size > main_size || !read_file(lsn, file_size, main_offset + a.image_offset, a.size, a.dst)) {
            ps2_log("[assets] could not read %s from SLUS_202.67", a.name);
            return false;
        }
    }
    ps2_log("[assets] loaded the VU0 init list and fonts from SLUS_202.67");
    return true;
}

} // namespace ps2
#endif
