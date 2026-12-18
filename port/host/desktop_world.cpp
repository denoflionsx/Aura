// The World's sign-in (docs/desktop.md, milestone 5): the desktop's page shown when the player
// chooses The World, before the game's own log-in: alone, hosting a session, joining an address,
// or a lobby's session (online::host_session / start / join_lobby_session, as the overlay's F4
// window does). Its rows for the game's page (port/include/pc_desktop.h, dtmenu.cpp), forwarded
// here from desktop_options.cpp; and whether the player chose to go on (imoq_dt_world_result).
#include "include/pc_desktop.h"

#include "host/config_file.h"
#include "net/online.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

namespace {

std::mutex g_mutex;
std::string g_address; // the address typed to join (this run only: imoq.ini's join would join at every start)
std::string g_note;    // what the last choice said (a session that couldn't start)
std::atomic<int> g_result { 0 }; // 1: go on to The World
std::atomic<bool> g_alone { false }; // the player chose to log in alone this run: not asked again
std::atomic<bool> g_waiting { false }; // a join started, not yet accepted: the page stays until it is

// A join under way: started (here, --join, the overlay), neither accepted nor ended yet.
bool joining(const online::Status& st)
{
    return st.active && !st.host && !st.connected && st.failed.empty();
}

enum { kAlone, kHost, kAddress, kJoin, kLobby, kRefresh, kSessions };
const int kMaxSessions = 16 - kSessions;

void copy(char* dst, int size, const std::string& s)
{
    if (dst && size > 0) {
        std::snprintf(dst, static_cast<size_t>(size), "%s", s.c_str());
    }
}

int session_count()
{
    online::LobbyView v = online::lobby_view();
    int n = static_cast<int>(v.sessions.size());
    return n < kMaxSessions ? n : kMaxSessions;
}

std::string lobby_address()
{
    std::string l = host::config::get("lobby");
    return l.empty() ? online::defaults().lobby : l;
}

} // namespace

extern "C" void imoq_dt_world_begin(void)
{
    g_result = 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_note.clear();
    }
    if (!lobby_address().empty()) {
        online::refresh_lobby(); // (who's playing, fetched in the background)
    }
    g_waiting = joining(online::status()); // (--join's session still trying: wait for it here)
}

// Not asked while a session runs (hosted, or joined and accepted: here, --host, --join or F4), nor
// again once the player chose to log in alone: the story sends them back to the desktop often (mail,
// the board). A session that ended asks again (to join another, or play alone), and so does a join
// still waiting for the host: going on before the host answered looked as if it had (a host that
// isn't up only says so when the join times out, in The World).
extern "C" int imoq_dt_world_skip(void)
{
    if (g_alone.load()) {
        return 1;
    }
    online::Status st = online::status();
    return st.active && st.failed.empty() && (st.host || st.connected) ? 1 : 0; // (ended: failed says why)
}

// Go on to The World: chosen, or a join waited for has been accepted (one that ends instead stays
// here, its Join row saying why).
extern "C" int imoq_dt_world_result(void)
{
    if (g_waiting.load()) {
        online::Status st = online::status();
        if (st.connected && st.failed.empty()) {
            g_waiting = false;
            g_result = 1;
        }
        else if (!joining(st)) {
            g_waiting = false;
        }
    }
    return g_result.load();
}

extern "C" int imoq_dt_world_rows(void)
{
    return kSessions + session_count();
}

extern "C" int imoq_dt_world_kind(int i)
{
    return i == kAddress || i == kLobby ? PC_DT_TEXT : PC_DT_ACTION;
}

