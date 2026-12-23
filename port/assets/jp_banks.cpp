// The Japanese Vol. 1/2 cutscene banks (STREAM/STR1.BIN, STR2.BIN), as the decomp's
// tools/repack_assets.py builds them for the Super-ROM: each English sub-stream of Quarantine's
// STR1E.BIN / STR2E.BIN with its voice chunks replaced by Infection's / Mutation's Japanese ones
// (their 12-byte CCSTRM_FSET_PCM headers upgraded to the 16-byte voice=0 format), so the stream
// keeps the English one's data rate. Unvoiced sub-streams are the English ones as they are.
//
// Our deflate doesn't give the decomp's bytes, so the banks' layout (and the game's Japanese
// tables, which point into them) differ from the Super-ROM's: STREAM/STRJP.TBL keeps the rows,
// and the game takes them at start-up (strtbl.cpp, PC_SetJpStreamRow).
#include "assets/ccs.h"
#include "assets/iso.h"

#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/zip.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#include <atomic>
#include <mutex>

namespace fs = std::filesystem;

namespace assets {

namespace {

struct JpRow {
    const char* name;
    uint32_t ofs, size;
    int type, flag;
    uint32_t gzip;
};
struct JpTable {
    int bank, index;
    const JpRow* en;
    int en_count;
    const JpRow* jp;
    int jp_count;
};
#include "assets/jp_streams.inc"

using Bytes = std::vector<uint8_t>;
constexpr uint32_t kSector = 2048;

uint32_t le32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("a cutscene stream ends early");
    }
    return d[at] | (d[at + 1] << 8) | (d[at + 2] << 16) | (static_cast<uint32_t>(d[at + 3]) << 24);
}
uint16_t le16(const Bytes& d, size_t at)
{
    if (at + 2 > d.size()) {
        throw std::runtime_error("a cutscene stream ends early");
    }
    return static_cast<uint16_t>(d[at] | (d[at + 1] << 8));
}
void put32(Bytes& o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}
Bytes slice(const Bytes& d, size_t a, size_t b)
{
    if (b > d.size() || a > b) {
        throw std::runtime_error("a cutscene stream chunk runs past its end");
    }
    return Bytes(d.begin() + a, d.begin() + b);
}

struct Chunk {
    uint16_t tag;
    Bytes bytes;
};
struct Frame {
    uint32_t number;
    Bytes header;
    std::vector<Chunk> chunks;
};
struct Stream {
    Bytes hdr, idx, setup_mk;
    std::vector<std::pair<int, Bytes>> setup_pcms; // (voice, chunk)
    Bytes setup_rest, frame_mk;
    std::vector<Frame> frames;
};

