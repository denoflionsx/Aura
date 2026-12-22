// Archipelago multiworld, the game's side (the connection: port/net/archipelago.cpp). With
// imoq.ini's archipelago-server set, the save in play belongs to the room once The World is
// loaded, or an event gives Kite an item (the desktop's mail too), while connected
// (saveExt.archipelago keeps the room's seed). In a room's save:
//  - an event's gift to Kite (evmng.cpp 0x5d, 0x5e) that is one of the slot's locations isn't
//    given: it's a find, told to the server, and the toast says what it was ("Sword for Friend");
//  - the items the room sends (the slot's own finds too) go into Kite's items at a calm moment
//    (no menu, no scene), each once: the save counts how many it has. One the bag has no room for
//    waits, with those after it. A server takes back what a player gains in its fields from
//    nothing it knows: one with a room of its own is told of each (imoq_ap_took), one the game
//    runs lets them be (--keep-gains, own_server.cpp), and on any other they wait for the next town;
//  - an area keyword the room holds (the slot has a location for it: an event's 0x5a) isn't given
//    by any event (0x59, 0x5a): the shown one is a find; the room sends the keyword as an item;
//  - a member address the room holds (an event's 0x50 for it is a location) isn't given by any
//    event: the event's is a find, and the room sends the address as an item (the member can
//    then be invited); the event's own call (0x51, 0x52) still happens;
//  - an event area's Gott Statue that is a location gives its two random treasures, not its fixed
//    one: opening it is the find (menu.cpp ItemIdolMenu); a chest that is one gives nothing of its
//    own (ItemBoxMenu). One a party member opened is open here too: a find of this slot's as well;
//  - in a borrowed story (net_story.cpp) the finds count as ever; a story's things the room sends
//    (keywords, addresses, key items) go to this save's own story, and the leader's ending is no goal;
//  - reaching the goal's ending (0x94 in its event group) tells the server.
// Ids, as archipelago/export_world.py works them out: an item is category * 1000 + id + 1 (an
// area keyword: category 16, id its area code; a member address: category 17, id the member); a
// location group * 100000 + category * 1000 + id + 1, a statue 30000000 + area code * 10 +
// dungeon, a chest 31000000 + area code * 1000 + dungeon * 100 + its place.
#include "portability.h"
#include "pc_loc.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/dungeon.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/player.h"
#include "source/sdmng.h"
#include "source/skill.h"
#include "source/spcchar.h"
#include "source/world_man.h"
#include <algorithm>
#include "math.h"
#include "string.h"

extern "C" void ps2_log(const char* fmt, ...);
// port/net/archipelago.h (the runtime's side)
extern "C" int imoq_ap_state();
extern "C" unsigned imoq_ap_session();
extern "C" int imoq_ap_seed(char* out, int size);
extern "C" void imoq_ap_check(long long id);
extern "C" void imoq_ap_goal();
extern "C" void imoq_ap_hold(const unsigned* locations, int n, int drain, int ending);
extern "C" int imoq_ap_ending_group();
extern "C" int imoq_ap_item_count();
extern "C" long long imoq_ap_item(int i, char* text, int size);
extern "C" int imoq_ap_location_text(long long id, char* out, int size);
extern "C" int imoq_ap_locations(long long* out, int max);
extern "C" void imoq_ap_toast(const char* text);
extern "C" int imoq_ap_server_keeps();
extern "C" void imoq_ap_took(int n);
extern "C" int imoq_owner_is_server(void); // (port/net/presence.h)
extern "C" int imoq_field_served(void);    // (online.cpp)
extern "C" int imoq_story_host(void);      // (online.cpp: the server running our story, -1 none)
extern "C" int imoq_ap_slot_int(const char* key, int fallback);
int PC_NetTradeOffering();  // net_trade.cpp
void PC_KeepNow();          // net_saves.cpp
int PC_StoryBorrowing();    // net_story.cpp
void PC_WithOwnStory(void (*give)(int), int id, int key); // ... this save's own, while borrowing

