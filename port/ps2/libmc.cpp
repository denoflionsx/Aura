// libmc over a host directory. Port 0 holds an 8 MB card whose root is `memcard/` in the
// working directory (or $IMOQ_MEMCARD); port 1 is empty. The PS2 library is asynchronous:
// a call returns 0 once queued and sceMcSync reports its result. Here every call completes
// at once and sceMcSync hands the result over a single time, then reports idle.
#include "include/pc_frames.h"
#include "ps2/memory.h"
#include "ps2/game_hooks.h"
#include "ps2/ps2_log.h"
#include "ps2/ps2.h"
#include "ps2/savedata.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "libmc.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Function numbers sceMcSync reports in *cmd.
enum : int {
    kFuncGetInfo = 0x01,
    kFuncOpen = 0x02,
    kFuncClose = 0x03,
    kFuncRead = 0x05,
    kFuncWrite = 0x06,
    kFuncFlush = 0x0A,
    kFuncMkdir = 0x0B,
    kFuncChdir = 0x0C,
    kFuncGetDir = 0x0D,
    kFuncDelete = 0x0F,
    kFuncFormat = 0x10,
};

// Results.
constexpr int kResChangedCard = -1; // first GetInfo after a card appears
constexpr int kResFullDevice = -3;  // a write that didn't all go to the file (disk full, locked, ...)
constexpr int kResNoEntry = -4;     // missing file or directory; also "directory exists" for Mkdir
constexpr int kResDenied = -5;
constexpr int kResTooManyFiles = -7;
constexpr int kResNoCard = -10;

constexpr int kSyncFinished = 1;
constexpr int kSyncIdle = -1;

constexpr int kCardClusters = 8000; // free space is reported in 1 KB clusters

// Open flags (sceMcOpen mode).
constexpr int kRead = 1;
constexpr int kWrite = 2;
constexpr int kCreate = 0x200;
constexpr int kTrunc = 0x400; // (SCE_TRUNC: the file cut to nothing first)

// sceMcTblGetDir.AttrFile.
constexpr unsigned short kAttrFile = 0x8497;
constexpr unsigned short kAttrDir = 0x8427;

struct File {
    std::FILE* f = nullptr;
    bool failed = false; // a write since it opened didn't all reach the file (reported by Flush and Close)
};

std::mutex g_mutex;
bool g_pending;
int g_pending_cmd;
int g_pending_result;
bool g_seen_card;
std::string g_cwd = "/";
std::vector<File> g_files(16);

void finish(int cmd, int result)
{
    g_pending = true;
    g_pending_cmd = cmd;
    g_pending_result = result;
}

fs::path card_root()
{
    const char* env = std::getenv("IMOQ_MEMCARD");
    return fs::path(env && *env ? env : "memcard");
}

// Resolves a card path ("/DIR/file", or relative to the current directory) into its
// normalized absolute form on the card, e.g. "/BASLUS-20564DOTHACK/dhdata01".
std::string card_path(const char* name)
{
    std::string in = name ? name : "";
    std::string full = (!in.empty() && in[0] == '/') ? in : g_cwd + "/" + in;
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= full.size()) {
        size_t j = full.find_first_of("/\\", i);
        if (j == std::string::npos) {
            j = full.size();
        }
        std::string part = full.substr(i, j - i);
        if (part == "..") {
            if (!parts.empty()) {
                parts.pop_back();
            }
        }
        else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        i = j + 1;
    }
    std::string out;
    for (const std::string& p : parts) {
        out += "/" + p;
    }
    return out.empty() ? "/" : out;
}

fs::path host_path(const std::string& card)
{
    return card_root() / fs::path(card.substr(1));
}

void migrate_wide_saves();

bool card_present(int port)
{
    if (port != 0) {
        return false;
    }
    std::error_code ec;
    fs::create_directories(card_root(), ec);
    static bool migrated = false; // (before the game's first look at the card, whatever it is)
    if (!migrated) {
        migrated = true;
        migrate_wide_saves();
    }
    return fs::is_directory(card_root(), ec);
}

