// Use skills and items from a UI mod without opening a menu.
// Each frame the game control thread publishes what Kite can use (port/ps2/actions.h; game.actions
// to the mods): his skills (the save's skill list, as the skill menu reads it; Data Drain's goes
// through its own scene, see below) and his items of the kinds used in a fight (recovery, scrolls,
// cards); and uses what a mod asked for. A skill as the menus finish: with ccSkillRequest (menu.cpp:
// the skill menu's case 4), an item with DelItem and ccUseItemRequest (case 5). The target is the
// one Kite has (cmndTarget) when the skill or item can take it, else the nearest that can within
// reach (the sorted target list, cmndSortRoot, as ccCheckSkillUseful looks), or Kite himself for
// what goes on the party. A locked enemy (Tab: targeting.cpp) is the only one attacks go to, and
// heals go to the member chosen with Ctrl+F1-F3 (or the frame under the mouse: input.hover_target).
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/ccSaveData.h"
#include "source/sdmng.h"
#include "source/gamectrl.h"
#include "source/player.h"
#include "source/party.h"
#include "source/menu.h"
#include "source/spcchar.h"
#include "source/menuwin.h"
#include "source/useitem.h"
#include "source/enemy.h"
#include "source/boss.h"
#include "source/calc.h"
#include "system/font.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../ps2/actions.h"
#include "../ps2/ui_state.h"

extern "C" void ps2_log(const char* fmt, ...);
void ccUseItemRequest(ccChar* cp, ccChar* tp, int itemID, int pn); // useitem.cpp
ccChar* PC_TargetLock(); // port/game/targeting.cpp
ccChar* PC_TargetAlly();
ccChar* PC_SortRoot(); // port/game/ui_state.cpp: the sorted target list, or null while out of date
void PC_TargetFrame();
void PC_AutoAttackFrame(); // port/game/auto_attack.cpp
int PC_UiUsingItem(); // port/game/ui_actions.cpp: a hotbar's or a mod's item is in use
int PC_UiToolTargets(ccChar** out, int max); // port/game/ui_state.cpp: treasures in reach (the Fortune Wire's)
const char* PC_UiOcarinaRefusal();          // ... why the Sprite Ocarina can't be used now, or null
int PC_UiPersonalReady();                   // port/game/ui_actions.cpp: the Personal menu could open now
namespace ps2 {
bool menu_act_queue(const imoq_ui_action& a); // port/ps2/ui_state.cpp: menu.act's queue
}

int PC_NetMemberAway(ccChar* c); // net_members.cpp: a party member who is elsewhere

