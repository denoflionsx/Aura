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

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/zip.h"

#include <algorithm>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

namespace assets {

namespace {

struct Edits {
    std::map<std::string, fs::path> text, streams, banks;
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
    for (const auto& b : fs::directory_iterator(dir / "DATA" / "SNDDATA", ec)) {
        if (b.is_directory(ec) && fs::exists(b.path() / "bank.json", ec)) {
            edits->banks[b.path().filename().u8string()] = b.path();
        }
    }
}

// Whether an archive holds a folder's layout (editable files) rather than packed ones.
bool editable_archive(const ps2::ZipReader& zip, std::string* prefix)
{
    static const std::set<std::string> TOP = { "data", "stream", "text", "pss", "voice", "voice_e", "modules", "slus_202.67", "system.cnf" };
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
        if (n.rfind("data/data.bin/", 0) == 0 || n.rfind("text/", 0) == 0 || n.rfind("data/snddata/", 0) == 0 || (n.rfind("stream/", 0) == 0 && slashes >= 3)) {
            return true;
        }
    }
    return !prefix->empty();
}

// An editable archive unpacked into the cache (once per archive version): the folder.
fs::path unzipped(const fs::path& archive, const fs::path& cache, const ps2::ZipReader& zip_in, const std::string& prefix)
{
    std::string key = cache_key("unzip:" + archive.u8string(), archive).substr(0, 16);
    fs::path dir = cache / ("mod-" + archive.stem().u8string() + "-" + key);
    std::error_code ec;
    if (fs::exists(dir / ".complete", ec)) {
        return dir;
    }
    fs::remove_all(dir, ec);
    ps2::ZipReader& zip = const_cast<ps2::ZipReader&>(zip_in);
    size_t i = 0;
    for (const auto& e : zip.entries()) {
        ps2::status_progress("Unpacking " + archive.filename().u8string(), ++i, zip.entries().size(), e.name);
        if (e.name.size() <= prefix.size() || e.name.back() == '/') {
            continue;
        }
        fs::path to = dir / fs::u8path(e.name.substr(prefix.size()));
        std::vector<uint8_t> bytes;
        if (!zip.extract(e, &bytes)) {
            throw std::runtime_error(e.name + " doesn't extract");
        }
        fs::create_directories(to.parent_path(), ec);
        std::ofstream(to, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    std::ofstream(dir / ".complete") << archive.u8string() << '\n';
    return dir;
}

// The mods in load order.
std::vector<fs::path> load_order(const fs::path& mods)
{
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
    std::vector<fs::path> order;
    std::set<std::string> placed;
    fs::path list = mods / "load_order.txt";
    std::ifstream in(list);
    if (!in) {
        std::ofstream out(list);
        out << "# The mods, one per line (a folder or a .zip in this folder); later lines are loaded over earlier ones.\n"
               "# Start a line with - to leave that mod out. Mods not listed load after these, by name.\n";
        for (const auto& [k, p] : found) {
            out << p.filename().u8string() << '\n';
        }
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
        std::string name = lower(off ? line.substr(1) : line);
        auto it = found.find(name);
        if (it == found.end()) {
            if (!off) {
                ps2_log("[mods] load_order.txt names %s, which isn't in %s", line.c_str(), mods.u8string().c_str());
            }
            placed.insert(name);
            continue;
        }
        if (placed.insert(name).second && !off) {
            order.push_back(it->second);
        }
    }
    for (const auto& [k, p] : found) {
        if (!placed.count(k)) {
            order.push_back(p);
        }
    }
    return order;
}

Json read_json_file(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    return parse(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
}

// streams.json or SNDDATA.json for mods' edits: the asset overlay's when it has one, else made from
// the mounted game data (once per base) into the cache.
std::optional<Json> manifest(const char* which, const fs::path& assets_dir, const fs::path& cache, const std::string& base_id)
{
    bool streams = std::string(which) == "streams";
    fs::path rel = streams ? fs::path("STREAM") / "streams.json" : fs::path("DATA") / "SNDDATA" / "SNDDATA.json";
    std::error_code ec;
    if (!assets_dir.empty() && fs::exists(assets_dir / rel, ec)) {
        return read_json_file(assets_dir / rel);
    }
    fs::path dir = cache / ("manifests-" + sha1_hex(reinterpret_cast<const uint8_t*>(base_id.data()), base_id.size()).substr(0, 16));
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
} // namespace

int mods_mount(const fs::path& mods)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    g_edits = {};
    g_mods = mods;
    if (!fs::is_directory(mods, ec)) {
        return 0;
    }
    fs::path cache = mods / ".cache";
    Edits& edits = g_edits;
    int count = 0;
    for (const fs::path& mod : load_order(mods)) {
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
                zip.reset();
                if (ps2::cdvd_mount_archive(mod)) {
                    ps2_log("[mods] %s (packed files)", mod.filename().u8string().c_str());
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
        if (ps2::cdvd_add_mod_folder(folder)) {
            folder_edits(folder, &edits);
            ps2_log("[mods] %s", mod.filename().u8string().c_str());
            count++;
        }
    }
    return count;
}

int mods_patch(const fs::path& assets_dir, const std::string& base_id)
{
    ps2::HostAllocScope host_alloc;
    const Edits& edits = g_edits;
    fs::path cache = g_mods / ".cache";
    int count = static_cast<int>(edits.text.size() + edits.streams.size() + edits.banks.size());
    if (!edits.text.empty()) {
        ps2::status_set("Applying the mods' text and tables");
        patch_text_with(edits.text);
    }
    if (!edits.streams.empty()) {
        if (auto m = manifest("streams", assets_dir, cache, base_id)) {
            patch_streams_with(*m, edits.streams);
        }
        else {
            ps2_log("[mods] the cutscenes couldn't be indexed: the mods' cutscene edits are left out");
        }
    }
    if (!edits.banks.empty()) {
        if (auto m = manifest("sound", assets_dir, cache, base_id)) {
            patch_sound_with(*m, edits.banks);
        }
        else {
            ps2_log("[mods] the sound banks couldn't be indexed: the mods' sound edits are left out");
        }
    }
    return count;
}

} // namespace assets
