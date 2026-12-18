// Archipelago multiworld, the game's side (the connection: port/net/archipelago.cpp). With
// imoq.ini's archipelago-server set, the save in play belongs to the room once The World is
// loaded, or an event gives Kite an item (the desktop's mail too), while connected
// (saveExt.archipelago keeps the room's seed). In a room's save:
//  - an event's gift to Kite (evmng.cpp 0x5d, 0x5e) that is one of the slot's locations isn't
//    given: it's a find, told to the server, and the toast says what it was ("Sword for Friend");
//  - the items the room sends (the slot's own finds too) go into Kite's items at a calm moment
//    (no menu, no scene), each once: the save counts how many it has;
//  - reaching the goal's ending (0x94 in its event group) tells the server.
// Ids, as archipelago/export_world.py works them out: an item is category * 1000 + id + 1; a
// location group * 100000 + category * 1000 + id + 1.
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/sdmng.h"
#include "source/spcchar.h"
#include "string.h"

extern "C" void ps2_log(const char* fmt, ...);
// port/net/archipelago.h (the runtime's side)
extern "C" int imoq_ap_state();
extern "C" unsigned imoq_ap_session();
extern "C" int imoq_ap_seed(char* out, int size);
extern "C" void imoq_ap_check(long long id);
extern "C" void imoq_ap_goal();
extern "C" int imoq_ap_ending_group();
extern "C" int imoq_ap_item_count();
extern "C" long long imoq_ap_item(int i, char* text, int size);
extern "C" int imoq_ap_location_text(long long id, char* out, int size);
extern "C" int imoq_ap_locations(long long* out, int max);
extern "C" void imoq_ap_toast(const char* text);

namespace {

constexpr int kVol1Ending = 31;

unsigned g_session;    // the connection's session the finds were last sent in
bool g_said_other;     // told that this save is another room's

bool in_world()
{
    return saveData && game && game->area >= 0 && game->area <= 2 && ccGetCharParam(0);
}

bool calm()
{
    return ccMenu && ccMenu->CheckMenuType() == -1 && eventMng && !eventMng->puppetShow;
}

bool bound()
{
    return !saveExt.archipelago.seed.empty();
}

// Whether the save in play is the connected room's (binding it to the room if it's no room's).
bool ours()
{
    char seed[128];
    int n = imoq_ap_seed(seed, sizeof seed);
    if (n <= 0 || n >= static_cast<int>(sizeof seed)) {
        return false;
    }
    auto& ap = saveExt.archipelago;
    if (!bound()) {
        ap = {};
        ap.seed.assign(seed, seed + n);
        ps2_log("[archipelago] this save now plays room %s", seed);
        imoq_ap_toast("This save now plays the Archipelago room");
    }
    if (ap.seed.size() != static_cast<size_t>(n) || memcmp(ap.seed.data(), seed, n) != 0) {
        if (!g_said_other) {
            g_said_other = true;
            imoq_ap_toast("This save belongs to another Archipelago room: its finds stay here");
        }
        return false;
    }
    return true;
}

bool contains(const std::vector<unsigned>& v, unsigned id)
{
    for (unsigned x : v) {
        if (x == id) {
            return true;
        }
    }
    return false;
}

// With the room connected and the save in play its: the slot's locations, and after a new
// connection the finds made while away and the goal, sent again.
bool attach()
{
    if (imoq_ap_state() != 2 || !ours()) {
        return false;
    }
    auto& ap = saveExt.archipelago;
    unsigned session = imoq_ap_session();
    if (session != g_session) {
        g_session = session;
        long long ids[1024];
        int n = imoq_ap_locations(ids, 1024);
        if (n > 0 && n <= 1024) {
            ap.locations.assign(ids, ids + n);
        }
        for (unsigned id : ap.checked) {
            imoq_ap_check(id);
        }
        if (ap.goal) {
            imoq_ap_goal();
        }
    }
    return true;
}

} // namespace

int PC_ApGift(int grp, int category, int id)
{
    if (category < 0 || category > 15 || id < 0 || id > 999) {
        return 0;
    }
    attach(); // (an event runs: a save is in play, the desktop's too)
    if (!bound()) {
        return 0;
    }
    auto& ap = saveExt.archipelago;
    unsigned loc = static_cast<unsigned>(grp * 100000 + category * 1000 + id + 1);
    if (!contains(ap.locations, loc)) {
        return 0;
    }
    if (!contains(ap.checked, loc)) {
        ap.checked.push_back(loc);
    }
    imoq_ap_check(loc);
    char text[128];
    int whose = imoq_ap_location_text(loc, text, sizeof text);
    ps2_log("[archipelago] event %d's gift (%d, %d) is location %u: %s", grp, category, id, loc, whose ? text : "(not known yet)");
    if (whose == 2) {
        char line[160];
        snprintf(line, sizeof line, "Found %s", text);
        imoq_ap_toast(line); // (the slot's own items arrive as items: their toast is then)
    }
    return 1;
}

void PC_ApEnding(int grp)
{
    if (!bound()) {
        return;
    }
    int ending = imoq_ap_ending_group();
    if (grp != (ending >= 0 ? ending : kVol1Ending)) {
        return;
    }
    saveExt.archipelago.goal = true;
    imoq_ap_goal();
    imoq_ap_toast("Archipelago goal complete!");
}

// Game thread, each buffer swap (port/ps2/libgraph.cpp, through the hook).
void game_archipelago_poll()
{
    if (imoq_ap_state() == 0 || !in_world() || !attach()) { // (the first call starts the connection)
        return;
    }
    auto& ap = saveExt.archipelago;
    if (!calm()) {
        return;
    }
    int count = imoq_ap_item_count();
    for (int given = 0; ap.applied < static_cast<unsigned>(count) && given < 4; given++) { // (a few a frame)
        char text[128];
        long long item = imoq_ap_item(static_cast<int>(ap.applied), text, sizeof text);
        ap.applied++;
        if (item <= 0) {
            continue;
        }
        int category = static_cast<int>((item - 1) / 1000), id = static_cast<int>((item - 1) % 1000);
        saveData->AddItem(0, category, id, 1);
        char line[160];
        snprintf(line, sizeof line, "Received %s", text);
        imoq_ap_toast(line);
    }
}