extern "C" void imoq_dt_world_row(int i, char* label, int label_size, char* value, int value_size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    switch (i) {
    case kAlone:
        copy(label, label_size, "Log in alone");
        copy(value, value_size, g_note);
        return;
    case kHost:
        copy(label, label_size, "Host a session");
        copy(value, value_size, lobby_address().empty() ? "" : "listed on the lobby");
        return;
    case kAddress:
        copy(label, label_size, "Address to join");
        copy(value, value_size, g_address.empty() ? "(type one)" : g_address);
        return;
    case kJoin: {
        // A join under way, or how the last one ended ("no answer from the host").
        online::Status st = online::status();
        copy(label, label_size, "Join that address");
        copy(value, value_size, joining(st) ? "Joining..." : !st.host && !st.failed.empty() ? st.failed : "");
        return;
    }
    case kLobby:
        copy(label, label_size, "Lobby server");
        copy(value, value_size, lobby_address().empty() ? "(none)" : lobby_address());
        return;
    case kRefresh: {
        online::LobbyView v = online::lobby_view();
        copy(label, label_size, "Who's playing");
        copy(value, value_size, lobby_address().empty() ? "no lobby" : v.busy ? "Looking..." : !v.error.empty() ? v.error
                : !v.fetched ? "Refresh" : v.sessions.empty() ? "No one is hosting" : std::to_string(v.sessions.size()) + " hosting");
        return;
    }
    }
    online::LobbyView v = online::lobby_view();
    int s = i - kSessions;
    if (s >= 0 && s < static_cast<int>(v.sessions.size())) {
        const net::LobbySession& ls = v.sessions[static_cast<size_t>(s)];
        std::string name = ls.name.size() > 20 ? ls.name.substr(0, 18) + ".." : ls.name;
        copy(label, label_size, "  " + name);
        copy(value, value_size, std::to_string(ls.players) + "/" + std::to_string(ls.max) + (ls.players >= ls.max ? " full" : ""));
        return;
    }
    copy(label, label_size, "");
    copy(value, value_size, "");
}

extern "C" void imoq_dt_world_text(int i, char* text, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    copy(text, size, i == kAddress ? g_address : i == kLobby ? lobby_address() : std::string());
}

extern "C" void imoq_dt_world_set_text(int i, const char* text)
{
    std::string t = text ? text : "";
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    if (i == kAddress) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_address = t;
    }
    else if (i == kLobby) {
        host::config::set("lobby", t); // (kept for the next start too)
        net::Config c = online::defaults();
        c.lobby = t;
        online::set_defaults(c);
        if (!t.empty()) {
            online::refresh_lobby();
        }
    }
}

extern "C" int imoq_dt_world_step(int i)
{
    auto failed = [](const std::string& why) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_note = why;
        return 1;
    };
    switch (i) {
    case kAlone:
        if (joining(online::status())) {
            online::stop(); // (alone after all: the join waiting for an answer stops)
        }
        g_waiting = false;
        g_alone = true;
        g_result = 1;
        return 1;
    case kHost:
        if (!online::host_session()) {
            return failed("Couldn't host (the log says why)");
        }
        g_result = 1;
        return 1;
    case kJoin: {
        std::string addr;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            addr = g_address;
        }
        if (addr.empty()) {
            return 0;
        }
        net::Config c = online::defaults();
        c.host = false;
        c.lobby_session = 0;
        size_t colon = addr.rfind(':');
        if (colon != std::string::npos) {
            c.port = static_cast<uint16_t>(std::atoi(addr.c_str() + colon + 1));
            addr.resize(colon);
        }
        c.address = addr;
        if (!online::start(c)) {
            return failed("Couldn't join (the log says why)");
        }
        g_waiting = true; // (on to The World once the host accepts: imoq_dt_world_result)
        return 1;
    }
    case kRefresh:
        if (lobby_address().empty()) {
            return 0;
        }
        online::refresh_lobby();
        return 1;
    }
    online::LobbyView v = online::lobby_view();
    int s = i - kSessions;
    if (s >= 0 && s < static_cast<int>(v.sessions.size())) {
        const net::LobbySession& ls = v.sessions[static_cast<size_t>(s)];
        if (ls.players >= ls.max || !online::join_lobby_session(ls)) {
            return 0;
        }
        g_waiting = true;
        return 1;
    }
    return 0;
}
