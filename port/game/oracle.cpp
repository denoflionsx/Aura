// The rules oracle (docs/mmo-server.md, milestone 0): with IMOQ_ORACLE=<file>, the game writes
// what its rules decided, one JSON object a line, so a rules implementation outside the engine
// (mmo/, the from-scratch server's) can be run on the same inputs and its answers compared
// (mmo/oracle: imoq_oracle diff <file>).
//
// A record holds everything the rule read, every random draw it made (in order), and what it
// decided. Draws are recorded rather than reproduced: the game's rand() is the host C library's,
// which differs between Windows and Linux.
//
// Records ("k"):
//   "trace"  the first line: format version, the platform.
//   "dmg"    ccChar::CalcBattleDamage (common.cpp), one hit's damage: see dmg_begin for the fields.
//   "think"  with IMOQ_ORACLE_THINK=1 as well: one enemy's tick (ccEnemy::main, enemy.cpp), its
//            state before, after the tick and after its step and animation, with the ccRand draws
//            the tick made: see PC_OracleThinkBegin. Run with --no-dynamic-timestep (each frame a
//            tick, the animation stepped once a tick).
//
// IMOQ_TEST_HP=N (testing, for long fights to record): Kite's maximum HP is N, and below half he's
// healed to full. See PC_OracleFrame.
//
// "%p" in the path becomes the process id, for a server whose instances inherit the variable.
// Written on the game thread with no allocation (a line is built in a fixed buffer): the
// game's code runs on the PS2 heap.
#include "pc_frames.h"
#include "portability.h"
#include "source/common.h"
#include "source/constants.h"
#include "source/party.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/entctrl.h"
#include "source/boss.h"
#include "source/bosstbl.h"
#include "source/skillparam.h"
#include "source/menu.h"
#include "source/ccSaveData.h"
#include "source/equiptbl.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/player.h"
#include "system/libccs2.h"
#include "source/hit.h"
#include "source/skill.h"
#include "system/system.h"
#include "source/world_man.h"
#include "math.h"
#include "stdlib.h"
#include "string.h"
#include "stdio.h"
#include "stdarg.h"

extern "C" int imoq_host_pid(void); // port/ps2/game_hooks.cpp
extern "C" void ps2_log(const char* fmt, ...);
int PC_AddedWeaponByKey(int category, const char* key); // port/game/weapons.cpp
int PC_DebugStrongOn();      // debug_tools.cpp

namespace {

const int kVersion = 1;

FILE* oracle_file()
{
    static int opened;
    static FILE* f;
    if (!opened) {
        opened = 1;
        const char* env = getenv("IMOQ_ORACLE");
        if (env && *env) {
            char path[1024];
            int n = 0;
            for (const char* c = env; *c && n < (int)sizeof path - 16; c++) {
                if (c[0] == '%' && c[1] == 'p') {
                    n += snprintf(path + n, sizeof path - n, "%d", imoq_host_pid());
                    c++;
                }
                else {
                    path[n++] = *c;
                }
            }
            path[n] = 0;
            f = fopen(path, "w");
            if (f) {
#if defined(_WIN32)
                const char* platform = "windows";
#else
                const char* platform = "linux";
#endif
                fprintf(f, "{\"k\":\"trace\",\"v\":%d,\"platform\":\"%s\"}\n", kVersion, platform);
                fflush(f);
            }
            ps2_log(f ? "[oracle] recording the rules' decisions to %s" : "[oracle] cannot write %s", path);
        }
    }
    return f;
}

struct Line {
    char buf[32768];
    int n;
    void add(const char* fmt, ...)
    {
        if (n >= (int)sizeof buf) {
            return;
        }
        va_list ap;
        va_start(ap, fmt);
        int w = vsnprintf(buf + n, sizeof buf - n, fmt, ap);
        va_end(ap);
        if (w > 0) {
            n += w;
        }
    }
    void abt(const char* key, const ccBattleAbility* b)
    {
        add(",\"%s\":[%d,%d,%d,%d,%d,%d,%d,%d]", key, b->pAtk, b->pDef, b->pHit, b->pEva, b->mAtk, b->mDef, b->mHit, b->mEva);
    }
    void att(const char* key, const ccAttribute* a)
    {
        add(",\"%s\":[%d,%d,%d,%d,%d,%d]", key, a->soil, a->water, a->fire, a->wind, a->thunder, a->dark);
    }
};

// One hit in flight (CalcBattleDamage doesn't nest: what it starts is queued).
struct Hit {
    int on;
    Line line;
    int draws[8];
    int ndraws;
    int target_kind; // 0 none, 1 enemy, 2 boss (for the PP after)
};
Hit g_hit;

// Which of the game's parameter blocks a character's type picks (CalcBattleDamage's order):
// 1 a player character, 2 an enemy, 3 a boss, 0 none (gimmicks: the defaults).
int kind_of(int type)
{
    if (type & 7) {
        return 1;
    }
    if (type & 0x60) {
        return 2;
    }
    if (type & 0x80) {
        return 3;
    }
    return 0;
}

} // namespace

int PC_OracleRand()
{
    int r = rand();
    if (g_hit.on && g_hit.ndraws < (int)(sizeof g_hit.draws / sizeof g_hit.draws[0])) {
        g_hit.draws[g_hit.ndraws++] = r;
    }
    return r;
}