int used_clusters()
{
    std::error_code ec;
    int used = 0;
    for (fs::recursive_directory_iterator it(card_root(), ec), end; !ec && it != end; it.increment(ec)) {
        used += 1; // directory entry
        if (it->is_regular_file(ec)) {
            used += static_cast<int>((it->file_size(ec) + 1023) / 1024);
        }
    }
    return used;
}

// libmc wildcards: '*' matches any run, '?' one character.
bool wildcard(const char* pat, const char* s)
{
    if (*pat == '\0') {
        return *s == '\0';
    }
    if (*pat == '*') {
        return wildcard(pat + 1, s) || (*s && wildcard(pat, s + 1));
    }
    return *s && (*pat == '?' || *pat == *s) && wildcard(pat + 1, s + 1);
}

void set_date(sceMcStDateTime* d, std::time_t t)
{
    std::tm tm {};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    d->Resv2 = 0;
    d->Sec = static_cast<unsigned char>(tm.tm_sec);
    d->Min = static_cast<unsigned char>(tm.tm_min);
    d->Hour = static_cast<unsigned char>(tm.tm_hour);
    d->Day = static_cast<unsigned char>(tm.tm_mday);
    d->Month = static_cast<unsigned char>(tm.tm_mon + 1);
    d->Year = static_cast<unsigned short>(tm.tm_year + 1900);
}

void fill_entry(sceMcTblGetDir* e, const char* name, bool dir, uint64_t size)
{
    std::memset(e, 0, sizeof(*e));
    set_date(&e->_Create, std::time(nullptr));
    e->_Modify = e->_Create;
    e->FileSizeByte = static_cast<unsigned int>(size);
    e->AttrFile = dir ? kAttrDir : kAttrFile;
    std::strncpy(reinterpret_cast<char*>(e->EntryName), name, sizeof(e->EntryName) - 1);
}

File* file_of(int fd)
{
    if (fd < 0 || static_cast<size_t>(fd) >= g_files.size() || !g_files[fd].f) {
        return nullptr;
    }
    return &g_files[fd];
}

} // namespace

namespace ps2 {
fs::path memcard_root()
{
    return card_root();
}
} // namespace ps2

