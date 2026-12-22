// Archipelago multiworld, the runtime's side (archipelago.h). The server we're on has the room's
// connection (mmo/server/src/archipelago.rs); this game says which slot plays here and hears the
// slot's items and locations from it, in kRoom messages (mmo/server/src/slots.rs lays them out).
// The network's threads put them in g_inbox; everything else is the game's thread's, under g_mutex
// as the desktop's page reads it too.
#include "net/archipelago.h"

#include "host/config_file.h"
#include "host/own_server.h"
#include "net/online.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {

struct Item {
    long long item;
    std::string name, from; // (from "": the slot's own, or the room's)
};

struct Placed { // what one of our locations holds
    std::string name, whose; // (whose "": our own)
};

std::mutex g_mutex;
std::atomic<int> g_state { 0 };

// What the connection is doing, for the desktop's page (status_text: short, to fit its row; the
// details are in the notices and the log).
enum Status { kNotConnected, kConnecting, kConnected, kFailed, kWrongSlot, kWrongPassword, kWrongGame, kOldVersion, kRefused };
Status g_status = kNotConnected;
unsigned g_session;
std::string g_seed;
std::set<long long> g_locations; // the slot's, checked or not
std::vector<Item> g_items;       // received, in the server's order
std::map<long long, Placed> g_placed;
int g_ending_group = -1;
std::map<std::string, int> g_slot_ints; // slot_data's numbers (data_drain, ...)
std::set<long long> g_checked_here;  // sent this run (sent again on each new session)
bool g_goal;

std::atomic<bool> g_by_server { false }; // the server we're on has a room
bool g_page_off;                  // the page's Disconnect: no slot there
std::mutex g_inbox_mutex;
std::deque<std::vector<unsigned char>> g_inbox; // its messages (an empty one: we left), taken on the game's thread
struct Hold {
    std::vector<unsigned> locations;
    int drain = 0, ending = 0;
    bool operator==(const Hold&) const = default;
} g_held;                         // what it was last told the save plays with
int g_took = -1;                  // ... and how many of the items it has

std::string get(const char* key)
{
    return host::config::get(key);
}

std::mutex g_toasts_mutex;
struct Toast {
    PC_LocText text;
    std::vector<std::string> args;
    Status reason;
};
std::deque<Toast> g_toasts; // (any thread: taken by the overlay, archipelago::take_toasts)

// text: {0}, {1}... stand for args; put in the player's language where it's drawn (take_toasts),
// not on this thread. reason: a refusal, its words the last argument.
void toast(PC_LocText text, std::vector<std::string> args = {}, Status reason = kConnected)
{
    std::lock_guard<std::mutex> lock(g_toasts_mutex);
    g_toasts.push_back({ text, std::move(args), reason });
    if (g_toasts.size() > 16) {
        g_toasts.pop_front(); // (no overlay taking them: the last few)
    }
}

void say(const std::string& line)
{
    ps2_log("[archipelago] %s", line.c_str());
}

} // namespace

extern "C" void imoq_room_send(const unsigned char* data, int size); // online.cpp: to the server we're on
static void restart_locked(bool connect);