namespace {

void say(const char* text)
{
    imoq_actions_say(text, IMOQ_NOTICE_ACTION);
    if (text && text[0]) {
        ps2_log("[actions] %s", text);
    }
}

ccChar* kite()
{
    return ccPartyManager.GetMemberChar(0);
}

bool in_party(ccChar* c)
{
    for (int i = 0; c && i < 3; i++) {
        if (ccPartyManager.GetMemberChar(i) == c) {
            return true;
        }
    }
    return false;
}

int g_watch; // frames left logging Kite's skill after one on an ally (diagnostics)
ccChar* g_drain_target; // a Data Drain from the bar, for the Data Drain menu (PC_DrainMenuRequest)
int g_drain_skill;

bool alive(ccChar* c)
{
    return c && (c->condition.dead == 0 || c->condition.dead == 5);
}

// Whether Kite can act now: free (not in a skill, a hit's reaction, asleep...).
bool kite_free()
{
    ccSpcChar* k = (ccSpcChar*)kite();
    if (!k || !alive(k) || !k->CheckAction(3) || ccSkillCheck(k) >= 2) {
        return false;
    }
    ccCondition* cd = &k->condition;
    return !cd->sleep && !cd->paralysis && !cd->charm && !cd->confusion;
}

bool is_drain(int sid)
{
    return sid >= 2 && sid <= 5; // Data Drain, Drain Arc, 2128 Drain, Drain Heart
}

// Data Drain's target, as the skill menu offers one (useitem.cpp: ccCheckSkillUseful): an enemy
// or boss in reach and on screen whose protection is broken (PPcount).
bool drainable(ccChar* c, const ccSkillParam* sk)
{
    if (!c || !c->base || !(c->base->type & 0xE0) || c->condition.dead || c->GetCmndDist() > sk->triggerRange + c->base->width) {
        return false;
    }
    float pos[4] = { c->pos[0], c->pos[1], c->pos[2], c->pos[3] };
    if (!ccCheckCameraDeg(pos, 0x1400)) {
        return false;
    }
    if (c->base->type & 0x60) {
        return c->personality && ((ccEnemyParam*)c->personality)->PPcount != 0; // (none while one is made or goes)
    }
    return ((ccBossParam*)c->personality)->PPcount != 0;
}

// The target for skill sid, or 0 (why: in *why).
// A UI mod's mouse-over target (input.hover_target): the character under the mouse, or 0.
ccChar* hover_char()
{
    unsigned key = imoq_target_hover_get();
    if (!key) {
        return 0;
    }
    for (int i = 0; i < 3; i++) {
        ccChar* c = ccPartyManager.GetMemberChar(i);
        if (c && imoq_ui_key(c) == key) {
            return c;
        }
    }
    for (ccChar* c = PC_SortRoot(); c; c = c->cmndSort) {
        if (imoq_ui_key(c) == key) {
            return c;
        }
    }
    return 0;
}

// The hovered character, if the skill may go to it now (as below for any target), else 0.
ccChar* hover_target_for(int sid, ccSkillParam* sk)
{
    ccChar* h = hover_char();
    if (!h || !h->base) {
        return 0;
    }
    if (is_drain(sid)) {
        return drainable(h, sk) ? h : 0;
    }
    if (sk->targetType & 3) { // the party: a member (one down, for a revival)
        bool revive = sid == 0xB4 || sid == 180;
        if (!in_party(h)) {
            return 0;
        }
        return revive ? (h->condition.dead && h->condition.dead != 5 ? h : 0) : (alive(h) ? h : 0);
    }
    if (h->base && (sk->targetType & h->GetType()) && !h->condition.dead && h->GetCmndDist() <= sk->triggerRange + h->base->width) {
        return h;
    }
    return 0;
}

// c, or none with the reason if that party member is elsewhere (another room): the skill or item
// would be spent for nothing.
ccChar* here(ccChar* c, const char** why)
{
    if (!PC_NetMemberAway(c)) {
        return c;
    }
    static char text[96];
    snprintf(text, sizeof text, TR("actions.member_is_elsewhere", "%s isn't here."), c->base && c->base->name ? c->base->name : "?");
    *why = text;
    return 0;
}

ccChar* target_for(int sid, const char** why)
{
    ccSkillParam* sk = ccGetSkillParam(sid);
    if (sk->targetType & 3) {
        ccChar* h = hover_char();
        if (h && !here(h, why)) { // (the one asked for: not someone else instead)
            return 0;
        }
    }
    if (ccChar* h = hover_target_for(sid, sk)) { // (mouse-over casting: the frame under the mouse)
        return h;
    }
    if (is_drain(sid)) {
        if (ccChar* lock = PC_TargetLock()) {
            if (drainable(lock, sk)) {
                return lock;
            }
            *why = TR("actions.break_the_targets_protection_first", "Break the target's protection first.");
            return 0;
        }
        for (ccChar* c = PC_SortRoot(); c; c = c->cmndSort) {
            if (drainable(c, sk)) {
                return c;
            }
        }
        *why = TR("actions.no_enemy_to_drain_break_its", "No enemy to drain: break its protection first.");
        return 0;
    }
    if (sk->targetType & 3) { // the party
        bool revive = sid == 0xB4 || sid == 180;
        ccChar* ally = PC_TargetAlly();
        if (revive) {
            if (ally && ally->condition.dead && ally->condition.dead != 5) {
                return here(ally, why);
            }
            if (cmndTarget && in_party(cmndTarget) && cmndTarget->condition.dead && cmndTarget->condition.dead != 5) {
                return here(cmndTarget, why);
            }
            for (int i = 0; i < 3; i++) {
                ccChar* c = ccPartyManager.GetMemberChar(i);
                if (c && c->condition.dead && c->condition.dead != 5 && !PC_NetMemberAway(c)) {
                    return c;
                }
            }
            *why = TR("actions.no_one_to_revive", "No one to revive.");
            return 0;
        }
        if (ally && alive(ally)) {
            return here(ally, why);
        }
        if (cmndTarget && in_party(cmndTarget) && alive(cmndTarget)) {
            return here(cmndTarget, why);
        }
        return kite();
    }
    // A locked enemy: it alone.
    if (ccChar* lock = PC_TargetLock()) {
        if (!lock->base || !(sk->targetType & lock->GetType())) {
            *why = TR("actions.cant_use_that_on_the_target", "Can't use that on the target.");
            return 0;
        }
        if (lock->GetCmndDist() > sk->triggerRange + lock->base->width) {
            *why = TR("actions.out_of_reach", "Out of reach.");
            return 0;
        }
        return lock;
    }
    // An enemy (or whatever its target types are): the one Kite has, else the nearest in reach.
    if (cmndTarget && cmndTarget->base && (sk->targetType & cmndTarget->GetType()) && !cmndTarget->condition.dead) {
        if (cmndTarget->GetCmndDist() <= sk->triggerRange + cmndTarget->base->width) {
            return cmndTarget;
        }
    }
    for (ccChar* c = PC_SortRoot(); c; c = c->cmndSort) {
        if (c->base && (sk->targetType & c->GetType()) && !c->condition.dead && c->GetCmndDist() <= sk->triggerRange + c->base->width) {
            return c;
        }
    }
    *why = TR("actions.nothing_in_reach", "Nothing in reach.");
    return 0;
}

// Whether a skill or item for the party could go to some member here. With the usual target away it
// stays usable: on another member, and on that one it says why not.
bool any_member_for(int sid)
{
    bool revive = sid == 180;
    for (int i = 0; i < 3; i++) {
        ccChar* c = ccPartyManager.GetMemberChar(i);
        if (c && !PC_NetMemberAway(c) && (revive ? c->condition.dead && c->condition.dead != 5 : alive(c))) {
            return true;
        }
    }
    return false;
}

bool usable_kind(int category)
{
    return category == 10 || category == 11 || category == 12 || category == 13; // recovery, scrolls, cards, tools
}

// A tool (category 13: the Fortune Wire, the Sprite Ocarina, the Fairy's Orb...) as the item menu
// greys it (ui_state.cpp item_usable): its uses run in the menu (useitem.cpp: the Ocarina turns the
// menu to its own page, the others show the menu's messages), so they go through menu.act's
// use_item (ui_actions.cpp), which runs when the Personal menu could open (request 58).
bool tool_usable(int id)
{
    if (!game || !game->area || !PC_UiPersonalReady() || !ccCheckItemUseful(13, id)) {
        return false;
    }
    if (id == 0) {
        ccChar* t[1];
        return PC_UiToolTargets(t, 1) > 0;
    }
    if (id == 1) {
        return PC_UiOcarinaRefusal() == 0;
    }
    return true;
}

// The skill an item's target is picked by: its own, or for a recovery item without one (the Souls and
// drinks: useitem.cpp gives the SP itself) the Health Drink's, a living party member. 0: none.
int item_target_skill(int code)
{
    ccItemParam* ip = ccGetItemParam(code);
    if (!ip) {
        return 0;
    }
    if (ip->skillID > 0 && ip->skillID < 304) {
        return ip->skillID;
    }
    return (code >> 16) == 10 ? 150 : 0;
}

// Items used through the item menu's own code (ui_actions.cpp), which draws the menu while they
// run: the tools, and the books that raise Kite's stats.
bool menu_use(int category)
{
    return category == 12 || category == 13;
}

// What the slot's skill or item is now, as published (0 if Kite has no such thing any more).
const imoq_action_entry* find(const imoq_action_entry* e, int n, int kind, int id)
{
    for (int i = 0; i < n; i++) {
        if (e[i].kind == kind && e[i].id == id) {
            return &e[i];
        }
    }
    return 0;
}

imoq_action_entry g_entries[IMOQ_ACTIONS_MAX];
int g_n;

void collect(bool active)
{
    g_n = 0;
    ccSpcChar* k = (ccSpcChar*)kite();
    bool free = active && kite_free();
    short* sl = saveData->skillList[0];
    for (int i = 0; i < 20 && g_n < IMOQ_ACTIONS_MAX; i++) {
        int sid = sl[i];
        if (sid < 2 || sid >= 304) { // none, the plain attack
            continue;
        }
        ccSkillParam* sk = ccGetSkillParam(sid);
        imoq_action_entry& e = g_entries[g_n++];
        memset(&e, 0, sizeof e);
        e.kind = IMOQ_ACTION_SKILL;
        e.id = sid;
        snprintf(e.name, sizeof e.name, "%s", sk->name ? sk->name : "?");
        e.cost = sk->cost;
        const char* why = 0;
        e.usable = free && k && ccSkillCostCheck(k, sid) && (target_for(sid, &why) != 0 || (sk->targetType & 3 && any_member_for(sid)));
    }
    ccItemList* il = saveData->GetItemList(0);
    for (int i = 0; i < 40 && g_n < IMOQ_ACTIONS_MAX; i++) {
        if (!usable_kind(il[i].category) || il[i].id < 0 || il[i].num <= 0) {
            continue;
        }
        int code = (il[i].category << 16) | (unsigned short)il[i].id;
        ccItemParam* ip = ccGetItemParam(code);
        imoq_action_entry& e = g_entries[g_n++];
        memset(&e, 0, sizeof e);
        e.kind = IMOQ_ACTION_ITEM;
        e.id = code;
        snprintf(e.name, sizeof e.name, "%s", ip && ip->name ? ip->name : "?");
        e.count = il[i].num;
        const char* why = 0;
        if (il[i].category == 13) {
            e.usable = free && tool_usable(il[i].id);
            continue;
        }
        if (il[i].category == 12) {
            e.usable = free && PC_UiPersonalReady() && ccCheckItemUseful(12, il[i].id);
            continue;
        }
        const int skill = item_target_skill(code);
        e.usable = free && skill && (target_for(skill, &why) != 0 || (ccGetSkillParam(skill)->targetType & 3 && any_member_for(skill)));
    }
}

void use(int kind, int id)
{
    const imoq_action_entry* e = find(g_entries, g_n, kind, id);
    if (!e) {
        say(kind == IMOQ_ACTION_ITEM ? TR("actions.none_left", "None left.") : TR("actions.not_a_skill_kite_has_now", "Not a skill Kite has now."));
        return;
    }
    if (!kite_free()) {
        say(TR("actions.not_now", "Not now."));
        return;
    }
    if (kind == IMOQ_ACTION_ITEM && menu_use(id >> 16)) {
        if (PC_UiUsingItem()) { // (its slot pressed again while one is in use: it would use another up after it)
            return;
        }
        // The menu's use (menu_use), from the menu thread. Seq 0: no mod waits on its
        // result; one that fails says why as these do (ui_actions.cpp).
        imoq_ui_action a;
        memset(&a, 0, sizeof a);
        a.kind = IMOQ_ACT_USE_ITEM;
        a.category = id >> 16;
        a.id = id & 0xFFFF;
        a.count = 1;
        if (!ps2::menu_act_queue(a)) {
            say(TR("actions.not_now", "Not now."));
        }
        return;
    }
    ccSpcChar* k = (ccSpcChar*)kite();
    const char* why = TR("actions.cant_use_that_now", "Can't use that now.");
    if (kind == IMOQ_ACTION_SKILL) {
        if (!ccSkillCostCheck(k, id)) {
            say(TR("actions.not_enough_sp", "Not enough SP."));
            return;
        }
        ccChar* tp = target_for(id, &why);
        if (!tp) {
            say(why);
            return;
        }
        ps2_log("[actions] %s on %s", e->name, tp->base && tp->base->name ? tp->base->name : "?");
        if (is_drain(id)) {
            // Its own scene, in the Data Drain menu: opened once the game control thread can open a
            // menu (PC_DrainMenuRequest).
            g_drain_target = tp;
            g_drain_skill = id;
            say("");
            return;
        }
        if (tp != k) {
            // Kite drops a skill whose target isn't in the game's target list (player.cpp: the
            // skill's phase 1); an ally that should be (a party member here) is put back in it.
            ps2_log("[actions]   target listed %d, dead %d, HP %d, act %d", ccCheckTarget(tp), tp->condition.dead, tp->HP, ((ccSpcChar*)tp)->actNum);
            if (!ccCheckTarget(tp) && in_party(tp)) {
                ccEntryCmnd(tp);
                ps2_log("[actions]   %s wasn't a target: listed it", tp->base->name);
            }
            g_watch = 120;
        }
        ccSkillRequest(k, tp, id); // as the skill menu does
        say("");
        return;
    }
    const int skill = item_target_skill(id);
    ccChar* tp = skill ? target_for(skill, &why) : 0;
    if (!tp) {
        say(why);
        return;
    }
    ps2_log("[actions] %s on %s", e->name, tp->base && tp->base->name ? tp->base->name : "?");
    saveData->DelItem(0, id >> 16, id & 0xFFFF, 1); // as the item menu does
    ccUseItemRequest(k, tp, id, 0);
    say("");
}

} // namespace

