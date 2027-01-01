// UI mods' menu.act (issue #2, section 13; docs/ui-mods-api.md): what the game's open menu does on
// confirm, run on the game's menu thread (menu.cpp: ccThMenu calls PC_UiActions each pass) with the
// menu's own checks and the menu's own calls, in the order the menu makes them:
//   use_item   the item menu (ItemMenu; on someone: TargetMenu's case 5), then the menu closes
//   use_skill  the skill menu (SkillMenu, TargetMenu's case 4), then the menu closes
//   equip      the equipment menu's confirm (EquipmentMenu: DelItem, AddItem, ChangeEquipment,
//              CalcReal, the model's change)
//   discard    the discard menu's (ThrowItemMenu: DelItem)
//   buy, sell  the merchant's (BuyMenu, SellMenu: the gold, AddItem / DelItem)
//   gate       the Chaos Gate's warp to three words (menu.cpp PC_UiGateWarp: New Keyword's own warp)
//   gate_town  the gate's warp to another server's root town (PC_UiGateTown: Other Servers' own)
// The host (port/host/ui_mods_menu.cpp) has checked the player's click and what it could from the
// snapshot; everything is checked again here, against the game as it is now.
#include "randomizer.h"
#include "portability.h" // decomp headers use its macros in inline code
#include "source/constants.h"
#include "source/itemtbl.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/sdmng.h"
#include "source/calc.h"
#include "pc_hud.h"
#include "source/menu.h"
#include "source/player.h"
#include "source/dtmenu.h"
#include "pc_input.h"
#include "pc_exec_assets.h"
#include "pc_timestep.h"
#include "source/skill.h"
#include "source/skilltbl.h"
#include "source/sndlib.h"
#include "source/spcchar.h"
#include "source/useitem.h"
#include "source/camera.h"
#include "source/event.h"
#include "system/system.h"
#include "string.h"

#include "../ps2/actions.h"
#include "../ps2/ui_state.h"

#include <chrono>

void PC_UiEquipShow(int ca, int ln, int id); // menu.cpp: the equipment menu's change on the model
ccChar* PC_CoopItemUser(ccChar* kite);       // port/game/coop.cpp: who uses Kite's items
int PC_ShopItems(int* out, int* kind);       // menu.cpp: the open shop's items
const char* PC_UiGateWarp(int w0, int w1, int w2); // menu.cpp: the gate's warp, from its first page
const char* PC_UiGateTown(int town);                // menu.cpp: Other Servers' warp, from the same
const char* PC_UiPartyAdd(int id);    // menu.cpp: the Party menu's Add, Remove and Disband, confirmed
const char* PC_UiPartyRemove(int slot);
const char* PC_UiPartyDisband();
void PC_UiPartyPoll();
const char* PC_UiGateOutCheck(int log_out); // menu.cpp: the Personal menu's Gate Out and Log Out, confirmed
void PC_UiGateOutGo(int log_out);
#if __has_include("../net/online.h") // (the online branch: party places can be other players')
int PC_NetMemberSlot(int i); // port/game/net_members.cpp
#define IMOQ_UI_NET_MEMBERS 1
#endif

extern "C" void ps2_log(const char* fmt, ...);
int PC_UiToolTargets(ccChar** out, int max); // ui_state.cpp
int PC_NetMemberAway(ccChar* c);             // net_members.cpp: a party member who is elsewhere
ccChar* PC_SortRoot();                        // ui_state.cpp: the sorted target list, or null while out of date
const char* PC_UiOcarinaRefusal(); // ui_state.cpp
int PC_UiOptionRow(int t, int i); // ui_state.cpp (menu.choose)
bool PC_UiWholeRow(int t, int i, int* page, int* row); // ui_state.cpp: a row of a list of several pages shown as one
ccMenuList* PC_MenuListOf(int t); // menu.cpp
int PC_UiGatePreview(int w0, int w1, int w2, int* level, int* element, int* prot, int* story, short enemies[3]); // menu.cpp

namespace {

bool personal_open(int t)
{
    return (t >= 0 && t <= 2) || (t >= 4 && t <= 11) || t == 63 || t == 64 || t == 87;
}

bool shop_open(int t)
{
    return t == 24 || t == 51 || t == 52;
}

bool gate_open(int t)
{
    return t == 28; // (its first page: the warp starts as its OK starts a page)
}

const char* fail(imoq_ui_action* a, const char* why)
{
    a->ok = 0;
    strncpy(a->reason, why, sizeof a->reason - 1);
    a->reason[sizeof a->reason - 1] = 0;
    return why;
}

// The party member with that key (0: Kite), and its slot, or 0.
ccChar* member(unsigned key, int* slot)
{
    for (int i = 0; i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && (key ? imoq_ui_key(c) == key : i == 0)) {
            *slot = i;
            return c;
        }
    }
    return 0;
}

// A character with that key the game knows now: the party, or one in its target list.
ccChar* character(unsigned key)
{
    int slot;
    if (ccChar* c = member(key, &slot)) {
        return c;
    }
    for (ccChar* c = PC_SortRoot(); c; c = c->cmndSort) {
        if (imoq_ui_key(c) == key) {
            return c;
        }
    }
    return 0;
}

bool in_party(ccChar* c)
{
    for (int i = 0; i < 3; i++) {
        if (c && ccPartyManager.memberChar[i] == c) {
            return true;
        }
    }
    return false;
}

// A revival (skill 180, a skill or an item's) with no target asked for: the first knocked-out party
// member (else or: Kite, whom it won't list).
ccChar* downed_member(ccChar* or_)
{
    for (int i = 0; i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && c->condition.dead != 0 && c->condition.dead != 5 && !PC_NetMemberAway(c)) {
            return c;
        }
    }
    return or_;
}