namespace {

constexpr int kVol1Ending = 31;             // (the goal of a save bound before it kept its ending)
constexpr int kKeywords = 16;               // the keywords' item and location category
constexpr int kMembers = 17;                // the member addresses' item and location category
constexpr int kAbilities = 18;              // items: Data Drain (0), Progressive Sprint (1)
constexpr int kTraps = 19;                  // items: the traps, as kTrapSkills
// The traps' conditions, as a monster's spell gives them (skill.cpp _ccSkillModifyCondition):
// poison, paralysis, slow, sleep, confusion, curse.
const int kTrapSkills[] = { 0x9C, 0x9D, 0x9E, 0xA0, 0xA1, 0xA2 };
// Sprint's speed by level: the Speed Charm's 1.75 at the top (skill.cpp, its 0xB1).
const float kSprintSpeed[] = { 1.0f, 1.3f, 1.75f };
constexpr unsigned kPadL3 = 0x0200;         // (the game uses L3 for nothing: F on the keyboard)
constexpr unsigned kStatueBase = 30000000;
constexpr unsigned kChestBase = 31000000; // + area * 1000 + dungeon * 100 + its place among the dungeon's chests
// Milestones: the base of their location ids (+ the count reached since the save joined the
// room), what they count, for the log; saveExt.archipelago.bases holds the counts at the join.
constexpr unsigned kMilestones = 32000000;
struct Milestone {
    unsigned base;
    const char* what;
    int (*count)();
};
const Milestone kMilestoneKinds[] = {
    { 32000000, "chests opened", [] { return static_cast<int>(saveData->itemBoxCount); } },
    { 33000000, "Gott Statues opened", [] { return static_cast<int>(saveData->itemIdolCount); } },
    { 34000000, "Data Drains", [] { return static_cast<int>(saveData->drainCount); } },
    { 35000000, "magic portals sealed", [] { return static_cast<int>(saveData->circleCount); } },
    { 36000000, "areas gated to", [] { return static_cast<int>(saveData->areaCount); } },
};
static_assert(std::size(kMilestoneKinds) == decltype(saveExt.archipelago)::kBases);

unsigned g_session;    // the connection's session the finds were last sent in
std::vector<int> g_traps; // traps received, waiting for Kite in a field
bool g_sprinting;      // Sprint is on (L3 toggles it)
bool g_opened_by_party; // PC_ApOpened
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
        imoq_ap_toast(TR("archipelago.save_joins_the_room", "This save now plays the Archipelago room"));
    }
    if (ap.seed.size() != static_cast<size_t>(n) || memcmp(ap.seed.data(), seed, n) != 0) {
        if (!g_said_other) {
            g_said_other = true;
            imoq_ap_toast(TR("archipelago.save_of_another_room", "This save belongs to another Archipelago room: its finds stay here"));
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
    ap.drainShuffled = imoq_ap_slot_int("data_drain", 0) ? 1 : 0;
    if (int ending = imoq_ap_ending_group(); ending > 0) {
        ap.ending = static_cast<unsigned>(ending);
    }
    for (int i = 0; i < ap.kBases; i++) { // (the milestones count from here)
        if (ap.bases[i] == ap.kUnset) {
            ap.bases[i] = static_cast<unsigned>(std::max(0, kMilestoneKinds[i].count()));
            ps2_log("[archipelago] milestones of %s count from %u", kMilestoneKinds[i].what, ap.bases[i]);
        }
    }
    unsigned session = imoq_ap_session();
    static size_t checked;
    if (session != g_session || ap.locations.empty() || ap.checked.size() != checked) { // (or another save's in play)
        g_session = session;
        long long ids[1024];
        int n = imoq_ap_locations(ids, 1024);
        if (n > 0 && n <= 1024) {
            ap.locations.assign(ids, ids + n);
        }
        for (unsigned id : ap.checked) {
            imoq_ap_check(id);
        }
        checked = ap.checked.size();
        if (ap.goal) {
            imoq_ap_goal();
        }
    }
    return true;
}

// A location of the slot's reached: recorded, told to the server (now, or at the next connection),
// and its find toasted when it's another player's item. what: for the log.
void found(unsigned loc, const char* what)
{
    auto& ap = saveExt.archipelago;
    if (!contains(ap.checked, loc)) {
        ap.checked.push_back(loc);
    }
    else if (g_opened_by_party) {
        return; // (this game's own opening, told back)
    }
    imoq_ap_check(loc);
    char text[128];
    int whose = imoq_ap_location_text(loc, text, sizeof text);
    ps2_log("[archipelago] %s is location %u: %s", what, loc, whose ? text : "(not known yet)");
    if (whose == 2) {
        imoq_ap_toast(PC_LocFormat(TR("archipelago.found", "Found {0}"), { text }).c_str()); // (the slot's own items arrive as items: their toast is then)
    }
}

// Whether the room holds area code's keyword: the slot has a keyword location for it (each the
// world moves has one; the save keeps the slot's locations, so this holds offline too).
bool keyword_held(int code)
{
    for (unsigned loc : saveExt.archipelago.locations) {
        if (loc < kStatueBase && (loc - 1) / 1000 % 100 == kKeywords && static_cast<int>((loc - 1) % 1000) == code) {
            return true;
        }
    }
    return false;
}

// Whether the room holds member code's address: the slot has an address location for it.
bool member_held(int code)
{
    for (unsigned loc : saveExt.archipelago.locations) {
        if (loc < kStatueBase && (loc - 1) / 1000 % 100 == kMembers && static_cast<int>((loc - 1) % 1000) == code) {
            return true;
        }
    }
    return false;
}

// Whether Kite can take one more of an item: AddItem drops what the bag has no room for (40 kinds,
// 99 of each). A key item never waits: past 99 one more is nothing, and none can be thrown away.
bool bag_takes(int category, int id)
{
    if (category >= 15) {
        return true;
    }
    int have = saveData->GetItemNum(0, category, id);
    return have > 0 ? have < 99 : saveData->GetItemSlot(0) >= 0;
}

// A member address item: what the event would have done (evmng.cpp 0x50), the member listed
// (partyMemberFlag: invitable) and their level kept up with Kite's (partyMemberExp).
void give_member(int code)
{
    if (code <= 0 || code >= 21) {
        ps2_log("[archipelago] member address %d: no such member", code);
        return;
    }
    saveData->partyMemberFlag |= 1 << code;
    saveData->partyMemberExp |= 1 << code;
}

// A keyword item: what the event would have done (evmng.cpp 0x59), the area added to its server's
// gate list and its three words known.
void give_keyword(int code)
{
    EVENTAREA_INFO* info = worldman ? worldman->GetEventAreaInfo(code) : nullptr;
    WORDPARAM* a = worldman ? worldman->GetWordParamFromEvCode(code, 0) : nullptr;
    WORDPARAM* b = worldman ? worldman->GetWordParamFromEvCode(code, 1) : nullptr;
    WORDPARAM* c = worldman ? worldman->GetWordParamFromEvCode(code, 2) : nullptr;
    if (!info || !a || !b || !c) {
        ps2_log("[archipelago] keyword for area %d: no such area", code);
        return;
    }
    saveData->SetGateList(info->server, code);
    SetWordFlag(saveData, a->ID);
    SetWordFlag(saveData, b->ID);
    SetWordFlag(saveData, c->ID);
}

} // namespace

