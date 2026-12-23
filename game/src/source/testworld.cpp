// Test commands that act on The World: the player, party, menus, enemies and dungeon rooms. They
// use GCMN code and data, so this unit is linked into the GCMN overlay and registers its entry
// points with the main-side hook (ccTestWorld) while that overlay is loaded; testhook.cpp forwards
// these commands through it and refuses them when The World is not loaded.
#include <vector>
#include <cmath>
#include "source/testhook.h"
#include <algorithm>
#include <span>

#include "math.h"
#include "source/ccSaveData.h"
#include "source/boss.h"
#include "source/dungeon.h"
#include "source/enemy.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/event.h"
#include "source/party.h"
#include "source/skill.h"
#include "source/spcchar.h"
#include "system/thread.h"
#include "source/gamectrl.h"
#include "system/libhit.h"
#include "source/menu.h"
#include "source/player.h"
#include "source/mother.h"
#include "source/world_man.h"
#include "source/shoplist.h"
#include "source/sdmng.h"
#include "system/system.h"
#include <cstdlib>
int PC_RuleMember(int id, int listed); // port/game/randomizer.cpp: whom a randomizer lets Kite invite (as the Party menu asks)
extern "C" void ps2_log(const char* fmt, ...);
extern "C" int imoq_place_served(void); // port/net/online.cpp: a dedicated server runs the place

#ifdef PC_PORT
void PC_PartyGateOut(int w0, int w1, int w2); // port/game/net_presence.cpp
#endif

namespace {

constexpr int kResultOk = 1;

bool ProtectBroken(ccChar* c)
{
    if (c->base->type & 0x60) {
        return static_cast<ccEnemyParam*>(c->personality)->PPcount != 0;
    }
    if (c->base->type & 0x80) {
        return static_cast<ccBossParam*>(c->personality)->PPcount != 0;
    }
    return false;
}

// Target of a DataDrain command, held until the drain menu has frozen the world
ccChar* pendingDrainTarget = 0;

// The player could act through the menus: no menu open or requested (a Data Drain included), none
// banned. Moves and attacks wait for this, so they never cut into a drain or a scene.
bool PlayerFree()
{
    return plw.pw && ccMenu && !ccMenu->forbid && ccMenu->openReqNum < 0 && (ccMenu->menu < 0 || ccMenu->menu == kMenuIdle);
}

// An entry (enemy or portal) whose room is not the current one: inactive, not to be targeted
bool InactiveEntry(const ccChar* c)
{
    const auto inactiveIn = [c](ccEntryObj* obj, int num) {
        for (int i = 0; i < num && obj; i++, obj = obj->next) {
            if (static_cast<const ccChar*>(obj) == c) {
                return !obj->objFlag;
            }
        }
        return false;
    };
    return inactiveIn(g_entCtrl->enHead, g_entCtrl->enNum) || inactiveIn(g_entCtrl->mcHead, g_entCtrl->mcNum);
}

bool InPlayersRoom(ccChar* c);

// The enemy the last attacks were held on, and how many swings it has survived (Attack). A drain
// is only for an enemy that does not fall to attacks: the debug build kills a normal one at once.
ccChar* swingTarget = 0;
int swingCount = 0;
constexpr int kDrainAfterSwings = 3;

// Starts Data Drain the way the skill menu does once a target is confirmed: the menu runs
// kMenuDataDrain with the basic drain skill and the target holds still (affect 13). The skill menu
// has the world asleep when it does this, so the affect waits until the drain menu has frozen it
// (ApplyPendingDrain); applied earlier, the enemy would drain itself before the menu runs.
int StartDataDrain()
{
    constexpr int kBasicDrainSkill = 2;
    if (!PlayerFree()) {
        return 0;
    }
    ccChar* best = 0;
    for (ccChar* c = cmndEneRoot; c; c = c->cmndLink) {
        if (c == swingTarget && swingCount >= kDrainAfterSwings && !c->condition.dead && ProtectBroken(c) && !InactiveEntry(c)
            && InPlayersRoom(c)) {
            best = c;
        }
    }
    if (!best) {
        return 0;
    }
    // IMOQ_TEST_DRAIN_AFTER=N: no drain until the enemy has been drainable N frames (a boss's
    // whole pattern seen offline under IMOQ_LOG_BOSS, its timings measured: mmo-server gap 6)
    {
        static const long after = [] { const char* e = getenv("IMOQ_TEST_DRAIN_AFTER"); return e && *e ? atol(e) : 0L; }();
        static ccChar* seen;
        static unsigned int since;
        if (after > 0) {
            if (best != seen) {
                seen = best;
                since = ccSys->count;
            }
            if ((long)(ccSys->count - since) < after) {
                return 0;
            }
        }
    }
    cmndTarget = best;
    cmndTargetFix = 1;
    pendingDrainTarget = best;
    ccMenu->itemNum = kBasicDrainSkill;
    // Mode 0: opening the menu puts the world to sleep
    ccMenu->openReqNum = kMenuOpenNoWindow | kMenuDataDrain;
    ccMenu->mode = 0;
    ccMenu->firstTime = 1;
    return kResultOk;
}

// The room the player stands in, from the floor's layout cells as DUNGEON::GotoNextRoom reads them;
// -1 off the layout
// The room a spot on this floor belongs to (realmap cell), or -1
int RoomAt(DUNGEON* dungeon, const float* pos)
{
    const auto& map = dungeon->realmap[dungeon->level];
    const int x = static_cast<int>(pos[0] / DUNGEON::kCellUnits);
    const int y = static_cast<int>(pos[1] / DUNGEON::kCellUnits);
    if (!map.Contains(x, y) || map[x][y].here >= dungeon->NoRoom()) {
        return -1;
    }
    return map[x][y].here;
}

int RoomUnderPlayer(DUNGEON* dungeon)
{
    return RoomAt(dungeon, plw.pw->pos);
}

// In a dungeon, whether c stands in the room the player is in: attacks and drains stay there, as a
// player's do. Otherwise the debug build's reach-anywhere attack pulls the player into a room that
// is not loaded, and the room reload after the floor's last fight leaves him in the void.
bool InPlayersRoom(ccChar* c)
{
    if (game->GetArea() != 2) {
        return true;
    }
    DUNGEON* dungeon = worldman->Current_Dungeon();
    const int here = dungeon ? RoomUnderPlayer(dungeon) : -1;
    const int there = dungeon ? RoomAt(dungeon, c->pos) : -1;
    return here < 0 || there < 0 || here == there;
}

// The room loaded on the current floor. game->block does not always name it: the stairs leave it 0
// although the floor's up-stair room is what loads. -1 when none is loaded.
int LoadedRoom(DUNGEON* dungeon)
{
    for (int i = 0; i < dungeon->room.Height(); i++) {
        if (dungeon->room[dungeon->level][i]) {
            return i;
        }
    }
    return -1;
}

// A room exists when some cell of the floor's layout belongs to it (the map the game uses to tell
// which room the player is in); generated and event dungeons alike, and indices can have gaps
bool RoomExists(DUNGEON* dungeon, int floor, int room)
{
    if (floor < 0 || floor >= std::ssize(dungeon->realmap) || room < 0 || room >= dungeon->NoRoom()) {
        return false;
    }
    const auto& map = dungeon->realmap[floor];
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            if (map[x][y].here == room) {
                return true;
            }
        }
    }
    return false;
}

