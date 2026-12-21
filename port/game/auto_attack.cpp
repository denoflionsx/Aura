// Auto-attack. With the Game page's Auto-attack row on, Kite keeps attacking while the player holds
// Action down (a tap is still one press), and the R key turns it on and off as a toggle; so do the
// touch screen's AUTO button and a UI mod (input.auto_attack). While it's on or Action is held, each
// frame of the game control thread checks that Kite is in a fight, free (no menu, no scene, no skill or
// item but his own normal attack; on by the toggle, not walking: the stick held pauses it), and that
// his target is a live enemy within a normal attack's reach; then Action is pressed at a steady
// mashing rhythm (PC_PadPress, as the player's press), so his combo plays as it would for a
// player. It never walks him to
// the target. When the enemy it swung at goes down it locks the nearest other enemy within reach
// (targeting.cpp, as Tab), and with none it waits for one; it goes off by itself when the fight
// it saw ends, or out of the field.
// Held, it stops when Action is let go; with no enemy as his target it locks the nearest in reach.
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/ccSaveData.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/menu.h"
#include "source/spcchar.h"
#include "source/event.h"
#include "source/player.h"
#include "system/system.h"
#include "pc_loc.h"
#include "../ps2/auto_attack.h"
#include "../ps2/targeting.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

extern "C" void ps2_log(const char* fmt, ...);
ccChar* PC_TargetLockNearest(bool (*ok)(ccChar*)); // targeting.cpp
extern "C" void PC_PadPress(unsigned int bits); // port/ps2/libpad.cpp: a press, as the player's
extern "C" int PC_PadDown(unsigned int bits);    // ... whether the player holds one of these down
extern "C" int PC_PadSwallow(unsigned int bits); // ... and it reads released until they let go
void PC_ActionsSay(const char* text);           // actions.cpp: action feedback
ccChar* PC_SortRoot();                          // ui_state.cpp: the sorted target list, or null while out of date

