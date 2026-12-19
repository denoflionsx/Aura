// The game's saves in and out of the formats PS2 tools use (--import-saves, --export-saves).
//
// The port keeps a save as plain files: the card is a folder (libmc.cpp: memcard/, or
// $IMOQ_MEMCARD), the game's saves its folder BASLUS-20564DOTHACK (ps2::kSaveDir; the system file of that name,
// dhdata01-12, the icons). What comes in:
//   - a PS2 memory card image (.ps2, PCSX2's and the raw dumps tools make: 8 MB of 512-byte pages,
//     with or without each page's 16 bytes of ECC), its file system read for the game's folder;
//   - an EMS/uLaunchELF export of one folder (.psu): a header per entry, files padded to 1 KB;
//   - a folder (PCSX2's folder memory cards, a copy of another install's card): the game's folder
//     found in it or under it.
// The folder already on the card is moved aside first, to memcard-backup/<time>/ next to it.
// What goes out: the game's folder as a .psu, which PCSX2 (the memory card manager) and real
// PS2 tools import.
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace ps2 {
fs::path memcard_root(); // libmc.cpp
}

namespace {

constexpr const char* kGameDir = ps2::kSaveDir;
constexpr const char* kSaveFolders[] = { "BASLUS-20267DOTHACK", "BASLUS-20562DOTHACK", "BASLUS-20563DOTHACK", kGameDir };

using Files = std::map<std::string, std::vector<uint8_t>>; // the game folder's files by name

size_t Save_Volume(const std::string& name)
{
    for (size_t index = 0; index < std::size(kSaveFolders); index++) {
        if (name == kSaveFolders[index]) {
            return index + 1;
        }
    }
    return 0;
}

uint16_t u16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}

uint32_t u32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24);
}

// Retail slots already use Aura's layout. Only the system file takes the destination folder's name.
bool Normalize_Saves(Files* files, const std::string& folder, std::string* err)
{
    constexpr int info_size = 0x1c; // ccSaveDataInfo
    auto table = files->extract(folder);
    if (table.empty() || table.mapped().size() != 12 * info_size || files->count(kGameDir)) {
        *err = "missing or invalid system file in " + folder;
        return false;
    }
    for (int index = 0; index < 12; index++) {
        const uint8_t* info = table.mapped().data() + info_size * index;
        if (info[0] == 0) {
            continue;
        }
        char name[16];
        std::snprintf(name, sizeof(name), "dhdata%02d", index + 1);
        auto slot = files->find(name);
        if (info[0] != 1 || slot == files->end()) {
            *err = std::string("invalid slot or missing file: ") + name;
            return false;
        }
        const auto& data = slot->second;
        uint16_t sum = 0;
        for (uint8_t byte : data) {
            sum = static_cast<uint16_t>(sum + byte);
        }
        if ((data.size() != 0x8530 && data.size() != ps2::kSaveSlotFileSize) || sum != u16(info + 0x16)) {
            *err = std::string("wrong size or checksum: ") + name;
            return false;
        }
    }
    table.key() = kGameDir;
    files->insert(std::move(table));
    ps2_log("[mc] import: using %s", folder.c_str());
    return true;
}

bool read_all(const fs::path& path, std::vector<uint8_t>* out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        return false;
    }
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// Directory entries (the card's and a .psu's share the layout): 512 bytes.
constexpr int kEntrySize = 512;
constexpr uint16_t kModeExists = 0x8000;
constexpr uint16_t kModeDir = 0x0020;
constexpr uint16_t kModeFile = 0x0010;

struct Entry {
    uint16_t mode = 0;
    uint32_t length = 0;  // bytes for a file, entries for a directory
    uint32_t cluster = 0; // first cluster (the card)
    std::string name;
};

Entry entry_at(const uint8_t* p)
{
    Entry e;
    e.mode = u16(p);
    e.length = u32(p + 4);
    e.cluster = u32(p + 0x10);
    char name[33] = {};
    std::memcpy(name, p + 0x40, 32);
    e.name = name;
    return e;
}

// ---- A memory card image ----

