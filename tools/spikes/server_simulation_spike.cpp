// FEASIBILITY SPIKE (docs/server.md, "approach A"): can a server's game simulate a field for
// players who aren't its party? IMOQ_SPIKE=1 on a --server that has warped into a field:
//   - its Kite is parked far away (no player at the centre of the simulation);
//   - every other player's avatar there becomes a player-type target (Kite's base type, a
//     character record of its own, on the target list, Kite's kind of hit box);
//   - objects wake by their distance from the nearest avatar;
//   - five seconds in, enemies of the field's loaded kinds are made next to the avatars;
//   - which avatar each enemy targets, and every hit that lands on an avatar, is logged.
// Throwaway code, kept for reference and out of the build (docs/server.md, "What the spikes
// showed"). To run it again, copy it into port/game/ and add back its hooks:
//   - net_presence.cpp: PC_NetAvatarList (the avatars here, with their peers), and a call to
//     PC_SpikeClientFrame from PC_NetFrame when PC_SpikeClientOn();
//   - a call to PC_SpikeFrame each frame on a --server when PC_SpikeOn();
//   - net_enemies.cpp: PC_NetNearestPlayer returns PC_SpikeNearest when PC_SpikeOn(), and
//     PC_NetAffect starts with PC_SpikeAffect (and PC_SpikeClientAffect for the control).
// IMOQ_SPIKE_ATTACK_ONLY=1: plain attacks only. IMOQ_SPIKE_CLIENT=1 on an ordinary game: the
// control (the same enemies next to a real Kite).
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/world_man.h"
#include "source/gamectrl.h"
#include "source/ccSaveData.h"
#include "source/player.h"
#include "source/menu.h"
#include "source/skill.h"
#include "source/skilltbl.h"
#include "system/libccs.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "math.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int PC_ServerMode(void);
int PC_NetAvatarList(ccChar** chars, int* peers, int max); // net_presence.cpp

namespace {

struct Made {
    ccChar* c;
    int peer;
    ccCharBaseParam base;
    ccSpcParam param;
    int hits;
    int targeted; // samples an enemy had it as its target
};
const int kMade = 8;
Made g_made[kMade];
int g_made_n;
int g_here;      // frames in this field
bool g_spawned;
ccEntryCtrl* g_ctrl; // the scene the avatars were made in

inline void wrap(float* dx, float* dy)
{
    float w = worldman->maxx - worldman->minx, h = worldman->maxy - worldman->miny;
    if (w > 0.0f) {
        *dx = *dx > w / 2.0f ? *dx - w : *dx < -w / 2.0f ? *dx + w : *dx;
    }
    if (h > 0.0f) {
        *dy = *dy > h / 2.0f ? *dy - h : *dy < -h / 2.0f ? *dy + h : *dy;
    }
}

Made* made_of(ccChar* c)
{
    for (int i = 0; i < g_made_n; i++) {
        if (g_made[i].c == c) {
            return &g_made[i];
        }
    }
    return 0;
}

void spawn_near(const float* at)
{
    int kinds[2], nk = 0;
    for (int i = 0; i < 0x12F && nk < 2; i++) {
        if (enemyTbl[i].entry.func && enemyTbl[i].entry.ccsc) {
            kinds[nk++] = i;
        }
    }
    if (!nk) {
        ps2_log("[spike] no enemy kind is loaded in this field");
        return;
    }
    for (int k = 0; k < 3; k++) {
        ccEntryParam ep;
        ccEntryParamClear(&ep);
        ep.type = 0;
        ep.id = kinds[k % nk];
        ep.area = g_entCtrl->area;
        ep.areaNum = g_entCtrl->areaNum;
        ep.floor = g_entCtrl->floor;
        ep.block = g_entCtrl->block;
        ep.entRoot = 2;
        ep.land = 1;
        ep.pos[0] = at[0] + 300.0f + 150.0f * k;
        ep.pos[1] = at[1] + 200.0f;
        ep.pos[2] = at[2];
        ep.pos[3] = 1.0f;
        ep.param[0] = ep.param[1] = ep.param[2] = -1;
        ccEntryObj* e = g_entCtrl->entryEnemy(&ep);
        ps2_log("[spike] made enemy kind %d (%s) at %.0f %.0f: %s", ep.id, e && e->base && e->base->name ? e->base->name : "?", ep.pos[0], ep.pos[1],
            e ? "ok" : "failed");
    }
}

// Skills whose note track's file is loaded here (or that have none), physical (type 1) and magic
// (type 2); an attack item (category 11) with a usable skill. Picked once per field.
int g_phys = -1, g_magic = -1, g_item = -1;

bool usable(int id)
{
    const char* f = skillTbl[id].filename;
    return !f || !*f || ccStream::GetCCSAdrsNE(f);
}

void pick_actions()
{
    int with_file = 0, loaded = 0;
    g_phys = g_magic = g_item = -1;
    for (int id = 6; id < 304; id++) {
        const char* f = skillTbl[id].filename;
        if (f && *f) {
            with_file++;
            loaded += ccStream::GetCCSAdrsNE(f) ? 1 : 0;
        }
        if (g_phys < 0 && (skillTbl[id].type & 1) && f && *f && usable(id)) {
            g_phys = id;
        }
        if (g_magic < 0 && (skillTbl[id].type & 2) && usable(id)) {
            g_magic = id;
        }
    }
    for (int i = 0; i < 64 && g_item < 0; i++) {
        ccItemParam* ip = ccGetItemParam((11 << 16) | i);
        if (ip && ip->name && ip->skillID > 1 && ip->skillID < 304 && usable(ip->skillID)) {
            g_item = (11 << 16) | i;
        }
    }
    ps2_log("[spike] skill files loaded here: %d of %d; physical skill %d (%s), magic %d (%s), attack item %x (%s)", loaded, with_file, g_phys,
        g_phys >= 0 ? skillTbl[g_phys].name : "-", g_magic, g_magic >= 0 ? skillTbl[g_magic].name : "-", g_item,
        g_item >= 0 ? ccGetItemParam(g_item)->name : "-");
}

} // namespace

