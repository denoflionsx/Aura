// DATA.BIN as editable folders (the decomp's tools/assets/archive.py): each gzip member decompressed
// into DATA/DATA.BIN/<category>/<name>/ (a CCS folder, ccs.cpp) or <name>.bin, and
// DATA/DATA.BIN.json naming the categories, their files and each member's gzip header. The
// entries come from the game's own tables (game/src/source/filelib.cpp, PC_AssetsUnpack).
//
// Packing writes each member back as a plain (uncompressed) file the asset overlay reads: the
// decompressed bytes are the Python tool's, byte for byte; recompressing them as the disc has them
// takes GNU gzip 1.2.4, which isn't part of the port.
#include "assets/ccs.h"
#include "assets/iso.h"
#include "assets/json.h"
#include "include/pc_files.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/zip.h"

#include <cstddef>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <atomic>
#include <chrono>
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
std::vector<Member> g_unpacked; // (the last unpack's members, for write_base)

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
    header->set("name", assets::latin1_to_utf8(std::string(m.begin() + 10, m.begin() + static_cast<std::ptrdiff_t>(end))));
    header->set("mtime", static_cast<long long>(mtime));
    header->set("xfl", static_cast<long long>(m[8]));
    header->set("os", static_cast<long long>(m[9]));
    return true;
}

// DATA.BIN offsets differ between regions. Keep the game's canonical paths while reading
// each region's 19 FILEDATA tables. PAL also contains alternate localized versions.
bool regional_members()
{
    const auto boot = ps2::cdvd_boot_file();
    const auto region = assets::region_of_boot_file(boot);
    if (region.empty() || region == "us") {
        return true;
    }
    uint32_t lsn, size, data_lsn, data_size;
    const std::string executable = "\\" + (region == "pal" ? "HACK.04E" : boot) + ";1";
    if (!ps2::cdvd_find(executable.c_str(), &lsn, &size) || !ps2::cdvd_find("\\DATA\\DATA.BIN;1", &data_lsn, &data_size) || size > 32 * 1024 * 1024) {
        return false;
    }
    std::string program((size + 2047) & ~2047u, '\0');
    if (!ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(program.size() / 2048), program.data())) {
        return false;
    }
    const char marker[32] = "FRAMEBUF.CCS";
    size_t pos = program.find(marker, 0, sizeof marker);
    if (pos == std::string::npos) {
        return false;
    }
    if (region == "jp") {
        g_members.erase(std::remove_if(g_members.begin(), g_members.end(), [](const Member& member) {
            return member.category == "desktop" && member.name >= "XDDWAL56.CCS" && member.name <= "XDDWAL95.CCS";
        }), g_members.end());
    }
    std::string category;
    std::map<std::string, std::pair<uint32_t, uint32_t>> files;
    uint32_t base = 0;
    for (Member& member : g_members) {
        if (category != member.category) {
            category = member.category;
            files.clear();
            uint32_t end = 0;
            for (;;) {
                if (pos + 44 > size) {
                    return false;
                }
                const char* row = program.data() + pos;
                pos += 44;
                if (!*row) {
                    break;
                }
                uint32_t offset, length;
                std::memcpy(&offset, row + 32, 4);
                std::memcpy(&length, row + 36, 4);
                if (offset % 2048 || base + uint64_t(offset) + length > data_size || !std::memchr(row, 0, 32)) {
                    return false;
                }
                files[row] = { data_lsn + (base + offset) / 2048, length };
                end = std::max(end, (offset + length + 2047) & ~2047u);
            }
            pos = (pos + 15) & ~size_t(15);
            base += end;
        }
        auto it = files.find(member.name);
        if (it == files.end()) {
            return false;
        }
        member.lsn = it->second.first;
        member.size = it->second.second;
    }
    return base == data_size;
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
    // Without the disc image, from the base archive by name (DATA/<category>/<name>, gzipped as
    // the disc has it): DATA.BIN there holds no members.
    if (!ps2::cdvd_iso_open()) {
        uint32_t l = 0, sz = 0;
        if (!ps2::cdvd_overlay(("DATA/" + category + "/" + name).c_str(), &l, &sz)) {
            ps2_log("[assets] %s/%s isn't in the game data", category.c_str(), name);
            return;
        }
        lsn = l;
        size = sz;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_members.push_back({ category, name, lsn, size, {}, false });
}