// Fields, as CalcBattleDamage reads them:
//   by: ty (base->type), id, kind (kind_of), bt/at (the battle abilities and attributes its kind
//       reads; absent for kind 0), con [critical, dying, drainHP, drainSP, invincible] (its
//       condition), nodeath (a player character's noDeathFlag)
//   to: ty, id, kind, hp, sp, bt/at, inv (its condition.invincible), ent (as ccEnemy: entParam.entRoot
//       set, read whatever the type, as the game does), and for enemies and bosses ebt/eat (the
//       table's elm values), ex (Exdefense), pp [PP, PPcount], ppd [maxPP, pDefPP, mDefPP],
//       cde (enemies: ccCheckDrainEnemy, which keeps PP off when set)
//   sk: atk, hit, at, type, cost, rate (dmgRate)
//   mag (%.9g), h, forbid (ccMenu->forbid), plcol (saveData->plcol), dbg (--debug-strong: the
//   outcome isn't the rules')
//   then, at the end: r (the draws), dmg, rec, and pp [PP, PPcount] after for enemies and bosses.
void PC_OracleDamageBegin(ccChar* by, ccChar* t, ccSkillParam* sk, float mag, int h)
{
    FILE* f = oracle_file();
    if (!f || g_hit.on) {
        return;
    }
    Line& l = g_hit.line;
    l.n = 0;
    g_hit.ndraws = 0;
    g_hit.target_kind = 0;

    l.add("{\"k\":\"dmg\",\"swap\":%d", gSwapCount.load());

    int bty = by->base->type;
    int bk = kind_of(bty);
    l.add(",\"by\":{\"ty\":%d,\"id\":%d,\"kind\":%d", bty, by->base->id, bk);
    if (bk == 1) {
        l.abt("bt", &((ccSpcParam*)by->personality)->real.battleAbility);
        l.att("at", &((ccSpcParam*)by->personality)->real.attribute);
    }
    else if (bk == 2) {
        l.abt("bt", &((ccEnemyParam*)by->personality)->real.battleAbility);
        l.att("at", &((ccEnemyParam*)by->personality)->real.attribute);
    }
    else if (bk == 3) {
        l.abt("bt", &((ccBossParam*)by->personality)->real.battleAbility);
        l.att("at", &((ccBossParam*)by->personality)->real.attribute);
    }
    ccCondition* con = by->GetCondition();
    l.add(",\"con\":[%d,%d,%d,%d,%d]", con->critical, con->dying, con->drainHP, con->drainSP, con->invincible);
    l.add(",\"nodeath\":%d}", bk == 1 ? (int)((ccSpcChar*)by)->noDeathFlag : 0);

    int tty = TypeOf(t);
    int tk = kind_of(tty);
    l.add(",\"to\":{\"ty\":%d,\"id\":%d,\"kind\":%d,\"hp\":%d,\"sp\":%d", tty, t->base->id, tk, t->HP, t->SP);
    if (tk == 1) {
        l.abt("bt", &((ccSpcParam*)t->personality)->real.battleAbility);
        l.att("at", &((ccSpcParam*)t->personality)->real.attribute);
    }
    else if (tk == 2) {
        ccEnemyParamData* epd = ccGetEnemyParam(t->base->id);
        ccEnemyParam* ep = EnemyParamOf(t);
        l.abt("bt", &ep->real.battleAbility);
        l.att("at", &ep->real.attribute);
        l.abt("ebt", &epd->elm.battleAbility);
        l.att("eat", &epd->elm.attribute);
        l.add(",\"ex\":%d,\"pp\":[%d,%d],\"ppd\":[%d,%d,%d],\"cde\":%d", epd->Exdefense, ep->PP, ep->PPcount, epd->maxPP, epd->pDefPP,
              epd->mDefPP, (int)ccCheckDrainEnemy(t->base->id));
        g_hit.target_kind = 1;
    }
    else if (tk == 3) {
        ccBossParamData* bpd = ccGetBossParam(t->base->id);
        ccBossParam* bp = BossParamOf(t);
        l.abt("bt", &bp->real.battleAbility);
        l.att("at", &bp->real.attribute);
        l.abt("ebt", &bpd->elm.battleAbility);
        l.att("eat", &bpd->elm.attribute);
        l.add(",\"ex\":%d,\"pp\":[%d,%d],\"ppd\":[%d,%d,%d]", bpd->Exdefense, bp->PP, bp->PPcount, bpd->maxPP, bpd->pDefPP, bpd->mDefPP);
        g_hit.target_kind = 2;
    }
    l.add(",\"inv\":%d,\"ent\":%d}", t->condition.invincible, ((ccEnemy*)t)->entParam.entRoot ? 1 : 0);

    l.add(",\"sk\":{\"atk\":%d,\"hit\":%d", sk->atk, sk->hit);
    l.att("at", &sk->attribute);
    l.add(",\"type\":%d,\"cost\":%d,\"rate\":%d}", sk->type, sk->cost, sk->dmgRate);

    l.add(",\"mag\":%.9g,\"h\":%d,\"forbid\":%d,\"plcol\":%d,\"dbg\":%d", (double)mag, h, ccMenu ? ccMenu->forbid : 0, saveData ? saveData->plcol : 0,
          PC_DebugStrongOn());
    g_hit.on = 1;
}