namespace {

const unsigned char kRoom = 62; // (proto.rs K_ROOM)
std::vector<std::vector<unsigned char>> g_to_server; // waiting for the game's thread (g_mutex; sent without it)

void put_u32(std::vector<unsigned char>& m, unsigned v)
{
    for (int i = 0; i < 4; i++) {
        m.push_back(static_cast<unsigned char>(v >> 8 * i));
    }
}

// Tells the server which slot plays here (g_mutex held).
void join_server()
{
    std::string slot = g_page_off ? "" : get("archipelago-slot");
    slot.resize(std::min<size_t>(slot.size(), 64));
    std::vector<unsigned char> m { kRoom, 0, static_cast<unsigned char>(slot.size()) };
    m.insert(m.end(), slot.begin(), slot.end());
    g_to_server.push_back(std::move(m));
    g_took = -1;
    g_state = slot.empty() ? 0 : 1;
    g_status = slot.empty() ? kNotConnected : kConnecting;
}

// A message's bytes, read in order: past its end everything is 0, and bad says so.
struct Reader {
    const unsigned char* p;
    size_t left;
    bool bad = false;
    unsigned take(int bytes)
    {
        unsigned v = 0;
        if (left < static_cast<size_t>(bytes)) {
            bad = true;
            left = 0;
            return 0;
        }
        for (int i = 0; i < bytes; i++) {
            v |= static_cast<unsigned>(p[i]) << 8 * i;
        }
        p += bytes;
        left -= bytes;
        return v;
    }
    std::string text()
    {
        size_t n = take(1);
        if (left < n) {
            bad = true;
            left = 0;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(p), n);
        p += n;
        left -= n;
        return s;
    }
};

// One of the server's messages (g_mutex held). See slots.rs for them.
void hear_server(const std::vector<unsigned char>& m)
{
    if (m.empty()) { // we left it
        g_by_server = false;
        g_to_server.clear();
        g_held = {};
        restart_locked(false);
        g_page_off = false;
        return;
    }
    Reader r { m.data() + 1, m.size() - 1 };
    unsigned kind = r.take(1);
    if (kind == 0 && r.left && r.p[0] == 0) {
        say("this server has an Archipelago room");
        g_by_server = true;
        g_held = {};
        g_took = -1;
        restart_locked(true);
        return;
    }
    if (!g_by_server) {
        return;
    }
    switch (kind) {
    case 0: {
        unsigned state = r.take(1), reason = r.take(1);
        std::string why = r.text();
        std::string slot = get("archipelago-slot");
        if (state == 1) {
            say(why + ": the server tries again");
            toast(TRN("archipelago.cant_connect", "Can't connect to Archipelago: {0}"), { why });
            g_state = 1;
            g_status = kFailed;
        }
        else if (state == 2) {
            say("the server plays slot \"" + slot + "\" for us");
            toast(TRN("archipelago.connected_as", "Connected to Archipelago as {0}"), { slot });
            g_state = 2;
            g_status = kConnected;
            g_session++;
        }
        else if (state == 3) {
            static const Status kReasons[] = { kRefused, kWrongSlot, kWrongPassword, kWrongGame, kOldVersion, kRefused };
            say("the room refused the slot \"" + slot + "\": " + why);
            g_state = 3;
            g_status = kReasons[std::min(reason, 5u)];
            toast(TRN("archipelago.refused_the_slot", "Archipelago refused slot {0}: {1}"), { slot }, g_status);
        }
        break;
    }
    case 1:
        g_checked_here.clear();
        g_goal = false;
        g_seed = r.text();
        g_slot_ints.clear();
        for (unsigned n = r.take(1); n && !r.bad; n--) {
            std::string key = r.text();
            g_slot_ints[key] = static_cast<int>(r.take(4));
        }
        g_ending_group = g_slot_ints.count("ending_group") ? g_slot_ints["ending_group"] : -1;
        break;
    case 2:
        if (r.take(1)) {
            g_locations.clear();
        }
        while (r.left >= 4) {
            g_locations.insert(r.take(4));
        }
        break;
    case 3: {
        size_t index = r.take(2);
        if (index == 0) {
            g_items.clear();
        }
        if (index != g_items.size()) {
            break; // (not the next: the whole list comes with the next connection)
        }
        while (r.left && !r.bad) {
            Item it { r.take(4), {}, {} };
            it.name = r.text();
            it.from = r.text();
            if (!r.bad) {
                g_items.push_back(std::move(it));
            }
        }
        break;
    }
    case 4:
        while (r.left && !r.bad) {
            unsigned at = r.take(4);
            Placed p;
            p.name = r.text();
            p.whose = r.text();
            if (!r.bad) {
                g_placed[at] = std::move(p);
            }
        }
        break;
    }
}

// The game's thread: what came from the server, and what waits for it.
void server_frame()
{
    std::deque<std::vector<unsigned char>> in;
    {
        std::lock_guard<std::mutex> lock(g_inbox_mutex);
        in.swap(g_inbox);
    }
    std::vector<std::vector<unsigned char>> out;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (const auto& m : in) {
            hear_server(m);
        }
        out.swap(g_to_server);
    }
    for (const auto& m : out) {
        imoq_room_send(m.data(), static_cast<int>(m.size()));
    }
}

