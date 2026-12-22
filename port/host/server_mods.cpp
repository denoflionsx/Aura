#include "host/server_mods.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "host/config_file.h"
#include "host/sha256.h"
#include "net/online.h"
#include "pc_loc.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/zip.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace host::server_mods {

namespace {

constexpr uint64_t kMostUnpacked = uint64_t(1) << 30;
constexpr size_t kKept = 6; // servers' mods kept, the last used

fs::path g_mods; // the mods folder
bool g_playing = false;

std::mutex g_mutex;
std::thread g_thread;
bool g_checking = false; // (g_mutex, as what follows)
bool g_checked = false;
std::string g_why;       // why what came can't be used
fs::path g_ready;        // the folder it's in
bool g_restarting = false;

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

fs::path servers()
{
    return g_mods / ".servers";
}

bool is_sha256(const std::string& s)
{
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// Whether a server may send a file (mmo/server/src/share.rs sends no others): data the game's own
// readers take, never a script, a program or one of the disc's packed files.
bool may_send(const std::string& path)
{
    const std::string p = lower(path);
    if (p.find('\\') != std::string::npos) {
        return false;
    }
    const auto slashes = std::count(p.begin(), p.end(), '/');
    const bool json = p.size() > 5 && p.compare(p.size() - 5, 5, ".json") == 0;
    if (p == "weapons.json" || p == "bodies.json") {
        return true;
    }
    if (p.rfind("text/", 0) == 0) {
        return slashes == 1 && json;
    }
    const assets::ModClass c = assets::mod_class(p);
    return (c == assets::ModClass::Shared || c == assets::ModClass::Visual)
        && ((p.rfind("data/data.bin/", 0) == 0 && slashes >= 4) || (p.rfind("stream/", 0) == 0 && slashes >= 3));
}

struct Unpacked {
    std::vector<fs::path> folders;
    std::vector<std::string> names;
};

// A set's folders and names, by its list ("mods.txt": the names, a line each, written last).
bool read_set(const fs::path& dir, Unpacked* out)
{
    std::ifstream f(dir / "mods.txt");
    std::string line;
    while (std::getline(f, line)) {
        const fs::path folder = dir / std::to_string(out->folders.size());
        std::error_code ec;
        if (!fs::is_directory(folder, ec)) {
            return false;
        }
        out->folders.push_back(folder);
        out->names.push_back(line);
    }
    return !out->folders.empty();
}

// The names in share.json's "mods" aren't needed for anything but showing: the offer's, by commas.
std::vector<std::string> split(const std::string& names, size_t count)
{
    std::vector<std::string> v;
    size_t at = 0;
    while (v.size() + 1 < count && at < names.size()) {
        size_t end = names.find(", ", at);
        if (end == std::string::npos) {
            break;
        }
        v.push_back(names.substr(at, end - at));
        at = end + 2;
    }
    v.push_back(names.substr(std::min(at, names.size())));
    v.resize(count, "?");
    for (std::string& n : v) {
        std::replace_if(n.begin(), n.end(), [](unsigned char c) { return c < 0x20; }, ' ');
    }
    return v;
}

// The archive checked and unpacked into .servers/SHA. Empty when it worked, else why not.
std::string unpack(const std::vector<uint8_t>& data, const net::ModsOffer& offer, fs::path* ready)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    if (!is_sha256(offer.sha256)) {
        return "a bad checksum";
    }
    Sha256 sum;
    sum.add(data.data(), data.size());
    if (sum.hex() != offer.sha256) {
        return "what came isn't what the server said it would send";
    }
    const fs::path dir = servers() / offer.sha256.substr(0, 32), tmp = servers() / (offer.sha256.substr(0, 32) + ".tmp"), file = servers() / "download.zip";
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        f.close();
        if (!f) {
            fs::remove(file, ec);
            return "it can't be written (disk full?)";
        }
    }
    auto work = [&]() -> std::string {
        ps2::ZipReader zip;
        if (!zip.open(file)) {
            return "it isn't a readable archive";
        }
        // everything looked at before anything is written
        uint64_t total = 0;
        size_t count = 0;
        std::vector<std::pair<const ps2::ZipReader::Entry*, fs::path>> files;
        for (const auto& e : zip.entries()) {
            if (e.name == "share.json") {
                continue;
            }
            const size_t slash = e.name.find('/');
            const std::string number = e.name.substr(0, slash);
            if (slash == std::string::npos || number.empty() || number.size() > 3 || number.find_first_not_of("0123456789") != std::string::npos
                || std::to_string(std::atoi(number.c_str())) != number || !may_send(e.name.substr(slash + 1))) {
                return "it holds a file a server can't send (" + e.name.substr(0, 80) + ")";
            }
            count = std::max(count, static_cast<size_t>(std::atoi(number.c_str())) + 1);
            total += e.size;
            files.push_back({ &e, tmp / number / assets::safe_relative(e.name.substr(slash + 1)) });
        }
        if (total > kMostUnpacked) {
            return "it's too large";
        }
        if (files.empty()) {
            return "it holds nothing";
        }
        for (const auto& [e, to] : files) {
            std::vector<uint8_t> bytes;
            if (!zip.extract(*e, &bytes) || bytes.size() != e->size) {
                return "a file in it doesn't read";
            }
            fs::create_directories(to.parent_path(), ec);
            std::ofstream f(to, std::ios::binary);
            f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            f.close();
            if (!f) {
                return "it can't be written (disk full, or the path too long?)";
            }
        }
        std::vector<fs::path> folders;
        for (size_t i = 0; i < count; i++) {
            folders.push_back(tmp / std::to_string(i));
            if (!fs::is_directory(folders.back(), ec)) {
                return "a mod is missing from it";
            }
        }
        // the server takes a game with this fingerprint: it has to be the one these files give
        if (assets::content_id_with(folders) != offer.fingerprint) {
            return "its files aren't the ones the server plays with";
        }
        std::ofstream list(tmp / "mods.txt");
        for (const std::string& n : split(offer.mods, count)) {
            list << n << '\n';
        }
        list.close();
        return list ? std::string() : "it can't be written (disk full?)";
    };
    std::string why;
    try {
        why = work();
    }
    catch (const std::exception& e) {
        why = e.what();
    }
    fs::remove(file, ec);
    if (why.empty()) {
        fs::remove_all(dir, ec);
        fs::rename(tmp, dir, ec);
        if (ec) {
            why = "it can't be put in place (" + ec.message() + ")";
        }
    }
    if (!why.empty()) {
        fs::remove_all(tmp, ec);
        return why;
    }
    *ready = dir;
    return {};
}