bool PC_SpikeOn()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_SPIKE");
        on = PC_ServerMode() && e && *e && *e != '0' ? 1 : 0;
    }
    return on != 0;
}

// net_enemies.cpp (PC_NetNearestPlayer): the nearest avatar's distance.
float PC_SpikeNearest(float* pos, float dist)
{
    for (int i = 0; i < g_made_n; i++) {
        float dx = g_made[i].c->pos[0] - pos[0], dy = g_made[i].c->pos[1] - pos[1];
        wrap(&dx, &dy);
        float d = sqrtf(dx * dx + dy * dy);
        dist = d < dist ? d : dist;
    }
    return dist;
}

// net_enemies.cpp (PC_NetAffect): a hit on an avatar is counted, never applied.
int PC_SpikeAffect(ccChar* target, ccChar* by, int t, int p0)
{
    Made* m = made_of(target);
    if (!m) {
        return 0;
    }
    m->hits++;
    if (m->hits <= 40) {
        ps2_log("[spike] hit on player %d's avatar by %s: type %d, %d", m->peer, by && by->base && by->base->name ? by->base->name : "?", t, p0);
    }
    return 1;
}

// net_server.cpp (PC_NetServerFrame), each frame.
void PC_SpikeFrame()
{
    bool field = game && worldman && g_entCtrl && (game->area == 1 || game->area == 2);
    if (!field || game->request[0]) {
        g_here = 0;
        g_spawned = false;
        g_made_n = 0;
        return;
    }
    if (g_ctrl != g_entCtrl) { // a new scene: everything was made again
        g_ctrl = g_entCtrl;
        g_made_n = 0;
        g_spawned = false;
        g_here = 0;
    }
    g_here++;
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (kite && g_here == 60) {
        kite->pos[0] += 12000.0f; // nobody at the centre
        ccTransPosW2P(kite->posP, kite->pos);
        ps2_log("[spike] Kite parked 12000 away (at %.0f %.0f)", kite->pos[0], kite->pos[1]);
    }
    ccChar* av[kMade];
    int peers[kMade];
    int n = PC_NetAvatarList(av, peers, kMade);
    for (int i = 0; i < n; i++) {
        Made* m = made_of(av[i]);
        if (!m && g_made_n < kMade && kite) {
            m = &g_made[g_made_n++];
            memset(m, 0, sizeof *m);
            m->c = av[i];
            m->peer = peers[i];
            m->base = *kite->base; // Kite's type: a player character
            m->base.name = av[i]->base ? av[i]->base->name : (char*)"player";
            m->param = *(ccSpcParam*)kite->personality; // the live record: its real (worked out) abilities
            av[i]->base = &m->base;
            av[i]->personality = &m->param;
            ccCharHit& h = ((ccEntryObj*)av[i])->bodyHit;
            ccCharHit& kh = ((ccEntryObj*)kite)->bodyHit;
            h.mask = kh.mask;
            h.mask2 = kh.mask2;
            h.type = kh.type;
            h.radius = kh.radius;
            h.height = kh.height;
            h.attlibute = kh.attlibute;
            for (int k = 0; k < 4; k++) {
                h.offset[k] = kh.offset[k];
            }
            h.HitEnable();
            ps2_log("[spike] player %d's avatar is a player-type target now", m->peer);
        }
        if (!m) {
            continue;
        }
        ccChar* c = m->c;
        c->maxHP = 500;
        c->HP = 500;
        c->condition.dead = 0;
        ccCharHit& h = ((ccEntryObj*)c)->bodyHit;
        for (int k = 0; k < 3; k++) {
            h.pos[k] = c->pos[k];
        }
        if (!ccCheckTarget(c)) {
            ccEntryCmnd(c);
        }
    }
    if (!g_spawned && g_here >= 300 && g_made_n > 0) {
        g_spawned = true;
        spawn_near(g_made[0].c->pos);
        pick_actions();
    }
    if (g_here % 120 == 0 && g_spawned) {
        ccEntryObj* obj = g_entCtrl->enHead;
        char line[256];
        int len = snprintf(line, sizeof line, "[spike] targets:");
        for (int i = 0; i < g_entCtrl->enNum && obj && len < 220; i++, obj = obj->next) {
            ccEnemy* e = (ccEnemy*)obj;
            Made* m = e->targetFlag ? made_of(e->targetPtr) : 0;
            if (m) {
                m->targeted++;
            }
            len += snprintf(line + len, sizeof line - len, " %s(hp %d act %d)->%s", e->base && e->base->name ? e->base->name : "?", e->HP, e->actNum,
                !e->targetFlag ? "none" : m ? (m->peer == 1 ? "p1" : m->peer == 2 ? "p2" : m->peer == 3 ? "p3" : "p?") : e->targetPtr == kite ? "KITE" : "other");
        }
        ps2_log("%s", line);
    }
    // The players' own actions, worked out here: in turn a normal attack (as Kite's lands:
    // player.cpp, CheckNote 0x8005), a physical skill, a magic skill and an attack item, on the
    // nearest living enemy, a Razine first (it fights back only once hurt).
    static int round;
    if (g_spawned && g_here % 90 == 45) {
        round++;
        for (int i = 0; i < g_made_n; i++) {
            ccChar* a = g_made[i].c;
            a->SP = 999;
            ccEnemy* best = 0;
            float bd = 1e18f;
            ccEntryObj* obj = g_entCtrl->enHead;
            for (int j = 0; j < g_entCtrl->enNum && obj; j++, obj = obj->next) {
                ccEnemy* e = (ccEnemy*)obj;
                if (e->condition.dead || e->HP <= 0) {
                    continue;
                }
                float dx = e->pos[0] - a->pos[0], dy = e->pos[1] - a->pos[1];
                float d = dx * dx + dy * dy - (e->eneId == 0 ? 1e12f : 0.0f);
                if (d < bd) {
                    bd = d;
                    best = e;
                }
            }
            if (!best) {
                continue;
            }
            const char* en = best->base && best->base->name ? best->base->name : "?";
            int hp = best->HP;
            switch (getenv("IMOQ_SPIKE_ATTACK_ONLY") ? 0 : (round + i) % 4) {
            case 0: {
                int dmg = a->CalcBattleDamage(best, 1, 1.0f, -1); // skill 1: ATTACK (skilltbl_text.inc)
                best->EntryAffect(a, 1, dmg, 1, 0);
                ps2_log("[spike] player %d attacks %s (hp %d): %d", g_made[i].peer, en, hp, dmg);
                break;
            }
            case 1:
                if (g_phys >= 0) {
                    ccSkillRequest(a, best, g_phys);
                    ps2_log("[spike] player %d uses %s on %s (hp %d)", g_made[i].peer, skillTbl[g_phys].name, en, hp);
                }
                break;
            case 2:
                if (g_magic >= 0) {
                    ccSkillRequest(a, best, g_magic);
                    ps2_log("[spike] player %d casts %s on %s (hp %d)", g_made[i].peer, skillTbl[g_magic].name, en, hp);
                }
                break;
            case 3:
                if (g_item >= 0) {
                    ccItemSkillRequest(a, best, ccGetItemParam(g_item)->skillID, 1);
                    ps2_log("[spike] player %d uses item %s on %s (hp %d)", g_made[i].peer, ccGetItemParam(g_item)->name, en, hp);
                }
                break;
            }
        }
    }
    if (g_here % 1800 == 0) {
        for (int i = 0; i < g_made_n; i++) {
            ps2_log("[spike] player %d: %d hit(s), targeted in %d sample(s)", g_made[i].peer, g_made[i].hits, g_made[i].targeted);
        }
    }
}

