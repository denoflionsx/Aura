// Other players in Kite's party as the game's own party members (docs/online.md, milestone 4).
//
// A player's body is a cast member's (port/game/body.cpp: body ids are the cast's ids), so in a
// party each other player joins the game's party (ccPartyManager) as that cast member: the full
// combat body (spc.cpp: ccSpcStart), on the party panel, coming along through gates and floors as
// party members do. Its character record is this file's copy of the cast member's, with the
// player's name, level, HP and SP (common.cpp: ccGetCharParam asks PC_NetMemberParam first), so
// the save's own record for that cast member is never touched. Its AI is skipped: each frame it
// walks or runs to where the player is (personal.cpp: ccAI::Brains asks PC_NetMemberControl).
//
// Ids: a player's member is never in the party under its cast member's own id but under an alias
// (kAliasFirst on, PC_CastOf gives the cast member back), so the real cast member stays free for
// the game's own invitations (the leader's NPCs) and its events; a body can then be in the party
// twice (the fellows' code keeps one body per thread: fellowNN.cpp, PC_FellowRecordId). An NPC
// copy takes its cast member's own id, or an alias when that is taken.
//
// Members join in town, as the game's own invitations do (the body's file loads at once), and
// leave anywhere. A player keeps their town avatar instead (port/game/net_presence.cpp) when they
// can't be one: no free place. The body Kite himself uses is fine: its file is shared, and the
// member gets its own colours as avatars do. Kite's own body is not a cast member's (id 0 is this
// game's player everywhere), so its member is made from another Twin Blade's record (kKiteStandIn)
// with Kite's file, moves, face and voice, and never stands in for that cast member in the story.
//
// The member holds the player's class and weapon (pick_job), changed with theirs.
//
// NPC party members (docs/online.md: the leader's): a cast member the leader has invited the
// game's own way is the leader's game's alone, AI and all. The leader sends who they are (their
// record's level, stats, class and weapon) and where and how they are, and each member's game
// has a copy of them in its party, made and steered as a player's member is (an entry here with
// npc set; its peer kNpcPeer + its cast id, never a player's). What the leader's NPC does comes
// as Kite's actions do (net_actions.cpp, the actor's cast id).
//
// Its HP is the player's own; what the player does and has (attacks, skills, items, conditions)
// is replayed on it by port/game/net_actions.cpp.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/spcchar.h"
#include "source/spc.h"
#include "source/common.h"
#include "source/personal.h"
#include "source/player.h"
#include "source/world_man.h"
#include "source/ccSaveData.h"
#include "source/menu.h"
#include "source/gamectrl.h"
#include "source/event.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "math.h"
#include "stdint.h"
#include "../net/presence.h"
#include "source/constants.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int imoq_look_body(int peer, int body, char* out, int size); // port/net/looks.cpp
int PC_AvatarLook(int slot, ccClump* clump, int body, const short* look); // port/game/appearance.cpp
extern "C" int imoq_look_portrait(int peer, int body, const char* name);
extern "C" int imoq_look_own_colours(const char* stream); // port/net/looks.cpp
void PC_AvatarRecolour(int slot, const short* look);
ccClutChunk* PC_MemberFace(int k, int row, const short* look, ccClutChunk** orig);
void PC_NetWhere(imoq_avatar_state* st); // port/game/net_presence.cpp

