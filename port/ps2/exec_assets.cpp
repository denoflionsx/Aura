#include "include/pc_exec_assets.h"
#include "include/pc_language.h"
#include "assets/iso.h"
#include "ps2/cdvd.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <algorithm>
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

// 16 glyphs per row, two pixels per byte.
int Glyph_Offset(int slot, int width, int height, int row = 0)
{
    return ((slot / 16 * height + row) * 16 + slot % 16) * width / 2;
}

void fill_glyph(uint8_t* sheet, bool large, int slot, unsigned codepoint)
{
    const int width = large ? 12 : 8;
    const int height = large ? 20 : 16;
    const auto& glyph = PC_FontGlyph(codepoint, large);
    for (int row = 0; row < height; ++row) {
        auto* target = sheet + Glyph_Offset(slot, width, height, row);
        for (int x = 0; x < width; ++x) {
            target[x / 2] |= (glyph.pixels[row][x] >> 4) << ((x & 1) * 4);
        }
    }
}

// The port uses the US symbol order. PAL puts those cells after the accented letters.
bool pal_font(uint32_t lsn, uint32_t size, bool small, uint8_t* out)
{
    const int width = small ? 8 : 12;
    const int height = small ? 16 : 20;
    std::vector<uint8_t> sheet(240 * height * width / 2);
    if (!read_file(lsn, size, small ? 0x101F80 : 0xFAF00, sheet.size(), sheet.data())) {
        return false;
    }
    constexpr int symbols[] = { 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 113, 141, 0, 0 };
    for (int index = 0; index < 112; ++index) {
        const int slot = index < 95 ? index : symbols[index - 95];
        const int offset = small && index == 108 ? 1 : 0;
        for (int row = 0; row < height; ++row) {
            const auto* source = sheet.data() + Glyph_Offset(slot, width, height, row);
            auto* target = out + Glyph_Offset(index, width, height, row);
            for (int column = 0; column < width / 2; ++column) {
                target[column] = column + offset < width / 2 ? source[column + offset] * 15 : 0;
            }
        }
    }
    return true;
}

// The JP and KR sheets center full-width Latin letters. Fit their ink before applying US spacing.
void half_width_font(const std::vector<uint8_t>& program, bool japanese, bool small, uint8_t* out)
{
    static constexpr unsigned short jp[] = {
        0, 9, 40, 83, 79, 82, 84, 38, 41, 42, 85, 59, 3, 60, 4, 30,
        203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 6, 7, 66, 64, 67, 8,
        86, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234,
        235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 45, 31, 46, 15, 17,
        13, 252, 253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265, 266,
        267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 47, 34, 48, 32, 3440,
        3441, 3442, 3443, 3444, 90, 97, 95, 62, 89, 89, 90, 90, 37,
    };
    static constexpr unsigned short kr_symbols[] = { 12, 419, 426, 433, 439, 423, 58, 65, 63, 30, 57, 57, 58, 58, 13 };
    const int height = small ? 16 : 20;
    const int width = small ? 14 : 20;
    const int cell = small ? 8 : 12;
    std::fill_n(out, 112 * height * cell / 2, 0);
    auto glyph = [&](int slot) {
        int start = japanese ? (small ? 0x115780 : 0x173880) : (small ? 0xF3600 : 0x155D00);
        if (japanese && slot >= 3440) {
            start = small ? 0x224180 : 0x21B800;
            slot -= 3440;
        }
        return program.data() + start + Glyph_Offset(slot, width, height);
    };
    for (int index = 1; index <= 108; ++index) {
        const int slot = japanese ? jp[index] : index >= 94 ? kr_symbols[index - 94] : index == 60 ? 11 : index + 191;
        const auto* source = glyph(slot);
        auto* target = out + Glyph_Offset(index, cell, height);
        // The star and slashed circle each span two cells.
        const bool wide = index == 104 || index == 106;
        const auto* slash = index == 106 ? glyph(japanese ? 30 : 206) : nullptr;
        int bearing = wide ? width / 2 - cell : -1;
        for (int column = 0; column < (wide ? width : width / 2); ++column) {
            const int shift = (column & 1) * 4;
            for (int row = 0; row < height; ++row) {
                const int offset = row * 8 * width + (wide ? column / 2 : column);
                const int pixels = source[offset];
                int ink = wide ? (pixels >> shift) & 15 : std::max(pixels >> 4, pixels & 15);
                if (slash) {
                    ink = std::max(ink, (slash[offset] >> shift) & 15);
                }
                if (ink < 3) {
                    continue;
                }
                if (!wide && bearing < 0) {
                    bearing = std::max(0, column - (index != 108));
                }
                const int x = column - bearing;
                target[row * 8 * cell + x / 2] |= std::min(ink / 3, 3) * 5 << ((x & 1) * 4);
            }
        }
        if (wide) {
            ++index;
        }
    }
    fill_glyph(out, !small, 109, 0xAE);
}

} // namespace

