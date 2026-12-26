#include "host/mod_updates.h"

#include "host/artwork.h"
#include "host/config_file.h"
#include "host/https_get.h"
#include "host/mod_install.h"
#include "host/mod_link.h"
#include "host/server_mods.h"
#include "host/sha256.h"
#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

namespace fs = std::filesystem;

namespace host::mod_updates {
namespace {

constexpr size_t kFileMax = 64 * 1024; // a mod.json, or what its address gives
constexpr uint64_t kModMax = 512ull << 20; // an archive to download, or a mod's files to know them by

struct Entry {
    Info info;
    std::string url;
    fs::path folder; // its files (an archive's: the unpacked copy)
    std::string archive, sha256; // the newer version's: address, checksum
    uint64_t size = 0;
};

std::mutex g_mutex;
std::vector<Entry> g_mods;
std::atomic<unsigned> g_generation { 0 };
std::atomic<bool> g_allowed { false }; // (not an automated run)
bool g_checking, g_again;              // (g_mutex)

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// What a file says, made fit to show: control characters out (line breaks kept in notes), a length.
std::string clean(const std::string& s, size_t max, bool lines = false)
{
    std::string out;
    for (unsigned char c : s) {
        if (c == '\n' && lines) {
            out += '\n';
        }
        else if (c >= ' ' && c != 0x7F) {
            out += static_cast<char>(c);
        }
    }
    if (out.size() > max) {
        while (max && (static_cast<unsigned char>(out[max]) & 0xC0) == 0x80) { // (not inside a character)
            max--;
        }
        out.resize(max);
    }
    return out;
}

// "https://host/..."'s host, or empty: not an address these take. One with a user name in it isn't
// ("https://known.site@other/": the player reads the host).
std::string host_of(const std::string& url)
{
    if (url.rfind("https://", 0) != 0 || url.size() > 400) {
        return {};
    }
    for (unsigned char c : url) {
        if (c <= ' ' || c == '"' || c == '\\' || c == '<' || c == '>' || c >= 0x7F) {
            return {};
        }
    }
    std::string h = url.substr(8, url.find_first_of("/?#", 8) - 8);
    return h.empty() || h.find('@') != std::string::npos ? std::string() : lower(h);
}

std::vector<std::string> off_list()
{
    std::vector<std::string> out;
    std::string s = config::get("mod-updates-off");
    for (size_t at = 0; at <= s.size();) {
        size_t end = std::min(s.find('|', at), s.size()); // (a folder's name can't have one on Windows)
        std::string one = s.substr(at, end - at);
        one.erase(0, one.find_first_not_of(' '));
        one.erase(one.find_last_not_of(' ') + 1);
        if (!one.empty()) {
            out.push_back(one);
        }
        at = end + 1;
    }
    return out;
}

bool is_off(const std::string& mod)
{
    for (const std::string& o : off_list()) {
        if (lower(o) == lower(mod)) {
            return true;
        }
    }
    return false;
}

#ifdef IMOQ_HAVE_ASSETS
std::string text_of(const assets::Json& j, const char* key)
{
    const assets::Json* v = j.is_object() ? j.find(key) : nullptr;
    return v && v->is_string() ? v->str() : std::string();
}

bool read_json(const fs::path& p, assets::Json* out)
{
    std::error_code ec;
    const auto size = fs::file_size(p, ec);
    if (ec || size > kFileMax) {
        return false;
    }
    std::ifstream f(p, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (s.rfind("\xEF\xBB\xBF", 0) == 0) { // (Notepad's mark)
        s = s.substr(3);
    }
    // (the parser goes as deep as the file does: one nested past any use isn't read)
    int depth = 0;
    for (char c : s) {
        depth += c == '[' || c == '{' ? 1 : c == ']' || c == '}' ? -1 : 0;
        if (depth > 32) {
            return false;
        }
    }
    try {
        *out = assets::parse(s);
    }
    catch (const std::exception&) {
        return false;
    }
    return out->is_object();
}

// Copies from before mods had versions say nothing of themselves: those of the mods that came with
// Aura are known by their folder's name.
struct Known {
    const char* folder;
    const char* title;
};
constexpr Known kKnown[] = { { "obsidian", "Obsidian" }, { "aether", "Aether" }, { "aero", "Aero" } };

// The mod in `folder`, called `name` in mods/; false: it says nothing.
[[maybe_unused]] bool read_mod(const std::string& name, const fs::path& folder, Entry* out)
{
    Entry e;
    e.info.mod = name;
    std::error_code ec;
    const fs::path file = folder / "mod.json";
    if (fs::exists(file, ec)) {
        assets::Json j;
        if (!read_json(file, &j)) {
            ps2_log("[mods] %s: its mod.json doesn't read", name.c_str());
            return false;
        }
        e.info.title = clean(text_of(j, "name"), 60);
        e.info.version = clean(text_of(j, "version"), 24);
        e.url = text_of(j, "update");
        e.info.site = host_of(e.url);
        if (!e.url.empty() && (e.info.site.empty() || !valid_version(e.info.version))) {
            ps2_log("[mods] %s: no update check (mod.json's \"update\" is an https address, its \"version\" numbers and dots)", name.c_str());
            e.info.site.clear();
        }
    }
    else {
        std::string stem = lower(name);
        if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".zip") == 0) {
            stem.resize(stem.size() - 4);
        }
        const Known* k = std::find_if(std::begin(kKnown), std::end(kKnown), [&](const Known& c) { return stem == c.folder; });
        if (k == std::end(kKnown) || !fs::is_directory(folder / "ui", ec)) {
            return false;
        }
        e.info.title = k->title;
        e.url = std::string("https://dothack.online/mods/") + k->folder + ".json";
        e.info.site = host_of(e.url);
    }
    if (e.info.title.empty()) {
        e.info.title = clean(name, 60);
    }
    *out = std::move(e);
    return true;
}

// An archive's address as an update file gives it: whole, or from the file's own.
std::string resolve(const std::string& base, const std::string& url)
{
    std::string out = url;
    if (!url.empty() && url.find(':') == std::string::npos && url[0] != '/') {
        out = base.substr(0, base.find_first_of("?#"));
        out = out.substr(0, out.rfind('/') + 1) + url;
    }
    return host_of(out).empty() ? std::string() : out;
}

// What its address gave, for the mod.
void read_latest(const fs::path& file, Entry* e)
{
    Info* i = &e->info;
    assets::Json j;
    i->phase = Info::kFailed;
    if (!read_json(file, &j)) {
        i->error = "its update file doesn't read";
        return;
    }
    i->latest = clean(text_of(j, "version"), 24);
    i->notes = clean(text_of(j, "notes"), 1000, true);
    i->page = text_of(j, "page");
    if (host_of(i->page).empty()) {
        i->page.clear();
    }
    if (!valid_version(i->latest)) {
        i->error = "its update file has no version";
        return;
    }
    i->phase = i->version.empty() || newer_version(i->latest, i->version) ? Info::kNewer : Info::kCurrent;
    if (i->phase != Info::kNewer) {
        return;
    }
    const assets::Json* needs = j.find("needs");
    i->too_new = needs && (!needs->is_int() || needs->as_int() > kModLevel);
    const assets::Json* size = j.find("size");
    e->archive = resolve(e->url, text_of(j, "url"));
    e->sha256 = lower(text_of(j, "sha256"));
    e->size = size && size->is_int() && size->as_int() > 0 ? static_cast<uint64_t>(size->as_int()) : 0;
    i->can_update = !i->too_new && !e->archive.empty() && e->size && e->size <= kModMax && e->sha256.size() == 64
        && e->sha256.find_first_not_of("0123456789abcdef") == std::string::npos;
    if (i->can_update) { // (known files: the author lists what each version's were)
        const assets::Json* released = j.find("releases");
        const std::string was = released && !i->version.empty() ? text_of(*released, i->version.c_str()) : std::string();
        i->changed = was.empty() || mod_digest(e->folder, kModMax) != lower(was);
    }
}
#endif

// The site's list. A mod it doesn't describe whole is left out; false: it isn't a list.
struct Offer {
    Listed mod;
    std::string archive, sha256;
};

bool read_catalog(const fs::path& file, const std::string& base, std::vector<Offer>* out)
{
    assets::Json j;
    const assets::Json* mods = read_json(file, &j) ? j.find("mods") : nullptr;
    if (!mods || !mods->is_array()) {
        return false;
    }
    for (const assets::Json& m : mods->items()) {
        Offer o;
        o.mod.id = text_of(m, "id");
        o.mod.title = clean(text_of(m, "name"), 60);
        o.mod.version = text_of(m, "version");
        o.mod.about = clean(text_of(m, "about"), 400);
        o.archive = resolve(base, text_of(m, "url"));
        o.sha256 = lower(text_of(m, "sha256"));
        const assets::Json* size = m.is_object() ? m.find("size") : nullptr;
        o.mod.size = size && size->is_int() && size->as_int() > 0 ? static_cast<uint64_t>(size->as_int()) : 0;
        const assets::Json* needs = m.is_object() ? m.find("needs") : nullptr;
        o.mod.too_new = needs && (!needs->is_int() || needs->as_int() > kModLevel);
        const bool named = !o.mod.id.empty() && o.mod.id.size() <= 40 && o.mod.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos;
        // (only the site's own files: its list can't send anyone elsewhere)
        if (named && !o.mod.title.empty() && valid_version(o.mod.version) && host_of(o.archive) == host_of(base) && o.mod.size && o.mod.size <= kModMax && o.sha256.size() == 64
            && o.sha256.find_first_not_of("0123456789abcdef") == std::string::npos && out->size() < 200) {
            out->push_back(std::move(o));
        }
    }
    return true;
}

// Where a file comes from in a test: IMOQ_MOD_UPDATES_DIR's own, by its last name; nothing is asked of
// anyone then.
const char* test_dir()
{
    static const char* dir = std::getenv("IMOQ_MOD_UPDATES_DIR"); // IMOQ_MOD_UPDATES_DIR=DIR (testing): mods' update files are read from DIR by name (obsidian.json), not from their sites; automated runs check then too
    return dir && *dir ? dir : nullptr;
}

// A mod's address: the file it gives, in a test IMOQ_MOD_UPDATES_DIR's own.
std::string get(const std::string& url, const fs::path& out, size_t max_bytes, int max_seconds)
{
    if (!test_dir()) {
        return https_get(url, out, max_bytes, max_seconds);
    }
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    fs::copy_file(fs::u8path(test_dir()) / fs::u8path(url.substr(url.rfind('/') + 1)), out, fs::copy_options::overwrite_existing, ec);
    return ec ? "no such file in IMOQ_MOD_UPDATES_DIR" : std::string();
}

// Whether `file` is the download it should be; else why not.
[[maybe_unused]] std::string check_download(const fs::path& file, uint64_t size, const std::string& sha256)
{
    std::error_code ec;
    Sha256 h;
    if (fs::file_size(file, ec) != size || ec) {
        return "the download is the wrong size";
    }
    return !sha256_add_file(&h, file) || h.hex() != sha256 ? "the download doesn't match its checksum" : "";
}

bool busy(const Info& i)
{
    return i.phase == Info::kDownloading || i.phase == Info::kReady;
}

void run()
{
#ifdef IMOQ_HAVE_ASSETS
    const fs::path work = fs::u8path(ps2::exe_dir()) / ".mod-updates";
    for (bool more = true; more;) {
        std::vector<Entry> mods;
        {
            std::lock_guard lock(g_mutex);
            g_again = false;
            mods = g_mods;
        }
        int n = 0;
        for (Entry& e : mods) {
            if (e.info.site.empty() || busy(e.info) || is_off(e.info.mod) || !enabled()) {
                continue;
            }
            const fs::path file = work / ("latest" + std::to_string(n++) + ".json");
            const std::string why = get(e.url, file, kFileMax, 20);
            Info& i = e.info;
            i.latest = i.notes = i.page = i.error = {};
            i.can_update = i.changed = i.too_new = false;
            if (why.empty()) {
                read_latest(file, &e);
            }
            else {
                i.phase = Info::kFailed;
                i.error = clean(why, 200);
            }
            ps2_log("[mods] %s %s: %s", i.title.c_str(), i.version.empty() ? "(no version)" : i.version.c_str(),
                i.phase == Info::kNewer ? (i.latest + " is out").c_str() : i.phase == Info::kCurrent ? "up to date" : ("couldn't check: " + i.error).c_str());
            std::lock_guard lock(g_mutex);
            for (Entry& at : g_mods) {
                if (at.info.mod == i.mod && !at.info.off && !busy(at.info)) {
                    at = e;
                }
            }
            g_generation++;
        }
        std::error_code ec;
        fs::remove_all(work, ec);
        std::lock_guard lock(g_mutex);
        more = g_again;
        g_checking = more;
    }
#endif
}

} // namespace