namespace {

const int kMembers = 2;       // the party's places besides Kite
const int kLookSlot = IMOQ_AVATAR_SLOTS; // appearance.cpp's avatar looks after net_presence.cpp's
const float kSnap = 600.0f;   // farther than this from the player: put there at once
const float kNear = 40.0f;    // closer: stand, facing as the player does
const float kRunFrom = 200.0f; // farther: run even if the player walks (to catch up)
const int kNpcPeer = 100;     // an NPC copy's peer: this plus its cast id (no player's)
const int kAliasFirst = imoq::kTotalCharacterCount; // alias ids: past the cast's (0-20 with Vol. 2-4's), below the menus' players (100 on)
const int kAliases = 8;
int g_alias_cast[kAliases];   // the cast id each alias stands for (0: free)
bool g_alias_kite[kAliases];  // ... which only lends its record to a player with Kite's own body
const int kKiteStandIn = 7;   // Moonstone, a Twin Blade as Kite is: cast id 0 is this game's own Kite everywhere

struct Member {
    int peer;           // -1 free, -2 leaving (the record stays until the game lets the cast id go)
    int id;             // the id it is in the party as (an alias for a player: see the top)
    int cast;           // the cast member whose body, face and record it has (0: Kite's own body, on kKiteStandIn's record)
    ccSpcParam param;   // its character record
    char name[32];
    imoq_remote r;      // the player, this frame
    bool here;          // the player is where Kite is
    ccSpcChar* placed_as; // the body it was put where the player is as
    ccSpcChar* looks_as;  // the body given the player's colours
    short look[10];
    bool rearm;           // its weapon is being changed: colour it once the new one is in hand
    bool hidden;          // out of sight (the player is elsewhere): not a target either
    ccClutChunk* face;    // its face's palette on the party panel (appearance.cpp), for face_orig
    ccClutChunk* face_orig;
    short face_look[10];
    ccSpcChar* leaving;   // peer -2: its body warping out (compared, never read: it deletes itself)
    int left_peer;        // ... and whose it was (no avatar for them meanwhile)
    bool npc;             // a copy of one of the leader's NPC party members
    bool body_waits;      // the player has another body now: it shows once they're in a town (said once)
    char shared[32];      // the player's shared look of the body (port/net/looks.cpp: its stream's name), "" none
    bool look_waits;      // their shared look came in after it joined: it shows once they're in a town (said once)
};
Member g_m[kMembers];
bool g_init;

// Players whose member just left: no town avatar for them while they are still here (gating out
// on their own takes a few seconds), up to kGoneFrames.
const int kGoneFrames = 300;
struct Gone {
    int peer;   // -1 none
    int frames; // left
};
Gone g_gone[kMembers];

void init()
{
    if (g_init) {
        return;
    }
    g_init = true;
    for (int i = 0; i < kMembers; i++) {
        g_m[i].peer = -1;
        g_m[i].id = -1;
        g_m[i].placed_as = 0;
        g_m[i].looks_as = 0;
        g_m[i].npc = false;
        g_m[i].cast = -1;
        g_gone[i].peer = -1;
    }
}

Member* by_id(int id)
{
    for (int i = 0; g_init && i < kMembers; i++) {
        if (g_m[i].peer != -1 && g_m[i].id == id) {
            return &g_m[i];
        }
    }
    return 0;
}

Member* by_peer(int peer)
{
    for (int i = 0; g_init && i < kMembers; i++) {
        if (g_m[i].peer == peer && !g_m[i].npc) {
            return &g_m[i];
        }
    }
    return 0;
}

ccSpcChar* char_of(const Member& m)
{
    int place = m.peer >= 0 ? ccPartyManager.CheckMemberID(m.id) : -1;
    return place > 0 ? (ccSpcChar*)ccPartyManager.memberChar[place] : 0;
}

// The way from one point to another in a field, which wraps at its edges (player.cpp: W2MPos):
// each game keeps a point's copy nearest its own Kite, so one enemy's coordinates can differ by
// the field's size between games. dx, dy become the shorter way round.
inline void wrap_delta(float* dx, float* dy)
{
    if (!game || !worldman || game->area == 0) {
        return;
    }
    // (by as many field sizes as it takes: an mmo server's positions may be several away, as a
    // player who walks one way across the seams counts on there)
    float w = worldman->maxx - worldman->minx, h = worldman->maxy - worldman->miny;
    if (w > 0.0f) {
        *dx -= w * floorf(*dx / w + 0.5f);
    }
    if (h > 0.0f) {
        *dy -= h * floorf(*dy / h + 0.5f);
    }
}

bool free_to_change()
{
    return game && saveData && !game->request[0] && game->enableReset;
}

// Whether a member may join now: in town, as the game's own members join, or in a field or dungeon
// (a party made there), out of the story's scenes, which count and move the party.
bool free_to_join()
{
    return free_to_change() && (game->area == 0 || (ccPartyManager.GetMemberChar(0) && !(eventMng && eventMng->puppetShow)));
}

// Whether a player (or the leader's NPC) in state s is where Kite is, by the numbers players send
// (net_presence.cpp: where): an event area goes by its own number, not its keywords. Comparing
// keywords here hid every member of a party in the story's fields and dungeons.
bool same_place(const imoq_avatar_state& s)
{
    if (!game || !worldman) {
        return false;
    }
    imoq_avatar_state here;
    PC_NetWhere(&here);
    return s.area == here.area && s.town == here.town && s.zone == here.zone && s.floor == here.floor && s.block == here.block;
}

// The player's name, level and HP over the cast member's record.
void fill(Member& m)
{
    m.param.base.name = m.name;
    snprintf(m.name, sizeof m.name, "%s", m.r.name);
    if (m.r.level > 0) {
        m.param.base.level = (short)m.r.level;
    }
    if (m.r.maxhp > 0) {
        m.param.maxHP = (short)m.r.maxhp;
    }
    if (m.r.maxsp > 0) {
        m.param.maxSP = (short)m.r.maxsp;
    }
    // Their base stats and armour (the weapon is pick_job's): the game works out their stats from
    // these each frame (common.cpp: ccChar::CalcReal), so hits on the member are as on them.
    bool stats = false;
    for (int i = 0; i < (int)sizeof m.r.elm && !stats; i++) {
        stats = m.r.elm[i] != 0;
    }
    if (stats && sizeof m.param.elm == sizeof m.r.elm) {
        memcpy(&m.param.elm, m.r.elm, sizeof m.param.elm);
        m.param.equipment.head = m.r.equip[0];
        m.param.equipment.body = m.r.equip[1];
        m.param.equipment.arm = m.r.equip[2];
        m.param.equipment.leg = m.r.equip[3];
    }
}

// The class and weapon a player's member holds: the player's, as their avatar does. A spear hangs
// from a hand object only Long Arms' bodies have (fellow.cpp: OBJ_weaponr), so on another body
// a Long Arm keeps the cast member's own class and weapon.
int pick_job(int id, const imoq_remote& r, int* weapon)
{
    const ccSpcParam& cast = saveData->spcParam[id];
    int job = r.job;
    if (job < 0 || job > 5 || (job == 4 && cast.job != 4)) {
        *weapon = cast.equipment.weapon;
        return cast.job;
    }
    // The player's weapon (an id from their save, in the same game's tables); without one, the
    // cast member's if it is their class, else the class's first.
    *weapon = r.weapon >= 0 ? r.weapon : job == cast.job ? cast.equipment.weapon : 0;
    return job;
}

// The cast member whose record a player with body `cast` is made from.
int record_of(int cast)
{
    return cast ? cast : kKiteStandIn;
}

// A free alias for cast member cast (0: Kite's own body), or 0 if none.
int new_alias(int cast)
{
    for (int k = 0; k < kAliases; k++) {
        int id = kAliasFirst + k;
        if (!g_alias_cast[k] && ccPartyManager.CheckMemberID(id) == -1 && ccSpcManager.CheckSpc(id) == -1) {
            g_alias_cast[k] = record_of(cast);
            g_alias_kite[k] = !cast;
            return id;
        }
    }
    return 0;
}

void free_alias(int id)
{
    if (id >= kAliasFirst && id < kAliasFirst + kAliases) {
        g_alias_cast[id - kAliasFirst] = 0;
        g_alias_kite[id - kAliasFirst] = false;
    }
}

bool join(Member& m, const imoq_remote& r, bool npc = false)
{
    int cast = r.body;
    if (cast < (npc ? 1 : 0) || cast >= 18 || ccPartyManager.num >= 3) {
        return false;
    }
    // A player's: an alias always; an NPC copy: its own id while free.
    bool own = npc && ccPartyManager.CheckMemberID(cast) == -1 && ccSpcManager.CheckSpc(cast) == -1;
    int id = own ? cast : new_alias(cast);
    if (!id) {
        return false;
    }
    m.r = r;
    m.id = id;
    m.cast = cast;
    m.param = saveData->spcParam[record_of(cast)]; // the cast member's skills, equipment and moves (base.id: the cast's)
    if (!cast) { // Kite's own body: his file (always loaded: mother.cpp's common list) and size
        const ccCharBaseParam& kite = saveData->spcParam[0].base;
        m.param.base.ccsname = "ctu1body";
        m.param.base.width = kite.width;
        m.param.base.height = kite.height;
    }
    // The player's shared look of the body, if one is in: its file, made by this game from its own
    // data, under a name of its own, is the one loaded, found and freed for this member (spc.cpp
    // names a member's body file by its record's ccsname), for as long as it is in the party.
    m.shared[0] = 0;
    m.look_waits = false;
    if (!npc && imoq_look_body(r.peer, cast, m.shared, sizeof m.shared)) {
        m.param.base.ccsname = m.shared;
        ps2_log("[party] %s joins with their shared look (%s)", r.name, m.shared);
    }
    if (!npc) {
        // A player moves at their Kite's speed whatever body they have (and a cast member this
        // save hasn't met may have none): their member keeps up the same way (fellow.cpp: speed).
        m.param.velocity = saveData->spcParam[0].velocity;
    }
    int weapon;
    m.param.job = (short)pick_job(record_of(cast), r, &weapon); // read as the body is made (spc.cpp: LoadSpcEquipment)
    m.param.equipment.weapon = (short)weapon;
    m.rearm = false;
    m.body_waits = false;
    m.hidden = false;
    m.face = 0;
    m.leaving = 0;
    m.npc = npc;
    fill(m);
    m.peer = r.peer; // from here ccGetCharParam(id) is this record
    m.placed_as = 0;
    m.looks_as = 0;
    if (ccPartyManager.AddMember(id) < 0) {
        m.peer = -1;
        free_alias(id);
        return false;
    }
    // In the avatar's place, already standing: a cast member joining in town would gate in at
    // the Chaos Gate (fellow.cpp: act 13), but this player was already here as an avatar.
    ccSpcChar* c = char_of(m);
    if (c && r.has_state && same_place(r.state)) {
        for (int k = 0; k < 3; k++) {
            c->pos[k] = r.state.pos[k];
        }
        c->dirc[2] = r.state.dir[2];
        ccTransPosW2P(c->posP, c->pos);
        c->SetActNum(2);
        c->actNumOld = 2;
        c->bodyHit.HitEnable(); // as fellow.cpp makes a member once it has gated in: solid and a target
        ccEntryCmnd(c);
        c->transferLag = 0;
        c->cloak = 1.0f;
        c->transparency = 1.0f;
        c->dispSW = 1;
        m.placed_as = c;
    }
    if (ccMenu) {
        ccMenu->SetMenuFace(id); // as the game's own invitations do: the party panel's face (PC_FaceId: the cast's)
    }
    if (npc) {
        ps2_log("[party] the leader's %s joins Kite's party", m.name);
    }
    else {
        ps2_log("[party] %s joins Kite's party as a party member (%s's body, id %d)", m.name, cast ? saveData->spcParam[cast].base.name : "Kite", id);
    }
    return true;
}

// Out of the party (the game's own disband: spc.cpp, disbandSpc), then straight out of the world:
// not the cast member's farewell and walk-off but a gate warp where it stands, then the exit a
// withdrawing member takes (fellow.cpp: partyFlag -2 once act 14 is reached; its thread then
// frees the cast id, as a scene's end also does for a member out of the party).
void leave(Member& m)
{
    ccSpcChar* c = char_of(m);
    int place = ccPartyManager.CheckMemberID(m.id);
    if (place > 0) {
        ccPartyManager.DelMember(place);
    }
    if (c) {
        c->partyFlag = -2;
        if (c->dispSW && c->actNum != 12 && c->actNum != 14) {
            c->TransferOut();
        }
        else if (c->actNum != 12) {
            c->actNum = 14; // out of sight already: gone at once
        }
    }
    ps2_log("[party] %s leaves Kite's party", m.name);
    Gone& g = g_gone[&m - g_m];
    g.peer = m.npc ? -1 : m.peer;
    g.frames = kGoneFrames;
    m.leaving = c;
    m.left_peer = m.peer;
    m.peer = -2;
    m.placed_as = 0;
    m.looks_as = 0;
}

} // namespace