bool drain_skill(int sid)
{
    return sid == 2 || sid == 3 || sid == 4 || sid == 5;
}

// Whether the target menu would list tp for skill sid (TargetMenu's case 1), or for the item (ca,
// id) with its own lists (13/0: objects near Kite; recovery 18 and up: the living party).
bool target_listed(ccChar* tp, int sid, int ca, int id)
{
    if (!tp || !tp->base) {
        return false;
    }
    if (ca == 13 && id == 0) {
        float pos[4] = { tp->pos[0], tp->pos[1], tp->pos[2], tp->pos[3] };
        return ccCheckTarget(tp) && tp->cmndDist <= 7000.0f && (tp->base->type & 0x28000) && ccCheckCameraDeg(pos, 0x1400);
    }
    if (ca == 10 && id >= 18) {
        return in_party(tp) && tp->condition.dead == 0;
    }
    if (sid < 0) {
        return false;
    }
    ccSkillParam* spm = ccGetSkillParam(sid);
    if (in_party(tp)) {
        if (!(spm->targetType & 3)) {
            return false;
        }
        return sid == 180 ? (tp->condition.dead != 0 && tp->condition.dead != 5) : tp->condition.dead == 0;
    }
    float pos[4] = { tp->pos[0], tp->pos[1], tp->pos[2], tp->pos[3] };
    return ccCheckTarget(tp) && tp->cmndDist <= spm->triggerRange + tp->base->width && (spm->targetType & tp->base->type) && !(tp->base->type & 3)
        && tp->condition.dead == 0 && ccCheckCameraDeg(pos, 0x1400);
}

// The menu would list the item (ca, id): Kite has it (the item, discard and sell lists: not key items).
int have(int ca, int id)
{
    return ca >= 0 && ca <= 14 && id >= 0 ? saveData->GetItemNum(0, ca, id) : 0;
}

// Kite's skill or item on tp (the target menu's confirm), then the menu closes as it does.
// The menu closes after a use, when there's one open (request 27: the Personal actions without it).
void close_menu()
{
    if (ccMenu->CheckMenuType() != -1) {
        ccMenu->CloseMenu();
    }
}

void request_on(ccChar* tp, int sid, int code, bool item)
{
    if (tp != plw.pw && in_party(tp) && !ccCheckTarget(tp)) {
        ccEntryCmnd(tp); // (Kite drops a skill whose target isn't listed: player.cpp)
    }
    if (item) {
        ccUseItemRequest(PC_CoopItemUser(plw.pw), tp, code, 0);
    }
    else {
        ccSkillRequest(plw.pw, tp, sid);
    }
    close_menu();
}

void use_item(imoq_ui_action* a)
{
    int ca = a->category, id = a->id;
    if (ca == 15 || have(ca, id) <= 0) { // (key items: their own menu, with their own uses)
        fail(a, "none left");
        return;
    }
    int useful = ccCheckItemUseful(ca, id);
    if (!useful) {
        fail(a, "can't use");
        return;
    }
    if (game->area == 0 && ca != 12) {
        fail(a, "not in town");
        return;
    }
    int code = (ca << 16) | (id & 0xFFFF);
    if (ca == 13 && id == 0) {
        // The Fortune Wire: on a treasure in reach (a Risky Treasure's trap), as the item menu's
        // target list (PC_UiToolTargets): the one asked for, or the nearest.
        ccChar* targets[8];
        int n = PC_UiToolTargets(targets, 8);
        ccChar* tp = n > 0 ? targets[0] : 0;
        if (a->target) {
            tp = 0;
            for (int i = 0; i < n; i++) {
                if (imoq_ui_key(targets[i]) == a->target) {
                    tp = targets[i];
                }
            }
        }
        if (!tp) {
            fail(a, "no treasure near");
            return;
        }
        ps2_log("[actions] a Fortune Wire on %s at %.0f %.0f", tp->base->name, tp->pos[0], tp->pos[1]);
        saveData->DelItem(0, ca, id, 1);
        request_on(tp, 0, code, true);
        a->ok = 1;
        return;
    }
    if (useful == 2) {
        if (ca == 13 && id == 1) { // (the Sprite Ocarina: the menu asks first; a mod's call has decided)
            if (const char* why = PC_UiOcarinaRefusal()) {
                fail(a, why);
                return;
            }
        }
        if (a->target && a->target != imoq_ui_key(ccPartyManager.memberChar[0])) { // (the party's keys: memberChar's)
            fail(a, "only on Kite");
            return;
        }
        saveData->DelItem(0, ca, id, 1);
        ccUseItemRequest(plw.pw, plw.pw, code, 0); // (UseItemSelf)
        if (!(ca == 13 && id == 1)) { // (the Sprite Ocarina's use changes the menu to its own page: useitem.cpp)
            close_menu();
        }
        a->ok = 1;
        return;
    }
    ccItemParam* ip = ccGetItemParam(code);
    ccChar* tp = a->target ? character(a->target) : plw.pw;
    if (!a->target && ip && ip->skillID == 180) { // (a revival with no target asked for: as below)
        tp = downed_member(tp);
    }
    if (PC_NetMemberAway(tp)) { // (the item would be spent for nothing)
        fail(a, "not here");
        return;
    }
    if (!ip || !target_listed(tp, ip->skillID, ca, id)) {
        fail(a, "no target");
        return;
    }
    saveData->DelItem(0, ca, id, 1);
    request_on(tp, ip->skillID, code, true);
    a->ok = 1;
}