bool valid_version(const std::string& v)
{
    if (v.empty() || v.size() > 24 || v.front() == '.' || v.back() == '.' || v.find("..") != std::string::npos) {
        return false;
    }
    return v.find_first_not_of("0123456789.") == std::string::npos;
}

bool newer_version(const std::string& a, const std::string& b)
{
    for (size_t i = 0, k = 0; i < a.size() || k < b.size();) {
        auto next = [](const std::string& s, size_t& at) {
            size_t end = std::min(s.find('.', at), s.size());
            std::string n = at < s.size() ? s.substr(at, end - at) : std::string();
            at = std::min(end + 1, s.size());
            n.erase(0, n.find_first_not_of('0'));
            return n; // (compared as text, shorter first: any length)
        };
        std::string x = next(a, i), y = next(b, k);
        if (x != y) {
            return x.size() != y.size() ? x.size() > y.size() : x > y;
        }
    }
    return false;
}

void start(bool automated)
{
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
    {
        std::lock_guard lock(g_mutex);
        g_mods.clear();
        for (const auto& [name, folder] : assets::mods_loaded_folders()) {
            Entry e;
            if (read_mod(name, folder, &e)) {
                e.info.off = is_off(name);
                e.folder = folder;
                g_mods.push_back(std::move(e));
            }
        }
        g_generation++;
    }
    g_allowed = !automated || test_dir();
    check();
#else
    (void)automated;
#endif
}