void PC_OracleDamageEnd(ccChar* t, int dmg, int rec)
{
    if (!g_hit.on) {
        return;
    }
    g_hit.on = 0;
    Line& l = g_hit.line;
    l.add(",\"r\":[");
    for (int i = 0; i < g_hit.ndraws; i++) {
        l.add(i ? ",%d" : "%d", g_hit.draws[i]);
    }
    l.add("],\"dmg\":%d,\"rec\":%d", dmg, rec);
    if (g_hit.target_kind == 1) {
        ccEnemyParam* ep = EnemyParamOf(t);
        l.add(",\"pp\":[%d,%d]", ep->PP, ep->PPcount);
    }
    else if (g_hit.target_kind == 2) {
        ccBossParam* bp = BossParamOf(t);
        l.add(",\"pp\":[%d,%d]", bp->PP, bp->PPcount);
    }
    l.add("}\n");
    if (l.n >= (int)sizeof l.buf) {
        ps2_log("[oracle] a record was too long for its line; dropped");
        return;
    }
    FILE* f = oracle_file();
    fwrite(l.buf, 1, l.n, f);
    fflush(f);
}

namespace {

// IMOQ_TEST_COND=name:chance,... (testing): Kite holds those conditions each frame, for recording
// the draws they make (CalcBattleDamage: critical, dying, drainhp, drainsp, invincible; chances in
// percent). IMOQ_TEST_EVADE=V: his record's physical and magic evasion are V (which a server's
// proxy takes from his record), so enemies land their hits. Both stay in the save if it's saved.
void test_conditions(ccChar* kite)
{
    static int read, cond[5], evade = -1;
    static const char* const names[5] = { "critical", "dying", "drainhp", "drainsp", "invincible" };
    if (!read) {
        read = 1;
        const char* e = getenv("IMOQ_TEST_COND");
        for (const char* c = e; c && *c;) {
            for (int i = 0; i < 5; i++) {
                int n = (int)strlen(names[i]);
                if (strncmp(c, names[i], n) == 0 && c[n] == ':') {
                    cond[i] = atoi(c + n + 1);
                }
            }
            c = strchr(c, ',');
            c = c ? c + 1 : 0;
        }
        const char* v = getenv("IMOQ_TEST_EVADE");
        evade = v && *v ? atoi(v) : -1;
        if (e && *e) {
            ps2_log("[oracle] IMOQ_TEST_COND: Kite's critical %d, dying %d, drain HP %d, drain SP %d, invincible %d", cond[0], cond[1], cond[2],
                cond[3], cond[4]);
        }
        if (evade >= 0) {
            ps2_log("[oracle] IMOQ_TEST_EVADE: Kite's evasion %d", evade);
        }
    }
    signed short* field[5] = { &kite->condition.critical, &kite->condition.dying, &kite->condition.drainHP, &kite->condition.drainSP,
        &kite->condition.invincible };
    for (int i = 0; i < 5; i++) {
        if (cond[i] > 0 && !kite->condition.dead) {
            *field[i] = (signed short)cond[i];
        }
    }
    if (evade >= 0) {
        ccSpcParam* sp = (ccSpcParam*)kite->personality;
        sp->elm.battleAbility.pEva = (signed short)evade;
        sp->elm.battleAbility.mEva = (signed short)evade;
    }
}

} // namespace

// Each frame (debug_tools.cpp: PC_GameCtrlFrame). IMOQ_TEST_HP=N (testing): Kite's maximum HP is N
// (up to the game's 9999), so enemies can hit him for a long recording without knocking him out.
// It's his record's (ccSpcParam::maxHP), which the game copies each frame (ccChar::CalcReal) and a
// server's proxy takes from his record, and it stays in the save if the game is saved. Below half,
// he's healed to full as a potion heals (EntryAffect 7), which a server takes as his own heal; a
// bare change to his HP the server would put back. Nothing a hit reads is hidden from a record:
// each "dmg" record holds the target's HP as the hit found it.
// IMOQ_TEST_GEAR=1 (testing): once, Kite wears the best gear his level and class allow, a piece a
// slot: of what his class may wear (weapons: his class's own; armour: up to his class's weight,
// menu.cpp's equip rule), the one whose description's "Lv. N" is highest at or below his level.
// For saves the story runner made, which reach the end with the first gear.
void test_gear()
{
    static int done = -1;
    if (done < 0) {
        const char* e = getenv("IMOQ_TEST_GEAR");
        done = e && *e && *e != '0' ? 0 : 1;
    }
    if (done || !saveData) {
        return;
    }
    ccSpcParam* sp = saveData->GetSpcParam(0);
    if (!sp || sp->job < 0 || sp->job > 5) {
        return;
    }
    done = 1;
    static const int weight[6] = { 2, 3, 3, 3, 2, 1 }; // the most armour weight each class wears
    int level = sp->base.level;
    for (int type : { (int)sp->job, 6, 7, 8, 9 }) {
        std::span<ccEquipmentParam> table = ccGetEquipTable(type);
        int best = -1, best_lv = -1;
        for (size_t i = 0; i < table.size(); i++) {
            const ccEquipmentParam& q = table[i];
            const char* lv = q.str ? strstr(q.str, "Lv.") : nullptr;
            int n = lv ? atoi(lv + 3) : -1;
            bool wears = type < 6 ? q.level <= 0 : q.level <= weight[sp->job];
            if (q.name && wears && n >= 0 && n <= level && n >= best_lv) {
                best = (int)i;
                best_lv = n;
            }
        }
        if (best >= 0) {
            saveData->ChangeEquipment(0, type, best);
            ps2_log("[oracle] IMOQ_TEST_GEAR: %s %d (Lv. %d) on Kite (level %d)", type < 6 ? "weapon" : "armour", best, best_lv, level);
        }
    }
    // IMOQ_TEST_WEAPON=cw2hsw00_3: the first of his class's weapons with that model instead, or a mod's
    // weapon by its id (weapons.json).
    const char* model = getenv("IMOQ_TEST_WEAPON");
    if (model && *model) {
        std::span<ccEquipmentParam> table = ccGetEquipTable(sp->job);
        size_t i = 0;
        while (i < table.size() && !(table[i].name && table[i].ccsname && strcmp(table[i].ccsname, model) == 0)) {
            i++;
        }
        int id = i < table.size() ? (int)i : PC_AddedWeaponByKey(sp->job, model);
        if (id >= 0) {
            saveData->ChangeEquipment(0, sp->job, id);
        }
        ps2_log("[oracle] IMOQ_TEST_WEAPON: %s is %s", model, id >= 0 ? ccGetEquipParam(sp->job, id)->name : "no weapon of his class");
    }
}