namespace {

// The member down when its player is (HP 0 in their own game), up again when they are: the
// game's own knock-out (fellow.cpp: Influence, a hit leaving no HP: act 9, dead 2, then falling
// as a ghost, dead 4, which enemies leave be) and revival (affect 20: dead 5, fading back in).
void knocked_out(ccSpcChar* c, bool down)
{
    if (down && !c->condition.dead) {
        ps2_log("[party] %s is knocked out", c->base->name);
        c->SetActNum(9);
        c->pauseSW = 1;
        c->stopFlag = 1;
        c->moveFlag = 0;
        c->skillStatus = 0;
        c->skillID = 0;
        c->restraintSW = 0;
        c->attack = 0;
        c->trajectorySW = 0;
        c->armsEffectSW = 0;
        c->condition.dead = 2;
        c->cnt = 90;
        c->bodyHit.HitDisable();
        c->ClearCondition((ccSpcParam*)c->personality);
        c->ClearConditionEffect();
    }
    else if (!down && c->condition.dead && c->condition.dead != 5) {
        ps2_log("[party] %s is back on their feet", c->base->name);
        if (c->actNum == 9 || c->actNum == 10) {
            c->SetActNum(2);
        }
        c->skillID = 0;
        c->skillStatus = 0;
        c->condition.dead = 5;
        c->bodyHit.HitEnable();
        c->cnt = 0;
        c->cloak = 0.0f;
    }
}

} // namespace

// common.cpp (ccGetCharParam): the record of a cast id another player is in the party as, or 0.
ccSpcParam* PC_NetMemberParam(int id)
{
    Member* m = by_id(id);
    return m ? &m->param : 0;
}

// Whether party place i (1 or 2) is another player's; how many are.
int PC_NetMemberSlot(int i)
{
    if (!g_init || i <= 0 || i >= 3 || ccPartyManager.memberID[i] == -1) {
        return 0;
    }
    Member* m = by_id(ccPartyManager.memberID[i]);
    return m && m->peer >= 0 ? 1 : 0;
}

int PC_NetMemberCount()
{
    return PC_NetMemberSlot(1) + PC_NetMemberSlot(2);
}

// port/game/net_presence.cpp: whether the player is in the party as a party member (no avatar
// then); the k-th such member's body, model id, name and player.
ccChar* PC_NetMemberChar(int k, int* body, const char** name, int* peer)
{
    if (!g_init || k < 0 || k >= kMembers || g_m[k].peer < 0) {
        return 0;
    }
    ccSpcChar* c = char_of(g_m[k]);
    if (!c || !g_m[k].here || g_m[k].npc) {
        return 0;
    }
    *body = g_m[k].cast;
    *name = g_m[k].name;
    *peer = g_m[k].peer;
    return c;
}

// menu.cpp (ChatMenu): the chat menus list only the cast's members, but those after it (71 and
// on) find theirs by counting every member present: party place i's count among them.
int PC_NetChatMember(int i)
{
    int n = 0;
    for (int j = 1; j < i && j < 3; j++) {
        n += ccPartyManager.memberChar[j] ? 1 : 0;
    }
    return n;
}

// net_enemies.cpp: player peer's party member here (0 if none), and whose c is (-1: nobody's).
ccChar* PC_NetMemberCharOf(int peer)
{
    Member* m = by_peer(peer);
    return m && m->peer >= 0 && m->here ? char_of(*m) : 0;
}

int PC_NetMemberPeerOf(ccChar* c)
{
    for (int i = 0; c && g_init && i < kMembers; i++) {
        if (g_m[i].peer >= 0 && !g_m[i].npc && (ccChar*)char_of(g_m[i]) == c) {
            return g_m[i].peer;
        }
    }
    return -1;
}