std::vector<Info> list()
{
    std::lock_guard lock(g_mutex);
    std::vector<Info> out;
    for (const Entry& e : g_mods) {
        out.push_back(e.info);
    }
    return out;
}

unsigned generation()
{
    return g_generation.load();
}

bool enabled()
{
    const std::string v = config::get("mod-updates");
    return v != "off" && v != "false" && v != "no" && v != "0";
}

void enable(bool on)
{
    config::set("mod-updates", on ? "" : "off");
    check();
}

void enable_mod(const std::string& mod, bool on)
{
    std::string all;
    for (const std::string& o : off_list()) {
        if (lower(o) != lower(mod)) {
            all += (all.empty() ? "" : " | ") + o;
        }
    }
    if (!on) {
        all += (all.empty() ? "" : " | ") + mod;
    }
    config::set("mod-updates-off", all);
    check();
}

void check()
{
    std::lock_guard lock(g_mutex);
    bool any = false;
    const bool on = enabled() && g_allowed;
    for (Entry& e : g_mods) {
        e.info.off = is_off(e.info.mod);
        if (busy(e.info)) {
            continue;
        }
        const bool ask = on && !e.info.off && !e.info.site.empty();
        e.info.phase = ask ? Info::kWaiting : Info::kNone;
        any |= ask;
    }
    g_generation++;
    if (!any) {
        return;
    }
    if (g_checking) {
        g_again = true;
        return;
    }
    g_checking = true;
    std::thread(run).detach();
}

