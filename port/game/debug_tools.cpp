// Debugging tools (docs/building.md): --warp-to and the overlay's Warp window (the ` menu), --story-to,
// --debug-strong and --debug-auto-text, for reaching a story scene or a place from boot and getting
// through it without playing there.
//
// Debug: straight to a field, a dungeon floor or a room, for testing a place without playing
// there (--warp-to A[:F[:R]], IMOQ_WARP, or the overlay's Warp window, the ` menu: game_warp_to). With
// --quick-start (into a town) and --story-to (the story up to it), a run can reach a story scene
// from boot.
// Online, a party's leader takes the party: the gate goes to the members (PC_PartyGateOut, as the
// Chaos Gate's), who follow into the dungeon and down its stairs as they do; a member can only warp
// to a room of the floor it is on (rooms aren't followed, and a member gating alone leaves).
//
// A is an event area's number (world_man.cpp: eventAreaInfo, 17 = Expansive Haunted Sea of Sand),
// F a floor of its dungeon, R a room on that floor. Each step waits until Kite is free (no scene
// change waiting, nothing playing), so the story's scenes on the way still play, then moves as the
// game does: the Chaos Gate's warp with the area's three keywords (WORLD_MAN::SetGenerateCode),
// its dungeon's entrance (as WORLD_MAN::Enter), the stairs to floor F (as DUNGEON::GotoNextRoom),
// and room R, its own scene (Kite at the room's origin, put on its ground as he is every frame).
// A scene change from here (the game control thread) ends the thread there and then: each step is
// moved on before it.
// On arriving in the dungeon it logs the floor's rooms and the story's event points (the rooms
// events wait in), for choosing R.
#include "portability.h"
#include "source/mother.h"
#include "time.h"
#include "source/ccSaveData.h"
#include "source/world_man.h"
#include "source/dungeon.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/entctrl.h"
#include "source/spcchar.h"
#include "source/spc.h"
#include "source/menu.h"
#include "source/player.h"
#include "stdlib.h"
#include "string.h"
#include "stdio.h"
#include "source/common.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/testhook.h"
#include "pc_room.h"

extern "C" void ps2_log(const char* fmt, ...);
void ccEventFlagSet(int grp); // evmng.cpp
#include "../net/presence.h"
void PC_PartyGateOut(int w0, int w1, int w2); // net_presence.cpp: a party follows
void PC_NetStoryJump();                        // net_story.cpp: progress for invitations, catch-ups
void PC_BodyFrame();                           // body.cpp
void PC_OracleFrame();                         // oracle.cpp
void PC_MouseCameraResetFrame();               // mouse_camera.cpp: the middle button's camera reset
void PC_NetFrame();                            // net_presence.cpp
void PC_ActionsFrame();                        // actions.cpp
void PC_HeadsFrame();                          // heads.cpp: the party's heads for UI mods' portraits

namespace {

int g_area = -1, g_floor = -1, g_room = -1;
int g_step; // 0 not parsed, 1 to the field, 2 into the dungeon, 3 to the floor, 4 to the room, 5 done
int g_wait; // frames Kite has been free where he is (a scene settles first)
bool g_listed;

void parse()
{
    g_step = 5;
    const char* e = getenv("IMOQ_WARP");
    if (!e || !*e) {
        return;
    }
    int n = sscanf(e, "%d:%d:%d", &g_area, &g_floor, &g_room);
    if (n < 1 || g_area <= 0) {
        ps2_log("[warp] can't read --warp-to %s (area[:floor[:room]])", e);
        return;
    }
    if (n < 2) {
        g_floor = -1;
    }
    if (n < 3) {
        g_room = -1;
    }
    ps2_log("[warp] to area %d, floor %d, room %d", g_area, g_floor, g_room);
    g_step = 1;
}

bool free_to_move()
{
    static int waited;
    if (!saveData || !game || !worldman || game->request[0] || !game->enableReset || game->inBattle || !eventMng || eventMng->puppetShow
        || eventMng->GetEnablePhase() < 5) {
        if (++waited % 600 == 0) { // what it waits for, now and then
            ps2_log("[warp] waiting: area %d, scene change %d, free %d, battle %d, scene %d, phase %d", game ? game->area : -1,
                game ? game->request[0] : -1, game ? game->enableReset : -1, game ? game->inBattle : -1, eventMng ? eventMng->puppetShow : -1,
                eventMng ? eventMng->GetEnablePhase() : -9);
        }
        g_wait = 0;
        return false;
    }
    waited = 0;
    return ++g_wait > 30;
}

// How many floors dungeon d has (DUNGEON::Generate makes these: an event area's all, one for the
// one-room types, else the area's number).
int floors_of(DUNGEON* d)
{
    if (d->type == 8 || d->type == 9) {
        return 1;
    }
    return d->isEventArea ? d->maxFloor : worldman->dungeonLevelNum;
}

void list_rooms(DUNGEON* d)
{
    ccChar* me = ccPartyManager.GetMemberChar(0);
    int b = game->GetBlock();
    ps2_log("[warp] dungeon %d floor %d: %d room(s); Kite in room %d at %.0f %.0f %.0f, the room at %.0f %.0f", game->GetDungeon(), d->level, d->floorRoomNum, b,
        me ? me->pos[0] : 0.0f, me ? me->pos[1] : 0.0f, me ? me->pos[2] : 0.0f, b >= 0 && b < 16 ? d->pos[d->level][b][0] : 0.0f,
        b >= 0 && b < 16 ? d->pos[d->level][b][1] : 0.0f);
    for (int i = 0; i < 16; i++) {
        ccEvPoint* p = eventMng->GetEvPoint(i);
        if (p->evnum >= 0) {
            ps2_log("[warp]   story event point %d: floor %d room %d", p->evnum, p->floor, p->block);
        }
    }
}

} // namespace

