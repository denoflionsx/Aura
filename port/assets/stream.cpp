// STREAM's cutscene archives as editable folders (the decomp's tools/assets/stream.py): each gzip
// member of STREAM/STR1.BIN, STR1E.BIN, STRCMN.BIN and STRCMNE.BIN decompressed into
// STREAM/<file>/<member name>/ (a CCS folder, ccs.cpp) or .bin, an English member the same as the
// Japanese one naming the Japanese folder; STREAM/streams.json lists each file's members (offset,
// folder, gzip header) and the strtbl/strtblp tables from the executable, with the languages that
// point to each.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/iso.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <cstddef>
#include <algorithm>
#include <atomic>
#include <cstdio>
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
// Bank 6 is STRKR on KR. The US-only Japanese banks (6 and 7) are rebuilt on import.
const char* const BANKS[] = { "STRCMNE.BIN", "STR1E.BIN", "STR2E.BIN", "STR3E.BIN", "STR4E.BIN", "STRSUBE.BIN", "STRKR.BIN" };
const char* const FILES[][2] = { { "", "STRCMNE.BIN" }, { "", "STR1E.BIN" }, { "", "STR2E.BIN" }, { "", "STR3E.BIN" }, { "", "STR4E.BIN" }, { "", "STRSUBE.BIN" }, { "", "STRKR.BIN" } };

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

std::vector<StreamMember> members(const std::vector<uint8_t>& d, const std::string& file, const StreamVisitor& visit = {})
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
        header.set("name", latin1_to_utf8(std::string(d.begin() + static_cast<std::ptrdiff_t>(position + 10), d.begin() + static_cast<std::ptrdiff_t>(z))));
        header.set("mtime", static_cast<long long>(d[position + 4] | d[position + 5] << 8 | d[position + 6] << 16 | static_cast<uint32_t>(d[position + 7]) << 24));
        header.set("xfl", static_cast<long long>(d[position + 8]));
        header.set("os", static_cast<long long>(d[position + 9]));
        size_t used = 0;
        if (!inflate_at(d, start, &payload, &used)) {
            throw std::runtime_error(file + ": a member doesn't inflate");
        }
        size_t length = start + used + 8 - position;
        if (visit) {
            visit("STREAM/" + file + "/" + std::to_string(position), payload);
        }
        else {
            out.push_back({ position, length, start, header, sha1_hex(payload.data(), payload.size()) });
        }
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
        std::ofstream f(fs::path(out) += ".bin", std::ios::binary);
        f.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
    }
}

// read_tables: {unit: [{name, entries}]}: the game's STREAMDATA tables as it holds them (its
// registries: tools/gen_text_registry.py), rows [name, ofs, size, type, flag, gzip].
void read_tables(Json* tables_out)
{
    Json tables = Json::object();
    for (const RegisteredTable& r : registered_tables_of_type("T:STREAMDATA")) {
        struct Row {
            const char* name;
            int ofs, size;
            short type, flag;
            unsigned int gzip;
        };
        const Row* rows = static_cast<const Row*>(r.address);
        Json entries = Json::array();
        for (size_t i = 0; i < r.bytes / sizeof(Row); i++) {
            Json row = Json::array();
            row.push(rows[i].name ? Json(latin1_to_utf8(rows[i].name)) : Json());
            row.push(static_cast<long long>(rows[i].ofs));
            row.push(static_cast<long long>(rows[i].size));
            row.push(static_cast<long long>(rows[i].type));
            row.push(static_cast<long long>(rows[i].flag));
            row.push(static_cast<long long>(rows[i].gzip));
            entries.push(row);
        }
        Json t = Json::object();
        t.set("name", r.name);
        t.set("entries", entries);
        if (!tables.has("strtbl")) {
            tables.set("strtbl", Json::array());
        }
        Json list = tables.at("strtbl");
        list.push(t);
        tables.set("strtbl", list);
    }
    *tables_out = tables;
}

} // namespace

void Visit_Stream_Files(const StreamVisitor& visit)
{
    // Include unlisted resources. The two rebuilt voice banks reuse these images.
    for (const char* bank : BANKS) {
        std::vector<uint8_t> data;
        if (!read_disc_file(std::string("\\STREAM\\") + bank + ";1", &data)) {
            continue;
        }
        try {
            members(data, bank, visit);
        }
        catch (const std::exception& error) {
            ps2_log("[texdump] STREAM/%s: %s", bank, error.what());
        }
    }
}