int PC_TestRegisteredKind(int n); // entctrl.cpp

namespace {

// IMOQ_TEST_FIGHT=1 (testing, a game alone: the mmo-server's "think" recordings, milestone 4e):
// with no enemy within 3000 for 20 seconds, or 40 seconds at a circle, Kite goes 600 from the
// field's next magic circle (so it opens); from 15 seconds after an enemy first comes within 1500,
// every 45 frames he hits the nearest as his attack would, stepping beside it first when it keeps
// away.
void test_fight(ccChar* kite)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_FIGHT");
        on = e && *e && *e != '0' ? 1 : 0;
        if (on) {
            ps2_log("[oracle] IMOQ_TEST_FIGHT: Kite visits the magic circles and fights what comes");
        }
    }
    if (!on || !g_entCtrl || !worldman || kite->condition.dead) {
        return;
    }
    ccChar* best = 0;
    float bd = 1e18f;
    int nnear = 0;
    ccEntryObj* o = g_entCtrl->enHead;
    for (int i = 0; i < g_entCtrl->enNum && o; i++, o = o->next) {
        ccChar* c = (ccChar*)o;
        if (o->objFlag != 1 || c->condition.dead || c->HP <= 0) {
            continue;
        }
        float dx = c->pos[0] - kite->pos[0], dy = c->pos[1] - kite->pos[1];
        nnear += dx * dx + dy * dy < 3000.0f * 3000.0f;
        if (dx * dx + dy * dy < bd) {
            bd = dx * dx + dy * dy;
            best = c;
        }
    }
    static int idle, circle, near_frames, tick, at_circle;
    auto put = [&](float x, float y) {
        worldman->AddCenter(x - kite->pos[0], y - kite->pos[1]);
        kite->pos[0] = x;
        kite->pos[1] = y;
        kite->pos[2] = ccLandHitCheck(kite->pos, 0x20000002);
    };
    static const bool aa = getenv("IMOQ_TEST_AUTO_ATTACK") != nullptr;
    if (++at_circle > 2400 && !aa) {
        idle = 0; // (on to the next)
        best = 0;
    }
    // IMOQ_TEST_SPAWN=1: every 10 seconds while fewer than 4 are near, a group of the field's next
    // kind comes 900 in front of Kite (as a portal's would); he stays put instead of going round
    // the circles.
    static int spawn = -1, next_kind, spawn_wait;
    if (spawn < 0) {
        const char* e = getenv("IMOQ_TEST_SPAWN");
        spawn = e && *e && *e != '0' ? 1 : 0;
    }
    if (spawn && nnear < 4 && spawn_wait++ % 600 == 0 && PC_TestRegisteredKind(0) >= 0) {
        {
            ccEntryParam ep;
            memset(&ep, 0, sizeof ep);
            if (g_entCtrl->mcHead) {
                ep = g_entCtrl->mcHead->entParam;
            }
            ep.type = 0;
            ep.id = PC_TestRegisteredKind(next_kind++);
            ep.entRoot = 2;
            ep.land = -1;
            ep.pos[0] = kite->pos[0] - 900.0f * sinf(kite->dirc[2]);
            ep.pos[1] = kite->pos[1] + 900.0f * cosf(kite->dirc[2]);
            ep.pos[2] = kite->pos[2];
            ep.pos[3] = 1.0f;
            ClearVector(ep.dirc);
            ep.dirc[2] = kite->dirc[2];
            ep.param[0] = ep.param[1] = ep.param[2] = ep.param[3] = -1;
            g_entCtrl->entryObject(&ep);
            ps2_log("[oracle] IMOQ_TEST_SPAWN: kind %d in front of Kite (%.0f,%.0f)", ep.id, ep.pos[0], ep.pos[1]);
        }
    }
    if (spawn && (!best || bd > 3000.0f * 3000.0f)) {
        return;
    }
    if (!best || bd > 3000.0f * 3000.0f) {
        if (idle++ % 1200 == 0 && g_entCtrl->mcNum > 0) {
            at_circle = 0;
            near_frames = 0;
            ccEntryObj* m = g_entCtrl->mcHead;
            int n = circle++ % g_entCtrl->mcNum;
            for (int i = 0; i < n && m; i++) {
                m = m->next;
            }
            if (m) {
                ccChar* mc = (ccChar*)m;
                put(mc->pos[0] + 600.0f, mc->pos[1]);
                ps2_log("[oracle] IMOQ_TEST_FIGHT: Kite at magic circle %d (%.0f,%.0f)", n, mc->pos[0], mc->pos[1]);
            }
        }
        return;
    }
    idle = 1;
    if (bd < 1500.0f * 1500.0f || near_frames) {
        near_frames++;
    }
    // (with IMOQ_TEST_AUTO_ATTACK: at once, to Kite's own target when it's a live enemy, and close
    // enough for the game's swing, port/game/auto_attack.cpp: the widths and 150 apart)
    if (aa && cmndTarget && cmndTarget->base && (cmndTarget->base->type & 0xE0) && !cmndTarget->condition.dead) {
        best = cmndTarget;
        float tx = kite->pos[0] - best->pos[0], ty = kite->pos[1] - best->pos[1];
        bd = tx * tx + ty * ty;
    }
    if ((!aa && near_frames < 900) || ++tick % 45) {
        return;
    }
    float w = best->base->width, d = sqrtf(bd);
    if (d > (aa ? 100.0f : 300.0f) + w) {
        float dx = kite->pos[0] - best->pos[0], dy = kite->pos[1] - best->pos[1];
        float at = aa ? 60.0f + w : 150.0f + w;
        put(best->pos[0] + dx / d * at, best->pos[1] + dy / d * at);
    }
    else if (getenv("IMOQ_TEST_AUTO_ATTACK")) {
        return; // (auto-attack swings: port/game/auto_attack.cpp)
    }
    else {
        // IMOQ_TEST_CAST=a,b,c: every other swing is instead the next of those condition skills
        // on it, sure to take (ccSkillModifyCondition with successFlag: its area too).
        static int casts[16], ncast = -1, next, swing;
        if (ncast < 0) {
            ncast = 0;
            const char* c = getenv("IMOQ_TEST_CAST");
            while (c && *c && ncast < 16) {
                casts[ncast++] = atoi(c);
                c = strchr(c, ',');
                c = c ? c + 1 : nullptr;
            }
            if (ncast) {
                ps2_log("[oracle] IMOQ_TEST_CAST: %d condition skills, one every other swing", ncast);
            }
        }
        if (ncast && ++swing % 2 == 0) {
            int sid = casts[next++ % ncast];
            int n = ccSkillModifyCondition(kite, best, sid, 1, 1);
            ps2_log("[oracle] IMOQ_TEST_CAST: skill %d on %s: %d took", sid, best->base->name ? best->base->name : "?", n);
            return;
        }
        best->EntryAffect(kite, 1, kite->CalcBattleDamage(best, 1, 1.0f, -1), 1, 0);
    }
}

} // namespace

