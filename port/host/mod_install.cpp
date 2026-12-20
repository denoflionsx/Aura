#include "host/mod_install.h"

#include "host/sha256.h"
#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#include "ps2/zip.h"
#endif

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;

namespace host {

fs::path mod_update_folder(const fs::path& mods, const std::string& name)
{
    return mods / ".updates" / fs::u8path(name);
}

std::string mod_digest(const fs::path& folder, uint64_t max_bytes)
{
    std::error_code ec;
    std::vector<std::pair<std::string, uint64_t>> files;
    uint64_t total = 0;
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (it->is_directory(ec)) {
            if (name == "__pycache__") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (name == ".complete" || name == ".DS_Store" || name == "Thumbs.db" || name == "desktop.ini") { // (the unpacked copy's mark; the system's own)
            continue;
        }
        const uint64_t size = it->file_size(ec);
        if (ec || (total += size) > max_bytes) {
            return {};
        }
        files.push_back({ it->path().lexically_relative(folder).generic_u8string(), size });
    }
    if (ec || files.empty()) {
        return {};
    }
    std::sort(files.begin(), files.end());
    Sha256 h;
    for (const auto& [name, size] : files) {
        const std::string head = name + '\0' + std::to_string(size) + '\0';
        h.add(head.data(), head.size());
        if (!sha256_add_file(&h, folder / fs::u8path(name))) {
            return {};
        }
    }
    return h.hex();
}

#ifdef IMOQ_HAVE_ASSETS
namespace {

constexpr uint64_t kUnpackedMax = 2ull << 30;
constexpr size_t kFilesMax = 50000;

bool is_zip(const std::string& name)
{
    std::string end = name.size() > 4 ? name.substr(name.size() - 4) : std::string();
    for (char& c : end) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return end == ".zip";
}

std::string version_in(const std::string& json)
{
    try {
        const assets::Json j = assets::parse(json);
        const assets::Json* v = j.is_object() ? j.find("version") : nullptr;
        return v && v->is_string() ? v->str() : std::string();
    }
    catch (const std::exception&) {
        return {};
    }
}

// mods/.updates/NAME/ready.json: written last, so what it names is whole.
bool read_ready(const fs::path& dir, std::string* from, std::string* to)
{
    std::ifstream f(dir / "ready.json", std::ios::binary);
    if (!f) {
        return false;
    }
    try {
        const assets::Json j = assets::parse(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
        const assets::Json *a = j.is_object() ? j.find("from") : nullptr, *b = j.is_object() ? j.find("to") : nullptr;
        if (!a || !b || !a->is_string() || !b->is_string() || b->str().empty()) {
            return false;
        }
        *from = a->str();
        *to = b->str();
        return true;
    }
    catch (const std::exception&) {
        return false;
    }
}

std::string unpack(ps2::ZipReader& zip, const std::string& prefix, const fs::path& to)
{
    for (const auto& e : zip.entries()) {
        if (e.name.size() <= prefix.size() || e.name.back() == '/') {
            continue;
        }
        std::vector<uint8_t> bytes;
        if (!zip.extract(e, &bytes)) {
            return e.name + " in the archive doesn't extract";
        }
        const fs::path file = to / assets::safe_relative(e.name.substr(prefix.size())); // (throws: mod_stage)
        std::error_code ec;
        fs::create_directories(file.parent_path(), ec);
        std::ofstream f(file, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.close();
        if (!f) {
            return file.u8string() + " can't be written (disk full?)";
        }
    }
    return {};
}

std::string stage(const fs::path& mods, const std::string& name, const fs::path& archive, const std::string& from, const std::string& to)
{
    const fs::path dir = mod_update_folder(mods, name);
    std::error_code ec;
    fs::remove(dir / "ready.json", ec);
    fs::remove_all(dir / "new", ec);
    fs::remove(dir / "new.zip", ec);
    {
        ps2::ZipReader zip;
        if (!zip.open(archive) || zip.entries().empty() || zip.entries().size() > kFilesMax) {
            return "the download isn't a readable zip archive";
        }
        // The mod is the archive's one folder, or the archive itself.
        const std::string& first = zip.entries().front().name;
        std::string prefix = first.find('/') != std::string::npos ? first.substr(0, first.find('/') + 1) : std::string();
        uint64_t total = 0;
        for (const auto& e : zip.entries()) {
            if (e.name.compare(0, prefix.size(), prefix) != 0) {
                prefix.clear();
            }
            total += e.size;
        }
        if (total > kUnpackedMax) {
            return "the archive is too big";
        }
        const ps2::ZipReader::Entry* info = nullptr;
        for (const auto& e : zip.entries()) {
            if (e.name.size() > prefix.size()) {
                assets::safe_relative(e.name.substr(prefix.size()));
            }
            if (e.name == prefix + "mod.json") {
                info = &e;
            }
        }
        std::vector<uint8_t> bytes;
        if (!info || info->size > 64 * 1024 || !zip.extract(*info, &bytes)) {
            return "the archive has no mod.json of the mod";
        }
        const std::string has = version_in(std::string(bytes.begin(), bytes.end()));
        if (has != to) {
            return "the archive has version " + (has.empty() ? "?" : has.substr(0, 24)) + ", not " + to;
        }
        if (is_zip(name) && prefix.empty()) {
            return "the archive has no folder of the mod's in it";
        }
        if (!is_zip(name)) {
            fs::create_directories(dir / "new", ec);
            std::string why = unpack(zip, prefix, dir / "new");
            if (!why.empty()) {
                return why;
            }
        }
    }
    if (is_zip(name)) {
        fs::rename(archive, dir / "new.zip", ec);
        if (ec) {
            return "the download can't be moved (" + ec.message() + ")";
        }
    }
    assets::Json j = assets::Json::object();
    j.set("from", from);
    j.set("to", to);
    std::ofstream f(dir / "ready.tmp", std::ios::binary);
    f << assets::dumps(j) << '\n';
    f.close();
    if (!f) {
        return "mods/.updates can't be written";
    }
    fs::rename(dir / "ready.tmp", dir / "ready.json", ec);
    return ec ? "mods/.updates can't be written" : std::string();
}

// Where the old copy goes: "NAME VERSION", numbered when there's one already.
fs::path old_place(const fs::path& mods, const std::string& name, const std::string& from, bool beside = false)
{
    const bool zip = is_zip(name);
    const std::string base = (zip ? name.substr(0, name.size() - 4) : name) + " " + (from.empty() ? "old" : from);
    std::error_code ec;
    for (int n = 1;; n++) {
        fs::path p = (beside ? mods : mods / ".old") / fs::u8path((beside ? "." : "") + base + (n > 1 ? " (" + std::to_string(n) + ")" : "") + (zip ? ".zip" : ""));
        if (!fs::exists(p, ec)) {
            return p;
        }
    }
}

} // namespace

std::string mod_stage(const fs::path& mods, const std::string& name, const fs::path& archive, const std::string& from, const std::string& to)
{
    std::string why;
    try {
        why = stage(mods, name, archive, from, to);
    }
    catch (const std::exception& e) { // (a name in the archive that could leave the folder, no memory)
        why = e.what();
    }
    std::error_code ec;
    fs::remove(archive, ec);
    if (!why.empty()) {
        fs::remove_all(mod_update_folder(mods, name), ec);
    }
    return why;
}

std::string mod_staged(const fs::path& mods, const std::string& name)
{
    std::string from, to;
    return read_ready(mod_update_folder(mods, name), &from, &to) ? to : std::string();
}

void mod_apply_staged(const fs::path& mods)
{
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (const auto& e : fs::directory_iterator(mods / ".updates", ec)) {
        dirs.push_back(e.path());
    }
    for (const fs::path& dir : dirs) {
        const std::string name = dir.filename().u8string();
        const fs::path target = mods / dir.filename(), made = dir / (is_zip(name) ? "new.zip" : "new");
        std::string from, to;
        if (!read_ready(dir, &from, &to) || !fs::exists(made, ec) || !fs::exists(target, ec)) {
            fs::remove_all(dir, ec); // (a download that was cut short, or the mod is gone meanwhile)
            continue;
        }
        fs::path old = old_place(mods, name, from);
        fs::create_directories(old.parent_path(), ec);
        fs::rename(target, old, ec);
        if (ec) { // (Android: a folder a computer copied there can be renamed, not moved)
            old = old_place(mods, name, from, true);
            fs::rename(target, old, ec);
        }
        if (ec) {
            ps2_log("[mods] %s: the update to %s waits: the old copy can't be moved (%s)", name.c_str(), to.c_str(), ec.message().c_str());
            continue;
        }
        fs::rename(made, target, ec);
        if (ec) {
            const std::string why = ec.message();
            fs::rename(old, target, ec);
            ps2_log("[mods] %s: the update to %s waits: it can't be put in place (%s)%s", name.c_str(), to.c_str(), why.c_str(), ec ? "; the old copy is in mods/.old" : "");
            continue;
        }
        fs::remove_all(dir, ec);
        ps2_log("[mods] %s: updated to %s (the old copy: %s)", name.c_str(), to.c_str(), old.u8string().c_str());
    }
    fs::remove(mods / ".updates", ec); // (when it's empty)
}

int mod_install_selftest()
{
    int bad = 0;
    auto check = [&](bool ok, const char* what) {
        ps2_log("[mods-selftest] %s: %s", ok ? "ok" : "FAILED", what);
        bad += ok ? 0 : 1;
    };
    {
        Sha256 a, b, c;
        a.add("abc", 3);
        const std::string long_one(1000, 'a');
        b.add(long_one.data(), 1);
        b.add(long_one.data(), 999);
        check(a.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" && c.hex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
                && b.hex() == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3",
            "sha256: known ones");
    }
    std::error_code ec;
    const fs::path mods = fs::temp_directory_path(ec) / ("aura-mods-selftest-" + std::to_string(reinterpret_cast<uintptr_t>(&bad)));
    fs::remove_all(mods, ec);
    auto write = [&](const fs::path& p, const std::string& s) {
        std::error_code e;
        fs::create_directories(p.parent_path(), e);
        std::ofstream(p, std::ios::binary) << s;
    };
    auto text = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    auto zip = [&](const fs::path& p, const std::vector<std::pair<std::string, std::string>>& files) {
        std::error_code e;
        fs::create_directories(p.parent_path(), e);
        ps2::ZipWriter z;
        z.open(p);
        for (const auto& [n, s] : files) {
            z.add_stored(n, s.data(), s.size());
        }
        z.finish();
    };
    const fs::path hud = mods / "hud", down = mods / ".updates" / "hud" / "download.zip";
    write(hud / "mod.json", "{\"version\": \"1.0\"}");
    write(hud / "ui" / "a.lua", "old");
    const std::string one = mod_digest(hud, 1 << 20);
    write(hud / "Thumbs.db", "x");
    check(one.size() == 64 && mod_digest(hud, 1 << 20) == one && mod_digest(hud, 4).empty(), "a mod's files: the system's own aren't counted; too many aren't read");
    write(hud / "ui" / "a.lua", "mine");
    check(mod_digest(hud, 1 << 20) != one, "a mod's files: an edit shows");

    zip(down, { { "hud/mod.json", "{\"version\": \"2.0\"}" }, { "hud/ui/b.lua", "new" } });
    check(mod_stage(mods, "hud", down, "1.0", "2.1") != "" && !fs::exists(mods / ".updates" / "hud", ec), "another version than it said is refused");
    zip(down, { { "hud/mod.json", "{\"version\": \"2.0\"}" }, { "hud/../../../x.lua", "new" } });
    check(mod_stage(mods, "hud", down, "1.0", "2.0") != "" && !fs::exists(mods / ".updates" / "hud", ec), "a name that leaves the folder is refused");
    zip(down, { { "ui/b.lua", "new" } });
    check(mod_stage(mods, "hud", down, "1.0", "2.0") != "", "an archive without mod.json is refused");
    write(down, "not a zip");
    check(mod_stage(mods, "hud", down, "1.0", "2.0") != "", "what isn't an archive is refused");
    mod_apply_staged(mods);
    check(text(hud / "ui" / "a.lua") == "mine", "a refused update changes nothing");

    zip(down, { { "hud/mod.json", "{\"version\": \"2.0\"}" }, { "hud/ui/b.lua", "new" } });
    check(mod_stage(mods, "hud", down, "1.0", "2.0").empty() && mod_staged(mods, "hud") == "2.0" && text(hud / "ui" / "a.lua") == "mine", "an update waits for the next start");
    mod_apply_staged(mods);
    check(text(hud / "ui" / "b.lua") == "new" && !fs::exists(hud / "ui" / "a.lua", ec) && text(mods / ".old" / "hud 1.0" / "ui" / "a.lua") == "mine" && !fs::exists(mods / ".updates", ec),
        "then the new copy is in place and the old one kept");
    zip(down, { { "mod.json", "{\"version\": \"3.0\"}" }, { "ui/c.lua", "newer" } });
    check(mod_stage(mods, "hud", down, "1.0", "3.0").empty(), "an archive of the mod without its folder");
    mod_apply_staged(mods);
    check(text(hud / "ui" / "c.lua") == "newer" && text(mods / ".old" / "hud 1.0" / "ui" / "a.lua") == "mine" && text(mods / ".old" / "hud 1.0 (2)" / "ui" / "b.lua") == "new", "an old copy kept before isn't written over");

    const fs::path down2 = mods / ".updates" / "two.zip" / "download.zip";
    write(mods / "two.zip", "old archive");
    zip(down2, { { "two/mod.json", "{\"version\": \"2\"}" } });
    check(mod_stage(mods, "two.zip", down2, "", "2").empty(), "a mod kept as an archive");
    mod_apply_staged(mods);
    check(text(mods / ".old" / "two old.zip") == "old archive" && text(mods / "two.zip") != "old archive" && fs::exists(mods / "two.zip", ec), "... stays one");
    write(mods / ".updates" / "hud" / "download.zip", "half");
    write(mods / ".updates" / "gone" / "ready.json", "{\"from\": \"1\", \"to\": \"2\"}");
    mod_apply_staged(mods);
    check(!fs::exists(mods / ".updates", ec) && text(hud / "ui" / "c.lua") == "newer" && !fs::exists(mods / "gone", ec), "a download cut short, or one for a mod that's gone, is cleared away");
    fs::remove_all(mods, ec);
    return bad;
}
#else
std::string mod_stage(const fs::path&, const std::string&, const fs::path&, const std::string&, const std::string&)
{
    return "not in this build";
}
std::string mod_staged(const fs::path&, const std::string&)
{
    return {};
}
void mod_apply_staged(const fs::path&) {}
int mod_install_selftest()
{
    return 0;
}
#endif

} // namespace host
