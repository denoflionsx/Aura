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

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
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
    return Bytes(d.begin() + static_cast<long>(from), d.begin() + static_cast<long>(to));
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
    return at + 8 <= d.size() && std::equal(t.begin(), t.end(), d.begin() + static_cast<long>(at));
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

std::vector<std::string> bank_names(const Elf& elf, const std::vector<Bank>& banks)
{
    std::map<size_t, Place> places = layout(banks);
    std::map<long long, std::string> names = { { 0, "commse" } };
    for (const ElfSymbol& e : elf.objects()) {
        if (e.value >= TABLES[0] && e.value < TABLES[1] && e.size % 24 == 0 && e.name != "sqDataField") {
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

Json read_tables(const Elf& elf, const std::vector<Bank>& banks, const std::vector<std::string>& names)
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
int unpack_sound(const fs::path& out)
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
    std::vector<std::string> names = bank_names(elf, banks);
    fs::path root = out / "DATA" / "SNDDATA";
    for (const std::string& n : names) {
        fs::create_directories(root / n);
    }
    std::atomic<size_t> next { 0 };
    std::atomic<int> done { 0 };
    auto work = [&] {
        ps2::HostAllocScope host_alloc_thread;
        for (size_t i; (i = next++) < banks.size();) {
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
    manifest.set("snddtbl", read_tables(elf, banks, names));
    std::ofstream(root / "SNDDATA.json", std::ios::binary) << dumps(manifest);
    return done;
}

} // namespace assets
