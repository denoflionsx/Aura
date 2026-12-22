// Mods over the base archive (docs/modernization.md, packaging): mods/<name>/ folders and
// mods/<name>.zip archives, in the order mods/load_order.txt gives (a line per mod, later lines
// over earlier; "-name" leaves one out; mods it doesn't list come after, by name). A folder is an
// unpacked tree's layout holding only what the mod changes, every file of it an edit: files by disc
// path, DATA/DATA.BIN/<category>/<name>/ members (Blender's edits imported), TEXT/<unit>.json,
// STREAM/<file>/<member>/ and DATA/SNDDATA/<bank>/. An archive of packed files (DATA/<category>/
// <name>, STREAM/STR1.BIN, ...) is mounted as it is; one holding a folder's layout is unpacked once
// into the cache and read as a folder.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"
#include "include/pc_exec_assets.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/zip.h"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>

namespace fs = std::filesystem;

namespace assets {

namespace {

struct Edits {
    std::map<std::string, fs::path> text, streams, banks, fonts, voice;
};

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// A folder's edits of the tables and banks the patchers write (later folders' replace earlier).
void folder_edits(const fs::path& dir, Edits* edits)
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir / "TEXT", ec)) {
        if (e.path().extension() == ".json") {
            edits->text[e.path().stem().u8string()] = e.path();
        }
    }
    for (const auto& file : fs::directory_iterator(dir / "STREAM", ec)) {
        if (!file.is_directory(ec)) {
            continue;
        }
        for (const auto& m : fs::directory_iterator(file.path(), ec)) {
            std::string name = m.path().filename().u8string();
            if (m.is_directory(ec) && fs::exists(m.path() / "ccs.json", ec)) {
                edits->streams[file.path().filename().u8string() + "/" + name] = m.path();
            }
            else if (!m.is_directory(ec) && name.size() > 4 && lower(name.substr(name.size() - 4)) == ".bin") {
                edits->streams[file.path().filename().u8string() + "/" + name.substr(0, name.size() - 4)] = m.path().parent_path() / fs::u8path(name.substr(0, name.size() - 4));
            }
        }
    }
    for (const char* folder : { "VOICE", "VOICE_E" }) {
        for (const auto& bank : fs::directory_iterator(dir / folder, ec)) {
            if (!bank.is_directory(ec)) {
                continue;
            }
            for (const auto& line : fs::directory_iterator(bank.path(), ec)) {
                if (lower(line.path().extension().u8string()) == ".wav") {
                    edits->voice[std::string(folder) + "/" + bank.path().filename().u8string() + "/" + line.path().filename().u8string()] = line.path();
                }
            }
        }
    }
    for (const char* f : { "ef12x20.png", "ef8x16.png", "spacing.json" }) {
        if (fs::is_regular_file(dir / "FONT" / f, ec)) {
            edits->fonts[f] = dir / "FONT" / f;
        }
    }
    for (const auto& b : fs::directory_iterator(dir / "DATA" / "SNDDATA", ec)) {
        if (b.is_directory(ec) && fs::exists(b.path() / "bank.json", ec)) {
            edits->banks[b.path().filename().u8string()] = b.path();
        }
    }
}

// What a mod's own folder has in it: the disc's files and folders, and the port's.
const std::set<std::string> TOP = { "data", "stream", "text", "pss", "voice", "voice_e", "modules", "slus_202.67", "system.cnf", "textures", "ui", "lang", "font" };

// Whether an archive holds a folder's layout (editable files) rather than packed ones.
bool editable_archive(const ps2::ZipReader& zip, std::string* prefix)
{
    // One folder holding everything (a mod folder zipped as itself): its contents are the mod.
    std::string first;
    bool common = true;
    for (const auto& e : zip.entries()) {
        std::string top = e.name.substr(0, e.name.find('/'));
        if (first.empty()) {
            first = top;
        }
        common &= top == first && e.name.find('/') != std::string::npos;
    }
    *prefix = common && !TOP.count(lower(first)) ? first + "/" : "";
    for (const auto& e : zip.entries()) {
        std::string n = lower(e.name.substr(prefix->size()));
        size_t slashes = static_cast<size_t>(std::count(n.begin(), n.end(), '/'));
        if (n.rfind("data/data.bin/", 0) == 0 || n.rfind("text/", 0) == 0 || n.rfind("data/snddata/", 0) == 0 || n.rfind("ui/", 0) == 0 || n.rfind("lang/", 0) == 0 || n.rfind("font/", 0) == 0 || n == "weapons.json" || (n.rfind("stream/", 0) == 0 && slashes >= 3)) {
            return true;
        }
    }
    return !prefix->empty();
}

