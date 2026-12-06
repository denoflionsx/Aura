// A dedicated server's world (docs/server.md, milestone 3: the simulation core).
//
// A server (--server) runs the field its players are in, with nobody at its centre:
//
// - Where: the place (field, or dungeon floor and room) where most players are, from what they
//   report (their zone is the field's three keywords: A * 1000000 + B * 1000 + C). The server's
//   Kite goes there as a player would: the keywords' gate from a town, the dungeon's entrance,
//   its stairs and its rooms. A game process holds one field or one dungeon room (a room change
//   is a scene change), so a server serves one place at a time; when no player is in a field it
//   goes back to town.
// - Kite: the server's own, never shown. He stands where he arrived, is no enemy's target, has no
//   hit box and takes no hits. What wakes and opens (enemies, magic circles) is the nearest
//   player's business, not his (net_enemies.cpp: PC_NetNearestPlayer asks PC_ServerNearest).
// - Players: each one there is a proxy, a full party character (ccSpcChar, so player-type code
//   reads what it expects) with no body: their position and facing from the network, their own
//   record (level, base stats, armour, class and weapon, as their game reports them, worked out
//   by the game: ccChar::CalcReal), Kite's kind of hit box, and a place on the target list. The
//   field's enemies pick among them and hit them as they would party members. The proxies live
//   in this file's static storage (below 2 GiB, and through every scene change), made again for
//   each scene.
// - HP: the server keeps each player's. Its enemies' hits come off it here (and go to the player,
//   whose game shows them at once); every other change (a heal, a potion, regeneration, poison,
//   a trap, a revival) the player's game reports (kHpDelta); the server sends the player theirs
//   when it changes and every second (kHp), and their game takes it. At 0 the proxy is down: off
//   the target list until a change brings it back. A reported gain says what it was, and is
//   judged (judge): a heal at most their most HP, one a second and a half (a cast or a potion
//   takes that); a revival only while they are down; any other gain (regeneration) out of 5% of
//   their most HP each five seconds. What isn't taken their game is put back from by kHp.
// - Conditions: kept the same way (judge_cond). The server's enemies' condition skills set them on
//   the proxy here; the player's game reports Kite's (kCondUp) with what changed them (a cure, a
//   condition skill); the server takes a new ailment or lowered stat always, a gain (a buff,
//   regeneration, haste) only with a condition skill, an ailment or lowered stat gone only with a
//   cure or when it was about to run out; it sends theirs back (kCond), and their game takes it.
// - Instances (milestone 5): a hub (--instances N) runs no field itself: it starts game processes
//   (--instance), up to N, and assigns each a place players are in (online.cpp: hub_tick); an
//   instance goes where it was assigned, as above, and runs that place only.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/spcchar.h"
#include "source/player.h"
#include "source/gamectrl.h"
#include "source/entctrl.h"
#include "source/enemy.h"
#include "source/world_man.h"
#include "source/dungeon.h"
#include "source/menu.h"
#include "source/event.h"
#include "source/ccSaveData.h"
#include "source/spc.h"
#include "source/enetable.h"
#include "source/skillparam.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "math.h"
#include <new>
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int PC_ServerMode(void); // port/ps2/display_opts.cpp
extern ccCharHit* ccCharHitTop;     // libhit.cpp: the hit boxes in play
void PC_NetDropped(ccEntryParam* ep); // net_enemies.cpp: an item left here, in every player's game too
int PC_CondSize();                    // net_actions.cpp: condition notes
void PC_CondRead(ccChar* c, void* out);
unsigned long long PC_CondSig(const void* note);
void PC_CondPut(ccChar* c, const void* note, const char* who);
int PC_StoryStateTake(int story);     // net_story.cpp: a party's story into this save

int PC_StoryPlayersTargetable(); // net_story.cpp: the story would have Kite on the target list

