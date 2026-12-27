// libcdvd over an ISO 9660 image. Reads complete synchronously, so sceCdSync
// always reports idle and streaming reads come straight from the image.
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#endif
#include "ps2/clock.h"
#include "ps2/memory.h"
#include "ps2/cdvd.h"
#include "ps2/status.h"
#include "ps2/zip.h"
#include "ps2/kernel.h"
#include "ps2/movie.h"
#include "ps2/ps2.h"

#include "ps2/ps2_log.h"
#include "ps2/tex_replace.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "libcdvd.h"

#include <algorithm>
#include <list>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <fstream>
#include <filesystem>
#include <map>
#include <set>
#include <atomic>
#include <condition_variable>
#include <thread>
#include <mutex>
#include <string>
#include <utility>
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

// The layers read in place of the disc (docs/modernization.md, milestones 6 and 7), by path
// ("DATA/town/<name>" an entry of DATA.BIN's town section, "STREAM/STR1.BIN" a whole file): the
// base archive built from the disc on first launch, then mods (folders and archives, in their load
// order), then the asset overlay (--assets DIR). The topmost layer having a file gives it. Each file
// used gets sectors past the disc's end; reads there come from it.
struct Virt {
    uint32_t lsn, sectors, size;
    std::string path;       // (for the log: a file's UTF-8 path, an archive's "archive:entry")
    std::filesystem::path file = {}; // (a folder layer's file: opened at its first read through open_file, kept
                                     //  open while it's among the last kMaxOpenFiles used)
    std::FILE* f = nullptr;
    std::shared_ptr<std::vector<uint8_t>> mem = nullptr; // (or its bytes: a member packed from an unpacked tree)
    uint32_t disc_lsn = 0, disc_sectors = 0;   // (an extended disc file: its first sectors the disc's, `mem` after them,
    std::shared_ptr<const ps2::CdvdTail> tail = nullptr; //  or its pieces)
    std::shared_ptr<ps2::ZipReader> zip = nullptr; // (or an archive's entry: stored ones read in place, deflated ones
    const ps2::ZipReader::Entry* entry = nullptr; //  decompressed into `mem` at first use, dropped when memory is short;
    std::shared_ptr<std::FILE> spill = nullptr;   //  a large one decompressed once into a temporary file read in place)
    uint64_t used = 0;
};
// A layer: an archive, or a folder of files by path with an unpacked tree's members (the decomp's
// asset tools' layout, port/assets/: DATA/DATA.BIN/<category>/<name>/, or <name>.bin) packed when
// edited. In a mod folder every member is an edit; in the asset overlay one is when a file in its
// folder is newer than DATA/DATA.BIN.json (unpacking writes it last), the rest being the layers
// below's as they are.
struct Layer {
    std::shared_ptr<ps2::ZipReader> zip;
    bool artwork = false; // (cdvd_mount_archive)
    std::filesystem::path root;
    std::map<std::string, std::filesystem::path> files; // lower-case path from the root -> the file
    std::map<std::string, std::filesystem::path> tree; // "data/town/town01.ccs" -> its folder or .bin
    bool baseline = false;                             // (the asset overlay: edited when newer than tree_time)
    std::filesystem::file_time_type tree_time;
    std::set<std::string> unedited;                    // (members found as unpacked: the layers below give them)
};
std::vector<Layer> g_layers; // bottom first
uint64_t g_zip_mem = 0, g_use_clock = 0;
// Folder layers' files kept open at once: a texture pack has thousands, and keeping each open from its
// first read ran the process out of file handles in a long session (the system's usual limit is
// 1024), after which files failed to open and the Vulkan driver, which needs handles too, hung (#13).
constexpr int kMaxOpenFiles = 64;
int g_open_files = 0;
constexpr uint64_t kZipMemBudget = 256ull << 20; // (decompressed archive entries kept in memory)
// A deflated entry this large goes to a temporary file at its first read instead: dropped from memory
// and read again, a cutscene's stream or a texture pack's sheet was decompressed whole again each time,
// under the lock every disc read waits on.
constexpr uint64_t kZipSpillBytes = 8ull << 20;
std::vector<Virt> g_virt;                   // by lsn
std::map<std::string, size_t> g_virt_by;    // lower-case path -> g_virt index
uint32_t g_virt_next = 0;                   // the next free sector (0: not placed yet)