// An editable archive unpacked into the cache (once per archive version): the folder.
fs::path unzipped(const fs::path& archive, const fs::path& cache, const ps2::ZipReader& zip_in, const std::string& prefix)
{
    std::string key = cache_key("unzip:" + archive.u8string(), archive).substr(0, 16);
    std::string name = "mod-" + archive.stem().u8string() + "-" + key;
    fs::path dir = cache / fs::u8path(name);
    cache_mark_used(name);
    std::error_code ec;
    if (fs::exists(dir / ".complete", ec)) {
        return dir;
    }
    // Unpacked aside and renamed into place whole: a launch closed (or a disk filled) partway leaves
    // nothing that looks complete.
    fs::path final_dir = dir;
    dir = cache / fs::u8path(name + ".tmp");
    fs::remove_all(dir, ec);
    fs::remove_all(final_dir, ec);
    ps2::ZipReader& zip = const_cast<ps2::ZipReader&>(zip_in);
    for (const auto& e : zip.entries()) { // (every name checked before anything is written)
        if (e.name.size() > prefix.size()) {
            safe_relative(e.name.substr(prefix.size()));
        }
    }
    size_t i = 0;
    for (const auto& e : zip.entries()) {
        ps2::status_progress("Unpacking " + archive.filename().u8string(), ++i, zip.entries().size(), e.name);
        if (e.name.size() <= prefix.size() || e.name.back() == '/') {
            continue;
        }
        fs::path to = dir / safe_relative(e.name.substr(prefix.size())); // (throws for a name that could leave the folder: the mod is left out)
        std::vector<uint8_t> bytes;
        if (!zip.extract(e, &bytes)) {
            throw std::runtime_error(e.name + " doesn't extract");
        }
        fs::create_directories(to.parent_path(), ec);
        std::ofstream f(to, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.close();
        if (!f) {
            fs::remove_all(dir, ec);
            throw std::runtime_error(to.u8string() + " can't be written (disk full, or the path too long?)");
        }
    }
    {
        std::ofstream done(dir / ".complete");
        done << archive.u8string() << '\n';
        done.close();
        if (!done) {
            fs::remove_all(dir, ec);
            throw std::runtime_error("the unpacked copy can't be finished");
        }
    }
    fs::rename(dir, final_dir, ec);
    if (ec) {
        fs::remove_all(dir, ec);
        throw std::runtime_error("the unpacked copy can't be put in place (" + ec.message() + ")");
    }
    return final_dir;
}

// The mods in load order.
// Every mod in the folder, in load order, with whether it's on (load_order.txt: listed ones in its
// order, "-name" off; unlisted ones after, by name, on). Writes the file listing them when missing.
std::mutex g_order_mutex; // (start-up and the Mods window both read, and may write, load_order.txt)

// A load_order.txt line for a mod: "-" before one that's off, "+" before an on one whose name
// starts with '-', '#' or '+' (so it reads back as itself).
std::string order_line(const std::string& name, bool on)
{
    if (!on) {
        return "-" + name;
    }
    return !name.empty() && (name[0] == '-' || name[0] == '#' || name[0] == '+') ? "+" + name : name;
}

bool write_order(const fs::path& list_in, const std::vector<std::pair<std::string, bool>>& mods)
{
    // (a link is written through: the web build keeps the list with the saves, docs/web.md)
    fs::path list = list_in;
    std::error_code link_ec;
    if (fs::is_symlink(list, link_ec)) {
        fs::path to = fs::read_symlink(list, link_ec);
        if (!link_ec) {
            list = to.is_absolute() ? to : list.parent_path() / to;
        }
    }
    fs::path tmp = list;
    tmp += ".tmp";
    {
        std::ofstream out(tmp);
        out << "# The mods, one per line (a folder or a .zip in this folder); later lines are loaded over earlier ones.\n"
               "# Start a line with - to leave that mod out (and with + for a mod whose name starts with -, # or +).\n"
               "# Mods not listed load after these, by name.\n";
        for (const auto& [name, on] : mods) {
            out << order_line(name, on) << '\n';
        }
        out.close();
        if (!out) {
            return false;
        }
    }
    std::error_code ec;
    fs::rename(tmp, list, ec);
    return !ec;
}

std::vector<std::pair<fs::path, bool>> ordered_mods(const fs::path& mods)
{
    std::lock_guard<std::mutex> lock(g_order_mutex);
    std::error_code ec;
    std::map<std::string, fs::path> found; // lower-case name -> path
    for (const auto& e : fs::directory_iterator(mods, ec)) {
        std::string name = e.path().filename().u8string();
        if (name.empty() || name[0] == '.') {
            continue;
        }
        if (e.is_directory(ec) || lower(e.path().extension().u8string()) == ".zip") {
            found[lower(name)] = e.path();
        }
    }
    std::vector<std::pair<fs::path, bool>> order;
    std::set<std::string> placed;
    fs::path list = mods / "load_order.txt";
    std::ifstream in(list);
    if (!in && !found.empty()) {
        std::vector<std::pair<std::string, bool>> all;
        for (const auto& [k, p] : found) {
            all.push_back({ p.filename().u8string(), true });
        }
        write_order(list, all);
    }
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line[start] == '#') {
            continue;
        }
        line = line.substr(start);
        bool off = line[0] == '-';
        bool plus = line[0] == '+';
        std::string name = lower(off || plus ? line.substr(1) : line);
        auto it = found.find(name);
        if (it == found.end()) {
            if (!off) {
                ps2_log("[mods] load_order.txt names %s, which isn't in %s", line.c_str(), mods.u8string().c_str());
            }
            placed.insert(name);
            continue;
        }
        if (placed.insert(name).second) {
            order.push_back({ it->second, !off });
        }
    }
    for (const auto& [k, p] : found) {
        if (!placed.count(k)) {
            order.push_back({ p, true });
        }
    }
    return order;
}