class Card {
public:
    bool open(std::vector<uint8_t> image, std::string* err)
    {
        m_img = std::move(image);
        if (m_img.size() < 0x200 || std::memcmp(m_img.data(), "Sony PS2 Memory Card Format ", 28) != 0) {
            *err = "not a PS2 memory card image (no superblock)";
            return false;
        }
        const uint8_t* sb = m_img.data();
        m_page = u16(sb + 0x28);
        m_ppc = u16(sb + 0x2A);
        uint32_t clusters = u32(sb + 0x30);
        m_alloc_offset = u32(sb + 0x34);
        m_root = u32(sb + 0x3C);
        for (int i = 0; i < 32; i++) {
            m_ifc[i] = u32(sb + 0x50 + 4 * i);
        }
        if (m_page == 0 || m_ppc == 0 || m_page > 4096) {
            *err = "the superblock's page size makes no sense";
            return false;
        }
        // Raw pages carry 16 bytes of ECC per 512 (PCSX2's .ps2 does), dumps sometimes not.
        size_t plain = static_cast<size_t>(clusters) * m_ppc * m_page;
        m_raw_page = m_img.size() >= plain + plain / 32 ? m_page + m_page / 32 : m_page;
        m_cluster_bytes = static_cast<size_t>(m_page) * m_ppc;
        return true;
    }

    // The game folder's files.
    bool game_files(Files* out, std::string* err)
    {
        std::vector<Entry> root;
        if (!directory(m_root, 0, &root, err)) {
            return false;
        }
        std::string seen;
        Entry selected;
        for (const Entry& e : root) {
            if (!(e.mode & kModeExists) || !(e.mode & kModeDir) || e.name == "." || e.name == "..") {
                continue;
            }
            seen += (seen.empty() ? "" : ", ") + e.name;
            if (Save_Volume(e.name) > Save_Volume(selected.name)) {
                selected = e;
            }
        }
        if (selected.name.empty()) {
            *err = "the card has no .hack folder (it has: " + (seen.empty() ? "nothing" : seen) + ")";
            return false;
        }
        std::vector<Entry> files;
        if (!directory(selected.cluster, selected.length, &files, err)) {
            return false;
        }
        for (const Entry& f : files) {
            if ((f.mode & kModeExists) && (f.mode & kModeFile)) {
                std::vector<uint8_t> data;
                if (!chain(f.cluster, f.length, &data, err)) {
                    return false;
                }
                (*out)[f.name] = std::move(data);
            }
        }
        return Normalize_Saves(out, selected.name, err);
    }

private:
    // Cluster c (absolute) into out, or false past the image's end.
    bool cluster(uint32_t c, uint8_t* out)
    {
        for (int p = 0; p < m_ppc; p++) {
            size_t at = (static_cast<size_t>(c) * m_ppc + p) * m_raw_page;
            if (at + m_page > m_img.size()) {
                return false;
            }
            std::memcpy(out + static_cast<size_t>(p) * m_page, m_img.data() + at, m_page);
        }
        return true;
    }

    // The FAT entry of allocatable cluster c: through the indirect list, then the FAT's cluster.
    bool fat(uint32_t c, uint32_t* next)
    {
        const uint32_t per = static_cast<uint32_t>(m_cluster_bytes / 4);
        uint32_t fat_cluster = c / per;
        uint32_t ifc = fat_cluster / per;
        if (ifc >= 32) {
            return false;
        }
        std::vector<uint8_t> buf(m_cluster_bytes);
        if (!cluster(m_ifc[ifc], buf.data())) {
            return false;
        }
        uint32_t fat_abs = u32(&buf[(fat_cluster % per) * 4]);
        if (!cluster(fat_abs, buf.data())) {
            return false;
        }
        *next = u32(&buf[(c % per) * 4]);
        return true;
    }

    // The chain from allocatable cluster first, `bytes` of it.
    bool chain(uint32_t first, size_t bytes, std::vector<uint8_t>* out, std::string* err)
    {
        out->clear();
        std::vector<uint8_t> buf(m_cluster_bytes);
        uint32_t c = first;
        size_t guard = m_img.size() / m_cluster_bytes + 1;
        while (out->size() < bytes) {
            if (guard-- == 0 || !cluster(m_alloc_offset + c, buf.data())) {
                *err = "a file's clusters run past the card";
                return false;
            }
            size_t take = std::min(m_cluster_bytes, bytes - out->size());
            out->insert(out->end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(take));
            if (out->size() >= bytes) {
                break;
            }
            uint32_t next;
            if (!fat(c, &next) || !(next & 0x80000000u) || (next & 0x7FFFFFFFu) == 0x7FFFFFFFu) {
                *err = "a file's cluster chain ends early";
                return false;
            }
            c = next & 0x7FFFFFFFu;
        }
        return true;
    }

    // A directory's entries; count 0 reads it from its "." entry (the root's).
    bool directory(uint32_t first, uint32_t count, std::vector<Entry>* out, std::string* err)
    {
        std::vector<uint8_t> head;
        if (!chain(first, kEntrySize, &head, err)) {
            return false;
        }
        if (count == 0) {
            count = entry_at(head.data()).length;
        }
        if (count == 0 || count > 4096) {
            *err = "a directory's entry count makes no sense";
            return false;
        }
        std::vector<uint8_t> data;
        if (!chain(first, static_cast<size_t>(count) * kEntrySize, &data, err)) {
            return false;
        }
        for (uint32_t i = 0; i < count; i++) {
            out->push_back(entry_at(&data[static_cast<size_t>(i) * kEntrySize]));
        }
        return true;
    }