namespace {

const int kProxies = IMOQ_MAX_REMOTES;

// A condition note (net_actions.cpp: ConditionNote, the same layout): ccCondition dead to speed, the
// speed's value, then ccSpcParam::temp and ::time (raised or lowered stats and their timers).
#pragma pack(push, 1)
struct Note {
    short cond[16];
    float speedValue;
    short temp[16];
    short time[16];
};
#pragma pack(pop)
// The conditions that are the player's loss (hold, dying, curse, sleep, confusion, charm, poison,
// paralysis) and gain (HP and SP drain, critical, invincible, SP and HP regeneration).
bool ailment(int k)
{
    return k == 1 || k == 5 || k == 8 || k == 9 || k == 10 || k == 11 || k == 13 || k == 14;
}

struct Proxy {
    int peer;            // -1: free
    ccSpcChar* c;        // in g_store
    ccSpcParam param;    // the player's record
    char name[32];
    int hits;            // logged so far
    ccEntryCtrl* scene;  // the scene it was set up in
    int hp;              // the player's HP: the server's word (docs/server.md, HP authority)
    int sent_hp;         // ... last sent to them, and when (frames)
    int sent_at;
    int heal_at;         // frame of the last heal taken (judge)
    float regen;         // what unexplained gains it may still take (judge)
    Note last;           // their conditions as they last reported them (judge_cond)
    unsigned long long cond_sent; // which conditions last sent to them, and when (frames)
    bool cond_known;     // their conditions as they came taken (judge_cond): none sent them before
    int cond_sent_at;
};
Proxy g_proxy[kProxies];
// Room for the proxies themselves, below 2 GiB (the executable's own memory) and never freed.
unsigned char g_store[kProxies][sizeof(ccSpcChar)] __attribute__((aligned(16)));
bool g_made[kProxies];

int g_frame;

// ---- Where the players are ----

struct Place {
    int area;  // 1 field, 2 dungeon
    int zone;
    int floor; // dungeons
    int block;
    int server; // the game's server the players are on (Î”, Î˜: it takes part in laying a field out)
    int story;  // an event area: whose story it follows (a party's own place: online.h), -1 shared
};

int g_story_here = -1; // the story the server entered its field with (an event area's: travel)

bool same(const Place& a, const Place& b)
{
    return a.area == b.area && a.zone == b.zone && a.story == b.story && (a.area != 2 || (a.floor == b.floor && a.block == b.block));
}

Place place_of(const imoq_avatar_state& s)
{
    Place p = { s.area, s.zone, s.floor, s.block, s.server, s.area == 1 || s.area == 2 ? s.story : -1 };
    return p;
}

// Where the server is now (area 0: a town).
Place here()
{
    Place p = { game->area, game->area ? (game->GetField() != 0 ? -game->GetField() : (int)(worldman->A * 1000000 + worldman->B * 1000 + worldman->C)) : 0,
        game->area == 2 ? game->floor : -1,
        game->area == 2 ? game->block : -1, game->GetServer(), game->area && game->GetField() != 0 ? g_story_here : -1 };
    return p;
}

// The field or dungeon room most players are in (area 0: none is in one). An instance: the one
// its hub assigned it; a hub: none (its instances run them).
Place wanted()
{
    int role = imoq_server_role();
    if (role != 0) {
        Place a = { 0, 0, -1, -1, 0, -1 };
        if (role == 2 && imoq_assigned(&a.area, &a.zone, &a.floor, &a.block, &a.server, &a.story)) {
            return a;
        }
        if (role == 2) { // let go: it stays where it is (players often come back near)
            return here();
        }
        Place none = { 0, 0, -1, -1, 0, -1 };
        return none;
    }
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    Place best = { 0, 0, -1, -1, 0, -1 };
    int best_n = 0;
    for (int i = 0; i < n; i++) {
        if (!r[i].has_state || (r[i].state.area != 1 && r[i].state.area != 2)) {
            continue;
        }
        Place p = place_of(r[i].state);
        int k = 0;
        for (int j = 0; j < n; j++) {
            k += r[j].has_state && same(place_of(r[j].state), p) ? 1 : 0;
        }
        if (k > best_n) {
            best = p;
            best_n = k;
        }
    }
    return best;
}

bool kite_free()
{
    return game && worldman && saveData && !game->request[0] && game->enableReset && !(eventMng && eventMng->puppetShow);
}

// How much of a change a player's game reported the server takes (see the top): losses always,
// gains by what they say they were.
int judge(Proxy& p, int amount, int kind, int most)
{
    if (amount <= 0) {
        return amount; // a loss (poison, a trap...): theirs to take
    }
    const char* why = 0;
    int took = 0;
    switch (kind) {
    case IMOQ_HP_HEAL:
        if (g_frame - p.heal_at < 45) {
            why = "a heal too soon after the last";
        }
        else {
            took = amount < most ? amount : most;
            p.heal_at = g_frame;
        }
        break;
    case IMOQ_HP_REVIVE:
        if (p.hp > 0) {
            why = "a revival while not down";
        }
        else {
            took = amount < most ? amount : most;
        }
        break;
    default: {
        took = amount < (int)p.regen ? amount : (int)p.regen;
        p.regen -= took;
        if (took < amount) {
            why = "more than regeneration gives";
        }
        break;
    }
    }
    static int logged;
    if (why && logged++ < 40) {
        ps2_log("[server] %s's HP gain of %d: %s; %d taken", p.name, amount, why, took);
    }
    return took;
}

// The conditions the server takes from a player's report n (see the top), put on their proxy.
void judge_cond(Proxy& p, const Note& n, int claims)
{
    if (!p.cond_known) {
        // Their conditions as they come (from another of the hub's instances, or the town), their own
        // word this once, as their HP is: the buffs and ailments they had keep (a speed charm used
        // before a loading zone lasted only until the new place's server said otherwise).
        PC_CondPut(p.c, &n, "as they came");
        p.last = n;
        p.cond_known = true;
        ps2_log("[server] %s's conditions as they came: %016llx", p.name, PC_CondSig(&n));
        return;
    }
    Note now, j;
    PC_CondRead(p.c, &now);
    j = now;
    bool cure = (claims & IMOQ_COND_CURE) != 0, skill = (claims & IMOQ_COND_SKILL) != 0;
    const char* refused = 0;
    for (int k = 1; k < 15; k++) {
        bool was = now.cond[k] != 0, is = n.cond[k] != 0;
        bool ran_out = p.last.cond[k] > 0 && p.last.cond[k] <= 60;
        if (is && (ailment(k) || skill || was)) {
            j.cond[k] = n.cond[k]; // a new ailment, a gain a skill gave, or one still on (its timer)
        }
        else if (is) {
            refused = "a gain no skill gave";
        }
        else if (was && (!ailment(k) || cure || ran_out)) {
            j.cond[k] = 0; // a gain gone, or an ailment cured or run out
        }
        else if (was) {
            refused = "an ailment gone without a cure";
        }
    }
    // Speed: slower is a loss, faster a gain (the same timer, cond 15, and its value).
    bool slow_was = now.cond[15] && now.speedValue < 1.0f, slow_is = n.cond[15] && n.speedValue < 1.0f;
    bool fast_was = now.cond[15] && now.speedValue > 1.0f, fast_is = n.cond[15] && n.speedValue > 1.0f;
    if (slow_is || (fast_is && (skill || fast_was))) {
        j.cond[15] = n.cond[15];
        j.speedValue = n.speedValue;
    }
    else if (fast_is) {
        refused = "haste no skill gave";
    }
    else if ((slow_was && (cure || (p.last.cond[15] > 0 && p.last.cond[15] <= 60))) || fast_was) {
        j.cond[15] = 0;
        j.speedValue = 1.0f;
    }
    else if (slow_was) {
        refused = "slowness gone without a cure";
    }
    // Raised and lowered stats (ccCharParamElement: temp with its timer).
    for (int k = 0; k < 16; k++) {
        bool was = now.time[k] && now.temp[k], is = n.time[k] && n.temp[k];
        if (is && (n.temp[k] < 0 || skill || (was && now.temp[k] > 0))) {
            j.temp[k] = n.temp[k];
            j.time[k] = n.time[k];
        }
        else if (is) {
            refused = "a raised stat no skill gave";
        }
        else if (was && (now.temp[k] > 0 || cure || (p.last.time[k] > 0 && p.last.time[k] <= 60))) {
            j.temp[k] = 0;
            j.time[k] = 0;
        }
        else if (was) {
            refused = "a lowered stat gone without a cure";
        }
    }
    static int logged;
    if (refused && logged++ < 40) {
        ps2_log("[server] %s's conditions: %s, not taken", p.name, refused);
    }
    p.last = n;
    PC_CondPut(p.c, &j, "a player's, as the server takes them");
}

// Whether room r is on floor f of d's layout (some cell of the floor's map is the room's).
bool room_on(DUNGEON* d, int f, int r)
{
    if (f < 0 || f >= d->maxFloor || r < 0 || r >= d->NoRoom()) {
        return false;
    }
    const imoq::Grid<MAP_INFO>& map = d->realmap[f];
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            if (map[x][y].here == r) {
                return true;
            }
        }
    }
    return false;
}