// Only the sets played last are kept.
void sweep()
{
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, fs::path>> sets;
    for (const auto& e : fs::directory_iterator(servers(), ec)) {
        std::error_code no_time;
        const auto when = fs::last_write_time(e.path() / "mods.txt", no_time);
        if (e.is_directory(ec) && !no_time) {
            sets.push_back({ when, e.path() });
        }
    }
    std::sort(sets.begin(), sets.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = kKept; i < sets.size(); i++) {
        fs::remove_all(sets[i].second, ec);
    }
}

// What the next start plays: "key<TAB>value" lines.
bool leave_note(const fs::path& set, const net::Config* join)
{
    std::error_code ec;
    fs::create_directories(servers(), ec);
    std::ofstream f(servers() / "next.txt", std::ios::trunc);
    auto line = [&](const char* key, std::string value) {
        std::replace_if(value.begin(), value.end(), [](unsigned char c) { return c < 0x20; }, ' ');
        f << key << '\t' << value << '\n';
    };
    if (!set.empty()) {
        line("set", set.filename().u8string());
    }
    if (join) {
        line("address", join->address);
        line("port", std::to_string(join->port));
        line("name", join->name);
        line("lobby", join->lobby_session ? join->lobby : std::string());
        line("session", std::to_string(join->lobby_session));
        line("listed", join->listed_server);
    }
    f.close();
    return static_cast<bool>(f);
}

bool restart(const fs::path& set, bool joins)
{
    const net::Config to = online::session_config();
    if (!leave_note(set, joins ? &to : nullptr)) {
        return false;
    }
    ps2_log("[mods] starting again with %s", set.empty() ? "the player's own mods" : "the server's mods");
    config::request_restart();
    return true;
}

} // namespace

