// Field combat, first stage (docs/online.md, milestone 5): a party fights the leader's enemies.
//
// The leader's game owns a field's enemies: magic circles choose what they hold with ccRand, so
// every game would otherwise spawn its own. The leader sends its live enemies about 15 times a
// second (where it is, and for each: a number, the enemy table entry, its animation, death state,
// HP, position and facing). A member whose leader is in the same place shows those as puppets:
// enemies made from the same table entry whose own frame (enemy.cpp: ccEnemy::main asks
// PC_NetEnemyMain) only follows the leader's, playing its animation where it stands. The member's
// own enemies go, and its magic circles open when the leader's do (by position: the same keywords
// lay out the same field) without spawning anything. The leader's circles open when a member
// comes near too, as when Kite does.
//
// Hits go through ccChar::EntryAffect, which every hit in the game passes (PC_NetAffect): a
// member's on a puppet are sent to the leader, which lands them on its enemy as that member's
// party member's; the leader's enemies' on a member's party member are sent to that member, whose
// Kite takes them (HP from the member's own save). The damage is worked out where the hit
// starts, as the game does it.
//
// Experience: when the leader's enemy dies its members each give out its experience in their own
// game (ccExpDistributor), and count the kill in their save. Drops: an item the leader's game
// leaves (an enemy's, a circle's) is made in each member's game too. Whoever opens a box (those,
// or the field's own, laid out alike in every game), the players there roll for its item (need
// or greed in the overlay; the leader decides) and only the winner gets it. A Fortune Wire
// disarms every copy of a box; a Fairy's Orb shows the map to everyone there.
//
// Data Drain: a member's on a puppet goes to the leader, whose enemy becomes its drained form
// (enemy.cpp: entryDrainEnemy), shown here as a new puppet; the member's game plays the scene and
// gives its rewards, as for its own enemy.
//
// The field's owner: "the leader" above is the party's field owner (imoq_field_owner), which owns
// the enemies, drops, rolls and circles while every other game follows it. Today that is always
// the leader; the server branch plans a dedicated server in its place.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/player.h"
#include "source/world_man.h"
#include "source/gamectrl.h"
#include "source/ccSaveData.h"
#include "source/menu.h"
#include "source/effect.h"
#include "source/effect2.h"
#include "source/gimmick.h"
#include "source/sdmng.h"
#include "source/skill.h"
#include "source/event.h"
#include "source/boss.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "math.h"
#include "../net/presence.h"

extern "C" int PC_NetItemValid(int category, int id); // net_valid.cpp: bounds for what other games send
extern "C" int PC_NetEntryValid(int type, int id);

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int PC_ServerMode(void);                               // port/ps2/display_opts.cpp
float PC_ServerNearest(float* pos);                               // port/game/server_world.cpp
int PC_ServerHit(ccChar* target, ccChar* by, int t, int p0);
ccChar* PC_ServerProxyOf(int peer);
int PC_ServerHitCap(int peer, ccChar* e, int skill);
int PC_CondSize();                                   // port/game/net_actions.cpp: condition notes
void PC_CondRead(ccChar* c, void* out);
unsigned long long PC_CondSig(const void* note);
void PC_CondPut(ccChar* c, const void* note, const char* who);
ccChar* PC_NetMemberCharOf(int peer); // port/game/net_members.cpp
void PC_NetBubble(ccChar* c, const char* text); // port/game/net_presence.cpp
void PC_NetForceGateOut();
int PC_NetMemberPeerOf(ccChar* c);
int PC_NetNpcCopy(ccChar* c); // a copy of the leader's NPC party member (its cast id), else 0
ccChar* PC_NetNpcChar(int id); // the NPC party member with cast id here

namespace {

const int kMax = 29;           // enemies sent (online.cpp: one message)
const float kNear = 3000.0f;   // a circle opens this near (gmcircle.cpp)
const float kSnap = 1000.0f;   // a puppet farther than this from the leader's enemy jumps there

// The way from one point to another in a field, which wraps at its edges (player.cpp: W2MPos):
// each game keeps a point's copy nearest its own Kite, so one enemy's coordinates can differ by
// the field's size between games. dx, dy become the shorter way round.
inline void wrap_delta(float* dx, float* dy)
{
    if (!game || !worldman || game->area == 0) {
        return;
    }
    float w = worldman->maxx - worldman->minx, h = worldman->maxy - worldman->miny;
    if (w > 0.0f) {
        *dx = *dx > w / 2.0f ? *dx - w : *dx < -w / 2.0f ? *dx + w : *dx;
    }
    if (h > 0.0f) {
        *dy = *dy > h / 2.0f ? *dy - h : *dy < -h / 2.0f ? *dy + h : *dy;
    }
}

// Where Kite is: the zone (keywords' seed), floor and room, as net_presence.cpp sends them.
void here(int* zone, int* floor, int* block)
{
    // As the presence numbers places (net_presence.cpp: where): an event area by its number,
    // negative, else the field's keywords. Players' states carry that number, and keywords here
    // meant a story area never matched them: its owner (a dedicated server's instance, a party's
    // leader) saw no one in its place, sent no enemies, and they attacked unseen.
    *zone = game->GetField() != 0 ? -game->GetField() : (int)(worldman->A * 1000000 + worldman->B * 1000 + worldman->C);
    *floor = game->area == 2 ? game->floor : -1;
    *block = game->area == 2 ? game->block : -1;
}

bool in_field()
{
    return game && worldman && g_entCtrl && (game->area == 1 || game->area == 2);
}

// Whether this game shares its field with others through an owner (a dedicated server running
// it, or a party's leader): docs/server.md.
bool shared()
{
    return imoq_field_owner() >= 0;
}

// Whether a player in state s is where Kite is.
bool same_place(const imoq_avatar_state& s)
{
    int zone, floor, block;
    here(&zone, &floor, &block);
    return s.area == game->area && s.zone == zone && s.floor == floor && s.block == block;
}

// The party members' players in this place, refreshed each frame (PC_NetEnemiesFrame).
float g_member_pos[IMOQ_MAX_REMOTES][2];
int g_member_peer[IMOQ_MAX_REMOTES];
int g_member_n;

void refresh_members()
{
    g_member_n = 0;
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    for (int i = 0; i < n; i++) {
        if (r[i].has_state && imoq_field_has(r[i].peer) && same_place(r[i].state)) {
            g_member_pos[g_member_n][0] = r[i].state.pos[0];
            g_member_pos[g_member_n][1] = r[i].state.pos[1];
            g_member_peer[g_member_n] = r[i].peer;
            g_member_n++;
        }
    }
}

// ---- Leader: its enemies, numbered while they live ----

struct Sent {
    ccEntryObj* obj; // 0: free
    int kind;
    unsigned short id;
    bool seen;
};
Sent g_sent[kMax];
unsigned short g_next_id = 1;

unsigned short id_of(ccEntryObj* obj, int kind)
{
    for (int i = 0; i < kMax; i++) {
        if (g_sent[i].obj == obj && g_sent[i].kind == kind) {
            g_sent[i].seen = true;
            return g_sent[i].id;
        }
    }
    for (int i = 0; i < kMax; i++) {
        if (!g_sent[i].obj) {
            g_sent[i].obj = obj;
            g_sent[i].kind = kind;
            g_sent[i].id = g_next_id++;
            if (!g_next_id) {
                g_next_id = 1; // 0 means none
            }
            g_sent[i].seen = true;
            return g_sent[i].id;
        }
    }
    return 0;
}

// Whether a party member's player is in this place (so there is someone to send to), and if
// pos is given, within dist of it.
bool member_here(const float* pos, float dist)
{
    for (int i = 0; i < g_member_n; i++) {
        if (!pos) {
            return true;
        }
        float dx = g_member_pos[i][0] - pos[0], dy = g_member_pos[i][1] - pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy <= dist * dist) {
            return true;
        }
    }
    return false;
}

// Which conditions enemy e has, for the members' puppets (set_cond_bits).
unsigned cond_bits(ccEnemy* e)
{
    unsigned bits = 0;
    const short* cond = &e->condition.dead;
    for (int k = 1; k < 16; k++) {
        if (cond[k]) {
            bits |= 1u << k;
        }
    }
    if (e->condition.speed && e->condition.speedValue > 1.0f) {
        bits |= 1u;
    }
    const short* temp = &e->eParam.temp.battleAbility.pAtk;
    const short* time = &e->eParam.time.battleAbility.pAtk;
    for (int k = 0; k < 8; k++) {
        if (time[k] && temp[k]) {
            bits |= 1u << (16 + k * 2 + (temp[k] > 0 ? 0 : 1));
        }
    }
    return bits;
}


