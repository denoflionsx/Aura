// libcdvd over an ISO 9660 image. Reads complete synchronously, so sceCdSync
// always reports idle and streaming reads come straight from the image.
#include "ps2/clock.h"
#include "ps2/memory.h"
#include "ps2/cdvd.h"
#include "ps2/kernel.h"

#include "ps2/ps2_log.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "libcdvd.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr uint32_t kSectorSize = 2048;

std::FILE* g_iso;
uint32_t g_sector_count;
uint32_t g_root_lsn;
uint32_t g_root_size;
std::mutex g_mutex;

// Streaming state (sceCdSt*).
uint32_t g_stream_lsn;
bool g_streaming;

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool read_locked(uint32_t lsn, uint32_t count, void* dst)
{
    if (!g_iso || lsn + count > g_sector_count) {
        return false;
    }
#ifdef _WIN32
    if (_fseeki64(g_iso, static_cast<long long>(lsn) * kSectorSize, SEEK_SET) != 0) {
#else
    if (fseeko(g_iso, static_cast<off_t>(lsn) * kSectorSize, SEEK_SET) != 0) {
#endif
        return false;
    }
    return std::fread(dst, kSectorSize, count, g_iso) == count;
}

bool name_matches(const uint8_t* rec_name, int rec_len, const char* want, size_t want_len)
{
    // Directory records store "NAME.EXT;1"; callers may omit the version.
    int len = rec_len;
    for (int i = 0; i < rec_len; i++) {
        if (rec_name[i] == ';') {
            len = i;
            break;
        }
    }
    size_t cmp_len = want_len;
    for (size_t i = 0; i < want_len; i++) {
        if (want[i] == ';') {
            cmp_len = i;
            break;
        }
    }
    if (static_cast<size_t>(len) != cmp_len) {
        return false;
    }
    for (size_t i = 0; i < cmp_len; i++) {
        if (std::toupper(rec_name[i]) != std::toupper(static_cast<unsigned char>(want[i]))) {
            return false;
        }
    }
    return true;
}

bool find_in_dir(uint32_t dir_lsn, uint32_t dir_size, const char* name, size_t name_len, uint32_t* lsn, uint32_t* size, bool* is_dir)
{
    uint32_t sectors = (dir_size + kSectorSize - 1) / kSectorSize;
    std::vector<uint8_t> buf(sectors * kSectorSize);
    if (!read_locked(dir_lsn, sectors, buf.data())) {
        return false;
    }
    for (uint32_t s = 0; s < sectors; s++) {
        uint32_t off = s * kSectorSize;
        uint32_t end = off + kSectorSize;
        while (off < end) {
            uint8_t len = buf[off];
            if (len == 0) {
                break; // records never span sectors; rest of this sector is padding
            }
            const uint8_t* rec = &buf[off];
            uint8_t name_field_len = rec[32];
            if (name_matches(rec + 33, name_field_len, name, name_len)) {
                *lsn = le32(rec + 2);
                *size = le32(rec + 10);
                *is_dir = (rec[25] & 2) != 0;
                return true;
            }
            off += len;
        }
    }
    return false;
}

} // namespace

namespace ps2 {

bool cdvd_open(const std::string& iso_path)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_iso) {
        std::fclose(g_iso);
        g_iso = nullptr;
    }
    g_iso = std::fopen(iso_path.c_str(), "rb");
    if (!g_iso) {
        ps2_log("[cdvd] cannot open %s", iso_path.c_str());
        return false;
    }
#ifdef _WIN32
    _fseeki64(g_iso, 0, SEEK_END);
    long long bytes = _ftelli64(g_iso);
#else
    fseeko(g_iso, 0, SEEK_END);
    long long bytes = ftello(g_iso);
#endif
    g_sector_count = static_cast<uint32_t>(bytes / kSectorSize);
    uint8_t pvd[kSectorSize];
    if (!read_locked(16, 1, pvd) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        ps2_log("[cdvd] %s is not an ISO 9660 image", iso_path.c_str());
        std::fclose(g_iso);
        g_iso = nullptr;
        return false;
    }
    const uint8_t* root = pvd + 156;
    g_root_lsn = le32(root + 2);
    g_root_size = le32(root + 10);
    ps2_log("[cdvd] opened %s (%u sectors)", iso_path.c_str(), g_sector_count);
    return true;
}

bool cdvd_read_sectors(uint32_t lsn, uint32_t count, void* dst)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return read_locked(lsn, count, dst);
}