namespace {

constexpr int kPressMs = 180; // the mashing rhythm: a little over 5 presses a second
constexpr int kHoldMs = 250;  // Action down this long is held, not a tap
constexpr int kUpMs = 60;     // released this long before the next press, so the game sees one

bool g_on;
bool g_saw_fight;  // a fight came while it was on (its end turns it off)
ccChar* g_swung;   // the enemy it last swung at (only compared: it may be gone)
std::chrono::steady_clock::time_point g_next_press;

bool in_field()
{
    return game && saveData && (game->area == 1 || game->area == 2) && !game->request[0];
}

bool linked(ccChar* c, ccChar* root)
{
    for (ccChar* t = root; t; t = t->GetCmndLink()) {
        if (t == c) {
            return true;
        }
    }
    return false;
}

// Whether the enemy c still exists (the game's own lists: a dead one leaves them).
bool exists(ccChar* c)
{
    if (ccChar* root = PC_SortRoot()) {
        for (ccChar* t = root; t; t = t->cmndSort) {
            if (t == c) {
                return true;
            }
        }
        return false;
    }
    return linked(c, cmndEneRoot);
}

bool live_enemy(ccChar* c)
{
    return c && c->base && (c->base->type & 0xE0) && !c->condition.dead && c->HP > 0;
}

// Within the reach Action swings at t from (gamectrl.cpp PcLockInReach, as the game takes its own
// pick: ccCheckTargetRange): their widths and 150 apart in a fight (300 out of one). Farther, the
// game doesn't swing at a locked enemy, and a press would only walk Kite to the game's own pick.
bool in_reach(ccChar* t)
{
    ccChar* k = ccPartyManager.GetMemberChar(0);
    if (!k || !t || !t->GetBaseParam() || !k->GetBaseParam()) {
        return false;
    }
    float ds = game->inBattle ? 150.0f : 300.0f;
    return t->GetCmndDist() <= t->GetBaseParam()->width + ds + k->GetBaseParam()->width;
}

// Kite free to swing: alive and himself, no menu, no scene, no skill or item but his own normal
// attack (its combo goes on), not held by a condition, and (but with Action held) not being walked.
bool kite_free(ccSpcChar* k, bool held)
{
    if (!k || k->condition.dead || k->HP <= 0 || plw.pw != pcLivePlayer || !ccMenu || !eventMng) {
        return false;
    }
    if (ccMenu->CheckMenuType() != -1 || eventMng->puppetShow || !eventMng->CheckOperate(9, 0) || k->CheckControlMode()) {
        return false;
    }
    ccCondition* c = &k->condition;
    if (c->sleep || c->paralysis || c->charm || c->confusion) {
        return false;
    }
    if (!held && (ccSys->pad[0].powL != 0.0f || (ccSys->pad[0].direct & 0xF000))) {
        return false; // (the player walks him: a pause)
    }
    int skill = ccSkillCheck(k);
    bool attacking = skill != 0 && k->skillID == 1;
    return attacking || (skill == 0 && k->CheckAction(3));
}

// Whether the player holds Action to keep attacking: down for kHoldMs, pressed with no menu or scene
// up (not the OK that closed one, still down).
bool action_held(std::chrono::steady_clock::time_point now)
{
    static bool was, counts;
    static std::chrono::steady_clock::time_point since;
    bool down = imoq_auto_attack_enabled() && in_field() && ccMenu && eventMng && PC_PadDown((unsigned)(unsigned short)saveData->assignPADaction);
    bool busy = down && (ccMenu->CheckMenuType() != -1 || eventMng->puppetShow);
    if (down && !was) {
        since = now;
        counts = !busy;
    }
    counts = counts && !busy;
    was = down;
    return down && counts && now - since >= std::chrono::milliseconds(kHoldMs);
}

void set(bool on, const char* why)
{
    if (on == g_on) {
        return;
    }
    g_on = on;
    g_saw_fight = false;
    g_swung = nullptr;
    g_next_press = std::chrono::steady_clock::now();
    ps2_log("[auto-attack] %s%s%s", on ? "on" : "off", why ? ": " : "", why ? why : "");
    char line[96];
    snprintf(line, sizeof line, "%s", on ? TR("auto_attack.auto_attack_on", "Auto-attack on.") : !why ? TR("auto_attack.auto_attack_off", "Auto-attack off.") : PC_LocFormat(TR("auto_attack.auto_attack_off_0", "Auto-attack off: {0}."), { why }).c_str());
    PC_ActionsSay(line);
}

} // namespace

