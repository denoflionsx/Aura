// See artwork.h. packs/installed.json says what's here:
//   {"packs": [{"id", "title", "on", "removed", "parts": [{"file", "size", "sha256", "order", "for", "time"}]}]}
// A part's file has its checksum in its name, so an update's never takes the place of one that's mounted.
#include "host/artwork.h"

#include "host/https_get.h"
#include "host/mod_updates.h"
#include "host/sha256.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#include "assets/language.h"
#include "ps2/cdvd.h"
#include "ps2/status.h"
#include "ps2/zip.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <thread>

namespace fs = std::filesystem;

namespace host::artwork {

#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)

namespace {

constexpr const char* kUrl = "https://dothack.online/packs/index.json";
constexpr int kFormat = 1; // what of the list this game understands
constexpr size_t kListMax = 256 * 1024;
constexpr uint64_t kPartMax = 2ull << 30;
constexpr uint64_t kSpare = 256ull << 20; // left free on the disk

struct Part {
    std::string file, url, sha256;
    uint64_t size = 0;
    int order = 0;
    std::vector<std::string> only; // "for": none: every game's; "french": that language; "disc:korean": that region's game
    long long time = 0;            // (installed: the file's, when it was last checked)
};
struct Entry {
    std::string id, title, about;
    bool too_new = false;
    std::vector<Part> parts;
};
struct Installed {
    std::string id, title;
    bool on = true, removed = false;
    std::vector<Part> parts;
    bool loaded = false;
    std::vector<std::string> mounted; // (checksums)
};

std::mutex g_mutex;
fs::path g_root;
std::string g_disc = "english";
std::vector<Entry> g_listed;
std::vector<Installed> g_installed;
List::State g_state = List::kNone;
std::string g_error;
struct Work {
    std::string id;
    Pack::State state = Pack::kWaiting;
    std::string error;
    uint64_t got = 0; // of the part being fetched
};
std::vector<Work> g_work; // the ones waiting or running first asked first; paused and failed ones too
bool g_running = false;
std::atomic<bool> g_stop { false };

const char* url()
{
#if IMOQ_TEST_SWITCHES
    // IMOQ_TEST_ARTWORK_URL=URL (testing): the artwork's list from there; http://127.0.0.1:PORT/ works too
    if (const char* e = std::getenv("IMOQ_TEST_ARTWORK_URL"); e && *e) {
        return e;
    }
#endif
    return kUrl;
}

bool plain_name(const std::string& s, size_t most)
{
    return !s.empty() && s.size() <= most && s[0] != '.' && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_.") == std::string::npos;
}

std::string language()
{
    for (size_t i = 0; i < assets::language_count(); i++) {
        const assets::LanguageOption o = assets::language_option(i);
        if (o.selected) {
            return o.id;
        }
    }
    return g_disc;
}

bool is_disc(const std::string& s) { return s.rfind("disc:", 0) == 0; }

// Whether a part is for this game: its disc's region and `language` (empty: any language, as the player can
// change it while the game runs).
bool fits(const Part& p, const std::string& disc, const std::string& language)
{
    return p.only.empty() || std::any_of(p.only.begin(), p.only.end(), [&](const std::string& s) {
        return is_disc(s) ? s.substr(5) == disc : language.empty() || s == language;
    });
}

// A file (lower case) of a part for every region that would put the US game's words on this disc: the
// illustrated bosses (their attacks' names) and cutscenes (the credits, title cards) were made from the US
// files. The game's own are used there, unless the list has a part made for the disc.
bool other_words(const Part& p, const std::string& disc, const std::string& path)
{
    if ((disc != "japanese" && disc != "korean") || std::any_of(p.only.begin(), p.only.end(), is_disc)) {
        return false;
    }
    return path.rfind("data/boss/", 0) == 0 || path.rfind("stream/setup/", 0) == 0;
}

fs::path local_name(const Part& p)
{
    return p.file.substr(0, p.file.size() - 4) + "." + p.sha256.substr(0, 8) + ".zip";
}
fs::path part_path(const std::string& id, const Part& p) { return g_root / id / local_name(p); }
// A pack's parts wait there until all of them have arrived: NAME.part, then NAME.done once it's checked.
fs::path done_path(const Part& p) { return g_root / ".downloading" / (p.sha256.substr(0, 32) + ".done"); }
fs::path partial_path(const Part& p) { return g_root / ".downloading" / (p.sha256.substr(0, 32) + ".part"); }

long long time_of(const fs::path& file)
{
    std::error_code ec;
    const auto t = fs::last_write_time(file, ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}

bool same_size(const fs::path& file, uint64_t size)
{
    std::error_code ec;
    return fs::file_size(file, ec) == size && !ec;
}

// How much of a part has arrived.
uint64_t arrived(const std::string& id, const Part& p)
{
    if (same_size(part_path(id, p), p.size) || same_size(done_path(p), p.size)) {
        return p.size;
    }
    std::error_code ec;
    const uint64_t here = fs::file_size(partial_path(p), ec);
    return ec ? 0 : std::min(here, p.size);
}

bool matches(const fs::path& file, const Part& p)
{
    Sha256 h;
    return same_size(file, p.size) && sha256_add_file(&h, file) && h.hex() == p.sha256;
}

bool read_part(const assets::Json& j, Part* p)
{
    p->file = j.at("file").str();
    p->sha256 = j.at("sha256").str();
    p->size = static_cast<uint64_t>(j.at("size").as_int());
    p->order = static_cast<int>(j.at("order").as_int());
    if (const assets::Json* only = j.find("for")) {
        for (const assets::Json& s : only->items()) {
            p->only.push_back(s.str());
        }
    }
    if (const assets::Json* t = j.find("time")) {
        p->time = t->as_int();
    }
    return plain_name(p->file, 80) && p->file.size() > 4 && p->file.compare(p->file.size() - 4, 4, ".zip") == 0 && p->sha256.size() == 64
        && p->sha256.find_first_not_of("0123456789abcdef") == std::string::npos && p->size > 0 && p->size <= kPartMax;
}

std::string read_text(const fs::path& file)
{
    std::ifstream f(file, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), {} };
}

// A part's address: beside the list, or https of its own.
std::string address(const std::string& list_url, const std::string& url, const std::string& file)
{
    if (url.empty() || plain_name(url, 100)) {
        return list_url.substr(0, list_url.rfind('/') + 1) + (url.empty() ? file : url);
    }
    return url.rfind("https://", 0) == 0 ? url : std::string();
}

bool read_list(const std::string& text, const std::string& list_url, std::vector<Entry>* out)
{
    try {
        const assets::Json all = assets::parse(text);
        for (const assets::Json& j : all.at("packs").items()) {
            Entry e;
            e.id = j.at("id").str();
            e.title = j.at("name").str().substr(0, 40);
            e.about = j.at("about").str().substr(0, 400);
            const assets::Json* format = j.find("format");
            e.too_new = format && format->as_int() > kFormat;
            if (!plain_name(e.id, 40) || e.title.empty()) {
                continue;
            }
            bool whole = true;
            if (!e.too_new) {
                for (const assets::Json& p : j.at("parts").items()) {
                    Part part;
                    whole = whole && read_part(p, &part);
                    const assets::Json* u = p.find("url");
                    part.url = address(list_url, u ? u->str() : "", part.file);
                    whole = whole && !part.url.empty();
                    e.parts.push_back(std::move(part));
                }
            }
            if (whole && (e.too_new || !e.parts.empty())) {
                out->push_back(std::move(e));
            }
        }
        return true;
    }
    catch (const std::exception&) {
        return false;
    }
}

void read_installed()
{
    g_installed.clear();
    const std::string text = read_text(g_root / "installed.json");
    if (text.empty()) {
        return;
    }
    try {
        const assets::Json all = assets::parse(text);
        for (const assets::Json& j : all.at("packs").items()) {
            Installed i;
            i.id = j.at("id").str();
            i.title = j.at("title").str();
            i.on = j.at("on").as_bool();
            i.removed = j.at("removed").as_bool();
            bool whole = plain_name(i.id, 40);
            for (const assets::Json& p : j.at("parts").items()) {
                Part part;
                whole = read_part(p, &part) && whole;
                i.parts.push_back(std::move(part));
            }
            if (whole) {
                g_installed.push_back(std::move(i));
            }
        }
    }
    catch (const std::exception& e) {
        ps2_log("[artwork] installed.json doesn't read: %s", e.what());
    }
}

bool write_installed()
{
    assets::Json packs = assets::Json::array();
    for (const Installed& i : g_installed) {
        assets::Json j = assets::Json::object(), parts = assets::Json::array();
        j.set("id", i.id);
        j.set("title", i.title);
        j.set("on", i.on);
        j.set("removed", i.removed);
        for (const Part& p : i.parts) {
            assets::Json q = assets::Json::object(), only = assets::Json::array();
            q.set("file", p.file);
            q.set("size", static_cast<long long>(p.size));
            q.set("sha256", p.sha256);
            q.set("order", p.order);
            for (const std::string& s : p.only) {
                only.push(s);
            }
            q.set("for", only);
            q.set("time", p.time);
            parts.push(q);
        }
        j.set("parts", parts);
        packs.push(j);
    }
    assets::Json all = assets::Json::object();
    all.set("packs", packs);
    std::error_code ec;
    fs::create_directories(g_root, ec);
    const fs::path file = g_root / "installed.json", part = g_root / "installed.json.part";
    {
        std::ofstream f(part, std::ios::binary);
        f << assets::dumps(all);
        f.flush();
        if (!f.good()) {
            return false;
        }
    }
    fs::rename(part, file, ec);
    if (ec) {
        ps2_log("[artwork] %s can't be written: %s", file.u8string().c_str(), ec.message().c_str());
    }
    return !ec;
}

Installed* installed(const std::string& id)
{
    auto at = std::find_if(g_installed.begin(), g_installed.end(), [&](const Installed& i) { return i.id == id; });
    return at == g_installed.end() ? nullptr : &*at;
}
const Entry* listed(const std::string& id)
{
    auto at = std::find_if(g_listed.begin(), g_listed.end(), [&](const Entry& e) { return e.id == id; });
    return at == g_listed.end() ? nullptr : &*at;
}
Work* work(const std::string& id)
{
    auto at = std::find_if(g_work.begin(), g_work.end(), [&](const Work& w) { return w.id == id; });
    return at == g_work.end() ? nullptr : &*at;
}
bool has(const Installed* i, const Part& p)
{
    return i && std::any_of(i->parts.begin(), i->parts.end(), [&](const Part& q) { return q.sha256 == p.sha256; });
}

// What of the list's pack this game needs: its own region's and language's parts, and the other languages'
// it already had, in their newest form.
std::vector<Part> wanted(const Entry& e, const Installed* i, const std::string& lang)
{
    std::vector<Part> out;
    for (const Part& p : e.parts) {
        const bool had = i && std::any_of(i->parts.begin(), i->parts.end(), [&](const Part& q) { return q.file == p.file; });
        if (fits(p, g_disc, lang) || had) {
            out.push_back(p);
        }
    }
    return out;
}

// The files that no installed pack has, deleted; not the ones mounted now.
void sweep()
{
    std::set<fs::path> keep;
    for (const Installed& i : g_installed) {
        for (const Part& p : i.parts) {
            keep.insert(fs::path(i.id) / local_name(p));
        }
    }
    std::error_code ec;
    for (const auto& folder : fs::directory_iterator(g_root, ec)) {
        const std::string id = folder.path().filename().u8string();
        if (!folder.is_directory(ec) || !plain_name(id, 40)) {
            continue; // (.downloading; what the player put there)
        }
        std::vector<fs::path> gone;
        for (const auto& file : fs::directory_iterator(folder.path(), ec)) {
            const std::string name = file.path().filename().u8string();
            const bool ours = name.size() > 13 && name.compare(name.size() - 4, 4, ".zip") == 0 && name[name.size() - 13] == '.'; // (NAME.12345678.zip)
            if (ours && !keep.count(fs::path(id) / file.path().filename())) {
                gone.push_back(file.path());
            }
        }
        for (const fs::path& file : gone) {
            std::error_code why;
            if (fs::remove(file, why)) {
                ps2_log("[artwork] deleted %s", file.filename().u8string().c_str());
            }
        }
        fs::remove(folder.path(), ec); // (only when it's empty)
    }
}

std::string megabytes(uint64_t n)
{
    char s[32];
    std::snprintf(s, sizeof s, "%.0f MB", static_cast<double>(n) / 1e6);
    return s;
}

// What's left of downloads the list no longer has.
void sweep_downloads()
{
    std::set<fs::path> keep;
    for (const Entry& e : g_listed) {
        for (const Part& p : e.parts) {
            keep.insert(partial_path(p).filename());
            keep.insert(done_path(p).filename());
        }
    }
    std::error_code ec;
    std::vector<fs::path> gone;
    for (const auto& file : fs::directory_iterator(g_root / ".downloading", ec)) {
        if (!keep.count(file.path().filename())) {
            gone.push_back(file.path());
        }
    }
    for (const fs::path& file : gone) {
        fs::remove(file, ec);
    }
}

// One part, whole and checked; empty when it's there. Stopped: "stopped".
std::string fetch(const std::string& id, const Part& p)
{
    const fs::path to = done_path(p), part = partial_path(p);
    std::error_code ec;
    if (arrived(id, p) == p.size && !same_size(part, p.size)) {
        return ""; // (it was checked before it got its name)
    }
    auto progress = [&](Pack::State state) {
        std::error_code e;
        const auto size = fs::file_size(part, e);
        std::lock_guard lock(g_mutex);
        if (Work* w = work(id)) {
            w->got = e ? 0 : std::min<uint64_t>(size, p.size);
            w->state = state;
        }
    };
    for (int again = 0, damaged = 0;;) {
        if (g_stop) {
            return "stopped";
        }
        uint64_t before = fs::file_size(part, ec);
        if (ec) {
            before = 0;
        }
        if (before > p.size) {
            fs::remove(part, ec);
            before = 0;
        }
        progress(Pack::kDownloading);
        std::string why;
        if (before < p.size) {
            why = https_resume(p.url, part, p.size, [&] {
                progress(Pack::kDownloading);
                return !g_stop;
            });
        }
        if (g_stop) {
            return "stopped";
        }
        if (same_size(part, p.size)) {
            progress(Pack::kChecking);
            if (matches(part, p)) {
                fs::rename(part, to, ec);
                return ec ? "the packs folder can't be written to: " + ec.message() : "";
            }
            fs::remove(part, ec);
            if (++damaged == 2) {
                return "the download doesn't match its checksum";
            }
            continue;
        }
        uint64_t after = fs::file_size(part, ec);
        again = !ec && after > before ? 0 : again + 1; // (as long as it gets further, it goes on)
        ps2_log("[artwork] %s: %s at %s of %s", p.file.c_str(), why.empty() ? "the download stopped early" : why.c_str(), megabytes(ec ? 0 : after).c_str(), megabytes(p.size).c_str());
        if (again == 4) {
            return why.empty() ? "the download stopped early" : why;
        }
        for (int i = 0; i < 20 && !g_stop; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

std::string get_pack(const std::string& id)
{
    Entry e;
    std::vector<Part> parts;
    {
        std::lock_guard lock(g_mutex);
        const Entry* at = listed(id);
        if (!at || at->too_new) {
            return "it isn't in the list";
        }
        e = *at;
        parts = wanted(e, installed(id), language());
    }
    std::error_code ec;
    fs::create_directories(g_root / ".downloading", ec);
    uint64_t need = 0;
    for (const Part& p : parts) {
        need += p.size - arrived(id, p);
    }
    const uint64_t room = free_space();
    if (need && room < need + kSpare) {
        return "the disk has " + megabytes(room) + " free, and it needs " + megabytes(need + kSpare);
    }
    for (const Part& p : parts) {
        const std::string why = fetch(id, p);
        if (!why.empty()) {
            return why;
        }
    }
    fs::create_directories(g_root / id, ec);
    for (Part& p : parts) {
        const fs::path to = part_path(id, p);
        if (!same_size(to, p.size)) {
            fs::rename(done_path(p), to, ec);
            if (ec) {
                return "the packs folder can't be written to: " + ec.message();
            }
        }
        p.time = time_of(to);
    }
    std::lock_guard lock(g_mutex);
    Installed* i = installed(id);
    if (!i) {
        g_installed.push_back({});
        i = &g_installed.back();
        i->id = id;
    }
    i->title = e.title;
    i->on = true;
    i->removed = false;
    i->parts = parts;
    return write_installed() ? "" : "the packs folder can't be written to";
}

void run()
{
    for (;;) {
        std::string id;
        {
            std::lock_guard lock(g_mutex);
            auto next = std::find_if(g_work.begin(), g_work.end(), [](const Work& w) { return w.state == Pack::kWaiting; });
            if (next == g_work.end()) {
                g_running = false;
                return;
            }
            next->state = Pack::kDownloading;
            id = next->id;
            g_stop = false;
        }
        const std::string why = get_pack(id);
        ps2_log("[artwork] %s: %s", id.c_str(), why.empty() ? "downloaded; the next start loads it" : why.c_str());
        std::lock_guard lock(g_mutex);
        if (why.empty()) {
            g_work.erase(std::remove_if(g_work.begin(), g_work.end(), [&](const Work& w) { return w.id == id; }), g_work.end());
        }
        else if (Work* w = work(id)) {
            w->state = why == "stopped" ? Pack::kPaused : Pack::kFailed;
            w->error = why;
        }
    }
}

} // namespace

bool available()
{
    return !g_root.empty();
}

int mount(const fs::path& mods)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard lock(g_mutex);
    g_root = fs::absolute(mods).parent_path() / "packs";
    g_disc = assets::language_disc();
    std::error_code ec;
    if (!fs::is_directory(g_root, ec)) {
        return 0;
    }
    read_installed();
    const size_t before = g_installed.size();
    g_installed.erase(std::remove_if(g_installed.begin(), g_installed.end(), [](const Installed& i) { return i.removed; }), g_installed.end());
    bool changed = g_installed.size() != before;
    if (!changed || write_installed()) {
        sweep();
        changed = false;
    }
    struct Mounted {
        const Installed* pack;
        Part* part;
    };
    std::vector<Mounted> all;
    for (Installed& i : g_installed) {
        for (Part& p : i.parts) {
            if (i.on && fits(p, g_disc, "")) {
                all.push_back({ &i, &p });
            }
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Mounted& a, const Mounted& b) { return a.part->order < b.part->order; });
    int count = 0;
    std::set<std::string> lost;
    for (const Mounted& m : all) {
        const fs::path file = part_path(m.pack->id, *m.part);
        // Checked when it was downloaded; again when the file isn't the one that was. Only what's known to be
        // the official artwork may differ from other players' online.
        const long long time = time_of(file);
        if (!same_size(file, m.part->size) || time != m.part->time) {
            ps2::status_set("Checking " + m.pack->title);
            if (!matches(file, *m.part)) {
                // (out of the record, so the page offers it again)
                ps2_log("[artwork] %s is missing or damaged: dropped", file.u8string().c_str());
                fs::remove(file, ec);
                lost.insert(m.part->sha256);
                changed = true;
                continue;
            }
            m.part->time = time;
            changed = true;
        }
        if (ps2::cdvd_mount_archive(file, true, [&](const std::string& path) { return other_words(*m.part, g_disc, path); })) {
            const_cast<Installed*>(m.pack)->loaded = true;
            const_cast<Installed*>(m.pack)->mounted.push_back(m.part->sha256);
            count++;
        }
    }
    for (Installed& i : g_installed) {
        i.parts.erase(std::remove_if(i.parts.begin(), i.parts.end(), [&](const Part& p) { return lost.count(p.sha256) != 0; }), i.parts.end());
    }
    if (changed) {
        write_installed();
    }
    return count;
}

void ask()
{
    {
        std::lock_guard lock(g_mutex);
        if (g_root.empty() || g_state == List::kAsking) {
            return;
        }
        g_state = List::kAsking;
    }
    std::thread([] {
        const std::string from = url();
        const fs::path file = g_root / ".list" / "index.json";
        std::vector<Entry> packs;
        std::string why = https_get(from, file, kListMax, 20);
        if (why.empty() && !read_list(read_text(file), from, &packs)) {
            why = "the list doesn't read";
        }
        std::error_code ec;
        fs::remove_all(file.parent_path(), ec);
        fs::remove(g_root, ec); // (only when it's empty)
        ps2_log("[artwork] the list: %s", why.empty() ? (std::to_string(packs.size()) + " packs").c_str() : why.c_str());
        std::lock_guard lock(g_mutex);
        g_state = why.empty() ? List::kReady : List::kFailed;
        g_error = why;
        if (why.empty()) {
            g_listed = std::move(packs);
            if (!g_running) {
                sweep_downloads();
            }
        }
    }).detach();
}

List list()
{
    std::lock_guard lock(g_mutex);
    List out;
    out.state = g_state;
    out.error = g_error;
    const std::string lang = language();
    auto add = [&](const std::string& id, const Entry* e, const Installed* i) {
        Pack p;
        p.id = id;
        p.title = e ? e->title : i->title;
        p.about = e ? e->about : "";
        p.too_new = e && e->too_new;
        const std::vector<Part> parts = e && !e->too_new ? wanted(*e, i, lang) : i ? i->parts : std::vector<Part>();
        for (const Part& q : parts) {
            p.size += q.size;
            if (!has(i, q)) {
                p.left += q.size - arrived(id, q);
                p.update = i != nullptr;
            }
        }
        if (i) {
            p.installed = true;
            p.on = i->on;
            p.loaded = i->loaded;
            p.removed = i->removed;
            std::vector<std::string> next;
            for (const Part& q : i->parts) {
                if (i->on && !i->removed && fits(q, g_disc, "")) {
                    next.push_back(q.sha256);
                }
            }
            std::vector<std::string> now = i->mounted;
            std::sort(next.begin(), next.end());
            std::sort(now.begin(), now.end());
            p.stale = next != now;
        }
        if (const Work* w = work(id)) {
            p.state = w->state;
            p.error = w->error;
        }
        else if (!i && p.left < p.size) {
            p.state = Pack::kPaused; // (the game was closed)
        }
        out.packs.push_back(std::move(p));
    };
    for (const Entry& e : g_listed) {
        add(e.id, &e, installed(e.id));
    }
    for (const Installed& i : g_installed) {
        if (!listed(i.id)) {
            add(i.id, nullptr, &i);
        }
    }
    return out;
}

void download(const std::string& id)
{
    std::lock_guard lock(g_mutex);
    if (!listed(id)) {
        return;
    }
    if (Work* w = work(id)) {
        if (w->state == Pack::kPaused || w->state == Pack::kFailed) {
            w->state = Pack::kWaiting;
            w->error.clear();
        }
    }
    else {
        g_work.push_back({ id, Pack::kWaiting, "", 0 });
    }
    if (!g_running) {
        g_running = true;
        std::thread(run).detach();
    }
}

void pause(const std::string& id)
{
    std::lock_guard lock(g_mutex);
    if (Work* w = work(id)) {
        if (w->state == Pack::kWaiting) {
            w->state = Pack::kPaused;
        }
        else if (w->state != Pack::kPaused && w->state != Pack::kFailed) {
            g_stop = true;
        }
    }
}

void enable(const std::string& id, bool on)
{
    std::lock_guard lock(g_mutex);
    if (Installed* i = installed(id)) {
        i->on = on;
        write_installed();
    }
}

void remove(const std::string& id, bool yes)
{
    std::lock_guard lock(g_mutex);
    if (yes) {
        std::error_code ec;
        if (const Entry* e = listed(id)) {
            for (const Part& p : e->parts) {
                fs::remove(partial_path(p), ec);
                fs::remove(done_path(p), ec);
            }
        }
        g_work.erase(std::remove_if(g_work.begin(), g_work.end(), [&](const Work& w) { return w.id == id && (w.state == Pack::kPaused || w.state == Pack::kFailed); }), g_work.end());
    }
    Installed* i = installed(id);
    if (!i) {
        return;
    }
    i->removed = yes;
    if (yes && !i->loaded) {
        g_installed.erase(g_installed.begin() + (i - g_installed.data()));
        write_installed();
        sweep();
        return;
    }
    write_installed(); // (its files are open: the next start deletes them)
}

uint64_t free_space()
{
    std::error_code ec;
    fs::path at = g_root;
    while (!fs::exists(at, ec) && at.has_parent_path() && at != at.parent_path()) {
        at = at.parent_path();
    }
    const auto s = fs::space(at, ec);
    return ec ? 0 : s.available;
}

int selftest()
{
    int bad = 0;
    auto check = [&](bool ok, const char* what) {
        ps2_log("[artwork-selftest] %s: %s", ok ? "ok" : "FAILED", what);
        bad += ok ? 0 : 1;
    };
    const std::string sum(64, 'a');
    auto part = [&](const char* file, const char* more) { return std::string("{\"file\":\"") + file + "\",\"size\":9,\"order\":1,\"sha256\":\"" + sum + "\"" + more + "}"; };
    auto pack = [&](const char* id, const std::string& parts, const char* more = "") {
        return std::string("{\"id\":\"") + id + "\",\"name\":\"A pack\",\"about\":\"What it is\"" + more + ",\"parts\":[" + parts + "]}";
    };
    std::vector<Entry> got;
    const std::string text = "{\"packs\":[" + pack("good", part("a.zip", ",\"url\":\"a.12345678.zip\"") + "," + part("b.zip", ",\"url\":\"https://other.example/b.zip\",\"for\":[\"disc:korean\"]")) + "," + pack("../up", part("a.zip", "")) + ","
        + pack("away", part("../a.zip", "")) + "," + pack("plain", part("a.zip", ",\"url\":\"http://other.example/a.zip\"")) + "," + pack("later", "", ",\"format\":99") + "]}";
    check(read_list(text, "https://site.example/packs/index.json", &got) && got.size() == 2 && got[0].id == "good" && got[1].too_new, "the list: only whole packs with plain names and https");
    check(got.size() == 2 && got[0].parts[0].url == "https://site.example/packs/a.12345678.zip" && got[0].parts[1].url == "https://other.example/b.zip", "a part's address: beside the list, or its own");
    check(!read_list("{", "https://x/", &got) && !read_list("{}", "https://x/", &got), "a list that isn't one");
    Part p;
    check(fits(p, "english", "english"), "parts for every game");
    p.only = { "disc:korean" };
    check(!fits(p, "english", "korean") && fits(p, "korean", "english") && !fits(p, "english", ""), "a region's part: only with its disc");
    p.only = { "pal", "french" };
    check(fits(p, "english", "french") && !fits(p, "pal", "english") && fits(p, "english", ""), "a language's part: with the language, whatever the disc");
    p.only = {};
    check(other_words(p, "japanese", "data/boss/x01.ccs") && other_words(p, "korean", "stream/setup/str2070e"), "the US words of bosses and cutscenes: not on a Japanese or Korean disc");
    check(!other_words(p, "japanese", "data/spc/cbr1body.ccs") && !other_words(p, "japanese", "textures/0123456789abcdef.png"), "... the rest of the artwork is");
    check(!other_words(p, "english", "data/boss/x01.ccs") && !other_words(p, "pal", "stream/setup/str2070e"), "... and all of it on US and European discs");
    p.only = { "disc:japanese" };
    check(!other_words(p, "japanese", "data/boss/x01.ccs"), "a part made for the disc: whole");
    return bad;
}

#else

bool available() { return false; }
int mount(const fs::path&) { return 0; }
void ask() {}
List list() { return {}; }
void download(const std::string&) {}
void pause(const std::string&) {}
void enable(const std::string&, bool) {}
void remove(const std::string&, bool) {}
uint64_t free_space() { return 0; }
int selftest() { return 0; }

#endif

} // namespace host::artwork
