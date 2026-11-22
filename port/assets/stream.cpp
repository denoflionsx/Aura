// STREAM's cutscene archives as editable folders (the decomp's tools/assets/stream.py): each gzip
// member of STREAM/STR1.BIN, STR1E.BIN, STRCMN.BIN and STRCMNE.BIN decompressed into
// STREAM/<file>/<member name>/ (a CCS folder, ccs.cpp) or .bin, an English member the same as the
// Japanese one naming the Japanese folder; STREAM/streams.json lists each file's members (offset,
// folder, gzip header) and the strtbl/strtblp tables from the executable, with the languages that
// point to each.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <array>
#include <map>
#include <set>
#include <thread>

#include <miniz.h>

namespace fs = std::filesystem;

namespace assets {

namespace {

constexpr size_t SECTOR = 2048;
const char* const FILES[][2] = { { "STR1.BIN", "STR1E.BIN" }, { "STRCMN.BIN", "STRCMNE.BIN" } };

bool read_disc_file(const std::string& path, std::vector<uint8_t>* out)
{
    uint32_t lsn = 0, size = 0;
    if (!ps2::cdvd_find(path.c_str(), &lsn, &size)) {
        return false;
    }
    out->assign(static_cast<size_t>((size + 2047) / 2048) * 2048, 0);
    if (!out->empty() && !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(out->size() / 2048), out->data())) {
        return false;
    }
    out->resize(size);
    return true;
}

// The raw deflate stream at `at`: its payload and how many bytes it took.
bool inflate_at(const std::vector<uint8_t>& d, size_t at, std::vector<uint8_t>* out, size_t* used)
{
    mz_stream s {};
    if (mz_inflateInit2(&s, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
        return false;
    }
    s.next_in = d.data() + at;
    s.avail_in = static_cast<unsigned int>(std::min<size_t>(d.size() - at, 0xFFFFFFFFu));
    out->clear();
    std::vector<uint8_t> buf(1 << 20);
    int r;
    do {
        s.next_out = buf.data();
        s.avail_out = static_cast<unsigned int>(buf.size());
        r = mz_inflate(&s, MZ_NO_FLUSH);
        out->insert(out->end(), buf.data(), buf.data() + (buf.size() - s.avail_out));
    } while (r == MZ_OK);
    *used = static_cast<size_t>(s.total_in);
    mz_inflateEnd(&s);
    return r == MZ_STREAM_END;
}

struct StreamMember {
    size_t offset, length, start; // the member's bytes, and where its deflate stream starts
    Json header;
    std::string digest;
};

std::vector<StreamMember> members(const std::vector<uint8_t>& d, const std::string& file)
{
    std::vector<StreamMember> out;
    size_t position = 0;
    std::vector<uint8_t> payload;
    while (position < d.size()) {
        if (d.size() < position + 10 || std::memcmp(&d[position], "\x1f\x8b\x08\x08", 4) != 0) {
            throw std::runtime_error(file + ": expected a gzip member with a file name");
        }
        size_t z = position + 10;
        while (z < d.size() && d[z]) {
            z++;
        }
        size_t start = z + 1;
        Json header = Json::object();
        header.set("name", latin1_to_utf8(std::string(d.begin() + static_cast<long>(position + 10), d.begin() + static_cast<long>(z))));
        header.set("mtime", static_cast<long long>(d[position + 4] | d[position + 5] << 8 | d[position + 6] << 16 | static_cast<uint32_t>(d[position + 7]) << 24));
        header.set("xfl", static_cast<long long>(d[position + 8]));
        header.set("os", static_cast<long long>(d[position + 9]));
        size_t used = 0;
        if (!inflate_at(d, start, &payload, &used)) {
            throw std::runtime_error(file + ": a member doesn't inflate");
        }
        size_t length = start + used + 8 - position;
        out.push_back({ position, length, start, header, sha1_hex(payload.data(), payload.size()) });
        size_t gap = (SECTOR - length % SECTOR) % SECTOR;
        for (size_t i = position + length; i < std::min(d.size(), position + length + gap); i++) {
            if (d[i] != 0xFF) {
                throw std::runtime_error(file + ": unexpected fill after a member");
            }
        }
        position += length + gap;
    }
    return out;
}

void unpack_payload(const std::vector<uint8_t>& payload, const fs::path& out)
{
    static const uint8_t magic[4] = { 0x01, 0x00, 0xCC, 0xCC };
    if (payload.size() >= 4 && std::memcmp(payload.data(), magic, 4) == 0) {
        ccs_unpack(payload, out);
    }
    else {
        fs::create_directories(out.parent_path());
        std::ofstream f(out.string() + ".bin", std::ios::binary);
        f.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
    }
}

uint32_t le32(const std::vector<uint8_t>& b, size_t at)
{
    return static_cast<uint32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | static_cast<uint32_t>(b[at + 3]) << 24);
}

// read_tables: {unit: [{name, entries}]} in address order, and the languages pointing to each table.
void read_tables(const Elf& elf, Json* tables_out, Json* languages_out)
{
    static const char* const units[][3] = { { "strtbl", "strTitle1_1Tbl", "streamTbl" }, { "strtblp", "str6100TblE", "streamTblE" } };
    Json tables = Json::object();
    for (const auto& u : units) {
        uint32_t start = elf.symbol(u[1]).value, end = elf.symbol(u[2]).value;
        Json list = Json::array();
        for (const ElfSymbol& s : elf.objects()) {
            if (s.value < start || s.value >= end) {
                continue;
            }
            std::vector<uint8_t> raw = elf.read(s.value, s.size);
            Json entries = Json::array();
            for (size_t i = 0; i + 20 <= raw.size(); i += 20) {
                uint32_t name = le32(raw, i);
                Json row = Json::array();
                row.push(name ? Json(latin1_to_utf8(elf.string(name))) : Json());
                row.push(static_cast<long long>(static_cast<int32_t>(le32(raw, i + 4))));
                row.push(static_cast<long long>(static_cast<int32_t>(le32(raw, i + 8))));
                row.push(static_cast<long long>(static_cast<int16_t>(raw[i + 12] | raw[i + 13] << 8)));
                row.push(static_cast<long long>(static_cast<int16_t>(raw[i + 14] | raw[i + 15] << 8)));
                row.push(static_cast<long long>(le32(raw, i + 16)));
                entries.push(row);
            }
            Json t = Json::object();
            t.set("name", s.name);
            t.set("entries", entries);
            list.push(t);
        }
        tables.set(u[0], list);
    }
    std::map<uint32_t, std::string> names;
    for (const ElfSymbol& s : elf.objects()) {
        names[s.value] = s.name; // (the last at an address)
    }
    std::vector<std::pair<std::string, std::set<std::string>>> langs; // (first-seen order)
    for (const auto& [pointers, language] : { std::pair<const char*, const char*> { "streamTbl", "" }, { "streamTblE", "E" } }) {
        std::vector<uint8_t> raw = elf.symbol_bytes(pointers);
        for (size_t i = 0; i + 4 <= raw.size(); i += 4) {
            const std::string& n = names.at(le32(raw, i));
            auto it = std::find_if(langs.begin(), langs.end(), [&](const auto& p) { return p.first == n; });
            if (it == langs.end()) {
                langs.push_back({ n, {} });
                it = langs.end() - 1;
            }
            it->second.insert(language);
        }
    }
    Json languages = Json::object();
    for (const auto& [n, set] : langs) {
        Json a = Json::array();
        for (const std::string& l : set) {
            a.push(l);
        }
        languages.set(n, a);
    }
    *tables_out = tables;
    *languages_out = languages;
}

} // namespace