// evmng.cpp (PC_StoryFactsSend), before the server running our story hears where we are: what this
// save's room holds back, which its copy of the story holds back too.
void PC_ApHold()
{
    attach(); // (a save joins the room as soon as the server runs its story, on the desktop too)
    const auto& ap = saveExt.archipelago;
    if (bound()) {
        imoq_ap_hold(ap.locations.data(), static_cast<int>(ap.locations.size()), ap.drainShuffled ? 1 : 0,
            ap.ending ? static_cast<int>(ap.ending) : kVol1Ending);
    }
    else {
        imoq_ap_hold(nullptr, 0, 0, 0);
    }
}

int PC_ApKeyword(int grp, int code, int shown)
{
    attach();
    if (!bound() || !keyword_held(code)) {
        return 0;
    }
    unsigned loc = static_cast<unsigned>(grp * 100000 + kKeywords * 1000 + code + 1);
    if (shown && contains(saveExt.archipelago.locations, loc)) {
        char what[64];
        snprintf(what, sizeof what, "event %d's keyword for area %d", grp, code);
        found(loc, what);
    }
    return 1; // (held back: the room sends it)
}

int PC_ApMember(int grp, int code)
{
    attach();
    if (!bound() || !member_held(code)) {
        return 0;
    }
    unsigned loc = static_cast<unsigned>(grp * 100000 + kMembers * 1000 + code + 1);
    if (contains(saveExt.archipelago.locations, loc)) {
        char what[64];
        snprintf(what, sizeof what, "event %d's member address %d", grp, code);
        found(loc, what);
    }
    return 1; // (held back: the room sends it)
}