// The mods to load, in order.
std::vector<fs::path> load_order(const fs::path& mods)
{
    std::vector<fs::path> out;
    for (const auto& [p, on] : ordered_mods(mods)) {
        if (on) {
            out.push_back(p);
        }
    }
    return out;
}

Json read_json_file(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    return parse(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
}

// streams.json or SNDDATA.json for mods' edits: the asset overlay's when it has one, else made from
// the mounted game data (once per base) into the cache.
// What the indexes are made from as the layers give them (a mod may replace one): taken before any
// patching extends those files.
std::string manifest_sources(const std::string& base_id)
{
    std::string id = base_id;
    for (const char* f : { "\\STREAM\\STR1.BIN;1", "\\STREAM\\STR1E.BIN;1", "\\STREAM\\STRCMN.BIN;1", "\\STREAM\\STRCMNE.BIN;1", "\\DATA\\SNDDATA.BIN;1" }) {
        id += "|" + ps2::cdvd_source(f);
    }
    id += "|" + ps2::cdvd_source(("\\" + ps2::cdvd_boot_file() + ";1").c_str());
    return id + "|2"; // (2: a STREAM file's members sharing a name are told apart by index)
}

std::optional<Json> manifest(const char* which, const fs::path& assets_dir, const fs::path& cache, const std::string& sources)
{
    bool streams = std::string(which) == "streams";
    fs::path rel = streams ? fs::path("STREAM") / "streams.json" : fs::path("DATA") / "SNDDATA" / "SNDDATA.json";
    std::error_code ec;
    if (!assets_dir.empty() && fs::exists(assets_dir / rel, ec)) {
        return read_json_file(assets_dir / rel);
    }
    const std::string& id = sources;
    std::string name = "manifests-" + sha1_hex(reinterpret_cast<const uint8_t*>(id.data()), id.size()).substr(0, 16);
    cache_mark_used(name);
    fs::path dir = cache / name;
    if (!fs::exists(dir / rel, ec)) {
        ps2::status_set(streams ? "Indexing the cutscenes (once)" : "Indexing the sound banks (once)");
        if (streams) {
            unpack_stream(dir, false);
        }
        else {
            unpack_sound(dir, false);
        }
    }
    if (!fs::exists(dir / rel, ec)) {
        return std::nullopt;
    }
    return read_json_file(dir / rel);
}

} // namespace