namespace {

// Saves modern builds wrote in their own in-memory layout (before saves kept the PS2's: see
// game/src/source/sdmng.cpp, PC_SaveDataPack), rewritten in the file's layout, with their checksum
// in the system file made over the new bytes. Once, the first time the game asks about the card;
// the files as they were go to memcard-backup/<time>-wide/.
void migrate_wide_saves()
{
    constexpr size_t kFileSize = 0x8530;
    constexpr size_t kSumAt = 0x16; // ccSaveDataInfo.sum (status, level, clearFlag, parodyFlag, name[18])
    // (Those builds saved in Infection's folder, before the Super-ROM's own: never this one, whose
    // files are longer than 0x8530 by design.)
    const fs::path dir = card_root() / "BASLUS-20267DOTHACK";
    const fs::path sys_path = dir / "BASLUS-20267DOTHACK";
    ps2::HostAllocScope host_alloc;
    const int info_size = imoq_save_info_size();
    std::error_code ec;
    if (info_size <= 0 || !fs::is_regular_file(sys_path, ec)) {
        return;
    }
    auto read_file = [](const fs::path& p, std::vector<uint8_t>* out) {
        out->clear();
        std::FILE* f = std::fopen(p.string().c_str(), "rb");
        if (!f) {
            return false;
        }
        uint8_t buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
            out->insert(out->end(), buf, buf + n);
        }
        std::fclose(f);
        return true;
    };
    // Written beside and renamed over: a failure leaves the file as it was.
    auto write_file = [](const fs::path& p, const std::vector<uint8_t>& data) {
        fs::path tmp = p;
        tmp += ".tmp";
        std::FILE* f = std::fopen(tmp.string().c_str(), "wb");
        if (!f) {
            return false;
        }
        bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
        ok = std::fclose(f) == 0 && ok;
        std::error_code rec;
        if (ok) {
            fs::rename(tmp, p, rec);
        }
        if (!ok || rec) {
            fs::remove(tmp, rec);
            return false;
        }
        return true;
    };
    auto sum16 = [](const uint8_t* p, size_t n) {
        uint16_t s = 0;
        for (size_t i = 0; i < n; i++) {
            s = static_cast<uint16_t>(s + p[i]);
        }
        return s;
    };
    std::vector<uint8_t> sys;
    if (!read_file(sys_path, &sys)) {
        return;
    }
    fs::path backup;
    int migrated = 0;
    std::vector<std::string> converted;
    for (int n = 1; n <= 12; n++) {
        char name[16];
        std::snprintf(name, sizeof(name), "dhdata%02d", n);
        const fs::path path = dir / name;
        if (fs::file_size(path, ec) == kFileSize || ec) {
            continue;
        }
        std::vector<uint8_t> wide, file(kFileSize);
        if (!read_file(path, &wide)) {
            continue;
        }
        size_t at_sum = static_cast<size_t>(info_size) * (n - 1) + kSumAt;
        int stored = at_sum + 2 <= sys.size() ? (sys[at_sum] | sys[at_sum + 1] << 8) : -1;
        // A save the game wrote over a wide file (opening one to write keeps its size): its first
        // 0x8530 bytes are the PS2's layout, the checksum theirs. Cut to them, not converted again.
        if (wide.size() > kFileSize && stored == sum16(wide.data(), kFileSize)) {
            std::vector<uint8_t> head(wide.begin(), wide.begin() + static_cast<std::ptrdiff_t>(kFileSize));
            if (write_file(path, head)) {
                ps2_log("[mc] %s: a save in the PS2's layout with an older file's tail: cut to its size", name);
            }
            continue;
        }
        // Converted only where the checksum says it's the save it claims to be: a damaged one is left as it is.
        if (stored != sum16(wide.data(), wide.size())
            || imoq_save_migrate(wide.data(), static_cast<int>(wide.size()), file.data(), static_cast<int>(file.size())) != static_cast<int>(kFileSize)) {
            continue;
        }
        if (backup.empty()) {
            std::time_t t = std::time(nullptr);
            char stamp[32];
            std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S-wide", std::localtime(&t));
            backup = fs::absolute(card_root(), ec).parent_path() / "memcard-backup" / stamp;
            fs::create_directories(backup, ec);
            fs::copy_file(sys_path, backup / sys_path.filename(), fs::copy_options::overwrite_existing, ec);
        }
        fs::copy_file(path, backup / name, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            ps2_log("[mc] %s: can't back it up before converting it (%s): left as it is", name, ec.message().c_str());
            continue;
        }
        // The data file first, then (below) the system entry's checksum to match it.
        if (write_file(path, file)) {
            uint16_t new_sum = sum16(file.data(), file.size());
            sys[at_sum] = static_cast<uint8_t>(new_sum);
            sys[at_sum + 1] = static_cast<uint8_t>(new_sum >> 8);
            migrated++;
            converted.push_back(name);
        }
    }
    if (migrated) {
        if (!write_file(sys_path, sys)) {
            // Without the system file's new checksums the converted saves read as damaged: put them back.
            for (const std::string& c : converted) {
                std::error_code rec;
                fs::copy_file(backup / c, dir / c, fs::copy_options::overwrite_existing, rec);
            }
            ps2_log("[mc] the system file can't be written: the saves are left wide (as they were)");
            return;
        }
        ps2_log("[mc] converted %d save%s to the PS2's layout (as they were: %s)", migrated, migrated == 1 ? "" : "s", backup.string().c_str());
    }
}

} // namespace

// ---- Debug save anywhere (F5) ----