void lead()
{
    for (int i = 0; i < kMax; i++) {
        g_sent[i].seen = false;
    }
    // The nearest to any player first (a field holds more than one message carries; entctrl.cpp's
    // plDist is to the nearest party player here, PC_NetNearestPlayer), none frozen far away.
    ccEntryObj* near[kMax];
    int nn = 0;
    ccEntryObj* obj = g_entCtrl->enHead;
    for (int i = 0; i < g_entCtrl->enNum && obj; i++, obj = obj->next) {
        if (!obj->objFlag || obj->plDist > 10000.0f) {
            continue;
        }
        int at;
        if (nn < kMax) {
            at = nn++;
        }
        else if (near[kMax - 1]->plDist > obj->plDist) {
            at = kMax - 1; // nearer than the farthest kept: in its place
        }
        else {
            continue;
        }
        near[at] = obj;
        for (int k = at; k > 0 && near[k]->plDist < near[k - 1]->plDist; k--) {
            ccEntryObj* tmp = near[k];
            near[k] = near[k - 1];
            near[k - 1] = tmp;
        }
    }
    imoq_enemy list[kMax];
    int n = 0;
    for (int i = 0; i < nn; i++) {
        obj = near[i];
        ccEnemy* e = (ccEnemy*)obj;
        unsigned short id = id_of(obj, obj->entParam.id);
        if (!id) {
            continue;
        }
        imoq_enemy& m = list[n++];
        m.id = id;
        m.kind = (short)obj->entParam.id;
        m.anim = (unsigned char)e->anmNum;
        m.dead = (unsigned char)e->condition.dead;
        m.hp = e->HP;
        m.maxhp = e->maxHP;
        m.pp = e->eParam.PP;
        m.ppcount = e->eParam.PPcount;
        for (int k = 0; k < 3; k++) {
            m.pos[k] = e->pos[k];
        }
        m.dir = e->dirc[2];
        m.conditions = cond_bits(e);
    }
    for (int i = 0; i < kMax; i++) {
        if (!g_sent[i].seen) {
            g_sent[i].obj = 0;
        }
    }
    int zone, floor, block;
    here(&zone, &floor, &block);
    imoq_enemies_send(list, n, zone, floor, block);
}

// ---- Member: the leader's enemies as puppets ----

// The leader's enemies' conditions travel as which are on (the game shows them by that alone:
// common.cpp: DispConditionEffect): a bit for each of ccCondition after dead (1-15), bit 0 when
// its speed change is faster, then two per battle ability changed (eParam.temp with its timer
// eParam.time), up and down. A puppet keeps them on with timers that don't run out.
const short kHeld = 600;

void set_cond_bits(ccEnemy* e, unsigned bits)
{
    short* cond = &e->condition.dead;
    for (int k = 1; k < 16; k++) {
        if (!(bits & (1u << k))) {
            cond[k] = 0;
        }
        else if (cond[k] <= 0 || cond[k] < kHeld / 2) {
            cond[k] = kHeld;
        }
    }
    e->condition.speedValue = !(bits & (1u << 15)) ? 1.0f : (bits & 1u) ? 1.5f : 0.5f;
    short* temp = &e->eParam.temp.battleAbility.pAtk;
    short* time = &e->eParam.time.battleAbility.pAtk;
    for (int k = 0; k < 8; k++) {
        bool up = (bits >> (16 + k * 2)) & 1, down = (bits >> (16 + k * 2 + 1)) & 1;
        if (!up && !down) {
            temp[k] = 0;
            time[k] = 0;
        }
        else {
            if ((temp[k] > 0) != up || !temp[k]) {
                temp[k] = up ? 1 : -1;
            }
            time[k] = kHeld;
        }
    }
}

struct Puppet {
    ccEnemy* e;  // 0: free
    unsigned short id;
    imoq_enemy target;
    bool alive;  // false: its next frame removes it (entctrl.cpp: routineEnemy)
    bool placed;
    bool draining; // Kite is draining it: kept while the Data Drain menu (66) plays it out
    unsigned shown_conditions; // the conditions last logged
};
Puppet g_pup[kMax];
bool g_mirror; // following the leader's fight here
bool g_making; // making a puppet (entctrl.cpp: entryEnemy lets it through)

Puppet* puppet_of(ccEnemy* e)
{
    for (int i = 0; i < kMax; i++) {
        if (g_pup[i].e == e) {
            return &g_pup[i];
        }
    }
    return 0;
}

// An enemy from the same table entry, where the leader's is (its file loaded here as the field's
// registered enemies are: the same keywords register the same ones).
bool make(Puppet& p, const imoq_enemy& t)
{
    if (!PC_NetEntryValid(0, t.kind) || !enemyTbl[t.kind].entry.func || !enemyTbl[t.kind].entry.ccsc) {
        static int logged;
        if (logged++ < 8) {
            ps2_log("[combat] the leader's enemy %d (kind %d) isn't loaded here", t.id, t.kind);
        }
        return false;
    }
    ccEntryParam ep;
    ep.type = 0;
    ep.id = t.kind;
    ep.area = g_entCtrl->area;
    ep.areaNum = g_entCtrl->areaNum;
    ep.floor = g_entCtrl->floor;
    ep.block = g_entCtrl->block;
    ep.entRoot = 2; // as a circle's (entctrl.cpp: entryCircleObject)
    ep.land = 0;    // at the leader's height, not snapped to the ground again
    for (int k = 0; k < 3; k++) {
        ep.pos[k] = t.pos[k];
    }
    ep.pos[3] = 1.0f;
    ep.dirc[2] = t.dir;
    ep.param[0] = ep.param[1] = ep.param[2] = -1;
    ep.param[3] = 0;
    // Marked before it is made: its first frame may come at once.
    p.id = t.id;
    p.target = t;
    p.alive = true;
    p.placed = false;
    p.draining = false;
    p.shown_conditions = 0;
    g_making = true;
    p.e = (ccEnemy*)g_entCtrl->entryEnemy(&ep);
    g_making = false;
    return p.e != 0;
}

// A new place (another field, event area, floor or room: its scene's enemies were freed with the old one):
// every puppet is forgotten, not touched, so a late hit or kill for its id can't reach freed
// memory, and its slot is free again. (drop_all leaves the removal to the enemy's next frame,
// which a freed enemy never has.)
void forget_all_on_move()
{
    static int last[5] = { -2, -2, -2, -2, -2 };
    if (!game || !worldman) {
        return;
    }
    int now[5] = { game->area, game->GetField(), 0, 0, 0 }; // (here's zone is the keywords, the same in an event area)
    here(&now[2], &now[3], &now[4]);
    if (memcmp(now, last, sizeof now) == 0) {
        return;
    }
    int n = 0;
    for (int i = 0; i < kMax; i++) {
        if (g_pup[i].e) {
            n++;
        }
        g_pup[i].e = 0;
        g_pup[i].alive = false;
    }
    if (n && last[0] != -2) {
        ps2_log("[combat] a new place: %d puppet(s) of the old one's enemies forgotten", n);
    }
    memcpy(last, now, sizeof now);
}

void drop_all()
{
    for (int i = 0; i < kMax; i++) {
        if (g_pup[i].e) {
            g_pup[i].alive = false;
        }
    }
}

// The member's own enemies go while it follows the leader's fight (those there when it began:
// no more are made meanwhile, PC_NetEnemyBlocked).
void clear_own()
{
    ccEntryObj* obj = g_entCtrl->enHead;
    int n = g_entCtrl->enNum, gone = 0;
    for (int i = 0; i < n && obj; i++) {
        ccEntryObj* next = obj->next;
        if (!puppet_of((ccEnemy*)obj)) {
            g_entCtrl->deleteEnemy(obj);
            gone++;
        }
        obj = next;
    }
    if (gone) {
        ps2_log("[combat] %d of this game's own enemies go: the leader's are shown", gone);
    }
}

bool leader_here()
{
    int leader = imoq_party_leader();
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    for (int i = 0; i < n; i++) {
        if (r[i].peer == leader) {
            return r[i].has_state && same_place(r[i].state);
        }
    }
    return false;
}

// Whether the field's owner is where Kite is: a dedicated server owns a field only for those in
// the place it runs (online.cpp: kServe), a leader where its presence says.
bool owner_here()
{
    int owner = imoq_field_owner();
    if (imoq_party_in() && owner == imoq_party_leader()) {
        return leader_here();
    }
    return owner >= 0;
}

// Testing switches that play Kite's part against the owner's enemies (each frame, a player's game).
void test_hits()
{
    ccChar* boss_char(); // (below)
    // IMOQ_TEST_AUTOHIT=1 (testing): every second and a half Kite hits the nearest of the owner's
    // enemies as his attack would (the hit goes the way a real one does: PC_NetAffect).
    static int autohit = -1;
    if (autohit < 0) {
        const char* e = getenv("IMOQ_TEST_AUTOHIT");
        autohit = e && *e && *e != '0' ? 1 : 0;
    }
    static int tick;
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (autohit && kite && ++tick % 45 == 0) {
        Puppet* best = 0;
        float bd = 1e18f;
        for (int i = 0; i < kMax; i++) {
            if (g_pup[i].e && g_pup[i].alive && !g_pup[i].target.dead) {
                float dx = g_pup[i].e->pos[0] - kite->pos[0], dy = g_pup[i].e->pos[1] - kite->pos[1];
                if (dx * dx + dy * dy < bd) {
                    bd = dx * dx + dy * dy;
                    best = &g_pup[i];
                }
            }
        }
        if (best) {
            best->e->EntryAffect(kite, 1, kite->CalcBattleDamage(best->e, 1, 1.0f, -1), 1, 0);
        }
        else if (ccChar* b = boss_char()) { // (the story's boss: milestone 6d)
            b->EntryAffect(kite, 1, kite->CalcBattleDamage(b, 1, 1.0f, -1), 1, 0);
        }
    }
    // IMOQ_TEST_DRAIN=1 (testing, milestone 6d): Kite Data Drains an owner's enemy whose protection
    // is broken here, as the Data Drain scene's hit goes (affect 13: PC_NetAffect), once each.
    static int drain = -1;
    if (drain < 0) {
        const char* e = getenv("IMOQ_TEST_DRAIN");
        drain = e && *e && *e != '0' ? 1 : 0;
    }
    static int boss_hits, boss_drained;
    ccChar* b = boss_char();
    if (!b) {
        boss_hits = boss_drained = 0;
    }
    else if (autohit && tick % 45 == 0) {
        boss_hits++;
    }
    if (drain && kite && b && !boss_drained && boss_hits >= 10) { // the story's boss: after ten hits
        boss_drained = 1;
        ps2_log("[combat] IMOQ_TEST_DRAIN: Data Drain on the owner's boss");
        b->EntryAffect(kite, 13, 0, 0, 0);
    }
    if (drain && kite && tick % 45 == 20) {
        for (int i = 0; i < kMax; i++) {
            Puppet& p = g_pup[i];
            if (p.e && p.alive && !p.target.dead && !p.draining && p.e->eParam.PPcount > 0) {
                ps2_log("[combat] IMOQ_TEST_DRAIN: Data Drain on the owner's enemy %d", p.id);
                p.e->EntryAffect(kite, 13, 0, 0, 0);
                break;
            }
        }
    }
}

