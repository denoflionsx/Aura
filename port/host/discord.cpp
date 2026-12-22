// See discord.h. The protocol: 8 bytes (the kind and the length, little endian), then JSON; a
// hello, Discord's READY, then SET_ACTIVITY whenever the status changes. Discord takes a status back
// when the pipe closes, so a game that ends any way at all leaves none behind.
#include "host/discord.h"

#include "host/config_file.h"
#include "include/pc_loc.h"
#include "net/online.h"
#include "ps2/presence.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace host::discord {

namespace {

// Aura's application on Discord (discord.com/developers): its name is the status's title, its art
// asset "aura" the picture. Not a secret.
constexpr const char* kApplication = "1584018345030721689";

const char* application()
{
    const char* e = std::getenv("IMOQ_DISCORD_APP");
    return e && *e ? e : kApplication;
}

#ifndef __EMSCRIPTEN__

using Clock = std::chrono::steady_clock;

enum : uint32_t { kHello, kFrame, kClose, kPing, kPong };
constexpr auto kAgain = std::chrono::seconds(15); // between looks for Discord
constexpr auto kPause = std::chrono::seconds(5);  // between statuses (it takes 5 in 20 seconds)
constexpr size_t kMost = 128;                     // bytes of a line

// Discord's pipe. All of it on one thread.
class Pipe {
public:
    ~Pipe() { close(); }

    bool open()
    {
        if (const char* e = std::getenv("IMOQ_DISCORD_PIPE"); e && *e) {
            return open_one(e); // (tests: another program's)
        }
#ifdef _WIN32
        for (int n = 0; n < 10; n++) {
            if (open_one("\\\\.\\pipe\\discord-ipc-" + std::to_string(n))) {
                return true;
            }
        }
#else
        std::vector<std::string> folders;
        for (const char* name : { "XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP" }) {
            if (const char* f = std::getenv(name); f && *f) {
                folders.push_back(f);
            }
        }
        folders.push_back("/tmp");
        for (const std::string& f : folders) {
            for (const char* in : { "/", "/app/com.discordapp.Discord/", "/snap.discord/" }) { // (itself, Flatpak's, Snap's)
                for (int n = 0; n < 10; n++) {
                    if (open_one(f + in + "discord-ipc-" + std::to_string(n))) {
                        return true;
                    }
                }
            }
        }
#endif
        return false;
    }

    bool is_open() const { return m_handle != kNone; }

    void close()
    {
        if (is_open()) {
#ifdef _WIN32
            CloseHandle(m_handle);
#else
            ::close(m_handle);
#endif
        }
        m_handle = kNone;
        m_in.clear();
    }

    bool send(uint32_t kind, const std::string& json)
    {
        std::string b;
        for (uint32_t v : { kind, static_cast<uint32_t>(json.size()) }) {
            for (int i = 0; i < 4; i++) {
                b += static_cast<char>(v >> (8 * i) & 0xFF);
            }
        }
        b += json;
#ifdef _WIN32
        DWORD n = 0;
        return WriteFile(m_handle, b.data(), static_cast<DWORD>(b.size()), &n, nullptr) && n == b.size();
#else
        return ::send(m_handle, b.data(), b.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(b.size());
#endif
    }

    // A message if a whole one is here. False: the pipe is gone.
    bool take(bool* got, uint32_t* kind, std::string* json)
    {
        *got = false;
        char b[4096];
        for (;;) {
#ifdef _WIN32
            DWORD here = 0, n = 0;
            if (!PeekNamedPipe(m_handle, nullptr, 0, nullptr, &here, nullptr)) {
                return false;
            }
            if (!here) {
                break;
            }
            if (!ReadFile(m_handle, b, here < sizeof b ? here : sizeof b, &n, nullptr) || !n) {
                return false;
            }
#else
            ssize_t n = ::recv(m_handle, b, sizeof b, MSG_DONTWAIT);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                break;
            }
            if (n <= 0) {
                return false;
            }
#endif
            m_in.append(b, static_cast<size_t>(n));
        }
        if (m_in.size() < 8) {
            return true;
        }
        auto number = [&](size_t at) {
            uint32_t v = 0;
            for (int i = 0; i < 4; i++) {
                v |= static_cast<uint32_t>(static_cast<unsigned char>(m_in[at + i])) << (8 * i);
            }
            return v;
        };
        const uint32_t size = number(4);
        if (size > 1 << 20) {
            return false; // (not Discord)
        }
        if (m_in.size() - 8 >= size) {
            *got = true;
            *kind = number(0);
            *json = m_in.substr(8, size);
            m_in.erase(0, 8 + size);
        }
        return true;
    }

private:
#ifdef _WIN32
    using Handle = HANDLE;
    static inline const Handle kNone = INVALID_HANDLE_VALUE;
#else
    using Handle = int;
    static constexpr Handle kNone = -1;
#endif