    std::vector<uint8_t> m_img;
    int m_page = 512, m_ppc = 2;
    size_t m_raw_page = 512, m_cluster_bytes = 1024;
    uint32_t m_alloc_offset = 0, m_root = 0;
    uint32_t m_ifc[32] = {};
};

// ---- A .psu ----

bool psu_files(const std::vector<uint8_t>& img, Files* out, std::string* err)
{
    if (img.size() < 3 * kEntrySize) {
        *err = "too short for a .psu";
        return false;
    }
    Entry dir = entry_at(img.data());
    if (!(dir.mode & kModeDir) || dir.length < 2) {
        *err = "not a .psu (its first entry isn't a folder)";
        return false;
    }
    if (!Save_Volume(dir.name)) {
        *err = "this .psu holds " + dir.name + ", not a .hack folder";
        return false;
    }
    size_t at = kEntrySize;
    for (uint32_t i = 0; i < dir.length; i++) {
        if (at + kEntrySize > img.size()) {
            *err = "the .psu ends early";
            return false;
        }
        Entry e = entry_at(&img[at]);
        at += kEntrySize;
        if (!(e.mode & kModeFile)) {
            continue; // "." and ".."
        }
        if (at + e.length > img.size()) {
            *err = "the .psu ends inside " + e.name;
            return false;
        }
        (*out)[e.name] = std::vector<uint8_t>(img.begin() + static_cast<std::ptrdiff_t>(at), img.begin() + static_cast<std::ptrdiff_t>(at + e.length));
        at += (e.length + 1023) / 1024 * 1024;
    }
    return Normalize_Saves(out, dir.name, err);
}

// ---- A folder ----

bool folder_files(const fs::path& path, Files* out, std::string* err, bool importing)
{
    std::error_code ec;
    fs::path dir;
    const fs::path source = path.has_filename() ? path : path.parent_path();
    if (Save_Volume(source.filename().string())) {
        dir = source;
    }
    else {
        for (fs::recursive_directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_directory(ec) && Save_Volume(it->path().filename().string()) > Save_Volume(dir.filename().string())) {
                dir = it->path();
                if (dir.filename() == kGameDir) {
                    break;
                }
            }
            if (it.depth() > 3) {
                it.disable_recursion_pending();
            }
        }
    }
    if (dir.empty() || ec || !fs::is_directory(dir, ec)) {
        *err = "can't find a .hack folder in " + path.string();
        return false;
    }
    for (const fs::directory_entry& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file(ec)) {
            std::vector<uint8_t> data;
            if (!read_all(e.path(), &data)) {
                *err = "can't read " + e.path().string();
                return false;
            }
            (*out)[e.path().filename().string()] = std::move(data);
        }
    }
    if (ec) {
        *err = "can't read " + dir.string();
        return false;
    }
    return !importing || Normalize_Saves(out, dir.filename().string(), err);
}

std::string stamp()
{
    std::time_t t = std::time(nullptr);
    std::tm tm {};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &tm);
    return buf;
}

// A PS2 date: unused, seconds, minutes, hours, day, month, year (16 bits).
void put_time(uint8_t* p, std::time_t t)
{
    std::tm tm {};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    p[0] = 0;
    p[1] = static_cast<uint8_t>(tm.tm_sec);
    p[2] = static_cast<uint8_t>(tm.tm_min);
    p[3] = static_cast<uint8_t>(tm.tm_hour);
    p[4] = static_cast<uint8_t>(tm.tm_mday);
    p[5] = static_cast<uint8_t>(tm.tm_mon + 1);
    uint16_t year = static_cast<uint16_t>(tm.tm_year + 1900);
    p[6] = static_cast<uint8_t>(year);
    p[7] = static_cast<uint8_t>(year >> 8);
}

void put_entry(std::vector<uint8_t>* out, uint16_t mode, uint32_t length, const std::string& name)
{
    uint8_t e[kEntrySize] = {};
    e[0] = static_cast<uint8_t>(mode);
    e[1] = static_cast<uint8_t>(mode >> 8);
    for (int i = 0; i < 4; i++) {
        e[4 + i] = static_cast<uint8_t>(length >> (8 * i));
    }
    std::time_t now = std::time(nullptr);
    put_time(e + 0x08, now);
    put_time(e + 0x18, now);
    std::memcpy(e + 0x40, name.data(), std::min<size_t>(name.size(), 31));
    out->insert(out->end(), e, e + kEntrySize);
}

} // namespace