void use_skill(imoq_ui_action* a)
{
    int sid = a->id;
    bool known = false;
    for (int i = 0; i < 20; i++) {
        known = known || (sid >= 2 && saveData->skillList[0][i] == sid);
    }
    if (!known) {
        fail(a, "no such skill");
        return;
    }
    if (!game->area) {
        fail(a, "not in town");
        return;
    }
    if (ccGetSkillParam(sid)->cost > plw.pw->GetSP()) {
        fail(a, "not enough SP");
        return;
    }
    if (drain_skill(sid)) { // (Data Drain: its own scene, from its own menu)
        fail(a, "not available");
        return;
    }
    ccChar* tp = a->target ? character(a->target) : plw.pw;
    if (!a->target && sid == 180) {
        tp = downed_member(tp);
    }
    if (PC_NetMemberAway(tp)) { // (the SP would be spent for nothing)
        fail(a, "not here");
        return;
    }
    if (!target_listed(tp, sid, -1, -1)) {
        fail(a, "no target");
        return;
    }
    request_on(tp, sid, 0, false);
    a->ok = 1;
}

void equip(imoq_ui_action* a)
{
    int slot;
    ccChar* c = member(a->who, &slot);
    int spcNum = c ? ccPartyManager.memberID[slot] : -1;
    if (spcNum < 0 || spcNum >= imoq::kTotalCharacterCount) {
        fail(a, "not in the party");
        return;
    }
#ifdef IMOQ_UI_NET_MEMBERS
    if (PC_NetMemberSlot(slot)) { // (the menus list only the cast's members: menu.cpp)
        fail(a, "another player's");
        return;
    }
#endif
    // The class's weapon category and the level of equipment it may wear (EquipmentMenu).
    static const int kLevel[6] = { 2, 3, 3, 3, 2, 1 };
    int job = saveData->GetSpcParam(spcNum)->job;
    int ca = a->category, id = a->id;
    if (job < 0 || job > 5 || !((ca == job) || (ca >= 6 && ca <= 9)) || id < 0) {
        fail(a, "can't equip");
        return;
    }
    int old = saveData->GetEquipmentNum(spcNum, ca);
    if (id == old) {
        fail(a, "already equipped");
        return;
    }
    if (saveData->GetItemNum(spcNum, ca, id) <= 0) {
        fail(a, "none left");
        return;
    }
    if (ccGetEquipParam(ca, id)->level > kLevel[job]) {
        fail(a, "can't equip");
        return;
    }
    if (saveData->GetItemNum(spcNum, ca, old) >= 99
        || (saveData->GetItemSlot(spcNum) < 0 && saveData->GetItemNum(spcNum, ca, old) <= 0 && saveData->GetItemNum(spcNum, ca, id) >= 2)) {
        fail(a, "full");
        return;
    }
    int ln = ccSpcManager.CheckSpc(spcNum);
    ccSeOn(18);
    saveData->DelItem(spcNum, ca, id, 1);
    saveData->AddItem(spcNum, ca, old, 1);
    saveData->ChangeEquipment(spcNum, ca, id);
    ccSpcManager.GetCharPtr(ln)->CalcReal(1);
    PC_UiEquipShow(ca, ln, id);
    a->ok = 1;
}

void discard(imoq_ui_action* a)
{
    int n = have(a->category, a->id);
    if (a->count < 1 || a->category == 15 || n < a->count) {
        fail(a, n <= 0 ? "none left" : "not that many");
        return;
    }
    saveData->DelItem(0, a->category, a->id, a->count);
    a->ok = 1;
}

void buy(imoq_ui_action* a)
{
    int code = (a->category << 16) | (a->id & 0xFFFF);
    int list[64], kind = 0;
    int n = PC_ShopItems(list, &kind);
    bool sold = false;
    for (int i = 0; i < n; i++) {
        sold = sold || list[i] == code;
    }
    if (!sold || a->count < 1) {
        fail(a, "not sold here");
        return;
    }
    const bool stock = a->category == kStockCategory; // (a randomizer's: there's one, and he gets nothing by it)
    if (stock && a->count > 1) {
        fail(a, "not that many");
        return;
    }
    int has = saveData->GetItemNum(0, a->category, a->id);
    long long price = (long long)a->count * ccGetItemPrice(a->category, a->id);
    if (!stock && (has + a->count > 99 || (saveData->GetItemSlot(0) < 0 && has <= 0))) {
        fail(a, "full");
        return;
    }
    if (plw.pw->base->gold < price) {
        fail(a, "not enough gold");
        return;
    }
    plw.pw->base->gold = (int)(plw.pw->base->gold - price); // (SetGold: never above the cap here)
    if (stock) {
        PC_StockTake(a->id);
    }
    else {
        saveData->AddItem(0, a->category, a->id, a->count);
    }
    ccSeOn(18);
    a->ok = 1;
}

void sell(imoq_ui_action* a)
{
    int n = have(a->category, a->id);
    if (a->count < 1 || a->category == 15 || n < a->count) {
        fail(a, n <= 0 ? "none left" : "not that many");
        return;
    }
    long long gold = plw.pw->base->gold + (long long)a->count * (ccGetItemPrice(a->category, a->id) / 2);
    plw.pw->base->gold = gold > 9999999 ? 9999999 : (int)gold; // (SetGold)
    saveData->DelItem(0, a->category, a->id, a->count);
    ccSeOn(18);
    a->ok = 1;
}

} // namespace

// While a mod's action runs (below), a message the game waits on as part of it (the Fortune Wire's
// "trap removed") is confirmed for the player once it has been up a moment: the mod's call was the
// player's decision, and with the menu replaced the pad goes to the mod and the game's menu layer is
// hidden, so nobody could press OK on it and the game would wait there for good (issue #2). The
// mod sees it meanwhile as game.dialog.
namespace {
int g_ui_acting, g_ui_act_frames;
bool g_ui_using_item; // (a hotbar's or a mod's item, which no open menu shows to the game control)
unsigned g_ui_used_tick; // ... the tick it was done at
} // namespace

