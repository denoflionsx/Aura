// The World's sign-in (docs/desktop.md, milestone 5): the desktop's page shown when the player
// chooses The World, before the game's own log-in: alone, hosting a session, joining an address,
// or a lobby's session (online::host_session / start / join_lobby_session, as the overlay's F4
// window does). Its rows for the game's page (port/include/pc_desktop.h, dtmenu.cpp), forwarded
// here from desktop_options.cpp; and whether the player chose to go on (imoq_dt_world_result).
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include "host/config_file.h"
#include "net/online.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

extern "C" void imoq_save_who(char* out, int size); // port/game/net_saves.cpp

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

// The character screen, after joining a server that keeps several characters for each player
// (docs/mmo-server.md, "Accounts"): the slots; a new one's, a deletion's and a link's steps.
enum Screen { kSignIn, kChoose, kNew, kDeleteWhich, kDelete, kLink, kEnterCode };
std::atomic<int> g_screen { kSignIn };
std::atomic<int> g_cursor { -1 };    // the row the game's cursor is to go to
std::atomic<int> g_slot { 0 };       // the slot a step is about
std::atomic<bool> g_quick { false }; // the quick start
std::string g_typed;                 // a deletion's name, or a code, as typed

// The character is chosen by itself, and not asked for again: the quick start's way, or --slot's
// (--slot 0: asked for even so).
bool by_itself()
{
    const char* slot = std::getenv("IMOQ_SLOT");
    return slot ? std::atoi(slot) > 0 : g_quick.load();
}

struct Row {
    int kind;
    int what;
    std::string label, value;
};
enum { kNothing, kPick, kPickDelete, kToDelete, kToLink, kToCode, kLeave, kBack, kStart, kDeleteIt, kLinkIt };
const PC_LocText kClasses[] = { TRGN("world.twin_blade", "Twin Blade"), TRGN("world.blademaster", "Blademaster"), TRGN("world.heavy_blade", "Heavy Blade"), TRGN("world.heavy_axeman", "Heavy Axeman"), TRGN("world.long_arm", "Long Arm"), TRGN("world.wavemaster", "Wavemaster") };

void show(int screen, int cursor)
{
    g_screen = screen;
    g_cursor = cursor;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_typed.clear();
}

void show_choose(const online::Slots& s)
{
    int row = s.picked;
    for (size_t i = 0; i < s.slots.size() && !row; i++) {
        row = s.slots[i].latest ? static_cast<int>(i) + 1 : 0;
    }
    show(kChoose, row ? row : 1);
}

std::string slot_name(const online::Slots& s, int slot, size_t most)
{
    std::string n = slot >= 1 && slot <= static_cast<int>(s.slots.size()) ? s.slots[static_cast<size_t>(slot) - 1].name : std::string();
    return n.size() > most ? n.substr(0, most - 2) + ".." : n;
}

std::string slot_value(const online::Slot& s)
{
    return PC_LocFormat(TRG("world.lv", "Lv {0} {1}"), { std::to_string(s.level), s.job >= 0 && s.job < 6 ? PC_LocGameText(kClasses[s.job]) : "" });
}