// One step towards place w (each step a scene change; the next frame of the new scene goes on).
void travel(const Place& w, const Place& h)
{
    static int logged_zone = -1;
    if (w.story >= 0 && h.area != 0) {
        PC_StoryStateTake(w.story); // the party's story as its leader has it now, before the next scene
    }
    if (w.area == 0) { // nobody in a field: back to town
        ps2_log("[server] no player in a field: back to town %d", game->town >= 0 ? game->town : 0);
        game->ChangeArea(0, game->town >= 0 ? game->town : 0);
        return;
    }
    if (h.area != 0 && h.zone == w.zone && h.story != w.story) { // another party's story there: in afresh
        ps2_log("[server] another party's story in this field: back to town first");
        game->ChangeArea(0, game->town >= 0 ? game->town : 0);
        return;
    }
    // An event area (zone: its number, negative): its keywords' gate, or (none: the story takes a
    // party there, through a special room's door) straight there, as that door does.
    int kz = w.zone;
    if (w.zone < 0) {
        int ev = -w.zone;
        EVENTAREA_INFO* info = worldman->GetEventAreaInfo(ev);
        WORDPARAM* wa = info && info->code == ev && info->wordA && *info->wordA ? worldman->GetWordParamFromEvCode(ev, 0) : 0;
        WORDPARAM* wb = wa ? worldman->GetWordParamFromEvCode(ev, 1) : 0;
        WORDPARAM* wc = wa ? worldman->GetWordParamFromEvCode(ev, 2) : 0;
        if (!wa || !wb || !wc) {
            if (h.zone != w.zone) {
                if (w.story >= 0 && !PC_StoryStateTake(w.story)) {
                    return; // (the party's story first)
                }
                if (h.area == 0 && game->GetServer() != w.server && w.server >= 0 && w.server < 5) {
                    ps2_log("[server] to the players' game server %d's town (was %d)", w.server, game->GetServer());
                    game->ChangeArea(0, w.server); // (its story checks which town it was reached from)
                    return;
                }
                ps2_log("[server] to event area %d: no gate goes there, straight in (as the story's door)", ev);
                g_story_here = w.story;
                game->ChangeArea(1, ev);
            }
            else if (w.area == 2 && h.area == 1) {
                goto into_dungeon;
            }
            return;
        }
        kz = wa->ID * 1000000 + wb->ID * 1000 + wc->ID;
    }
    if (h.area != 0 && h.zone != w.zone) { // another field: through a town (a gate leaves from one)
        ps2_log("[server] the players are in another field: back to town first");
        game->ChangeArea(0, game->town >= 0 ? game->town : 0);
        return;
    }
    if (h.area == 0) {
        int a = kz / 1000000, b = kz / 1000 % 1000, c = kz % 1000;
        if (logged_zone != w.zone) {
            ps2_log("[server] to the players' field: keywords %d %d %d", a, b, c);
            logged_zone = w.zone;
        }
        if (game->GetServer() != w.server && w.server >= 0 && w.server < 5) {
            // That server's town first (towns 0 to 4 are servers 0 to 4's): a field's story checks
            // which town it was reached from.
            ps2_log("[server] to the players' game server %d's town (was %d)", w.server, game->GetServer());
            game->ChangeArea(0, w.server);
            return;
        }
        if (w.story >= 0 && !PC_StoryStateTake(w.story)) { // an event area: the party's story first
            static int waited;
            if (waited++ % 30 == 0) {
                ps2_log("[server] waiting for party %d's story", w.story);
            }
            return;
        }
        g_story_here = w.story;
        ccSpcManager.DeleteNoPartyMember();
        saveData->SetGateRecord(game->GetServer(), kz);
        worldman->SetGenerateCode(a, b, c);
        return;
    }
    if (w.area == 1) { // the players are in the field, the server in its dungeon
        if (worldman->flag == 2) {
            ps2_log("[server] out to the field");
            worldman->GoField();
        }
        return;
    }
    if (h.area == 1) { // into the dungeon
    into_dungeon:
        EVENTAREA_INFO* info = game->GetField() ? worldman->GetEventAreaInfo(game->GetField()) : 0;
        if (worldman->flag != 1 || (info && info->model == 1)) {
            return; // (a special area's: not yet)
        }
        ps2_log("[server] into the dungeon");
        worldman->eventAreaNumber = game->GetField();
        worldman->position[0] = worldman->position[1] = worldman->position[2] = worldman->position[3] = 0.0f;
        game->ChangeArea(2, 0);
        return;
    }
    DUNGEON* d = worldman->dungeon[game->GetDungeon()];
    if (!d || worldman->flag != 2) {
        return;
    }
    if (w.floor != d->level && w.floor >= 0 && w.floor < d->maxFloor) { // the stairs (as DUNGEON::GotoNextRoom)
        // Straight into the players' room on that floor when it's known (one scene change, not the
        // stair room's and then theirs); otherwise the stair room the stairs lead to.
        bool down = w.floor > d->level;
        bool room = room_on(d, w.floor, w.block);
        int to = room ? w.block : down ? d->UpRoom[w.floor] : d->DownRoom[w.floor];
        ps2_log("[server] %s to floor %d, room %d", down ? "down" : "up", w.floor, to);
        worldman->specialRoom = -1;
        d->mapHideFlag = 1;
        SetMapStatus(3, ccMenu);
        d->ClearRoom();
        sceVu0CopyVector(worldman->position, room ? d->pos[w.floor][to] : d->startpos[w.floor][down ? 0 : 1]);
        d->SetRoom(w.floor, to);
        d->roomEnterFlag = 1;
        d->level = w.floor;
        game->ChangeScene(2, -2, -2, -2, w.floor, to);
        return;
    }
    if (w.block != game->GetBlock() && room_on(d, d->level, w.block)) { // the room itself
        ps2_log("[server] to room %d", w.block);
        worldman->specialRoom = -1;
        d->ClearRoom();
        sceVu0CopyVector(worldman->position, d->pos[d->level][w.block]);
        d->SetRoom(d->level, w.block);
        d->roomEnterFlag = 1;
        game->ChangeScene(2, -2, -2, -2, d->level, w.block);
    }
}