// gamectrl.cpp: whether c is another player's party member (Kite has no orders to give them).
int PC_NetMemberIs(ccChar* c)
{
    for (int i = 0; c && g_init && i < kMembers; i++) {
        if ((g_m[i].peer >= 0 && char_of(g_m[i]) == (ccSpcChar*)c) || (g_m[i].peer == -2 && g_m[i].leaving == (ccSpcChar*)c)) {
            return 1;
        }
    }
    return 0;
}

// Whether c is a party member who isn't where Kite is (another room, or still loading): on the party
// list, but out of sight, so nothing used on them would reach them.
int PC_NetMemberAway(ccChar* c)
{
    for (int i = 0; c && g_init && i < kMembers; i++) {
        if (g_m[i].peer >= 0 && g_m[i].hidden && char_of(g_m[i]) == (ccSpcChar*)c) {
            return 1;
        }
    }
    return 0;
}

int PC_NetMemberPeer(int peer)
{
    for (int i = 0; g_init && i < kMembers; i++) {
        if (g_gone[i].peer == peer && g_gone[i].frames > 0) {
            return 1; // just left the party, and not yet out of the scene
        }
    }
    for (int i = 0; g_init && i < kMembers; i++) {
        if (g_m[i].peer == -2 && g_m[i].left_peer == peer && g_m[i].leaving) {
            return 1; // still warping out as a party member
        }
    }
    Member* m = by_peer(peer);
    return m && m->peer >= 0 && char_of(*m) ? 1 : 0;
}

// port/game/net_presence.cpp: Kite gates out of the party on his own: every other player's
// member leaves now, before the scene ends (as a member out of the party, the scene's end frees
// it), rather than in the next scene, which would make it again as the cast member.
void PC_NetMembersLeaveAll()
{
    for (int i = 0; g_init && i < kMembers; i++) {
        if (g_m[i].peer >= 0) {
            leave(g_m[i]);
        }
    }
}

// personal.cpp (ccAI::Brains), for each party member's AI: 1 when the member is another player's,
// steered here instead.
int PC_NetMemberControl(ccAI* ai)
{
    if (!g_init || !imoq_online_active()) {
        return 0;
    }
    ccSpcChar* bp = (ccSpcChar*)ai->bodyPtr;
    Member* m = 0;
    for (int i = 0; i < kMembers; i++) {
        if (g_m[i].peer >= 0 && char_of(g_m[i]) == bp) {
            m = &g_m[i];
        }
        if (g_m[i].peer == -2 && g_m[i].leaving == bp) { // warping out: nothing more to do
            bp->moveFlag = 0;
            return 1;
        }
    }
    if (!m) {
        return 0;
    }
    // Their HP is the player's, sent each frame. Not noDeathFlag: enemies don't pick a member that
    // can't die (enemy.cpp: selectTarget reads it as ccs2Flag); hits on them land on the player's
    // game instead (net_enemies.cpp: PC_NetAffect).
    bp->noDeathFlag = 0;
    if (m->r.has_state) {
        bp->HP = (short)m->r.state.hp;
        bp->SP = (short)m->r.state.sp;
        knocked_out(bp, m->r.state.hp <= 0);
    }
    if (!m->here) { // elsewhere (still loading, or behind): out of sight where it stands
        if (bp->actNum == 13) { // and its gate warp waits for the player (fellow.cpp: the effect comes 30 counts in)
            bp->actCnt = 0;
        }
        bp->dispSW = 0;
        bp->moveFlag = 0;
        // Nor its conditions' effects, which show without the body (common.cpp: DispConditionEffect);
        // the player's come back as they do (net_actions.cpp keeps them).
        // What their gear gives stays: it is worked out again each frame and this only runs on ticks,
        // so cleared it would come and go (a UI mod's icons blinked).
        const ccCondition had = bp->condition;
        memset(&bp->condition, 0, sizeof bp->condition);
        bp->condition.dead = had.dead;
        bp->condition.drainHP = had.drainHP;
        bp->condition.drainSP = had.drainSP;
        bp->condition.critical = had.critical;
        bp->condition.dying = had.dying;
        bp->condition.invincible = had.invincible;
        bp->condition.speedValue = 1.0f;
        if (bp->personality) {
            memset(&((ccSpcParam*)bp->personality)->temp, 0, sizeof(ccCharParamElement));
            memset(&((ccSpcParam*)bp->personality)->time, 0, sizeof(ccCharParamElement));
        }
        ccDeleteCmnd(bp); // nothing to target or bump into where it waits
        bp->bodyHit.HitDisable();
        if (!m->hidden) {
            ps2_log("[party] %s is out of sight (area %d, place %d; Kite in area %d)", m->name, m->r.state.area, m->r.state.zone, game->area);
        }
        m->hidden = true;
        return 1;
    }
    if (bp->condition.speedValue <= 0.0f) {
        bp->condition.speedValue = 1.0f; // never stopped by an empty condition (a speed change sets it)
    }
    bp->dispSW = 1;
    if (m->hidden) {
        ps2_log("[party] %s is in sight (area %d, place %d)", m->name, m->r.state.area, m->r.state.zone);
        m->hidden = false;
        if (bp->actNum != 13 && !bp->condition.dead) { // gating in, it becomes solid as it lands (fellow.cpp)
            bp->bodyHit.HitEnable();
        }
    }
    // In sight, it is a target, as the game keeps its party members (knocked out too: Resurrect
    // picks them), or the menus can't choose it (menu.cpp: TargetMenu's ccChangeCmndTarget gives
    // no target, and the item then has none). Out of sight it was taken out above; coming back
    // knocked out (a loading area sends HP 0), or landing from a gate warp in manual mode
    // (fellow.cpp lists it only otherwise), it wasn't put back.
    if (bp->actNum != 13 && !ccCheckTarget(bp)) {
        ccEntryCmnd(bp);
    }
    const imoq_avatar_state& s = m->r.state;
    float dx = s.pos[0] - bp->pos[0], dy = s.pos[1] - bp->pos[1];
    wrap_delta(&dx, &dy);
    float dist = sqrtf(dx * dx + dy * dy);
    if (m->placed_as == bp && dist > kSnap) {
        static int logged;
        if (logged++ < 20) {
            ps2_log("[party] %s fell %.0f behind (speed %.1f x%.2f, act %d): put there", m->name, dist, bp->speed, bp->condition.speedValue, bp->actNum);
        }
    }
    if (m->placed_as != bp || dist > kSnap) { // new (each scene makes the body again), or far behind
        for (int k = 0; k < 3; k++) {
            bp->pos[k] = s.pos[k];
        }
        bp->dirc[2] = s.dir[2];
        ccTransPosW2P(bp->posP, bp->pos);
        bp->moveFlag = 0;
        m->placed_as = bp;
        return 1;
    }
    if (dist > kNear) {
        sceVu0FVECTOR to = { bp->pos[0] + dx, bp->pos[1] + dy, s.pos[2], 1.0f }; // the player's copy nearest it
        bp->speedRate = 1.0f;
        ai->MoveP2P(bp->pos, to, s.act == 2 || dist > kRunFrom);
        if (bp->moveFlag) {
            bp->runFlag = s.act == 2 || dist > kRunFrom;
        }
    }
    else {
        bp->moveFlag = 0;
        bp->runFlag = 0;
        if (bp->CheckAction(2)) {
            bp->dirc[2] = s.dir[2];
        }
    }
    return 1;
}