// The rows of the character screen's step shown now (at most 16).
std::vector<Row> char_rows()
{
    online::Slots s = online::slots();
    std::string typed;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        typed = g_typed;
    }
    std::vector<Row> r;
    int slot = g_slot.load();
    switch (g_screen.load()) {
    case kChoose:
        r.push_back({ PC_DT_INFO, kNothing, s.note.empty() ? std::string(TRG("world.choose_a_character", "Choose a character")) : s.note, "" });
        for (size_t i = 0; i < s.slots.size(); i++) {
            const online::Slot& c = s.slots[i];
            int n = static_cast<int>(i) + 1;
            r.push_back({ PC_DT_ACTION, kPick, std::to_string(n) + "  " + (c.used ? slot_name(s, n, 14) : TRG("world.empty", "(empty)")),
                s.picked == n ? TRG("world.playing_now", "Playing now") : c.used ? slot_value(c) : TRG("world.new_character", "New character") });
        }
        if (!s.picked) { // (with a character chosen the server takes no more than another's choice)
            r.push_back({ PC_DT_ACTION, kToDelete, TRG("world.delete_a_character", "Delete a character"), "" });
            r.push_back({ PC_DT_ACTION, kToLink, TRG("world.link_another_device", "Link another device"), TRG("world.show_a_code", "Show a code") });
            r.push_back({ PC_DT_ACTION, kToCode, TRG("world.enter_a_link_code", "Enter a link code"), "" });
        }
        r.push_back({ PC_DT_ACTION, kLeave, TRG("world.leave_this_server", "Leave this server"), "" });
        break;
    case kNew: {
        char who[40] = "";
#ifdef IMOQ_BUILD_GAME
        imoq_save_who(who, sizeof who);
#endif
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.new_character", "New character"), PC_LocFormat(TRG("world.slot", "Slot {0}"), { std::to_string(slot) }) });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.starts_from_your_save", "Starts from your save"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.your_save", "Your save"), who });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.for_a_fresh_one_take_new", "For a fresh one, take New Game"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.at_the_title_then_come_here", "at the title, then come here."), "" });
        r.push_back({ PC_DT_ACTION, kStart, TRG("world.start_it_here", "Start it here"), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    }
    case kDeleteWhich:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.delete_which_one", "Delete which one?"), "" });
        for (size_t i = 0; i < s.slots.size(); i++) {
            if (s.slots[i].used) {
                int n = static_cast<int>(i) + 1;
                r.push_back({ PC_DT_ACTION, kPickDelete, std::to_string(n) + "  " + slot_name(s, n, 14), slot_value(s.slots[i]) });
            }
        }
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    case kDelete: {
        bool typable = slot >= 1 && slot <= static_cast<int>(s.slots.size()) && s.slots[static_cast<size_t>(slot) - 1].typable;
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.delete", "Delete"), slot_name(s, slot, 20) });
        r.push_back({ PC_DT_TEXT, kNothing, typable ? std::string(TRG("world.type_its_name", "Type its name")) : PC_LocFormat(TRG("world.type", "Type {0}"), { "DELETE" }), typed.empty() ? std::string(TRG("world.type_here", "(type here)")) : typed });
        r.push_back({ PC_DT_ACTION, kDeleteIt, TRG("world.delete_it", "Delete it"), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    }
    case kLink:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.link_code", "Link code"), s.code.empty() ? "..." : s.code });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.good_for", "Good for"), s.code.empty() ? "" : PC_LocFormat(TRG("world.minutes_once", "{0} minutes, once"), { std::to_string(s.code_minutes) }) });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.on_your_other_device_join_here", "On your other device, join here"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.and_choose_enter_a_link_code", "and choose: Enter a link code."), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.never_give_it_to_anyone_else", "Never give it to anyone else."), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    case kEnterCode:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.your_other_device_shows_a_code", "Your other device shows a code."), "" });
        r.push_back({ PC_DT_TEXT, kNothing, TRG("world.link_code", "Link code"), typed.empty() ? std::string(TRG("world.type_here", "(type here)")) : typed });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.characters_here_move_with_you", "Characters here move with you."), "" });
        r.push_back({ PC_DT_ACTION, kLinkIt, TRG("world.link_this_device", "Link this device"), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    }
    return r;
}

int char_step(int i)
{
    std::vector<Row> rows = char_rows();
    if (i < 0 || i >= static_cast<int>(rows.size())) {
        return 0;
    }
    online::Slots s = online::slots();
    std::string typed;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        typed = g_typed;
    }
    auto pick = [](int slot, bool rejoins) {
        if (!online::slot_pick(slot)) {
            return 0;
        }
        if (rejoins) {
            show(kSignIn, kJoin); // (joining again: on once the server has that one)
            g_waiting = true;
        }
        else {
            g_result = 1;
        }
        return 1;
    };
    switch (rows[static_cast<size_t>(i)].what) {
    case kPick:
        if (!s.slots[static_cast<size_t>(i) - 1].used && s.picked != i) {
            g_slot = i;
            show(kNew, 5);
            return 1;
        }
        return pick(i, s.picked && s.picked != i);
    case kStart:
        return pick(g_slot.load(), s.picked != 0);
    case kToDelete:
        show(kDeleteWhich, 1);
        return 1;
    case kPickDelete:
        g_slot = std::atoi(rows[static_cast<size_t>(i)].label.c_str());
        show(kDelete, 1);
        return 1;
    case kDeleteIt:
        if (typed.empty() || !online::slot_delete(g_slot.load(), typed)) {
            return 0;
        }
        show_choose(s); // (what came of it: the list's note)
        return 1;
    case kToLink:
        if (!online::slot_code()) {
            return 0;
        }
        show(kLink, 5);
        return 1;
    case kToCode:
        show(kEnterCode, 1);
        return 1;
    case kLinkIt:
        if (typed.empty() || !online::slot_link(typed)) {
            return 0;
        }
        show_choose(s);
        return 1;
    case kLeave:
        online::stop();
        show(kSignIn, kAlone);
        return 1;
    case kBack:
        show_choose(s);
        return 1;
    }
    return 0;
}

