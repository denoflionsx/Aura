// See iso.h.
#include "assets/iso.h"

#include <algorithm>
#include <cctype>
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
#ifdef _WIN32
    m_file.reset(_wfopen(std::filesystem::u8path(path).c_str(), L"rb")); // (the path is UTF-8)
#else
    m_file.reset(std::fopen(path.c_str(), "rb"));
#endif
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

int volume_of_boot_file(const std::string& boot)
{
    if (boot == "SLUS_202.67") {
        return 1;
    }
    if (boot == "SLUS_205.62") {
        return 2;
    }
    if (boot == "SLUS_205.63") {
        return 3;
    }
    if (boot == "SLUS_205.64") {
        return 4;
    }
    return 0;
}

} // namespace assets

#include "assets/ccs.h"
#include "ps2/ps2_log.h"

namespace assets {

bool collect_volumes(const std::vector<std::string>& isos, const std::filesystem::path& tree, std::string* quarantine, std::vector<BaseExtra>* extras, std::string* why)
{
    static const char* const kNames[5] = { "", ".hack//INFECTION", ".hack//MUTATION", ".hack//OUTBREAK", ".hack//QUARANTINE" };
    std::string path[5];
    for (const std::string& p : isos) {
        IsoImage iso;
        if (!iso.open(p)) {
            ps2_log("[assets] %s isn't a disc image", p.c_str());
            continue;
        }
        int v = volume_of_boot_file(iso.boot_file());
        if (v) {
            path[v] = p;
            ps2_log("[assets] %s: %s", kNames[v], p.c_str());
        }
        else {
            ps2_log("[assets] %s isn't one of the four volumes (US)", p.c_str());
        }
    }
    std::string missing;
    for (int v = 1; v <= 4; v++) {
        if (path[v].empty()) {
            missing += std::string(missing.empty() ? "" : ", ") + kNames[v];
        }
    }
    if (!missing.empty()) {
        *why = "The game data needs all four volumes' disc images (US). Missing: " + missing + ".";
        return false;
    }
    *quarantine = path[4];
    struct Take {
        int volume;
        const char* path;
    };
    static const Take kTake[] = {
        { 1, "PSS/OPENING.PSS" },   { 1, "VOICE/EVVOL1.BIN" },  { 1, "VOICE_E/EVVOL1_E.BIN" },
        { 2, "PSS/OPENING2.PSS" },  { 2, "VOICE/EVVOL2.BIN" },  { 2, "VOICE_E/EVVOL2_E.BIN" },
        { 3, "PSS/OPENING3.PSS" },  { 3, "VOICE/EVVOL3.BIN" },  { 3, "VOICE_E/EVVOL3_E.BIN" },
        { 3, "VOICE/BOSSTALK.BIN" }, { 3, "VOICE_E/BSTALK_E.BIN" }, { 3, "VOICE_E/MIAE.BIN" },
        { 3, "STREAM/STR3E.BIN" }, // (Outbreak's is dual audio)
    };
    for (const Take& t : kTake) {
        IsoImage iso;
        uint32_t lsn, size;
        if (!iso.open(path[t.volume]) || !iso.find(t.path, &lsn, &size)) {
            *why = std::string(t.path) + " isn't on " + kNames[t.volume] + "'s disc image.";
            return false;
        }
        BaseExtra e;
        e.path = t.path;
        e.iso = path[t.volume];
        e.lsn = lsn;
        e.size = size;
        extras->push_back(e);
    }
    IsoImage q, inf, mut;
    q.open(path[4]);
    inf.open(path[1]);
    mut.open(path[2]);
    if (build_jp_banks(q, inf, mut, tree) <= 0) {
        *why = "The Japanese Vol. 1/2 cutscene voices couldn't be built (imoq.log says why).";
        return false;
    }
    for (const char* f : { "STREAM/STR1.BIN", "STREAM/STR2.BIN", "STREAM/STRJP.TBL" }) {
        BaseExtra e;
        e.path = f;
        e.host_file = tree / f;
        extras->push_back(e);
    }
    return true;
}

} // namespace assets
