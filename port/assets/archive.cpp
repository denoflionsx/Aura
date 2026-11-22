// DATA.BIN as editable folders (the decomp's tools/assets/archive.py): each gzip member decompressed
// into DATA/DATA.BIN/<category>/<name>/ (a CCS folder, ccs.cpp) or <name>.bin, and
// DATA/DATA.BIN.json naming the categories, their files and each member's gzip header. The
// entries come from the game's own tables (game/src/source/filelib.cpp, PC_AssetsUnpack).
//
// Packing writes each member back as a plain (uncompressed) file the asset overlay reads: the
// decompressed bytes are the Python tool's, byte for byte; recompressing them as the disc has them
// takes GNU gzip 1.2.4, which isn't part of the port.
#include "assets/ccs.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <miniz.h>

namespace fs = std::filesystem;

namespace {

struct Member {
    std::string category, name;
    uint32_t lsn, size;
    assets::Json gzip; // the header's fields, once read
    bool ok = false;
};

std::mutex g_mutex;
std::vector<Member> g_members;

std::string category_of(const char* path) // "cdrom0:\\DATA\\town.bin" -> "town"
{
    std::string p(path);
    size_t slash = p.rfind('\\');
    std::string c = slash == std::string::npos ? p : p.substr(slash + 1);
    if (c.size() >= 4 && c.compare(c.size() - 4, 4, ".bin") == 0) {
        c.resize(c.size() - 4);
    }
    return c;
}

// archive.gunzip: the payload and header fields of a member with a stored file name.
bool gunzip(const std::vector<uint8_t>& m, std::vector<uint8_t>* payload, assets::Json* header, std::string* why)
{
    if (m.size() < 18 || m[0] != 0x1F || m[1] != 0x8B || m[2] != 8 || m[3] != 8) {
        *why = "unexpected gzip header";
        return false;
    }
    size_t end = 10;
    while (end < m.size() && m[end]) {
        end++;
    }
    if (end >= m.size()) {
        *why = "no file name end";
        return false;
    }
    uint32_t isize = static_cast<uint32_t>(m[m.size() - 4] | m[m.size() - 3] << 8 | m[m.size() - 2] << 16 | static_cast<uint32_t>(m[m.size() - 1]) << 24);
    payload->assign(isize, 0);
    size_t got = tinfl_decompress_mem_to_mem(payload->data(), payload->size(), &m[end + 1], m.size() - end - 1, 0);
    if (got == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED || got != isize) {
        *why = "doesn't decompress";
        return false;
    }
    uint32_t mtime = static_cast<uint32_t>(m[4] | m[5] << 8 | m[6] << 16 | static_cast<uint32_t>(m[7]) << 24);
    *header = assets::Json::object();
    header->set("name", assets::latin1_to_utf8(std::string(m.begin() + 10, m.begin() + static_cast<long>(end))));
    header->set("mtime", static_cast<long long>(mtime));
    header->set("xfl", static_cast<long long>(m[8]));
    header->set("os", static_cast<long long>(m[9]));
    return true;
}

} // namespace