namespace {
volatile int g_asked; // the overlay's warp, waiting for the game control thread
int g_ask[3];

// Where to start a warp to area, floor, room from where Kite is: 1 from a town, 2 from the area's
// field, 3 or 4 from its dungeon; 5 there already or not from here.
int first_step(int area, int floor, int room)
{
    bool member = imoq_online_active() && imoq_party_in() && !imoq_party_leading();
    bool in_area = game->area != 0 && game->GetField() == area;
    if (member) {
        if (game->area == 2 && in_area && floor == game->GetFloor() && room >= 0) {
            return 4;
        }
        ps2_log("[warp] a party member follows the leader: only to a room of this floor");
        return 5;
    }
    if (game->area == 0) {
        return 1;
    }
    if (!in_area) {
        ps2_log("[warp] in another area: go back to a town first");
        return 5;
    }
    if (game->area == 1) {
        return floor >= 0 ? 2 : 5;
    }
    return floor >= 0 && floor != game->GetFloor() ? 3 : room >= 0 ? 4 : 5;
}
} // namespace

namespace {
volatile int g_give; // the overlay's item, waiting for the game control thread
int g_give_item[3];
} // namespace

// The overlay (Warp window): Kite is given count of item id in category (ccSaveData::AddItem), for a story
// step that wants an item he hasn't come by.
void game_give_item(int category, int id, int count) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_give_item)
{
    g_give_item[0] = category;
    g_give_item[1] = id;
    g_give_item[2] = count;
    g_give = 1;
}

// The overlay (Warp window), through the game's hooks: warp to area, floor (-1: the field), room (-1: as
// the stairs leave Kite).
void game_warp_to(int area, int floor, int room) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_warp_to)
{
    g_ask[0] = area;
    g_ask[1] = floor;
    g_ask[2] = room;
    g_asked = 1;
}

// ... where Kite is (here: area 0 town, 1 field, 2 dungeon; the field or area's number; floor;
// room) and the story's event points (floor, room pairs), how many; busy: a warp is under way.
int game_warp_info(int* here, int* points, int max, int* busy)
{
    here[0] = here[1] = here[2] = here[3] = -1;
    *busy = g_step > 0 && g_step < 5;
    if (!saveData || !game || !worldman || !eventMng) {
        return 0;
    }
    here[0] = game->area;
    here[1] = game->area ? game->GetField() : game->town;
    here[2] = game->area == 2 ? game->GetFloor() : -1;
    here[3] = game->area == 2 ? game->GetBlock() : -1;
    int n = 0;
    for (int i = 0; i < 16 && n < max; i++) {
        ccEvPoint* p = eventMng->GetEvPoint(i);
        if (p->evnum >= 0 && p->floor >= 0 && p->floor < 10) {
            points[n * 2] = p->floor;
            points[n * 2 + 1] = p->block;
            n++;
        }
    }
    return n;
}

// IMOQ_TEST_GATE=A,B,C[,S] (testing): once Kite is free in a town, the Chaos Gate to keywords A, B, C
// (word ids, as WORLD_MAN::SetGenerateCode takes them): an ordinary keyword field, for tests that
// need one rather than an event area (--warp-to). With S, on server S (0-4): to its town first.
void PC_PartyGateOut(int w0, int w1, int w2); // net_presence.cpp
void test_gate()
{
    static int state = -1, w[3], server = -1, wait;
    if (state < 0) {
        const char* e = getenv("IMOQ_TEST_GATE");
        state = e && sscanf(e, "%d,%d,%d,%d", &w[0], &w[1], &w[2], &server) >= 3 ? 1 : 0;
    }
    if (state != 1 || !saveData || !game || !worldman || game->area != 0 || !free_to_move()) {
        wait = 0;
        return;
    }
    if (++wait < 120) {
        return;
    }
    // with IMOQ_TEST_PARTY, the party first: the members follow the gate only once they're in it
    static const char* test_party = getenv("IMOQ_TEST_PARTY");
    // and each game has made the others' characters, only done in town (ten seconds for it)
    static int together;
    together = imoq_party_in() ? together + 1 : 0;
    if (test_party && *test_party && imoq_online_active() && together < 600) {
        return;
    }
    if (server >= 0 && server < 5 && server != game->GetServer()) {
        ps2_log("[warp] IMOQ_TEST_GATE: to server %d's town first (this is %d's)", server, game->GetServer());
        wait = 0;
        game->ChangeArea(0, server);
        return;
    }
    state = 2; // (first: the scene change may not come back here)
    ps2_log("[warp] IMOQ_TEST_GATE: gating to keywords %d %d %d", w[0], w[1], w[2]);
    PC_PartyGateOut(w[0], w[1], w[2]); // (net_presence.cpp: a party follows, as the Chaos Gate's)
    ccSpcManager.DeleteNoPartyMember();
    saveData->SetGateRecord(game->GetServer(), w[0] * 1000000 + w[1] * 1000 + w[2]);
    saveData->areaCount = saveData->areaCount < 10000 ? saveData->areaCount + 1 : 10000;
    worldman->SetGenerateCode(w[0], w[1], w[2]);
}

// IMOQ_TEST_INTO_DUNGEON=1 (testing, mmo-server 6b): once Kite is free in a keyword field (with
// IMOQ_TEST_GATE), into its first dungeon, as its entrance would take him.
void test_into_dungeon()
{
    static int on = -1, wait;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_INTO_DUNGEON");
        on = e && atoi(e) > 0 ? 1 : 0;
    }
    // (a fight doesn't stop him: the field's enemies may be on him from the start)
    if (on != 1 || !saveData || !game || !worldman || game->area != 1 || worldman->GetEventAreaNumber() != 0 || game->request[0] || !game->enableReset
        || !eventMng || eventMng->puppetShow || eventMng->GetEnablePhase() < 5) {
        wait = 0;
        return;
    }
    if (++wait < 300) {
        return;
    }
    on = 2;
    ps2_log("[warp] IMOQ_TEST_INTO_DUNGEON: into the field's dungeon");
    worldman->position[0] = worldman->position[1] = worldman->position[2] = worldman->position[3] = 0.0f;
    game->ChangeArea(2, 0);
}