namespace {
Edits g_edits;
fs::path g_mods;
std::vector<std::string> g_loaded; // (the mods this session mounted, in order; g_loaded_mutex)
std::vector<fs::path> g_folders;  // (their folders, archives' unpacked copies; g_loaded_mutex)
std::vector<std::string> g_folder_names; // (... and each one's name in mods/)
std::mutex g_loaded_mutex;         // (the overlay's Mods window reads it while start-up mounts them)
void loaded_add(const std::string& name)
{
    std::lock_guard<std::mutex> lock(g_loaded_mutex);
    g_loaded.push_back(name);
}
} // namespace

namespace {
bool mount_folder(const fs::path& folder, const std::string& name, Edits* edits)
{
    if (!ps2::cdvd_add_mod_folder(folder)) {
        return false;
    }
    folder_edits(folder, edits);
    ps2_log("[mods] %s", name.c_str());
    loaded_add(name);
    content_add_folder(name, folder);
    std::lock_guard<std::mutex> lock(g_loaded_mutex);
    g_folders.push_back(folder);
    g_folder_names.push_back(name);
    return true;
}

// Whether a mod has files players must share, which a server's mods take the place of.
bool must_match(const fs::path& folder)
{
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->path().filename() == ".cache") {
            it.disable_recursion_pending();
        }
        else if (it->is_regular_file(ec) && mod_class(it->path().lexically_relative(folder).generic_u8string()) == ModClass::Shared) {
            return true;
        }
    }
    return false;
}

bool must_match(const ps2::ZipReader& zip)
{
    return std::any_of(zip.entries().begin(), zip.entries().end(), [](const auto& e) { return mod_class(e.name) == ModClass::Shared; });
}

void left_out(const fs::path& mod)
{
    ps2_log("[mods] %s: left out while playing with the server's mods", mod.filename().u8string().c_str());
}
} // namespace

int mods_mount(const fs::path& mods, const ServerMods& server, bool own)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    g_edits = {};
    g_mods = mods;
    content_reset();
    {
        std::lock_guard<std::mutex> lock(g_loaded_mutex);
        g_loaded.clear();
        g_folders.clear();
        g_folder_names.clear();
    }
    if (!fs::is_directory(mods, ec)) {
        return 0;
    }
    fs::path cache = mods / ".cache";
    Edits& edits = g_edits;
    int count = 0;
    for (size_t i = 0; i < server.folders.size(); i++) {
        ps2::status_set("Reading the server's mod " + server.names[i]);
        count += mount_folder(server.folders[i], server.names[i], &edits);
    }
    for (const fs::path& mod : own ? load_order(mods) : std::vector<fs::path>()) {
        ps2::status_set("Reading the mod " + mod.filename().u8string());
        fs::path folder = mod;
        if (!fs::is_directory(mod, ec)) {
            auto zip = std::make_unique<ps2::ZipReader>();
            if (!zip->open(mod)) {
                ps2_log("[mods] %s isn't a readable zip archive: left out", mod.u8string().c_str());
                continue;
            }
            std::string prefix;
            if (!editable_archive(*zip, &prefix)) {
                if (!server.folders.empty() && must_match(*zip)) {
                    left_out(mod);
                    continue;
                }
                std::unique_ptr<ps2::ZipReader> listed = std::move(zip);
                if (ps2::cdvd_mount_archive(mod)) {
                    ps2_log("[mods] %s (packed files)", mod.filename().u8string().c_str());
                    loaded_add(mod.filename().u8string());
                    content_add_zip(mod.filename().u8string(), *listed);
                    count++;
                }
                continue;
            }
            try {
                folder = unzipped(mod, cache, *zip, prefix);
            }
            catch (const std::exception& e) {
                ps2_log("[mods] %s: %s: left out", mod.u8string().c_str(), e.what());
                continue;
            }
        }
        if (!server.folders.empty() && must_match(folder)) {
            left_out(mod);
            continue;
        }
        count += mount_folder(folder, mod.filename().u8string(), &edits);
    }
    return count;
}