// Where to put the player in a room just loaded with SetRoom: just inside its nearest door. A
// room's position is the centre of its bounding square, which a corridor-shaped room may not cover.
void RoomArrival(DUNGEON* dungeon, int floor, int room, float* out)
{
    constexpr float kInsideDoor = 300.0f;
    sceVu0CopyVector(out, dungeon->pos[floor][room]);
    sceVu0FVECTOR centre;
    sceVu0FVECTOR door;
    sceVu0CopyVector(centre, out);
    if (!dungeon->GetNearDoorPosition(door, centre, floor, room)) {
        return;
    }
    const float dx = centre[0] - door[0];
    const float dy = centre[1] - door[1];
    const float dist = sqrtf(dx * dx + dy * dy);
    const float step = dist > kInsideDoor ? kInsideDoor / dist : 1.0f;
    out[0] = door[0] + dx * step;
    out[1] = door[1] + dy * step;
    out[2] = centre[2];
}

// Moves the player to target within the loaded area as walking does (ccPlayer::MapLoopAdjustPos):
// the world centre moves with the player, since terrain streaming and the freezing of distant
// objects follow it. The offset is taken in player space, so a wrapping field takes the short way.
void MovePlayer(float* target)
{
    sceVu0FVECTOR offset;
    ccTransPosW2P(offset, target);
    worldman->AddCenter(offset[0], offset[1]);
    plw.pw->pos[0] += offset[0];
    plw.pw->pos[1] += offset[1];
    plw.pw->W2MPos(plw.pw->pos, plw.pw->pos);
    // posP is the player's position in player space, which is centred on the player: always zero
    // for the player itself (the player's update moves pos by it each frame)
    ZERO_VECTOR(plw.pw->posP);
}

// Squared distance from the player in player space (the short way round a wrapping field)
float DistanceSq(float* pos)
{
    sceVu0FVECTOR offset;
    ccTransPosW2P(offset, pos);
    return offset[0] * offset[0] + offset[1] * offset[1];
}

// A magic portal not yet opened. The portal gimmick (ccMagicCircle, type 1 id 15) opens when the player
// comes near (actNum leaves 0) and removes itself once open; one in a dungeon room that is not
// loaded keeps objFlag clear, so only its own state counts. Other entries on the portal list count
// while active.
bool IsClosedPortal(const ccEntryObj* obj)
{
    constexpr int kPortalGimmick = 15;
    if (obj->entParam.type == 1 && obj->entParam.id == kPortalGimmick) {
        return static_cast<const ccGimmick*>(obj)->actNum == 0;
    }
    return obj->entParam.type == 0 && obj->objFlag && !obj->condition.dead;
}

// Swaps the loaded dungeon room for another on this floor, as GotoNextRoom does (every room loaded
// on the floor is unloaded first)
void UnloadFloorRooms(DUNGEON* dungeon)
{
    for (int i = 0; i < dungeon->room.Height(); i++) {
        if (dungeon->room[dungeon->level][i]) {
            dungeon->room[dungeon->level][i]->HitDisable();
            dungeon->DeleteRoom(dungeon->level, i);
        }
    }
}

void SwapRoom(DUNGEON* dungeon, int room)
{
    UnloadFloorRooms(dungeon);
    dungeon->SetRoom(dungeon->level, room);
}

// Set by EnterThroughDoor; the player's own update takes it (ccTestTakeDoorEnter). Dropped if the
// player has not moved on it within kDoorEnterFrames, so it cannot fire later somewhere else.
bool doorEnterPending = false;
sceVu0FVECTOR doorEnterAt; // the door's cell: he may have moved on (or been moved) since
int doorEnterAge = 0;
constexpr int kDoorEnterFrames = 120;

// Walks from room here into next through the door between them, as the player does: stands on the
// door cell and has the player's own collision check touch the door on its next update
// (ccPlayer::CollisionTest -> WORLD_MAN::Enter -> DUNGEON::GotoNextRoom), on the player's thread.
// That matters: a scene change ends the calling thread, and WORLD_MAN::Enter relies on it (Chosen
// Hopeless Nothingness falls through from ChangeArea(1, 1) to ChangeArea(1, 2), which the player's
// thread never reaches). Rooms joined only in the room data are swapped directly.
void EnterThroughDoor(DUNGEON* dungeon, int here, int next)
{
    const auto& map = dungeon->realmap[dungeon->level];
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            const MAP_INFO& cell = map[x][y];
            if (cell.here == here && cell.next == next && cell.d) {
                sceVu0FVECTOR door;
                sceVu0CopyVector(door, plw.pw->pos);
                door[0] = (x + 0.5f) * DUNGEON::kCellUnits;
                door[1] = (y + 0.5f) * DUNGEON::kCellUnits;
                MovePlayer(door);
                sceVu0CopyVector(doorEnterAt, door);
                doorEnterPending = true;
                doorEnterAge = 0;
                return;
            }
        }
    }
    SwapRoom(dungeon, next);
    sceVu0FVECTOR arrive;
    RoomArrival(dungeon, dungeon->level, next, arrive);
    sceVu0CopyVector(worldman->position, arrive);
    game->ChangeScene(-2, -2, -2, -2, -2, next);
}

// Moves the player beside the nearest magic portal not yet opened, close enough for it to open.
// In a dungeon only this floor's portals count, and one in another room is reached by walking into
// that room (a scene change: result 2). Result 0 when none is left.
// GotoPortal's arg: which portals count
constexpr int kFieldPortals = 0; // the field's or dungeon floor's own
constexpr int kScenePortals = 2; // only those a scene brought
constexpr int kThroughEventRooms = 8; // flag: also walk into rooms that start an event (a quest that needs every portal)
constexpr int kEveryCircle = 16; // flag: every magic circle not yet finished, loaded or not (a quest that needs every portal)
constexpr int kPortalBusy = 3; // result while the player cannot act
constexpr int kRoomStep = 2; // result after walking one room toward a destination