void update(const std::string& mod)
{
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
    Entry e;
    {
        std::lock_guard lock(g_mutex);
        auto at = std::find_if(g_mods.begin(), g_mods.end(), [&](const Entry& m) { return m.info.mod == mod; });
        if (at == g_mods.end() || at->info.phase != Info::kNewer || !at->info.can_update) {
            return;
        }
        at->info.phase = Info::kDownloading;
        at->info.error.clear();
        e = *at;
        g_generation++;
    }
    std::thread([e, mods = assets::mods_folder()] {
        const Info& i = e.info;
        const fs::path file = mod_update_folder(mods, i.mod) / "download.zip";
        std::error_code ec;
        fs::remove_all(file.parent_path(), ec);
        std::string why = get(e.archive, file, static_cast<size_t>(e.size), 1800);
        if (why.empty()) {
            why = check_download(file, e.size, e.sha256);
            if (why.empty()) {
                why = mod_stage(mods, i.mod, file, i.version, i.latest);
            }
        }
        if (!why.empty()) {
            fs::remove_all(file.parent_path(), ec);
        }
        ps2_log("[mods] %s %s: %s", i.title.c_str(), i.latest.c_str(), why.empty() ? "downloaded; the next start puts it in place" : ("couldn't update: " + why).c_str());
        std::lock_guard lock(g_mutex);
        for (Entry& at : g_mods) {
            if (at.info.mod == i.mod) {
                at.info.phase = why.empty() ? Info::kReady : Info::kNewer;
                at.info.error = clean(why, 200);
            }
        }
        g_generation++;
    }).detach();
#else
    (void)mod;
#endif
}

