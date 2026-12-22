// The World's sign-in (docs/desktop.md, milestone 5): the desktop's page shown when the player
// chooses The World, before the game's own log-in: offline, a server or game the lobby lists (the
// official server first), hosting a game, or a server by its address (online::host_session / start / join_lobby_session, as the overlay's F4
// window does). Its rows for the game's page (port/include/pc_desktop.h, dtmenu.cpp), forwarded
// here from desktop_options.cpp; and whether the player chose to go on (imoq_dt_world_result).
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include "host/config_file.h"
#include "host/host.h"
#include "host/own_server.h"
#include "net/online.h"
#include "ps2/ps2_log.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

extern "C" void imoq_save_who(char* out, int size); // port/game/net_saves.cpp
extern "C" int imoq_save_fresh(void);                // ... whether it's a New Game's, gone nowhere yet

namespace {

std::mutex g_mutex;
std::string g_address;   // another server's address, as typed (this run only: imoq.ini's join would join at every start)
std::string g_note;      // why hosting couldn't start (or playing an Archipelago room alone)
std::string g_join_note; // why a join couldn't start (a join that started and ended: online::status().failed)
std::atomic<int> g_result { 0 }; // 1: go on to The World
std::atomic<bool> g_alone { false }; // the player chose to log in alone this run: not asked again
std::atomic<bool> g_waiting { false }; // a join started, not yet accepted: the page stays until it is

// A join under way: started (here, --join, the overlay), neither accepted nor ended yet.
bool joining(const online::Status& st)
{
    return st.active && !st.connected && st.failed.empty();
}

// The sign-in's rows, in order: offline; Online now (the lobby's list: the official server first,
// then other servers, then players' games, as the lobby sorts them) and its games; hosting; joining
// by address; the lobby's address. Where each is depends on how many games are listed (at most 16 rows).
enum SignIn { kOffline, kList, kGame, kMore, kHost, kAddress, kLobby, kNone };
const int kFixedRows = 5;
const int kMaxGames = 16 - kFixedRows; // all of them when they fit; past that a page of one fewer, and More
std::atomic<int> g_first { 0 }; // the list's first game shown (More moves it on a page)
// Where the last join came from (the list, or an address): that row's value shows how it went.
enum JoinFrom { kFromList, kFromAddress, kFromHost, kFromAlone };
std::atomic<int> g_join_from { kFromList };
int join_cursor(); // (the row of the last join, to put the cursor back on)

// The character screen, after joining a server that keeps several characters for each player
// (docs/mmo-server.md, "Accounts"): the slots; a new one's, a deletion's and a link's steps.
enum Screen { kSignIn, kChoose, kNew, kDeleteWhich, kDelete, kLink, kEnterCode, kProgram };
std::atomic<int> g_screen { kSignIn };
std::atomic<int> g_cursor { -1 };    // the row the game's cursor is to go to
std::atomic<int> g_slot { 0 };       // the slot a step is about
std::atomic<bool> g_quick { false }; // the quick start
std::string g_program;               // the randomizer asking (kProgram), empty while none does
std::atomic<int> g_program_choice { -1 };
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
enum { kNothing, kPick, kPickDelete, kToDelete, kToLink, kToCode, kLeave, kBack, kStart, kDeleteIt, kLinkIt, kYes, kWithout };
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
    case kProgram: {
        std::string program;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            program = g_program;
        }
        if (program.empty()) {
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.waiting_for_your_randomizer", "Waiting for your randomizer"), "" });
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.start_its_program_now", "Start its program now."), "" });
            r.push_back({ PC_DT_INFO, kNothing, "", "" }); // (as many rows as the question: the window keeps its size)
            r.push_back({ PC_DT_INFO, kNothing, "", "" });
            r.push_back({ PC_DT_ACTION, kWithout, TRG("world.play_without_it", "Play without it"), "" });
            break;
        }
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.play_this_save_with", "Play this save with"), "" });
        r.push_back({ PC_DT_INFO, kNothing, "  " + program, "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.this_is_for_good", "This is for good."), "" });
        r.push_back({ PC_DT_ACTION, kYes, TRG("randomizer.yes", "Yes"), "" });
        r.push_back({ PC_DT_ACTION, kWithout, TRG("randomizer.no", "No"), "" });
        break;
    }
    case kChoose:
        r.push_back({ PC_DT_INFO, kNothing, s.note.empty() ? std::string(TRG("world.choose_a_character", "Choose a character")) : s.note, "" });
        for (size_t i = 0; i < s.slots.size(); i++) {
            const online::Slot& c = s.slots[i];
            int n = static_cast<int>(i) + 1;
            r.push_back({ PC_DT_ACTION, kPick, std::to_string(n) + "  " + (c.used ? slot_name(s, n, 14) : TRG("world.empty", "(empty)")),
                s.picked == n ? TRG("world.playing_now", "Playing now") : c.used ? slot_value(c) : TRG("world.create_one", "Create one") });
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
        if (s.fresh && !imoq_save_fresh()) { // (the server would refuse it)
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.new_character", "New character"), PC_LocFormat(TRG("world.slot", "Slot {0}"), { std::to_string(slot) }) });
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.this_server_starts_them_fresh", "This server starts them fresh"), "" });
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.to_start_fresh_choose_new_game", "To start fresh, choose New Game"), "" });
            r.push_back({ PC_DT_INFO, kNothing, TRG("world.at_the_title_then_come_back", "at the title, then come back."), "" });
            r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
            break;
        }
#endif
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.new_character", "New character"), PC_LocFormat(TRG("world.slot", "Slot {0}"), { std::to_string(slot) }) });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.made_from_your_save", "Made from your save"), who });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.to_start_fresh_choose_new_game", "To start fresh, choose New Game"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.at_the_title_then_come_back", "at the title, then come back."), "" });
        r.push_back({ PC_DT_ACTION, kStart, TRG("world.create_it", "Create it"), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    }
    case kDeleteWhich:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.delete_which_character", "Delete which character?"), "" });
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
        r.push_back({ PC_DT_TEXT, kNothing, typable ? std::string(TRG("world.type_its_name_to_confirm", "Type its name to confirm")) : PC_LocFormat(TRG("world.type_0_to_confirm", "Type {0} to confirm"), { "DELETE" }), typed.empty() ? std::string(TRG("world.type_here", "(type here)")) : typed });
        r.push_back({ PC_DT_ACTION, kDeleteIt, TRG("world.delete_it", "Delete it"), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    }
    case kLink:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.your_link_code", "Your link code"), s.code.empty() ? "..." : s.code });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.works_once_for", "Works once, for"), s.code.empty() ? "" : PC_LocFormat(TRG("world.0_minutes", "{0} minutes"), { std::to_string(s.code_minutes) }) });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.on_your_other_device_join_this", "On your other device, join this"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.server_then_enter_a_link_code", "server, then Enter a link code."), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.keep_it_to_yourself", "Keep it to yourself."), "" });
        r.push_back({ PC_DT_ACTION, kBack, TRG("world.back", "Back"), "" });
        break;
    case kEnterCode:
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.your_other_device_shows_a_code", "Your other device shows a code."), "" });
        r.push_back({ PC_DT_TEXT, kNothing, TRG("world.link_code", "Link code"), typed.empty() ? std::string(TRG("world.type_here", "(type here)")) : typed });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.this_devices_characters_join", "This device's characters join"), "" });
        r.push_back({ PC_DT_INFO, kNothing, TRG("world.yours_if_theres_room_for_them", "yours, if there's room for them."), "" });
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
            show(kSignIn, join_cursor()); // (joining again: on once the server has that one)
            g_waiting = true;
        }
        else {
            g_result = 1;
        }
        return 1;
    };
    switch (rows[static_cast<size_t>(i)].what) {
    case kYes:
    case kWithout:
        g_program_choice = rows[static_cast<size_t>(i)].what == kYes ? 1 : 0;
        g_result = 1;
        return 1;
    case kPick:
        if (!s.slots[static_cast<size_t>(i) - 1].used && s.picked != i) {
            g_slot = i;
            show(kNew, 4); // (Create it, or Back without it)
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
        show(kSignIn, 0); // (Play offline)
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
    if (g_screen.load() == kProgram) {
        return true;
    }
    if (online::slots().state < 2) {
        show(kSignIn, join_cursor());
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

// The games the sign-in shows: all, if they fit; else a page of them and a More row for the next.
struct Games {
    int first = 0, shown = 0, total = 0;
    bool more = false;
};

Games games()
{
    Games g;
    g.total = static_cast<int>(online::lobby_view().sessions.size());
    if (g.total <= kMaxGames) {
        g.shown = g.total;
        return g;
    }
    const int page = kMaxGames - 1;
    g.first = g_first.load();
    if (g.first < 0 || g.first >= g.total) {
        g.first = 0; // (the list shrank under it: from the start)
    }
    g.shown = g.total - g.first < page ? g.total - g.first : page;
    g.more = true;
    return g;
}

// What sign-in row i is (and for a game, which of the list's).
SignIn sign_in_at(int i, int* game = nullptr)
{
    const Games g = games();
    const int after = 2 + g.shown + (g.more ? 1 : 0); // (Host a game's row)
    if (game) {
        *game = g.first + i - 2;
    }
    return i == 0 ? kOffline : i == 1 ? kList : i >= 2 && i < 2 + g.shown ? kGame : g.more && i == 2 + g.shown ? kMore
        : i == after ? kHost : i == after + 1 ? kAddress : i == after + 2 ? kLobby : kNone;
}

int sign_in_index(SignIn what)
{
    const Games g = games();
    const int after = 2 + g.shown + (g.more ? 1 : 0);
    return what == kOffline ? 0 : what == kList ? 1 : what == kMore ? 2 + g.shown : what == kHost ? after : what == kAddress ? after + 1 : after + 2;
}

int join_cursor()
{
    return sign_in_index(g_join_from.load() == kFromAlone ? kOffline : g_join_from.load() == kFromAddress ? kAddress : g_join_from.load() == kFromHost ? kHost : kList);
}

// The lobby the sign-in lists games from: imoq.ini's (none when the player cleared it), else the
// game's (main.cpp: the official one by default).
std::string lobby_address()
{
    std::string l = host::config::get("lobby");
    return l == "none" || l == "off" ? std::string() : l.empty() ? online::defaults().lobby : l;
}

// How the join started from `from` is going: "Joining...", or why it ended or couldn't start; ""
// otherwise. (With g_mutex held.)
std::string join_status(JoinFrom from)
{
    if (g_join_from.load() != from) {
        return "";
    }
    if (!g_join_note.empty()) {
        return g_join_note;
    }
    online::Status st = online::status();
    return joining(st) ? (from == kFromHost || from == kFromAlone ? std::string(TRG("world.starting", "Starting...")) : std::string(TRG("world.joining", "Joining..."))) : !st.failed.empty() ? st.failed : "";
}

// An Archipelago slot and room are set, and this game can start a server: playing offline is playing
// that room alone, on a server only this PC's games reach (the room comes through a server).
bool room_alone()
{
    return host::own_server_there() && !host::config::get("archipelago-server").empty() && !host::config::get("archipelago-slot").empty();
}

// Starts this game's own server, for others too or this player alone, and joins it.
int host_from(JoinFrom from)
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_note.clear();
        g_join_note.clear();
    }
    g_join_from = from;
    if (!online::host_session(from == kFromAlone)) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_note = TRG("world.couldnt_host_the_log_says_why", "Couldn't host (the log says why)");
        return 1;
    }
    g_waiting = true; // (in once the server takes us)
    return 1;
}