int PC_ApStatue(int field, int dungeon)
{
    attach();
    if (!bound() || field <= 0 || dungeon < 0 || dungeon > 9) {
        return 0;
    }
    unsigned loc = kStatueBase + static_cast<unsigned>(field * 10 + dungeon);
    if (!contains(saveExt.archipelago.locations, loc)) {
        return 0;
    }
    char what[64];
    snprintf(what, sizeof what, "area %d's Gott Statue", field);
    found(loc, what);
    return 1;
}

// A chest an event area's dungeon places (DUNGEON::SetEventGimmick: EditDungeon's gimmicks of
// type 0) is opened: 1 when it is a location of the room (found), so the chest gives nothing
// of its own. Which chest: its place among the dungeon's chests, matched by room (-1: any) and spot.
int PC_ApChest(int field, int dungeon, int floor, int room, float x, float y)
{
    attach();
    if (!bound() || field <= 0 || dungeon < 0 || dungeon > 9) {
        return 0;
    }
    for (const EDITDUNGEON& e : EditDungeon) {
        if (e.evNumber != field || e.index != dungeon || !e.gimname) {
            continue;
        }
        // (the chest of that room nearest the spot: the game may settle a chest a little off its place)
        int n = 0, best = -1;
        float bestDist = 500.0f;
        for (int i = 0; i < e.gimnum; i++) {
            const GIMMICKDATA& g = e.gimname[i];
            if (g.type != 0) {
                continue;
            }
            float d = fabsf(g.x - x) + fabsf(g.y - y);
            if (g.floor == floor && (room < 0 || g.index == room) && d < bestDist) {
                best = n;
                bestDist = d;
            }
            n++;
        }
        if (best < 0) {
            return 0;
        }
        unsigned loc = kChestBase + static_cast<unsigned>(field * 1000 + dungeon * 100 + best);
        if (!contains(saveExt.archipelago.locations, loc)) {
            return 0;
        }
        char what[64];
        snprintf(what, sizeof what, "area %d's chest %d", field, best + 1);
        found(loc, what);
        return 1;
    }
    return 0;
}

// net_enemies.cpp (take_loot): the server says a box (what 0, at pos) or the statue (1) of the
// dungeon floor here is open: opened by this game or another in the party. Theirs opens this game's
// copy, so it is this slot's find too.
void PC_ApOpened(int what, const float* pos)
{
    if (!game || game->area != 2 || !worldman || !g_entCtrl || !saveData || !bound()) {
        return;
    }
    const size_t before = saveExt.archipelago.checked.size();
    g_opened_by_party = true;
    if (what == 1) {
        PC_ApStatue(worldman->GetEventAreaNumber(), g_entCtrl->areaNum);
    }
    else if (what == 0) {
        PC_ApChest(worldman->GetEventAreaNumber(), g_entCtrl->areaNum, g_entCtrl->floor, -1, pos[0], pos[1]);
    }
    g_opened_by_party = false;
    if (saveExt.archipelago.checked.size() != before) {
        ps2_log("[archipelago] opened by a party member: this slot's find too");
    }
}

int PC_ApGift(int grp, int category, int id)
{
    if (category < 0 || category > 15 || id < 0 || id > 999) {
        return 0;
    }
    attach(); // (an event runs: a save is in play, the desktop's too)
    if (!bound()) {
        return 0;
    }
    unsigned loc = static_cast<unsigned>(grp * 100000 + category * 1000 + id + 1);
    if (!contains(saveExt.archipelago.locations, loc)) {
        return 0;
    }
    char what[64];
    snprintf(what, sizeof what, "event %d's gift (%d, %d)", grp, category, id);
    found(loc, what);
    return 1;
}