// gamectrl.cpp: an item is in use with no menu open. The action button waits, or a press during a
// Fortune Wire opens the trapped box after it was disarmed: its item, and the new box's as well.
int PC_UiUsingItem()
{
    // (and 2 ticks on: the disarmed box is replaced at the next one, some frames later at a high frame rate)
    return g_ui_using_item || (g_ui_used_tick && (unsigned)PC_FixedTickCount() - g_ui_used_tick < 3);
}

// The game's Personal menu could open now: gamectrl.cpp's checks for its button (no menu open, menus
// not forbidden, Kite free to act, the event manager allowing it), and out of battle and scenes
// (request 27). The Personal actions then run without the menu. In battle too on a field a server
// runs (mmo-server 5b): there the menu doesn't stop the world anyway.
extern "C" int imoq_owner_is_server(void); // port/net
int PC_UiPersonalReady()
{
    if (!ccMenu || !game || !saveData || !eventMng || !plw.pw || plw.pw != pcLivePlayer || !plw.pw->base) {
        return 0;
    }
    bool served = game->area != 0 && imoq_owner_is_server();
    if (ccMenu->CheckMenuType() != -1 || ccMenu->forbid || (game->inBattle && !served) || eventMng->puppetShow) {
        return 0;
    }
    ccCondition* c = &plw.pw->condition;
    if (((ccSpcChar*)plw.pw)->CheckControlMode() || (c->sleep | c->paralysis | c->confusion | c->charm)) {
        return 0;
    }
    return eventMng->CheckOperate(11, 1) ? 1 : 0;
}

int PC_UiActConfirm()
{
    if (!g_ui_acting) {
        return 0;
    }
    int ft = PC_InFixedDtScope() ? 1 : PC_FixedTicks();
    if (ft <= 0) {
        return 0;
    }
    g_ui_act_frames += ft;
    if (g_ui_act_frames >= 30) {
        g_ui_act_frames = 0;
        return 1;
    }
    return 0;
}

// The actions' own presses: the ones after wait until it's up again (two run together are one press
// to the game, the second lost).
bool g_pressed;

void press(unsigned int bits)
{
    PC_PadPress(bits);
    g_pressed = true;
}

// The Key Items page on its way (chosen, or still fading in): a use asked now waits for it.
bool key_items_opening()
{
    if (!ccMenu || ccMenu->closingRequested) {
        return false;
    }
    const int t = ccMenu->CheckMenuType();
    return (t == kMenuIdle && ccMenu->menuNext == 6) || (t == 6 && ccMenu->proccess == 0);
}

// menu.act("use_key_item"): the Key Items page (menu 6, waiting for a choice) on the item's page
// and row, then its OK, so the page goes on as the player's press makes it (its own checks, its
// notices and questions).
const char* key_item_choose(int id)
{
    if (!ccMenu || ccMenu->CheckMenuType() != 6 || ccMenu->proccess != 1) {
        return "menu not open";
    }
    std::span<char> keys = saveData->KeyItems();
    if (id < 0 || id >= static_cast<int>(keys.size()) || PC_RuleKeyItem(id, keys[id]) <= 0) {
        return "Kite has none";
    }
    const int p = ccGetKeyItemPage(id);
    int row = 0; // (its place on the page: the page lists by id)
    for (int k = 0; k < id; k++) {
        if (PC_RuleKeyItem(k, keys[k]) > 0 && ccGetKeyItemPage(k) == p) {
            row++;
        }
    }
    ccMenuList* ml = PC_MenuListOf(6);
    ml->page = (short)p;
    ccMenu->SetImportantItemList(p, false);
    ml->my = (short)ccMenu->importantItems.size();
    ml->select = (short)row;
    ml->dy = (short)(row >= ml->y ? row - ml->y + 1 : 0); // (the row in view)
    press(saveData->assignPADok);
    return 0;
}

// menu.act("option", id, value): as the option's screen sets it (menu.cpp ControllerMenu,
// VibrationMenu, ScreenMenu, SoundMenu, VoiceMenu, StrwinMenu), its effect at once.
const char* option_set(int which, int v)
{
    switch (which) {
    case IMOQ_OPT_CONTROLLER:
        if (v < 0 || v > 3) {
            return "out of range";
        }
        SetCamType(saveData, v);
        setCameraCtrlType(v);
        return 0;
    case IMOQ_OPT_VIBRATION:
        saveData->vibration = v ? 1 : 0;
        ccPad::actuaterSw = v ? 1 : 0;
        if (v) {
            ccSys->pad[0].SetActuater(1, 160, 200);
        }
        return 0;
    case IMOQ_OPT_SCREEN_X:
    case IMOQ_OPT_SCREEN_Y: {
        int lim = which == IMOQ_OPT_SCREEN_X ? 48 : 16;
        if (v < -lim || v > lim) {
            return "out of range";
        }
        (which == IMOQ_OPT_SCREEN_X ? saveData->screenX : saveData->screenY) = (short)v;
        ccSys->SetDisplayOffset(saveData->screenX, saveData->screenY);
        return 0;
    }
    case IMOQ_OPT_MAIN_VOLUME:
    case IMOQ_OPT_BGM_VOLUME:
    case IMOQ_OPT_SE_VOLUME:
        if (v < 0 || v > 32) {
            return "out of range";
        }
        (which == IMOQ_OPT_MAIN_VOLUME ? saveData->mainVol : which == IMOQ_OPT_BGM_VOLUME ? saveData->bgmVol : saveData->seVol) = (short)(v * 256 / 32);
        saveData->SetSoundEnv();
        return 0;
    case IMOQ_OPT_OUTPUT:
        if (v < 0 || v > 1) {
            return "out of range";
        }
        saveData->output = (short)v;
        saveData->SetSoundEnv();
        return 0;
    case IMOQ_OPT_VOICE:
        if (v < 0 || v > 1) {
            return "out of range";
        }
        if (v == 0 && PC_Executable_Assets().JapaneseOnly) {
            return "this disc set only has Japanese voices";
        }
        saveData->voice = v == 0 ? 1 : 0; // (row 0 English: voice 1)
        return 0;
    case IMOQ_OPT_TEXT_WINDOW:
        saveData->strWinMode = v ? 1 : 0;
        return 0;
    }
    return "no such option";
}

