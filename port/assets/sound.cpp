// DATA/SNDDATA.BIN's sound banks as editable files (the decomp's tools/assets/sound.py, adpcm.py,
// midi.py): per bank DATA/SNDDATA/<name>/ with a WAV per sample (its SPU ADPCM decoded, a vagh
// chunk keeping what rebuilds the retail blocks), a standard MIDI file per SQ sequence, and
// bank.json; DATA/SNDDATA/SNDDATA.json names the banks and gives snddtbl's tables.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <cstddef>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;

namespace assets {

namespace {

using Bytes = std::vector<uint8_t>;

constexpr size_t SECTOR = 2048;
const char* const INDEXED[] = { "Vagi", "Smpl", "Sset", "Prog" };

uint16_t u16(const Bytes& d, size_t at)
{
    if (at + 2 > d.size()) {
        throw std::runtime_error("read past the end");
    }
    return static_cast<uint16_t>(d[at] | d[at + 1] << 8);
}
uint32_t u32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("read past the end");
    }
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}
void p16(Bytes& o, unsigned v)
{
    o.push_back(static_cast<uint8_t>(v));
    o.push_back(static_cast<uint8_t>(v >> 8));
}
void p32(Bytes& o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}
Bytes slice(const Bytes& d, size_t from, size_t to)
{
    from = std::min(from, d.size());
    to = std::min(std::max(to, from), d.size());
    return Bytes(d.begin() + static_cast<std::ptrdiff_t>(from), d.begin() + static_cast<std::ptrdiff_t>(to));
}
std::string hex(const Bytes& b)
{
    static const char* h = "0123456789abcdef";
    std::string s;
    for (uint8_t c : b) {
        s += h[c >> 4];
        s += h[c & 15];
    }
    return s;
}
size_t round_up(size_t v)
{
    return (v + SECTOR - 1) / SECTOR * SECTOR;
}
Bytes disk_tag(const char* name) // "IECS" + the name reversed
{
    Bytes t = { 'I', 'E', 'C', 'S' };
    for (int i = 3; i >= 0; i--) {
        t.push_back(static_cast<uint8_t>(name[i]));
    }
    return t;
}
bool tag_at(const Bytes& d, size_t at, const char* name)
{
    Bytes t = disk_tag(name);
    return at + 8 <= d.size() && std::equal(t.begin(), t.end(), d.begin() + static_cast<std::ptrdiff_t>(at));
}
bool all_fill(const Bytes& d, size_t from, size_t to)
{
    for (size_t i = from; i < std::min(to, d.size()); i++) {
        if (d[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

struct Bank {
    Bytes header;
    std::vector<Bytes> sequences;
    Bytes body;
};

std::vector<Bank> split(const Bytes& data)
{
    std::vector<Bank> banks;
    size_t position = 0;
    while (position < data.size()) {
        if (!tag_at(data, position, "Vers") || u16(data, position + 14) != 2) {
            throw std::runtime_error("SNDDATA.BIN: no HD header");
        }
        uint32_t header_size = u32(data, position + 0x1C), body_size = u32(data, position + 0x20);
        size_t p = position + header_size;
        Bank b;
        while (tag_at(data, p, "Vers")) {
            uint32_t total = u32(data, p + 28);
            b.sequences.push_back(slice(data, p, p + total));
            p += total;
        }
        size_t body = round_up(p), end = round_up(body + body_size);
        if (!all_fill(data, p, body) || !all_fill(data, body + body_size, end)) {
            throw std::runtime_error("SNDDATA.BIN: a bank is not filled with 0xFF");
        }
        b.header = slice(data, position, position + header_size);
        b.body = slice(data, body, body + body_size);
        banks.push_back(std::move(b));
        position = end;
    }
    return banks;
}

using Entries = std::vector<std::optional<Bytes>>;

Bytes build_header(const std::map<std::string, Entries>& chunks, uint32_t body_size)
{
    std::vector<Bytes> parts;
    for (const char* name : INDEXED) {
        const Entries& entries = chunks.at(name);
        std::vector<int32_t> offsets;
        Bytes data;
        for (const auto& e : entries) {
            offsets.push_back(e ? static_cast<int32_t>(16 + 4 * entries.size() + data.size()) : -1);
            if (e) {
                data.insert(data.end(), e->begin(), e->end());
            }
        }
        Bytes part = disk_tag(name);
        p32(part, static_cast<uint32_t>(16 + 4 * entries.size() + data.size()));
        p32(part, static_cast<uint32_t>(entries.size() - 1));
        for (int32_t o : offsets) {
            p32(part, static_cast<uint32_t>(o));
        }
        part.insert(part.end(), data.begin(), data.end());
        parts.push_back(part);
    }
    std::vector<uint32_t> starts = { 80 };
    for (const Bytes& part : parts) {
        starts.push_back(starts.back() + static_cast<uint32_t>(part.size()));
    }
    Bytes head = disk_tag("Head");
    for (uint32_t v : { 64u, starts[4], body_size, starts[3], starts[2], starts[1], starts[0] }) {
        p32(head, v);
    }
    head.resize(head.size() + 28, 0xFF);
    Bytes out = disk_tag("Vers");
    p32(out, 16);
    p16(out, 0);
    p16(out, 2);
    out.insert(out.end(), head.begin(), head.end());
    for (const Bytes& part : parts) {
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

std::map<std::string, Entries> parse_header(const Bytes& header)
{
    std::map<std::string, Entries> chunks;
    size_t position = 16 + 64;
    for (const char* name : INDEXED) {
        if (!tag_at(header, position, name)) {
            throw std::runtime_error(std::string("expected a ") + name + " chunk");
        }
        uint32_t size = u32(header, position + 8), last = u32(header, position + 12);
        std::vector<int32_t> offsets;
        for (uint32_t i = 0; i <= last; i++) {
            offsets.push_back(static_cast<int32_t>(u32(header, position + 16 + i * 4u)));
        }
        std::vector<int32_t> present;
        for (int32_t o : offsets) {
            if (o != -1) {
                present.push_back(o);
            }
        }
        if (!std::is_sorted(present.begin(), present.end()) || (!present.empty() && present[0] != static_cast<int32_t>(16 + 4 * offsets.size()))) {
            throw std::runtime_error(std::string(name) + " entries are not in index order after the offset table");
        }
        std::map<int32_t, int32_t> ends;
        for (size_t i = 0; i < present.size(); i++) {
            ends[present[i]] = i + 1 < present.size() ? present[i + 1] : static_cast<int32_t>(size);
        }
        Bytes body = slice(header, position, position + size);
        Entries entries;
        for (int32_t o : offsets) {
            if (o == -1) {
                entries.push_back(std::nullopt);
            }
            else {
                entries.push_back(slice(body, static_cast<size_t>(o), static_cast<size_t>(ends[o])));
            }
        }
        chunks[name] = entries;
        position += size;
    }
    if (build_header(chunks, u32(header, 0x20)) != header) {
        throw std::runtime_error("the HD header does not rebuild");
    }
    return chunks;
}

// ---- SPU ADPCM (adpcm.py) ----

const int FILTERS[5][2] = { { 0, 0 }, { 60, 0 }, { 115, -52 }, { 98, -55 }, { 122, -60 } };
constexpr int SAMPLES = 28;
const uint8_t END_BLOCK[16] = { 0x00, 0x07, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77 };

std::vector<int16_t> adpcm_decode(const Bytes& data)
{
    std::vector<int16_t> out;
    int h1 = 0, h2 = 0;
    for (size_t b = 0; b + 16 <= data.size(); b += 16) {
        int f = data[b] >> 4;
        int k0 = FILTERS[f][0], k1 = FILTERS[f][1];
        int shift = data[b] & 15;
        for (size_t i = 2; i < 16; i++) {
            for (int nibble : { data[b + i] & 15, data[b + i] >> 4 }) {
                int s = nibble & 8 ? nibble - 16 : nibble;
                int value = ((s * 4096) >> shift) + ((h1 * k0 + h2 * k1 + 32) >> 6);
                value = std::clamp(value, -32768, 32767);
                out.push_back(static_cast<int16_t>(value));
                h2 = h1;
                h1 = value;
            }
        }
    }
    return out;
}

std::vector<int> adpcm_flags(size_t count, std::optional<size_t> loop)
{
    std::vector<int> out;
    if (!loop) {
        out.assign(count - 1, 0);
        out.push_back(1);
        return out;
    }
    out.push_back(0);
    out.insert(out.end(), count - 1, 2);
    out[*loop] = 6;
    out.back() = 3;
    return out;
}

bool check_flags(const Bytes& data, std::optional<size_t> loop)
{
    std::vector<int> f = adpcm_flags(data.size() / 16, loop);
    for (size_t b = 0, i = 0; b < data.size(); b += 16, i++) {
        if (i >= f.size() || data[b + 1] != f[i]) {
            return false;
        }
    }
    return true;
}

std::optional<Bytes> block_from(const int16_t* target, uint8_t header, uint8_t mark, int h1, int h2)
{
    int k0 = FILTERS[header >> 4][0], k1 = FILTERS[header >> 4][1];
    int step = 1 << (12 - (header & 15));
    Bytes block = { header, mark };
    int low = -1;
    for (int i = 0; i < SAMPLES; i++) {
        int x = target[i];
        int delta = x - ((h1 * k0 + h2 * k1 + 32) >> 6);
        if (delta % step || delta / step < -8 || delta / step > 7) {
            return std::nullopt;
        }
        int nibble = (delta / step) & 15;
        if (low < 0) {
            low = nibble;
        }
        else {
            block.push_back(static_cast<uint8_t>(low | nibble << 4));
            low = -1;
        }
        h2 = h1;
        h1 = x;
    }
    return block;
}

std::vector<int> mismatched(const Bytes& data, const std::vector<int16_t>& samples, const Bytes& shifts, std::optional<size_t> loop)
{
    std::vector<int> out;
    std::vector<int> marks = adpcm_flags(shifts.size(), loop);
    int h1 = 0, h2 = 0;
    for (size_t index = 0; index < marks.size(); index++) {
        std::optional<Bytes> block;
        bool whole = (index + 1) * SAMPLES <= samples.size();
        if (whole) {
            block = block_from(&samples[index * SAMPLES], shifts[index], static_cast<uint8_t>(marks[index]), h1, h2);
            h1 = samples[index * SAMPLES + SAMPLES - 1];
            h2 = samples[index * SAMPLES + SAMPLES - 2];
        }
        Bytes retail = slice(data, index * 16, index * 16 + 16);
        if (!block || *block != retail) {
            out.push_back(static_cast<int>(index));
        }
    }
    return out;
}

// ---- WAV with chunks (wav.write_chunks) ----

void riff_chunk(Bytes& o, const char* name, const Bytes& data)
{
    o.insert(o.end(), name, name + 4);
    p32(o, static_cast<uint32_t>(data.size()));
    o.insert(o.end(), data.begin(), data.end());
    if (data.size() & 1) {
        o.push_back(0);
    }
}

void write_wav_chunks(const fs::path& path, const std::vector<int16_t>& samples, uint32_t rate, const std::vector<std::pair<const char*, Bytes>>& chunks)
{
    Bytes fmt;
    p16(fmt, 1);
    p16(fmt, 1);
    p32(fmt, rate);
    p32(fmt, rate * 2);
    p16(fmt, 2);
    p16(fmt, 16);
    Bytes data;
    for (int16_t s : samples) {
        p16(data, static_cast<uint16_t>(s));
    }
    Bytes body = { 'W', 'A', 'V', 'E' };
    riff_chunk(body, "fmt ", fmt);
    riff_chunk(body, "data", data);
    for (const auto& [name, d] : chunks) {
        riff_chunk(body, name, d);
    }
    Bytes out = { 'R', 'I', 'F', 'F' };
    p32(out, static_cast<uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
}

Bytes smpl_chunk(uint32_t rate, uint32_t loop_start, uint32_t end)
{
    Bytes o;
    for (uint32_t v : { 0u, 0u, 1000000000u / rate, 60u, 0u, 0u, 0u, 1u, 0u, 0u, 0u, loop_start, end, 0u, 0u }) {
        p32(o, v);
    }
    return o;
}

// ---- SQ sequences and MIDI (midi.py) ----

struct Event {
    uint32_t delta;
    int status;
    Bytes data;
};

const std::map<int, int> DATA_BYTES = { { 0x8, 1 }, { 0x9, 2 }, { 0xA, 2 }, { 0xB, 2 }, { 0xC, 1 }, { 0xD, 1 }, { 0xE, 2 } };

uint32_t read_vlq(const Bytes& d, size_t& p)
{
    uint32_t v = 0;
    for (;;) {
        if (p >= d.size()) {
            throw std::runtime_error("read past the end");
        }
        uint8_t b = d[p++];
        v = v << 7 | (b & 0x7F);
        if (!(b & 0x80)) {
            return v;
        }
    }
}

Bytes vlq(uint32_t v)
{
    Bytes out = { static_cast<uint8_t>(v & 0x7F) };
    v >>= 7;
    while (v) {
        out.push_back(static_cast<uint8_t>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

void parse_sq(const Bytes& d, int* resolution, std::vector<Event>* events, std::vector<int>* explicit_zero)
{
    auto at = [&](size_t p, const char* s) { return p + 8 <= d.size() && std::memcmp(&d[p], s, 8) == 0; };
    if (!at(0, "IECSsreV") || !at(16, "IECSuqeS") || !at(48, "IECSidiM")) {
        throw std::runtime_error("not an SQ sequence");
    }
    size_t midi = 48;
    if (u32(d, midi + 12) + 1 != 1) {
        throw std::runtime_error("several sequences in one Midi chunk");
    }
    size_t start = midi + u32(d, midi + 16);
    uint32_t offset = u32(d, start);
    *resolution = u16(d, start + 4);
    size_t position = start + offset;
    int status = -1;
    bool delta_next = true, forced = true;
    for (;;) {
        uint32_t delta = 0;
        if (delta_next) {
            delta = read_vlq(d, position);
            if (delta == 0 && !forced) {
                explicit_zero->push_back(static_cast<int>(events->size()));
            }
        }
        if (position >= d.size()) {
            throw std::runtime_error("read past the end");
        }
        uint8_t byte = d[position];
        if (byte == 0xFF) {
            uint8_t kind = d.at(position + 1), size = d.at(position + 2);
            Bytes data = { kind };
            Bytes rest = slice(d, position + 3, position + 3 + size);
            data.insert(data.end(), rest.begin(), rest.end());
            events->push_back({ delta, 0xFF, data });
            position += 3 + size;
            status = -1;
            delta_next = true;
            forced = true;
            if (kind == 0x2F) {
                return;
            }
            continue;
        }
        bool running = !(byte & 0x80);
        if (!running) {
            status = byte;
            position++;
        }
        if (status < 0) {
            throw std::runtime_error("running status with no status byte");
        }
        int count = DATA_BYTES.at(status >> 4);
        Bytes raw = slice(d, position, position + count);
        if (raw.size() != static_cast<size_t>(count)) {
            throw std::runtime_error("read past the end");
        }
        position += count;
        delta_next = !(raw.back() & 0x80);
        forced = running && count == 1;
        raw.back() &= 0x7F;
        events->push_back({ delta, status, raw });
    }
}

Bytes write_midi(int resolution, const std::vector<Event>& events)
{
    Bytes track;
    int status = -1;
    for (const Event& e : events) {
        Bytes v = vlq(e.delta);
        track.insert(track.end(), v.begin(), v.end());
        if (e.status == 0xFF) {
            track.push_back(0xFF);
            track.push_back(e.data[0]);
            Bytes len = vlq(static_cast<uint32_t>(e.data.size() - 1));
            track.insert(track.end(), len.begin(), len.end());
            track.insert(track.end(), e.data.begin() + 1, e.data.end());
            status = -1;
            continue;
        }
        if (e.status != status) {
            track.push_back(static_cast<uint8_t>(e.status));
            status = e.status;
        }
        track.insert(track.end(), e.data.begin(), e.data.end());
        if (e.status >> 4 == 0x8) {
            track.push_back(0x40);
        }
    }
    Bytes out = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1 };
    out.push_back(static_cast<uint8_t>(resolution >> 8));
    out.push_back(static_cast<uint8_t>(resolution));
    out.insert(out.end(), { 'M', 'T', 'r', 'k' });
    for (int i = 3; i >= 0; i--) {
        out.push_back(static_cast<uint8_t>(track.size() >> (8 * i)));
    }
    out.insert(out.end(), track.begin(), track.end());
    return out;
}

// Python's repr() of a bytes value.
std::string bytes_repr(const Bytes& b)
{
    bool single = std::find(b.begin(), b.end(), '\'') != b.end();
    bool dbl = std::find(b.begin(), b.end(), '"') != b.end();
    char quote = single && !dbl ? '"' : '\'';
    std::string s = "b";
    s += quote;
    for (uint8_t c : b) {
        if (c == quote || c == '\\') {
            s += '\\';
            s += static_cast<char>(c);
        }
        else if (c == '\t') {
            s += "\\t";
        }
        else if (c == '\n') {
            s += "\\n";
        }
        else if (c == '\r') {
            s += "\\r";
        }
        else if (c < 32 || c >= 127) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\x%02x", c);
            s += buf;
        }
        else {
            s += static_cast<char>(c);
        }
    }
    s += quote;
    return s;
}

// fingerprint: the first 16 hex digits of SHA-1 of repr((resolution, events)).
std::string fingerprint(int resolution, const std::vector<Event>& events)
{
    std::string r = "(" + std::to_string(resolution) + ", [";
    for (size_t i = 0; i < events.size(); i++) {
        if (i) {
            r += ", ";
        }
        r += "(" + std::to_string(events[i].delta) + ", " + std::to_string(events[i].status) + ", " + bytes_repr(events[i].data) + ")";
    }
    r += "])";
    return sha1_hex(reinterpret_cast<const uint8_t*>(r.data()), r.size()).substr(0, 16);
}

// ---- Banks ----

void unpack_bank(const Bank& bank, const fs::path& directory)
{
    std::map<std::string, Entries> chunks = parse_header(bank.header);
    const Entries& vagi = chunks.at("Vagi");
    struct VagiEntry {
        uint32_t start;
        uint16_t rate;
        uint8_t looped, last;
    };
    std::vector<VagiEntry> entries;
    for (size_t i = 0; i < vagi.size(); i++) {
        const Bytes& e = vagi[i].value();
        if (i + 1 < vagi.size() && e.size() != 8) {
            throw std::runtime_error(directory.string() + ": unexpected Vagi entries");
        }
        entries.push_back({ u32(e, 0), u16(e, 4), e.at(6), e.at(7) });
        if (entries.back().last != 0xFF) {
            throw std::runtime_error(directory.string() + ": unexpected Vagi entries");
        }
    }
    for (size_t i = 0; i < entries.size(); i++) {
        if ((i && entries[i].start < entries[i - 1].start) || (i == 0 && entries[0].start)) {
            throw std::runtime_error(directory.string() + ": samples are not in order in the body");
        }
    }
    Json manifest = Json::object();
    manifest.set("vagiPad", hex(slice(vagi.back().value(), 8, vagi.back()->size())));
    Json samples_j = Json::array();
    for (size_t index = 0; index < entries.size(); index++) {
        size_t start = entries[index].start;
        size_t end = index + 1 < entries.size() ? entries[index + 1].start : bank.body.size();
        Bytes data = slice(bank.body, start, end);
        std::optional<size_t> loop;
        Bytes audio;
        if (entries[index].looped) {
            size_t i = 0;
            for (; i * 16 + 1 < data.size(); i++) {
                if (data[i * 16 + 1] == 6) {
                    break;
                }
            }
            if (i * 16 + 1 >= data.size()) {
                throw std::runtime_error(directory.string() + ": no loop block");
            }
            loop = i;
            audio = data;
        }
        else {
            audio = slice(data, 0, data.size() >= 16 ? data.size() - 16 : 0);
            if (data.size() < 16 || std::memcmp(&data[data.size() - 16], END_BLOCK, 16) != 0) {
                throw std::runtime_error(directory.string() + ": a sample doesn't end with the end block");
            }
        }
        if (!check_flags(audio, loop)) {
            throw std::runtime_error(directory.string() + ": a sample has unexpected block flags");
        }
        std::vector<int16_t> samples = adpcm_decode(audio);
        Bytes shifts;
        for (size_t b = 0; b < audio.size(); b += 16) {
            shifts.push_back(audio[b]);
        }
        std::vector<int> kept = mismatched(audio, samples, shifts, loop);
        Bytes vagh;
        p32(vagh, static_cast<uint32_t>(shifts.size()));
        vagh.insert(vagh.end(), shifts.begin(), shifts.end());
        p32(vagh, static_cast<uint32_t>(kept.size()));
        for (int k : kept) {
            p32(vagh, static_cast<uint32_t>(k));
            Bytes blk = slice(audio, static_cast<size_t>(k) * 16, static_cast<size_t>(k) * 16 + 16);
            vagh.insert(vagh.end(), blk.begin(), blk.end());
        }
        std::vector<std::pair<const char*, Bytes>> extra;
        if (loop) {
            extra.push_back({ "smpl", smpl_chunk(entries[index].rate, static_cast<uint32_t>(*loop * SAMPLES), static_cast<uint32_t>(samples.size() - 1)) });
        }
        extra.push_back({ "vagh", vagh });
        char name[16];
        std::snprintf(name, sizeof name, "%03zu.wav", index);
        write_wav_chunks(directory / name, samples, entries[index].rate, extra);
        Json s = Json::object();
        s.set("file", name);
        s.set("rate", static_cast<long long>(entries[index].rate));
        samples_j.push(s);
    }
    manifest.set("samples", samples_j);
    Json seqs = Json::array();
    for (size_t index = 0; index < bank.sequences.size(); index++) {
        int resolution;
        std::vector<Event> events;
        std::vector<int> explicit_zero;
        parse_sq(bank.sequences[index], &resolution, &events, &explicit_zero);
        std::string name = std::to_string(index) + ".mid";
        Bytes mid = write_midi(resolution, events);
        std::ofstream(directory / name, std::ios::binary).write(reinterpret_cast<const char*>(mid.data()), static_cast<std::streamsize>(mid.size()));
        Json s = Json::object();
        s.set("file", name);
        s.set("events", fingerprint(resolution, events));
        Json ez = Json::array();
        for (int e : explicit_zero) {
            ez.push(e);
        }
        s.set("explicitZero", ez);
        seqs.push(s);
    }
    manifest.set("sequences", seqs);
    for (int i = 1; i < 4; i++) {
        Json list = Json::array();
        for (const auto& e : chunks.at(INDEXED[i])) {
            list.push(e ? Json(hex(*e)) : Json());
        }
        manifest.set(INDEXED[i], list);
    }
    std::ofstream(directory / "bank.json", std::ios::binary) << dumps(manifest);
}

// layout: {offset: (header size, [sequence sizes], body size)} in file order.
struct Place {
    size_t header;
    std::vector<size_t> sequences;
    size_t body;
};

std::map<size_t, Place> layout(const std::vector<Bank>& banks)
{
    std::map<size_t, Place> out;
    size_t position = 0;
    for (const Bank& b : banks) {
        Place p { b.header.size(), {}, b.body.size() };
        size_t seq = 0;
        for (const Bytes& s : b.sequences) {
            p.sequences.push_back(s.size());
            seq += s.size();
        }
        out[position] = p;
        position += round_up(round_up(b.header.size() + seq) + b.body.size());
    }
    return out;
}

constexpr uint32_t TABLES[2] = { 0x307420, 0x308DB0 };

// snddtbl's tables by symbol: Infection's executable has them, or (a stripped executable such as
// Quarantine's) the game itself as it was built (snddtbl.cpp, PC_SndTables), given made-up
// addresses in the tables' range, its pointer tables as those 32-bit addresses.
struct PcSndTable { // (the same as snddtbl.cpp's, field for field: Windows read every entry after the first wrong)
    const char* name;
    const void* address;
    size_t bytes;
    int pointers;
};
extern "C" int PC_SndTables(const PcSndTable** out);
// (builds without the game: none; snddtbl.cpp's replaces it)
extern "C" __attribute__((weak)) int PC_SndTables(const PcSndTable** out)
{
    *out = nullptr;
    return 0;
}

struct Symbols {
    const Elf* elf = nullptr;
    std::vector<ElfSymbol> made; // (the game's tables, when there is no executable to read)
    std::map<std::string, Bytes> made_bytes;

    const std::vector<ElfSymbol>& objects() const { return elf ? elf->objects() : made; }
    Bytes symbol_bytes(const std::string& name) const
    {
        if (elf) {
            return elf->symbol_bytes(name);
        }
        auto it = made_bytes.find(name);
        if (it == made_bytes.end()) {
            throw std::runtime_error("no symbol " + name);
        }
        return it->second;
    }
    Bytes read(uint32_t address, uint32_t size) const
    {
        if (elf) {
            return elf->read(address, size);
        }
        for (const ElfSymbol& e : made) {
            if (e.value == address) {
                Bytes b = made_bytes.at(e.name);
                b.resize(std::min<size_t>(b.size(), size));
                return b;
            }
        }
        throw std::runtime_error("no table at an address");
    }
};

Symbols symbols_of(const Elf& elf)
{
    Symbols s;
    if (!elf.objects().empty()) {
        s.elf = &elf;
        return s;
    }
    const PcSndTable* t = nullptr;
    int n = PC_SndTables(&t);
    std::map<const void*, uint32_t> address_of;
    uint32_t at = TABLES[0];
    for (int i = 0; i < n; i++) {
        address_of[t[i].address] = at;
        s.made.push_back({ t[i].name, at, t[i].pointers ? static_cast<uint32_t>(t[i].bytes / sizeof(void*) * 4) : static_cast<uint32_t>(t[i].bytes), 1 });
        at += 16; // (only distinct; the range check below is the executable's)
    }
    for (int i = 0; i < n; i++) {
        Bytes b;
        if (t[i].pointers) {
            const void* const* p = static_cast<const void* const*>(t[i].address);
            for (size_t k = 0; k < t[i].bytes / sizeof(void*); k++) {
                auto it = address_of.find(p[k]);
                p32(b, it == address_of.end() ? 0 : it->second);
            }
        }
        else {
            const uint8_t* p = static_cast<const uint8_t*>(t[i].address);
            b.assign(p, p + t[i].bytes);
        }
        s.made_bytes[t[i].name] = std::move(b);
    }
    return s;
}

std::vector<std::string> bank_names(const Symbols& elf, const std::vector<Bank>& banks)
{
    std::map<size_t, Place> places = layout(banks);
    std::map<long long, std::string> names = { { 0, "commse" } };
    for (const ElfSymbol& e : elf.objects()) {
        if ((!elf.elf || (e.value >= TABLES[0] && e.value < TABLES[1])) && e.size % 24 == 0 && e.name != "sqDataField" && e.name != "commseTbl") {
            Bytes raw = elf.read(e.value, e.size);
            for (uint32_t index = 0; index < e.size / 24; index++) {
                long long offset = static_cast<int32_t>(u32(raw, index * 24u));
                if (offset >= 0 && places.count(static_cast<size_t>(offset)) && !names.count(offset)) {
                    names[offset] = e.name + std::to_string(index);
                }
            }
        }
    }
    if (names.size() != banks.size()) {
        throw std::runtime_error("a bank is not loaded by any SQ_LOAD entry");
    }
    std::vector<std::string> out;
    for (const auto& [offset, name] : names) {
        out.push_back(name);
    }
    return out;
}

struct Declaration {
    std::string name, kind;
};

std::vector<Declaration> declarations()
{
    std::vector<Declaration> d = { { "commseTbl", "bank" } };
    for (char letter : std::string("ACEGIKMO")) {
        d.push_back({ std::string("type") + letter, "loads" });
        d.push_back({ std::string("type") + letter + "playType", "chars" });
    }
    for (const auto& [n, k] : std::vector<std::pair<const char*, const char*>> { { "piroshi", "loads" }, { "piroshiPlayType", "chars" },
             { "sqDataField", "loadTables" }, { "playTypeTbl", "charTables" }, { "sqDataDungeon", "loads" }, { "dungeonPlayType", "chars" },
             { "sqDataTown", "loads" }, { "sqDataTitle", "loads" }, { "sqDataDesktop", "loads" }, { "sqDataToppage", "loads" },
             { "sqDataEvent", "loads" }, { "eventPlayType", "chars" }, { "sqDataStream", "loads" } }) {
        d.push_back({ n, k });
    }
    return d;
}

Json read_tables(const Symbols& elf, const std::vector<Bank>& banks, const std::vector<std::string>& names)
{
    std::map<size_t, Place> places = layout(banks);
    std::map<size_t, std::string> bank_at;
    size_t i = 0;
    for (const auto& [offset, place] : places) {
        bank_at[offset] = names[i++];
    }
    std::map<uint32_t, std::string> addresses;
    for (const ElfSymbol& e : elf.objects()) {
        addresses[e.value] = e.name;
    }
    Json out = Json::array();
    for (const Declaration& decl : declarations()) {
        Bytes raw = elf.symbol_bytes(decl.name);
        Json value;
        if (decl.kind == "bank") {
            uint32_t offset = u32(raw, 0), header = u32(raw, 4), body = u32(raw, 8);
            auto p = places.find(offset);
            if (p == places.end() || p->second.header != header || !p->second.sequences.empty() || p->second.body != body) {
                throw std::runtime_error(decl.name + " does not match its bank");
            }
            value = Json(bank_at[offset]);
        }
        else if (decl.kind == "loads") {
            value = Json::array();
            for (size_t at = 0; at + 24 <= raw.size(); at += 24) {
                int32_t r[6];
                for (int k = 0; k < 6; k++) {
                    r[k] = static_cast<int32_t>(u32(raw, at + k * 4u));
                }
                bool all_neg = std::all_of(r, r + 6, [](int32_t v) { return v == -1; });
                bool all_zero = std::all_of(r, r + 6, [](int32_t v) { return v == 0; });
                if (all_neg) {
                    value.push(Json());
                    continue;
                }
                if (all_zero) {
                    value.push(Json(0));
                    continue;
                }
                auto p = places.find(static_cast<size_t>(static_cast<uint32_t>(r[0])));
                if (r[0] < 0 || p == places.end() || p->second.header != static_cast<size_t>(r[1])) {
                    throw std::runtime_error(decl.name + ": an entry does not start a bank");
                }
                const std::vector<size_t>& sizes = p->second.sequences;
                std::vector<size_t> filled;
                for (int k = 0; k < 3; k++) {
                    if (r[2 + k]) {
                        filled.push_back(static_cast<size_t>(r[2 + k]));
                    }
                }
                if (filled != sizes) {
                    throw std::runtime_error(decl.name + ": an entry doesn't load its bank's sequences in order");
                }
                Json e = Json::object();
                e.set("bank", bank_at[p->first]);
                Json slots = Json::array();
                long long order = 0;
                for (int k = 0; k < 3; k++) {
                    slots.push(r[2 + k] ? Json(order++) : Json());
                }
                e.set("slots", slots);
                if (static_cast<size_t>(r[5]) != p->second.body) {
                    e.set("bdExtra", static_cast<long long>(r[5]) - static_cast<long long>(p->second.body));
                }
                value.push(e);
            }
        }
        else if (decl.kind == "chars") {
            value = Json::array();
            for (uint8_t c : raw) {
                value.push(static_cast<long long>(c));
            }
        }
        else {
            value = Json::array();
            for (size_t at = 0; at + 4 <= raw.size(); at += 4) {
                value.push(addresses.at(u32(raw, at)));
            }
        }
        Json d = Json::object();
        d.set("name", decl.name);
        d.set(decl.kind, value);
        out.push(d);
    }
    return out;
}

} // namespace

// sound.unpack: SNDDATA.BIN into DIR/DATA/SNDDATA/. The count of banks unpacked.
int unpack_sound(const fs::path& out, bool write_payloads)
{
    ps2::HostAllocScope host_alloc;
    auto read_disc = [](const std::string& path, Bytes* b) {
        uint32_t lsn = 0, size = 0;
        if (!ps2::cdvd_find(path.c_str(), &lsn, &size)) {
            return false;
        }
        b->assign(static_cast<size_t>((size + 2047) / 2048) * 2048, 0);
        if (!b->empty() && !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(b->size() / 2048), b->data())) {
            return false;
        }
        b->resize(size);
        return true;
    };
    Bytes exe, data;
    Elf elf;
    std::string boot = ps2::cdvd_boot_file();
    if (boot.empty() || !read_disc("\\" + boot + ";1", &exe) || !elf.load(std::move(exe)) || !read_disc("\\DATA\\SNDDATA.BIN;1", &data)) {
        ps2_log("[assets] SNDDATA: the disc's executable or SNDDATA.BIN doesn't read");
        return 0;
    }
    std::vector<Bank> banks = split(data);
    Symbols syms = symbols_of(elf);
    std::vector<std::string> names = bank_names(syms, banks);
    fs::path root = out / "DATA" / "SNDDATA";
    std::error_code dir_ec;
    fs::create_directories(root, dir_ec);
    if (dir_ec) {
        ps2_log("[assets] SNDDATA: %s can't be made (%s)", root.u8string().c_str(), dir_ec.message().c_str());
        return 0;
    }
    for (const std::string& n : names) {
        if (write_payloads) {
            fs::create_directories(root / n);
        }
    }
    std::atomic<size_t> next { 0 };
    std::atomic<int> done { 0 };
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t i; write_payloads && (i = next++) < banks.size();) {
            ps2::status_progress("Unpacking sound banks", i + 1, banks.size(), names[i]);
            try {
                unpack_bank(banks[i], root / names[i]);
                done++;
            }
            catch (const std::exception& e) {
                ps2_log("[assets] SNDDATA/%s: %s", names[i].c_str(), e.what());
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
    Json manifest = Json::object();
    Json bn = Json::array();
    for (const std::string& name : names) {
        bn.push(name);
    }
    manifest.set("banks", bn);
    manifest.set("snddtbl", read_tables(syms, banks, names));
    std::ofstream(root / "SNDDATA.json", std::ios::binary) << dumps(manifest);
    return done;
}

// ---- Packing (sound.pack_bank, adpcm.rebuild/encode, midi.read_midi/write_sq) ----

namespace {

Bytes unhex(const std::string& h)
{
    Bytes out;
    for (size_t i = 0; i + 1 < h.size(); i += 2) {
        out.push_back(static_cast<uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
    }
    return out;
}

Bytes read_bytes(const fs::path& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error(path.string() + ": doesn't read");
    }
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

struct Wav {
    uint32_t rate = 0;
    std::vector<int16_t> samples;
    std::map<std::string, Bytes> chunks;
};

// wav.read_chunks: a mono 16-bit WAV and its RIFF chunks (the first of each id).
Wav read_wav_chunks(const fs::path& path)
{
    Bytes d = read_bytes(path);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(&d[8], "WAVE", 4) != 0) {
        throw std::runtime_error(path.string() + ": not a WAV file");
    }
    Wav w;
    for (size_t p = 12; p + 8 <= d.size();) {
        std::string name(reinterpret_cast<const char*>(&d[p]), 4);
        uint32_t size = u32(d, p + 4);
        w.chunks.emplace(name, slice(d, p + 8, std::min(d.size(), p + 8 + size)));
        p += 8 + size + (size & 1);
    }
    if (!w.chunks.count("fmt ") || !w.chunks.count("data")) {
        throw std::runtime_error(path.string() + ": not a WAV file");
    }
    const Bytes& fmt = w.chunks["fmt "];
    if (u16(fmt, 0) != 1 || u16(fmt, 2) != 1 || u16(fmt, 14) != 16) {
        throw std::runtime_error(path.string() + ": expected mono 16-bit PCM");
    }
    w.rate = u32(fmt, 4);
    const Bytes& data = w.chunks["data"];
    for (size_t i = 0; i + 2 <= data.size(); i += 2) {
        w.samples.push_back(static_cast<int16_t>(u16(data, i)));
    }
    return w;
}

// adpcm.rebuild: the blocks from the samples and each block's filter and shift, `kept` used as
// they are; none when the samples can't have come from them (an edited WAV).
std::optional<Bytes> adpcm_rebuild(const std::vector<int16_t>& samples, const Bytes& shifts, std::optional<size_t> loop, const std::map<uint32_t, Bytes>& kept)
{
    if (samples.size() != shifts.size() * SAMPLES) {
        return std::nullopt;
    }
    std::vector<int> marks = adpcm_flags(shifts.size(), loop);
    Bytes out;
    int h1 = 0, h2 = 0;
    for (size_t index = 0; index < marks.size(); index++) {
        std::optional<Bytes> block = block_from(&samples[index * SAMPLES], shifts[index], static_cast<uint8_t>(marks[index]), h1, h2);
        h1 = samples[index * SAMPLES + SAMPLES - 1];
        h2 = samples[index * SAMPLES + SAMPLES - 2];
        auto k = kept.find(static_cast<uint32_t>(index));
        if (k != kept.end()) {
            block = k->second;
        }
        if (!block) {
            return std::nullopt;
        }
        out.insert(out.end(), block->begin(), block->end());
    }
    return out;
}

// Python's round() of d / step (step a power of two): to nearest, ties to even.
int round_div(int d, int step)
{
    int q = d >= 0 ? d / step : -((-d + step - 1) / step); // (floor)
    int r = d - q * step;
    if (2 * r > step || (2 * r == step && (q & 1))) {
        q++;
    }
    return q;
}

// adpcm.encode_block: the filter and shift with the least error for 28 samples.
void encode_block(const int* target, int h1, int h2, uint8_t* header, int nibbles[SAMPLES], int* o1, int* o2)
{
    bool have = false;
    int64_t best_error = 0;
    for (int index = 0; index < 5; index++) {
        int k0 = FILTERS[index][0], k1 = FILTERS[index][1];
        int p1 = h1, p2 = h2, peak = 0;
        for (int i = 0; i < SAMPLES; i++) {
            peak = std::max(peak, std::abs(target[i] - ((p1 * k0 + p2 * k1 + 32) >> 6)));
            p2 = p1;
            p1 = target[i];
        }
        int shift = 12;
        while (shift > 0 && peak > 7 << (12 - shift)) {
            shift--;
        }
        // {shift, max(shift - 1, 0)} in Python's set order (small ints by value mod 8).
        int a = shift, b = std::max(shift - 1, 0);
        std::vector<int> order = { a };
        if (b != a) {
            order = (a & 7) < (b & 7) ? std::vector<int> { a, b } : std::vector<int> { b, a };
        }
        for (int sh : order) {
            int step = 1 << (12 - sh), q1 = h1, q2 = h2;
            int64_t error = 0;
            int nb[SAMPLES];
            for (int i = 0; i < SAMPLES; i++) {
                int x = target[i];
                int prediction = (q1 * k0 + q2 * k1 + 32) >> 6;
                int nibble = std::clamp(round_div(x - prediction, step), -8, 7);
                int value = std::clamp(nibble * step + prediction, -32768, 32767);
                error += static_cast<int64_t>(x - value) * (x - value);
                nb[i] = nibble & 15;
                q2 = q1;
                q1 = value;
            }
            if (!have || error < best_error) {
                have = true;
                best_error = error;
                *header = static_cast<uint8_t>(index << 4 | sh);
                std::memcpy(nibbles, nb, sizeof(nb));
                *o1 = q1;
                *o2 = q2;
            }
        }
    }
}

// adpcm.encode: new blocks for edited samples, padded with silence to whole blocks.
Bytes adpcm_encode(const std::vector<int16_t>& in, std::optional<size_t> loop)
{
    std::vector<int> samples(in.begin(), in.end());
    samples.resize((samples.size() + SAMPLES - 1) / SAMPLES * SAMPLES, 0);
    size_t count = samples.size() / SAMPLES;
    Bytes out;
    if (!count) {
        return out;
    }
    if (loop && *loop >= count) {
        throw std::runtime_error("the loop starts past the end");
    }
    std::vector<int> marks = adpcm_flags(count, loop);
    int h1 = 0, h2 = 0;
    for (size_t index = 0; index < count; index++) {
        uint8_t header;
        int nibbles[SAMPLES];
        encode_block(&samples[index * SAMPLES], h1, h2, &header, nibbles, &h1, &h2);
        out.push_back(header);
        out.push_back(static_cast<uint8_t>(marks[index]));
        for (int i = 0; i < SAMPLES; i += 2) {
            out.push_back(static_cast<uint8_t>(nibbles[i] | nibbles[i + 1] << 4));
        }
    }
    return out;
}

// midi.read_midi: a format 0 or 1 standard MIDI file merged into one track in the SQ form.
void read_midi(const Bytes& d, const std::string& where, int* resolution, std::vector<Event>* events)
{
    auto be16 = [&](size_t p) { return static_cast<uint32_t>(d.at(p) << 8 | d.at(p + 1)); };
    auto be32 = [&](size_t p) { return be16(p) << 16 | be16(p + 2); };
    if (d.size() < 14 || std::memcmp(d.data(), "MThd", 4) != 0) {
        throw std::runtime_error(where + ": not a MIDI file");
    }
    uint32_t form = be16(8), tracks = be16(10), division = be16(12);
    if (form > 1 || (division & 0x8000)) {
        throw std::runtime_error(where + ": only format 0 and 1 files with ticks per quarter note are supported");
    }
    struct Timed {
        uint64_t time;
        uint32_t track, index;
        int kind;
        Bytes payload;
    };
    std::vector<Timed> timed;
    uint64_t end = 0;
    size_t position = 8 + be32(4);
    for (uint32_t track = 0; track < tracks; track++) {
        if (position + 8 > d.size() || std::memcmp(&d[position], "MTrk", 4) != 0) {
            throw std::runtime_error(where + ": track " + std::to_string(track) + " is not an MTrk chunk");
        }
        size_t p = position + 8, stop = position + 8 + be32(position + 4);
        uint64_t time = 0;
        int status = -1;
        while (p < stop) {
            time += read_vlq(d, p);
            uint8_t byte = d.at(p);
            if (byte == 0xFF) {
                uint8_t kind = d.at(p + 1);
                size_t q = p + 2;
                uint32_t length = read_vlq(d, q);
                if (kind == 0x2F) {
                    end = std::max(end, time);
                }
                else if (kind == 0x51 || kind == 0x2F) {
                    Bytes payload = { kind };
                    Bytes rest = slice(d, q, q + length);
                    payload.insert(payload.end(), rest.begin(), rest.end());
                    timed.push_back({ time, track, static_cast<uint32_t>(timed.size()), 0xFF, payload });
                }
                p = q + length;
                continue;
            }
            if (byte == 0xF0 || byte == 0xF7) {
                size_t q = p + 1;
                uint32_t length = read_vlq(d, q);
                p = q + length;
                continue;
            }
            if (byte & 0x80) {
                status = byte;
                p++;
            }
            if (status < 0) {
                throw std::runtime_error(where + ": running status with no status byte");
            }
            size_t count = (status >> 4) == 0xC || (status >> 4) == 0xD ? 1 : 2;
            Bytes raw = slice(d, p, std::min(d.size(), p + count));
            p += count;
            if ((status >> 4) == 0x8 && raw.size() > 1) {
                raw.resize(1);
            }
            timed.push_back({ time, track, static_cast<uint32_t>(timed.size()), status, raw });
        }
        position = stop;
    }
    std::sort(timed.begin(), timed.end(), [](const Timed& a, const Timed& b) { return std::tie(a.time, a.track, a.index) < std::tie(b.time, b.track, b.index); });
    uint64_t previous = 0;
    for (const Timed& t : timed) {
        events->push_back({ static_cast<uint32_t>(t.time - previous), t.kind, t.payload });
        previous = t.time;
    }
    events->push_back({ static_cast<uint32_t>(std::max(end, previous) - previous), 0xFF, Bytes { 0x2F } });
    *resolution = static_cast<int>(division);
}

Bytes sq_chunk(const char* tag, const Bytes& body)
{
    Bytes o = { static_cast<uint8_t>(tag[3]), static_cast<uint8_t>(tag[2]), static_cast<uint8_t>(tag[1]), static_cast<uint8_t>(tag[0]),
        static_cast<uint8_t>(tag[7]), static_cast<uint8_t>(tag[6]), static_cast<uint8_t>(tag[5]), static_cast<uint8_t>(tag[4]) };
    p32(o, static_cast<uint32_t>(12 + body.size()));
    o.insert(o.end(), body.begin(), body.end());
    return o;
}

// midi.write_sq: `explicit_zero` lists the events whose zero delta is written out, not implied.
Bytes write_sq(int resolution, const std::vector<Event>& events, const std::set<int>& explicit_zero)
{
    Bytes stream;
    int status = -1;
    bool implied = false;
    for (size_t index = 0; index < events.size(); index++) {
        const Event& e = events[index];
        if (!implied) {
            Bytes v = vlq(e.delta);
            stream.insert(stream.end(), v.begin(), v.end());
        }
        if (e.status == 0xFF) {
            stream.push_back(0xFF);
            stream.push_back(e.data.at(0));
            stream.push_back(static_cast<uint8_t>(e.data.size() - 1));
            stream.insert(stream.end(), e.data.begin() + 1, e.data.end());
            status = -1;
            implied = false;
            continue;
        }
        bool running = e.status == status;
        if (!running) {
            stream.push_back(static_cast<uint8_t>(e.status));
            status = e.status;
        }
        const Event* following = index + 1 < events.size() ? &events[index + 1] : nullptr;
        implied = following && following->delta == 0 && !explicit_zero.count(static_cast<int>(index + 1)) && !(running && e.data.size() == 1);
        if (e.data.empty()) {
            throw std::runtime_error("an event without data");
        }
        stream.insert(stream.end(), e.data.begin(), e.data.end() - 1);
        stream.push_back(static_cast<uint8_t>(e.data.back() | (implied ? 0x80 : 0)));
    }
    Bytes body;
    p32(body, 0);
    p32(body, 0x14);
    p32(body, 6);
    p16(body, static_cast<unsigned>(resolution));
    body.insert(body.end(), stream.begin(), stream.end());
    while ((12 + body.size()) % 16) {
        body.push_back(0xFF);
    }
    Bytes midi = sq_chunk("SCEIMidi", body);
    Bytes vers;
    p16(vers, 0);
    p16(vers, 1);
    Bytes sequ;
    for (int32_t v : { static_cast<int32_t>(16 + 32 + midi.size()), -1, 0x30, -1, -1 }) {
        p32(sequ, static_cast<uint32_t>(v));
    }
    Bytes out = sq_chunk("SCEIVers", vers);
    Bytes s2 = sq_chunk("SCEISequ", sequ);
    out.insert(out.end(), s2.begin(), s2.end());
    out.insert(out.end(), midi.begin(), midi.end());
    return out;
}

// sound.pack_bank: a bank folder as SNDDATA.BIN holds it (header, sequences, the body from the next
// sector, filled to a whole sector with 0xFF); `body_size` its body's.
Bytes pack_bank(const fs::path& directory, size_t* header_size, std::vector<size_t>* sequence_sizes, size_t* body_size)
{
    std::ifstream mf(directory / "bank.json", std::ios::binary);
    Json manifest = parse(std::string((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>()));
    std::string bank = directory.filename().string();
    Bytes body;
    Entries vagi;
    for (const Json& entry : manifest.at("samples").items()) {
        const std::string& file = entry.at("file").str();
        Wav w = read_wav_chunks(directory / safe_relative(file));
        if (w.rate == 0 || w.rate > 0xFFFF) {
            throw std::runtime_error(bank + "/" + file + ": the bank stores sample rates up to 65535 Hz, not " + std::to_string(w.rate));
        }
        std::optional<size_t> loop;
        if (auto s = w.chunks.find("smpl"); s != w.chunks.end() && u32(s->second, 28)) {
            loop = u32(s->second, 44) / SAMPLES;
        }
        std::optional<Bytes> blocks;
        if (auto v = w.chunks.find("vagh"); v != w.chunks.end()) {
            const Bytes& vagh = v->second;
            uint32_t count = u32(vagh, 0);
            Bytes shifts = slice(vagh, 4, 4 + count);
            size_t position = 4 + count;
            std::map<uint32_t, Bytes> kept;
            uint32_t n = u32(vagh, position);
            for (uint32_t i = 0; i < n; i++) {
                kept[u32(vagh, position + 4)] = slice(vagh, position + 8, position + 24);
                position += 20;
            }
            blocks = adpcm_rebuild(w.samples, shifts, loop, kept);
            if (blocks && adpcm_decode(*blocks) != w.samples) {
                blocks.reset();
            }
        }
        if (!blocks) {
            blocks = adpcm_encode(w.samples, loop);
        }
        if (!loop) {
            blocks->insert(blocks->end(), END_BLOCK, END_BLOCK + 16);
        }
        Bytes v;
        p32(v, static_cast<uint32_t>(body.size()));
        p16(v, w.rate);
        v.push_back(loop ? 1 : 0);
        v.push_back(0xFF);
        vagi.push_back(v);
        body.insert(body.end(), blocks->begin(), blocks->end());
    }
    if (vagi.empty()) {
        throw std::runtime_error(bank + ": no samples");
    }
    Bytes pad = unhex(manifest.at("vagiPad").str());
    vagi.back()->insert(vagi.back()->end(), pad.begin(), pad.end());
    std::map<std::string, Entries> chunks;
    chunks["Vagi"] = vagi;
    for (size_t i = 1; i < 4; i++) {
        Entries e;
        for (const Json& h : manifest.at(INDEXED[i]).items()) {
            e.push_back(h.is_null() ? std::nullopt : std::optional<Bytes>(unhex(h.str())));
        }
        chunks[INDEXED[i]] = e;
    }
    Bytes header = build_header(chunks, static_cast<uint32_t>(body.size()));
    *header_size = header.size();
    sequence_sizes->clear();
    for (const Json& entry : manifest.at("sequences").items()) {
        const std::string& file = entry.at("file").str();
        int resolution = 0;
        std::vector<Event> events;
        read_midi(read_bytes(directory / safe_relative(file)), bank + "/" + file, &resolution, &events);
        std::set<int> explicit_zero;
        if (fingerprint(resolution, events) == entry.at("events").str()) {
            for (const Json& z : entry.at("explicitZero").items()) {
                explicit_zero.insert(static_cast<int>(z.as_int()));
            }
        }
        Bytes sq = write_sq(resolution, events, explicit_zero);
        sequence_sizes->push_back(sq.size());
        header.insert(header.end(), sq.begin(), sq.end());
    }
    header.resize(round_up(header.size()), 0xFF);
    header.insert(header.end(), body.begin(), body.end());
    header.resize(round_up(header.size()), 0xFF);
    *body_size = body.size();
    return header;
}

Json read_json(const fs::path& path)
{
    std::ifstream f(path, std::ios::binary);
    return parse(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
}

} // namespace

// sound.pack: SRC's banks rebuilt into OUT/DATA/SNDDATA.BIN. The count of banks.
int pack_sound(const fs::path& src, const fs::path& out)
{
    ps2::HostAllocScope host_alloc;
    fs::path root = src / "DATA" / "SNDDATA";
    if (!fs::exists(root / "SNDDATA.json")) {
        return 0;
    }
    Json manifest = read_json(root / "SNDDATA.json");
    std::vector<std::string> names;
    for (const Json& n : manifest.at("banks").items()) {
        names.push_back(n.str());
    }
    std::vector<Bytes> packed(names.size());
    std::atomic<size_t> next { 0 };
    std::atomic<bool> failed { false };
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t i; (i = next++) < names.size();) {
            ps2::status_progress("Packing sound banks", i + 1, names.size(), names[i]);
            try {
                size_t h, b;
                std::vector<size_t> q;
                packed[i] = pack_bank(root / safe_relative(names[i]), &h, &q, &b);
            }
            catch (const std::exception& e) {
                ps2_log("[assets] SNDDATA/%s: %s", names[i].c_str(), e.what());
                failed = true;
            }
        }
    };
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) {
        threads.emplace_back(work);
    }
    for (std::thread& t : threads) {
        t.join();
    }
    if (failed) {
        return 0;
    }
    fs::create_directories(out / "DATA");
    std::ofstream f(out / "DATA" / "SNDDATA.BIN", std::ios::binary);
    for (const Bytes& b : packed) {
        f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    }
    return static_cast<int>(names.size());
}

// The asset overlay's edited sound banks: each packed and appended past SNDDATA.BIN's end, read as
// an extended copy of it, and snddtbl's entries that load it pointed there. The count of banks.
int patch_sound(const fs::path& dir)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    fs::path root = dir / "DATA" / "SNDDATA", manifest_path = root / "SNDDATA.json";
    if (!fs::exists(manifest_path, ec)) {
        return 0;
    }
    fs::file_time_type baseline = fs::last_write_time(manifest_path, ec);
    Json manifest = read_json(manifest_path);
    // The banks edited since the tree was unpacked.
    std::map<std::string, fs::path> banks;
    for (const Json& n : manifest.at("banks").items()) {
        fs::path folder = root / fs::u8path(n.str());
        if (tree_edited(dir, folder, baseline)) {
            banks[n.str()] = folder;
        }
    }
    return patch_sound_with(manifest, banks);
}

int patch_sound_with(const Json& manifest, const std::map<std::string, fs::path>& banks)
{
    ps2::HostAllocScope host_alloc;
    if (banks.empty()) {
        return 0;
    }
    uint32_t lsn = 0, size = 0;
    if (!ps2::cdvd_find("\\DATA\\SNDDATA.BIN;1", &lsn, &size)) {
        return 0;
    }
    struct Moved {
        size_t offset, header, body;
        std::vector<size_t> sequences;
    };
    std::map<std::string, Moved> moved;
    auto tail = std::make_shared<ps2::CdvdTail>();
    size_t end = round_up(size);
    for (const Json& n : manifest.at("banks").items()) {
        const std::string& name = n.str();
        auto edited = banks.find(name);
        if (edited == banks.end()) {
            continue;
        }
        fs::path folder = edited->second;
        ps2::status_progress("Packing an edited sound bank", 0, 0, name);
        Moved m;
        Bytes bank;
        std::optional<fs::path> hit_file;
        try {
            std::string identity = "sound:" + name;
            if ((hit_file = cache_file("sound-" + cache_key(identity, folder) + ".bin"))) {
                // Read once for its sizes; the game's reads then come from the cache file in place.
                std::ifstream f(*hit_file, std::ios::binary);
                bank.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                std::vector<Bank> parts = split(bank); // (the sizes, from the cached bank itself)
                if (parts.size() != 1) {
                    throw std::runtime_error("a cached bank doesn't read");
                }
                m.header = parts[0].header.size();
                m.body = parts[0].body.size();
                m.sequences.clear();
                for (const Bytes& q : parts[0].sequences) {
                    m.sequences.push_back(q.size());
                }
            }
            else {
                bank = pack_bank(folder, &m.header, &m.sequences, &m.body);
                cache_put("sound-" + cache_key(identity, folder) + ".bin", bank);
            }
        }
        catch (const std::exception& e) {
            ps2_log("[assets] SNDDATA/%s doesn't pack (%s): the disc's is used", name.c_str(), e.what());
            continue;
        }
        m.offset = end + tail->size();
        if (hit_file) {
            tail->add_file(*hit_file, 0, bank.size());
        }
        else {
            tail->add_bytes(std::move(bank));
        }
        ps2_log("[assets] SNDDATA/%s: packed (%zu bytes of samples, %zu sequences)", name.c_str(), m.body, m.sequences.size());
        moved[name] = m;
    }
    if (moved.empty()) {
        return 0;
    }
    ps2::cdvd_overlay_extend("DATA/SNDDATA.BIN", lsn, size, std::shared_ptr<const ps2::CdvdTail>(tail));
    // sound.write_tables, in place: each entry loading a moved bank gets its offset and sizes.
    int patched = 0;
    for (const Json& decl : manifest.at("snddtbl").items()) {
        const std::string& name = decl.at("name").str();
        size_t bytes = 0;
        if (decl.has("bank")) {
            auto m = moved.find(decl.at("bank").str());
            if (m == moved.end()) {
                continue;
            }
            uint32_t* t = static_cast<uint32_t*>(registered_table("snddtbl", name, &bytes));
            if (!t || bytes != 12) {
                ps2_log("[assets] SNDDATA: %s isn't a table this build knows", name.c_str());
                continue;
            }
            t[0] = static_cast<uint32_t>(m->second.offset);
            t[1] = static_cast<uint32_t>(m->second.header);
            t[2] = static_cast<uint32_t>(m->second.body);
            patched++;
            continue;
        }
        if (!decl.has("loads")) {
            continue;
        }
        const Json& loads = decl.at("loads");
        int32_t* t = static_cast<int32_t*>(registered_table("snddtbl", name, &bytes));
        if (!t || bytes != 24 * loads.size()) {
            bool touches = false;
            for (const Json& e : loads.items()) {
                touches |= e.is_object() && moved.count(e.at("bank").str());
            }
            if (touches) {
                ps2_log("[assets] SNDDATA: %s isn't a table this build knows: its edited banks aren't used", name.c_str());
            }
            continue;
        }
        for (size_t i = 0; i < loads.size(); i++) {
            const Json& e = loads[i];
            if (!e.is_object()) {
                continue;
            }
            auto m = moved.find(e.at("bank").str());
            if (m == moved.end()) {
                continue;
            }
            int32_t* r = t + i * 6;
            r[0] = static_cast<int32_t>(m->second.offset);
            r[1] = static_cast<int32_t>(m->second.header);
            const Json& slots = e.at("slots");
            for (size_t k = 0; k < 3; k++) {
                const Json& slot = slots[k];
                size_t q = slot.is_null() ? 0 : static_cast<size_t>(slot.as_int());
                r[2 + k] = slot.is_null() || q >= m->second.sequences.size() ? 0 : static_cast<int32_t>(m->second.sequences[q]);
            }
            r[5] = static_cast<int32_t>(m->second.body + (e.has("bdExtra") ? e.at("bdExtra").as_int() : 0));
            patched++;
        }
    }
    ps2_log("[assets] SNDDATA: %zu edited banks, %d table entries pointed at them", moved.size(), patched);
    return static_cast<int>(moved.size());
}

} // namespace assets