std::string lower_path(std::string p)
{
    for (char& c : p) {
        c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    size_t v = p.find(';');
    if (v != std::string::npos) {
        p.resize(v); // (an ISO version, ";1")
    }
    size_t b = p.find_first_not_of('/');
    return b == std::string::npos ? std::string() : p.substr(b);
}

// The largest file the virtual disc gives sectors to (its sector count fits 32 bits).
constexpr uint64_t kMaxVirtBytes = 0xFFFFF800ull;

uint32_t place_locked(uint32_t bytes)
{
    if (!g_virt_next) {
        g_virt_next = (std::max<uint32_t>(g_sector_count, 1) + 0xFFFF) & ~0xFFFFu; // (a round number past the disc)
    }
    uint32_t lsn = g_virt_next;
    g_virt_next += std::max<uint32_t>(static_cast<uint32_t>((static_cast<uint64_t>(bytes) + kSectorSize - 1) / kSectorSize), 1) + 16;
    return lsn;
}

#ifdef IMOQ_HAVE_ASSETS
// Whether an unpacked tree's member was edited since the tree was written (a file in its folder,
// or its .bin, newer than DATA/DATA.BIN.json).
bool member_edited(const Layer& layer, const std::filesystem::path& src)
{
    namespace fs = std::filesystem;
    if (!layer.baseline) {
        return true; // (a mod's member: there to replace the base's)
    }
    return assets::tree_edited(layer.root, src, layer.tree_time);
}

// An edited member: its bytes when packed now, or the file to read it from in place (its .bin, or
// the cache's copy of a folder packed by an earlier launch).
struct Member {
    std::shared_ptr<std::vector<uint8_t>> bytes;
    std::filesystem::path file;
    uint64_t size = 0;
};

// A packed folder's imported textures that keep a larger image ("hd" in ccs.json, gltf.cpp): each
// given to the texture packs as the replacement of the texture the game uploads.
void add_hd_textures(const std::filesystem::path& src)
{
    namespace fs = std::filesystem;
    try {
        std::ifstream f(src / "ccs.json", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (text.find("\"hd\"") == std::string::npos) {
            return; // (none: the common case, without parsing)
        }
        assets::Json manifest = assets::parse(text);
        size_t n = 0;
        for (const assets::Json& e : manifest.at("chunks").items()) {
            const assets::Json* t = e.find("type");
            const assets::Json* hd = e.find("hd");
            if (!t || t->str() != "Texture" || !hd || !e.has("images") || e.at("images").items().empty()) {
                continue;
            }
            int psm = e.has("psm") ? static_cast<int>(e.at("psm").as_int()) : 0x13;
            if (psm != 0x13 && psm != 0x14) {
                continue;
            }
            std::string why;
            fs::path base = src / fs::u8path(e.at("images")[0].at("image").str());
            if (gs::texrep::add_hd(base.u8string(), (src / fs::u8path(hd->str())).u8string(), psm == 0x13 ? 8 : 4, &why)) {
                n++;
            }
            else {
                ps2_log("[texpack] %s: its large image is left out: %s", src.string().c_str(), why.c_str());
            }
        }
        if (n) {
            ps2_log("[texpack] %s: %zu imported texture(s) drawn from their large image", src.string().c_str(), n);
        }
    }
    catch (const std::exception& e) {
        ps2_log("[texpack] %s: its large images are left out (%s)", src.string().c_str(), e.what());
    }
}

// An edited member (a folder packed, Blender's edits imported first; or its .bin); nullopt when it
// doesn't pack. Takes a while: cdvd_overlay_prepare calls it without the lock, the lazy path (a
// member an upper layer couldn't pack, found as the game reads) with it.
std::optional<Member> member_bytes(const std::string& key, const std::filesystem::path& src)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    Member m;
    try {
        if (fs::is_directory(src, ec)) {
            auto t0 = std::chrono::steady_clock::now();
            std::vector<uint8_t> packed;
            if (auto cached = assets::ccs_pack_cached(src, "data:" + key + ":" + src.u8string(), &packed)) { // (unchanged since a launch packed it: <assets>/.cache's)
                m.file = *cached;
                m.size = fs::file_size(m.file, ec);
                if (ec) {
                    throw std::runtime_error("its cached copy doesn't read");
                }
            }
            else {
                m.size = packed.size();
                m.bytes = std::make_shared<std::vector<uint8_t>>(std::move(packed));
            }
            ps2_log("[cdvd] overlay: %s packed (%llu bytes, %.0f ms) for %s", src.string().c_str(), static_cast<unsigned long long>(m.size),
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), key.c_str());
            add_hd_textures(src);
        }
        else {
            m.file = src;
            m.size = fs::file_size(src, ec);
            if (ec) {
                throw std::runtime_error("it doesn't read");
            }
            ps2_log("[cdvd] overlay: %s for %s", src.string().c_str(), key.c_str());
        }
    }
    catch (const std::exception& e) {
        ps2_log("[cdvd] overlay: %s doesn't pack (%s): the disc's is used", src.string().c_str(), e.what());
        return std::nullopt;
    }
    if (m.size > kMaxVirtBytes) {
        ps2_log("[cdvd] overlay: %s is too large: the disc's is used", src.string().c_str());
        return std::nullopt;
    }
    return m;
}

void place_member_locked(const std::string& key, const std::filesystem::path& src, Member m)
{
    uint32_t size = static_cast<uint32_t>(m.size);
    Virt nv { place_locked(size), static_cast<uint32_t>((m.size + kSectorSize - 1) / kSectorSize), size, src.u8string() };
    nv.mem = std::move(m.bytes);
    nv.file = std::move(m.file); // (read in place when there are no bytes)
    g_virt.push_back(nv);
    g_virt_by[key] = g_virt.size() - 1;
}
#endif

// The file at `rel` from the topmost layer having it (sectors given at its first use); false if
// none has it (the disc's then).
bool overlay_locked(const std::string& rel, uint32_t* lsn, uint32_t* size)
{
    std::string key = lower_path(rel);
    auto placed = g_virt_by.find(key);
    if (placed != g_virt_by.end()) {
        *lsn = g_virt[placed->second].lsn;
        *size = g_virt[placed->second].size;
        return true;
    }
    for (auto l = g_layers.rbegin(); l != g_layers.rend(); ++l) {
        if (l->zip) {
            const ps2::ZipReader::Entry* e = l->zip->find(key);
            if (!e || e->size > kMaxVirtBytes) {
                continue;
            }
            uint32_t bytes = static_cast<uint32_t>(e->size);
            Virt nv { place_locked(bytes), (bytes + kSectorSize - 1) / kSectorSize, bytes, l->zip->path().u8string() + ":" + e->name };
            nv.zip = l->zip;
            nv.entry = e;
            g_virt.push_back(nv);
            g_virt_by[key] = g_virt.size() - 1;
            *lsn = nv.lsn;
            *size = nv.size;
            return true;
        }
        auto f = l->files.find(key);
        if (f != l->files.end()) {
            std::error_code ec;
            uint64_t bytes = std::filesystem::file_size(f->second, ec);
            if (ec || bytes > kMaxVirtBytes) {
                ps2_log("[cdvd] %s can't be read (%s): the layers below give %s", f->second.u8string().c_str(), ec ? ec.message().c_str() : "too large", key.c_str());
                continue; // (a file gone since start-up, say: the layers below have the path)
            }
            Virt nv { place_locked(static_cast<uint32_t>(bytes)), static_cast<uint32_t>((bytes + kSectorSize - 1) / kSectorSize), static_cast<uint32_t>(bytes), f->second.u8string() };
            nv.file = f->second;
            g_virt.push_back(nv);
            g_virt_by[key] = g_virt.size() - 1;
            ps2_log("[cdvd] overlay: %s for %s", f->second.u8string().c_str(), key.c_str());
            *lsn = nv.lsn;
            *size = nv.size;
            return true;
        }
#ifdef IMOQ_HAVE_ASSETS
        auto t = l->tree.find(key);
        if (t != l->tree.end() && !l->unedited.count(key)) {
            const std::filesystem::path src = t->second;
            if (!member_edited(*l, src)) {
                l->unedited.insert(key);
                continue;
            }
            auto bytes = member_bytes(key, src);
            if (!bytes) {
                l->tree.erase(t);
                continue;
            }
            place_member_locked(key, src, std::move(*bytes));
            *lsn = g_virt.back().lsn;
            *size = g_virt.back().size;
            return true;
        }
#endif
    }
    return false;
}

bool read_locked(uint32_t lsn, uint32_t count, void* dst);

// Files the extended files' pieces come from, kept open while among the last few read (an LRU).
std::list<std::pair<std::filesystem::path, std::FILE*>> g_part_files;

std::FILE* part_file_locked(const std::filesystem::path& path)
{
    for (auto it = g_part_files.begin(); it != g_part_files.end(); ++it) {
        if (it->first == path) {
            g_part_files.splice(g_part_files.begin(), g_part_files, it);
            return it->second;
        }
    }
    std::FILE* f = ps2::open_file(path, "rb");
    if (!f) {
        return nullptr;
    }
    g_part_files.emplace_front(path, f);
    if (g_part_files.size() > 8) {
        std::fclose(g_part_files.back().second);
        g_part_files.pop_back();
    }
    return f;
}

