// What other players' Kites do and have, on their party members here (docs/online.md).
//
// Actions: every attack, skill and item use starts as a skill request (skill.cpp:
// _ccSkillRequest). Kite's go to the rest of the party, and each game makes the same request for
// that player's party member, so the game plays it as it does a party member's: the animation,
// the voice line, the sounds and effects (fellow.cpp: Action). What it does is the player's own
// game's business: the hits it would land here are dropped (net_enemies.cpp: PC_NetAffect), and
// so are the conditions it would give (skill.cpp: _ccSkillModifyCondition asks
// PC_NetSkillReplayed); the real ones come from that game.
//
// Hit reactions: when Kite flinches from a hit (player.cpp: act 7 or 8, his own game's hit), the
// party is told which, and his copy flinches the same way (a hit on a copy only shows here: its
// HP is its player's). The leader's NPCs' flinches go out the same way.
//
// Conditions: Kite's (ccChar::condition: poison, paralysis, speed and the rest) and his stat
// changes (ccSpcParam::temp and its timers, ::time) go to the rest of the party when they come
// or go, and now and then while they last; the player's party member here takes them, and the
// game shows them on it as on anyone (common.cpp: DispConditionEffect, and the party panel). What
// their gear gives (drains, critical hits, no damage) is as their game tells it, never worked out
// from the gear of the member here, which can hold another weapon (net_members.cpp: pick_job).
//
// Scenes: while one plays here (evmng.cpp: MenuBan puts every party member in its manual mode, so
// it walks the bodies; port/game/net_members.cpp steers them only outside it), nothing of the
// other players' shows on their bodies: actions and flinches are dropped and conditions wait (the
// scene clears everyone's), applied again once it ends.
//
// Targets travel as the party knows them: an enemy by the leader's number for it (a member's
// puppets carry it), a player by their peer id (Kite as ours), an NPC party member by cast id.
// The leader's NPC party members' actions go out the same way, with their cast id as the actor
// (net_members.cpp keeps their copies).
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/spcchar.h"
#include "source/skill.h"
#include "source/world_man.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/player.h"
#include "string.h"
#include "../net/presence.h"
#include "source/constants.h"

extern "C" void ps2_log(const char* fmt, ...);
int PC_NetMemberPeerOf(ccChar* c); // port/game/net_members.cpp
ccChar* PC_NetMemberCharOf(int peer);
int PC_NetEnemyRef(ccChar* c);     // port/game/net_enemies.cpp
ccChar* PC_NetEnemyByRef(int id);
int PC_NetApplyingHit();
int PC_NetNpcCopy(ccChar* c);      // port/game/net_members.cpp
int PC_NetNpcId(ccChar* c);
ccChar* PC_NetNpcChar(int id);
void PC_NetNpcNote(int peer, int kind, const void* data, int size);
void PC_NetNpcSaid(int peer, const void* data, int size);
int PC_NetLeaderNpcs(ccChar** chars, int* ids);
void PC_NetStoryNote(int peer, int kind, const void* data, int size); // port/game/net_story.cpp
void PC_NetOcarinaNote(int peer);                                     // port/game/net_presence.cpp

