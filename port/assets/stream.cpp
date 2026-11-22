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

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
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
int unpack_stream(const fs::path& out)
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
                    jobs.push_back({ i, root / fs::u8path(source) });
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