namespace {
// The party panel's face of member m (party place) in the player's colours: its sprite (menu.cpp:
// SetMenuFace and the menu's set-up give it the cast member's face) uses a recoloured copy of
// that face's palette. Made again when the look changes and now and then (each scene loads the
// portraits again).
void face_colours(Member& m, int k, int frame)
{
    int place = ccPartyManager.CheckMemberID(m.id);
    ccSprite* f = place > 0 && ccMenu ? ccMenu->menuFace[place] : 0;
    if (!f) {
        return;
    }
    if (!m.face || frame % 30 == 0 || memcmp(m.face_look, m.r.look, sizeof m.face_look) != 0) {
        memcpy(m.face_look, m.r.look, sizeof m.face_look);
        m.face = PC_MemberFace(k, m.cast, m.face_look, &m.face_orig);
    }
    if (m.face && f->clutChunk == m.face_orig) {
        f->clutChunk = m.face;
    }
}
} // namespace

void PC_NetNpcsFrame();

namespace {
// A scene starts (evmng.cpp: MenuBan): the scene owns the party's bodies until it ends (their
// steering, PC_NetMemberControl, stops while it plays). The game's own members gate in beside Kite
// and follow him, so scenes take them to be there: a player's member that isn't (waiting for its
// player, hidden, or far behind them) is put beside Kite now, shown, standing. When the scene ends
// the steering takes it back to its player (or hides it again until they arrive).
void members_for_scene()
{
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    for (int i = 0; kite && i < kMembers; i++) {
        Member& m = g_m[i];
        ccSpcChar* c = m.peer >= 0 && !m.npc ? char_of(m) : 0;
        if (!c) {
            continue;
        }
        float dx = c->pos[0] - kite->pos[0], dy = c->pos[1] - kite->pos[1];
        float dist = sqrtf(dx * dx + dy * dy);
        if (!m.hidden && c->dispSW && dist <= kRunFrom) {
            continue;
        }
        int place = ccPartyManager.CheckMemberID(m.id);
        float side = place == 2 ? 40.0f : -40.0f; // the two places on either side, a step behind
        float a = kite->dirc[2];
        c->pos[0] = kite->pos[0] - 50.0f * cosf(a) - side * sinf(a); // facing (cos a, sin a), as the game's (effect2.cpp)
        c->pos[1] = kite->pos[1] - 50.0f * sinf(a) + side * cosf(a);
        c->pos[2] = kite->pos[2];
        c->dirc[2] = a;
        ccTransPosW2P(c->posP, c->pos);
        if (c->actNum == 13) { // waiting to gate in: already landed
            c->SetActNum(2);
            c->actNumOld = 2;
        }
        c->cloak = 1.0f;
        c->transparency = 1.0f;
        c->moveFlag = 0;
        c->dispSW = 1;
        ps2_log("[party] %s put beside Kite for the scene", m.name);
    }
}
} // namespace