// n bytes of an extended file's pieces from `at`.
bool read_tail_locked(const ps2::CdvdTail& t, uint64_t at, uint64_t n, uint8_t* out)
{
    auto it = std::upper_bound(t.starts.begin(), t.starts.end(), at);
    size_t i = it == t.starts.begin() ? 0 : static_cast<size_t>(it - t.starts.begin()) - 1;
    for (; n && i < t.parts.size(); i++) {
        const ps2::CdvdTail::Part& p = t.parts[i];
        uint64_t in = at - t.starts[i];
        if (in >= p.size) {
            continue;
        }
        uint64_t k = std::min(n, p.size - in);
        if (p.bytes) {
            std::memcpy(out, p.bytes->data() + in, static_cast<size_t>(k));
        }
        else {
            std::FILE* f = part_file_locked(p.file);
#ifdef _WIN32
            bool sought = f && _fseeki64(f, static_cast<long long>(p.offset + in), SEEK_SET) == 0;
#else
            bool sought = f && fseeko(f, static_cast<off_t>(p.offset + in), SEEK_SET) == 0;
#endif
            if (!sought || std::fread(out, 1, static_cast<size_t>(k), f) != k) {
                return false;
            }
        }
        out += k;
        at += k;
        n -= k;
    }
    return true;
}

// A large archive entry's decompressed bytes in a temporary file (deleted when it closes, at exit);
// null when there's none to be had (kept in memory then).
std::shared_ptr<std::FILE> spill_to_temp(const std::vector<uint8_t>& bytes, const std::string& what)
{
    std::shared_ptr<std::FILE> tmp(std::tmpfile(), [](std::FILE* f) { if (f) std::fclose(f); });
    if (tmp && std::fwrite(bytes.data(), 1, bytes.size(), tmp.get()) == bytes.size() && std::fflush(tmp.get()) == 0) {
        ps2_log("[cdvd] %s decompressed to a temporary file (%zu bytes)", what.c_str(), bytes.size());
        return tmp;
    }
    ps2_log("[cdvd] %s: no temporary file (%s): kept in memory", what.c_str(), std::strerror(errno));
    return nullptr;
}

// An archive entry's decompressed bytes kept in memory, the least recently read ones dropped past
// the budget (decompressed again when read).
void keep_zip_mem_locked(Virt& w, std::shared_ptr<std::vector<uint8_t>> bytes)
{
    g_zip_mem += bytes->size();
    w.mem = std::move(bytes);
    while (g_zip_mem > kZipMemBudget) {
        Virt* oldest = nullptr;
        for (Virt& o : g_virt) {
            if (o.zip && o.mem && &o != &w && (!oldest || o.used < oldest->used)) {
                oldest = &o;
            }
        }
        if (!oldest) {
            break;
        }
        g_zip_mem -= oldest->mem->size();
        oldest->mem.reset();
    }
}

// Sectors past the disc from the overlay's files (zeros where none is).
bool read_virtual(uint32_t lsn, uint32_t count, void* dst)
{
    uint8_t* out = static_cast<uint8_t*>(dst);
    std::memset(out, 0, static_cast<size_t>(count) * kSectorSize);
    // (placed in rising order, place_locked: the first file that could hold `lsn` found by halving,
    //  a texture pack leaving thousands)
    auto begin = std::upper_bound(g_virt.begin(), g_virt.end(), lsn, [](uint32_t at, const Virt& v) { return at < v.lsn; });
    if (begin != g_virt.begin()) {
        --begin;
    }
    for (auto it = begin; it != g_virt.end() && it->lsn < lsn + count; ++it) {
        const Virt& v = *it;
        if (lsn >= v.lsn + v.sectors) {
            continue;
        }
        uint32_t first = std::max(lsn, v.lsn);
        uint32_t last = std::min(lsn + count, v.lsn + v.sectors);
        uint64_t from = static_cast<uint64_t>(first - v.lsn) * kSectorSize;
        uint64_t bytes = std::min<uint64_t>(static_cast<uint64_t>(last - first) * kSectorSize, v.size - from);
        Virt& w = const_cast<Virt&>(v);
        if (w.zip && !w.entry->deflated) {
            if (!w.zip->read(*w.entry, from, static_cast<size_t>(bytes), out + static_cast<size_t>(first - lsn) * kSectorSize)) {
                return false;
            }
            continue;
        }
        if (w.zip && !w.mem && !w.spill) {
            // Decompressed whole, kept while memory allows (the least recently read dropped first),
            // or once into a temporary file when large (deleted when it closes, at exit).
            auto bytes_mem = std::make_shared<std::vector<uint8_t>>();
            if (!w.zip->extract(*w.entry, bytes_mem.get())) {
                ps2_log("[cdvd] %s doesn't decompress", w.path.c_str());
                return false;
            }
            if (bytes_mem->size() >= kZipSpillBytes) {
                if (auto tmp = spill_to_temp(*bytes_mem, w.path)) {
                    w.spill = std::move(tmp);
                    bytes_mem.reset();
                }
            }
            if (bytes_mem) {
                keep_zip_mem_locked(w, std::move(bytes_mem));
            }
        }
        if (w.spill) {
            w.used = ++g_use_clock;
#ifdef _WIN32
            bool sought = _fseeki64(w.spill.get(), static_cast<long long>(from), SEEK_SET) == 0;
#else
            bool sought = fseeko(w.spill.get(), static_cast<off_t>(from), SEEK_SET) == 0;
#endif
            if (!sought || std::fread(out + static_cast<size_t>(first - lsn) * kSectorSize, 1, static_cast<size_t>(bytes), w.spill.get()) != bytes) {
                ps2_log("[cdvd] %s: its temporary file doesn't read", w.path.c_str());
                return false;
            }
            continue;
        }
        w.used = ++g_use_clock;
        if (w.disc_sectors) {
            // The disc's own sectors in one read (sector by sector, a 20 MB cutscene member was
            // ten thousand seeks under the lock), then the appended bytes.
            uint32_t disc_end = std::min(last, v.lsn + w.disc_sectors);
            if (first < disc_end) {
                if (!read_locked(w.disc_lsn + (first - v.lsn), disc_end - first, out + static_cast<size_t>(first - lsn) * kSectorSize)) { // (the disc's, or an archive's, sectors)
                    return false;
                }
            }
            uint32_t tail_from = std::max(first, v.lsn + w.disc_sectors);
            if (tail_from < last && w.tail) {
                uint64_t at = static_cast<uint64_t>(tail_from - v.lsn - w.disc_sectors) * kSectorSize;
                uint64_t n = std::min<uint64_t>(static_cast<uint64_t>(last - tail_from) * kSectorSize, w.tail->total > at ? w.tail->total - at : 0);
                if (n && !read_tail_locked(*w.tail, at, n, out + static_cast<size_t>(tail_from - lsn) * kSectorSize)) {
                    ps2_log("[cdvd] %s: its appended part doesn't read", w.path.c_str());
                    return false;
                }
            }
            continue;
        }
        if (w.mem) {
            std::memcpy(out + static_cast<size_t>(first - lsn) * kSectorSize, w.mem->data() + from, static_cast<size_t>(bytes));
            continue;
        }
        if (!w.f) {
            if (g_open_files >= kMaxOpenFiles) {
                Virt* oldest = nullptr; // (the least recently read one closes: it opens again when read)
                for (Virt& o : g_virt) {
                    if (o.f && &o != &w && (!oldest || o.used < oldest->used)) {
                        oldest = &o;
                    }
                }
                if (oldest) {
                    std::fclose(oldest->f);
                    oldest->f = nullptr;
                    g_open_files--;
                }
            }
            w.f = ps2::open_file(w.file.empty() ? std::filesystem::u8path(w.path) : w.file, "rb");
            if (w.f) {
                g_open_files++;
            }
        }
        if (!w.f) {
            ps2_log("[cdvd] %s doesn't open (%s): its read fails", w.path.c_str(), std::strerror(errno)); // (rather than zeros the game takes for data)
            return false;
        }
#ifdef _WIN32
        bool sought = _fseeki64(w.f, static_cast<long long>(from), SEEK_SET) == 0;
#else
        bool sought = fseeko(w.f, static_cast<off_t>(from), SEEK_SET) == 0;
#endif
        size_t got = sought ? std::fread(out + static_cast<size_t>(first - lsn) * kSectorSize, 1, static_cast<size_t>(bytes), w.f) : 0;
        if (got != bytes) {
            return false;
        }
    }
    return true;
}

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool read_locked(uint32_t lsn, uint32_t count, void* dst)
{
    if (g_virt_next && lsn >= g_sector_count) {
        return read_virtual(lsn, count, dst);
    }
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
    g_iso = ps2::open_file(std::filesystem::u8path(iso_path), "rb");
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

bool cdvd_mount_archive(const std::filesystem::path& path, bool artwork, const std::function<bool(const std::string&)>& leave_out)
{
    ps2::HostAllocScope host_alloc;
    auto zip = std::make_shared<ps2::ZipReader>();
    if (!zip->open(path)) {
        ps2_log("[cdvd] %s isn't a readable zip archive", path.u8string().c_str());
        return false;
    }
    if (const size_t n = leave_out ? zip->leave_out(leave_out) : 0) {
        ps2_log("[cdvd] %s: %zu files left out", path.u8string().c_str(), n);
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    ps2_log("[cdvd] mounted %s (%zu files)", path.u8string().c_str(), zip->entries().size());
    Layer layer;
    layer.zip = zip;
    layer.artwork = artwork;
    g_layers.push_back(std::move(layer));
    return true;
}

std::string cdvd_source(const char* path)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t lsn = 0, size = 0;
    if (overlay_locked(path, &lsn, &size)) {
        auto v = g_virt_by.find(lower_path(path));
        return (v != g_virt_by.end() ? g_virt[v->second].path : std::string("?")) + ":" + std::to_string(size);
    }
    return g_iso ? "disc" : "";
}

bool cdvd_iso_open()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_iso != nullptr;
}

