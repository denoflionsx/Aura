// A target lock over the game's own pick (ccSelectTarget, the nearest ahead): Tab cycles enemies
// by distance (Shift+Tab back), Esc clears, and a UI mod's input.target locks an enemy or a party
// member. The lock drops when its character dies or leaves the target list.
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/menu.h"
#include "source/player.h"
#include "../ps2/targeting.h"
#include "../ps2/ui_state.h"

extern "C" void ps2_log(const char* fmt, ...);

namespace {

ccChar* g_lock; // the character locked (only compared with what the game's list holds: it may be gone)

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

// The sorted target list, or null while it holds a character deleted since the last rebuild.
ccChar* sort_root()
{
    for (ccChar* c = cmndSortRoot; c; c = c->GetCmndSort()) {
        if (!linked(c, cmndPcRoot) && !linked(c, cmndEneRoot) && !linked(c, cmndObjRoot)) {
            return 0;
        }
    }
    return cmndSortRoot;
}

// Whether c is in the target list (or, while it's out of date, still exists).
bool listed(ccChar* c)
{
    ccChar* root = sort_root();
    if (!root && cmndSortRoot) {
        return linked(c, cmndPcRoot) || linked(c, cmndEneRoot) || linked(c, cmndObjRoot);
    }
    for (ccChar* t = root; t; t = t->GetCmndSort()) {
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

// The enemy after (dir 1) or before (-1) the lock in the list, nearest first; wraps round.
ccChar* step(int dir)
{
    ccChar* list[64];
    int n = 0, at = -1;
    for (ccChar* t = sort_root(); t && n < 64; t = t->GetCmndSort()) {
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

// gamectrl.cpp: the lock if it still holds, else 0 (the game picks).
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

// Each game control frame (debug_tools.cpp).
void PC_TargetFrame()
{
    bool active = game && plw.pw && (game->area == 1 || game->area == 2) && !game->request[0] && ccMenu && ccMenu->CheckMenuType() == -1;
    imoq_target_set_active(active ? 1 : 0);
    if (!active) {
        return;
    }
    PC_TargetLock();
    if (unsigned key = imoq_target_key_take()) { // a UI mod's input.target: the character with that key
        ccChar* found = 0;
        for (int i = 1; i < 3 && !found; i++) { // (members aren't all in the sorted list)
            ccChar* c = ccPartyManager.GetMemberChar(i);
            if (c && imoq_ui_key(c) == key && is_member(c)) {
                found = c;
            }
        }
        for (ccChar* t = sort_root(); t && !found; t = t->GetCmndSort()) {
            if (imoq_ui_key(t) == key && is_enemy(t)) {
                found = t;
            }
        }
        if (found) {
            g_lock = found;
            ps2_log("[target] a UI mod locked %s", name_of(found));
        }
        else {
            ps2_log("[target] a UI mod's target isn't one to lock now (gone, out of range, not targetable)");
        }
    }
    for (int r; (r = imoq_target_take()) != 0;) {
        if (r == IMOQ_TARGET_NEXT || r == IMOQ_TARGET_PREV) {
            ccChar* c = step(r == IMOQ_TARGET_NEXT ? 1 : -1);
            if (c) {
                g_lock = c;
                ps2_log("[target] locked %s", name_of(c));
            }
        }
        else if (r == IMOQ_TARGET_CLEAR) {
            g_lock = 0;
        }
    }
}