void PC_OracleFrame()
{
    static int want = -1, wait;
    if (want < 0) {
        const char* e = getenv("IMOQ_TEST_HP");
        want = e && *e ? atoi(e) : 0;
        if (want > imoq::kMaxHP) {
            want = imoq::kMaxHP;
        }
        if (want > 0) {
            ps2_log("[oracle] IMOQ_TEST_HP: Kite's maximum HP %d, healed to full below half", want);
        }
    }
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    if (!kite || !kite->personality || !(kite->base->type & 7)) {
        return;
    }
    test_gear(); // (Kite in The World: the save in play, a server's kept copy included)
    test_conditions(kite);
    test_fight(kite);
    // IMOQ_TEST_DOWN_MEMBER=1 (testing revivals): once in a fight, party member 2 takes a hit of all
    // his HP from Kite's side, so he goes down the game's own way
    static int down_member = -1;
    if (down_member < 0) {
        const char* e = getenv("IMOQ_TEST_DOWN_MEMBER");
        down_member = e && *e && *e != '0' ? 1 : 0;
    }
    if (down_member == 1 && game->inBattle) {
        ccChar* m = ccPartyManager.GetMemberChar(1);
        if (m && !m->condition.dead && m->HP > 0) {
            down_member = 2;
            ps2_log("[oracle] IMOQ_TEST_DOWN_MEMBER: %s goes down (HP %d)", m->base && m->base->name ? m->base->name : "member 2", (int)m->HP);
            m->EntryAffect(kite, 1, m->HP, 1, 0);
        }
    }
    if (want <= 0) {
        return;
    }
    ccSpcParam* sp = (ccSpcParam*)kite->personality;
    if (sp->maxHP != want) {
        sp->maxHP = (short)want;
    }
    if (wait > 0) {
        wait--;
        return;
    }
    if (!kite->condition.dead && kite->HP > 0 && kite->HP < want / 2) {
        ps2_log("[oracle] IMOQ_TEST_HP: Kite at %d, healed to %d", kite->HP, want);
        kite->EntryAffect(kite, 7, (short)(want - kite->HP), 0, 0);
        wait = 30; // (the heal lands over the next frames)
    }
}