Playing take(const fs::path& mods, net::Config* join, bool* joins)
{
    ps2::HostAllocScope host_alloc;
    g_mods = mods;
    g_playing = false;
    *joins = false;
    Playing p;
    std::error_code ec;
    const fs::path note = servers() / "next.txt";
    std::map<std::string, std::string> v;
    {
        std::ifstream f(note);
        std::string line;
        while (std::getline(f, line)) {
            if (size_t tab = line.find('\t'); tab != std::string::npos) {
                v[line.substr(0, tab)] = line.substr(tab + 1);
            }
        }
    }
    fs::remove(note, ec); // (once)
    if (v.empty()) {
        return p;
    }
    if (const std::string set = v["set"]; !set.empty()) {
        Unpacked u;
        if (set.find_first_not_of("0123456789abcdef") != std::string::npos || !read_set(servers() / set, &u)) {
            ps2_log("[mods] the server's mods aren't here any more: the player's own");
            return p;
        }
        fs::last_write_time(servers() / set / "mods.txt", fs::file_time_type::clock::now(), ec);
        sweep();
        p.folders = u.folders;
        p.names = u.names;
        g_playing = true;
    }
    const unsigned long session = std::strtoul(v["session"].c_str(), nullptr, 10);
    if (session || !v["address"].empty()) {
        join->address = v["address"];
        join->port = static_cast<uint16_t>(std::atoi(v["port"].c_str()));
        join->lobby_session = static_cast<uint32_t>(session);
        if (session) {
            join->lobby = v["lobby"];
        }
        join->listed_server = v["listed"];
        if (!v["name"].empty()) {
            join->name = v["name"];
        }
        *joins = true;
    }
    return p;
}

bool playing()
{
    return g_playing;
}

net::ModsOffer offer()
{
    return online::status().mods;
}

namespace {
fs::path set_of(const net::ModsOffer& o)
{
    return is_sha256(o.sha256) ? servers() / o.sha256.substr(0, 32) : fs::path();
}
} // namespace

bool here()
{
    ps2::HostAllocScope host_alloc;
    // (asked every frame while the question is up: looked at once per offer)
    static std::string asked;
    static bool answer = false;
    const net::ModsOffer o = offer();
    if (o.sha256 != asked) {
        asked = o.sha256;
        Unpacked u;
        const fs::path set = set_of(o);
        answer = !set.empty() && read_set(set, &u) && assets::content_id_with(u.folders) == o.fingerprint;
    }
    return answer;
}

void accept()
{
    ps2::HostAllocScope host_alloc;
    const net::ModsOffer o = offer();
    if (o.phase != net::ModsOffer::kOffered) {
        return;
    }
    if (here()) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_restarting = restart(set_of(o), true);
        return;
    }
    ps2_log("[mods] getting the server's mods: %s (%zu bytes)", o.mods.c_str(), o.size);
    online::mods_get();
}

void refuse()
{
    online::mods_refuse();
}

void leave()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_restarting = restart({}, false);
}

Phase update()
{
    ps2::HostAllocScope host_alloc;
    std::unique_lock<std::mutex> lock(g_mutex);
    if (g_restarting) {
        return Phase::kRestarting;
    }
    if (g_checking) {
        return Phase::kChecking;
    }
    if (g_checked) {
        g_checked = false;
        g_thread.join();
        if (g_why.empty()) {
            g_restarting = restart(g_ready, true);
            if (g_restarting) {
                return Phase::kRestarting;
            }
            g_why = "the disk can't be written";
        }
        ps2_log("[mods] the server's mods can't be used: %s", g_why.c_str());
        online::mods_refuse(PC_LocFormat(TRG("servermods.cant_use", "the server's mods can't be used: {0}"), { g_why }));
        return Phase::kNone;
    }
    const net::ModsOffer o = online::status().mods;
    switch (o.phase) {
    case net::ModsOffer::kOffered: {
        static const bool test_accept = std::getenv("IMOQ_TEST_SERVER_MODS") != nullptr; // (testing: Get them chosen)
        if (test_accept) {
            lock.unlock();
            accept();
        }
        return Phase::kOffered;
    }
    case net::ModsOffer::kGetting:
        return Phase::kGetting;
    case net::ModsOffer::kGot: {
        g_checking = true;
        g_thread = std::thread([o] {
            ps2::HostAllocScope host;
            fs::path ready;
            std::string why = unpack(online::mods_take(), o, &ready);
            std::lock_guard<std::mutex> done(g_mutex);
            g_why = why;
            g_ready = ready;
            g_checking = false;
            g_checked = true;
        });
        return Phase::kChecking;
    }
    case net::ModsOffer::kNone:
        break;
    }
    return Phase::kNone;
}