bool cdvd_find(const char* path, uint32_t* lsn, uint32_t* size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_iso) {
        return false;
    }
    uint32_t dir_lsn = g_root_lsn;
    uint32_t dir_size = g_root_size;
    const char* p = path;
    while (*p) {
        while (*p == '\\' || *p == '/') {
            p++;
        }
        if (!*p) {
            break;
        }
        const char* end = p;
        while (*end && *end != '\\' && *end != '/') {
            end++;
        }
        uint32_t found_lsn;
        uint32_t found_size;
        bool is_dir;
        if (!find_in_dir(dir_lsn, dir_size, p, static_cast<size_t>(end - p), &found_lsn, &found_size, &is_dir)) {
            return false;
        }
        if (!*end) {
            *lsn = found_lsn;
            *size = found_size;
            return true;
        }
        if (!is_dir) {
            return false;
        }
        dir_lsn = found_lsn;
        dir_size = found_size;
        p = end;
    }
    return false;
}

} // namespace ps2

// ---- libcdvd ----

int sceCdInit(int)
{
    return 1;
}

int sceCdMmode(int)
{
    return 1;
}

int sceCdDiskReady(int)
{
    return 2; // SCECdComplete
}

int sceCdSearchFile(sceCdlFILE* fp, const char* name)
{
    uint32_t lsn;
    uint32_t size;
    if (!ps2::cdvd_find(name, &lsn, &size)) {
        ps2_log("[cdvd] not found: %s", name);
        return 0;
    }
    fp->lsn = lsn;
    fp->size = size;
    const char* base = name;
    for (const char* q = name; *q; q++) {
        if (*q == '\\' || *q == '/') {
            base = q + 1;
        }
    }
    std::strncpy(fp->name, base, sizeof(fp->name) - 1);
    fp->name[sizeof(fp->name) - 1] = '\0';
    std::memset(fp->date, 0, sizeof(fp->date));
    fp->flag = 0;
    return 1;
}

int sceCdRead(unsigned int lbn, unsigned int sectors, void* buf, sceCdRMode*)
{
    if (!ps2::cdvd_read_sectors(lbn, sectors, buf)) {
        ps2_log("[cdvd] read failed: lsn %u, %u sectors", lbn, sectors);
        return 0;
    }
    return 1;
}

int sceCdSync(int)
{
    return 0; // reads finish before sceCdRead returns
}

int sceCdGetError(void)
{
    return 0;
}

int sceCdStatus(void)
{
    return 0x0a; // SCECdStatPause
}

int sceCdStInit(u_int, u_int, u_int)
{
    return 1;
}

int sceCdStStart(unsigned int lbn, sceCdRMode*)
{
    g_stream_lsn = lbn;
    g_streaming = true;
    return 1;
}

int sceCdStRead(unsigned int sectors, unsigned int* buf, unsigned int mode, unsigned int* err)
{
    if (err) {
        *err = 0;
    }
    if (mode == 1 && g_streaming) {
        // A blocking read waits for the drive to deliver the sectors (about 3 MB/s here),
        // and other EE threads run meanwhile: the movie player relies on its reader thread
        // blocking here so the thread that starts its decoder gets to run.
        static std::chrono::steady_clock::time_point ready;
        auto now = ps2::clock_now(); // (the runtime's clock: virtual in a deterministic run)
        ready = std::max(ready, now) + std::chrono::microseconds(sectors * 2048ull * 1000000 / (3 * 1024 * 1024));
        if (ready > now) {
            ps2::kernel_block_for(std::chrono::duration_cast<std::chrono::microseconds>(ready - now));
        }
    }
    if (!g_streaming || !ps2::cdvd_read_sectors(g_stream_lsn, sectors, buf)) {
        if (err) {
            *err = 1;
        }
        return 0;
    }
    g_stream_lsn += sectors;
    return static_cast<int>(sectors);
}

int sceCdStStop(void)
{
    g_streaming = false;
    return 1;
}

namespace ps2 {

std::string cdvd_boot_file()
{
    uint32_t lsn = 0, size = 0;
    if (!cdvd_find("\\SYSTEM.CNF;1", &lsn, &size)) {
        return {};
    }
    char buf[2048 + 1] = {};
    if (!cdvd_read_sectors(lsn, 1, buf)) {
        return {};
    }
    // BOOT2 = cdrom0:\SLUS_202.67;1
    const char* p = std::strstr(buf, "BOOT2");
    const char* colon = p ? std::strchr(p, ':') : nullptr;
    if (!colon) {
        return {};
    }
    std::string name;
    for (const char* c = colon + 1; *c && *c != ';' && *c != '\r' && *c != '\n'; c++) {
        if (*c != '\\' && *c != ' ') {
            name += *c;
        }
    }
    return name;
}

} // namespace ps2