// ---- "think" records ----
//
// Fields of a record:
//   kind (eneId), race, rid (raceId), obj (the enemy's address: the same enemy across records),
//   active (ccCheckActiveEnemy), count (ccSys->count: SP comes back on its 60th frames),
//   pcs   cmndPcRoot's players: [x, y, z, dead, HP, level, width, tolerance (body + spirit), ccs2]
//   (state: zo zoffs, rc radCnt, et eneType, rx the race's own: ccEnemy::pcOracleState)
//   pw    the lead player's world position [x, y] (records are in P: player-relative)
//   pcs   also [.., has, body, spirit] (has: as enes'); cs the tick's ccCheckConditionSkillSuccess answers
//   enes  cmndEneRoot's enemies: [obj, x, y, z, dead, lifeRate, width, has] (has: bit 0 when it
//         already holds the condition of this enemy's mag0, bit 1 of its mag1)
//   in, mid, out: the enemy's state before the tick, after it (before moveEnemy) and after
//         animEnemy (think_state below); positions as the tick sees them (ccTransPosW2P)
//   r     the tick's ccRand draws; ra those after it (the step, the animation and what its notes
//         set off: hits, effects)
//   ev    what its notes did: [1 hit (affectSkill reached ccSkillDamage), target] [2 cast
//         (ccSkillRequest), target] [3 SP paid]; a target is ["p", index in pcs], ["e", obj] or null
namespace {

struct Think {
    int enabled; // -1 not read yet
    int on;
    int phase; // 0 the tick, 1 after it
    Line line;
    int r[256], nr;
    int ra[256], nra;
    int cs[64], ncs; // ccCheckConditionSkillSuccess's answers in the tick (libc rand() rolls)
    char ev[1024];
    int nev;
};
Think g_think = { -1 };

int pc_index(ccChar* c)
{
    int i = 0;
    for (ccChar* t = cmndPcRoot; t; t = t->cmndLink, i++) {
        if (t == c) {
            return i;
        }
    }
    return -1;
}

void mark(Line& l, ccChar* c)
{
    if (!c) {
        l.add("null");
        return;
    }
    int i = pc_index(c);
    if (i >= 0) {
        l.add("[\"p\",%d]", i);
    }
    else {
        l.add("[\"e\",\"%p\"]", (void*)c);
    }
}

void pos3(Line& l, const char* key, float* w)
{
    sceVu0FVECTOR p;
    ccTransPosW2P(p, w);
    l.add(",\"%s\":[%.9g,%.9g,%.9g]", key, (double)p[0], (double)p[1], (double)p[2]);
}

void think_state(Line& l, const char* key, ccEnemy* e)
{
    l.add(",\"%s\":{\"x\":0", key);
    pos3(l, "pos", e->pos);
    pos3(l, "home", e->bpos);
    l.add(",\"hp\":%d,\"mhp\":%d,\"sp\":%d", e->HP, e->GetMaxHP(), e->SP);
    l.add(",\"act\":%d,\"cnt\":%d,\"atk\":%d,\"acnt\":%d,\"dly\":%d,\"dc\":%d,\"hc\":%d", e->actNum, e->actCnt, e->atkNum, e->atkCnt, e->atkDellay,
          e->damageCnt, e->hitCnt);
    l.add(",\"tf\":%d,\"tp\":%d,\"td\":%.9g,\"tdir\":%.9g,\"bd\":%.9g,\"bdir\":%.9g,\"cr\":%.9g,\"lr\":%.9g,\"ms\":%.9g,\"spd\":%.9g,\"md\":%.9g,\"dir\":%.9g",
          (int)e->targetFlag, pc_index(e->targetPtr), (double)e->targetDist, (double)e->targetDirc, (double)e->baseDist, (double)e->baseDirc,
          (double)e->crisisRate, (double)e->lifeRate, (double)e->maxSpd, (double)e->speed, (double)e->mdirc[2], (double)e->dirc[2]);
    l.add(",\"hs\":%.9g", (double)e->hitSpd);
    l.add(",\"zo\":%.9g,\"rc\":%.9g,\"et\":%d,\"rx\":[", (double)e->zoffs, (double)e->radCnt, e->eneType);
    {
        float rx[32];
        int n = e->pcOracleState(rx, 32);
        for (int k = 0; k < n; k++) {
            l.add("%s%.9g", k ? "," : "", (double)rx[k]);
        }
    }
    l.add("]");
    l.add(",\"af\":%d,\"o0\":%d,\"o1\":%d,\"er\":%d,\"an\":%d,\"ano\":%d,\"anf\":%d,\"mf\":%d,\"fn\":%u,\"fc\":%u", (int)e->actionFlag, (int)e->optFlag0,
          (int)e->optFlag1, e->eneRand, e->anmNum, e->anmNumOld, e->anmFlag, (int)e->moveFlag, e->anm ? e->anm->frameNow : 0u,
          e->anm ? (unsigned)e->anm->frameCnt : 0u);
    l.add(",\"sid\":%d,\"st\":", e->skillId);
    mark(l, e->skillTarget);
    l.add(",\"aff\":[%d,%d,%d],\"dead\":%d", (int)e->affectFlag, e->affectType, e->affectParam[0], e->condition.dead);
    l.add(",\"cond\":[%d,%d,%d,%d,%d,%.9g]", e->condition.paralysis, e->condition.sleep, e->condition.hold, e->condition.charm,
          e->condition.confusion, (double)e->condition.speedValue);
    // (4g: the target as a mark, every condition timer, temp and time, madFlag, protection)
    l.add(",\"tg\":");
    mark(l, e->targetPtr);
    const ccCondition& c = e->condition;
    l.add(",\"ct\":[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.9g]", c.hold, c.regeneSP, c.curse, c.sleep, c.confusion, c.charm, c.regeneHP, c.poison,
          c.paralysis, c.speed, (double)c.speedValue);
    const signed short* tmp = (const signed short*)&e->eParam.temp;
    const signed short* tim = (const signed short*)&e->eParam.time;
    l.add(",\"tmp\":[");
    for (int k = 0; k < 16; k++) {
        l.add("%s%d", k ? "," : "", tmp[k]);
    }
    l.add("],\"tim\":[");
    for (int k = 0; k < 16; k++) {
        l.add("%s%d", k ? "," : "", tim[k]);
    }
    l.add("],\"mad\":%d,\"pp\":[%d,%d]}", (int)e->madFlag, e->eParam.PP, e->eParam.PPcount);
}

} // namespace