// IMOQ_TEST_DUNGEON_HOPS=F:R,F:R,... (testing, mmo-server 6b): in a keyword dungeon, every 20
// seconds (IMOQ_TEST_DUNGEON_HOPS_S) the next of these: to floor F's room R (R -1: as its stairs leave Kite), as the
// overlay's warp does.
void test_dungeon_hops()
{
    static const char* hops = getenv("IMOQ_TEST_DUNGEON_HOPS");
    static int wait;
    if (!hops || !*hops || !game || !worldman || game->area != 2 || game->GetField() != 0 || game->request[0] || !game->enableReset || worldman->flag != 2) {
        wait = 0;
        return;
    }
    static const int every = getenv("IMOQ_TEST_DUNGEON_HOPS_S") ? std::max(5, atoi(getenv("IMOQ_TEST_DUNGEON_HOPS_S"))) * 60 : 1200;
    if (++wait < every) {
        return;
    }
    wait = 0;
    int f, r;
    if (sscanf(hops, "%d:%d", &f, &r) == 2) {
        ps2_log("[warp] IMOQ_TEST_DUNGEON_HOPS: to floor %d room %d", f, r);
        game_warp_to(0, f, r);
    }
    const char* comma = strchr(hops, ',');
    hops = comma ? comma + 1 : "";
}

// IMOQ_TEST_DUNGEONTOUR=A,B,C;A,B,C;... (testing, mmo-server 6a): from a town, to each keyword
// field in turn and into its dungeon, whose layout PC_DungeonDump logs as it's made; then back to
// the town for the next. tools/mmo_dungeon_check.py compares the log with the mmo server's layout.
static int g_tour_done = -1; // the dungeon the dump saw last (the tour's index)
static int g_tour = -1;
void test_dungeon_tour()
{
    static const char* list = getenv("IMOQ_TEST_DUNGEONTOUR");
    static int wait, state; // 0 to gate, 1 gated (to the dungeon), 2 in it
    if (!list || !*list || !saveData || !game || !worldman || !free_to_move() || game->request[0]) {
        wait = 0;
        return;
    }
    if (++wait < 120) {
        return;
    }
    wait = 0;
    if (game->area == 0 && state != 1) {
        const char* at = list;
        for (int i = 0; i <= g_tour && at; i++) {
            at = strchr(at, ';');
            at = at ? at + 1 : nullptr;
        }
        int w[3];
        if (!at || sscanf(at, "%d,%d,%d", &w[0], &w[1], &w[2]) != 3) {
            ps2_log("[dungeon] tour done (%d)", g_tour + 1);
            list = "";
            return;
        }
        g_tour++;
        state = 1;
        ps2_log("[dungeon] tour %d: keywords %d %d %d on server %d, volume %d", g_tour, w[0], w[1], w[2], game->GetServer(), volumeNum);
        ccSpcManager.DeleteNoPartyMember();
        saveData->SetGateRecord(game->GetServer(), w[0] * 1000000 + w[1] * 1000 + w[2]);
        worldman->SetGenerateCode(w[0], w[1], w[2]);
        return;
    }
    if (game->area == 1 && state == 1) {
        if (worldman->flag != 1 || worldman->GetEventAreaNumber() != 0) {
            ps2_log("[dungeon] tour %d: not a keyword field's dungeon (event area %d): skipped", g_tour, worldman->GetEventAreaNumber());
            state = 0;
            game->ChangeArea(0, game->GetServer());
            return;
        }
        state = 2;
        worldman->position[0] = worldman->position[1] = worldman->position[2] = worldman->position[3] = 0.0f;
        game->ChangeArea(2, 0);
        return;
    }
    if (game->area == 2 && g_tour_done == g_tour) {
        // again until it takes (a forest's first may not)
        if (state != 2) {
            ps2_log("[dungeon] tour %d: back to the town again", g_tour);
        }
        state = 0;
        game->ChangeArea(0, game->GetServer());
    }
}

// world_man.cpp (WORLD_MAN::GO, PC_PORT): a dungeon just made, logged for IMOQ_TEST_DUNGEONTOUR.
void PC_DungeonDump(DUNGEON* d)
{
    static const char* list = getenv("IMOQ_TEST_DUNGEONTOUR");
    if (!list || !d || d->isEventArea) {
        return;
    }
    int floors = floors_of(d);
    ps2_log("[dungeon] made type %d levels %d floors %d dungeon %d", d->type, worldman->dungeonLevelNum, floors, game->GetDungeon());
    for (int f = 0; f < floors && f < d->maxFloor; f++) {
        ps2_log("[dungeon] floor %d up %d down %d start %.1f %.1f %.1f %.4f / %.1f %.1f %.1f %.4f", f, d->UpRoom[f], d->DownRoom[f], d->startpos[f][0][0], d->startpos[f][0][1], d->startpos[f][0][2], d->startpos[f][0][3],
            d->startpos[f][1][0], d->startpos[f][1][1], d->startpos[f][1][2], d->startpos[f][1][3]);
        for (int r = 0; r < d->roomsPerFloor; r++) {
            ANIM_INFO& a = d->animIdx[f][r];
            if (!a.info) {
                continue;
            }
            const char* model = (d->symFloor == f && d->symBlock == r && (d->symFlag || d->lakeFlag)) ? "(statue)" : a.info[(int)a.k].roomobj[(int)a.r];
            ps2_log("[dungeon] room %d %d %s %.1f %.1f %.4f size %d", f, r, model, d->pos[f][r][0], d->pos[f][r][1], d->rotate[f][r], a.size);
        }
    }
    for (int i = 0; i < std::ssize(d->gimPos); i++) {
        GIMPOS& g = d->gimPos[i];
        if (g.type >= 0) {
            ps2_log("[dungeon] gim %d %d %d %.1f %.1f %.1f %.4f", g.floor, g.room, g.type, g.pos[0], g.pos[1], g.pos[2], g.dirc[2]);
        }
    }
    ps2_log("[dungeon] made done");
    g_tour_done = g_tour;
}