// Whether this server runs event areas: a hub's instance does (IMOQ_SERVER_EVENT_AREAS=0: not, the
// party's leader runs them as online), a server on its own doesn't (it can't keep parties' stories
// apart) unless IMOQ_SERVER_ANY_AREA=1 (testing).
int event_areas()
{
    static int on = -1;
    if (on < 0) {
        const char* off = getenv("IMOQ_SERVER_EVENT_AREAS");
        const char* any = getenv("IMOQ_SERVER_ANY_AREA");
        on = imoq_server_role() == 2 ? !(off && *off == '0') : any && *any && *any != '0';
    }
    return on;
}

// ---- Proxies ----

Proxy* proxy_of(ccChar* c)
{
    for (int i = 0; c && i < kProxies; i++) {
        if (g_proxy[i].peer >= 0 && (ccChar*)g_proxy[i].c == c) {
            return &g_proxy[i];
        }
    }
    return 0;
}

// The player's record over their body's cast member's (as their party member is made:
// net_members.cpp, fill and pick_job).
void record(Proxy& p, const imoq_remote& r)
{
    int cast = r.body > 0 && r.body < 18 ? r.body : 0;
    p.param = saveData->spcParam[cast];
    snprintf(p.name, sizeof p.name, "%s", r.name);
    p.param.base.name = p.name;
    if (r.level > 0) {
        p.param.base.level = (short)r.level;
    }
    if (r.maxhp > 0) {
        p.param.maxHP = (short)r.maxhp;
    }
    if (r.maxsp > 0) {
        p.param.maxSP = (short)r.maxsp;
    }
    bool stats = false;
    for (int i = 0; i < (int)sizeof r.elm && !stats; i++) {
        stats = r.elm[i] != 0;
    }
    if (stats && sizeof p.param.elm == sizeof r.elm) {
        memcpy(&p.param.elm, r.elm, sizeof p.param.elm);
        p.param.equipment.head = r.equip[0];
        p.param.equipment.body = r.equip[1];
        p.param.equipment.arm = r.equip[2];
        p.param.equipment.leg = r.equip[3];
    }
    if (r.job >= 0 && r.job <= 5) {
        p.param.job = (short)r.job;
        p.param.equipment.weapon = (short)(r.weapon >= 0 ? r.weapon : 0);
    }
}

// Whether hit box h is in the game's list of them (libhit.cpp): a scene or room change starts the
// list afresh, whatever the box's own hitSW says.
bool listed(ccCharHit* h)
{
    for (ccCharHit* q = ccCharHitTop; q; q = q->next) {
        if (q == h) {
            return true;
        }
    }
    return false;
}

// On the target list with a hit box (a new scene or room starts both lists empty).
void enter(Proxy& p)
{
    ccSpcChar* c = p.c;
    ccSpcChar* kite = (ccSpcChar*)ccPartyManager.GetMemberChar(0);
    if (!listed(&c->bodyHit)) {
        p.scene = g_entCtrl;
        c->bodyHit.hitSW = 0; // not in this list, whatever it says
        if (kite) {
            c->bodyHit.mask = kite->bodyHit.mask;
            c->bodyHit.mask2 = kite->bodyHit.mask2;
            c->bodyHit.type = kite->bodyHit.type;
            c->bodyHit.radius = kite->bodyHit.radius;
            c->bodyHit.height = kite->bodyHit.height;
            c->bodyHit.attlibute = kite->bodyHit.attlibute;
            for (int k = 0; k < 4; k++) {
                c->bodyHit.offset[k] = kite->bodyHit.offset[k];
            }
        }
        c->bodyHit.HitEnable();
    }
    // The players' proxies are on the target list when the story would have Kite on it: an event
    // holding the scene takes the party off (MenuBan, until MenuClr or its own 0x42), so no enemy
    // goes for them then (the tutorial's waits for its fight lesson). net_story.cpp.
    if (!PC_StoryPlayersTargetable()) {
        if (ccCheckTarget(c)) {
            ccDeleteCmnd(c);
        }
    }
    else if (!ccCheckTarget(c)) {
        ccEntryCmnd(c);
    }
}

void leave(Proxy& p)
{
    if (ccCheckTarget(p.c)) {
        ccDeleteCmnd(p.c);
    }
    if (listed(&p.c->bodyHit)) {
        p.c->bodyHit.HitDisable();
    }
    p.c->bodyHit.hitSW = 0;
    p.c->condition.dead = 1; // whoever still points at it sees it gone
    ps2_log("[server] %s's proxy goes", p.name);
    p.peer = -1;
}