// The character screen stays while its session does.
bool choosing()
{
    if (g_screen.load() == kSignIn) {
        return false;
    }
    if (online::slots().state < 2) {
        show(kSignIn, kJoin);
        return false;
    }
    return true;
}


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
    online::Status st = online::status();
    online::Slots s = online::slots();
    g_screen = kSignIn;
    // (--join's session still trying, or its characters not here yet: wait for it here)
    g_waiting = joining(st) || (st.connected && !st.host && st.failed.empty() && s.state == 1);
    if (s.state >= 2) {
        if (s.state == 3) {
            online::slot_list(); // (its levels as they are now)
        }
        show_choose(s);
        if (by_itself() && s.state == 2 && online::slot_auto()) {
            g_result = 1;
        }
    }
}

// Not asked while a session runs (hosted, or joined and accepted: here, --host, --join or F4), nor
// again once the player chose to log in alone: the story sends them back to the desktop often (mail,
// the board). A session that ended asks again (to join another, or play alone), and so does a join
// still waiting for the host: going on before the host answered looked as if it had (a host that
// isn't up only says so when the join times out, in The World). A server that keeps several characters
// asks each time which one plays (but the quick start only once).
extern "C" int imoq_dt_world_skip(void)
{
    int slots = online::slots().state;
    if (slots == 1 || slots == 2 || (slots == 3 && !by_itself())) {
        return 0;
    }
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
            online::Slots s = online::slots();
            if (s.state == 2 && !(by_itself() && online::slot_auto())) {
                g_waiting = false;
                show_choose(s);
            }
            else if (s.state != 1) { // (1: whether it has characters to choose from isn't known yet)
                g_waiting = false;
                g_result = 1;
            }
        }
        else if (!joining(st)) {
            g_waiting = false;
        }
    }
    return g_result.load();
}

extern "C" int imoq_dt_world_rows(void)
{
    if (choosing()) {
        return static_cast<int>(char_rows().size());
    }
    return kSessions + session_count();
}

extern "C" int imoq_dt_world_kind(int i)
{
    if (g_screen.load() != kSignIn) {
        std::vector<Row> r = char_rows();
        return i >= 0 && i < static_cast<int>(r.size()) ? r[static_cast<size_t>(i)].kind : PC_DT_INFO;
    }
    return i == kAddress || i == kLobby ? PC_DT_TEXT : PC_DT_ACTION;
}