int patch_fonts(const fs::path& assets_dir)
{
    ps2::HostAllocScope host_alloc;
    std::map<std::string, fs::path> files = g_edits.fonts;
    std::error_code ec;
    if (!assets_dir.empty()) {
        for (const char* f : { "ef12x20.png", "ef8x16.png", "spacing.json" }) {
            // (the asset folder over the mods; its own unpacked files count only when edited since)
            fs::path p = assets_dir / "FONT" / f, json = assets_dir / "DATA" / "DATA.BIN.json";
            if (fs::is_regular_file(p, ec) && (!fs::exists(json, ec) || fs::last_write_time(p, ec) > fs::last_write_time(json, ec))) {
                files[f] = p;
            }
        }
    }
    struct Sheet {
        const char* file;
        unsigned char* dst;
        int w, h;
    };
    auto& data = PC_Executable_Assets();
    const Sheet sheets[] = { { "ef12x20.png", data.Font12x20, 12 * 16, 20 * 7 }, { "ef8x16.png", data.Font8x16, 8 * 16, 16 * 7 } };
    int applied = 0;
    for (const Sheet& sh : sheets) {
        auto it = files.find(sh.file);
        if (it == files.end()) {
            continue;
        }
        int w = 0, h = 0;
        std::vector<uint8_t> levels;
        if (!png_levels(it->second, &w, &h, &levels) || w != sh.w || h != sh.h) {
            ps2_log("[mods] FONT/%s: not a %dx%d picture: left as it was", sh.file, sh.w, sh.h);
            continue;
        }
        for (size_t i = 0; i + 1 < levels.size(); i += 2) {
            sh.dst[i / 2] = static_cast<unsigned char>((levels[i] & 15) | (levels[i + 1] & 15) << 4); // (low nibble first, as unpacked)
        }
        ps2_log("[mods] FONT/%s applied", sh.file);
        applied++;
    }
    if (auto it = files.find("spacing.json"); it != files.end()) {
        try {
            std::ifstream in(it->second, std::ios::binary);
            Json spacing = parse(std::string(std::istreambuf_iterator<char>(in), {}));
            for (const auto& [sheet, table] : { std::pair<const char*, const char*> { "ef8x16", "englishFontOfsS" }, { "ef12x20", "englishFontOfsL" } }) {
                size_t bytes = 0;
                auto* dst = static_cast<int16_t*>(registered_table("font", table, &bytes));
                const Json* t = spacing.find(sheet);
                if (!dst || !t || bytes < 128 * sizeof(int16_t)) {
                    continue;
                }
                for (const auto& [key, value] : t->members()) {
                    int cell = static_cast<int>(std::strtol(key.substr(0, 2).c_str(), nullptr, 16));
                    if (cell >= 0 && cell < 128) {
                        dst[cell] = static_cast<int16_t>(value.as_int());
                    }
                }
            }
            ps2_log("[mods] FONT/spacing.json applied");
            applied++;
        }
        catch (const std::exception& e) {
            ps2_log("[mods] FONT/spacing.json: %s: left as it was", e.what());
        }
    }
    return applied;
}

int mods_patch(const fs::path& assets_dir, const std::string& base_id)
{
    ps2::HostAllocScope host_alloc;
    const Edits& edits = g_edits;
    fs::path cache = g_mods / ".cache";
    int count = static_cast<int>(edits.text.size() + edits.streams.size() + edits.banks.size() + edits.voice.size());
    if (!edits.voice.empty()) {
        ps2::status_set("Placing the mods' voice lines");
        patch_voice_with(edits.voice);
    }
    const std::string sources = edits.streams.empty() && edits.banks.empty() ? std::string() : manifest_sources(base_id);
    if (!edits.text.empty()) {
        ps2::status_set("Applying the mods' text and tables");
        patch_text_with(edits.text);
    }
    if (!edits.streams.empty()) {
        if (auto m = manifest("streams", assets_dir, cache, sources)) {
            patch_streams_with(*m, edits.streams);
        }
        else {
            ps2_log("[mods] the cutscenes couldn't be indexed: the mods' cutscene edits are left out");
        }
    }
    if (!edits.banks.empty()) {
        if (auto m = manifest("sound", assets_dir, cache, sources)) {
            patch_sound_with(*m, edits.banks);
        }
        else {
            ps2_log("[mods] the sound banks couldn't be indexed: the mods' sound edits are left out");
        }
    }
    return count;
}