void follow()
{
    bool mirror = shared() && !imoq_field_owning() && owner_here() && !game->request[0];
    if (!mirror) {
        if (g_mirror) {
            ps2_log("[combat] not following the field owner's enemies");
        }
        g_mirror = false;
        drop_all();
        return;
    }
    if (!g_mirror) {
        ps2_log("[combat] following the field owner's enemies (player %d's)", imoq_field_owner());
    }
    g_mirror = true;
    clear_own();

    imoq_enemy list[kMax];
    int zone, floor, block;
    int n = imoq_enemies_take(list, kMax, &zone, &floor, &block);
    int hz, hf, hb;
    here(&hz, &hf, &hb);

    if (n < 0 || zone != hz || floor != hf || block != hb) {
        return; // nothing new, or about another place (the leader moving on)
    }
    bool listed[kMax] = {};
    int made = 0;
    for (int j = 0; j < n; j++) {
        Puppet* p = 0;
        for (int i = 0; i < kMax; i++) {
            if (g_pup[i].e && g_pup[i].alive && g_pup[i].id == list[j].id) {
                p = &g_pup[i];
            }
        }
        if (p) {
            p->target = list[j];
            listed[p - g_pup] = true;
            continue;
        }
        if (list[j].dead >= 2 || made >= 4) { // a few new ones a frame (a drained one, held at 1, shows)
            continue;
        }
        for (int i = 0; i < kMax; i++) {
            if (!g_pup[i].e) {
                if (make(g_pup[i], list[j])) {
                    listed[i] = true;
                    made++;
                }
                break;
            }
        }
    }
    for (int i = 0; i < kMax; i++) {
        if (g_pup[i].e && !listed[i]) {
            if (g_pup[i].draining && ccMenu && ccMenu->menu == 66) {
                continue; // the Data Drain scene still shows it (menu.cpp: DataDrainMenu)
            }
            g_pup[i].alive = false; // gone from the leader's game
        }
    }
}

// A boss (docs/server.md, milestone 6d): the story's (evmng.cpp: ccBossEntryStart), a thread's own
// object, not one of the enemies sent. It goes by its own number; the owner sends players its HP
// (kBossState: HP, most HP, 1 there) and where it is (kBossPos: x, y, z) a few times a second.
// Each player's game runs its own copy of the boss (the event that starts it plays there too),
// which shows the fight: its HP and place follow the owner's, its hits don't land (the owner's
// boss's come as hits do), and Kite's hits and drains on it go to the owner's.
const int kBossId = 9999;
const int kBossState = 6000;
const int kBossPos = 6001;
int g_boss_hp, g_boss_max, g_boss_age = 9999;
float g_boss_pos[3];

// The story's boss here, while it fights (its thread's object: evmng.cpp, bossTscb), or 0.
ccChar* boss_char()
{
    static ccTscb* seen;
    if (eventMng && eventMng->bossTscb != seen) {
        seen = eventMng->bossTscb;
        ps2_log("[combat] the story's boss %d: %s", eventMng->bossEntry, seen ? "starts" : "gone");
    }
    if (!eventMng || !eventMng->bossTscb || eventMng->bossTscb->param[0] || !eventMng->bossTscb->param[1]) {
        return 0;
    }
    return (ccBoss*)eventMng->bossTscb->param[1];
}

// ---- Hits ----

bool g_applying; // applying a hit from the network (PC_NetAffect lets it through)

// The leader's enemy numbered id (0 if gone), and the number of enemy c (0: not one sent).
ccEntryObj* sent_obj(int id)
{
    for (int i = 0; i < kMax; i++) {
        if (g_sent[i].obj && g_sent[i].id == id) {
            return g_sent[i].obj;
        }
    }
    return 0;
}

int sent_id(ccChar* c)
{
    if (c && c == boss_char()) {
        return kBossId;
    }
    for (int i = 0; i < kMax; i++) {
        if (g_sent[i].obj && (ccChar*)g_sent[i].obj == c) {
            return g_sent[i].id;
        }
    }
    return 0;
}

Puppet* puppet_char(ccChar* c)
{
    for (int i = 0; c && i < kMax; i++) {
        if (g_pup[i].e && g_pup[i].alive && (ccChar*)g_pup[i].e == c) {
            return &g_pup[i];
        }
    }
    return 0;
}

Puppet* puppet_id(int id)
{
    for (int i = 0; i < kMax; i++) {
        if (g_pup[i].e && g_pup[i].alive && g_pup[i].id == id) {
            return &g_pup[i];
        }
    }
    return 0;
}

// Hit types sent only to be shown (on a member's puppet), not applied: the leader's own hits on
// its enemies, and other members' (each member sees its own at once).
const int kShowOnly = 1000;
const int kKilled = 2000; // the leader's enemy id has died: experience and the kill for members
const int kProtect = 3000; // a member's hit wore enemy id's protection by p0 (p1: broke it)
const int kOnNpc = 4000;   // + t: a member's hit (a heal, a revival) on the leader's NPC party member id
const int kShield = 5000;  // the leader's enemy id shrugged a hit off: its shield (p0: 0 physical, 1 magic)

void show_hit(ccChar* target, ccChar* by, int t, int p0)
{
    if (t == 1 || t == 3) { // as the enemy shows a hit (enemy.cpp: affectEnemy)
        ccEntryFlyFontNew(2, p0, target->pos, target, 1.0f, 1.0f);
        ccHitMarkDisp(target, by);
    }
    else if (t == 7 || t == 9) {
        ccEntryFlyFontNew(20, p0, target->pos, target, 1.0f, 1.0f);
    }
}

// Leader: a hit on its enemy id, to every member but except, to show.
void show_to_members(int id, int t, int p0, int except)
{
    if (!id || (t != 1 && t != 3 && t != 7 && t != 9)) {
        return;
    }
    int mem[4];
    int n = imoq_field_players(mem, 4);
    for (int i = 0; i < n; i++) {
        if (mem[i] != except) {
            imoq_affect_send(mem[i], id, kShowOnly + t, p0, 0, 0);
        }
    }
}

// Antidote (178) and Restorative (179) on another player or the leader's NPC: the caster's
// game cured its copy and tells the cure (hit 0x10, the skill in p1), which is only a message
// on its own (player.cpp has nothing for it), so the conditions are cleared here as
// skill.cpp's RecoverySystem clears them. Clearing what is already clear does nothing, so a
// replayed cast that also lands is harmless.
bool cure(ccChar* target, int skill)
{
    if (!(target->GetType() & 7) || target->condition.dead || (skill != 178 && skill != 179)) {
        return false;
    }
    ccCondition* cp = target->GetCondition();
    ccSpcParam* sp = (ccSpcParam*)target->personality;
    ccCharParamElement* temp = &sp->temp;
    ccCharParamElement* time = &sp->time;
    int cured = 0;
    auto clear = [&](signed short* t, signed short* tm) {
        if (*t < 0) {
            *t = 0;
            *tm = 0;
            cured++;
        }
    };
    if (skill == 178) { // poison, paralysis, slowness, lowered physical stats and elements
        if (cp->poison) {
            cp->poison = 0;
            cured++;
        }
        if (cp->paralysis) {
            cp->paralysis = 0;
            cured++;
        }
        if (cp->speedValue < 1.0f) {
            cp->speed = 0;
            cp->speedValue = 1.0f;
            cured++;
        }
        clear(&temp->battleAbility.pAtk, &time->battleAbility.pAtk);
        clear(&temp->battleAbility.pDef, &time->battleAbility.pDef);
        clear(&temp->battleAbility.pHit, &time->battleAbility.pHit);
        clear(&temp->attribute.soil, &time->attribute.soil);
        clear(&temp->attribute.water, &time->attribute.water);
        clear(&temp->attribute.fire, &time->attribute.fire);
        clear(&temp->attribute.wind, &time->attribute.wind);
        clear(&temp->attribute.thunder, &time->attribute.thunder);
        clear(&temp->attribute.dark, &time->attribute.dark);
        effCure(target);
    }
    else { // charm, confusion, sleep, curse, lowered magical stats
        if (cp->charm) {
            cp->charm = 0;
            cured++;
        }
        if (cp->confusion) {
            cp->confusion = 0;
            cured++;
        }
        if (cp->sleep) {
            cp->sleep = 0;
            cured++;
        }
        if (cp->curse) {
            cp->curse = 0;
            cured++;
        }
        clear(&temp->battleAbility.mAtk, &time->battleAbility.mAtk);
        clear(&temp->battleAbility.mDef, &time->battleAbility.mDef);
        clear(&temp->battleAbility.mHit, &time->battleAbility.mHit);
        effSanity(target);
    }
    ps2_log("[combat] %s on %s from the network: %d cured", skill == 178 ? "Antidote" : "Restorative", target->base && target->base->name ? target->base->name : "?", cured);
    return true;
}