namespace ps2 {

namespace {
std::atomic<bool> g_debug_save_requested { false };
// dhdata12, the last slot on the save screen (IMOQ_DEBUG_SAVE_SLOT=1..12 picks another)
int debug_save_slot()
{
    const char* e = std::getenv("IMOQ_DEBUG_SAVE_SLOT");
    int n = e ? std::atoi(e) : 12;
    return n >= 1 && n <= 12 ? n : 12;
}
}

void request_debug_save()
{
    g_debug_save_requested = true;
}

// Writes the live save data into slot 12 the way the save screen does: the data file and
// that slot's entry in the system file (level, name, play time, checksum).
void debug_save_poll()
{
    // IMOQ_DEBUG_SAVE_AT=N: the same at game frame N (automated runs).
    static const long save_at = std::getenv("IMOQ_DEBUG_SAVE_AT") ? std::atol(std::getenv("IMOQ_DEBUG_SAVE_AT")) : -1;
    if (save_at >= 0 && gSwapCount.load() == save_at) {
        g_debug_save_requested = true;
    }
    if (!g_debug_save_requested.load()) {
        return;
    }
    {
        // Not while the game's own save screen has a file of the card open (they'd both write the
        // system file): it waits for that to close.
        std::lock_guard<std::mutex> lock(g_mutex);
        for (const File& file : g_files) {
            if (file.f) {
                return;
            }
        }
    }
    g_debug_save_requested = false;
    HostAllocScope host_alloc;
    std::vector<uint8_t> data(256 * 1024);
    int info_size = imoq_save_info_size();
    std::vector<uint8_t> info(static_cast<size_t>(info_size));
    int size = imoq_save_snapshot(data.data(), static_cast<int>(data.size()), info.data());
    if (size == -2) {
        return; // (a server keeps this character: the save went there, net_saves.cpp)
    }
    if (size <= 0) {
        ps2_log("[mc] debug save: no save data yet (load or start a game first)");
        return;
    }
    const fs::path dir = card_root() / kSaveDir;
    const int slot = debug_save_slot();
    std::vector<uint8_t> sys(info.size() * 12);
    std::ifstream table(dir / kSaveDir, std::ios::binary);
    if (size < kSaveSlotFileSize || !table.read(reinterpret_cast<char*>(sys.data()), sys.size()) || table.peek() != EOF) {
        ps2_log("[mc] debug save: incomplete save or missing slot table; save once from the game's save screen first");
        return;
    }
    table.close();
    std::memcpy(&sys[info.size() * (slot - 1)], info.data(), info.size());
    std::vector<uint8_t> mods(IMOQ_SAVEDATA_MAX);
    const int mods_size = imoq_savedata_file(mods.data(), static_cast<int>(mods.size()));
    const std::string suffix = (slot < 10 ? "0" : "") + std::to_string(slot);
    struct Update {
        std::string Name;
        const uint8_t* Bytes;
        size_t Count;
        bool BackedUp = false;
        bool Installed = false;
    };
    Update files[] = {
        { "dhdata" + suffix, data.data(), kSaveSlotFileSize },
        { "dhext" + suffix, data.data() + kSaveSlotFileSize, static_cast<size_t>(size - kSaveSlotFileSize) },
        { "dhmod" + suffix, mods.data(), static_cast<size_t>(mods_size) },
        { kSaveDir, sys.data(), sys.size() },
    };
    // Stage all files first. Keep the old slot until the new checksum is in place.
    std::error_code ec;
    const fs::path staged = dir / ".debug-save";
    if (mods_size < 0 || !fs::create_directory(staged, ec)) {
        ps2_log("[mc] debug save: can't prepare %s", staged.string().c_str());
        return;
    }
    for (const auto& file : files) {
        if (!file.Count) {
            continue;
        }
        std::ofstream out(staged / file.Name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(file.Bytes), file.Count);
        out.close();
        if (!out) {
            ps2_log("[mc] debug save: can't write %s", file.Name.c_str());
            fs::remove_all(staged, ec);
            return;
        }
    }
    for (auto& file : files) {
        const fs::path path = dir / file.Name;
        if (fs::exists(path, ec)) {
            const auto status = fs::status(path, ec);
            if (!fs::is_regular_file(status) || (status.permissions() & fs::perms::owner_write) == fs::perms::none) {
                ec = std::make_error_code(std::errc::permission_denied);
                break;
            }
            fs::rename(path, staged / (file.Name + ".old"), ec);
            file.BackedUp = !ec;
        }
        if (!ec && file.Count) {
            fs::rename(staged / file.Name, path, ec);
            file.Installed = !ec;
        }
        if (ec) {
            break;
        }
    }
    const bool ok = !ec;
    if (!ok) {
        for (const auto& file : files) {
            if (file.BackedUp) {
                fs::rename(staged / (file.Name + ".old"), dir / file.Name, ec);
            }
            else if (file.Installed) {
                fs::remove(dir / file.Name, ec);
            }
            else {
                continue;
            }
            if (ec) {
                ps2_log("[mc] debug save: restore failed; previous files kept in %s", staged.string().c_str());
                return;
            }
        }
    }
    fs::remove_all(staged, ec);
    ps2_log("[mc] debug save to slot %d %s (game frame %d)", slot, ok ? "written" : "FAILED", gSwapCount.load());
}

} // namespace ps2