namespace {

const int kAction = 1;
const int kCondition = 2;
const int kNpcCondition = 5; // the leader's NPC party member's: its cast id, then a ConditionNote
const int kNpcSays = 6;      // net_members.cpp
const int kReact = 7;        // a flinch: the actor (0 Kite, else the leader's NPC's cast id), then the act
const int kStory = 8;        // the leader's story (net_story.cpp): an event played
const int kStoryAnswer = 9;  // ... an answer to a question
const int kStoryPhase = 10;  // ... its scene's load at a phase
const int kStoryAsk = 11;    // ... a member asks for the events played
const int kStoryLog = 12;    // ... the leader's list of them
const int kStoryNotice = 13; // ... a line for the chat (a solo area)
const int kStoryStep = 17;   // ... the party leader did a lesson step (the tutorial's; 14 is kOcarina's)
const int kOcarina = 14;     // a member used a Sprite Ocarina: the leader takes the party out (net_presence.cpp)
const int kConditionRefresh = 180; // frames between sends while a condition lasts

enum { kNone = 0, kEnemy = 1, kPlayer = 2, kNpc = 3 };

#pragma pack(push, 1)
struct ActionNote {
    short id;      // the skill (0 ends Kite's, 1 his normal attack)
    char type;     // 0 a skill, 1 an item without its animation, 2 with
    char target;   // kNone, kEnemy, kPlayer, kNpc
    short ref;     // the enemy's number, the player's peer id, or the NPC's cast id
    char actor;    // 0 the sender's Kite, else the cast id of the leader's NPC party member who acted
    char pad;
    float pos[3];  // where Kite stood, and his facing
    float dir;
};
struct ConditionNote {
    short cond[16];  // ccCondition, dead to speed (dead is the HP's business: not taken)
    float speedValue;
    short temp[16];  // ccSpcParam::temp, ::time (ccCharParamElement)
    short time[16];
};
#pragma pack(pop)

typedef unsigned long long Signature; // signature(): which conditions are on

bool g_replaying; // a request for another player's party member is being made
int g_last_sent = -1;
ConditionNote g_cond_sent;
Signature g_cond_sig_sent;
int g_cond_frames;

ccChar* kite()
{
    return ccPartyManager.GetMemberChar(0);
}

bool in_field()
{
    return game && worldman && (game->area == 1 || game->area == 2);
}

bool in_scene() // an event scene plays here (evmng.cpp: MenuBan to MenuClr)
{
    return eventMng && eventMng->puppetShow;
}

// The party's conditions are set aside (common.cpp: ccStoreSpcCondition, then ClearCondition) while a
// scene plays (evmng.cpp: MenuBan to MenuClr) and while a spring has its menu up (menu.cpp:
// ccMenuFountain), and put back at its end. What Kite shows meanwhile isn't his: told to anyone, his
// buffs would be taken as gone, and as given by nothing once they're back.
bool conditions_aside()
{
    return in_scene() || (ccMenu && ccMenu->menu >= kMenuFountain && ccMenu->menu <= kMenuFountain3);
}

void read_conditions(ccChar* c, ccSpcParam* p, ConditionNote* n)
{
    memset(n, 0, sizeof *n);
    memcpy(n->cond, &c->condition, sizeof n->cond);
    n->speedValue = c->condition.speedValue;
    if (p) {
        memcpy(n->temp, &p->temp, sizeof n->temp);
        memcpy(n->time, &p->time, sizeof n->time);
    }
}

// Which conditions are on (their timers count down every frame; this changes when one comes or
// goes): a bit per condition after dead, then two per change of ccCharParamElement's sixteen
// values (the battle abilities, the elements, the tolerances), up or down.
Signature signature(const ConditionNote& n)
{
    Signature sig = 0;
    for (int k = 1; k < 16; k++) {
        if (n.cond[k]) {
            sig |= 1ull << k;
        }
    }
    for (int k = 0; k < 16; k++) {
        if (n.time[k] && n.temp[k]) {
            sig |= 1ull << (16 + k * 2 + (n.temp[k] > 0 ? 0 : 1));
        }
    }
    if (n.cond[15] && n.speedValue > 1.0f) {
        sig |= 1ull; // faster, not slower (the same timer)
    }
    return sig;
}

void send_conditions()
{
    ccChar* k = kite();
    if (!k || conditions_aside()) {
        return;
    }
    ConditionNote n;
    read_conditions(k, ccGetCharParam(0), &n);
    Signature sig = signature(n);
    g_cond_frames++;
    if (sig == g_cond_sig_sent && (!sig || g_cond_frames < kConditionRefresh)) {
        return;
    }
    g_cond_sig_sent = sig;
    g_cond_frames = 0;
    g_cond_sent = n;
    imoq_member_send(kCondition, &n, sizeof n);
}

// Leading: the party's NPCs' conditions too, the same way (by cast id).
Signature g_npc_sig_sent[imoq::kTotalCharacterCount];
int g_npc_cond_frames[imoq::kTotalCharacterCount];

void send_npc_conditions()
{
    if (conditions_aside()) {
        return;
    }
    ccChar* chars[2];
    int ids[2];
    int n = PC_NetLeaderNpcs(chars, ids);
    for (int i = 0; i < n; i++) {
        int id = ids[i];
        ConditionNote note;
        read_conditions(chars[i], (ccSpcParam*)chars[i]->personality, &note);
        Signature sig = signature(note);
        g_npc_cond_frames[id]++;
        if (sig == g_npc_sig_sent[id] && (!sig || g_npc_cond_frames[id] < kConditionRefresh)) {
            continue;
        }
        g_npc_sig_sent[id] = sig;
        g_npc_cond_frames[id] = 0;
        unsigned char buf[1 + sizeof note];
        buf[0] = (unsigned char)id;
        memcpy(buf + 1, &note, sizeof note);
        imoq_member_send(kNpcCondition, buf, sizeof buf);
    }
}

// The latest conditions of each player (by peer), kept until their party member is here to take
// them (a scene makes the party again: taken again whenever theirs differ).
const int kPeers = 16;
ConditionNote g_cond[kPeers];
bool g_cond_have[kPeers];
ConditionNote g_npc_cond[imoq::kTotalCharacterCount]; // the leader's NPCs', by cast id
bool g_npc_cond_have[imoq::kTotalCharacterCount];

// Puts conditions n on c, when the ones on differ (their timers run down here meanwhile).
void put_conditions(ccChar* c, const ConditionNote& n, const char* who, int which)
{
    if (!c || c->condition.dead) {
        return;
    }
    ccSpcParam* p = (ccSpcParam*)c->personality;
    ConditionNote now;
    read_conditions(c, p, &now);
    if (signature(now) == signature(n)) {
        return;
    }
    ps2_log("[actions] %s %d: conditions %016llx", who, which, signature(n));
    short dead = c->condition.dead;
    memcpy(&c->condition, n.cond, sizeof n.cond);
    c->condition.dead = dead;
    c->condition.speedValue = n.speedValue;
    if (p) {
        memcpy(&p->temp, n.temp, sizeof n.temp);
        memcpy(&p->time, n.time, sizeof n.time);
    }
}

void take_conditions()
{
    for (int id = 1; id < imoq::kTotalCharacterCount; id++) {
        if (g_npc_cond_have[id]) {
            ccChar* c = PC_NetNpcChar(id);
            if (c && PC_NetNpcCopy(c)) {
                put_conditions(c, g_npc_cond[id], "the leader's NPC", id);
            }
        }
    }
    for (int peer = 0; peer < kPeers; peer++) {
        if (!g_cond_have[peer]) {
            continue;
        }
        put_conditions(PC_NetMemberCharOf(peer), g_cond[peer], "player", peer);
    }
}

void replay(int peer, const ActionNote& a)
{
    ccSpcChar* c = (ccSpcChar*)(a.actor ? (peer == imoq_party_leader() ? PC_NetNpcChar(a.actor) : 0) : PC_NetMemberCharOf(peer));
    if (!c || !c->dispSW || c->condition.dead) {
        return;
    }
    ccChar* tp = 0;
    if (a.target == kEnemy) {
        tp = PC_NetEnemyByRef(a.ref);
    }
    else if (a.target == kPlayer) {
        tp = a.ref == imoq_self_id() ? kite() : PC_NetMemberCharOf(a.ref);
    }
    else if (a.target == kNpc) {
        tp = PC_NetNpcChar(a.ref);
    }
    if (a.id > 1 && !tp) {
        tp = c; // someone this game doesn't have: on themself, so it still plays
    }
    if (a.id == 1 && !tp) {
        return; // a normal attack on an enemy not here
    }
    if (a.id) {
        // Where the player stood: the skill starts from there, facing their way (the party member
        // walks a little behind).
        float dx = a.pos[0] - c->pos[0], dy = a.pos[1] - c->pos[1];
        if (dx * dx + dy * dy < 300.0f * 300.0f) {
            for (int k = 0; k < 3; k++) {
                c->pos[k] = a.pos[k];
            }
            ccTransPosW2P(c->posP, c->pos);
        }
        c->dirc[2] = a.dir;
        c->moveFlag = 0;
    }
    if (a.id > 1) {
        ps2_log("[actions] %s %d: skill %d (type %d) on %s", a.actor ? "the leader's NPC" : "player", a.actor ? a.actor : peer, a.id, a.type,
            tp == c ? "themself" : tp == kite() ? "Kite" : "a target");
    }
    g_replaying = true;
    _ccSkillRequest(c, tp, a.id, a.type);
    g_replaying = false;
}

} // namespace