namespace ps2 {

// The Japanese Vol. 1/2 cutscene tables as the first launch built their banks (STREAM/STRJP.TBL:
// port/assets/jp_banks.cpp): u16 stream, u16 row, u32 offset, size and unpacked size per row.
extern "C" int PC_SetJpStreamRow(int code, int row, unsigned int ofs, unsigned int size, unsigned int gzip);
extern "C" void PC_SetJapaneseAudio();
extern "C" bool PC_SetStreamTables(const uint8_t* rows, size_t bytes);
bool load_stream_tables()
{
    uint32_t lsn, file_size;
    const auto region = assets::region_of_boot_file(cdvd_boot_file());
    const bool regional = !region.empty() && region != "us";
    if (!cdvd_find(regional ? "\\STREAM\\REGION.TBL;1" : "\\STREAM\\STRJP.TBL;1", &lsn, &file_size)) {
        return !regional;
    }
    if (!file_size || file_size % 16 || file_size > 65536) {
        return false;
    }
    std::vector<uint8_t> t(file_size);
    if (!read_file(lsn, file_size, 0, file_size, t.data())) {
        return false;
    }
    if (region == "jp") {
        PC_SetJapaneseAudio();
    }
    if (regional) {
        return PC_SetStreamTables(t.data(), t.size());
    }
    int n = 0;
    for (size_t at = 0; at + 16 <= t.size(); at += 16) {
        n += PC_SetJpStreamRow(le16(&t[at]), le16(&t[at + 2]), le32(&t[at + 4]), le32(&t[at + 8]), le32(&t[at + 12]));
    }
    ps2_log("[assets] the Japanese cutscene tables: %d rows from STRJP.TBL", n);
    return true;
}

bool load_executable_assets()
{
    auto& data = PC_Executable_Assets();
    const auto boot = cdvd_boot_file();
    const auto region = assets::region_of_boot_file(boot);
    data.JapaneseOnly = region == "jp";
    data.PalBase = region == "pal";
    uint32_t lsn, file_size;
    if (assets::volume_of_boot_file(boot) == 4) {
        const std::string path = "\\" + (data.PalBase ? "HACK.04E" : boot) + ";1";
        if (!cdvd_find(path.c_str(), &lsn, &file_size) || file_size > 32 * 1024 * 1024) {
            return false;
        }
        const uint32_t offset = data.JapaneseOnly ? 0x111980 : data.PalBase ? 0xF7100 : region == "kr" ? 0xEF800 : 0xEF400;
        if (!read_file(lsn, file_size, offset, sizeof(data.DisplayList), data.DisplayList)
            || !read_file(lsn, file_size, offset + sizeof(data.DisplayList), sizeof(data.VU0), data.VU0)) {
            return false;
        }
        if (data.JapaneseOnly || region == "kr") {
            if (file_size < (data.JapaneseOnly ? 0x224180u + 16 * 112 : 0x155D00u + 448 * 200)) {
                return false;
            }
            std::vector<uint8_t> program(file_size);
            if (!read_file(lsn, file_size, 0, file_size, program.data())) {
                return false;
            }
            half_width_font(program, data.JapaneseOnly, true, data.Font8x16);
            half_width_font(program, data.JapaneseOnly, false, data.Font12x20);
        }
        else if (data.PalBase) {
            if (!pal_font(lsn, file_size, false, data.Font12x20) || !pal_font(lsn, file_size, true, data.Font8x16)) {
                return false;
            }
        }
        else {
            if (!read_file(lsn, file_size, 0xF3200, sizeof(data.Font12x20), data.Font12x20)
                || !read_file(lsn, file_size, 0xF6680, sizeof(data.Font8x16), data.Font8x16)) {
                return false;
            }
            fill_glyph(data.Font8x16, false, 64, '`');
            fill_glyph(data.Font12x20, true, 64, '`');
        }
        ps2_log("[assets] loaded the VU0 init list and fonts from %s", path.c_str());
        return true;
    }
    if (!cdvd_find("\\SLUS_202.67;1", &lsn, &file_size)) {
        ps2_log("[assets] unsupported disc executable");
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

    if (main_size < 0x1F5600 + sizeof(data.Font8x16)
        || !read_file(lsn, file_size, main_offset + 0xDAC80, sizeof(data.DisplayList), data.DisplayList)
        || !read_file(lsn, file_size, main_offset + 0xDE790, sizeof(data.VU0), data.VU0)
        || !read_file(lsn, file_size, main_offset + 0x1F2180, sizeof(data.Font12x20), data.Font12x20)
        || !read_file(lsn, file_size, main_offset + 0x1F5600, sizeof(data.Font8x16), data.Font8x16)) {
        return false;
    }
    ps2_log("[assets] loaded the VU0 init list and fonts from SLUS_202.67");
    return true;
}

} // namespace ps2