// port/game/net_presence.cpp (PC_NetFrame), each frame: who is in the party as a member.
void PC_NetMembersFrame()
{
    static int frame;
    static bool scene_was;
    frame++;
    init();
    PC_NetNpcsFrame();
    int own = 0; // the game's own members take the party's places too: no player is invited over them
    for (int place = 1; place < 3; place++) {
        int id = ccPartyManager.memberID[place];
        own += ccPartyManager.memberChar[place] && id > 0 && !by_id(id) ? 1 : 0;
    }
    imoq_party_own(own);
    bool scene = eventMng && eventMng->puppetShow;
    if (scene && !scene_was) {
        members_for_scene();
    }
    scene_was = scene;
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    int mem[4];
    int k = imoq_party_members(mem, 4);

    for (int i = 0; i < kMembers; i++) {
        Gone& g = g_gone[i];
        if (g.peer >= 0) {
            bool still = false;
            for (int j = 0; j < n; j++) {
                still = still || (r[j].peer == g.peer && r[j].has_state && same_place(r[j].state));
            }
            if (!still || --g.frames <= 0) {
                g.peer = -1;
            }
        }
    }
    for (int i = 0; i < kMembers; i++) {
        Member& m = g_m[i];
        if (m.peer == -2 && ccSpcManager.CheckSpc(m.id) == -1) { // the id is free again
            free_alias(m.id);
            m.peer = -1;
            m.id = -1;
            m.leaving = 0;
            m.npc = false;
        }
        if (m.peer < 0 || m.npc) {
            continue; // NPC copies: PC_NetNpcsFrame
        }
        bool in = false;
        for (int j = 0; j < k; j++) {
            in = in || mem[j] == m.peer;
        }
        const imoq_remote* rp = 0;
        for (int j = 0; j < n; j++) {
            if (r[j].peer == m.peer) {
                rp = &r[j];
            }
        }
        if (!in || !rp || ccPartyManager.CheckMemberID(m.id) == -1) {
            if (free_to_change()) {
                leave(m);
            }
            continue;
        }
        m.r = *rp;
        fill(m);
        const float* sp = rp->state.pos;
        bool finite = sp[0] == sp[0] && sp[1] == sp[1] && sp[2] == sp[2]; // a NaN position is never taken
        m.here = rp->has_state && finite && same_place(rp->state);
        ccSpcChar* c = char_of(m);
        if (rp->has_info && rp->body != m.cast) {
            // Another body (F7): a member is made as its body's cast member, whose files load as it
            // joins (in town, as the game's own members join), so it joins again with the new one;
            // in a field it keeps the old body until then.
            if (game->area == 0 && free_to_change()) {
                ps2_log("[party] %s changed body: joining again", m.name);
                leave(m);
                continue;
            }
            if (!m.body_waits) {
                m.body_waits = true;
                ps2_log("[party] %s changed body: shown once in a town", m.name);
            }
        }
        if (!m.npc && rp->has_info && rp->body == m.cast) {
            char shared[32];
            if (!imoq_look_body(m.peer, m.cast, shared, sizeof shared)) {
                shared[0] = 0;
            }
            if (strcmp(shared, m.shared) != 0) {
                // Their shared look came in, changed or went: joins again with it, in town, as for a body.
                if (game->area == 0 && free_to_change()) {
                    ps2_log("[party] %s's shared look %s: joining again", m.name, shared[0] ? "came in" : "is the game's again");
                    leave(m);
                    continue;
                }
                if (!m.look_waits) {
                    m.look_waits = true;
                    ps2_log("[party] %s's shared look %s: shown once in a town", m.name, shared[0] ? "came in" : "is the game's again");
                }
            }
        }
        int weapon, job = pick_job(record_of(m.cast), *rp, &weapon);
        if (job != m.param.job) {
            // Another class: the old weapon's file is named by the old class (spc.cpp: DelWeaponCcs),
            // so the member is made again, in town, as the game's own members join.
            if (game->area == 0 && free_to_change()) {
                ps2_log("[party] %s changed class: joining again", m.name);
                leave(m);
            }
            continue;
        }
        if (c && weapon != m.param.equipment.weapon && c->weaponChangeSW == 0 && free_to_change()) {
            // Another weapon of the class: as the game changes a member's (menu.cpp: equipment).
            ccSpcManager.ChangeWeapon(c->SpcListNum, weapon);
            m.param.equipment.weapon = (short)weapon;
            m.rearm = true;
        }
        if (c && m.rearm && c->weaponChangeSW == 0 && c->ccsWeapon) { // in hand (fellow.cpp: Main)
            m.rearm = false;
            m.looks_as = 0;
        }
        face_colours(m, i, frame);
        if (c && c->clump && (c != m.looks_as || memcmp(m.look, rp->look, sizeof m.look) != 0)) {
            if (c != m.looks_as) { // a new body (each scene makes them again): its own colours
                memcpy(m.look, rp->look, sizeof m.look);
                PC_AvatarLook(kLookSlot + i, c->clump, imoq_look_own_colours(m.shared) ? -1 : m.cast, m.look); // (a mod's new body: its own colours)
                m.looks_as = c;
            }
            else {
                memcpy(m.look, rp->look, sizeof m.look);
                PC_AvatarRecolour(kLookSlot + i, m.look);
            }
        }
    }

    // Joining, one a frame.
    if (!free_to_join()) {
        return;
    }
    // In another player's party, its cast members are the leader's (their game runs them; copies
    // here: npc_copies). Kite's own, from before he joined, leave as the Party menu's Party Out has
    // them: else they stayed with him, on no one else's screen and in no one else's party.
    if (imoq_party_in() && !imoq_party_leading()) {
        for (int place = 1; place < 3; place++) {
            int id = ccPartyManager.memberID[place];
            if (ccPartyManager.memberChar[place] && id > 0 && !by_id(id)) {
                char line[96];
                snprintf(line, sizeof line, TR("members.left_your_party_in_another_players", "%s left your party: in another player's party, its leader's members come along."),
                    ccGetCharParam(id) && ccGetCharParam(id)->base.name ? ccGetCharParam(id)->base.name : TR("members.a_member", "A member"));
                imoq_party_notice(line);
                ps2_log("[party] Kite's own member %d leaves: Kite is in another player's party", id);
                ccPartyManager.DelMember(place);
                return; // (one a frame, as joining)
            }
        }
    }
    for (int j = 0; j < k; j++) {
        if (by_peer(mem[j])) {
            continue;
        }
        const imoq_remote* rp = 0;
        for (int q = 0; q < n; q++) {
            if (r[q].peer == mem[j] && r[q].has_info) {
                rp = &r[q];
            }
        }
        Member* slot = 0;
        for (int i = 0; i < kMembers && !slot; i++) {
            if (g_m[i].peer == -1) {
                slot = &g_m[i];
            }
        }
        if (rp && game->area != 0 && !(rp->has_state && same_place(rp->state))) {
            continue; // (outside town: once they're here, in their avatar's place)
        }
        if (rp && slot && join(*slot, *rp)) {
            return;
        }
    }
}

// ---- NPC party members ----