// Auto-attack feedback.
void PC_ActionsSay(const char* text)
{
    say(text);
}

// body.cpp (PC_GameCtrlFrame), each frame of the game control thread (it sleeps while a menu is
// open, so skills and items work this way only in the field's own play).
#if IMOQ_TEST_SWITCHES
static void test_drain_menu();
#endif
void PC_ActionsFrame()
{
#if IMOQ_TEST_SWITCHES
    test_drain_menu();
#endif
    if (g_watch > 0 && kite()) {
        static int last_id = -2, last_status = -2;
        ccSpcChar* k = (ccSpcChar*)kite();
        if (k->skillID != last_id || k->skillStatus != last_status) {
            ps2_log("[actions]   Kite: skill %d status %d act %d, target %s (listed %d)", k->skillID, k->skillStatus, k->actNum,
                k->targetChar && k->targetChar->base && k->targetChar->base->name ? k->targetChar->base->name : "none", ccCheckTarget(k->targetChar));
            last_id = k->skillID;
            last_status = k->skillStatus;
        }
        g_watch--;
    }
    bool active = game && saveData && plw.pw && kite() && (game->area == 1 || game->area == 2) && !game->request[0] && ccMenu
        && ccMenu->CheckMenuType() == -1;
    if (saveData) {
        collect(active);
    }
    imoq_actions_publish(active ? 1 : 0, g_entries, g_n);
    if (active) {
        PC_TargetFrame(); // Tab, Esc, Ctrl+F1-F3 (port/game/targeting.cpp)
    }
    PC_AutoAttackFrame(); // (its key, pad combo and mods' requests; it presses Action itself)
    int kind, id;
    while (imoq_action_take(&kind, &id)) {
        if (active) {
            use(kind, id);
        }
    }
}