// Heals and revivals landing on Kite, which his reported HP gains say they were (hp_authority:
// the server judges each kind).
int g_claim_heal;    // a heal's amount not yet seen in his HP
bool g_claim_revive; // a revival not yet seen
int g_claim_age;     // frames they have waited
int g_claim_cond;    // what changed his conditions lately (IMOQ_COND_CURE, IMOQ_COND_SKILL), for cond_authority
int g_claim_cond_age;

void note_claim(ccChar* target, int t, int p0)
{
    if (target != ccPartyManager.GetMemberChar(0)) {
        return;
    }
    if (t == 7 && p0 > 0) {
        g_claim_heal += p0;
        g_claim_age = 0;
    }
    else if (t == 20) {
        g_claim_revive = true;
        g_claim_age = 0;
    }
    else if (t == 0x10) { // a cure (skill.cpp: RecoverySystem; Antidote, Restorative)
        g_claim_cond |= IMOQ_COND_CURE;
        g_claim_cond_age = 0;
    }
    else if (t == 0x11 || t == 0x12) { // a condition skill took (a buff, or worse)
        g_claim_cond |= IMOQ_COND_SKILL;
        g_claim_cond_age = 0;
    }
}

// Each frame in a server's field: Kite's conditions go to the server when they change (with what
// changed them, if this game knows) and now and then; when the server's word has differed from
// his for a second with nothing in flight, he takes it (docs/server.md: the server keeps them).
void cond_authority()
{
    static unsigned char note[256], snote[256];
    static unsigned long long sent_sig = ~0ull;
    static int frames, quiet, off;
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    int hp, most, size = PC_CondSize();
    if (!kite || imoq_hp_server(&hp, &most) < 0 || size > 256) {
        sent_sig = ~0ull;
        g_claim_cond = 0;
        return;
    }
    // Testing: IMOQ_TEST_CLEARCOND=1 clears Kite's conditions by hand (as a cheat would),
    // IMOQ_TEST_CURE=1 cures him as an Antidote does (the cure affect: RecoverySystem), and
    // IMOQ_TEST_FAKEBUFF=1 raises his attack by hand; every five seconds each.
    static int test_clear = -1, test_cure, test_buff, tick;
    if (test_clear < 0) {
        const char* a = getenv("IMOQ_TEST_CLEARCOND");
        const char* b = getenv("IMOQ_TEST_CURE");
        const char* c = getenv("IMOQ_TEST_FAKEBUFF");
        test_clear = a && *a && *a != '0' ? 1 : 0;
        test_cure = b && *b && *b != '0' ? 1 : 0;
        test_buff = c && *c && *c != '0' ? 1 : 0;
    }
    if (++tick % 150 == 0 && !kite->condition.dead) {
        ccSpcParam* sp = (ccSpcParam*)kite->personality;
        if (test_clear && kite->condition.poison) {
            ps2_log("[combat] IMOQ_TEST_CLEARCOND: Kite's poison cleared by hand");
            kite->condition.poison = 0;
        }
        if (test_cure && kite->condition.poison) {
            ps2_log("[combat] IMOQ_TEST_CURE: Kite cured as an Antidote does");
            kite->EntryAffect(kite, 0x10, 0, 178, 0);
            cure(kite, 178);
        }
        if (test_buff && sp && !sp->time.battleAbility.pAtk) {
            ps2_log("[combat] IMOQ_TEST_FAKEBUFF: Kite's attack raised by hand");
            sp->temp.battleAbility.pAtk = 50;
            sp->time.battleAbility.pAtk = 900;
        }
    }
    PC_CondRead(kite, note);
    unsigned long long sig = PC_CondSig(note);
    if (sig != sent_sig || ++frames >= 60) {
        imoq_cond_up_send(sig != sent_sig ? g_claim_cond : 0, note, size);
        if (sig != sent_sig) {
            g_claim_cond = 0;
            quiet = 0;
        }
        sent_sig = sig;
        frames = 0;
    }
    if (g_claim_cond && ++g_claim_cond_age > 60) {
        g_claim_cond = 0;
    }
    quiet++;
    int age = imoq_cond_server(snote, size);
    off = age >= 0 && age < 1500 && PC_CondSig(snote) != sig ? off + 1 : 0;
    if (off >= 30 && quiet > 30 && !kite->condition.dead) {
        static int logged;
        if (logged++ < 20) {
            ps2_log("[combat] Kite's conditions %016llx, the server's %016llx: taking the server's", sig, PC_CondSig(snote));
        }
        PC_CondPut(kite, snote, "the server's word on Kite");
        off = 0;
        quiet = 0;
    }
}

void apply(ccChar* target, ccChar* by, int t, int p0, int p1, int p2)
{
    note_claim(target, t, p0);
    if (t == 20 && p0 > 0 && p2 > 0) { // a revival with the HP it gives (PC_NetAffect): as a share of this one's
        int hp = target->maxHP * p0 / p2;
        target->HP = (short)(hp < 1 ? 1 : hp > target->maxHP ? target->maxHP : hp);
        p0 = 0;
        p2 = 0;
    }
    g_applying = true;
    if ((t == 0x11 || t == 0x12) && p1 > 1 && p1 < 304) {
        // A condition skill (p1) took (skill.cpp: _ccSkillModifyCondition sets the condition, then
        // tells it with this hit): set it here the same way, which tells it too.
        ps2_log("[combat] condition skill %d on %s from the network", p1, target->base && target->base->name ? target->base->name : "?");
        _ccSkillModifyCondition(by, target, p1);
    }
    else {
        if (t == 0x10) {
            cure(target, p1);
        }
        target->EntryAffect(by, (short)t, (short)p0, (short)p1, (short)p2);
    }
    g_applying = false;
}

// ---- Kite's HP in a server's field (docs/server.md: the server keeps it) ----

int g_owner_damage;     // the owner's hits on Kite this game has landed, not yet seen in his HP
int g_owner_damage_age; // frames they have waited
int g_hp_prev = -1;     // Kite's HP last frame
int g_hp_quiet;         // frames since this game reported a change or took an owner's hit
int g_hp_off;           // frames the server's word has differed from Kite's

// Each frame in a server's field: Kite's HP changes the server didn't make (a heal, a potion,
// regeneration, poison, a trap, a revival: his change less the server's hits landed) go to it, and
// when the server's word has differed from his for a second with nothing in flight, he takes it
// (at 0 by a hit, so the game knocks him out its own way).
void hp_authority()
{
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    int shp, smax;
    int age = imoq_hp_server(&shp, &smax);
    if (!kite || age < 0) {
        g_hp_prev = -1;
        g_owner_damage = 0;
        return;
    }
    static int selfheal = -1; // IMOQ_TEST_SELFHEAL=N (testing): Kite heals N every five seconds, as a potion
    static int heal_tick;
    if (selfheal < 0) {
        const char* e = getenv("IMOQ_TEST_SELFHEAL");
        selfheal = e && *e ? atoi(e) : 0;
    }
    if (selfheal > 0 && ++heal_tick % 150 == 0 && kite->HP > 0 && kite->HP < kite->maxHP) {
        kite->EntryAffect(kite, 7, (short)selfheal, 0, 0); // as a potion heals (useitem.cpp)
        ps2_log("[combat] IMOQ_TEST_SELFHEAL: Kite heals %d", selfheal);
    }
    static int fakeheal = -1; // IMOQ_TEST_FAKEHEAL=N (testing): a game that raises Kite's HP by N every five seconds, no heal
    if (fakeheal < 0) {
        const char* e = getenv("IMOQ_TEST_FAKEHEAL");
        fakeheal = e && *e ? atoi(e) : 0;
    }
    if (fakeheal > 0 && heal_tick % 150 == 75 && kite->HP > 0 && kite->HP < kite->maxHP) {
        kite->HP = (short)(kite->HP + fakeheal < kite->maxHP ? kite->HP + fakeheal : kite->maxHP);
        ps2_log("[combat] IMOQ_TEST_FAKEHEAL: Kite's HP made %d", kite->HP);
    }
    if (fakeheal > 0 && selfheal <= 0) {
        heal_tick++;
    }
    int now = kite->HP;
    if (g_hp_prev >= 0) {
        int change = now - g_hp_prev;
        if (change < 0 && g_owner_damage > 0) {
            int took = -change < g_owner_damage ? -change : g_owner_damage;
            g_owner_damage -= took;
            change += took;
        }
        if (change < 0) {
            imoq_hp_delta_send(change, IMOQ_HP_LOSS);
            g_hp_quiet = 0;
        }
        else if (change > 0) { // what it was: a heal, a revival, or neither (regeneration...)
            if (g_claim_revive) {
                imoq_hp_delta_send(change, IMOQ_HP_REVIVE);
                g_claim_revive = false;
                g_claim_heal = 0;
                change = 0;
            }
            int heal = change < g_claim_heal ? change : g_claim_heal;
            if (heal > 0) {
                imoq_hp_delta_send(heal, IMOQ_HP_HEAL);
                g_claim_heal = 0; // one heal, however much of it HP could hold
                change -= heal;
            }
            if (change > 0) {
                imoq_hp_delta_send(change, IMOQ_HP_OTHER);
            }
            g_hp_quiet = 0;
        }
    }
    if ((g_claim_heal || g_claim_revive) && ++g_claim_age > 60) {
        g_claim_heal = 0; // never seen in his HP (full already, or nothing came of it)
        g_claim_revive = false;
    }
    if (g_owner_damage > 0 && ++g_owner_damage_age > 60) {
        g_owner_damage = 0; // never landed (a dodge, a scene): not waited for any longer
    }
    g_hp_quiet++;
    g_hp_off = shp != now && age < 1500 ? g_hp_off + 1 : 0;
    if (g_hp_off >= 30 && g_hp_quiet > 30 && g_owner_damage == 0) {
        static int logged;
        if (logged++ < 20) {
            ps2_log("[combat] Kite's HP %d, the server's %d: taking the server's", now, shp);
        }
        if (shp <= 0 && now > 0 && !kite->condition.dead) {
            kite->EntryAffect(kite, 1, (short)now, 1, 0); // knocked out as a hit does it
        }
        else if (shp > 0) {
            kite->HP = (short)(shp < kite->maxHP ? shp : kite->maxHP);
        }
        now = kite->HP;
        g_hp_off = 0;
        g_hp_quiet = 0;
    }
    g_hp_prev = now;
}