// IMOQ_TEST_SAY=N:LINE|N:LINE|... (docs/testing.md): says each line in the chat N seconds after
// Kite first stands in The World online (a staff command, "/summon Elk", too).
static void test_say()
{
    static const char* next = getenv("IMOQ_TEST_SAY");
    static time_t since;
    if (!next || !*next || !imoq_online_active() || !game || game->request[0] || !ccPartyManager.GetMemberChar(0)) {
        return;
    }
    if (!since) {
        since = time(0);
    }
    const char* line = strchr(next, ':');
    if (!line) {
        next = "";
        return;
    }
    if (time(0) - since < atoi(next)) {
        return;
    }
    const char* end = strchr(++line, '|');
    char text[80];
    snprintf(text, sizeof text, "%.*s", (int)(end ? end - line : strlen(line)), line);
    next = end ? end + 1 : "";
    imoq_chat_say(text);
}

// Each frame of the game control thread (PC_GameCtrlFrame, below).
void PC_DebugWarpFrame()
{
    test_say();
    test_gate();
    test_dungeon_tour();
    test_into_dungeon();
    test_dungeon_hops();
    if (g_step == 0) {
        parse();
    }
    if (g_give && saveData) {
        g_give = 0;
        saveData->AddItem(0, g_give_item[0], g_give_item[1], g_give_item[2]);
        ps2_log("[warp] Kite is given %d of item %d (category %d)", g_give_item[2], g_give_item[1], g_give_item[0]);
    }
    // IMOQ_TEST_WARPS=F,F,... (docs/testing.md): after --warp-to, to each of these floors of its
    // area in turn, each once Kite has stood free 300 frames where the last left him (a party
    // leader's floor changes for the members to follow, again and again).
    static const char* warps = getenv("IMOQ_TEST_WARPS");
    if (warps && *warps && g_step == 5 && !g_asked && g_area > 0 && game && worldman && game->area == 2) {
        static int free_for;
        if (game->request[0] || game->inBattle || !game->enableReset) {
            free_for = 0;
        }
        else if (++free_for > 300) {
            free_for = 0;
            g_ask[0] = g_area;
            g_ask[1] = atoi(warps);
            g_ask[2] = -1;
            g_asked = 1;
            const char* comma = strchr(warps, ',');
            warps = comma ? comma + 1 : "";
        }
    }
    if (g_asked && saveData && game && worldman) {
        g_asked = 0;
        g_area = g_ask[0];
        g_floor = g_ask[1];
        g_room = g_ask[2];
        g_listed = false;
        g_step = first_step(g_area, g_floor, g_room);
        ps2_log("[warp] to area %d, floor %d, room %d (from step %d)", g_area, g_floor, g_room, g_step);
    }
    if (g_step == 4 && game && worldman && game->area == 2 && game->GetBlock() == g_room && !game->request[0]) {
        ps2_log("[warp] in room %d", g_room); // there: whatever happens in it (a fight, a scene)
        g_step = 5;
        const char* sp = getenv("IMOQ_WARP_SPECIAL");
        if (sp && *sp && *sp != '0') { // then on through its special room, as the door does (world_man.cpp: -255)
            g_step = 6;
        }
        return;
    }
    if (g_step == 6 && free_to_move()) {
        g_step = 5;
        int a = worldman->eventAreaNumber;
        ps2_log("[warp] through event area %d's special room", a);
        switch (a) {
        case 27:
            game->ChangeArea(1, 1);
            game->ChangeArea(1, 2); // (retail falls through)
            break;
        case 46:
            game->ChangeArea(1, 2);
            break;
        case 73:
            game->ChangeArea(1, 4);
            break;
        case 47:
            game->ChangeArea(1, 10);
            break;
        case 108:
            game->ChangeArea(1, 9);
            break;
        case 66:
            game->ChangeArea(1, 67);
            break;
        default:
            ps2_log("[warp] event area %d has no special room", a);
            break;
        }
        return;
    }
    if (g_step >= 5 || !free_to_move()) {
        return;
    }
    // With IMOQ_TEST_PARTY (the party test, docs/testing.md), the host's warp waits for the party:
    // the members follow its gate only once they're in it.
    static const char* test_party = getenv("IMOQ_TEST_PARTY");
    if (g_step == 1 && test_party && *test_party && imoq_online_active() && !imoq_party_in()) {
        return;
    }
    g_wait = 0;
    if (g_step == 1) {
        if (game->area != 0) {
            if (game->area == 1 && game->GetField() == g_area) {
                g_step = g_floor >= 0 ? 2 : 5; // already there
            }
            return; // the warp starts from a town
        }
        EVENTAREA_INFO* info = worldman->GetEventAreaInfo(g_area);
        if (!info || info->code != g_area || !info->wordA || !*info->wordA) { // (one no gate goes to: the story takes Kite there)
            ps2_log("[warp] event area %d has no keywords: no gate goes there", g_area);
            g_step = 5;
            return;
        }
        WORDPARAM* a = worldman->GetWordParamFromEvCode(g_area, 0);
        WORDPARAM* b = worldman->GetWordParamFromEvCode(g_area, 1);
        WORDPARAM* c = worldman->GetWordParamFromEvCode(g_area, 2);
        if (!info || !a || !b || !c || info->code != g_area) {
            ps2_log("[warp] no event area %d", g_area);
            g_step = 5;
            return;
        }
        if (info->server != game->GetServer() && info->server >= 0 && info->server < 5) {
            // Its server's town first (towns 0 to 4 are servers 0 to 4's): the story checks which
            // town a field was reached from.
            ps2_log("[warp] area %d is on server %d; this town is on %d: to its town first", g_area, info->server, game->GetServer());
            game->ChangeArea(0, info->server);
            return;
        }
        ps2_log("[warp] gating to %s %s %s", info->wordA, info->wordB, info->wordC);
        ccSpcManager.DeleteNoPartyMember();
        PC_PartyGateOut(a->ID, b->ID, c->ID);
        g_step = g_floor >= 0 ? 2 : 5; // first: the scene change ends this thread (no return)
        worldman->SetGenerateCode(a->ID, b->ID, c->ID);
        return;
    }
    if (g_step == 2) {
        if (game->area != 1) {
            return;
        }
        EVENTAREA_INFO* info = worldman->GetEventAreaInfo(game->GetField());
        if (worldman->flag != 1 || (info && info->model == 1)) {
            ps2_log("[warp] can't enter this field's dungeon (field %d)", game->GetField());
            g_step = 5;
            return;
        }
        ps2_log("[warp] into the dungeon");
        worldman->eventAreaNumber = game->GetField();
        worldman->position[0] = worldman->position[1] = worldman->position[2] = worldman->position[3] = 0.0f;
        g_step = 3; // (first, as above)
        game->ChangeArea(2, 0);
        return;
    }
    DUNGEON* d = worldman->Current_Dungeon();
    if (!d || worldman->flag != 2) {
        return;
    }
    if (g_step == 3) {
        if (!g_listed || d->level == g_floor) {
            g_listed = d->level == g_floor;
            list_rooms(d);
        }
        if (d->level == g_floor || g_floor < 0 || g_floor >= 10) {
            g_step = g_room >= 0 ? 4 : 5;
            return;
        }
        if (g_floor >= floors_of(d)) {
            ps2_log("[warp] this dungeon has no floor %d (%d floors)", g_floor, floors_of(d));
            g_step = 5;
            return;
        }
        // The stairs (GotoNextRoom): down arrives at the floor's way up, up at its way down.
        bool down = g_floor > d->level;
        ps2_log("[warp] %s to floor %d", down ? "down" : "up", g_floor);
        worldman->specialRoom = -1;
        d->mapHideFlag = 1;
        SetMapStatus(3, ccMenu);
        d->ClearRoom();
        sceVu0CopyVector(worldman->position, d->startpos[g_floor][down ? 0 : 1]);
        d->SetRoom(g_floor, down ? d->UpRoom[g_floor] : d->DownRoom[g_floor]);
        d->roomEnterFlag = 1;
        d->level = g_floor;
        game->ChangeScene(2, -2, -2, -2, g_floor, down ? 0 : d->DownRoom[g_floor]);
        return;
    }
    if (g_step == 4) {
        if (g_room >= d->floorRoomNum || g_room >= 15) {
            ps2_log("[warp] floor %d has no room %d (%d rooms)", d->level, g_room, d->floorRoomNum);
            g_step = 5;
            return;
        }
        ps2_log("[warp] to room %d", g_room);
        worldman->specialRoom = -1;
        d->ClearRoom();
        // The room's origin: the dungeon sets only its x and y (the rest is whatever its heap block
        // held), and the ground is found from there, as the game's own room changes do.
        worldman->position[0] = d->pos[d->level][g_room][0];
        worldman->position[1] = d->pos[d->level][g_room][1];
        worldman->position[2] = 0.0f;
        worldman->position[3] = 0.0f;
        d->SetRoom(d->level, g_room);
        d->roomEnterFlag = 1;
        game->ChangeScene(2, -2, -2, -2, d->level, g_room);
    }
}