    bool open_one(const std::string& path)
    {
#ifdef _WIN32
        m_handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        return is_open();
#else
        sockaddr_un a {};
        a.sun_family = AF_UNIX;
        if (path.size() >= sizeof a.sun_path) {
            return false;
        }
        std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
        int s = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (s < 0) {
            return false;
        }
        if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
            ::close(s);
            return false;
        }
        m_handle = s;
        return true;
#endif
    }

    Handle m_handle = kNone;
    std::string m_in;
};

std::string quoted(const std::string& s)
{
    std::string o = "\"";
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        }
        else if (u < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", u);
            o += b;
        }
        else {
            o += c;
        }
    }
    return o + "\"";
}

// Cut to what Discord takes, between two letters.
std::string line(std::string s)
{
    if (s.size() > kMost) {
        size_t n = kMost;
        while (n && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) {
            n--;
        }
        s.resize(n);
    }
    return s;
}

struct Status {
    std::string details, state; // the two lines (state: none when empty)
    int party = 0;              // the players in the party, shown after the state; 0 none
    std::string join;           // what a friend's Join hands their game; empty: no Join button
    bool operator==(const Status& o) const { return details == o.details && state == o.state && party == o.party && join == o.join; }
};

// What a friend's Join hands their game: the server's number in the public lobby's list and its name
// (in hex: nothing in it to escape), for when it has started again since and has another number. Never
// an address: their game asks the lobby, as if they'd picked it from the list.
constexpr const char* kJoin = "aura1-";

std::string join_code(uint32_t session, const std::string& name)
{
    std::string s = kJoin + std::to_string(session) + "-";
    for (unsigned char c : name) {
        char b[4];
        std::snprintf(b, sizeof b, "%02x", c);
        s += b;
    }
    return s.size() <= kMost ? s : std::string();
}

bool read_join_code(const std::string& s, uint32_t* session, std::string* name)
{
    const size_t from = std::strlen(kJoin), dash = s.find('-', from);
    if (s.size() > kMost || s.compare(0, from, kJoin) != 0 || dash == std::string::npos || dash == from || dash - from > 10) {
        return false;
    }
    unsigned long long n = 0;
    for (size_t i = from; i < dash; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        n = n * 10 + static_cast<unsigned>(s[i] - '0');
    }
    const std::string hex = s.substr(dash + 1);
    if (!n || n > UINT32_MAX || hex.empty() || hex.size() % 2 || hex.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return false;
    }
    name->clear();
    for (size_t i = 0; i < hex.size(); i += 2) {
        const char c = static_cast<char>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16));
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
            return false;
        }
        *name += c;
    }
    *session = static_cast<uint32_t>(n);
    return true;
}

std::mutex g_join_mutex;
bool g_joined = false;
Join g_join;