void dropped(const std::string& mod)
{
    std::lock_guard lock(g_mutex);
    for (Entry& e : g_mods) {
        if (e.info.mod == mod && e.info.phase == Info::kReady) {
            e.info.phase = Info::kNewer;
            g_generation++;
        }
    }
}

namespace {
const std::string kCatalogUrl = std::string("https://") + kCatalogSite + "/mods/index.json";
Catalog g_catalog;           // (g_mutex; its mods are g_offers')
std::vector<Offer> g_offers; // (g_mutex)
} // namespace

void catalog_ask()
{
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
    {
        std::lock_guard lock(g_mutex);
        if (g_catalog.state == Catalog::kAsking) {
            return;
        }
        g_catalog.state = Catalog::kAsking;
    }
    std::thread([] {
        const fs::path file = fs::u8path(ps2::exe_dir()) / ".mod-list" / "index.json";
        std::vector<Offer> offers;
        std::string why = get(kCatalogUrl, file, kFileMax, 20);
        if (why.empty() && !read_catalog(file, kCatalogUrl, &offers)) {
            why = "the list doesn't read";
        }
        std::error_code ec;
        fs::remove_all(file.parent_path(), ec);
        ps2_log("[mods] the mods at %s: %s", kCatalogSite, why.empty() ? (std::to_string(offers.size()) + " listed").c_str() : ("couldn't ask: " + why).c_str());
        std::lock_guard lock(g_mutex);
        g_catalog = {};
        g_catalog.state = why.empty() ? Catalog::kReady : Catalog::kFailed;
        g_catalog.error = clean(why, 200);
        for (const Offer& o : offers) {
            g_catalog.mods.push_back(o.mod);
        }
        g_offers = std::move(offers);
    }).detach();
#endif
}

Catalog catalog()
{
    std::lock_guard lock(g_mutex);
    return g_catalog;
}

std::string catalog_fetch(const std::string& id, const fs::path& out)
{
#ifdef IMOQ_HAVE_ASSETS
    Offer o;
    {
        std::lock_guard lock(g_mutex);
        auto at = std::find_if(g_offers.begin(), g_offers.end(), [&](const Offer& c) { return c.mod.id == id; });
        if (at == g_offers.end() || at->mod.too_new) {
            return "it isn't in the list";
        }
        o = *at;
    }
    std::string why = get(o.archive, out, static_cast<size_t>(o.mod.size), 1800);
    return why.empty() ? check_download(out, o.mod.size, o.sha256) : clean(why, 200);
#else
    (void)id, (void)out;
    return "not in this version";
#endif
}