// ---- Character swaps ----

namespace {

// A character file's name prefix: its animations' ("ANM_ctu2atc0" -> "ctu2"), else its folder's
// ("CTU1BODY.CCS" -> "ctu1").
std::string character_prefix(const fs::path& folder)
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(folder / "animations", ec)) {
        std::string n = e.path().stem().u8string();
        if (n.rfind("ANM_", 0) == 0 && n.size() > 8 && n.compare(n.size() - 4, 4, "atc0") == 0) {
            return n.substr(4, n.size() - 8);
        }
    }
    std::string n = lower(folder.filename().u8string());
    size_t body = n.find("body");
    return body != std::string::npos && body > 0 ? n.substr(0, body) : "";
}

std::string replace_all(std::string s, const std::string& from, const std::string& to)
{
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) {
        s.replace(at, from.size(), to);
    }
    return s;
}

} // namespace

int make_swap_mod(const fs::path& donor, const std::string& target, const fs::path& mod)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    if (!fs::exists(donor / "ccs.json", ec)) {
        ps2_log("[mods] %s isn't an unpacked CCS folder (no ccs.json)", donor.u8string().c_str());
        return 0;
    }
    // "spc/CTU1BODY.CCS" (or DATA/DATA.BIN/spc/...): where the donor goes.
    std::string rel = target;
    std::replace(rel.begin(), rel.end(), '\\', '/');
    for (const char* lead : { "DATA/DATA.BIN/", "DATA/" }) {
        if (rel.rfind(lead, 0) == 0) {
            rel = rel.substr(std::string(lead).size());
        }
    }
    fs::path to = mod / "DATA" / "DATA.BIN" / fs::u8path(rel);
    std::string from_prefix = character_prefix(donor), to_prefix = character_prefix(fs::u8path(rel));
    if (from_prefix.empty() || to_prefix.empty()) {
        ps2_log("[mods] the swap's name prefixes aren't known (donor '%s', target '%s')", from_prefix.c_str(), to_prefix.c_str());
        return 0;
    }
    fs::remove_all(to, ec);
    int files = 0;
    for (auto it = fs::recursive_directory_iterator(donor, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_directory(ec) && it->path().filename() == "blender") {
            it.disable_recursion_pending(); // (a Blender export is the donor's; export the swapped folder again)
            continue;
        }
        if (!it->is_regular_file(ec)) {
            continue;
        }
        fs::path relp = it->path().lexically_relative(donor);
        fs::path out = to / fs::u8path(replace_all(relp.generic_u8string(), from_prefix, to_prefix));
        fs::create_directories(out.parent_path(), ec);
        if (it->path().extension() == ".json") {
            std::ifstream f(it->path(), std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            std::ofstream(out, std::ios::binary) << replace_all(text, from_prefix, to_prefix);
        }
        else {
            fs::copy_file(it->path(), out, fs::copy_options::overwrite_existing, ec);
        }
        files++;
    }
    // The file's own name (its Header's) is the target's: the game finds a loaded file by it.
    try {
        std::string target_name = lower(fs::u8path(rel).stem().u8string());
        Json manifest = read_json_file(to / "ccs.json");
        for (Json& chunk : manifest.find("chunks")->items()) {
            if (const Json* t = chunk.find("type"); t && t->is_string() && t->str() == "Header") {
                chunk.set("name", target_name);
            }
        }
        std::ofstream(to / "ccs.json", std::ios::binary) << dumps(manifest);
    }
    catch (const std::exception& e) {
        ps2_log("[mods] %s: %s", (to / "ccs.json").u8string().c_str(), e.what());
        return 0;
    }
    ps2_log("[mods] %s as %s (names %s -> %s): %d files in %s", donor.u8string().c_str(), rel.c_str(), from_prefix.c_str(), to_prefix.c_str(), files, to.u8string().c_str());
    return files;
}

