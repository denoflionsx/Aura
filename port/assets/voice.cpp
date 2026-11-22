// The voice banks as one WAV per line (the decomp's tools/assets/voice.py): each VOICE/ and
// VOICE_E/ bank split at the lines the executable's tables (in GCMN.PRG) locate, as
// VOICE/<bank>/<line>.wav with VOICE/<bank>.json (offsets, fills); a bank no table locates as one
// WAV; VOICE/seWavTbl.json and VOICE/voicetbl.json name each table's lines.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

namespace assets {

namespace {

using Bytes = std::vector<uint8_t>;

constexpr uint32_t OVERLAY_BASE = 0x400800;

bool read_disc(const std::string& path, Bytes* b)
{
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
}

uint32_t u32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("read past the end");
    }
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}

// Memory: the executable, or an overlay image where its addresses fall.
struct Memory {
    const Elf& elf;
    Bytes image;
    Bytes read(uint32_t address, uint32_t size) const
    {
        if (image.empty() || address < OVERLAY_BASE || address >= OVERLAY_BASE + image.size()) {
            return elf.read(address, size);
        }
        size_t from = address - OVERLAY_BASE;
        return Bytes(image.begin() + static_cast<long>(from), image.begin() + static_cast<long>(std::min(image.size(), from + size)));
    }
};

std::string disc_path(const Elf& elf, uint32_t address)
{
    std::string s = elf.string(address, 48);
    if (s.rfind("cdrom0:\\", 0) == 0) {
        s = s.substr(8);
    }
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

std::string remove_suffix(std::string s, const std::string& suffix)
{
    if (s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0) {
        s.resize(s.size() - suffix.size());
    }
    return s;
}

struct Table {
    std::string unit, name, bank;
    std::vector<std::pair<int32_t, int32_t>> entries;
};

const std::vector<std::pair<std::string, int>>& ev_voice_files()
{
    static const std::vector<std::pair<std::string, int>> v = [] {
        std::vector<std::pair<std::string, int>> r;
        for (const char* e : { "chibiguso", "gusopon", "kizoku", "iron", "poison", "bone", "sune", "aqua", "milk", "rocker", "wood" }) {
            r.push_back({ std::string(e) + "Tbl", 0 });
        }
        r.push_back({ "fountainVoiceTbl", 1 });
        r.push_back({ "partyInOutVoiceTbl", 2 });
        r.push_back({ "spcTalkVoiceTbl", 3 });
        r.push_back({ "presentVoiceTbl", 4 });
        for (int n = 0; n < 4; n++) {
            r.push_back({ "inu" + std::to_string(n) + "VoiceTbl", 5 });
        }
        r.push_back({ "fidhellVoiceTbl", 19 });
        return r;
    }();
    return v;
}

bool is_ev(const std::string& name)
{
    std::string base = remove_suffix(name, "E");
    for (const auto& [n, i] : ev_voice_files()) {
        if (n == base) {
            return true;
        }
    }
    return false;
}

std::vector<Table> tables(const Elf& elf, const Memory& memory)
{
    std::map<uint32_t, std::string> banks;
    std::map<std::string, std::string> named = { { "bgmWavTbl", "VOICE/BGM.BIN" }, { "voiceFoodTbl", "VOICE/FOOD.BIN" }, { "voiceFoodTblE", "VOICE_E/FOOD_E.BIN" } };
    for (const auto& [data, paths] : { std::pair<const char*, const char*> { "voiceData", "spcVoiceData" }, { "voiceDataE", "spcVoiceDataE" } }) {
        Bytes names = elf.symbol_bytes(paths), tbls = elf.symbol_bytes(data);
        for (int i = 0; i < 18; i++) {
            banks[u32(tbls, i * 4u)] = disc_path(elf, u32(names, i * 4u));
        }
    }
    Bytes files[2] = { elf.symbol_bytes("evVoiceFile"), elf.symbol_bytes("evVoiceFileE") };
    for (const auto& [name, index] : ev_voice_files()) {
        named[name] = disc_path(elf, u32(files[0], index * 4u));
        named[name + "E"] = disc_path(elf, u32(files[1], index * 4u));
    }
    std::vector<Table> out;
    for (const ElfSymbol& e : elf.objects()) {
        std::string bank;
        auto b = banks.find(e.value);
        if (b != banks.end() && !b->second.empty()) {
            bank = b->second;
        }
        else if (named.count(e.name)) {
            bank = named[e.name];
        }
        if (bank.empty() || !e.size) {
            continue;
        }
        Table t { is_ev(e.name) ? "voicetbl" : "seWavTbl", e.name, bank, {} };
        Bytes raw = memory.read(e.value, e.size);
        for (size_t i = 0; i + 8 <= raw.size(); i += 8) {
            t.entries.push_back({ static_cast<int32_t>(u32(raw, i)), static_cast<int32_t>(u32(raw, i + 4)) });
        }
        out.push_back(t);
    }
    return out;
}

std::pair<int32_t, int32_t> no_line(const std::string& unit)
{
    return unit == "seWavTbl" ? std::pair<int32_t, int32_t> { 0, 0 } : std::pair<int32_t, int32_t> { -1, -1 };
}

// wav.write (Python's wave module: a 44-byte header, the data as it is).
void write_wav(const fs::path& path, const uint8_t* data, size_t size, int channels)
{
    fs::create_directories(path.parent_path());
    Bytes h;
    auto p32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) {
            h.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
    };
    auto p16 = [&](unsigned v) {
        h.push_back(static_cast<uint8_t>(v));
        h.push_back(static_cast<uint8_t>(v >> 8));
    };
    h.insert(h.end(), { 'R', 'I', 'F', 'F' });
    p32(static_cast<uint32_t>(36 + size));
    h.insert(h.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
    p32(16);
    p16(1);
    p16(static_cast<unsigned>(channels));
    p32(48000);
    p32(48000u * channels * 2);
    p16(static_cast<unsigned>(channels * 2));
    p16(16);
    h.insert(h.end(), { 'd', 'a', 't', 'a' });
    p32(static_cast<uint32_t>(size));
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(h.data()), static_cast<std::streamsize>(h.size()));
    f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
}