// Storage's Deposit (Kite's item into it) and Withdraw (out to Kite's), as the pages do: up to 99
// of an item on either side, a free slot for one not there yet; key items stay Kite's.
static const char* storage_move(int deposit, int ca, int id, int n)
{
    if (n < 1 || ca < 0 || ca >= 15) {
        return n < 1 ? "not that many" : "can't store that";
    }
    // (Kite's items are list 0, storage the "Pl" list: menu.cpp ItemDepositMenu, ItemDrawMenu)
    int from = deposit ? saveData->GetItemNum(0, ca, id) : saveData->GetPlItemNum(ca, id);
    int to = deposit ? saveData->GetPlItemNum(ca, id) : saveData->GetItemNum(0, ca, id);
    if (from < n) {
        return from <= 0 ? "none there" : "not that many";
    }
    if (to <= 0 && (deposit ? saveData->GetPlItemSlot() : saveData->GetItemSlot(0)) < 0) {
        return deposit ? "storage full" : "Kite's items full";
    }
    if (to + n > 99) {
        return "too many";
    }
    if (deposit) {
        saveData->AddPlItem(ca, id, n);
        saveData->DelItem(0, ca, id, n);
    }
    else {
        saveData->AddItem(0, ca, id, n);
        saveData->DelPlItem(ca, id, n);
    }
    ccSeOn(18);
    return 0;
}

const char* PC_UiTradeStart(int get, const int* give, const int* count); // menu.cpp: menu.act("trade")
const char* PC_UiPresentStart(int code, int count);                      // ... menu.act("present")
const char* PC_UiFeedStart(int food, int count);                         // ... menu.act("grunty_feed")
void PC_UiTradeCancel();

// A mod's trade or present (request 36.4): carried through the menu's steps (menu.cpp), its
// result once they've done it or it closed.
namespace {
int g_flow = 0; // 0 none, else the menu types it runs in: 1 trade (48, 49), 2 present (50), 3 feeding (56)
imoq_ui_action g_flow_act;
} // namespace

void PC_UiFlowEnd(int ok, const char* why)
{
    if (!g_flow) {
        return;
    }
    if (ok) {
        g_flow_act.ok = 1;
    }
    else {
        fail(&g_flow_act, why ? why : "couldn't");
    }
    imoq_ui_action_done(&g_flow_act);
    g_flow = 0;
}

const char* PC_UiBoxDone(int ca, int id); // menu.cpp: a full bag at a box: take the find for ca/id, or leave it (ca < 0)

extern "C" int imoq_mc_card_info(int port, int* free_kb); // port/ps2/libmc.cpp

// menu.act("save") (request 36): the save screen's steps confirmed for the mod (menu.cpp
// RecordMenu asks below), its result when the save is written or fails.
namespace {
int g_save_file = -1, g_save_issued, g_save_frames;
imoq_ui_action g_save_act;
} // namespace

int PC_UiSaveFile()
{
    return g_save_file;
}

int PC_UiSaveIssued()
{
    return g_save_file >= 0 && g_save_issued;
}

void PC_UiSaveIssue()
{
    g_save_issued = 1;
}

int PC_UiSaveConfirm()
{
    int ft = PC_InFixedDtScope() ? 1 : PC_FixedTicks();
    g_save_frames += ft > 0 ? ft : 0;
    if (g_save_frames >= 40) {
        g_save_frames = 0;
        return 1;
    }
    return 0;
}

void PC_UiSaveEnd(int ok, const char* why)
{
    if (g_save_file < 0) {
        return;
    }
    if (ok) {
        g_save_act.ok = 1;
    }
    else {
        fail(&g_save_act, why ? why : "couldn't save");
    }
    imoq_ui_action_done(&g_save_act);
    g_save_file = -1;
    g_save_issued = 0;
}

// The tutorial's menus (75-85: the Personal, Party, gate, skill, target and chat menus as Orca
// walks Kite through them; menu.cpp *MenuT): what the step at hand waits for, as their code checks
// it (request 36.9). 1 a button (0 Personal, 1 chat, 2 action, 3 OK), 2 a row (and page) then OK.
int PC_UiTutorialStep(int* button, int* row, int* page)
{
    int t = ccMenu ? ccMenu->CheckMenuType() : -1;
    int p = ccMenu ? ccMenu->proccess : -1;
    *button = 3;
    *row = 0;
    *page = -1;
    switch (t) {
    case 75: // (Personal: open it, then Party)
    case 80: // (Personal: open it, then Skills)
        if (p == 1) {
            *button = 0;
            return 1;
        }
        if (p == 2) {
            *row = t == 75 ? 6 : 0;
            return 2;
        }
        break;
    case 76: // (Party: Add)
        if (p == 2) {
            return 2;
        }
        break;
    case 77: // (Add: the member, then OK, the first of OK and Cancel: PartyInMenuT goes on unless it's Cancel)
        if (p == 2) {
            return 1;
        }
        if (p == 5) {
            *row = 0;
            return 2;
        }
        break;
    case 78: // (the gate: on, then New Keyword)
        if (p == 2) {
            return 1;
        }
        if (p == 4) {
            *row = 1;
            return 2;
        }
        break;
    case 79: // (New Keyword: its three words, then Warp)
        if (p == 3 || p == 5 || p == 7 || p == 12) {
            return 2;
        }
        break;
    case 81: // (Skills: Repth, on its third page)
        if (p == 2) {
            *page = 2;
            return 2;
        }
        break;
    case 82: // (the target)
        if (p == 2) {
            return 1;
        }
        break;
    case 83: // (the chat menu: open it, then its second order)
        if (p == 1) {
            *button = 1;
            return 1;
        }
        if (p == 20) {
            *page = 0;
            *row = 1;
            return 2;
        }
        break;
    case 84:
    case 85: // (a treasure: the action button)
        if (p == 1) {
            *button = 2;
            return 1;
        }
        break;
    }
    return 0;
}

