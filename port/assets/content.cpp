// What the mods change, by how it matters to other players (docs/online.md: mods), and the content
// fingerprint online sessions compare.
//
// Players in a session must agree on everything the game shares or replays from its own data: the
// world (fields, dungeons, towns, gimmicks, the keywords' table), the story (event scripts,
// cutscenes), and every gameplay table the messages index into (enemies, items, skills, levels,
// shops, drops). A mod's file there is *shared*: it goes into the fingerprint. What each player
// only sees or hears is theirs to change: characters' and equipment's looks, effects (*visual*:
// a player's own character's reaches the others as a shared look, rebuilt and checked by each
// receiver, port/assets/looks.h), and the interface, voices,
// sound, movies and wording (*personal*). Anything the game doesn't read is ignored. A file the
// rules don't know counts as shared: a difference is refused rather than allowed by mistake.
#include "assets/ccs.h"
#include "assets/elf.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/zip.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

namespace fs = std::filesystem;

namespace assets {

namespace {

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// DATA.BIN's sections only ever looked at: characters (Kite's, the cast's), their equipment's
// models, effects.
const std::set<std::string> kVisualSections = { "pc", "spc", "equip", "effect" };
// ... and the interface's (the desktop, menus, the title page).
const std::set<std::string> kInterfaceSections = { "desktop", "menu", "toppage" };
// TEXT units that are only wording: what's said and shown, not what anything does.
const std::set<std::string> kWordingUnits = { "msgtbl", "evmsg", "strmsg", "menumsg", "mailtbl", "mailtblp", "bbsmsg", "bbsmsgp", "spcchat", "rtownnpc", "loaddisp" };
// Top-level files and folders the game reads (anything else in a mod is ignored).
const std::set<std::string> kSharedTop = { "data", "stream", "text", "modules", "slus_202.67", "system.cnf", "ioprp243.img", "outside.bin", "weapons.json" };
const std::set<std::string> kPersonalTop = { "voice", "voice_e", "pss", "textures", "ui", "font", "lang" }; // (textures: texture packs, port/ps2/tex_replace.cpp; font: the English sheets; lang: translations, port/ps2/loc_load.cpp;
                                                                                               // ui: UI mods' scripts, docs/ui-mods.md, the player's own interface)

struct Entry {
    std::string path; // lower case
    std::string hash;
};
struct ModContent {
    std::string name;
    std::vector<Entry> shared;
    bool visual = false;
};
std::mutex g_mutex;
std::vector<ModContent> g_mods; // the session's, in load order

std::vector<std::string> parts(const std::string& p)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= p.size()) {
        size_t slash = p.find('/', at);
        out.push_back(p.substr(at, slash == std::string::npos ? std::string::npos : slash - at));
        if (slash == std::string::npos) {
            break;
        }
        at = slash + 1;
    }
    return out;
}

void add(ModContent& m, const std::string& path, const std::string& hash)
{
    ModClass c = mod_class(path);
    if (c == ModClass::Shared) {
        m.shared.push_back({ lower(path), hash });
    }
    else if (c == ModClass::Visual) {
        m.visual = true;
    }
}

void finish(ModContent&& m)
{
    std::sort(m.shared.begin(), m.shared.end(), [](const Entry& a, const Entry& b) { return a.path < b.path; });
    std::lock_guard<std::mutex> lock(g_mutex);
    g_mods.push_back(std::move(m));
}

} // namespace

ModClass mod_class(const std::string& path_in)
{
    std::string path = lower(path_in);
    std::replace(path.begin(), path.end(), '\\', '/');
    std::vector<std::string> p = parts(path);
    if (p.empty() || p[0].empty() || p.back().empty()) {
        return ModClass::Ignored;
    }
    if (kPersonalTop.count(p[0])) {
        return ModClass::Personal;
    }
    if (!kSharedTop.count(p[0])) {
        return ModClass::Ignored; // (a readme, a preview picture: nothing the game reads)
    }
    if (p[0] == "text") {
        if (p.size() != 2 || p[1].size() < 6 || p[1].substr(p[1].size() - 5) != ".json") {
            return ModClass::Ignored;
        }
        return kWordingUnits.count(p[1].substr(0, p[1].size() - 5)) ? ModClass::Personal : ModClass::Shared;
    }
    if (p[0] == "data" && p.size() >= 3) {
        if (p[1] == "snddata") {
            return ModClass::Personal; // (sound banks)
        }
        // DATA/DATA.BIN/<section>/<member>/..., an unpacked member; DATA/<section>/<member>, a packed one
        const std::string& section = p[1] == "data.bin" && p.size() >= 4 ? p[2] : p[1];
        if (kVisualSections.count(section)) {
            return ModClass::Visual;
        }
        if (kInterfaceSections.count(section)) {
            return ModClass::Personal;
        }
    }
    return ModClass::Shared;
}