void PC_ApEnding(int grp)
{
    if (!bound()) {
        return;
    }
    if (PC_StoryBorrowing()) {
        ps2_log("[archipelago] ending %d reached in a borrowed story: not this save's goal", grp);
        return;
    }
    attach();
    int ending = saveExt.archipelago.ending ? static_cast<int>(saveExt.archipelago.ending) : kVol1Ending;
    if (grp != ending) {
        ps2_log("[archipelago] ending %d reached; the goal is ending %d", grp, ending);
        return;
    }
    saveExt.archipelago.goal = true;
    imoq_ap_goal();
    imoq_ap_toast(TR("archipelago.goal_complete", "Archipelago goal complete!"));
}

// The milestones reached: chests and Gott Statues opened, Data Drains, magic portals sealed and
// areas gated to since the save joined the room.
void milestones()
{
    auto& ap = saveExt.archipelago;
    int counts[std::size(kMilestoneKinds)];
    static int last[std::size(kMilestoneKinds)] = { -1, -1, -1, -1, -1 };
    static unsigned lastSession;
    bool moved = lastSession != g_session;
    for (size_t i = 0; i < std::size(kMilestoneKinds); i++) {
        counts[i] = std::max(0, kMilestoneKinds[i].count() - static_cast<int>(ap.bases[i]));
        moved |= counts[i] != last[i];
        last[i] = counts[i];
    }
    lastSession = g_session;
    if (!moved) { // (only when a count moves, or on a new connection)
        return;
    }
    for (unsigned loc : ap.locations) {
        if (loc < kMilestones || loc >= kMilestones + std::size(kMilestoneKinds) * 1000000 || contains(ap.checked, loc)) {
            continue;
        }
        size_t kind = (loc - kMilestones) / 1000000;
        int need = static_cast<int>((loc - kMilestones) % 1000000);
        if (counts[kind] >= need) {
            char what[64];
            snprintf(what, sizeof what, "%d %s", need, kMilestoneKinds[kind].what);
            found(loc, what);
        }
    }
}

// Sprint (the Progressive Sprint items): L3 turns it on and off; on, Kite runs at its speed
// while nothing slows him. It works without the room, in a save bound to one.
static void sprint_frame()
{
    auto& ap = saveExt.archipelago;
    if (!bound() || !ap.sprint) {
        g_sprinting = false;
        return;
    }
    if (!plw.pw) { // (between areas: it stays on)
        return;
    }
    static int test = getenv("IMOQ_TEST_SPRINT") ? 1 : 0; // (docs/testing.md: sprinting from the start)
    bool toggle = (ccSys->pad[0].push & kPadL3) && calm();
    if (test == 1) {
        test = 2;
        toggle = !g_sprinting;
    }
    if (toggle) {
        g_sprinting = !g_sprinting;
        imoq_ap_toast(g_sprinting ? TR("archipelago.sprint_on", "Sprint on") : TR("archipelago.sprint_off", "Sprint off"));
        ps2_log("[archipelago] sprint %s (level %u)", g_sprinting ? "on" : "off", ap.sprint);
    }
    ccCondition& c = plw.pw->condition;
    float speed = kSprintSpeed[std::min(ap.sprint, 2u)];
    static int logWait;
    if (test && g_sprinting && ++logWait % 600 == 0) {
        ps2_log("[archipelago] sprinting: area %d, speed x%.2f (%d)", game ? game->area : -1, c.speedValue, c.speed);
    }
    if (g_sprinting) {
        if (c.speedValue >= 1.0f) { // (a slow spell wins)
            c.speed = std::max<short>(c.speed, 8); // (runs out a few steps after it stops being set)
            c.speedValue = std::max(c.speedValue, speed);
        }
    }
    else if (c.speedValue == speed && c.speed > 0 && c.speed <= 8) {
        c.speed = 0; // (ours, not a Speed Charm's: off at once, also where conditions don't run out)
        c.speedValue = 1.0f;
    }
}

