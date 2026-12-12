// The asset overlay's cache of packed members (<assets>/.cache/): a member's packed bytes kept under
// a key of its folder's files (names, sizes, times; the decomp's stream.cache_key does the same), so
// a launch repacks (and reimports from Blender) only what changed since the last. Files no launch
// used are swept at the end of start-up.
#include "assets/ccs.h"
#include "assets/elf.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>

namespace fs = std::filesystem;

namespace assets {

namespace {

constexpr const char* VERSION = "1"; // (bump when packing changes what it writes)
std::mutex g_mutex;
fs::path g_root;
std::set<std::string> g_used;
int g_hits, g_misses;

void mark_used(const std::string& name)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_used.insert(name);
}

} // namespace

void cache_open(const fs::path& assets_dir)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
#ifdef __EMSCRIPTEN__
    // In a browser (docs/web.md) the mods folder is read-only and its .cache is memory: packed members
    // are kept with the saves (IDBFS, persisted by the page), so a start reuses the last one's.
    (void)assets_dir;
    g_root = "/save/modcache";
    std::error_code ec;
    fs::create_directories(g_root, ec);
#else
    g_root = assets_dir / ".cache";
#endif
    g_used.clear();
    g_hits = g_misses = 0;
}

std::string cache_key(const std::string& identity, const fs::path& path)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    std::vector<std::string> lines;
    auto add = [&](const fs::path& p, const std::string& rel) {
        uint64_t size = fs::file_size(p, ec);
        long long time = static_cast<long long>(fs::last_write_time(p, ec).time_since_epoch().count());
        lines.push_back(rel + '\0' + std::to_string(size) + '\0' + std::to_string(time) + '\n');
    };
    if (fs::is_directory(path, ec)) {
        for (auto it = fs::recursive_directory_iterator(path, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) {
                add(it->path(), it->path().lexically_relative(path).generic_u8string());
            }
        }
    }
    else {
        add(path, path.filename().u8string());
    }
    std::sort(lines.begin(), lines.end());
    std::string all = std::string(VERSION) + '\0' + identity + '\n';
    for (const std::string& l : lines) {
        all += l;
    }
    return sha1_hex(reinterpret_cast<const uint8_t*>(all.data()), all.size());
}

std::optional<std::vector<uint8_t>> cache_get(const std::string& name)
{
    ps2::HostAllocScope host_alloc;
    fs::path root;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        root = g_root;
    }
    if (root.empty()) {
        return std::nullopt;
    }
    std::ifstream f(root / name, std::ios::binary);
    if (!f) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_misses++;
        return std::nullopt;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    mark_used(name);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_hits++;
    return bytes;
}

std::optional<fs::path> cache_file(const std::string& name)
{
    ps2::HostAllocScope host_alloc;
    fs::path root;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        root = g_root;
    }
    std::error_code ec;
    if (root.empty() || !fs::is_regular_file(root / name, ec)) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_misses++;
        return std::nullopt;
    }
    mark_used(name);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_hits++;
    return root / name;
}

void cache_put(const std::string& name, const std::vector<uint8_t>& bytes)
{
    ps2::HostAllocScope host_alloc;
    fs::path root;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        root = g_root;
    }
    if (root.empty()) {
        return;
    }
    std::error_code ec;
    fs::create_directories(root, ec);
    // Written aside, then renamed: a launch closed mid-write leaves no torn entry.
    fs::path tmp = root / (name + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!f) {
            fs::remove(tmp, ec);
            return;
        }
    }
    fs::rename(tmp, root / name, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return;
    }
    mark_used(name);
}

void cache_mark_used(const std::string& name)
{
    mark_used(name);
}

std::optional<fs::path> ccs_pack_cached(const fs::path& dir, const std::string& identity, std::vector<uint8_t>* packed)
{
    std::string name = "ccs-" + cache_key(identity, dir) + ".bin";
    if (auto hit = cache_file(name)) {
        return hit;
    }
    *packed = ccs_pack(dir); // (Blender's edits imported first: the folder may change)
#ifdef __EMSCRIPTEN__
    cache_put(name, *packed); // (the folder is made again each start, without what packing wrote there)
#else
    cache_put("ccs-" + cache_key(identity, dir) + ".bin", *packed);
#endif
    return std::nullopt;
}

int cache_sweep()
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_root.empty()) {
        return 0;
    }
    std::error_code ec;
    int removed = 0;
    std::vector<fs::path> stale;
    for (auto it = fs::directory_iterator(g_root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!g_used.count(it->path().filename().u8string())) {
            stale.push_back(it->path()); // (packed members; unpacked mod archives and indexes no launch used)
        }
    }
    for (const fs::path& p : stale) {
        std::error_code rec;
        fs::remove_all(p, rec);
        removed += rec ? 0 : 1;
    }
    ps2_log("[assets] cache: %d packed members reused, %d packed again, %d stale entries removed", g_hits, g_misses, removed);
    return removed;
}

} // namespace assets