// parse_stream_ccs: a streaming CCS (flag & 64), unpacked
Stream parse(const Bytes& d, bool legacy_pcm)
{
    Stream s;
    size_t n = d.size(), pos = 0;
    auto chunk_at = [&](size_t at, uint16_t* tag, uint16_t* hi, uint32_t* wc) {
        *tag = le16(d, at);
        *hi = le16(d, at + 2);
        *wc = le32(d, at + 4);
    };
    uint16_t t, hi;
    uint32_t wc;
    chunk_at(pos, &t, &hi, &wc);
    if (t != 1 || hi != 0xCCCC) {
        throw std::runtime_error("not a CCS stream");
    }
    s.hdr = slice(d, pos, pos + 8 + wc * 4);
    pos += 8 + wc * 4;
    chunk_at(pos, &t, &hi, &wc);
    if (t != 2 || hi != 0xCCCC) {
        throw std::runtime_error("no CCS index");
    }
    s.idx = slice(d, pos, pos + 8 + wc * 4);
    pos += 8 + wc * 4;
    chunk_at(pos, &t, &hi, &wc);
    if (t != 3 || wc != 0) {
        throw std::runtime_error("no CCS setup mark");
    }
    s.setup_mk = slice(d, pos, pos + 8);
    pos += 8;
    while (pos + 8 <= n) {
        chunk_at(pos, &t, &hi, &wc);
        if (t != 0x2200 || (hi != 0 && hi != 0xCCCC)) {
            break;
        }
        Bytes c = slice(d, pos, pos + 8 + wc * 4);
        int voice = c[8 + 7];
        uint32_t dnum = le32(c, 8 + 8), dsz = le32(c, 8 + 12);
        if (wc != 4 + dnum * dsz) {
            throw std::runtime_error("a setup PCM chunk's size doesn't add up");
        }
        s.setup_pcms.push_back({ voice, std::move(c) });
        pos += 8 + wc * 4;
    }
    size_t rest = pos;
    // The frames start at 0x0005 (one word) right before 0xFF01 (one word)
    static const uint8_t mark[8] = { 0x01, 0xFF, 0xCC, 0xCC, 0x01, 0x00, 0x00, 0x00 };
    size_t frame_start = SIZE_MAX;
    for (size_t at = rest; at + 8 <= n;) {
        const uint8_t* f = static_cast<const uint8_t*>(std::memchr(&d[at], 0x01, n - at));
        if (!f) {
            break;
        }
        size_t idx = f - d.data();
        if (idx + 8 <= n && std::memcmp(&d[idx], mark, 8) == 0 && idx >= 12) {
            uint16_t ft = le16(d, idx - 12), fhi = le16(d, idx - 10);
            uint32_t fwc = le32(d, idx - 8);
            if (ft == 5 && (fhi == 0 || fhi == 0xCCCC) && fwc == 1) {
                frame_start = idx - 12;
                break;
            }
        }
        at = idx + 1;
    }
    if (frame_start == SIZE_MAX || frame_start < rest) {
        throw std::runtime_error("no frame start in a cutscene stream");
    }
    s.setup_rest = slice(d, rest, frame_start);
    s.frame_mk = slice(d, frame_start, frame_start + 12);
    pos = frame_start + 12;
    Frame* cur = nullptr;
    while (pos + 8 <= n) {
        chunk_at(pos, &t, &hi, &wc);
        if (hi != 0xCCCC && hi != 0) {
            throw std::runtime_error("an unexpected chunk in a cutscene stream");
        }
        size_t len = 8 + static_cast<size_t>(wc) * 4;
        Bytes c = slice(d, pos, pos + len);
        pos += len;
        if (t == 0xFF01) {
            s.frames.push_back({ le32(c, 8), std::move(c), {} });
            cur = &s.frames.back();
            continue;
        }
        if (!cur) {
            throw std::runtime_error("a chunk before the first frame");
        }
        if (t == 0x2201) {
            uint32_t dnum = legacy_pcm ? le16(c, 8 + 4) : le32(c, 8 + 8);
            uint32_t dsz = legacy_pcm ? le32(c, 8 + 8) : le32(c, 8 + 12);
            if (wc != (legacy_pcm ? 3u : 4u) + dnum * dsz) {
                throw std::runtime_error("a frame PCM chunk's size doesn't add up");
            }
        }
        cur->chunks.push_back({ t, std::move(c) });
    }
    if (pos != n) {
        throw std::runtime_error("a cutscene stream has an unparsed tail");
    }
    return s;
}

Bytes upgrade_frame_pcm(const Bytes& c)
{
    uint16_t hi = le16(c, 2);
    uint32_t my_id = le32(c, 8);
    uint32_t dnum = le16(c, 12), dsz = le32(c, 16);
    Bytes out;
    out.push_back(0x01);
    out.push_back(0x22);
    out.push_back(static_cast<uint8_t>(hi));
    out.push_back(static_cast<uint8_t>(hi >> 8));
    put32(out, 4 + dnum * dsz);
    put32(out, my_id);
    put32(out, 0); // voice 0 (Japanese), padding
    put32(out, dnum);
    put32(out, dsz);
    out.insert(out.end(), c.begin() + 20, c.end());
    return out;
}

// japanese_voice_ccs
Bytes japanese_voice(const Bytes& en_dec, const Bytes& jp_dec)
{
    Stream ep = parse(en_dec, false), jp = parse(jp_dec, true);
    std::map<uint32_t, std::vector<Bytes>> jp_pcm;
    for (const Frame& f : jp.frames) {
        for (const Chunk& c : f.chunks) {
            if (c.tag == 0x2201) {
                jp_pcm[f.number].push_back(upgrade_frame_pcm(c.bytes));
            }
        }
    }
    Bytes out;
    auto add = [&](const Bytes& b) { out.insert(out.end(), b.begin(), b.end()); };
    add(ep.hdr);
    add(ep.idx);
    add(ep.setup_mk);
    for (auto& [voice, c] : jp.setup_pcms) {
        Bytes u = c;
        u[8 + 7] = 0;
        add(u);
    }
    add(ep.setup_rest);
    add(ep.frame_mk);
    std::set<uint32_t> used;
    for (const Frame& f : ep.frames) {
        add(f.header);
        auto it = jp_pcm.find(f.number);
        if (it != jp_pcm.end()) {
            for (const Bytes& p : it->second) {
                add(p);
            }
            used.insert(f.number);
        }
        for (const Chunk& c : f.chunks) {
            if (c.tag != 0x2201) {
                add(c.bytes);
            }
        }
    }
    if (used.size() != jp_pcm.size()) {
        throw std::runtime_error("Japanese voice frames the English stream doesn't have");
    }
    return out;
}