// ---- Blender exports from the game data ----

std::vector<fs::path> unpack_from_game_data(const std::string& what, const fs::path& out)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    // "spc/CTU1BODY.CCS" (or DATA/..., DATA/DATA.BIN/...): one file; "spc": a category; "all": all.
    std::string rel = what;
    std::replace(rel.begin(), rel.end(), '\\', '/');
    for (const char* lead : { "DATA/DATA.BIN/", "DATA/" }) {
        if (lower(rel).rfind(lower(lead), 0) == 0) {
            rel = rel.substr(std::string(lead).size());
        }
    }
    while (!rel.empty() && rel.back() == '/') {
        rel.pop_back();
    }
    std::vector<std::pair<std::string, std::string>> members; // (category, name)
    auto category = [&](const std::string& cat) {
        for (const ps2::CdvdEntry& e : ps2::cdvd_list(("\\DATA\\" + cat).c_str())) {
            if (!e.dir) {
                members.push_back({ cat, e.name });
            }
        }
    };
    if (lower(rel) == "all" || rel.empty()) {
        for (const ps2::CdvdEntry& c : ps2::cdvd_list("\\DATA")) {
            if (c.dir) {
                category(c.name);
            }
        }
    }
    else if (rel.find('/') == std::string::npos) {
        category(rel);
    }
    else {
        members.push_back({ rel.substr(0, rel.find('/')), rel.substr(rel.find('/') + 1) });
    }
    std::vector<fs::path> folders;
    size_t i = 0;
    for (const auto& [cat, name] : members) {
        ps2::status_progress("Unpacking", ++i, members.size(), cat + "/" + name);
        fs::path dir = out / "DATA" / "DATA.BIN" / fs::u8path(cat) / fs::u8path(name);
        if (fs::exists(dir / "ccs.json", ec)) {
            ps2_log("[assets] %s is there already: left as it is, its Blender files too (export that folder by its path to replace them)", dir.u8string().c_str());
            continue;
        }
        uint32_t lsn = 0, size = 0;
        if (!ps2::cdvd_find(("\\DATA\\" + cat + "\\" + name + ";1").c_str(), &lsn, &size) || !size) {
            ps2_log("[assets] DATA/%s/%s isn't in the game data", cat.c_str(), name.c_str());
            continue;
        }
        std::vector<uint8_t> data(static_cast<size_t>((size + 2047) / 2048) * 2048);
        if (!ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(data.size() / 2048), data.data())) {
            continue;
        }
        data.resize(size);
        try {
            if (data.size() > 18 && data[0] == 0x1F && data[1] == 0x8B) {
                data = gunzip_bytes(data);
            }
            static const uint8_t magic[4] = { 0x01, 0x00, 0xCC, 0xCC };
            if (data.size() < 4 || !std::equal(magic, magic + 4, data.begin())) {
                continue; // (not a CCS file: nothing for Blender)
            }
            ccs_unpack(data, dir);
            folders.push_back(dir);
        }
        catch (const std::exception& e) {
            ps2_log("[assets] DATA/%s/%s: %s", cat.c_str(), name.c_str(), e.what());
        }
    }
    return folders;
}

// ---- The mod list (the overlay's Mods window) ----

namespace {
fs::path g_folder; // (the mods folder, set at start-up whether mods load or not)

// What a mod changes, by its paths (relative, '/' separated, any case).
void count_paths(const std::vector<std::string>& paths, ModEntry* m)
{
    std::set<std::string> members, streams, banks;
    for (std::string p : paths) {
        std::string l = lower(p);
        auto part = [&](size_t n) { // the first n components
            size_t at = 0;
            for (size_t k = 0; k < n && at != std::string::npos; k++) {
                at = l.find('/', at + (k ? 1 : 0));
            }
            return at == std::string::npos ? l : l.substr(0, at);
        };
        if (l.rfind("data/data.bin/", 0) == 0) {
            members.insert(part(4));
        }
        else if (l.rfind("text/", 0) == 0 && l.size() > 5 && l.find('/', 5) == std::string::npos) {
            m->text++;
        }
        else if (l.rfind("stream/", 0) == 0 && std::count(l.begin(), l.end(), '/') >= 3) {
            streams.insert(part(3));
        }
        else if (l.rfind("textures/", 0) == 0 && l.size() > 13 && l.compare(l.size() - 4, 4, ".png") == 0) {
            m->textures++; // (a texture pack's replacement, port/ps2/tex_replace.cpp)
        }
        else if (l.rfind("data/snddata/", 0) == 0 && std::count(l.begin(), l.end(), '/') >= 3) {
            banks.insert(part(3));
        }
        else if (l.rfind("data/", 0) == 0 && std::count(l.begin(), l.end(), '/') == 2 && l != "data/data.bin.json") {
            members.insert(l); // (a packed member: DATA/<category>/<name>)
        }
        else if (!l.empty() && l.back() != '/' && l != "load_order.txt" && l.rfind(".complete", 0) != 0) {
            m->files++;
        }
    }
    m->members = static_cast<int>(members.size());
    m->streams = static_cast<int>(streams.size());
    m->banks = static_cast<int>(banks.size());
}
} // namespace