// stream.unpack: STREAM's files into DIR/STREAM/. The count of members unpacked.
int unpack_stream(const fs::path& out, bool write_payloads)
{
    ps2::HostAllocScope host_alloc;
    std::vector<uint8_t> exe;
    std::string boot = ps2::cdvd_boot_file();
    Elf elf;
    if (boot.empty() || !read_disc_file("\\" + boot + ";1", &exe) || !elf.load(std::move(exe))) {
        ps2_log("[assets] STREAM: the disc's executable doesn't read");
        return 0;
    }
    fs::path root = out / "STREAM";
    Json files = Json::object();
    std::map<std::string, std::pair<std::string, std::string>> payloads; // "<file>/<member>" -> (digest, source)
    int done = 0;
    for (const auto& pair : FILES) {
        std::string japanese = pair[0];
        for (const char* name : pair) {
            std::vector<uint8_t> data;
            if (!read_disc_file(std::string("\\STREAM\\") + name + ";1", &data)) {
                ps2_log("[assets] STREAM/%s isn't on the disc", name);
                continue;
            }
            std::vector<StreamMember> list = members(data, name);
            struct Job {
                size_t index;
                fs::path to;
            };
            std::vector<Job> jobs;
            Json entries = Json::array();
            for (size_t i = 0; i < list.size(); i++) {
                const StreamMember& m = list[i];
                std::string member = utf8_to_latin1(m.header.at("name").str());
                std::string source = latin1_to_utf8(std::string(name) + "/" + member);
                auto shared = payloads.find(japanese + "/" + member);
                if (name != japanese && shared != payloads.end() && shared->second.first == m.digest) {
                    source = shared->second.second;
                }
                else {
                    if (write_payloads) {
                        jobs.push_back({ i, root / fs::u8path(source) });
                    }
                    payloads[std::string(name) + "/" + member] = { m.digest, source };
                }
                Json e = Json::object();
                e.set("offset", static_cast<long long>(m.offset));
                e.set("source", source);
                e.set("gzip", m.header);
                entries.push(e);
            }
            files.set(name, entries);
            std::atomic<size_t> next { 0 };
            std::atomic<int> ok { 0 };
            auto work = [&] {
                ps2::HostAllocScope host_alloc_thread;
                std::vector<uint8_t> payload;
                for (size_t j; (j = next++) < jobs.size();) {
                    const StreamMember& m = list[jobs[j].index];
                    ps2::status_progress("Unpacking cutscenes", j + 1, jobs.size(), jobs[j].to.filename().u8string());
                    size_t used;
                    try {
                        if (!inflate_at(data, m.start, &payload, &used)) {
                            throw std::runtime_error("doesn't inflate");
                        }
                        unpack_payload(payload, jobs[j].to);
                        ok++;
                    }
                    catch (const std::exception& e) {
                        ps2_log("[assets] STREAM/%s: %s", jobs[j].to.string().c_str(), e.what());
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
            done += ok;
        }
    }
    Json manifest = Json::object();
    manifest.set("files", files);
    Json tables, languages;
    read_tables(elf, &tables, &languages);
    manifest.set("tables", tables);
    manifest.set("languages", languages);
    fs::create_directories(root);
    std::ofstream(root / "streams.json", std::ios::binary) << dumps(manifest);
    return done;
}

} // namespace assets

// ---- The asset overlay's edited STREAM members ----

namespace assets {

namespace {

// archive.gzip, with miniz's deflate (a valid member the game's ungzip reads; not retail's bytes).
std::vector<uint8_t> gzip_member(const std::vector<uint8_t>& payload, const Json& header)
{
    size_t len = 0;
    void* z = tdefl_compress_mem_to_heap(payload.data(), payload.size(), &len, TDEFL_DEFAULT_MAX_PROBES);
    if (!z) {
        throw std::runtime_error("deflate failed");
    }
    std::vector<uint8_t> out = { 0x1F, 0x8B, 0x08, 0x08 };
    uint32_t mtime = static_cast<uint32_t>(header.at("mtime").as_int());
    for (int i = 0; i < 4; i++) {
        out.push_back(static_cast<uint8_t>(mtime >> (8 * i)));
    }
    out.push_back(static_cast<uint8_t>(header.at("xfl").as_int()));
    out.push_back(static_cast<uint8_t>(header.at("os").as_int()));
    std::string name = utf8_to_latin1(header.at("name").str());
    out.insert(out.end(), name.begin(), name.end());
    out.push_back(0);
    out.insert(out.end(), static_cast<uint8_t*>(z), static_cast<uint8_t*>(z) + len);
    mz_free(z);
    uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, payload.data(), payload.size()));
    uint32_t isize = static_cast<uint32_t>(payload.size());
    for (uint32_t v : { crc, isize }) {
        for (int i = 0; i < 4; i++) {
            out.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
    }
    return out;
}

bool edited_since(const fs::path& p, fs::file_time_type baseline)
{
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        for (auto it = fs::recursive_directory_iterator(p, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec) && it->last_write_time(ec) > baseline) {
                return true;
            }
        }
        return false;
    }
    fs::path bin = p.string() + ".bin";
    return fs::exists(bin, ec) && fs::last_write_time(bin, ec) > baseline;
}

} // namespace

