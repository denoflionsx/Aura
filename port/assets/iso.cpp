// See iso.h.
#include "assets/iso.h"
#include "assets/ccs.h"
#include "assets/language_text.h"
#include "ps2/ps2_log.h"

#include "ps2/zip.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace assets {

namespace {

constexpr uint32_t kSector = 2048;

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

std::string upper(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace

bool IsoImage::open(const std::string& path)
{
    m_path = path;
    m_file.reset(ps2::open_file(std::filesystem::u8path(path), "rb")); // (the path is UTF-8)
    m_root_lsn = 0;
    if (!m_file) {
        return false;
    }
    try {
        std::vector<uint8_t> pvd = read(16, kSector);
        if (pvd[0] != 1 || std::string(reinterpret_cast<const char*>(&pvd[1]), 5) != "CD001") {
            return false;
        }
        m_root_lsn = le32(&pvd[156 + 2]);
        m_root_size = le32(&pvd[156 + 10]);
    }
    catch (const std::exception&) {
        return false;
    }
    return m_root_lsn != 0;
}

std::vector<uint8_t> IsoImage::read(uint32_t lsn, uint32_t size)
{
    std::vector<uint8_t> b(size);
    const long long at = static_cast<long long>(lsn) * kSector;
#ifdef _WIN32
    const bool sought = m_file && _fseeki64(m_file.get(), at, SEEK_SET) == 0;
#else
    const bool sought = m_file && fseeko(m_file.get(), static_cast<off_t>(at), SEEK_SET) == 0;
#endif
    if (size && (!sought || std::fread(b.data(), 1, size, m_file.get()) != size)) {
        throw std::runtime_error("the disc image " + m_path + " doesn't read");
    }
    return b;
}

bool IsoImage::find_in(uint32_t dir_lsn, uint32_t dir_size, const std::string& name, uint32_t* lsn, uint32_t* size, bool* is_dir)
{
    std::vector<uint8_t> d = read(dir_lsn, (dir_size + kSector - 1) / kSector * kSector);
    for (size_t at = 0; at < dir_size;) {
        uint8_t len = d[at];
        if (!len) { // (records don't cross sectors: the rest of this one is padding)
            at = (at / kSector + 1) * kSector;
            continue;
        }
        uint8_t name_len = d[at + 32];
        std::string n(reinterpret_cast<const char*>(&d[at + 33]), name_len);
        size_t semi = n.find(';');
        if (semi != std::string::npos) {
            n.resize(semi);
        }
        if (upper(n) == name) {
            *lsn = le32(&d[at + 2]);
            *size = le32(&d[at + 10]);
            *is_dir = (d[at + 25] & 2) != 0;
            return true;
        }
        at += len;
    }
    return false;
}

bool IsoImage::find(const std::string& path, uint32_t* lsn, uint32_t* size)
{
    uint32_t l = m_root_lsn, s = m_root_size;
    bool dir = true;
    std::string p = upper(path);
    std::replace(p.begin(), p.end(), '\\', '/');
    size_t start = 0;
    while (start < p.size()) {
        size_t slash = p.find('/', start);
        std::string part = p.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        start = slash == std::string::npos ? p.size() : slash + 1;
        if (part.empty()) {
            continue;
        }
        if (!dir || !find_in(l, s, part, &l, &s, &dir)) {
            return false;
        }
    }
    if (dir) {
        return false;
    }
    *lsn = l;
    *size = s;
    return true;
}

std::vector<uint8_t> IsoImage::read_file(const std::string& path)
{
    uint32_t lsn, size;
    if (!find(path, &lsn, &size)) {
        throw std::runtime_error(path + " isn't on " + m_path);
    }
    return read(lsn, size);
}

std::string IsoImage::boot_file()
{
    try {
        std::vector<uint8_t> cnf = read_file("SYSTEM.CNF");
        std::string text(cnf.begin(), cnf.end());
        size_t at = text.find("BOOT2");
        if (at == std::string::npos) {
            return std::string();
        }
        size_t colon = text.find(":\\", at);
        size_t semi = text.find(';', at);
        if (colon == std::string::npos || semi == std::string::npos || semi < colon) {
            return std::string();
        }
        return text.substr(colon + 2, semi - colon - 2);
    }
    catch (const std::exception&) {
        return std::string();
    }
}

namespace {

struct Region {
    const char* name;
    const char* boot[4];
    uint32_t stream_table[4];
};

constexpr Region regions[] = {
    { "us", { "SLUS_202.67", "SLUS_205.62", "SLUS_205.63", "SLUS_205.64" }, {} },
    { "pal", { "SLES_522.37", "SLES_524.67", "SLES_524.69", "SLES_524.68" }, { 0x108E80, 0x1132C0, 0x11B490, 0x122F10 } },
    { "kr", { "SLKA_250.80", "SLKA_251.38", "SLKA_251.45", "SLKA_251.74" }, { 0x204F40, 0x20E540, 0x216450, 0x21E1E0 } },
    { "jp", { "SLPS_251.21", "SLPS_251.43", "SLPS_251.58", "SLPS_252.02" }, { 0, 0, 0, 0x241710 } },
};

std::pair<size_t, int> identify(const std::string& boot)
{
    for (size_t index = 0; index < std::size(regions); index++) {
        for (int volume = 0; volume < 4; volume++) {
            if (boot == regions[index].boot[volume]) {
                return { index, volume + 1 };
            }
        }
    }
    if (boot.size() == 8 && boot.compare(0, 6, "HACK.0") == 0 && boot[6] >= '1' && boot[6] <= '4' && boot[7] == 'E') {
        return { 1, boot[6] - '0' };
    }
    return { 0, 0 };
}

// As in IMOQ_Decomp/tools/repack_assets.py, take each stream's table from the volume supplying its bank.
// The port keeps its own names and pointers. Save the other four words per row, including the terminators.
void stream_tables(IsoImage discs[4], const Region& region, const std::filesystem::path& path)
{
    const std::string name = region.name;
    std::vector<uint8_t> programs[4];
    for (int i = 0; i < 4; i++) {
        if (region.stream_table[i]) {
            programs[i] = discs[i].read_file(name == "pal" ? "HACK.0" + std::to_string(i + 1) + "E" : region.boot[i]);
        }
    }
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    for (unsigned code = 0; code < 140; code++) {
        int game = code < 21 ? 0 : code < 50 ? 1 : code < 75 ? 2 : 3;
        if (name == "jp" || code == 19 || code == 47 || (name == "kr" && (code <= 2 || (code >= 21 && code <= 23) || (code >= 50 && code <= 52)))) {
            game = 3;
        }
        const auto& data = programs[game];
        size_t at = region.stream_table[game] + code * 4;
        if (at + 4 > data.size()) {
            throw std::runtime_error("Truncated stream pointer table");
        }
        at = le32(&data[at]) - 0xFFF00u;
        // The gate hack table is followed by four child tables.
        for (int tables = code == 113 ? 5 : 1; tables; --tables) {
            for (int row = 0;; row++) {
                if (at > data.size() || data.size() - at < 20 || row >= 64) {
                    throw std::runtime_error("Invalid stream table");
                }
                const bool end = !le32(&data[at]);
                out.write(reinterpret_cast<const char*>(&data[at + 4]), 16);
                at += 20;
                if (end) {
                    break;
                }
            }
            at = (at + 15) & ~size_t(15);
        }
    }
    out.close();
    if (!out) {
        throw std::runtime_error("Could not write the stream tables");
    }
}

} // namespace

int volume_of_boot_file(const std::string& boot)
{
    return identify(boot).second;
}

std::string region_of_boot_file(const std::string& boot)
{
    const auto [index, volume] = identify(boot);
    return volume ? regions[index].name : "";
}

std::vector<std::string> disc_set(const std::vector<std::string>& isos)
{
    std::array<std::array<std::string, 4>, std::size(regions)> sets;
    for (const std::string& path : isos) {
        IsoImage iso;
        if (iso.open(path)) {
            const auto [index, volume] = identify(iso.boot_file());
            if (volume) {
                sets[index][volume - 1] = path;
            }
        }
    }
    auto count = [](const auto& set) { return std::count_if(set.begin(), set.end(), [](const auto& path) { return !path.empty(); }); };
    const auto& best = *std::max_element(sets.begin(), sets.end(), [&](const auto& a, const auto& b) { return count(a) < count(b); });
    return { best.begin(), best.end() };
}

bool collect_volumes(const std::vector<std::string>& paths, const std::filesystem::path& tree, std::vector<BaseExtra>* extras, std::string* why)
{
    std::array<IsoImage, 4> discs;
    const Region* region = nullptr;
    for (int i = 0; i < 4; i++) {
        if (i >= static_cast<int>(paths.size()) || !discs[i].open(paths[i])) {
            *why = "Each volume needs a readable disc image.";
            return false;
        }
        const auto [index, volume] = identify(discs[i].boot_file());
        if (i == 0) {
            region = &regions[index];
        }
        if (volume != i + 1 || region != &regions[index]) {
            *why = "Choose all four volumes from one region (US, PAL, JP or KR).";
            return false;
        }
    }
    const std::string name = region->name;
    ps2_log("[assets] building the base from the %s discs", region->name);
    auto take = [&](int volume, const std::string& path, const std::string& target = "") {
        BaseExtra entry;
        entry.iso = paths[volume - 1];
        entry.path = target.empty() ? path : target;
        std::string source = path;
        if (name == "pal" || (name == "kr" && volume > 1)) {
            if (path.rfind("VOICE/", 0) == 0) {
                source.replace(0, 5, "VOICE1J");
            }
            else if (path.rfind("VOICE_E/", 0) == 0) {
                source.replace(0, 7, "VOICE1E");
            }
        }
        if (!discs[volume - 1].find(source, &entry.lsn, &entry.size)) {
            throw std::runtime_error(path + " is missing from volume " + std::to_string(volume));
        }
        extras->push_back(entry);
    };
    auto built = [&](const std::string& path) {
        BaseExtra entry;
        entry.path = path;
        entry.host_file = tree / path;
        extras->push_back(entry);
    };
    try {
        for (int volume = 1; volume <= 3; volume++) {
            const std::string number = std::to_string(volume);
            take(volume, volume == 1 ? "PSS/OPENING.PSS" : "PSS/OPENING" + number + ".PSS");
            take(volume, "VOICE/EVVOL" + number + ".BIN");
            take(volume, name == "jp" ? "VOICE/EVVOL" + number + "P.BIN" : "VOICE_E/EVVOL" + number + "_E.BIN");
        }
        const int boss = name == "pal" ? 2 : 3;
        take(boss, "VOICE/BOSSTALK.BIN");
        if (name != "jp") {
            take(boss, "VOICE_E/BSTALK_E.BIN");
            take(boss, "VOICE_E/MIAE.BIN");
        }
        if (name == "us") {
            take(3, "STREAM/STR3E.BIN");
            if (build_jp_banks(discs[3], discs[0], discs[1], tree) <= 0) {
                *why = "The Japanese Vol. 1/2 cutscene voices couldn't be built (imoq.log says why).";
                return false;
            }
            built("STREAM/STR1.BIN");
            built("STREAM/STR2.BIN");
            built("STREAM/STRJP.TBL");
        }
        else {
            take(4, "STREAM/STRCMN.BIN", "STREAM/STRCMNE.BIN");
            take(4, "STREAM/STRSUB.BIN", "STREAM/STRSUBE.BIN");
            for (int volume = 1; volume <= 4; volume++) {
                const std::string bank = "STREAM/STR" + std::to_string(volume);
                const char* suffix = name == "jp" ? ".BIN" : name == "kr" && volume == 1 ? "E.BIN" : "USJP.BIN";
                take(name == "jp" ? 4 : volume, bank + suffix, bank + "E.BIN");
            }
            if (name == "kr") {
                take(4, "STREAM/STRKR.BIN");
            }
            stream_tables(discs.data(), *region, tree / "STREAM/REGION.TBL");
            built("STREAM/REGION.TBL");
            for (const auto& [language, text] : Extract_Language_Text(name, discs)) {
                const std::string path = "LANG/" + language + "/retail.json";
                std::filesystem::create_directories((tree / path).parent_path());
                std::ofstream output(tree / path, std::ios::binary);
                output << text;
                output.close();
                if (!output) {
                    throw std::runtime_error("Could not write " + path);
                }
                built(path);
            }
            if (name == "pal" || name == "kr") {
                // A second common bank precedes the US-layout SNDDATA in PAL and KR.
                take(4, "DATA/SNDDATA.BIN");
                BaseExtra& sound = extras->back();
                constexpr uint32_t prefix = 1269760;
                if (sound.size != prefix + 41750528) {
                    throw std::runtime_error("Unexpected SNDDATA.BIN layout");
                }
                sound.lsn += prefix / kSector;
                sound.size -= prefix;
            }
        }
    }
    catch (const std::exception& error) {
        *why = error.what();
        return false;
    }
    return true;
}

} // namespace assets