int selftest()
{
    int bad = mod_install_selftest() + server_mods::selftest() + artwork::selftest();
    auto check_that = [&](bool ok, const char* what) {
        ps2_log("[mods-selftest] %s: %s", ok ? "ok" : "FAILED", what);
        bad += ok ? 0 : 1;
    };
    check_that(newer_version("1.10", "1.9") && newer_version("2", "1.9.9") && newer_version("1.0.1", "1.0"), "versions: numbers, not text");
    check_that(!newer_version("1.0", "1.0.0") && !newer_version("1.0.0", "1.0") && !newer_version("1.2", "1.10") && !newer_version("01.2", "1.2"), "versions: the same, older");
    check_that(valid_version("1") && valid_version("10.2.33") && !valid_version("") && !valid_version("1.") && !valid_version("1..2") && !valid_version("v1") && !valid_version("1.0-beta"), "versions: numbers and dots");
    check_that(host_of("https://Site.example/a.json") == "site.example" && host_of("http://site.example/a").empty() && host_of("https://known@other/a").empty() && host_of("https://a b/").empty()
            && host_of("file:///etc/passwd").empty() && host_of("https://").empty(),
        "addresses: https, no user names");
    check_that(mod_link::mod_of("aura://mod/aether") == "aether" && mod_link::mod_of("AURA://mod/my-mod_2/") == "my-mod_2" && mod_link::mod_of("aura://mod/").empty() && mod_link::mod_of("aura://mod/../x").empty()
            && mod_link::mod_of("aura://mod/a?b").empty() && mod_link::mod_of("aura://mod/https://x.example/a.zip").empty() && mod_link::mod_of("aura://other/a").empty() && mod_link::mod_of("").empty()
            && mod_link::mod_of("aura://mod/" + std::string(65, 'a')).empty(),
        "the website's links: a mod's name, nothing else");
#ifdef IMOQ_HAVE_ASSETS
    check_that(resolve("https://a.example/mods/x.json?1", "x.zip") == "https://a.example/mods/x.zip" && resolve("https://a.example/x.json", "https://b.example/x.zip") == "https://b.example/x.zip"
            && resolve("https://a.example/x.json", "http://b.example/x.zip").empty() && resolve("https://a.example/x.json", "file:///x").empty() && resolve("https://a.example/x.json", "//b/x.zip").empty(),
        "an archive's address: the file's own place, or https");
#endif
#ifdef IMOQ_HAVE_ASSETS
    {
        const fs::path file = fs::temp_directory_path() / "imoq-mod-list-test.json";
        const std::string sum(64, 'a');
        auto mod = [&](const char* id, const char* url, const char* more) {
            return std::string("{\"id\":\"") + id + "\",\"name\":\"A mod\",\"version\":\"1.0\",\"about\":\"What it is\",\"url\":\"" + url + "\",\"size\":9,\"sha256\":\"" + sum + "\"" + more + "}";
        };
        std::ofstream(file, std::ios::binary) << "{\"mods\":[" << mod("good", "good.zip", "") << "," << mod("../up", "up.zip", "") << "," << mod("away", "https://other.example/a.zip", "") << ","
                                              << mod("plain", "http://dothack.online/mods/p.zip", "") << "," << mod("later", "later.zip", ",\"needs\":999") << ",{\"id\":\"bare\"},7]}";
        std::vector<Offer> got, none;
        const bool read = read_catalog(file, kCatalogUrl, &got);
        std::ofstream(file, std::ios::binary | std::ios::trunc) << "{\"mods\":5}";
        const bool wrong = read_catalog(file, kCatalogUrl, &none);
        std::error_code ec;
        fs::remove(file, ec);
        check_that(read && got.size() == 2 && got[0].mod.id == "good" && got[0].archive == "https://dothack.online/mods/good.zip" && !got[0].mod.too_new && got[1].mod.too_new && !wrong && none.empty(),
            "the site's list: whole entries, plain names, the site's own files");
    }
#endif
    check_that(clean("a\x01\tb\nc", 99) == "abc" && clean("a\nb", 99, true) == "a\nb" && clean("ab\xC3\xA9", 3) == "ab", "text: no control characters, whole characters");
    return bad;
}

} // namespace host::mod_updates