// stream.unpack: STREAM's files into DIR/STREAM/. The count of members unpacked.
int unpack_stream(const fs::path& out, bool write_payloads)
{
    ps2::HostAllocScope host_alloc;
    fs::path root = out / "STREAM";
    Json files = Json::object();
    std::map<std::string, std::pair<std::string, std::string>> payloads; // "<file>/<member>" -> (digest, source)
    int done = 0;
    for (const auto& pair : FILES) {
        std::string japanese = pair[0];
        for (const char* name : pair) {
            if (!*name || (std::strcmp(name, "STRKR.BIN") == 0 && region_of_boot_file(ps2::cdvd_boot_file()) != "kr")) {
                continue;
            }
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
            // A name the file's members share (the 4-in-1 disc names every one "tmp.ccs") gets the
            // member's index, so each has its own folder: "tmp_007.ccs".
            std::map<std::string, int> uses;
            for (const StreamMember& m : list) {
                uses[utf8_to_latin1(m.header.at("name").str())]++;
            }
            for (size_t i = 0; i < list.size(); i++) {
                const StreamMember& m = list[i];
                std::string member = utf8_to_latin1(m.header.at("name").str());
                if (uses[member] > 1) {
                    size_t dot = member.rfind('.');
                    char index[16];
                    std::snprintf(index, sizeof index, "_%03zu", i);
                    member = dot == std::string::npos ? member + index : member.substr(0, dot) + index + member.substr(dot);
                }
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
    Json tables;
    read_tables(&tables);
    manifest.set("tables", tables);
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

bool edited_since(const fs::path& tree, const fs::path& p, fs::file_time_type baseline)
{
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        return tree_edited(tree, p, baseline);
    }
    fs::path bin = fs::path(p) += ".bin";
    return fs::exists(bin, ec) && tree_edited(tree, bin, baseline);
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
            if (looked.insert(source).second && edited_since(dir, root / safe_relative(source), baseline)) {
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
        auto tail = std::make_shared<ps2::CdvdTail>();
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
            fs::path keyed = fs::is_directory(src, ec) ? src : fs::path(src) += ".bin";
            std::string identity = "stream:" + source + ":" + e.at("gzip").dump();
            std::string cached = "stream-" + cache_key(identity, keyed) + ".gz";
            std::vector<uint8_t> member;
            size_t member_size = 0, payload_size = 0;
            fs::path hit_file;
            if (auto hit = cache_file(cached)) {
                // Read in place from the cache file: only its ISIZE now.
                std::ifstream f(*hit, std::ios::binary | std::ios::ate);
                uint8_t t[4] = {};
                std::streamoff n = f ? static_cast<std::streamoff>(f.tellg()) : 0;
                if (n >= 4 && f.seekg(n - 4) && f.read(reinterpret_cast<char*>(t), 4)) {
                    hit_file = *hit;
                    member_size = static_cast<size_t>(n);
                    payload_size = static_cast<size_t>(t[0] | t[1] << 8 | t[2] << 16 | static_cast<uint32_t>(t[3]) << 24); // (ISIZE)
                }
            }
            if (hit_file.empty()) {
                std::vector<uint8_t> payload;
                try {
                    if (fs::is_directory(src, ec)) {
                        payload = ccs_pack(src);
                    }
                    else {
                        std::ifstream f(fs::path(src) += ".bin", std::ios::binary);
                        payload.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    }
                }
                catch (const std::exception& ex) {
                    ps2_log("[assets] STREAM/%s doesn't pack (%s): the disc's is used", source.c_str(), ex.what());
                    continue;
                }
                member = gzip_member(payload, e.at("gzip"));
                member_size = member.size();
                payload_size = payload.size();
                cache_put(cached, member);
            }
            int64_t offset = static_cast<int64_t>(end + tail->size());
            moved[{ file, e.at("offset").as_int() }] = { offset, static_cast<int64_t>(member_size), static_cast<int64_t>(payload_size) };
            if (!hit_file.empty()) {
                tail->add_file(hit_file, 0, member_size);
            }
            else {
                tail->add_bytes(std::move(member));
            }
            tail->pad(0xFF);
            count++;
            ps2_log("[assets] STREAM/%s: packed (%zu bytes) for %s", source.c_str(), payload_size, file.c_str());
        }
        if (tail->size() != 0) {
            ps2::cdvd_overlay_extend("STREAM/" + file, lsn, size, std::shared_ptr<const ps2::CdvdTail>(tail));
        }
    }
    if (moved.empty()) {
        return 0;
    }
    // stream.relocate's table_file: the file and base each table's offsets are from; then each entry
    // naming a moved member pointed at its new place.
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
            // Gate hacking's part tables are offsets into str7000Tbl's sub-stream (its bank)
            bool part = name.rfind("str7000Tbl", 0) == 0 && name != "str7000Tbl" && name != "str7000TblE";
            const Json* head = &entries;
            if (part) {
                head = nullptr;
                for (const Json& t : tables.items()) {
                    if (t.at("name").str() == (name.back() == 'E' ? "str7000TblE" : "str7000Tbl")) {
                        head = &t.at("entries");
                    }
                }
                if (!head) {
                    continue;
                }
                first = 0;
            }
            int64_t bank = (*head)[0][3].as_int();
            if (bank < 0 || bank >= static_cast<int64_t>(std::size(BANKS)) || (bank == 6 && !manifest.at("files").has(BANKS[6]))) {
                continue; // (the built Japanese banks, or a table that isn't a stream)
            }
            file = BANKS[bank];
            base = (*head)[0][1].as_int();
            size_t bytes = 0;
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
