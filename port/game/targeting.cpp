// Targeting, for the keyboard and UI mods: the game picks Kite's target itself
// each frame (gamectrl.cpp: ccSelectTarget, the nearest ahead), which a player can't steer.
//
// Tab locks an enemy: the nearest first, then each press the next one out (Shift+Tab back), in
// the game's own list of what is near Kite (cmndSortRoot, sorted by distance each frame). While
// it holds, the game's pick is the lock (PC_TargetLock), so its marker shows it and Cross attacks
// it, and skills used without a menu (actions.cpp: a mod's hotbar) go to it alone. It lets go when
// the enemy dies or leaves that list (3000 units, or another area), or on Esc.
//
// Ctrl+F1-F3 choose who heals used without a menu go to: Kite (the default), the first or second member.
//
// The keys reach the game while skills and items work without a menu (port/ps2/actions.h): only
// in a field, outside menus.
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../ps2/actions.h"
#include "../ps2/ui_state.h"

void PC_ActionsSay(const char* text); // actions.cpp: feedback for UI actions
extern "C" void ps2_log(const char* fmt, ...);
ccChar* PC_SortRoot(); // ui_state.cpp: the sorted target list, or null while out of date

namespace {

ccChar* g_lock; // the enemy locked (only compared with what the game's list holds: it may be gone)
int g_ally;     // the party place heals go to (0: Kite)

bool is_enemy(ccChar* c)
{
    return c && c->base && (c->base->type & 0xE0) && !c->condition.dead; // as ccSelectTarget's enemies
}

// A living party member other than Kite (as his own target, Cross opens Talk and Trade on him).
bool is_member(ccChar* c)
{
    for (int i = 1; c && i < 3; i++) {
        if (ccPartyManager.GetMemberChar(i) == c) {
            return !c->condition.dead;
        }
    }
    return false;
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

// Whether c is in the game's list of what is near now (and so still exists). While that list is
// out of date (PC_SortRoot: something deleted since the game last sorted it), whether c still
// exists, so a lock isn't let go for a frame between game updates.
bool listed(ccChar* c)
{
    ccChar* root = PC_SortRoot();
    if (!root && cmndSortRoot) {
        return linked(c, cmndPcRoot) || linked(c, cmndEneRoot) || linked(c, cmndObjRoot);
    }
    for (ccChar* t = root; t; t = t->cmndSort) {
        if (t == c) {
            return true;
        }
    }
    return false;
}

const char* name_of(ccChar* c)
{
    return c && c->base && c->base->name ? c->base->name : "?";
}

void say(const char* fmt, const char* name)
{
    char line[96];
    snprintf(line, sizeof line, fmt, name);
    PC_ActionsSay(line);
}

// The enemy after (dir 1) or before (-1) the lock in the list, nearest first; wraps round.
ccChar* step(int dir)
{
    ccChar* list[64];
    int n = 0, at = -1;
    for (ccChar* t = PC_SortRoot(); t && n < 64; t = t->cmndSort) {
        if (is_enemy(t)) {
            if (t == g_lock) {
                at = n;
            }
            list[n++] = t;
        }
    }
    if (!n) {
        return 0;
    }
    if (at < 0) {
        return dir > 0 ? list[0] : list[n - 1];
    }
    return list[(at + dir + n) % n];
}

} // namespace

// gamectrl.cpp, as it picks Kite's target: the lock, if it still holds (else 0: the game picks).
ccChar* PC_TargetLock()
{
    if (g_lock && is_member(g_lock)) {
        if (!linked(g_lock, cmndPcRoot)) {
            g_lock = 0;
        }
        return g_lock;
    }
    if (g_lock && (!listed(g_lock) || !is_enemy(g_lock))) {
        g_lock = 0;
    }
    return g_lock;
}

// auto_attack.cpp, when the enemy it swung at goes down: locks the nearest live enemy in the game's
// list that ok takes (within reach), as Tab would, and returns it (0: none, the lock unchanged).
ccChar* PC_TargetLockNearest(bool (*ok)(ccChar*))
{
    for (ccChar* t = PC_SortRoot(); t; t = t->cmndSort) {
        if (is_enemy(t) && ok(t)) {
            g_lock = t;
            say(TR("targeting.target", "Target: %s"), name_of(t));
            ps2_log("[target] auto-attack locked %s", name_of(t));
            return t;
        }
    }
    return 0;
}

// actions.cpp: the party member heals go to, if one is chosen and there (else 0: as before).
ccChar* PC_TargetAlly()
{
    return g_ally > 0 ? ccPartyManager.GetMemberChar(g_ally) : 0;
}

// actions.cpp (PC_ActionsFrame), each frame skills and items work: the keys' requests.
void PC_TargetFrame()
{
    PC_TargetLock();
    if (unsigned key = imoq_target_key_take()) { // a UI mod's input.target: the character with that key
        ccChar* found = 0;
        for (int i = 1; i < 3 && !found; i++) { // (members aren't all in the sorted list)
            ccChar* c = ccPartyManager.GetMemberChar(i);
            if (c && imoq_ui_key(c) == key && is_member(c)) {
                found = c;
            }
        }
        for (ccChar* t = PC_SortRoot(); t && !found; t = t->cmndSort) {
            if (imoq_ui_key(t) == key && is_enemy(t)) {
                found = t;
            }
        }
        if (found) {
            g_lock = found;
            say(TR("targeting.target", "Target: %s"), name_of(found));
            ps2_log("[target] a UI mod locked %s", name_of(found));
        }
        else {
            ps2_log("[target] a UI mod's target isn't one to lock now (gone, out of range, not targetable)");
        }
    }
    for (int r; (r = imoq_target_take()) != 0;) {
        if (r == IMOQ_TARGET_NEXT || r == IMOQ_TARGET_PREV) {
            ccChar* c = step(r == IMOQ_TARGET_NEXT ? 1 : -1);
            if (!c) {
                PC_ActionsSay(TR("targeting.no_enemy_near", "No enemy near."));
                continue;
            }
            g_lock = c;
            say(TR("targeting.target", "Target: %s"), name_of(c));
            ps2_log("[target] locked %s", name_of(c));
        }
        else if (r == IMOQ_TARGET_CLEAR) {
            if (g_lock) {
                g_lock = 0;
                PC_ActionsSay(TR("targeting.target_released", "Target released."));
            }
        }
        else if (r >= IMOQ_TARGET_ALLY && r < IMOQ_TARGET_ALLY + 3) {
            int k = r - IMOQ_TARGET_ALLY;
            ccChar* c = ccPartyManager.GetMemberChar(k);
            if (!c) {
                PC_ActionsSay(TR("targeting.no_one_in_that_place", "No one in that place."));
                continue;
            }
            g_ally = k;
            say(TR("targeting.heals_go_to", "Heals go to %s."), name_of(c));
        }
    }
}