extern "C" {

// game/src/source/filelib.cpp (PC_AssetsUnpack): one DATA.BIN entry, in table order.
void PC_AssetsEntry(const char* category_path, const char* name, unsigned int lsn, unsigned int size)
{
    ps2::HostAllocScope host_alloc;
    std::string category = category_of(category_path);
    if (category.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_members.push_back({ category, name, lsn, size, {}, false });
}

// ... then the unpacking, every member at once (as many at a time as there are cores). The count unpacked.
int PC_AssetsUnpackAll(const char* dir)
{
    ps2::HostAllocScope host_alloc;
    fs::path root = fs::path(dir) / "DATA" / "DATA.BIN";
    std::atomic<size_t> next { 0 };
    std::atomic<int> done { 0 };
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t i; (i = next++) < g_members.size();) {
            Member& m = g_members[i];
            std::vector<uint8_t> raw(static_cast<size_t>((m.size + 2047) / 2048) * 2048);
            if (raw.empty() || !ps2::cdvd_read_sectors(m.lsn, static_cast<uint32_t>(raw.size() / 2048), raw.data())) {
                ps2_log("[assets] %s/%s: can't read it", m.category.c_str(), m.name.c_str());
                continue;
            }
            raw.resize(m.size);
            std::vector<uint8_t> payload;
            std::string why;
            if (!gunzip(raw, &payload, &m.gzip, &why)) {
                ps2_log("[assets] %s/%s: %s", m.category.c_str(), m.name.c_str(), why.c_str());
                continue;
            }
            fs::path out = root / m.category / m.name;
            static const bool trace = std::getenv("IMOQ_ASSETS_TRACE") != nullptr;
            if (trace) {
                ps2_log("[assets] %s/%s (%zu bytes)", m.category.c_str(), m.name.c_str(), payload.size());
            }
            try {
                static const uint8_t ccs_magic[4] = { 0x01, 0x00, 0xCC, 0xCC };
                if (payload.size() >= 4 && std::memcmp(payload.data(), ccs_magic, 4) == 0) {
                    assets::ccs_unpack(payload, out);
                }
                else {
                    fs::create_directories(out.parent_path());
                    std::ofstream f(out.string() + ".bin", std::ios::binary);
                    f.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
                }
                m.ok = true;
                done++;
            }
            catch (const std::exception& e) {
                ps2_log("[assets] %s/%s: %s", m.category.c_str(), m.name.c_str(), e.what());
            }
        }
    };
    unsigned n = std::getenv("IMOQ_ASSETS_TRACE") ? 1u : std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < n; t++) {
        threads.emplace_back(work);
    }
    for (std::thread& t : threads) {
        t.join();
    }
    // DATA.BIN.json: the categories in table order, their files and gzip headers.
    assets::Json categories = assets::Json::array();
    for (const Member& m : g_members) {
        if (!categories.size() || categories[categories.size() - 1].at("name").str() != m.category) {
            assets::Json c = assets::Json::object();
            c.set("name", m.category);
            c.set("files", assets::Json::array());
            categories.push(c);
        }
        assets::Json f = assets::Json::object();
        f.set("name", m.name);
        f.set("gzip", m.gzip);
        categories[categories.size() - 1].find("files")->push(f);
    }
    assets::Json manifest = assets::Json::object();
    manifest.set("categories", categories);
    std::ofstream(fs::path(dir) / "DATA" / "DATA.BIN.json", std::ios::binary) << assets::dumps(manifest);
    g_members.clear();
    return done;
}

} // extern "C"

namespace assets {

// The unpacked tree's DATA.BIN members, packed (ccs_pack) as plain files in the asset overlay's
// layout: OUT/DATA/<category>/<name>. The count written; problems logged.
int pack_data_bin(const fs::path& src, const fs::path& out)
{
    std::ifstream mf(src / "DATA" / "DATA.BIN.json", std::ios::binary);
    if (!mf) {
        ps2_log("[assets] no %s", (src / "DATA" / "DATA.BIN.json").string().c_str());
        return 0;
    }
    std::string text((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
    Json manifest = parse(text);
    struct Job {
        std::string category, name;
    };
    std::vector<Job> jobs;
    for (const Json& c : manifest.at("categories").items()) {
        for (const Json& f : c.at("files").items()) {
            jobs.push_back({ c.at("name").str(), f.at("name").str() });
        }
    }
    std::atomic<size_t> next { 0 };
    std::atomic<int> done { 0 };
    auto work = [&] {
        for (size_t i; (i = next++) < jobs.size();) {
            const Job& j = jobs[i];
            fs::path dir = src / "DATA" / "DATA.BIN" / j.category / j.name;
            try {
                std::vector<uint8_t> payload;
                if (fs::is_directory(dir)) {
                    payload = ccs_pack(dir);
                }
                else {
                    std::ifstream f(dir.string() + ".bin", std::ios::binary);
                    payload.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                }
                fs::path to = out / "DATA" / j.category / j.name;
                fs::create_directories(to.parent_path());
                std::ofstream f(to, std::ios::binary);
                f.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
                done++;
            }
            catch (const std::exception& e) {
                ps2_log("[assets] %s/%s: %s", j.category.c_str(), j.name.c_str(), e.what());
            }
        }
    };
    unsigned n = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < n; t++) {
        threads.emplace_back(work);
    }
    for (std::thread& t : threads) {
        t.join();
    }
    return done;
}

} // namespace assets