void make(int i, const imoq_remote& r)
{
    Proxy& p = g_proxy[i];
    if (!g_made[i]) {
        ::new (static_cast<void*>(g_store[i])) ccSpcChar();
        g_made[i] = true;
    }
    p.c = reinterpret_cast<ccSpcChar*>(g_store[i]);
    p.peer = r.peer;
    p.hits = 0;
    p.scene = 0;
    record(p, r);
    ccSpcChar* c = p.c;
    c->base = &p.param.base;
    c->personality = &p.param;
    c->ClearCondition();
    c->condition.dead = 0;
    c->clump = 0;
    c->anm = 0;
    // A party character's hits do nothing unless it is in a party (enemy.cpp: affectEnemy, against
    // members who have left): a proxy is as a member, though in no party here.
    c->partyFlag = 1;
    c->CalcReal(1);
    // Their HP as they come: their own word, this once (milestone 4: then the server's).
    p.hp = r.state.hp > 0 && r.state.hp <= c->maxHP ? r.state.hp : r.state.hp > 0 ? c->maxHP : 0;
    p.sent_hp = -1;
    p.sent_at = 0;
    p.heal_at = -1000;
    p.regen = 0.0f;
    memset(&p.last, 0, sizeof p.last);
    p.cond_sent = ~0ull;
    p.cond_sent_at = 0;
    p.cond_known = false;
    c->HP = (short)p.hp;
    c->SP = c->maxSP;
    ps2_log("[server] %s is here: a proxy (level %d, class %d, HP %d)", p.name, p.param.base.level, p.param.job, c->maxHP);
}

void proxies()
{
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    Place h = here();
    bool there[kProxies] = {};
    for (int j = 0; j < n; j++) {
        if (!r[j].has_state || !r[j].has_info || !same(place_of(r[j].state), h)) {
            static int logged;
            if (r[j].has_state && (r[j].state.area == 1 || r[j].state.area == 2) && logged++ % 600 == 0) {
                Place q = place_of(r[j].state);
                ps2_log("[server] %s is elsewhere: area %d zone %d floor %d room %d story %d (here: %d %d %d %d %d)", r[j].name, q.area, q.zone, q.floor,
                    q.block, q.story, h.area, h.zone, h.floor, h.block, h.story);
            }
            continue;
        }
        int at = -1;
        for (int i = 0; i < kProxies; i++) {
            at = at < 0 && g_proxy[i].peer == r[j].peer ? i : at;
        }
        for (int i = 0; i < kProxies && at < 0; i++) {
            if (g_proxy[i].peer < 0) {
                make(i, r[j]);
                at = i;
            }
        }
        if (at < 0) {
            continue;
        }
        there[at] = true;
        Proxy& p = g_proxy[at];
        ccSpcChar* c = p.c;
        const float* s = r[j].state.pos;
        if (s[0] == s[0] && s[1] == s[1] && s[2] == s[2]) { // a NaN position is never taken
            for (int k = 0; k < 3; k++) {
                c->pos[k] = s[k];
                c->bodyHit.pos[k] = s[k];
            }
            ccTransPosW2P(c->posP, c->pos);
        }
        c->dirc[2] = r[j].state.dir[2];
        c->CalcReal(0); // stats from the record and gear, and the conditions' timers
        p.hp = p.hp > c->maxHP ? c->maxHP : p.hp;
        c->HP = (short)p.hp;
        if (p.hp > 0) {
            c->condition.dead = 0;
            enter(p);
        }
        else { // down: nobody's target
            c->condition.dead = 1;
            if (ccCheckTarget(c)) {
                ccDeleteCmnd(c);
            }
        }
        if (p.hp != p.sent_hp || g_frame - p.sent_at >= 30) {
            imoq_hp_send(p.peer, p.hp, c->maxHP);
            p.sent_hp = p.hp;
            p.sent_at = g_frame;
        }
        Note note; // their conditions as the server keeps them
        PC_CondRead(c, &note);
        unsigned long long sig = PC_CondSig(&note);
        if (PC_CondSize() == (int)sizeof note && p.cond_known && (sig != p.cond_sent || g_frame - p.cond_sent_at >= 30)) { // (none before theirs came: judge_cond)
            imoq_cond_send(p.peer, &note, sizeof note);
            p.cond_sent = sig;
            p.cond_sent_at = g_frame;
        }
    }
    for (int i = 0; i < kProxies; i++) {
        if (g_proxy[i].peer >= 0 && !there[i]) {
            leave(g_proxy[i]);
        }
    }
}

// The server's own Kite: no target, no hit box, unhurt.
// An instance in a story boss's fight (milestone 6d): the boss's attacks on the party (its members,
// not the target list) reach its Kite, who stands in for the party's leader (stand_in_for_leader),
// and a hit on him is the leader's (PC_ServerHit). Their proxy, while they're up.
Proxy* boss_stand_in()
{
    if (imoq_server_role() != 2 || g_story_here < 0 || !eventMng || !eventMng->bossTscb || eventMng->bossTscb->param[0]) {
        return 0;
    }
    for (int i = 0; i < kProxies; i++) {
        if (g_proxy[i].peer == g_story_here && g_proxy[i].hp > 0) {
            return &g_proxy[i];
        }
    }
    return 0;
}

void hide_kite()
{
    ccSpcChar* kite = (ccSpcChar*)ccPartyManager.GetMemberChar(0);
    if (!kite) {
        return;
    }
    if (boss_stand_in() && (game->area == 1 || game->area == 2)) { // a target, for the boss
        if (!ccCheckTarget(kite)) {
            ccEntryCmnd(kite);
        }
        if (!listed(&kite->bodyHit)) {
            kite->bodyHit.HitEnable();
        }
        kite->condition.dead = 0;
        kite->HP = kite->maxHP;
        return;
    }
    if (ccCheckTarget(kite)) {
        ccDeleteCmnd(kite);
    }
    if (listed(&kite->bodyHit)) {
        kite->bodyHit.HitDisable();
    }
    kite->HP = kite->maxHP;
}