// A character's conditions as a condition note (docs/server.md: a server keeps players'), for
// net_enemies.cpp: its size, reading one, which are on, putting one on.
int PC_CondAside()
{
    return conditions_aside() ? 1 : 0;
}

int PC_CondSize()
{
    return (int)sizeof(ConditionNote);
}

void PC_CondRead(ccChar* c, void* out)
{
    read_conditions(c, (ccSpcParam*)c->personality, (ConditionNote*)out);
}

unsigned long long PC_CondSig(const void* note)
{
    return signature(*(const ConditionNote*)note);
}

// common.cpp (ConditionBattleEffect): what gear gives a character has just been worked out. On a
// copy of another game's character it is what that game told instead (a player's who told nothing in
// a field: none, as conditions are told there while there are any). Worked out here and told there,
// the two took turns on a copy whose gear differs.
void PC_NetBattleEffects(ccChar* c)
{
    static const ConditionNote none = {};
    const int peer = PC_NetMemberPeerOf(c);
    const int npc = peer < 0 ? PC_NetNpcCopy(c) : 0;
    const ConditionNote* n = nullptr;
    if (peer >= 0 && peer < kPeers) {
        n = g_cond_have[peer] ? &g_cond[peer] : in_field() ? &none : nullptr;
    }
    else if (npc > 0 && npc < imoq::kTotalCharacterCount && g_npc_cond_have[npc]) {
        n = &g_npc_cond[npc];
    }
    if (n) {
        c->condition.drainHP = n->cond[2];
        c->condition.drainSP = n->cond[3];
        c->condition.critical = n->cond[4];
        c->condition.dying = n->cond[5];
        c->condition.invincible = n->cond[6];
    }
}