#if IMOQ_TEST_SWITCHES
// IMOQ_TEST_DRAIN_MENU=N[:INFECTION] (testing): every N frames Kite is put beside the nearest enemy and
// Data Drains it from the bar, its menus and notices as a player's; INFECTION: how infected he is by
// then (0-100). -N: bosses only. With --drain-anything, as the enemy's protection holds.
static void test_drain_menu()
{
    static int every = -1, infection = -1, wait;
    static bool bosses;
    if (every < 0) {
        const char* e = getenv("IMOQ_TEST_DRAIN_MENU");
        const char* c = e ? strchr(e, ':') : 0;
        every = e ? abs(atoi(e)) : 0;
        bosses = e && *e == '-';
        infection = c ? atoi(c + 1) : -1;
    }
    if (every <= 0 || !game || (game->area != 1 && game->area != 2) || game->request[0] || !kite() || !ccMenu || ccMenu->CheckMenuType() != -1
        || ++wait < every) {
        return;
    }
    ccChar* best = 0;
    for (ccChar* c = cmndEneRoot; c; c = c->cmndLink) {
        if (!c->condition.dead && c->base && (c->base->type & (bosses ? 0x80 : 0xE0)) && (!best || c->cmndDist < best->cmndDist)) {
            best = c;
        }
    }
    if (!best) {
        return;
    }
    if (best->cmndDist > 400.0f) { // (then a moment for the target list and the picture)
        kite()->pos[0] = best->pos[0] + 250.0f;
        kite()->pos[1] = best->pos[1];
        kite()->pos[2] = best->pos[2];
        wait = every - 40;
        return;
    }
    wait = 0;
    if (infection >= 0) {
        saveData->erosion = infection;
    }
    kite()->SP = ((ccSpcParam*)kite()->personality)->maxSP;
    ps2_log("[actions] IMOQ_TEST_DRAIN_MENU: %s, %.0f away", best->base->name ? best->base->name : "?", best->cmndDist);
    g_drain_target = best;
    g_drain_skill = 2;
}
#endif