namespace ps2 {

int import_saves(const std::string& from)
{
    std::error_code ec;
    fs::path src(from);
    Files files;
    std::string err;
    bool ok;
    if (fs::is_directory(src, ec)) {
        ok = folder_files(src, &files, &err, true);
    }
    else {
        std::vector<uint8_t> img;
        if (!read_all(src, &img)) {
            ps2_log("[mc] import: can't read %s", from.c_str());
            return 1;
        }
        bool blank = img.size() >= 0x200 && std::all_of(img.begin(), img.begin() + 0x200, [](uint8_t b) { return b == 0xFF || b == 0; });
        if (blank) {
            ps2_log("[mc] import: %s is a blank memory card (never formatted: nothing saved on it)", from.c_str());
            return 1;
        }
        if (img.size() >= 28 && std::memcmp(img.data(), "Sony PS2 Memory Card Format ", 28) == 0) {
            Card card;
            ok = card.open(std::move(img), &err) && card.game_files(&files, &err);
        }
        else {
            ok = psu_files(img, &files, &err);
        }
    }
    if (!ok) {
        ps2_log("[mc] import: %s: %s", from.c_str(), err.c_str());
        return 1;
    }
    // The file names come from the import file: plain names only (no separators, no "..", no drive),
    // checked before the saves there are moved aside.
    for (const auto& [name, data] : files) {
        bool plain = !name.empty() && name != "." && name != ".." && name.find_first_of("/\\:") == std::string::npos;
        for (unsigned char c : name) {
            plain &= c >= 0x20 && c < 0x7F;
        }
        if (!plain) {
            ps2_log("[mc] import: the file name '%s' in it isn't a plain file name: nothing imported", name.c_str());
            return 1;
        }
    }
    const fs::path root = memcard_root();
    const fs::path dest = root / kGameDir;
    const std::string timestamp = stamp();
    const fs::path staged = root / ("import-" + timestamp);
    if (!fs::create_directories(staged, ec)) {
        ps2_log("[mc] import: can't create %s", staged.string().c_str());
        return 1;
    }
    int saves = 0;
    for (const auto& [name, data] : files) {
        std::ofstream f(staged / name, std::ios::binary);
        f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        f.close();
        if (!f) {
            ps2_log("[mc] import: can't write %s", (staged / name).string().c_str());
            fs::remove_all(staged, ec);
            return 1;
        }
        saves += name.rfind("dhdata", 0) == 0;
    }
    fs::path backup;
    if (fs::exists(dest, ec)) {
        backup = fs::absolute(root, ec).parent_path() / "memcard-backup" / timestamp / kGameDir;
        fs::create_directories(backup.parent_path(), ec);
        fs::rename(dest, backup, ec);
        if (ec) {
            ps2_log("[mc] import: can't move the saves already there aside (%s): %s", dest.string().c_str(), ec.message().c_str());
            fs::remove_all(staged, ec);
            return 1;
        }
        ps2_log("[mc] import: the saves that were there are now in %s", backup.string().c_str());
    }
    fs::rename(staged, dest, ec);
    if (ec) {
        ps2_log("[mc] import: can't install %s: %s", dest.string().c_str(), ec.message().c_str());
        if (!backup.empty()) {
            fs::rename(backup, dest, ec);
        }
        fs::remove_all(staged, ec);
        return 1;
    }
    ps2_log("[mc] import: %d files (%d saves) from %s into %s", static_cast<int>(files.size()), saves, from.c_str(), dest.string().c_str());
    return 0;
}

int export_saves(const std::string& to)
{
    Files files;
    std::string err;
    if (!folder_files(memcard_root() / kGameDir, &files, &err, false)) {
        ps2_log("[mc] export: %s", err.c_str());
        return 1;
    }
    std::vector<uint8_t> out;
    put_entry(&out, 0x8427, static_cast<uint32_t>(files.size() + 2), kGameDir);
    put_entry(&out, 0x8427, 0, ".");
    put_entry(&out, 0x8427, 0, "..");
    for (const auto& [name, data] : files) {
        put_entry(&out, 0x8497, static_cast<uint32_t>(data.size()), name);
        out.insert(out.end(), data.begin(), data.end());
        out.resize(out.size() + (1024 - data.size() % 1024) % 1024, 0xFF); // (each file's data padded to 1 KB)
    }
    std::ofstream f(to, std::ios::binary);
    f.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    f.close();
    if (!f) {
        ps2_log("[mc] export: can't write %s", to.c_str());
        return 1;
    }
    ps2_log("[mc] export: %d files into %s (import it with PCSX2's memory card manager or a PS2 tool)", static_cast<int>(files.size()), to.c_str());
    return 0;
}

} // namespace ps2