// An instance running a party's event area (milestone 6b): its Kite stands where the party's leader
// is, so the story's checks of where Kite is (an event's marker: ccEvent::CheckOpen) see the
// leader there. (What the leader does reaches it too: net_story.cpp, PC_StoryOperateApply.)
void stand_in_for_leader(const Place& h)
{
    ccSpcChar* kite = (ccSpcChar*)ccPartyManager.GetMemberChar(0);
    if (!kite || h.story < 0 || imoq_server_role() != 2) {
        return;
    }
    for (int i = 0; i < kProxies; i++) {
        Proxy& p = g_proxy[i];
        if (p.peer == h.story && p.hp > 0) {
            sceVu0CopyVector(kite->pos, p.c->pos);
            ccTransPosW2P(kite->posP, kite->pos);
            sceVu0CopyVector(kite->dirc, p.c->dirc);
            static int logged = -1;
            if (logged != p.peer) {
                logged = p.peer;
                ps2_log("[server] Kite stands in for %s, the party's leader, at %.0f %.0f %.0f", p.name, kite->pos[0], kite->pos[1], kite->pos[2]);
            }
            return;
        }
    }
}

// What the server sees, every few seconds while players are here.
void report()
{
    int n = 0;
    for (int i = 0; i < kProxies; i++) {
        n += g_proxy[i].peer >= 0 ? 1 : 0;
    }
    if (!n || !g_entCtrl) {
        return;
    }
    char line[400];
    int len = snprintf(line, sizeof line, "[server] %d player(s) here; enemies:", n);
    ccEntryObj* obj = g_entCtrl->enHead;
    int shown = 0;
    for (int i = 0; i < g_entCtrl->enNum && obj && len < 340; i++, obj = obj->next) {
        ccEnemy* e = (ccEnemy*)obj;
        if (e->condition.dead || obj->plDist > 3000.0f) {
            continue; // the ones near a player
        }
        Proxy* t = e->targetFlag ? proxy_of(e->targetPtr) : 0;
        len += snprintf(line + len, sizeof line - len, " %s(hp %d)%s%s", e->base && e->base->name ? e->base->name : "?", e->HP, t ? "->" : "",
            t ? t->name : "");
        shown++;
    }
    if (!shown) {
        len += snprintf(line + len, sizeof line - len, " none near");
    }
    // The magic circles here, by their distance from the nearest player (hundreds; open ones *).
    len += snprintf(line + len, sizeof line - len, "; circles:");
    obj = g_entCtrl->mcHead;
    for (int i = 0; i < g_entCtrl->mcNum && obj && len < 390; i++, obj = obj->next) {
        len += snprintf(line + len, sizeof line - len, " %d", (int)(obj->plDist / 100.0f));
    }
    static char last[400];
    if (strcmp(line, last) != 0) { // only when it changes
        strcpy(last, line);
        ps2_log("%s", line);
    }
}

// IMOQ_SERVER_TEST_SPAWN=N (testing): five seconds after players come to a place, N enemies of the
// field's loaded kinds are made beside the first of them (a circle's contents are random).
void test_spawn()
{
    static int want = -1;
    static ccEntryCtrl* done;
    static int here_frames;
    if (want < 0) {
        const char* e = getenv("IMOQ_SERVER_TEST_SPAWN");
        want = e && *e ? atoi(e) : 0;
    }
    Proxy* first = 0;
    for (int i = 0; i < kProxies && !first; i++) {
        first = g_proxy[i].peer >= 0 ? &g_proxy[i] : 0;
    }
    if (!want || !first || done == g_entCtrl) {
        here_frames = 0;
        return;
    }
    if (++here_frames < 150) {
        return;
    }
    done = g_entCtrl;
    int kinds[4], nk = 0;
    for (int i = 0; i < 0x12F && nk < 4; i++) {
        if (enemyTbl[i].entry.func && enemyTbl[i].entry.ccsc) {
            kinds[nk++] = i;
        }
    }
    for (int k = 0; k < want && nk; k++) {
        ccEntryParam ep;
        ep.type = 0;
        ep.id = kinds[k % nk];
        ep.area = g_entCtrl->area;
        ep.areaNum = g_entCtrl->areaNum;
        ep.floor = g_entCtrl->floor;
        ep.block = g_entCtrl->block;
        ep.entRoot = 2;
        ep.land = 1;
        ep.pos[0] = first->c->pos[0] + 250.0f + 120.0f * k;
        ep.pos[1] = first->c->pos[1] + 150.0f;
        ep.pos[2] = first->c->pos[2];
        ep.pos[3] = 1.0f;
        ep.param[0] = ep.param[1] = ep.param[2] = -1;
        ccEntryObj* e = g_entCtrl->entryEnemy(&ep);
        ps2_log("[server] test: made %s next to %s", e && e->base && e->base->name ? e->base->name : "nothing", first->name);
    }
    // IMOQ_SERVER_TEST_POISON=1: every player here poisoned (the server's own change to them).
    const char* poison = getenv("IMOQ_SERVER_TEST_POISON");
    if (poison && *poison && *poison != '0') {
        for (int i = 0; i < kProxies; i++) {
            if (g_proxy[i].peer >= 0) {
                g_proxy[i].c->condition.poison = 1800;
                ps2_log("[server] test: %s poisoned", g_proxy[i].name);
            }
        }
    }
    // IMOQ_SERVER_TEST_BOX=1: a treasure box beside them too, left as a circle leaves one
    // (entctrl.cpp: entryCircleObject), and in every player's game (PC_NetDropped).
    const char* box = getenv("IMOQ_SERVER_TEST_BOX");
    if (box && *box && *box != '0') {
        ccEntryParam ep;
        ep.type = 1;
        ep.id = 0;
        ep.area = g_entCtrl->area;
        ep.areaNum = g_entCtrl->areaNum;
        ep.floor = g_entCtrl->floor;
        ep.block = g_entCtrl->block;
        ep.entRoot = 2;
        ep.land = -1;
        ep.pos[0] = first->c->pos[0] + 150.0f;
        ep.pos[1] = first->c->pos[1] - 150.0f;
        ep.pos[2] = first->c->pos[2];
        ep.pos[3] = 1.0f;
        ep.param[0] = ep.param[1] = ep.param[2] = ep.param[3] = -1;
        ccEntryObj* b = g_entCtrl->entryObject(&ep);
        PC_NetDropped(&ep);
        ps2_log("[server] test: left a box next to %s: %s", first->name, b ? "ok" : "failed");
    }
}

} // namespace