extern "C" {

// The save screen's card choice for UI mods (game.save_cards): whether port has a card, and its free
// space in KB.
int imoq_mc_card_info(int port, int* free_kb)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!card_present(port)) {
        *free_kb = 0;
        return 0;
    }
    *free_kb = kCardClusters - used_clusters();
    return 1;
}

int sceMcInit(void)
{
    return 0;
}

int sceMcGetInfo(int port, int slot, int* type, int* free, int* format)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        *type = 0;
        *free = 0;
        *format = 0;
        finish(kFuncGetInfo, kResNoCard);
        return 0;
    }
    *type = 2; // PS2 memory card
    *free = kCardClusters - used_clusters();
    *format = 1;
    finish(kFuncGetInfo, g_seen_card ? 0 : kResChangedCard);
    g_seen_card = true;
    return 0;
}

int sceMcOpen(int port, int slot, const char* name, int mode)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        finish(kFuncOpen, kResNoCard);
        return 0;
    }
    fs::path p = host_path(card_path(name));
    std::error_code ec;
    bool exists = fs::is_regular_file(p, ec);
    if (!exists && !(mode & kCreate)) {
        finish(kFuncOpen, kResNoEntry);
        return 0;
    }
    if (!exists && !fs::is_directory(p.parent_path(), ec)) {
        finish(kFuncOpen, kResNoEntry);
        return 0;
    }
    const char* fmode = (mode & kWrite) ? (exists && !(mode & kTrunc) ? "r+b" : "w+b") : "rb";
    (void)kRead;
    size_t fd = 0;
    while (fd < g_files.size() && g_files[fd].f) {
        fd++;
    }
    if (fd == g_files.size()) {
        finish(kFuncOpen, kResTooManyFiles);
        return 0;
    }
#ifdef _WIN32
    std::FILE* f = _wfopen(p.c_str(), fs::path(fmode).c_str());
#else
    std::FILE* f = std::fopen(p.c_str(), fmode);
#endif
    if (!f) {
        finish(kFuncOpen, kResDenied);
        return 0;
    }
    g_files[fd].f = f;
    g_files[fd].failed = false;
    finish(kFuncOpen, static_cast<int>(fd));
    return 0;
}

int sceMcClose(int fd)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    File* file = file_of(fd);
    if (!file) {
        finish(kFuncClose, kResNoEntry);
        return 0;
    }
    // fclose writes what's still buffered: its failure, or an earlier short write, is the save's.
    bool ok = std::fclose(file->f) == 0 && !file->failed;
    file->f = nullptr;
    file->failed = false;
    if (!ok) {
        ps2_log("[mc] a save file didn't write completely (disk full or the file locked?)");
    }
    finish(kFuncClose, ok ? 0 : kResFullDevice);
    return 0;
}

int sceMcRead(int fd, void* buff, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    File* file = file_of(fd);
    if (!file || size < 0) {
        finish(kFuncRead, kResNoEntry);
        return 0;
    }
    finish(kFuncRead, static_cast<int>(std::fread(buff, 1, static_cast<size_t>(size), file->f)));
    return 0;
}

int sceMcWrite(int fd, const void* buff, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    File* file = file_of(fd);
    if (!file || size < 0) {
        finish(kFuncWrite, kResNoEntry);
        return 0;
    }
    size_t wrote = std::fwrite(buff, 1, static_cast<size_t>(size), file->f);
    file->failed |= wrote != static_cast<size_t>(size);
    finish(kFuncWrite, file->failed ? kResFullDevice : static_cast<int>(wrote));
    return 0;
}

int sceMcFlush(int fd)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    File* file = file_of(fd);
    if (!file) {
        finish(kFuncFlush, kResNoEntry);
        return 0;
    }
    // The game writes then flushes before it syncs, so the flush's result is the one it reads: a
    // short write since the file opened, or a failed flush, has to show here.
    file->failed |= std::fflush(file->f) != 0;
    finish(kFuncFlush, file->failed ? kResFullDevice : 0);
    return 0;
}

