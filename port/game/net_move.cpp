// A server's staff moving Kite (docs/mmo-admins.md, "Staff": /teleport, /summon): the server says
// where another player stands (kMove, port/net/online.cpp) and this game goes there, by the game's
// own ways: the gate warp, then a town's load, the keywords' gate, the dungeon's entrance and the
// floor and room, each once the last has loaded, and last the very spot.
//
// Each frame of the game control thread (net_presence.cpp: PC_NetFrame). A scene change made from
// here ends that thread there and then: what comes next is decided by where Kite is, and anything
// kept is set before the change.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/spcchar.h"
#include "source/spc.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/player.h"
#include "source/menu.h"
#include "source/world_man.h"
#include "source/dungeon.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "math.h"
#include "time.h"
#include "pc_loc.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
void PC_NetWhere(imoq_avatar_state* st);  // port/game/net_presence.cpp
void PC_NetMembersLeaveAll();             // port/game/net_members.cpp
int PC_NetMemberIs(ccChar* c);
int PC_StoryReplaying();                  // port/game/net_story.cpp

namespace {
enum { kNone, kWaiting, kWarping, kGoing };
int g_state = kNone;
imoq_move g_to;
int g_count;       // the warp's, as the Chaos Gate's (net_presence.cpp: follow_gate)
int g_still;       // frames Kite has been free
int g_hops;        // scene changes made
time_t g_since;    // when it was asked, or the last change made
const int kMostHops = 7;       // town, gate, dungeon, second dungeon, floor and one to spare
const int kPatience = 40;      // seconds a scene, a menu or a load may take

bool free_to_go()
{
    if (game->request[0] || !game->enableReset || !eventMng || eventMng->puppetShow || PC_StoryReplaying() || eventMng->GetEnablePhase() < 5
        || (eventMng->bossTscb && !eventMng->bossTscb->param[0])) { // (a story's boss fight is played out)
        g_still = 0;
        return false;
    }
    return ++g_still > 10;
}

void give_up(const char* why)
{
    ps2_log("[move] not going: %s", why);
    imoq_party_notice(TR("move.you_couldnt_be_moved_now", "You couldn't be moved now."));
    g_state = kNone;
}

// Kite, and the cast with him, to the spot itself.
void stand_there()
{
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (!kite) {
        return;
    }
    if (game->area == 1) {
        worldman->AddCenter(g_to.pos[0] - kite->pos[0], g_to.pos[1] - kite->pos[1]); // (the field is laid out round him)
    }
    for (int i = 0; i < 3; i++) {
        ccChar* c = ccPartyManager.GetMemberChar(i);
        if (!c || (i > 0 && PC_NetMemberIs(c))) {
            continue; // (another player's: where they are)
        }
        for (int k = 0; k < 3; k++) {
            c->pos[k] = g_to.pos[k];
        }
        ccTransPosW2P(c->posP, c->pos);
    }
    ps2_log("[move] there: area %d town %d floor %d room %d at %.0f %.0f %.0f", game->area, game->town, game->floor, game->block, g_to.pos[0], g_to.pos[1], g_to.pos[2]);
}

void to_town(int town)
{
    ps2_log("[move] to town %d", town);
    ccSpcManager.DeleteNoPartyMember();
    game->ChangeArea(0, town);
}

// The next change on the way, or the spot once there.
void go_on()
{
    imoq_avatar_state here;
    PC_NetWhere(&here);
    bool there = here.area == g_to.area && here.zone == g_to.zone && here.floor == g_to.floor && here.block == g_to.block
        && (here.area != 0 || here.town == g_to.town) && (here.area != 2 || game->GetDungeon() == g_to.dungeon);
    if (there) {
        g_state = kNone;
        stand_there();
        return;
    }
    if (++g_hops > kMostHops) {
        give_up("it isn't reached from here");
        return;
    }
    g_still = 0;
    g_since = time(0);
    if (g_to.area == 0) {
        to_town(g_to.town);
        return;
    }
    if (here.area == 0 || here.zone != g_to.zone) {
        // From the town of the field's server, which takes part in laying it out (towns 0 to 4 are
        // servers 0 to 4's).
        bool server = g_to.server >= 0 && g_to.server < 5;
        if (here.area != 0 || (server && game->GetServer() != g_to.server)) {
            to_town(server ? g_to.server : 0);
            return;
        }
        int a = g_to.zone / 1000000, b = g_to.zone / 1000 % 1000, c = g_to.zone % 1000;
        ps2_log("[move] gating to keywords %d %d %d", a, b, c);
        ccSpcManager.DeleteNoPartyMember();
        worldman->SetGenerateCode(a, b, c);
        return;
    }
    if (g_to.area == 1) { // in its dungeon: out, as the Sprite Ocarina
        if (worldman->flag == 2) {
            ps2_log("[move] out to the field");
            worldman->GoField();
        }
        return;
    }
    if (here.area == 1) { // into the dungeon, as WORLD_MAN::Enter
        if (worldman->flag != 1) {
            return;
        }
        ps2_log("[move] into the dungeon");
        worldman->eventAreaNumber = game->GetField();
        worldman->position[0] = worldman->position[1] = worldman->position[2] = worldman->position[3] = 0.0f;
        game->ChangeArea(2, 0);
        return;
    }
    if (worldman->flag != 2) {
        return;
    }
    if (game->GetDungeon() != g_to.dungeon) { // areas of two dungeons (net_presence.cpp: follow_floor)
        ps2_log("[move] to the area's dungeon %d", g_to.dungeon);
        if (g_to.dungeon == 0) {
            worldman->GoField();
        }
        else {
            worldman->entryFlag[1] = 0;
            worldman->lastRoom = game->GetBlock();
            game->ChangeScene(2, -2, -2, 1, 0, 0);
        }
        return;
    }
    DUNGEON* d = worldman->dungeon[game->GetDungeon()];
    if (!d || g_to.floor < 0 || g_to.floor >= std::ssize(d->DownRoom) || g_to.block < 0 || g_to.block >= 15) {
        give_up("no such room");
        return;
    }
    // Straight to the room and the spot in it (a room's own change, DUNGEON::GotoNextRoom).
    ps2_log("[move] to floor %d room %d", g_to.floor, g_to.block);
    worldman->specialRoom = -1;
    if (d->level != g_to.floor) {
        d->mapHideFlag = 1;
        SetMapStatus(3, ccMenu);
    }
    d->ClearRoom();
    for (int k = 0; k < 3; k++) {
        worldman->position[k] = g_to.pos[k];
    }
    worldman->position[3] = 0.0f;
    d->SetRoom(g_to.floor, g_to.block);
    d->roomEnterFlag = 1;
    d->level = g_to.floor;
    game->ChangeScene(2, -2, -2, -2, g_to.floor, g_to.block);
}
} // namespace