// Hits from the others: a member's on one of this game's enemies (the leader's), or the
// leader's enemies' on Kite (a member's).
// The owner: its boss's HP and place, to the players there, every 10 frames (and once more as it
// goes).
void send_boss(int frame)
{
    static bool had;
    ccChar* b = boss_char();
    if ((!b && !had) || frame % 10) {
        return;
    }
    had = b != 0;
    int peers[16];
    int n = imoq_field_players(peers, 16);
    for (int i = 0; i < n; i++) {
        imoq_affect_send(peers[i], kBossId, kBossState, b ? b->HP : 0, b ? b->maxHP : 0, b ? 1 : 0);
        if (b) {
            imoq_affect_send(peers[i], kBossId, kBossPos, (int)b->pos[0], (int)b->pos[1], (int)b->pos[2]);
        }
    }
}

// A player: this game's boss follows the owner's (its HP, and its place, eased toward).
void follow_boss()
{
    ccChar* b = boss_char();
    g_boss_age++;
    if (!b || g_boss_age > 60) {
        return;
    }
    b->HP = (short)(g_boss_hp < b->maxHP ? g_boss_hp : b->maxHP);
    for (int k = 0; k < 3; k++) {
        b->pos[k] += (g_boss_pos[k] - b->pos[k]) * 0.25f;
    }
    static int logged;
    if (logged++ % 300 == 0) {
        ps2_log("[combat] the owner's boss: HP %d of %d", g_boss_hp, g_boss_max);
    }
}

void take_affects()
{
    int peer, id, t, p0, p1, p2;
    while (imoq_affect_take(&peer, &id, &t, &p0, &p1, &p2)) {
        if (imoq_party_leading() && t >= kOnNpc && t < kOnNpc + 1000) { // a member's on our NPC party member (the leader's)
            ccChar* npc = PC_NetNpcChar(id);
            ccChar* by = PC_NetMemberCharOf(peer);
            if (npc) {
                ps2_log("[party] player %d's %d on our %s", peer, t - kOnNpc, npc->base && npc->base->name ? npc->base->name : "NPC");
                apply(npc, by ? by : npc, t - kOnNpc, p0, p1, p2);
            }
        }
        else if (imoq_field_owning() && id == 0 && t < kShowOnly) { // a member's on Kite (a heal, a resurrection)
            ccChar* kite = ccPartyManager.GetMemberChar(0);
            ccChar* by = PC_NetMemberCharOf(peer);
            if (kite) {
                apply(kite, by ? by : kite, t, p0, p1, p2);
            }
        }
        else if (imoq_field_owning() && t == kProtect) {
            ccEntryObj* obj = sent_obj(id);
            if (obj && (obj->base->type & 0x60)) {
                // As a hit worn here would (common.cpp: CalcBattleDamage): full, and it breaks.
                ccEnemy* e = (ccEnemy*)obj;
                int maxpp = ccGetEnemyParam(e->base->id)->maxPP;
                e->eParam.PP += p0;
                if (p1 || e->eParam.PP >= maxpp) {
                    e->eParam.PP = maxpp;
                    if (e->HP > 0 && !e->eParam.PPcount) {
                        e->eParam.PPcount = 300;
                        e->eParam.PP = 0;
                        effProtect(e, 0, -1);
                        ccMenu->SetProtect(0, e);
                    }
                }
            }
        }
        else if (imoq_field_owning()) {
            ccChar* obj = id == kBossId ? boss_char() : (ccChar*)sent_obj(id);
            if (!obj) {
                continue; // gone meanwhile
            }
            ccChar* by = PC_ServerMode() ? PC_ServerProxyOf(peer) : PC_NetMemberCharOf(peer); // credited to their party member (a server: proxy)
            static int strong = -1; // --debug-strong on a server (testing): players' hits aren't cut
            if (strong < 0) {
                const char* se = getenv("IMOQ_DEBUG_STRONG");
                strong = se && *se && *se != '0' ? 1 : 0;
            }
            if (PC_ServerMode() && !strong && (t == 1 || t == 3) && p0 > 0) {
                // The server judges the damage: no more than the player's record allows.
                int cap = PC_ServerHitCap(peer, obj, p1);
                static int logged;
                if (p0 > cap && logged++ < 40) {
                    ps2_log("[server] player %d's hit on %s: %d is more than their %d at most: cut", peer, obj->base && obj->base->name ? obj->base->name : "?", p0, cap);
                }
                p0 = p0 > cap ? cap : p0;
            }
            apply(obj, by ? by : ccPartyManager.GetMemberChar(0), t, p0, p1, p2);
            show_to_members(id, t, p0, peer);
        }
        else if (t == kKilled) { // as the enemy's death gives it out (enemy.cpp: ccExpDistributor)
            Puppet* p = puppet_id(id);
            if (p && g_mirror) {
                ccEnemy* e = p->e;
                ps2_log("[combat] the field owner's %s died: its experience here", e->base && e->base->name ? e->base->name : "enemy");
                ccExpDistributor(e->base->level);
                saveData->AddEnemyKill(e->eneId);
                saveData->SetEnemyKillArea(e->eneId, game->server, worldman->A, worldman->B, worldman->C);
            }
        }
        else if (t == kShield) { // as the leader's enemy showed it (enemy.cpp: affectEnemy)
            Puppet* p = puppet_id(id);
            if (p) {
                effResistantShield(p->e, p0 ? 1 : 0, -1);
            }
        }
        else if (t == kBossState && id == kBossId) { // the owner's boss
            g_boss_hp = p0;
            g_boss_max = p1;
            g_boss_age = p2 ? 0 : 9999;
        }
        else if (t == kBossPos && id == kBossId) {
            g_boss_pos[0] = (float)p0;
            g_boss_pos[1] = (float)p1;
            g_boss_pos[2] = (float)p2;
        }
        else if (t >= kShowOnly) { // the leader's (or another member's) hit on its enemy id
            Puppet* p = puppet_id(id);
            if (p) {
                show_hit(p->e, PC_NetMemberCharOf(peer), t - kShowOnly, p0); // the mark faces the leader's member
            }
        }
        else {
            ccChar* kite = ccPartyManager.GetMemberChar(0);
            Puppet* p = id && id != kBossId ? puppet_id(id) : 0;
            ccChar* by = id == kBossId ? boss_char() : p ? (ccChar*)p->e : PC_NetMemberCharOf(peer);
            static int ignore = -1; // IMOQ_TEST_IGNOREHITS=1 (testing): a game that drops the owner's hits on Kite
            if (ignore < 0) {
                const char* e = getenv("IMOQ_TEST_IGNOREHITS");
                ignore = e && *e && *e != '0' ? 1 : 0;
            }
            int shp, smax;
            if (kite && ignore && imoq_hp_server(&shp, &smax) >= 0) {
                continue;
            }
            if (kite) {
                apply(kite, by ? by : kite, t, p0, p1, p2);
                if ((t == 1 || t == 3) && p0 > 0) {
                    g_owner_damage += p0; // the owner's: a server has taken it off already (hp_authority)
                    g_owner_damage_age = 0;
                }
            }
        }
    }
}

// ---- Drops and loot rolls ----

float g_box_pos[3]; // the box being opened (menu.cpp: ItemBoxMenu)

// --loot-native (IMOQ_LOOT_NATIVE): rolls asked in the game's own window; else the overlay's.
bool loot_native()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_LOOT_NATIVE");
        on = e && *e && *e != '0' ? 1 : 0;
    }
    return on != 0;
}

// Rolls Kite is asked about, in the game's own window (the party menu: PC_NetRollPending), one
// after another, each until he chooses or the leader's time is up (online.cpp: 30 seconds, then
// a pass). Drops come back to back, so several can wait.
struct NativeRoll {
    int id;
    int wait; // frames since it was offered
    char name[48];
};
const int kNativeRolls = 8;
NativeRoll g_rolls_waiting[kNativeRolls];
int g_rolls_n;
bool g_roll_asked; // the party menu was opened for the first one

void drop_first_roll()
{
    if (g_rolls_n > 0) {
        g_rolls_n--;
        memmove(g_rolls_waiting, g_rolls_waiting + 1, g_rolls_n * sizeof g_rolls_waiting[0]);
        g_roll_asked = false; // the next one gets the menu of its own
    }
}

// Items won in rolls, for the game's own item menu one at a time (PC_LootMenuRequest).
const int kWon = 8;
int g_won[kWon];
int g_won_n;

int g_next_roll = 1;

// Boxes (gimtbl: Treasure 0x4000, Risky Treasure 0x8000, Wooden Box and Barrel 0x10000, a Risky
// Wooden Box 0x20000): the nearest within reach of pos in this game, or 0.
const int kBoxTypes = 0x4000 | 0x8000 | 0x10000 | 0x20000;

