#include "include/pc_exec_assets.h"
#include "ps2/cdvd.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace {

constexpr uint32_t kSectorSize = 2048;
constexpr uint32_t kMainAddress = 0x100000; // the main load image's base address

uint16_t le16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool read_file(uint32_t lsn, uint32_t file_size, uint32_t offset, uint32_t size, void* dst)
{
    if (offset > file_size || size > file_size - offset || !size) {
        return false;
    }
    uint32_t first = offset / kSectorSize;
    uint32_t last = (offset + size - 1) / kSectorSize + 1;
    std::vector<uint8_t> buf(static_cast<size_t>(last - first) * kSectorSize);
    if (!ps2::cdvd_read_sectors(lsn + first, last - first, buf.data())) {
        return false;
    }
    std::memcpy(dst, buf.data() + (offset - first * kSectorSize), size);
    return true;
}

} // namespace

namespace ps2 {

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
    auto& data = PC_Executable_Assets();
    struct Asset {
        const char* name;
        unsigned char* destination;
        uint32_t size;
        uint32_t infection_offset;
        uint32_t quarantine_offset;
    };
    const Asset assets[] = {
        { "display list", data.DisplayList, sizeof(data.DisplayList), 0xDAC80, 0xEF400 },
        { "VU0", data.VU0, sizeof(data.VU0), 0xDE790, 0xF2F10 },
        { "ef12x20", data.Font12x20, sizeof(data.Font12x20), 0x1F2180, 0xF3200 },
        { "ef8x16", data.Font8x16, sizeof(data.Font8x16), 0x1F5600, 0xF6680 },
    };
    uint32_t lsn;
    uint32_t file_size;
    if (cdvd_find("\\SLUS_205.64;1", &lsn, &file_size)) {
        for (const Asset& a : assets) {
            if (!read_file(lsn, file_size, a.quarantine_offset, a.size, a.destination)) {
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
    if (shentsize < 0x28 || shstrndx >= shnum || shoff > file_size || shnum > (file_size - shoff) / shentsize) {
        ps2_log("[assets] SLUS_202.67 has an unexpected section table");
        return false;
    }
    std::vector<uint8_t> sh(static_cast<size_t>(shentsize) * shnum);
    if (!read_file(lsn, file_size, shoff, static_cast<uint32_t>(sh.size()), sh.data())) {
        return false;
    }
    const uint8_t* strsec = &sh[static_cast<size_t>(shstrndx) * shentsize];
    uint32_t names_offset = le32(strsec + 0x10);
    uint32_t names_size = le32(strsec + 0x14);
    if (names_offset > file_size || names_size > file_size - names_offset) {
        return false;
    }
    std::vector<char> names(static_cast<size_t>(names_size) + 1, '\0');
    if (!read_file(lsn, file_size, names_offset, names_size, names.data())) {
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
    if (!found || main_offset > file_size || main_size > file_size - main_offset) {
        ps2_log("[assets] SLUS_202.67 has no main section at 0x%X", kMainAddress);
        return false;
    }

    for (const Asset& a : assets) {
        if (a.infection_offset + a.size > main_size || !read_file(lsn, file_size, main_offset + a.infection_offset, a.size, a.destination)) {
            ps2_log("[assets] could not read %s from SLUS_202.67", a.name);
            return false;
        }
    }
    ps2_log("[assets] loaded the VU0 init list and fonts from SLUS_202.67");
    return true;
}

} // namespace ps2