// Joins a server by its address (Join by address's value shows how it goes): the default port
// unless it gives one (host:port; a ws:// URL, the browser's, as it is).
int join(std::string addr)
{
    g_join_from = kFromAddress;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_join_note.clear();
    }
    net::Config c = online::defaults();
    c.lobby_session = 0;
    c.port = net::kDefaultPort;
    size_t colon = addr.find("://") == std::string::npos ? addr.rfind(':') : std::string::npos;
    if (colon != std::string::npos) {
        c.port = static_cast<uint16_t>(std::atoi(addr.c_str() + colon + 1));
        addr.resize(colon);
    }
    c.address = addr;
    if (!online::start(c)) {
        if (online::status().failed.empty()) {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_join_note = TRG("world.couldnt_join_the_log_says_why", "Couldn't join (the log says why)");
        }
        return 1; // (the row says why)
    }
    g_waiting = true; // (on to The World once the server accepts: imoq_dt_world_result)
    return 1;
}

} // namespace

// A join started by something else (a friend's, from Discord) while the page may be open: it waits for
// it as it does for its own. (Opened later, the page finds it by itself: imoq_dt_world_begin.)
void host::sign_in_joining()
{
    g_join_from = kFromList;
    g_screen = kSignIn;
    g_waiting = true;
}