int patch_streams(const fs::path& dir)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    fs::path root = dir / "STREAM", manifest_path = root / "streams.json";
    if (!fs::exists(manifest_path, ec)) {
        return 0;
    }
    fs::file_time_type baseline = fs::last_write_time(manifest_path, ec);
    std::ifstream mf(manifest_path, std::ios::binary);
    Json manifest = parse(std::string((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>()));
    // The members edited since the tree was unpacked.
    std::map<std::string, fs::path> sources;
    std::set<std::string> looked;
    for (const auto& [file, entries] : manifest.at("files").members()) {
        for (const Json& e : entries.items()) {
            const std::string& source = e.at("source").str();
            if (looked.insert(source).second && edited_since(root / safe_relative(source), baseline)) {
                sources[source] = root / safe_relative(source);
            }
        }
    }
    return patch_streams_with(manifest, sources);
}

int patch_streams_with(const Json& manifest, const std::map<std::string, fs::path>& sources)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    if (sources.empty()) {
        return 0;
    }
    // Each STREAM file's edited members: packed, gzipped and appended; (file, retail offset) -> (offset, size, length).
    std::map<std::pair<std::string, int64_t>, std::array<int64_t, 3>> moved;
    int count = 0;
    for (const auto& [file, entries] : manifest.at("files").members()) {
        uint32_t lsn = 0, size = 0;
        if (!ps2::cdvd_find((std::string("\\STREAM\\") + file + ";1").c_str(), &lsn, &size)) {
            continue;
        }
        auto tail = std::make_shared<std::vector<uint8_t>>();
        size_t end = (size + SECTOR - 1) / SECTOR * SECTOR;
        for (const Json& e : entries.items()) {
            const std::string& source = e.at("source").str();
            auto edited = sources.find(source);
            if (edited == sources.end()) {
                continue;
            }
            fs::path src = edited->second;
            ps2::status_progress("Packing an edited cutscene", 0, 0, source);
            // Cached gzipped (the header's fields are the manifest's: part of the key).
            fs::path keyed = fs::is_directory(src, ec) ? src : fs::path(src.string() + ".bin");
            std::string identity = "stream:" + source + ":" + e.at("gzip").dump();
            std::vector<uint8_t> member;
            size_t payload_size = 0;
            if (auto hit = cache_get("stream-" + cache_key(identity, keyed) + ".gz"); hit && hit->size() >= 4) {
                member = std::move(*hit);
                const uint8_t* t = &member[member.size() - 4];
                payload_size = static_cast<size_t>(t[0] | t[1] << 8 | t[2] << 16 | static_cast<uint32_t>(t[3]) << 24); // (ISIZE)
            }
            else {
                std::vector<uint8_t> payload;
                try {
                    if (fs::is_directory(src, ec)) {
                        payload = ccs_pack(src);
                    }
                    else {
                        std::ifstream f(src.string() + ".bin", std::ios::binary);
                        payload.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    }
                }
                catch (const std::exception& ex) {
                    ps2_log("[assets] STREAM/%s doesn't pack (%s): the disc's is used", source.c_str(), ex.what());
                    continue;
                }
                member = gzip_member(payload, e.at("gzip"));
                payload_size = payload.size();
                cache_put("stream-" + cache_key(identity, keyed) + ".gz", member);
            }
            int64_t offset = static_cast<int64_t>(end + tail->size());
            moved[{ file, e.at("offset").as_int() }] = { offset, static_cast<int64_t>(member.size()), static_cast<int64_t>(payload_size) };
            tail->insert(tail->end(), member.begin(), member.end());
            tail->resize((tail->size() + SECTOR - 1) / SECTOR * SECTOR, 0xFF);
            count++;
            ps2_log("[assets] STREAM/%s: packed (%zu bytes) for %s", source.c_str(), payload_size, file.c_str());
        }
        if (!tail->empty()) {
            ps2::cdvd_overlay_extend("STREAM/" + file, lsn, size, tail);
        }
    }
    if (moved.empty()) {
        return 0;
    }
    // stream.relocate's table_file: the file and base each table's offsets are from; then each entry
    // naming a moved member pointed at its new place.
    std::map<std::string, std::set<std::string>> languages;
    for (const auto& [name, list] : manifest.at("languages").members()) {
        for (const Json& l : list.items()) {
            languages[name].insert(l.str());
        }
    }
    size_t ptr = sizeof(void*);
    size_t ofs_at = ptr, size_at = ptr + 4, gzip_at = ptr + 12;
    size_t element = (ptr + 16 + ptr - 1) / ptr * ptr;
    int patched = 0;
    for (const auto& [unit, tables] : manifest.at("tables").members()) {
        for (const Json& table : tables.items()) {
            const std::string& name = table.at("name").str();
            const Json& entries = table.at("entries");
            std::string file;
            int64_t base = 0;
            size_t first = 1;
            if (name.rfind("str7000Tbl", 0) == 0 && name != "str7000Tbl" && name != "str7000TblE") {
                bool english = name.back() == 'E';
                for (const Json& t : tables.items()) {
                    if (t.at("name").str() == (english ? "str7000TblE" : "str7000Tbl")) {
                        base = t.at("entries")[0][1].as_int();
                    }
                }
                file = english ? "STRCMNE.BIN" : "STRCMN.BIN";
                first = 0;
            }
            else {
                int64_t kind = entries[0][3].as_int();
                if (kind != 0 && kind != 1) {
                    continue;
                }
                file = kind == 0 ? "STRCMN.BIN" : "STR1.BIN";
                const std::set<std::string>& lang = languages[name];
                if (lang == std::set<std::string> { "E" }) {
                    file = kind == 0 ? "STRCMNE.BIN" : "STR1E.BIN";
                }
                else if (lang != std::set<std::string> { "" }) {
                    continue;
                }
                base = entries[0][1].as_int();
            }
            unsigned long bytes = 0;
            uint8_t* mem = static_cast<uint8_t*>(registered_table(unit, name, &bytes));
            if (!mem || bytes != element * entries.size()) {
                bool touches = false;
                for (size_t i = first; i < entries.size() && !entries[i][0].is_null(); i++) {
                    touches |= moved.count({ file, base + entries[i][1].as_int() }) != 0;
                }
                if (touches) {
                    ps2_log("[assets] STREAM: %s isn't a table this build knows: its edited members aren't used", name.c_str());
                }
                continue;
            }
            for (size_t i = first; i < entries.size(); i++) {
                if (entries[i][0].is_null()) {
                    break;
                }
                auto m = moved.find({ file, base + entries[i][1].as_int() });
                if (m == moved.end()) {
                    continue;
                }
                uint8_t* e = mem + i * element;
                int32_t ofs = static_cast<int32_t>(m->second[0] - base), size = static_cast<int32_t>(m->second[1]);
                uint32_t gzip = static_cast<uint32_t>(m->second[2]);
                std::memcpy(e + ofs_at, &ofs, 4);
                std::memcpy(e + size_at, &size, 4);
                std::memcpy(e + gzip_at, &gzip, 4);
                patched++;
            }
        }
    }
    ps2_log("[assets] STREAM: %d edited members, %d table entries pointed at them", count, patched);
    return count;
}

} // namespace assets
