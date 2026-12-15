// Debugging tools (docs/building.md): --warp-to and the overlay's Warp window (the ` menu), --story-to,
// --debug-strong and --debug-auto-text, for reaching a story scene or a place from boot and getting
// through it without playing there.
//
// Debug: straight to a field, a dungeon floor or a room, for testing a place without playing
// there (--warp-to A[:F[:R]], IMOQ_WARP, or the overlay's Warp window, the ` menu: game_warp_to). With
// --quick-start (into a town) and --story-to (the story up to it), a run can reach a story scene
// from boot.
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
#include "source/ccSaveData.h"
#include "source/world_man.h"
#include "source/dungeon.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/party.h"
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
#include "source/camera.h"
#include "source/calc.h"
#include "pc_room.h"

extern "C" void ps2_log(const char* fmt, ...);
void ccEventFlagSet(int grp); // evmng.cpp
void PC_TargetFrame();         // targeting.cpp
void PC_MouseCameraResetFrame();               // mouse_camera.cpp: the middle button's camera reset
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
    bool in_area = game->area != 0 && game->GetField() == area;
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

// IMOQ_TEST_GATE=A,B,C (testing): once Kite is free in a town, the Chaos Gate to keywords A, B, C
// (word ids, as WORLD_MAN::SetGenerateCode takes them): an ordinary keyword field.
void test_gate()
{
    static int state = -1, w[3], wait;
    if (state < 0) {
        const char* e = getenv("IMOQ_TEST_GATE");
        state = e && sscanf(e, "%d,%d,%d", &w[0], &w[1], &w[2]) == 3 ? 1 : 0;
    }
    if (state != 1 || !saveData || !game || !worldman || game->area != 0 || !free_to_move()) {
        wait = 0;
        return;
    }
    if (++wait < 120) {
        return;
    }
    // IMOQ_TEST_PARTY_ADD=1: first up to two members whose addresses Kite holds, as Member Address
    // invites them (one at a time, each loaded before the next)
    static const bool add = getenv("IMOQ_TEST_PARTY_ADD") && atoi(getenv("IMOQ_TEST_PARTY_ADD")) > 0;
    if (add && ccTestWorld && ccPartyManager.GetNum() < 3) {
        static int next_id = 1;
        if (ccTestWorld->command(imoq::TestCommand::AddMember, 0) == 3) {
            return; // (the last one still loading: id 0 is refused, but asks)
        }
        for (; next_id < 32; next_id++) {
            if ((saveData->partyMemberCall & (1 << next_id)) && ccPartyManager.CheckMemberID(next_id) == -1) {
                const int r = ccTestWorld->command(imoq::TestCommand::AddMember, next_id);
                ps2_log("[warp] IMOQ_TEST_PARTY_ADD: member %d: %d", next_id, r);
                next_id++;
                return;
            }
        }
    }
    if (add && ccTestWorld && ccTestWorld->command(imoq::TestCommand::AddMember, 0) == 3) {
        return;
    }
    state = 2; // (first: the scene change may not come back here)
    ps2_log("[warp] IMOQ_TEST_GATE: gating to keywords %d %d %d", w[0], w[1], w[2]);
    ccSpcManager.DeleteNoPartyMember();
    saveData->SetGateRecord(game->GetServer(), w[0] * 1000000 + w[1] * 1000 + w[2]);
    saveData->areaCount = saveData->areaCount < 10000 ? saveData->areaCount + 1 : 10000;
    worldman->SetGenerateCode(w[0], w[1], w[2]);
}

// IMOQ_TEST_INTO_DUNGEON=1 (testing): once Kite is free in a keyword field (with IMOQ_TEST_GATE),
// into its first dungeon, as its entrance would take him.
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