void PC_OracleCondRoll(int ok)
{
    Think& t = g_think;
    if (t.on && t.phase == 0 && t.ncs < (int)(sizeof t.cs / sizeof t.cs[0])) {
        t.cs[t.ncs++] = ok;
    }
}

void PC_OracleCcRand(int r)
{
    Think& t = g_think;
    if (!t.on) {
        return;
    }
    if (t.phase == 0) {
        if (t.nr < (int)(sizeof t.r / sizeof t.r[0])) {
            t.r[t.nr++] = r;
        }
    }
    else if (t.nra < (int)(sizeof t.ra / sizeof t.ra[0])) {
        t.ra[t.nra++] = r;
    }
}

void PC_OracleThinkBegin(ccEnemy* e)
{
    Think& t = g_think;
    if (t.enabled < 0) {
        const char* env = getenv("IMOQ_ORACLE_THINK");
        t.enabled = env && *env && *env != '0' && oracle_file() ? 1 : 0;
    }
    t.on = 0;
    if (!t.enabled) {
        return;
    }
    Line& l = t.line;
    l.n = 0;
    t.nr = t.nra = t.ncs = 0;
    t.nev = 0;
    t.ev[0] = 0;
    l.add("{\"k\":\"think\",\"swap\":%d,\"kind\":%d,\"race\":%d,\"rid\":%d,\"obj\":\"%p\",\"active\":%d,\"count\":%u", gSwapCount.load(), e->eneId, e->race,
          e->raceId, (void*)e, ccCheckActiveEnemy(), ccSys->count);
    l.add(",\"pcs\":[");
    int i = 0;
    for (ccChar* c = cmndPcRoot; c; c = c->cmndLink, i++) {
        sceVu0FVECTOR p;
        ccTransPosW2P(p, c->pos);
        int tol = 0, body = 0, spirit = 0;
        if (c->personality && (c->base->type & 7)) {
            ccTolerance* tt = &((ccSpcParam*)c->personality)->real.tolerance;
            tol = tt->body + tt->spirit;
            body = tt->body;
            spirit = tt->spirit;
        }
        // (has: bit 0 when they already hold the condition of this enemy's mag0, bit 1 its mag1)
        int has = 0;
        if (e->sParam && (c->base->type & 4)) {
            if (e->sParam->mag0 && ccCheckTargetConditionBySkill(c, e->sParam->mag0)) has |= 1;
            if (e->sParam->mag1 && ccCheckTargetConditionBySkill(c, e->sParam->mag1)) has |= 2;
        }
        l.add("%s[%.9g,%.9g,%.9g,%d,%d,%d,%.9g,%d,%d,%d,%d,%d]", i ? "," : "", (double)p[0], (double)p[1], (double)p[2], c->condition.dead, c->HP,
              c->base->level, (double)c->base->width, tol, (int)((ccEntryObj*)c)->ccs2Flag, has, body, spirit);
    }
    l.add("],\"enes\":[");
    i = 0;
    for (ccChar* c = cmndEneRoot; c; c = c->GetCmndLink(), i++) {
        sceVu0FVECTOR p;
        ccTransPosW2P(p, c->pos);
        float life = (c->base->type & 0x60) ? ((ccEnemy*)c)->lifeRate : 1.0f;
        int has = 0;
        if (e->sParam) {
            if (e->sParam->mag0 && ccCheckTargetConditionBySkill(c, e->sParam->mag0)) has |= 1;
            if (e->sParam->mag1 && ccCheckTargetConditionBySkill(c, e->sParam->mag1)) has |= 2;
        }
        l.add("%s[\"%p\",%.9g,%.9g,%.9g,%d,%.9g,%.9g,%d]", i ? "," : "", (void*)c, (double)p[0], (double)p[1], (double)p[2], c->condition.dead, (double)life,
              (double)c->base->width, has);
    }
    l.add("]");
    {
        // pw: where the P frame's origin (the lead player) stands in the world: a spell keeps its
        // spots in world coordinates, so a check can follow them as the player moves
        sceVu0FVECTOR o = {0.0f, 0.0f, 0.0f, 1.0f}, w;
        ccTransPosP2W(w, o);
        l.add(",\"pw\":[%.9g,%.9g]", (double)w[0], (double)w[1]);
    }
    think_state(l, "in", e);
    t.phase = 0;
    t.on = 1;
}