// The player clicked a friend's Join: finds the server in the public lobby's list (up to about two
// seconds, on this thread) and leaves it for the overlay.
void join_clicked(const std::string& json)
{
    static constexpr const char* kField = "\"secret\":\"";
    const size_t at = json.find(kField);
    uint32_t session = 0;
    Join j;
    if (at == std::string::npos) {
        return;
    }
    const size_t from = at + std::strlen(kField);
    if (!read_join_code(json.substr(from, json.find('"', from) - from), &session, &j.name)) {
        ps2_log("[discord] a Join this version can't read");
        return;
    }
    ps2::HostAllocScope host;
    std::vector<net::LobbySession> all;
    std::string why;
    const net::Config mine = online::defaults();
    if (!net::lobby_list(online::public_lobby_address(), mine.build, &all, &why)) {
        j.error = PC_LocFormat(TR("join.no_list", "The list of servers can't be reached: {0}"), { PC_LocGameToUi(why) });
    }
    else {
        const net::LobbySession* found = nullptr;
        int named = 0;
        for (const net::LobbySession& s : all) {
            if (s.server && s.name == j.name) {
                if (s.id == session) {
                    found = &s;
                    named = 1;
                    break;
                }
                found = &s;
                named++;
            }
        }
        if (named != 1) { // (none, or which of them isn't known)
            j.error = PC_LocFormat(TR("join.not_listed", "{0} isn't in the list of servers. It may be offline, or need another version of Aura."), { j.name });
        }
        else if (found->content != net::content_short(mine.content)
#ifndef __EMSCRIPTEN__
            && found->mods.empty() // (one with mods can send them: host/server_mods.h)
#endif
        ) {
            j.error = PC_LocFormat(TR("join.other_mods", "{0} and your game have different mods that change the game."), { j.name });
        }
        else if (found->players >= found->max) {
            j.error = PC_LocFormat(TR("join.full", "{0} is full."), { j.name });
        }
        else {
            j.session = *found;
        }
    }
    ps2_log("[discord] a friend's Join: %s%s", j.name.c_str(), j.error.empty() ? "" : " (can't be joined)");
    std::lock_guard<std::mutex> lock(g_join_mutex);
    g_join = std::move(j);
    g_joined = true;
}

// Tells this computer how Discord starts the game for a friend's Join: discord-APPLICATION:// opens
// this copy, in the folder it runs in now (imoq.ini and the saves are found from there). For this user
// only. Tests register only an application of their own.
void register_game()
{
    const char* pipe = std::getenv("IMOQ_DISCORD_PIPE");
    const std::string id = application();
    if ((pipe && *pipe && id == kApplication) || id.find_first_not_of("0123456789") != std::string::npos) {
        return;
    }
    const std::string scheme = "discord-" + id;
#ifdef _WIN32
    wchar_t exe[2048], folder[2048];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 2048), m = GetCurrentDirectoryW(2048, folder);
    if (!n || n >= 2048 || !m || m >= 2048) {
        return;
    }
    std::wstring in = folder;
    if (in.back() == L'\\') {
        in += L'.'; // (a \ before the closing quote would escape it)
    }
    const std::wstring key = L"Software\\Classes\\" + std::wstring(scheme.begin(), scheme.end());
    auto set = [](const std::wstring& k, const wchar_t* name, const std::wstring& v) {
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, k.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS) {
            return false;
        }
        const bool ok = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        RegCloseKey(h);
        return ok;
    };
    const bool ok = set(key, nullptr, L"URL:Aura") && set(key, L"URL Protocol", L"")
        && set(key + L"\\shell\\open\\command", nullptr, L"\"" + std::wstring(exe, n) + L"\" --folder \"" + in + L"\"");
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec), folder = fs::current_path(ec);
    const char *data = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
    if (exe.empty() || folder.empty() || !((data && *data) || (home && *home))) {
        return;
    }
    auto argument = [](const std::string& s) { // (an Exec line's: quoted, then escaped once more as a string)
        std::string o = "\"";
        for (char c : s) {
            if (c == '"' || c == '`' || c == '$') {
                o += "\\\\";
            }
            else if (c == '\\') {
                o += "\\\\\\";
            }
            else if (c == '%') {
                o += '%';
            }
            o += c;
        }
        return o + "\"";
    };
    const fs::path apps = (data && *data ? fs::path(data) : fs::path(home) / ".local/share") / "applications";
    const std::string name = scheme + ".desktop";
    const std::string text = "[Desktop Entry]\nType=Application\nName=Aura\nNoDisplay=true\nExec=" + argument(exe.string()) + " --folder " + argument(folder.string())
        + "\nMimeType=x-scheme-handler/" + scheme + ";\n";
    std::string was;
    {
        std::ifstream f(apps / name, std::ios::binary);
        was.assign(std::istreambuf_iterator<char>(f), {});
    }
    if (was == text) {
        return;
    }
    fs::create_directories(apps, ec);
    bool ok = false;
    {
        std::ofstream f(apps / name, std::ios::binary);
        f << text;
        f.flush();
        ok = f.good();
    }
    if (ok) {
        const std::string type = "x-scheme-handler/" + scheme;
        const pid_t pid = fork();
        if (pid == 0) {
            execlp("xdg-mime", "xdg-mime", "default", name.c_str(), type.c_str(), static_cast<char*>(nullptr));
            _exit(127);
        }
        int status = -1;
        ok = pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
#endif
    if (!ok) {
        ps2_log("[discord] couldn't register the game: a friend's Join works only while it runs");
    }
}