// Whether a portal counts for GotoPortal's arg; a scene's portal (entRoot 0) opens when the story
// calls for it, so only on request
// Whether obj is in the magic circle list: a circle stays there until it has run its course
// (ccEntryCtrl::routineMagicCircle deletes it), whether its room is loaded (objFlag) or not
bool InCircleList(const ccEntryObj* obj)
{
    const ccEntryObj* c = g_entCtrl->mcHead;
    for (int i = 0; i < g_entCtrl->mcNum && c; i++, c = c->next) {
        if (c == obj) {
            return true;
        }
    }
    return false;
}

bool PortalWanted(const ccEntryObj* obj, int which)
{
    if (which & kEveryCircle) {
        const bool scene = obj->entParam.entRoot == 0;
        const int kinds = which & ~kEveryCircle;
        return InCircleList(obj) && !obj->condition.dead && (scene ? kinds != kFieldPortals : kinds != kScenePortals);
    }
    const bool scene = obj->entParam.entRoot == 0;
    return IsClosedPortal(obj) && (scene ? which != kFieldPortals : which != kScenePortals);
}

// Calls f(obj) for every portal entry on both lists
template <typename F> void ForEachPortalEntry(F f)
{
    for (auto [obj, num] : { std::pair { g_entCtrl->mcHead, g_entCtrl->mcNum }, std::pair { g_entCtrl->gimHead, g_entCtrl->gimNum } }) {
        for (int i = 0; i < num && obj; i++, obj = obj->next) {
            f(obj);
        }
    }
}

// Rooms on the current floor joined by a door: the map's door cells, and each room's exits in the
// floor's room data (a story dungeon's doors may warp to a room elsewhere on the floor)
std::vector<std::vector<int>> FloorDoors(DUNGEON* dungeon)
{
    const int rooms = dungeon->NoRoom();
    std::vector<std::vector<int>> doors(rooms);
    const auto join = [&](int a, int b) {
        if (a >= 0 && b >= 0 && a < rooms && b < rooms && a != b && std::find(doors[a].begin(), doors[a].end(), b) == doors[a].end()) {
            doors[a].push_back(b);
            doors[b].push_back(a);
        }
    };
    const auto& map = dungeon->realmap[dungeon->level];
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            join(map[x][y].here, map[x][y].next);
        }
    }
    for (const ROOMDATA& room : dungeon->roomdata) {
        if (room.floor != dungeon->level) {
            continue;
        }
        const int exits[] = { room.next0, room.next1, room.next2, room.next3 };
        for (int d = 0; d < std::ssize(exits); d++) {
            if (room.dirc & (1 << d)) {
                join(room.index, exits[d]);
            }
        }
    }
    return doors;
}

// Rooms on the current floor holding an event point: entering one starts its scene
std::vector<bool> EventRooms(DUNGEON* dungeon)
{
    std::vector<bool> event(dungeon->NoRoom(), false);
    for (int i = 0; i < std::ssize(eventMng->evPoint); i++) {
        const ccEvPoint* p = eventMng->GetEvPoint(i);
        if (p->evnum > 0 && p->floor == dungeon->level && p->block >= 0 && p->block < std::ssize(event)) {
            event[p->block] = true;
        }
    }
    return event;
}

// Dungeon portals in the order the rooms connect: a breadth-first walk from the loaded room through
// doors, first without entering a room that starts an event (those come last). Walks one room
// toward the nearest room with a wanted portal (result 2), or stands beside the portal when it is in
// this room (1). 0 when none is left on the floor.
// Ground under a spot: a ray down through it, as the dungeon minimap samples rooms (CheckFloor)
bool GroundAt(float* pos)
{
    sceVu0FVECTOR top;
    sceVu0FVECTOR bottom;
    sceVu0CopyVector(top, pos);
    sceVu0CopyVector(bottom, pos);
    top[2] += 1500.0f;
    bottom[2] -= 500.0f;
    return ccHitCheckLM(top, bottom, 0xFFFFFFFF) != -1.0f;
}

// Stands the player beside target, close enough for a portal to open or a gimmick to be targeted,
// on whichever side has ground (one step along an axis can land past a wall, in the void)
void MoveBeside(float* target)
{
    constexpr float kBeside = 150.0f;
    constexpr float kSides[][2] = { { kBeside, 0.0f }, { -kBeside, 0.0f }, { 0.0f, kBeside }, { 0.0f, -kBeside } };
    sceVu0FVECTOR beside;
    for (const auto& side : kSides) {
        sceVu0CopyVector(beside, target);
        beside[0] += side[0];
        beside[1] += side[1];
        if (GroundAt(beside)) {
            MovePlayer(beside);
            return;
        }
    }
    sceVu0CopyVector(beside, target); // no side has ground: the target's own spot
    MovePlayer(beside);
}

// The room a portal stands in: where it is on the floor's map. The block it was entered with is
// not always that room (a scene's portals carry the block that was loaded when they were spawned),
// and walking up to a portal in a room that is not loaded would leave the player in the void.
int PortalRoom(DUNGEON* dungeon, ccEntryObj* obj)
{
    const int room = RoomAt(dungeon, obj->pos);
    return room >= 0 ? room : obj->entParam.block;
}

// Whether a portal is on the floor the player is on. Some are entered with no floor at all (floor
// and block -1: the empty portals a quest's dungeon scatters); those belong to the loaded floor.
bool OnThisFloor(DUNGEON* dungeon, ccEntryObj* obj)
{
    return obj->entParam.floor == dungeon->level || obj->entParam.floor < 0;
}