// The control (IMOQ_SPIKE_CLIENT=1 on an ordinary game in a field): the same enemies next to a
// real Kite, hit once each to provoke them; every hit on Kite logged (PC_SpikeClientAffect).
bool PC_SpikeClientOn()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_SPIKE_CLIENT");
        on = !PC_ServerMode() && e && *e && *e != '0' ? 1 : 0;
    }
    return on != 0;
}

void PC_SpikeClientAffect(ccChar* target, ccChar* by, int t, int p0)
{
    static int n;
    if (target == ccPartyManager.GetMemberChar(0) && n++ < 40) {
        ps2_log("[spike] hit on Kite by %s: type %d, %d", by && by->base && by->base->name ? by->base->name : "?", t, p0);
    }
}

void PC_SpikeClientFrame()
{
    static int here;
    static ccEntryCtrl* ctrl;
    bool field = game && worldman && g_entCtrl && (game->area == 1 || game->area == 2) && !game->request[0];
    if (!field || ctrl != g_entCtrl) {
        here = 0;
        ctrl = g_entCtrl;
        return;
    }
    here++;
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (!kite) {
        return;
    }
    kite->HP = kite->maxHP; // stays up to be hit for the whole run
    if (here == 300) {
        spawn_near(kite->pos);
    }
    if (here > 360 && here % 30 == 0) {
        ccEntryObj* obj = g_entCtrl->enHead;
        for (int j = 0; j < g_entCtrl->enNum && obj; j++, obj = obj->next) {
            ccEnemy* e = (ccEnemy*)obj;
            static bool hurt[64];
            if (e->eneId != 0 || e->HP <= 0 || j >= 64 || hurt[j]) {
                continue;
            }
            int dmg = kite->CalcBattleDamage(e, 1, 1.0f, -1);
            if (dmg > 0) {
                e->EntryAffect(kite, 1, dmg, 1, 0);
                hurt[j] = true;
                ps2_log("[spike] Kite hurts %s once: %d", e->base->name, dmg);
            }
        }
    }
    if (here % 300 == 0 && here > 300) {
        ccEntryObj* obj = g_entCtrl->enHead;
        char line[256];
        int len = snprintf(line, sizeof line, "[spike] Kite's enemies:");
        for (int i = 0; i < g_entCtrl->enNum && obj && len < 220; i++, obj = obj->next) {
            ccEnemy* e = (ccEnemy*)obj;
            len += snprintf(line + len, sizeof line - len, " %s(hp %d act %d %s)", e->base && e->base->name ? e->base->name : "?", e->HP, e->actNum,
                !e->targetFlag ? "no target" : e->targetPtr == kite ? "on Kite" : "other");
        }
        ps2_log("%s", line);
    }
}