extern "C" void imoq_dt_world_begin(void)
{
    g_result = 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_note.clear();
        g_join_note.clear();
    }
    if (!lobby_address().empty()) {
        online::refresh_lobby(); // (who's playing, fetched in the background)
    }
    online::Status st = online::status();
    online::Slots s = online::slots();
    g_screen = kSignIn;
    if (st.active) { // (--join or the overlay's join: its status on its row, the list's for a lobby game)
        const bool lobby = st.port == 0 && st.address.find("://") == std::string::npos; // ("Name's session")
        g_join_from = lobby ? kFromList : kFromAddress;
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!lobby && g_address.empty()) {
            g_address = st.address;
        }
    }
    // (--join's session still trying, or its characters not here yet: wait for it here)
    g_waiting = joining(st) || (st.connected && st.failed.empty() && s.state == 1);
    if (std::getenv("IMOQ_TEST_ALONE") && room_alone() && !st.active) { // (testing: Play offline chosen)
        host_from(kFromAlone);
        return;
    }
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
    static const bool test_alone = std::getenv("IMOQ_TEST_ALONE") != nullptr; // (testing: Offline chosen)
    if (g_alone.load() || (test_alone && !room_alone())) {
        return 1;
    }
    online::Status st = online::status();
    return st.active && st.failed.empty() && st.connected ? 1 : 0; // (ended: failed says why)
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
        else if ((g_join_from.load() == kFromHost || g_join_from.load() == kFromAlone) && !host::own_server_running()) { // (it ended)
            g_waiting = false;
            ps2_log("[host] the server ended: %s", host::own_server_last_words().c_str());
            online::stop();
            std::lock_guard<std::mutex> lock(g_mutex);
            g_note = TRG("world.couldnt_host_the_log_says_why", "Couldn't host (the log says why)");
        }
    }
    return g_result.load();
}