ccGimmick* box_at(const float* pos)
{
    if (!g_entCtrl) {
        return 0;
    }
    ccEntryObj* obj = g_entCtrl->gimHead;
    for (int i = 0; i < g_entCtrl->gimNum && obj; i++, obj = obj->next) {
        float dx = obj->pos[0] - pos[0], dy = obj->pos[1] - pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < 80.0f * 80.0f && (obj->base->type & kBoxTypes) && ccCheckTarget(obj)) {
            return (ccGimmick*)obj;
        }
    }
    return 0;
}

// Leader: a box opened by player opener (item, its name, where): offered to the players where
// the opener is (this game's own player among them if there).
void start_roll(int item, const float* pos, const char* name, int opener)
{
    int self = imoq_self_id();
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
    imoq_avatar_state at;
    bool have = false;
    if (opener == self) {
        int zone, floor, block;
        here(&zone, &floor, &block);
        at.area = game->area;
        at.zone = zone;
        at.floor = floor;
        at.block = block;
        have = true;
    }
    for (int i = 0; i < n && !have; i++) {
        if (r[i].peer == opener && r[i].has_state) {
            at = r[i].state;
            have = true;
        }
    }
    if (!have) {
        return;
    }
    int players[4];
    int count = 0;
    if (same_place(at) && !PC_ServerMode()) { // a server's Kite is nobody: never rolls
        players[count++] = self;
    }
    for (int i = 0; i < n && count < 4; i++) {
        const imoq_avatar_state& s = r[i].state;
        if (r[i].has_state && imoq_field_has(r[i].peer) && s.area == at.area && s.zone == at.zone && s.floor == at.floor && s.block == at.block) {
            players[count++] = r[i].peer;
        }
    }
    int id = g_next_roll++ & 0x7FFF;
    ps2_log("[loot] %s found: %d player(s) roll for it", name, count);
    imoq_loot_start(id, item, pos, name, players, count);
}

// This game's copy of the box at pos opens (its item is the party's roll's).
void open_copy(const float* pos)
{
    ccGimmick* box = box_at(pos);
    if (!box) {
        return;
    }
    // Opened as an ordinary box: a Risky one's trap goes off where it was opened, on its opener
    // (gmbox.cpp: boxMain invokes it on opening when gimId is 1).
    if (box->gimId == 1) {
        box->gimId = 0;
    }
    box->EntryAffect(ccPartyManager.GetMemberChar(0), 11, 0, 0, 0); // as opening it does (menu.cpp: ItemBoxMenu)
}

// Field items another player used here (useitem.cpp): the Fortune Wire disarms this game's copy
// of the box (affect 12: a Risky box becomes an ordinary one), the Fairy's Orb shows the map.
bool g_show_map; // revealing it a step a frame (WORLD_MAN::ShowMap: 1 when done)

void take_field_uses()
{
    int kind, zone, floor, block;
    float pos[3];
    while (imoq_field_take(&kind, &zone, &floor, &block, pos)) {
        int hz, hf, hb;
        here(&hz, &hf, &hb);
        if (zone != hz || floor != hf || block != hb) {
            continue;
        }
        if (kind == 0) {
            ccGimmick* box = box_at(pos);
            if (box) {
                ps2_log("[field] a party member disarmed the box here (Fortune Wire)");
                box->EntryAffect(ccPartyManager.GetMemberChar(0), 12, 0, 0, 0);
            }
        }
        else if (kind == 2) {
            ps2_log("[field] a party member used a Fairy's Orb: the map shows");
            g_show_map = true;
        }
        else if (kind == 100) { // the party is down (net_presence.cpp: forced_gate_out)
            PC_NetForceGateOut();
        }
    }
    if (g_show_map && worldman->ShowMap()) {
        g_show_map = false;
    }
}

void take_loot()
{
    imoq_loot_event e;
    while (imoq_loot_take(&e)) {
        switch (e.kind) {
        case 1: // a member opened a box
            if (imoq_field_owning() && PC_NetItemValid(e.item >> 16, e.item & 0xFFFF)) {
                start_roll(e.item, e.pos, e.name, e.from);
            }
            break;
        case 2: // offered: every copy of the box opens, and Kite is asked (the party menu)
            open_copy(e.pos);
            if (getenv("IMOQ_TEST_AUTOLOOT")) { // testing: need, at once
                ps2_log("[loot] IMOQ_TEST_AUTOLOOT: need for %s", e.name);
                imoq_loot_choose(e.id, 1);
                break;
            }
            if (loot_native() && g_rolls_n < kNativeRolls) { // else the overlay's loot window asks
                NativeRoll& r = g_rolls_waiting[g_rolls_n++];
                r.id = e.id;
                r.wait = 0;
                snprintf(r.name, sizeof r.name, "%s", e.name);
            }
            break;
        case 4: { // the result
            int self = imoq_self_id();
            ccChar* who = e.winner == self ? ccPartyManager.GetMemberChar(0) : PC_NetMemberCharOf(e.winner);
            int roll = 0, choice = 0;
            for (int i = 0; i < e.n; i++) {
                if (e.players[i] == e.winner) {
                    roll = e.rolls[i];
                    choice = e.choices[i];
                }
            }
            if (who) {
                char line[72];
                snprintf(line, sizeof line, "%s! (%s %d)", e.name, choice == 1 ? "need" : "greed", roll);
                PC_NetBubble(who, line);
            }
            if (e.winner == self && g_won_n < kWon && PC_NetItemValid(e.item >> 16, e.item & 0xFFFF)) { // (an item this game has)
                g_won[g_won_n++] = e.item; // the game's own item menu, as from a box (menu.cpp: GetItemMenu)
            }
            for (int i = 0; i < g_rolls_n; i++) { // decided before Kite chose (time up): not asked any more
                if (g_rolls_waiting[i].id == e.id) {
                    if (i == 0) {
                        drop_first_roll();
                    }
                    else {
                        g_rolls_n--;
                        memmove(g_rolls_waiting + i, g_rolls_waiting + i + 1, (g_rolls_n - i) * sizeof g_rolls_waiting[0]);
                    }
                    break;
                }
            }
            break;
        }
        }
    }
}

// ---- Circles ----

const int kOpened = 8;
float g_opened[kOpened][3]; // circles the leader opened lately (a member's open when near one)
int g_opened_n;

void take_circles()
{
    float p[3];
    while (imoq_circle_take(p)) {
        memcpy(g_opened[g_opened_n % kOpened], p, sizeof p);
        g_opened_n++;
    }
}

} // namespace

// enemy.cpp (ccEnemy::main): one of the leader's enemies, shown as the leader's game has it: 0
// to keep it, 1 when it is gone (removed then); -1 when e is an ordinary enemy.
int PC_NetEnemyMain(ccEnemy* e)
{
    Puppet* p = puppet_of(e);
    if (!p) {
        return -1;
    }
    if (!p->alive) {
        p->e = 0;
        return 1;
    }
    const imoq_enemy& t = p->target;
    float dx = t.pos[0] - e->pos[0], dy = t.pos[1] - e->pos[1];
    wrap_delta(&dx, &dy); // the leader's copy of the point nearest this one
    if (!p->placed || dx * dx + dy * dy > kSnap * kSnap) {
        if (p->placed) {
            static int logged;
            if (logged++ < 10) {
                ps2_log("[combat] the leader's enemy %d is %.0f away from where it shows: put there", p->id, sqrtf(dx * dx + dy * dy));
            }
        }
        for (int k = 0; k < 3; k++) {
            e->pos[k] = t.pos[k];
        }
        p->placed = true;
    }
    else { // toward the leader's, smoothing its updates (about every other frame)
        e->pos[0] += dx * 0.5f;
        e->pos[1] += dy * 0.5f;
        e->pos[2] += (t.pos[2] - e->pos[2]) * 0.5f;
    }
    e->dirc[2] = t.dir;
    // Its copy of the point nearest Kite, as every object takes each frame (gmcircle.cpp,
    // fellow.cpp): the leader's game keeps the copy nearest its own Kite, which the health bar and
    // the attack range would otherwise use, a field's size away.
    ccTransPosW2P(e->posP, e->pos);
    ccTransPosP2W(e->pos, e->posP);
    e->HP = t.hp;
    e->maxHP = t.maxhp;
    e->eParam.PP = t.pp; // when Data Drain is offered here (menu.cpp reads PPcount)
    e->eParam.PPcount = t.ppcount;
    e->condition.dead = t.dead;
    if (!t.dead) {
        if (t.conditions != p->shown_conditions) {
            ps2_log("[combat] the leader's enemy %d: conditions %08x", p->id, t.conditions);
            p->shown_conditions = t.conditions;
        }
        set_cond_bits(e, t.conditions);
    }
    e->anmNum = t.anim;
    if (!t.dead && !e->cmndFlag && !ccCheckTarget(e)) {
        ccEntryCmnd(e); // a target while the leader's lives (entctrl.cpp: routine does so too)
    }
    e->animEnemy();
    if (e->dispSW) {
        e->dispEnemy();
    }
    return 0;
}

// gmcircle.cpp (ccMagicCircle::main): whether circle c opens, near being the game's own rule
// (Kite close by). In a party the leader's also open for a member close by, and say so; a
// member following the leader's enemies opens its own only when the leader's at that spot has.
int PC_StoryPlayersTargetable(); // net_story.cpp