int GotoDungeonPortal(DUNGEON* dungeon, int which)
{
    const bool intoEvents = which & kThroughEventRooms;
    which &= ~kThroughEventRooms;
    if (!dungeon) {
        return 0;
    }
    int here = RoomUnderPlayer(dungeon);
    if (here < 0) {
        here = LoadedRoom(dungeon);
    }
    if (here < 0) {
        return 0;
    }
    const int rooms = dungeon->NoRoom();
    std::vector<bool> portalIn(rooms, false);
    ForEachPortalEntry([&](ccEntryObj* obj) {
        const int room = PortalRoom(dungeon, obj);
        if (PortalWanted(obj, which) && OnThisFloor(dungeon, obj) && room >= 0 && room < rooms) {
            portalIn[room] = true;
        }
    });
    const auto doors = FloorDoors(dungeon);
    const auto event = EventRooms(dungeon);
    { // never into a room that starts an event: entering one can end the floor or the dungeon
        const bool throughEvents = intoEvents;
        std::vector<int> from(rooms, -1);
        std::vector<int> queue;
        queue.push_back(here);
        from[here] = here;
        for (int q = 0; q < std::ssize(queue); q++) {
            const int room = queue[q];
            if (portalIn[room]) {
                if (room == here) {
                    ccEntryObj* best = 0;
                    ForEachPortalEntry([&](ccEntryObj* obj) {
                        if (!best && PortalWanted(obj, which) && OnThisFloor(dungeon, obj) && PortalRoom(dungeon, obj) == here) {
                            best = obj;
                        }
                    });
                    MoveBeside(best->pos);
                    return kResultOk;
                }
                int step = room;
                while (from[step] != here) {
                    step = from[step];
                }
                EnterThroughDoor(dungeon, here, step);
                return 2;
            }
            for (const int next : doors[room]) {
                if (from[next] < 0 && (throughEvents || !event[next])) {
                    from[next] = room;
                    queue.push_back(next);
                }
            }
        }
    }
    return 0;
}

int GotoPortal(int which)
{
    if (!g_entCtrl) {
        return 0;
    }
    if (!PlayerFree()) {
        return kPortalBusy; // a message or menu is up: try again
    }
    if (game->GetArea() == 2) {
        return GotoDungeonPortal(worldman->Current_Dungeon(), which);
    }
    which &= ~kThroughEventRooms;
    ccEntryObj* best = 0;
    float bestDist = 0.0f;
    ForEachPortalEntry([&](ccEntryObj* obj) {
        const float dist = DistanceSq(obj->pos);
        if (PortalWanted(obj, which) && (!best || dist < bestDist)) {
            best = obj;
            bestDist = dist;
        }
    });
    if (!best) {
        return 0;
    }
    MoveBeside(best->pos);
    return kResultOk;
}

// TestCommand::GotoSpot: toward a spot on this dungeon floor, then beside it, and whether an
// unopened portal stands there (a floor's cleared ones stay gone when a party comes back up)
int GotoSpot(int arg)
{
    constexpr int kPortalThere = 4;
    DUNGEON* dungeon = worldman->Current_Dungeon();
    if (!g_entCtrl || !plw.pw || game->GetArea() != 2 || !dungeon) {
        return 0;
    }
    if (!PlayerFree()) {
        return kPortalBusy;
    }
    sceVu0FVECTOR spot = { (arg & 0xFFFF) * 10.0f, ((arg >> 16) & 0xFFFF) * 10.0f, 0.0f, 1.0f };
    int here = RoomUnderPlayer(dungeon);
    if (here < 0) {
        here = LoadedRoom(dungeon);
    }
    const int target = RoomAt(dungeon, spot);
    if (here < 0 || target < 0) {
        return 0;
    }
    if (here == target) {
        spot[2] = plw.pw->pos[2];
        MoveBeside(spot);
        bool there = false;
        ForEachPortalEntry([&](ccEntryObj* obj) {
            const float dx = obj->pos[0] - spot[0], dy = obj->pos[1] - spot[1];
            if (OnThisFloor(dungeon, obj) && IsClosedPortal(obj) && dx * dx + dy * dy < 300.0f * 300.0f) {
                there = true;
            }
        });
        return there ? kPortalThere : kResultOk;
    }
    const auto doors = FloorDoors(dungeon);
    const auto event = EventRooms(dungeon);
    std::vector<int> from(dungeon->NoRoom(), -1);
    std::vector<int> queue { here };
    from[here] = here;
    for (int q = 0; q < std::ssize(queue); q++) {
        const int room = queue[q];
        if (room == target) {
            int step = room;
            while (from[step] != here) {
                step = from[step];
            }
            EnterThroughDoor(dungeon, here, step);
            return 2;
        }
        for (const int next : doors[room]) {
            if (next >= 0 && next < std::ssize(from) && from[next] < 0 && !event[next]) {
                from[next] = room;
                queue.push_back(next);
            }
        }
    }
    return 0;
}

// Story actions (see TestCommand); each mirrors the game's menu for the same choice

int TalkTo(int type, int code)
{
    // The action button on the targeted character: an event that registered the target takes it
    ccChar* target = ccCheckTargetTypeId(1 << type, code);
    if (!target || !plw.pw) {
        return 0;
    }
    cmndTarget = target;
    return eventMng->CheckOperate(9, 0) ? 2 : kResultOk;
}

void ThreadPartyAdd(ccTscb* tscb)
{
    // As the party menu's join thread: loading the member needs a thread of its own
    tscb->mask |= 0x12;
    tscb->name = "TEST PARTY ADD";
    ccPartyManager.AddMember(tscb->param[1]);
    tscb->param[0] = 0;
    for (;;) {
        tscb->Breath(1);
    }
}

// The join thread of the last Member Address invite. The party menu loads one member at a time;
// two joins loading at once deadlock the file loader, so another waits until this one is done.
ccTscb* memberJoin = 0;

int AddMember(int id)
{
    // Member Address: an address the player holds, a free party slot, someone not already along
    constexpr int kPartyMax = 3;
    if (memberJoin) {
        if (memberJoin->param[0]) {
            return kPortalBusy; // the previous invite is still loading its member
        }
        ccDeleteThread(memberJoin);
        memberJoin = 0;
    }
    if (id > 0 && id < 32 && ccPartyManager.CheckMemberID(id) != -1) {
        return kResultOk; // already along (a party stays together through a story's return to town)
    }
    if (id <= 0 || id >= 32 || !PC_RuleMember(id, saveData->partyMemberCall & (1 << id)) || ccPartyManager.GetNum() >= kPartyMax) {
        return 0;
    }
    memberJoin = ccStartThread(ThreadPartyAdd, 0x22, 0x1000);
    memberJoin->SetParam(0, 1);
    memberJoin->SetParam(1, id);
    return kResultOk;
}

// The action button on the nearest unopened treasure box in this area: step beside it and open the
// item box menu on it, as the game control does for a target of that type (the menu opens the box
// and hands over its item). 2 when it walked up to the box first, 0 when none is left or the action
// is refused, 3 while not free.
constexpr int kChestApproach = 2;