Bytes gzip_member(const Bytes& data)
{
    uint32_t crc = 0;
    Bytes z = ps2::zip_deflate(data, 6, &crc);
    if (z.empty() && !data.empty()) {
        throw std::runtime_error("deflate failed");
    }
    Bytes out = { 0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 2, 0xFF };
    out.insert(out.end(), z.begin(), z.end());
    put32(out, crc);
    put32(out, static_cast<uint32_t>(data.size()));
    return out;
}

uint32_t round_sector(uint32_t v)
{
    return (v + kSector - 1) / kSector * kSector;
}
uint32_t table_base(const JpRow* rows)
{
    return round_sector(rows[0].ofs);
}
uint32_t sub_offset(const JpRow* rows, const JpRow& r)
{
    return table_base(rows) + round_sector(r.ofs);
}
bool sub_row(const JpRow& r, int i)
{
    return i > 0 && r.name && r.size > 0;
}

} // namespace

// The two banks and STRJP.TBL into out/STREAM; the number of sub-streams written (0 on failure,
// logged, and in WHY).
int build_jp_banks(IsoImage& quarantine, IsoImage& infection, IsoImage& mutation, const fs::path& out, std::string* why)
{
    struct Source {
        IsoImage* en_iso;
        const char* en_path;
        IsoImage* jp_iso;
        const char* jp_path;
        const char* out_name;
    };
    const std::map<int, Source> sources = {
        { 6, { &quarantine, "STREAM/STR1E.BIN", &infection, "STREAM/STR1.BIN", "STR1.BIN" } },
        { 7, { &quarantine, "STREAM/STR2E.BIN", &mutation, "STREAM/STR2.BIN", "STR2.BIN" } },
    };
    fs::create_directories(out / "STREAM");
    Bytes table; // STRJP.TBL: per row, u16 stream ID, u16 row, u32 ofs, u32 size, u32 gzip
    int written = 0;
    try {
        for (const auto& source : sources) {
            const auto bank = source.first;
            const auto& src = source.second;
            uint32_t en_lsn, en_size, jp_lsn, jp_size;
            if (!src.en_iso->find(src.en_path, &en_lsn, &en_size) || !src.jp_iso->find(src.jp_path, &jp_lsn, &jp_size)) {
                throw std::runtime_error(std::string("missing ") + src.en_path + " or " + src.jp_path);
            }
            // The sub-streams to write, once each by their English source (tables share title parts)
            struct Job {
                uint32_t en_ofs, en_size;
                std::optional<std::tuple<uint32_t, uint32_t>> jp; // (ofs, size), when voiced
                Bytes blob;
                std::optional<uint32_t> dec_len;
            };
            std::map<std::pair<uint32_t, uint32_t>, Job> jobs;
            for (const JpTable& t : kJpTables) {
                if (t.bank != bank) {
                    continue;
                }
                std::vector<const JpRow*> en_subs, jp_subs;
                for (int i = 0; i < t.en_count; i++) {
                    if (sub_row(t.en[i], i)) {
                        en_subs.push_back(&t.en[i]);
                    }
                }
                for (int i = 0; i < t.jp_count; i++) {
                    if (sub_row(t.jp[i], i)) {
                        jp_subs.push_back(&t.jp[i]);
                    }
                }
                if (en_subs.size() != jp_subs.size()) {
                    throw std::runtime_error("stream " + std::to_string(t.index) + ": the English and Japanese tables differ");
                }
                for (size_t k = 0; k < en_subs.size(); k++) {
                    const JpRow& er = *en_subs[k];
                    const JpRow& jr = *jp_subs[k];
                    std::pair<uint32_t, uint32_t> key { sub_offset(t.en, er), er.size };
                    if (!jobs.count(key)) {
                        Job j { key.first, key.second, std::nullopt, {}, std::nullopt };
                        if ((er.flag & 64) && er.gzip > 0) {
                            j.jp = std::make_tuple(sub_offset(t.jp, jr), jr.size);
                        }
                        jobs.emplace(key, std::move(j));
                    }
                }
            }
            std::vector<Job*> list;
            for (auto& [k, j] : jobs) {
                list.push_back(&j);
            }
            std::atomic<size_t> next { 0 }, done { 0 };
            std::string error;
            std::mutex error_mutex;
            auto work = [&] {
                IsoImage en_iso, jp_iso; // (each thread its own file handles)
                en_iso.open(src.en_iso->path());
                jp_iso.open(src.jp_iso->path());
                for (size_t i; (i = next++) < list.size();) {
                    Job& j = *list[i];
                    ps2::status_progress("Building the Japanese cutscene voices", done.load() + 1, list.size() * 2, src.out_name);
                    try {
                        Bytes en_raw = en_iso.read(en_lsn + j.en_ofs / kSector, j.en_size);
                        if (!j.jp) {
                            j.blob = std::move(en_raw);
                        }
                        else {
                            // (each copy let go once used: a sub-stream decodes to tens of
                            // megabytes, and every thread holds one)
                            Bytes en_dec = gunzip_bytes(en_raw);
                            Bytes().swap(en_raw);
                            Bytes jp_dec = gunzip_bytes(jp_iso.read(jp_lsn + std::get<0>(*j.jp) / kSector, std::get<1>(*j.jp)));
                            Bytes dec = japanese_voice(en_dec, jp_dec);
                            Bytes().swap(en_dec);
                            Bytes().swap(jp_dec);
                            j.dec_len = static_cast<uint32_t>(dec.size());
                            j.blob = gzip_member(dec);
                        }
                    }
                    catch (const std::exception& e) {
                        std::lock_guard<std::mutex> lock(error_mutex);
                        error = e.what();
                    }
                    done++;
                }
            };
            std::vector<std::thread> threads;
            // (at most 6 at once: each holds a sub-stream's copies, up to a few hundred megabytes;
            // more threads only raised the first start's memory, on 16 cores 5 GB, for little time)
            for (unsigned t = 0; t < std::clamp(std::thread::hardware_concurrency(), 1u, 6u); t++) {
                threads.emplace_back(work);
            }
            for (std::thread& t : threads) {
                t.join();
            }
            if (!error.empty()) {
                throw std::runtime_error(error);
            }
            // Laid out in English offset order, each on a sector
            std::map<std::pair<uint32_t, uint32_t>, std::tuple<uint32_t, uint32_t, std::optional<uint32_t>>> where;
            std::ofstream f(out / "STREAM" / src.out_name, std::ios::binary);
            uint32_t at = 0;
            for (auto& [key, j] : jobs) {
                f.write(reinterpret_cast<const char*>(j.blob.data()), static_cast<std::streamsize>(j.blob.size()));
                uint32_t padded = round_sector(static_cast<uint32_t>(j.blob.size()));
                static const char zeros[kSector] = {};
                f.write(zeros, padded - j.blob.size());
                where[key] = std::make_tuple(at, static_cast<uint32_t>(j.blob.size()), j.dec_len);
                at += padded;
                Bytes().swap(j.blob);
                written++;
            }
            if (!f) {
                throw std::runtime_error(std::string("STREAM/") + src.out_name + " can't be written");
            }
            // The game's Japanese tables: the English table's rows, pointing into this bank
            for (const JpTable& t : kJpTables) {
                if (t.bank != bank) {
                    continue;
                }
                uint32_t base = UINT32_MAX;
                for (int i = 0; i < t.en_count; i++) {
                    if (sub_row(t.en[i], i)) {
                        base = std::min(base, std::get<0>(where.at({ sub_offset(t.en, t.en[i]), t.en[i].size })));
                    }
                }
                for (int i = 0; i < t.en_count; i++) {
                    uint32_t ofs = t.en[i].ofs, size = t.en[i].size, gz = t.en[i].gzip;
                    if (i == 0) {
                        ofs = base; // (with the bank number: the row's type, set in the game's table)
                    }
                    else if (sub_row(t.en[i], i)) {
                        auto [o, s, d] = where.at({ sub_offset(t.en, t.en[i]), t.en[i].size });
                        ofs = o - base;
                        size = s;
                        if (d) {
                            gz = *d;
                        }
                    }
                    else {
                        continue;
                    }
                    table.push_back(static_cast<uint8_t>(t.index));
                    table.push_back(static_cast<uint8_t>(t.index >> 8));
                    table.push_back(static_cast<uint8_t>(i));
                    table.push_back(static_cast<uint8_t>(i >> 8));
                    put32(table, ofs);
                    put32(table, size);
                    put32(table, gz);
                }
            }
            ps2_log("[assets] base: STREAM/%s: %zu sub-streams, %u MB", src.out_name, jobs.size(), at >> 20);
        }
        std::ofstream(out / "STREAM" / "STRJP.TBL", std::ios::binary).write(reinterpret_cast<const char*>(table.data()), static_cast<std::streamsize>(table.size()));
    }
    catch (const std::exception& e) {
        ps2_log("[assets] base: the Japanese cutscene banks: %s", e.what());
        *why = e.what();
        return 0;
    }
    return written;
}

} // namespace assets
