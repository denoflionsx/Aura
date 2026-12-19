// Targeting for the keyboard, controller and UI mods: the game picks Kite's target itself
// each frame (gamectrl.cpp: ccSelectTarget, the nearest ahead), which a player can't steer.
//
// Tab locks an enemy: the nearest first, then each press the next one out (Shift+Tab back), in
// the game's own list of what is near Kite (cmndSortRoot, sorted by distance each frame). While
// it holds, the game's pick is the lock (PC_TargetLock), so its marker shows it and Cross attacks
// it, and skills used without a menu (actions.cpp: a mod's hotbar) go to it alone. It lets go when
// the enemy dies or leaves that list (3000 units, or another area), or on Esc.
//
// The D-pad overrides Ctrl+F1-F3 for party skills without changing the attack target.
//
// The keys reach the game while skills and items work without a menu (port/ps2/actions.h): only
// in a field, outside menus.
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/constants.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/message.h"
#include "source/party.h"
#include "source/player.h"
#include "source/stream.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../ps2/actions.h"
#include "../net/presence.h"
#include "../ps2/ui_state.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" unsigned PC_TargetButtons();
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

void say(const char* text, const char* name = nullptr)
{
    char line[96];
    if (name) {
        snprintf(line, sizeof line, text, name);
        text = line;
    }
    imoq_actions_say(text, IMOQ_NOTICE_TARGET);
    ps2_log("[actions] %s", text);
    imoq_party_notice(text);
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

// Before the game mirrors the left stick onto the D-pad and vice versa.
unsigned PC_FilterTargets(unsigned buttons)
{
    static unsigned previous, consumed;
    consumed &= buttons;
    unsigned pressed = PC_TargetButtons() & ~previous;
    previous = buttons;
    if (!pressed || !imoq_target_active() || !game || game->status != imoq::kGameStatusInGame || (game->area != 1 && game->area != 2) ||
        game->pauseFlag || game->request[0] || !saveData || !ccMenu || ccMenu->CheckMenuType() != -1 || ccMenu->forbid ||
        !eventMng || eventMng->puppetShow || camID == 3 || pgRideFlag || dneFlag || strPtr || (ccMsg && (ccMsg->windowStatus || ccMsg->kanjiStatus))) {
        return buttons & ~consumed;
    }
    pressed &= ~(saveData->assignPADaction | saveData->assignPADpersonal | saveData->assignPADchat | saveData->assignPADmap | saveData->assignPADoption | saveData->assignPADok);
    constexpr unsigned left = 0x8000, right = 0x2000, up = 0x1000, down = 0x4000, l1 = 4, r1 = 8;
    const unsigned cancel = pressed & saveData->assignPADcancel & 0xF0;
    const unsigned cycle = pressed & (left | right | up | down | l1 | r1);
    if (cancel && imoq_target_locked()) {
        imoq_target_request(IMOQ_TARGET_CLEAR);
        consumed |= cancel;
    }
    else {
        switch (cycle) {
        case up:
            imoq_target_request(IMOQ_TARGET_PARTY_PREV);
            break;
        case down:
            imoq_target_request(IMOQ_TARGET_PARTY_NEXT);
            break;
        case left:
        case l1:
            imoq_target_request(IMOQ_TARGET_PREV);
            break;
        case right:
        case r1:
            imoq_target_request(IMOQ_TARGET_NEXT);
            break;
        }
    }
    consumed |= cycle;
    return buttons & ~consumed;
}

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

// D-pad self explicitly targets Kite. Ctrl+F1 restores the game's default.
ccChar* PC_TargetAlly()
{
    const int index = imoq_target_party_index();
    if (index >= 0) {
        return ccPartyManager.GetMemberChar(index);
    }
    return g_ally > 0 ? ccPartyManager.GetMemberChar(g_ally) : 0;
}

// actions.cpp (PC_ActionsFrame), each frame skills and items work: the keys' requests.
void PC_TargetFrame()
{
    PC_TargetLock();
    int party = imoq_target_party_index();
    if (party >= 0 && !ccPartyManager.GetMemberChar(party)) {
        party = -1;
    }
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
            if (is_member(found)) {
                party = -1;
            }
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
                say(TR("targeting.no_enemy_near", "No enemy near."));
                continue;
            }
            g_lock = c;
            say(TR("targeting.target", "Target: %s"), name_of(c));
            ps2_log("[target] locked %s", name_of(c));
        }
        else if (r == IMOQ_TARGET_CLEAR) {
            if (g_lock || party >= 0) {
                g_lock = 0;
                party = -1;
                say(TR("targeting.target_released", "Target released."));
            }
        }
        else if (r == IMOQ_TARGET_PARTY_CLEAR) {
            party = -1;
        }
        else if (r == IMOQ_TARGET_PARTY_NEXT || r == IMOQ_TARGET_PARTY_PREV) {
            const int direction = r == IMOQ_TARGET_PARTY_NEXT ? 1 : -1;
            int index = party >= 0 ? party : g_ally;
            for (int count = 0; count < IMOQ_UI_PARTY; ++count) {
                index = (index + direction + IMOQ_UI_PARTY) % IMOQ_UI_PARTY;
                // Downed members remain valid revival targets.
                if (ccChar* member = ccPartyManager.GetMemberChar(index)) {
                    party = index;
                    say(TR("targeting.heals_go_to", "Heals go to %s."), name_of(member));
                    break;
                }
            }
        }
        else if (r >= IMOQ_TARGET_ALLY && r < IMOQ_TARGET_ALLY + 3) {
            int k = r - IMOQ_TARGET_ALLY;
            ccChar* c = ccPartyManager.GetMemberChar(k);
            if (!c) {
                say(TR("targeting.no_one_in_that_place", "No one in that place."));
                continue;
            }
            party = -1;
            g_ally = k;
            say(TR("targeting.heals_go_to", "Heals go to %s."), name_of(c));
        }
    }
    imoq_target_publish(g_lock != nullptr, party);
}
