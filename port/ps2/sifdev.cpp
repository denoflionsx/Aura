// sifdev file I/O (sceOpen/sceRead/...): "cdrom0:" paths read from the disc
// image; "host0:" paths read host files relative to the working directory.
#include "ps2/memory.h"
#include "ps2/cdvd.h"
#include "ps2/ps2_log.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "sifdev.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kSectorSize = 2048;

struct File {
    bool used = false;
    uint32_t lsn = 0;     // disc files
    std::FILE* host = nullptr;
    uint32_t size = 0;
    uint32_t pos = 0;
};

std::mutex g_mutex;
std::vector<File> g_files(32);

bool starts_with(const char* s, const char* prefix)
{
    return std::strncmp(s, prefix, std::strlen(prefix)) == 0;
}

} // namespace

int sceOpen(const char* filename, int flag, ...)
{
    ps2::HostAllocScope host_alloc;
    if (flag & ~SCE_RDONLY) {
        ps2_log("[sifdev] sceOpen(%s): only read-only access is supported", filename);
        return -1;
    }
    File f;
    f.used = true;
    if (starts_with(filename, "cdrom0:") || starts_with(filename, "cdrom:")) {
        const char* path = std::strchr(filename, ':') + 1;
        if (!ps2::cdvd_find(path, &f.lsn, &f.size)) {
            ps2_log("[sifdev] not on disc: %s", filename);
            return -1;
        }
        if (f.size > INT_MAX) {
            return -1;
        }
    }
    else if (starts_with(filename, "host0:") || starts_with(filename, "host:")) {
        std::string path = std::strchr(filename, ':') + 1;
        for (char& c : path) {
            if (c == '\\') {
                c = '/';
            }
        }
        f.host = std::fopen(path.c_str(), "rb");
        if (!f.host) {
            ps2_log("[sifdev] cannot open host file %s", path.c_str());
            return -1;
        }
        const long size = std::fseek(f.host, 0, SEEK_END) == 0 ? std::ftell(f.host) : -1;
        if (size < 0 || size > INT_MAX || std::fseek(f.host, 0, SEEK_SET) != 0) {
            std::fclose(f.host);
            return -1;
        }
        f.size = static_cast<uint32_t>(size);
    }
    else {
        ps2_log("[sifdev] unsupported device: %s", filename);
        return -1;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    for (size_t fd = 0; fd < g_files.size(); fd++) {
        if (!g_files[fd].used) {
            g_files[fd] = f;
            return static_cast<int>(fd);
        }
    }
    if (f.host) {
        std::fclose(f.host);
    }
    return -1;
}

int sceClose(int fd)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (fd < 0 || static_cast<size_t>(fd) >= g_files.size() || !g_files[fd].used) {
        return -1;
    }
    if (g_files[fd].host) {
        std::fclose(g_files[fd].host);
    }
    g_files[fd] = File {};
    return 0;
}

int sceRead(int fd, void* buf, int nbyte)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (fd < 0 || static_cast<size_t>(fd) >= g_files.size() || !g_files[fd].used || nbyte < 0) {
        return -1;
    }
    File& f = g_files[fd];
    uint32_t n = std::min(static_cast<uint32_t>(nbyte), f.size - f.pos);
    if (n == 0) {
        return 0;
    }
    if (f.host) {
        n = static_cast<uint32_t>(std::fread(buf, 1, n, f.host));
        f.pos += n;
        return n == 0 && std::ferror(f.host) ? -1 : static_cast<int>(n);
    }
    // Disc: read the covering sectors, copy the requested span.
    uint32_t first = f.pos / kSectorSize;
    uint32_t last = (f.pos + n - 1) / kSectorSize;
    std::vector<uint8_t> tmp((last - first + 1) * kSectorSize);
    if (!ps2::cdvd_read_sectors(f.lsn + first, last - first + 1, tmp.data())) {
        return -1;
    }
    std::memcpy(buf, tmp.data() + (f.pos % kSectorSize), n);
    f.pos += n;
    return static_cast<int>(n);
}

int sceLseek(int fd, int offset, int where)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (fd < 0 || static_cast<size_t>(fd) >= g_files.size() || !g_files[fd].used) {
        return -1;
    }
    File& f = g_files[fd];
    int64_t base;
    switch (where) {
    case SCE_SEEK_SET:
        base = 0;
        break;
    case SCE_SEEK_CUR:
        base = f.pos;
        break;
    case SCE_SEEK_END:
        base = f.size;
        break;
    default:
        return -1;
    }
    const int64_t pos = base + offset;
    if (pos < 0 || pos > f.size || (f.host && std::fseek(f.host, static_cast<long>(pos), SEEK_SET) != 0)) {
        return -1;
    }
    f.pos = static_cast<uint32_t>(pos);
    return static_cast<int>(pos);
}

int sceDevctl(const char*, int, const void*, unsigned int, void*, unsigned int)
{
    return 0; // drive speed / retry settings have no host equivalent
}