// ... then the unpacking, every member at once (as many at a time as there are cores). The count unpacked.
int PC_AssetsUnpackAll(const char* dir, bool extract)
{
    ps2::HostAllocScope host_alloc;
    if (ps2::cdvd_iso_open() && !regional_members()) {
        ps2_log("[assets] the regional catalog does not match DATA.BIN");
        g_members.clear();
        return 0;
    }
    if (extract) {
        int count = 0;
        for (const Member& member : g_members) {
            count += PC_ExtractEntry(dir, ("DATA/" + member.category).c_str(), member.name.c_str(), member.lsn, member.size);
        }
        g_members.clear();
        return count;
    }
    if (!dir || !*dir) { // (no folder: the members only listed, for the base archive: S1)
        g_unpacked = std::move(g_members);
        g_members.clear();
        return static_cast<int>(g_unpacked.size());
    }
    fs::path root = fs::path(dir) / "DATA" / "DATA.BIN";
    std::atomic<size_t> next { 0 };
    std::atomic<int> done { 0 };
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t i; (i = next++) < g_members.size();) {
            Member& m = g_members[i];
            ps2::status_progress("Unpacking DATA.BIN", i + 1, g_members.size(), m.category + "/" + m.name);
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
                    std::ofstream f(fs::path(out) += ".bin", std::ios::binary);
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
    g_unpacked = std::move(g_members);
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
            ps2::status_progress("Packing DATA.BIN", i + 1, jobs.size(), j.category + "/" + j.name);
            fs::path dir = src / "DATA" / "DATA.BIN" / j.category / j.name;
            try {
                std::vector<uint8_t> payload;
                if (fs::is_directory(dir)) {
                    payload = ccs_pack(dir);
                }
                else {
                    std::ifstream f(fs::path(dir) += ".bin", std::ios::binary);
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

// ---- The base archive (packaging): the disc as the game reads it, built from an unpacked tree ----

namespace {

struct DiscFile {
    std::string path; // "DATA/SNDDATA.BIN"
    uint32_t lsn, size;
};

void walk_disc(const std::string& dir, std::vector<DiscFile>* out)
{
    for (const ps2::CdvdEntry& e : ps2::cdvd_list(dir.empty() ? "\\" : ("\\" + dir).c_str())) {
        std::string path = dir.empty() ? e.name : dir + "/" + e.name;
        if (e.dir) {
            std::string sub = path;
            std::replace(sub.begin(), sub.end(), '/', '\\');
            walk_disc(sub, out);
        }
        else {
            std::string p = path;
            std::replace(p.begin(), p.end(), '\\', '/');
            if (p == "IOPRP255.IMG") {
                p = "IOPRP243.IMG";
            }
            else if (p == "VOICE1E/BGM.BIN") {
                p = "VOICE/BGM.BIN";
            }
            else if (p.rfind("VOICE", 0) == 0 && p.size() > 7 && p[7] == '/' && (p[5] == '1' || p[5] == '2') && (p[6] == 'E' || p[6] == 'J')) {
                p.replace(5, 2, std::string(p[5] == '2' ? "2" : "") + (p[6] == 'E' ? "_E" : ""));
            }
            out->push_back({ p, e.lsn, e.size });
        }
    }
}

std::vector<uint8_t> read_disc(uint32_t lsn, uint32_t size)
{
    std::vector<uint8_t> b(static_cast<size_t>((size + 2047) / 2048) * 2048);
    if (!b.empty() && !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(b.size() / 2048), b.data())) {
        throw std::runtime_error("the disc doesn't read");
    }
    b.resize(size);
    return b;
}

bool incompressible(const std::string& path)
{
    auto starts = [&](const char* p) { return path.rfind(p, 0) == 0; };
    return starts("STREAM/") || starts("VOICE") || starts("PSS/") || path == "DATA/SNDDATA.BIN";
}

} // namespace

std::vector<uint8_t> gunzip_bytes(const std::vector<uint8_t>& member)
{
    std::vector<uint8_t> payload;
    Json header;
    std::string why;
    if (!gunzip(member, &payload, &header, &why)) {
        throw std::runtime_error(why);
    }
    return payload;
}

int base_format(const fs::path& archive)
{
    ps2::HostAllocScope host_alloc;
    ps2::ZipReader zip;
    std::vector<uint8_t> bytes;
    const ps2::ZipReader::Entry* e = zip.open(archive) ? zip.find("imoq-base.json") : nullptr;
    if (!e || !zip.extract(*e, &bytes)) {
        return 0;
    }
    int format = 0;
    try {
        Json info = parse(std::string(bytes.begin(), bytes.end()));
        format = info.has("format") && info.at("format").is_number() ? static_cast<int>(info.at("format").as_int()) : 0;
    }
    catch (const std::exception&) {
        return 0;
    }
    // (The four volumes' archives first recorded 1 too: one with Quarantine's voice banks is one)
    if (format == 1 && zip.find("voice2/spc00.bin")) { // (find takes lower case)
        format = 2;
    }
    return format;
}

bool base_roundtrip()
{
    const char* v = std::getenv("IMOQ_BASE_ROUNDTRIP");
    return v && *v && std::strcmp(v, "0") != 0;
}

int write_base(const fs::path& tree, const fs::path& out, const std::vector<BaseExtra>& extras, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    std::mutex why_mutex;
    auto say = [&](const std::string& text) { // (the first reason is the one shown)
        std::lock_guard<std::mutex> lock(why_mutex);
        if (why && why->empty()) {
            *why = text;
        }
    };
    ps2::status_set("Listing the disc");
    std::vector<DiscFile> disc;
    walk_disc("", &disc);
    struct Job {
        std::string name;
        enum { MEMBER, SOUND, DISC, EXTRA } kind;
        size_t index; // the member, or the disc file
        std::vector<uint8_t> raw;  // deflated, or stored bytes
        uint64_t size = 0;
        uint32_t crc = 0;
        bool deflated = false;
    };
    std::vector<Job> jobs;
    std::set<std::string> replaced;
    for (size_t e = 0; e < extras.size(); e++) {
        jobs.push_back({ extras[e].path, Job::EXTRA, e, {} });
        replaced.insert(extras[e].path);
    }
    auto read_extra = [&](size_t e) {
        const BaseExtra& x = extras[e];
        if (!x.iso.empty()) {
            IsoImage iso;
            if (!iso.open(x.iso)) {
                throw std::runtime_error(x.iso + " doesn't open");
            }
            return iso.read(x.lsn, x.size);
        }
        std::ifstream f(x.host_file, std::ios::binary);
        std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (!f && !f.eof()) {
            throw std::runtime_error(x.host_file.u8string() + " doesn't read");
        }
        return b;
    };
    for (size_t i = 0; i < disc.size(); i++) {
        if (replaced.count(disc[i].path) || (replaced.count("STREAM/REGION.TBL") && disc[i].path.rfind("STREAM/", 0) == 0)) {
            continue;
        }
        if (disc[i].path == "DATA/DATA.BIN") {
            for (size_t m = 0; m < g_unpacked.size(); m++) {
                jobs.push_back({ "DATA/" + g_unpacked[m].category + "/" + g_unpacked[m].name, Job::MEMBER, m, {} });
            }
            jobs.push_back({ "DATA/DATA.BIN", Job::DISC, SIZE_MAX, {} }); // (its members are the entries above; the file only has to be found)
            continue;
        }
        jobs.push_back({ disc[i].path, disc[i].path == "DATA/SNDDATA.BIN" ? Job::SOUND : Job::DISC, i, {} });
    }
    // The unpacked tree's round trip (each member repacked and compared with the disc's; the disc's
    // kept either way) only checks the tools: done when asked (IMOQ_BASE_ROUNDTRIP=1, the tree
    // then unpacked first), not at every first start.
    const bool roundtrip = base_roundtrip();
    std::atomic<size_t> next { 0 }, done { 0 };
    std::atomic<int> differ { 0 }, failed { 0 };
    fs::path repacked = tree / ".repacked";
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t k; (k = next++) < jobs.size();) {
            Job& j = jobs[k];
            ps2::status_progress("Repacking", done.load() + 1, jobs.size(), j.name);
            try {
                std::vector<uint8_t> data;
                if (j.kind == Job::MEMBER && !roundtrip) {
                    done++;
                    continue; // (stored as the disc has it, read as it's written)
                }
                if (j.kind == Job::SOUND && !roundtrip) {
                    done++;
                    continue; // (likewise)
                }
                if (j.kind == Job::MEMBER) {
                    const Member& m = g_unpacked[j.index];
                    std::vector<uint8_t> payload, member = read_disc(m.lsn, m.size);
                    Json header;
                    std::string why;
                    if (!gunzip(member, &payload, &header, &why)) {
                        throw std::runtime_error(why);
                    }
                    fs::path dir = tree / "DATA" / "DATA.BIN" / m.category / m.name;
                    // (only a check of the tools: the disc's bytes are what's kept, so a repack that
                    // fails is a difference, not a failed base)
                    std::string repack_error;
                    try {
                        if (fs::is_directory(dir)) {
                            data = ccs_pack(dir);
                        }
                        else {
                            std::ifstream f(fs::path(dir) += ".bin", std::ios::binary);
                            data.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                        }
                    }
                    catch (const std::exception& e) {
                        repack_error = e.what();
                    }
                    if (!repack_error.empty() || data != payload) { // (the tools' round trip is exact: a difference is theirs)
                        ps2_log("[assets] base: %s doesn't repack as the disc has it%s%s; the disc's is used", j.name.c_str(),
                            repack_error.empty() ? "" : ": ", repack_error.c_str());
                        differ++;
                    }
                    // Kept gzipped as the disc has it (GNU gzip 1.2.4's bytes, which the tools don't
                    // reproduce): the game reads and inflates it as it did the disc's. A member served
                    // decompressed loads as many more sectors, each paced as the drive was.
                    data = std::move(member);
                    j.size = data.size();
                    j.raw = std::move(data);
                    done++;
                    continue;
                }
                else if (j.kind == Job::SOUND) {
                    std::vector<uint8_t> original = read_disc(disc[j.index].lsn, disc[j.index].size);
                    try {
                        if (pack_sound(tree, repacked) > 0) {
                            std::ifstream f(repacked / "DATA" / "SNDDATA.BIN", std::ios::binary);
                            data.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                        }
                    }
                    catch (const std::exception& e) {
                        ps2_log("[assets] base: SNDDATA.BIN: %s", e.what());
                        data.clear();
                    }
                    if (data != original) {
                        ps2_log("[assets] base: SNDDATA.BIN doesn't repack as the disc has it; the disc's is used");
                        differ++;
                        data = std::move(original);
                    }
                }
                else if (j.kind == Job::EXTRA) {
                    if (incompressible(j.name)) {
                        done++;
                        continue; // (stored: read as it's written)
                    }
                    data = read_extra(j.index);
                }
                else if (j.index != SIZE_MAX) {
                    if (incompressible(j.name)) {
                        done++;
                        continue; // (stored as the disc has it: read as it's written, one at a time)
                    }
                    data = read_disc(disc[j.index].lsn, disc[j.index].size);
                }
                j.size = data.size();
                if (!incompressible(j.name) && !data.empty()) {
                    uint32_t crc = 0;
                    std::vector<uint8_t> z = ps2::zip_deflate(data, 6, &crc);
                    if (!z.empty() && z.size() < data.size()) {
                        j.raw = std::move(z);
                        j.crc = crc;
                        j.deflated = true;
                    }
                }
                if (!j.deflated) {
                    j.raw = std::move(data);
                }
            }
            catch (const std::exception& e) {
                ps2_log("[assets] base: %s: %s", j.name.c_str(), e.what());
                say(j.name + ": " + e.what());
                failed++;
            }
            done++;
        }
    };
    {
        std::vector<std::thread> threads;
        for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) {
            threads.emplace_back(work);
        }
        for (std::thread& t : threads) {
            t.join();
        }
    }
    if (failed) {
        return 0;
    }
    fs::path tmp = out;
    tmp += ".tmp";
    ps2::ZipWriter zip;
    if (!zip.open(tmp)) {
        ps2_log("[assets] base: %s can't be written", tmp.u8string().c_str());
        say(tmp.u8string() + " can't be written.");
        return 0;
    }
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.name < b.name; });
    Json info = Json::object();
    info.set("format", kBaseFormat);
    info.set("disc", ps2::cdvd_boot_file());
    info.set("files", static_cast<long long>(jobs.size()));
    if (roundtrip) {
        info.set("differ", differ.load());
    }
    std::string info_text = dumps(info);
    bool ok = zip.add_stored("imoq-base.json", info_text.data(), info_text.size());
    // Stored files read as they're written, a few megabytes at a time (movies and stream banks are
    // hundreds of megabytes each; DATA.BIN's members, all of it): sectors from the disc, from
    // another volume's image, or a file built here.
    std::map<std::string, std::unique_ptr<IsoImage>> isos;
    auto stream = [&](const std::string& name, uint64_t size, const std::function<bool(uint64_t, uint32_t, uint8_t*)>& read_sectors) {
        constexpr uint64_t kBlock = 4u << 20;
        std::vector<uint8_t> block;
        uint64_t block_at = UINT64_MAX;
        bool bad = false;
        bool written = zip.add_stored_stream(name, size, [&](uint64_t ofs, void* buf, size_t n) -> size_t {
            size_t got = 0;
            while (got < n && ofs + got < size) {
                uint64_t at = (ofs + got) / kBlock * kBlock;
                if (at != block_at) {
                    uint64_t len = std::min<uint64_t>(kBlock, size - at);
                    block.resize(static_cast<size_t>((len + 2047) / 2048 * 2048));
                    if (!read_sectors(at / 2048, static_cast<uint32_t>(block.size() / 2048), block.data())) {
                        bad = true;
                        return got;
                    }
                    block_at = at;
                }
                uint64_t in = ofs + got - at;
                size_t k = static_cast<size_t>(std::min<uint64_t>({ n - got, std::min<uint64_t>(kBlock, size - at) - in }));
                std::memcpy(static_cast<uint8_t*>(buf) + got, block.data() + in, k);
                got += k;
            }
            return got;
        });
        if (bad) {
            ps2_log("[assets] base: %s doesn't read", name.c_str());
            say(name + " can't be read from the disc images. One may be incomplete or damaged: copy it from the disc again.");
        }
        return written && !bad;
    };
    for (size_t k = 0; k < jobs.size() && ok; k++) {
        Job& j = jobs[k];
        ps2::status_progress("Writing the archive", k + 1, jobs.size(), j.name);
        bool member = j.kind == Job::MEMBER && !roundtrip, sound = j.kind == Job::SOUND && !roundtrip;
        if (member || sound || (j.kind == Job::DISC && j.index != SIZE_MAX && incompressible(j.name))) {
            uint32_t lsn = member ? g_unpacked[j.index].lsn : disc[j.index].lsn;
            uint64_t size = member ? g_unpacked[j.index].size : disc[j.index].size;
            ok = stream(j.name, size, [&](uint64_t sector, uint32_t count, uint8_t* out) { return ps2::cdvd_read_sectors(lsn + static_cast<uint32_t>(sector), count, out); });
        }
        else if (j.kind == Job::EXTRA && incompressible(j.name)) {
            const BaseExtra& x = extras[j.index];
            if (!x.iso.empty()) {
                auto& iso = isos[x.iso];
                if (!iso) {
                    iso = std::make_unique<IsoImage>();
                    if (!iso->open(x.iso)) {
                        ps2_log("[assets] base: %s doesn't open", x.iso.c_str());
                        ok = false;
                        break;
                    }
                }
                ok = stream(j.name, x.size, [&](uint64_t sector, uint32_t count, uint8_t* out) {
                    try {
                        std::vector<uint8_t> b = iso->read(x.lsn + static_cast<uint32_t>(sector), count * 2048u);
                        std::memcpy(out, b.data(), std::min<size_t>(b.size(), count * 2048u));
                        return true;
                    }
                    catch (const std::exception&) {
                        return false;
                    }
                });
            }
            else {
                std::FILE* f = ps2::open_file(x.host_file, "rb");
                std::error_code fec;
                uint64_t size = fs::file_size(x.host_file, fec);
                ok = f && !fec && stream(j.name, size, [&](uint64_t sector, uint32_t count, uint8_t* out) {
                    std::memset(out, 0, count * 2048u);
#ifdef _WIN32
                    if (_fseeki64(f, static_cast<long long>(sector * 2048), SEEK_SET) != 0) return false;
#else
                    if (fseeko(f, static_cast<off_t>(sector * 2048), SEEK_SET) != 0) return false;
#endif
                    std::fread(out, 1, count * 2048u, f); // (the last block short: the rest zeros, not taken)
                    return !std::ferror(f);
                });
                if (f) std::fclose(f);
            }
            if (!ok) {
                ps2_log("[assets] base: %s: doesn't read", j.name.c_str());
                break;
            }
        }
        else {
            ok = j.deflated ? zip.add_deflated(j.name, j.raw, j.size, j.crc) : zip.add_stored(j.name, j.raw.data(), j.raw.size());
        }
        std::vector<uint8_t>().swap(j.raw);
    }
    ok = zip.finish() && ok;
    // Read back before it replaces anything: every file there. (Closed before the rename: Windows
    // won't rename an open file.)
    if (ok) {
        ps2::ZipReader check;
        ok = check.open(tmp) && check.entries().size() == jobs.size() + 1;
    }
    std::error_code ec;
    if (!ok) {
        ps2_log("[assets] base: writing %s failed", tmp.u8string().c_str());
        say("Writing " + tmp.u8string() + " failed. Is the drive full?");
        fs::remove(tmp, ec);
        return 0;
    }
    // (retried a while: on Windows a virus scanner or indexer can hold a new file open briefly)
    for (int attempt = 0; attempt < 20; attempt++) {
        fs::rename(tmp, out, ec);
        if (!ec) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    if (ec) {
        ps2_log("[assets] base: %s can't be renamed (%s)", out.u8string().c_str(), ec.message().c_str());
        say(out.u8string() + " can't be put in place (" + ec.message() + "). Another program, such as a virus scanner, may have it open.");
        std::error_code rec;
        fs::remove(tmp, rec);
        return 0;
    }
    if (roundtrip) {
        ps2_log("[assets] base: %s written (%zu files; %d repacked differently, the disc's used)", out.u8string().c_str(), jobs.size(), differ.load());
    }
    else {
        ps2_log("[assets] base: %s written (%zu files)", out.u8string().c_str(), jobs.size());
    }
    return static_cast<int>(jobs.size());
}

} // namespace assets