// The menu the action button opens on a gimmick of each type (gamectrl.cpp's action button)
int GimmickMenu(int type)
{
    switch (type) {
    case 0x4000:
        return kMenuItemBox;
    case 0x10000:
        return kMenuItemObj;
    case 0x40000:
        return kMenuSymbol;
    case 0x100000:
        return kMenuItemIdol;
    case 0x200000:
        return kMenuTimeIdol;
    default:
        return -1;
    }
}

int OpenGimmick(int type)
{
    // The action button on the nearest unused gimmick of this type (an item box, a dungeon's statue)
    const int menu = GimmickMenu(type);
    if (game->GetStatus() != 5 || !g_entCtrl || menu < 0) {
        return 0;
    }
    if (!PlayerFree()) {
        return kPortalBusy;
    }
    ccEntryObj* best = 0;
    float bestDist = 0.0f;
    ccEntryObj* obj = g_entCtrl->gimHead;
    for (int i = 0; i < g_entCtrl->gimNum && obj; i++, obj = obj->next) {
        if (!obj->objFlag || !(obj->base->type & type) || static_cast<const ccGimmick*>(obj)->actNum >= 2) {
            continue;
        }
        const float dist = DistanceSq(obj->pos);
        if (!best || dist < bestDist) {
            best = obj;
            bestDist = dist;
        }
    }
    if (!best) {
        return 0;
    }
    if (!ccCheckTarget(best)) {
        // A gimmick becomes a target once the player has been near it: walk up first (result 2)
        MoveBeside(best->pos);
        return kChestApproach;
    }
    // The action button acts on the target: the gimmick first, or a party member beside Kite (Piros
    // in Vol. 1 G22) takes it and talks instead
    ccChar* const before = cmndTarget;
    cmndTarget = best;
    cmndTargetFix = 1; // held, or the nearest target replaces it
    if (!eventMng->CheckOperate(9, 0)) {
        cmndTarget = before;
        cmndTargetFix = 0;
        return 0;
    }
    ccMenu->openReqNum = kMenuOpenNoWindow | menu;
    ccMenu->mode = 1;
    ccMenu->firstTime = 1;
    return kResultOk;
}

int OpenChest()
{
    constexpr int kItemBoxType = 0x4000; // base->type: an item box
    return OpenGimmick(kItemBoxType);
}

// The action button on a character target (type << 16 | code, as TalkTo): when no event takes it,
// the menu the player's action button opens (gamectrl.cpp): a party member's (Talk, Trade, Present)
// or a shop's (Talk, Buy, Sell)
int ActionButton(int type, int code)
{
    if (game->GetStatus() != 5 || !plw.pw || !ccMenu) {
        return 0;
    }
    if (!PlayerFree()) {
        return kPortalBusy;
    }
    ccChar* target = ccCheckTargetTypeId(1 << type, code);
    if (!target || !eventMng->CheckOperate(9, 0)) {
        return 0;
    }
    const int kind = target->GetBaseParam()->type;
    int menu;
    int mode = 1;
    if (kind & 0x6) {
        menu = kMenuSpc;
        mode = game->area == 0 ? 1 : 0;
    }
    else if (kind & 0x8) {
        menu = kMenuPc;
    }
    else if (kind & 0x10) {
        menu = kMenuNpc;
    }
    else if (kind & 0xD00) {
        menu = kMenuVender;
    }
    else {
        return 0;
    }
    cmndTarget = target;
    cmndTargetFix = 1;
    ccMenu->openReqNum = menu;
    ccMenu->mode = mode;
    ccMenu->firstTime = 1;
    return kResultOk;
}

// Whether some town's shop sells this item (category << 16 | id): one the player can buy back
bool SoldInAShop(int code)
{
    for (int* const* lists : { itemShopItemList, equipShopItemList, magicShopItemList }) {
        for (int server = 0; server < imoq::kServerCount; server++) {
            const int* stock = lists[server];
            for (int i = 0; i < ShopStockSlots && stock[i] >= 0; i++) {
                if (stock[i] == code) {
                    return true;
                }
            }
        }
    }
    return false;
}

// Free slots by selling the cheapest replaceable items first.
int MakeRoom(int slots, bool anyEquipment)
{
    const std::span<ccItemList> bag(saveData->GetItemList(0), imoq::kSpcInventoryMax);
    const auto empty = [&] {
        return static_cast<int>(std::count_if(bag.begin(), bag.end(), [](const ccItemList& it) { return it.id < 0 && it.category < 0; }));
    };
    // Leave space for new drops in nearly full stacks.
    for (ccItemList& it : bag) {
        if (it.id >= 0 && it.category >= 0 && it.category != 15 && it.num >= 90) {
            saveData->DelItem(0, it.category, it.id, it.num - 50);
        }
    }
    while (empty() < slots) {
        ccItemList* cheapest = nullptr;
        for (ccItemList& it : bag) {
            if (it.id >= 0 && SoldInAShop(it.category << 16 | it.id)
                && (!cheapest || ccGetItemPrice(it.category, it.id) < ccGetItemPrice(cheapest->category, cheapest->id))) {
                cheapest = &it;
            }
        }
        if (!cheapest && anyEquipment) {
            // Discard cheap equipment only when requested. Keep story items.
            for (ccItemList& it : bag) {
                if (it.id >= 0 && it.category >= 0 && it.category < 10
                    && (!cheapest || ccGetItemPrice(it.category, it.id) < ccGetItemPrice(cheapest->category, cheapest->id))) {
                    cheapest = &it;
                }
            }
        }
        if (!cheapest) {
            // What holds the bag, by category, when nothing more may go (the runner then declines drops)
            int kinds[16] = {};
            for (const ccItemList& it : bag) {
                if (it.id >= 0 && it.category >= 0 && it.category < 16) {
                    kinds[static_cast<usize>(it.category)]++;
                }
            }
            static int told = 0;
            if (told < 16) {
                told++;
                ps2_log("[test] make_room: %d of %d empty slots; kinds held by category: "
                        "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", empty(), slots,
                        kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], kinds[6], kinds[7],
                        kinds[8], kinds[9], kinds[10], kinds[11], kinds[12], kinds[13], kinds[14], kinds[15]);
            }
            break;
        }
        saveData->DelItem(0, cheapest->category, cheapest->id, cheapest->num);
    }
    return empty();
}

