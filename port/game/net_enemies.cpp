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
#include "../include/pc_input.h"
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/enemy.h"
#include "source/event.h"
#include "source/enetable.h"
#include "source/player.h"
#include "source/world.h"
#include "source/world_man.h"
#include <cstring>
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
#include "source/skilltbl.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "math.h"
#include "pc_loc.h"
#include "../net/presence.h"

float ccLandHitCheck(float* pos, unsigned int mask); // hit.cpp
void PC_HitDump(); // fieldgen_dump.cpp (IMOQ_TEST_HITDUMP)

extern "C" int PC_NetItemValid(int category, int id); // net_valid.cpp: bounds for what other games send
extern "C" int PC_NetEntryValid(int type, int id);

extern "C" void ps2_log(const char* fmt, ...);
int PC_CondAside();                                  // port/game/net_actions.cpp: a scene or a spring has them set aside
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

int PC_StorySceneStarts(); // evmng.cpp: scenes started
void PC_BossBarsOff(ccBoss* b, int next); // boss.cpp
int PC_BossInAttackScene(ccBoss* b);        // boss.cpp

namespace {
bool test_pay(ccChar* kite, int skill); // (below)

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

// Kite's own AI party member in party slot 1 or 2 (BlackRose and the rest: not another player,
// nor a copy of the party leader's NPC member), else null.
ccChar* own_ai(int slot)
{
    if (slot < 1 || slot > 2) {
        return nullptr;
    }
    ccChar* c = ccPartyManager.GetMemberChar(slot);
    if (!c || c == ccPartyManager.GetMemberChar(0) || !c->personality || PC_NetMemberPeerOf(c) >= 0 || PC_NetNpcCopy(c)) {
        return nullptr;
    }
    return c;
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
ccChar* g_ai_by[kMax]; // mmo-server: the AI party member of Kite's whose hit on puppet i went last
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
    if (ccChar* kite = ccPartyManager.GetMemberChar(0)) { // (the copy nearest Kite)
        float dx = t.pos[0] - kite->pos[0], dy = t.pos[1] - kite->pos[1];
        wrap_delta(&dx, &dy);
        ep.pos[0] = kite->pos[0] + dx;
        ep.pos[1] = kite->pos[1] + dy;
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
// which a freed enemy never has.) A scene loaded anew at the same place is one too: a step may reload
// the room Kite is in (0x82: G213.11, whose enemies' deaths then crashed the game, 2026-12-22).
void forget_all_on_move()
{
    static int last[6] = { -2, -2, -2, -2, -2, -2 };
    if (!game || !worldman) {
        return;
    }
    int now[6] = { game->area, game->GetField(), 0, 0, 0, PC_StorySceneStarts() }; // (here's zone is the keywords, the same in an event area)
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

// IMOQ_TEST_AUTOHIT: whether a player could swing at t now. ccChar::CalcBattleDamage gives a miss at
// once when either side isn't on a target list, or is down, and a game in debug mode takes even a miss
// as the most damage: a test that swung regardless kept a hidden boss flinching, its fight stuck. Says why not.
bool test_can_hit(ccChar* kite, ccChar* t)
{
    static int logged;
    bool kl = ccCheckTarget(kite), tl = ccCheckTarget(t);
    if (kl && tl && kite->condition.dead <= 1 && !t->condition.dead) {
        return true;
    }
    if (logged++ < 60) {
        float dx = t->pos[0] - kite->pos[0], dy = t->pos[1] - kite->pos[1];
        ps2_log("[combat] IMOQ_TEST_AUTOHIT: no hit possible: Kite %s, dead %d, HP %d; %s %s, dead %d, %.0f away", kl ? "listed" : "not listed", kite->condition.dead,
            kite->HP, t->base && t->base->name ? t->base->name : "the target", tl ? "listed" : "not listed", t->condition.dead, sqrtf(dx * dx + dy * dy));
    }
    return false;
}

ccChar* boss_char();

// IMOQ_TEST_AUTOHIT accepts 1 or a comma-separated list of skill IDs.
void apply(ccChar* target, ccChar* by, int t, int p0, int p1, int p2); // (below)

// IMOQ_TEST_DOWN=1 (testing): the first time a server's enemy comes within 800 of Kite, he
// takes a hit of all his HP from it, once, so his AI party members fight on alone.
void test_down()
{
    static int on = -1;
    static bool done;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_DOWN");
        on = e && *e && *e != '0' ? 1 : 0;
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (!on || done || !kite || kite->condition.dead || kite->HP <= 0 || !imoq_owner_is_server() || game->request[0]) {
        return;
    }
    for (Puppet& p : g_pup) {
        if (!p.e || !p.alive || p.target.dead) {
            continue;
        }
        float dx = p.e->pos[0] - kite->pos[0], dy = p.e->pos[1] - kite->pos[1];
        if (dx * dx + dy * dy < 800.0f * 800.0f) {
            done = true;
            ps2_log("[combat] IMOQ_TEST_DOWN: enemy %d is near: Kite goes down (HP %d)", p.id, kite->HP);
            apply(kite, (ccChar*)p.e, 1, kite->HP, -1, 0);
            return;
        }
    }
}

void test_hits()
{
    static int autohit = -1;
    static int skills[16], nskills, next_skill;
    if (autohit < 0) {
        const char* e = getenv("IMOQ_TEST_AUTOHIT");
        autohit = e && *e && *e != '0' ? 1 : 0;
        for (const char* c = e; autohit && c && *c && nskills < 16;) {
            int id = atoi(c);
            if (id > 0 && id < ccGetSkillCount()) {
                skills[nskills++] = id;
            }
            c = strchr(c, ',');
            c = c ? c + 1 : 0;
        }
        if (!nskills) {
            skills[nskills++] = 1;
        }
    }
    int skill = skills[next_skill % nskills];
    // IMOQ_TEST_AUTOHIT_WAIT=N: the hits start N frames after the owner's enemies first come near,
    // so they have time to hit back (for recording their hits on a server).
    static int wait = -1, near_frames;
    if (wait < 0) {
        const char* e = getenv("IMOQ_TEST_AUTOHIT_WAIT");
        wait = e && *e ? atoi(e) : 0;
    }
    // IMOQ_TEST_GOTO=X_Y,X_Y,... (testing, mmo-server milestone 4c): Kite stands 1000 east of each
    // spot in turn for 20 seconds (a Magic Portal's, to open it), from the first time the owner's
    // enemies come; meanwhile IMOQ_TEST_AUTOHIT swings only at what is in reach.
    static float go[16][2];
    static int ngo = -1, go_next, go_frames;
    if (ngo < 0) {
        ngo = 0;
        for (const char* c = getenv("IMOQ_TEST_GOTO"); c && *c && ngo < 16;) {
            const char* u = strchr(c, '_');
            if (!u) {
                break;
            }
            go[ngo][0] = (float)atof(c);
            go[ngo][1] = (float)atof(u + 1);
            ngo++;
            c = strchr(c, ',');
            c = c ? c + 1 : 0;
        }
    }
    static int tick;
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    bool going = false;
    if (kite && go_next < ngo) {
        bool any = false;
        for (int i = 0; i < kMax && !any; i++) {
            any = g_pup[i].e != 0;
        }
        if (any || go_frames) {
            going = true;
            if (go_frames % 600 == 0) {
                // (the draw window follows Kite's steps, and with it the near objects' walls)
                worldman->AddCenter(go[go_next][0] + 1000.0f - kite->pos[0], go[go_next][1] - kite->pos[1]);
                kite->pos[0] = go[go_next][0] + 1000.0f;
                kite->pos[1] = go[go_next][1];
                kite->pos[2] = ccLandHitCheck(kite->pos, 0x20000002);
                ps2_log("[combat] IMOQ_TEST_GOTO: Kite at %.0f,%.0f", kite->pos[0], kite->pos[1]);
            }
            if (++go_frames % 600 == 0) {
                go_next++;
            }
        }
    }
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
        float reach = 250.0f;
        if (best) {
            float r = ccGetSkillParam(skill)->triggerRange + best->e->base->width - 100.0f;
            reach = r > reach ? r : reach;
        }
        if (best && going && bd > 250.0f * 250.0f) {
            // (standing at an IMOQ_TEST_GOTO spot: only what is in reach)
        }
        else if (best && near_frames < wait) {
            near_frames += 45;
        }
        else if (best && bd > reach * reach) {
            // The mmo server refuses hits from out of reach (a ranged enemy keeps away), and one far
            // off isn't on the target list: Kite steps beside it first, and swings next time, once his
            // place has reached it (within the skill's own reach, as the server judges it, less some
            // for his lag).
            float d = sqrtf(bd), dx = kite->pos[0] - best->e->pos[0], dy = kite->pos[1] - best->e->pos[1];
            worldman->AddCenter(best->e->pos[0] + dx / d * 150.0f - kite->pos[0], best->e->pos[1] + dy / d * 150.0f - kite->pos[1]);
            kite->pos[0] = best->e->pos[0] + dx / d * 150.0f;
            kite->pos[1] = best->e->pos[1] + dy / d * 150.0f;
            kite->pos[2] = ccLandHitCheck(kite->pos, 0x20000002);
        }
        else if (best && !imoq_owner_is_server() && !test_can_hit(kite, best->e)) {
            // (not now)
        }
        else if (best && !test_pay(kite, skill)) {
            next_skill++; // (not enough SP for it now)
        }
        else if (best && (ccGetSkillParam(skill)->type & 0x30000)) {
            // a condition skill (mmo-server 4g): cast as the game casts it on the puppet, whose
            // condition hit goes to the owner (kAffect 0x11/0x12)
            int n = ccSkillModifyCondition(kite, best->e, skill, 0, 0);
            ps2_log("[combat] IMOQ_TEST_AUTOHIT: condition skill %d on the owner's enemy %d: %d took", skill, best->id, n);
            next_skill++;
        }
        else if (best) {
            best->e->EntryAffect(kite, 1, kite->CalcBattleDamage(best->e, skill, 1.0f, -1), skill, 0);
            next_skill++;
        }
        else if (ccChar* b = boss_char()) { // (the story's boss: milestone 6d)
            if (imoq_owner_is_server() || test_can_hit(kite, b)) {
                b->EntryAffect(kite, 1, kite->CalcBattleDamage(b, skill, 1.0f, -1), skill, 0);
                next_skill++;
            }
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

// mmo-server (docs/mmo-server.md): a server owner learns which enemy kinds this field loaded, once
// per owner and place, as the following starts. (A field left empty closes, and its next copy has
// the same number here: told apart by its coming into view, or it was never laid out.)
// Only those kinds can be shown here.
void send_kinds()
{
    static int sent_owner = -1, sent_came, sent_zone, sent_floor, sent_block;
    int owner = imoq_field_owner(), came = imoq_field_owner_came();
    int hz, hf, hb;
    here(&hz, &hf, &hb);
    if (owner == sent_owner && came == sent_came && hz == sent_zone && hf == sent_floor && hb == sent_block) {
        return;
    }
    if (!imoq_owner_is_server()) {
        return;
    }
    // each: the kind, then which of its animations 0-10 it has (a name in its table: the game
    // only uses an attack whose animation is named, ccEnemy::initSkillList)
    short kinds[2 * 64];
    int n = 0;
    for (int i = 0; i < 0x12F && n < 64; i++) {
        if (enemyTbl[i].entry.func && enemyTbl[i].entry.ccsc) {
            unsigned mask = 0;
            for (int a = 0; a <= 10; a++) {
                if (enemyTbl[i].entry.anm && enemyTbl[i].entry.anm[a][0]) {
                    mask |= 1u << a;
                }
            }
            kinds[2 * n] = (short)i;
            kinds[2 * n + 1] = (short)mask;
            n++;
        }
    }
    float w = worldman ? worldman->maxx - worldman->minx : 0.0f, h = worldman ? worldman->maxy - worldman->miny : 0.0f;
    // what the story makes of the layout (world_man.cpp, world.cpp): the crisis and a hacked field
    int hacked = worldman && worldman->world ? worldman->world->isHacked : 0;
    int story = (saveData->crisis == 1 ? 1 : 0) | ((hacked & 0xF) << 4);
    // a dungeon's layout also needs the volume (the room sizes' odds) and which of the field's
    bool in_dungeon = game->area == 2;
    if (imoq_field_kinds(hz, hf, hb, w, h, kinds, n, story, in_dungeon ? volumeNum : -1, in_dungeon ? game->dungeon : -1)) {
        ps2_log("[combat] told the server this field's %d enemy kinds (the field %.0f by %.0f; crisis %d, hacked %d)", n, w, h, story & 1, hacked);
        sent_owner = owner;
        sent_came = came;
        sent_zone = hz;
        sent_floor = hf;
        sent_block = hb;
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
    send_kinds();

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
// mmo-server (milestone 7f): its actions (kBossAct), its Data Drain on Kite (kBossDrain), a
// skill it casts (kBossSkill) and which way it faces (kBossFace). A copy following a server's
// boss takes its actions only from there.
const int kBossAct = 6002;
const int kBossDrain = 6003;
const int kBossSkill = 6004;
const int kBossFace = 6005;
const int kBossGauge = 6006;
// What the server's boss decided, for the copy to show (p0 the kind, p1 its value: boss.rs
// `hint`): 1 its target, the rest the boss's own (boss02.cpp PC_BossHint).
const int kBossHint = 6007;
// Magus's leaf p0 took the server's order p1 (boss03.cpp PC_Boss03Leaf); a hit on leaf n goes to
// the server as one on kBossId + 1 + n, and its number comes back on that id.
const int kBossLeaf = 6008;
const int kLeaves = 12;
// Where the server's boss's part is (on kBossId + 1 + n: x, y, z): Corbenik's Seekers
// (boss08_c.cpp PC_Boss08CPart).
const int kBossPart = 6009;
float g_boss_yaw;
bool g_boss_faced;
// The boss the mmo server says it runs (its state or an action came for it). One it doesn't (not
// ported yet) is this game's, as offline: its own decisions, Kite's hits landing here.
ccChar* g_server_boss;
} // namespace
void PC_Boss02Hint(ccTscb* t, int kind, int a); // boss02.cpp
void PC_Boss03Leaf(ccTscb* t, int n, int what); // boss03.cpp
void PC_Boss03Hint(ccTscb* t, int kind, int a);
void PC_Boss04Hint(ccTscb* t, int kind, int a);
int PC_Boss03LeafOf(ccTscb* t, ccChar* c);
ccChar* PC_Boss03LeafChar(ccTscb* t, int n);
void PC_Boss05Hint(ccTscb* t, int kind, int a);
int PC_Boss05PartOf(ccTscb* t, ccChar* c);
ccChar* PC_Boss05PartChar(ccTscb* t, int n);
void PC_Boss05Sync(ccTscb* t);
void PC_Boss06Hint(ccTscb* t, int kind, int a);
void PC_Boss07Hint(ccTscb* t, int kind, int a);
void PC_Boss08Hint(ccTscb* t, int kind, int a);  // boss08.cpp (Corbenik)
void PC_Boss08BHint(ccTscb* t, int kind, int a); // boss08_b.cpp (its second stage)
void PC_Boss08Leaf(ccTscb* t, int n, int what);
int PC_Boss08PartOf(ccTscb* t, ccChar* c);
ccChar* PC_Boss08PartChar(ccTscb* t, int n);
void PC_Boss08CLeaf(ccTscb* t, int n, int what); // boss08_c.cpp (its last stage)
void PC_Boss08CPart(ccTscb* t, int n, float x, float y, float z);
void PC_Boss08CHint(ccTscb* t, int kind, int a);
int PC_Boss08CPartOf(ccTscb* t, ccChar* c);
ccChar* PC_Boss08CPartChar(ccTscb* t, int n);
void PC_KyviaLeaf(ccTscb* t, int n, int what); // kyviaCore.cpp (Kyvia's core and minions)
void PC_Kyvia02Hint(ccTscb* t, int kind, int a); // kyvia02.cpp (its thunderbolt)
void PC_Kyvia03Hint(ccTscb* t, int kind, int a); // kyvia03.cpp
void PC_Kyvia04Hint(ccTscb* t, int kind, int a); // kyvia04.cpp (its thunderbolt, its core's points)
void PC_KyviaPart(ccTscb* t, int n, float x, float y, float z);
int PC_KyviaPartOf(ccTscb* t, ccChar* c);
ccChar* PC_KyviaPartChar(ccTscb* t, int n);
namespace {
bool g_boss_net_change;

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

// Which part of the story's boss c is (Magus's leaf, Gorre's brother, Corbenik's seed or Seeker: -1 none), and part n.
int boss_part_of(ccChar* c)
{
    if (!boss_char()) {
        return -1;
    }
    int n = PC_Boss03LeafOf(eventMng->bossTscb, c);
    if (n < 0) {
        n = PC_Boss05PartOf(eventMng->bossTscb, c);
    }
    if (n < 0) {
        n = PC_Boss08PartOf(eventMng->bossTscb, c);
    }
    if (n < 0) {
        n = PC_Boss08CPartOf(eventMng->bossTscb, c);
    }
    return n >= 0 ? n : PC_KyviaPartOf(eventMng->bossTscb, c);
}

ccChar* boss_part_char(int n)
{
    if (!boss_char()) {
        return 0;
    }
    ccChar* c = PC_Boss03LeafChar(eventMng->bossTscb, n);
    if (!c) {
        c = PC_Boss05PartChar(eventMng->bossTscb, n);
    }
    if (!c) {
        c = PC_Boss08PartChar(eventMng->bossTscb, n);
    }
    if (!c) {
        c = PC_Boss08CPartChar(eventMng->bossTscb, n);
    }
    return c ? c : PC_KyviaPartChar(eventMng->bossTscb, n);
}

} // namespace

void PC_UiShownHit(ccChar* target, ccChar* by); // port/game/ui_state.cpp
int PC_NetServerProtect(ccChar* t); // (below)

// boss.cpp: whether boss b is a copy of one the mmo server runs (its own decisions don't count).
bool PC_BossFollows(ccBoss* b)
{
    return b && imoq_online_active() && !imoq_field_owning() && imoq_owner_is_server() && (ccChar*)b == boss_char() && (ccChar*)b == g_server_boss;
}

int PC_ServersBossHere() // common.cpp (the debug build's protection breaks)
{
    ccChar* b = boss_char();
    return b && PC_BossFollows((ccBoss*)b);
}

void PC_BossOwnChange(int on)
{
    g_boss_net_change = on != 0;
}

// The server's boss's actions, in order, that wait for the attack this copy plays to end by itself.
struct BossAct {
    int act, anim;
};
static std::vector<BossAct> g_boss_acts;
static unsigned g_boss_acts_at;
static ccBoss* g_boss_acts_of;

static void boss_act_take(ccBoss* b, const BossAct& a)
{
    // (an action that locked the players unlocks in its own later step, which the
    // server's next action can come before: let them go; one that locks locks again)
    PC_BossBarsOff(b, a.act);
    b->PcCutAction(a.act); // (and what else its scene had changed)
    b->UnlockPlayer();
    g_boss_net_change = true;
    b->ChangeAction((short)a.act, 3, a.anim);
    g_boss_net_change = false;
    static int logged;
    if (logged++ < 200) {
        ps2_log("[combat] the server's boss: action %d%s", a.act, a.anim ? "" : " (its animation kept)");
    }
}

static void boss_acts_frame()
{
    if (g_boss_acts.empty()) {
        return;
    }
    ccBoss* b = (ccBoss*)boss_char();
    if (b && b == g_boss_acts_of) {
        if (PC_BossInAttackScene(b) && imoq_clock_ms() - g_boss_acts_at < 600) {
            return;
        }
        for (const BossAct& a : g_boss_acts) {
            boss_act_take(b, a);
        }
    }
    g_boss_acts.clear();
}

// The server's and a copy's attacks end within a few ticks of each other. The server's next action first,
// the copy never took its attack's last step, which switches the stage's light back and puts its bars
// away (Gorre's spells, 2026-12-22): a moment for it to.
static void boss_act(int act, int anim)
{
    ccBoss* b = (ccBoss*)boss_char();
    if (!b) {
        return;
    }
    if (g_boss_acts_of != b) {
        g_boss_acts.clear();
    }
    if (g_boss_acts.empty() && !PC_BossInAttackScene(b)) {
        boss_act_take(b, { act, anim });
        return;
    }
    if (g_boss_acts.empty()) {
        g_boss_acts_at = imoq_clock_ms();
        g_boss_acts_of = b;
    }
    g_boss_acts.push_back({ act, anim });
}

bool PC_BossNetChange()
{
    return g_boss_net_change;
}

namespace {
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
const int kOnAi = 7000;    // + t: an mmo server's enemy id's affect t on Kite's AI party member in party slot p2

// src: who UI mods' on("damage") says hit (by unless given; 0 none known), by: whom the hit mark faces.
void show_hit(ccChar* target, ccChar* by, int t, int p0, ccChar* src = (ccChar*)-1)
{
    PC_UiShownHit(target, src == (ccChar*)-1 ? by : src); // (UI mods' on("damage"): its source)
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
int g_claim_sp;      // SP an item gave not yet seen in his SP (mmo-server: kSpDelta)
int g_claim_sp_given; // SP a skill or condition gave (a drain, SP regeneration) not yet seen
int g_claim_sp_age;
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
    else if (t == 8 && p0 > 0) { // SP an item gave (useitem.cpp)
        g_claim_sp += p0;
        g_claim_sp_age = 0;
    }
    else if (t == 10 && p0 > 0) { // SP a skill's drain or SP regeneration gave (common.cpp)
        g_claim_sp_given += p0;
        g_claim_sp_age = 0;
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

} // namespace

// The game itself cleared the party's conditions (common.cpp: ccClearSpcCondition, a boss's end):
// the server hears of it as a cure, or it would put his ailments back on him.
void PC_CondCleared()
{
    g_claim_cond |= IMOQ_COND_CURE;
    g_claim_cond_age = 0;
}

namespace {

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
    ++tick;
    // IMOQ_TEST_SCENE=1: 300 frames into it a scene starts as the story's do (MenuBan: the party's
    // conditions set aside), and 300 later it ends (MenuClr: they're back)
    static const bool test_scene = getenv("IMOQ_TEST_SCENE") && atoi(getenv("IMOQ_TEST_SCENE")) > 0;
    // =2: 900 and 1200 frames in, and only as far as an open menu sees it (it stops the world)
    static const bool scene_menu = test_scene && atoi(getenv("IMOQ_TEST_SCENE")) == 2;
    const int scene_at = scene_menu ? 900 : 300;
    if (test_scene && eventMng && (tick == scene_at || tick == scene_at + 300)) {
        const bool starts = tick == scene_at;
        ps2_log("[combat] IMOQ_TEST_SCENE: a scene %s", starts ? "starts" : "ends");
        if (scene_menu) {
            eventMng->puppetShow = starts;
        }
        else {
            starts ? eventMng->MenuBan() : eventMng->MenuClr();
        }
    }
    if (tick % 150 == 0 && !kite->condition.dead) {
        ccSpcParam* sp = (ccSpcParam*)kite->personality;
        // IMOQ_TEST_USE=ID,PLACE: Kite uses that item's skill (178 an Antidote's) on the party's
        // member in that place (0 himself); the others' logs say on whom they show it. ID,PLACE,N:
        // N times only
        static const char* use = getenv("IMOQ_TEST_USE");
        static int used;
        int use_id = 0, use_on = 0, use_times = 0;
        if (use && sscanf(use, "%d,%d,%d", &use_id, &use_on, &use_times) >= 1 && use_on >= 0 && use_on < 3 && (use_times <= 0 || used++ < use_times)) {
            if (ccChar* on = use_on ? ccPartyManager.GetMemberChar(use_on) : kite) {
                ps2_log("[combat] IMOQ_TEST_USE: skill %d on party member %d", use_id, use_on);
                _ccSkillRequest(kite, on, use_id, 1);
            }
        }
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
    // While a scene or a spring has his conditions set aside nothing is told or taken; back, they are
    // told at once as given and cured: what ran out on the server meanwhile is still on here, and
    // what the scene itself cleared (common.cpp: ccClearSpcCondition) is gone.
    static bool aside;
    if (PC_CondAside()) {
        aside = true;
        return;
    }
    if (aside) {
        aside = false;
        sent_sig = ~0ull;
        off = 0;
        g_claim_cond = IMOQ_COND_CURE | IMOQ_COND_SKILL;
        g_claim_cond_age = 0;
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

// ---- Kite's SP in the mmo server's field (docs/mmo-server.md, milestone 5a: the server keeps it) ----

int g_sp_prev = -1;  // Kite's SP last frame
int g_sp_expect;     // skills' costs told the server, not yet seen in his SP (a condition skill pays as it lands)
int g_sp_expect_age;
int g_sp_quiet;      // frames since this game reported a change
int g_sp_off;        // frames the server's word has differed from Kite's

// skill.cpp (_ccSkillRequest): a skill Kite starts: its cost to the server, before its hits
// (which the server takes only once paid for); a skill an item casts (a scroll) costs nothing.
void sp_skill(ccChar* cp, int id, int type)
{
    int sp, smax;
    if (id <= 1 || id >= ccGetSkillCount() || cp != ccPartyManager.GetMemberChar(0) || imoq_sp_server(&sp, &smax) < 0) {
        return;
    }
    if (type == 1 || type == 2) {
        imoq_sp_delta_send(0, IMOQ_SP_SCROLL, id);
        return;
    }
    int cost = ccGetSkillParam(id)->cost;
    if (type == 0 && cost > 0) {
        imoq_sp_delta_send(-cost, IMOQ_SP_SPEND, id);
        g_sp_expect += cost;
        g_sp_expect_age = 0;
    }
}

// Each frame in the mmo server's field: Kite's SP changes the server didn't make (an item, his
// regeneration, a loss) go to it, less the costs already told; when the server's word has
// differed from his for half a second with nothing in flight, he takes it.
void sp_authority()
{
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    int ssp, smax;
    int age = imoq_sp_server(&ssp, &smax);
    if (!kite || age < 0) {
        g_sp_prev = -1;
        g_sp_expect = 0;
        return;
    }
    static int fakeclaim = -1, fakeclaim_tick; // IMOQ_TEST_FAKECLAIM=S (testing, mmo-server 5e3): every S seconds, a Repth an item "cast" and 20 SP an item "gave", with no item used
    if (fakeclaim < 0) {
        const char* e = getenv("IMOQ_TEST_FAKECLAIM");
        fakeclaim = e && *e ? atoi(e) : 0;
    }
    if (fakeclaim > 0 && ++fakeclaim_tick >= fakeclaim * 60) {
        fakeclaim_tick = 0;
        imoq_sp_delta_send(0, IMOQ_SP_SCROLL, 150);
        if (kite->SP < kite->maxSP) {
            kite->EntryAffect(kite, 8, 20, 0, 0); // (as a soul gives it, useitem.cpp)
        }
        ps2_log("[combat] IMOQ_TEST_FAKECLAIM: Repth and 20 SP claimed for no item");
    }
    int now = kite->SP;
    if (g_sp_prev >= 0) {
        int change = now - g_sp_prev;
        if (change < 0 && g_sp_expect > 0) {
            int paid = -change < g_sp_expect ? -change : g_sp_expect;
            g_sp_expect -= paid;
            change += paid;
        }
        if (change < 0) {
            imoq_sp_delta_send(change, IMOQ_SP_LOSS, -1); // (Data Drain's cost is set by its menu)
            if (boss_char()) {
                ps2_log("[combat] Kite's SP %+d (now %d) told the server", change, now);
            }
            g_sp_quiet = 0;
        }
        else if (change > 0) {
            int item = change < g_claim_sp ? change : g_claim_sp;
            if (item > 0) {
                imoq_sp_delta_send(item, IMOQ_SP_ITEM, -1);
                g_claim_sp = 0;
                change -= item;
            }
            int given = change < g_claim_sp_given ? change : g_claim_sp_given;
            if (given > 0) {
                imoq_sp_delta_send(given, IMOQ_SP_GIVEN, -1);
                g_claim_sp_given = 0;
                change -= given;
            }
            if (change > 0) {
                imoq_sp_delta_send(change, IMOQ_SP_OTHER, -1);
            }
            g_sp_quiet = 0;
        }
    }
    if ((g_claim_sp || g_claim_sp_given) && ++g_claim_sp_age > 60) {
        g_claim_sp = 0;
        g_claim_sp_given = 0;
    }
    if (g_sp_expect > 0 && ++g_sp_expect_age > 600) {
        g_sp_expect = 0; // never charged (a condition skill whose target went)
    }
    g_sp_quiet++;
    g_sp_off = ssp != now && age < 1500 ? g_sp_off + 1 : 0;
    if (g_sp_off >= 30 && g_sp_quiet > 30 && g_sp_expect == 0) {
        static int logged;
        if (logged++ < 20) {
            ps2_log("[combat] Kite's SP %d, the server's %d: taking the server's", now, ssp);
        }
        kite->SP = (short)(ssp < 0 ? 0 : ssp < kite->maxSP ? ssp : kite->maxSP);
        now = kite->SP;
        g_sp_off = 0;
        g_sp_quiet = 0;
    }
    g_sp_prev = now;
}

// IMOQ_TEST_AUTOHIT's skills are paid for as Kite's own (the mmo server takes a skill's hits only
// then): false when he hasn't the SP.
bool test_pay(ccChar* kite, int skill)
{
    int cost = ccGetSkillParam(skill)->cost;
    if (skill <= 1 || cost <= 0) {
        return true;
    }
    if (kite->SP < cost) {
        return false;
    }
    // IMOQ_TEST_UNPAID=S (testing): skill S's cost isn't told (a game that skips paying): the
    // server should refuse its hits
    static int unpaid = -1;
    if (unpaid < 0) {
        const char* e = getenv("IMOQ_TEST_UNPAID");
        unpaid = e && *e ? atoi(e) : 0;
    }
    if (skill == unpaid) {
        kite->SP = (short)(kite->SP - cost);
        return true;
    }
    sp_skill(kite, skill, 0);
    kite->SP = (short)(kite->SP - cost);
    return true;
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

// A player in a session another player hosts: the owner's boss was Data Drained. The game does that in
// two steps (menu.cpp: hit 13 changes its form, hit 21 puts its HP and most at the drained form's and
// ends its protection), both on the owner's game; here only its HP and most come (send_boss), so its
// most falling to half or less says it. This game's copy takes the same two steps, each until it
// has: one that's hidden, or in an attack that holds it, takes no hit.
void follow_drain(ccChar* c)
{
    static ccChar* of;
    static int wait, tries;
    static bool whole;   // the owner's was seen undrained while this copy fought (not the last boss's word)
    static bool changed; // (its form: hit 13)
    ccBoss* b = (ccBoss*)c;
    if (c != of) {
        of = c;
        wait = tries = 0;
        whole = changed = false;
    }
    if (imoq_owner_is_server() || g_boss_max <= 0) {
        return; // (the mmo server sends its boss's drain itself)
    }
    if (((ccBossParam*)c->personality)->PP < 0) {
        // drained: and once the owner's falls, its death (its action 14, every boss's)
        if (whole && g_boss_hp <= 0 && b->actNum != 14) {
            whole = false;
            ps2_log("[combat] the owner's boss has fallen: the copy here does");
            b->UnlockPlayer();
            b->ChangeAction(14, 3, 4);
        }
        return;
    }
    if (g_boss_max * 2 > c->maxHP) {
        whole = true;
        return;
    }
    if (!whole) {
        return;
    }
    changed = changed || b->actNum == 11 || b->actNum == 12;
    if (wait-- > 0 || !ccCheckTarget(c) || b->lockPlayer || b->actForbid == 2) {
        return; // (it takes no hit now)
    }
    wait = 10;
    // (a boss whose form doesn't change by it, Corbenik: on to the second after a second)
    int t = !changed && tries < 6 ? 13 : 21;
    if (tries++ == 0 || t == 21) {
        ps2_log("[combat] the owner's boss was Data Drained (HP %d of %d): the copy here %s", g_boss_hp, g_boss_max, t == 13 ? "changes" : "has its HP");
    }
    apply(c, ccPartyManager.GetMemberChar(0), t, 0, 0, 0);
}

// A player: this game's boss follows the owner's (its HP, and its place, eased toward).
void follow_boss()
{
    ccChar* b = boss_char();
    if (b != g_server_boss) {
        g_server_boss = nullptr; // (gone, or another)
    }
    g_boss_age++;
    if (!b || g_boss_age > 60) {
        return;
    }
    follow_drain(b);
    b->HP = (short)(g_boss_hp < b->maxHP ? g_boss_hp : b->maxHP);
    PC_Boss05Sync(eventMng->bossTscb); // (Gorre's brothers show it)
    for (int k = 0; k < 3; k++) {
        b->pos[k] += (g_boss_pos[k] - b->pos[k]) * 0.25f;
    }
    if (g_boss_faced) {
        b->dirc[2] = g_boss_yaw;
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
        else if (imoq_owner_is_server() && t >= kOnAi && t < kOnAi + 1000) {
            // An mmo server's enemy chose Kite's AI party member (it has them as its game reports:
            // send_ai) and its hit, condition or hold landed: taken here as the game's own would.
            ccChar* m = own_ai(p2);
            Puppet* p = id && id != kBossId ? puppet_id(id) : 0;
            ccChar* by = p && ccCheckTarget((ccChar*)p->e) ? (ccChar*)p->e : nullptr;
            if (m) {
                static int logged;
                if (logged++ < 20) {
                    ps2_log("[combat] the server's enemy %d: affect %d (%d) on %s", id, t - kOnAi, p0, m->base && m->base->name ? m->base->name : "an AI member");
                }
                apply(m, by ? by : m, t - kOnAi, p0, p1, 0);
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
            ccChar* by = PC_NetMemberCharOf(peer); // credited to their party member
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
            g_server_boss = boss_char();
            g_boss_hp = p0;
            g_boss_max = p1;
            g_boss_age = p2 ? 0 : 9999;
        }
        else if (t == kBossPos && id == kBossId) {
            g_boss_pos[0] = (float)p0;
            g_boss_pos[1] = (float)p1;
            g_boss_pos[2] = (float)p2;
        }
        else if (t == kBossGauge && id == kBossId) { // its protection: the Data Drain menu offers the drain by it
            if (ccChar* b = boss_char()) {
                ccBossParam* bp = (ccBossParam*)b->personality;
                if (p1 > 0 && bp->PPcount <= 0 && b->HP > 0 && PC_NetServerProtect(b)) {
                    // broken on the server: shown as the game shows its own (common.cpp: CalcBattleDamage)
                    effProtect(b, 0, b->base->id == 0 ? 1 : 2);
                    ccMenu->SetProtect(0, b);
                }
                bp->PP = (short)p0;
                bp->PPcount = (short)p1;
            }
            PC_Boss05Sync(eventMng ? eventMng->bossTscb : 0);
        }
        else if (t == kBossFace && id == kBossId) {
            g_boss_yaw = (float)p0 / 10430.378f;
            g_boss_faced = true;
        }
        else if (t == kBossAct && id == kBossId) { // the server's boss changed its action: the copy plays it
            g_server_boss = boss_char();
            boss_act(p0, p1);
        }
        else if (t == kBossHint && id == kBossId) { // what the server's boss decided: the copy shows it
            if (ccBoss* b = (ccBoss*)boss_char()) {
                if (p0 == 1) {
                    b->targetChar = p1 < 0 ? nullptr : p1 == imoq_self_id() ? ccPartyManager.GetMemberChar(0) : PC_NetMemberCharOf(p1);
                }
                PC_Boss02Hint(eventMng->bossTscb, p0, p1);
                PC_Boss03Hint(eventMng->bossTscb, p0, p1);
                PC_Boss04Hint(eventMng->bossTscb, p0, p1);
                PC_Boss05Hint(eventMng->bossTscb, p0, p1);
                PC_Boss06Hint(eventMng->bossTscb, p0, p1);
                PC_Boss07Hint(eventMng->bossTscb, p0, p1);
                PC_Boss08Hint(eventMng->bossTscb, p0, p1);
                PC_Boss08BHint(eventMng->bossTscb, p0, p1);
                PC_Boss08CHint(eventMng->bossTscb, p0, p1);
                PC_Kyvia02Hint(eventMng->bossTscb, p0, p1);
                PC_Kyvia03Hint(eventMng->bossTscb, p0, p1);
                PC_Kyvia04Hint(eventMng->bossTscb, p0, p1);
            }
        }
        else if (t == kBossLeaf && id == kBossId) { // the server's order for one of Magus's leaves
            if (boss_char()) {
                PC_Boss03Leaf(eventMng->bossTscb, p0, p1);
                PC_Boss08Leaf(eventMng->bossTscb, p0, p1); // (Corbenik's seeds)
                PC_Boss08CLeaf(eventMng->bossTscb, p0, p1); // (its Seekers)
                PC_KyviaLeaf(eventMng->bossTscb, p0, p1);   // (Kyvia's core and minions)
            }
        }
        else if (t == kBossPart && id > kBossId && id <= kBossId + kLeaves) { // where the server's boss's part is
            if (boss_char()) {
                PC_Boss08CPart(eventMng->bossTscb, id - kBossId - 1, (float)p0, (float)p1, (float)p2);
                PC_KyviaPart(eventMng->bossTscb, id - kBossId - 1, (float)p0, (float)p1, (float)p2);
            }
        }
        else if (t == kShowOnly + 1 && id > kBossId && id <= kBossId + kLeaves) { // the server's number for a hit on a leaf
            if (ccChar* l = boss_part_char(id - kBossId - 1)) {
                show_hit(l, ccPartyManager.GetMemberChar(0), 1, p0);
            }
        }
        else if (t == kBossDrain && id == kBossId) { // its Data Drain on Kite: the scene plays here (boss01.cpp, boss02.cpp OpenDrainMenu)
            ps2_log("[combat] the server's boss Data Drains Kite (stream %d)", p0 ? p0 : 20);
            if (ccMenu) {
                ccMenu->streamNum = p0 ? p0 : 20; // (Skeith 20, Innis 42)
                // Kite is put in the scenes the game puts its target in. Kyvia's and Corbenik's drain on
                // everyone have no place for him: asked for one, the game halts (menu.cpp: ccThStrParty).
                switch (ccMenu->streamNum) {
                case 0x30: // kyvia01.cpp
                case 0x49: // kyvia02.cpp
                case 0x6C: // kyvia03.cpp
                case 0x55: // kyvia04.cpp
                case 0x6E:
                case 0x6F:
                case 88: // boss08_c.cpp
                    ccMenu->streamFlag = 0;
                    break;
                default:
                    ccMenu->streamFlag = 1 << 0;
                    break;
                }
                ccMenu->openReqNum = kMenuOpenNoWindow | kMenuStream;
                ccMenu->mode = 0;
                ccMenu->firstTime = 1;
            }
        }
        else if (t == kBossSkill && id == kBossId) { // a skill it casts: shown here (its effects come from the server)
            ccChar* b = p2 > 0 ? boss_part_char(p2 - 1) : boss_char(); // (p2: its part n + 1 cast it)
            // (p1 -2 - n: on its part n, Kyvia's minion's Para Repth on its core)
            ccChar* on = p1 <= -2 ? boss_part_char(-2 - p1) : p1 < 0 ? b : p1 == imoq_self_id() ? ccPartyManager.GetMemberChar(0) : PC_NetMemberCharOf(p1);
            if (b && on) {
                ccItemSkillRequest(b, on, p0, 0);
            }
        }
        else if (t == kShowOnly + 1 && id == kBossId) { // the server's number for a hit on it
            if (ccChar* b = boss_char()) {
                show_hit(b, ccPartyManager.GetMemberChar(0), 1, p0);
            }
        }
        else if (t >= kShowOnly) { // the leader's (or another member's) hit on its enemy id
            Puppet* p = puppet_id(id);
            if (p && ccCheckTarget((ccChar*)p->e)) {
                ccChar* who = PC_NetMemberCharOf(peer); // the mark faces the leader's member
                ccChar* kite = ccPartyManager.GetMemberChar(0);
                ccChar* mark = who ? who : kite; // (a server's: Kite's own hit, unless it says whose)
                ccChar* src = mark;
                if (imoq_owner_is_server() && p1 > 0) {
                    // An mmo server's number says who hit (p1: 0x100 and their id here; p2: an AI party member
                    // of theirs): Kite, his AI member, or another player's member here (else none).
                    int hitter = p1 & 0xFF;
                    ccChar* ai = g_ai_by[p - g_pup];
                    src = hitter != imoq_self_id() ? PC_NetMemberCharOf(hitter)
                        : p2 && ai && ccCheckTarget(ai) ? ai
                                                         : kite;
                    mark = src ? src : kite;
                }
                show_hit(p->e, mark, t - kShowOnly, p0, src);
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
            // (a puppet whose enemy a scene freed under it, G213's scene enemies: not a character
            // any more, and the hit's code reads it)
            if (by && by != kite && !ccCheckTarget(by)) {
                by = nullptr;
            }
            if (kite) {
                if (t == 4 && id == kBossId) { // (a boss's hit drained SP: Macha's waves)
                    ps2_log("[combat] the server's boss drains %d SP from Kite (SP %d)", p0, kite->SP);
                }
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
}
int PC_QuickTakeWon(int code); // menu.cpp
namespace {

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
    if (same_place(at)) {
        players[count++] = self;
    }
    for (int i = 0; i < n && count < 4; i++) {
        const imoq_avatar_state& s = r[i].state;
        if (r[i].has_state && imoq_field_has(r[i].peer) && s.area == at.area && s.zone == at.zone && s.floor == at.floor && s.block == at.block) {
            players[count++] = r[i].peer;
        }
    }
    int id = g_next_roll++ & 0x7FFF;
    // Tests: IMOQ_TEST_LOOT_WRAP=K, numbering starts again at 1 after K rolls, as an mmo server's
    // next field or dungeon does (each numbers its own from 1)
    static const int test_wrap = getenv("IMOQ_TEST_LOOT_WRAP") ? atoi(getenv("IMOQ_TEST_LOOT_WRAP")) : 0;
    if (test_wrap > 0 && g_next_roll > test_wrap) {
        g_next_roll = 1;
    }
    ps2_log("[loot] %s found, for %d player(s)", name, count);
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

// mmo-server 6d: a served dungeon floor's boxes opened and statue used (kLoot 6), each remembered
// for this floor until Kite leaves it: this game's copy opens (affect 11, as opening does: no
// menu, no item) whenever its room is here.
struct UsedGim {
    float pos[3];
    int what; // 0 a box, 1 the statue, 2 a field's portal cleared (PC_NetCircleUsed)
};
UsedGim g_used[32];
int g_used_n;
int g_used_zone = -0x7FFFFFFF, g_used_floor = -2;

// A field's circles as they went (cleared here, or taken away as the mmo server had them cleared:
// PC_NetCircleGone), kept for this field so one the server says is back comes as it was.
struct GoneCircle {
    ccEntryParam ep;
};
GoneCircle g_gone_circles[16];
int g_gone_circles_n;

bool used_floor_here()
{
    int zone, floor, block;
    here(&zone, &floor, &block);
    if (zone == g_used_zone && floor == g_used_floor) {
        return true;
    }
    g_used_n = 0;
    g_gone_circles_n = 0;
    g_used_zone = zone;
    g_used_floor = floor;
    return false;
}

void used_here(int what, const float* pos)
{
    used_floor_here();
    for (int i = 0; i < g_used_n; i++) {
        float dx = g_used[i].pos[0] - pos[0], dy = g_used[i].pos[1] - pos[1];
        if (dx * dx + dy * dy < 1.0f) {
            return;
        }
    }
    if (g_used_n < (int)(sizeof g_used / sizeof g_used[0])) {
        UsedGim& u = g_used[g_used_n++];
        u.what = what;
        for (int k = 0; k < 3; k++) {
            u.pos[k] = pos[k];
        }
    }
}

void circle_gone(ccEntryObj* c)
{
    used_floor_here(); // (a new place: what was kept for the last one goes)
    for (int i = 0; i < g_gone_circles_n; i++) {
        float dx = g_gone_circles[i].ep.pos[0] - c->pos[0], dy = g_gone_circles[i].ep.pos[1] - c->pos[1];
        if (dx * dx + dy * dy < 200.0f * 200.0f) {
            return;
        }
    }
    if (g_gone_circles_n < (int)(sizeof g_gone_circles / sizeof g_gone_circles[0])) {
        g_gone_circles[g_gone_circles_n++].ep = c->entParam;
    }
}

// kLoot 6, 3: the mmo server has a field's cleared portal back. It isn't cleared here any more
// (PC_NetCircleUsed), and the circle comes again where it was, as the field made it, unless one
// is there already.
void circle_back(const float* pos)
{
    if (!g_entCtrl || !game || game->area != 1) {
        return;
    }
    used_floor_here();
    for (int i = 0; i < g_used_n;) {
        float dx = g_used[i].pos[0] - pos[0], dy = g_used[i].pos[1] - pos[1];
        wrap_delta(&dx, &dy);
        if (g_used[i].what == 2 && dx * dx + dy * dy < 200.0f * 200.0f) {
            g_used[i] = g_used[--g_used_n];
            continue;
        }
        i++;
    }
    ccEntryObj* mc = g_entCtrl->mcHead;
    for (int i = 0; i < g_entCtrl->mcNum && mc; i++, mc = mc->next) {
        float dx = mc->pos[0] - pos[0], dy = mc->pos[1] - pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < 200.0f * 200.0f) {
            return; // (this game has it: never cleared here)
        }
    }
    ccEntryParam ep;
    bool kept = false;
    for (int i = 0; i < g_gone_circles_n && !kept; i++) {
        float dx = g_gone_circles[i].ep.pos[0] - pos[0], dy = g_gone_circles[i].ep.pos[1] - pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < 200.0f * 200.0f) {
            ep = g_gone_circles[i].ep;
            g_gone_circles[i] = g_gone_circles[--g_gone_circles_n];
            kept = true;
        }
    }
    if (!kept) { // (not seen here: a field's own circle, as its layout makes them)
        ep.type = 1;
        ep.id = 15;
        ep.area = g_entCtrl->area;
        ep.areaNum = g_entCtrl->areaNum;
        ep.floor = g_entCtrl->floor;
        ep.block = g_entCtrl->block;
        ep.entRoot = 1;
    }
    for (int k = 0; k < 3; k++) {
        ep.pos[k] = pos[k];
    }
    ep.pos[3] = 1.0f;
    g_entCtrl->entryMagicCircle(&ep);
    ps2_log("[combat] the server's portal at %.0f %.0f is back: its circle made again%s", pos[0], pos[1], kept ? "" : " (as a new one)");
}

// IMOQ_TEST_CIRCLE_USED (PC_NetCircleUsed): the circle it took away comes back.
bool test_circle() // (read on first use: main drops testing switches in shipped builds before then)
{
    static const bool on = getenv("IMOQ_TEST_CIRCLE_USED") && atoi(getenv("IMOQ_TEST_CIRCLE_USED")) > 0;
    return on;
}
float g_test_circle_pos[3];
long g_test_circle_frame, g_test_circle_at = -1;

void test_circle_back()
{
    g_test_circle_frame++;
    if (test_circle() && g_test_circle_frame == g_test_circle_at) {
        ps2_log("[debug] IMOQ_TEST_CIRCLE_USED: the circle at %.0f %.0f back", g_test_circle_pos[0], g_test_circle_pos[1]);
        circle_back(g_test_circle_pos);
    }
}

void open_used()
{
    static int tick;
    if (++tick % 15 != 0 || !g_entCtrl || !game || game->area != 2 || !used_floor_here()) {
        return;
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    for (int i = 0; i < g_used_n; i++) {
        const UsedGim& u = g_used[i];
        if (u.what == 2) {
            continue; // (a portal: gmcircle.cpp asks, PC_NetCircleUsed; its box may stand there)
        }
        const int types = u.what == 1 ? 0x100000 | 0x200000 : kBoxTypes; // (a Zeit Statue's 0x200000)
        const float r = u.what == 1 ? 300.0f : 100.0f;
        ccEntryObj* obj = g_entCtrl->gimHead;
        for (int k = 0; k < g_entCtrl->gimNum && obj; k++, obj = obj->next) {
            float dx = obj->pos[0] - u.pos[0], dy = obj->pos[1] - u.pos[1];
            if (dx * dx + dy * dy < r * r && (obj->base->type & types) && ccCheckTarget(obj)) {
                ccGimmick* g = (ccGimmick*)obj;
                if (u.what == 0 && g->gimId == 1) {
                    g->gimId = 0; // (a Risky one's trap is its opener's)
                }
                ps2_log("[loot] the %s at %.0f %.0f is %s already", u.what == 1 ? "statue" : "box", u.pos[0], u.pos[1], u.what == 1 ? "used" : "open");
                g->EntryAffect(kite, 11, 0, 0, 0);
            }
        }
    }
}

// menu.cpp (ItemIdolMenu): the statue being used, then the items it gave (drainItem[0..2]): a
// served dungeon's owner counts them (kLoot 7).
float g_statue_pos[3];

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
        case 6: // a served floor's box opened or statue used already, or a field's portal cleared or back
            if (e.item == 3) {
                circle_back(e.pos);
            }
            else if (e.item == 4) { // a box opened without asking here: another party's, or ours with nobody to roll against
                ps2_log("[loot] the box at %.0f %.0f opens, no roll to choose in", e.pos[0], e.pos[1]);
                open_copy(e.pos);
            }
            else {
                used_here(e.item, e.pos);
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
            if (who && e.n > 1) { // (nobody to roll against: just the item)
                char line[72];
                snprintf(line, sizeof line, TRG("enemies.roll_line", "%s! (%s %d)"), e.name, choice == 1 ? TRG("enemies.need", "need") : TRG("enemies.greed", "greed"), roll);
                PC_NetBubble(who, line);
            }
            // An item that is only this player's (a statue's for their quest) at once: the quest's next
            // step can follow in the same moment, and takes it from the bag.
            bool won = e.winner == self && PC_NetItemValid(e.item >> 16, e.item & 0xFFFF);
            if (won && e.n == 1 && imoq_owner_is_server() && PC_QuickTakeWon(e.item)) {
                break;
            }
            if (won && g_won_n < kWon && PC_NetItemValid(e.item >> 16, e.item & 0xFFFF)) { // (an item this game has)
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

// common.cpp (CalcBattleDamage): an mmo server's enemy or boss has its protection worn and broken
// there. This game's own hit would break it here on its own numbers (a stale HP or gauge, its own
// draws), showing a Protect Break the server never made, and Data Drain was then refused. The
// break shows when the server's snapshot says (apply_target, kBossGauge).
int PC_NetServerProtect(ccChar* t)
{
    if (!t || !imoq_online_active() || imoq_field_owning() || !imoq_owner_is_server()) {
        return 0;
    }
    return puppet_char(t) || PC_BossFollows((ccBoss*)t) ? 1 : 0;
}

// skill.cpp (_ccSkillRequest): Kite's skill's cost to the mmo server (sp_skill).
void PC_NetSpSkill(ccChar* cp, int id, int type)
{
    sp_skill(cp, id, type);
}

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
        // (at the copy nearest where it shows: dx, dy are already folded)
        e->pos[0] += dx;
        e->pos[1] += dy;
        e->pos[2] = t.pos[2];
        p->placed = true;
    }
    else { // toward the leader's, smoothing its updates (about every other frame)
        e->pos[0] += dx * 0.5f;
        e->pos[1] += dy * 0.5f;
        e->pos[2] += (t.pos[2] - e->pos[2]) * 0.5f;
    }
    // (mmo-server: the server stands its enemies on the field's ground and objects as this game
    // would since milestone 4d, so its height is taken as it comes; a check against this game's
    // own ground is logged now and then)
    if (imoq_owner_is_server() && p->placed) {
        static int checked, off;
        if (++checked % 300 == 0) {
            float g[4] = { t.pos[0], t.pos[1], t.pos[2], 1.0f };
            float z = ccLandHitCheck(g, 0x20000002);
            if (fabsf(z - t.pos[2]) > 5.0f && off++ < 10) {
                ps2_log("[combat] the server's enemy %d stands at %.1f, this game's ground there is %.1f", p->id, t.pos[2], z);
            }
            if (checked % 9000 == 0) {
                ps2_log("[combat] enemy heights: %d of %d checks off this game's ground", off, checked / 300);
            }
        }
    }
    e->dirc[2] = t.dir;
    // Its copy of the point nearest Kite, as every object takes each frame (gmcircle.cpp,
    // fellow.cpp): the leader's game keeps the copy nearest its own Kite, which the health bar and
    // the attack range would otherwise use, a field's size away.
    ccTransPosW2P(e->posP, e->pos);
    ccTransPosP2W(e->pos, e->posP);
    e->HP = t.hp;
    e->maxHP = t.maxhp;
    if (imoq_owner_is_server() && t.ppcount > 0 && e->eParam.PPcount <= 0 && !t.dead && t.hp > 0 && p->placed) {
        // Broken on the server (it alone wears the protection: PC_NetServerProtect), shown as the
        // game shows its own break (common.cpp: CalcBattleDamage).
        effProtect(e, 0, -1);
        ccMenu->SetProtect(0, e);
        static int shown;
        if (shown++ < 20) {
            ps2_log("[combat] the server broke enemy %d's protection: shown", p->id);
        }
    }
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
    if (t.anim != e->anmNum) {
        // An owner that isn't a game (mmo-server) can't see which animations a kind has: one this
        // kind's file lacks would be a null chunk in animEnemy. Then it stands (6), or keeps its own.
        int want = t.anim <= 10 ? t.anim : 6;
        // (GetChunkAdrsF's 1: null when missing; 0 halts the game, as G214's EFEX1 death did)
        // (and a second model's, ccs2Flag: animEnemy plays the motion in both)
        auto has = [e](int n) {
            if (!e->ccsc || !e->anmTbl || !e->ccsc->GetChunkAdrsF(e->anmTbl[n], 1)) {
                return false;
            }
            if (e->ccs2Flag) {
                ccChunkName a, b;
                strcpy((char*)a, e->anmTbl[n]);
                ccGetNameBossAnm((char*)a, (char*)b);
                return e->ccsc2 && e->ccsc2->GetChunkAdrsF((char*)b, 1);
            }
            return true;
        };
        if (!has(want)) {
            static int logged;
            if (logged++ < 10) {
                ps2_log("[combat] the owner's enemy %d (kind %d): no animation %d here", p->id, t.kind, t.anim);
            }
            want = has(6) ? 6 : e->anmNum;
        }
        e->anmNum = want;
    }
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
int PC_NetCircleOpen(ccEntryObj* c, int near)
{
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

// gmcircle.cpp: a circle cleared here (its enemies beaten), kept for when the mmo server has it back.
void PC_NetCircleGone(ccEntryObj* c)
{
    if (c && imoq_online_active() && in_field() && imoq_owner_is_server() && !imoq_field_owning()) {
        circle_gone(c);
    }
}

// dungeon.cpp (DUNGEON::DrawMap): whether the circle at pos is one the mmo server has cleared
// (kLoot 6, 2), so the map leaves it out. A floor's circles go when their room is loaded
// (PC_NetCircleUsed); the map shows the explored rooms' others too.
int PC_NetCircleUsedAt(const float* pos)
{
    if (!pos || !imoq_online_active() || !in_field() || !imoq_owner_is_server() || imoq_field_owning() || !used_floor_here()) {
        return 0;
    }
    for (int i = 0; i < g_used_n; i++) {
        float dx = g_used[i].pos[0] - pos[0], dy = g_used[i].pos[1] - pos[1];
        wrap_delta(&dx, &dy);
        if (g_used[i].what == 2 && dx * dx + dy * dy < 200.0f * 200.0f) {
            return 1;
        }
    }
    return 0;
}

// gmcircle.cpp: whether this field's circle is one the mmo server has cleared (kLoot 6, 2: the
// field it keeps has it used, waiting out its time; this game loaded the field fresh): it goes
// at once, as a cleared one does, without counting as cleared again.
int PC_NetCircleUsed(ccEntryObj* c)
{
    // IMOQ_TEST_CIRCLE_USED=1 (testing): the first circle asked about is taken as cleared, so a
    // run alone shows one going as the server's would (docs/testing.md)
    // (and 600 frames on it is back, as kLoot 6, 3 brings it: test_circle_back)
    static ccEntryObj* test_one;
    if (test_circle() && c && (!test_one || test_one == c)) {
        test_one = c;
        for (int k = 0; k < 3; k++) {
            g_test_circle_pos[k] = c->pos[k];
        }
        g_test_circle_at = g_test_circle_frame + 600;
        ps2_log("[debug] IMOQ_TEST_CIRCLE_USED: the circle at %.0f %.0f taken away", c->pos[0], c->pos[1]);
        circle_gone(c);
        return 1;
    }
    if (!c || !imoq_online_active() || !in_field() || !imoq_owner_is_server() || imoq_field_owning() || !used_floor_here()) {
        return 0;
    }
    for (int i = 0; i < g_used_n; i++) {
        if (g_used[i].what != 2) {
            continue;
        }
        float dx = g_used[i].pos[0] - c->pos[0], dy = g_used[i].pos[1] - c->pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < 200.0f * 200.0f) {
            ps2_log("[combat] the circle at %.0f %.0f is cleared on the server: taken away", c->pos[0], c->pos[1]);
            circle_gone(c);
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
    if (by && target == ccPartyManager.GetMemberChar(0) && by->base && (by->base->type & kBoxTypes)) {
        ps2_log("[combat] a box's trap on Kite: affect %d, %d", t, p0); // (a Risky Treasure's: gmbox.cpp invokeTrap)
    }
    if (!g_applying) {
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
    // (an mmo server's field: only a boss the server runs; one not ported yet is this game's)
    // (the boss's parts on a server's, Magus's leaves and Gorre's brothers: Kite's hits go there,
    // which says what lands, and on a brother its Data Drain and the drain's end too; nothing
    // else lands on one here, nor a brother's own hit)
    bool server_boss = !lead && boss && boss == g_server_boss && imoq_owner_is_server();
    int part = server_boss ? boss_part_of(target) : -1;
    if (part >= 0) {
        if (by == ccPartyManager.GetMemberChar(0) && (t == 1 || t == 3 || t == 13 || t == 21)) {
            imoq_affect_send(-1, kBossId + 1 + part, t, p0, p1, p2);
        }
        return 1;
    }
    if (server_boss && boss_part_of(by) >= 0) {
        return 1;
    }
    if (!lead && boss && imoq_field_owner() >= 0 && (target == boss || by == boss) && (!imoq_owner_is_server() || boss == g_server_boss)) {
        // The story's boss: this game's copy shows the owner's. Kite's hits (and a Data Drain) go
        // to the owner's; its own hits, and other characters' on it here, don't land.
        if (target == boss && by == ccPartyManager.GetMemberChar(0)) {
            imoq_affect_send(-1, kBossId, t, p0, p1, p2);
            if (!((t == 1 || t == 3) && imoq_owner_is_server())) {
                show_hit(target, by, t, p0); // (mmo-server: the server works the hit out and says what to show)
            }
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
            // An mmo server takes a costly skill's hit only once its SP is paid (kSpDelta): an AI
            // party member's (BlackRose's) SP is its own, kept here, so its hits say whose they are.
            int q2 = p2;
            if (imoq_owner_is_server() && (t == 1 || t == 0x11 || t == 0x12) && by && by != ccPartyManager.GetMemberChar(0)) {
                q2 |= 0x100; // (the server's AI_MEMBER)
                g_ai_by[p - g_pup] = by; // (its number, when it comes, is the member's: show_hit)
            }
            // A hold while a scene plays here (evmng.cpp: ccThEvHold, Orca's lesson holding the
            // tutorial's Goblin) keeps the enemy still, not only in place: the game's thinks stop a
            // held enemy only in a puppet show (enemy.cpp: mycon->hold && eventMng->puppetShow), and
            // an mmo server has no show of its own (proto::HOLD_SCENE).
            int q1 = p1;
            if (t == 5 && imoq_owner_is_server() && eventMng && eventMng->puppetShow) {
                q1 = 1;
            }
            imoq_affect_send(-1, p->id, t, p0, q1, q2);
            static int logged;
            if (logged++ < 20) {
                ps2_log("[combat] a hit on the owner's enemy %d sent: type %d, %d", p->id, t, p0);
            }
            if (!((t == 1 || t == 3) && imoq_owner_is_server())) {
                show_hit(target, by, t, p0); // (mmo-server: the server works the hit out and says what to show)
            }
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

// enemy.cpp (ccEnemy::actions, as its death ends): the leader's enemy e has died and given out its
// experience; each member here gets theirs from its own game, as for its own kill.
void PC_NetEnemyKilled(ccEnemy* e)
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
void PC_NetIdolTarget(ccChar* statue)
{
    if (statue) {
        for (int k = 0; k < 3; k++) {
            g_statue_pos[k] = statue->pos[k];
        }
    }
}

// 1 on a server's field: what the statue gives comes from the server, rolled for as a box's (a
// quest's item to each player on it), and the menu gives nothing.
int PC_NetIdolItems(const int* items, int n)
{
    if (!imoq_online_active() || !in_field() || !imoq_owner_is_server()) {
        return 0;
    }
    ps2_log("[loot] the statue is used: told the server");
    imoq_statue_used(g_statue_pos, items, n);
    return 1;
}

// menu.cpp (ItemObjMenu): the breakable being broken, then the item it gave (its 1 in 3), for a
// served dungeon's owner to count (kLoot 8, mmo-server 6f).
static float g_break_pos[3];
void PC_NetBreakTarget(ccChar* obj)
{
    if (obj) {
        for (int k = 0; k < 3; k++) {
            g_break_pos[k] = obj->pos[k];
        }
    }
}

void PC_NetBrokeItem(int item)
{
    if (!imoq_online_active() || !in_field() || !imoq_owner_is_server() || item < 0) {
        return;
    }
    ps2_log("[loot] the breakable at %.0f %.0f gave %#x: told the server", g_break_pos[0], g_break_pos[1], item);
    imoq_broke(g_break_pos, item);
}

// menu.cpp (FoodMenu): Grunty food on the field picked up, and what it gave (a key item); and a
// Spring of Myst's gift for the item thrown in (FountainMenu). An mmo server takes back a gain it
// has no source for, so each is told (kLoot 10 and 11).
void PC_NetFoodPicked(ccChar* food, int item)
{
    if (!food || !imoq_online_active() || !in_field() || !imoq_owner_is_server() || item < 0) {
        return;
    }
    ps2_log("[loot] the food at %.0f %.0f gave %#x: told the server", food->pos[0], food->pos[1], item);
    imoq_food_picked(food->pos, item);
}

void PC_NetSpringGift(ccChar* spring, int thrown, int gift)
{
    if (!imoq_online_active() || !in_field() || !imoq_owner_is_server() || gift < 0) {
        return;
    }
    // Where the spring is: the field's spring object (entctrl.cpp ccCheckFountain: entry id 20)
    // nearest Kite, else Kite himself (its menu opens only beside it). The caller's object isn't
    // read: by an honest gift's turn the spring's scene has removed it (gmetc.cpp: SetFountain,
    // deleteCmnd), its memory freed, and 0,0 was sent from it: the server took the upgrade back
    // as not near the spring (Expansive Haunted Sea of Sand, 2026-12-15).
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    float* pos = 0;
    float best = 1e30f;
    ccEntryObj* obj = g_entCtrl ? g_entCtrl->gimHead : 0;
    for (int i = 0; g_entCtrl && i < g_entCtrl->gimNum && obj; i++, obj = obj->next) {
        if (obj->entParam.id != 20 || !kite) {
            continue;
        }
        float dx = obj->pos[0] - kite->pos[0], dy = obj->pos[1] - kite->pos[1];
        wrap_delta(&dx, &dy);
        if (dx * dx + dy * dy < best) {
            best = dx * dx + dy * dy;
            pos = obj->pos;
        }
    }
    if (!pos) {
        pos = kite ? kite->pos : 0;
    }
    if (!pos) {
        return;
    }
    ps2_log("[loot] the spring at %.0f %.0f took %#x and gave %#x: told the server", pos[0], pos[1], thrown, gift);
    imoq_spring_gift(pos, thrown, gift);
}

// menu.cpp (TimeIdolMenu): the Zeit Statue's prizes, frames after leaving town (kLoot 9; its
// place came with PC_NetIdolTarget).
void PC_NetTimeIdolItems(int frames, const int* items, int n)
{
    if (!imoq_online_active() || !in_field() || !imoq_owner_is_server()) {
        return;
    }
    ps2_log("[loot] the Zeit Statue at %d frames gave %d prize(s), the first %#x: told the server", frames, n, n > 0 ? items[0] : 0);
    imoq_time_idol(g_statue_pos, frames, items, n);
}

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
        snprintf(str, 192, TRG("enemies.roll_for_the_item_more_need", "Roll for the item? (%d more)\n%s\nNeed beats greed."), g_rolls_n - 1, g_rolls_waiting[0].name);
    }
    else {
        snprintf(str, 192, TRG("enemies.roll_for_the_item_need_beats", "Roll for the item?\n%s\nNeed beats greed."), g_rolls_n ? g_rolls_waiting[0].name : "");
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

// gamectrl.cpp: the item menu (29) for an item won in a roll, once Kite is free. With quick pickup
// (always on a server's field: mmo-server 5c) the item goes straight into Kite's, no menu.
int PC_LootMenuRequest()
{
    if (g_won_n == 0 || !ccMenu) {
        return 0;
    }
    int item = g_won[0];
    g_won_n--;
    memmove(g_won, g_won + 1, g_won_n * sizeof g_won[0]);
    if (PC_QuickTakeWon(item)) {
        return 0;
    }
    ccMenu->itemNum = item;
    return 29;
}

// net_story.cpp (the event thread, before a step of the server's story plays): what the server gave
// before it goes into Kite's items first. The two come together, and this frame's take_loot may be
// still to run: a step that takes the item (Piros and the remedies, 22.21 to 22.24) found none, and
// it stayed with Kite for good.
void PC_NetLootBeforeStory()
{
    if (!imoq_online_active() || !in_field() || !shared() || !imoq_owner_is_server()) {
        return;
    }
    take_loot();
    for (int i = 0; i < g_won_n;) { // (won against others: the key items, not left for the item menu)
        if (g_won[i] >> 16 == 15 && PC_QuickTakeWon(g_won[i])) {
            g_won_n--;
            memmove(g_won + i, g_won + i + 1, (g_won_n - i) * sizeof g_won[0]);
        }
        else {
            i++;
        }
    }
}

// gmcircle.cpp: whether an opened circle's enemies come from this game (not a member's
// following the leader's: those come from the leader).
int PC_NetCircleSpawns()
{
    return g_mirror ? 0 : 1;
}

// net_presence.cpp (PC_NetFrame), each frame.
// An mmo server's field: Kite's AI party members, for its enemies to choose as the game's choose
// any party member (without, they had nobody once every player was down). 10 a second; none
// said once (mmo/server/src/proto.rs: parse_ai reads it).
namespace {
#pragma pack(push, 1)
struct AiNote {
    uint8_t slot;
    int8_t job;
    int16_t weapon, level, hp, maxhp, sp;
    int16_t elm[16]; // ccSpcParam::elm: battle stats, attributes, tolerances
    int16_t equip[4];
    float pos[3];
    float dir; // dirc[2]
};
#pragma pack(pop)
static_assert(sizeof(AiNote) == 68, "kAi's member");

void test_openbox(int frame)
{
    // IMOQ_TEST_OPENBOX=1 (testing): a box within reach is opened as the item menu opens one
    // (menu.cpp: ItemBoxMenu, PC_NetLootBox and PC_NetLootOpened), with a Spiral Edge in it.
    // =2: the game's own way instead (the box made Kite's target, then Action), a few tries each;
    // a dungeon's statue too.
    static int openbox = -1;
    if (openbox < 0) {
        const char* e = getenv("IMOQ_TEST_OPENBOX");
        openbox = e && *e && *e != '0' ? (*e == '2' ? 2 : 1) : 0;
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (openbox && kite && frame % 60 == 0) {
        ccGimmick* box = box_at(kite->pos);
        static ccGimmick* opened;
        if (!box) {
            ccEntryObj* obj = g_entCtrl->gimHead;
            for (int i = 0; i < g_entCtrl->gimNum && obj && !box; i++, obj = obj->next) {
                float dx = obj->pos[0] - kite->pos[0], dy = obj->pos[1] - kite->pos[1];
                wrap_delta(&dx, &dy);
                float r = openbox == 2 ? 1500.0f : 600.0f;
                // (=2 also a dungeon's statue, its menu the game's: mmo-server 6d)
                if (dx * dx + dy * dy < r * r && (obj->base->type & (kBoxTypes | (openbox == 2 ? 0x100000 | 0x200000 : 0))) && ccCheckTarget(obj)) {
                    box = (ccGimmick*)obj;
                }
            }
        }
        static int tries, fixed;
        if (openbox == 2 && box && (box != opened || tries < 5) && ccMenu && ccMenu->CheckMenuType() == -1) {
            tries = box != opened ? 1 : tries + 1;
            opened = box;
            ps2_log("[loot] IMOQ_TEST_OPENBOX=2: Action at the box at %.0f %.0f (try %d)", box->pos[0], box->pos[1], tries);
            cmndTargetFix = 1; // (the game's own choice of target would replace it before the press)
            ccChangeCmndTarget(box);
            PC_PadPress(saveData->assignPADaction);
            fixed = 1; // (looked at again next second)
        }
        else if (openbox == 2 && fixed && --fixed == 0 && ccMenu && ccMenu->CheckMenuType() == -1) {
            cmndTargetFix = 0; // (no menu came of it: the target is the game's again)
        }
        else if (openbox == 1 && box && box != opened) {
            opened = box;
            ps2_log("[loot] IMOQ_TEST_OPENBOX: opening the box at %.0f %.0f", box->pos[0], box->pos[1]);
            PC_NetLootBox(box);
            PC_NetLootOpened((0 << 16) | 60);
        }
    }
}

void send_ai()
{
    static int tick;
    static int said = -1;
    if (!imoq_owner_is_server() || game->request[0] || !imoq_net_pace(IMOQ_PACE_AI) || (++tick & 1)) {
        return;
    }
    AiNote m[2];
    int n = 0;
    for (int slot = 1; slot <= 2; slot++) {
        ccChar* c = own_ai(slot);
        if (!c) {
            continue;
        }
        ccSpcParam* sp = (ccSpcParam*)c->personality;
        AiNote& a = m[n++];
        std::memset(&a, 0, sizeof a);
        a.slot = (uint8_t)slot;
        a.job = (int8_t)sp->job;
        a.weapon = (int16_t)sp->equipment.weapon;
        a.level = (int16_t)sp->base.level;
        a.hp = (int16_t)(c->HP < 0 ? 0 : c->HP);
        a.maxhp = (int16_t)c->maxHP;
        a.sp = (int16_t)(c->SP < 0 ? 0 : c->SP);
        static_assert(sizeof sp->elm == sizeof a.elm, "ccSpcParam::elm");
        std::memcpy(a.elm, &sp->elm, sizeof a.elm);
        a.equip[0] = (int16_t)sp->equipment.head;
        a.equip[1] = (int16_t)sp->equipment.body;
        a.equip[2] = (int16_t)sp->equipment.arm;
        a.equip[3] = (int16_t)sp->equipment.leg;
        for (int k = 0; k < 3; k++) {
            a.pos[k] = c->pos[k];
        }
        a.dir = c->dirc[2];
    }
    if (n == 0 && said == 0) {
        return;
    }
    if (n != said) {
        ps2_log("[combat] %d AI party member%s to the server", n, n == 1 ? "" : "s");
    }
    said = n;
    imoq_ai_send(m, n, n * (int)sizeof(AiNote));
}
} // namespace

void PC_NetEnemiesFrame()
{
    boss_acts_frame();
    static int frame;
    frame++;
    boss_char(); // (logs a boss starting)
    forget_all_on_move();
    test_circle_back();
    if (imoq_online_active() && in_field()) {
        PC_HitDump(); // (IMOQ_TEST_HITDUMP)
        test_hits(); // the testing switches (a player's game, an owner's, or one alone)
        test_down();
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
        // in a field, as if Kite opened a box (docs/testing.md).
        static const int test_loot = getenv("IMOQ_TEST_LOOT") ? atoi(getenv("IMOQ_TEST_LOOT")) : 0;
        if (test_loot > 0 && frame % test_loot == 0) {
            ccChar* kite = ccPartyManager.GetMemberChar(0);
            const char* name = ccGetItemName(10, 0);
            if (kite) {
                start_roll(10 << 16, kite->pos, name ? name : "?", imoq_self_id());
            }
        }
        take_affects();
        take_loot();
        take_field_uses();
        test_openbox(frame);
        return;
    }
    take_circles();
    follow();
    send_ai();
    take_affects();
    follow_boss();
    hp_authority();
    sp_authority();
    cond_authority();
    take_loot();
    open_used();
    take_field_uses();
    test_openbox(frame);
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