namespace {

#pragma pack(push, 1)
struct NpcInfo {         // one of the leader's NPC party members: their record
    uint8_t id;          // cast id
    int8_t job;
    int16_t weapon;
    int16_t level, maxhp, maxsp;
    uint8_t elm[32];     // ccSpcParam::elm
    int16_t equip[4];    // head, body, arm, leg
};
struct NpcState {        // ... where and how they are
    uint8_t id;
    imoq_avatar_state st; // as the players' (hp 0: knocked out)
};
#pragma pack(pop)

const int kNpcInfo = 3; // net_actions.cpp's party notes: reliable
const int kNpcState = 4; // unreliable, every other frame
const int kNpcSays = 6;  // a line the NPC said (reliable): cast id, then the text
const int kNpcs = 2;

// Leader: what was last sent.
NpcInfo g_sent_info[kNpcs];
int g_sent_n = -1;
int g_info_frames;
// Member: the leader's, as last heard.
NpcInfo g_info[kNpcs];
int g_info_n;
int g_info_from = -1;
NpcState g_state[kNpcs];
bool g_state_have[kNpcs];

const char* cast_name(int id)
{
    return saveData && id >= 0 && id < 18 && saveData->spcParam[id].base.name ? saveData->spcParam[id].base.name : "?";
}

// Leader: its NPC party members (party places held by a cast member no player is in as).
int leader_npcs(ccChar** chars, int* ids)
{
    int n = 0;
    for (int place = 1; place < 3 && n < kNpcs; place++) {
        ccChar* c = ccPartyManager.memberChar[place];
        int id = ccPartyManager.memberID[place];
        if (c && id > 0 && id < 18 && !by_id(id)) {
            chars[n] = c;
            ids[n] = id;
            n++;
        }
    }
    return n;
}

void send_npcs(int frame)
{
    ccChar* chars[kNpcs];
    int ids[kNpcs];
    int n = leader_npcs(chars, ids);
    NpcInfo info[kNpcs];
    memset(info, 0, sizeof info);
    for (int i = 0; i < n; i++) {
        ccSpcParam* p = ccGetCharParam(ids[i]);
        if (!p) {
            continue;
        }
        info[i].id = (uint8_t)ids[i];
        info[i].job = (int8_t)p->job;
        info[i].weapon = p->equipment.weapon;
        info[i].level = p->base.level;
        info[i].maxhp = p->maxHP;
        info[i].maxsp = p->maxSP;
        if (sizeof info[i].elm == sizeof p->elm) {
            memcpy(info[i].elm, &p->elm, sizeof info[i].elm);
        }
        info[i].equip[0] = p->equipment.head;
        info[i].equip[1] = p->equipment.body;
        info[i].equip[2] = p->equipment.arm;
        info[i].equip[3] = p->equipment.leg;
    }
    // Who they are: when it changes, and now and then (a newcomer hears it too).
    bool changed = n != g_sent_n || memcmp(info, g_sent_info, sizeof(NpcInfo) * n) != 0;
    if (changed || ++g_info_frames >= 120) {
        uint8_t buf[1 + sizeof info];
        buf[0] = (uint8_t)n;
        memcpy(buf + 1, info, sizeof(NpcInfo) * n);
        imoq_member_send(kNpcInfo, buf, 1 + (int)sizeof(NpcInfo) * n);
        memcpy(g_sent_info, info, sizeof info);
        g_sent_n = n;
        g_info_frames = 0;
        if (n && changed) {
            ps2_log("[party] leading %d NPC party member(s): %s%s%s", n, cast_name(ids[0]), n > 1 ? ", " : "", n > 1 ? cast_name(ids[1]) : "");
        }
    }
    // Where and how: 20 a second, not while the scene changes (net_presence.cpp: send_local).
    if (!n || !game || game->request[0] || !imoq_net_pace(IMOQ_PACE_MEMBERS)) {
        return;
    }
    uint8_t buf[1 + sizeof(NpcState) * kNpcs];
    buf[0] = (uint8_t)n;
    for (int i = 0; i < n; i++) {
        NpcState s;
        memset(&s, 0, sizeof s);
        s.id = (uint8_t)ids[i];
        PC_NetWhere(&s.st);
        ccSpcChar* c = (ccSpcChar*)chars[i];
        for (int k = 0; k < 3; k++) {
            s.st.pos[k] = c->pos[k];
            s.st.dir[k] = c->dirc[k];
        }
        s.st.act = c->moveFlag ? (c->runFlag ? 2 : 1) : 0;
        // Down only knocked out (fellow.cpp: dead 2, fading 3, a ghost 4); other values aren't.
        short dead = c->condition.dead;
        s.st.hp = dead == 2 || dead == 3 || dead == 4 ? 0 : (c->HP > 0 ? c->HP : 1);
        s.st.sp = c->SP;
        memcpy(buf + 1 + sizeof(NpcState) * i, &s, sizeof s);
    }
    imoq_member_send_fast(kNpcState, buf, 1 + (int)sizeof(NpcState) * n);
}

// Member: the leader's NPC id as a player's would be seen (imoq_remote), from what it sent.
bool npc_remote(int id, imoq_remote* r)
{
    for (int i = 0; i < g_info_n; i++) {
        const NpcInfo& in = g_info[i];
        if (in.id != id) {
            continue;
        }
        memset(r, 0, sizeof *r);
        r->peer = kNpcPeer + id;
        snprintf(r->name, sizeof r->name, "%s", cast_name(id));
        r->has_info = 1;
        r->body = id;
        r->job = in.job;
        r->weapon = in.weapon;
        r->level = in.level;
        r->maxhp = in.maxhp;
        r->maxsp = in.maxsp;
        if (sizeof r->elm == sizeof in.elm) {
            memcpy(r->elm, in.elm, sizeof r->elm);
        }
        for (int k = 0; k < 4; k++) {
            r->equip[k] = in.equip[k];
        }
        for (int k = 0; k < kNpcs; k++) {
            if (g_state_have[k] && g_state[k].id == id) {
                r->has_state = 1;
                r->state = g_state[k].st;
            }
        }
        return true;
    }
    return false;
}

// Member: keeps the copies as the leader's NPCs are; makes new ones.
void npc_copies()
{
    bool follow = imoq_party_in() && !imoq_party_leading() && g_info_from == imoq_party_leader();
    if (!follow) {
        g_info_n = 0;
    }
    for (int i = 0; i < kMembers; i++) {
        Member& m = g_m[i];
        if (!m.npc || m.peer < 0) {
            continue;
        }
        imoq_remote r;
        if (!npc_remote(m.cast, &r) || ccPartyManager.CheckMemberID(m.id) == -1) {
            if (free_to_change()) {
                leave(m);
            }
            continue;
        }
        m.r = r;
        fill(m);
        const float* sp = r.state.pos;
        bool finite = sp[0] == sp[0] && sp[1] == sp[1] && sp[2] == sp[2];
        m.here = r.has_state && finite && same_place(r.state);
    }
    if (!free_to_join()) {
        return;
    }
    for (int j = 0; j < g_info_n; j++) {
        int id = g_info[j].id;
        bool have = false;
        for (int i = 0; i < kMembers; i++) {
            have = have || (g_m[i].peer >= 0 && g_m[i].npc && g_m[i].cast == id);
        }
        if (have) {
            continue;
        }
        Member* slot = 0;
        for (int i = 0; i < kMembers && !slot; i++) {
            if (g_m[i].peer == -1) {
                slot = &g_m[i];
            }
        }
        imoq_remote r;
        if (!slot || !npc_remote(id, &r)) {
            continue;
        }
        if (game->area != 0 && !(r.has_state && same_place(r.state))) {
            continue; // (outside town: once they're here)
        }
        if (join(*slot, r, true)) {
            return;
        }
    }
}

} // namespace

// Each frame (PC_NetMembersFrame): leading, the party's NPCs out; following, their copies.
void PC_NetNpcsFrame()
{
    static int frame;
    frame++;
    if (imoq_online_active() && imoq_party_in() && imoq_party_leading() && game) {
        send_npcs(frame);
    }
    else {
        g_sent_n = -1;
    }
    npc_copies();
}

// net_actions.cpp: a note from peer about the leader's NPCs (kind kNpcInfo or kNpcState).
void PC_NetNpcNote(int peer, int kind, const void* data, int size)
{
    const uint8_t* d = (const uint8_t*)data;
    if (size < 1 || peer != imoq_party_leader()) {
        return;
    }
    int n = d[0] < kNpcs ? d[0] : kNpcs;
    if (kind == kNpcInfo && size >= 1 + (int)sizeof(NpcInfo) * n) {
        memcpy(g_info, d + 1, sizeof(NpcInfo) * n);
        g_info_n = n;
        g_info_from = peer;
    }
    else if (kind == kNpcState && size >= 1 + (int)sizeof(NpcState) * n) {
        for (int i = 0; i < kNpcs; i++) {
            g_state_have[i] = i < n;
            if (i < n) {
                memcpy(&g_state[i], d + 1 + sizeof(NpcState) * i, sizeof(NpcState));
            }
        }
    }
}