extern "C" int imoq_dt_world_rows(void)
{
    if (choosing()) {
        return static_cast<int>(char_rows().size());
    }
    const Games g = games();
    return kFixedRows + g.shown + (g.more ? 1 : 0);
}

extern "C" int imoq_dt_world_kind(int i)
{
    if (g_screen.load() != kSignIn) {
        std::vector<Row> r = char_rows();
        return i >= 0 && i < static_cast<int>(r.size()) ? r[static_cast<size_t>(i)].kind : PC_DT_INFO;
    }
    SignIn what = sign_in_at(i);
    return what == kAddress || what == kLobby ? PC_DT_TEXT : what == kNone ? PC_DT_INFO : PC_DT_ACTION;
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
    int game = 0;
    const SignIn what = sign_in_at(i, &game);
    std::lock_guard<std::mutex> lock(g_mutex);
    switch (what) {
    case kOffline:
        copy(label, label_size, TRG("world.play_offline", "Play offline"));
        if (room_alone()) {
            std::string status = g_join_from.load() == kFromAlone && !g_note.empty() ? g_note : join_status(kFromAlone);
            copy(value, value_size, !status.empty() ? status : std::string(TRG("world.your_archipelago_room", "your Archipelago room")));
            return;
        }
        copy(value, value_size, "");
        return;
    case kList: {
        online::LobbyView v = online::lobby_view();
        std::string status = join_status(kFromList);
        copy(label, label_size, TRG("world.online_now", "Online now"));
        copy(value, value_size, !status.empty() ? status : lobby_address().empty() ? std::string(TRG("world.set_game_list_from_below", "set Game list from below")) : v.busy ? std::string(TRG("world.looking", "Looking...")) : !v.error.empty() ? v.error
                : !v.fetched ? std::string(TRG("world.refresh", "Refresh")) : v.sessions.empty() ? std::string(TRG("world.none_right_now", "None right now")) : PC_LocFormat(TRG("world.refresh_0_found", "Refresh ({0} found)"), { std::to_string(v.sessions.size()) }));
        return;
    }
    case kGame: {
        // The official server, other servers (always on), players' games (while they play).
        online::LobbyView v = online::lobby_view();
        if (game < 0 || game >= static_cast<int>(v.sessions.size())) {
            break;
        }
        const net::LobbySession& ls = v.sessions[static_cast<size_t>(game)];
        std::string name = ls.name.size() > 20 ? ls.name.substr(0, 18) + ".." : ls.name;
        copy(label, label_size, "  " + name);
        std::string kind = ls.official ? TRG("world.official", "official") : ls.server ? TRG("world.server", "server") : TRG("world.players_game", "player's game");
#ifdef __EMSCRIPTEN__
        if (ls.ws.empty()) {
            kind = TRG("world.kind_no_browsers", "no browsers"); // (joined by its WebSocket only)
        }
#endif
        copy(value, value_size, std::to_string(ls.players) + "/" + std::to_string(ls.max) + " " + (ls.players >= ls.max ? std::string(TRG("world.full_2", "full")) : kind));
        return;
    }
    case kMore: {
        const Games g = games();
        copy(label, label_size, TRG("world.more", "More"));
        copy(value, value_size, PC_LocFormat(TRG("world.0_of_1", "{0} of {1}"), { std::to_string(g.first + 1) + "-" + std::to_string(g.first + g.shown), std::to_string(g.total) }));
        return;
    }
    case kHost:
        copy(label, label_size, TRG("world.host_a_game", "Host a game"));
#ifdef __EMSCRIPTEN__
        copy(value, value_size, TRG("world.not_in_a_browser", "not in a browser")); // (no UDP: the Windows or Linux game hosts)
#elif defined(__ANDROID__)
        copy(value, value_size, TRG("world.not_on_a_phone", "not on a phone")); // (no server runs beside the app)
#else
        {
            std::string status = join_status(kFromHost);
            copy(value, value_size, g_join_from.load() == kFromHost && !g_note.empty() ? g_note : !status.empty() ? status : std::string(TRG("world.from_this_pc", "from this PC")));
        }
#endif
        return;
    case kAddress: {
        std::string status = join_status(kFromAddress);
        copy(label, label_size, TRG("world.join_by_address", "Join by address"));
        copy(value, value_size, !status.empty() ? status : g_address.empty() ? std::string(TRG("world.type_an_address", "(type an address)")) : g_address);
        return;
    }
    case kLobby:
        copy(label, label_size, TRG("world.game_list_from", "Game list from"));
        copy(value, value_size, lobby_address().empty() ? std::string(TRG("world.none", "(none)")) : lobby_address());
        return;
    case kNone:
        break;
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
    SignIn what = sign_in_at(i);
    copy(text, size, what == kAddress ? g_address : what == kLobby ? lobby_address() : std::string());
}

// An address, such as wss://dothack.online/imoq, or a name or link code.
extern "C" int imoq_dt_world_text_max(int)
{
    return g_screen.load() == kSignIn ? 63 : 24;
}

// A typed line: another server's address (joined as soon as it's typed), the lobby's address, or a
// character step's name or code.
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
    const SignIn what = sign_in_at(i);
    if (what == kAddress) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_address = t;
        }
        if (!t.empty()) {
            join(t);
        }
    }
    else if (what == kLobby) {
        host::config::set("lobby", t.empty() ? "none" : t); // (kept for the next start too; cleared: none, not the default)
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
    if (s == kSignIn || s == kChoose || s == kProgram) {
        return 0;
    }
    show_choose(online::slots());
    return 1;
}