bool cdvd_mounted()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const Layer& l : g_layers) {
        if (l.zip) {
            return true;
        }
    }
    return g_iso != nullptr;
}

void cdvd_close_iso()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_iso) {
        std::fclose(g_iso);
        g_iso = nullptr;
    }
}

bool cdvd_read_sectors(uint32_t lsn, uint32_t count, void* dst)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    // IMOQ_DISC_LOG=file: every read's first sector and count, a line each (which parts of the
    // disc a run uses: docs/server.md, a server's disc).
    static std::FILE* log = [] {
        const char* p = std::getenv("IMOQ_DISC_LOG");
        return p && *p ? std::fopen(p, "w") : static_cast<std::FILE*>(nullptr);
    }();
    if (log) {
        std::fprintf(log, "%u %u\n", lsn, count);
        std::fflush(log);
    }
    return read_locked(lsn, count, dst);
}

namespace {
bool iso_find_locked(const char* path, uint32_t* lsn, uint32_t* size);
}

bool cdvd_find(const char* path, uint32_t* lsn, uint32_t* size)
{
    ps2::HostAllocScope host_alloc;
    std::unique_lock<std::mutex> lock(g_mutex);
    if (overlay_locked(path, lsn, size)) {
        // A large deflated archive entry goes to its temporary file here, outside the lock, before
        // the game reads it: decompressed at its first read (read_virtual), every other thread's
        // disc reads (the audio feeder's, the texture pack's) waited the whole time.
        auto at = g_virt_by.find(lower_path(path));
        if (at != g_virt_by.end()) {
            Virt& v = g_virt[at->second];
            if (v.zip && v.entry->deflated && !v.mem && !v.spill && v.entry->size >= kZipSpillBytes) {
                std::shared_ptr<ps2::ZipReader> zip = v.zip;
                const ps2::ZipReader::Entry* entry = v.entry;
                size_t index = at->second;
                std::string what = v.path;
                lock.unlock();
                std::vector<uint8_t> bytes;
                std::shared_ptr<std::FILE> tmp;
                if (zip->extract(*entry, &bytes)) {
                    tmp = spill_to_temp(bytes, what);
                }
                lock.lock();
                if (tmp && !g_virt[index].spill && !g_virt[index].mem) {
                    g_virt[index].spill = std::move(tmp);
                }
            }
        }
        return true; // (a whole file the overlay replaces or adds)
    }
    return iso_find_locked(path, lsn, size);
}

namespace {

// The disc's own file at path (no layer).
bool iso_find_locked(const char* path, uint32_t* lsn, uint32_t* size)
{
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

} // namespace

// ---- Shared looks (port/net/looks.cpp) ----

namespace {
size_t g_base_layers = SIZE_MAX; // the layers below the mods (cdvd_mark_base), SIZE_MAX: not marked

bool read_whole_locked(uint32_t lsn, uint32_t size, std::vector<uint8_t>* out)
{
    out->assign(static_cast<size_t>((static_cast<uint64_t>(size) + kSectorSize - 1) / kSectorSize) * kSectorSize, 0);
    if (!out->empty() && !read_locked(lsn, static_cast<uint32_t>(out->size() / kSectorSize), out->data())) {
        return false;
    }
    out->resize(size);
    return true;
}
} // namespace

void cdvd_mark_base()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_base_layers = g_layers.size();
}

bool cdvd_read_base(const std::string& rel, std::vector<uint8_t>* out)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::string key = lower_path(rel);
    size_t below = std::min(g_base_layers, g_layers.size());
    for (size_t i = below; i-- > 0;) {
        const Layer& l = g_layers[i];
        if (l.zip) {
            if (const ps2::ZipReader::Entry* e = l.zip->find(key)) {
                return e->size <= kMaxVirtBytes && l.zip->extract(*e, out);
            }
            continue;
        }
        if (l.files.count(key) || l.tree.count(key)) {
            return false; // (an unpacked tree as the base: --assets runs share nothing)
        }
    }
    uint32_t lsn = 0, size = 0;
    if (!iso_find_locked(("\\" + rel).c_str(), &lsn, &size)) {
        return false;
    }
    return read_whole_locked(lsn, size, out);
}