void to_inbox(std::vector<unsigned char> m)
{
    std::lock_guard<std::mutex> lock(g_inbox_mutex);
    g_inbox.push_back(std::move(m));
}

} // namespace

void archipelago::from_server(const unsigned char* data, size_t size)
{
    if (size >= 2) {
        to_inbox({ data, data + size });
    }
}

void archipelago::server_gone()
{
    to_inbox({});
}

// Tells the server our slot as imoq.ini has it now, or that none plays (connect false). What was
// heard of the room goes: the server tells it all again.
static void restart_locked(bool connect)
{
    g_seed.clear();
    g_locations.clear();
    g_items.clear();
    g_placed.clear();
    g_checked_here.clear();
    g_goal = false;
    g_ending_group = -1;
    g_slot_ints.clear();
    g_state = 0;
    g_status = kNotConnected;
    if (g_by_server) {
        g_page_off = !connect;
        join_server();
    }
}

extern "C" int imoq_ap_state()
{
    ps2::HostAllocScope host_alloc;
    server_frame();
    return g_state;
}

extern "C" unsigned imoq_ap_session()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session;
}

extern "C" int imoq_ap_seed(char* out, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::snprintf(out, static_cast<size_t>(size), "%s", g_seed.c_str());
    return static_cast<int>(g_seed.size());
}

extern "C" int imoq_ap_has_location(long long id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_locations.count(id) ? 1 : 0;
}

extern "C" void imoq_ap_check(long long id)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_by_server || !g_checked_here.insert(id).second) {
        return; // (with no room now, the save has it: told with the next connection)
    }
    std::vector<unsigned char> m { kRoom, 2 };
    put_u32(m, static_cast<unsigned>(id));
    g_to_server.push_back(std::move(m));
}

extern "C" void imoq_ap_goal()
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_by_server && !g_goal) {
        g_goal = true;
        g_to_server.push_back({ kRoom, 3 });
    }
}

extern "C" int imoq_ap_ending_group()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_ending_group;
}

extern "C" int imoq_ap_slot_int(const char* key, int fallback)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_slot_ints.find(key);
    return it == g_slot_ints.end() ? fallback : it->second;
}

extern "C" int imoq_ap_item_count()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return static_cast<int>(g_items.size());
}

extern "C" long long imoq_ap_item(int i, char* text, int size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (i < 0 || static_cast<size_t>(i) >= g_items.size()) {
        return 0;
    }
    const Item& it = g_items[static_cast<size_t>(i)];
    std::string line = it.name + (it.from.empty() ? "" : " from " + it.from);
    std::snprintf(text, static_cast<size_t>(size), "%s", line.c_str());
    return it.item;
}

extern "C" int imoq_ap_location_text(long long id, char* out, int size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto p = g_placed.find(id);
    if (p == g_placed.end()) {
        return 0;
    }
    const Placed& at = p->second;
    std::string line = at.whose.empty() ? at.name : PC_LocFormat(TR("archipelago.item_for_player", "{0} for {1}"), { at.name, at.whose });
    std::snprintf(out, static_cast<size_t>(size), "%s", line.c_str());
    return at.whose.empty() ? 1 : 2;
}

extern "C" int imoq_ap_locations(long long* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    for (long long id : g_locations) {
        if (n < max) {
            out[n] = id;
        }
        n++;
    }
    return n;
}