// net_actions.cpp, net_enemies.cpp: whether c is a copy of the leader's NPC (its cast id, else 0);
// the cast id of an NPC party member, the leader's own or a copy (0 if c is neither); the NPC
// party member with cast id here.
int PC_NetNpcCopy(ccChar* c)
{
    for (int i = 0; c && g_init && i < kMembers; i++) {
        if (g_m[i].peer >= 0 && g_m[i].npc && (ccChar*)char_of(g_m[i]) == c) {
            return g_m[i].cast;
        }
    }
    return 0;
}

int PC_NetNpcId(ccChar* c)
{
    int copy = PC_NetNpcCopy(c);
    if (copy) {
        return copy;
    }
    for (int place = 1; c && place < 3; place++) {
        int id = ccPartyManager.memberID[place];
        if (ccPartyManager.memberChar[place] == c && id > 0) {
            Member* m = g_init ? by_id(id) : 0;
            return !m || m->npc ? id : 0;
        }
    }
    return 0;
}

ccChar* PC_NetNpcChar(int id)
{
    for (int i = 0; g_init && i < kMembers; i++) { // a copy, under its own id or an alias
        if (g_m[i].peer >= 0 && g_m[i].npc && g_m[i].cast == id) {
            return char_of(g_m[i]);
        }
    }
    int place = id > 0 ? ccPartyManager.CheckMemberID(id) : -1;
    if (place <= 0) {
        return 0;
    }
    Member* m = g_init ? by_id(id) : 0;
    return !m || m->npc ? ccPartyManager.memberChar[place] : 0;
}

void PC_NetBubble(ccChar* c, const char* text); // port/game/net_presence.cpp

// personal.cpp (ccAI::ChatMessageSender): a party member says a line. The leader's own NPCs'
// go to the party, whose copies say them too (their AI is off, so they say nothing of their own).
void PC_NetNpcSays(ccChar* c, char* text)
{
    if (!c || !text || !*text || !imoq_online_active() || !imoq_party_in() || !imoq_party_leading() || PC_NetNpcCopy(c)) {
        return;
    }
    int id = PC_NetNpcId(c);
    if (!id) {
        return;
    }
    char buf[1 + 80];
    buf[0] = (char)id;
    int n = (int)strlen(text);
    n = n > 79 ? 79 : n;
    memcpy(buf + 1, text, n);
    buf[1 + n] = 0;
    imoq_member_send(kNpcSays, buf, 2 + n);
}

// net_actions.cpp: a line the leader's NPC said (kNpcSays), over its copy here.
void PC_NetNpcSaid(int peer, const void* data, int size)
{
    const char* d = (const char*)data;
    if (size < 2 || peer != imoq_party_leader()) {
        return;
    }
    ccChar* c = PC_NetNpcChar((unsigned char)d[0]);
    if (!c || !PC_NetNpcCopy(c) || !((ccSpcChar*)c)->dispSW) {
        return;
    }
    char text[81];
    int n = size - 1 < 80 ? size - 1 : 80;
    memcpy(text, d + 1, n);
    text[n] = 0;
    PC_NetBubble(c, text);
}

// net_actions.cpp: the leader's NPC party members (their chars and cast ids), for their conditions.
int PC_NetLeaderNpcs(ccChar** chars, int* ids)
{
    return g_init && imoq_party_in() && imoq_party_leading() ? leader_npcs(chars, ids) : 0;
}

// Whether id is the alias of a player with Kite's own body.
static bool kite_alias(int id)
{
    return id >= kAliasFirst && id < kAliasFirst + kAliases && g_alias_cast[id - kAliasFirst] && g_alias_kite[id - kAliasFirst];
}

// spc.cpp (ccSpcStart, ccAI): the cast member whose record and behaviour an id has (an alias's; any
// other id is its own).
int PC_RecordCastOf(int id)
{
    if (id >= kAliasFirst && id < kAliasFirst + kAliases && g_alias_cast[id - kAliasFirst]) {
        return g_alias_cast[id - kAliasFirst];
    }
    return id;
}

// The story (evmng.cpp, net_story.cpp): the cast member an id stands for. A player with Kite's own
// body stands for nobody: their id stays the alias, which no event names.
int PC_CastOf(int id)
{
    return kite_alias(id) ? id : PC_RecordCastOf(id);
}

// body.cpp (PC_FaceId): the cast member whose face an id shows, 0 Kite's.
int PC_FaceCastOf(int id)
{
    return kite_alias(id) ? 0 : PC_RecordCastOf(id);
}

// Whether c is the party member of a player with Kite's own body (its record is a stand-in's).
int PC_NetMemberKite(ccChar* c)
{
    for (int i = 0; c && g_init && i < kMembers; i++) {
        if (!g_m[i].npc && g_m[i].cast == 0 && ((g_m[i].peer >= 0 && char_of(g_m[i]) == (ccSpcChar*)c) || (g_m[i].peer == -2 && g_m[i].leaving == (ccSpcChar*)c))) {
            return 1;
        }
    }
    return 0;
}

// fellow.cpp (ccFellowStart): whether the body made for registry place listNum is Kite's own.
int PC_FellowKite(int listNum)
{
    return listNum >= 0 && listNum < std::ssize(ccSpcManager.registry) && kite_alias(ccSpcManager.registry[listNum].id);
}

// body.cpp: the number of the portrait a member's player shares for their body, or 0 (a cast member,
// a player's or the leader's, has the game's).
int PC_NetMemberPortrait(int id)
{
    Member* m = by_id(id);
    return m && !m->npc && m->peer >= 0 ? imoq_look_portrait(m->peer, m->cast, m->name) : 0;
}

// evmng.cpp (stand-ins): the party place of another player whose body is cast member code's, who
// counts as that cast member to the story when the game's own isn't in the party, or -1. (The
// leader's NPC copy under an alias, when the cast member's own id was taken here, counts the same.)
int PC_StandInPlace(int code)
{
    static int logged[18];
    for (int i = 1; i < 3; i++) {
        int id = ccPartyManager.GetMemberID(i);
        if (id >= 0 && PC_NetMemberSlot(i) && PC_CastOf(id) == code) {
            if (code >= 0 && code < 18 && !logged[code]) {
                logged[code] = 1;
                Member* m = by_id(id);
                ps2_log(m && m->npc ? "[party] the leader's NPC (a copy here) is cast member %d in an event"
                                    : "[party] a player stands in for cast member %d in an event",
                    code);
            }
            return i;
        }
    }
    return -1;
}

// fellowNN.cpp (each cast member's constructor): the record for the body in registry place listNum,
// cast member id's: its own id's (an alias's record is the member's here).
int PC_FellowRecordId(int listNum, int id)
{
    if (listNum < 0 || listNum >= std::ssize(ccSpcManager.registry)) {
        return id;
    }
    int reg = ccSpcManager.registry[listNum].id;
    return reg >= 0 && PC_RecordCastOf(reg) == id ? reg : id;
}