// Whether the open pickup window (GetItemMenu) will leave its find: Kite already holds 99 of it
// (step 10 on), or the bag has no slot for a new kind (step 20 on: the exchange question)
int ItemWindowRefuses()
{
    if (!ccMenu || !saveData) {
        return 0;
    }
    const int t = ccMenu->CheckMenuType();
    if (t == kMenuReplaceItem) {
        return 1;
    }
    if (t != kMenuGetItem) {
        return 0;
    }
    if (ccMenu->proccess >= 10) {
        return 1;
    }
    const int ca = ccMenu->itemNum >> 16, id = ccMenu->itemNum & 0xFFFF;
    if (ca == 15) {
        return saveData->GetImpItemList()[id] >= 99 ? 1 : 0;
    }
    const int num = saveData->GetItemNum(0, ca, id);
    return num >= 99 || (num <= 0 && saveData->GetItemSlot(0) < 0) ? 1 : 0;
}

// The party menu's dismiss: member id leaves the party
int RemoveMember(int id)
{
    if (game->GetStatus() != 5 || !PlayerFree() || id <= 0) {
        return 0;
    }
    const int slot = ccPartyManager.CheckMemberID(id);
    if (slot <= 0) {
        return 0;
    }
    ccPartyManager.DelMember(slot);
    return kResultOk;
}

constexpr int kGateHackMenu = 2;
bool gateHackFill = false; // TestCommand::FillGateHack, for the gate hack menu's loop (ccTestTakeGateHackFill)

int ChaosGate(int w0, int w1, int w2)
{
    // The Chaos Gate menu's word entry: events see the words and may refuse; an unhacked protected
    // area opens the gate hack menu (result 2: the player confirms it there); otherwise the party
    // transfers
    if (game->GetArea() != 0) {
        return 0;
    }
    worldman->SimGenerateCode(w0, w1, w2);
    if (!eventMng->CheckAreaCode(w0, w1, w2)) {
        return 0;
    }
    if (worldman->GetEventAreaNumber()) {
        EVENTAREA_INFO* info = worldman->GetEventAreaInfo();
        const bool broken = saveData->protectArea[info->code / 32] & (1 << (info->code % 32));
        if (!broken && info->server == game->GetServer() && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7])) {
            // As the gate menu's ChangeMenu(kMenuGtHack): the hack menu transfers with temp's words
            ccMenu->temp[0] = w0;
            ccMenu->temp[1] = w1;
            ccMenu->temp[2] = w2;
            ccMenu->openReqNum = kMenuGtHack;
            ccMenu->mode = 0;
            ccMenu->firstTime = 1;
            return kGateHackMenu;
        }
    }
    ccSpcManager.DeleteNoPartyMember();
    if (!worldman->GetEventAreaNumber()) {
        saveData->SetGateRecord(game->GetServer(), w0 * 1000000 + w1 * 1000 + w2);
    }
    saveData->areaCount = std::min(saveData->areaCount + 1, 10000);
#ifdef PC_PORT
    PC_PartyGateOut(w0, w1, w2); // online: a party Kite leads follows, as the gate menu's (port/game/net_presence.cpp)
#endif
    worldman->SetGenerateCode(w0, w1, w2);
    return kResultOk;
}

// One room toward target on this floor through its doors (rooms that start an event last): 1 when
// already there, 2 after the step, 0 when it cannot be reached
// An enemy a scene placed (entRoot 0) alive in the player's room: the game keeps the doors shut
// until it falls (DUNGEON::MoveDoor, ccCheckActiveObject), so the hook does not walk out either.
// Leaving anyway (only a teleport can) keeps that enemy listed while the next room frees its model:
// back in its room, its next motion halts the game (ccStream::GetChunkAdrsF)
constexpr int kDoorsShut = 3; // result while such an enemy keeps the room's doors shut
bool DoorsShutByScene()
{
    const ccEntryObj* obj = g_entCtrl ? g_entCtrl->enHead : 0;
    for (int i = 0; g_entCtrl && i < g_entCtrl->enNum && obj; i++, obj = obj->next) {
        if (obj->objFlag && obj->entParam.entRoot == 0 && !obj->condition.dead) {
            return true;
        }
    }
    return false;
}

int StepTowardRoom(DUNGEON* dungeon, int target)
{
    if (!dungeon) {
        return 0;
    }
    int here = RoomUnderPlayer(dungeon);
    if (here < 0) {
        here = LoadedRoom(dungeon);
    }
    if (here < 0 || target < 0 || target >= dungeon->NoRoom()) {
        return 0;
    }
    if (here == target) {
        return kResultOk;
    }
    if (DoorsShutByScene()) {
        return kDoorsShut;
    }
    const int rooms = dungeon->NoRoom();
    const auto doors = FloorDoors(dungeon);
    const auto event = EventRooms(dungeon);
    for (const bool throughEvents : { false, true }) {
        std::vector<int> from(rooms, -1);
        std::vector<int> queue;
        queue.push_back(here);
        from[here] = here;
        for (int q = 0; q < std::ssize(queue); q++) {
            const int room = queue[q];
            if (room == target) {
                int step = room;
                while (from[step] != here) {
                    step = from[step];
                }
                EnterThroughDoor(dungeon, here, step);
                return kRoomStep;
            }
            for (const int next : doors[room]) {
                if (from[next] < 0 && (throughEvents || !event[next] || next == target)) {
                    from[next] = room;
                    queue.push_back(next);
                }
            }
        }
    }
    return 0;
}

// WORLD_MAN::GetFieldType of an area built as a dungeon: dungeon 0 stands in for the field
constexpr int kDungeonField = 4;

// As the stairs do (DUNGEON::GotoNextRoom): hide the minimap through the floor change, and have its
// next draw repaint the whole texture for the new floor (BlitMiniMap(true)). Without it the old
// floor's pixels stay, and each floor's map is drawn over the last.
void ResetMiniMap(DUNGEON* dungeon)
{
    dungeon->mapHideFlag = 1;
    if (ccMenu) {
        SetMapStatus(3, ccMenu);
    }
}