extern "C" void imoq_ap_hold(const unsigned* locations, int n, int drain, int ending)
{
    ps2::HostAllocScope host_alloc;
    server_frame(); // (whether we're on one)
    if (!g_by_server) {
        return;
    }
    if (static_cast<int>(g_held.locations.size()) == n && g_held.drain == drain && g_held.ending == ending
        && std::equal(locations, locations + n, g_held.locations.begin())) {
        return;
    }
    g_held = { { locations, locations + n }, drain, ending };
    const int each = 200;
    for (int at = 0; at == 0 || at < n; at += each) {
        std::vector<unsigned char> m { kRoom, 1, static_cast<unsigned char>(at == 0), static_cast<unsigned char>(at + each >= n),
            static_cast<unsigned char>(drain), static_cast<unsigned char>(ending), static_cast<unsigned char>(ending >> 8) };
        for (int i = at; i < std::min(n, at + each); i++) {
            put_u32(m, locations[i]);
        }
        imoq_room_send(m.data(), static_cast<int>(m.size()));
    }
}

extern "C" void imoq_ap_took(int n)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_by_server || n == g_took) {
        return;
    }
    g_took = n;
    const unsigned char m[] = { kRoom, 4, static_cast<unsigned char>(n), static_cast<unsigned char>(n >> 8) };
    imoq_room_send(m, sizeof m);
}

extern "C" void imoq_ap_toast(const char* text)
{
    ps2::HostAllocScope host_alloc;
    ps2_log("[archipelago] %s", text);
    toast(PC_LOC_AS_IS("{0}"), { text }); // (the game's: in the player's language already)
}

// ---- The desktop's Archipelago page (Aura Settings > Archipelago; port/host/desktop_options.cpp
// forwards its rows here): the slot, the room and its password for the servers this game starts
// (none in a browser or on a phone: a server has its own), and how it's going; on a server with a
// room, Connect and Disconnect too. The settings are imoq.ini's, saved as they're typed.

namespace {

enum ApRow { kApSlot, kApServer, kApPassword, kApStatus, kApConnect, kApDisconnect };
const char* const kApKeys[] = { "archipelago-slot", "archipelago-server", "archipelago-password" };

// The rows shown now, in order.
std::vector<ApRow> ap_rows()
{
    std::vector<ApRow> r { kApSlot };
    if (host::own_server_there()) {
        r.insert(r.end(), { kApServer, kApPassword });
    }
    r.push_back(kApStatus);
    if (g_by_server) {
        r.push_back(kApConnect);
        if (g_state != 0) {
            r.push_back(kApDisconnect);
        }
    }
    return r;
}

int ap_row(int i)
{
    const std::vector<ApRow> r = ap_rows();
    return i >= 0 && i < static_cast<int>(r.size()) ? r[static_cast<size_t>(i)] : -1;
}

// The status in the game's font: the row has room for about 21 letters.
std::string status_text(Status s, size_t items)
{
    switch (s) {
    case kNotConnected: return TRG("archipelago.not_connected", "not connected");
    case kConnecting: return TRG("archipelago.connecting", "connecting...");
    case kConnected:
        return items == 1 ? TRG("archipelago.connected_1_item", "connected, 1 item")
                          : PC_LocFormat(TRG("archipelago.connected_items", "connected, {0} items"), { std::to_string(items) });
    case kFailed: return TRG("archipelago.failed_retrying", "failed, retrying");
    case kWrongSlot: return TRG("archipelago.no_such_slot", "no such slot");
    case kWrongPassword: return TRG("archipelago.wrong_password", "wrong password");
    case kWrongGame: return TRG("archipelago.not_an_aura_slot", "not an Aura slot");
    case kOldVersion: return TRG("archipelago.version_too_old", "version too old");
    case kRefused: break;
    }
    return TRG("archipelago.refused", "refused");
}

// What the page says: the slot's connection, or what's missing for one.
std::string page_status()
{
    if (host::own_server_other_room()) {
        return TRG("archipelago.host_again_to_use_it", "host again to use it"); // (the room was changed since)
    }
    const online::Status st = online::status();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (get("archipelago-slot").empty()) {
        return TRG("archipelago.no_slot_name_set", "no slot name set");
    }
    if (g_by_server) {
        return status_text(g_status, g_items.size());
    }
    if (st.connected && st.failed.empty()) {
        return TRG("archipelago.server_has_no_room", "server has no room");
    }
    return host::own_server_there() && !get("archipelago-server").empty() ? TRG("archipelago.starts_in_the_world", "starts in The World")
                                                                        : TRG("archipelago.join_a_server", "join a server");
}

void put(char* out, int size, const std::string& s)
{
    if (size > 0) {
        std::snprintf(out, static_cast<size_t>(size), "%s", s.c_str());
    }
}

} // namespace