extern "C" int imoq_dt_world_cursor(void)
{
    return g_cursor.exchange(-1);
}

extern "C" void imoq_dt_world_program(const char* name)
{
    if (g_screen.load() != kProgram) {
        g_result = 0;
        g_waiting = false;
        g_program_choice = -1;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_program = name;
    }
    // (on a line that does nothing: a press meant for the other question answers none)
    show(kProgram, 0);
}

extern "C" int imoq_dt_world_program_choice(void)
{
    g_screen = kSignIn;
    return g_program_choice.exchange(-1);
}

extern "C" int imoq_dt_world_step(int i)
{
    if (g_screen.load() != kSignIn) {
        return char_step(i);
    }
    int game = 0;
    switch (sign_in_at(i, &game)) {
    case kOffline:
        if (joining(online::status())) {
            online::stop(); // (offline after all: the join waiting for an answer stops)
        }
        g_waiting = false;
        if (room_alone()) {
            return host_from(kFromAlone);
        }
        g_alone = true;
        g_result = 1;
        return 1;
    case kList:
        if (lobby_address().empty()) {
            return 0;
        }
        g_first = 0; // (a fresh list: from its start)
        online::refresh_lobby();
        return 1;
    case kMore: {
        const Games g = games();
        g_first = g.first + g.shown >= g.total ? 0 : g.first + g.shown; // (past the last page: back to the first)
        g_cursor = sign_in_index(kMore); // (the last page may be shorter: the cursor stays on More)
        return 1;
    }
    case kGame: {
        online::LobbyView v = online::lobby_view();
        if (game < 0 || game >= static_cast<int>(v.sessions.size())) {
            return 0;
        }
        const net::LobbySession& ls = v.sessions[static_cast<size_t>(game)];
        if (ls.players >= ls.max) {
            return 0;
        }
        g_join_from = kFromList;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_join_note.clear();
        }
        if (!online::join_lobby_session(ls)) {
            return 0;
        }
        g_waiting = true;
        return 1;
    }
    case kHost:
        return host_from(kFromHost);
    case kAddress:
    case kLobby:
    case kNone:
        break;
    }
    return 0;
}