bool cdvd_from_artwork(const std::string& rel)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string key = lower_path(rel);
    for (auto l = g_layers.rbegin(); l != g_layers.rend(); ++l) {
        if (l->zip ? l->zip->find(key) != nullptr : l->files.count(key) || l->tree.count(key)) {
            return l->artwork;
        }
    }
    return false;
}
bool cdvd_read_file(const std::string& rel, std::vector<uint8_t>* out)
{
    ps2::HostAllocScope host_alloc;
    // A mod's own file (a texture pack's PNG) read outside the lock, given no sectors: the decode
    // workers then wait neither for each other nor for the game's loads, and leave no entry behind
    // for every disc read to pass or for the archive memory budget to hold.
    std::shared_ptr<ps2::ZipReader> zip;
    const ps2::ZipReader::Entry* entry = nullptr;
    std::filesystem::path file;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        std::string key = lower_path(rel);
        if (!g_virt_by.count(key)) {
            for (auto l = g_layers.rbegin(); l != g_layers.rend(); ++l) {
                if (l->zip) {
                    if ((entry = l->zip->find(key))) {
                        zip = l->zip;
                        break;
                    }
                    continue;
                }
                auto f = l->files.find(key);
                if (f != l->files.end()) {
                    file = f->second;
                    break;
                }
                if (l->tree.count(key)) {
                    break; // (an unpacked tree's member: packed as the game reads it, below)
                }
            }
        }
    }
    if (zip) {
        return zip->extract(*entry, out);
    }
    if (!file.empty()) {
        std::FILE* f = ps2::open_file(file, "rb");
        if (f) {
            std::error_code ec;
            uint64_t bytes = std::filesystem::file_size(file, ec);
            out->resize(ec ? 0 : static_cast<size_t>(bytes));
            bool ok = !ec && std::fread(out->data(), 1, out->size(), f) == out->size();
            std::fclose(f);
            if (ok) {
                return true;
            }
        }
        // (gone or unreadable since start-up: as the game would find it)
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t lsn = 0, size = 0;
    if (!overlay_locked(rel, &lsn, &size) && !iso_find_locked(("\\" + rel).c_str(), &lsn, &size)) {
        return false;
    }
    return read_whole_locked(lsn, size, out);
}

void cdvd_session_put(const std::string& rel, std::shared_ptr<std::vector<uint8_t>> bytes)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (bytes->size() > kMaxVirtBytes) {
        return;
    }
    Virt nv { place_locked(static_cast<uint32_t>(bytes->size())), static_cast<uint32_t>((bytes->size() + kSectorSize - 1) / kSectorSize),
        static_cast<uint32_t>(bytes->size()), "session:" + rel };
    nv.mem = std::move(bytes);
    g_virt.push_back(nv);
    g_virt_by[lower_path(rel)] = g_virt.size() - 1;
}

void cdvd_session_drop(const std::string& rel)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_virt_by.find(lower_path(rel));
    if (it == g_virt_by.end() || g_virt[it->second].path.rfind("session:", 0) != 0) {
        return;
    }
    g_virt[it->second].mem.reset(); // (its sectors read as zeros from now: nothing asks for them by name)
    g_virt[it->second].size = 0;
    g_virt[it->second].sectors = 0;
    g_virt_by.erase(it);
}

std::vector<std::string> cdvd_mod_paths(const std::string& prefix)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::string want = lower_path(prefix);
    std::set<std::string> out;
    for (size_t i = std::min(g_base_layers, g_layers.size()); i < g_layers.size(); i++) {
        const Layer& l = g_layers[i];
        if (l.zip) {
            for (const auto& e : l.zip->entries()) {
                std::string k = lower_path(e.name);
                if (k.rfind(want, 0) == 0 && !k.empty() && k.back() != '/') {
                    out.insert(k);
                }
            }
            continue;
        }
        for (const auto& [k, f] : l.files) {
            if (k.rfind(want, 0) == 0) {
                out.insert(k);
            }
        }
    }
    return std::vector<std::string>(out.begin(), out.end());
}

bool cdvd_has(const std::string& rel)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t lsn = 0, size = 0;
    return overlay_locked(rel, &lsn, &size);
}

void CdvdTail::add_bytes(std::vector<uint8_t> b)
{
    if (b.empty()) {
        return;
    }
    Part p;
    p.size = b.size();
    p.bytes = std::make_shared<const std::vector<uint8_t>>(std::move(b));
    starts.push_back(total);
    total += p.size;
    parts.push_back(std::move(p));
}

void CdvdTail::add_file(const std::filesystem::path& file, uint64_t offset, uint64_t size)
{
    if (!size) {
        return;
    }
    Part p;
    p.file = file;
    p.offset = offset;
    p.size = size;
    starts.push_back(total);
    total += size;
    parts.push_back(std::move(p));
}

void CdvdTail::pad(uint8_t fill)
{
    uint64_t to = (total + kSectorSize - 1) / kSectorSize * kSectorSize;
    if (to > total) {
        add_bytes(std::vector<uint8_t>(static_cast<size_t>(to - total), fill));
    }
}

bool cdvd_overlay_extend(const std::string& rel, uint32_t disc_lsn, uint32_t disc_size, std::shared_ptr<const CdvdTail> tail)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t disc_sectors = (disc_size + kSectorSize - 1) / kSectorSize;
    uint64_t bytes64 = static_cast<uint64_t>(disc_sectors) * kSectorSize + tail->total;
    if (bytes64 > kMaxVirtBytes) {
        ps2_log("[cdvd] %s: too large extended: the disc's is used", rel.c_str());
        return false;
    }
    uint32_t bytes = static_cast<uint32_t>(bytes64);
    Virt nv { place_locked(bytes), (bytes + kSectorSize - 1) / kSectorSize, bytes, rel };
    nv.tail = std::move(tail);
    nv.disc_lsn = disc_lsn;
    nv.disc_sectors = disc_sectors;
    g_virt.push_back(nv);
    g_virt_by[lower_path(rel)] = g_virt.size() - 1;
    return true;
}

uint32_t cdvd_sector_count()
{
    return g_sector_count;
}