// message.cpp (ccMessage::Check, each frame a message box waits): --debug-auto-text
// (IMOQ_AUTO_TEXT) confirms it every 20 frames, so a scripted run gets through the story's text
// (a question takes its first answer).
void PC_StoryCatchUpTo(int grp, unsigned long long mask); // net_story.cpp
int PC_DebugAutoText()
{
    static int on = -1, frames;
    if (on < 0) {
        const char* e = getenv("IMOQ_AUTO_TEXT");
        on = e && *e && *e != '0';
    }
    return on && ++frames % 20 == 0;
}

// --story-to G (IMOQ_STORY_TO): once in a town, the main story before script group G is done,
// flags only, as the game does for a later volume (evmng.cpp: ccStartEvent).
// evmng.cpp (the event thread, each frame): --story-to G, once, in a town: the main story's groups
// before G done, flags only (ccEventFlagSet: every event at level 1, which sets the group's end, bit
// 63), and that end taken as the game takes it when the event thread starts (ccStartThEvent: bit
// 62, what the next group waits for), so G can start at once.
// IMOQ_STORY_MAP=G (testing): once, group G's events as its script lays them out: each one's place
// (the scene it opens in), its phase and where it sits in the table, and which register a boss
// (an entry of type 7), walked as the game walks done events (nothing runs).
extern ccEvTbl* eventTbl[10];
void story_map()
{
    static int grp = -2;
    if (grp == -2) {
        const char* e = getenv("IMOQ_STORY_MAP");
        grp = e && *e ? atoi(e) : -1;
    }
    if (grp < 0 || grp >= 500 || !eventMng) {
        return;
    }
    int g = grp;
    grp = -1;
    signed short* start = eventTbl[g / 50][g % 50].tbl;
    signed short* eot = start;
    if (!eot) {
        return;
    }
    ccEvCurrentOpen keep = eventMng->currentOpen;
    eventMng->CheckOpen(eot, g, -1, 0);
    eventMng->ClearCurrentOpen();
    for (int ev = 0; ev < 62 && *eot != -1; ev++) {
        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }
        signed short* at = eot;
        eventMng->CheckOpen(eot, g, ev, 0);
        eventMng->Execute(eot, g, ev, 0);
        int boss = -1;
        for (signed short* q = at; q + 1 < eot; q++) {
            if (q[0] == 11 && q[1] == 7) {
                boss = q[2];
            }
        }
        ccEvScene& sc = eventMng->currentOpen.scene;
        ps2_log("[story] map %d.%d: table %d-%d, area %d town %d field %d dungeon %d floor %d block %d, phase %d%s", g, ev, (int)(at - start),
            (int)(eot - start), sc.area, sc.town, sc.field, sc.dungeon, sc.floor, sc.block, eventMng->currentOpen.phase.phase, boss >= 0 ? " BOSS" : "");
        if (boss >= 0) {
            ps2_log("[story] map %d.%d registers boss %d", g, ev, boss);
        }
    }
    eventMng->currentOpen = keep;
}

void PC_StoryFlagSetDump(); // port/game/net_saves.cpp