void content_add_folder(const std::string& name, const fs::path& folder)
{
    ps2::HostAllocScope host_alloc;
    ModContent m;
    m.name = name;
    std::error_code ec;
    // The shared files' hashes from the last launch, by path, size and time (each was read whole
    // and hashed at every start, offline too: seconds for a mod with large shared files). In the
    // mods' cache: "path\tsize\ttime\tsha1" lines.
    std::string folder_text = folder.u8string();
    std::string cache_name = "content-" + sha1_hex(reinterpret_cast<const uint8_t*>(folder_text.data()), folder_text.size()).substr(0, 16) + ".tsv";
    struct Known { uint64_t size; long long time; std::string hash; };
    std::map<std::string, Known> known;
    if (auto cached = cache_get(cache_name)) {
        std::string text(cached->begin(), cached->end());
        size_t at = 0;
        while (at < text.size()) {
            size_t end = text.find('\n', at);
            std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
            at = end == std::string::npos ? text.size() : end + 1;
            size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1), t3 = t2 == std::string::npos ? t2 : line.find('\t', t2 + 1);
            if (t3 == std::string::npos) {
                continue;
            }
            known[line.substr(0, t1)] = { std::strtoull(line.c_str() + t1 + 1, nullptr, 10), std::strtoll(line.c_str() + t2 + 1, nullptr, 10), line.substr(t3 + 1) };
        }
    }
    std::string lines;
    size_t reused = 0, hashed = 0;
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_directory(ec) && it->path().filename() == ".cache") {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) {
            continue;
        }
        std::string rel = it->path().lexically_relative(folder).generic_u8string();
        if (mod_class(rel) != ModClass::Shared) {
            add(m, rel, std::string());
            continue;
        }
        // (only what's shared is read: a look mod costs nothing here)
        uint64_t size = it->file_size(ec);
        long long time = static_cast<long long>(it->last_write_time(ec).time_since_epoch().count());
        auto k = known.find(rel);
        std::string hash;
        if (k != known.end() && k->second.size == size && k->second.time == time && !k->second.hash.empty()) {
            hash = k->second.hash;
            reused++;
        }
        else {
            std::ifstream f(it->path(), std::ios::binary);
            std::vector<uint8_t> bytes(static_cast<size_t>(size));
            if (!f.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
                bytes.resize(static_cast<size_t>(f.gcount()));
            }
            hash = sha1_hex(bytes.data(), bytes.size());
            hashed++;
        }
        lines += rel + '\t' + std::to_string(size) + '\t' + std::to_string(time) + '\t' + hash + '\n';
        add(m, rel, hash);
    }
    if (hashed || reused != known.size()) {
        cache_put(cache_name, std::vector<uint8_t>(lines.begin(), lines.end()));
    }
    else {
        cache_mark_used(cache_name);
    }
    if (hashed) {
        ps2_log("[mods] %s: %zu shared files hashed, %zu unchanged since the last launch", name.c_str(), hashed, reused);
    }
    finish(std::move(m));
}

void content_add_zip(const std::string& name, const ps2::ZipReader& zip)
{
    ps2::HostAllocScope host_alloc;
    ModContent m;
    m.name = name;
    for (const ps2::ZipReader::Entry& e : zip.entries()) {
        char hash[32];
        std::snprintf(hash, sizeof hash, "crc%08x:%llu", e.crc, static_cast<unsigned long long>(e.size));
        add(m, e.name, hash);
    }
    finish(std::move(m));
}

void content_add_opaque(const std::string& name, const std::string& token)
{
    ModContent m;
    m.name = name;
    m.shared.push_back({ "(opaque)", token });
    finish(std::move(m));
}

void content_reset()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_mods.clear();
}

namespace {
ContentId id_of(const std::vector<ModContent>& mods)
{
    ContentId id;
    // The base: the disc it was built from (the same disc: the same data) and its layout.
    std::string all = "imoq-content 1\nbase\t" + ps2::cdvd_boot_file() + "\t" + std::to_string(kBaseFormat) + "\n";
    for (const ModContent& m : mods) {
        if (!m.shared.empty()) {
            id.shared_mods.push_back(m.name);
            all += "mod\n"; // (a mod's files, in load order: which one wins a path matters)
            for (const Entry& e : m.shared) {
                all += e.path + "\t" + e.hash + "\n";
            }
        }
        if (m.visual) {
            id.visual_mods.push_back(m.name);
        }
    }
    id.fingerprint = sha1_hex(reinterpret_cast<const uint8_t*>(all.data()), all.size());
    return id;
}
} // namespace

ContentId content_id()
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    return id_of(g_mods);
}

std::string content_id_with(const std::vector<fs::path>& folders)
{
    ps2::HostAllocScope host_alloc;
    std::vector<ModContent> mods;
    for (const fs::path& folder : folders) {
        ModContent m;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const std::string rel = it->path().lexically_relative(folder).generic_u8string();
            if (!it->is_regular_file(ec) || mod_class(rel) != ModClass::Shared) {
                continue;
            }
            std::ifstream f(it->path(), std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            add(m, rel, sha1_hex(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()));
        }
        std::sort(m.shared.begin(), m.shared.end(), [](const Entry& a, const Entry& b) { return a.path < b.path; });
        mods.push_back(std::move(m));
    }
    return id_of(mods).fingerprint;
}

} // namespace assets