void PC_CondPut(ccChar* c, const void* note, const char* who)
{
    put_conditions(c, *(const ConditionNote*)note, who, 0);
}

// skill.cpp (_ccSkillRequest): a skill request; Kite's go to the rest of the party.
void PC_NetSkillRequest(ccChar* cp, ccChar* tp, int id, int type)
{
    if (g_replaying || !cp || !imoq_online_active() || !imoq_party_in() || !in_field()) {
        return;
    }
    // Kite's, or, leading, one of the party's NPCs' (not a copy: those are another game's).
    int actor = 0;
    if (cp != kite()) {
        actor = imoq_party_leading() && !PC_NetNpcCopy(cp) ? PC_NetNpcId(cp) : 0;
        if (!actor) {
            return;
        }
    }
    static int last_sent[imoq::kTotalCharacterCount]; // by actor: Kite's at 0
    if (id == 0 && last_sent[actor] <= 0) {
        return; // ending nothing (Kite ends his often)
    }
    last_sent[actor] = id;
    g_last_sent = last_sent[0];
    ActionNote a;
    memset(&a, 0, sizeof a);
    a.id = (short)id;
    a.type = (char)type;
    a.actor = (char)actor;
    if (tp && tp != cp) {
        int ref = PC_NetEnemyRef(tp);
        int peer = ref ? -1 : PC_NetMemberPeerOf(tp);
        int npc = ref || peer >= 0 ? 0 : PC_NetNpcId(tp);
        if (ref) {
            a.target = kEnemy;
            a.ref = (short)ref;
        }
        else if (peer >= 0) {
            a.target = kPlayer;
            a.ref = (short)peer;
        }
        else if (tp == kite()) {
            a.target = kPlayer; // an NPC's on the leader's own Kite
            a.ref = (short)imoq_self_id();
        }
        else if (npc) {
            a.target = kNpc;
            a.ref = (short)npc;
        }
    }
    else if (tp == cp) {
        a.target = actor ? kNpc : kPlayer;
        a.ref = (short)(actor ? actor : imoq_self_id());
    }
    for (int k = 0; k < 3; k++) {
        a.pos[k] = cp->pos[k];
    }
    a.dir = cp->dirc[2];
    imoq_member_send(kAction, &a, sizeof a);
}