// menu.open("personal") (mmo-server 5c): the button pressed for the mod, and for a few passes the
// claim let go so the game's own menu opens (gamectrl.cpp).
int g_personal_bypass;
int PC_UiPersonalBypass()
{
    return g_personal_bypass > 0;
}

void PC_UiActions()
{
    if (g_personal_bypass > 0) {
        g_personal_bypass--;
    }
    if (imoq_personal_open_take() && saveData && PC_UiPersonalReady()) {
        g_personal_bypass = 4;
        PC_PadPress(saveData->assignPADpersonal);
    }
    int ids[3];
    if (imoq_gate_preview_take(ids)) { // (game.gate_status: the area three words make)
        imoq_gate_preview p;
        memset(&p, 0, sizeof p);
        memcpy(p.ids, ids, sizeof p.ids);
        p.ok = PC_UiGatePreview(ids[0], ids[1], ids[2], &p.level, &p.element, &p.prot, &p.story, p.enemies) == 0;
        imoq_gate_preview_done(&p);
    }
    // game.gate_find's scan: as many words as fit in about 2 ms a frame, on the gate's first page
    // (a few hundred: each generates the area's code and puts the world manager back).
    if (ccMenu && ccMenu->CheckMenuType() == 28 && game) {
        auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
        while (std::chrono::steady_clock::now() < until && imoq_gate_scan_take(game->server, ids)) {
            imoq_gate_preview p;
            memset(&p, 0, sizeof p);
            memcpy(p.ids, ids, sizeof p.ids);
            p.ok = PC_UiGatePreview(ids[0], ids[1], ids[2], &p.level, &p.element, &p.prot, &p.story, p.enemies) == 0;
            imoq_gate_scan_done(&p);
            if (!p.ok) {
                break;
            }
        }
    }
    PC_UiPartyPoll(); // (a party Add's call: its thread, once done)
    // (kMenuIdle: one menu changing to another, CheckMenuType: not closed)
    if (g_save_file >= 0 && (!ccMenu || (ccMenu->CheckMenuType() != 53 && ccMenu->CheckMenuType() != kMenuIdle))) {
        PC_UiSaveEnd(0, "menu closed");
    }
    if (g_flow) {
        int ft = ccMenu ? ccMenu->CheckMenuType() : -1;
        if (ft != kMenuIdle && (g_flow == 1 ? !(ft == 48 || ft == 49) : ft != (g_flow == 2 ? 50 : 56))) {
            PC_UiTradeCancel();
            PC_UiFlowEnd(0, "menu closed");
        }
    }
    imoq_ui_action a;
    g_pressed = g_pressed && PC_PadPressing();
    static imoq_ui_action key_act; // a key item's use, waiting for its page
    static int key_asked;          // ... passes since the page was asked for
    static bool key_waits;
    while (!g_pressed && (key_waits || imoq_ui_action_take(&a))) {
        if (key_waits) {
            a = key_act;
        }
        else {
            key_asked = 0;
        }
        const int at = ccMenu ? ccMenu->CheckMenuType() : -1;
        key_waits = a.kind == IMOQ_ACT_USE_KEY_ITEM && key_items_opening();
        if (a.kind == IMOQ_ACT_USE_KEY_ITEM && at >= kMenuPersonalTown && at <= kMenuPersonalDungeon) {
            // From the Personal menu's first page: its Key Items chosen first, as the player would.
            const int row = PC_UiOptionRow(at, 2);
            if (!key_asked && saveData && row >= 0) {
                PC_MenuListOf(at)->select = (short)row;
                press(saveData->assignPADok);
            }
            key_waits = row >= 0 && ++key_asked < 60; // (60: it never opened)
        }
        if (key_waits) {
            key_act = a;
            break;
        }
        a.ok = 0;
        a.reason[0] = 0;
        int t = ccMenu ? ccMenu->CheckMenuType() : -1;
        if (a.kind == IMOQ_ACT_OPEN_AURA) {
            if (t >= kMenuPersonalTown && t <= kMenuPersonalDungeon) {
                ccMenu->ChangeMenu(kMenuAura);
                a.ok = 1;
            }
            else if (PC_UiPersonalReady() && ccMenu->openReqNum < 0) {
                ccMenu->openReqNum = kMenuAura;
                a.ok = 1;
            }
            else {
                fail(&a, "not now");
            }
            imoq_ui_action_done(&a);
            return;
        }
        bool shop = a.kind == IMOQ_ACT_BUY || a.kind == IMOQ_ACT_SELL;
        // A locked item (menu.protect) doesn't go, whichever mod asks (the game's menus refuse it too).
        bool parts = a.kind == IMOQ_ACT_SELL || a.kind == IMOQ_ACT_DISCARD || a.kind == IMOQ_ACT_BOX_TAKE || a.kind == IMOQ_ACT_PRESENT;
        bool locked = parts && imoq_item_protected(a.category, a.id);
        for (int j = 0; a.kind == IMOQ_ACT_TRADE && j < 3; j++) {
            locked = locked || (a.words[j] >= 0 && imoq_item_protected(a.words[j] >> 16, a.words[j] & 0xFFFF));
        }
        if (locked) {
            fail(&a, "locked");
            imoq_ui_action_done(&a);
            continue;
        }
        bool gate = a.kind == IMOQ_ACT_GATE || a.kind == IMOQ_ACT_GATE_TOWN;
        if (a.kind == IMOQ_ACT_GATE_OUT || a.kind == IMOQ_ACT_LOG_OUT) {
            // Gate Out and Log Out (request 34), from the Personal menu or with none open when it
            // could open: the result goes first, as the scene ends with them.
            int log_out = a.kind == IMOQ_ACT_LOG_OUT;
            const char* why = !(personal_open(t) || PC_UiPersonalReady()) ? "not now" : PC_UiGateOutCheck(log_out);
            if (why) {
                fail(&a, why);
                imoq_ui_action_done(&a);
                continue;
            }
            a.ok = 1;
            imoq_ui_action_done(&a);
            PC_UiGateOutGo(log_out);
            return; // (the scene is going: the rest wait for the next)
        }
        if (a.kind == IMOQ_ACT_PARTY_ADD || a.kind == IMOQ_ACT_PARTY_REMOVE || a.kind == IMOQ_ACT_PARTY_DISBAND) {
            // The Party menu's pages, confirmed (the mod asked its own questions): from the Personal
            // menu, or with none open when it could open (town only: the Party menu's own rule).
            const char* why = 0;
            if (!(personal_open(t) || PC_UiPersonalReady())) {
                why = "not now";
            }
            else if (a.kind == IMOQ_ACT_PARTY_ADD) {
                why = PC_UiPartyAdd(a.id);
            }
            else if (a.kind == IMOQ_ACT_PARTY_REMOVE) {
                int slot = -1;
                for (int i = 1; i < 3; i++) {
                    if (ccPartyManager.memberChar[i] && imoq_ui_key(ccPartyManager.memberChar[i]) == a.target) {
                        slot = i;
                    }
                }
                why = PC_UiPartyRemove(slot);
            }
            else {
                why = PC_UiPartyDisband();
            }
            if (why) {
                fail(&a, why);
            }
            else {
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_SAVE_CARD) {
            // The save screen's card (request 41): its cursor there and OK, as the player's.
            int kb;
            if (t != 53 || ccMenu->proccess != 2) {
                fail(&a, t == 53 ? "not now" : "menu not open");
            }
            else if (a.id < 0 || a.id > 1) {
                fail(&a, "no such slot");
            }
            else if (!imoq_mc_card_info(a.id, &kb)) {
                fail(&a, "no card");
            }
            else {
                PC_MenuListOf(53)->index = (short)a.id;
                press(saveData->assignPADok);
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_SAVE) {
            // The save screen's file list, confirmed (its steps run on the save screen: RecordMenu).
            // (from the file list, or the card's choice before it: the card already chosen is kept)
            if (t != 53 || !saveSys || !(ccMenu->proccess == 2 || (ccMenu->proccess == 5 && saveSys->result == 0x19))) {
                fail(&a, t == 53 ? "not now" : "menu not open");
                imoq_ui_action_done(&a);
            }
            else if (g_save_file >= 0) {
                fail(&a, "busy");
                imoq_ui_action_done(&a);
            }
            else if (a.id < 0 || a.id >= 12) {
                fail(&a, "no such file");
                imoq_ui_action_done(&a);
            }
            else {
                g_save_act = a;
                g_save_file = a.id;
                g_save_issued = 0;
                g_save_frames = 0;
            }
            continue;
        }
        if (a.kind == IMOQ_ACT_TRADE || a.kind == IMOQ_ACT_PRESENT || a.kind == IMOQ_ACT_FEED) {
            const char* why = g_flow ? "busy"
                : a.kind == IMOQ_ACT_TRADE   ? PC_UiTradeStart((a.category << 16) | (a.id & 0xFFFF), a.words, a.counts)
                : a.kind == IMOQ_ACT_PRESENT ? PC_UiPresentStart((a.category << 16) | (a.id & 0xFFFF), a.count)
                                             : PC_UiFeedStart(a.id, a.count);
            if (why) {
                fail(&a, why);
                imoq_ui_action_done(&a);
            }
            else {
                g_flow = a.kind == IMOQ_ACT_TRADE ? 1 : a.kind == IMOQ_ACT_PRESENT ? 2 : 3;
                g_flow_act = a;
            }
            continue;
        }
        if (a.kind == IMOQ_ACT_BOX_TAKE || a.kind == IMOQ_ACT_BOX_LEAVE) {
            // A full bag at a box (request 36): as the game's question and list end (menu.cpp).
            const char* why = PC_UiBoxDone(a.kind == IMOQ_ACT_BOX_TAKE ? a.category : -1, a.id);
            if (why) {
                fail(&a, why);
            }
            else {
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_DEPOSIT || a.kind == IMOQ_ACT_WITHDRAW) {
            // Storage (request 36): as its Deposit and Withdraw pages do once the count is confirmed
            // (menu.cpp ItemDrawMenu, ItemDepositMenu), with their limits.
            const char* why = !saveData || !(t == 26 || t == 54 || t == 55) ? "menu not open" : storage_move(a.kind == IMOQ_ACT_DEPOSIT, a.category, a.id, a.count);
            if (why) {
                fail(&a, why);
            }
            else {
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_USE_KEY_ITEM || a.kind == IMOQ_ACT_OPTION) {
            const char* why = !saveData || !game ? "not now"
                : a.kind == IMOQ_ACT_USE_KEY_ITEM ? key_item_choose(a.id)
                : !(t >= 12 && t <= 20) && t != -1 ? "menu not open" // (the Options menu, or none open: request 36)
                                                  : option_set(a.id, a.count);
            if (why) {
                fail(&a, why);
            }
            else {
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_TUTORIAL) {
            // The tutorial's step, as the press it waits for (the row and page set first).
            int button, row, page;
            int step = saveData ? PC_UiTutorialStep(&button, &row, &page) : 0;
            if (!step) {
                fail(&a, "not now");
            }
            else {
                if (step == 2) {
                    ccMenuList* ml = PC_MenuListOf(t);
                    if (page >= 0) {
                        ml->page = (short)page;
                    }
                    ml->select = (short)row;
                }
                int mask = button == 0 ? saveData->assignPADpersonal : button == 1 ? saveData->assignPADchat : button == 2 ? saveData->assignPADaction : saveData->assignPADok;
                press(step == 2 ? saveData->assignPADok : mask);
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_PAGE) {
            // menu.page: a tabbed list's tab, as L1/R1 turn it (menu.cpp Select: the page, the
            // help's fade again); its menu works out its rows for it (request 36.6).
            ccMenuList* ml = t >= 0 && t < kMenuIdle ? PC_MenuListOf(t) : 0;
            if (!ml || ml->disp != 9) {
                fail(&a, "menu not open");
            }
            else if (a.id < 0 || a.id >= ml->pageNum) {
                fail(&a, "no such page");
            }
            else {
                if (ml->page != a.id) {
                    ml->page = (short)a.id;
                    ml->select = 0;
                    ml->dy = 0;
                    ccMenu->kanjiAlpha = -24;
                    ccSeOn(17);
                }
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (a.kind == IMOQ_ACT_CHOOSE || a.kind == IMOQ_ACT_BACK) {
            // menu.choose / menu.back: the field menu's cursor and the pad's OK or Cancel, so the
            // menu goes on as the player's press makes it (its own checks, its next screen).
            int row = a.kind == IMOQ_ACT_CHOOSE && t >= 0 && t < kMenuIdle ? PC_UiOptionRow(t, a.id) : -1;
            int page = -1;
            if (a.kind == IMOQ_ACT_CHOOSE && PC_UiWholeRow(t, a.id, &page, &row)) {
                // A list of several pages shown as one (Kite's skill lists, the chat lesson: requests
                // 46, 48, 49): the row's page turned to first, as L1/R1 would, then the row.
            }
            if (!saveData || !ccMenu || t < 0 || t >= kMenuIdle) {
                fail(&a, "menu not open");
            }
            else if (a.kind == IMOQ_ACT_CHOOSE && row < 0) {
                fail(&a, "can't choose that");
            }
            else {
                if (a.kind == IMOQ_ACT_CHOOSE) {
                    ccMenuList* ml = PC_MenuListOf(t);
                    if (page >= 0 && ml->page != page) {
                        ml->page = (short)page;
                        ml->dy = 0;
                        ccMenu->kanjiAlpha = -24;
                    }
                    ml->select = (short)row;
                }
                press(a.kind == IMOQ_ACT_CHOOSE ? saveData->assignPADok : saveData->assignPADcancel);
                a.ok = 1;
            }
            imoq_ui_action_done(&a);
            continue;
        }
        if (!plw.pw || plw.pw != pcLivePlayer || !plw.pw->base || !saveData || !game) { // (Kite exists: player.h)
            fail(&a, "not now");
        }
        else if (gate ? !gate_open(t) : shop ? !shop_open(t) : !(personal_open(t) || PC_UiPersonalReady())) {
            fail(&a, gate || shop ? "menu not open" : "not now"); // (it closed since the click; the Personal actions: the menu couldn't open now)
        }
        else {
            bool no_menu = !gate && !shop && !personal_open(t); // (request 27: run without the menu)
            g_ui_acting = 1;
            g_ui_using_item = a.kind == IMOQ_ACT_USE_ITEM;
            g_ui_act_frames = 0;
            switch (a.kind) {
            case IMOQ_ACT_USE_ITEM:
                use_item(&a);
                break;
            case IMOQ_ACT_USE_SKILL:
                use_skill(&a);
                break;
            case IMOQ_ACT_EQUIP:
                equip(&a);
                break;
            case IMOQ_ACT_DISCARD:
                discard(&a);
                break;
            case IMOQ_ACT_BUY:
                buy(&a);
                break;
            case IMOQ_ACT_SELL:
                sell(&a);
                break;
            case IMOQ_ACT_GATE:
            case IMOQ_ACT_GATE_TOWN:
                if (const char* why = a.kind == IMOQ_ACT_GATE ? PC_UiGateWarp(a.words[0], a.words[1], a.words[2]) : PC_UiGateTown(a.id)) {
                    fail(&a, why);
                }
                else {
                    a.ok = 1;
                }
                break;
            default:
                fail(&a, "no such action");
                break;
            }
            g_ui_acting = 0;
            if (no_menu && ccMenu->CheckMenuType() == -1) {
                // What the menu's closing would have undone (issue #2, request 27): a use that
                // froze the field for its notice (the Fortune Wire: ccSleepAllThread, StillOn, the
                // dimmed background) is let go as CloseMenu lets it go, and Kite is free to move
                // again (ccUseItemRequest pauses him; gamectrl.cpp frees him when a menu it saw
                // open closes, and none was).
                if (ccMenu->still || ccMenu->bgStatus == 1 || ccMenu->bgStatus == 2) { // (2: dimmed all the way, a book's notice)
                    ccMenu->CloseMenu();
                }
                if (plw.pw) {
                    plw.pw->pauseSW = 0;
                }
            }
            if (g_ui_using_item) {
                g_ui_using_item = false;
                g_ui_used_tick = (unsigned)PC_FixedTickCount();
            }
        }
        if (!a.ok && a.seq == 0 && a.kind == IMOQ_ACT_USE_ITEM && a.reason[0]) {
            imoq_actions_say(a.reason, IMOQ_NOTICE_ACTION); // input.use_item has no pending menu action.
        }
        imoq_ui_action_done(&a);
    }
}