// The traps received: one at a time, a second apart, once Kite is in a field and free.
static void traps_frame()
{
    static int wait;
    if (g_traps.empty() || wait-- > 0) {
        return;
    }
    if (!plw.pw || !game || (game->area != 1 && game->area != 2) || game->request[0] || !calm()
        || plw.pw->condition.dead) {
        return;
    }
    int id = g_traps.front();
    g_traps.erase(g_traps.begin());
    _ccSkillModifyCondition(plw.pw, plw.pw, kTrapSkills[id]);
    const ccCondition& c = plw.pw->condition;
    ps2_log("[archipelago] trap %d sprung (condition skill 0x%x): area %d, poison %d paralysis %d speed %d x%.2f "
            "sleep %d confusion %d curse %d", id, kTrapSkills[id], game->area, c.poison, c.paralysis, c.speed,
            c.speedValue, c.sleep, c.confusion, c.curse);
    wait = 60;
}

// Game thread, each buffer swap (port/ps2/libgraph.cpp, through the hook).
void game_archipelago_poll()
{
    if (in_world()) {
        sprint_frame();
        traps_frame();
    }
    if (imoq_ap_state() == 0 || !in_world() || !attach()) { // (the first call starts the connection)
        return;
    }
    auto& ap = saveExt.archipelago;
    if (!calm()) {
        return;
    }
    milestones();
    bool served = imoq_field_served() != 0; // (also while the town after it loads: the server still has us there)
    if (game->area == 1 || game->area == 2) { // (between two of them nobody owns the place for a moment)
        served = served || imoq_owner_is_server() || imoq_story_host() >= 0;
    }
    if (served && !imoq_ap_server_keeps()) {
        return; // (its fields take back what they don't know of: in the next town)
    }
    imoq_ap_took(static_cast<int>(ap.applied));
    if (PC_NetTradeOffering()) {
        return; // (the server has both bags as they were offered)
    }
    const unsigned before = ap.applied;
    int count = imoq_ap_item_count();
    for (int given = 0; ap.applied < static_cast<unsigned>(count) && given < 4; given++) { // (a few a frame)
        char text[128];
        long long item = imoq_ap_item(static_cast<int>(ap.applied), text, sizeof text);
        int category = static_cast<int>((item - 1) / 1000), id = static_cast<int>((item - 1) % 1000);
        if (item > 0 && !bag_takes(category, id)) {
            static unsigned said = ~0u;
            if (said != ap.applied) {
                said = ap.applied;
                imoq_ap_toast(PC_LocFormat(TR("archipelago.bag_full", "No room in your bag for {0}"), { text }).c_str());
            }
            break;
        }
        ap.applied++;
        if (item <= 0) {
            continue;
        }
        if (category == kKeywords) {
            PC_WithOwnStory(give_keyword, id, 0);
        }
        else if (category == kMembers) {
            PC_WithOwnStory(give_member, id, 0);
        }
        else if (category == kAbilities && id == 0) {
            saveData->AddSkill(0, 2); // (Data Drain: G11's bracelet gives it otherwise)
            ps2_log("[archipelago] Data Drain learned");
        }
        else if (category == kAbilities && id == 1) {
            ap.sprint = std::min(ap.sprint + 1, 2u);
            if (ap.sprint == 1) {
                imoq_ap_toast(TR("archipelago.sprint_how", "Sprint: press L3 (F) to run"));
            }
        }
        else if (category == kTraps) {
            if (id >= 0 && id < static_cast<int>(std::size(kTrapSkills))) {
                g_traps.push_back(id);
            }
        }
        else if (category == 15) {
            PC_WithOwnStory([](int key) { saveData->AddItem(0, 15, key, 1); }, id, 1);
        }
        else {
            saveData->AddItem(0, category, id, 1);
        }
        imoq_ap_toast(PC_LocFormat(TR("archipelago.received", "Received {0}"), { text }).c_str());
    }
    if (ap.applied != before) {
        imoq_ap_took(static_cast<int>(ap.applied)); // (before what Kite carries is next told)
        PC_KeepNow(); // (a server's copy of the character has the items and their count together)
    }
}

// G11's bracelet (event op 0x7e): whether its Data Drain is held back (the room shuffles it).
int PC_ApDrainHeld()
{
    attach();
    if (!bound() || !saveExt.archipelago.drainShuffled) {
        return 0;
    }
    ps2_log("[archipelago] the bracelet's Data Drain is held back (the room sends it)");
    return 1;
}