void PC_StoryJump()
{
    story_map();
    static int target = -2;
    if (target == -2) {
        const char* e = getenv("IMOQ_STORY_TO");
        target = e && *e ? atoi(e) : -1;
    }
    PC_NetStoryJump();
    // IMOQ_STORY_UNDO=G (testing): once in a town, the main story's groups from G on not done (their
    // event flags cleared), so a save past them plays them again (the tutorial, group 3).
    static int undo = -2;
    if (undo == -2) {
        const char* e = getenv("IMOQ_STORY_UNDO");
        undo = e && *e ? atoi(e) : -1;
    }
    if (undo > 0 && saveData && game && worldman && game->area == 0) {
        for (int grp = undo; grp < 50; grp++) {
            saveData->eventFlag[grp] = 0;
        }
        ps2_log("[story] IMOQ_STORY_UNDO=%d: groups %d to 49 not done", undo, undo);
        undo = -1;
    }
    if (saveData && game && worldman && game->area == 0) {
        PC_StoryFlagSetDump(); // (IMOQ_STORY_FLAGSET: port/game/net_saves.cpp)
    }
    if (target <= 0 || !saveData || !game || !worldman || game->area != 0) {
        return;
    }
    int to = target < 50 ? target : 50;
    target = -1;
    const slong kEnd = (slong)1 << 63, kDone = (slong)1 << 62;
    int n = 0;
    for (int grp = 1; grp < to; grp++) {
        if (!(saveData->eventFlag[grp] & (kEnd | kDone))) {
            ccEventFlagSet(grp);
            n++;
        }
        if (saveData->eventFlag[grp] & kEnd) {
            saveData->eventFlag[grp] |= kDone;
        }
    }
    ps2_log("[story] --story-to %d: %d script group(s) done (flags only)", to, n);
    // --story-to G.K: and group G's events before K too, flags only (the catch-up path), to reach a
    // step inside a group (a boss: testing).
    const char* dot = strchr(getenv("IMOQ_STORY_TO"), '.');
    int k = dot ? atoi(dot + 1) : 0;
    if (k > 0 && to < 50) {
        PC_StoryCatchUpTo(to, k >= 64 ? ~0ull : (1ull << k) - 1);
        ps2_log("[story] --story-to %d.%d: its events before %d as well (flags only)", to, k, k);
    }
}

// --debug-strong (IMOQ_DEBUG_STRONG=1): Kite's hits on enemies take what the game's damage allows
// at most (9999) and enemies' hits on him nothing, so a save the story was jumped forward on
// (--story-to, flags only: no levels or gear from the way there) can get through the story's fights.
// A boss type (the Data Bugs) has its protection broken by each hit and is never killed by one, so
// it can be Data Drained.
int PC_DebugStrongOn() // (oracle.cpp: a traced hit's outcome isn't the rules')
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_DEBUG_STRONG");
        on = e && *e && *e != '0';
        if (on) {
            ps2_log("[debug] --debug-strong: Kite's hits do the most there is, enemies' none");
        }
    }
    return on;
}

