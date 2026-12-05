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

void* registered_table(const std::string& unit, const std::string& name, unsigned long* bytes);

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

// The four-volume tree: the voice tables as the game itself holds them (the registries' VOICE_DATA
// tables) and their banks as it picks them (sndlib.cpp, PC_VoiceBanks): no executable to read.
extern "C" void PC_VoiceBanks(void (*each)(const void* table, const char* path, void* ctx), void* ctx);
extern "C" const char* PC_VoiceFile(int index, int english);
// (builds without the game: no tables; sndlib.cpp's replace these)
extern "C" __attribute__((weak)) void PC_VoiceBanks(void (*)(const void*, const char*, void*), void*)
{
}
extern "C" __attribute__((weak)) const char* PC_VoiceFile(int, int)
{
    return nullptr;
}

std::string host_disc_path(const char* s)
{
    std::string p = s ? s : "";
    if (p.rfind("cdrom0:\\", 0) == 0) {
        p = p.substr(8);
    }
    std::replace(p.begin(), p.end(), '\\', '/');
    return p;
}

std::vector<Table> tables_native()
{
    std::map<const void*, std::string> banks;
    PC_VoiceBanks(
        [](const void* table, const char* path, void* ctx) {
            auto& m = *static_cast<std::map<const void*, std::string>*>(ctx);
            if (table && path) {
                m.emplace(table, host_disc_path(path));
            }
        },
        &banks);
    std::map<std::string, std::string> named = { { "bgmWavTbl", "VOICE/BGM.BIN" }, { "voiceFoodTbl", "VOICE/FOOD.BIN" }, { "voiceFoodTblE", "VOICE_E/FOOD_E.BIN" } };
    for (const auto& [name, index] : ev_voice_files()) {
        named[name] = host_disc_path(PC_VoiceFile(index, 0));
        named[name + "E"] = host_disc_path(PC_VoiceFile(index, 1));
    }
    std::vector<Table> out;
    for (const RegisteredTable& r : registered_tables_of_type("T:VOICE_DATA")) {
        std::string bank;
        auto b = banks.find(r.address);
        if (b != banks.end()) {
            bank = b->second;
        }
        else if (named.count(r.name)) {
            bank = named[r.name];
        }
        if (bank.empty() || !r.bytes) {
            continue;
        }
        bool ev = is_ev(r.name) || bank.find("/EVVOL") != std::string::npos;
        Table t { ev ? "voicetbl" : "seWavTbl", r.name, bank, {} };
        const int32_t* e = static_cast<const int32_t*>(r.address);
        for (size_t i = 0; i + 1 < r.bytes / 4; i += 2) {
            t.entries.push_back({ e[i], e[i + 1] });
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

// The lines' file names in each bank, as unpacking names them: bank -> ((offset, size) -> file).
std::map<std::string, std::map<std::pair<int32_t, int32_t>, std::string>> line_names(const std::vector<Table>& listing)
{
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
    return segments;
}

} // namespace

// voice.unpack: the voice banks into DIR/VOICE/ and DIR/VOICE_E/. The count of banks written.
int unpack_voice(const fs::path& out)
{
    ps2::status_set("Unpacking voice banks");
    ps2::HostAllocScope host_alloc;
    std::vector<Table> listing = tables_native();
    if (listing.empty()) {
        Bytes exe;
        Elf elf;
        std::string boot = ps2::cdvd_boot_file();
        if (boot.empty() || !read_disc("\\" + boot + ";1", &exe) || !elf.load(std::move(exe))) {
            ps2_log("[assets] VOICE: the disc's executable doesn't read");
            return 0;
        }
        Memory memory { elf, {} };
        read_disc("\\DATA\\GCMN.PRG;1", &memory.image);
        listing = tables(elf, memory);
    }
    auto segments = line_names(listing);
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

// A mod's edited voice lines (VOICE/<BANK>.BIN/<line>.wav, VOICE_E/...: 16-bit PCM at 48 kHz, the
// bank's channels): each appended past its bank's end (an extended copy, as edited cutscenes are)
// and every table entry playing that line pointed at it (the tables registered as unit "voice":
// tools/gen_voice_registry.py). The count of lines placed.
int patch_voice_with(const std::map<std::string, fs::path>& edited)
{
    ps2::HostAllocScope host_alloc;
    if (edited.empty()) {
        return 0;
    }
    std::vector<Table> listing = tables_native();
    if (listing.empty()) {
        Bytes exe;
        Elf elf;
        std::string boot = ps2::cdvd_boot_file();
        if (boot.empty() || !read_disc("\\" + boot + ";1", &exe) || !elf.load(std::move(exe))) {
            ps2_log("[mods] VOICE: the game's executable doesn't read: the edited voice lines are left out");
            return 0;
        }
        Memory memory { elf, {} };
        read_disc("\\DATA\\GCMN.PRG;1", &memory.image);
        listing = tables(elf, memory);
    }
    auto names = line_names(listing);
    // bank -> file -> (offset, size) of the line as the tables have it.
    std::map<std::string, std::map<std::string, std::pair<int32_t, int32_t>>> lines;
    for (const auto& [bank, seg] : names) {
        for (const auto& [os, file] : seg) {
            lines[bank][file] = os;
        }
    }
    std::map<std::pair<std::string, std::pair<int32_t, int32_t>>, std::pair<int32_t, int32_t>> moved; // (bank, old) -> new
    std::map<std::string, std::vector<std::pair<std::string, fs::path>>> by_bank;
    for (const auto& [rel, path] : edited) {
        size_t slash = rel.rfind('/');
        by_bank[rel.substr(0, slash)].push_back({ rel.substr(slash + 1), path });
    }
    int placed = 0;
    for (const auto& [bank, files] : by_bank) {
        uint32_t lsn = 0, size = 0;
        std::string disc = "\\" + bank + ";1";
        std::replace(disc.begin(), disc.end(), '/', '\\');
        auto known = lines.find(bank);
        if (!ps2::cdvd_find(disc.c_str(), &lsn, &size) || known == lines.end()) {
            ps2_log("[mods] %s: not a voice bank the game's tables locate: left out", bank.c_str());
            continue;
        }
        int channels = bank.find("BGM.BIN") != std::string::npos ? 2 : 1;
        auto tail = std::make_shared<ps2::CdvdTail>();
        size_t end = (size + 2047) / 2048 * 2048;
        for (const auto& [file, path] : files) {
            auto line = known->second.find(file);
            if (line == known->second.end()) {
                ps2_log("[mods] %s/%s: no such line", bank.c_str(), file.c_str());
                continue;
            }
            // The format chunk, then the data chunk (any chunks between skipped); only the headers are
            // read: the samples are read from the file in place when the game plays the line.
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            uint64_t wav_size = f ? static_cast<uint64_t>(f.tellg()) : 0;
            auto read_at = [&](uint64_t at, size_t n) {
                Bytes b(n);
                f.clear();
                if (!f.seekg(static_cast<std::streamoff>(at)) || !f.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(n))) {
                    b.clear();
                }
                return b;
            };
            uint64_t at = 12;
            int fmt_channels = 0, rate = 0, bits = 0;
            uint64_t data_at = 0, data_size = 0;
            Bytes riff = wav_size >= 12 ? read_at(0, 4) : Bytes();
            while (riff.size() == 4 && std::memcmp(riff.data(), "RIFF", 4) == 0 && at + 8 <= wav_size) {
                Bytes chunk = read_at(at, 8);
                if (chunk.size() != 8) {
                    break;
                }
                uint32_t n = u32(chunk, 4);
                if (std::memcmp(chunk.data(), "fmt ", 4) == 0 && at + 24 <= wav_size) {
                    Bytes fmt = read_at(at + 8, 16);
                    if (fmt.size() == 16) {
                        fmt_channels = fmt[2] | fmt[3] << 8;
                        rate = static_cast<int>(u32(fmt, 4));
                        bits = fmt[14] | fmt[15] << 8;
                    }
                }
                else if (std::memcmp(chunk.data(), "data", 4) == 0) {
                    data_at = at + 8;
                    data_size = std::min<uint64_t>(n, wav_size - data_at);
                    break;
                }
                at += 8 + uint64_t(n) + (n & 1);
            }
            if (!data_at || fmt_channels != channels || rate != 48000 || bits != 16) {
                ps2_log("[mods] %s/%s: not 16-bit PCM at 48000 Hz with %d channel(s): left out", bank.c_str(), file.c_str(), channels);
                continue;
            }
            int32_t offset = static_cast<int32_t>(end + tail->size());
            tail->add_file(path, data_at, data_size);
            tail->pad(0);
            moved[{ bank, line->second }] = { offset, static_cast<int32_t>(data_size) };
            placed++;
        }
        if (tail->size() != 0) {
            ps2::cdvd_overlay_extend(bank, lsn, size, std::shared_ptr<const ps2::CdvdTail>(tail));
        }
    }
    // Every table entry playing a moved line.
    int entries = 0;
    for (const Table& t : listing) {
        unsigned long bytes = 0;
        auto* table = static_cast<int32_t*>(registered_table("voice", t.name, &bytes));
        for (size_t i = 0; i < t.entries.size(); i++) {
            auto m = moved.find({ t.bank, t.entries[i] });
            if (m == moved.end()) {
                continue;
            }
            if (!table || (i + 1) * 8 > bytes) {
                ps2_log("[mods] voice table %s isn't registered: its line %zu stays the disc's", t.name.c_str(), i);
                continue;
            }
            table[i * 2] = m->second.first;
            table[i * 2 + 1] = m->second.second;
            entries++;
        }
    }
    ps2_log("[mods] %d edited voice line(s) placed, %d table entries pointed at them", placed, entries);
    return placed;
}

} // namespace assets