// Each frame of the game control thread (PC_GameCtrlFrame, below).
void PC_DebugWarpFrame()
{
    test_gate();
    test_into_dungeon();
    if (g_step == 0) {
        parse();
    }
    if (g_give && saveData) {
        g_give = 0;
        saveData->AddItem(0, g_give_item[0], g_give_item[1], g_give_item[2]);
        ps2_log("[warp] Kite is given %d of item %d (category %d)", g_give_item[2], g_give_item[1], g_give_item[0]);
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
        return;
    }
    if (g_step >= 5 || !free_to_move()) {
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
void PC_StoryJump()
{
    static int target = -2;
    if (target == -2) {
        const char* e = getenv("IMOQ_STORY_TO");
        target = e && *e ? atoi(e) : -1;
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
}

// --debug-strong (IMOQ_DEBUG_STRONG=1): Kite's hits on enemies take what the game's damage allows
// at most (9999) and enemies' hits on him nothing, so a save the story was jumped forward on
// (--story-to, flags only: no levels or gear from the way there) can get through the story's fights.
// A boss type (the Data Bugs) has its protection broken by each hit and is never killed by one, so
// it can be Data Drained.
// common.cpp (ccChar::CalcBattleDamage): a hit's damage as worked out, by on target.
int PC_DebugDamage(ccChar* by, ccChar* target, int dmg)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_DEBUG_STRONG");
        on = e && *e && *e != '0';
        if (on) {
            ps2_log("[debug] --debug-strong: Kite's hits do the most there is, enemies' none");
        }
    }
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


extern "C" void PC_TestHoldStick(int ly); // port/ps2/libpad.cpp
extern "C" void PC_TestShots(int n);       // port/host/host_sdl.cpp (other hosts: none)

// IMOQ_TEST_DOOR=N (testing, seamless room changes): in a dungeon, N times, Kite stood one cell before
// one of his room's doors, he and the camera turned to it, and the stick held forward until he is
// through and has run on a second; every frame from the hold until 150 after the change is logged
// ("[door]"): Kite's place, facing and animation, the camera, and the party relative to Kite (ahead,
// right of him).
namespace {
void door_log(int frame, int since)
{
    ccPlayer* k = plw.pw;
    if (!k || !activeCamPtr) {
        return;
    }
    const float r = k->dirc[2];
    const float fx = sinf(r), fy = -cosf(r); // (his forward: ccPlayer::ControlMove's movePos)
    char party[96] = "";
    int n = 0;
    for (int i = 1; i <= 2; i++) {
        ccChar* m = ccPartyManager.GetMemberChar(i);
        if (!m) {
            continue;
        }
        const float dx = m->pos[0] - k->pos[0], dy = m->pos[1] - k->pos[1];
        n += snprintf(party + n, sizeof party - n, " m%d ahead %.0f right %.0f", i, dx * fx + dy * fy, dx * -fy + dy * fx);
    }
    ps2_log("[door] %4d %+4d room %d  kite %.0f %.0f %.0f dir %.3f act %d anim %u move %d run %d  cam yaw %.3f view %.0f %.0f dist %.0f%s", frame, since,
        game->GetBlock(), k->pos[0], k->pos[1], k->pos[2], r, k->actNum, k->anm ? k->anm->frameNow : 0u, k->moveFlag, k->runFlag, activeCamPtr->rot[2],
        activeCamPtr->view[0], activeCamPtr->view[1], activeCamPtr->dist, party);
}
} // namespace

void test_door_frame()
{
    static int times = -2, state, wait, frame, since, from, done;
    if (times == -2) {
        const char* e = getenv("IMOQ_TEST_DOOR");
        times = e && *e ? atoi(e) : 0;
    }
    if (times <= 0 || done >= times || !game || !worldman || !plw.pw) {
        return;
    }
    const bool busy = game->request[0] || !game->enableReset || !eventMng || eventMng->puppetShow || eventMng->GetEnablePhase() < 5;
    if (state == 1 || state == 2) {
        frame++;
        if (!busy && game->area == 2) {
            if (state == 1 && game->GetBlock() != from) {
                state = 2;
                since = 0;
            }
            door_log(frame, state == 2 ? since : -1);
            // IMOQ_TEST_DOOR_SHOTS=N: the first walk's N rendered frames from a few before the door
            static const int shots = getenv("IMOQ_TEST_DOOR_SHOTS") ? atoi(getenv("IMOQ_TEST_DOOR_SHOTS")) : 0;
            if (shots > 0 && done == 0 && state == 1 && frame == 34) {
                PC_TestShots(shots);
            }
            if (state == 2 && ++since == 30) {
                PC_TestHoldStick(-1);
            }
            if (state == 2 && since >= 150) {
                state = 0;
                wait = 0;
                done++;
                ps2_log("[door] walk %d done", done);
            }
        }
        if (state == 1 && frame > 600) {
            PC_TestHoldStick(-1);
            ps2_log("[door] no room change after 600 frames: stopped");
            state = 0;
            wait = 0;
            done++;
        }
        return;
    }
    if (busy || game->area != 2 || ++wait < 200) {
        return;
    }
    DUNGEON* d = worldman->Current_Dungeon();
    if (!d) {
        return;
    }
    const auto& map = d->realmap[d->level];
    const int kx = (int)(plw.pw->pos[0] / DUNGEON::kCellUnits), ky = (int)(plw.pw->pos[1] / DUNGEON::kCellUnits);
    if (!map.Contains(kx, ky)) {
        return;
    }
    const int here = map[kx][ky].here;
    // a door of this room into another, with a cell of this room behind it to start from
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            const MAP_INFO& c = map[x][y];
            if (c.here != here || !c.d || c.next >= d->NoRoom()) {
                continue;
            }
            int bx = x, by = y;
            float rot;
            switch (c.d) { // (as DUNGEON::GotoNextRoom's offsets: 1 toward -y, 2 +y, 8 +x, 4 -x)
            case 1: by = y + 1; rot = 0.0f; break;
            case 2: by = y - 1; rot = 3.1415927f; break;
            case 8: bx = x - 1; rot = 1.5707964f; break;
            case 4: bx = x + 1; rot = -1.5707964f; break;
            default: continue;
            }
            if (!map.Contains(bx, by) || map[bx][by].here != here || map[bx][by].d) {
                continue;
            }
            // lined up with the doorway itself (the room's door object nearest the door cell: the
            // opening needn't be in the cell's middle), a cell back from it
            sceVu0FVECTOR door = { (x + 0.5f) * DUNGEON::kCellUnits, (y + 0.5f) * DUNGEON::kCellUnits, 0.0f, 1.0f };
            if (d->room[d->level][here]) {
                sceVu0FVECTOR cell;
                sceVu0CopyVector(cell, door);
                d->GetNearDoorPosition(door, cell, d->level, here);
            }
            sceVu0FVECTOR to;
            sceVu0CopyVector(to, plw.pw->pos);
            to[0] = door[0] - sinf(rot) * DUNGEON::kCellUnits;
            to[1] = door[1] + cosf(rot) * DUNGEON::kCellUnits;
            sceVu0FVECTOR offset;
            ccTransPosW2P(offset, to);
            worldman->AddCenter(offset[0], offset[1]);
            plw.pw->pos[0] += offset[0];
            plw.pw->pos[1] += offset[1];
            plw.pw->W2MPos(plw.pw->pos, plw.pw->pos);
            ZERO_VECTOR(plw.pw->posP);
            plw.pw->dirc[2] = rot;
            activeCamPtr->deg[0] = RAD2DEG(rot);
            activeCamPtr->rot[2] = rot;
            from = here;
            frame = 0;
            state = 1;
            PC_TestHoldStick(0);
            ps2_log("[door] walk %d: room %d, from %.0f %.0f through the door at %.0f %.0f (cell %d,%d, dir %d) to room %d", done + 1, here, to[0], to[1], door[0], door[1], x, y, c.d, c.next);
            return;
        }
    }
    ps2_log("[door] room %d has no door to walk through", here);
    done = times;
}

// gamectrl.cpp (ccThGameCtrl), each frame.
void PC_GameCtrlFrame()
{
    test_rooms_frame();
    test_door_frame();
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
    PC_TargetFrame();
    PC_MouseCameraResetFrame();
    PC_HeadsFrame();
    PC_DebugWarpFrame();
}