// skill.cpp (_ccSkillModifyCondition): 1 when the condition skill is another player's party
// member's, replayed here (the condition it gives comes from their game), not a hit from the
// network being applied.
int PC_NetSkillReplayed(ccChar* creator)
{
    return creator && !PC_NetApplyingHit() && (PC_NetMemberPeerOf(creator) >= 0 || PC_NetNpcCopy(creator)) ? 1 : 0;
}

// Each frame (net_presence.cpp: PC_NetFrame): Kite's conditions out; the others' actions and
// conditions in.
namespace {

// Flinches (act 7 or 8) as they start, of Kite and, leading, the party's NPCs.
short g_prev_act[imoq::kTotalCharacterCount];

void watch_react(ccChar* c, int actor)
{
    if (!c || actor < 0 || actor >= imoq::kTotalCharacterCount) {
        return;
    }
    short act = ((ccSpcChar*)c)->actNum;
    if ((act == 7 || act == 8) && g_prev_act[actor] != act) {
        char note[2] = { (char)actor, (char)act };
        imoq_member_send(kReact, note, sizeof note);
    }
    g_prev_act[actor] = act;
}

void send_reacts()
{
    watch_react(kite(), 0);
    ccChar* chars[2];
    int ids[2];
    int n = PC_NetLeaderNpcs(chars, ids);
    for (int i = 0; i < n; i++) {
        watch_react(chars[i], ids[i]);
    }
}

// Another's flinch on their copy here, as the game makes one (fellow.cpp: Influence).
void react(int peer, int actor, int act)
{
    ccSpcChar* c = (ccSpcChar*)(actor ? (peer == imoq_party_leader() ? PC_NetNpcChar(actor) : 0) : PC_NetMemberCharOf(peer));
    if (!c || !c->dispSW || c->condition.dead || c->actNum >= 7 || (act != 7 && act != 8)) {
        return;
    }
    c->SetActNum((short)act);
    c->pauseSW = 1;
    c->stopFlag = 1;
    c->moveFlag = 0;
    c->trajectorySW = 0;
}

// Party notes are read here, on the game control thread, which doesn't run while a scene loads; the
// story's (net_story.cpp) are needed on the event thread then (PC_NetStoryPump), which keeps the
// others it reads, in order, for here.
struct Pending {
    int peer, kind, size;
    char data[256];
};
const int kPending = 64;
Pending g_pending[kPending];
int g_pending_n;

bool story_kind(int kind)
{
    return kind == kStory || kind == kStoryAnswer || kind == kStoryPhase || kind == kStoryAsk || kind == kStoryLog || kind == kStoryNotice
        || kind == 15 || kind == 16 || kind == kStoryStep || kind == 18 || kind == 19; // (15, 16: a borrowed story's; 18: the server's story waiting for the party; 19: the leader's volume: net_story.cpp)
}

int take_note(int* peer, int* kind, void* data, int max)
{
    if (g_pending_n) {
        Pending& p = g_pending[0];
        int n = p.size < max ? p.size : max;
        *peer = p.peer;
        *kind = p.kind;
        memcpy(data, p.data, n);
        g_pending_n--;
        memmove(g_pending, g_pending + 1, g_pending_n * sizeof g_pending[0]);
        return n;
    }
    return imoq_member_take(peer, kind, data, max);
}

} // namespace