void PC_OracleThinkMid(ccEnemy* e)
{
    Think& t = g_think;
    if (!t.on) {
        return;
    }
    think_state(t.line, "mid", e);
    t.phase = 1;
}

void PC_OracleThinkEvent(ccEnemy* e, int what, ccChar* target)
{
    (void)e;
    Think& t = g_think;
    if (!t.on || t.nev > (int)sizeof t.ev - 64) {
        return;
    }
    int i = target ? pc_index(target) : -1;
    if (!target) {
        t.nev += snprintf(t.ev + t.nev, sizeof t.ev - t.nev, "%s[%d,null]", t.nev ? "," : "", what);
    }
    else if (i >= 0) {
        t.nev += snprintf(t.ev + t.nev, sizeof t.ev - t.nev, "%s[%d,[\"p\",%d]]", t.nev ? "," : "", what, i);
    }
    else {
        t.nev += snprintf(t.ev + t.nev, sizeof t.ev - t.nev, "%s[%d,[\"e\",\"%p\"]]", t.nev ? "," : "", what, (void*)target);
    }
}

void PC_OracleThinkEnd(ccEnemy* e)
{
    Think& t = g_think;
    if (!t.on) {
        return;
    }
    t.on = 0;
    if (t.phase != 1) {
        return; // (a tick that ended early: drained)
    }
    Line& l = t.line;
    l.add(",\"r\":[");
    for (int i = 0; i < t.nr; i++) {
        l.add(i ? ",%d" : "%d", t.r[i]);
    }
    l.add("],\"ra\":[");
    for (int i = 0; i < t.nra; i++) {
        l.add(i ? ",%d" : "%d", t.ra[i]);
    }
    l.add("],\"cs\":[");
    for (int i = 0; i < t.ncs; i++) {
        l.add(i ? ",%d" : "%d", t.cs[i]);
    }
    l.add("],\"ev\":[%s]", t.ev);
    think_state(l, "out", e);
    l.add("}\n");
    if (l.n >= (int)sizeof l.buf) {
        ps2_log("[oracle] a think record was too long for its line; dropped");
        return;
    }
    FILE* f = oracle_file();
    fwrite(l.buf, 1, l.n, f);
}

// ---- "spell" and "aff" records (mmo-server 4g2: enemies' spells as the game runs them) ----
//
// With IMOQ_ORACLE_THINK=1, beside the think records:
//   spell  an enemy's skill request (_ccSkillRequest): count, by (the enemy), id, type, tg (its
//          target as a mark), cpos, tpos
//   aff    an EntryAffect by an enemy: count, by, to (a mark), t, p0, p1, pos (the one touched),
//          ph (the think phase it came in: -1 outside an enemy's tick, e.g. a spell's own frame)

namespace {

bool spell_records_on()
{
    Think& t = g_think;
    if (t.enabled < 0) {
        const char* env = getenv("IMOQ_ORACLE_THINK");
        t.enabled = env && *env && *env != '0' && oracle_file() ? 1 : 0;
    }
    return t.enabled == 1;
}

void write_line(Line& l)
{
    l.add("}\n");
    if (l.n < (int)sizeof l.buf) {
        fwrite(l.buf, 1, l.n, oracle_file());
    }
}

} // namespace

void PC_OracleSpellBegin(ccChar* cp, ccChar* tp, int id, int type)
{
    if (!cp || !cp->base || !(cp->base->type & 0x60) || !spell_records_on()) {
        return;
    }
    static Line l;
    l.n = 0;
    l.add("{\"k\":\"spell\",\"count\":%u,\"by\":\"%p\",\"id\":%d,\"type\":%d,\"tg\":", ccSys->count, (void*)cp, id, type);
    mark(l, tp);
    pos3(l, "cpos", cp->pos);
    if (tp && ccCheckTarget(tp)) {
        pos3(l, "tpos", tp->pos);
    }
    write_line(l);
}

void PC_OracleAffect(ccChar* to, ccChar* by, int t, int p0, int p1)
{
    if (!by || !by->base || !(by->base->type & 0x60) || !to || !spell_records_on()) {
        return;
    }
    static Line l;
    l.n = 0;
    l.add("{\"k\":\"aff\",\"count\":%u,\"by\":\"%p\",\"to\":", ccSys->count, (void*)by);
    mark(l, to);
    l.add(",\"t\":%d,\"p0\":%d,\"p1\":%d,\"ph\":%d", t, p0, p1, g_think.on ? g_think.phase : -1);
    pos3(l, "pos", to->pos);
    write_line(l);
}