// net_enemies.cpp (PC_NetNearestPlayer): on a server, an object's distance from the nearest
// player (its Kite isn't one).
float PC_ServerNearest(float* pos)
{
    float best = 1e9f;
    for (int i = 0; i < kProxies; i++) {
        if (g_proxy[i].peer < 0) {
            continue;
        }
        float dx = g_proxy[i].c->pos[0] - pos[0], dy = g_proxy[i].c->pos[1] - pos[1];
        if (game && worldman && game->area != 0) { // a field wraps at its edges (player.cpp: W2MPos)
            float w = worldman->maxx - worldman->minx, h = worldman->maxy - worldman->miny;
            dx = w > 0.0f && dx > w / 2.0f ? dx - w : w > 0.0f && dx < -w / 2.0f ? dx + w : dx;
            dy = h > 0.0f && dy > h / 2.0f ? dy - h : h > 0.0f && dy < -h / 2.0f ? dy + h : dy;
        }
        float d = sqrtf(dx * dx + dy * dy + (g_proxy[i].c->pos[2] - pos[2]) * (g_proxy[i].c->pos[2] - pos[2]));
        best = d < best ? d : best;
    }
    return best;
}

// net_enemies.cpp (PC_NetAffect): on a server, whose hit target is: a player's proxy (their peer,
// and the hit is logged), the server's Kite (-2: it takes none), or neither (-1: it lands).
int PC_ServerHit(ccChar* target, ccChar* by, int t, int p0)
{
    Proxy* p = 0;
    if (target == ccPartyManager.GetMemberChar(0)) {
        p = boss_stand_in(); // (in a story boss's fight he is the party's leader)
        if (!p) {
            return -2;
        }
    }
    p = p ? p : proxy_of(target);
    if (!p) {
        return -1;
    }
    if ((t == 1 || t == 3) && p0 > 0 && p->hp > 0) {
        p->hp = p->hp > p0 ? p->hp - p0 : 0;
        if (!p->hp) {
            ps2_log("[server] %s is down", p->name);
        }
    }
    if (++p->hits <= 20 || p->hits % 50 == 0) {
        ps2_log("[server] %s hit by %s: type %d, %d (hit %d)", p->name, by && by->base && by->base->name ? by->base->name : "?", t, p0, p->hits);
    }
    return p->peer;
}

// net_enemies.cpp (take_affects): the most a player's hit (type 1 or 3, damage p0, skill) on enemy
// e can do by their record, as the game works damage out (common.cpp: CalcBattleDamage, its
// physical and magic formulas with the hit landing in full), doubled for elements: a hit above it
// is cut to it. Worked out here rather than by CalcBattleDamage, which also wears the enemy's
// protection down.
int PC_ServerHitCap(int peer, ccChar* e, int skill)
{
    ccSpcChar* c = 0;
    for (int i = 0; i < kProxies && !c; i++) {
        c = g_proxy[i].peer == peer ? g_proxy[i].c : 0;
    }
    if (!c || !e || !(e->base->type & 0xE0)) {
        return 0x7FFF; // no record to judge by
    }
    const ccBattleAbility& a = ((ccSpcParam*)c->personality)->real.battleAbility;
    const ccBattleAbility& d = (e->base->type & 0x60) ? EnemyParamOf(e)->real.battleAbility : BossParamOf(e)->real.battleAbility;
    ccSkillParam* sk = ccGetSkillParam(skill >= 0 && skill < 304 ? skill : 1);
    int most = 0;
    if (sk->type & 1) {
        int d0 = a.pAtk + sk->atk > 0 ? a.pAtk + sk->atk : 1, d1 = d.pDef > 0 ? d.pDef : 1;
        most = d0 * d0 / (d1 * 2);
    }
    if (sk->type & 2) {
        int d0 = a.mAtk + sk->atk > 0 ? a.mAtk + sk->atk : 1, d1 = d.mDef > 0 ? d.mDef : 1;
        int m = d0 * d0 / (d1 * 2);
        most = m > most ? m : most;
    }
    return most * 2 + 10;
}

// net_enemies.cpp (take_affects): player peer's proxy here, which their hits are credited to.
ccChar* PC_ServerProxyOf(int peer)
{
    for (int i = 0; i < kProxies; i++) {
        if (g_proxy[i].peer == peer) {
            return g_proxy[i].c;
        }
    }
    return ccPartyManager.GetMemberChar(0);
}

int PC_StoryStepPending(); // net_story.cpp