int PC_NetCircleOpen(ccEntryObj* c, int near)
{
    if (PC_ServerMode()) {
        // A server's Kite is nobody (off the target list, which the game's rule asks for): a circle
        // opens when a player comes near (plDist: server_world.cpp, PC_ServerNearest), and the
        // players' copies of it open with it.
        // The game's rule asks for Kite on the target list too: the players open one only when the
        // story would have him on it (net_story.cpp: an event holding the scene takes him off; the
        // tutorial's circle waits for him to be put back and walk to it).
        if (c->plDist > kNear || !PC_StoryPlayersTargetable()) {
            return 0;
        }
        imoq_circle_open(c->pos);
        return 1;
    }
    if (!imoq_online_active() || !shared() || !in_field()) {
        return near;
    }
    if (imoq_field_owning()) {
        if (!near && member_here(c->pos, kNear)) {
            near = 1;
        }
        if (near) {
            imoq_circle_open(c->pos);
        }
        return near;
    }
    if (!g_mirror) {
        return near;
    }
    take_circles();
    int n = g_opened_n < kOpened ? g_opened_n : kOpened;
    for (int i = 0; i < n; i++) {
        float dx = g_opened[i][0] - c->pos[0], dy = g_opened[i][1] - c->pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < 200.0f * 200.0f) {
            ps2_log("[combat] the leader opened the circle here: opening it");
            return 1;
        }
    }
    return 0;
}

// entctrl.cpp (ccEntryCtrl::entryEnemy): whether this game makes no enemies of its own now (a
// member following the leader's fight), but for the leader's own as puppets.
int PC_NetEnemyBlocked()
{
    return g_mirror && !g_making ? 1 : 0;
}

// entctrl.cpp (ccEntryObj::routine): how far an object is from the nearest player, given its
// distance from Kite. The game wakes, shows and opens things by their distance from Kite (frozen
// beyond 10000, magic circles open within 3000); a party leader's game runs the field for its
// members too, so for it the nearest player here counts, Kite or a member.
float PC_NetNearestPlayer(float* pos, float dist)
{
    if (PC_ServerMode()) { // a server's Kite is nobody: its players are (server_world.cpp)
        return PC_ServerNearest(pos);
    }
    if (!imoq_online_active() || !shared() || !imoq_field_owning() || !in_field()) {
        return dist;
    }
    for (int i = 0; i < g_member_n; i++) {
        float dx = g_member_pos[i][0] - pos[0], dy = g_member_pos[i][1] - pos[1];
        wrap_delta(&dx, &dy);
        float d = sqrtf(dx * dx + dy * dy);
        dist = d < dist ? d : dist;
    }
    return dist;
}

// common.cpp (ccChar::EntryAffect): a hit (type t, parameters p0-p2) on target by by, as the game
// computed it. 1 when it isn't applied here:
//   a member's on one of the leader's enemies goes to the leader (the damage shown here at once);
//   a puppet's own (from its animations) never lands, only the leader's sent hits do.
// The leader's game sends the hits on a member's party member to that member, whose Kite takes
// them, and only shows them land (the number and mark): its HP is the player's.
int PC_NetAffect(ccChar* target, ccChar* by, int t, int p0, int p1, int p2)
{
    if (PC_ServerMode() && !g_applying) {
        // A server: a hit on a player's proxy goes to that player, whose game lands it on Kite (as a
        // leader's on a member's); its own Kite takes none; the rest land here.
        static int strong = -1; // --debug-strong on a server: enemies' hits on players do nothing (testing)
        if (strong < 0) {
            const char* e = getenv("IMOQ_DEBUG_STRONG");
            strong = e && *e && *e != '0' ? 1 : 0;
        }
        if (strong && (t == 1 || t == 3) && p0 > 0 && !(by && (by->base->type & 7))) {
            p0 = 0;
        }
        int peer = PC_ServerHit(target, by, t, p0); // (it takes the HP off the player's, which the server keeps)
        static int stopped[16]; // a boss holding the party (5 stop, 6 go: each frame while it does): once each
        if (peer >= 0 && peer < 16 && (t == 5 || t == 6)) {
            if (stopped[peer] == t) {
                return 1;
            }
            stopped[peer] = t;
        }
        if (peer >= 0) {
            imoq_affect_send(peer, sent_id(by), t, p0, p1, p2);
        }
        return peer == -1 ? 0 : 1;
    }
    if (!g_applying && !PC_ServerMode()) {
        note_claim(target, t, p0); // Kite's own heals and revivals (applied ones note theirs in apply)
    }
    if (g_applying || !imoq_online_active() || !shared() || !in_field()) {
        return 0;
    }
    // Another player's party member's own: their actions replayed here (net_actions.cpp), and its
    // poison and regeneration. That player's game works them out and sends what lands; a tick
    // only shows.
    if (PC_NetMemberPeerOf(by) >= 0 || PC_NetNpcCopy(by)) {
        if (target == by && (t == 3 || t == 9)) {
            show_hit(target, by, t, p0);
        }
        return 1;
    }
    bool lead = imoq_field_owning();
    ccChar* boss = boss_char();
    if (!lead && boss && imoq_field_owner() >= 0 && (target == boss || by == boss)) {
        // The story's boss: this game's copy shows the owner's. Kite's hits (and a Data Drain) go
        // to the owner's; its own hits, and other characters' on it here, don't land.
        if (target == boss && by == ccPartyManager.GetMemberChar(0)) {
            imoq_affect_send(-1, kBossId, t, p0, p1, p2);
            show_hit(target, by, t, p0);
            static int logged;
            if (logged++ < 20) {
                ps2_log("[combat] a hit on the owner's boss sent: type %d, %d", t, p0);
            }
        }
        return 1;
    }
    if (!lead && g_mirror) {
        Puppet* p = puppet_char(target);
        if (p) {
            if (t == 13) {
                // Data Drain: the leader's enemy becomes its drained one there, and the drained
                // one comes here as a puppet; this game plays the scene and gives its rewards
                // (menu.cpp: DataDrainMenu reads the puppet's enemy entry, the same as the leader's).
                ps2_log("[combat] Data Drain on the leader's enemy %d", p->id);
                p->draining = true;
            }
            // The protection is worn where the hit is worked out (common.cpp: CalcBattleDamage, on
            // this puppet just now); the leader's own isn't, unless told: by how much, or broken.
            ccEnemy* e = p->e;
            if (e->eParam.PPcount > p->target.ppcount) {
                imoq_affect_send(-1, p->id, kProtect, 0, 1, 0);
            }
            else if (e->eParam.PP > p->target.pp) {
                imoq_affect_send(-1, p->id, kProtect, e->eParam.PP - p->target.pp, 0, 0);
            }
            imoq_affect_send(-1, p->id, t, p0, p1, p2);
            static int logged;
            if (logged++ < 20) {
                ps2_log("[combat] a hit on the owner's enemy %d sent: type %d, %d", p->id, t, p0);
            }
            show_hit(target, by, t, p0);
            return 1;
        }
        if (puppet_char(by)) {
            return 1;
        }
    }
    // On a copy of the leader's NPC party member (a member's heal, buff or revival): to the leader,
    // whose NPC takes it; here it only shows (its HP and conditions are the leader's game's).
    int npc = PC_NetNpcCopy(target);
    if (npc) {
        if (t == 20) { // with the HP the revival gave, as for a player below
            p0 = target->HP;
            p2 = target->maxHP;
        }
        imoq_affect_send(imoq_party_leader(), npc, kOnNpc + t, p0, p1, p2); // the NPC is the leader's
        show_hit(target, by, t, p0);
        return 1;
    }
    // On another player's party member (an enemy's hit, a heal, a resurrection): to that player,
    // whose Kite takes it; here it only shows (their HP, deaths and conditions are their game's).
    int peer = PC_NetMemberPeerOf(target);
    if (peer >= 0) {
        if (t == 20) {
            // A revival sets the HP itself first (skill.cpp: Resurrect, then affect 20): with it, the
            // HP it gave, out of the most (p0 is unused for it, p2 too).
            p0 = target->HP;
            p2 = target->maxHP;
        }
        imoq_affect_send(peer, lead ? sent_id(by) : 0, t, p0, p1, p2);
        show_hit(target, by, t, p0);
        return 1;
    }
    if (lead) {
        show_to_members(sent_id(target), t, p0, -1); // on one of its enemies (0: not one)
    }
    return 0;
}

// net_actions.cpp: an enemy as the party numbers it (the leader's number; a member's puppets carry
// it), 0 if it isn't one; and the enemy here with that number, 0 if none.
int PC_NetEnemyRef(ccChar* c)
{
    if (!c || !shared()) {
        return 0;
    }
    if (imoq_field_owning()) {
        return sent_id(c);
    }
    Puppet* p = puppet_char(c);
    return p ? p->id : 0;
}

ccChar* PC_NetEnemyByRef(int id)
{
    if (!id || !shared()) {
        return 0;
    }
    if (imoq_field_owning()) {
        return (ccChar*)sent_obj(id);
    }
    Puppet* p = puppet_id(id);
    return p ? (ccChar*)p->e : 0;
}

// skill.cpp (_ccSkillModifyCondition, through net_actions.cpp): a hit from the network is being
// applied now.
int PC_NetApplyingHit()
{
    return g_applying ? 1 : 0;
}

// enemy.cpp (affectEnemy): the leader's enemy e shrugged a hit off and showed its shield; each
// member's copy of it shows it too (their hits on it only show at once, without the defence's
// test, which the leader's enemy, debuffs and all, has).
void PC_NetEnemyShield(ccEnemy* e, int kind)
{
    if (!imoq_online_active() || !shared() || !imoq_field_owning() || !in_field()) {
        return;
    }
    int id = sent_id(e);
    if (!id) {
        return;
    }
    int mem[4];
    int n = imoq_field_players(mem, 4);
    for (int i = 0; i < n; i++) {
        imoq_affect_send(mem[i], id, kShield, kind, 0, 0);
    }
}