extern "C" void imoq_dt_world_row(int i, char* label, int label_size, char* value, int value_size)
{
    if (g_screen.load() != kSignIn) {
        std::vector<Row> r = char_rows();
        bool there = i >= 0 && i < static_cast<int>(r.size());
        copy(label, label_size, there ? r[static_cast<size_t>(i)].label : "");
        copy(value, value_size, there ? r[static_cast<size_t>(i)].value : "");
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    switch (i) {
    case kAlone:
        copy(label, label_size, TRG("world.log_in_alone", "Log in alone"));
        copy(value, value_size, g_note);
        return;
    case kHost:
        copy(label, label_size, TRG("world.host_a_session", "Host a session"));
#ifdef __EMSCRIPTEN__
        copy(value, value_size, TRG("world.not_in_a_browser", "not in a browser")); // (no UDP: the Windows or Linux game hosts)
#else
        copy(value, value_size, lobby_address().empty() ? "" : TRG("world.listed_on_the_lobby", "listed on the lobby"));
#endif
        return;
    case kAddress:
        copy(label, label_size, TRG("world.address_to_join", "Address to join"));
        copy(value, value_size, g_address.empty() ? std::string(TRG("world.type_one", "(type one)")) : g_address);
        return;
    case kJoin: {
        // A join under way, or how the last one ended ("no answer from the host").
        online::Status st = online::status();
        copy(label, label_size, TRG("world.join_that_address", "Join that address"));
        copy(value, value_size, joining(st) ? std::string(TRG("world.joining", "Joining...")) : !st.host && !st.failed.empty() ? st.failed : "");
        return;
    }
    case kLobby:
        copy(label, label_size, TRG("world.lobby_server", "Lobby server"));
        copy(value, value_size, lobby_address().empty() ? std::string(TRG("world.none", "(none)")) : lobby_address());
        return;
    case kRefresh: {
        online::LobbyView v = online::lobby_view();
        copy(label, label_size, TRG("world.whos_playing", "Who's playing"));
        copy(value, value_size, lobby_address().empty() ? std::string(TRG("world.no_lobby", "no lobby")) : v.busy ? std::string(TRG("world.looking", "Looking...")) : !v.error.empty() ? v.error
                : !v.fetched ? std::string(TRG("world.refresh", "Refresh")) : v.sessions.empty() ? std::string(TRG("world.no_one_is_hosting", "No one is hosting")) : PC_LocFormat(TRG("world.hosting", "{0} hosting"), { std::to_string(v.sessions.size()) }));
        return;
    }
    }
    online::LobbyView v = online::lobby_view();
    int s = i - kSessions;
    if (s >= 0 && s < static_cast<int>(v.sessions.size())) {
        const net::LobbySession& ls = v.sessions[static_cast<size_t>(s)];
        std::string name = ls.name.size() > 20 ? ls.name.substr(0, 18) + ".." : ls.name;
        copy(label, label_size, "  " + name);
#ifdef __EMSCRIPTEN__
        const char* no_browsers = ls.ws.empty() ? TRG("world.no_browsers", " no browsers") : ""; // (joined by its WebSocket only)
#else
        const char* no_browsers = "";
#endif
        copy(value, value_size, std::to_string(ls.players) + "/" + std::to_string(ls.max) + (ls.players >= ls.max ? TRG("world.full", " full") : no_browsers));
        return;
    }
    copy(label, label_size, "");
    copy(value, value_size, "");
}

extern "C" void imoq_dt_world_text(int i, char* text, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_screen.load() != kSignIn) {
        copy(text, size, g_typed);
        return;
    }
    copy(text, size, i == kAddress ? g_address : i == kLobby ? lobby_address() : std::string());
}

// An address, such as wss://dothack.online/imoq, or a name or link code.
extern "C" int imoq_dt_world_text_max(int)
{
    return g_screen.load() == kSignIn ? 63 : 24;
}

extern "C" void imoq_dt_world_set_text(int i, const char* text)
{
    std::string t = text ? text : "";
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    if (g_screen.load() != kSignIn) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_typed = t;
        return;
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

extern "C" void imoq_dt_world_auto(void)
{
    g_quick = true;
}

extern "C" int imoq_dt_world_back(void)
{
    int s = g_screen.load();
    if (s == kSignIn || s == kChoose) {
        return 0;
    }
    show_choose(online::slots());
    return 1;
}

extern "C" int imoq_dt_world_cursor(void)
{
    return g_cursor.exchange(-1);
}

extern "C" int imoq_dt_world_step(int i)
{
    if (g_screen.load() != kSignIn) {
        return char_step(i);
    }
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
            return failed(TRG("world.couldnt_host_the_log_says_why", "Couldn't host (the log says why)"));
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
        size_t colon = addr.find("://") == std::string::npos ? addr.rfind(':') : std::string::npos; // (a ws:// URL, the browser's, as it is)
        if (colon != std::string::npos) {
            c.port = static_cast<uint16_t>(std::atoi(addr.c_str() + colon + 1));
            addr.resize(colon);
        }
        c.address = addr;
        if (!online::start(c)) {
            return failed(online::status().failed.empty() ? TRG("world.couldnt_join_see_log", "Couldn't join (see log)") : TRG("world.couldnt_join", "Couldn't join")); // (why: this row)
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