// common.cpp (ccChar::CalcBattleDamage): a hit's damage as worked out, by on target.
int PC_DebugDamage(ccChar* by, ccChar* target, int dmg)
{
    int on = PC_DebugStrongOn();
    if (!on || dmg < 0) {
        return dmg;
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (!kite || !target || !by) {
        return dmg;
    }
    if (by == kite && (target->base->type & 0x40)) {
        // A boss type (the Data Bugs): its protection breaks with this hit (the game breaks it when
        // the gauge is full and the hit doesn't kill: CalcBattleDamage, just after this), and it is
        // never the last hit, so Data Drain gets its chance.
        ccEnemyParam* ep = EnemyParamOf(target);
        ccEnemyParamData* epd = ccGetEnemyParam(target->base->id);
        if (ep && epd && epd->maxPP >= 0 && ep->PP >= 0 && !ep->PPcount) {
            ep->PP = epd->maxPP;
        }
        int left = target->HP - 1;
        return left <= 0 ? 0 : left < 9999 ? left : 9999;
    }
    if (by == kite && (target->base->type & 0xA0)) { // (0x80: the story's bosses, the Phases)
        return 9999;
    }
    if (target == kite && (by->base->type & 0xE0)) { // (the story's bosses too)
        return 0;
    }
    return dmg;
}

// IMOQ_TEST_ROOMS=N (testing, issue #14): in a dungeon, a walk through the doors to another room of
// the floor every N frames (the test hook's GotoRoom, as the runner walks), for timing room changes
// (IMOQ_ROOM_TIMING).
void test_rooms_frame()
{
    // (IMOQ_ROOM_TIMING: the first frame Kite is free again after a scene change)
    static bool was_busy;
    if (PC_RoomTiming() && game && eventMng) {
        bool busy = game->request[0] || !game->enableReset || eventMng->puppetShow || eventMng->GetEnablePhase() < 5;
        if (was_busy && !busy) {
            PC_RoomTime("Kite free");
        }
        was_busy = busy;
    }
    static int every = -2, wait, target = -1, tries;
    if (every == -2) {
        const char* e = getenv("IMOQ_TEST_ROOMS");
        if (e && strncmp(e, "stairs:", 7) == 0) {
            e += 7;
        }
        every = e && *e ? atoi(e) : -1;
    }
    if (every <= 0 || !game || !worldman || !ccTestWorld || game->area != 2 || game->request[0]) {
        return;
    }
    DUNGEON* d = worldman->Current_Dungeon();
    if (!d || ++wait < every) {
        return;
    }
    wait = 0;
    int rooms = d->room.Height();
    // IMOQ_TEST_ROOMS=stairs:N: only the stairs, down to the last floor and back up, walking to each
    // floor's stair room first
    static const bool stairs = getenv("IMOQ_TEST_ROOMS") && strncmp(getenv("IMOQ_TEST_ROOMS"), "stairs", 6) == 0;
    static bool going_up;
    static int arrivals;
    // (a scene's enemy shuts the room's doors, the test hook's 3: beat it, as a player has to)
    static int fights;
    const auto fight = [](int r) {
        if (r != 3) {
            return false;
        }
        // a Data Bug falls only to Data Drain, once it has outlasted a few swings (as the runner's defeat)
        const bool drain = ccTestWorld->command(imoq::TestCommand::DataDrain, 0) == 1;
        if (!drain) {
            ccTestWorld->command(imoq::TestCommand::Attack, 0);
        }
        if (drain || fights++ % 20 == 0) {
            ps2_log("[rooms] the doors stay shut in room %d: %s", game->GetBlock(), drain ? "Data Drain" : "attacking");
        }
        return true;
    };
    if (target >= 0 && target == game->GetBlock() && (stairs || ++arrivals % 3 == 0)) {
        // the stairs: down, or up when there's no floor below
        int r = going_up ? 0 : ccTestWorld->command(imoq::TestCommand::Descend, 0);
        if (fight(r)) {
            arrivals--; // (the stairs again next time)
            return;
        }
        if (r == 0) {
            going_up = d->level > 0;
            r = ccTestWorld->command(imoq::TestCommand::Ascend, 0);
            if (fight(r)) {
                arrivals--;
                return;
            }
            if (r == 0) {
                going_up = false;
            }
        }
        ps2_log("[rooms] the stairs %s from floor %d: %d", going_up ? "up" : "down", d->level, r);
        target = -1;
        return;
    }
    if (stairs && (target < 0 || target != game->GetBlock())) {
        int want = going_up ? d->UpRoom[d->level] : d->DownRoom[d->level];
        if (want == d->NoRoom() || want < 0) {
            going_up = !going_up;
            want = going_up ? d->UpRoom[d->level] : d->DownRoom[d->level];
        }
        if (target != want) {
            target = want;
            ps2_log("[rooms] to the %s stairs' room %d on floor %d", going_up ? "up" : "down", target, d->level);
        }
    }
    if (stairs && target == game->GetBlock()) {
        return; // (the stairs next time)
    }
    if (!stairs && (target < 0 || target == game->GetBlock())) {
        target = rooms > 1 ? rand() % rooms : -1;
        tries = 0;
        if (target == game->GetBlock()) {
            target = -1;
        }
        return;
    }
    int r = ccTestWorld->command(imoq::TestCommand::GotoRoom, target);
    if (fight(r)) {
        return;
    }
    if (r == 0 && ++tries > 3) {
        target = -1; // (no such room, or no way there: another)
    }
    else if (r == 2) {
        ps2_log("[rooms] from room %d toward room %d", game->GetBlock(), target);
    }
}

extern volatile unsigned int ccPadInject[2]; // syspad.cpp: buttons held as if pressed
int PC_ScriptNpcTalk(ccChar* c);             // port/game/net_presence.cpp

// IMOQ_TEST_TALK=N[:C] (testing, mmo-server 7h3): N frames into a town, the action button on the
// script NPC Kite faces (as gamectrl.cpp's: PC_ScriptNpcTalk); then each dialogue page shown is
// answered with choice C (default 1: Down C-1 times, then OK, pressed into the party menu:
// PC_TestTalkPad).
void test_talk_frame()
{
    static int at = -2, frames, talked;
    if (at == -2) {
        const char* e = getenv("IMOQ_TEST_TALK");
        at = e && *e ? atoi(e) : -1;
    }
    if (at < 0 || !game || !saveData) {
        return;
    }
    if (!talked) {
        if (game->area == 0 && !game->request[0] && plw.pw && ++frames >= at && cmndTarget) {
            talked = PC_ScriptNpcTalk(cmndTarget);
            if (talked) {
                ps2_log("[debug] IMOQ_TEST_TALK: talked to the NPC Kite faces");
            }
        }
    }
}

// IMOQ_TEST_SPRING=1 (testing): in a keyword field with a Spring of Myst (IMOQ_TEST_GATE=0,13,28),
// Kite is put beside it and Action pressed on it (gamectrl.cpp's: the fountain's menu); then OK is
// pressed every two seconds, so the first piece of his equipment is thrown in and Monsieur's scene
// plays through. Each step of it is logged.
bool test_spring_on()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_SPRING");
        on = e && atoi(e) > 0 ? 1 : 0;
    }
    return on == 1;
}

bool g_spring_open;

void test_spring_frame()
{
    static int wait;
    if (!test_spring_on() || g_spring_open || !game || game->area != 1 || game->request[0] || !game->enableReset || !plw.pw || !ccMenu || !g_entCtrl) {
        return;
    }
    if (++wait < 240) {
        return;
    }
    ccEntryObj* o = g_entCtrl->gimHead;
    for (int i = 0; i < g_entCtrl->gimNum && o; i++, o = o->next) {
        if (o->entParam.id != 20) {
            continue;
        }
        if (wait == 240) {
            plw.pw->pos[0] = o->pos[0] + 350.0f;
            plw.pw->pos[1] = o->pos[1];
            ps2_log("[debug] IMOQ_TEST_SPRING: beside the spring");
        }
        else if (wait >= 360) {
            g_spring_open = true;
            ccChangeCmndTarget(o);
            ccMenu->openReqNum = kMenuFountain;
            ccMenu->mode = 0;
            ccMenu->firstTime = 1;
            plw.pw->pauseSW = 1;
            ps2_log("[debug] IMOQ_TEST_SPRING: its menu");
        }
        return;
    }
    if (wait == 240) {
        ps2_log("[debug] IMOQ_TEST_SPRING: no spring here");
    }
}

void test_spring_pad()
{
    static int frames, menu = -1, step = -1;
    if (!g_spring_open || !ccMenu || !saveData) {
        return;
    }
    if (ccMenu->menu != menu || ccMenu->proccess != step) {
        menu = ccMenu->menu;
        step = ccMenu->proccess;
        ps2_log("[debug] IMOQ_TEST_SPRING: menu %d, step %d", menu, step);
    }
    ccPadInject[0] = ccMenu->CheckMenuType() >= 0 && ++frames % 120 < 3 ? saveData->assignPADok : 0;
}