Status status_of(const imoq_presence& p, const online::Shown& on, bool area, bool server)
{
    if (!p.in_world) {
        return { p.playing ? TR("discord.in_the_world", "In The World") : TR("discord.in_the_menus", "In the menus"), "", 0, "" };
    }
    Status s;
    s.details = !area ? std::string(TR("discord.in_the_world", "In The World")) : PC_LocGameToUi(p.place);
    if (area && p.area == 2) {
        s.details = PC_LocFormat(TR("discord.floor", "{0}, floor B{1}"), { s.details, std::to_string(p.floor) });
    }
    s.state = PC_LocFormat(TR("discord.level_class", "Lv. {0} {1}"), { std::to_string(p.level), PC_LocGameToUi(p.job) });
    if (server && !on.server.empty()) {
        s.state = PC_LocFormat(TR("discord.on_server", "{0} on {1}"), { s.state, on.server });
    }
    else if (server && on.on) {
        s.state = PC_LocFormat(TR("discord.online", "{0}, online"), { s.state });
    }
    const std::string a = PC_LocGameToUi(p.members[0]), b = PC_LocGameToUi(p.members[1]);
    if (!b.empty()) {
        s.state = PC_LocFormat(TR("discord.with_two", "{0}, with {1} and {2}"), { s.state, a, b });
    }
    else if (!a.empty()) {
        s.state = PC_LocFormat(TR("discord.with_one", "{0}, with {1}"), { s.state, a });
    }
    // (A party with no room has no Join button: Discord's own rule.)
    const std::string join = server && on.session && on.party < online::kPartyMax ? join_code(on.session, on.server) : std::string();
    return { line(s.details), line(s.state), on.party, join };
}

std::string activity(const Status& s, long long since, unsigned nonce)
{
    // (Discord shows a party only with an id: one that says nothing, this game's own)
    static const std::string party_id = "aura-" + std::to_string(std::random_device {}()) + std::to_string(std::random_device {}());
    // (and a Join button only with a party: alone, 1 of 3. One not said to be public may only be asked
    // to join, and where no platform is named, an app that can't join shows no button and no reason)
    const std::string party = s.party <= 1 && s.join.empty() ? std::string()
                                                             : ",\"party\":{\"id\":" + quoted(party_id) + ",\"size\":[" + std::to_string(std::max(s.party, 1)) + ","
            + std::to_string(std::max(s.party, online::kPartyMax)) + "]" + (s.join.empty() ? "" : ",\"privacy\":1") + "}";
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":{\"details\":" + quoted(s.details)
        + (s.state.empty() ? "" : ",\"state\":" + quoted(s.state)) + ",\"timestamps\":{\"start\":" + std::to_string(since) + "}"
        + party + (s.join.empty() ? "" : ",\"secrets\":{\"join\":" + quoted(s.join) + "},\"supported_platforms\":[\"desktop\"]") + ",\"assets\":{\"large_image\":\"aura\",\"large_text\":\"Aura\"}}},\"nonce\":\"" + std::to_string(nonce) + "\"}";
}

