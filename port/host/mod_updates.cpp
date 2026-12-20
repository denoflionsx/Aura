#include "host/mod_updates.h"

#include "host/config_file.h"
#include "host/https_get.h"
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

struct Entry {
    Info info;
    std::string url;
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

// What its address gave, for the mod.
void read_latest(const fs::path& file, Info* i)
{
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
}
#endif

// Where a file comes from in a test: IMOQ_MOD_UPDATES_DIR's own, by its last name; nothing is asked of
// anyone then.
const char* test_dir()
{
    static const char* dir = std::getenv("IMOQ_MOD_UPDATES_DIR"); // IMOQ_MOD_UPDATES_DIR=DIR (testing): mods' update files are read from DIR by name (obsidian.json), not from their sites; automated runs check then too
    return dir && *dir ? dir : nullptr;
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
            if (e.info.site.empty() || is_off(e.info.mod) || !enabled()) {
                continue;
            }
            fs::path file;
            std::string why;
            if (test_dir()) {
                file = fs::u8path(test_dir()) / fs::u8path(e.url.substr(e.url.rfind('/') + 1));
            }
            else {
                file = work / ("latest" + std::to_string(n++) + ".json");
                why = https_get(e.url, file, kFileMax, 20);
            }
            Info i = e.info;
            i.latest = i.notes = i.page = i.error = {};
            if (why.empty()) {
                read_latest(file, &i);
            }
            else {
                i.phase = Info::kFailed;
                i.error = clean(why, 200);
            }
            ps2_log("[mods] %s %s: %s", i.title.c_str(), i.version.empty() ? "(no version)" : i.version.c_str(),
                i.phase == Info::kNewer ? (i.latest + " is out").c_str() : i.phase == Info::kCurrent ? "up to date" : ("couldn't check: " + i.error).c_str());
            std::lock_guard lock(g_mutex);
            for (Entry& at : g_mods) {
                if (at.info.mod == i.mod && !at.info.off) {
                    at.info = i;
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

int selftest()
{
    int bad = 0;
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
    check_that(clean("a\x01\tb\nc", 99) == "abc" && clean("a\nb", 99, true) == "a\nb" && clean("ab\xC3\xA9", 3) == "ab", "text: no control characters, whole characters");
    return bad;
}

} // namespace host::mod_updates