int sceMcMkdir(int port, int slot, const char* name)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        finish(kFuncMkdir, kResNoCard);
        return 0;
    }
    fs::path p = host_path(card_path(name));
    std::error_code ec;
    if (fs::exists(p, ec)) {
        finish(kFuncMkdir, kResNoEntry);
        return 0;
    }
    finish(kFuncMkdir, fs::create_directory(p, ec) ? 0 : kResNoEntry);
    return 0;
}

// A file (an empty directory too), as the card deletes it: no such file is kResNoEntry
int sceMcDelete(int port, int slot, const char* name)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        finish(kFuncDelete, kResNoCard);
        return 0;
    }
    fs::path p = host_path(card_path(name));
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        finish(kFuncDelete, kResNoEntry);
        return 0;
    }
    finish(kFuncDelete, fs::remove(p, ec) ? 0 : kResDenied);
    return 0;
}

int sceMcChdir(int port, int slot, const char* newDir, char* oldDir)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        finish(kFuncChdir, kResNoCard);
        return 0;
    }
    if (oldDir) {
        std::strcpy(oldDir, g_cwd.c_str());
    }
    std::string dir = card_path(newDir);
    std::error_code ec;
    if (!fs::is_directory(host_path(dir), ec)) {
        finish(kFuncChdir, kResNoEntry);
        return 0;
    }
    g_cwd = dir;
    finish(kFuncChdir, 0);
    return 0;
}

// A listing in progress (mode 0 makes it, mode 1 goes on with it: the four volumes' card check
// lists a save folder 24 entries at a time, ccMcard::CheckPort), under g_mutex.
struct ListedEntry {
    std::string name;
    bool dir = false;
    uint64_t size = 0;
};
static std::vector<ListedEntry> g_listing;
static size_t g_listing_next = 0;

int sceMcGetDir(int port, int slot, const char* name, unsigned int mode, int maxent, sceMcTblGetDir* table)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    if (!card_present(port)) {
        finish(kFuncGetDir, kResNoCard);
        return 0;
    }
    if (mode == 0) { // (a new listing: the whole of it now, handed out maxent at a time)
        g_listing.clear();
        g_listing_next = 0;
        std::string full = card_path(name);
        size_t slash = full.find_last_of('/');
        std::string dir = slash == 0 ? "/" : full.substr(0, slash);
        std::string pattern = full.substr(slash + 1);
        std::error_code ec;
        fs::path host_dir = host_path(dir);
        if (!fs::is_directory(host_dir, ec)) {
            finish(kFuncGetDir, kResNoEntry);
            return 0;
        }
        // A subdirectory lists "." and ".." first, as on a real card.
        if (dir != "/") {
            for (const char* dot : { ".", ".." }) {
                if (wildcard(pattern.c_str(), dot)) {
                    g_listing.push_back({ dot, true, 0 });
                }
            }
        }
        for (fs::directory_iterator it(host_dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::string entry = it->path().filename().string();
            if (!wildcard(pattern.c_str(), entry.c_str())) {
                continue;
            }
            bool is_dir = it->is_directory(ec);
            g_listing.push_back({ entry, is_dir, is_dir ? 0 : static_cast<uint64_t>(it->file_size(ec)) });
        }
    }
    // Mode 1 goes on from where the last call stopped (it used to start again: a folder of 24
    // entries or more had the card check asking for the next ones for ever, issue #17).
    int n = 0;
    while (n < maxent && g_listing_next < g_listing.size()) {
        const ListedEntry& e = g_listing[g_listing_next++];
        fill_entry(&table[n++], e.name.c_str(), e.dir, e.size);
    }
    finish(kFuncGetDir, n);
    return 0;
}

int sceMcFormat(int port, int slot)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    (void)slot;
    // Cards are always formatted; formatting doesn't erase the host directory.
    finish(kFuncFormat, card_present(port) ? 0 : kResNoCard);
    return 0;
}

int sceMcSync(int mode, int* cmd, int* result)
{
    (void)mode;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_pending) {
        return kSyncIdle;
    }
    g_pending = false;
    if (cmd) {
        *cmd = g_pending_cmd;
    }
    if (result) {
        *result = g_pending_result;
    }
    return kSyncFinished;
}

} // extern "C"