extern "C" int PC_ServerPeerOf(void* c); // server_world.cpp

// enemy.cpp (ccEnemy::actions, as its death ends): the leader's enemy e has died and given out its
// experience; each member here gets theirs from its own game, as for its own kill.
void PC_NetEnemyKilled(ccEnemy* e)
{
    if (imoq_server_role() == 2) { // an instance's scripts hear of it (on("kill"): the last to hit it, if a player)
        imoq_script_kill(e->eneId, PC_ServerPeerOf(e->affectPerson), e->pos);
    }
    if (!imoq_online_active() || !shared() || !imoq_field_owning() || !in_field()) {
        return;
    }
    int id = sent_id(e);
    if (!id) {
        return;
    }
    int mem[4];
    int n = imoq_field_players(mem, 4);
    for (int i = 0; i < n; i++) {
        imoq_affect_send(mem[i], id, kKilled, 0, 0, 0);
    }
}

// entctrl.cpp (entryEnemyObject, entryCircleObject): the leader's game left an item (an enemy's
// drop, a circle's): each member gets one there too, its own to open.
void PC_NetDropped(ccEntryParam* ep)
{
    if (!imoq_online_active() || !shared() || !imoq_field_owning() || !in_field() || !member_here(0, 0)) {
        return;
    }
    imoq_drop d;
    memset(&d, 0, sizeof d);
    d.type = (short)ep->type;
    d.id = (short)ep->id;
    d.entRoot = (short)ep->entRoot;
    for (int k = 0; k < 4; k++) {
        d.param[k] = (int)ep->param[k];
    }
    for (int k = 0; k < 3; k++) {
        d.pos[k] = ep->pos[k];
    }
    d.dir = ep->dirc[2];
    imoq_drop_send(&d);
}

// menu.cpp (ItemBoxMenu): the box being opened, then its item (category << 16 | id). A drop the
// party shares is rolled for (the overlay's loot window): 1, and the menu gives nothing now.
void PC_NetLootBox(ccChar* box)
{
    for (int k = 0; k < 3; k++) {
        g_box_pos[k] = box->pos[k];
    }
}

int PC_NetLootOpened(int item)
{
    if (!imoq_online_active() || !shared() || !in_field()) {
        return 0;
    }
    // Every box: the leader's drops are in every game, and the field's own are laid out alike in
    // each (fieldrand, seeded by the keywords: the same spot, contents and trap).
    const char* name = ccGetItemName(item >> 16, item & 0xFFFF);
    if (imoq_field_owning()) {
        start_roll(item, g_box_pos, name ? name : "?", imoq_self_id());
    }
    else {
        imoq_loot_request(0, item, g_box_pos, name ? name : "?");
    }
    return 1;
}

// useitem.cpp: a field item used here (its id in category 13: 0 Fortune Wire on the box at pos,
// 2 Fairy's Orb), for the rest of the party there.
void PC_NetFieldItem(int id, float* pos)
{
    if (!imoq_online_active() || !imoq_party_in() || !in_field()) {
        return;
    }
    int zone, floor, block;
    here(&zone, &floor, &block);
    imoq_field_send(id, zone, floor, block, pos);
}

// net_party.cpp (PC_InviteMenuRequest): the party menu, once, for a roll to choose in.
int PC_NetRollAsk()
{
    for (int i = 0; i < g_rolls_n; i++) {
        g_rolls_waiting[i].wait++;
    }
    while (g_rolls_n > 0 && g_rolls_waiting[0].wait > 30 * 60) {
        drop_first_roll(); // the leader has passed for us by now
    }
    if (g_rolls_n == 0 || g_roll_asked) {
        return 0;
    }
    g_roll_asked = true;
    return 9;
}

// menu.cpp (PartyMenu): a roll to choose in (1), its question (three lines), and the choice
// (1 need, 2 greed, 3 pass).
int PC_NetRollPending()
{
    return g_rolls_n > 0 ? 1 : 0;
}

void PC_NetRollQuestion(char* str)
{
    if (g_rolls_n > 1) {
        snprintf(str, 96, "Roll for the item? (%d more)\n%s\nNeed beats greed.", g_rolls_n - 1, g_rolls_waiting[0].name);
    }
    else {
        snprintf(str, 96, "Roll for the item?\n%s\nNeed beats greed.", g_rolls_n ? g_rolls_waiting[0].name : "");
    }
}

void PC_NetRollChoose(int choice)
{
    if (g_rolls_n == 0) {
        return;
    }
    ps2_log("[loot] %s: %s", g_rolls_waiting[0].name, choice == 1 ? "need" : choice == 2 ? "greed" : "pass");
    imoq_loot_choose(g_rolls_waiting[0].id, choice);
    drop_first_roll();
}

// gamectrl.cpp: the item menu (29) for an item won in a roll, once Kite is free.
int PC_LootMenuRequest()
{
    if (g_won_n == 0 || !ccMenu) {
        return 0;
    }
    ccMenu->itemNum = g_won[0];
    g_won_n--;
    memmove(g_won, g_won + 1, g_won_n * sizeof g_won[0]);
    return 29;
}

// gmcircle.cpp: whether an opened circle's enemies come from this game (not a member's
// following the leader's: those come from the leader).
int PC_NetCircleSpawns()
{
    return g_mirror ? 0 : 1;
}

// net_presence.cpp (PC_NetFrame), each frame.
void PC_NetEnemiesFrame()
{
    static int frame;
    frame++;
    boss_char(); // (logs a boss starting)
    forget_all_on_move();
    if (imoq_online_active() && in_field()) {
        test_hits(); // the testing switches (a player's game, an owner's, or one alone)
    }
    if (!imoq_online_active() || !in_field() || !shared()) {
        g_member_n = 0;
        if (g_mirror) {
            g_mirror = false;
            drop_all();
        }
        g_opened_n = 0;
        return;
    }
    if (imoq_field_owning()) {
        refresh_members();
        if (member_here(0, 0) && imoq_net_pace(IMOQ_PACE_ENEMIES)) { // (20 a second by the clock)
            lead();
        }
        send_boss(frame);
        // Tests: IMOQ_TEST_LOOT=N, a roll for a Health Drink (category 10, id 0) every N frames
        // while a member is here, as if Kite opened a box (docs/testing.md).
        static const int test_loot = getenv("IMOQ_TEST_LOOT") ? atoi(getenv("IMOQ_TEST_LOOT")) : 0;
        if (test_loot > 0 && frame % test_loot == 0 && member_here(0, 0)) {
            ccChar* kite = ccPartyManager.GetMemberChar(0);
            const char* name = ccGetItemName(10, 0);
            if (kite) {
                start_roll(10 << 16, kite->pos, name ? name : "?", imoq_self_id());
            }
        }
        take_affects();
        take_loot();
        take_field_uses();
        return;
    }
    take_circles();
    follow();
    take_affects();
    follow_boss();
    hp_authority();
    cond_authority();
    take_loot();
    take_field_uses();
    // IMOQ_TEST_OPENBOX=1 (testing): a box within reach is opened as the item menu opens one
    // (menu.cpp: ItemBoxMenu, PC_NetLootBox and PC_NetLootOpened), with a Spiral Edge in it.
    static int openbox = -1;
    if (openbox < 0) {
        const char* e = getenv("IMOQ_TEST_OPENBOX");
        openbox = e && *e && *e != '0' ? 1 : 0;
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (openbox && kite && frame % 60 == 0) {
        ccGimmick* box = box_at(kite->pos);
        static ccGimmick* opened;
        if (!box) {
            ccEntryObj* obj = g_entCtrl->gimHead;
            for (int i = 0; i < g_entCtrl->gimNum && obj && !box; i++, obj = obj->next) {
                float dx = obj->pos[0] - kite->pos[0], dy = obj->pos[1] - kite->pos[1];
                if (dx * dx + dy * dy < 600.0f * 600.0f && (obj->base->type & kBoxTypes) && ccCheckTarget(obj)) {
                    box = (ccGimmick*)obj;
                }
            }
        }
        if (box && box != opened) {
            opened = box;
            ps2_log("[loot] IMOQ_TEST_OPENBOX: opening the box at %.0f %.0f", box->pos[0], box->pos[1]);
            PC_NetLootBox(box);
            PC_NetLootOpened((0 << 16) | 60);
        }
    }
    imoq_drop d;
    while (imoq_drop_take(&d)) {
        if (!g_mirror) {
            continue;
        }
        if (!PC_NetEntryValid(d.type, d.id)) {
            ps2_log("[combat] the leader's game left an entity this game doesn't have (type %d, %d): left out", d.type, d.id);
            continue;
        }
        ccEntryParam ep;
        ep.type = d.type;
        ep.id = d.id;
        ep.area = g_entCtrl->area;
        ep.areaNum = g_entCtrl->areaNum;
        ep.floor = g_entCtrl->floor;
        ep.block = g_entCtrl->block;
        ep.entRoot = d.entRoot;
        ep.land = 0; // where the leader's landed
        for (int k = 0; k < 4; k++) {
            ep.param[k] = d.param[k];
        }
        for (int k = 0; k < 3; k++) {
            ep.pos[k] = d.pos[k];
        }
        ep.pos[3] = 1.0f;
        ep.dirc[2] = d.dir;
        ps2_log("[combat] the leader's game left an item (type %d, %d): one here too", d.type, d.id);
        g_entCtrl->entryObject(&ep);
    }
}