bool mod_archive(const ps2::ZipReader& zip, std::string* prefix)
{
    editable_archive(zip, prefix);
    for (const auto& e : zip.entries()) {
        const std::string n = lower(e.name.substr(std::min(prefix->size(), e.name.size())));
        if (n == "mod.json" || TOP.count(n.substr(0, n.find('/')))) {
            return true;
        }
    }
    return false;
}

void mods_set_folder(const fs::path& dir)
{
    g_folder = dir;
}

fs::path mods_folder()
{
    return g_folder;
}

std::vector<ModEntry> mods_list()
{
    ps2::HostAllocScope host_alloc;
    std::vector<ModEntry> out;
    std::error_code ec;
    if (g_folder.empty() || !fs::is_directory(g_folder, ec)) {
        return out;
    }
    for (const auto& [path, on] : ordered_mods(g_folder)) {
        ModEntry m;
        m.name = path.filename().u8string();
        m.enabled = on;
        m.loaded = std::find(g_loaded.begin(), g_loaded.end(), m.name) != g_loaded.end();
        std::vector<std::string> paths;
        if (fs::is_directory(path, ec)) {
            for (auto it = fs::recursive_directory_iterator(path, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (it->is_directory(ec) && it->path().filename() == "blender") {
                    it.disable_recursion_pending();
                    continue;
                }
                if (it->is_regular_file(ec)) {
                    paths.push_back(it->path().lexically_relative(path).generic_u8string());
                }
            }
            m.kind = "folder";
        }
        else {
            m.zip = true;
            ps2::ZipReader zip;
            if (zip.open(path)) {
                std::string prefix;
                bool editable = editable_archive(zip, &prefix);
                m.kind = editable ? "zip (folder layout)" : "zip (packed files)";
                for (const auto& e : zip.entries()) {
                    paths.push_back(e.name.size() > prefix.size() ? e.name.substr(prefix.size()) : e.name);
                }
            }
            else {
                m.kind = "zip (doesn't read)";
            }
        }
        count_paths(paths, &m);
        out.push_back(m);
    }
    return out;
}

std::vector<fs::path> mods_folders()
{
    std::lock_guard<std::mutex> lock(g_loaded_mutex);
    return g_folders;
}

std::vector<std::string> mods_loaded()
{
    std::lock_guard<std::mutex> lock(g_loaded_mutex);
    return g_loaded;
}

std::vector<std::pair<std::string, fs::path>> mods_loaded_folders()
{
    std::lock_guard<std::mutex> lock(g_loaded_mutex);
    std::vector<std::pair<std::string, fs::path>> out;
    for (size_t i = 0; i < g_folders.size(); i++) {
        out.push_back({ g_folder_names[i], g_folders[i] });
    }
    return out;
}

bool mods_save(const std::vector<ModEntry>& mods)
{
    ps2::HostAllocScope host_alloc;
    if (g_folder.empty()) {
        return false;
    }
    std::vector<std::pair<std::string, bool>> all;
    for (const ModEntry& m : mods) {
        all.push_back({ m.name, m.enabled });
    }
    std::lock_guard<std::mutex> lock(g_order_mutex);
    return write_order(g_folder / "load_order.txt", all);
}

} // namespace assets