// gamectrl.cpp, when the game would let Kite open a menu: the Data Drain menu (66) for a drain
// from the bar, after what the skill menu does before opening it (menu.cpp: the skill menu's
// case 4 for skills 2-5): the target marked as being drained (hit 13), the SP, the skill. The
// game's target stays the drained one (the menu reads cmndTarget). Opened with no menu behind
// it, the drain's menus close by themselves (DataDrainSubMenu: CloseMenu).
int PC_DrainMenuRequest()
{
    if (!g_drain_target) {
        return 0;
    }
    ccChar* tp = g_drain_target;
    int sid = g_drain_skill;
    g_drain_target = 0;
    ccSpcChar* k = (ccSpcChar*)kite();
    ccSkillParam* sk = ccGetSkillParam(sid);
    if (!k || !ccMenu || !ccCheckTarget(tp) || !drainable(tp, sk) || !ccSkillCostCheck(k, sid) || !kite_free()) {
        say(TR("actions.cant_drain_that_now", "Can't drain that now."));
        return 0;
    }
    ccChangeCmndTarget(tp);
    tp->EntryAffect(k, 13, 0, 0, 0);
    ccMenu->plAttack = 0;
    int sp = k->SP - sk->cost;
    k->SP = (short)(sp < 0 ? 0 : sp);
    ccMenu->itemNum = sid;
    ps2_log("[actions] Data Drain (%d) on %s", sid, tp->base && tp->base->name ? tp->base->name : "?");
    return 66;
}