void run()
{
    Pipe pipe;
    const long long since = static_cast<long long>(std::time(nullptr));
    Clock::time_point looked {}, sent {};
    bool ready = false, told = false, said = false;
    Status shown;
    imoq_presence last {}; // (where Kite was last, this time in The World)
    unsigned nonce = 0;
    for (;; std::this_thread::sleep_for(std::chrono::milliseconds(500))) {
        const std::string mode = config::get("discord");
        if (mode == "off" || mode == "false") {
            pipe.close(); // (the status goes with it)
            looked = {};
            continue;
        }
        const auto now = Clock::now();
        if (!pipe.is_open()) {
            if (looked != Clock::time_point {} && now - looked < kAgain) {
                continue;
            }
            looked = now;
            ready = told = false;
            if (!pipe.open()) {
                continue;
            }
            if (!pipe.send(kHello, "{\"v\":1,\"client_id\":" + quoted(application()) + "}")) {
                pipe.close();
                continue;
            }
        }
        bool got = true, gone = false;
        while (got && !gone) {
            uint32_t kind = 0;
            std::string json;
            gone = !pipe.take(&got, &kind, &json);
            if (gone || !got) {
                break;
            }
            if (kind == kPing) {
                gone = !pipe.send(kPong, json);
            }
            else if (kind == kClose) {
                ps2_log("[discord] it closed the pipe: %.200s", json.c_str());
                gone = true;
            }
            else if (kind == kFrame && !ready) {
                ready = true;
                gone = !pipe.send(kFrame, "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"args\":{},\"nonce\":\"join\"}");
                if (!said) {
                    register_game();
                    ps2_log("[discord] showing the player's status (Aura Settings, Game, Discord status)");
                    said = true;
                }
            }
            else if (kind == kFrame && json.find("\"evt\":\"ACTIVITY_JOIN\"") != std::string::npos && json.find("\"cmd\":\"DISPATCH\"") != std::string::npos) {
                join_clicked(json);
            }
            else if (kind == kFrame && json.find("\"evt\":\"ERROR\"") != std::string::npos) {
                ps2_log("[discord] %.200s", json.c_str());
            }
        }
        if (gone) {
            pipe.close();
            continue;
        }
        if (!ready || (told && now - sent < kPause)) {
            continue;
        }
        imoq_presence p {};
        ps2::presence_get(&p);
        if (p.in_world) {
            last = p;
        }
        else if (p.playing) {
            p = last; // (loading, or a scene without Kite: where they were)
            p.playing = 1;
        }
        else {
            last = {};
        }
        Status s = status_of(p, online::shown(), mode != "no-area" && mode != "no-area-server", mode != "no-server" && mode != "no-area-server");
        if (told && s == shown) {
            continue;
        }
        if (!pipe.send(kFrame, activity(s, since, ++nonce))) {
            pipe.close();
            continue;
        }
        shown = std::move(s);
        told = true;
        sent = now;
    }
}

#endif

} // namespace

bool take_join(Join* out)
{
#ifndef __EMSCRIPTEN__
    std::lock_guard<std::mutex> lock(g_join_mutex);
    if (g_joined) {
        g_joined = false;
        *out = std::move(g_join);
        return true;
    }
#else
    (void)out;
#endif
    return false;
}

bool available()
{
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    return false; // (a web page or an Android app can't reach the Discord app)
#else
    return *application() != 0;
#endif
}

void start(bool automated)
{
#ifndef __EMSCRIPTEN__
    const char* test = std::getenv("IMOQ_DISCORD_PIPE");
    if (available() && (!automated || (test && *test))) {
        std::thread(run).detach();
    }
#else
    (void)automated;
#endif
}

} // namespace host::discord