// actions.cpp (PC_ActionsFrame), each frame of the game control thread.
void PC_AutoAttackFrame()
{
    ccSpcChar* k = (ccSpcChar*)ccPartyManager.GetMemberChar(0);
    bool scene = game && saveData && k;
    for (int r; (r = imoq_auto_attack_take()) >= 0;) {
        bool want = r == IMOQ_AUTO_ATTACK_TOGGLE ? !g_on : r == IMOQ_AUTO_ATTACK_ON;
        if (want && !in_field()) {
            PC_ActionsSay(TR("auto_attack.auto_attack_works_in_fields_and", "Auto-attack works in fields and dungeons."));
            continue;
        }
        set(want, nullptr);
    }
    // IMOQ_TEST_AUTO_ATTACK=1 (testing): on at each fight's start, as if the player pressed R; =2:
    // only the logs (for Action held down: IMOQ_INPUT_REPLAY)
    static int test = -1;
    if (test < 0) {
        const char* e = getenv("IMOQ_TEST_AUTO_ATTACK");
        test = e ? atoi(e) : 0;
    }
    static bool test_fight;
    if (test == 1 && in_field() && game->inBattle && !test_fight && !g_on) {
        set(true, "IMOQ_TEST_AUTO_ATTACK");
    }
    if (test) {
        test_fight = in_field() && game->inBattle;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool held = k && action_held(now);
    static bool was_held;
    if (held != was_held) {
        was_held = held;
        ps2_log("[auto-attack] Action %s", held ? "held" : "let go");
        if (!g_on) {
            g_swung = nullptr;
        }
    }
    bool swinging = false;
    if (g_on || held) {
        if (k && g_swung && (!exists(g_swung) || !live_enemy(g_swung))) {
            // on to the nearest other enemy within reach (none: it waits for one while the fight goes on)
            g_swung = PC_TargetLockNearest(in_reach);
            if (g_swung) {
                ps2_log("[auto-attack] the target is down: on to %s", g_swung->base->name ? g_swung->base->name : "an enemy");
            }
            else {
                ps2_log("[auto-attack] the target is down: no other enemy within reach");
            }
        }
        if (g_on && (!in_field() || !k)) {
            set(false, TR("auto_attack.left_the_field", "left the field"));
        }
        else if (g_on && !held && g_saw_fight && !game->inBattle && !(g_swung && in_reach(g_swung))) {
            // (the game's fight can end while the enemy it swings at still stands beside Kite, a
            // plant that stopped fighting back: it goes on with that one)
            set(false, TR("auto_attack.the_fight_is_over", "the fight is over"));
        }
        else {
            g_saw_fight |= game->inBattle != 0;
            ccChar* t = cmndTarget;
            if (held && game->inBattle && !live_enemy(t) && !g_swung && kite_free(k, held)) {
                PC_TargetLockNearest(in_reach); // (his target from the next frame)
            }
            static int why_tick;
            if (test && ++why_tick % 30 == 0) { // (testing: which check holds it back)
                ps2_log("[auto-attack] test: fight %d, target %s (enemy %d, %.0f away, reach %d), free %d (menu %d, scene %d, op %d, stick %.0f, skill %d/%d, act %d)",
                    game->inBattle, t && t->base && t->base->name ? t->base->name : "none", live_enemy(t), t ? t->GetCmndDist() : -1.0f,
                    live_enemy(t) && in_reach(t), kite_free(k, held), ccMenu ? ccMenu->CheckMenuType() : -9, eventMng ? eventMng->puppetShow : -9,
                    eventMng ? eventMng->CheckOperate(9, 0) : -9, (float)ccSys->pad[0].powL, ccSkillCheck(k), k->skillID, k->CheckAction(3));
            }
            if (test == 1 && !live_enemy(t) && why_tick % 60 == 0) {
                imoq_target_request(IMOQ_TARGET_NEXT); // (testing: Tab, as the player would)
            }
            if ((game->inBattle || (t && t == g_swung)) && live_enemy(t) && in_reach(t) && kite_free(k, held)) {
                swinging = true;
                if (t != g_swung) {
                    ps2_log("[auto-attack] swinging at %s", t->base->name ? t->base->name : "an enemy");
                    g_swung = t;
                }
                if (held && PC_PadSwallow((unsigned)(unsigned short)saveData->assignPADaction)) {
                    g_next_press = now + std::chrono::milliseconds(kUpMs);
                }
                if (now >= g_next_press) {
                    PC_PadPress((unsigned)(unsigned short)saveData->assignPADaction);
                    g_next_press = now + std::chrono::milliseconds(kPressMs);
                }
            }
        }
    }
    if (test && k) { // (testing: each normal attack Kite starts, and the target's HP)
        static int was;
        int swings = ccSkillCheck(k) != 0 && k->skillID == 1;
        if (swings && !was) {
            ccChar* t = cmndTarget;
            ps2_log("[auto-attack] test: Kite swings (auto-attack %s) at %s, HP %d", held ? "held" : g_on ? "on" : "off",
                live_enemy(t) && t->base->name ? t->base->name : "?", live_enemy(t) ? (int)t->HP : -1);
        }
        was = swings;
    }
    imoq_auto_attack_publish(scene ? 1 : 0, g_on ? 1 : 0, swinging ? 1 : 0);
}