extern "C" int imoq_dt_ap_rows(void)
{
    ps2::HostAllocScope host_alloc;
    return static_cast<int>(ap_rows().size());
}

extern "C" int imoq_dt_ap_kind(int i)
{
    ps2::HostAllocScope host_alloc;
    int row = ap_row(i);
    return row < 0 || row == kApStatus ? PC_DT_INFO : row <= kApPassword ? PC_DT_TEXT : PC_DT_ACTION;
}

extern "C" void imoq_dt_ap_row(int i, char* label, int label_size, char* value, int value_size)
{
    ps2::HostAllocScope host_alloc;
    static const PC_LocText kLabels[] = { TRGN("archipelago.slot_name", "Slot name"), TRGN("archipelago.room", "Room (if you host)"),
        TRGN("archipelago.room_password", "Room password"), TRGN("archipelago.status", "Status"), TRGN("archipelago.connect", "Connect"),
        TRGN("archipelago.disconnect", "Disconnect") };
    int row = ap_row(i);
    put(label, label_size, row >= 0 ? PC_LocGameText(kLabels[row]) : "");
    std::string v;
    if (row >= 0 && row <= kApPassword) {
        v = get(kApKeys[row]);
        v = v.empty() ? TRG("archipelago.not_set", "(none)") : row == kApPassword ? "****" : v;
    }
    else if (row == kApStatus) {
        v = page_status();
    }
    else if (row == kApConnect) {
        v = TRG("archipelago.with_this_slot", "with this slot");
    }
    put(value, value_size, v);
}

extern "C" void imoq_dt_ap_text(int i, char* text, int size)
{
    ps2::HostAllocScope host_alloc;
    int row = ap_row(i);
    put(text, size, row >= 0 && row <= kApPassword ? get(kApKeys[row]) : std::string());
}

extern "C" void imoq_dt_ap_set_text(int i, const char* text)
{
    ps2::HostAllocScope host_alloc;
    int row = ap_row(i);
    if (row < 0 || row > kApPassword || !text) {
        return;
    }
    std::string t = text;
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    while (!t.empty() && t.front() == ' ') {
        t.erase(0, 1);
    }
    host::config::set(kApKeys[row], t); // (the slot: from the next Connect or server; the room: the next server started)
}

extern "C" int imoq_dt_ap_step(int i)
{
    ps2::HostAllocScope host_alloc;
    int row = ap_row(i);
    if (row != kApConnect && row != kApDisconnect) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    restart_locked(row == kApConnect);
    return 1;
}

std::vector<std::string> archipelago::take_toasts()
{
    std::deque<Toast> toasts;
    {
        std::lock_guard<std::mutex> lock(g_toasts_mutex);
        toasts.swap(g_toasts);
    }
    std::vector<std::string> out;
    for (Toast& t : toasts) {
        std::string text = PC_LocUiText(t.text);
        if (t.reason != kConnected) {
            t.args.push_back(PC_LocGameToUi(status_text(t.reason, 0)));
        }
        t.args.resize(2);
        out.push_back(PC_LocFormat(text.c_str(), { t.args[0], t.args[1] }));
    }
    return out;
}