std::vector<CdvdEntry> cdvd_list(const char* dir)
{
    std::vector<CdvdEntry> out;
    if (!g_iso) {
        // No disc image: the mounted archives' paths under `dir` (its files given sectors, as found).
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::mutex> lock(g_mutex);
        std::string prefix = lower_path(dir ? dir : "");
        if (!prefix.empty()) {
            prefix += '/';
        }
        std::set<std::string> seen;
        for (auto l = g_layers.rbegin(); l != g_layers.rend(); ++l) {
            if (!l->zip) {
                continue;
            }
            for (const auto& e : l->zip->entries()) {
                std::string low = lower_path(e.name);
                if (low.size() <= prefix.size() || low.compare(0, prefix.size(), prefix) != 0) {
                    continue;
                }
                size_t slash = low.find('/', prefix.size());
                std::string name = e.name.substr(prefix.size(), slash == std::string::npos ? std::string::npos : slash - prefix.size());
                if (!seen.insert(lower_path(name)).second) {
                    continue;
                }
                CdvdEntry entry { name, 0, 0, slash != std::string::npos };
                if (!entry.dir) {
                    overlay_locked(e.name, &entry.lsn, &entry.size);
                }
                out.push_back(entry);
            }
        }
        return out;
    }
    uint32_t dir_lsn = 0, dir_size = 0;
    if (!dir || !*dir || !std::strcmp(dir, "\\") || !std::strcmp(dir, "/")) {
        dir_lsn = g_root_lsn;
        dir_size = g_root_size;
    }
    else if (!cdvd_find(dir, &dir_lsn, &dir_size)) {
        return out;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t sectors = (dir_size + kSectorSize - 1) / kSectorSize;
    std::vector<uint8_t> buf(static_cast<size_t>(sectors) * kSectorSize);
    if (!read_locked(dir_lsn, sectors, buf.data())) {
        return out;
    }
    for (uint32_t s = 0; s < sectors; s++) {
        for (uint32_t off = s * kSectorSize, end = off + kSectorSize; off < end;) {
            uint8_t len = buf[off];
            if (len == 0) {
                break;
            }
            const uint8_t* rec = &buf[off];
            std::string name(reinterpret_cast<const char*>(rec + 33), rec[32]);
            if (name.size() != 1 || (name[0] != 0 && name[0] != 1)) {
                size_t v = name.find(';');
                if (v != std::string::npos) {
                    name.resize(v);
                }
                out.push_back({ name, le32(rec + 2), le32(rec + 10), (rec[25] & 2) != 0 });
            }
            off += len;
        }
    }
    return out;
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
        // Logged once a name: the game asks again and again for one it waits on (system/cdvd.cpp),
        // and a log line each time filled the disk.
        static std::mutex logged_mutex;
        static std::set<std::string> logged;
        std::lock_guard<std::mutex> lock(logged_mutex);
        if (logged.insert(name).second) {
            ps2_log("[cdvd] not found: %s (not logged again)", name);
        }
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
        // A blocking read lets the other EE threads run, but no longer waits as the drive would:
        // the data comes as fast as the machine reads it. The drive's pace (about 3 MB/s, on the
        // runtime's clock) stays for the game's own movie player, which relies on its reader
        // blocking so the thread that starts its decoder gets to run (it plays the movies only
        // without the movie library), and with IMOQ_DISC_SPEED=1.
        static const bool drive_speed = [] {
            const char* e = std::getenv("IMOQ_DISC_SPEED");
            return e && *e == '1';
        }();
        if (drive_speed || (!ps2::deterministic() && !ps2::movie::native_player() && ps2::movie_active())) { // (fallback movie player only)
            static std::chrono::steady_clock::time_point ready;
            auto now = ps2::clock_now(); // (virtual in a deterministic run)
            ready = std::max(ready, now) + std::chrono::microseconds(sectors * 2048ull * 1000000 / (3 * 1024 * 1024));
            if (ready > now) {
                ps2::kernel_block_for(std::chrono::duration_cast<std::chrono::microseconds>(ready - now));
            }
        }
        else {
            ps2::kernel_yield();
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

namespace {

bool add_folder(const std::filesystem::path& dir, bool baseline)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        ps2_log("[cdvd] no folder %s", dir.u8string().c_str());
        return false;
    }
    Layer layer;
    layer.root = dir;
    layer.baseline = baseline;
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_directory(ec) && it->path().filename() == ".cache") {
            it.disable_recursion_pending(); // (the packed-member cache: not game files)
            continue;
        }
        if (it->is_regular_file(ec)) {
            std::string rel = it->path().lexically_relative(dir).generic_string();
            layer.files[lower_path(rel)] = it->path();
        }
    }
    // An unpacked tree (port/assets/, the decomp's asset tools): its members by the paths the game asks for.
    std::filesystem::path tree = dir / "DATA" / "DATA.BIN";
    if (std::filesystem::is_directory(tree, ec)) {
        layer.tree_time = std::filesystem::last_write_time(dir / "DATA" / "DATA.BIN.json", ec);
        for (const auto& cat : std::filesystem::directory_iterator(tree, ec)) {
            if (!cat.is_directory(ec)) {
                continue;
            }
            for (const auto& m : std::filesystem::directory_iterator(cat.path(), ec)) {
                std::string name = m.path().filename().string();
                if (!m.is_directory(ec)) {
                    if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".bin") != 0) {
                        continue;
                    }
                    name.resize(name.size() - 4);
                }
                else if (!std::filesystem::exists(m.path() / "ccs.json", ec)) {
                    continue;
                }
                layer.tree[lower_path("data/" + cat.path().filename().string() + "/" + name)] = m.path();
            }
        }
        // (files of the tree itself aren't files by path)
        for (auto it = layer.files.begin(); it != layer.files.end();) {
            it = it->first.rfind("data/data.bin/", 0) == 0 || it->first == "data/data.bin.json" ? layer.files.erase(it) : std::next(it);
        }
    }
    ps2_log("[cdvd] %s %s: %zu files, %zu members of an unpacked tree", baseline ? "overlay" : "mod", dir.u8string().c_str(), layer.files.size(), layer.tree.size());
    g_layers.push_back(std::move(layer));
    return true;
}

} // namespace

bool cdvd_overlay_open(const std::string& dir)
{
    return add_folder(std::filesystem::u8path(dir), true);
}

bool cdvd_add_mod_folder(const std::filesystem::path& dir)
{
    return add_folder(dir, false);
}