int Descend()
{
    if (!PlayerFree()) {
        return 0;
    }
    if (DoorsShutByScene()) {
        return kDoorsShut;
    }
    // As DUNGEON::GotoNextRoom from the down-stair room, then the world manager's floor change
    DUNGEON* dungeon = worldman->Current_Dungeon();
    if (!dungeon || LoadedRoom(dungeon) < 0) {
        return 0;
    }
    if (worldman->GetFieldType() == kDungeonField && game->GetDungeon() == 0) {
        // An area built as a dungeon (Dying Madness Haunted Land): its down stairs lead into
        // dungeon 1, as WORLD_MAN::Enter does for them
        UnloadFloorRooms(dungeon);
        worldman->entryFlag[1] = 0;
        worldman->lastRoom = game->GetBlock();
        game->ChangeScene(2, -2, -2, 1, 0, 0);
        return kResultOk;
    }
    // The bottom floor has no down-stair room; refuse before unloading anything (maxFloor alone can
    // count a floor the area's layout does not have)
    if (dungeon->level + 1 >= dungeon->maxFloor || dungeon->DownRoom[dungeon->level] == dungeon->NoRoom()) {
        return 0;
    }
    const int level = dungeon->level;
    UnloadFloorRooms(dungeon); // every room loaded on this floor, not just one
    sceVu0CopyVector(worldman->position, dungeon->startpos[level + 1][0]);
    dungeon->SetRoom(level + 1, dungeon->UpRoom[level + 1]);
    dungeon->level++;
    ResetMiniMap(dungeon);
    game->ChangeScene(2, -2, -2, -2, dungeon->level, 0);
    return kResultOk;
}

// Stands the player on event marker num, where the "near marker" condition looks
int GotoMarker(int num)
{
    if (!PlayerFree()) {
        return 0;
    }
    sceVu0FVECTOR pos;
    if (game->GetStatus() != 5 || !plw.pw || !ccEventMarkerPos(num, pos)) {
        return 0;
    }
    MovePlayer(pos);
    return kResultOk;
}

int Ascend()
{
    if (!PlayerFree()) {
        return 0;
    }
    if (DoorsShutByScene()) {
        return kDoorsShut;
    }
    // As DUNGEON::GotoNextRoom from the up-stair room, then the world manager's floor change
    DUNGEON* dungeon = worldman->Current_Dungeon();
    if (!dungeon || dungeon->level == 0 || LoadedRoom(dungeon) < 0) {
        return 0;
    }
    const int level = dungeon->level;
    UnloadFloorRooms(dungeon); // every room loaded on this floor, not just one
    sceVu0CopyVector(worldman->position, dungeon->startpos[level - 1][1]);
    dungeon->SetRoom(level - 1, dungeon->DownRoom[level - 1]);
    dungeon->level--;
    ResetMiniMap(dungeon);
    game->ChangeScene(2, -2, -2, -2, dungeon->level, dungeon->GetDownRoom());
    return kResultOk;
}

constexpr int kAttackBusy = 2;

int Attack()
{
    if (!PlayerFree()) {
        return kAttackBusy; // a message or menu is up: try again
    }
    // The action button on an enemy: a normal attack (skill 1) held on that target
    ccChar* best = 0;
    float bestDist = 0.0f;
    for (ccChar* c = cmndEneRoot; c; c = c->cmndLink) {
        if (c->condition.dead || !(c->base->type & 0xE0) || InactiveEntry(c) || !InPlayersRoom(c)) {
            continue;
        }
        const float dx = c->pos[0] - plw.pw->pos[0];
        const float dy = c->pos[1] - plw.pw->pos[1];
        if (!best || dx * dx + dy * dy < bestDist) {
            best = c;
            bestDist = dx * dx + dy * dy;
        }
    }
    // IMOQ_TEST_FULL_FIGHTS: Magus itself, not the nearest of its leaves (they grow back: the fight
    // never went on). The others as they come: Kyvia's core can't be hit while its parts live.
    static const bool fullFights = getenv("IMOQ_TEST_FULL_FIGHTS") && *getenv("IMOQ_TEST_FULL_FIGHTS") != '0';
    const int kMagus = 2;
    for (ccChar* c = fullFights && eventMng->bossTscb && eventMng->bossEntry == kMagus ? cmndEneRoot : 0; c; c = c->cmndLink) {
        if (c != best && best && (c->base->type & 0x80) && !c->condition.dead && !InactiveEntry(c) && InPlayersRoom(c)
            && (!(best->base->type & 0x80) || MaxHPOf(c) > MaxHPOf(best))) {
            const float dx = c->pos[0] - plw.pw->pos[0];
            const float dy = c->pos[1] - plw.pw->pos[1];
            best = c;
            bestDist = dx * dx + dy * dy;
        }
    }
    if (!best) {
        return 0;
    }
    if (ccSkillCheck(plw.pw)) {
        return kAttackBusy; // an enemy is there, but the player is still in the last attack
    }
    // The debug build's attack reaches anywhere, but a server judges reach by where the player
    // stands (mmo-server): stand by an enemy that doesn't come (a drained one), as a player walks.
    if (imoq_place_served() && bestDist > 300.0f * 300.0f) {
        const float d = std::sqrt(bestDist);
        sceVu0FVECTOR to = { best->pos[0] + (plw.pw->pos[0] - best->pos[0]) * 200.0f / d, best->pos[1] + (plw.pw->pos[1] - best->pos[1]) * 200.0f / d, plw.pw->pos[2], 1.0f };
        MovePlayer(to);
    }
    cmndTarget = best;
    cmndTargetFix = 1;
    ccSkillRequest(plw.pw, best, 1);
    ccMenu->plAttack = 1;
    swingCount = best == swingTarget ? swingCount + 1 : 1;
    swingTarget = best;
    return kResultOk;
}

// FinishTutorialMenu, carried out by the menu thread (ccTestMenuFrame)
enum class TutorialFinish {
    Idle,
    Requested,
    Joining, // Orca is being added (the party tutorial's join thread)
};
TutorialFinish tutorialFinish = TutorialFinish::Idle;
ccTscb* tutorialJoin = 0;
constexpr int kTutorialPartner = 2; // Orca: the party tutorial invites him (PartyInMenuT faceNum)

bool PartyTutorialMenu(int menu)
{
    return menu == kMenuPersonalT || menu == kMenuPartyT || menu == kMenuPartyInT;
}

bool TutorialMenu(int menu)
{
    switch (menu) {
    case kMenuGateT:
    case kMenuGtNewT:
    case kMenuPersonalTS:
    case kMenuSkillT:
    case kMenuTargetT:
    case kMenuChatT:
    case kMenuItemBoxT:
    case kMenuItemBoxT2:
        return true;
    default:
        return PartyTutorialMenu(menu);
    }
}

int FinishTutorialMenu()
{
    if (!ccMenu || !TutorialMenu(ccMenu->menu) || tutorialFinish != TutorialFinish::Idle) {
        return 0;
    }
    tutorialFinish = TutorialFinish::Requested;
    return kResultOk;
}

constexpr int kLiaFail = 4;
constexpr int kLiaFailOverrun = 5;