// syspad.cpp, each frame before it reads pad 0 (it runs while a menu pauses the game, which
// gamectrl's frame doesn't): IMOQ_TEST_TALK's answers, pressed into the party menu.
void PC_TestTalkPad()
{
    test_spring_pad();
    static int on = -1, choice = 1, wait;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_TALK");
        const char* c = e ? strchr(e, ':') : 0;
        on = e && *e;
        choice = c ? atoi(c + 1) : 1;
        if (choice < 1 || choice > 3) {
            choice = 1;
        }
    }
    if (!on || !saveData) {
        return;
    }
    ccPadInject[0] = 0;
    char name[32], text[640], choices[48];
    int n = 0, ask = 0;
    if (!imoq_dialog_front(name, sizeof name, text, sizeof text, choices, &n, &ask)) {
        wait = 0;
        return;
    }
    // (a page: a second to show it, then the presses, each held two frames and let go six)
    if (++wait < 60) {
        return;
    }
    int presses = choice; // (Down choice - 1 times, then OK)
    int k = (wait - 60) / 8, held = (wait - 60) % 8 < 2;
    if (k >= presses) {
        wait = 0; // (the next page, if the menu shows one)
        return;
    }
    if (held) {
        ccPadInject[0] = k + 1 < presses ? 0x4000 : saveData->assignPADok; // (PAD_DOWN, then OK)
        if (k + 1 == presses && (wait - 60) % 8 == 0) {
            ps2_log("[debug] IMOQ_TEST_TALK: answering %s's page (%d choices) with %d", name, n, choice);
        }
    }
}

// IMOQ_TEST_ORDER=N (testing): in the first fight in a field, each party member gets chat order N
// (personal.cpp: RequestChatCmd; 0 Skills!, 13 Attack!, 14 Magic!), as the chat menu gives it;
// then every 600 frames each member's skill use (skillMask) and whether a battle is on are logged,
// to see an order kept or dropped between fights (Party orders). IMOQ_TEST_ORDER_ADD=a,b: in town
// first, those cast members join (cast ids: 1 Mia, 2 Orca), for a card with Kite alone.
void test_order_frame()
{
    static int order = -2, frames, added;
    if (order == -2) {
        const char* e = getenv("IMOQ_TEST_ORDER");
        order = e && *e ? atoi(e) : -1;
    }
    if (order < 0 || !game || game->request[0] || !game->enableReset || !plw.pw) {
        return;
    }
    if (game->area == 0) {
        const char* a = getenv("IMOQ_TEST_ORDER_ADD");
        if (!added && a && *a) {
            added = 1;
            for (const char* p = a; *p;) {
                int id = atoi(p);
                if (ccPartyManager.CheckMemberID(id) < 0) {
                    ps2_log("[debug] IMOQ_TEST_ORDER: cast %d joins: %d", id, ccPartyManager.AddMember(id));
                }
                p = strchr(p, ',');
                p = p ? p + 1 : "";
            }
        }
        return;
    }
    frames++;
    for (int i = 1; i < 3; i++) {
        ccSpcChar* m = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
        if (!m || !m->ai) {
            continue;
        }
        static int told[3];
        if (!told[i] && game->inBattle == 1) { // (the game takes Skill Usage orders only in a fight)
            told[i] = 1;
            m->RequestChatCmd(order, 0, 0);
            ps2_log("[debug] IMOQ_TEST_ORDER: frame %d member %d told order %d", frames, i, order);
        }
        static int was[3] = { -1, -1, -1 };
        if (game->inBattle != was[i]) {
            was[i] = game->inBattle;
            ps2_log("[debug] IMOQ_TEST_ORDER: frame %d member %d battle %d skill use %d", frames, i, game->inBattle, m->ai->skillMask);
        }
        if (frames % 600 == 0) {
            ps2_log("[debug] IMOQ_TEST_ORDER: frame %d member %d skill use %d (battle %d)", frames, i, m->ai->skillMask, game->inBattle);
        }
    }
}

// gamectrl.cpp (ccThGameCtrl), each frame.
void PC_GameCtrlFrame()
{
    test_order_frame();
    test_rooms_frame();
    test_talk_frame();
    test_spring_frame();
    // IMOQ_TEST_GAMEOVER=N (testing): N frames into a field (boss:N: into a story boss's fight), the
    // game's own game over (as everyone falling: gamectrl.cpp, compulsionGameOver).
    static int gameover = -2, frames, in_boss;
    if (gameover == -2) {
        const char* e = getenv("IMOQ_TEST_GAMEOVER");
        in_boss = e && strncmp(e, "boss:", 5) == 0;
        gameover = e && *e ? atoi(in_boss ? e + 5 : e) : -1;
    }
    bool fighting = eventMng && eventMng->bossTscb && !eventMng->bossTscb->param[0];
    if (gameover > 0 && game && (game->area == 1 || game->area == 2) && !game->request[0] && (!in_boss || fighting) && ++frames == gameover) {
        ps2_log("[debug] IMOQ_TEST_GAMEOVER: a game over");
        compulsionGameOver = 1;
    }
    // IMOQ_TEST_MENU=N:T[:S] (testing): N frames into a town or field, the game's menu type T opened as
    // an NPC's is (gamectrl.cpp: openReqNum, Kite held), for pages that need no NPC (storage's 54/55);
    // with S, party member S (1, 2) as the menu's partner (cmndTargetPrev: trade 48, present 50).
    static int test_menu = -2, test_menu_at, test_frames, test_slot;
    if (test_menu == -2) {
        const char* e = getenv("IMOQ_TEST_MENU");
        const char* c = e ? strchr(e, ':') : 0;
        const char* c2 = c ? strchr(c + 1, ':') : 0;
        test_menu = c ? atoi(c + 1) : -1;
        test_menu_at = e ? atoi(e) : 0;
        test_slot = c2 ? atoi(c2 + 1) : 0;
    }
    if (test_menu >= 0 && game && ccMenu && plw.pw && game->area >= 0 && game->area <= 2 && !game->request[0] && ++test_frames == test_menu_at) {
        ps2_log("[debug] IMOQ_TEST_MENU: menu %d", test_menu);
        if (test_slot > 0 && ccPartyManager.GetMemberChar(test_slot)) {
            cmndTargetPrev = ccPartyManager.GetMemberChar(test_slot);
        }
        ccMenu->openReqNum = (short)test_menu;
        ccMenu->mode = 1;
        ccMenu->firstTime = 1;
        plw.pw->pauseSW = 1;
    }
    PC_BodyFrame();
    PC_MouseCameraResetFrame();
    PC_OracleFrame(); // (before the network's frame: its test hits read the test conditions)
    PC_NetFrame();
    PC_ActionsFrame();
    PC_HeadsFrame();
    PC_DebugWarpFrame();
}