// net_presence.cpp (PC_NetFrame), each frame on a server.
void PC_ServerWorldFrame()
{
    if (!game || !worldman || !saveData) {
        return;
    }
    static bool ready;
    if (!ready) { // every proxy place free (static storage starts at peer 0)
        ready = true;
        for (int i = 0; i < kProxies; i++) {
            g_proxy[i].peer = -1;
        }
    }
    g_frame++;
    hide_kite();
    // Nobody answers a server's menus (a boss's own Data Drain opens one, boss01.cpp, and waits for
    // it to close): any open for two seconds closes.
    // A tutorial lesson's menu waits for the party's leader instead (net_story.cpp: PC_StoryStepWait).
    static int menu_frames;
    menu_frames = ccMenu && ccMenu->CheckMenuType() != -1 && !PC_StoryStepPending() ? menu_frames + 1 : 0;
    if (menu_frames > 120) {
        ps2_log("[server] menu %d open with nobody to answer it: closed", ccMenu->CheckMenuType());
        ccMenu->CloseMenu();
        menu_frames = 0;
    }
    Place w = wanted(), h = here();
    if (kite_free() && !game->inBattle && (w.area != h.area || (w.area != 0 && !same(w, h)))) {
        static int last;
        // A step (each a scene change) at most every two seconds; an instance's players wait for
        // it, so it goes as soon as it can.
        if (g_frame - last > (imoq_server_role() == 2 ? 10 : 60)) {
            last = g_frame;
            travel(w, h);
        }
    }
    bool field = game->area == 1 || game->area == 2;
    int peer, amount, kind;
    while (imoq_hp_delta_take(&peer, &amount, &kind)) { // what the players' games changed themselves
        for (int i = 0; i < kProxies; i++) {
            Proxy& p = g_proxy[i];
            if (p.peer == peer) {
                int was = p.hp, most = p.c->maxHP > 0 ? p.c->maxHP : 9999;
                int took = judge(p, amount, kind, most);
                p.hp = p.hp + took < 0 ? 0 : p.hp + took > most ? most : p.hp + took;
                if ((was > 0) != (p.hp > 0)) {
                    ps2_log("[server] %s is %s", p.name, p.hp > 0 ? "up again" : "down");
                }
            }
        }
    }
    static Note reported;
    int claims;
    if (PC_CondSize() == (int)sizeof(Note)) {
        while (imoq_cond_up_take(&peer, &claims, &reported, sizeof reported)) { // the players' conditions
            for (int i = 0; i < kProxies; i++) {
                if (g_proxy[i].peer == peer && g_proxy[i].hp > 0) {
                    judge_cond(g_proxy[i], reported, claims);
                }
            }
        }
    }
    for (int i = 0; i < kProxies; i++) { // regeneration's allowance: 5% of their most each five seconds
        Proxy& p = g_proxy[i];
        if (p.peer >= 0 && p.c->maxHP > 0) {
            float cap = p.c->maxHP * 0.05f;
            p.regen = p.regen + cap / 150.0f < cap ? p.regen + cap / 150.0f : cap;
        }
    }
    if (field) {
        proxies();
        stand_in_for_leader(h);
        test_spawn();
        if (g_frame % 120 == 0) {
            report();
        }
    }
    else {
        for (int i = 0; i < kProxies; i++) {
            if (g_proxy[i].peer >= 0) {
                g_proxy[i].peer = -1; // their scene went
            }
        }
    }
    // Where it runs a field, for the players there (online.cpp: kServe): they show its enemies and
    // send it their hits. An event area too on a hub's instance (each party's own, its story run
    // here: milestone 6); a server on its own leaves them to the party's leader.
    int any = event_areas();
    int peers[kProxies], n = 0;
    for (int i = 0; i < kProxies; i++) {
        if (g_proxy[i].peer >= 0) {
            peers[n++] = g_proxy[i].peer;
        }
    }
    // An instance runs only the place it was given (not the rooms it passes on its way there, which
    // others may run).
    // An instance announces its place before its players come (their games wait for it, loading).
    bool instance = imoq_server_role() == 2;
    Place a;
    bool mine = !instance || (imoq_assigned(&a.area, &a.zone, &a.floor, &a.block, &a.server, &a.story) && same(a, h));
    bool run = field && mine && !game->request[0] && (game->GetField() == 0 || any) && (n > 0 || instance);
    imoq_serve_place(run ? 1 : 0, h.area, h.zone, h.floor, h.block, h.story, peers, n);
}

// ---- Server scripting (docs/server-scripting.md, milestone 5): an instance's scripts ----

// The player whose proxy c is (-1: none).
extern "C" int PC_ServerPeerOf(void* c)
{
    Proxy* p = proxy_of((ccChar*)c);
    return p ? p->peer : -1;
}

// Whether the instance is at the place it runs (its field or room loaded).
static bool scripts_here()
{
    if (!game || !worldman || !g_entCtrl || imoq_server_role() != 2 || (game->area != 1 && game->area != 2) || game->request[0]) {
        return false;
    }
    Place a, h = here();
    return imoq_assigned(&a.area, &a.zone, &a.floor, &a.block, &a.server, &a.story) && same(a, h);
}

// Enemy kinds this place has loaded (an enemyTbl index each: only those can be made, here and in
// the players' games), into kinds; their count.
extern "C" int PC_ServerEnemyKinds(int* kinds, int max)
{
    int n = 0;
    if (!scripts_here()) {
        return 0;
    }
    for (int i = 0; i < 0x12F && n < max; i++) {
        if (enemyTbl[i].entry.func && enemyTbl[i].entry.ccsc) {
            kinds[n++] = i;
        }
    }
    return n;
}

// A script's enemy: one of a loaded kind at pos (set on the ground), as IMOQ_SERVER_TEST_SPAWN
// makes them; players' games mirror it like the field's own. 1 made, 0 not here, -1 not loaded.
extern "C" int PC_ServerSpawnEnemy(int kind, const float* pos)
{
    if (!scripts_here()) {
        return 0;
    }
    if (kind < 0 || kind >= 0x12F || !enemyTbl[kind].entry.func || !enemyTbl[kind].entry.ccsc) {
        return -1;
    }
    ccEntryParam ep;
    ep.type = 0;
    ep.id = kind;
    ep.area = g_entCtrl->area;
    ep.areaNum = g_entCtrl->areaNum;
    ep.floor = g_entCtrl->floor;
    ep.block = g_entCtrl->block;
    ep.entRoot = 2;
    ep.land = 1;
    ep.pos[0] = pos[0];
    ep.pos[1] = pos[1];
    ep.pos[2] = pos[2];
    ep.pos[3] = 1.0f;
    ep.param[0] = ep.param[1] = ep.param[2] = -1;
    ccEntryObj* e = g_entCtrl->entryEnemy(&ep);
    ps2_log("[server] a script made %s", e && e->base && e->base->name ? e->base->name : "nothing");
    return e ? 1 : 0;
}

// net_presence.cpp (mother.cpp: a scene starts loading): an instance arriving at its assigned place
// says so now, before the scene's events (milestone 6c): those of its load go to the players there,
// whose own loads wait for them.
void PC_ServerSceneStart()
{
    if (!game || !worldman || imoq_server_role() != 2 || (game->area != 1 && game->area != 2)) {
        return;
    }
    Place a, h = here();
    if ((game->GetField() == 0 || event_areas()) && imoq_assigned(&a.area, &a.zone, &a.floor, &a.block, &a.server, &a.story)
        && same(a, h)) {
        imoq_serve_place(1, h.area, h.zone, h.floor, h.block, h.story, 0, 0);
    }
}