// net_story.cpp (the event thread): the story's notes now; the others wait for PC_NetActionsFrame.
void PC_NetStoryPump()
{
    while (1) {
        int peer, kind;
        char buf[256];
        int n = imoq_member_take(&peer, &kind, buf, sizeof buf);
        if (n < 0) {
            break;
        }
        if (story_kind(kind)) {
            PC_NetStoryNote(peer, kind, buf, n);
        }
        else if (g_pending_n < kPending) {
            Pending& p = g_pending[g_pending_n++];
            p.peer = peer;
            p.kind = kind;
            p.size = n;
            memcpy(p.data, buf, n);
        }
    }
}

void PC_NetActionsFrame()
{
    if (!imoq_online_active() || !imoq_party_in()) {
        g_last_sent = -1;
        g_cond_sig_sent = 0;
        memset(g_cond_have, 0, sizeof g_cond_have);
        memset(g_npc_cond_have, 0, sizeof g_npc_cond_have);
        memset(g_npc_sig_sent, 0, sizeof g_npc_sig_sent);
        while (1) { // (an instance's story notes come without a party: net_story.cpp, milestone 6c)
            int peer, kind;
            char buf[256];
            int n = take_note(&peer, &kind, buf, sizeof buf);
            if (n < 0) {
                break;
            }
            if (story_kind(kind)) {
                PC_NetStoryNote(peer, kind, buf, n);
            }
        }
        return;
    }
    for (int peer = 0; peer < kPeers; peer++) { // (a number can come back as someone else's)
        g_cond_have[peer] = g_cond_have[peer] && imoq_party_has(peer);
    }
    if (in_field()) {
        send_conditions();
        send_npc_conditions();
        send_reacts();
    }
    while (1) {
        int peer, kind;
        char buf[256];
        int n = take_note(&peer, &kind, buf, sizeof buf);
        if (n < 0) {
            break;
        }
        if (kind == kAction && n == (int)sizeof(ActionNote) && in_field() && !in_scene()) {
            ActionNote a;
            memcpy(&a, buf, sizeof a);
            if (a.id >= 0 && a.id < 304 && a.type >= 0 && a.type <= 2) {
                replay(peer, a);
            }
        }
        else if (kind == 3 || kind == 4) { // the leader's NPC party members (net_members.cpp)
            PC_NetNpcNote(peer, kind, buf, n);
        }
        else if (kind == kReact && n == 2 && in_field() && !in_scene()) {
            react(peer, (unsigned char)buf[0], buf[1]);
        }
        else if (story_kind(kind)) {
            PC_NetStoryNote(peer, kind, buf, n);
        }
        else if (kind == kNpcSays) {
            PC_NetNpcSaid(peer, buf, n);
        }
        else if (kind == kOcarina) {
            PC_NetOcarinaNote(peer);
        }
        else if (kind == kNpcCondition && n == 1 + (int)sizeof(ConditionNote) && peer == imoq_party_leader()) {
            int id = (unsigned char)buf[0];
            if (id > 0 && id < imoq::kTotalCharacterCount) {
                memcpy(&g_npc_cond[id], buf + 1, sizeof(ConditionNote));
                g_npc_cond_have[id] = true;
            }
        }
        else if (kind == kCondition && n == (int)sizeof(ConditionNote) && peer >= 0 && peer < kPeers) {
            memcpy(&g_cond[peer], buf, sizeof(ConditionNote));
            g_cond_have[peer] = true;
        }
    }
    if (in_field() && !in_scene()) {
        take_conditions();
    }
}