// net_presence.cpp: Kite has left The World.
void PC_NetMoveCancel()
{
    g_state = kNone;
}

void PC_NetMoveFrame()
{
    imoq_move m;
    if (imoq_move_take(&m)) {
        g_to = m;
        g_state = kWaiting;
        g_still = g_hops = 0;
        g_since = time(0);
        ps2_log("[move] the server's staff: to area %d town %d zone %d floor %d room %d", m.area, m.town, m.zone, m.floor, m.block);
    }
    if (g_state == kNone || !game || !worldman || !saveData) {
        return;
    }
    if (g_state != kWarping) {
        if (!free_to_go()) {
            if (time(0) - g_since > kPatience) {
                give_up("not free to move");
            }
            return;
        }
        if (g_state == kGoing) {
            go_on();
            return;
        }
        imoq_avatar_state here;
        PC_NetWhere(&here);
        if (here.area == g_to.area && here.town == g_to.town && here.zone == g_to.zone && here.floor == g_to.floor && here.block == g_to.block
            && (here.area != 2 || game->GetDungeon() == g_to.dungeon)) { // only over to them
            g_state = kNone;
            stand_there();
            return;
        }
        g_state = kWarping;
        g_count = 0;
    }
    if (game->request[0]) { // the scene changed under the warp: from there, then
        g_state = kGoing;
        return;
    }
    g_count++;
    for (int i = 0; i < 3; i++) {
        if (g_count == i * 30 + 5) {
            ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];
            if (spc && (i == 0 || !PC_NetMemberIs(spc))) {
                spc->TransferOut();
            }
        }
    }
    if (g_count++ <= 210) {
        return;
    }
    // Away from a party: out of it, as when gating out alone.
    if (imoq_party_in() && !g_to.keep_party) {
        imoq_party_leave();
        PC_NetMembersLeaveAll();
    }
    g_state = kGoing;
    go_on();
}