int selftest()
{
    int bad = 0;
    auto check = [&](bool ok, const std::string& what) {
        ps2_log("[mods-selftest] %s: a server's mods: %s", ok ? "ok" : "FAILED", what.c_str());
        bad += ok ? 0 : 1;
    };
    std::error_code ec;
    const fs::path was = g_mods, dir = fs::temp_directory_path(ec) / ("aura-server-mods-" + std::to_string(reinterpret_cast<uintptr_t>(&bad)));
    fs::remove_all(dir, ec);
    g_mods = dir / "mods";
    fs::create_directories(g_mods, ec);
    const std::string weapons = "{\"weapons\":[]}";
    std::ofstream(dir / "weapons.json", std::ios::binary) << weapons;
    fs::create_directories(dir / "same", ec);
    fs::copy_file(dir / "weapons.json", dir / "same" / "weapons.json", ec);
    const std::string right = assets::content_id_with({ dir / "same" });
    auto archive = [&](const std::vector<std::pair<std::string, std::string>>& files) {
        ps2::ZipWriter z;
        z.open(dir / "a.zip");
        for (const auto& [n, s] : files) {
            z.add_stored(n, s.data(), s.size());
        }
        z.finish();
        std::ifstream f(dir / "a.zip", std::ios::binary);
        const std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return std::vector<uint8_t>(s.begin(), s.end());
    };
    auto offer = [&](const std::vector<uint8_t>& data) {
        Sha256 sum;
        sum.add(data.data(), data.size());
        return net::ModsOffer { net::ModsOffer::kGot, data.size(), data.size(), sum.hex(), right, "a, mod" };
    };
    fs::path ready;
    const std::vector<uint8_t> good = archive({ { "0/weapons.json", weapons }, { "share.json", "{}" } });
    Unpacked u;
    check(unpack(good, offer(good), &ready).empty() && read_set(ready, &u) && u.folders.size() == 1 && assets::content_id_with(u.folders) == right, "good ones are taken");
    net::ModsOffer wrong = offer(good);
    wrong.sha256[0] = wrong.sha256[0] == '0' ? '1' : '0';
    check(!unpack(good, wrong, &ready).empty(), "another checksum is refused");
    wrong = offer(good);
    wrong.sha256 = "../../../../../../../../../../../../../../../../../../../../../ab";
    check(!unpack(good, wrong, &ready).empty(), "a checksum that isn't one is refused");
    wrong = offer(good);
    wrong.fingerprint[0] = wrong.fingerprint[0] == '0' ? '1' : '0';
    check(!unpack(good, wrong, &ready).empty(), "files that aren't what the server plays with are refused");
    const std::vector<uint8_t> none = { 'n', 'o' };
    check(!unpack(none, offer(none), &ready).empty(), "what isn't an archive is refused");
    for (const char* name : { "0/ui/a.lua", "0/../../a.json", "../weapons.json", "0/TEXT/../../../a.json", "0/TEXT\\..\\a.json", "0/C:/a.json", "weapons.json", "00/weapons.json", "x/weapons.json", "0/imoq.exe",
             "0/SLUS_202.67", "0/MODULES/A.IRX", "0/DATA/DATA.BIN", "0/DATA/EQUIP/A.CCS", "0/DATA/DATA.BIN/equip/A.CCS/../../../../../../x", "0/textures/a.png", "0/mod.json", "0/voice/a.wav" }) {
        const std::vector<uint8_t> a = archive({ { "0/weapons.json", weapons }, { name, "x" } });
        check(!unpack(a, offer(a), &ready).empty(), std::string("refused: ") + name);
    }
    size_t left = 0;
    for (const auto& e : fs::recursive_directory_iterator(dir, ec)) {
        left += e.is_regular_file(ec);
    }
    check(left == 5, "nothing refused is left behind"); // (weapons.json, its copy, a.zip, and the good set's two)
    fs::remove_all(dir, ec);
    g_mods = was;
    return bad;
}

} // namespace host::server_mods

#else
namespace host::server_mods {
Playing take(const std::filesystem::path&, net::Config*, bool* joins)
{
    *joins = false;
    return {};
}
bool playing() { return false; }
Phase update() { return Phase::kNone; }
net::ModsOffer offer() { return {}; }
bool here() { return false; }
void accept() {}
void refuse() {}
void leave() {}
int selftest() { return 0; }
} // namespace host::server_mods
#endif