int cdvd_overlay_prepare()
{
#ifdef IMOQ_HAVE_ASSETS
    ps2::HostAllocScope host_alloc;
    // The members each folder gives (no layer above having that path), not packed yet.
    struct Candidate {
        size_t layer;
        std::string key;
        std::filesystem::path src;
    };
    std::vector<Candidate> members;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        std::set<std::string> claimed;
        for (size_t i = g_layers.size(); i-- > 0;) {
            Layer& l = g_layers[i];
            for (const auto& [key, src] : l.tree) {
                if (!claimed.count(key) && !l.files.count(key) && !g_virt_by.count(key)) {
                    members.push_back({ i, key, src });
                }
            }
            if (l.zip) {
                for (const auto& e : l.zip->entries()) {
                    std::string k = e.name;
                    for (char& c : k) {
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    }
                    claimed.insert(k);
                }
            }
            for (const auto& [key, f] : l.files) {
                claimed.insert(key);
            }
            if (!l.baseline) {
                for (const auto& [key, src] : l.tree) {
                    claimed.insert(key);
                }
            }
        }
    }
    if (members.empty()) {
        return 0;
    }
    // Which were edited (a look at every file of an overlay's tree), then those packed, in parallel.
    std::atomic<size_t> next { 0 }, looked { 0 };
    std::vector<char> edited(members.size(), 0);
    unsigned n = std::max(1u, std::thread::hardware_concurrency());
    auto run = [&](auto&& work) {
        std::vector<std::thread> threads;
        for (unsigned t = 0; t < n; t++) {
            threads.emplace_back([&] {
                ps2::HostAllocScope host_alloc_thread;
                work();
            });
        }
        for (std::thread& t : threads) {
            t.join();
        }
    };
    run([&] {
        for (size_t i; (i = next++) < members.size();) {
            edited[i] = member_edited(g_layers[members[i].layer], members[i].src);
            size_t d = ++looked;
            if (d % 32 == 0 || d == members.size()) {
                ps2::status_progress("Looking for edited game files", d, members.size());
            }
        }
    });
    std::vector<size_t> todo;
    for (size_t i = 0; i < members.size(); i++) {
        if (edited[i]) {
            todo.push_back(i);
        }
    }
    std::vector<std::optional<Member>> packed(members.size());
    next = 0;
    std::atomic<size_t> done { 0 };
    run([&] {
        for (size_t k; (k = next++) < todo.size();) {
            size_t i = todo[k];
            const std::filesystem::path& src = members[i].src;
            std::error_code ec;
            ps2::status_progress(std::filesystem::is_directory(src / "blender", ec) ? "Importing Blender edits and packing" : "Packing edited files",
                done.load() + 1, todo.size(), src.parent_path().filename().u8string() + "/" + src.filename().u8string());
            packed[i] = member_bytes(members[i].key, src);
            done++;
        }
    });
    int count = 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    for (size_t i = 0; i < members.size(); i++) {
        Layer& l = g_layers[members[i].layer];
        if (!edited[i]) {
            l.unedited.insert(members[i].key);
            continue;
        }
        if (!packed[i]) {
            l.tree.erase(members[i].key);
            continue;
        }
        if (!g_virt_by.count(members[i].key)) {
            place_member_locked(members[i].key, members[i].src, std::move(*packed[i]));
            count++;
        }
    }
    ps2_log("[cdvd] %d edited members packed at start-up", count);
    return count;
#else
    return 0;
#endif
}

bool cdvd_overlay(const char* rel, uint32_t* lsn, uint32_t* size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    return overlay_locked(rel, lsn, size);
}

std::vector<std::filesystem::path> cdvd_overlay_dirs()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<std::filesystem::path> out;
    for (auto l = g_layers.rbegin(); l != g_layers.rend(); ++l) {
        if (!l->zip) {
            out.push_back(l->root);
        }
    }
    return out;
}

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

// ---- the asset overlay, for game code (pc_files.h) ----

namespace {

// "cdrom0:\\DATA\\town.bin" + "x.ccs" -> "DATA/town/x.ccs"
std::string entry_path(const char* category_path, const char* name)
{
    std::string c = category_path ? category_path : "";
    size_t colon = c.find(':');
    if (colon != std::string::npos) {
        c = c.substr(colon + 1);
    }
    for (char& ch : c) {
        ch = ch == '\\' ? '/' : ch;
    }
    while (!c.empty() && c.front() == '/') {
        c.erase(c.begin());
    }
    size_t dot = c.rfind('.');
    if (dot != std::string::npos && c.find('/', dot) == std::string::npos) {
        c.resize(dot);
    }
    return c + "/" + (name ? name : "");
}

} // namespace

#include "pc_files.h"

extern "C" int PC_FastLoad(void)
{
    static const int fast = [] {
        const char* e = std::getenv("IMOQ_DISC_SPEED");
        return e && *e == '1' ? 0 : 1;
    }();
    return fast;
}

extern "C" int PC_ReadEntry(unsigned int lsn, unsigned int size, int gzip, void* out, unsigned int out_size)
{
    ps2::HostAllocScope host_alloc; // (called on a game thread)
    if (!gzip) {
        // Whole sectors straight into the destination, the last one through a sector's buffer
        // when the destination ends inside it.
        if (!size || out_size < size) {
            return 0;
        }
        uint32_t whole = size / 2048;
        uint32_t rest = size % 2048;
        if (rest && out_size >= (whole + 1) * 2048ull) {
            whole++;
            rest = 0;
        }
        if (whole && !ps2::cdvd_read_sectors(lsn, whole, out)) {
            return 0;
        }
        if (rest) {
            uint8_t last[2048];
            if (!ps2::cdvd_read_sectors(lsn + whole, 1, last)) {
                return 0;
            }
            std::memcpy(static_cast<uint8_t*>(out) + static_cast<size_t>(whole) * 2048, last, rest);
        }
        return 1;
    }
    std::vector<uint8_t> raw(static_cast<size_t>((size + 2047) / 2048) * 2048);
    if (!size || !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(raw.size() / 2048), raw.data())) {
        return 0;
    }
#ifdef IMOQ_HAVE_MINIZ
    // The member's header: magic, method, flags, then (by the flags) extra, name, comment, CRC.
    if (size < 18 || raw[0] != 0x1F || raw[1] != 0x8B || raw[2] != 8) {
        return 0;
    }
    uint8_t flags = raw[3];
    size_t p = 10;
    if (flags & 4) {
        p += 2 + static_cast<size_t>(raw[p] | raw[p + 1] << 8);
    }
    for (uint8_t bit : { uint8_t(8), uint8_t(16) }) {
        if (flags & bit) {
            while (p < size && raw[p]) {
                p++;
            }
            p++;
        }
    }
    if (flags & 2) {
        p += 2;
    }
    if (p >= size) {
        return 0;
    }
    return ps2::Inflate(raw.data() + p, size - p, out, out_size, false);
#else
    (void)out;
    (void)out_size;
    return 0;
#endif
}

struct PcStreamPrefetch {
    struct Slot {
        PcStreamPrefetchReq Request;
        uint8_t* Buffer = nullptr;
        unsigned int Size = 0;
        bool Done = false;
    };

    std::vector<Slot> Slots;
    std::mutex Mutex;
    std::condition_variable Ready;
    std::atomic<bool> Cancel = false;
    std::thread Worker;

    ~PcStreamPrefetch()
    {
        Cancel = true;
        if (Worker.joinable()) {
            Worker.join();
        }
        for (const auto& slot : Slots) {
            std::free(slot.Buffer);
        }
    }
};

extern "C" int PC_FastStream(void)
{
    return PC_FastLoad() && !ps2::deterministic();
}