bool uniform(const Bytes& b, size_t from, size_t to)
{
    if (from >= to) {
        return false;
    }
    for (size_t i = from; i < to; i++) {
        if (b[i] != b[from]) {
            return false;
        }
    }
    return true;
}

std::string hex(const Bytes& b, size_t from, size_t to)
{
    static const char* h = "0123456789abcdef";
    std::string s;
    for (size_t i = from; i < to; i++) {
        s += h[b[i] >> 4];
        s += h[b[i] & 15];
    }
    return s;
}

} // namespace

// voice.unpack: the voice banks into DIR/VOICE/ and DIR/VOICE_E/. The count of banks written.
int unpack_voice(const fs::path& out)
{
    ps2::status_set("Unpacking voice banks");
    ps2::HostAllocScope host_alloc;
    Bytes exe;
    Elf elf;
    std::string boot = ps2::cdvd_boot_file();
    if (boot.empty() || !read_disc("\\" + boot + ";1", &exe) || !elf.load(std::move(exe))) {
        ps2_log("[assets] VOICE: the disc's executable doesn't read");
        return 0;
    }
    Memory memory { elf, {} };
    read_disc("\\DATA\\GCMN.PRG;1", &memory.image);
    std::vector<Table> listing = tables(elf, memory);
    std::map<std::string, std::set<std::string>> users;
    for (const Table& t : listing) {
        users[t.bank].insert(t.name);
    }
    std::map<std::string, std::map<std::pair<int32_t, int32_t>, std::string>> segments;
    for (const Table& t : listing) {
        auto& seg = segments[t.bank];
        for (size_t index = 0; index < t.entries.size(); index++) {
            auto e = t.entries[index];
            if (e != no_line(t.unit) && e.second) {
                if (!seg.count(e)) {
                    char num[16];
                    std::snprintf(num, sizeof num, "%03zu.wav", index);
                    std::string name = num;
                    if (users[t.bank].size() > 1) {
                        name = remove_suffix(remove_suffix(remove_suffix(t.name, "E"), "Tbl"), "Voice") + "_" + name;
                    }
                    seg[e] = name;
                }
            }
        }
    }
    int done = 0;
    for (const char* folder : { "VOICE", "VOICE_E" }) {
        std::vector<ps2::CdvdEntry> list = ps2::cdvd_list((std::string("\\") + folder).c_str());
        std::vector<std::string> names;
        for (const auto& e : list) {
            if (!e.dir && e.name.size() > 4 && e.name.compare(e.name.size() - 4, 4, ".BIN") == 0) {
                names.push_back(e.name);
            }
        }
        std::sort(names.begin(), names.end());
        for (const std::string& name : names) {
            Bytes bank;
            if (!read_disc(std::string("\\") + folder + "\\" + name + ";1", &bank)) {
                continue;
            }
            int channels = name == "BGM.BIN" ? 2 : 1;
            Json manifest = Json::object();
            manifest.set("size", static_cast<long long>(bank.size()));
            std::vector<std::pair<std::pair<int32_t, int32_t>, std::string>> lines;
            auto it = segments.find(std::string(folder) + "/" + name);
            if (it != segments.end()) {
                lines.assign(it->second.begin(), it->second.end());
            }
            bool ordered = !lines.empty();
            for (size_t i = 0; i + 1 < lines.size(); i++) {
                ordered &= lines[i].first.first + lines[i].first.second <= lines[i + 1].first.first;
            }
            std::string stem = name.substr(0, name.size() - 4);
            if (ordered) {
                manifest.set("channels", channels);
                Json lj = Json::array();
                size_t cursor = 0;
                for (const auto& [os, file] : lines) {
                    size_t offset = static_cast<size_t>(os.first), size = static_cast<size_t>(os.second);
                    Json line = Json::object();
                    line.set("file", file);
                    line.set("offset", static_cast<long long>(offset));
                    size_t gap_end = std::min(offset, bank.size());
                    if (uniform(bank, cursor, gap_end) && bank[cursor]) {
                        line.set("fill", static_cast<long long>(bank[cursor]));
                    }
                    else if (cursor < gap_end && !uniform(bank, cursor, gap_end)) {
                        line.set("gap", hex(bank, cursor, gap_end));
                    }
                    size_t from = std::min(offset, bank.size()), to = std::min(offset + size, bank.size());
                    write_wav(out / folder / name / file, bank.data() + from, to - from, channels);
                    lj.push(line);
                    cursor = offset + size;
                }
                manifest.set("lines", lj);
                if (cursor < bank.size() && uniform(bank, cursor, bank.size()) && bank[cursor]) {
                    manifest.set("fill", static_cast<long long>(bank[cursor]));
                }
                else if (cursor < bank.size() && !uniform(bank, cursor, bank.size())) {
                    manifest.set("tail", hex(bank, cursor, bank.size()));
                }
            }
            else {
                write_wav(out / folder / (stem + ".wav"), bank.data(), bank.size(), channels);
                manifest.set("wav", stem + ".wav");
            }
            fs::create_directories(out / folder);
            std::ofstream(out / folder / (name + ".json"), std::ios::binary) << dumps(manifest);
            done++;
        }
    }
    for (const char* unit : { "seWavTbl", "voicetbl" }) {
        Json entries = Json::array();
        for (const Table& t : listing) {
            if (t.unit != unit) {
                continue;
            }
            uint32_t lsn, size;
            Json e = Json::object();
            e.set("name", t.name);
            e.set("bank", t.bank);
            std::string disc = "\\" + t.bank + ";1";
            std::replace(disc.begin(), disc.end(), '/', '\\');
            if (ps2::cdvd_find(disc.c_str(), &lsn, &size)) {
                Json lines = Json::array();
                for (const auto& entry : t.entries) {
                    if (entry != no_line(t.unit) && entry.second) {
                        lines.push(segments[t.bank][entry]);
                    }
                    else {
                        lines.push(Json());
                    }
                }
                e.set("lines", lines);
            }
            else {
                e.set("missing", true);
                Json list = Json::array();
                for (const auto& entry : t.entries) {
                    Json pair = Json::array();
                    pair.push(static_cast<long long>(entry.first));
                    pair.push(static_cast<long long>(entry.second));
                    list.push(pair);
                }
                e.set("entries", list);
            }
            entries.push(e);
        }
        fs::create_directories(out / "VOICE");
        std::ofstream(out / "VOICE" / (std::string(unit) + ".json"), std::ios::binary) << dumps(entries);
    }
    return done;
}

} // namespace assets