int ChangeServer(int town)
{
    // Chaos Gate "Other Servers" (operation 16): an unlocked town other than this one
    if (game->GetArea() != 0 || town < 0 || town >= 16 || town == game->town || !(saveData->townMoveFlag & (1 << town)) || !eventMng->CheckOperate(16, 0)) {
        return 0;
    }
    ccSpcManager.DeleteNoPartyMember();
    // As the server menu: while Vol. 4's opening holds event status 51, Lia Fail is its overrun
    // copy (town 5)
    if (town == kLiaFail && saveData->eventStatus[51]) {
        town = kLiaFailOverrun;
    }
    game->ChangeArea(0, town);
    return kResultOk;
}

// Every frame from the scene loop: once the drain menu is up the world is frozen, and a DataDrain
// target may hold still
void ApplyPendingDrain()
{
    if (doorEnterPending && ++doorEnterAge > kDoorEnterFrames) {
        doorEnterPending = false;
    }
    if (pendingDrainTarget && ccMenu && ccMenu->menu == kMenuDataDrain) {
        pendingDrainTarget->EntryAffect(plw.pw, 13, 0, 0, 0);
        pendingDrainTarget = 0;
    }
}

int RunWorldCommand(imoq::TestCommand command, int arg)
{
    switch (command) {
    case imoq::TestCommand::EnterDungeon:
        // Touching the field's door: its dungeon, or in a field built from blocks (Hidden Forbidden
        // Holy Ground) the other block
        if (game->GetArea() != 1 || !plw.pw) {
            return 0;
        }
        worldman->Enter(plw.pw->pos);
        return kResultOk;
    case imoq::TestCommand::GotoRoom: {
        // Walks room by room through the doors: 2 after each step, 1 once in room arg
        if (!PlayerFree()) {
            return 0;
        }
        DUNGEON* dungeon = worldman->Current_Dungeon();
        if (!dungeon || !RoomExists(dungeon, dungeon->level, arg)) {
            return 0;
        }
        return StepTowardRoom(dungeon, arg);
    }
    case imoq::TestCommand::CheckFloor: {
        if (!plw.pw) {
            return 0;
        }
        return GroundAt(plw.pw->pos) ? kResultOk : 0;
    }
    case imoq::TestCommand::OpenMenu:
        if (!ccMenu) {
            return 0;
        }
        ccMenu->openReqNum = arg;
        ccMenu->mode = 0;
        ccMenu->firstTime = 1;
        return kResultOk;
    case imoq::TestCommand::TalkTo:
        return TalkTo(arg >> 16, arg & 0xFFFF);
    case imoq::TestCommand::ActionButton:
        return ActionButton(arg >> 16, arg & 0xFFFF);
    case imoq::TestCommand::MakeRoom:
        if (arg & 0x20000) {
            return ItemWindowRefuses(); // (asks only: throws nothing away)
        }
        return MakeRoom(arg & 0xFFFF, (arg & 0x10000) != 0); // (the port: 0x10000 lets equipment go too)
    case imoq::TestCommand::AddMember:
        return AddMember(arg);
    case imoq::TestCommand::ChaosGate:
        return ChaosGate(arg & 0x3FF, (arg >> 10) & 0x3FF, (arg >> 20) & 0x3FF);
    case imoq::TestCommand::Descend:
        return Descend();
    case imoq::TestCommand::Attack:
        return Attack();
    case imoq::TestCommand::ChangeServer:
        return ChangeServer(arg);
    case imoq::TestCommand::FinishTutorialMenu:
        return FinishTutorialMenu();
    case imoq::TestCommand::OpenChest:
        return OpenChest();
    case imoq::TestCommand::OpenGimmick:
        return OpenGimmick(arg);
    case imoq::TestCommand::RemoveMember:
        return RemoveMember(arg);
    case imoq::TestCommand::FillGateHack:
        // Carried out by the gate hack menu's own loop, which takes the request
        if (!ccMenu || ccMenu->menu != kMenuGtHack) {
            return 0;
        }
        gateHackFill = true;
        return kResultOk;
    case imoq::TestCommand::GotoMarker:
        return GotoMarker(arg);
    case imoq::TestCommand::GotoGlyph: {
        sceVu0FVECTOR pos;
        if (!PlayerFree() || !plw.pw || !ccKyvia04LitGlyph(pos)) {
            return 0;
        }
        MovePlayer(pos);
        return kResultOk;
    }
    case imoq::TestCommand::Ascend:
        return Ascend();
    case imoq::TestCommand::GotoPortal:
        return GotoPortal(arg);
    case imoq::TestCommand::GotoSpot:
        return GotoSpot(arg);
    case imoq::TestCommand::DataDrain:
        return StartDataDrain();
    default:
        return 0;
    }
}

constexpr imoq::TestWorldHooks worldHooks = { RunWorldCommand, ApplyPendingDrain };

} // namespace

const imoq::TestWorldHooks* PC_TestWorldHooks()
{
    return &worldHooks;
}

void ccTestMenuFrame()
{
    switch (tutorialFinish) {
    case TutorialFinish::Idle:
        break;
    case TutorialFinish::Requested:
        if (!TutorialMenu(ccMenu->menu)) {
            tutorialFinish = TutorialFinish::Idle;
        }
        else if (PartyTutorialMenu(ccMenu->menu) && ccPartyManager.CheckMemberID(kTutorialPartner) == -1) {
            // As PartyInMenuT: the join thread adds Orca, then the menu shows his face and closes
            tutorialJoin = ccStartThread(ThreadPartyAdd, 0x22, 0x1000);
            tutorialJoin->SetParam(0, 1);
            tutorialJoin->SetParam(1, kTutorialPartner);
            tutorialFinish = TutorialFinish::Joining;
        }
        else {
            ccMenu->CloseMenu();
            tutorialFinish = TutorialFinish::Idle;
        }
        break;
    case TutorialFinish::Joining:
        if (!tutorialJoin->param[0]) {
            ccDeleteThread(tutorialJoin);
            tutorialJoin = 0;
            ccMenu->SetMenuFace(kTutorialPartner);
            ccMenu->CloseMenu();
            tutorialFinish = TutorialFinish::Idle;
        }
        break;
    }
}

bool ccTestTakeGateHackFill()
{
    const bool requested = gateHackFill;
    gateHackFill = false;
    return requested;
}

bool ccTestTakeDoorEnter()
{
    const bool pending = doorEnterPending;
    doorEnterPending = false;
    if (pending && plw.pw) {
        plw.pw->pos[0] = doorEnterAt[0];
        plw.pw->pos[1] = doorEnterAt[1];
    }
    return pending;
}