extern "C" unsigned char* PC_ReadStreamAlloc(unsigned int lsn, unsigned int size, unsigned int gzip_size, unsigned int* out_size)
{
    if (out_size) {
        *out_size = 0;
    }
    if (!size || (gzip_size && size < 4)) {
        return nullptr;
    }
    unsigned int needed = gzip_size ? gzip_size : size;
    if (gzip_size) {
        // Some STR1E entries understate their size. The gzip trailer can span sectors.
        uint8_t last[4096];
        const unsigned int first = (size - 4) / 2048;
        const unsigned int count = (size - 1) / 2048 - first + 1;
        if (ps2::cdvd_read_sectors(lsn + first, count, last)) {
            unsigned int actual;
            std::memcpy(&actual, last + (size - 4) % 2048, sizeof(actual));
            if (actual) {
                needed = actual;
            }
        }
    }

    // Stream decoders may read a final padded block.
    constexpr size_t padding = 64;
    const size_t length = needed;
    if (length > SIZE_MAX - padding) {
        return nullptr;
    }
    auto* buffer = static_cast<uint8_t*>(std::malloc(length + padding));
    if (!buffer || !PC_ReadEntry(lsn, size, gzip_size != 0, buffer, needed)) {
        std::free(buffer);
        return nullptr;
    }
    std::memset(buffer + needed, 0, padding);
    if (out_size) {
        *out_size = needed;
    }
    return buffer;
}

extern "C" void PC_FreeStreamBuf(void* buffer)
{
    std::free(buffer);
}

static void Prefetch_Streams(PcStreamPrefetch* job)
{
    for (auto& slot : job->Slots) {
        if (job->Cancel) {
            break;
        }
        const auto& request = slot.Request;
        if (request.skip) {
            continue;
        }
        unsigned int size;
        auto* buffer = PC_ReadStreamAlloc(request.lsn, request.size, request.gzip_size, &size);
        {
            std::lock_guard lock(job->Mutex);
            slot.Buffer = buffer;
            slot.Size = size;
            slot.Done = true;
        }
        job->Ready.notify_all();
    }
}

extern "C" PcStreamPrefetch* PC_StreamPrefetchStart(const PcStreamPrefetchReq* requests, size_t count)
{
    if (!requests || !count) {
        return nullptr;
    }

    ps2::HostAllocScope host_alloc;
    auto* job = new PcStreamPrefetch;
    job->Slots.resize(count);
    for (size_t index = 0; index < count; ++index) {
        auto& slot = job->Slots[index];
        slot.Request = requests[index];
        slot.Done = slot.Request.skip != 0;
    }
    job->Worker = std::thread(Prefetch_Streams, job);
    return job;
}

extern "C" unsigned char* PC_StreamPrefetchTake(PcStreamPrefetch* job, size_t index, unsigned int* out_size)
{
    if (!job || index >= job->Slots.size()) {
        if (out_size) {
            *out_size = 0;
        }
        return nullptr;
    }
    auto& slot = job->Slots[index];
    std::unique_lock lock(job->Mutex);
    job->Ready.wait(lock, [&slot] { return slot.Done; });
    if (out_size) {
        *out_size = std::exchange(slot.Size, 0);
    }
    return std::exchange(slot.Buffer, nullptr);
}

extern "C" void PC_StreamPrefetchDestroy(PcStreamPrefetch* job)
{
    delete job;
}

extern "C" int PC_DataOverride(const char* category_path, const char* name, unsigned int* lsn, unsigned int* size, int* flag)
{
    ps2::HostAllocScope host_alloc; // (called on a game thread: the path's string not in the game's heap,
                                    // which moved where the game's own blocks went and its timing with them)
    uint32_t l = 0, sz = 0;
    static const bool trace = std::getenv("IMOQ_DATA_TRACE") != nullptr; // (which files a scene loads: for modders)
    if (trace) {
        ps2_log("[data] %s", entry_path(category_path, name).c_str());
    }
    if (!ps2::cdvd_overlay(entry_path(category_path, name).c_str(), &l, &sz) || !sz) {
        return 0;
    }
    // gzip (1f 8b): DATA.BIN's flag is the decompressed size, gzip's trailer has it
    uint8_t first[2048], last[2048];
    int f = 0;
    if (ps2::cdvd_read_sectors(l, 1, first) && first[0] == 0x1f && first[1] == 0x8b && sz >= 18) {
        uint32_t end = sz - 4;
        if (ps2::cdvd_read_sectors(l + end / 2048, 1, last)) {
            uint32_t o = end % 2048;
            uint8_t b[4];
            for (int k = 0; k < 4; k++) {
                uint32_t at = o + static_cast<uint32_t>(k);
                if (at < 2048) {
                    b[k] = last[at];
                }
                else {
                    uint8_t next[2048];
                    ps2::cdvd_read_sectors(l + end / 2048 + 1, 1, next);
                    b[k] = next[at - 2048];
                }
            }
            f = static_cast<int>(b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24));
        }
    }
    *lsn = l;
    *size = sz;
    *flag = f;
    return 1;
}

extern "C" int PC_ExtractEntry(const char* dir, const char* category_path, const char* name, unsigned int lsn, unsigned int size)
{
    ps2::HostAllocScope host_alloc;
    std::filesystem::path out = std::filesystem::path(dir) / entry_path(category_path, name);
    std::error_code ec;
    std::filesystem::create_directories(out.parent_path(), ec);
    std::vector<uint8_t> data(static_cast<size_t>((size + 2047) / 2048) * 2048);
    if (!data.empty() && !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(data.size() / 2048), data.data())) {
        return 0;
    }
    std::FILE* f = std::fopen(out.string().c_str(), "wb");
    if (!f) {
        return 0;
    }
    bool ok = std::fwrite(data.data(), 1, size, f) == size;
    std::fclose(f);
    return ok ? 1 : 0;
}

#ifndef IMOQ_HAVE_ASSETS
// Without the asset tools (no miniz): the game's text tables register with nothing.
#include "pc_text.h"
extern "C" void PC_TextRegister(const char*, const PcTextTable*, int)
{
}
extern "C" void PC_TextRegisterType(const char*, unsigned long, const PcTextField*, int)
{
}
#endif

#ifndef IMOQ_HAVE_ASSETS
// Without the assets library there are no mods, so no bodies of theirs (port/assets/mod_bodies.cpp).
extern "C" void imoq_mod_bodies_read(void) {}
extern "C" int imoq_mod_body_count(void) { return 0; }
extern "C" int imoq_mod_body(int, char*, int, char*, int, int*, int*) { return 0; }
extern "C" int imoq_mod_body_portrait(int, const unsigned char**, const unsigned int**) { return 0; }
extern "C" void imoq_mod_weapons_read(void) {} // (port/assets/mod_weapons.cpp)
extern "C" int imoq_mod_weapon_count(void) { return 0; }
extern "C" int imoq_mod_weapon_get(int, struct imoq_mod_weapon*) { return 0; }
extern "C" int imoq_base_body_name_count(int) { return -1; } // (port/assets/looks.cpp)
extern "C" int imoq_mods_weapon(const char*, int, int, const void*, int) { return 0; }
#endif
