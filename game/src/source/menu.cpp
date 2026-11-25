#include "source/voltables.h"
#include <vector>
#include "source/testhook.h"
#include "source/menu.h"
#include "source/debugmode.h"
extern "C" const unsigned char menuSlashStr[8];
extern const char anmXdhfram1[];
#include "source/dtmenu.h"
#include "source/menuwin.h"
#include "source/message.h"

#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "string.h"

#include "source/effect.h"
#include "source/evmng.h"
#include "pc_hud.h"
// waitCount delays count ticks; returns the count before this tick's step.
static inline int PC_MenuWait(short& wc)
{
    int cur = wc;
    if (PC_IsFixedTick()) {
        wc++;
    }
    return cur;
}
#include "source/itemlist.h"
#include "source/itemtbl.h"
#include "source/shoplist.h"
#include "source/skill.h"
#include "source/trapitemlist.h"
#include "source/useitem.h"
#include "source/boss.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/filelib.h"
#include "source/gamectrl.h"
#include "source/gimmick.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/personal.h"
#include "source/pgbreed.h"
#include "source/pgrace.h"
#include "source/sdmng.h"
#include "source/skillparam.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/spcchar.h"
#include "source/stream.h"
#include "source/condition_icon.h"
#include "source/uprollstr.h"
#include "source/world_man.h"
#include "source/spc.h"
#include "source/merchan.h"
#include "source/evmsg.h"
#include "source/fetbl.h"
#include "source/menumsg.h"
#include "source/msgtbl.h"
#include "source/strdemo.h"
#include "source/strmsg.h"
#include "source/book.h"
#include "source/desktop_flags.h"
#include "pc_input.h"
void PC_HudBegin(int part); // port/game/hud_scale.cpp
int PC_NetNpcBlocked(int id); // port/game/net_party.cpp: a cast member online play keeps out of the party
void PC_HudEnd();

#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include <iterator>
#include "imoq/text.h"
#include "source/constants.h"

namespace {

struct MenuCameraScratch {
    sceVu0FVECTOR pos;
    sceVu0FVECTOR view;
    sceVu0FVECTOR dirc;
    sceVu0FMATRIX m;
};

} // namespace

class ccStrParty {
public:
    /* 0x00 */ ccClump* cmp[3];
    /* 0x0C */ ccAnm* anm[3];
}; /* size 0x18 */

// Gate hacking: four virus core counts set against the area's protect
class ccHackMenu {
public:
    /* 0x00 */ int crystal;
    /* 0x04 */ int frame;
    /* 0x08 */ int complete;
    /* 0x0C */ int fontStatus;
    /* 0x10 */ int fontAlpha;
    /* 0x14 */ int select;
    /* 0x18 */ int selectCnt;
    /* 0x1C */ int selectOld;
    /* 0x20 */ int setNum[4];
    /* 0x30 */ sceVu0FMATRIX mat;
    /* 0x70 */ ccStream* ccs;
    /* 0x74 */ ccLayer* layer;
    /* 0x78 */ ccLayer* maskLayer;
    /* 0x7C */ ccAnm* camAnm;
    /* 0x80 */ ccAnm* backAnm;
    /* 0x84 */ ccAnm* crystalAnm;
    /* 0x88 */ ccAnm* frameAnm;
    /* 0x8C */ ccAnm* compAnm;
    /* 0x90 */ ccSprite* hackMask;

    ccHackMenu(ccStream* c);
    ~ccHackMenu()
    {
        delete hackMask;
        delete compAnm;
        delete frameAnm;
        delete crystalAnm;
        delete backAnm;
        delete camAnm;
        delete maskLayer;
        delete layer;
    }

    void SetView(ccLayer* l)
    {
        ccAnm* a;
        ccCam* c;

        ccLayer::active = l;
        a = camAnm;
        c = a->cam;
        l->view->SetView(*c, 0);
    }

    void Draw();
    int Select();
}; /* size 0xA0 */

// The port's local co-op (port/game/coop.cpp): player 2's own copy of the party member menu.
int PC_CoopMenuActive();
int PC_CoopMemberIndex();
void PC_CoopSetMember(ccChar* cp);
ccChar* PC_CoopItemUser(ccChar* kite);
void PC_CoopOrder(ccChar* target, int skill);
// The port's character creation (port/game/body.cpp): Kite's idle animation on another body.
ccAnmChunk* PC_IdleAnimChunk(ccStream* ccs, int spcID, const char* name); // port/game/body.cpp
int PC_BodyActive();
static void ccThEquipMenu(ccTscb* tscb);
static void ccThPartyAdd(ccTscb* tsm);
static void ccEquipChangeMenuSub(int spcNum, ccCondition* con, ccCharParamElement* real, short* sklist, int ca, int sid);
static void ccThStrParty(ccTscb* tscb);
static void ccThGtHackMenu(ccTscb* tsm);
static const char* const* ccCheckMenuFaceName(int n);
static const char* const* ccCheckMenuFaceNameParty(int num);
static void ccThStrPartyDelete(void* t);
// Static: the main image has a function of the same name
static void ccThControllerMenu(ccTscb* tsm);

// scePadGetState's result; 0 is a disconnected pad
static inline int PadConnected(ccPad* pad)
{
    int ret = pad->status == 0 ? 0 : 1;
    return ret;
}

static inline int SelectedEntry(ccMenuList* l)
{
    return l->data[l->select];
}

static inline int CancelPush()
{
    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        ccSeOn(19);
        return saveData->assignPADcancel;
    }

    return 0;
}

static inline int OkPush()
{
    if (ccSys->pad[0].push & saveData->assignPADok) {
        ccSeOn(18);
        return saveData->assignPADok;
    }

    return 0;
}

static inline void SaveScreenOffset(ccSaveData* s, int x, int y)
{
    s->screenX = x;
    s->screenY = y;
}

// Restarts the help text fade-in
static inline void SetKanjiAlpha(ccMessage* m, int a)
{
    m->kanjiAlpha = a;
}

static inline int OkCancelPush()
{
    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        ccSeOn(19);
        return saveData->assignPADcancel;
    }

    if (ccSys->pad[0].push & saveData->assignPADok) {
        ccSeOn(18);
        return saveData->assignPADok;
    }

    return 0;
}

static inline void SetKanji(ccKanji* k, const char* str)
{
    k->Extract(str);
}

static inline int CharBaseType(ccChar* c)
{
    int t = c->base->type;
    return t;
}

static inline int Low16(int v)
{
    int r = v & 0xFFFF;
    return r;
}

static inline int CharBaseIdNoCSE(ccChar* c)
{
    return c->base->id;
}

static inline const char* CharBaseName(ccChar* c)
{
    const char* n = c->base->name;
    return n;
}

static inline ccEvMsgData* EvMsgAt(ccEvMsgData* em, int idx)
{
    ccEvMsgData* m = &em[idx];
    return m;
}

static inline void OpenTalk(ccEvMsgData* m, const char* name)
{
    ccMsg->Open(m, name, -1, -1);
}

static inline void OpenTalk(ccMsgData* m, const char* name)
{
    ccMsg->Open(m, name, -1, -1);
}

static inline void ChangeTalk(ccMsgData* m, const char* name)
{
    ccMsg->Change(m, name, -1, -1);
}

static inline void DispTalk(ccMsgData* m, const char* name)
{
    ccMsg->DispMsg(m, name);
}

static inline void OpenEvMsg(ccEvMsgData* m, const char* name, int grp, int msgnum)
{
    ccMsg->Open(m, name, grp, msgnum);
}

static inline void ChangeEvMsg(ccEvMsgData* m, const char* name, int grp, int msgnum)
{
    ccMsg->Change(m, name, grp, msgnum);
}

static inline void OpenInfo1(const char* m0)
{
    ccMsg->OpenInfo(m0, 0, 0, 0, -1, -1);
}

static inline void OpenInfo2(const char* m0, const char* m1)
{
    ccMsg->OpenInfo(m0, m1, 0, 0, -1, -1);
}

static inline void OpenInfo3(const char* m0, const char* m1, const char* m2, int grp, int msgnum)
{
    ccMsg->OpenInfo(m0, m1, m2, 0, grp, msgnum);
}

static inline void ChangeInfo3(const char* m0, const char* m1, const char* m2)
{
    ccMsg->ChangeInfo(m0, m1, m2, 0, -1, -1);
}

static inline void DispInfo2(const char* m0, const char* m1)
{
    ccMsg->DispInfo(m0, m1, 0, 0);
}

static inline void ChangeInfo3(const char* m0, const char* m1, char* m2, int grp, int msgnum)
{
    ccMsg->ChangeInfo(m0, m1, m2, 0, grp, msgnum);
}

static inline void ChangeInfo2(const char* m0, const char* m1)
{
    ccMsg->ChangeInfo(m0, m1, 0, 0, -1, -1);
}

// Status/buff durations (frames) and condition icon size; face panel row computed at startup.
static constexpr short poisonTime = 5400;
static constexpr short paralysisTime = 450;
static constexpr short charmTime = 300;
static constexpr short confusionTime = 300;
static constexpr short curseTime = 5400;
static constexpr short sleepTime = 450;
static constexpr short speedTime = 900;
static constexpr short buffTime = 900;
static constexpr int conIconWidth = 32;
static constexpr int conIconHeight = 32;
static constexpr int facePanelY = 352 - conIconHeight;

static short defPersonalTownMenu[11] = { 7, 9, 8, 4, 5, 6, 7, 8, 63, 9, 11 };
static short defPersonalFieldMenu[11] = { 7, 9, 8, 4, 5, 6, 7, 8, 63, 87, 10 };
static short defPersonalDungeonMenu[10] = { 7, 9, 7, 4, 5, 6, 7, 8, 63, 87 };
static short defOptionMenu[11] = { 7, 9, 8, 13, 14, 15, 16, 18, 19, 20, 17 };
static short defPartyMenu[7] = { 7, 9, 4, 68, 69, 70, 48 }; // and Trade, with another player (PartyMenu)
static short defSkillMenu[11] = { 4, 16, 8, -1, -1, -1, -1, -1, -1, -1, -1 };
static short defItemMenu[11] = { 4, 16, 8, -1, -1, -1, -1, -1, -1, -1, -1 };
static short defSellMenu[11] = { 4, 18, 8, -1, -1, -1, -1, -1, -1, -1, -1 };
static short defContMenu[7] = { 4, 6, 4, -1, -1, -1, -1 };
static short defSpcMenu[6] = { 6, 9, 3, 47, 48, 50 };
static short defPcMenu[5] = { 6, 9, 2, 47, 48 };
static short defVenderMenu[6] = { 6, 9, 3, 47, 52, 51 };
static short defRecorderMenu[5] = { 6, 9, 2, 47, 53 };
static short defFairyshopMenu[6] = { 6, 9, 3, 47, 54, 55 };
static short defBreederMenu[7] = { 6, 9, 4, 47, -1, -1, -1 };
static short defGateMenu[8] = { 6, 9, 5, 57, 58, 59, 60, 61 };

static short defNorainuMenu[4] = { 6, 9, 1, 47 };
static short defOtonainuMenu[5] = { 6, 9, 2, 47, 48 };
static short defInuMenu[5] = { 6, 9, 2, 47, 56 };
// Unused
static short defTargetMenu[3] = { 4, 9, 0 };
static short defDialogMenu[5] = { 11, 6, 2, -1, -1 };
static short defNothingMenu[3] = { 4, 0, 0 };
static short defPersonalMenuT[11] = { 7, 9, 8, 4, 5, 6, 7, 8, 63, 76, 11 };
static short defPartyMenuT[6] = { 7, 9, 3, 77, 69, 70 };
static short defGateMenuT[8] = { 6, 9, 5, 57, 79, 59, 60, 61 };
static short defPersonalMenuTS[11] = { 7, 9, 8, 81, 5, 6, 7, 8, 63, 87, 10 };
static short defSkillMenuT[11] = { 4, 16, 8, -1, -1, -1, -1, -1, -1, -1, -1 };
static short defTalkListMenu[5] = { 6, 9, 2, 47, 91 };
// Per menu: list name, window title, layout data
static ccMenuElement menuElementData[] = {
    { 0, "PERSONAL", defPersonalTownMenu },
    { 0, "PERSONAL", defPersonalFieldMenu },
    { 0, "PERSONAL", defPersonalDungeonMenu },
    { "Chat", "CHAT", defTargetMenu },
    { "Skills", 0, defSkillMenu },
    { "Items", 0, defItemMenu },
    { "Key Items", 0, defItemMenu },
    { "Discard Item", 0, defItemMenu },
    { "Status", 0, defNothingMenu },
    { "Party", "PARTY", defPartyMenu },
    { "Gate Out", 0, defDialogMenu },
    { "Log Out", 0, defDialogMenu },
    { 0, "OPTION", defOptionMenu },
    { "Controller", "CONTROLLER", defContMenu },
    { "Vibrate", 0, defNothingMenu },
    { "Adjust Screen", 0, defNothingMenu },
    { "Sound", "SOUND", defNothingMenu },
    { "Title Screen", 0, defDialogMenu },
    { "Data Drain", 0, defNothingMenu },
    { "Voiceover", 0, defNothingMenu },
    { "Movie Text", 0, defNothingMenu },
    { 0, 0, defSpcMenu },
    { 0, 0, defPcMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defVenderMenu },
    { 0, 0, defRecorderMenu },
    { 0, 0, defFairyshopMenu },
    { 0, 0, defBreederMenu },
    { 0, 0, defGateMenu },
    { 0, 0, defDialogMenu },
    { 0, 0, defItemMenu },
    { 0, 0, defItemMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defDialogMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defDialogMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNorainuMenu },
    { 0, 0, defOtonainuMenu },
    { 0, 0, defInuMenu },
    { "Talk", 0, defNothingMenu },
    { "Trade", 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { "Gift", 0, defItemMenu },
    { "Sell", 0, defSellMenu },
    { "Buy", 0, defNothingMenu },
    { "Save", 0, defNothingMenu },
    { "Store Items", 0, defItemMenu },
    { "Withdraw Items", 0, defItemMenu },
    { "Give Food", "FOODS", defNothingMenu },
    { "Random", 0, defNothingMenu },
    { "New Keyword", 0, defNothingMenu },
    { "Word List", 0, defNothingMenu },
    { "Warp History", 0, defNothingMenu },
    { "Other Servers", "SERVER", defTargetMenu },
    { 0, 0, defNothingMenu },
    { "Equipment", 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defTargetMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { "Add", "PARTY", defTargetMenu },
    { "Remove", "PARTY", defTargetMenu },
    { "Disband", "PARTY", defDialogMenu },
    { 0, "CHAT", defTargetMenu },
    { 0, "CHAT", defSkillMenu },
    { 0, "CHAT", defTargetMenu },
    { 0, 0, defNothingMenu },
    { 0, "PERSONAL", defPersonalMenuT },
    { "Party", "PARTY", defPartyMenuT },
    { "Add", "PARTY", defTargetMenu },
    { 0, 0, defGateMenuT },
    { "New Keyword", 0, defNothingMenu },
    { 0, "PERSONAL", defPersonalMenuTS },
    { "Skills", 0, defSkillMenuT },
    { 0, 0, defTargetMenu },
    { "Chat", "CHAT", defTargetMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { "Area Information", 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { 0, 0, defTalkListMenu },
    { "Item List", 0, defNothingMenu },
    { 0, 0, defNothingMenu },
};
// Side-effect ids per erosion band (erosion / 25); picked at random
static int dataDrainErosionTbl[5][16] = {
    { 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 23 },           { 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 21, 22, 24 },
    { 0, 7, 8, 9, 10, 11, 12, 14, 15, 16, 15, 20, 19, 21, 22, 25 },    { 0, 8, 12, 15, 19, 14, 15, 16, 17, 18, 19, 20, 21, 22, 26, 28 },
    { 0, 14, 15, 16, 17, 18, 19, 20, 21, 22, 27, 27, 28, 28, 29, 30 },
};
// Gauge colours per erosion band (erosion / 17): two pulsing RGB pairs
static int virusCol[6][4][3] = {
    { { 0, 192, 255 }, { 0, 128, 255 }, { 0, 160, 255 }, { 0, 160, 255 } }, { { 0, 255, 32 }, { 0, 255, 128 }, { 0, 255, 64 }, { 0, 255, 96 } },
    { { 96, 255, 0 }, { 0, 255, 64 }, { 32, 255, 32 }, { 32, 255, 32 } },   { { 255, 64, 0 }, { 96, 255, 0 }, { 160, 128, 0 }, { 128, 160, 0 } },
    { { 255, 32, 0 }, { 255, 192, 0 }, { 255, 128, 0 }, { 255, 160, 0 } },  { { 255, 0, 0 }, { 255, 64, 0 }, { 255, 0, 0 }, { 255, 32, 0 } },
};

static ccFileList flGtHackMenu = { 5, "XDHHACK.CCS" };
static ccFileList flContMenu = { 5, "XCONTROL.CCS" };

ccMenuCtrl* ccMenu;

static ccMenuList menuList[std::size(menuElementData)];
extern "C" int imoq_menu_close_take(void); // port/ps2/ui_state.cpp
// port/game/ui_state.cpp (UI mods' game.shop): the open shop's items as BuyMenu lists them (the
// merchant's kind, in the vendor menu's index, and the server), and the kind; how many (0-24).
int* PC_ShopList(); // port/game/net_presence.cpp
int PC_ShopItems(int* out, int* kind)
{
    int* il;
    if (int* script = PC_ShopList()) { // (a server's script NPC's shop, as BuyMenu takes it)
        *kind = 0;
        int n = 0;
        for (; n < 24 && script[n] != -1; n++) {
            out[n] = script[n];
        }
        return n;
    }
    if (menuList[24].index & 0x100) {
        il = equipShopItemListVol()[game->server];
        *kind = 1;
    }
    else if (menuList[24].index & 0x800) {
        il = magicShopItemListVol()[game->server];
        *kind = 2;
    }
    else {
        il = itemShopItemListVol()[game->server];
        *kind = 0;
    }
    int n = 0;
    for (; il && n < 24 && il[n] != -1; n++) {
        out[n] = il[n];
    }
    return n;
}
// port/game/ui_actions.cpp (UI mods' menu.act "equip"): the equipment menu's change on the
// character (its model's new part), waited for as AddSpcItem waits for it.
void PC_UiEquipShow(int ca, int ln, int id)
{
    ccTscb* t = ccStartThread(ccThEquipMenu, 0x22, 0x800);
    if (!t) {
        return;
    }
    t->SetParam(0, 1);
    t->SetParam(1, ca);
    t->SetParam(2, ln);
    t->SetParam(3, id);
    while (t->param[0]) {
        ccMenu->Disp();
        ccBreathThread(1);
    }
    ccDeleteThread(t);
}
void PC_UiActions(); // port/game/ui_actions.cpp: UI mods' menu.act, run here
void PC_AutosavePoll(); // port/game/autosave.cpp: autosave on leaving or entering a town (issue #7)
void PC_UiPickup(int code, int source, int quick); // port/game/ui_state.cpp: UI mods' on("pickup"); quick: no box shown (a toast instead)

// What a pickup came from, by the menu that opened GetItemMenu (1 a field's, 2 a chest, 3 an
// object or an idol, 0 anything else: ui_state.h's IMOQ_PICKUP_*).
int PC_PickupSource(int prev)
{
    switch (prev) {
    case 43:
        return 1; // (the food: Grunty's, on the field)
    case 32:
    case 33:
    case 84:
    case 85:
        return 2; // (a treasure box, a Risky Treasure, the tutorial's)
    case 34:
    case 35:
    case 38:
        return 3; // (a broken object, an item idol)
    }
    return 0;
}

extern "C" int imoq_quick_pickup(void);
ccChar* PC_SortRoot();

// Fall back to the normal pickup menu if the item doesn't fit.
static int PcQuickTake(int code, int source)
{
    if (!imoq_quick_pickup() || code < 0) {
        return 0;
    }
    int ca = code >> 16, id = code & 0xFFFF;
    if (ca == 15) {
        if (saveData->GetImpItemList()[id] >= 99) {
            return 0;
        }
    }
    else {
        int num = saveData->GetItemNum(0, ca, id);
        if (num >= 99 || (num <= 0 && saveData->GetItemSlot(0) < 0)) {
            return 0;
        }
    }
    saveData->AddItem(0, ca, id, 1);
    ccSeOn(74);
    PC_UiPickup(code, source, 1);
    return 1;
}

// The still screen a quick pickup skipped, for the box after all (the item didn't fit).
static void PcQuickStill(ccMenuCtrl* m)
{
    if (imoq_quick_pickup() && !m->still) {
        m->bgStatus = 1;
        m->mode = 0;
        ccSleepAllThread();
        m->StillOn();
    }
}
// port/game/ui_state.cpp (UI mods' menu.current): the menu menu t came from, or -1.
int PC_MenuParent(int t)
{
    return t >= 0 && t < kMenuCount ? menuList[t].prev : -1;
}
// port/game/ui_state.cpp, ui_actions.cpp (menu.options, menu.choose): menu t's list, or null.
ccMenuList* PC_MenuListOf(int t)
{
    return t >= 0 && t < kMenuCount ? &menuList[t] : 0;
}
// port/game/ui_state.cpp, ui_actions.cpp (menu.options and menu.choose for Kite's skill lists: the
// Personal menu's Skills, 4, and the tutorial's, 81; requests 46, 48): his skills on all five pages
// (by type: attack, magic, recovery, strengthen, weaken), in the game's order, each with its page
// and its row on it (their cursor and scroll left alone); their count.
int PC_MenuSkillRows(short* ids, signed char* pages, signed char* rows, int max)
{
    if (!ccMenu || !saveData) {
        return 0;
    }
    int n = 0;
    for (int page = 0; page < 5; page++) {
        short sl[20];
        ccMenu->SetSkillList(0, page, sl, 0);
        for (int i = 0; i < 20 && sl[i] >= 0 && n < max; i++) {
            ids[n] = sl[i];
            pages[n] = (signed char)page;
            rows[n] = (signed char)i;
            n++;
        }
    }
    return n;
}
// One list per menu screen; add a screen by appending to menuElementData.
static_assert(std::size(menuElementData) == kMenuCount);

inline void ccMenuCtrl::BackMenu()
{
    menuNext = menuList[menu].prev;
    menuStatus = 3;
    proccess = 0;
    waitCount = 0;
    menuWindow->InitCursol(1);
    menuWindowPr->InitCursol(1);
}

static inline void AddDrainCount(ccSaveData* s)
{
    s->drainCount++;
    if (s->drainCount > 10000) {
        s->drainCount = 10000;
    }
}

static inline void AddSymbolCount(ccSaveData* s)
{
    s->symbolCount++;
    if (s->symbolCount > 10000) {
        s->symbolCount = 10000;
    }
}

static inline void AddItemBoxCount(ccSaveData* s)
{
    s->itemBoxCount++;
    if (s->itemBoxCount > 10000) {
        s->itemBoxCount = 10000;
    }
}

static inline void AddItemIdolCount(ccSaveData* s)
{
    s->itemIdolCount++;
    if (s->itemIdolCount > 10000) {
        s->itemIdolCount = 10000;
    }
}

// Food ids start at 26
static inline void AddFoodCount(ccSaveData* s, int id)
{
    int n;

    n = id - 26;
    s->pucciFoodCount[n]++;
    if (s->pucciFoodCount[n] > 10000) {
        s->pucciFoodCount[n] = 10000;
    }
}

static inline int CheckWord(ccSaveData* s, int id)
{
    if (s == saveData) {
        return ccKeywordKnown(id);
    }
    return id >= 0 && id < imoq::kKeywordCount && (s->wordList[id / 32] & (1 << (id % 32)));
}

// Whether area code's protect is broken
static inline int CheckProtect(ccSaveData* s, int code)
{
    return s->protectArea[code / 32] & (1 << (code % 32));
}

static inline void AddFountainCount(ccSaveData* s, int n)
{
    s->fountainCount[n]++;
    if (s->fountainCount[n] > 10000) {
        s->fountainCount[n] = 10000;
    }
}

void PC_PartyGateOut(int w0, int w1, int w2);
void PC_GateRefused(int w0, int w1, int w2);
void PC_PartyGateTown(int town);
static inline void AddAreaCount(ccSaveData* s)
{
    s->areaCount++;
    if (s->areaCount > 10000) {
        s->areaCount = 10000;
    }
}

static inline void AddItemObjCount(ccSaveData* s)
{
    s->itemObjCount++;
    if (s->itemObjCount > 10000) {
        s->itemObjCount = 10000;
    }
}

// Other players in the game's party menus (port/game/net_party.cpp).
int PC_NetInviteCount();
int PC_NetInviteId(int k);
void PC_NetInvite(int id);
int PC_NetInviteResult(int id);
void PC_NetInviteText(int id, int result, char* str);
int PC_InviteQuestion(char* str);
int* PC_ShopList(); // port/game/net_presence.cpp: a server's script NPC's shop's stock, while open
void PC_InviteAnswer(int choice, char* str); // the row chosen, from 1 (0: backed out)
int PC_InviteRows(char* rows); // ... the question's rows if not yes and no (how many)
void PC_NetOcarinaUsed(); // port/game/net_presence.cpp: a member's Sprite Ocarina takes the party
void PC_InviteOutcome(char* str);
int PC_NetRemovableCount();
void PC_NetRemovableName(int k, char* str);
void PC_NetRemove(int k, char* str);
int PC_NetInParty();
extern "C" int imoq_party_leading(void); // port/net/online.cpp: this game leads its party
int PC_NetLeaveQuestion(char* str);
void PC_NetLeave(char* str);
int PC_NetMemberSlot(int i); // port/game/net_members.cpp: party place i is another player's
int PC_NetMemberCount(); // ... and how many places are
int PC_NetChatMember(int i); // ... the chat menus' place of party place i among all members
extern "C" float PC_Widescreen2DScale(void); // port/ps2/display_opts.cpp: 2D compression (1: none)
void PC_NetLootBox(ccChar* box); // port/game/net_enemies.cpp: the box being opened
ccItemList* PC_NetTradeList(ccChar* c); // port/game/net_trade.cpp: another player's tradable items (0: not one)
void PC_NetTradePropose(int* items, int* nums); // ... the offer, for them to accept
int PC_NetTradeResult(char* str); // ... 0 waiting (str: the line), 1 done, 2 not (str: why)
int PC_NetTradeLocked(); // ... another player starting a trade: the waiting window
void PC_NetTradeReady(char* str); // ... it is up (str: its line)
int PC_NetTradeWait(char* str); // ... 0 waiting, 1 their offer came, 2 they closed it (str: the line)
void PC_NetTradeRefuse(char* str); // ... cancel: the trade is turned down (str: the line)
int PC_NetTradeRefused(char* str); // ... our trade menus: 1 when the other player turned it down
int PC_NetTradeChoices(char* rows); // ... the Party menu's Trade: the players to trade with (rows: names, Cancel)
void PC_NetTradeWith(int k); // ... choice k: the trade starts
void PC_NetTradeClosed(); // ... our trade menus close
int PC_NetRollPending(); // port/game/net_enemies.cpp: a loot roll to choose in
void PC_NetRollQuestion(char* str); // ... its question (lines split at '\n')
void PC_NetRollChoose(int choice); // ... 1 need, 2 greed, 3 pass
int PC_NetLootOpened(int item); // ... a party's drop: rolled for instead of taken (1)
static inline int CanInvite(int id)
{
    int ret = 0;

    if (saveData->partyMemberFlag & (1 << id)) {
        if (ccPartyManager.CheckMemberID(id) == -1) {
            ret = 1;
        }
    }

    if (ret && PC_NetNpcBlocked(id)) { // online: only the leader invites the cast, none a player looks like
        ret = 0;
    }
    return ret;
}

static inline void SetItemHelp(ccMsgData* m, int ca, int id)
{
    const char* str;

    if (ca >= 0 && id >= 0) {
        str = ccGetItemComment(ca, id);
        m->str[0] = ccGetItemName(ca, id);
        m->str[1] = ccKanjiStrSeparate(str, 0);
        m->str[2] = ccKanjiStrSeparate(str, 1);
        m->str[3] = ccKanjiStrSeparate(str, 2);
    }
    else {
        m->str[0] = 0;
        m->str[1] = 0;
        m->str[2] = 0;
        m->str[3] = 0;
    }
}

#ifdef PC_PORT
extern "C" void ps2_log(const char* fmt, ...);

// Items a UI mod locked (menu.protect): the menus that would part Kite from one for good (sell,
// discard, a full bag's throw-away, the Springs of Myst, a trade, a present) refuse it, with the
// game's own "not allowed" sound, and its help line says why.
static int PC_ItemRefused(int ca, int id)
{
    if (!imoq_item_protected(ca, id)) {
        return 0;
    }
    ccSeOn(20);
    static int logged;
    if (logged++ < 20) {
        ps2_log("[menu] item %d:%d is locked by a UI mod: refused (menu %d)", ca, id, ccMenu ? ccMenu->CheckMenuType() : -1);
    }
    return 1;
}

static void PC_ItemLockedHelp(ccMsgData* m, int ca, int id)
{
    if (imoq_item_protected(ca, id)) {
        m->str[1] = "#RLocked#W by a UI mod: it stays with Kite.";
        m->str[2] = "(Unlock it in the mod to part with it.)";
        m->str[3] = 0;
    }
}
#endif

static inline int CheckTradeCount(int charType, int id)
{
    return saveData->CheckTradeCount(charType, id);
}

static inline void AddTradeCount(int charType, int id)
{
    saveData->AddTradeCount(charType, id);
}

static inline void SetScale(ccSprite* s, float x, float y)
{
    s->sx = x;
    s->sy = y;
}

// Stock switches of a trader's three lists
static inline int TpcTradeSW(ccSaveData* s, int n, int list)
{
    return s->tpcTradeListSW[n][list];
}

static inline void SetTpcTradeSW(ccSaveData* s, int n, int list, int sw)
{
    s->tpcTradeListSW[n][list] = sw;
}

static inline int GateRecord(ccSaveData* s, int server, int n)
{
    return s->gateRecord[server][n];
}

// The three Flag Race times of a course, counted from 1
static inline ccGusoRaceRank* RaceRecord(ccSaveData* s, int course)
{
    return s->raceRank[course - 1];
}

static char& RacePrizeCount(int course, int rank)
{
    return saveData->raceRankFlag[course - 1][rank - 1];
}

static inline int GetGold(ccChar* c)
{
    return c->base->gold;
}

static inline void SetGold(ccChar* c, int gold)
{
    if (gold > imoq::kMaxGold) {
        gold = imoq::kMaxGold;
    }

    c->base->gold = gold;
}

static inline void UseItemSelf(int item)
{
    ccUseItemRequest(plw.pw, plw.pw, item, 0);
}

static inline void SetTactics(ccSaveData* s, int t)
{
    s->tactics = t;
}

static inline const char* NameOf(ccChar* c)
{
    return c->base->name;
}

// Reachable by mail
static inline int CanCall(ccSaveData* s, int id)
{
    return s->partyMemberCall & (1 << id);
}

// UI mods' party actions (issue #2, request 27; port/game/ui_actions.cpp), without the Party menu: what
// its pages do once the player has confirmed (the mod asks its own questions). Town only, as the
// menu. Add: the member's call (PartyInMenu's checks, then its ccThPartyAdd), its thread deleted
// once done (PC_UiPartyPoll, each menu pass); its greeting isn't shown. Remove and Disband: as
// PartyOutMenu and PartyDisbandMenu after their goodbyes.
static ccTscb* g_pcPartyAdd;
static int g_pcPartyAddId; // (who it calls: the face panel after)

const char* PC_UiPartyAdd(int id)
{
    if (game->area) {
        return "only in town";
    }
    if (PC_NetInParty() && !imoq_party_leading()) {
        return "not the party's leader"; // (online: the leader's party; CanInvite keeps out the cast others look like)
    }
    if (g_pcPartyAdd) {
        return "busy";
    }
    if (ccPartyManager.num >= 3) {
        return "party full";
    }
    if (id < 0 || id >= imoq::kTotalCharacterCount || !CanInvite(id)) {
        return "can't invite";
    }
    if (!CanCall(saveData, id) || (ccSpcManager.registryNum >= 5 && ccSpcManager.CheckSpc(id) < 0)) {
        return "can't come now";
    }
    g_pcPartyAdd = ccStartThread(ccThPartyAdd, 0x22, 0x1000);
    if (!g_pcPartyAdd) {
        return "busy";
    }
    g_pcPartyAdd->SetParam(0, 1);
    g_pcPartyAdd->SetParam(1, id);
    g_pcPartyAddId = id;
    return 0;
}

void PC_UiPartyPoll()
{
    if (g_pcPartyAdd && !g_pcPartyAdd->param[0]) {
        ccDeleteThread(g_pcPartyAdd);
        g_pcPartyAdd = 0;
        // What PartyInMenu does after the call: the face panel's portrait; and with no menu open,
        // what its closing does: the call put the other threads to sleep (ccThPartyAdd:
        // ccSleepNoSleepThread), so wake them, or the field stays frozen and black.
        ccMenu->SetMenuFace(g_pcPartyAddId);
        if (ccMenu->CheckMenuType() == -1) {
            ccWakeAllThread();
        }
    }
}

const char* PC_UiPartyRemove(int slot)
{
    if (game->area) {
        return "only in town";
    }
    if (slot < 1 || slot > 2 || !ccPartyManager.GetMemberChar(slot)) {
        return "not in the party";
    }
    if (PC_NetMemberSlot(slot)) {
        return "another player's"; // (online: they leave the party themselves)
    }
    if (PC_NetInParty() && !imoq_party_leading()) {
        return "not the party's leader";
    }
    ccPartyManager.DelMember(slot);
    return 0;
}

const char* PC_UiPartyDisband()
{
    if (game->area) {
        return "only in town";
    }
    if (ccPartyManager.num < 2 && !PC_NetInParty()) {
        return "no one to leave";
    }
    if (PC_NetInParty() && !imoq_party_leading()) {
        return "not the party's leader";
    }
    if (PC_NetInParty()) { // (online, the leader: the other players' party goes too, as PartyDisbandMenu)
        char line[177];
        PC_NetLeave(line);
    }
    for (int i = 1; i <= 2; i++) {
        if (ccPartyManager.GetMemberChar(i) && !PC_NetMemberSlot(i)) {
            ccPartyManager.DelMember(i);
        }
    }
    return 0;
}

// game.members (port/game/ui_state.cpp): whether cast member id is on the Member Address list (the
// Party menu's Add lists them), and whether they'd come now.
int PC_UiMemberListed(int id)
{
    return (saveData->partyMemberFlag >> id) & 1;
}

int PC_UiMemberCallable(int id)
{
    return CanCall(saveData, id) ? 1 : 0;
}

// Which Personal menu the game opens here (gamectrl.cpp, its button): 0 the town's, 1 the field's
// (Gate Out), 2 the dungeon's and the story fields' (no Gate Out).
int PC_UiPersonalMenu()
{
    int an;
    switch (game->area) {
    case 0:
        return 0;
    case 1:
        an = game->GetField();
        return (an > 0 && an <= 12) || an == 0x43 || (an == 13 && !eventMng->CheckOperate(14, 1)) ? 2 : 1; // (1: asking only; the button's own check claims)
    case 2:
        return worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9 ? 1 : 2;
    }
    return 2;
}

// UI mods' menu.act("gate_out") and ("log_out") (issue #2, request 34): the Personal menu's Gate Out
// and Log Out once confirmed (the mod asks its own question). Why not, or null: Gate Out only where
// the menu has it and doesn't grey it (the field's menu, out of battle, the event manager
// allowing it: SystemMenu), Log Out in a town (the town's menu).
// A mod's trade, present or feeding carried through its menu's steps (request 36.4/36.5: menu.cpp
// TradeMenu, TradeSubMenu, PresentMenu, BreedingMenu; the helpers before TradeMenu).
static struct PcTradeAsk {
    int phase; // 0 none; trade: 1 choose the item, 2 the offer, 3 the question; present: 11 choose, 12 the question; feeding: 21, 22
    int get, give[3], count[3];
} g_pc_trade;
static void PcTradeEnd(int ok, const char* why);

// Autosave (port/game/autosave.cpp): the world held still while it saves, as a save point's menu
// holds it, and let go after.
void PC_AutosaveHold(int on)
{
    if (on) {
        if (!ccMenu->still) {
            ccSleepAllThread();
            ccMenu->StillOn();
        }
    }
    else if (ccMenu->still) {
        ccWakeAllThread();
        ccMenu->Disp();
        ccBreathThread(1);
        ccMenu->StillOff();
    }
}

// A full bag at a box (request 36: game.box, menu.act "box_take"/"box_leave"): the find, while the
// game asks whether to throw something away for it (GetItemMenu's question, step 21) or which
// (ReplaceItemMenu's list, step 1); 0 when it isn't asking.
int PC_UiBoxFind(int* code)
{
    if (!ccMenu || !saveData) {
        return 0;
    }
    int t = ccMenu->CheckMenuType();
    if (t == 29 && ccMenu->proccess == 21) {
        *code = ccMenu->itemNum;
        return 1;
    }
    if (t == 30 && ccMenu->proccess == 1) {
        *code = ccMenu->trapNum;
        return 1;
    }
    return 0;
}

// Takes the find for Kite's item ca/id (all of it thrown away, as ReplaceItemMenu's step 7 does),
// or leaves it (ca < 0); then the menu closes as its own last steps close it (back to Data Drain's
// menu for a drained item).
const char* PC_UiBoxDone(int ca, int id)
{
    int code;
    if (!PC_UiBoxFind(&code)) {
        return "not now";
    }
    ccMenuCtrl* m = ccMenu;
    int t = m->CheckMenuType();
    ccMenuList* ml = &menuList[m->menu];
    int from = t == 30 ? menuList[ml->prev].prev : ml->prev; // (what opened the box's menu)
    if (ca >= 0) {
        if (ca == 15 || saveData->GetItemNum(0, ca, id) <= 0) {
            return ca == 15 ? "can't throw that away" : "Kite has none";
        }
        saveData->DelItem(0, ca, id, 99);
        saveData->AddItem(0, code >> 16, code & 0xFFFF, 1);
        PC_UiPickup(code, PC_PickupSource(from), 0); // (UI mods' on("pickup"))
    }
    ccSeOn(18);
    ccMsg->Close();
    m->menuWindow->InitCursol(1);
    m->menuWindowPr->InitCursol(1);
    if (from == 67) {
        m->ChangeMenu(67);
    }
    else {
        m->CloseMenu();
        if (from == -1 || m->forbid) {
            m->panelStatus = 3;
        }
    }
    return 0;
}

const char* PC_UiGateOutCheck(int log_out)
{
    if (!game || !eventMng || !worldman || !saveData || !pcLivePlayer || plw.pw != pcLivePlayer || game->area < 0 || game->area > 2) {
        return "not now"; // (no scene: none loaded yet, or one loading)
    }
    if (log_out) {
        return PC_UiPersonalMenu() == 0 ? 0 : "only in a town";
    }
    if (game->inBattle) {
        return "not in battle";
    }
    if (PC_UiPersonalMenu() != 1 || !eventMng->CheckOperate(14, 1)) {
        return "not here";
    }
    return 0;
}

// ... and doing it, as GateoutMenu and LogoutMenu do after their question: the screen fades out,
// then back to the root town (the party's members who aren't in it leave), or to the log-in screen.
// The scene ends: the caller has given its result already.
void PC_UiGateOutGo(int log_out)
{
    int fade = ccMenu->menuFade->EntryFade(20, 0, 0x80000000, 0.0f, 0.0f, 512.0f, 448.0f);
    while (ccMenu->menuFade->CheckFade(fade)) {
        ccMenu->Disp();
        ccBreathThread(1);
    }
    if (ccMenu->CheckMenuType() != -1) {
        ccMenu->CloseMenu();
    }
    if (log_out) {
        game->ChangeRequest(4, 7);
        return;
    }
    int town = game->town < 0 ? 0 : game->town;
    ccSpcManager.DeleteNoPartyMember();
    PC_PartyGateTown(town); // port/game/net_presence.cpp: a party follows, as GateoutMenu's
    game->ChangeArea(0, town);
}

// game.area_info (port/game/ui_state.cpp): the Area Info page's Battle Level (GtNewMenuDisp: the
// area's, worked out once as the page does and kept in game->areaLevel).
int PC_UiAreaBattleLevel()
{
    int ltp = game->areaLevel;
    if (ltp <= 0) {
        WORDPARAM* wpm = worldman->wordparam;
        int lv;
        if (worldman->eventAreaNumber == 0) {
            ltp = wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
            lv = worldman->GetFieldAttrb();
        }
        else {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo();
            ltp = info->enemy != 0xFF ? info->enemy : wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
            if (ltp < 0) {
                ltp = 0;
            }
            lv = 6;
        }
        ltp = ccAnalyzeEnemyList(game->server, lv, ltp);
        game->areaLevel = ltp;
    }
    return ltp;
}

static inline const char* TitleOf(ccMenuList* ml)
{
    return ml->element->strT;
}

static inline const char* CharName(ccChar* c)
{
    return c->base->name;
}

// Ryu Books I-VIII (key items 273-280) open a reader when used from the menu.
static constexpr int kRyuBookFirst = 273;
static constexpr int kRyuBookCount = 8;

static inline bool IsRyuBook(const ccItemList* il)
{
    return il->category == imoq::kCatKeyItem && il->id >= kRyuBookFirst && il->id < kRyuBookFirst + kRyuBookCount;
}

// Unread mark of gate word n in town t
static inline int GateMark(ccSaveData* s, int t, int n)
{
    return s->gateListMark[t][n / 32] & (1 << (n % 32));
}

// Six field attributes per server
static inline int AreaListIndex(int server)
{
    int attr;

    attr = worldman->GetFieldAttrb();
    return attr + server * 6;
}

static inline const char* NextListName(short*& d)
{
    ccMenuList* l = &menuList[*d];

    d++;
    return l->element->str;
}

static inline ccMenuList* CurList(ccMenuCtrl* m)
{
    return &menuList[m->menu];
}

// Joins the list's entry names into the menu text
static inline void ExtractListNames(ccMenuCtrl* m)
{
    char* str; // scratchpad buffer
    short* data;
    short n;
    int i;

    str = static_cast<char*>(ccSpadAlloc(0xC0));
    data = CurList(m)->data;
    n = CurList(m)->y;
    str[0] = 0;
    for (i = 0; i < n; i++) {
        ccKanjiStrcat(str, NextListName(data), 16);
    }

    m->menuKanji->Extract(str);
    ccSpadFree(str);
}

static void ccThMenuDelete(void* m);
static void ccThMenuDeleteInstant(void* m);

static void ccThMenuDelete(void* m)
{
    delete (ccMenuCtrl*)m;

    ccMenu = 0;
}

static void ccThMenuDeleteInstant(void* m)
{
    ccMenuCtrl* mc;
    mc = (ccMenuCtrl*)m;
    if (mc->still) {
        mc->StillOff();
    }
}

static inline void SetChatTex(ccChatMsg* c, ccSprite* s)
{
    c->window->CopyTex(s);
}

ccMenuCtrl::ccMenuCtrl()
{
    drainItem.resize(4, -1); // the reward menus read slots 0-3
    for (int i = 0; i < 3; i++) {
        panelBure[i] = 0;
        panelFlash[i] = 0;
    }

    menuNext = menu = -1;
    menuStatus = 0;
    panelStatus = 1;
    bgStatus = 0;
    mapStatus = 1;
    drainStatus = 0;
    openReqNum = -1;
    still = 0;
    proccess = 0;
    waitCount = 0;
    exceptionDisp = 0;
    fade = 0;
    bgCol = 8;
    faceNum = 0;
    tscb = 0;
    alpha = 0;
    kanjiAlpha = 0;
    targetAlpha = 0;
    panelAlpha = -48;
    bgAlpha = 0;
    mapAlpha = 0;
    cursolAlpha = 0;
    drainAlpha = 0;
    cursolInit = 0;
    cursolOff = 0;
    cursolTarget = 0;
    reverseHead = 0;
    plAttack = 0;
    forbid = 0;
    forbidChatExcept = 0;
    targetForbid = 0;
    interNoiz = 0;
    teachCnt = 0;
    battleCnt = 0;
    firstTime = 0;
    talkNum = 0;
    mailCnt = 240;
    subTarget.clear();

    for (int i = 0; i < 12; i++) {
        protect[i] = 0;
        protectCnt[i] = 0;
        protectChar[i] = 0;
    }

    if (game->GetArea() == 0) {
        game->areaLevel = 0;
    }

    dummyTarget = 0;
    talkTradeFlag = 0;
    talkLoopCnt = 0;
    pgAdultCnt = 0;
    if (!game->area) {
        for (int i = 0; i < 3; i++) {
            if (ccPgAdultCheck(game->server, i) >= 0) {
                pgAdultCnt++;
            }
        }
    }

    menuLayer = new ccLayer(0xF2, 0);
    ccLayer::active = menuLayer;
    menuLayer->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f);
    ccInitMenuWindow(menuLayer);
    menuWindow = new ccMenuWindow;
    menuWindow->SetPrim(0xC0, 0);
    menuWindow->SetDrawLayer(menuLayer);
    menuWindowPr = new ccMenuWindow;
    menuWindowPr->SetPrim(0x40, 0);
    menuWindowPr->SetDrawLayer(menuLayer);
    menuWindowA = new ccSprite;
    menuWindowA->SetPrim(0x30, 0);
    menuWindowA->CopyTex(menuWin);
    menuWindowA->SetDrawLayer(menuLayer);
    SetAlphaBlendType(menuWindowA, 1);
    eneLife = new ccSprite;
    eneLife->SetPrim(0x20, 0);
    eneLife->CopyTex(menuWin);
    eneLife->SetDrawLayer(menuLayer);
    targetCursol = new ccSprite;
    targetCursol->SetPrim(0x20, 1);
    targetCursol->CopyTex(menuWin);
    targetCursol->SetDrawLayer(menuLayer);
    menuKanji = new ccKanji(3, 0x18);
    menuKanji->SetDrawLayer(menuLayer);
    menuKanjiPr = new ccKanji(3, 0x18);
    menuKanjiPr->SetDrawLayer(menuLayer);
    nameKanji = new ccKanji(3, 12);
    nameKanji->SetDrawLayer(menuLayer);
    nameKanjiPr = new ccKanji(3, 12);
    nameKanjiPr->SetDrawLayer(menuLayer);
    for (int i = 0; i < 8; i++) {
        settingKanji[i] = new ccKanji(3, 0x20);
        settingKanji[i]->SetDrawLayer(menuLayer);
        settingKanjiSend[i] = 1;
    }

    menuFont = new ccFont;
    menuFont->SetPrim(0x100, 0);
    menuFont->CopyTex(fontTex);
    menuFont->SetDrawLayer(menuLayer);
    flyFont = new ccFont;
    flyFont->SetPrim(0xA0, 0);
    flyFont->CopyTex(fontTex);
    flyFont->SetDrawLayer(menuLayer);
    menuFade = new ccScFade;
    menuFade->SetDrawLayer(menuLayer);
    const char* const* str;

    for (int i = 0; i < 3; i++) {
        menuFace[i] = new ccSprite;
        menuFace[i]->SetPrim(2, 0);
        menuFace[i]->SetDrawLayer(menuLayer);
        str = ccCheckMenuFaceNameParty(i);
        if (str) {
            menuFace[i]->SetTex(str[0], str[1], 1);
        }

        menuFace[i]->SetTexPos(0, 0, 1);
    }

    menuFace[3] = new ccSprite;
    menuFace[3]->SetPrim(2, 0);
    menuFace[3]->SetDrawLayer(menuLayer);
    menuFace[3]->SetTexPos(0, 0, 1);
    menuIcon = new ccSprite;
    menuIcon->SetTex("xwindow", "TEX_xicon00", 1);
    menuIcon->SetDrawLayer(menuLayer);
    conIcon = new ccSprite;
    conIcon->SetPrim(0x54, 0);
    conIcon->CopyTex(menuIcon);
    conIcon->SetDrawLayer(menuLayer);
    itemIcon = new ccSprite;
    itemIcon->SetPrim(0x28, 0);
    itemIcon->CopyTex(menuIcon);
    itemIcon->SetDrawLayer(menuLayer);
    menuBg = new ccSprite;
    menuBg->SetPrim(28, 0); // dynamic ultrawide columns (up to ~32:9+)
    menuBg->SetTex("xwin_bg", "TEX_xwin_bg0", 1);
    menuBg->SetDrawLayer(menuLayer);
    menuBg->SetTexPos(0, 0, 1);
    menuBg->SetTexelSize(64, 64);
    menuBg->SetDrawSize(128.0f, 224.0f);
    menuProtect = new ccSprite;
    menuProtect->SetPrim(0x10, 0);
    menuProtect->SetTex("xwin_vir", "TEX_xwin_vir", 1);
    menuProtect->SetDrawLayer(menuLayer);
    menuDrain = new ccSprite;
    menuDrain->SetPrim(8, 2);
    menuDrain->SetTex("xwin_vir", "TEX_xwin_vir", 1);
    menuDrain->SetDrawLayer(menuLayer);
    menuMask = new ccSprite;
    menuMask->SetPrim(0x40, 0);
    menuMask->SetDrawLayer(menuLayer);
    menuNoiz = new ccNoiz;
    ccChat = new ccChatMsg;
    ccChat->layer = menuLayer;
    SetChatTex(ccChat, menuIcon);
    ccMsg = new ccMessage;
    ccMsg->layer = menuLayer;
    InitMenuList();
    idolUse = 0;
}

ccMenuCtrl::~ccMenuCtrl()
{
    ccDamUprStr::ResetAll();

    delete ccMsg;
    delete ccChat;

    delete menuNoiz;
    delete menuMask;
    delete menuDrain;
    delete menuProtect;
    delete menuBg;
    delete itemIcon;
    delete conIcon;
    delete menuIcon;
    for (int i = 0; i < 3; i++) {
        delete menuFace[i];
    }
    delete menuFace[3];
    delete menuFade;
    delete flyFont;
    delete menuFont;
    for (int i = 0; i < 8; i++) {
        delete settingKanji[i];
    }
    delete nameKanjiPr;
    delete nameKanji;
    delete menuKanjiPr;
    delete menuKanji;
    delete targetCursol;
    delete eneLife;
    delete menuWindowA;
    delete menuWindowPr;
    delete menuWindow;
    delete menuWin;
    delete menuLayer;
}

void ccMenuCtrl::InitMenuList()
{
    int i;

    for (i = 0; i < std::ssize(menuList); i++) {
        INIT_MENU_LIST_ENTRY(menuList[i], menuElementData[i]);
    }
}

// Added to a hit party panel as its flash fades
static const unsigned int panelFlashTbl[5] = { 0x2A2A2A, 0x3F3F3F, 0x545454, 0x696969, 0x7F7F7F };

// Corner 0's colour as 0xAABBGGRR
static inline ulong GetColor(ccSprite* s)
{
    return (s->color[0][0] & 0xFF) | ((s->color[0][0] & 0xFF00000000) >> 24) | ((s->color[0][1] & 0xFF) << 16) | ((s->color[0][1] & 0xFF00000000) >> 8);
}

static inline void ScaleXY(ccSprite* s, float x, float y)
{
    s->sx *= x;
    s->sy *= y;
    s->cx *= x;
    s->cy *= y;
}

static inline ccBattleAbility* EnemyAbility(ccChar* c)
{
    return &((ccEnemyParam*)c->personality)->real.battleAbility;
}

static inline ccBattleAbility* BossAbility(ccChar* c)
{
    return &((ccBossParam*)c->personality)->real.battleAbility;
}

// Menu and HUD (minimap, gauges, party panels), every frame
// Random noise level, 4 to 13
static inline int NoizRand()
{
    return rand() % 10 + 4;
}

extern "C" {
void SetSpritePosF(ccSprite* s, float x, float y);
void SetSpriteColor3(ccSprite* s, ulong col);
void SetSpriteColor2(ccSprite* s, ulong col);
void SetSpriteColor1(ccSprite* s, ulong col);
void SetSpriteAlpha3(ccSprite* s, int a);
void SetSpriteAlpha2(ccSprite* s, int a);
void SetSpriteAlpha1(ccSprite* s, int a);
void SetSpriteAlpha0(ccSprite* s, int a);
void SetSpriteColors(ccSprite* s, ulong c0, ulong c1, ulong c2, ulong c3);
void SetSpriteColor0(ccSprite* s, ulong col);
void SetSpritePosI(ccSprite* s, int x, int y);
}

static inline void SetFontAlpha(ccSprite* s, int a)
{
    ulong c = s->color[0][1] & 0xFF;
    s->color[0][1] = c | ((ulong)a << 32);
}
static inline ccCharBaseParam* BaseOfChar(ccChar* c)
{
    return c->base;
}
static inline ccSprite* SpriteOf(ccSprite* s)
{
    ccSprite* p = s;
    return p;
}

static inline void SetAlpha4Out(int a, ccSprite* s)
{
    SetSpriteAlpha0(s, a);
    SetSpriteAlpha1(s, a);
    SetSpriteAlpha2(s, a);
    SetSpriteAlpha3(s, a);
}

static inline void SetColor4Split(ulong c0, ulong c1, ulong c2, ulong c3, ccSprite* s)
{
    ccSprite* sp = s;
    SetSpriteColor0(sp, c0);
    SetSpriteColor1(sp, c1);
    SetSpriteColor2(sp, c2);
    SetSpriteColor3(sp, c3);
}
static inline void DrainAlpha4Out2(ccMenuCtrl* m)
{
    ccSprite* sp;
    int a;
    a = m->drainAlpha;
    sp = m->menuDrain;
    SetAlpha4Out(a, sp);
}

static inline int EvStatusOf(ccEvent* e)
{
    return e->status;
}
extern "C" const unsigned char menuSlashStr[8] = "/";
void ccMenuCtrl::Disp()
{
    int i;
    int n0 = 0;
    int n1 = 0;
    int n2 = 0;
    int exDefX;
    ccChar* cmnd;
    ccChar* cmndt;
    char nameStr[177];
    int bc;
    int sel;

    exDefX = 0;
    font = menuFont;
    bc = 0;
    int fixed = PC_IsFixedTick();
    if (InBattle(game) == 1 && game->inBattleCnt == 0 && menuStatus == 0 && (CheckMenuType() == -1 || CheckMenuType() == kMenuIdle)) {
        if (fixed) {
            battleCnt++;
            if (battleCnt > 48) {
                battleCnt = 0;
            }
        }

        bc = battleCnt;
        if (bc > 24) {
            bc -= 24;
        }

        if (bc >= 12) {
            bc = (24 - bc) * 96 / 12;
        }
        else {
            bc = bc * 96 / 12;
        }
    }

    cmndt = 0;
    if (ccCheckTarget(cmndTarget) == 0) {
        if (ccCheckTarget(cmndTargetPrev) == 1) {
            cmndt = cmndTargetPrev;
        }
        else if (dummyTarget) {
            cmndt = dummyTarget;
        }
    }
    else {
        cmndt = cmndTarget;
    }

    if (fixed) {
        switch (menuStatus) {
        case 0:
            alpha = 0;
            kanjiAlpha = 0;
            break;
        case 1:
            alpha += 24;
            if (alpha >= 128) {
                alpha = 128;
                menuStatus = 2;
            }

            kanjiAlpha += 24;
            if (kanjiAlpha >= 128) {
                kanjiAlpha = 128;
            }
            break;
        case 2:
            alpha = 128;
            kanjiAlpha += 24;
            if (kanjiAlpha >= 128) {
                kanjiAlpha = 128;
            }
            break;
        case 3:
            alpha -= 28;
            if (alpha <= 0) {
                alpha = 0;
                exceptionDisp = 0;
                menuStatus = 0;
            }

            kanjiAlpha -= 28;
            if (kanjiAlpha <= 0) {
                kanjiAlpha = 0;
            }
            break;
        }
    }

    // A page turn leaves kanjiAlpha at -24 until the next tick: the lists below read the member, so it is 0 for
    // this call's drawing and put back after (unless one of them set it).
    struct PcKanjiAlphaDraw {
        int& alpha;
        int saved;
        bool clamped;
        PcKanjiAlphaDraw(int& a)
            : alpha(a)
            , saved(a)
            , clamped(PC_DrawAlpha(a) != a)
        {
            alpha = PC_DrawAlpha(a);
        }
        ~PcKanjiAlphaDraw()
        {
            if (clamped && alpha == 0) {
                alpha = saved;
            }
        }
    } pcKanjiAlphaDraw(kanjiAlpha);

    menuWindow->SetAlpha(alpha);
    menuWindow->SetType(1);
    if (exceptionDisp) {
        ExceptionDisp();
    }

    if (alpha && menu >= 0 && menu < std::ssize(menuList)) {
        auto* ml = &menuList[menu];
        switch (ml->disp) {
        case 4:
        case 5:
        case 10:
            break;
        case 7:
        case 8:
            n0 = 53;
            n1 = 112;
            n2 = ml->x;
            SetSpritePosI(menuWindow, 39, 96);
            if (ml->my > ml->y) {
                menuWindow->DispSquareSB(ml->x, ml->y, ml->dy, ml->my, 0, TitleOf(ml));
            }
            else {
                menuWindow->DispSquare(ml->x, ml->y, TitleOf(ml));
            }
            break;
        case 6:
            if (cmndt) {
                if (cmndt->base->type & 7) {
                    SetSpritePosI(menuWindow, 39, 129);
                    n0 = ml->y + 1;
                    n1 = 169;
                }
                else if (cmndt->base->type & 0xE0) {
                    SetSpritePosI(menuWindow, 39, 129);
                    n0 = ml->y;
                    n1 = 149;
                }
                else {
                    SetSpritePosI(menuWindow, 39, 114);
                    n0 = ml->y;
                    n1 = 130;
                }
            }

            if (ml->my > ml->y) {
                menuWindow->DispSquareSB(ml->x, n0, ml->dy, ml->my, 0, 0);
            }
            else {
                menuWindow->DispSquare(ml->x, n0, 0);
            }

            n0 = 53;
            n2 = ml->x;
            break;
        case 9:
            n0 = 39;
            n1 = 112;
            n2 = ml->x;
            SetSpritePosI(menuWindow, 39, 96);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                SetSpritePosI(menuWindow, 39, 96);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetDrawPos((ml->x + 2) * 14 + 23, 64);
            menuWindow->DispButton(6);
            SetSpriteColor0(menuWindow, ccSpriteColorTable[7]);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetCenter(0.0f, 0.0f);
            menuKanji->SetClm(16, 0, 0, 1);
            SetSpriteColor0(menuKanji, ccSpriteColorTable[7]);
            menuKanji->SetAlpha(kanjiAlpha);
            SetSpritePosI(*(ccSprite* volatile*)&menuKanji, (ml->page + 2) * 14 + 39, 84);
            menuKanji->MakePacket(0, 1);
            menuWindow->DispSelectCursol(39.0f, ml->select * 20 + 112, n2, ml->select + (ml->page << 8), alpha, 3);
            break;
        case 11:
            n0 = 256 - (ml->x + 2) * 7;
            n1 = 248;
            SetSpritePosI(menuWindow, n0, 248);
            menuWindow->DispSquare(ml->x, ml->y, 0);
            n0 += 14;
            n1 += 16;
            n2 = ml->x;
            break;
        }

        if (ml->disp != 4 && ml->disp != 9) {
            menuKanji->SetClm(16, 0, 0, 1);
            sel = ml->select;
            if (ml->disp != 11 && ml->my > ml->y) {
                sel -= ml->dy;
            }

            for (i = 0; i < ml->y; i++) {
                if (sel == i) {
                    menuWindow->DispSelectCursol(n0 - 14, n1 + i * 20, n2, ml->select, alpha, 3);
                }

                if (reverseHead & (1 << i)) {
                    SetSpriteColor0(menuKanji, ccSpriteColorTable[0]);
                }
                else {
                    SetSpriteColor0(menuKanji, ccSpriteColorTable[7]);
                }

                menuKanji->SetAlpha(kanjiAlpha);
                if (ml->disp == 8 || ml->disp == 10) {
                    SetSpritePosI(menuKanji, n0 + 14, n1 + i * 20);
                }
                else {
                    SetSpritePosI(menuKanji, n0, n1 + i * 20);
                }

                menuKanji->MakePacket(i, 1);
            }
        }
    }

    if (fixed) {
        switch (bgStatus) {
        case 0:
            bgAlpha = 0;
            break;
        case 1:
            bgAlpha += 15;
            if (bgAlpha >= 104) {
                bgAlpha = 104;
                bgStatus = 2;
            }
            break;
        case 2:
            bgAlpha = 104;
            break;
        case 3:
            bgAlpha -= 28;
            if (bgAlpha <= 0) {
                bgAlpha = 0;
                bgStatus = 0;
            }
            break;
        }
    }

    if (bgAlpha) {
        SetSpriteColor0(*(ccSprite* volatile*)&menuBg, ccSpriteColorTable[bgCol]);
        menuBg->SetAlpha(bgAlpha);
        {
            // Dynamic ultrawide coverage: add enough 128px columns on each side for any aspect ratio.
            float wide = PC_Widescreen2DScale();
            int side = 0;
            if (wide < 0.99f && wide > 0.1f) {
                float extra_px = 256.0f * (1.0f / wide - 1.0f);
                side = (int)(extra_px / 128.0f) + 1;
                if (side > 5) {
                    side = 5;
                }
            }

            for (i = 0; i < 2 * (4 + 2 * side); i++) {
                menuBg->SetDrawPos((i % (4 + 2 * side) - side) * 128, (i / (4 + 2 * side)) * 224);
                menuBg->MakePacket(0, 1);
            }
        }
    }

    if (fixed) {
        switch (mapStatus) {
        case 0:
            mapAlpha = 0;
            break;
        case 1:
            mapAlpha += 15;
            if (mapAlpha >= 128) {
                mapAlpha = 128;
                mapStatus = 2;
            }
            break;
        case 2:
            mapAlpha = 128;
            break;
        case 3:
            mapAlpha -= 28;
            if (mapAlpha <= 0) {
                mapAlpha = 0;
                mapStatus = 0;
            }
            break;
        }
    }

    worldman->SetMapAlpha(mapAlpha / 128.0f);
    if (fixed) {
        switch (drainStatus) {
        case 0:
            drainAlpha = 0;
            break;
        case 1:
            drainAlpha += 15;
            if (drainAlpha >= 128) {
                drainAlpha = 128;
                drainStatus = 2;
            }
            break;
        case 2:
            drainAlpha = 128;
            break;
        case 3:
            drainAlpha -= 28;
            if (drainAlpha <= 0) {
                drainAlpha = 0;
                drainStatus = 0;
            }
            break;
        }
    }

    if (saveData->eventStatus[40]) {
        drainAlpha = 0;
    }

    if (drainAlpha) {
        menuDrain->SetTexPos(0x50, 0, 1);
        menuDrain->SetDrawSize(144.0f, 208.0f);
        menuDrain->SetTexelSize(48, 144);
        SetSpriteColors(menuDrain, ccSpriteColorTable[0], ccSpriteColorTable[0], ccSpriteColorTable[0], ccSpriteColorTable[0]);
        DrainAlpha4Out2(this);
        menuDrain->SetPos(344.0f, 56.0f);
        menuDrain->MakePacket(0, 1);
        menuDrain->SetTexPos(0, 0x90, 1);
        menuDrain->SetDrawSize(128.0f, 32.0f);
        menuDrain->SetTexelSize(128, 32);
        SetSpriteColors(menuDrain, ccSpriteColorTable[2], ccSpriteColorTable[2], ccSpriteColorTable[2], ccSpriteColorTable[2]);
        DrainAlpha4Out2(this);
        menuDrain->SetPos(352.0f, 64.0f);
        menuDrain->MakePacket(0, 1);
        if (saveData->erosion >= 60) {
            int cnt;
            float spd;
            int a;

            cnt = ccSys->count % 25;
            if (cnt > 12) {
                cnt = 24 - cnt;
            }

            menuDrain->SetDrawSize(112.0f, 32.0f);
            menuDrain->SetTexelSize(112, 32);
            menuDrain->SetCenter(-56.0f, -16.0f);
            spd = 1.0f + cnt / 40.0f;
            menuDrain->Scale(spd);
            menuDrain->SetPos(416.0f, 280.0f);
            SetSpriteColors(menuDrain, ccSpriteColorTable[7], ccSpriteColorTable[7], ccSpriteColorTable[7], ccSpriteColorTable[7]);
            a = drainAlpha / 3;
            a += drainAlpha * cnt * 2 / 36;
            SetAlpha4Out(a, menuDrain);
            if (saveData->erosion < 80) {
                menuDrain->SetTexPos(0x80, 0x50, 1);
            }
            else {
                menuDrain->SetTexPos(0x80, 0x70, 1);
            }

            menuDrain->MakePacket(0, 1);
            menuDrain->SetCenter(0.0f, 0.0f);
        }

        {
            int cnt;
            int ero;
            int r;
            int g;
            int b;
            ulong col0;
            ulong col1;

            menuDrain->SetTexPos(0, 0, 2);
            menuDrain->SetDrawSize(40.0f, 72.0f);
            menuDrain->SetTexelSize(40, 72);
            cnt = ccSys->count % 49;
            if (cnt > 24) {
                cnt = 48 - cnt;
            }

            ero = saveData->erosion / 17;
            r = virusCol[ero][2][0] + (virusCol[ero][0][0] - virusCol[ero][2][0]) * cnt / 24;
            g = virusCol[ero][2][1] + (virusCol[ero][0][1] - virusCol[ero][2][1]) * cnt / 24;
            b = virusCol[ero][2][2] + (virusCol[ero][0][2] - virusCol[ero][2][2]) * cnt / 24;
            col0 = (ulong)drainAlpha << 24 | ((ulong)r | (ulong)g << 8 | (ulong)b << 16);
            r = virusCol[ero][3][0] + (virusCol[ero][1][0] - virusCol[ero][3][0]) * cnt / 24;
            g = virusCol[ero][3][1] + (virusCol[ero][1][1] - virusCol[ero][3][1]) * cnt / 24;
            b = virusCol[ero][3][2] + (virusCol[ero][1][2] - virusCol[ero][3][2]) * cnt / 24;
            col1 = (ulong)drainAlpha << 24 | ((ulong)r | (ulong)g << 8 | (ulong)b << 16);
            SetColor4Split(col1, col1, col1, col0, menuDrain);
            DrainAlpha4Out2(this);
            menuDrain->SetPos(376.0f, 112.0f);
            menuDrain->MakePacket(0, 1);
            SetColor4Split(col1, col0, col1, col1, menuDrain);
            DrainAlpha4Out2(this);
            menuDrain->SetPos(416.0f, 112.0f);
            menuDrain->MakePacket(1, 1);
            SetColor4Split(col1, col1, col0, col1, menuDrain);
            DrainAlpha4Out2(this);
            menuDrain->SetPos(376.0f, 184.0f);
            menuDrain->MakePacket(2, 1);
            SetColor4Split(col0, col1, col1, col1, menuDrain);
            DrainAlpha4Out2(this);
            menuDrain->SetPos(416.0f, 184.0f);
            menuDrain->MakePacket(3, 1);
        }
    }

    nameStr[0] = 0;
    if (cmndt) {
        ccKanjiStrcat(nameStr, NameOf(cmndt), 16);
    }
    else {
        ccKanjiStrcat(nameStr, 0, 16);
    }

    if (cmndt) {
        n0 = TypeOf(cmndt);
        if (n0 & 0x1F001F1F) {
            ccKanjiStrcat(nameStr, helpStr[0], 16);
        }
        else if (n0 & 0xE0) {
            ccKanjiStrcat(nameStr, helpStr[1], 16);
        }
        else if (n0 & 0x30000) {
            ccKanjiStrcat(nameStr, helpStr[3], 16);
        }
        else {
            ccKanjiStrcat(nameStr, helpStr[2], 16);
        }
    }
    else {
        ccKanjiStrcat(nameStr, 0, 16);
    }

    for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
        if (ccPartyManager.memberChar[i]) {
            ccKanjiStrcat(nameStr, ccPartyManager.memberChar[i]->base->name, 16);
        }
        else {
            ccKanjiStrcat(nameStr, 0, 16);
        }
    }

    if (game->area == 0) {
        ccKanjiStrcat(nameStr, ccGetCharParam(faceNum)->base.name, 16); // another player's too (ids from 100)
    }
    else {
        const char* strDef;
        ccBattleAbility* tbt;
        ccBattleAbility* tbtElm;
        ccAttribute* tat;
        ccAttribute* tatElm;

        strDef = 0;
        if (cmndt) {
            n0 = 0;
            tbt = 0;
            tbtElm = 0;
            tat = 0;
            tatElm = 0;
            if (TypeOf(cmndt) & 0x60) {
                n0 = ccGetEnemyParam(cmndt->base->id)->Exdefense;
                tbt = EnemyAbility(cmndt);
                tbtElm = &ccGetEnemyParam(cmndt->base->id)->elm.battleAbility;
                tat = &((ccEnemyParam*)cmndt->personality)->real.attribute;
                tatElm = &ccGetEnemyParam(cmndt->base->id)->elm.attribute;
            }
            else if (cmndt->base->type & 0x80) {
                n0 = ccGetBossParam(cmndt->base->id)->Exdefense;
                tbt = BossAbility(cmndt);
                tbtElm = &ccGetBossParam(cmndt->base->id)->elm.battleAbility;
                tat = &((ccBossParam*)cmndt->personality)->real.attribute;
                tatElm = &ccGetBossParam(cmndt->base->id)->elm.attribute;
            }

            if (n0) {
                if (n0 & 0x100) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 8);
                    if (tbt->pDef < tbtElm->pDef) {
                        exDefX = 0x100;
                    }
                }
                else if (n0 & 1) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 0);
                    if (tbt->pDef < tbtElm->pDef) {
                        exDefX = 1;
                    }
                }
                else if (n0 & 2) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 1);
                    if (tbt->mDef < tbtElm->mDef) {
                        exDefX = 2;
                    }
                }
                else if (n0 & 4) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 2);
                    if (tat->soil < tatElm->soil) {
                        exDefX = 4;
                    }
                }
                else if (n0 & 8) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 3);
                    if (tat->water < tatElm->water) {
                        exDefX = 8;
                    }
                }
                else if (n0 & 0x10) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 4);
                    if (tat->fire < tatElm->fire) {
                        exDefX = 0x10;
                    }
                }
                else if (n0 & 0x20) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 5);
                    if (tat->wind < tatElm->wind) {
                        exDefX = 0x20;
                    }
                }
                else if (n0 & 0x40) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 6);
                    if (tat->thunder < tatElm->thunder) {
                        exDefX = 0x40;
                    }
                }
                else if (n0 & 0x80) {
                    strDef = ccKanjiStrSeparate(kyviaStatusStr, 7);
                    if (tat->dark < tatElm->dark) {
                        exDefX = 0x80;
                    }
                }
            }
        }

        ccKanjiStrcat(nameStr, strDef, 16);
    }

    imoq::AppendText(nameStr, newMailStr);
    nameKanji->Extract(nameStr);
    nameKanji->SetClm(16, 0, 0, 1);
    nameKanjiPr->Extract(nameStr);
    nameKanjiPr->SetClm(16, 0, 0, 1);
    if (cmndt && !targetForbid) {
        if (cmndt == cmndTarget || cmndt == dummyTarget) {
            n0 = CharBaseType(cmndt);
            if ((n0 & 0x1FBFDFFF) && !cursolOff) {
                sceVu0FVECTOR pos;
                sceVu0IVECTOR hv;
                float spd;

                if (n0 & 0xE0) {
                    SetSpriteColor0(targetCursol, ccSpriteColorTable[2]);
                }
                else if (n0 & 0x1F001F1F) {
                    SetSpriteColor0(targetCursol, ccSpriteColorTable[17]);
                }
                else {
                    SetSpriteColor0(targetCursol, ccSpriteColorTable[6]);
                }

                if (fixed) {
                    if (plAttack && (n0 & 0xE0) && CheckMenuType() == -1) {
                        cursolAlpha = (cursolAlpha + 2) & 0x1F;
                    }
                    else {
                        cursolAlpha = (cursolAlpha + 1) & 0x1F;
                    }
                }

                if (cursolTarget != cmndTarget) {
                    cursolTarget = cmndTarget;
                    cursolAlpha = 0;
                    cursolInit = 1;
                }
                else if (fixed && cursolInit && !cursolAlpha) {
                    // The count wraps on ticks.
                    cursolInit = 0;
                }

                n1 = 31 - cursolAlpha;
                if (cursolAlpha < 8) {
                    n2 = cursolAlpha * 16;
                }
                else if (cursolAlpha > 11) {
                    n2 = (31 - cursolAlpha) * 6;
                }
                else {
                    n2 = 128;
                }

                targetCursol->SetAlpha(n2);
                spd = cursolAlpha;
                if (cursolInit && cursolAlpha < 8) {
                    spd = 9.0f - spd;
                    spd *= 10.0f;
                }
                else {
                    spd = 32.0f - spd;
                    spd /= 3.0f;
                    spd += 8.0f;
                }

                spd /= 16.0f;
                sceVu0CopyVector(pos, FZeroVector);
                pos[2] = 0.45f * cmndt->base->height;
                if (ccCalcTagPosChar(cmndt, hv, pos, 0)) {
                    if (hv[0] < 16) {
                        hv[0] = 16;
                    }
                    else if (hv[0] > 496) {
                        hv[0] = 496;
                    }

                    if (hv[1] < 16) {
                        hv[1] = 16;
                    }
                    else if (hv[1] > 440) {
                        hv[1] = 440;
                    }

                    // The arrows are drawn at u 98-153 in TEX_xwindo00; 0x63 starts each cell a column late, so the top
                    // right one showed the next arrow's edge (the PS2's sampling hid it).
                    targetCursol->SetTexPos(0x62, 0x80, 4);
                    targetCursol->SetTexelSize(14, 16);
                    targetCursol->SetDrawSize(14.0f, 16.0f);
                    targetCursol->SetCenter(0.0f, 0.0f);
                    targetCursol->SetRotate(0.0f);
                    SetSpritePosI(SpriteOf(targetCursol), hv[0] - 14 - n1, hv[1] - 16 - n1);
                    targetCursol->MakePacket(3, 1);
                    SetSpritePosI(SpriteOf(targetCursol), hv[0] + n1, hv[1] - 16 - n1);
                    targetCursol->MakePacket(0, 1);
                    SetSpritePosI(SpriteOf(targetCursol), hv[0] - 14 - n1, hv[1] + n1);
                    targetCursol->MakePacket(2, 1);
                    SetSpritePosI(SpriteOf(targetCursol), hv[0] + n1, hv[1] + n1);
                    targetCursol->MakePacket(1, 1);
                    if (plAttack && (n0 & 0xE0) && CheckMenuType() == -1) {
                        spd = 32.0f - spd;
                        spd /= 3.5f;
                        spd += 8.0f;
                        spd /= 16.0f;
                        targetCursol->SetTexPos(0xB6, 0x80, 1);
                        targetCursol->SetSize(72, 32);
                        targetCursol->SetCenter(-36.0f, -16.0f);
                        targetCursol->SetRotate(0.0f);
                        targetCursol->Scale(spd);
                        SetSpritePosI(targetCursol, hv[0], hv[1]);
                        targetCursol->MakePacket(0, 1);
                    }
                    else {
                        targetCursol->SetTexPos(0x9A, 0x80, 1);
                        targetCursol->SetTexelSize(24, 24);
                        targetCursol->SetDrawSize(32.0f, 32.0f);
                        targetCursol->SetCenter(-16.0f, -16.0f);
                        targetCursol->SetRotate(0.7853982f);
                        targetCursol->Scale(spd);
                        SetSpritePosI(targetCursol, hv[0], hv[1]);
                        targetCursol->MakePacket(0, 1);
                    }
                }

                targetCursol->SetTexPos(0x9A, 0x80, 1);
                targetCursol->SetTexelSize(24, 24);
                targetCursol->SetDrawSize(20.0f, 20.0f);
                targetCursol->SetCenter(-10.0f, -10.0f);
                targetCursol->SetRotate(0.0f);
                targetCursol->Scale(spd);
                for (auto* target : subTarget) {
                    sceVu0CopyVector(pos, FZeroVector);
                    pos[2] = 0.45f * BaseOfChar(target)->height;
                    if (ccCalcTagPosChar(target, hv, pos, 0)) {
                        if (hv[0] < 0) {
                            hv[0] = 0;
                        }
                        else if (hv[0] > 512) {
                            hv[0] = 512;
                        }

                        if (hv[1] < 16) {
                            hv[1] = 16;
                        }
                        else if (hv[1] > 448) {
                            hv[1] = 448;
                        }

                        SetSpritePosI(targetCursol, hv[0], hv[1]);
                        targetCursol->MakePacket(0, 1);
                    }
                }

                }
                if (fixed) {
                    targetAlpha += 24;
                    if (targetAlpha > 128) {
                        targetAlpha = 128;
                    }
                }
            }
            else {
                if (fixed) {
                    targetAlpha -= 28;
                    if (targetAlpha < 0) {
                        targetAlpha = 0;
                    }
                }

                cursolTarget = 0;
            }
        }
        else {
            targetAlpha = 0;
            cursolTarget = 0;
        }

        subTarget.clear();

        // (a UI mod's target panel instead: docs/ui-mods.md; a person's name plate, npc_names: request 56;
        // people: 0x8 0x10 0xD00 0x200 0x1000 0x8000000, the spring 0x400000, as gamectrl.cpp's Action)
        if (targetAlpha && !imoq_hud_hidden(PC_HUD_TARGET) && !(imoq_hud_hidden(PC_HUD_NPC_NAMES) && (cmndt->base->type & 0x8401F18) && !(cmndt->base->type & 0xE7))) {
            SetSpriteColor0(menuWindow, ccSpriteColorTable[7]);
            menuWindow->SetAlpha(targetAlpha);
            menuWindow->SetPos(35.0f, 96.0f);
            menuWindow->DispTarget(ccKanjiStrlen(cmndt->base->name), 0);
            SetSpriteColor0(nameKanji, ccSpriteColorTable[7]);
            nameKanji->SetAlpha(targetAlpha);
            SetSpritePosI(nameKanji, 60, 102);
            nameKanji->MakePacket(0, 1);
            if (CheckMenuType() == -1 && !plAttack && !ccSkillCheck(plw.pw) && plw.pw->restraintSW == 0 && !dummyTarget) {
                if (cmndt->base->type & 6) {
                    menuWindow->SetPos(47.0f, 176.0f);
                    SetSpritePosI(nameKanji, 59, 170);
                }
                else if (cmndt->base->type & 0xE0) {
                    menuWindow->SetPos(47.0f, 156.0f);
                    SetSpritePosI(nameKanji, 59, 150);
                }
                else {
                    menuWindow->SetPos(47.0f, 132.0f);
                    SetSpritePosI(nameKanji, 59, 126);
                }

                if (saveData->assignPADaction & 0x10) {
                    menuWindow->DispButton(1);
                }
                else if (saveData->assignPADaction & 0x80) {
                    menuWindow->DispButton(2);
                }
                else if (saveData->assignPADaction & 0x40) {
                    menuWindow->DispButton(3);
                }
                else {
                    menuWindow->DispButton(0);
                }

                nameKanji->MakePacket(1, 1);
            }

            if (cmndt->base->type & 0xE7) {
                char str[8];
                int mhp;
                int an;

                SetSpriteColor0(menuWindow, ccSpriteColorTable[7]);
                menuWindow->SetAlpha(targetAlpha);
                menuWindow->SetTexPos(0, 0x80, 1);
                menuWindow->SetSize(84, 16);
                SetSpritePosI(menuWindow, 59, 120);
                menuWindow->MakePacket(0, 1);
                menuWindow->SetTexPos(0x54, 0x80, 1);
                menuWindow->SetTexelSize(8, 8);
                n1 = cmndt->GetHP() * 56 / cmndt->GetMaxHP();
                menuWindow->SetDrawSize(n1, 8.0f);
                SetSpritePosI(menuWindow, 85, 124);
                menuWindow->SetColor((ulong)0x80508030);
                menuWindow->SetAlpha(targetAlpha);
                menuWindow->MakePacket(0, 1);
                if (n1 != 56) {
                    menuWindow->SetDrawSize(56 - n1, 8.0f);
                    SetSpriteColor0(menuWindow, ccSpriteColorTable[18]);
                    menuWindow->SetAlpha(targetAlpha);
                    menuWindow->MakePacket(0, 1);
                }

                font->SetType(2);
                SetSpriteColor0(font, ccSpriteColorTable[22]);
                SetFontAlpha(font, targetAlpha);
                if (cmndt->maxHP > imoq::kMaxHP) {
                    mhp = cmndt->HP % 10000;
                    str[0] = cheatHpStr[mhp / 1000];
                    mhp %= 1000;
                    str[1] = cheatHpStr[mhp / 100];
                    mhp %= 100;
                    str[2] = cheatHpStr[mhp / 10];
                    mhp %= 10;
                    str[3] = cheatHpStr[mhp];
                    str[4] = 0;
                    font->ccSprite::SetPos(55.0f, 132.0f);
                    font->MakePacketStr((char*)str, 0);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    mhp = cmndt->maxHP % 10000;
                    str[0] = cheatHpStr[mhp / 1000];
                    mhp %= 1000;
                    str[1] = cheatHpStr[mhp / 100];
                    mhp %= 100;
                    str[2] = cheatHpStr[mhp / 10];
                    mhp %= 10;
                    str[3] = cheatHpStr[mhp];
                    str[4] = 0;
                    font->MakePacketStr((char*)str, 0);
                }
                else {
                    n1 = std::max(2, imoq::DecimalDigits(cmndt->maxHP));

                    font->SetDrawPos(75 - (n1 - 2) * 10, 132);
                    font->MakeNum(0, n1, cmndt->HP);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    font->MakeNum(0, n1, cmndt->maxHP);
                }

                if (cmndt->base->type & 7) {
                    SetSpriteColor0(menuWindow, ccSpriteColorTable[7]);
                    menuWindow->SetAlpha(targetAlpha);
                    menuWindow->SetTexPos(0, 0x80, 1);
                    menuWindow->SetSize(84, 16);
                    SetSpritePosI(menuWindow, 59, 142);
                    menuWindow->MakePacket(1, 1);
                    menuWindow->SetTexPos(0x54, 0x80, 1);
                    menuWindow->SetTexelSize(8, 8);
                    n1 = cmndt->GetSP() * 56 / cmndt->GetMaxSP();
                    menuWindow->SetDrawSize(n1, 8.0f);
                    SetSpritePosI(menuWindow, 85, 146);
                    menuWindow->SetColor((ulong)0x80805030);
                    menuWindow->SetAlpha(targetAlpha);
                    menuWindow->MakePacket(0, 1);
                    if (n1 != 56) {
                        menuWindow->SetDrawSize(56 - n1, 8.0f);
                        SetSpriteColor0(menuWindow, ccSpriteColorTable[18]);
                        menuWindow->SetAlpha(targetAlpha);
                        menuWindow->MakePacket(0, 1);
                    }

                    n1 = std::max(2, imoq::DecimalDigits(cmndt->maxSP));

                    font->SetDrawPos(75 - (n1 - 2) * 10, 154);
                    font->MakeNum(0, n1, cmndt->SP);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    font->MakeNum(0, n1, cmndt->maxSP);
                }
                else if (cmndt->base->type & 0xE0) {
                    an = cmndt->CheckCharAttribute(0);
                    if (an >= 0) {
                        itemIcon->SetTexPos(0x38, 0x150, 4);
                        itemIcon->SetTexelSize(18, 20);
                        itemIcon->SetDrawSize(18.0f, 20.0f);
                        SetSpriteColor0(itemIcon, ccSpriteColorTable[7]);
                        itemIcon->SetAlpha(targetAlpha);
                        SetSpritePosI(itemIcon, 37, 122);
                        itemIcon->MakePacket(an - 2, 1);
                    }
                }

                SetSpriteColor0(menuWindow, ccSpriteColorTable[7]);
                ConditionIconDisp(cmndt, 39.0f, 63.0f, targetAlpha);
                if (game->area && cmndt) {
                    n0 = cmndt->base->id;
                    if (((cmndt->base->type & 0x80) && ccGetBossParam(n0)->Exdefense) || ((cmndt->base->type & 0x60) && ccGetEnemyParam(n0)->Exdefense)) {
                        int an2;
                        SetSpriteColor0(nameKanji, ccSpriteColorTable[23]);
                        if (cursolAlpha < 4) {
                            an2 = cursolAlpha * 32;
                        }
                        else if (cursolAlpha > 23) {
                            an2 = (31 - cursolAlpha) * 16;
                        }
                        else {
                            an2 = 128;
                        }

                        if (targetAlpha < an2) {
                            an2 = targetAlpha;
                        }

                        nameKanji->SetAlpha(an2);
                        nameKanji->SetPos(145.0f, 122.0f);
                        nameKanji->MakePacket(5, 1);
                        if (exDefX) {
                            itemIcon->SetTexPos(0, 0x180, 1);
                            itemIcon->SetTexelSize(72, 16);
                            if (exDefX & 1) {
                                itemIcon->SetDrawSize(88.0f, 16.0f);
                            }
                            else if (exDefX & 2) {
                                itemIcon->SetDrawSize(68.0f, 16.0f);
                            }
                            else if (exDefX & 4) {
                                itemIcon->SetDrawSize(72.0f, 16.0f);
                            }
                            else if (exDefX & 8) {
                                itemIcon->SetDrawSize(72.0f, 16.0f);
                            }
                            else if (exDefX & 0x10) {
                                itemIcon->SetDrawSize(60.0f, 16.0f);
                            }
                            else if (exDefX & 0x20) {
                                itemIcon->SetDrawSize(64.0f, 16.0f);
                            }
                            else if (exDefX & 0x40) {
                                itemIcon->SetDrawSize(86.0f, 16.0f);
                            }
                            else if (exDefX & 0x80) {
                                itemIcon->SetDrawSize(94.0f, 16.0f);
                            }
                            else {
                                itemIcon->SetDrawSize(72.0f, 16.0f);
                            }

                            SetSpriteColor0(itemIcon, ccSpriteColorTable[7]);
                            itemIcon->SetAlpha(targetAlpha);
                            itemIcon->SetPos(145.0f, 122.0f);
                            itemIcon->MakePacket(0, 1);
                        }
                    }
                }
            }

            }
            if (fixed) {
                switch (panelStatus) {
                case 0:
                    panelAlpha = 0;
                    break;
                case 1:
                    panelAlpha += 24;
                    if (panelAlpha >= 128) {
                        panelAlpha = 128;
                        panelStatus = 2;
                    }
                    break;
                case 2:
                    panelAlpha = 128;
                    break;
                case 3:
                    panelAlpha -= 28;
                    if (panelAlpha <= 0) {
                        panelAlpha = 0;
                        panelStatus = 0;
                    }
                    break;
                }

                for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                    if (ccPartyManager.memberChar[i]) {
                        if (panelBure[i] > 0) {
                            panelBure[i]--;
                        }
                        else {
                            panelBure[i] = 0;
                        }

                        if (panelFlash[i] > 0) {
                            panelFlash[i]--;
                        }
                        else {
                            panelFlash[i] = 0;
                        }
                    }
                }
            }

            if (panelAlpha > 0) {
                int alertSE;
                int fcol;
                int bure;
                int ofsy;
                int flash;

                SetSpriteColor0(nameKanji, ccSpriteColorTable[7]);
                nameKanji->SetAlpha(panelAlpha);
                SetSpriteColor0(nameKanjiPr, ccSpriteColorTable[7]);
                nameKanjiPr->SetAlpha(panelAlpha);
                font->SetType(2);
                alertSE = 0;
                PC_HudBegin(2); // the HUD scale option: the party's panels, toward the bottom left
                for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                    if (ccPartyManager.memberChar[i]) {
                        cmnd = ccPartyManager.memberChar[i];
                        fcol = 0x80808080;
                        if (cmnd->condition.dead) {
                            n1 = (GetColor(menuFace[i]) >> 8) & 0xFF;
                            if (fixed) {
                                n1 -= 16;
                                if (n1 < 16) {
                                    n1 = 16;
                                }
                            }

                            fcol = n1 << 8 | 0x80 | n1 << 16;
                        }
                        else if (ccGetNowMaxColor(cmnd->GetHP(), cmnd->GetMaxHP()) == 2) {
                            n1 = ccSys->count % 28;
                            if (fixed && n1 == 0 && !alertSE) {
                                alertSE = 1;
                                ccSeOn(95);
                            }

                            if (n1 >= 14) {
                                n1 = 28 - n1;
                            }

                            n1 = n1 * 112 / 14 + 16;
                            fcol = n1 << 8 | 0x80 | n1 << 16;
                        }

                        ofsy = panelBure[i];
                        bure = 0;
                        if (ofsy != 0) {
                            bure = ofsy < 16 ? ofsy : 16;
                            if (ofsy & 1) {
                                bure = -bure;
                            }
                        }

                        flash = panelFlash[i];
                        if (flash) {
                            flash = panelFlashTbl[flash];
                        }

                        if (!imoq_hud_hidden(PC_HUD_PARTY_PANELS)) // (a UI mod draws its own: docs/ui-mods.md)
                            FacePanelDisp(
                                i * 170,
                                bure + 352,
                                panelAlpha,
                                i,
                                CharacterIDOf(cmnd),
                                cmnd->GetHP(),
                                cmnd->GetMaxHP(),
                                cmnd->GetSP(),
                                cmnd->GetMaxSP(),
                                fcol,
                                flash
                            );
                        if (!imoq_hud_hidden(PC_HUD_CONDITIONS))
                            ConditionIconDisp(cmnd, i * 170 + 12, facePanelY + bure, panelAlpha);
                    }
                }
                PC_HudEnd();
            }

            if (!compulsionGameOver) {
                int ela;
                sceVu0IVECTOR hvE;
                sceVu0FVECTOR posE;
                int tpc;
                sceVu0FVECTOR pos;

                font = flyFont;
                font->SetType(2);
                SetSpriteColor0(font, ccSpriteColorTable[2]);
                ela = (int)ccSys->count % 30;
                if (ela > 15) {
                    ela = 30 - ela;
                }

                font->SetAlpha(ela * 80 / 15 + 80);
                if (!targetForbid) {
                    hudTargets.clear();
                    for (cmnd = cmndSortRoot; cmnd; cmnd = cmnd->cmndSort) {
                        if ((cmnd->base->type & 0xE0) && !cmnd->condition.dead) {
                            hudTargets.push_back(cmnd);
                        }
                    }

                    for (int n = hudTargets.size(); n > 0; --n) {
                        cmnd = hudTargets[n - 1];
                        sceVu0CopyVector(posE, FZeroVector);
                        posE[2] = 160.0f;
                        tpc = ccCalcTagPosChar(cmnd, hvE, posE, 1);
                        if (tpc == 1 && imoq_hud_hidden(PC_HUD_ENEMY_BARS)) {
                            // (a UI mod draws its own: docs/ui-mods.md; the off-screen pointers stay)
                        }
                        else
                            if (tpc == 1) {
                            float d;
                            int a;
                            int pcnt = 0;

                            sceVu0CopyVector(pos, cmnd->pos);
                            posE[2] = 0.9f * cmnd->base->height;
                            ccCalcTagPos(pos, hvE, posE);
                            if (hvE[0] < 26) {
                                hvE[0] = 26;
                            }
                            else if (hvE[0] > 486) {
                                hvE[0] = 486;
                            }

                            if (hvE[1] < 90) {
                                hvE[1] = 90;
                            }
                            else if (hvE[1] > 436) {
                                hvE[1] = 436;
                            }

                            a = 128;
                            if (cmnd->cmndDist >= 400.0f) {
                                d = cmnd->cmndDist;
                                if (d >= 2200.0f) {
                                    a = 16;
                                }
                                else {
                                    a = (int)(112.0f * ((2200.0f - d) / 1800.0f));
                                    a += 16;
                                }
                            }

                            n0 = cmnd->GetHP() * 50 / cmnd->GetMaxHP();
                            eneLife->SetTexPos(0x54, 0x80, 1);
                            eneLife->SetTexelSize(8, 8);
                            eneLife->SetDrawSize(n0, 6.0f);
                            eneLife->SetDrawPos(hvE[0] - 20, hvE[1]);
                            eneLife->SetColor((ulong)0x80408020);
                            eneLife->SetAlpha(a * 4 / 5);
                            eneLife->MakePacket(0, 1);
                            if (n0 != 50) {
                                eneLife->SetDrawSize(50 - n0, 6.0f);
                                SetSpriteColor0(eneLife, ccSpriteColorTable[18]);
                                eneLife->SetAlpha(a * 4 / 5);
                                eneLife->MakePacket(0, 1);
                            }

                            if (cmnd->base->type & 0x60) {
                                ccEnemyParam* ep = (ccEnemyParam*)cmnd->personality;

                                pcnt = ep->PPcount;
                            }
                            else if (cmnd->base->type & 0x80) {
                                ccBossParam* ep = (ccBossParam*)cmnd->personality;

                                pcnt = ep->PPcount;
                            }

                            if (pcnt && pcnt < 240) {
                                sceVu0CopyVector(posE, FZeroVector);
                                posE[2] = 0.9f * cmnd->base->height;
                                sceVu0CopyVector(pos, cmnd->pos);
                                ccCalcTagPos(pos, hvE, posE);
                                if (hvE[1] < 94) {
                                    hvE[1] = 94;
                                }
                                else if (hvE[1] > 436) {
                                    hvE[1] = 436;
                                }

                                menuProtect->SetTexPos(0, 0xC0, 1);
                                menuProtect->SetDrawSize(96.0f, 32.0f);
                                menuProtect->SetTexelSize(128, 40);
                                SetSpriteColors(menuProtect, ccSpriteColorTable[7], ccSpriteColorTable[7], ccSpriteColorTable[7], ccSpriteColorTable[7]);
                                SetAlpha4Out(a, menuProtect);
                                SetSpritePosI(SpriteOf(menuProtect), hvE[0] - 48, hvE[1] + 8);
                                menuProtect->MakePacket(0, 1);
                            }
                        }
                        else {
                            if (tpc == 0) {
                                sceVu0FVECTOR posP;
                                float rot;

                                sceVu0CopyVector(posP, plw.pw->posP);
                                sceVu0CopyVector(posE, cmnd->posP);
                                rot = ccGetDirc(posP, posE) - activeCamPtr->rot[2];
                                hvE[0] = (int)(256.0f + -384.0f * sinf(rot));
                                hvE[1] = (int)(256.0f + -384.0f * cosf(rot));
                            }

                            if (hvE[0] < 36) {
                                hvE[0] = 36;
                            }
                            else if (hvE[0] > 476) {
                                hvE[0] = 476;
                            }

                            if (hvE[1] < 4) {
                                hvE[1] = 4;
                            }
                            else if (hvE[1] > 336) {
                                hvE[1] = 336;
                            }

                            font->SetDrawPos(hvE[0] - 25, hvE[1]);
                            font->MakePacketStr((char*)"ENEMY", 0);
                            eneLife->SetTexPos(0x9A, 0x80, 1);
                            eneLife->SetTexelSize(24, 24);
                            SetScale(eneLife, 68.0f, 24.0f);
                            eneLife->SetDrawPos(hvE[0] - 33, hvE[1] - 6);
                            SetSpriteColor0(eneLife, ccSpriteColorTable[2]);
                            eneLife->SetAlpha(80);
                            eneLife->MakePacket(0, 1);
                        }
                    }
                }
            }

            for (i = 0; i < std::ssize(protectCnt); i++) {
                if (protectCnt[i]) {
                    if (fixed) {
                        protectCnt[i]--;
                    }
                    if (!forbid) {
                        if (ccCheckTarget(protectChar[i]) && protectChar[i]->condition.dead == 0) {
                            sceVu0IVECTOR hv;
                            sceVu0FVECTOR pos;
                            sceVu0FVECTOR pos2;

                            sceVu0CopyVector(pos, FZeroVector);
                            pos[2] = 160.0f;
                            if (ccCalcTagPosChar(protectChar[i], hv, pos, 1) == 1) {
                                int a;
                                float d;

                                sceVu0CopyVector(pos2, protectChar[i]->pos);
                                pos[2] = 0.9f * protectChar[i]->base->height;
                                ccCalcTagPos(pos2, hv, pos);
                                a = 128;
                                if (protectChar[i]->cmndDist >= 400.0f) {
                                    d = protectChar[i]->cmndDist;
                                    if (d >= 2200.0f) {
                                        a = 16;
                                    }
                                    else {
                                        a = (int)(112.0f * ((2200.0f - d) / 1800.0f));
                                        a += 16;
                                    }
                                }

                                if (hv[1] < 94) {
                                    hv[1] = 94;
                                }
                                else if (hv[1] > 436) {
                                    hv[1] = 436;
                                }

                                menuProtect->SetTexPos(0x80, 0, 1);
                                menuProtect->SetDrawSize(128.0f, 40.0f);
                                menuProtect->SetTexelSize(128, 40);
                                SetSpriteColor0(menuProtect, ccSpriteColorTable[7]);
                                menuProtect->SetAlpha(a);
                                SetSpritePosI(SpriteOf(menuProtect), hv[0] - 64, hv[1] + 8);
                                menuProtect->MakePacket(protect[i], 1);
                            }
                        }
                        else {
                            protectCnt[i] = 0;
                        }
                    }
                }
            }

            font = flyFont;
            i = still ? 1 : 0;
            ccCtrlFlyFont(i);
            if (!still) {
                ccDamUprStr::CtrlAll();
                if (!imoq_hud_hidden(PC_HUD_DAMAGE))
                    if (compulsionGameOver < 2) {
                        ccDamUprStr::DrawAll();
                    }
            }

            if (InBattle(game) && !forbid) {
                ccEvent* e = eventMng;
                int st = EvStatusOf(e);
                if (!st && e->bossEntry < 0) {
                    n0 = game->inBattleCnt;
                    if (n0) {
                        if (n0 > 15) {
                            float xs;
                            float xo;

                            if (n0 > 45) {
                                n1 = (60 - n0) * 96 / 15;
                            }
                            else if (n0 > 25) {
                                n1 = 96;
                            }
                            else {
                                n1 = (n0 - 15) * 96 / 10;
                            }

                            if (n0 == 1) {
                                battleCnt = 0;
                            }

                            xs = 0.0f;
                            xo = 0.0f;
                            if (n0 > 45) {
                                xs = 0.5f;
                                for (i = 0; i < n0 - 45; i++) {
                                    xs += xs / 2.75f;
                                    xo += xs;
                                }
                            }

                            if (game->inBattle == 1) {
                                SetSpriteColor0(eneLife, ccSpriteColorTable[2]);
                                i = 0;
                            }
                            else if (game->inBattle == 2) {
                                SetSpriteColor0(eneLife, ccSpriteColorTable[17]);
                                i = 1;
                            }

                            eneLife->SetAlpha(n1);
                            eneLife->SetTexPos(0, 0xA0, 1);
                            eneLife->SetSize(144, 32);
                            eneLife->SetCenter(-92.0f, -8.0f);
                            ScaleXY(eneLife, 1.8f, 2.0f);
                            SetSpritePosF(eneLife, 256.0f - xo, 176.0f);
                            eneLife->MakePacket(0, 1);
                            eneLife->SetTexPos(0x90, 0xA0, 2);
                            eneLife->SetSize(48, 32);
                            eneLife->SetCenter(52.0f, -8.0f);
                            ScaleXY(eneLife, 1.8f, 2.0f);
                            SetSpritePosF(eneLife, 256.0f - xo, 176.0f);
                            eneLife->MakePacket(i, 1);
                            SetSpriteColor0(eneLife, ccSpriteColorTable[7]);
                            eneLife->SetCenter(0.0f, 0.0f);
                        }
                    }
                    else if (game->inBattle == 1) {
                        SetSpriteColor0(eneLife, ccSpriteColorTable[2]);
                        eneLife->SetAlpha(bc);
                        eneLife->SetTexPos(0, 0xA0, 1);
                        eneLife->SetSize(192, 32);
                        eneLife->SetCenter(-92.0f, -16.0f);
                        eneLife->Scale(1.0f);
                        SetSpritePosF(SpriteOf(eneLife), 128.0f - 256.0f * battleCnt / 48.0f, 16.0f);
                        eneLife->MakePacket(0, 1);
                        SetSpritePosF(SpriteOf(eneLife), 384.0f - 256.0f * battleCnt / 48.0f, 16.0f);
                        eneLife->MakePacket(0, 1);
                        SetSpritePosF(SpriteOf(eneLife), 640.0f - 256.0f * battleCnt / 48.0f, 16.0f);
                        eneLife->MakePacket(0, 1);
                        SetSpriteColor0(eneLife, ccSpriteColorTable[7]);
                        eneLife->SetCenter(0.0f, 0.0f);
                    }
                }
            }

            if (CheckMenuType() == -1 && !game->area && !forbid) {
                n1 = saveData->HasUnreadMail() ? 1 : 0;

                if (n1) {
                    if (mailCnt && fixed) {
                        mailCnt--;
                        if (!mailCnt) {
                            ccSeOn(3);
                        }
                    }

                    if (!mailCnt) {
                        int a;

                        menuWindow->SetType(1);
                        SetSpriteColor0(menuWindow, ccSpriteColorTable[5]);
                        a = ccSys->count % 30;
                        if (a >= 15) {
                            a = 30 - a;
                        }

                        a = a * 96 / 15 + 32;
                        menuWindow->SetAlpha(a);
                        menuWindow->SetDrawSize(14.0f, 16.0f);
                        menuWindow->SetPos(16.0f, 16.0f);
                        menuWindow->MakePacket(30, 1);
                        menuWindow->MakePacket(31, 1);
                        SetSpriteColor0(nameKanji, ccSpriteColorTable[5]);
                        nameKanji->SetAlpha(a);
                        nameKanji->SetPos(44.0f, 16.0f);
                        nameKanji->MakePacket(6, 1);
                        nameKanji->SetPos(164.0f, 16.0f);
                        nameKanji->MakePacket(7, 1);
                    }
                }
            }

            ccMsg->Disp();
            menuFade->SendPacket();
            menuKanjiPr->SendPacket();
            nameKanjiPr->SendPacket();
            menuFont->SendPacket();
            menuWindowPr->SendPacket();
            menuKanji->SendPacket();
            nameKanji->SendPacket();
            for (i = 0; i < std::ssize(settingKanjiSend); i++) {
                if (settingKanjiSend[i]) {
                    settingKanji[i]->SendPacket();
                }

                settingKanjiSend[i] = 1;
            }

            itemIcon->SendPacket();
            menuWindowA->SendPacket();
            for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                if (ccPartyManager.memberChar[i]) {
                    menuFace[i]->SendPacket();
                }
            }

            menuFace[3]->SendPacket();
            menuWindow->SendPacket();
            targetCursol->SendPacket();
            conIcon->SendPacket();
            menuMask->SendPacket();
            menuDrain->SendPacket();
            menuBg->SendPacket();
            i = still ? 1 : 0;
            ccChat->Disp(i);
            flyFont->SendPacket();
            menuProtect->SendPacket();
            eneLife->SendPacket();
            menuIcon->Trans();
            menuWin->Trans();
            if (interNoiz) {
                if (interNoiz == 2) {
                    menuNoiz->SetNoiz(12, 12, 12);
                    interNoiz = 0;
                }
                else if (interNoiz == 3) {
                    if (fixed && !(ccSys->count & 0x3F) && (!(ccSys->count & 0x7F) || (rand() & 1))) {
                        int r;
                        int g;

                        r = rand() % 10 + 10;
                        g = rand() % 10 + 15;
                        menuNoiz->SetNoiz(r, g, NoizRand());
                    }
                }
                else if (interNoiz == 4) {
                    if (fixed && !(ccSys->count & 0xF)) {
                        menuNoiz->SetNoiz(255, 255, 255);
                    }
                }
                else if (interNoiz == 5) {
                    if (fixed && !(ccSys->count & 0x1F)) {
                        if (!(ccSys->count & 0x5F) || !(rand() & 3)) {
                            int r;
                            int g;

                            r = rand() % 10 + 10;
                            g = rand() % 10 + 15;
                            menuNoiz->SetNoiz(r, g, NoizRand());
                        }
                        else {
                            menuNoiz->SetNoiz(255, 255, 255);
                        }

                        cameraShake(2, 1, 30, 2);
                    }

                    if (fixed && !(ccSys->count & 7)) {
                        ccSeOn(0x102);
                    }
                }
                else if (pgRideFlag || (!menuStatus && CheckMenuType() == -1 && !forbid && !eventMng->status)) {
                    if (fixed && !(ccSys->count & 0x3F) && !(rand() & 3)) {
                        int a = rand() % 9 + 4;
                        menuNoiz->SetNoiz(a, a, a);
                    }
                }
                else if (menu != kMenuDataDrain && menu != kMenuGtHack) {
                    menuNoiz->SetNoiz(0, 0, 0);
                }
            }

            menuNoiz->Draw();
            font = fontDef;
        }

        extern "C" {
        void SetSpritePosF(ccSprite* s, float x, float y)
        {
            s->dx = x;
            s->dy = y;
        }

        void SetSpriteColor3(ccSprite* s, ulong col)
        {
            s->color[3][0] = (col & 0xFF) | ((col & 0xFF00) << 24);
            s->color[3][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((col & 0xFF0000) >> 16);
        }

        void SetSpriteColor2(ccSprite* s, ulong col)
        {
            s->color[2][0] = (col & 0xFF) | ((col & 0xFF00) << 24);
            s->color[2][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((col & 0xFF0000) >> 16);
        }

        void SetSpriteColor1(ccSprite* s, ulong col)
        {
            s->color[1][0] = (col & 0xFF) | ((col & 0xFF00) << 24);
            s->color[1][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((col & 0xFF0000) >> 16);
        }

        void SetSpriteAlpha3(ccSprite* s, int a)
        {
            s->color[3][1] = (s->color[3][1] & 0xFF) | ((ulong)a << 32);
        }

        void SetSpriteAlpha2(ccSprite* s, int a)
        {
            s->color[2][1] = (s->color[2][1] & 0xFF) | ((ulong)a << 32);
        }

        void SetSpriteAlpha1(ccSprite* s, int a)
        {
            s->color[1][1] = (s->color[1][1] & 0xFF) | ((ulong)a << 32);
        }

        void SetSpriteAlpha0(ccSprite* s, int a)
        {
            s->color[0][1] = (s->color[0][1] & 0xFF) | ((ulong)a << 32);
        }

        void SetSpriteColors(ccSprite* s, ulong c0, ulong c1, ulong c2, ulong c3)
        {
            s->color[0][0] = (c0 & 0xFF) | ((c0 & 0xFF00) << 24);
            s->color[0][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((c0 & 0xFF0000) >> 16);
            s->color[1][0] = (c1 & 0xFF) | ((c1 & 0xFF00) << 24);
            s->color[1][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((c1 & 0xFF0000) >> 16);
            s->color[2][0] = (c2 & 0xFF) | ((c2 & 0xFF00) << 24);
            s->color[2][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((c2 & 0xFF0000) >> 16);
            s->color[3][0] = (c3 & 0xFF) | ((c3 & 0xFF00) << 24);
            s->color[3][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((c3 & 0xFF0000) >> 16);
        }

        void SetSpriteColor0(ccSprite* s, ulong col)
        {
            s->color[0][0] = (col & 0xFF) | ((col & 0xFF00) << 24);
            s->color[0][1] = (s->color[0][1] & 0xFFFFFFFF00000000) | ((col & 0xFF0000) >> 16);
        }

        void SetSpritePosI(ccSprite* s, int x, int y)
        {
            s->dx = x;
            s->dy = y;
        }
        }

        void ccMenuCtrl::SetPanelBure(int id, short bure)
        {
            if (id >= 0 && id < 3) {
                panelBure[id] = bure;
            }

            panelFlash[id] = 4;
        }

        // Menus with their own display routine
        void ccMenuCtrl::ExceptionDisp()
        {
            switch (menu) {
            case kMenuChat:
                ChatMenuDisp();
                break;
            case kMenuChat2:
                SkillMenuDisp();
                break;
            case kMenuSkill:
                SkillMenuDisp();
                break;
            case kMenuItem:
                ItemMenuDisp();
                break;
            case kMenuImportantItem:
                ImportantItemMenuDisp();
                break;
            case kMenuThrowItem:
                ThrowItemMenuDisp();
                break;
            case kMenuReplaceItem:
                ItemMenuDisp();
                break;
            case kMenuItemStatus:
                ItemStatusMenuDisp();
                break;
            case kMenuStatus:
                StatusMenuDisp();
                break;
            case kMenuEquipment:
                EquipmentMenuDisp();
                break;
            case kMenuEquipStatus:
                EquipStatusMenuDisp();
                break;
            case kMenuScreen:
                ScreenMenuDisp();
                break;
            case kMenuController:
                ControllerMenuDisp();
                break;
            case kMenuVibration:
                VibrationMenuDisp();
                break;
            case kMenuDataDrainDemo:
                DataDrainDemoMenuDisp();
                break;
            case kMenuVoice:
                VoiceMenuDisp();
                break;
            case kMenuStrwin:
                StrwinMenuDisp();
                break;
            case kMenuSound:
                SoundMenuDisp();
                break;
            case kMenuTrade:
            case kMenuTradeSub:
                TradeMenuDisp();
                break;
            case kMenuPresent:
                PresentMenuDisp();
                break;
            case kMenuSell:
                SellMenuDisp();
                break;
            case kMenuBuy:
                BuyMenuDisp();
                break;
            case kMenuRecord:
                RecordMenuDisp();
                break;
            case kMenuItemDeposit:
                ItemDepositMenuDisp();
                break;
            case kMenuItemDraw:
                ItemDrawMenuDisp();
                break;
            case kMenuFountain2:
                FountainMenuDisp2();
                break;
            case kMenuFountain3:
                FountainMenuDisp3();
                break;
            case kMenuBreeding:
                BreedingMenuDisp();
                break;
            case kMenuInu:
                InuMenuDisp();
                break;
            case kMenuGtRandom:
                GtNewMenuDisp();
                break;
            case kMenuGtNew:
                GtNewMenuDisp();
                break;
            case kMenuGtList:
                GtListMenuDisp();
                break;
            case kMenuGtRecord:
                GtRecordMenuDisp();
                break;
            case kMenuGtTown:
                GtTownMenuDisp();
                break;
            case kMenuGtHack:
                GtHackMenuDisp();
                break;
            case kMenuPartyIn:
                PartyInMenuDisp();
                break;
            case kMenuPartyInT:
                PartyInMenuDisp();
                break;
            case kMenuGtNewT:
                GtNewMenuDisp();
                break;
            case kMenuSkillT:
                SkillMenuDisp();
                break;
            case kMenuChatT:
                ChatMenuDisp();
                break;
            case kMenuAreaInfo:
                GtNewMenuDisp();
                break;
            case kMenuGusoRace:
                GusoRaceMenuDisp();
                break;
            case kMenuGusoRecord:
                GusoRecordMenuDisp();
                break;
            case kMenuRegist:
                RegistMenuDisp();
                break;
            }
        }

        // Five icons per row, growing upwards
        void ccMenuCtrl::ConditionIconDisp(ccChar * cmnd, float x, float y, int a)
        {
            int n0;
            int n1;
            ccCondition* con;
            ccBattleAbility* bta;
            ccAttribute* atr;
            ccSpcParam* sprm;
            ccEnemyParam* eprm;
            ccBossParam* bprm;
            int i;

            conIcon->SetTexPos(0, 0, 4);
            conIcon->SetDrawSize(conIconWidth, conIconHeight);
            conIcon->SetTexelSize(conIconWidth, conIconHeight);
            conIcon->SetColor(7);
            conIcon->SetAlpha(a);
            n1 = 0;
            GetCondition(cmnd, con);
            bta = 0;
            atr = 0;

            n0 = cmnd->base->type;
            if (n0 & 7) {
                sprm = (ccSpcParam*)cmnd->GetPersonality();
                bta = &sprm->temp.battleAbility;
                atr = &sprm->temp.attribute;
            }
            else if (n0 & 0x60) {
                eprm = (ccEnemyParam*)cmnd->GetPersonality();
                bta = &eprm->temp.battleAbility;
                atr = &eprm->temp.attribute;
            }
            else if (n0 & 0x80) {
                bprm = (ccBossParam*)cmnd->GetPersonality();
                bta = &bprm->temp.battleAbility;
                atr = &bprm->temp.attribute;
            }

            for (i = 0; i < 21; i++) {
                n0 = IconNo(i, con, bta, atr);
                if (n0 != -1) {
                    conIcon->SetPos(x + conIconWidth * (n1 % 5), y + (n1 / 5) * -conIconHeight);
                    conIcon->MakePacket(n0, 1);
                    n1++;
                }
            }
        }

        static inline int NameLength(int id)
        {
            return ccKanjiStrlen(ccGetCharParam(id)->base.name); // another player's too (ids from 100)
        }

        // fcol tints the portrait; fcol2 is added to every panel colour
        void ccMenuCtrl::FacePanelDisp(float x, float y, int a, int cnum, int id, int hp, int mhp, int sp, int msp, int fcol, int fcol2)
        {
            int n0;
            float hsx;

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(a);
            menuWindowPr->SetColor((ulong)(unsigned int)(fcol2 + 0x80808080));
            menuWindowPr->SetAlpha(a);
            n0 = NameLength(id);
            nameKanjiPr->SetColor(7);
            nameKanjiPr->SetAlpha(a);
            nameKanjiPr->SetPos(50.0f + x, 6.0f + y);
            nameKanjiPr->MakePacket(cnum + 2, 1);
            menuWindowPr->SetPos(x, y);
            menuWindowPr->DispTarget(n0, 1);
            hsx = 74.0f + x;
            menuWindowPr->SetTexPos(0x44, 0x80, 2);
            menuWindowPr->SetTexelSize(8, 16);
            menuWindowPr->SetDrawSize(8.0f, 25.0f);
            menuWindowPr->OnCtrl(0x20);
            menuWindowPr->SetPos(hsx, 6.0f + (24.0f + y));
            menuWindowPr->MakePacket(1, 1);
            menuWindowPr->SetPos(10.0f + hsx, 6.0f + (52.0f + y));
            menuWindowPr->MakePacket(1, 1);
            menuWindowPr->OffCtrl(0x20);
            menuWindowPr->SetDrawSize(80.0f, 25.0f);
            menuWindowPr->SetPos(8.0f + hsx, 6.0f + (24.0f + y));
            menuWindowPr->MakePacket(0, 1);
            menuWindowPr->SetDrawSize(60.0f, 25.0f);
            menuWindowPr->SetPos(8.0f + (10.0f + hsx), 6.0f + (52.0f + y));
            menuWindowPr->MakePacket(0, 1);
            menuWindowPr->SetDrawSize(8.0f, 25.0f);
            menuWindowPr->SetPos(80.0f + (8.0f + hsx), 6.0f + (24.0f + y));
            menuWindowPr->MakePacket(1, 1);
            menuWindowPr->SetPos(60.0f + (8.0f + (10.0f + hsx)), 6.0f + (52.0f + y));
            menuWindowPr->MakePacket(1, 1);
            menuWindowPr->SetTexPos(0, 0x80, 1);
            menuWindowPr->SetDrawSize(84.0f, 16.0f);
            menuWindowPr->SetTexelSize(84, 16);
            menuWindowPr->SetPos(6.0f + hsx, 24.0f + y);
            menuWindowPr->MakePacket(0, 1);
            menuWindowPr->SetPos(6.0f + hsx, 52.0f + y);
            menuWindowPr->MakePacket(1, 1);
            menuWindowPr->SetTexPos(0x54, 0x80, 1);
            menuWindowPr->SetTexelSize(8, 8);
            n0 = PS2_DIV(hp * 56, mhp); // (as ccGetNowMaxColor: a maximum of 0)
            menuWindowPr->SetDrawSize(n0, 8.0f);
            menuWindowPr->SetPos(84.0f + (6.0f + hsx) - 56.0f - 2.0f, 4.0f + (24.0f + y));
            menuWindowPr->SetColor((ulong)(unsigned int)(fcol2 + 0x80508030));
            menuWindowPr->SetAlpha(a);
            menuWindowPr->MakePacket(0, 1);
            if (n0 < 56) {
                menuWindowPr->SetDrawSize(56 - n0, 8.0f);
                menuWindowPr->SetColor(18);
                menuWindowPr->SetAlpha(a);
                menuWindowPr->MakePacket(0, 1);
            }

            n0 = PS2_DIV(sp * 56, msp);
            menuWindowPr->SetDrawSize(n0, 8.0f);
            menuWindowPr->SetPos(84.0f + (6.0f + hsx) - 56.0f - 2.0f, 4.0f + (52.0f + y));
            menuWindowPr->SetColor((ulong)(unsigned int)(fcol2 + 0x80805030));
            menuWindowPr->SetAlpha(a);
            menuWindowPr->MakePacket(0, 1);
            if (n0 < 56) {
                menuWindowPr->SetDrawSize(56 - n0, 8.0f);
                menuWindowPr->SetColor(18);
                menuWindowPr->SetAlpha(a);
                menuWindowPr->MakePacket(0, 1);
            }

            menuWindowPr->SetColor(7);
            font->SetType(2);
            font->SetColor(ccGetNowMaxColor(hp, mhp));
            font->SetAlpha(a);
            n0 = std::max(2, imoq::DecimalDigits(mhp));
            font->ccSprite::SetPos(16.0f + (6.0f + hsx) - 10.0f * (n0 - 2), 38.0f + y);
            font->MakeNum(0, n0, hp);
            font->MakePacketStr((char*)menuSlashStr, 0);
            font->MakeNum(0, n0, mhp);
            font->SetColor(ccGetNowMaxColor(sp, msp));
            font->SetAlpha(a);
            n0 = std::max(2, imoq::DecimalDigits(msp));
            font->ccSprite::SetPos(16.0f + (6.0f + hsx) - 10.0f * (n0 - 2), 66.0f + y);
            font->MakeNum(0, n0, sp);
            font->MakePacketStr((char*)menuSlashStr, 0);
            font->MakeNum(0, n0, msp);
            menuFace[cnum]->SetColor((ulong)(fcol + fcol2));
            menuFace[cnum]->SetAlpha(a);
            menuFace[cnum]->SetPos(x, y);
            menuFace[cnum]->SetTexelSize(96, 96);
            menuFace[cnum]->SetDrawSize(96.0f, 96.0f);
            menuFace[cnum]->MakePacket(0, 1);
        }
        // Class, level, EXP and GP; wf draws the frame
        void ccMenuCtrl::LevelDisp(float x, float y, int cnum, int wf)
        {
            ccSpcParam* p;
            ccCharBaseParam* b;
            char str[177];
            int clm;
            int n;
            p = ccGetCharParam(cnum);
            b = &p->base;

            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->ctrl |= 0x10;

            imoq::CopyText(str, statusMenuStr[0]);
            ccKanjiStrcat(str, ccKanjiStrSeparate(statusClassStr, p->job), 16);
            settingKanji[0]->Extract(str);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(kanjiAlpha);

            if (wf) {
                menuWindow->SetPos(x, y);
                menuWindow->DispSquare(11, 3, 0);
            }

            x += 10.0f;
            y += 8.0f;

            settingKanji[0]->SetPos(x, y);
            settingKanji[0]->MakePacket(0, 1);
            font->ccSprite::SetPos(52.0f + x, y);
            clm = imoq::DecimalDigits(b->level);
            font->MakeNum(0, clm, b->level);

            y += 17.0f;
            settingKanji[0]->SetPos(x, y);
            settingKanji[0]->MakePacket(1, 1);
            font->ccSprite::SetPos(52.0f + x, y);
            if (b->exp >= 100) {
                clm = 3;
            }
            else if (b->exp >= 10) {
                clm = 2;
            }
            else {
                clm = 1;
            }
            font->MakeNum(0, clm, b->exp);
            font->MakePacketStr((char*)"/1000", 0);

            y += 17.0f;
            settingKanji[0]->SetPos(x, y);
            settingKanji[0]->MakePacket(2, 1);
            font->ccSprite::SetPos(52.0f + x, y);
            n = b->gold;
            clm = 1;
            while (n) {
                n /= 10;
                if (n) {
                    clm++;
                }
            }
            font->MakeNum(0, clm, b->gold);
            font->MakePacketStr((char*)"GP", 0);

            y += 17.0f;
            settingKanji[0]->SetPos(x, y);
            settingKanji[0]->MakePacket(3, 1);

            settingKanji[0]->SetPos(56.0f + x, y);

            settingKanji[0]->MakePacket(4, 1);
        }

        // Tinted against the second set when given
        void
        ccMenuCtrl::ParameterDisp(float x, float y, ccBattleAbility* btr, ccBattleAbility* bto, ccAttribute* atr, ccAttribute* ato, ccTolerance* tor, ccTolerance* too)
        {
            int i;
            float xb;
            float yb;
            char str[177];
            if (!bto) {
                bto = btr;
            }
            if (!ato) {
                ato = atr;
            }
            if (!too) {
                too = tor;
            }

            xb = 10.0f + x;
            x = xb;
            yb = 18.0f + y;

            imoq::CopyText(str, statusMenuStr[1]);
            settingKanji[1]->Extract(str);
            settingKanji[1]->SetColor(17);
            settingKanji[1]->SetAlpha(kanjiAlpha);

            settingKanji[1]->SetClm(16, 0, 0, 1);
            settingKanji[1]->SetPos(x, y);
            settingKanji[1]->MakePacket(0, 1);
            settingKanji[1]->SetPos(80.0f + (46.0f + x), y);
            settingKanji[1]->MakePacket(1, 1);
            settingKanji[1]->SetPos(84.0f + (46.0f + (80.0f + (46.0f + x))), y);
            settingKanji[1]->MakePacket(6, 1);

            settingKanji[1]->SetColor(7);
            settingKanji[1]->SetAlpha(kanjiAlpha);

            y = yb;
            for (i = 0; i < 4; i++) {
                settingKanji[1]->SetPos(x - 1.0f, y + 17.0f * i);
                settingKanji[1]->MakePacket(i + 2, 1);
            }

            x += 48.0f;
            font->SetAlpha(alpha);
            font->SetColor(ccGetParamColor(btr->pAtk, bto->pAtk));
            font->ccSprite::SetPos(x, yb);
            i = btr->pAtk;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->pDef, bto->pDef));
            font->ccSprite::SetPos(x, 17.0f + yb);
            i = btr->pDef;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->pHit, bto->pHit));
            font->ccSprite::SetPos(x, 34.0f + yb);
            i = btr->pHit;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->pEva, bto->pEva));
            font->ccSprite::SetPos(x, 51.0f + yb);
            i = btr->pEva;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);

            x += 78.0f;

            y = yb;
            for (i = 0; i < 4; i++) {
                settingKanji[1]->SetPos(x - 1.0f, y + 17.0f * i);
                settingKanji[1]->MakePacket(i + 2, 1);
            }

            x += 48.0f;
            font->SetColor(ccGetParamColor(btr->mAtk, bto->mAtk));
            font->ccSprite::SetPos(x, yb);
            i = btr->mAtk;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->mDef, bto->mDef));
            font->ccSprite::SetPos(x, 17.0f + yb);
            i = btr->mDef;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->mHit, bto->mHit));
            font->ccSprite::SetPos(x, 34.0f + yb);
            i = btr->mHit;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(btr->mEva, bto->mEva));
            font->ccSprite::SetPos(x, 51.0f + yb);
            i = btr->mEva;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);

            x += 82.0f;

            itemIcon->SetTexPos(0, 320, 9);
            itemIcon->SetSize(14, 16);

            itemIcon->SetPos(x, yb);
            itemIcon->MakePacket(0, 1);
            itemIcon->SetPos(x, 17.0f + yb);
            itemIcon->MakePacket(1, 1);
            itemIcon->SetPos(x, 34.0f + yb);
            itemIcon->MakePacket(2, 1);
            itemIcon->SetPos(x, 51.0f + yb);
            itemIcon->MakePacket(3, 1);

            x += 8.0f;
            font->SetColor(ccGetParamColor(atr->soil, ato->soil));
            font->ccSprite::SetPos(x, yb);
            i = atr->soil;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(atr->water, ato->water));
            font->ccSprite::SetPos(x, 17.0f + yb);
            i = atr->water;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(atr->fire, ato->fire));
            font->ccSprite::SetPos(x, 34.0f + yb);
            i = atr->fire;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(atr->wind, ato->wind));
            font->ccSprite::SetPos(x, 51.0f + yb);
            i = atr->wind;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);

            x += 84.0f;

            itemIcon->SetPos(x, yb);
            itemIcon->MakePacket(4, 1);
            itemIcon->SetPos(x, 17.0f + yb);
            itemIcon->MakePacket(5, 1);

            itemIcon->SetPos(x, 34.0f + yb);
            itemIcon->MakePacket(6, 1);
            itemIcon->SetPos(x, 51.0f + yb);
            itemIcon->MakePacket(7, 1);

            x += 8.0f;
            font->SetColor(ccGetParamColor(atr->thunder, ato->thunder));
            font->ccSprite::SetPos(x, yb);
            i = atr->thunder;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(atr->dark, ato->dark));
            font->ccSprite::SetPos(x, 17.0f + yb);
            i = atr->dark;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);

            font->SetColor(ccGetParamColor(tor->spirit, too->spirit));
            font->ccSprite::SetPos(x, 34.0f + yb);
            i = tor->spirit;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
            font->SetColor(ccGetParamColor(tor->body, too->body));
            font->ccSprite::SetPos(x, 51.0f + yb);
            i = tor->body;
            if (i < 0) {
                i -= 9;
            }
            font->MakeSignedNum(3, i / 10);
        }

        // sklist: (skill, colour) pairs; eight per column
        void ccMenuCtrl::SkillDisp(float x, float y, short* sklist)
        {
            char str[177];
            int kn;
            int ski;
            int i;

            x += 10.0f;

            imoq::CopyText(str, statusMenuStr[2]);
            settingKanji[2]->Extract(str);
            settingKanji[2]->SetColor(17);
            settingKanji[2]->SetAlpha(kanjiAlpha);

            settingKanji[2]->SetClm(16, 0, 0, 1);
            settingKanji[2]->SetPos(x, y);
            settingKanji[2]->MakePacket(0, 1);

            y += 18.0f;

            kn = 0;
            ski = 3;
            settingKanji[3]->SetClm(16, 0, 0, 1);
            settingKanji[4]->SetClm(16, 0, 0, 1);
            str[0] = 0;
            for (i = 0; i < 20; i++) {
                if (sklist[i * 2] >= 0) {
                    ccKanjiStrcat(str, ccGetSkillParam(sklist[i * 2])->name, 16);
                    settingKanji[ski]->SetColor(sklist[i * 2 + 1]);
                    settingKanji[ski]->SetAlpha(kanjiAlpha);
                    settingKanji[ski]->SetPos(x + (ski - 3) * 126, y + (kn % 8) * 17);
                    settingKanji[ski]->MakePacket(kn, 1);

                    kn++;
                    if (kn >= 8) {
                        settingKanji[ski]->Extract(str);
                        str[0] = 0;
                        kn = 0;
                        ski++;
                    }
                    if (ski >= 5) {
                        break;
                    }
                }
            }
            if (kn) {
                settingKanji[ski]->Extract(str);
            }
        }

        // Either condition may be null
        void ccMenuCtrl::BeffDisp(float x, float y, ccCondition* cono, ccCondition* con)
        {
            ccBattleEffect bef;
            ccBattleEffect* befp;
            ccBattleEffect befo;
            ccBattleEffect* befop;
            befp = 0;
            befop = 0;

            if (cono) {
                befop = &befo;
                befo.drainHP = cono->drainHP;
                befo.drainSP = cono->drainSP;
                befo.critical = cono->critical;
                befo.dying = cono->dying;
                befo.invincible = cono->invincible;
            }

            if (con) {
                befp = &bef;
                bef.drainHP = con->drainHP;
                bef.drainSP = con->drainSP;
                bef.critical = con->critical;
                bef.dying = con->dying;
                bef.invincible = con->invincible;
            }

            BeffDisp(x, y, befop, befp);
        }

        // Old-only effects draw as lost, new-only as gained
        void ccMenuCtrl::BeffDisp(float x, float y, ccBattleEffect* cono, ccBattleEffect* con)
        {
            char str[177];
            int kn;
            int col;

            x += 10.0f;

            imoq::CopyText(str, statusMenuStr[3]);
            settingKanji[5]->SetColor(17);
            settingKanji[5]->SetAlpha(kanjiAlpha);
            settingKanji[5]->SetClm(16, 0, 0, 1);
            settingKanji[5]->SetPos(x, y);
            settingKanji[5]->MakePacket(0, 1);

            y += 18.0f;

            settingKanji[5]->SetClm(16, 0, 0, 1);

            kn = 0;

            if ((con && con->drainHP) || cono->drainHP) {
                ccKanjiStrcat(str, ccKanjiStrSeparate(statusBeffStr[0], 3), 16);

                if (cono->drainHP) {
                    if (!con || con->drainHP) {
                        col = 7;
                    }
                    else {
                        col = 23;
                    }
                }
                else {
                    col = 20;
                }
                settingKanji[5]->SetColor(col);
                settingKanji[5]->SetAlpha(kanjiAlpha);
                settingKanji[5]->SetPos(x + kn / 3 * 126, y + kn % 3 * 17);
                settingKanji[5]->MakePacket(kn + 1, 1);
                kn++;
            }
            if ((con && con->drainSP) || cono->drainSP) {
                ccKanjiStrcat(str, ccKanjiStrSeparate(statusBeffStr[1], 3), 16);

                if (cono->drainSP) {
                    if (!con || con->drainSP) {
                        col = 7;
                    }
                    else {
                        col = 23;
                    }
                }
                else {
                    col = 20;
                }
                settingKanji[5]->SetColor(col);
                settingKanji[5]->SetAlpha(kanjiAlpha);
                settingKanji[5]->SetPos(x + kn / 3 * 126, y + kn % 3 * 17);
                settingKanji[5]->MakePacket(kn + 1, 1);
                kn++;
            }
            if ((con && con->critical) || cono->critical) {
                ccKanjiStrcat(str, ccKanjiStrSeparate(statusBeffStr[2], 3), 16);

                if (cono->critical) {
                    if (!con || con->critical) {
                        col = 7;
                    }
                    else {
                        col = 23;
                    }
                }
                else {
                    col = 20;
                }
                settingKanji[5]->SetColor(col);
                settingKanji[5]->SetAlpha(kanjiAlpha);
                settingKanji[5]->SetPos(x + kn / 3 * 126, y + kn % 3 * 17);
                settingKanji[5]->MakePacket(kn + 1, 1);
                kn++;
            }
            if ((con && con->dying) || cono->dying) {
                ccKanjiStrcat(str, ccKanjiStrSeparate(statusBeffStr[3], 3), 16);

                if (cono->dying) {
                    if (!con || con->dying) {
                        col = 7;
                    }
                    else {
                        col = 23;
                    }
                }
                else {
                    col = 20;
                }
                settingKanji[5]->SetColor(col);
                settingKanji[5]->SetAlpha(kanjiAlpha);
                settingKanji[5]->SetPos(x + kn / 3 * 126, y + kn % 3 * 17);
                settingKanji[5]->MakePacket(kn + 1, 1);
                kn++;
            }
            if ((con && con->invincible) || cono->invincible) {
                ccKanjiStrcat(str, ccKanjiStrSeparate(statusBeffStr[4], 3), 16);

                if (cono->invincible) {
                    if (!con || con->invincible) {
                        col = 7;
                    }
                    else {
                        col = 23;
                    }
                }
                else {
                    col = 20;
                }
                settingKanji[5]->SetColor(col);
                settingKanji[5]->SetAlpha(kanjiAlpha);
                settingKanji[5]->SetPos(x + kn / 3 * 126, y + kn % 3 * 17);
                settingKanji[5]->MakePacket(kn + 1, 1);
                kn++;
            }

            settingKanji[5]->Extract(str);
        }

        void ccMenuCtrl::StillOff()
        {
            still = 0;
            fontOnFlip();
            menuLayer->OnFlipExcept();
        }

        // Freezes the scene behind the menu
        void ccMenuCtrl::StillOn()
        {
            still = 1;
            fontOffFlip();
            menuLayer->OffFlipExcept();
            DecFlip(menuNoiz->noizLayer);
            DecFlip(&ccSys->stillLayer);
            DecFlip(game->layer);
        }

        void ccMenuCtrl::OpenMenu(int t)
        {
            openReqNum = -1;
            menuNext = t;
            menu = t;
            menuList[menu].prev = -1;
            menuStatus = 1;
            panelStatus = 3;
            proccess = 0;
            waitCount = 0;
            reverseHead = 0;
            exceptionDisp = 0;
            if (mode == 0 && !still) {
                ccSleepAllThread();
                StillOn();
            }
            if (t != kMenuPersonalT && t != kMenuGateT && t != kMenuPersonalTS && t != kMenuChatT && t != kMenuItemBoxT && t != kMenuItemBoxT2) {
                ccSeOn(16);
            }

            menuWindow->InitCursol(0);
            menuWindowPr->InitCursol(0);
        }

        // OpenMenu without the window animation
        void ccMenuCtrl::OpenMenuNWD(int t)
        {
            openReqNum = -1;
            menuNext = t;
            menu = t;
            menuList[menu].prev = -1;
            panelStatus = 3;
            proccess = 0;
            waitCount = 0;
            reverseHead = 0;
            exceptionDisp = 0;
            if (mode == 0 && !still) {
                ccSleepAllThread();
                StillOn();
            }

            menuWindow->InitCursol(0);
            menuWindowPr->InitCursol(0);
        }

        void ccMenuCtrl::CloseMenu()
        {
            menuNext = -1;
            menuStatus = 3;
            bgStatus = 3;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
            }
            else {
                Disp();
                ccBreathThread(1);
            }
            firstTime = 0;
        }

        void ccMenuCtrl::CloseMenuDisp()
        {
            menuStatus = 3;
            bgStatus = 3;
            panelStatus = 1;
            panelAlpha = -24;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
            }
            else {
                Disp();
                ccBreathThread(1);
            }
        }

        // Opens the selected entry; closes if the event forbids it
        void ccMenuCtrl::ChangeMenu()
        {
            int ev;
            menuNext = SelectedEntry(&menuList[menu]);

            ev = -1;
            switch (menuNext) {
            case 10:
                ev = 14;
                break;
            }
            if (eventMng->CheckOperate(ev, 0)) {
                if (menuNext != -1) {
                    menuList[menuNext].prev = menu;
                    proccess = 0;
                    waitCount = 0;
                }
                menuStatus = 3;
                firstTime = 0;
            }
            else {
                CloseMenu();
            }

            menuWindow->InitCursol(1);
            menuWindowPr->InitCursol(1);
        }

        void ccMenuCtrl::ChangeMenu(int m)
        {
            menuNext = m;
            menuList[menuNext].prev = menu;

            proccess = 0;
            waitCount = 0;

            menuStatus = 3;
            firstTime = 0;

            menuWindow->InitCursol(1);
            menuWindowPr->InitCursol(1);
        }

        // 92 means a menu change is pending
        int ccMenuCtrl::CheckMenuType()
        {
            return menu != menuNext ? 92 : menu;
        }

// lim: bit 1 clamps row, bit 0 page; af restarts the help fade
// Returns bit 0 = row moved, bit 1 = page moved
        int PC_CursorRowAt(float x, float y, int sn, int kmin, int kmax); // menuwin.cpp
#define PC_WHEEL(dir) PC_WheelStep(dir) // (the mouse wheel steps through a list, pc_input.h)
        // A list with the mouse (Select, SelectScr): the row under the pointer (found from where the
        // cursor was drawn) becomes the selection, a click on one is OK, the right button is Cancel.
        // first..last: the selections shown.
        static void PC_MenuPointer(ccMenuList * ml, int first, int last)
        {
            float x, y;
            int sel = ml->select;
            int n = -1;
            if (PC_PointerMoved(&x, &y)) {
                int k = PC_CursorRowAt(x, y, sel, first - sel, last - sel);
                if (k != -10000) {
                    n = sel + k;
                }
            }
            int click = 0;
            if (PC_PointerClicked(&x, &y)) {
                int k = PC_CursorRowAt(x, y, sel, first - sel, last - sel);
                if (k != -10000) {
                    n = sel + k;
                    click = 1;
                }
            }
            if (n >= 0 && n != ml->select) {
                ml->select = n;
                ccSeOn(17);
            }
            if (click) {
                PC_PadPress(saveData->assignPADok);
            }
            PC_BackToCancel(saveData->assignPADcancel);
        }
        int ccMenuCtrl::Select(int pn, int lim, int af)
        {
            ccMenuList* ml;
            int ret;
            int msn;
            int mpn;

            ml = &menuList[menu];
            ret = 0;
            if (ml->y > 0) {
                PC_MenuPointer(ml, 0, ml->y - 1);
            }

            msn = ml->select;
            mpn = ml->page;
            if (ml->y > 0) {
                if ((ccSys->pad[0].repeat & 0x1000) || PC_WHEEL(-1)) {
                    ml->select--;
                    if (ml->select < 0) {
                        if (lim & 2) {
                            ml->select = 0;
                        }
                        else {
                            ml->select = ml->y - 1;
                            ret = 1;
                            ccSeOn(17);
                        }
                    }
                    else {
                        ret = 1;
                        ccSeOn(17);
                    }
                }
                else if ((ccSys->pad[0].repeat & 0x4000) || PC_WHEEL(1)) {
                    ml->select++;
                    if (ml->select >= ml->y) {
                        if (lim & 2) {
                            ml->select = ml->y - 1;
                        }
                        else {
                            ml->select = 0;
                            ret = 1;
                            ccSeOn(17);
                        }
                    }
                    else {
                        ret = 1;
                        ccSeOn(17);
                    }
                }
            }

            if (ml->select >= ml->y) {
                ml->select = ml->y - 1;
            }

            if (ml->select < 0) {
                ml->select = 0;
            }

            if (af && msn != ml->select) {
                SetKanjiAlpha(ccMsg, -32);
            }

            if (pn < 2) {
                return ret;
            }

            if (ccSys->pad[0].repeat & 0x8004) {
                ml->page--;
                if (ml->page < 0) {
                    if (lim & 1) {
                        ml->page = 0;
                    }
                    else {
                        ml->page = pn - 1;
                        kanjiAlpha = -24;
                        ret |= 2;
                        ccSeOn(17);
                    }
                }
                else {
                    kanjiAlpha = -24;
                    ret |= 2;
                    ccSeOn(17);
                }
            }
            else if (ccSys->pad[0].repeat & 0x2008) {
                ml->page++;
                if (ml->page >= pn) {
                    if (lim & 1) {
                        ml->page = pn - 1;
                    }
                    else {
                        ml->page = 0;
                        kanjiAlpha = -24;
                        ret |= 2;
                        ccSeOn(17);
                    }
                }
                else {
                    kanjiAlpha = -24;
                    ret |= 2;
                    ccSeOn(17);
                }
            }

            if (af && mpn != ml->page) {
                SetKanjiAlpha(ccMsg, -32);
            }

            return ret;
        }

        // Scrolling Select; ofs keeps rows above the cursor visible
        int ccMenuCtrl::SelectScr(int pn, int lim, int ofs)
        {
            ccMenuList* ml;
            int ret;
            int msn;
            int mpn;
            int sel;

            ml = &menuList[menu];
            ret = 0;
            {
                int last = ml->dy + ml->y - 1;
                if (last > ml->my - 1) {
                    last = ml->my - 1;
                }
                PC_MenuPointer(ml, ml->dy, last);
            }
            msn = ml->select;
            mpn = ml->page;
            if ((ccSys->pad[0].repeat & 0x1000) || PC_WHEEL(-1)) {
                ret = 1;
                ml->select--;
                ccSeOn(17);
            }
            else if ((ccSys->pad[0].repeat & 0x4000) || PC_WHEEL(1)) {
                ret = 1;
                ml->select++;
                ccSeOn(17);
            }

            if (ml->select < 0) {
                if (lim & 2) {
                    ml->select = 0;
                }
                else {
                    ml->select = ml->my - 1;
                }
            }
            else if (ml->select >= ml->my) {
                if (lim & 2) {
                    ml->select = ml->my - 1;
                }
                else {
                    ml->select = 0;
                }
            }

            sel = ml->select - ofs;
            if (sel < 0) {
                sel = 0;
            }

            if (sel < ml->dy) {
                ml->dy = sel;
            }
            else if (sel >= ml->dy + ml->y) {
                ml->dy = sel - (ml->y - 1);
            }

            if (msn != ml->select) {
                SetKanjiAlpha(ccMsg, -32);
            }

            if (pn < 2) {
                return ret;
            }

            if (ccSys->pad[0].repeat & 0x8004) {
                ret |= 2;
                ml->page--;
                ccSeOn(17);
            }
            else if (ccSys->pad[0].repeat & 0x2008) {
                ret |= 2;
                ml->page++;
                ccSeOn(17);
            }

            if (ml->page < 0) {
                if (lim & 1) {
                    ml->page = 0;
                }
                else {
                    ml->page = pn - 1;
                }
            }
            else if (ml->page >= pn) {
                if (lim & 1) {
                    ml->page = pn - 1;
                }
                else {
                    ml->page = 0;
                }
            }

            if (mpn != ml->page) {
                SetKanjiAlpha(ccMsg, -32);
            }

            return ret;
        }

        // lim: bit 0 clamps x, bit 1 clamps y
        // Returns bit 0 = vertical move, bit 1 = horizontal move
        int ccMenuCtrl::SelectXY(int x0, int x1, int y0, int y1, int lim, int xs, int ys)
        {
            ccMenuList* ml = &menuList[menu];
            int ret = 0;
            if (ccSys->pad[0].repeat & 0x4000) {
                ret = 1;
                ccSeOn(17);
                ml->sy += ys;
                if (ml->sy > y1) {
                    if (lim & 2) {
                        ml->sy = y1;
                    }
                    else {
                        ml->sy = y0;
                    }
                }
            }
            else if (ccSys->pad[0].repeat & 0x1000) {
                ret = 1;
                ccSeOn(17);
                ml->sy -= ys;
                if (ml->sy < y0) {
                    if (lim & 2) {
                        ml->sy = y0;
                    }
                    else {
                        ml->sy = y1;
                    }
                }
            }
            if (ccSys->pad[0].repeat & 0x2000) {
                ret |= 2;
                ccSeOn(17);
                ml->sx += xs;
                if (ml->sx > x1) {
                    if (lim & 1) {
                        ml->sx = x1;
                    }
                    else {
                        ml->sx = x0;
                    }
                }
            }
            else if (ccSys->pad[0].repeat & 0x8000) {
                ret |= 2;
                ccSeOn(17);
                ml->sx -= xs;
                if (ml->sx < x0) {
                    if (lim & 1) {
                        ml->sx = x0;
                    }
                    else {
                        ml->sx = x1;
                    }
                }
            }
            return ret;
        }

        void ccMenuCtrl::SetMenuFace(int code)
        {
            int num;
            const char* const* strC;
            num = ccPartyManager.CheckMemberID(code);
            if (num != -1) {
                strC = ccCheckMenuFaceName(code);
                if (strC) {
                    menuFace[num]->SetTex(strC[0], strC[1], 1);
                }
            }
        }

        // Breeders use a fixed camera per server
        void ccMenuCtrl::SetMerchantCamera()
        {
            MenuCameraScratch* s;
            s = static_cast<MenuCameraScratch*>(ccSpadAlloc(sizeof(MenuCameraScratch)));

            changeCamera(3);
            if (cmndTarget->GetType() & 0x08000000) {
                cameraSetView(breederCamView[game->server - 1], camID);
                cameraSetPos(breederCamPos[game->server - 1], camID);
                cameraGetRot(s->dirc, camID);
                cameraSetRot(s->dirc, camID);
            }
            else {
                sceVu0CopyVector(s->view, cmndTarget->pos);
                s->view[2] += 100.0f;
                cameraSetView(s->view, camID);

                sceVu0CopyVector(s->dirc, cmndTarget->dirc);
                s->dirc[1] -= 0.1308997f;
                s->dirc[2] -= 1.3707963f;
                if (s->dirc[2] < -3.1415927f) {
                    s->dirc[2] += 6.2831855f;
                }
                else if (s->dirc[2] > 3.1415927f) {
                    s->dirc[2] -= 6.2831855f;
                }
                s->pos[0] = 500.0f;
                s->pos[1] = 0.0f;
                s->pos[2] = 0.0f;
                s->pos[3] = 1.0f;
                sceVu0UnitMatrix(s->m);
                sceVu0RotMatrixX(s->m, s->m, s->dirc[0]);
                sceVu0RotMatrixY(s->m, s->m, s->dirc[1]);
                sceVu0RotMatrixZ(s->m, s->m, s->dirc[2]);
                sceVu0ApplyMatrix(s->pos, s->m, s->pos);
                sceVu0AddVector(s->pos, s->pos, s->view);
                cameraSetPos(s->pos, camID);
                cameraGetRot(s->dirc, camID);
                cameraSetRot(s->dirc, camID);
            }

            ccSpadFree(s);
        }

        // 240 behind the player, turned 12 degrees aside
        void ccMenuCtrl::SetFountainCamera()
        {
            MenuCameraScratch* s;
            float dirc;

            s = static_cast<MenuCameraScratch*>(ccSpadAlloc(sizeof(MenuCameraScratch)));
            changeCamera(3);
            sceVu0CopyVector(s->view, cmndTargetPrev->pos);
            s->view[2] += 100.0f;
            if (s->view[2] < 0.0f) {
                s->view[2] = 0.0f;
            }
            else if (s->view[2] > 800.0f) {
                s->view[2] = 800.0f;
            }

            sceVu0CopyVector(s->pos, plw.pw->pos);
            s->pos[2] += 100.0f;
            ZERO_VECTOR(s->dirc);
            s->dirc[0] = 240.0f;
            dirc = atan2f(s->pos[1] - s->view[1], s->pos[0] - s->view[0]) - 0.20943952f;
            if (dirc < -3.1415927f) {
                dirc += 6.2831855f;
            }

            sceVu0UnitMatrix(s->m);
            sceVu0RotMatrixZ(s->m, s->m, dirc);
            sceVu0ApplyMatrix(s->dirc, s->m, s->dirc);
            sceVu0AddVector(s->pos, s->pos, s->dirc);
            cameraSetView(s->view, camID);
            cameraSetPos(s->pos, camID);
            cameraGetRot(s->dirc, camID);
            cameraSetRot(s->dirc, camID);
            ccSpadFree(s);
        }

        // Protect marker pn on c for 60 frames
        void ccMenuCtrl::SetProtect(int pn, ccChar* c)
        {
            int i;

            if (!c->condition.dead) {
                for (i = 0; i < std::ssize(protectCnt); i++) {
                    if (!protectCnt[i]) {
                        protectCnt[i] = 60;
                        protect[i] = pn;
                        protectChar[i] = c;
                        break;
                    }
                }
            }
        }

        // ca: 0 physical, 1 magic, 2 recovery, 3 buff, 4 debuff, 5 data drain
        void ccMenuCtrl::SetSkillList(int sid, int ca, short* sklist, int flag)
        {
            ccSkillList sl;
            ccSkillParam* skp;
            int sn;
            sl = saveData->GetSkillList(sid);

            sn = 0;

            if (ca == 5) {
                int i;
                int de;
                for (i = 0; i < std::ssize(sl); i++) {
                    sklist[i] = -1;
                    if (sl[i] >= 2 && sl[i] < 6) {
                        sn++;
                    }
                }

                if (sn) {
                    de = saveData->GetDrainEvolution();
                    sn = 0;
                    sklist[sn] = 2;
                    sn++;
                    if (de >= 9) {
                        sklist[sn] = 3;
                        sn++;
                    }
                    if (de >= 10) {
                        sklist[2] = 4;
                        sn++;
                    }
                    if (de >= 11) {
                        sklist[3] = 5;
                        sn++;
                    }
                }
            }
            else {
                int i;
                for (i = 0; i < std::ssize(sl); i++) {
                    sklist[i] = -1;
                    if (sl[i] >= 0) {
                        skp = ccGetSkillParam(sl[i]);
                        switch (ca) {
                        case 0:

                            if (skp->type & 1) {
                                sklist[sn] = sl[i];
                                sn++;
                            }
                            break;
                        case 1:

                            if ((skp->type & 2) && !(skp->type & 0x10000) && !(skp->type & 0x20000) && !(skp->type & 0x40000) && (sl[i] < 2 || sl[i] > 5)) {
                                sklist[sn] = sl[i];
                                sn++;
                            }
                            break;
                        case 2:

                            if ((skp->type & 0x40000) || (sl[i] >= 178 && sl[i] < 181)) {
                                sklist[sn] = sl[i];
                                sn++;
                            }
                            break;
                        case 3:

                            if ((skp->type & 0x10000) && (sl[i] < 178 || sl[i] > 180)) {
                                sklist[sn] = sl[i];
                                sn++;
                            }
                            break;
                        case 4:

                            if (skp->type & 0x20000) {
                                sklist[sn] = sl[i];
                                sn++;
                            }
                            break;
                        }
                    }
                }
            }

            if (flag) {
                ccMenuList* ml;
                int sel;
                ml = &menuList[menu];
                ml->my = sn;
                if (ml->my <= 0) {
                    ml->my = 1;
                }
                sel = ml->select - ml->dy;
                if (ml->my - ml->y < ml->dy) {
                    ml->dy = ml->my - ml->y;
                    if (ml->dy < 0) {
                        ml->dy = 0;
                    }
                }
                ml->select = ml->dy + sel;
                if (ml->select > ml->my - 1) {
                    ml->select = ml->my - 1;
                }
                else if (ml->select < 0) {
                    ml->select = 0;
                }
            }
        }

        // ca selects usable items, one equipment category, or all equipment
        void ccMenuCtrl::SetItemList(int sid, int ca, ccItemList* itlist, int flag)
        {
            int caTbl[5] = { -1, 11, 12, 14, -2 };

            ccItemList* il;
            int in;
            int i;
            ccMenuList* ml;
            int sel;

            il = saveData->GetItemList(sid);
            in = 0;
            ca = caTbl[ca];

            for (i = 0; i < 40; i++) {
                itlist[i].category = -1;
                itlist[i].id = -1;
                itlist[i].num = 0;
                if (ca == -1) {
                    if (il[i].category == 10 || il[i].category == 13) {
                        itlist[in] = il[i];
                        in++;
                    }
                }
                else if (ca == -2) {
                    if (il[i].category >= 0 && il[i].category < 10) {
                        itlist[in] = il[i];
                        in++;
                    }
                }
                else if (ca == il[i].category) {
                    itlist[in] = il[i];
                    in++;
                }
            }
            if (flag) {
                ml = &menuList[menu]; // Keep the cursor row when the list shrinks.
                ml->my = in;
                if (ml->my <= 0) {
                    ml->my = 1;
                }
                sel = ml->select - ml->dy;
                if (ml->my - ml->y < ml->dy) {
                    ml->dy = ml->my - ml->y;
                    if (ml->dy < 0) {
                        ml->dy = 0;
                    }
                }
                ml->select = ml->dy + sel;
                if (ml->select > ml->my - 1) {
                    ml->select = ml->my - 1;
                }
                else if (ml->select < 0) {
                    ml->select = 0;
                }
            }
        }

        void ccMenuCtrl::SetImportantItemList(int page, bool updateSelection)
        {
            importantItems.clear();
            std::span<char> keys = saveData->KeyItems();
            const int count = std::min(ccGetItemCount(15), static_cast<int>(std::ssize(keys)));
            for (int id = 0; id < count; ++id) {
                const char quantity = keys[id];
                if (quantity <= 0) {
                    continue;
                }
                if (ccGetKeyItemPage(id) == page) {
                    importantItems.push_back({ static_cast<short>(id), 15, quantity });
                }
            }
            if (importantItems.empty()) {
                importantItems.push_back({ -1, -1, 0 });
            }
            if (updateSelection) {
                auto& list = menuList[menu];
                const int row = list.select - list.dy;
                list.my = importantItems.size();
                list.dy = std::clamp<int>(list.dy, 0, std::max(0, list.my - list.y));
                list.select = std::clamp<int>(list.dy + row, 0, list.my - 1);
            }
        }

        // SetItemList for the shared storage
        void ccMenuCtrl::SetPlItemList(int ca, std::span<ccItemList> itlist, int flag)
        {
            int caTbl[5] = { -1, 11, 12, 14, -2 };

            ccItemList* il;
            int in;
            int i;
            ccMenuList* ml;
            int sel;

            std::span<ccItemList> stored = saveData->GetPlItemList();
            il = stored.data();
            in = 0;
            ca = caTbl[ca];

            for (i = 0; i < std::ssize(stored) && i < std::ssize(itlist); i++) {
                itlist[i].category = -1;
                itlist[i].id = -1;
                itlist[i].num = 0;
                if (ca == -1) {
                    if (il[i].category == 10 || il[i].category == 13) {
                        itlist[in] = il[i];
                        in++;
                    }
                }
                else if (ca == -2) {
                    if (il[i].category >= 0 && il[i].category < 10) {
                        itlist[in] = il[i];
                        in++;
                    }
                }
                else if (ca == il[i].category) {
                    itlist[in] = il[i];
                    in++;
                }
            }
            if (flag) {
                ml = &menuList[menu]; // Keep the cursor row when the list shrinks.
                ml->my = in;
                if (ml->my <= 0) {
                    ml->my = 1;
                }
                sel = ml->select - ml->dy;
                if (ml->my - ml->y < ml->dy) {
                    ml->dy = ml->my - ml->y;
                    if (ml->dy < 0) {
                        ml->dy = 0;
                    }
                }
                ml->select = ml->dy + sel;
                if (ml->select > ml->my - 1) {
                    ml->select = ml->my - 1;
                }
                else if (ml->select < 0) {
                    ml->select = 0;
                }
            }
        }

        // Returns 2: scroll used, 1: equipped. tf plays the equip change
        int ccMenuCtrl::AddSpcItem(ccChar * spc, int ca, int id, int num, int tf)
        {
            int ret;
            int sid;
            int i;
            int cao;
            int ido;
            int numo;
            int elv;
            ccEquipment* eq;
            ret = 0;
            sid = spc->base->id;

            if (ca == 12) {
                for (i = 0; i < num; i++) {
                    ccUseItemRequest(spc, spc, (ca << 16) | (id & 0xFFFF), 0);
                }
                return 2;
            }

            cao = -1;
            ido = -1;
            numo = 1;

            if (ca < 10) {
                elv = -1;
                if (ca < 6) {
                    switch (((ccSpcParam*)spc->personality)->job) {
                    case 0:
                        if (ca == 0) {
                            elv = 0;
                        }
                        break;
                    case 1:
                        if (ca == 1) {
                            elv = 0;
                        }
                        break;
                    case 2:
                        if (ca == 2) {
                            elv = 0;
                        }
                        break;
                    case 3:
                        if (ca == 3) {
                            elv = 0;
                        }
                        break;
                    case 4:
                        if (ca == 4) {
                            elv = 0;
                        }
                        break;
                    case 5:
                        if (ca == 5) {
                            elv = 0;
                        }
                        break;
                    }
                }
                else {
                    switch (((ccSpcParam*)spc->personality)->job) {
                    case 0:
                        elv = 2;
                        break;
                    case 1:
                    case 2:
                    case 3:
                        elv = 3;
                        break;
                    case 4:
                        elv = 2;
                        break;
                    case 5:
                        elv = 1;
                        break;
                    }
                }
                if (elv >= ccGetEquipParam(ca, id)->level) {
                    eq = &((ccSpcParam*)spc->personality)->equipment;
                    switch (ca) {
                    case 6:
                        ido = eq->head;
                        break;
                    case 7:
                        ido = eq->body;
                        break;
                    case 8:
                        ido = eq->arm;
                        break;
                    case 9:
                        ido = eq->leg;
                        break;
                    case 0:
                    case 1:
                    case 2:
                    case 3:
                    case 4:
                    case 5:
                        ido = eq->weapon;
                        break;
                    }
                    cao = ca;

                    if (ccGetItemPrice(ca, id) > ccGetItemPrice(ca, ido)) {
                        ret = 1;
                        saveData->ChangeEquipment(sid, ca, id);
                        spc->CalcReal(1);

                        if (tf) {
                            tscb = ccStartThread(ccThEquipMenu, 0x22, 0x800);
                            tscb->SetParam(0, 1);
                            tscb->SetParam(1, ca);
                            tscb->SetParam(2, ccSpcManager.CheckSpc(sid));
                            tscb->SetParam(3, id);

                            if (tscb) {
                                while (tscb->param[0]) {
                                    Disp();
                                    ccBreathThread(1);
                                }
                                ccDeleteThread(tscb);
                            }
                        }

                        num--;
                        if (num <= 0) {
                            ca = -1;
                            id = -1;
                        }
                    }
                    else {
                        cao = -1;
                        ido = -1;
                    }
                }
            }
            if (ca >= 0 && id >= 0) {
                AddSpcItemSub(spc, ca, id, num);
            }
            if (cao >= 0 && ido >= 0) {
                AddSpcItemSub(spc, cao, ido, numo);
            }

            return ret;
        }

        // Overflow sells at half price: surplus over 99, or the cheapest stack
        void ccMenuCtrl::AddSpcItemSub(ccChar * spc, int ca, int id, int num)
        {
            int sid;
            int pr;
            int in;

            sid = spc->base->id;
            pr = ccGetItemPrice(ca, id);
            in = saveData->GetItemNum(sid, ca, id);
            if (in && in + num > 99) {
                if (!game->area) {
                    in = in + num - 99;
                    pr = GetGold(spc) + pr * in / 2;
                    if (pr > imoq::kMaxGold) {
                        pr = imoq::kMaxGold;
                    }

                    SetGold(spc, pr);
                }
            }
            else if (saveData->GetItemSlot(sid) < 0 && saveData->GetItemNum(sid, ca, id) <= 0) {
                ccItemList* il = saveData->GetItemList(sid);
                int vp = 9999999;
                int vpn;
                int i;
                int vpr;

                vp = pr;
                if (spc->base->id == 1 && ca == 14 && id == 10) {
                    vp = 9999999;
                }

                vpn = -1;
                for (i = 0; i < 40; i++, il++) {
                    if ((il->category != 10 || il->id < 0 || il->id > 5) && (spc->base->id != 1 || il->category != 14 || il->id != 10)) {
                        vpr = ccGetItemPrice(il->category, il->id);
                        if (vp >= vpr) {
                            vp = vpr;
                            vpn = i;
                        }
                    }
                }

                if (vpn < 0) {
                    vp = pr;
                    vpn = num;
                    num = 0;
                }
                else {
                    il = &saveData->GetItemList(sid)[vpn];
                    vpn = il->num;
                    saveData->DelItem(sid, il->category, il->id, il->num);
                }

                if (!game->area) {
                    pr = GetGold(spc) + vp * vpn / 2;
                    if (pr > imoq::kMaxGold) {
                        pr = imoq::kMaxGold;
                    }

                    SetGold(spc, pr);
                }
            }

            saveData->AddItem(sid, ca, id, num);
        }
        // Owns ccMenu; opens requested menus and draws each frame
        void ccThMenu(void* data)
        {
            ccTscb* tsmMenu;
            ccPlayer* pl;
            int n;
            tsmMenu = static_cast<ccTscb*>(data);
            tsmMenu->name = "MENU";
            tsmMenu->mask |= 2;

            ccMenu = new ccMenuCtrl();
            SetDeleteFunc(tsmMenu, ccThMenuDelete, ccMenu);
            SetInstantFunc(tsmMenu, ccThMenuDeleteInstant, ccMenu);
            do {
                tsmMenu->Breath(1);
                pl = static_cast<ccPlayer*>(ccPartyManager.memberChar[0]);
            } while (!pl);
            for (;;) {
                tsmMenu->Breath(1);
                ccTestMenuFrame();
                n = ccMenu->openReqNum;
                if (n >= 0) {
                    if (n & kMenuOpenNoWindow) {
                        ccMenu->OpenMenuNWD(n & ~kMenuOpenNoWindow);
                    }
                    else {
                        ccMenu->OpenMenu(n);
                    }
                }

                // Data Drain can play a whole cutscene before the next menu update.
                ccTestHook.menuId = ccMenu->menu;
                if (ccMenu->menu >= 0 && ccMenu->menu < std::ssize(menuList)) {
                    ccTestHook.menuSelect = menuList[ccMenu->menu].select;
                    ccTestHook.menuPage = menuList[ccMenu->menu].page;
                }

                // A UI mod's menu.close, or Cancel while a mod draws the menu itself (port/host/input.cpp):
                // Cancel pressed into the open menu, again every few passes until it's closed, so each menu
                // leaves through its own exit (a keeper's or merchant's camera and map put back, the NPC let
                // go: issue #2, request 41), a page backing out to the one before; CloseMenu only if it
                // won't go (a notice waiting for OK). Never the tutorial's menus (Orca walking Kite through
                // them): they have no exit in the game, and closing one skipped its lesson, the party
                // invitation's too, so Orca stayed behind while the tutorial went on to the field.
                {
                    static_assert(kMenuPersonalT == 75 && kMenuItemBoxT2 == 85, "the tutorial's menus (PC_UiTutorialStep)");
                    static int pcClosing, pcCloseTries, pcCloseWait;
                    int pcTake = imoq_menu_close_take();
                    int pcType = ccMenu->CheckMenuType();
                    if (pcTake && pcType != -1 && !(pcType >= kMenuPersonalT && pcType <= kMenuItemBoxT2)) {
                        pcClosing = 1;
                        pcCloseTries = 0;
                        pcCloseWait = 0;
                    }
                    if (pcClosing) {
                        int t = ccMenu->CheckMenuType();
                        if (t == -1) {
                            pcClosing = 0;
                        }
                        else if (t != kMenuIdle && --pcCloseWait <= 0) {
                            if (pcCloseTries++ < 12) {
                                PC_PadPress(saveData->assignPADcancel);
                                pcCloseWait = 8;
                            }
                            else {
                                ccMenu->CloseMenu();
                                pcClosing = 0;
                            }
                        }
                    }
                }
                PC_UiActions(); // (a UI mod's menu.act: what the open menu does on confirm)
                PC_AutosavePoll();

                n = ccMenu->CheckMenuType();
                if (n == kMenuIdle) {
                    ccMenuCtrl* mc = ccMenu;

                    if (!mc->menuStatus) {
                        mc->menu = mc->menuNext;
                        if (mc->menu != -1) {
                            mc->menuStatus = 1;
                            mc->reverseHead = 0;
                        }
                        else {
                            if (!mc->forbid || mc->forbidChatExcept) {
                                mc->panelStatus = 1;
                            }
                            cmndTargetFix = 0;
                        }
                    }
                    mc->menuWindow->InitCursol(1);
                    mc->menuWindowPr->InitCursol(1);
                }
                else if (n == -1) {
                    ccMenu->idolUse = 0;
                }

                switch (ccMenu->CheckMenuType()) {
                case -1:
                case kMenuIdle:
                    break;
                case kMenuPersonalTown:
                case kMenuPersonalField:

                case kMenuPersonalDungeon:
                    ccMenu->SystemMenu();
                    break;
                case kMenuChat:
                    ccMenu->ChatMenu();
                    break;
                case kMenuSkill:
                    ccMenu->SkillMenu();
                    break;
                case kMenuItem:
                    ccMenu->ItemMenu();
                    break;
                case kMenuImportantItem:
                    ccMenu->ImportantItemMenu();
                    break;
                case kMenuThrowItem:
                    ccMenu->ThrowItemMenu();
                    break;
                case kMenuItemStatus:
                    ccMenu->ItemStatusMenu();
                    break;
                case kMenuStatus:

                    ccMenu->StatusMenu();
                    break;
                case kMenuParty:
                    ccMenu->PartyMenu();
                    break;
                case kMenuGateout:
                    ccMenu->GateoutMenu();
                    break;
                case kMenuLogout:
                    ccMenu->LogoutMenu();
                    break;
                case kMenuOption:
                    ccMenu->SystemMenu();
                    break;
                case kMenuController:

                    ccMenu->ControllerMenu();
                    break;
                case kMenuVibration:
                    ccMenu->VibrationMenu();
                    break;
                case kMenuScreen:
                    ccMenu->ScreenMenu();
                    break;
                case kMenuSound:
                    ccMenu->SoundMenu();
                    break;
                case kMenuReset:
                    ccMenu->ResetMenu();
                    break;
                case kMenuDataDrainDemo:
                    ccMenu->DataDrainDemoMenu();
                    break;
                case kMenuVoice:
                    ccMenu->VoiceMenu();
                    break;
                case kMenuStrwin:
                    ccMenu->StrwinMenu();
                    break;
                case kMenuSpc:

                    ccMenu->SpcMenu();
                    break;
                case kMenuPc:
                    ccMenu->PcMenu();
                    break;
                case kMenuNpc:
                    ccMenu->NpcMenu();
                    break;
                case kMenuVender:
                    ccMenu->VenderMenu();
                    break;
                case kMenuRecorder:
                    ccMenu->RecorderMenu();
                    break;
                case kMenuFairyshop:
                    ccMenu->FairyshopMenu();
                    break;
                case kMenuBreeder:
                    ccMenu->BreederMenu();
                    break;
                case kMenuGate:
                    ccMenu->GateMenu();
                    break;
                case kMenuGetItem:
                    ccMenu->GetItemMenu();
                    break;
                case kMenuReplaceItem:
                    ccMenu->ReplaceItemMenu();
                    break;
                case kMenuItemBox:
                    ccMenu->ItemBoxMenu();
                    break;
                case kMenuTrapBox:
                    ccMenu->TrapBoxMenu();
                    break;
                case kMenuItemObj:
                    ccMenu->ItemObjMenu();
                    break;
                case kMenuTrapObj:
                    ccMenu->TrapObjMenu();
                    break;
                case kMenuSymbol:
                    ccMenu->SymbolMenu();
                    break;
                case kMenuVirus:
                    ccMenu->VirusMenu();
                    break;
                case kMenuItemIdol:
                    ccMenu->ItemIdolMenu();
                    break;
                case kMenuTimeIdol:
                    ccMenu->TimeIdolMenu();
                    break;
                case kMenuFountain:
                    ccMenu->FountainMenu();
                    break;
                case kMenuFountain2:
                    ccMenu->FountainMenu2();
                    break;
                case kMenuFountain3:
                    ccMenu->FountainMenu3();
                    break;
                case kMenuFood:
                    ccMenu->FoodMenu();
                    break;
                case kMenuNorainu:
                    ccMenu->NorainuMenu();
                    break;
                case kMenuOtonainu:
                    ccMenu->OtonainuMenu();
                    break;
                case kMenuInu:
                    ccMenu->InuMenu();
                    break;
                case kMenuTalk:

                    ccMenu->TalkMenu();
                    break;
                case kMenuTrade:
                    ccMenu->TradeMenu();
                    break;
                case kMenuTradeSub:
                    ccMenu->TradeSubMenu();
                    break;
                case kMenuPresent:
                    ccMenu->PresentMenu();
                    break;
                case kMenuSell:
                    ccMenu->SellMenu();
                    break;
                case kMenuBuy:
                    ccMenu->BuyMenu();
                    break;
                case kMenuRecord:
                    ccMenu->RecordMenu();
                    break;
                case kMenuItemDeposit:
                    ccMenu->ItemDepositMenu();
                    break;
                case kMenuItemDraw:
                    ccMenu->ItemDrawMenu();
                    break;
                case kMenuBreeding:
                    ccMenu->BreedingMenu();
                    break;
                case kMenuGtRandom:
                    ccMenu->GtRandomMenu();
                    break;
                case kMenuGtNew:
                    ccMenu->GtNewMenu();
                    break;
                case kMenuGtList:
                    ccMenu->GtListMenu();
                    break;
                case kMenuGtRecord:
                    ccMenu->GtRecordMenu();
                    break;
                case kMenuGtTown:
                    ccMenu->GtTownMenu();
                    break;
                case kMenuGtHack:
                    ccMenu->GtHackMenu();
                    break;
                case kMenuEquipment:

                    ccMenu->EquipmentMenu();
                    break;
                case kMenuEquipStatus:
                    ccMenu->EquipStatusMenu();
                    break;
                case kMenuTarget:

                    ccMenu->TargetMenu();
                    break;
                case kMenuDataDrain:
                    ccMenu->DataDrainMenu();
                    break;
                case kMenuDataDrainSub:
                    ccMenu->DataDrainSubMenu();
                    break;
                case kMenuStream:
                    ccMenu->StreamMenu();
                    break;
                case kMenuPartyIn:

                    ccMenu->PartyInMenu();
                    break;
                case kMenuPartyOut:
                    ccMenu->PartyOutMenu();
                    break;
                case kMenuPartyDisband:
                    ccMenu->PartyDisbandMenu();
                    break;
                case kMenuChat1:

                    ccMenu->ChatMenu1();
                    break;
                case kMenuChat2:
                    ccMenu->ChatMenu2();
                    break;
                case kMenuChat3:
                    ccMenu->ChatMenu3();
                    break;
                case kMenuPersonalT:

                    ccMenu->PersonalMenuT();
                    break;
                case kMenuPartyT:
                    ccMenu->PartyMenuT();
                    break;
                case kMenuPartyInT:
                    ccMenu->PartyInMenuT();
                    break;
                case kMenuGateT:
                    ccMenu->GateMenuT();
                    break;
                case kMenuGtNewT:
                    ccMenu->GtNewMenuT();
                    break;
                case kMenuPersonalTS:

                    ccMenu->PersonalMenuTS();
                    break;
                case kMenuSkillT:
                    ccMenu->SkillMenuT();
                    break;
                case kMenuTargetT:
                    ccMenu->TargetMenuT();
                    break;
                case kMenuChatT:
                    ccMenu->ChatMenuT();
                    break;
                case kMenuItemBoxT:
                    ccMenu->ItemBoxMenuT();
                    // Retail falls through, running the handler twice a frame. With waits counted in ticks the first run
                    // can change menus: the second must not then run against the new one.
                    if (ccMenu->CheckMenuType() != 84) {
                        break;
                    }
                    [[fallthrough]];
                case kMenuItemBoxT2:
                    ccMenu->ItemBoxMenuT();
                    break;

                case kMenuTransField:
                    ccMenu->TransFieldMenu();
                    break;
                case kMenuAreaInfo:

                    ccMenu->AreaInfoMenu();
                    break;
                case kMenuGusoRace:
                    ccMenu->GusoRaceMenu();
                    break;
                case kMenuGusoRecord:
                    ccMenu->GusoRecordMenu();
                    break;
                case kMenuRegistNpc:
                    ccMenu->RegistNpcMenu();
                    break;
                case kMenuRegist:
                    ccMenu->RegistMenu();
                    break;
                }

                ccMenu->Disp();
            }
        }

        // Root lists: personal, party command, item, option
        void ccMenuCtrl::SystemMenu()
        {
            ccMenuList* ml;
            int i;
            int sel;
            const char* str;
            ccMsgData m;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ExtractListNames(this);
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                bgStatus = 1;
                switch (menu) {
                case kMenuPersonalDungeon:
                    if ((worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9) && (game->inBattle || !eventMng->CheckOperate(14, 1))) {
                        reverseHead |= 0x80;
                    }
                    break;
                case kMenuPersonalField:
                    if (game->inBattle || !eventMng->CheckOperate(14, 1)) {
                        reverseHead |= 0x80;
                    }
                    break;
                }

                if (menu != kMenuOption) {
                    if (plw.pw->condition.dead) {
                        reverseHead |= 7;
                    }

                    // Row 6 is unavailable in fields 8 and 13
                    if (game->field == 8 || game->field == 13) {
                        reverseHead |= 0x40;
                    }
                }

                if (ml->select >= ml->y) {
                    ml->select = ml->y - 1;
                }

                if (ml->select < 0) {
                    ml->select = 0;
                }

                proccess++;
                break;
            case 1:
                Select(0, 0, 1);
                if (menu != kMenuOption && (game->field == 8 || game->field == 13) && ml->select == 6 && (ccSys->pad[0].push & saveData->assignPADok)) {
                    ccSeOn(20);
                    break;
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (menuList[menu].prev == -1) {
                        CloseMenu();
                    }
                    else {
                        BackMenu();
                    }
                }
                else if (i == saveData->assignPADok) {
                    if (menu != kMenuOption) {
                        if ((ml->select == 0 || ml->select == 1 || ml->select == 2) && plw.pw->condition.dead) {
                            menuStatus = 3;
                            proccess++;
                        }
                        else {
                            ChangeMenu();
                            if (ml->select == 5) {
                                firstTime = 1;
                                equipSpcNum = 0;
                            }
                        }
                    }
                    else {
                        ChangeMenu();
                    }
                }
                break;
            case 2:
                if (!menuStatus) {
                    OpenInfo1(deadInfo);
                    proccess++;
                }
                break;
            case 3:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 4:
                if (PC_MenuWait(waitCount) > 10) {
                    menuStatus = 1;
                    proccess = 1;
                }
                break;
            }

            if (proccess < 2) {
                sel = ml->select;
                str = 0;
                switch (menu) {
                case kMenuPersonalTown:
                    if (sel >= 7) {
                        sel = 8;
                    }

                    str = personalMenuHelp[sel];
                    break;
                case kMenuPersonalField:
                    if (sel == 6) {
                        sel = 9;
                    }
                    else if (sel >= 7) {
                        sel = 7;
                    }

                    str = personalMenuHelp[sel];
                    break;
                case kMenuPersonalDungeon:
                    if (sel >= 6) {
                        sel = 9;
                    }

                    str = personalMenuHelp[sel];
                    break;
                case kMenuOption:
                    if (sel < 0) {
                        sel = 0;
                    }
                    else if (sel > 7) {
                        sel = 7;
                    }

                    str = optionMenuHelp[sel];
                    break;
                }

                if (str) {
                    m.emode = 0x100;
                    m.str[0] = 0;
                    m.str[1] = ccKanjiStrSeparate(str, 0);
                    m.str[2] = ccKanjiStrSeparate(str, 1);
                    m.str[3] = ccKanjiStrSeparate(str, 2);
                    ccMsg->DispMsg(&m, 0);
                }
            }
        }

        static inline ccSpcParam* SpcParamOf(ccSpcChar * cmnd)
        {
            return (ccSpcParam*)cmnd->personality;
        }

        static int townChatAct[2] = { 9, 12 };

        // Chat command per order; 8..11 (strategy page) double as tactics
        static int btInChatAct[12] = { 0, 16, 17, 18, 15, 13, 14, 19, 7, 8, 9, 10 };

        static inline void OpenChat(ccChar * c, const char* m)
        {
            ccChat->OpenChat(c, m);
        }

        static inline void ClampMenuIndex(short& index, const short& count)
        {
            if (index > count - 1) {
                index = count - 1;
            }
        }

        // Town chat handles greetings. Field chat handles orders and strategy.
        void ccMenuCtrl::ChatMenu()
        {
            ccMenuList* ml;
            int i;
            char str[64];
            ccSpcChar* cmnd;
            ml = &menuList[menu];

            cmnd = 0;

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(cmnd);
                bgStatus = 1;
                if ((ml->y = ccPartyManager.GetNum() - PC_NetMemberCount()) < 2) { // the cast's members only
                    menuStatus = 3;
                    ml->disp = 4;
                    OpenInfo2(ccKanjiStrSeparate(partyMenuWarn[1], 0), ccKanjiStrSeparate(partyMenuWarn[1], 1));
                    proccess = 50;
                }
                else {
                    if (game->area == 0) {
                        menuStatus = 1;
                        ml->disp = 9;
                        ml->pageNum = 2;
                        ml->x = 12;
                        ml->y = 2;
                        ml->my = 2;
                        ClampMenuIndex(ml->select, ml->my);
                        ClampMenuIndex(ml->page, ml->pageNum);
                        ml->dy = 0;
                        exceptionDisp = 1;
                        proccess = 10;
                    }
                    else {
                        menuStatus = 1;
                        ml->disp = 9;
                        ml->pageNum = 3;
                        ml->x = 12;
                        if (game->area != 2 || (game->area == 2 && (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9)) || game->inBattle
                            || !eventMng->CheckOperate(14, 1)) {
                            ml->y = 7;
                            ml->my = 7;
                        }
                        else {
                            ml->y = 8;
                            ml->my = 8;
                        }
                        ClampMenuIndex(ml->select, ml->my);
                        ClampMenuIndex(ml->page, ml->pageNum);
                        exceptionDisp = 2;
                        proccess = 20;
                    }
                    // Player 2 only picks their party member: the member list page, on their current one.
                    if (PC_CoopMenuActive()) {
                        ml->page = ml->pageNum - 1;
                        ml->select = PC_CoopMemberIndex();
                    }
                    if (firstTime) {
                        for (i = 1; i < 3; i++) {
                            chatEquipStatus[i - 1] = -1;
                            if ((cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i))) && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                chatEquip[i - 1] = SpcParamOf(cmnd)->equipment;
                            }
                        }
                    }
                }
                break;
            case 10: {
                ccEquipment* eq;
                int y;
                i = ml->page;
                Select(PC_CoopMenuActive() ? 1 : 2, 0, 1);

                if (i != ml->page) {
                    kanjiAlpha = -24;
                }
                switch (ml->page) {
                case 0:
                    ml->my = ml->y;
                    break;
                case 1:
                    if (ccPartyManager.GetNum() - PC_NetMemberCount() < 3) {
                        ml->my = 1;
                    }
                    else {
                        ml->my = 2;
                    }
                    if (ml->select >= ml->my) {
                        ml->select = ml->my - 1;
                    }
                    break;
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    for (i = 1; i < 3; i++) {
                        if (chatEquipStatus[i - 1] >= 0) {
                            if ((cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i))) && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                if (!chatEquipStatus[i - 1]) {
                                    eq = &SpcParamOf(cmnd)->equipment;
                                    if (chatEquip[i - 1].weapon != eq->weapon || chatEquip[i - 1].head != eq->head || chatEquip[i - 1].body != eq->body
                                        || chatEquip[i - 1].arm != eq->arm || chatEquip[i - 1].leg != eq->leg) {
                                        cmnd->ChangeEquipReport(chatEquipStatus[i - 1]);
                                    }
                                }
                                else {
                                    cmnd->ChangeEquipReport(chatEquipStatus[i - 1]);
                                }
                            }
                        }
                    }

                    CloseMenu();
                }
                else if (i == saveData->assignPADok) {
                    switch (ml->page) {
                    case 0:
                        for (i = 1; i < 3; i++) {
                            cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i));
                            if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                cmnd->RequestChatCmd(townChatAct[ml->select], 0, 0);
                            }
                        }
                        OpenChat(plw.pw, ccKanjiStrSeparate(chatMenuStr, ml->select + 16));
                        CloseMenu();
                        break;
                    case 1:

                        y = 0;
                        for (i = 1; i < 3; i++) {
                            cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i));
                            if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                if (y == ml->select) {
                                    if (PC_CoopMenuActive()) {
                                        PC_CoopSetMember(cmnd);
                                    }
                                    chatMember = PC_NetChatMember(i); // its place among all members, as the menus after count
                                    menuList[kMenuChat1].select = 0;
                                    ChangeMenu(kMenuChat1);
                                    break;
                                }
                                y++;
                            }
                        }
                        break;
                    }
                }
                break;
            }
            case 20: {
                ccEquipment* eq;
                int y;
                i = ml->page;
                SelectScr(PC_CoopMenuActive() ? 1 : 3, 0, 0);
                if (i != ml->page) {
                    kanjiAlpha = -24;
                }
                switch (ml->page) {
                case 0:
                    ml->my = ml->y;
                    break;
                case 1:
                    ml->my = 4;
                    if (ml->select >= ml->my) {
                        ml->select = ml->my - 1;
                    }
                    break;
                case 2:
                    if (ccPartyManager.GetNum() - PC_NetMemberCount() < 3) {
                        ml->my = 1;
                    }
                    else {
                        ml->my = 2;
                    }
                    if (ml->select >= ml->my) {
                        ml->select = ml->my - 1;
                    }
                    break;
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    for (i = 1; i < 3; i++) {
                        if (chatEquipStatus[i - 1] >= 0) {
                            if ((cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i))) && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                if (!chatEquipStatus[i - 1]) {
                                    eq = &SpcParamOf(cmnd)->equipment;
                                    if (chatEquip[i - 1].weapon != eq->weapon || chatEquip[i - 1].head != eq->head || chatEquip[i - 1].body != eq->body
                                        || chatEquip[i - 1].arm != eq->arm || chatEquip[i - 1].leg != eq->leg) {
                                        cmnd->ChangeEquipReport(chatEquipStatus[i - 1]);
                                    }
                                }
                                else {
                                    cmnd->ChangeEquipReport(chatEquipStatus[i - 1]);
                                }
                            }
                        }
                    }

                    CloseMenu();
                }
                else if (i == saveData->assignPADok) {
                    switch (ml->page) {
                    case 0:

                        for (i = 1; i < 3; i++) {
                            cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i));
                            if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                cmnd->RequestChatCmd(btInChatAct[ml->select], 0, 0);
                            }
                        }
                        imoq::CopyText(str, ccKanjiStrSeparate(chatActionStr, 5));
                        imoq::AppendText(str, ccKanjiStrSeparate(chatMenuStr, ml->select));
                        OpenChat(plw.pw, str);
                        CloseMenu();
                        break;
                    case 1:

                        if (ml->select < 4) {
                            for (i = 1; i < 3; i++) {
                                cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i));
                                if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                    cmnd->RequestChatCmd(btInChatAct[ml->select + 8], 0, 0);
                                }
                            }
                            imoq::CopyText(str, ccKanjiStrSeparate(chatActionStr, 5));
                            imoq::AppendText(str, ccKanjiStrSeparate(chatMenuStr, ml->select + 8));
                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 6));
                            OpenChat(plw.pw, str);
                            SetTactics(saveData, btInChatAct[ml->select + 8]);
                            CloseMenu();
                        }
                        break;
                    case 2:

                        y = 0;
                        for (i = 1; i < 3; i++) {
                            cmnd = static_cast<ccSpcChar*>(ccPartyManager.GetMemberChar(i));
                            if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                                if (y == ml->select) {
                                    if (PC_CoopMenuActive()) {
                                        PC_CoopSetMember(cmnd);
                                    }
                                    chatMember = PC_NetChatMember(i); // its place among all members, as the menus after count
                                    menuList[kMenuChat1].select = 0;
                                    ChangeMenu(kMenuChat1);
                                    break;
                                }
                                y++;
                            }
                        }
                        break;
                    }
                }

                break;
            }
            case 50:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    CloseMenu();
                }
                break;
            }

            if (proccess < 50) {
                const char* strH;
                ccMsgData m;
                i = 0;
                switch (exceptionDisp) {
                case 1:
                    switch (ml->page) {
                    case 0:
                        i = ml->select + 14;
                        break;
                    case 1:
                        i = 16;
                        break;
                    }
                    break;
                case 2:
                    switch (ml->page) {
                    case 0:
                        i = ml->select;
                        break;
                    case 1:
                        i = ml->select + 8;
                        break;
                    case 2:
                        i = 16;
                        break;
                    }
                    break;
                }
                strH = chatMenuHelp[i];

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(strH, 0);
                m.str[2] = ccKanjiStrSeparate(strH, 1);
                m.str[3] = ccKanjiStrSeparate(strH, 2);
                ccMsg->DispMsg(&m, 0);
            }
        }

        // Pages: skill orders, tactics, members
        void ccMenuCtrl::ChatMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int y;
            int i;
            ml = &menuList[menu];

            y = 0;
            i = 0;

            if (kanjiAlpha <= 0) {
                return;
            }
            switch (exceptionDisp) {
            case 1:

                menuKanji->Extract(ccKanjiStrSeparate(chatMenuTag, ml->page + 1));

                switch (ml->page) {
                case 0:
                    for (i = 0; i < 2; i++) {
                        if (reverseHead & (1 << i)) {
                            settingKanji[i]->SetColor(0);
                        }
                        else {
                            settingKanji[i]->SetColor(7);
                        }
                        settingKanji[i]->SetAlpha(kanjiAlpha);
                        settingKanji[i]->SetPos(53.0f, i * 20 + 112);
                        settingKanji[i]->Disp(ccKanjiStrSeparate(chatMenuStr, i + 16));
                        settingKanjiSend[i] = 0;
                    }
                    break;
                case 1: {
                    ccChar* cmnd;

                    for (i = 1; i < 3; i++) {
                        cmnd = ccPartyManager.GetMemberChar(i);
                        if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                            str[0] = 0;
                            ccKanjiStrcat(str, cmnd->base->name, 16);
                            settingKanji[y]->Extract(str);
                            if (reverseHead & (1 << y)) {
                                settingKanji[y]->SetColor(0);
                            }
                            else {
                                settingKanji[y]->SetColor(7);
                            }
                            settingKanji[y]->SetAlpha(kanjiAlpha);
                            settingKanji[y]->SetClm(16, 0, 0, 1);
                            settingKanji[y]->SetPos(53.0f, y * 20 + 112);
                            settingKanji[y]->MakePacket(0, 1);
                            y++;
                        }
                    }
                    break;
                }
                }
                break;
            case 2:

                menuKanji->Extract(ccKanjiStrSeparate(chatMenuTag, ml->page));

                switch (ml->page) {
                case 0:
                    int mn;
                    mn = 8;
                    if (game->area != 2 || (game->area == 2 && (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9)) || game->inBattle
                        || !eventMng->CheckOperate(14, 1)) {
                        mn = 7;
                    }
                    for (i = 0; i < mn; i++) {
                        if (reverseHead & (1 << i)) {
                            settingKanji[y]->SetColor(0);
                        }
                        else {
                            settingKanji[y]->SetColor(7);
                        }
                        settingKanji[y]->SetAlpha(kanjiAlpha);
                        settingKanji[y]->SetPos(53.0f, y * 20 + 112);
                        settingKanji[y]->Disp(ccKanjiStrSeparate(chatMenuStr, i));
                        settingKanjiSend[y] = 0;
                        y++;
                    }
                    break;
                case 1:
                    for (i = 8; i < 12; i++) {
                        if (reverseHead & (1 << i)) {
                            settingKanji[y]->SetColor(0);
                        }
                        else if (btInChatAct[i] == saveData->GetTactics()) {
                            settingKanji[y]->SetColor(6);
                        }
                        else {
                            settingKanji[y]->SetColor(7);
                        }
                        settingKanji[y]->SetAlpha(kanjiAlpha);
                        settingKanji[y]->SetPos(53.0f, y * 20 + 112);
                        settingKanji[y]->Disp(ccKanjiStrSeparate(chatMenuStr, i));
                        settingKanjiSend[y] = 0;
                        y++;
                    }
                    break;
                case 2: {
                    ccChar* cmnd;

                    for (i = 1; i < 3; i++) {
                        cmnd = ccPartyManager.GetMemberChar(i);
                        if (cmnd && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                            str[0] = 0;
                            ccKanjiStrcat(str, cmnd->base->name, 16);
                            settingKanji[y]->Extract(str);
                            if (reverseHead & (1 << y)) {
                                settingKanji[y]->SetColor(0);
                            }
                            else {
                                settingKanji[y]->SetColor(7);
                            }
                            settingKanji[y]->SetAlpha(kanjiAlpha);
                            settingKanji[y]->SetClm(16, 0, 0, 1);
                            settingKanji[y]->SetPos(53.0f, y * 20 + 112);
                            settingKanji[y]->MakePacket(0, 1);
                            y++;
                        }
                    }
                    break;
                }
                }
                break;
            }
        }

        // Orders for the chosen party member
        void ccMenuCtrl::ChatMenu1()
        {
            ccMenuList* ml;
            char str[128]; // up to seven 16-column entries
            int i;
            ccSpcChar* cmnd;
            ml = &menuList[menu];

            cmnd = 0;
            int y;
            int pn;
            y = 0;
            pn = -1;
            for (i = 1; i < 3; i++) {
                cmnd = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
                if (cmnd) {
                    if (y == chatMember) {
                        pn = i - 1;
                        break;
                    }
                    y++;
                }
            }

            switch (proccess) {
            case 0:
                if (!cmnd) {
                    if (PC_CoopMenuActive()) {
                        CloseMenu();
                        break;
                    }
                    BackMenu();
                    break;
                }

                ml->disp = 7;
                menuStatus = 1;
                str[0] = 0;
                if (game->GetArea() == 0) {
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 18), 16);
                    ml->y = 1;

                    if (cmnd->CheckChangeEquip()) {
                        reverseHead |= 1;
                    }
                }
                else if (game->inBattle) {
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 13), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 18), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 1), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 12), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 14), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 15), 16);
                    ml->y = 6;
                    if (cmnd->condition.dead) {
                        reverseHead |= 0xD;
                    }

                    if (cmnd->CheckChangeEquip()) {
                        reverseHead |= 2;
                    }
                }
                else {
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 13), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 18), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(chatMenuStr, 1), 16);
                    ml->y = 3;
                    if (cmnd->condition.dead) {
                        reverseHead |= 5;
                    }

                    if (cmnd->CheckChangeEquip()) {
                        reverseHead |= 2;
                    }
                }
                // Player 2 also gets Kite's items, used by the party member.
                if (PC_CoopMenuActive() && game->area != 0) {
                    ccKanjiStrcat(str, (char*)"Use Item", 16);
                    if (cmnd->condition.dead) {
                        reverseHead |= 1 << ml->y;
                    }
                    ml->y++;
                }
                menuKanji->Extract(str);

                if (ml->select >= ml->y) {
                    ml->select = ml->y - 1;
                }
                if (ml->select < 0) {
                    ml->select = 0;
                }
                proccess++;
                break;
            case 1:

                Select(0, 0, 1);

                i = OkCancelPush();
                if (PC_CoopMenuActive() && ml->prev < 0 && i == saveData->assignPADcancel) {
                    CloseMenu();
                    return;
                }
                if (PC_CoopMenuActive() && game->area != 0 && i == saveData->assignPADok && ml->select == ml->y - 1) {
                    if (cmnd->condition.dead) {
                        menuStatus = 3;
                        waitCount = 0;
                        proccess = 10;
                        return;
                    }
                    ChangeMenu(5);
                    return;
                }
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    if (game->GetArea() == 0) {
                        if (ml->select == 0) {
                            {
                                int chk;
                                chk = cmnd->CheckChangeEquip();
                                if (pn >= 0) {
                                    chatEquipStatus[pn] = chk;
                                }
                                if (chk == 7) {
                                    menuStatus = 3;
                                    waitCount = 1;
                                    proccess = 10;
                                    break;
                                }
                                if (chk) {
                                    menuStatus = 3;
                                    waitCount = 2;
                                    proccess = 10;
                                    break;
                                }
                            }
                        }
                    }
                    else if (game->inBattle) {
                        if (ml->select == 0 || ml->select == 2 || ml->select == 3) {
                            if (cmnd->condition.dead) {
                                menuStatus = 3;
                                waitCount = 0;
                                proccess = 10;
                                return;
                            }
                        }
                        else if (ml->select == 1) {
                            {
                                int chk;
                                chk = cmnd->CheckChangeEquip();
                                if (pn >= 0) {
                                    chatEquipStatus[pn] = chk;
                                }
                                if (chk == 7) {
                                    menuStatus = 3;
                                    waitCount = 1;
                                    proccess = 10;
                                    return;
                                }
                                if (chk) {
                                    menuStatus = 3;
                                    waitCount = 2;
                                    proccess = 10;
                                    return;
                                }
                            }
                        }
                    }
                    else {
                        if (ml->select == 0 || ml->select == 2) {
                            if (cmnd->condition.dead) {
                                menuStatus = 3;
                                waitCount = 0;
                                proccess = 10;
                                return;
                            }
                        }
                        else if (ml->select == 1) {
                            {
                                int chk;
                                chk = cmnd->CheckChangeEquip();
                                if (pn >= 0) {
                                    chatEquipStatus[pn] = chk;
                                }
                                if (chk == 7) {
                                    menuStatus = 3;
                                    waitCount = 1;
                                    proccess = 10;
                                    return;
                                }
                                if (chk) {
                                    menuStatus = 3;
                                    waitCount = 2;
                                    proccess = 10;
                                    return;
                                }
                            }
                        }
                    }
                    if (game->GetArea() == 0) {
                        chatAction = 20;
                    }
                    else if (game->inBattle) {
                        switch (ml->select) {
                        case 0:
                            chatAction = 5;
                            break;
                        case 1:
                            chatAction = 20;
                            break;
                        case 2:
                            chatAction = 16;
                            break;
                        case 3:
                            chatAction = 11;
                            break;
                        case 4:
                            chatAction = 3;
                            break;
                        case 5:
                            chatAction = 4;
                            break;
                        }
                    }
                    else {
                        switch (ml->select) {
                        case 0:
                            chatAction = 5;
                            break;
                        case 1:
                            chatAction = 20;
                            break;
                        case 2:
                            chatAction = 16;
                            break;
                        }
                    }

                    chatSkill = -1;
                    int y;
                    y = 0;
                    switch (chatAction) {
                    case 11:
                        menuList[kMenuChat3].select = 0;
                        menuList[kMenuChat3].dy = 0;
                        ChangeMenu(kMenuChat3);
                        break;
                    case 16: {
                        ccChar* cmnd;
                        str[0] = 0;
                        for (i = 1; i < 3; i++) {
                            cmnd = ccPartyManager.GetMemberChar(i);
                            if (cmnd) {
                                if (chatMember == y) {
                                    ((ccSpcChar*)cmnd)->RequestChatCmd(chatAction, 0, 0);
                                    imoq::AppendText(str, cmnd->base->name);
                                    break;
                                }
                                y++;
                            }
                        }
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 0));
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 9));
                        OpenChat(plw.pw, str);
                        CloseMenu();
                        break;
                    }
                    case 3: {
                        ccChar* cmnd;
                        str[0] = 0;
                        for (i = 1; i < 3; i++) {
                            cmnd = ccPartyManager.GetMemberChar(i);
                            if (cmnd) {
                                if (chatMember == y) {
                                    ((ccSpcChar*)cmnd)->RequestChatCmd(chatAction, 0, 0);
                                    imoq::AppendText(str, cmnd->base->name);
                                    break;
                                }
                                y++;
                            }
                        }
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 0));
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 7));
                        OpenChat(plw.pw, str);
                        CloseMenu();
                        break;
                    }
                    case 4: {
                        ccChar* cmnd;
                        str[0] = 0;
                        for (i = 1; i < 3; i++) {
                            cmnd = ccPartyManager.GetMemberChar(i);
                            if (cmnd) {
                                if (chatMember == y) {
                                    ((ccSpcChar*)cmnd)->RequestChatCmd(chatAction, 0, 0);
                                    imoq::AppendText(str, cmnd->base->name);
                                    break;
                                }
                                y++;
                            }
                        }
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 0));
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 8));
                        OpenChat(plw.pw, str);
                        CloseMenu();
                        break;
                    }
                    case 5:
                        menuList[kMenuChat2].select = 0;
                        menuList[kMenuChat2].dy = 0;
                        ChangeMenu(kMenuChat2);
                        break;
                    case 20: {
                        ccChar* cmnd;
                        for (i = 1; i < 3; i++) {
                            cmnd = ccPartyManager.GetMemberChar(i);
                            if (cmnd) {
                                if (chatMember == y) {
                                    equipSpcNum = cmnd->base->id;
                                    ChangeMenu(kMenuEquipment);
                                    firstTime = 1;
                                    break;
                                }
                                y++;
                            }
                        }
                        break;
                    }
                    }
                }

                i = 0;
                if (game->GetArea() == 0) {
                    i = 17;
                }
                else if (game->inBattle) {
                    i += ml->select + 10;
                    switch (ml->select) {
                    case 0:
                        i = 13;
                        break;
                    case 1:
                        i = 17;
                        break;
                    case 2:
                        i = 18;
                        break;
                    case 3:
                        i = 12;
                        break;
                    case 4:
                        i = 10;
                        break;
                    case 5:
                        i = 11;
                        break;
                    }
                }
                else {
                    switch (ml->select) {
                    case 0:
                        i = 13;
                        break;
                    case 1:
                        i = 17;
                        break;
                    case 2:
                        i = 18;
                        break;
                    }
                }
                const char* strc;
                ccMsgData m;
                strc = chatMenuHelp[i];

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(strc, 0);
                m.str[2] = ccKanjiStrSeparate(strc, 1);
                m.str[3] = ccKanjiStrSeparate(strc, 2);
                if (PC_CoopMenuActive() && game->area != 0 && ml->select == ml->y - 1) {
                    m.str[1] = (char*)"Use one of Kite's items.";
                    m.str[2] = 0;
                    m.str[3] = 0;
                }
                ccMsg->DispMsg(&m, 0);
                break;
            case 10:
                if (menuStatus == 0) {
                    if (waitCount == 0) {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(deadInfo, 0), 0, 0, 0, -1, -1);
                    }
                    else {
                        OpenInfo2(ccKanjiStrSeparate(chatMenuWarn[waitCount], 0), ccKanjiStrSeparate(chatMenuWarn[waitCount], 1));
                    }
                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess = 0;
                }
                break;
            }
        }

        // Picks the skill a member is ordered to use
        void ccMenuCtrl::ChatMenu2()
        {
            ccMenuList* ml;
            short sl[20];
            int i;
            int y;
            ccChar* cmnd;
            ccSkillList sl0;
            int x;
            ml = &menuList[menu];

            y = 0;
            cmnd = 0;
            for (i = 1; i < 3; i++) {
                cmnd = ccPartyManager.GetMemberChar(i);
                if (cmnd) {
                    if (chatMember == y) {
                        break;
                    }
                    y++;
                }
            }

            switch (proccess) {
            case 0:
                if (!cmnd) {
                    BackMenu();
                    break;
                }
                sl0 = saveData->GetSkillList(cmnd->base->id);
                y = 0;
                for (i = 0; i < std::ssize(sl0); i++) {
                    if (sl0[i] >= 0) {
                        y++;
                    }
                }
                if (y <= 0) {
                    OpenInfo1(chatMenuWarn[0]);
                    proccess = 11;
                    break;
                }
                exceptionDisp = 1;
                ml->pageNum = 5;
                menuStatus = 1;
                bgStatus = 1;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetSkillList(cmnd->base->id, ml->page, sl, 1);
                proccess++;

                break;
            case 1:

                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = 0;
                }

                SetSkillList(cmnd->base->id, ml->page, sl, 1);
                {
                    int i;
                    i = OkCancelPush();
                    if (i == saveData->assignPADcancel) {
                        BackMenu();
                        break;
                    }
                    if (i == saveData->assignPADok) {
                        if (sl[ml->select] >= 0) {
                            if (ccGetSkillParam(sl[ml->select])->cost > cmnd->GetSP()) {
                                menuStatus = 3;
                                waitCount = 1;
                                proccess = 10;
                            }
                            else {
                                chatSkill = sl[ml->select];
                                ChangeMenu(kMenuChat3);
                                break;
                            }
                        }
                    }
                }
                ccMsgData m;
                ccSkillParam* skp;
                m.emode = 0x100;
                if (sl[ml->select] >= 0) {
                    skp = ccGetSkillParam(sl[ml->select]);
                    m.str[0] = skp->name;
                    m.str[1] = ccKanjiStrSeparate(skp->str, 0);
                    m.str[2] = ccKanjiStrSeparate(skp->str, 1);
                    m.str[3] = ccKanjiStrSeparate(skp->str, 2);
                }
                else {
                    m.str[0] = 0;
                    m.str[1] = 0;
                    m.str[2] = 0;
                    m.str[3] = 0;
                }
                ccMsg->DispMsg(&m, 0);
                break;
            case 10:

                if (!menuStatus) {
                    ccMsg->OpenInfo(ccKanjiStrSeparate(skillMenuHelp[waitCount], 0), 0, 0, 0, -1, -1);
                    proccess++;
                }
                break;
            case 11:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 6) {
                    BackMenu();
                }
                break;
            }
        }

        // Picks the order's target; area skills fill subTarget
        void ccMenuCtrl::DrawTargetNames()
        {
            auto& list = menuList[menu];
            list.my = menuTargets.size();
            list.y = std::min<int>(list.my, 8);
            list.select = std::clamp<int>(list.select, 0, list.my - 1);
            list.dy = std::clamp<int>(list.dy, 0, list.my - list.y);
            SelectScr(0, 0, 0);
            char names[177] {};
            for (int row = 0; row < list.y; ++row) {
                ccKanjiStrcat(names, NameOf(menuTargets[list.dy + row]), 16);
            }
            menuKanji->Extract(names);
        }

        void ccMenuCtrl::ChatMenu3()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int y;
            ccChar* cmnd;
            ccChar* cmndc;
            sceVu0FVECTOR pos;
            ccCondition* con;
            ccSkillParam* spm;
            ccChar* cmndt;
            sceVu0FVECTOR pos0;
            sceVu0FVECTOR pos1;
            float dist;
            const char* strc;
            ccMsgData m;

            ml = &menuList[menu];
            y = 0;
            cmnd = 0;
            for (i = 1; i < 3; i++) {
                cmnd = ccPartyManager.GetMemberChar(i);
                if (cmnd) {
                    if (chatMember == y) {
                        break;
                    }

                    y++;
                }
            }

            menuTargets.clear();
            if (chatSkill >= 0 && (ccGetSkillParam(chatSkill)->targetType & 3)) {
                for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                    ccChar* c = ccPartyManager.memberChar[i];
                    if (c) {
                        // Skill 180 revives: it lists only the dead
                        con = c->GetCondition();
                        if (chatSkill == 180) {
                            if (con->dead == 0 || con->dead == 5) {
                                continue;
                            }
                        }
                        else if (con->dead != 0) {
                            continue;
                        }

                        menuTargets.push_back(c);
                    }
                }
            }
            else {
                for (cmndc = cmndSortRoot; cmndc; cmndc = cmndc->cmndSort) {
                    if (cmndc->cmndDist <= 2200.0f) {
                        con = cmndc->GetCondition();
                        if ((cmndc->base->type & 0xE0) && con->dead == 0) {
                            sceVu0CopyVector(pos, cmndc->pos);
                            if (ccCheckCameraDeg(pos, 0x1400)) {
                                menuTargets.push_back(cmndc);
                            }
                        }
                    }
                }
            }

            if (proccess <= 1 && menuTargets.empty()) {
                ml->my = 0;
                ml->y = 0;
                ml->disp = 4;
                OpenInfo1(targetMenuWarn);
                proccess = 10;
                return;
            }

            switch (proccess) {
            case 0:
                ml->select = 0;
                ml->dy = 0;
                ml->disp = 6;
                menuStatus = 1;
                bgStatus = 3;
                proccess++;
                [[fallthrough]];
            case 1:
                DrawTargetNames();
                cmndt = menuTargets[ml->select];
                ccChangeCmndTarget(cmndt);
                spm = ccGetSkillParam(chatSkill);
                subTarget.clear();
                if (spm->type & 0x6000) {
                    sceVu0CopyVector(pos0, cmndTarget->posP);
                    if (cmndTarget->base->type & 6) {
                        cmndc = cmndPcRoot;
                    }
                    else if (cmndTarget->base->type & 0xE0) {
                        cmndc = cmndEneRoot;
                    }
                    else {
                        cmndc = cmndObjRoot;
                    }

                    for (i = 0; cmndc; cmndc = cmndc->cmndLink) {
                        if (cmndc != cmndTarget && cmndc->condition.dead == 0) {
                            sceVu0CopyVector(pos1, cmndc->posP);
                            sceVu0SubVector(pos1, pos1, pos0);
                            pos1[2] = 0.0f;
                            pos1[3] = 1.0f;
                            dist = sqrtf(sceVu0InnerProduct(pos1, pos1));
                            if (dist <= spm->targetRange + BaseOf(cmndc)->width) {
                                subTarget.push_back(cmndc);
                            }
                        }
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccChangeCmndTarget(0);
                    bgStatus = 1;
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    if (PC_CoopMenuActive()) {
                        PC_CoopOrder(menuTargets[ml->select], chatAction == 5 ? chatSkill : -1);
                        ccChangeCmndTarget(0);
                        CloseMenu();
                        return;
                    }
                    str[0] = 0;
                    if (cmnd) {
                        ((ccSpcChar*)cmnd)->RequestChatCmd(chatAction, cmndt, chatSkill);
                        imoq::AppendText(str, cmnd->base->name);
                    }

                    imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 0));
                    switch (chatAction) {
                    case 11:
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 1));
                        imoq::AppendText(str, cmndt->base->name);
                        imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 10));
                        OpenChat(plw.pw, str);
                        break;
                    case 5:
                        if (cmndt != plw.pw) {
                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 4));
                            imoq::AppendText(str, ccGetSkillParam(chatSkill)->name);
                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 3));
                            if (cmndt == cmnd) {
                                imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 2));
                            }
                            else {
                                imoq::AppendText(str, cmndt->base->name);
                            }

                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 10));
                        }
                        else {
                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 4));
                            imoq::AppendText(str, ccGetSkillParam(chatSkill)->name);
                            imoq::AppendText(str, ccKanjiStrSeparate(chatActionStr, 10));
                        }

                        OpenChat(plw.pw, str);
                        break;
                    }

                    ccChangeCmndTarget(0);
                    CloseMenu();
                }
                break;
            case 10:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            }

            if (proccess == 1) {
                y = 12;
                if (chatSkill >= 0) {
                    y = 13;
                }

                strc = chatMenuHelp[y];
                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(strc, 0);
                m.str[2] = ccKanjiStrSeparate(strc, 1);
                m.str[3] = ccKanjiStrSeparate(strc, 2);
                ccMsg->DispMsg(&m, 0);
            }
        }

        void ccMenuCtrl::SkillMenu()
        {
            ccMenuList* ml;
            short sl[20];
            int x;
            int i;
            ccMsgData m;
            ccSkillParam* skp;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                exceptionDisp = 1;
                if (!saveData->plcol) {
                    ml->pageNum = 5;
                }
                else {
                    ml->pageNum = 6;
                    if (ml->page == 5) {
                        drainStatus = 1;
                    }
                    else {
                        drainStatus = 3;
                    }
                }

                bgStatus = 1;
                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }

                if (ml->page < 0) {
                    ml->page = 0;
                }

                SetSkillList(0, ml->page, sl, 1);
                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                    if (ml->page == 5) {
                        drainStatus = 1;
                    }
                    else {
                        drainStatus = 3;
                    }
                }

                SetSkillList(0, ml->page, sl, 1);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    drainStatus = 3;
                    BackMenu();
                    break;
                }

                if (i == saveData->assignPADok) {
                    if (sl[ml->select] >= 0) {
                        if (!game->area) {
                            menuStatus = 3;
                            drainStatus = 3;
                            waitCount = 0;
                            proccess++;
                            break;
                        }

                        if (ccGetSkillParam(sl[ml->select])->cost > plw.pw->GetSP()) {
                            menuStatus = 3;
                            drainStatus = 3;
                            waitCount = 1;
                            proccess++;
                            break;
                        }

                        if ((sl[ml->select] == 2 || sl[ml->select] == 3 || sl[ml->select] == 4 || sl[ml->select] == 5)
                            && (!eventMng->CheckOperate(17, 0) || saveData->eventStatus[40])) {
                            menuStatus = 3;
                            drainStatus = 3;
                            if (volumeNum >= 4) {
                                waitCount = 3;
                            }
                            else {
                                waitCount = 2;
                            }

                            proccess++;
                            break;
                        }

                        ChangeMenu(kMenuTarget);
                        break;
                    }
                }

                m.emode = 0x100;
                if (sl[ml->select] >= 0) {
                    skp = ccGetSkillParam(sl[ml->select]);
                    m.str[0] = skp->name;
                    m.str[1] = ccKanjiStrSeparate(skp->str, 0);
                    m.str[2] = ccKanjiStrSeparate(skp->str, 1);
                    m.str[3] = ccKanjiStrSeparate(skp->str, 2);
                }
                else {
                    m.str[0] = 0;
                    m.str[1] = 0;
                    m.str[2] = 0;
                    m.str[3] = 0;
                }

                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                if (!menuStatus) {
                    if (waitCount == 2) {
                        OpenInfo2(ccKanjiStrSeparate(skillMenuHelp[waitCount], 0), ccKanjiStrSeparate(skillMenuHelp[waitCount], 1));
                    }
                    else {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(skillMenuHelp[waitCount], 0), 0, 0, 0, -1, -1);
                    }

                    proccess++;
                }
                break;
            case 3:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 4:
                if (PC_MenuWait(waitCount) > 6) {
                    if (ml->page == 5) {
                        drainStatus = 1;
                    }
                    else {
                        drainStatus = 3;
                    }

                    menuStatus = 1;
                    exceptionDisp = 1;
                    proccess = 1;
                }
                break;
            }
        }

        // Unusable skills are greyed and flagged in reverseHead
        void ccMenuCtrl::SkillMenuDisp()
        {
            ccMenuList* ml;
            ccChar* cmnd;

            ml = &menuList[menu];
            cmnd = 0;
            if (menu == kMenuChat2) {
                int y;
                int i;

                y = 0;
                for (i = 1; i < 3; i++) {
                    cmnd = ccPartyManager.GetMemberChar(i);
                    if (cmnd) {
                        if (chatMember == y) {
                            break;
                        }

                        y++;
                    }
                }
            }
            else {
                cmnd = plw.pw;
            }

            int n1;
            int df;
            short sl[20];
            int kn;
            int ski;
            char str[177];
            int my;

            menuWindow->SetType(1);
            if (exceptionDisp == 1) {
                menuWindow->SetColor(7);
                menuKanji->SetColor(7);
                settingKanji[0]->SetColor(7);
                font->SetColor(7);
            }
            else {
                menuWindow->SetColor(0);
                menuKanji->SetColor(0);
                settingKanji[0]->SetColor(0);
                font->SetColor(0);
            }

            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(kanjiAlpha);
            settingKanji[0]->SetAlpha(kanjiAlpha);
            font->SetAlpha(kanjiAlpha);
            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos((ml->x + 2) * 14 + 23, 64.0f);
            menuWindow->DispButton(6);
            menuWindow->SetCenter(0.0f, 0.0f);
            if (kanjiAlpha > 0) {
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->SetPos((ml->page + 2) * 14 + 39, 84.0f);
                my = 0;
                menuKanji->MakePacket(my, 1);
                menuKanji->Extract(ccKanjiStrSeparate(skillMenuTag, ml->page));
            }

            n1 = ml->x;
            if (ml->y < ml->my) {
                n1--;
            }

            df = 3;
            if (exceptionDisp == 2) {
                df = 2;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, n1, ml->select + ml->page * 20, alpha, df);
            SetSkillList(cmnd->base->id, ml->page, sl, 0);
            if (kanjiAlpha > 0) {
                int i;
                int x;
                int y;

                kn = 0;
                ski = 0;
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[1]->SetClm(16, 0, 0, 1);
                font->SetType(1);
                str[0] = 0;
                for (i = 0; i < std::ssize(sl); i++) {
                    if (sl[i] >= 0 && ml->dy <= i) {
                        ccKanjiStrcat(str, ccGetSkillParam(sl[i])->name, 16);
                        if (!game->area || ccGetSkillParam(sl[i])->cost > cmnd->GetSP()) {
                            reverseHead |= 1 << i;
                        }
                        else if (ccCheckSkillUseful(sl[i])) {
                            reverseHead &= ~(1 << i);
                        }
                        else {
                            reverseHead |= 1 << i;

                            // Menu 72: an ordered member can still use most skills
                            if (menu == kMenuChat2 && sl[i] != 180) {
                                if (game->inBattle) {
                                    reverseHead &= ~(1 << i);
                                }
                                else if (ml->page != 0 && ml->page != 1 && ml->page != 4) {
                                    reverseHead &= ~(1 << i);
                                }
                            }
                        }

                        if (reverseHead & (1 << i)) {
                            settingKanji[ski]->SetColor(0);
                            font->SetColor(0);
                        }
                        else {
                            settingKanji[ski]->SetColor(7);
                            font->SetColor(7);
                        }

                        settingKanji[ski]->SetAlpha(kanjiAlpha);
                        font->SetAlpha(kanjiAlpha);
                        y = (kn + ski * 8) * 20 + 112;
                        settingKanji[ski]->SetPos(53.0f, y);
                        settingKanji[ski]->MakePacket(kn, 1);
                        x = 221;
                        font->SetPos(x, y);
                        font->MakeNum(0, 3, ccGetSkillParam(sl[i])->cost);
                        kn++;
                        if (kn >= 8) {
                            settingKanji[ski]->Extract(str);
                            str[0] = 0;
                            kn = 0;
                            ski++;
                        }

                        if (ski > 0) {
                            break;
                        }
                    }
                }

                if (kn) {
                    settingKanji[ski]->Extract(str);
                }
            }
        }

        // Sprite Ocarina (13, 1) leaves the dungeon after a confirmation
        void ccMenuCtrl::ItemMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            int x;
            ccItemList* il;
            int i;
            int useful;
            int in;
            ccMsgData m;
            const char* strT;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                exceptionDisp = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetItemList(0, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:

                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                    break;
                }
                if (i == saveData->assignPADok) {
                    useful = ccCheckItemUseful(il->category, il->id);

                    if (il->category >= 0) {
                        if (!useful) {
                            menuStatus = 3;
                            waitCount = 0;
                            proccess++;
                            break;
                        }

                        if (game->area == 0 && il->category != 12 && (il->category != 15 || !useful)) {
                            menuStatus = 3;
                            waitCount = 1;
                            proccess++;
                        }
                        else if (useful == 2) {
                            menuStatus = 3;

                            if (il->category == 13 && il->id == 1) {
                                if (game->area != 2) {
                                    waitCount = 3;
                                    proccess++;
                                    break;
                                }

                                if (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9) {
                                    waitCount = 3;
                                    proccess++;
                                    break;
                                }

                                if (game->inBattle) {
                                    waitCount = 5;
                                    proccess++;
                                    break;
                                }

                                if (!eventMng->CheckOperate(14, 1)) {
                                    waitCount = 4;
                                    proccess++;
                                    break;
                                }
                                menuWindow->InitCursol(1);
                                menuWindowPr->InitCursol(1);
                                proccess = 10;
                                break;
                            }
                            if (il->category != 15) {
                                saveData->DelItem(0, il->category, il->id, 1);
                            }
                            in = (il->category << 16) | (il->id & 0xFFFF);
                            UseItemSelf(in);
                            if (il->category != 13 || il->id != 1) {
                                CloseMenu();
                            }
                            break;
                        }
                        else if (useful == 1) {
                            ChangeMenu(kMenuTarget);
                            break;
                        }
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:

                if (!menuStatus) {
                    strT = ccKanjiStrSeparate(itemMenuHelp[waitCount], 1);
                    if (strT[0] == 0) {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(itemMenuHelp[waitCount], 0), 0, 0, 0, -1, -1);
                    }
                    else {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(itemMenuHelp[waitCount], 0), strT, 0, 0, -1, -1);
                    }

                    proccess++;
                }
                break;
            case 3:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 4:
                if (PC_MenuWait(waitCount) > 6) {
                    menuStatus = 1;
                    exceptionDisp = 1;
                    proccess = 1;
                }
                break;
            case 10:

                if (!menuStatus) {
                    ccMsg->OpenInfo(ccKanjiStrSeparate(itemMenuHelp[9], 0), 0, 0, 0, -1, -1);
                    exceptionDisp = 0;
                    reverseHead = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 1;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 11:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess += 2;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess += 2;
                    }
                    else {
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 12:
                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    saveData->DelItem(0, 13, 1, 1);
                    ccUseItemRequest(plw.pw, plw.pw, 0xD0001, 0);
                }
                break;
            case 13:
                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            }
        }

        static inline int ItemCode(int category, int id)
        {
            return (category << 16) + (id & 0xFFFF);
        }

        // Shared by the item, shop, storage and party item screens
        void ccMenuCtrl::ItemMenuDisp()
        {
            ccMenuList* ml;
            ccChar* cmnd;

            ml = &menuList[menu];
            cmnd = 0;
            if (menu == kMenuItemStatus) {
                int y;
                int i;

                y = 0;
                for (i = 0; i < 3; i++) {
                    cmnd = ccPartyManager.GetMemberChar(i);
                    if (cmnd) {
                        if (y == temp[0]) {
                            break;
                        }

                        y++;
                    }
                }
            }
            else {
                cmnd = plw.pw;
            }

            ccItemList itlist[40];

            SetItemList(cmnd->base->id, ml->page, itlist, 0);
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            {
                int in;
                ccItemList* il;
                int i;

                in = 0;
                il = saveData->GetItemList(cmnd->base->id);
                for (i = 0; i < 40; il++, i++) {
                    if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                        in++;
                    }
                }

                font->SetPos(87, 56);
                font->MakeNum(0, 2, in);
                font->MakePacketStr((char*)menuSlashStr, 0);
                font->MakeNum(0, 2, 40);
                if (cmnd == plw.pw) {
                    int ins;
                    int i;

                    ins = 0;
                    std::span<ccItemList> stored = saveData->GetPlItemList();
                    il = stored.data();
                    for (i = 0; i < std::ssize(stored); il++, i++) {
                        if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                            ++ins;
                        }
                    }

                    font->SetPos(159, 56);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), ins);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), std::ssize(stored));
                }
            }

            int n1;
            int df;
            int kn;
            int ski;
            char str[177];
            int my;

            if (exceptionDisp == 1) {
                menuWindow->SetColor(7);
                menuKanji->SetColor(7);
                settingKanji[0]->SetColor(7);
                itemIcon->SetColor(7);
                font->SetColor(7);
            }
            else {
                menuWindow->SetColor(0);
                menuKanji->SetColor(0);
                settingKanji[0]->SetColor(0);
                itemIcon->SetColor(0);
                font->SetColor(0);
            }

            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(kanjiAlpha);
            settingKanji[0]->SetAlpha(kanjiAlpha);
            itemIcon->SetAlpha(kanjiAlpha);
            font->SetAlpha(kanjiAlpha);
            menuWindow->SetType(1);
            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);
            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos((ml->x + 2) * 14 + 23, 64.0f);
            menuWindow->DispButton(6);
            menuWindow->SetCenter(0.0f, 0.0f);
            if (kanjiAlpha > 0) {
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->SetPos((ml->page + 2) * 14 + 39, 84.0f);
                my = 0;
                menuKanji->MakePacket(my, 1);
                menuKanji->Extract(ccKanjiStrSeparate(itemMenuTag, ml->page));
            }

            n1 = ml->x;
            if (ml->y < ml->my) {
                n1--;
            }

            df = 3;
            if (exceptionDisp == 2) {
                df = 2;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, n1, ml->select + (ml->page << 8), alpha, df);
            if (kanjiAlpha > 0) {
                int i;
                ccItemList* il;
                int rh;
                int useful;

                kn = 0;
                ski = 0;
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[1]->SetClm(16, 0, 0, 1);
                font->SetType(1);
                str[0] = 0;
                for (i = 0; i < std::ssize(itlist); i++) {
                    il = &itlist[i];
                    if (il->category >= 0 && ml->dy <= i) {
                        ccKanjiStrcat(str, ccGetItemName(il), 16);
                        if (menu == kMenuItem) {
                            rh = 0;
                            useful = ccCheckItemUseful(il->category, il->id);
                            if (!useful) {
                                rh |= 1;
                            }
                            else if (game->area == 0 && il->category != 12 && (il->category != 15 || !useful)) {
                                rh |= 1;
                            }
                            else if (useful == 2) {
                                rh &= ~1;
                                if (il->category == 13 && il->id == 1) {
                                    if (game->area != 2) {
                                        rh |= 1;
                                    }
                                    else if (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9) {
                                        rh |= 1;
                                    }
                                    else if (game->inBattle) {
                                        rh |= 1;
                                    }

                                    if (!eventMng->CheckOperate(14, 1)) {
                                        rh |= 1;
                                    }
                                }
                            }
                            else if (useful == 1) {
                                rh |= 1;
                                if (il->category == 13 && il->id == 0) {
                                    // Needs a target in view and in range
                                    ccChar* cmnd;
                                    sceVu0FVECTOR pos;

                                    for (cmnd = PC_SortRoot(); cmnd; cmnd = cmnd->GetCmndSort()) {
                                        if (cmnd->cmndDist <= 7000.0f && (cmnd->base->type & 0x28000)) {
                                            sceVu0CopyVector(pos, cmnd->pos);
                                            if (ccCheckCameraDeg(pos, 0x1400)) {
                                                rh &= ~1;
                                                break;
                                            }
                                        }
                                    }
                                }
                                else if (il->category == 10 && il->id >= 18) {
                                    rh &= ~1;
                                }
                                else {
                                    int sid;

                                    sid = ccGetItemParam(ItemCode(il->category, il->id))->skillID;
                                    if (ccCheckSkillUseful(sid)) {
                                        rh &= ~1;
                                    }
                                }
                            }

                            if (rh & 1) {
                                settingKanji[ski]->SetColor(0);
                                itemIcon->SetColor(0);
                                font->SetColor(0);
                            }
                            else {
                                settingKanji[ski]->SetColor(7);
                                itemIcon->SetColor(7);
                                font->SetColor(7);
                            }

                            settingKanji[ski]->SetAlpha(kanjiAlpha);
                            itemIcon->SetAlpha(kanjiAlpha);
                            font->SetAlpha(kanjiAlpha);
                        }
                        else if (menu == kMenuItemDraw || menu == kMenuItemDeposit) {
                            if (reverseHead & (1 << (i - ml->dy))) {
                                if (exceptionDisp == 1) {
                                    settingKanji[ski]->SetColor(0);
                                    itemIcon->SetColor(0);
                                    font->SetColor(0);
                                }
                                else {
                                    settingKanji[ski]->SetColor(8);
                                    itemIcon->SetColor(8);
                                    font->SetColor(8);
                                }
                            }
                            else if (exceptionDisp == 1) {
                                settingKanji[ski]->SetColor(7);
                                itemIcon->SetColor(7);
                                font->SetColor(7);
                            }
                            else {
                                settingKanji[ski]->SetColor(0);
                                itemIcon->SetColor(0);
                                font->SetColor(0);
                            }

                            settingKanji[ski]->SetAlpha(kanjiAlpha);
                            itemIcon->SetAlpha(kanjiAlpha);
                            font->SetAlpha(kanjiAlpha);
                        }

                        int x;
                        int y;

                        y = (kn + ski * 8) * 20 + 112;
                        itemIcon->SetPos(51.0f, y - 2);
                        itemIcon->MakePacket(ccGetItemIcon(il->category, il->id), 1);
                        settingKanji[ski]->SetPos(67.0f, y);
                        settingKanji[ski]->MakePacket(kn, 1);
                        if (menu == kMenuSell) {
                            x = 187;
                            font->SetPos(x, y);
                            font->MakeNum(0, 7, ccGetItemPrice(il->category, il->id) / 2);
                            font->MakePacketStr((char*)"GP", 0);
                        }
                        else {
                            x = 235;
                            font->SetPos(x, y);
                            font->MakeNum(0, 2, il->num);
                        }

                        kn++;
                        if (kn >= 8) {
                            settingKanji[ski]->Extract(str);
                            str[0] = 0;
                            kn = 0;
                            ski++;
                        }

                        if (ski > 0) {
                            break;
                        }
                    }
                }

                if (kn) {
                    settingKanji[ski]->Extract(str);
                }
            }
        }

        // Grunty Flute is (15, 49); books are (15, 273..280). Mutation: the flute picks one of the callable grunties
        void ccMenuCtrl::ImportantItemMenu()
        {
            int useful;
            int i;
            int x;
            ccItemList* il;
            ccMsgData m;
            ccMenuList* ml;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                exceptionDisp = 1;
                bgStatus = 1;
                if (!saveData->plcol) {
                    ml->pageNum = 2;
                }
                else if (saveData->parodyFlag) {
                    ml->pageNum = 3;
                }
                else {
                    ml->pageNum = 4;
                }

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }

                if (ml->page < 0) {
                    ml->page = 0;
                }

                SetImportantItemList(ml->page, true);
                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                SetImportantItemList(ml->page, true);
                il = &importantItems[ml->select];
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                    break;
                }

                if (i == saveData->assignPADok) {
                    useful = ccCheckItemUseful(il->category, il->id);
                    if (il->category >= 0) {
                        if (!useful) {
                            menuStatus = 3;
                            waitCount = 0;
                            proccess = 10;
                            break;
                        }

                        if (game->area == 0 && il->category != 12 && (il->category != 15 || !useful)) {
                            menuStatus = 3;
                            waitCount = 1;
                            proccess = 10;
                        }
                        else if (useful == 2) {
                            menuStatus = 3;
                            if (il->category == 15 && il->id == 49) {
                                // Fields 66, 67 and 91 refuse the flute too
                                int field = game->field;

                                if (game->area == 1 && (field == 13 || field == 66 || field == 67 || field == 91)) {
                                    waitCount = 4;
                                    proccess = 10;
                                    break;
                                }

                                if (game->inBattle) {
                                    waitCount = 5;
                                    proccess = 10;
                                    break;
                                }

                                if (game->area != 1) {
                                    if (game->area == 2 && (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9)) {
                                        waitCount = 4;
                                        proccess = 10;
                                        break;
                                    }

                                    waitCount = 2;
                                    proccess = 10;
                                    break;
                                }

                                proccess = 20;
                                break;
                            }

                            if (IsRyuBook(il) && game->area != 0) {
                                waitCount = 8;
                                proccess = 10;
                                break;
                            }

                            proccess++;
                            break;
                        }
                        else if (useful == 1) {
                            ChangeMenu(kMenuTarget);
                            break;
                        }
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                if (!menuStatus) {
                    ccItemList* il;
                    int in;
                    int fn;

                    SetImportantItemList(ml->page, true);
                    il = &importantItems[ml->select];
                    in = (il->category << 16) | (il->id & 0xFFFF);
                    UseItemSelf(in);
                    if (il->category == 15 && il->id == 49) {
                        CloseMenu();
                        break;
                    }
                    if (IsRyuBook(il)) {
                        plw.pw->pauseSW = 1;
                        fn = menuFade->EntryFade(1, 0x80000000, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                        ccMsg->CloseInstant();
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                        Disp();
                        ccBreathThread(1);
                        ccSleepAllThread();
                        StillOn();
                        menuFade->ContinueFade(fn, 10, 0);
                        while (menuFade->CheckFade(fn)) {
                            Disp();
                            ccBreathThread(1);
                        }

                        menuFade->DeleteFade(fn);
                        bgStatus = 1;
                        waitCount = 5;
                        proccess = 12;
                        break;
                    }

                    waitCount = 0;
                    proccess = 12;
                }
                break;
            case 20:
                if (!menuStatus) {
                    char str[64];
                    int kind;
                    int pn;
                    int n;

                    // List the grunties that can be called and let the player pick one
                    n = 0;
                    str[0] = 0;
                    for (kind = 0; kind < 3; kind++) {
                        pn = ccPgAdultCheck(game->server, kind);
                        if (pn >= 0) {
                            ccKanjiStrcat(str, ccGetNpcParam(pn + 145)->base.name, 16);
                            n++;
                        }
                    }

                    if (n <= 0) {
                        OpenInfo2(ccKanjiStrSeparate(puccigusoCallWarnStr, 0), ccKanjiStrSeparate(puccigusoCallWarnStr, 1));
                        waitCount = 0;
                        proccess++;
                        break;
                    }

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 7;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    temp[0] = ml->select;
                    temp[1] = ml->my;
                    ml->select = 0;
                    ml->x = 9;
                    ml->y = n;
                    ml->my = n;
                    menuKanji->Extract(str);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 30;
                }
                break;
            case 21:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 22:
                if (PC_MenuWait(waitCount) > 6) {
                    menuStatus = 1;
                    proccess = 0;
                }
                break;
            case 30:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 35;
                    break;
                }

                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                    break;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(puccigusoSelectStr, 0);
                m.str[2] = ccKanjiStrSeparate(puccigusoSelectStr, 1);
                m.str[3] = 0;
                ccMsg->DispMsg(&m, 0);
                break;
            case 31:
                if (!menuStatus) {
                    menuStatus = 1;
                    ml->disp = 4;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->select = temp[0];
                    ml->my = temp[1];
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 0;
                }
                break;
            case 35:
                if (!menuStatus) {
                    int pn;
                    int n;

                    ml->disp = 4;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->my = temp[1];
                    pn = -1;
                    n = 0;
                    for (i = 0; i < 3; i++) {
                        pn = ccPgAdultCheck(game->server, i);
                        if (pn >= 0) {
                            if (ml->select == n) {
                                break;
                            }
                            n++;
                        }
                    }

                    ml->select = temp[0];
                    ccUseItemRequest(plw.pw, plw.pw, 0xF0031, pn);
                    CloseMenu();
                }
                break;
            case 10:
                if (!menuStatus) {
                    const char* strT;

                    strT = ccKanjiStrSeparate(itemMenuHelp[waitCount], 1);
                    if (strT[0] == 0) {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(itemMenuHelp[waitCount], 0), 0, 0, 0, -1, -1);
                    }
                    else {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(itemMenuHelp[waitCount], 0), strT, 0, 0, -1, -1);
                    }

                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 6) {
                    menuStatus = 1;
                    exceptionDisp = 1;
                    proccess = 1;
                }
                break;
            }
        }

        void ccMenuCtrl::ImportantItemMenuDisp()
        {
            ccMenuList* ml;
            int n1;
            int kn;
            int ski;
            char str[177];
            int my;
            int i;
            ccItemList* il;
            int rh;
            int useful;

            ml = &menuList[menu];
            menuWindow->SetAlpha(alpha);
            menuWindow->SetType(1);

            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos((ml->x + 2) * 14 + 23, 64.0f);
            menuWindow->DispButton(6);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetCenter(0.0f, 0.0f);
            if (kanjiAlpha > 0) {
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->SetColor(7);
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos((ml->page + 2) * 14 + 39, 84.0f);
                my = 0;
                menuKanji->MakePacket(my, 1);
                menuKanji->Extract(ccKanjiStrSeparate(impItemMenuTag, ml->page));
            }

            n1 = ml->x;
            if (ml->y < ml->my) {
                n1--;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, n1, ml->select + (ml->page << 8), alpha, 3);
            SetImportantItemList(ml->page, false);
            if (kanjiAlpha > 0) {
                kn = 0;
                ski = 0;
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[1]->SetClm(16, 0, 0, 1);
                font->SetType(1);
                str[0] = 0;
                for (i = 0; i < std::ssize(importantItems); i++) {
                    il = &importantItems[i];
                    if (il->category >= 0 && ml->dy <= i) {
                        ccKanjiStrcat(str, ccGetItemName(il), 16);
                        rh = 0;
                        useful = ccCheckItemUseful(il->category, il->id);
                        if (!useful) {
                            rh |= 1;
                        }
                        else if (game->area == 0 && il->category != 12 && (il->category != 15 || !useful)) {
                            rh |= 1;
                        }
                        else if (useful == 2) {
                            rh &= ~1;

                            // Grunty Flute: field only, outside battle
                            if (il->category == 15 && il->id == 49) {
                                if (game->inBattle) {
                                    rh |= 1;
                                }
                                else if (game->area != 1) {
                                    rh |= 1;
                                }
                                else if (game->area == 1 && (game->field == 13 || game->field == 66 || game->field == 67 || game->field == 91)) {
                                    rh |= 1;
                                }
                            }

                            if (IsRyuBook(il) && game->area != 0) {
                                rh |= 1;
                            }
                        }

                        if (rh & 1) {
                            settingKanji[ski]->SetColor(0);
                            font->SetColor(0);
                        }
                        else {
                            settingKanji[ski]->SetColor(7);
                            font->SetColor(7);
                        }

                        settingKanji[ski]->SetAlpha(kanjiAlpha);
                        font->SetAlpha(kanjiAlpha);
                        int x;
                        int y;

                        y = (kn + ski * 8) * 20 + 112;
                        settingKanji[ski]->SetPos(67.0f, y);
                        settingKanji[ski]->MakePacket(kn, 1);
                        x = 235;
                        font->SetPos(x, y);
                        font->MakeNum(0, 2, il->num);
                        kn++;
                        if (kn >= 8) {
                            settingKanji[ski]->Extract(str);
                            str[0] = 0;
                            kn = 0;
                            ski++;
                        }

                        if (ski > 0) {
                            break;
                        }
                    }
                }

                if (kn) {
                    settingKanji[ski]->Extract(str);
                }
            }
        }

        void ccMenuCtrl::ThrowItemMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccMsgData m;
            ccItemList* il;
            int x;
            int i;
            int mn;
            char str[41];
            char strN[33];
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                exceptionDisp = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetItemList(0, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:

                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    BackMenu();
                    break;
                }
                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
#ifdef PC_PORT
                    if (il->category >= 0 && !PC_ItemRefused(il->category, il->id)) { // (locked by a UI mod)
#else
                    if (il->category >= 0) {
#endif
                        exceptionDisp = 2;
                        waitCount = 1;
                        proccess++;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:

                SetItemList(0, ml->page, itlist, 0);
                il = &itlist[ml->select];
                mn = il->num;
                if (ccSys->pad[0].repeat & 0x1000) {
                    waitCount++;
                    if (waitCount > mn) {
                        waitCount = mn;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    waitCount--;
                    if (waitCount <= 0) {
                        waitCount = 1;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        waitCount -= 10;
                        ccSeOn(17);
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(itemMenuHelp[6], 0);
                m.str[2] = ccKanjiStrSeparate(itemMenuHelp[6], 1);
                m.str[3] = ccKanjiStrSeparate(itemMenuHelp[6], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:

                if (!menuStatus) {
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    str[0] = 0;
                    imoq::AppendText(str, ccKanjiStrSeparate(itemMenuHelp[7], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(il->category, il->id));
                    imoq::AppendText(str, "#W.");

                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        SetItemList(0, ml->page, itlist, 0);
                        il = &itlist[ml->index];
                        saveData->DelItem(0, il->category, il->id, waitCount);
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 5:
                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    SetItemList(0, ml->page, itlist, 1);
                    proccess = 1;
                }
                break;
            }
        }

        void ccMenuCtrl::ThrowItemMenuDisp()
        {
            ccMenuList* ml;
            int x;
            int y;
            ml = &menuList[menu];

            ItemMenuDisp();

            if (exceptionDisp == 2) {
                x = ml->x * 14 + 87;
                y = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                menuWindowPr->SetPos(x, y - 16);
                menuWindowPr->DispSquareW2(5, 2, 1, 0);
                menuWindowPr->DispSelectCursol(x, y, 8, 0, alpha, 6);
                menuKanjiPr->Extract(shopStr);
                menuKanjiPr->SetClm(16, 0, 0, 1);
                menuKanjiPr->SetColor(7);
                menuKanjiPr->SetAlpha(alpha);
                menuKanjiPr->SetPos(x + 14, y);
                menuKanjiPr->MakePacket(6, 1);
                font->SetColor(22);
                font->SetAlpha(alpha);

                font->SetPos(x + 106, y);
                font->MakeNum(0, 2, waitCount);
            }
        }

        static inline float& WidthOf(ccCharBaseParam * base)
        {
            return base->width;
        }

        // Target of the last menu's skill or item; area skills fill subTarget
        void ccMenuCtrl::TargetMenu()
        {
            ccMenuList* ml;
            ccMenuList* mlPrev;
            int sid;
            ccChar* cmnd;
            int tt;
            float tr;
            ccItemList itlist[40];
            short sl[20];
            ccSkillParam* spm;
            ccItemParam* ipm;

            ml = &menuList[menu];
            mlPrev = &menuList[ml->prev];
            switch (proccess) {
            case 0:
                ml->select = 0;
                subTarget.clear();

                proccess++;
                [[fallthrough]];
            case 1:
                tt = 0;
                tr = 0.0f;
                spm = 0;
                ipm = 0;
                sid = -1;
                menuTargets.clear();
                switch (ml->prev) {
                case 4:
                    SetSkillList(0, mlPrev->page, sl, 0);
                    sid = sl[mlPrev->select];
                    spm = ccGetSkillParam(sid);
                    break;
                case 5: {
                    ccItemList* il;

                    SetItemList(0, mlPrev->page, itlist, 0);
                    il = &itlist[mlPrev->select];
                    ipm = ccGetItemParam((il->category << 16) + (il->id & 0xFFFF));
                    if (il->category == 13 && il->id == 0) {
                        sceVu0FVECTOR pos;

                        for (cmnd = PC_SortRoot(); cmnd; cmnd = cmnd->GetCmndSort()) {
                            if (cmnd->cmndDist <= 7000.0f && (cmnd->base->type & 0x28000)) {
                                sceVu0CopyVector(pos, cmnd->pos);
                                if (ccCheckCameraDeg(pos, 0x1400)) {
                                    menuTargets.push_back(cmnd);
                                }
                            }
                        }

                        goto targetsReady;
                    }
                    else if (il->category == 10 && il->id >= 18) {
                        int i;

                        for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                            cmnd = ccPartyManager.memberChar[i];
                            if (cmnd && cmnd->condition.dead == 0) {
                                menuTargets.push_back(cmnd);
                            }
                        }

                        goto targetsReady;
                    }
                    else {
                        sid = ipm->skillID;
                        if (sid >= 0) {
                            spm = ccGetSkillParam(sid);
                        }
                    }
                    break;
                }
                }

                if (spm) {
                    int i;

                    tt = spm->targetType;
                    tr = spm->triggerRange;
                    if (tt & 3) {
                        for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                            cmnd = ccPartyManager.memberChar[i];
                            if (cmnd) {
                                if (sid == 180) {
                                    if (cmnd->condition.dead == 0 || cmnd->condition.dead == 5) {
                                        continue;
                                    }
                                }
                                else if (cmnd->condition.dead != 0) {
                                    continue;
                                }

                                menuTargets.push_back(cmnd);
                            }
                        }
                    }

                    cmnd = PC_SortRoot();
                    while (cmnd) {
                        sceVu0FVECTOR pos;
                        int i;

                        if (cmnd->cmndDist <= tr + cmnd->base->width && (tt & cmnd->base->type) && !(cmnd->base->type & 3) && cmnd->condition.dead == 0) {
                            sceVu0CopyVector(pos, cmnd->pos);
                            i = ccCheckCameraDeg(pos, 0x1400);
                            if (i) {
                                if ((sid == 2 || sid == 3 || sid == 4 || sid == 5)) {
                                    if (cmnd->base->type & 0x60) {
                                        ccEnemyParam* ep = (ccEnemyParam*)cmnd->personality;

                                        if (ep->PPcount == 0) {
                                            cmnd = cmnd->cmndSort;
                                            continue;
                                        }
                                    }
                                    else if (cmnd->base->type & 0x80) {
                                        ccBossParam* ep = (ccBossParam*)cmnd->personality;

                                        if (ep->PPcount == 0) {
                                            cmnd = cmnd->cmndSort;
                                            continue;
                                        }
                                    }
                                }

                                menuTargets.push_back(cmnd);
                            }
                        }

                        cmnd = cmnd->cmndSort;
                    }
                }
            targetsReady:
                subTarget.clear();
                if (tt != -1 && menuTargets.empty()) {
                    ml->disp = 4;
                    if ((sid == 2 || sid == 3 || sid == 4 || sid == 5)) {
                        OpenInfo2(ccKanjiStrSeparate(targetMenuDrainWarn, 0), ccKanjiStrSeparate(targetMenuDrainWarn, 1));
                    }
                    else {
                        OpenInfo1(targetMenuWarn);
                    }

                    proccess++;
                    break;
                }

                if ((sid == 2 || sid == 3 || sid == 4 || sid == 5) && drainStatus == 0) {
                    drainStatus = 1;
                }

                bgStatus = 3;
                if (tt != -1) {
                    ml->disp = 6;
                    DrawTargetNames();
                    cmndTargetFix = 1;
                    ccChangeCmndTarget(menuTargets[ml->select]);
                    if ((spm && (spm->type & 0x6000)) || sid == 3 || sid == 5) {
                        ccChar* cmndt;
                        sceVu0FVECTOR pos0;

                        cmndt = (spm->type & 0x2000) ? plw.pw : cmndTarget;

                        sceVu0CopyVector(pos0, cmndt->posP);
                        if (cmndTarget->base->type & 6) {
                            cmnd = cmndPcRoot;
                        }
                        else if (cmndTarget->base->type & 0xE0) {
                            cmnd = cmndEneRoot;
                        }
                        else {
                            cmnd = cmndObjRoot;
                        }

                        while (cmnd) {
                            if (cmnd != cmndTarget && cmnd->condition.dead == 0) {
                                if (sid == 3 || sid == 5) {
                                    if (cmnd->base->type & 0x60) {
                                        ccEnemyParam* ep = (ccEnemyParam*)cmnd->personality;

                                        if (ep->PPcount == 0) {
                                            cmnd = cmnd->cmndLink;
                                            continue;
                                        }
                                    }
                                    else if (cmnd->base->type & 0x80) {
                                        ccBossParam* ep = (ccBossParam*)cmnd->personality;

                                        if (ep->PPcount == 0) {
                                            cmnd = cmnd->cmndLink;
                                            continue;
                                        }
                                    }
                                }

                                sceVu0FVECTOR pos1;
                                float dist;

                                sceVu0CopyVector(pos1, cmnd->posP);
                                sceVu0SubVector(pos1, pos1, pos0);
                                pos1[2] = 0.0f;
                                pos1[3] = 1.0f;
                                dist = sqrtf(sceVu0InnerProduct(pos1, pos1));
                                if (dist <= spm->targetRange + cmnd->base->width) {
                                    subTarget.push_back(cmnd);
                                }
                            }

                            cmnd = cmnd->cmndLink;
                        }
                    }

                    char str[177];
                    ccMsgData m;
                    int i;

                    m.emode = 0x100;
                    switch (ml->prev) {
                    case 4:
                        imoq::CopyText(str, spm->name);
                        imoq::AppendText(str, ccKanjiStrSeparate(targetMenuInfo, 1));
                        m.str[0] = 0;
                        m.str[1] = ccKanjiStrSeparate(targetMenuInfo, 0);
                        m.str[2] = str;
                        m.str[3] = 0;
                        ccMsg->DispMsg(&m, 0);
                        break;
                    case 5:
                        imoq::CopyText(str, ipm->name);
                        imoq::AppendText(str, ccKanjiStrSeparate(targetMenuInfo, 1));
                        m.str[0] = 0;
                        m.str[1] = ccKanjiStrSeparate(targetMenuInfo, 0);
                        m.str[2] = str;
                        m.str[3] = 0;
                        ccMsg->DispMsg(&m, 0);
                        break;
                    }

                    i = OkCancelPush();
                    if (i == saveData->assignPADcancel) {
                        cmndTargetFix = 1;
                        ccChangeCmndTarget(0);
                        drainStatus = 3;
                        BackMenu();
                        goto targetReturn;
                    }
                    else if (i == saveData->assignPADok) {
                        drainStatus = 3;
                    }
                    else {
                    targetReturn:
                        return;
                    }
                }

                switch (ml->prev) {
                case 4: {
                    if ((sid == 2 || sid == 3 || sid == 4 || sid == 5)) {
                        int sp;

                        cmndTarget->EntryAffect(plw.pw, 13, 0, 0, 0);
                        for (auto* target : subTarget) {
                            target->EntryAffect(plw.pw, 13, 0, 0, 0);
                        }

                        ccMenu->plAttack = 0;
                        sp = plw.pw->SP - spm->cost;
                        if (sp < 0) {
                            sp = 0;
                        }

                        plw.pw->SP = sp;
                        itemNum = sid;
                        ChangeMenu(kMenuDataDrain);
                        break;
                    }

                    menuStatus = 3;
                    panelStatus = 1;
                    ccSkillRequest(plw.pw, cmndTarget, sid);
                    {
                        int i;

                        if (still) {
                            ccWakeAllThread();
                            Disp();
                            ccBreathThread(1);
                            StillOff();
                        }

                        Disp();
                        ccBreathThread(1);
                        while (ccSkillCheck(plw.pw) >= 2) {
                            Disp();
                            ccBreathThread(1);
                        }

                        ccChangeCmndTarget(0);
                        for (i = 0; i < 6; i += PC_IsFixedTick()) {
                            Disp();
                            ccBreathThread(1);
                        }

                        CloseMenu();
                    }
                    break;
                }
                case 5: {
                    ccItemList* il;

                    if (!cmndTarget) {
                        menuStatus = 3;
                        panelStatus = 1;
                        CloseMenu();
                        break;
                    }
                    il = &itlist[mlPrev->select];
                    saveData->DelItem(0, il->category, il->id, 1);
                    menuStatus = 3;
                    ccChar* user = PC_CoopItemUser(plw.pw);
                    ccUseItemRequest(user, cmndTarget, (il->category << 16) | (unsigned short)il->id, 0);
                    panelStatus = 1;
                    {
                        int i;

                        if (still) {
                            ccWakeAllThread();
                            Disp();
                            ccBreathThread(1);
                            StillOff();
                        }

                        Disp();
                        ccBreathThread(1);
                        while (ccSkillCheck(user) >= 2) {
                            Disp();
                            ccBreathThread(1);
                        }

                        ccChangeCmndTarget(0);
                        for (i = 0; i < 6; i += PC_IsFixedTick()) {
                            Disp();
                            ccBreathThread(1);
                        }

                        CloseMenu();
                    }
                    break;
                }
                }
                break;
            case 2:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            }
        }

        // Drains the target, rolls erosion effects, evolves the bracelet
        void ccMenuCtrl::DataDrainMenu()
        {
            ccMenuList* ml;

            ml = &menuList[menu];
            switch (proccess) {
            case 0: {
                int fn;
                int r;
                int bgcol;
                int sn = 0;
                ccTscb* tsmEne;
                ccTscb* tsmStrm;
                ccStream* ccs;
                float fl;

                game->pauseFlag = 1;
                fn = menuFade->EntryFade(25, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                waitCount = 0;
                do {
                    // In ticks: steps 2 and 11 count on from here, and step 11 levels down at exactly 30.
                    if (PC_IsFixedTick() && waitCount % 6 == 0) {
                        r = rand() % 3 + 3;
                        menuNoiz->SetNoizRn(r);
                        menuNoiz->SetNoizBs(r);
                    }

                    menuNoiz->SetNoizBr(10);
                    waitCount += PC_IsFixedTick();
                    Disp();
                    ccBreathThread(1);
                } while (menuFade->CheckFade(fn));
                if (still == 1) {
                    StillOff();
                }

                bgcol = ccSys->bgColor;
                ccSys->SetClearColor(0);
                ccBreathThread(2);
                menuFade->DeleteFade(fn);
                if (cmndTarget->base->type & 0x80) {
                    cmndTarget->EntryAffect(plw.pw, 21, 0, 0, 0);
                }

                tsmEne = 0;
                if (ccCheckTarget(cmndTarget)) {
                    if (cmndTarget->base->type & 0x60) {
                        // The scene's Kite is his own model (ckitbodh), which another body can't
                        // replace: skip it, as the "no Data Drain scene" setting does.
                        if (!saveData->drainDemo || PC_BodyActive()) {
                            goto skip;
                        }

                        switch (ccCheckObjectSize(cmndTarget)) {
                        case 4:
                            sn = 115;
                            break;
                        case 3:
                            sn = 116;
                            break;
                        case 1:
                            sn = 117;
                            break;
                        }
                    }
                    else {
                        r = CharBaseIdNoCSE(cmndTarget);
                        if (r == 0) {
                            sn = 18;
                        }
                        else if (r == 1) {
                            sn = 37;
                        }
                        else if (r == 2) {
                            sn = 44;
                        }
                        else if (r == 3) {
                            sn = 67;
                        }
                        else if (r == 4) {
                            sn = 69;
                        }
                        else if (r == 5) {
                            sn = 96;
                        }
                        else if (r == 6) {
                            sn = 100;
                        }
                        else if (r == 7) {
                            sn = 106;
                        }
                        else {
                            sn = 117;
                        }
                    }
                }
                else {
                    sn = 115;
                }

                tsmStrm = ccStartThread(ccThExecuteStream, 0x41, 0x1000);
                tsmStrm->SetParam(0, sn);
                ccBreathThread(2);
                if (ccCheckTarget(cmndTarget)) {
                    // The stream is only there while it plays: one skipped at once (a test boot's) can
                    // start and end between two of this thread's ticks, and then it never shows up
                    while ((ccs = ccGetStreamAdrs()) == 0 && tsmStrm->param[0] != -1) {
                        ccBreathThread(1);
                    }

                    while (ccs && ccGetStreamAdrs() == ccs && !(ccs->state & (8 | 0x20))) {
                        ccBreathThread(1);
                    }

                    if (ccs && ccGetStreamAdrs() == ccs && (ccs->state & 8) && ccCheckTarget(cmndTarget)
                        && (cmndTarget->base->type & 0x60)) {
                        tsmEne = ccStartThread(ccThDrainEnemy, 0x41, 0x800);
                        tsmEne->SetParam(0, cmndTarget);
                        tsmEne->param[1] = 0;
                        tsmEne->SetParam(2, ccs);
                    }
                }

                for (;;) {
                    if (tsmEne) {
                        fn = ccGetStreamFrame();
                        sn = ccGetStreamNum();
                        if (sn == 0) {
                            if (fn == 229) {
                                tsmEne->param[1] = 3;
                            }
                            else if (fn == 30) {
                                tsmEne->param[1] = 1;
                            }
                        }
                    }

                    if (tsmStrm->param[0] == -1) {
                        break;
                    }

                    ccBreathThread(1);
                }

                if (tsmEne) {
                    tsmEne->param[1] = 3;
                    ccDeleteThread(tsmEne);
                }

                ccDeleteThread(tsmStrm);
            skip:
                fl = 0.0f;
                switch (itemNum) {
                case 2:
                    fl = 1.0f;
                    break;
                case 3:
                    fl = 1.5f;
                    break;
                case 4:
                    fl = 1.5f;
                    break;
                case 5:
                    fl = 3.0f;
                    break;
                }

                saveData->AddLvErosion(BaseOf(cmndTarget)->level - BaseOf(plw.pw)->level, fl);
                drainItemCnt = 0;
                drainItem.clear();
                drainItem.resize(4, -1);

                if (cmndTarget->base->type & 0x60) {
                    ccEnemyParamData* ed;

                    ed = ccGetEnemyParam(CharBaseIdNoCSE(cmndTarget));
                    if (itemNum >= 4) {
                        fn = rand() % 100 + 60;
                    }
                    else {
                        fn = rand() % 100 + saveData->GetErosion() / 2;
                    }

                    drainItemCnt++;
                    if (fn >= 96) {
                        drainItem[0] = ed->item[2];
                    }
                    else if (fn >= 50) {
                        drainItem[0] = ed->item[1];
                    }
                    else {
                        drainItem[0] = ed->item[0];
                    }
                }
                else if (cmndTarget->base->type & 0x80) {
                    ccBossParamData* ed;

                    ed = ccGetBossParam(CharBaseIdNoCSE(cmndTarget));
                    drainItemCnt++;
                    drainItem[0] = ed->item[0];
                }

                if (itemNum == 3 || itemNum == 5) {
                    ccChar* cmnd;
                    sceVu0FVECTOR pos0;

                    cmnd = cmndEneRoot;
                    sceVu0CopyVector(pos0, cmndTarget->posP);
                    sn = 0;
                    while (cmnd) {
                        if (cmnd != cmndTarget && cmnd->condition.dead == 0) {
                            if (cmnd->base->type & 0x60) {
                                ccEnemyParam* ep = (ccEnemyParam*)cmnd->personality;

                                if (ep->PPcount == 0) {
                                    cmnd = cmnd->cmndLink;
                                    continue;
                                }
                            }
                            else if (cmnd->base->type & 0x80) {
                                ccBossParam* ep = (ccBossParam*)cmnd->personality;

                                if (ep->PPcount == 0) {
                                    cmnd = cmnd->cmndLink;
                                    continue;
                                }
                            }

                            ccSkillParam* spm;
                            sceVu0FVECTOR pos;
                            float dist;

                            spm = ccGetSkillParam(itemNum);
                            sceVu0CopyVector(pos, cmnd->posP);
                            sceVu0SubVector(pos, pos, pos0);
                            pos[2] = 0.0f;
                            pos[3] = 1.0f;
                            dist = sqrtf(sceVu0InnerProduct(pos, pos));
                            if (dist <= spm->targetRange + WidthOf(cmnd->base)) {
                                if (cmnd->base->type & 0x60) {
                                    ccEnemyParamData* ed;

                                    ed = ccGetEnemyParam(cmnd->base->id);
                                    fn = rand() % 100 + saveData->GetErosion() / 2;
                                    drainItemCnt++;
                                    if (sn + 1 >= std::ssize(drainItem)) {
                                        drainItem.resize(sn + 2, -1);
                                    }
                                    if (fn >= 96) {
                                        drainItem[sn + 1] = ed->item[0];
                                    }
                                    else if (fn >= 50) {
                                        drainItem[sn + 1] = ed->item[1];
                                    }
                                    else {
                                        drainItem[sn + 1] = ed->item[2];
                                    }
                                }
                                else if (cmnd->base->type & 0x80) {
                                    ccBossParamData* ed;

                                    ed = ccGetBossParam(cmnd->base->id);
                                    drainItemCnt++;
                                    if (sn + 1 >= std::ssize(drainItem)) {
                                        drainItem.resize(sn + 2, -1);
                                    }
                                    drainItem[sn + 1] = ed->item[0];
                                }

                                sn++;
                            }
                        }

                        cmnd = cmnd->GetCmndLink();
                    }
                }

                if (!(cmndTarget->base->type & 0x80)) {
                    ccDeleteCmnd(cmndTarget);
                }

                cmndTarget = 0;
                cmndTargetPrev = 0;
                game->pauseFlag = 0;
                plw.pw->pauseSW = 1;
                plw.pw->noDeathFlag = 1;
                ccSys->SetClearColor(bgcol & 0xFFFFFF);
                menuFade->EntryFlash(20, 0x70C0A020, 0.0f, 0.0f, SCREEN_W, 448.0f);
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                Disp();
                ccBreathThread(1);
                Disp();
                ccBreathThread(1);
            }
                [[fallthrough]];
            case 1:
                if (saveData->erosion / 2 < rand() % 100) {
                    proccess = proccess + 1;
                }
                else {
                    proccess = 10;
                }
                break;
            case 2:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                if (waitCount > 45) {
                    menuNoiz->SetNoiz(0, 0, 0);
                    Disp();
                    ccBreathThread(1);
                    Disp();
                    ccBreathThread(1);
                    ccMsg->OpenInfo(ccKanjiStrSeparate(dataDrainWarn, 0), 0, 0, 0, -1, -1);
                    bgStatus = 1;
                    ccSleepAllThread();
                    StillOn();
                    proccess++;
                }
                else if (waitCount % 8 == 0) {
                    int r;

                    r = rand() % 4 + 3;
                    menuNoiz->SetNoizRn(r);
                    menuNoiz->SetNoizBs(r);
                }
                else {
                    menuNoiz->SetNoizBr(10);
                }
                break;
            case 3:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 20;
                }
                break;
            case 10: {
                int ero;
                ccBattleAbility* baTemp;
                int rnd;
                ccSpcParam* param;
                ccChar* c;
                ccBattleAbility* baTime;
                sceVu0FVECTOR pos;
                int exp;

                ero = saveData->GetErosion();
                ml->index = dataDrainErosionTbl[ero / 25][rand() % 16];
                ml->page = 0;
                param = (ccSpcParam*)plw.pw->personality;
                baTemp = &((ccSpcParam*)plw.pw->personality)->temp.battleAbility;
                baTime = &((ccSpcParam*)plw.pw->personality)->time.battleAbility;
                sceVu0CopyVector(pos, plw.pw->pos);
                rnd = rand() % 1001;
                switch (ml->index) {
                case 0:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            effHeal(c, 1);
                            c->HP = c->maxHP;
                            c->SP = c->maxSP;
                        }
                    }
                    break;
                case 1:
                    if (plw.pw->condition.dead == 0) {
                        baTemp->pAtk = -20;
                        baTime->pAtk = buffTime;
                        plw.pw->conditionNum = 7;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 2:
                    if (plw.pw->condition.dead == 0) {
                        baTemp->pDef = -20;
                        baTime->pDef = buffTime;
                        plw.pw->conditionNum = 8;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 3:
                    if (plw.pw->condition.dead == 0) {
                        baTemp->pHit = -20;
                        baTime->pHit = buffTime;
                        plw.pw->conditionNum = 9;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 4:
                    if (plw.pw->condition.dead == 0) {
                        baTemp->mAtk = -20;
                        baTime->mAtk = buffTime;
                        plw.pw->conditionNum = 10;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 5:
                    if (!plw.pw->condition.dead) {
                        baTemp->mDef = -20;
                        baTime->mDef = buffTime;
                        plw.pw->conditionNum = 11;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 6:
                    if (plw.pw->condition.dead == 0) {
                        baTemp->mHit = -20;
                        baTime->mHit = buffTime;
                        plw.pw->conditionNum = 12;
                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 7:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.body) {
                            plw.pw->GetCondition()->poison = poisonTime;
                            plw.pw->conditionNum = 0;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 8:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.body) {
                            plw.pw->GetCondition()->paralysis = paralysisTime;
                            plw.pw->conditionNum = 1;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 9:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.body) {
                            plw.pw->GetCondition()->speed = speedTime;
                            plw.pw->GetCondition()->speedValue = 0.5f;
                            plw.pw->conditionNum = 2;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 10:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.spirit) {
                            plw.pw->GetCondition()->charm = charmTime;
                            plw.pw->conditionNum = 3;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 11:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.spirit) {
                            plw.pw->GetCondition()->confusion = confusionTime;
                            plw.pw->conditionNum = 4;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 12:
                    if (plw.pw->GetCondition()->dead == 0) {
                        if (rnd >= param->real.tolerance.spirit) {
                            plw.pw->GetCondition()->sleep = sleepTime;
                            plw.pw->conditionNum = 5;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 13:
                    if (!plw.pw->GetCondition()->dead) {
                        if (rnd >= param->real.tolerance.spirit) {
                            plw.pw->GetCondition()->curse = curseTime;
                            plw.pw->conditionNum = 6;
                        }
                        else {
                            ccEntryFlyFontNewMiss(pos, plw.pw);
                        }

                        effSkillStartEffect(plw.pw, 0, 1);
                    }
                    break;
                case 14:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.body) {
                                c->condition.poison = poisonTime;
                                c->conditionNum = 0;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 15:
                    for (int i = 0; i < 3; ++i) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.body) {
                                c->condition.paralysis = paralysisTime;
                                c->conditionNum = 1;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 16:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.body) {
                                c->condition.speed = speedTime;
                                c->condition.speedValue = 0.5f;
                                c->conditionNum = 2;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 17:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.spirit) {
                                c->condition.charm = charmTime;
                                c->conditionNum = 3;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 18:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.spirit) {
                                c->condition.confusion = confusionTime;
                                c->conditionNum = 4;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 19:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.spirit) {
                                c->condition.sleep = sleepTime;
                                c->conditionNum = 5;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 20:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && !c->condition.dead) {
                            if (rnd >= ((ccSpcParam*)c->personality)->real.tolerance.spirit) {
                                c->condition.curse = curseTime;
                                c->conditionNum = 6;
                            }
                            else {
                                sceVu0CopyVector(pos, c->pos);
                                ccEntryFlyFontNewMiss(pos, c);
                            }

                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 21:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c != 0 && c->condition.dead == 0) {
                            c->HP = (c->HP + 1) / 2;
                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 22:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && c->condition.dead == 0) {
                            c->SP = (c->SP + 1) / 2;
                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 23:
                    exp = plw.pw->base->exp;
                    exp -= 200;
                    if (exp < 0) {
                        if (plw.pw->base->level > 1) {
                            exp += 1000;
                            ml->page = 1;
                        }
                        else {
                            exp = 0;
                        }
                    }

                    plw.pw->base->exp = exp;
                    ccEntryFlyFontNewExp(23, -200, pos, plw.pw);
                    effAfterDrain(plw.pw, 0);
                    break;
                case 24:
                    exp = plw.pw->base->exp;
                    exp -= 400;
                    if (exp < 0) {
                        if (plw.pw->base->level > 1) {
                            exp += 1000;
                            ml->page = 1;
                        }
                        else {
                            exp = 0;
                        }
                    }

                    plw.pw->base->exp = exp;
                    ccEntryFlyFontNewExp(23, -400, pos, plw.pw);
                    effAfterDrain(plw.pw, 0);
                    break;
                case 25:
                    exp = plw.pw->base->exp;
                    exp -= 600;
                    if (exp < 0) {
                        if (plw.pw->base->level > 1) {
                            exp += 1000;
                            ml->page = 1;
                        }
                        else {
                            exp = 0;
                        }
                    }

                    plw.pw->base->exp = exp;
                    ccEntryFlyFontNewExp(23, -600, pos, plw.pw);
                    effAfterDrain(plw.pw, 0);
                    break;
                case 26:
                    exp = plw.pw->base->exp;
                    exp -= 800;
                    if (exp < 0) {
                        if (plw.pw->base->level > 1) {
                            exp += 1000;
                            ml->page = 1;
                        }
                        else {
                            exp = 0;
                        }
                    }

                    plw.pw->base->exp = exp;
                    ccEntryFlyFontNewExp(23, -800, pos, plw.pw);
                    effAfterDrain(plw.pw, 0);
                    break;
                case 27:
                    exp = plw.pw->base->exp;
                    exp -= 1000;
                    if (exp < 0) {
                        if (plw.pw->base->level > 1) {
                            exp += 1000;
                            ml->page = 1;
                        }
                        else {
                            exp = 0;
                        }
                    }

                    plw.pw->base->exp = exp;
                    ccEntryFlyFontNewExp(23, -1000, pos, plw.pw);
                    effAfterDrain(plw.pw, 0);
                    break;
                case 28:
                    for (int i = 0; i < 3; i++) {
                        c = ccPartyManager.GetMemberChar(i);
                        if (c && !c->condition.dead) {
                            c->HP = 1;
                            c->SP = 1;
                            effSkillStartEffect(c, 0, 1);
                        }
                    }
                    break;
                case 29: {
                    ccItemList* il;

                    il = saveData->GetItemList(0);
                    trapNum = -1;
                    for (int i = rand() % 20; i < 40; i++) {
                        if (il[i].category >= 0 && il[i].id >= 0) {
                            if (il[i].category != 15) {
                                trapNum = (il[i].category << 16) | (il[i].id & 0xFFFF);
                                il[i].id = -1;
                                il[i].category = -1;
                                il[i].num = 0;
                            }
                            break;
                        }
                    }

                    if (trapNum == -1) {
                        for (int i = 0; i < 40; i++) {
                            if (il[i].category >= 0 && il[i].id >= 0) {
                                if (il[i].category != 15) {
                                    trapNum = (il[i].category << 16) | (il[i].id & 0xFFFF);
                                    il[i].id = -1;
                                    il[i].category = -1;
                                    il[i].num = 0;
                                    break;
                                }
                            }
                        }
                    }
                    break;
                }
                case 30:
                    break;
                }
            }

                menuNoiz->SetNoiz(8, 8, 8);
                proccess++;
                break;
            case 11:
                if (!PC_IsFixedTick()) {
                    break;
                }
                if (waitCount++ > 60) {
                    char str[145];

                    menuNoiz->SetNoiz(0, 0, 0);
                    Disp();
                    ccBreathThread(1);
                    Disp();
                    ccBreathThread(1);
                    if (ml->index != 29) {
                        OpenInfo2(ccKanjiStrSeparate(dataDrainWarn, 1), ccKanjiStrSeparate(dataDrainWarn, ml->index + 2));
                    }
                    else if (trapNum >= 0) {
                        imoq::CopyText(str, ccGetItemName(trapNum >> 16, trapNum & 0xFFFF));
                        imoq::AppendText(str, ccKanjiStrSeparate(dataDrainWarn, ml->index + 2));
                        ccMsg->OpenInfo(ccKanjiStrSeparate(dataDrainWarn, 1), str, 0, 0, -1, -1);
                        ccSeOn(79);
                        menuFade->EntryFlash(6, 0x8000FFFF, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    }
                    else {
                        OpenInfo2(ccKanjiStrSeparate(dataDrainWarn, 1), ccKanjiStrSeparate(dataDrainWarn, 33));
                    }

                    bgStatus = 1;
                    ccSleepAllThread();
                    StillOn();
                    proccess++;
                    break;
                }
                if (waitCount == 30) {
                    menuNoiz->SetNoiz(3, 3, 3);
                    if (ml->page) {
                        sceVu0FVECTOR pos;

                        plw.pw->LevelDown();
                        sceVu0CopyVector(pos, plw.pw->pos);
                        ccEntryFlyFontNewLevelDown(23, pos, plw.pw);
                    }
                }
                else if (waitCount == 10 || waitCount == 18 || waitCount == 45) {
                    int r;

                    r = rand() % 5 + 5;
                    menuNoiz->SetNoiz(r, r, r);
                }
                break;
            case 12:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    if (ml->index == 30) {
                        compulsionGameOver = 1;
                    }

                    proccess = 20;
                }
                break;
            case 20: {
                int dc;
                int de;
                int dn;
                const char* str;

                plw.pw->pauseSW = 0;
                plw.pw->noDeathFlag = 0;
                game->pauseFlag = 0;
                AddDrainCount(saveData);
                dc = saveData->GetDrainCount();
                de = saveData->GetDrainEvolution();
                dn = 0;
                if (dc >= 10 && de == 0) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 273, 1);
                        saveData->drainEvolution++;
                        dn = 1;
                    }
                }
                else if (dc >= 20 && de == 1) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 274, 1);
                        saveData->drainEvolution++;
                        dn = 2;
                    }
                }
                else if (dc >= 30 && de == 2) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 275, 1);
                        saveData->drainEvolution++;
                        dn = 3;
                    }
                }
                else if (dc >= 40 && de == 3) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 276, 1);
                        saveData->drainEvolution++;
                        dn = 4;
                    }
                }
                else if (dc >= 50 && de == 4) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 277, 1);
                        saveData->drainEvolution++;
                        dn = 5;
                    }
                }
                else if (dc >= 60 && de == 5) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 278, 1);
                        saveData->drainEvolution++;
                        dn = 6;
                    }
                }
                else if (dc >= 70 && de == 6) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 279, 1);
                        saveData->drainEvolution++;
                        dn = 7;
                    }
                }
                else if (dc >= 80 && de == 7) {
                    if (!saveData->parodyFlag) {
                        saveData->AddItem(0, 15, 280, 1);
                        saveData->drainEvolution++;
                        dn = 8;
                    }
                }
                else if (dc >= 80 && de == 8 && volumeNum >= 2) {
                    saveData->drainEvolution++;
                    dn = 9;
                }
                else if (dc >= 160 && de == 9 && volumeNum >= 3) {
                    saveData->drainEvolution++;
                    dn = 10;
                }
                else if (dc >= 240 && de == 10 && volumeNum >= 4) {
                    saveData->drainEvolution++;
                    dn = 11;
                }

                if (dn) {
                    str = dataDrainEvolutionStr[dn - 1][0];
                    ChangeInfo2(ccKanjiStrSeparate(str, 0), ccKanjiStrSeparate(str, 1));
                    ccSeOn(74);
                    for (int i = 1; i < 5; i++) {
                        do {
                            Disp();
                            ccBreathThread(1);
                        } while (!ccMsg->Check());
                        // The fifth page comes from the next row. The last row reaches the following table.
                        if (i < 4) {
                            str = dataDrainEvolutionStr[dn - 1][i];
                        }
                        else if (dn < 11) {
                            str = dataDrainEvolutionStr[dn][0];
                        }
                        else {
                            str = statusBeffStr[0];
                        }
                        ChangeInfo2(ccKanjiStrSeparate(str, 0), ccKanjiStrSeparate(str, 1));
                    }

                    ccMsg->Close();
                }
            }

                cmndTargetFix = 0;
                ChangeMenu(kMenuDataDrainSub);
                break;
            }
        }

        void ccMenuCtrl::DataDrainSubMenu()
        {
            if (drainItemCnt) {
                drainItemCnt--;
                itemNum = drainItem[drainItemCnt];
                ChangeMenu(kMenuGetItem);
            }
            else {
                CloseMenu();
            }
        }

        // streamFlag bits 0..2 add the party actors
        void ccMenuCtrl::StreamMenu()
        {
            int fn;
            int sfcol;
            int sfcnt;
            int bgcol;
            ccTscb* tsmStrm;
            ccStream* ccs;
            ccTscb* tsmTarget;
            ccEvMsgData* msg;
            int frame;
            fn = -1;
            if (!(streamFlag & 0x100)) {
                sfcol = 0x80000000;
                sfcnt = 12;
                if (streamFlag & 0x200) {
                    sfcol = 0x80FFFFFF;
                    sfcnt = 1;
                }
                fn = menuFade->EntryFade(sfcnt, 0, sfcol, 0.0f, 0.0f, SCREEN_W);
                do {
                    Disp();
                    ccBreathThread(1);
                } while (menuFade->CheckFade(fn));
            }
            if (still == 1) {
                StillOff();
            }
            bgcol = ccSys->bgColor;
            ccSys->SetClearColor(0);
            // 0x200 keeps the menu layer drawn while the stream starts
            if (streamFlag & 0x200) {
                Disp();
                ccBreathThread(1);
                Disp();
                ccBreathThread(1);
            }
            else {
                ccBreathThread(2);
            }
            tsmStrm = ccStartThread(ccThExecuteStream, 0x41, 0x800);
            tsmStrm->param[0] = streamNum;
            if (streamFlag & 0x200) {
                Disp();
                ccBreathThread(1);
                Disp();
                ccBreathThread(1);
            }
            else {
                ccBreathThread(2);
            }
            // The stream is only there while it plays: skipped at once (a test boot's), it can start and
            // end before this thread looks (as ccEventStream)
            while ((ccs = ccGetStreamAdrs()) == 0 && tsmStrm->param[0] != -1) {
                if (streamFlag & 0x200) {
                    Disp();
                }
                ccBreathThread(1);
            }
            while (ccs && !(ccs->state & (8 | 0x20))) {
                if (streamFlag & 0x200) {
                    Disp();
                }
                ccBreathThread(1);
            }
            Disp();
            ccBreathThread(1);
            Disp();
            ccBreathThread(1);
            if (fn >= 0) {
                menuFade->DeleteFade(fn);
            }
            tsmTarget = 0;
            if ((streamFlag & 7) && ccs) {
                tsmTarget = ccStartThread(ccThStrParty, 0x41, 0x800);
                tsmTarget->param[0] = 1;
                tsmTarget->param[1] = streamFlag;
                tsmTarget->SetParam(2, ccs);
                tsmTarget->param[3] = streamNum;
            }
            // Subtitles from the stream's demo message track
            msg = ccGetStreamMessages(streamNum, saveData->parodyFlag);
            for (;;) {
                if (tsmStrm->param[0] == -1) {
                    if (msg) {
                        ccMsg->Close();
                    }
                    break;
                }
                frame = ccGetStreamFrame();
                if (streamNum == 0x47 && frame == 450 && tsmTarget) {
                    tsmTarget->param[0] = 0;
                }
                if (streamNum == 0x6A && frame == 390) {
                    scFadeDef->EntryFlash3(1, 4, 1, 0x80FFFFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
                }
                if (streamNum == 0x67 && frame == 500) {
                    ccLayer::active = menuLayer;
                    ccMsg->Disp();
                    menuWin->Trans();
                    ccBreathThread(1);
                    ccLayer::active = menuLayer;
                    ccMsg->Disp();
                    menuWin->Trans();
                    ccBreathThread(1);
                    if (tsmTarget) {
                        tsmTarget->param[0] = 0;
                    }
                }
                if (msg) {
                    int n;
                    ccEvMsgData* em;
                    ccMsgData m;

                    n = ccGetStreamDemoMsg();
                    if (n == -1) {
                        ccMsg->Close();
                    }
                    else if (n != -2) {
                        em = &msg[n];
                        if (saveData->strWinMode || (em->emode & 0x800)) {
                            m.emode = 0x200;
                            m.str[0] = 0;
                            m.str[1] = ccKanjiStrSeparate(em->str, 0);
                            m.str[2] = ccKanjiStrSeparate(em->str, 1);
                            m.str[3] = ccKanjiStrSeparate(em->str, 2);
                            ChangeTalk(&m, em->name);
                        }
                    }
                    ccLayer::active = menuLayer;
                    ccMsg->Disp();
                    menuWin->Trans();
                }
                ccBreathThread(1);
            }
            if (tsmTarget) {
                ccDeleteThread(tsmTarget);
            }
            ccDeleteThread(tsmStrm);
            ccSys->SetClearColor(bgcol & 0xFFFFFF);
            ccWakeAllThread();
            menu = menuNext = -1;
            menuStatus = 3;
            bgStatus = 3;
            panelStatus = 1;
            panelAlpha = -24;
            cmndTargetFix = 0;
            firstTime = 0;
        }

        // L1/R1 switch the member
        void ccMenuCtrl::StatusMenu()
        {
            ccMenuList* ml;
            int cf;
            ccChar* cmnd;
            int y;
            int i;
            int pn;

            ml = &menuList[menu];
            cf = 0;
            cmnd = 0;
            y = 0;
            for (i = 0; i < 3; i++) {
                cmnd = ccPartyManager.GetMemberChar(i);
                if (cmnd) {
                    if (y == ml->page) {
                        break;
                    }

                    y++;
                }
            }

            if (!cmnd || y != ml->page) {
                ml->page = 0;
                cmnd = plw.pw;
            }

            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                cf = 1;
                proccess++;
                [[fallthrough]];
            case 1:
                if (ccPartyManager.num > 1) {
                    pn = ccPartyManager.num;
                    int i;

                    if (ccSys->pad[0].repeat & 4) {
                        ml->page--;
                        cf++;
                        ccSeOn(17);
                    }
                    else if (ccSys->pad[0].repeat & 8) {
                        ml->page++;
                        cf++;
                        ccSeOn(17);
                    }

                    if (ml->page < 0) {
                        ml->page = pn - 1;
                    }
                    else if (ml->page >= pn) {
                        ml->page = 0;
                    }

                    y = 0;
                    for (i = 0; i < 3; i++) {
                        cmnd = ccPartyManager.GetMemberChar(i);
                        if (cmnd) {
                            if (y == ml->page) {
                                break;
                            }

                            y++;
                        }
                    }
                }

                if (ml->sx == 0 && ml->sy < 5) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ccSeOn(17);
                        ml->sx++;
                        if (ml->sy < 3) {
                            ml->sy = 8;
                        }
                        else {
                            ml->sy += 6;
                        }

                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ml->sy--;
                        if (ml->sy < 0) {
                            ml->sy = 0;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy++;
                        if (ml->sy > 4) {
                            ml->sy = 11;
                        }

                        cf++;
                    }
                }
                else if (ml->sx > 0 && ml->sy < 8) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 2) {
                            ml->sx = 2;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ml->sx--;
                        ccSeOn(17);
                        if (ml->sx <= 0) {
                            ml->sx = 0;
                            ml->sy = 0;
                        }

                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ml->sy--;
                        if (ml->sy < 0) {
                            ml->sy = 0;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy++;
                        cf++;
                    }
                }
                else if (ml->sx > 0 && ml->sy < 11) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 2) {
                            ml->sx = 2;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ccSeOn(17);
                        ml->sx--;
                        if (ml->sx <= 0) {
                            ml->sx = 0;
                            ml->sy -= 6;
                        }

                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ccSeOn(17);
                        ml->sy--;
                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy++;
                        if (ml->sy > 10) {
                            ml->sx++;
                            ml->sy = 11;
                        }

                        cf++;
                    }
                }
                else if (ml->sy >= 11) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 3) {
                            ml->sx = 3;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ml->sx--;
                        if (ml->sx < 0) {
                            ml->sx = 0;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ccSeOn(17);
                        ml->sy--;
                        if (ml->sy < 11) {
                            if (ml->sx < 2) {
                                ml->sx = 0;
                                ml->sy = 4;
                            }
                            else {
                                ml->sx--;
                                ml->sy = 10;
                            }
                        }

                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ml->sy++;
                        if (ml->sy > 14) {
                            ml->sy = 14;
                        }
                        else {
                            ccSeOn(17);
                            cf++;
                        }
                    }
                }

                if (CancelPush()) {
                    ccMsg->Close();
                    BackMenu();
                }

                if (ccSys->pad[0].push & 0x10) {
                    if (ml->sx == 0 && ml->sy < 5) {
                        ccSeOn(18);
                        switch (ml->sy) {
                        case 0:
                            switch (((ccSpcParam*)cmnd->personality)->job) {
                            case 0:
                                itemNum = 0;
                                break;
                            case 1:
                                itemNum = 0x10000;
                                break;
                            case 2:
                                itemNum = 0x20000;
                                break;
                            case 3:
                                itemNum = 0x30000;
                                break;
                            case 4:
                                itemNum = 0x40000;
                                break;
                            case 5:
                                itemNum = 0x50000;
                                break;
                            }

                            itemNum |= ((ccSpcParam*)cmnd->personality)->equipment.weapon;
                            break;
                        case 1:
                            itemNum = ((ccSpcParam*)cmnd->personality)->equipment.head | 0x60000;
                            break;
                        case 2:
                            itemNum = ((ccSpcParam*)cmnd->personality)->equipment.body | 0x70000;
                            break;
                        case 3:
                            itemNum = ((ccSpcParam*)cmnd->personality)->equipment.arm | 0x80000;
                            break;
                        case 4:
                            itemNum = ((ccSpcParam*)cmnd->personality)->equipment.leg | 0x90000;
                            break;
                        }

                        ccMsg->Close();
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                else if (ccSys->pad[0].push & 0x80) {
                    ccSeOn(18);
                    temp[0] = ml->page;
                    ccMsg->Close();
                    ChangeMenu(kMenuItemStatus);
                    break;
                }

                if (cf) {
                    const char* str;

                    str = statusMenuHelp[ml->sx][ml->sy];
                    if (ml->sx > 0 && ml->sy < 11) {
                        if (ml->sy < 8) {
                            // Skill slot: show the skill's help
                            ccSkillList sl;
                            int cfn;
                            int i;

                            sl = saveData->GetSkillList(cmnd->base->id);
                            cf = -1;
                            cfn = 0;
                            for (i = 0; i < std::ssize(sl); i++) {
                                if (sl[i] >= 0) {
                                    if (cfn == ml->sy + (ml->sx - 1) * 8) {
                                        cf = sl[i];
                                        break;
                                    }

                                    cfn++;
                                }
                            }

                            if (cf >= 0) {
                                ccSkillParam* spm;

                                spm = ccGetSkillParam(cf);
                                str = spm->str;
                            }
                        }
                        else if (ml->sy < 11) {
                            // Effects are packed: count active ones up to the cursor
                            int i;
                            ccCondition* con;

                            y = ml->sy - 8 + (ml->sx - 1) * 3;
                            i = 0;
                            con = cmnd->GetCondition();
                            if (con->drainHP) {
                                if (y == 0) {
                                    str = statusBeffStr[0];
                                }

                                i++;
                            }

                            if (con->drainSP) {
                                if (y == i) {
                                    str = statusBeffStr[1];
                                }

                                i++;
                            }

                            if (con->critical) {
                                if (y == i) {
                                    str = statusBeffStr[2];
                                }

                                i++;
                            }

                            if (con->dying) {
                                if (y == i) {
                                    str = statusBeffStr[3];
                                }

                                i++;
                            }

                            if (con->invincible && y == i) {
                                str = statusBeffStr[4];
                            }
                        }
                    }

                    ccMsgData m;

                    m.emode = 0x100;
                    m.str[0] = 0;
                    if (ml->sx > 0 && ml->sy < 11) {
                        m.str[1] = ccKanjiStrSeparate(str, 0);
                        m.str[2] = ccKanjiStrSeparate(str, 1);
                        m.str[3] = ccKanjiStrSeparate(str, 2);
                    }
                    else {
                        m.str[1] = ccKanjiStrSeparate(str, 0);
                        m.str[2] = ccKanjiStrSeparate(str, 1);
                        m.str[3] = 0;
                    }

                    ccMsg->Change(&m, 0, -1, -1);
                    ccMsg->SetDispPos(39.0f, 334.0f);
                }
                break;
            }
        }

        // ml->page is the party member
        void ccMenuCtrl::StatusMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int cnum = 0;
            int x;
            int y;
            int n0;
            int n1;
            ccChar* cmnd;
            ccSpcParam* b;
            ccEquipment* equip;
            ccEquipmentParam* eqp = nullptr;
            int w;
            short sklist[40];
            ccSkillList sl;
            ml = &menuList[menu];

            y = 0;
            for (i = 0; i < 3; i++) {
                if ((cmnd = ccPartyManager.GetMemberChar(i))) {
                    if (y == ml->page) {
                        cnum = i;
                        break;
                    }
                    ++y;
                }
            }
            if (!cmnd || y != ml->page) {
                ml->page = 0;
                cmnd = plw.pw;
                cnum = 0;
            }

            b = SpcParamOf(static_cast<ccSpcChar*>(cmnd));

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetPos(39.0f, 16.0f);
            menuWindow->DispSquare(29, 16, 0);
            menuWindow->SetPos(214.0f, 32.0f);
            menuWindow->DispLineV(10);
            menuWindow->SetPos(46.0f, 260.0f);
            menuWindow->DispLineH(28);
            menuWindow->SetPos(46.0f, 150.0f);
            menuWindow->DispLineH(10);
            menuWindow->SetPos(228.0f, 182.0f);
            menuWindow->DispLineH(15);

            itemIcon->SetColor(7);
            itemIcon->SetAlpha(alpha);
            x = 39;
            y = 0;
            FacePanelDisp(x, y, alpha, cnum, CharacterIDOf(cmnd), cmnd->GetHP(), MaxHPOf(cmnd), cmnd->GetSP(), cmnd->GetMaxSP(), 0x80808080, 0);

            n0 = 40;
            n1 = 80;

            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->ctrl |= 0x10;
            menuWindow->SetType(1);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            LevelDisp(n0, n1, b->base.id, 0);

            equip = &b->equipment;

            str[0] = 0;
            ccKanjiStrcat(str, statusMenuStr[4], 16);
            if (equip->weapon != -1) {
                switch (b->job) {
                case 0:
                    eqp = ccGetEquipWeapon1Param(equip->weapon);
                    break;
                case 1:
                    eqp = ccGetEquipWeapon2Param(equip->weapon);
                    break;
                case 2:
                    eqp = ccGetEquipWeapon3Param(equip->weapon);
                    break;
                case 3:
                    eqp = ccGetEquipWeapon4Param(equip->weapon);
                    break;
                case 4:
                    eqp = ccGetEquipWeapon5Param(equip->weapon);
                    break;
                case 5:
                    eqp = ccGetEquipWeapon6Param(equip->weapon);
                    break;
                }
                ccKanjiStrcat(str, eqp->name, 16);
            }
            else {
                ccKanjiStrcat(str, 0, 16);
            }
            if (equip->head != -1) {
                eqp = ccGetEquipHeadParam(equip->head);
                ccKanjiStrcat(str, eqp->name, 16);
            }
            else {
                ccKanjiStrcat(str, 0, 16);
            }
            if (equip->body != -1) {
                eqp = ccGetEquipBodyParam(equip->body);
                ccKanjiStrcat(str, eqp->name, 16);
            }
            else {
                ccKanjiStrcat(str, 0, 16);
            }
            if (equip->arm != -1) {
                eqp = ccGetEquipArmParam(equip->arm);
                ccKanjiStrcat(str, eqp->name, 16);
            }
            else {
                ccKanjiStrcat(str, 0, 16);
            }
            if (equip->leg != -1) {
                eqp = ccGetEquipLegParam(equip->leg);
                ccKanjiStrcat(str, eqp->name, 16);
            }
            else {
                ccKanjiStrcat(str, 0, 16);
            }
            settingKanji[6]->Extract(str);
            settingKanji[6]->SetClm(16, 0, 0, 1);

            settingKanji[6]->SetColor(17);
            settingKanji[6]->SetAlpha(alpha);
            settingKanji[6]->SetPos(50.0f, 162.0f);
            settingKanji[6]->MakePacket(0, 1);

            settingKanji[6]->SetColor(7);
            settingKanji[6]->SetAlpha(alpha);

            for (i = 0; i < 5; i++) {
                settingKanji[6]->SetPos(66.0f, i * 17 + 180);
                settingKanji[6]->MakePacket(i + 1, 1);
            }

            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);

            w = 0;
            switch (b->job) {
            case 0:
                w = 0;
                break;
            case 1:
                w = 3;
                break;
            case 2:
                w = 5;
                break;
            case 3:
                w = 6;
                break;
            case 4:
                w = 7;
                break;
            case 5:
                w = 1;
                break;
            }

            itemIcon->SetPos(50.0f, 178.0f);
            itemIcon->MakePacket(w, 1);
            itemIcon->SetPos(50.0f, 195.0f);
            itemIcon->MakePacket(9, 1);
            itemIcon->SetPos(50.0f, 212.0f);
            itemIcon->MakePacket(12, 1);
            itemIcon->SetPos(50.0f, 229.0f);
            itemIcon->MakePacket(11, 1);
            itemIcon->SetPos(50.0f, 246.0f);
            itemIcon->MakePacket(13, 1);

            sl = saveData->GetSkillList(cmnd->base->id);
            for (i = 0; i < std::ssize(sl); i++) {
                sklist[i * 2] = sl[i];
                sklist[i * 2 + 1] = 7;
            }
            SkillDisp(220.0f, 30.0f, sklist);

            BeffDisp(220.0f, 196.0f, &cmnd->condition, 0);

            ParameterDisp(40.0f, 270.0f, &b->real.battleAbility, 0, &b->real.attribute, 0, &b->real.tolerance, 0);

            x = 256;
            y = 8;
            menuWindow->SetPos(256.0f, 16.0f);
            menuWindow->DispButton(2);

            settingKanji[7]->Extract(statusMenuStr[5]);
            settingKanji[7]->SetColor(7);
            settingKanji[7]->SetAlpha(kanjiAlpha);
            settingKanji[7]->SetClm(16, 0, 0, 1);
            settingKanji[7]->SetPos(270.0f, 8.0f);
            settingKanji[7]->MakePacket(0, 1);

            if (ccPartyManager.num > 1) {
                y = 200;
                menuWindow->SetPos(24.0f, 200.0f);
                menuWindow->DispButton(4);
                menuWindow->SetPos(24.0f, 224.0f);
                menuWindow->DispButton(13);

                x = 488;
                menuWindow->SetPos(488.0f, 200.0f);
                menuWindow->DispButton(6);
                menuWindow->SetPos(488.0f, 224.0f);
                menuWindow->DispButton(12);
            }

            if (ml->sx == 0 && ml->sy < 5) {
                x = 40;
                y = ml->sy * 17 + 179;
                n0 = 10;
            }
            else if (ml->sx > 0 && ml->sy < 8) {
                x = (ml->sx - 1) * 126 + 221;
                y = ml->sy * 17 + 47;
                n0 = 7;
            }
            else if (ml->sx > 0 && ml->sy < 11) {
                x = (ml->sx - 1) * 126 + 221;
                y = (ml->sy - 8) * 17 + 213;
                n0 = 7;
            }
            else if (ml->sy >= 11) {
                if (ml->sx >= 2) {
                    x = (ml->sx - 2) * 90 + 292;
                    y = (ml->sy - 11) * 17 + 287;
                    n0 = 4;
                }
                else {
                    x = ml->sx * 126 + 40;
                    y = (ml->sy - 11) * 17 + 287;
                    n0 = 6;
                }
            }
            menuWindow->DispSelectCursol(x, y, n0, ml->sy + ml->sx * 10, alpha, 3);
        }

        static inline void SetThreadParam(ccTscb * t, int n, int v)
        {
            t->param[n] = v;
        }

        // Member equipSpcNum; slots are tabs; changes play through ccThEquipMenu
        void ccMenuCtrl::EquipmentMenu()
        {
            ccMenuList* ml;
            int eid[40];
            int i;
            ccItemList* il;
            int ca;
            int caw = 0;
            int elv;
            int ln;
            ccSpcChar* spc;
            ccSpcParam* b;
            int id;
            ccEquipmentParam* eqp;
            int cf;

            ml = &menuList[menu];
            il = saveData->GetItemList(equipSpcNum);
            elv = 0;
            ln = ccSpcManager.CheckSpc(equipSpcNum);
            spc = ccSpcManager.GetCharPtr(ln);
            b = saveData->GetSpcParam(equipSpcNum);
            switch (b->job) {
            case 0:
                caw = 0;
                elv = 2;
                break;
            case 1:
                caw = 1;
                elv = 3;
                break;
            case 2:
                caw = 2;
                elv = 3;
                break;
            case 3:
                caw = 3;
                elv = 3;
                break;
            case 4:
                caw = 4;
                elv = 2;
                break;
            case 5:
                caw = 5;
                elv = 1;
                break;
            }

            if (ml->page == 0) {
                ca = caw;
            }
            else {
                ca = ml->page + 5;
            }

            id = saveData->GetEquipmentNum(equipSpcNum, ca);
            ml->my = 0;
            for (i = 0; i < std::ssize(eid); i++) {
                eid[i] = -1;
                if (il->category == ca && il->id != id) {
                    eqp = ccGetEquipParam(ca, il->id);
                    if (eqp->level <= elv) {
                        eid[ml->my] = il->id;
                        ml->my++;
                    }
                }

                il++;
            }

            cf = 0;
            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                if (ml->my > 8) {
                    ml->y = 8;
                }
                else {
                    ml->y = ml->my;
                }

                if (firstTime) {
                    ml->select = -1;
                    ml->index = 0;
                    ml->sx = 0;
                    ml->sy = 0;
                    ml->dy = 0;
                    firstTime = 0;
                }

                proccess++;
                cf = 1;
                [[fallthrough]];
            case 1:
                i = ml->page;
                if (ccSys->pad[0].push & 8) {
                    ccSeOn(17);
                    ml->page++;
                    if (ml->page > 4) {
                        ml->page = 0;
                    }

                    cf++;
                }
                else if (ccSys->pad[0].push & 4) {
                    ccSeOn(17);
                    ml->page--;
                    if (ml->page < 0) {
                        ml->page = 4;
                    }

                    cf++;
                }

                if (ml->page == 0) {
                    ca = caw;
                }
                else {
                    ca = ml->page + 5;
                }

                if (i != ml->page) {
                    ccEquipmentParam* eqp;

                    ml->select = -1;
                    ml->index = 0;
                    ml->sx = 0;
                    ml->sy = 0;
                    ml->dy = 0;
                    id = saveData->GetEquipmentNum(equipSpcNum, ca);
                    ml->my = 0;
                    il = saveData->GetItemList(equipSpcNum);
                    for (i = 0; i < std::ssize(eid); i++) {
                        eid[i] = -1;
                        if (il->category == ca && il->id != id) {
                            eqp = ccGetEquipParam(ca, il->id);
                            if (eqp->level <= elv) {
                                eid[ml->my] = il->id;
                                ml->my++;
                            }
                        }

                        il++;
                    }

                    if (ml->my > 8) {
                        ml->y = 8;
                    }
                    else {
                        ml->y = ml->my;
                    }
                }

                switch (ml->index) {
                case 0:
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->index = 2;
                        ml->sx = 1;
                        ml->sy = 0;
                        ccSeOn(17);
                        cf++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        if (ml->my > 0) {
                            ml->index = 1;
                            ml->select = 0;
                            ccSeOn(17);
                        }
                        else {
                            ml->index = 2;
                            ml->sx = 0;
                            ml->sy = 11;
                            ccSeOn(17);
                        }

                        cf++;
                    }
                    break;
                case 1:
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->index = 2;
                        ml->sx = 1;
                        ml->sy = 0;
                        ccSeOn(17);
                        cf++;
                    }
                    else if (ml->select == 0 && (ccSys->pad[0].repeat & 0x1000)) {
                        ml->index = 0;
                        ml->select = -1;
                        ccSeOn(17);
                        cf++;
                    }
                    else if (ml->select >= ml->my - 1 && (ccSys->pad[0].repeat & 0x4000)) {
                        ml->index = 2;
                        ml->sx = 0;
                        ml->sy = 11;
                        ccSeOn(17);
                        cf++;
                    }
                    else {
                        SelectScr(0, 2, 0);
                    }
                    break;
                case 2:
                    if (ml->sx > 0 && ml->sy < 8) {
                        if (ccSys->pad[0].repeat & 0x2000) {
                            ml->sx++;
                            if (ml->sx > 2) {
                                ml->sx = 2;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                        else if (ccSys->pad[0].repeat & 0x8000) {
                            ml->sx--;
                            ccSeOn(17);
                            if (ml->sx <= 0) {
                                if (ml->my <= 0 || ml->select < 0) {
                                    ml->index = 0;
                                    ml->select = -1;
                                }
                                else {
                                    ml->index = 1;
                                }
                            }

                            cf++;
                        }
                        else if (ccSys->pad[0].repeat & 0x1000) {
                            ml->sy--;
                            if (ml->sy < 0) {
                                ml->sy = 0;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                        else if (ccSys->pad[0].repeat & 0x4000) {
                            ccSeOn(17);
                            ml->sy++;
                            cf++;
                        }
                    }
                    else if (ml->sx > 0 && ml->sy < 11) {
                        if (ccSys->pad[0].repeat & 0x2000) {
                            ml->sx++;
                            if (ml->sx > 2) {
                                ml->sx = 2;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                        else if (ccSys->pad[0].repeat & 0x8000) {
                            ml->sx--;
                            ccSeOn(17);
                            if (ml->sx <= 0) {
                                if (ml->my <= 0 || ml->select < 0) {
                                    ml->index = 0;
                                    ml->select = -1;
                                }
                                else {
                                    ml->index = 1;
                                }
                            }

                            cf++;
                        }
                        else if (ccSys->pad[0].repeat & 0x1000) {
                            ccSeOn(17);
                            ml->sy--;
                            cf++;
                        }
                        else if (ccSys->pad[0].repeat & 0x4000) {
                            ccSeOn(17);
                            ml->sy++;
                            if (ml->sy > 10) {
                                ml->sx++;
                                ml->sy = 11;
                            }

                            cf++;
                        }
                    }
                    else if (ml->sy >= 11) {
                        if (ccSys->pad[0].repeat & 0x2000) {
                            ml->sx++;
                            if (ml->sx > 3) {
                                ml->sx = 3;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                        else if (ccSys->pad[0].repeat & 0x8000) {
                            ml->sx--;
                            if (ml->sx < 0) {
                                ml->sx = 0;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                        else if (ccSys->pad[0].repeat & 0x1000) {
                            ccSeOn(17);
                            ml->sy--;
                            if (ml->sy < 11) {
                                if (ml->sx < 2) {
                                    if (ml->my > 0) {
                                        ml->index = 1;
                                        ml->select = ml->my - 1;
                                    }
                                    else {
                                        ml->index = 0;
                                        ml->select = -1;
                                    }
                                }
                                else {
                                    ml->sx--;
                                    ml->sy = 10;
                                }
                            }

                            cf++;
                        }
                        else if (ccSys->pad[0].repeat & 0x4000) {
                            ml->sy++;
                            if (ml->sy > 14) {
                                ml->sy = 14;
                            }
                            else {
                                ccSeOn(17);
                                cf++;
                            }
                        }
                    }
                    break;
                }

                if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    ccSeOn(19);
                    ccMsg->Close();
                    BackMenu();
                }
                else if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->index == 1 && eid[ml->select] >= 0) {
                        ccSeOn(18);
                        if (saveData->GetItemNum(equipSpcNum, ca, id) >= 99) {
                            menuStatus = 3;
                            waitCount = 1;
                            proccess = 10;
                        }
                        else if (saveData->GetItemSlot(equipSpcNum) < 0 && saveData->GetItemNum(equipSpcNum, ca, id) <= 0
                                 && saveData->GetItemNum(equipSpcNum, ca, eid[ml->select]) >= 2) {
                            menuStatus = 3;
                            waitCount = 0;
                            proccess = 10;
                        }
                        else {
                            saveData->DelItem(equipSpcNum, ca, eid[ml->select], 1);
                            saveData->AddItem(equipSpcNum, ca, id, 1);
                            saveData->ChangeEquipment(equipSpcNum, ca, eid[ml->select]);
                            spc->CalcReal(1);
                            tscb = ccStartThread(ccThEquipMenu, 0x22, 0x800);
                            tscb->SetParam(0, 1);
                            tscb->param[1] = ca;
                            tscb->param[2] = ln;
                            tscb->SetParam(3, eid[ml->select]);
                            ml->index = 0;
                            ml->select = -1;
                            ml->dy = 0;
                            id = saveData->GetEquipmentNum(equipSpcNum, ca);
                            cf++;
                            proccess++;
                        }
                    }
                }
                else if (ccSys->pad[0].push & 0x10) {
                    if (ml->index == 0) {
                        itemNum = (ca << 16) | id;
                        goto info;
                    }
                    if (ml->index == 1) {
                        itemNum = (ca << 16) | eid[ml->select];
                    info:
                        ccMsg->Close();
                        ccSeOn(18);
                        ChangeMenu(kMenuEquipStatus);
                    }
                }
                break;
            case 2:
                if (tscb) {
                    if (tscb->param[0] == 0) {
                        ccDeleteThread(tscb);
                        proccess--;
                    }
                }
                else {
                    proccess--;
                }
                [[fallthrough]];
            case 10:
                if (menuStatus == 0) {
                    const char* strw;

                    exceptionDisp = 0;
                    strw = equipMenuWarn[waitCount];
                    OpenInfo3(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1), ccKanjiStrSeparate(strw, 2), -1, -1);
                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    menuStatus = 1;
                    exceptionDisp = 1;
                    proccess = 0;
                }
                break;
            }

            if (cf) {
                ccCondition con;
                ccCharParamElement real;
                short sklist[20][2];
                int sid;
                const char* str;

                if (ml->select < 0) {
                    sid = id;
                }
                else {
                    sid = eid[ml->select];
                }

                ccEquipChangeMenuSub(equipSpcNum, &con, &real, (short*)sklist, ca, sid);
                str = statusMenuHelp[ml->sx][ml->sy];
                if (ml->sx > 0 && ml->sy < 11) {
                    if (ml->sy < 8) {
                        ccSkillParam* spm;

                        id = sklist[ml->sy + (ml->sx - 1) * 8][0];
                        if (id >= 0) {
                            spm = ccGetSkillParam(id);
                            str = spm->str;
                        }
                    }
                    else if (ml->sy < 11) {
                        int y;
                        ccCondition* cono;

                        y = ml->sy - 8 + (ml->sx - 1) * 3;
                        i = 0;
                        cono = spc->GetCondition();
                        if (con.drainHP || cono->drainHP) {
                            if (y == i) {
                                str = statusBeffStr[0];
                            }

                            i++;
                        }

                        if (con.drainSP || cono->drainSP) {
                            if (y == i) {
                                str = statusBeffStr[1];
                            }

                            i++;
                        }

                        if (con.critical || cono->critical) {
                            if (y == i) {
                                str = statusBeffStr[2];
                            }

                            i++;
                        }

                        if (con.dying || cono->dying) {
                            if (y == i) {
                                str = statusBeffStr[3];
                            }

                            i++;
                        }

                        if ((con.invincible || cono->invincible) && y == i) {
                            str = statusBeffStr[4];
                        }
                    }
                }
                else if (ml->index < 2) {
                    str = statusMenuHelp[4][ml->index];
                }

                ccMsgData m;

                m.emode = 0x100;
                m.str[0] = 0;
                if (ml->sx > 0 && ml->sy < 11) {
                    m.str[1] = ccKanjiStrSeparate(str, 0);
                    m.str[2] = ccKanjiStrSeparate(str, 1);
                    m.str[3] = ccKanjiStrSeparate(str, 2);
                }
                else {
                    m.str[1] = ccKanjiStrSeparate(str, 0);
                    m.str[2] = ccKanjiStrSeparate(str, 1);
                    m.str[3] = 0;
                }

                ccMsg->Change(&m, 0, -1, -1);
                ccMsg->SetDispPos(39.0f, 334.0f);
            }
        }

        void ccMenuCtrl::EquipmentMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int eid[40];
            ccItemList* il;
            int ca;
            int caw = 0;
            int elv;
            int ln;
            ccSpcChar* spc;
            ccSpcParam* b;
            int id;
            int my;

            ml = &menuList[menu];
            il = saveData->GetItemList(equipSpcNum);
            elv = 0;
            ln = ccSpcManager.CheckSpc(equipSpcNum);
            spc = ccSpcManager.registry[ln].GetCharPtr();
            b = saveData->GetSpcParam(equipSpcNum);
            switch (b->job) {
            case 0:
                caw = 0;
                elv = 2;
                break;
            case 1:
                caw = 1;
                elv = 3;
                break;
            case 2:
                caw = 2;
                elv = 3;
                break;
            case 3:
                caw = 3;
                elv = 3;
                break;
            case 4:
                caw = 4;
                elv = 2;
                break;
            case 5:
                caw = 5;
                elv = 1;
                break;
            }

            // Page 0 is the weapon; its category follows the job
            if (ml->page == 0) {
                ca = caw;
            }
            else {
                ca = ml->page + 5;
            }

            id = saveData->GetEquipmentNum(equipSpcNum, ca);
            my = 0;
            for (int i = 0; i < 40; il++, i++) {
                ccEquipmentParam* eqp;

                eid[i] = -1;
                if (il->category == ca && il->id != id && (eqp = ccGetEquipParam(ca, il->id))->level <= elv) {
                    eid[my] = il->id;
                    my++;
                }
            }

            int x;
            int y;
            int n0;
            int n1;
            ccEquipmentParam* eqp;

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(39.0f, 16.0f);
            menuWindow->DispSquare(29, 16, 0);
            menuWindow->SetPos(214.0f, 32.0f);
            menuWindow->DispLineV(10);
            menuWindow->SetPos(46.0f, 260.0f);
            menuWindow->DispLineH(28);
            menuWindow->SetPos(46.0f, 68.0f);
            menuWindow->DispLineH(10);
            menuWindow->SetPos(228.0f, 182.0f);
            menuWindow->DispLineH(15);
            itemIcon->SetColor(7);
            itemIcon->SetAlpha(alpha);
            n0 = 40;
            imoq::CopyText(str, equipChangeStr[ml->page]);
            settingKanji[6]->SetColor(17);
            settingKanji[6]->SetAlpha(alpha);
            settingKanji[6]->SetClm(16, 0, 0, 1);
            settingKanji[6]->SetPos(50.0f, 30.0f);
            settingKanji[6]->MakePacket(0, 1);
            settingKanji[6]->SetPos(116.0f, 30.0f);
            settingKanji[6]->MakePacket(1, 1);
            settingKanji[6]->SetPos(50.0f, 86.0f);
            settingKanji[6]->MakePacket(2, 1);
            settingKanji[6]->SetPos(116.0f, 86.0f);
            settingKanji[6]->MakePacket(3, 1);
            settingKanji[6]->SetColor(7);
            settingKanji[6]->SetAlpha(alpha);
            eqp = ccGetEquipParam(ca, id);
            ccKanjiStrcat(str, eqp->name, 16);
            if (ml->index == 0) {
                menuWindow->DispSelectCursol(40.0f, 50.0f, 10, ml->index * 100, alpha, 3);
            }

            settingKanji[6]->SetPos(66.0f, 50.0f);
            settingKanji[6]->MakePacket(4, 1);
            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);
            itemIcon->SetPos(50.0f, 48.0f);
            n1 = ccGetItemIcon(ca, id);
            itemIcon->MakePacket(n1, 1);
            settingKanji[6]->Extract(str);
            if (ml->y < ml->my) {
                menuWindow->SetType(1);
                menuWindow->SetPos(50.0f, 90.0f);
                menuWindow->DispScrollBar(10, ml->y, ml->dy, ml->my);
            }

            menuKanji->SetColor(7);
            menuKanji->SetAlpha(alpha);
            menuKanji->SetClm(16, 0, 0, 1);
            menuKanji->SetAlpha(alpha);
            str[0] = 0;
            int num;

            num = 0;
            for (int i = 0; i < my; i++) {
                if (i >= ml->dy) {
                    eqp = ccGetEquipParam(ca, eid[i]);
                    ccKanjiStrcat(str, eqp->name, 16);
                    if (ml->index == 1 && num == ml->select - ml->dy) {
                        menuWindow->DispSelectCursol(40.0f, num * 19 + 106, 10, ml->select + ml->index * 100, alpha, 3);
                    }

                    menuKanji->SetPos(66.0f, num * 19 + 106);
                    menuKanji->MakePacket(num, 1);
                    itemIcon->SetAlpha(alpha);
                    itemIcon->SetPos(50.0f, num * 19 + 104);
                    n1 = ccGetItemIcon(ca, eid[i]);
                    itemIcon->MakePacket(n1, 1);
                    ++num;
                }

                if (num >= ml->y) {
                    break;
                }
            }

            menuKanji->Extract(str);
            ccCondition con;
            ccCharParamElement real;
            short sklist[20][2];
            int sid;

            sid = eid[ml->select];
            if (ml->select < 0) {
                sid = id;
            }

            ccEquipChangeMenuSub(equipSpcNum, &con, &real, (short*)sklist, ca, sid);
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->ctrl |= 0x10;
            menuWindow->SetType(1);
            SkillDisp(220.0f, 30.0f, (short*)sklist);
            x = 220;
            y = 196;
            BeffDisp(x, y, &spc->condition, &con);
            ParameterDisp(40.0f, 270.0f, &real.battleAbility, &b->real.battleAbility, &real.attribute, &b->real.attribute, &real.tolerance, &b->real.tolerance);
            if (ml->index == 2) {
                if (ml->sx > 0 && ml->sy < 8) {
                    x = (ml->sx - 1) * 126 + 221;
                    y = ml->sy * 17 + 47;
                    n0 = 7;
                }
                else if (ml->sx > 0 && ml->sy < 11) {
                    x = (ml->sx - 1) * 126 + 221;
                    y = (ml->sy - 8) * 17 + 213;
                    n0 = 7;
                }
                else if (ml->sy >= 11) {
                    if (ml->sx >= 2) {
                        x = (ml->sx - 2) * 90 + 292;
                        y = (ml->sy - 11) * 17 + 287;
                        n0 = 4;
                    }
                    else {
                        x = ml->sx * 126 + 40;
                        y = (ml->sy - 11) * 17 + 287;
                        n0 = 6;
                    }
                }

                menuWindow->DispSelectCursol(x, y, n0, ml->sy + (ml->index * 100 + ml->sx * 10), alpha, 3);
            }

            menuWindow->SetPos(24.0f, 200.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos(24.0f, 224.0f);
            menuWindow->DispButton(13);
            menuWindow->SetPos(488.0f, 200.0f);
            menuWindow->DispButton(6);
            menuWindow->SetPos(488.0f, 224.0f);
            menuWindow->DispButton(12);
        }

        static void ccThEquipMenu(ccTscb * tscb)
        {
            tscb->mask |= 2;
            tscb->name = "EQUIP CHANGE";

            ccSpcManager.ChangeEquip(tscb->GetParamValue(1), tscb->GetParamValue(2), tscb->GetParamValue(3));
            tscb->param[0] = 0;
            for (;;) {
                tscb->Breath(1);
            }
        }

        // Equip preview; skl gets (skill, colour) pairs: kept, lost, gained
        static void ccEquipChangeMenuSub(int spcNum, ccCondition* con, ccCharParamElement* real, short* sklist, int ca, int sid)
        {
            ccSpcParam* b = saveData->GetSpcParam(spcNum);

            ccEquipment eq = b->equipment;

            ccSkillList sl = saveData->GetSkillList(spcNum);
            short sln[imoq::kSpcSkillMax];
            int i;
            int sn;
            for (i = 0; i < std::ssize(sln); i++) {
                sln[i] = sl[i];
                sklist[i * 2] = -1;
            }
            ccChangeEquipment(&eq, sln, ca, sid, b);

            sn = 0;
            {
                int i;
                int j;
                for (i = 0; i < std::ssize(sl); i++) {
                    if (sl[i] > 0) {
                        sklist[sn * 2] = sl[i];
                        sklist[sn * 2 + 1] = 23;
                        for (j = 0; j < std::ssize(sln); j++) {
                            if (sl[i] == sln[j]) {
                                sklist[sn * 2 + 1] = 7;
                                break;
                            }
                        }
                        sn++;
                        if (sn >= 20) {
                            break;
                        }
                    }
                }
            }
            {
                int i;
                int df;
                int j;
                for (i = 0; i < std::ssize(sln); i++) {
                    if (sln[i] > 0) {
                        df = 0;
                        for (j = 0; j < std::ssize(sl); j++) {
                            if (sln[i] == sl[j]) {
                                df = 1;
                                break;
                            }
                        }
                        if (!df) {
                            sklist[sn * 2] = sln[i];
                            sklist[sn * 2 + 1] = 20;
                            sn++;
                            if (sn >= 20) {
                                break;
                            }
                        }
                    }
                }
            }

            con->drainHP = 0;
            con->drainSP = 0;
            con->critical = 0;
            con->dying = 0;
            con->invincible = 0;
            ccEquipmentParam* eqp;
            ccCharParamElement tune;

            eqp = ccGetEquipHeadParam(eq.head);
            ccSetBeffToCondition(con, &eqp->beff);

            eqp = ccGetEquipBodyParam(eq.body);
            ccSetBeffToCondition(con, &eqp->beff);

            eqp = ccGetEquipArmParam(eq.arm);
            ccSetBeffToCondition(con, &eqp->beff);

            eqp = ccGetEquipLegParam(eq.leg);
            ccSetBeffToCondition(con, &eqp->beff);

            switch (b->job) {
            case 0:
                eqp = ccGetEquipWeapon1Param(eq.weapon);
                break;
            case 1:
                eqp = ccGetEquipWeapon2Param(eq.weapon);
                break;
            case 2:
                eqp = ccGetEquipWeapon3Param(eq.weapon);
                break;
            case 3:
                eqp = ccGetEquipWeapon4Param(eq.weapon);
                break;
            case 4:
                eqp = ccGetEquipWeapon5Param(eq.weapon);
                break;
            case 5:
                eqp = ccGetEquipWeapon6Param(eq.weapon);
                break;
            }
            ccSetBeffToCondition(con, &eqp->beff);

            *real = b->elm;

            eqp = ccGetEquipHeadParam(eq.head);
            tune = eqp->elm;

            eqp = ccGetEquipBodyParam(eq.body);
            ccAddParamElement(&tune, &eqp->elm, imoq::kMaxStat, -imoq::kMaxStat);

            eqp = ccGetEquipLegParam(eq.leg);
            ccAddParamElement(&tune, &eqp->elm, imoq::kMaxStat, -imoq::kMaxStat);

            eqp = ccGetEquipArmParam(eq.arm);
            ccAddParamElement(&tune, &eqp->elm, imoq::kMaxStat, -imoq::kMaxStat);

            switch (b->job) {
            case 0:
                eqp = ccGetEquipWeapon1Param(eq.weapon);
                break;
            case 1:
                eqp = ccGetEquipWeapon2Param(eq.weapon);
                break;
            case 2:
                eqp = ccGetEquipWeapon3Param(eq.weapon);
                break;
            case 3:
                eqp = ccGetEquipWeapon4Param(eq.weapon);
                break;
            case 4:
                eqp = ccGetEquipWeapon5Param(eq.weapon);
                break;
            case 5:
                eqp = ccGetEquipWeapon6Param(eq.weapon);
                break;
            }
            ccAddParamElement(&tune, &eqp->elm, imoq::kMaxStat, -imoq::kMaxStat);

            ccAddParamElement(real, &tune, imoq::kMaxStat, -imoq::kMaxStat);

            ccAddParamElement(real, &b->temp, imoq::kMaxStat, -imoq::kMaxStat);
        }

        // Equipment detail page
        void ccMenuCtrl::EquipStatusMenu()
        {
            ccMenuList* ml;
            int i;
            ccMsgData m;
            const char* str;
            ccEquipmentParam* e;
            ccSkillParam* spm;
            int y;

            ml = &menuList[menu];
            i = 0;
            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                ml->sx = 0;
                ml->sy = 0;
                i = 1;
                proccess++;
                [[fallthrough]];
            case 1:
                if (ml->sx == 0 && ml->sy == 0) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        ml->sy = 0;
                        ccSeOn(17);
                        i++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy = 6;
                        i++;
                    }
                }
                else if (ml->sx > 0 && ml->sy < 3) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 2) {
                            ml->sx = 2;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ml->sx--;
                        if (ml->sx <= 0) {
                            ml->sx = 0;
                            ml->sy = 0;
                        }

                        ccSeOn(17);
                        i++;
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ml->sy--;
                        if (ml->sy < 0) {
                            ml->sy = 0;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy++;
                        i++;
                    }
                }
                else if (ml->sx > 0 && ml->sy < 6) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 2) {
                            ml->sx = 2;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ml->sx--;
                        if (ml->sx <= 0) {
                            ml->sx = 0;
                            ml->sy = 0;
                        }

                        ccSeOn(17);
                        i++;
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ccSeOn(17);
                        ml->sy--;
                        i++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ccSeOn(17);
                        ml->sy++;
                        if (ml->sy > 5) {
                            ml->sx++;
                            ml->sy = 6;
                        }

                        i++;
                    }
                }
                else if (ml->sy >= 6) {
                    if (ccSys->pad[0].repeat & 0x2000) {
                        ml->sx++;
                        if (ml->sx > 3) {
                            ml->sx = 3;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        ml->sx--;
                        if (ml->sx < 0) {
                            ml->sx = 0;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        ccSeOn(17);
                        ml->sy--;
                        if (ml->sy < 6) {
                            if (ml->sx < 2) {
                                ml->sx = 0;
                                ml->sy = 0;
                            }
                            else {
                                ml->sx--;
                                ml->sy = 5;
                            }
                        }

                        i++;
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        ml->sy++;
                        if (ml->sy > 9) {
                            ml->sy = 9;
                        }
                        else {
                            ccSeOn(17);
                            i++;
                        }
                    }
                }

                if (CancelPush()) {
                    ccMsg->Close();
                    BackMenu();
                }

                if (i) {
                    m.emode = 0x100;
                    if (ml->sx == 0 && ml->sy == 0) {
                        SetItemHelp(&m, itemNum >> 16, itemNum & 0xFFFF);
                        m.str[3] = 0;
                        ccMsg->Change(&m, 0, -1, -1);
                        break;
                    }

                    str = statusMenuHelp[ml->sx][ml->sy + 5];
                    if (ml->sx > 0 && ml->sy < 6) {
                        if (ml->sy < 3) {
                            // Skill slot: show the skill's help
                            e = ccGetEquipParam(itemNum);
                            if (ml->sx == 1) {
                                if (e->skillID[ml->sy] >= 0) {
                                    spm = ccGetSkillParam(e->skillID[ml->sy]);
                                    str = spm->str;
                                }
                            }
                        }
                        else if (ml->sy < 6) {
                            ccEquipmentParam* e;
                            ccBattleEffect* con;

                            // Effects are packed: count active ones up to the cursor
                            y = ml->sy - 3 + (ml->sx - 1) * 3;
                            i = 0;
                            e = ccGetEquipParam(itemNum);
                            con = &e->beff;
                            if (con->drainHP) {
                                if (y == 0) {
                                    str = statusBeffStr[0];
                                }

                                i++;
                            }

                            if (con->drainSP) {
                                if (y == i) {
                                    str = statusBeffStr[1];
                                }

                                i++;
                            }

                            if (con->critical) {
                                if (y == i) {
                                    str = statusBeffStr[2];
                                }

                                i++;
                            }

                            if (con->dying) {
                                if (y == i) {
                                    str = statusBeffStr[3];
                                }

                                i++;
                            }

                            if (con->invincible && y == i) {
                                str = statusBeffStr[4];
                            }
                        }
                    }

                    m.str[0] = 0;
                    m.str[1] = ccKanjiStrSeparate(str, 0);
                    m.str[2] = ccKanjiStrSeparate(str, 1);
                    if (ml->sx > 0 && ml->sy < 6) {
                        m.str[3] = ccKanjiStrSeparate(str, 2);
                    }
                    else {
                        m.str[3] = 0;
                    }

                    ccMsg->Change(&m, 0, -1, -1);
                }
                break;
            }
        }

        void ccMenuCtrl::EquipStatusMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int x;
            int y;
            int n0;
            int n1;
            ccEquipmentParam* eqp;
            short sklist[40];
            short* sl;
            ml = &menuList[menu];

            menuWindow->SetColor(7);
            n1 = alpha;
            menuWindow->SetAlpha(n1);

            menuWindow->SetPos(39.0f, 58.0f);
            menuWindow->DispSquare(29, 12, 0);
            menuWindow->SetPos(214.0f, 70.0f);
            menuWindow->DispLineV(6);
            menuWindow->SetPos(46.0f, 217.0f);
            menuWindow->DispLineH(28);

            menuWindow->SetPos(228.0f, 139.0f);
            menuWindow->DispLineH(15);

            itemIcon->SetColor(7);
            itemIcon->SetAlpha(alpha);

            n0 = 40;

            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->ctrl |= 0x10;
            menuWindow->SetType(1);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            eqp = ccGetEquipParam(itemNum);

            str[0] = 0;
            ccKanjiStrcat(str, statusMenuStr[4], 16);
            ccKanjiStrcat(str, eqp->name, 16);

            settingKanji[6]->Extract(str);
            settingKanji[6]->SetClm(16, 0, 0, 1);
            settingKanji[6]->SetColor(17);
            settingKanji[6]->SetAlpha(alpha);

            settingKanji[6]->SetPos(50.0f, 72.0f);
            settingKanji[6]->MakePacket(0, 1);

            settingKanji[6]->SetColor(7);
            settingKanji[6]->SetAlpha(alpha);

            settingKanji[6]->SetPos(66.0f, 90.0f);
            settingKanji[6]->MakePacket(1, 1);

            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);

            itemIcon->SetPos(50.0f, 88.0f);

            itemIcon->MakePacket(ccGetItemIcon(itemNum >> 16, itemNum & 0xFFFF), 1);

            sl = eqp->skillID;
            for (i = 0; i < 20; i++) {
                sklist[i * 2] = -1;
                sklist[i * 2 + 1] = 7;
            }
            sklist[0] = sl[0];
            sklist[2] = sl[1];
            sklist[4] = sl[2];
            SkillDisp(220.0f, 72.0f, sklist);

            x = 220;
            y = 153;
            BeffDisp(x, y, &eqp->beff, 0);

            ParameterDisp(40.0f, 227.0f, &eqp->elm.battleAbility, 0, &eqp->elm.attribute, 0, &eqp->elm.tolerance, 0);

            if (ml->sx == 0 && ml->sy == 0) {
                x = 40;
                y = 89;
                n0 = 10;
            }
            else if (ml->sx > 0 && ml->sy < 3) {
                x = (ml->sx - 1) * 126 + 221;
                y = ml->sy * 17 + 89;
                n0 = 7;
            }
            else if (ml->sx > 0 && ml->sy < 6) {
                x = (ml->sx - 1) * 126 + 221;
                y = (ml->sy - 3) * 17 + 170;
                n0 = 7;
            }
            else if (ml->sy >= 6) {
                if (ml->sx >= 2) {
                    x = (ml->sx - 2) * 90 + 292;
                    y = (ml->sy - 6) * 17 + 244;
                    n0 = 4;
                }
                else {
                    x = ml->sx * 126 + 40;
                    y = (ml->sy - 6) * 17 + 244;
                    n0 = 6;
                }
            }
            menuWindow->DispSelectCursol(x, y, n0, ml->sy + ml->sx * 10, alpha, 3);
        }

        void ccMenuCtrl::PartyMenu()
        {
            ccMenuList* ml;
            int pn;
            int i;
            const char* strh;
            ccMsgData m;
            ml = &menuList[menu];
            char qstr[96];

            if (proccess == 0 && PC_NetRollPending()) { // a loot roll: need, greed or pass
                proccess = 80;
            }
            else if (proccess == 0 && PC_NetTradeLocked()) { // another player is starting a trade: held here meanwhile
                proccess = 70;
            }
            else if (proccess == 0 && PC_InviteQuestion(qstr)) { // another player invites Kite, or offers a trade
                proccess = 50;
            }

            switch (proccess) {
            case 0:
                if (game->area) { // Town only
                    ml->disp = 4;
                    OpenInfo1(partyMenuWarn[0]);
                    proccess = 10;
                }
                else {
                    pn = ccPartyManager.GetNum();
                    if (pn < 2) {
                        reverseHead &= ~1;
                        reverseHead |= 6;
                    }
                    else if (pn == 3) {
                        reverseHead |= 1;
                        reverseHead &= ~6;
                    }
                    // A party with other players (port/game/net_party.cpp): Remove takes a player out (a
                    // member: themselves), Disband leaves or breaks it up. (Bits: 1 Invite, 2 Remove, 4 Disband greyed.)
                    if (PC_NetInParty()) {
                        reverseHead &= ~6;
                    }

                    // Trade (bit 8): with another player in the party.
                    if (PC_NetMemberCount()) {
                        reverseHead &= ~8;
                    }
                    else {
                        reverseHead |= 8;
                    }

                    ml->disp = 7;
                    ExtractListNames(this);

                    cmndTargetFix = 1;
                    ccChangeCmndTarget(0);
                    proccess++;
                }
                break;
            case 50: // port/game/net_party.cpp: "Join ...'s party?", as the game's own yes or no
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->select = 0;
                {
                    char rows[64];
                    int n = PC_InviteRows(rows); // a party further in the story: catch up, join, decline

                    ml->y = n ? n : 2;
                    SetKanji(menuKanji, n ? rows : dialogDefault);
                }
                PC_InviteQuestion(qstr);
                {
                    // Up to three lines, split at '\n' (the info window's own lines, as OpenInfo3).
                    char* line[3] = { qstr, 0, 0 };

                    for (i = 1; i < 3 && line[i - 1]; i++) {
                        line[i] = strchr(line[i - 1], '\n');
                        if (line[i]) {
                            *line[i]++ = 0;
                        }
                    }

                    ccMsg->OpenInfo(line[0], line[1], line[2], 0, -1, -1);
                }
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                proccess++;
                break;
            case 51:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel || i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close(); // the yes or no goes; the outcome comes in a message of its own (as PartyInMenu)
                    PC_InviteAnswer(i == saveData->assignPADok ? ml->select + 1 : 0, qstr);
                    proccess++;
                }
                break;
            case 52:
                if (!menuStatus) {
                    ml->x = 9;
                    ml->disp = 4;
                    PC_InviteOutcome(qstr);
                    if (!qstr[0]) { // (a script NPC's page: nothing to say after it, port/game/net_dialogue.cpp)
                        CloseMenu();
                        return;
                    }
                    OpenInfo1(qstr);
                    proccess++;
                }
                break;
            case 53: // once read, the whole menu closes: it was opened for the invitation, with nothing behind it
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    CloseMenu();
                    return;
                }
                break;
            case 80: // port/game/net_enemies.cpp: a loot roll, three rows where a yes or no has two
                menuStatus = 1;
                panelStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 3;
                ml->select = 0;
                SetKanji(menuKanji, (char*)"Need            Greed           Pass            ");
                PC_NetRollQuestion(qstr);
                {
                    char* line[3] = { qstr, 0, 0 };

                    for (i = 1; i < 3 && line[i - 1]; i++) {
                        line[i] = strchr(line[i - 1], '\n');
                        if (line[i]) {
                            *line[i]++ = 0;
                        }
                    }

                    ccMsg->OpenInfo(line[0], line[1], line[2], 0, -1, -1);
                }
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                proccess++;
                break;
            case 81:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok || i == saveData->assignPADcancel) {
                    PC_NetRollChoose(i == saveData->assignPADok ? ml->select + 1 : 3); // backing out passes
                    ccMsg->Close();
                    menuStatus = 3;
                    panelStatus = 3;
                    CloseMenu();
                    return;
                }
                break;
            case 90: // port/game/net_trade.cpp: the Trade row: with whom (one other player: them)
                i = PC_NetTradeChoices(qstr);
                if (i == 0) {
                    ml->disp = 4;
                    OpenInfo1((char*)"Only players in your party can trade.");
                    proccess = 10;
                    break;
                }

                if (i == 1) {
                    PC_NetTradeWith(0);
                    menuStatus = 3;
                    CloseMenu();
                    return;
                }

                menuStatus = 1;
                panelStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 3;
                ml->select = 0;
                SetKanji(menuKanji, qstr);
                OpenInfo1((char*)"Trade with whom?");
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 91:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok || i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    if (i == saveData->assignPADok && ml->select < 2) {
                        PC_NetTradeWith(ml->select);
                    }

                    menuStatus = 3;
                    panelStatus = 3;
                    CloseMenu();
                    return;
                }
                break;
            case 70: // port/game/net_trade.cpp: another player chooses their offer; Kite waits here
                panelStatus = 1;
                ml->disp = 4;
                PC_NetTradeReady(qstr);
                OpenInfo2(qstr, (char*)"Cancel turns it down.");
                proccess++;
                break;
            case 71:
                if (OkCancelPush() == saveData->assignPADcancel) {
                    ccMsg->Close();
                    PC_NetTradeRefuse(qstr);
                    OpenInfo1(qstr);
                    proccess = 53;
                    break;
                }

                switch (PC_NetTradeWait(qstr)) {
                case 1: // their offer: the question
                    ccMsg->Close();
                    proccess = 50;
                    break;
                case 2: // they closed the trade
                    ccMsg->Close();
                    OpenInfo1(qstr);
                    proccess = 53;
                    break;
                }
                break;
            case 1:
                Select(0, 0, 1);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                }
                else if (i == saveData->assignPADok && ml->select == 3) { // Trade (defPartyMenu): with whom
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 90;
                }
                else if (i == saveData->assignPADok) {
                    ChangeMenu();
                }
                break;
            case 10:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            }

            if (proccess < 2) {
                strh = ml->select < 3 ? partyMenuHelp[ml->select] : (char*)"Trade items with another player\0in your party.\0\0";
                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(strh, 0);
                m.str[2] = ccKanjiStrSeparate(strh, 1);
                m.str[3] = ccKanjiStrSeparate(strh, 2);
                ccMsg->DispMsg(&m, 0);
            }
        }

        // Refused if unreachable or no free slot; joins via ccThPartyAdd
        void ccMenuCtrl::PartyInMenu()
        {
            ccMenuList* ml;
            char str[145];
            int i;
            int y;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ml->disp = 4;
                if (ccPartyManager.num >= 3) {
                    OpenInfo3(ccKanjiStrSeparate(partyMenuWarn[2], 0), ccKanjiStrSeparate(partyMenuWarn[2], 1), ccKanjiStrSeparate(partyMenuWarn[2], 2), -1, -1);
                    proccess = 10;
                    break;
                }

                ml->my = 0;
                for (i = 0; i < 21; i++) {
                    if (CanInvite(i)) {
                        ml->my++;
                    }
                }

                ml->my += PC_NetInviteCount(); // other players in town (port/game/net_party.cpp)
                if (ml->my == 0) {
                    OpenInfo2(ccKanjiStrSeparate(partyMenuWarn[3], 0), ccKanjiStrSeparate(partyMenuWarn[3], 1));
                    proccess = 10;
                    break;
                }

                ml->index = 0;
                ml->dy = 0;
                proccess++;
                break;
            case 1:
                ml->select = ml->index;
                if (ml->my > 8) {
                    ml->y = 8;
                }
                else {
                    ml->y = ml->my;
                }

                ml->disp = 7;
                panelStatus = 1;
                menuStatus = 1;
                exceptionDisp = 1;
                proccess++;
                [[fallthrough]];
            case 2:
                SelectScr(0, 0, 0);
                y = 0;
                for (i = 0; i < 21; i++) {
                    if (CanInvite(i)) {
                        if (y >= ml->dy) {
                            if (y - ml->dy > ml->y) {
                                break;
                            }

                            if (ml->select == y) {
                                faceNum = i;
                                break;
                            }
                        }

                        y++;
                    }
                }

                if (i == 21 && ml->select >= y) { // past the cast: another player
                    faceNum = PC_NetInviteId(ml->select - y);
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    panelStatus = 3;
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    panelStatus = 3;
                    ml->index = ml->select;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 3:
                if (!menuStatus) {
                    exceptionDisp = 0;
                    proccess++;
                }
                break;
            case 4:
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);
                imoq::CopyText(str, ccKanjiStrSeparate(partyInMenuInfo[0], 0));
                imoq::AppendText(str, ccGetCharParam(faceNum)->base.name); // another player's too
                imoq::AppendText(str, ccKanjiStrSeparate(partyInMenuInfo[0], 1));
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 5:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close();
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close();
                    if (ml->select == 1) {
                        proccess++;
                        break;
                    }

                    panelStatus = 3;
                    if (faceNum >= 100) { // another player: the invitation goes over the network
                        proccess = 40;
                        break;
                    }
                    if (!CanCall(saveData, faceNum)) {
                        proccess = 20;
                    }
                    else if (ccSpcManager.registryNum < 5) {
                        proccess = 30;
                    }
                    else if (ccSpcManager.CheckSpc(faceNum) < 0) {
                        proccess = 20;
                    }
                    else {
                        proccess = 30;
                    }
                }
                break;
            case 6:
                if (!menuStatus) {
                    ml->x = 9;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 10:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 40: // another player (port/game/net_party.cpp): call them, then their answer
                if (!menuStatus) {
                    ml->x = 9;
                    waitCount = 0;
                    OpenInfo2(ccKanjiStrSeparate(partyInMenuInfo[1], 0), ccKanjiStrSeparate(partyInMenuInfo[1], 1));
                    PC_NetInvite(faceNum);
                    proccess++;
                }
                break;
            case 41:
                waitCount++;
                if ((i = PC_NetInviteResult(faceNum)) != 0) {
                    PC_NetInviteText(faceNum, i, str);
                    ChangeInfo2(str, 0);
                    proccess = i == 1 ? 10 : 22; // once read: joined, back to the party menu (the list changed); else the list
                }
                else if (waitCount > 1800) { // 30 seconds: as an absent member
                    ChangeInfo3(ccKanjiStrSeparate(partyMenuWarn[4], 0), ccKanjiStrSeparate(partyMenuWarn[4], 1), ccKanjiStrSeparate(partyMenuWarn[4], 2));
                    proccess = 22;
                }
                break;
            case 20:
                if (!menuStatus) {
                    ml->x = 9;
                    waitCount = 0;
                    OpenInfo2(ccKanjiStrSeparate(partyInMenuInfo[1], 0), ccKanjiStrSeparate(partyInMenuInfo[1], 1));
                    proccess++;
                }
                break;
            case 21:
                if (PC_MenuWait(waitCount) > 40) {
                    if (ccSpcManager.registryNum < 5) {
                        ChangeInfo3(ccKanjiStrSeparate(partyMenuWarn[4], 0), ccKanjiStrSeparate(partyMenuWarn[4], 1), ccKanjiStrSeparate(partyMenuWarn[4], 2));
                    }
                    else {
                        ChangeInfo3(ccKanjiStrSeparate(partyMenuWarn[4], 0), ccKanjiStrSeparate(partyMenuWarn[4], 1), ccKanjiStrSeparate(partyMenuWarn[4], 2));
                    }

                    proccess++;
                }
                break;
            case 22:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 30:
                if (!menuStatus) {
                    ml->x = 9;
                    temp[0] = 0;
                    if ((i = ccSpcManager.CheckSpc(faceNum)) >= 0 && ccSpcManager.registry[i].bootParam == 0) {
                        temp[0] = -1;
                    }

                    OpenInfo2(ccKanjiStrSeparate(partyInMenuInfo[1], 0), ccKanjiStrSeparate(partyInMenuInfo[1], 1));
                    waitCount = 0;
                    tscb = ccStartThread(ccThPartyAdd, 0x22, 0x1000);
                    if (tscb) {
                        tscb->SetParam(0, 1);
                        tscb->SetParam(1, faceNum);
                    }

                    proccess++;
                }
                break;
            case 31:
                if (tscb) {
                    if (!tscb->param[0]) {
                        ccDeleteThread(tscb);
                        SetMenuFace(faceNum);
                        proccess++;
                    }
                    if (waitCount < 40 && PC_IsFixedTick()) {
                        waitCount++;
                    }
                }
                else {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 32:
                if (!PC_IsFixedTick()) {
                    break;
                }
                if (waitCount == 40) {
                    ccMsg->Close();
                }
                else if (waitCount > 50) {
                    // Not yet in a character slot: first-meeting greeting
                    if (temp[0] == 0) {
                        if (!saveData->GetTalkNum(faceNum)) {
                            OpenEvMsg(spcMsgPartyIn10[faceNum], ccGetCharParam(faceNum)->base.name, -30, faceNum * 3);
                        }
                        else {
                            OpenEvMsg(spcMsgPartyIn11[faceNum], ccGetCharParam(faceNum)->base.name, -30, faceNum * 3);
                        }
                    }
                    else if (!saveData->GetTalkNum(faceNum)) {
                        OpenEvMsg(spcMsgPartyIn20[faceNum], ccGetCharParam(faceNum)->base.name, -30, faceNum * 3 + 1);
                    }
                    else {
                        OpenEvMsg(spcMsgPartyIn21[faceNum], ccGetCharParam(faceNum)->base.name, -30, faceNum * 3 + 1);
                    }

                    proccess++;
                }

                waitCount++;
                break;
            case 33:
                if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::PartyInMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int cnum;
            int x;
            int y;
            const char* const* strT;
            ccSpcParam* spc;
            ml = &menuList[menu];

            str[0] = 0;
            y = 0;
            for (i = 0; i < 21; i++) {
                if (CanInvite(i)) {
                    if (y >= ml->dy) {
                        if (y - ml->dy > ml->y) {
                            break;
                        }
                        ccKanjiStrcat(str, saveData->GetSpcParam(i)->base.name, 16);
                    }
                    y++;
                }
            }
            if (i == 21) { // then the other players (port/game/net_party.cpp)
                int k;

                for (k = 0; k < PC_NetInviteCount(); k++) {
                    if (y >= ml->dy) {
                        if (y - ml->dy > ml->y) {
                            break;
                        }

                        ccKanjiStrcat(str, ccGetCharParam(PC_NetInviteId(k))->base.name, 16);
                    }

                    y++;
                }
            }
            menuKanji->Extract(str);

            if ((strT = ccCheckMenuFaceName(faceNum))) {
                menuFace[3]->SetTex(strT[0], strT[1], 1);
            }

            font->SetType(2);
            font->SetColor(22);
            font->SetAlpha(alpha);

            spc = ccGetCharParam(cnum = faceNum);
            x = 220;
            y = 96;
            FacePanelDisp(x, y, alpha, 3, faceNum, spc->maxHP, spc->maxHP, spc->maxSP, spc->maxSP, 0x80808080, 0);

            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->ctrl |= 0x10;
            menuWindow->SetType(1);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            y = 192;
            LevelDisp(x, y, faceNum, 1);
        }

        static void ccThPartyAdd(ccTscb * tscb)
        {
            int id;
            tscb->mask |= 0x12;

            tscb->name = "PARTY ADD";

            id = tscb->param[1];
            ccPartyManager.AddMember(id);
            ccSleepNoSleepThread(3, 0);

            tscb->param[0] = 0;
            for (;;) {
                tscb->Breath(1);
            }
        }

        void ccMenuCtrl::PartyOutMenu()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int y;
            int id;

            ml = &menuList[menu];
            if (proccess == 0 && PC_NetLeaveQuestion(str)) { // in another player's party: remove yourself from it
                proccess = 50;
            }
            switch (proccess) {
            case 0:
                ml->disp = 4;
                if (ccPartyManager.num - PC_NetMemberCount() < 2 && !PC_NetRemovableCount()) { // other players can be removed too (listed apart)
                    OpenInfo2(ccKanjiStrSeparate(partyMenuWarn[1], 0), ccKanjiStrSeparate(partyMenuWarn[1], 1));
                    proccess = 10;
                }
                else {
                    ml->index = 0;
                    proccess++;
                }
                break;
            case 1:
                panelStatus = 1;
                menuStatus = 1;
                ml->disp = 7;
                ml->select = ml->index;
                ml->y = 0;
                str[0] = 0;
                for (i = 1; i < 3; i++) {
                    if (ccPartyManager.memberID[i] != -1 && !PC_NetMemberSlot(i)) { // other players: below
                        ccKanjiStrcat(str, CharName(ccPartyManager.memberChar[i]), 16);
                        ml->y++;
                    }
                }

                for (i = 0; i < PC_NetRemovableCount(); i++) { // then the other players (port/game/net_party.cpp)
                    char nm[32];

                    PC_NetRemovableName(i, nm);
                    ccKanjiStrcat(str, nm, 16);
                    ml->y++;
                }
                menuKanji->Extract(str);
                proccess++;
                break;
            case 2:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    panelStatus = 3;
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    y = 0;
                    for (i = 1; i < 3; i++) {
                        if (ccPartyManager.memberID[i] != -1 && !PC_NetMemberSlot(i)) {
                            if (y == ml->select) {
                                ml->page = i;
                            }
                            y++;
                        }
                    }

                    if (ml->select >= y) { // another player: page 100 + their place in the list
                        ml->page = 100 + ml->select - y;
                    }

                    ml->index = ml->select;
                    panelStatus = 3;
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 3:
                if (!menuStatus) {
                    proccess++;
                }
                break;
            case 4:
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);

                imoq::CopyText(str, ccKanjiStrSeparate(partyOutMenuInfo[0], 0));
                if (ml->page >= 100) {
                    char nm[32];

                    PC_NetRemovableName(ml->page - 100, nm);
                    imoq::AppendText(str, nm);
                }
                else
                    imoq::AppendText(str, CharBaseName(ccPartyManager.memberChar[ml->page]));
                imoq::AppendText(str, ccKanjiStrSeparate(partyOutMenuInfo[0], 1));

                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 5:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close();
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close();
                    if (ml->select == 1) {
                        proccess++;
                    }
                    else {
                        panelStatus = 3;
                        proccess = 20;
                        if (ml->page >= 100) {
                            proccess = 40;
                        }
                    }
                }
                break;
            case 6:
                if (!menuStatus) {
                    ml->x = 9;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 10:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 50: // port/game/net_party.cpp: "Leave ...'s party?", as the game's own yes or no
                panelStatus = 1;
                menuStatus = 1; // as the game's yes or no (PartyInMenu): two rows, six wide
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);
                PC_NetLeaveQuestion(str);
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 51:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel || (i == saveData->assignPADok && ml->select == 1)) {
                    ccMsg->Close();
                    panelStatus = 3;
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuStatus = 3;
                    panelStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    PC_NetLeave(str);
                    proccess = 52;
                }
                break;
            case 52: // the outcome, once the question has gone
                if (!menuStatus) {
                    ml->x = 9;
                    ml->disp = 4;
                    PC_InviteOutcome(str); // kept by PC_NetLeave: str is this frame's, not the one that left
                    OpenInfo1(str);
                    proccess = 10;
                }
                break;
            case 40: // another player: out of the party, and a line saying so
                if (!menuStatus) {
                    ml->x = 9;
                    PC_NetRemove(ml->page - 100, str);
                    OpenInfo1(str);
                    proccess = 10;
                }
                break;
            case 20:

                if (!menuStatus) {
                    ml->x = 9;
                    id = ccPartyManager.GetMemberID(ml->page);
                    if (!saveData->GetTalkNum(id)) {
                        OpenEvMsg(spcMsgPartyOut10[id], ccGetCharParam(id)->base.name, -30, id * 3 + 2);
                    }
                    else {
                        OpenEvMsg(spcMsgPartyOut11[id], ccGetCharParam(id)->base.name, -30, id * 3 + 2);
                    }
                    proccess++;
                }
                break;
            case 21:
                if (ccMsg->Check()) {
                    ccPartyManager.DelMember(ml->page);
                    CloseMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::PartyDisbandMenu()
        {
            ccMenuList* ml;
            int i;
            ccChar* cmnd;
            ccCharBaseParam* b;

            ml = &menuList[menu];
            char nstr[96];

            if (proccess == 0 && PC_NetLeaveQuestion(nstr)) { // in another player's party: leave it
                proccess = 50;
            }
            switch (proccess) {
            case 0:
                ml->disp = 4;
                if (ccPartyManager.num < 2 && !PC_NetInParty()) { // a party with other players counts
                    OpenInfo2(ccKanjiStrSeparate(partyMenuWarn[1], 0), ccKanjiStrSeparate(partyMenuWarn[1], 1));
                    proccess = 10;
                }
                else {
                    panelStatus = 1;
                    ml->disp = 11;
                    OpenInfo1(ccKanjiStrSeparate(partyOutMenuInfo[1], 0));
                    SetKanji(menuKanji, dialogDefault);
                    ml->select = 0;
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 1:

                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 1) {
                        panelStatus = 3;
                        BackMenu();
                    }
                    else {
                        menuStatus = 3;
                        panelStatus = 3;
                        menuWindow->InitCursol(1);
                        menuWindowPr->InitCursol(1);
                        proccess = 20;
                        if (PC_NetInParty()) { // the leader: the other players' party goes too
                            PC_NetLeave(nstr);
                            if (ccPartyManager.num - PC_NetMemberCount() < 2) { // no cast member to say goodbye: just the line
                                proccess = 52;
                            }
                        }
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    panelStatus = 3;
                    BackMenu();
                }
                break;
            case 10:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 50: // port/game/net_party.cpp: "Leave ...'s party?", as the game's own yes or no
                panelStatus = 1;
                menuStatus = 1; // as the game's yes or no (PartyInMenu): two rows, six wide
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);
                PC_NetLeaveQuestion(nstr);
                ccMsg->OpenInfo(nstr, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                waitCount = 0;
                proccess++;
                break;
            case 51:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel || (i == saveData->assignPADok && ml->select == 1)) {
                    ccMsg->Close();
                    panelStatus = 3;
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuStatus = 3;
                    panelStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    PC_NetLeave(nstr);
                    proccess = 52;
                }
                break;
            case 52: // the outcome, once the question has gone
                if (!menuStatus) {
                    ml->x = 9;
                    ml->disp = 4;
                    PC_InviteOutcome(nstr); // kept by PC_NetLeave: nstr is this frame's, not the one that left
                    OpenInfo1(nstr);
                    proccess = 10;
                }
                break;
            case 20:

                if (menuStatus == 0) {
                    ml->x = 9;
                    ml->index = 1;
                    proccess++;
                }
                break;
            case 21:
                if (ml->index > 2) {
                    CloseMenu();
                }
                else {
                    cmnd = ccPartyManager.GetMemberChar(ml->index);
                    if (cmnd && PC_NetMemberSlot(ml->index)) { // another player: leaves with the party (port/game/net_members.cpp)
                        cmnd = 0;
                    }
                    if (cmnd) {
                        b = cmnd->GetBaseParam();
                        if (!saveData->GetTalkNum(b->id)) {
                            OpenEvMsg(spcMsgPartyOut10[b->id], b->name, -30, b->id * 3 + 2);
                        }
                        else {
                            OpenEvMsg(spcMsgPartyOut11[b->id], b->name, -30, b->id * 3 + 2);
                        }
                        proccess++;
                    }
                    else {
                        ml->index++;
                    }
                }
                break;
            case 22:
                if (ccMsg->Check()) {
                    ccPartyManager.DelMember(ml->index);
                    ml->index++;
                    proccess--;
                }
                break;
            }
        }

        // Return to town; refused in battle
        void ccMenuCtrl::GateoutMenu()
        {
            ccMenuList* ml;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                if (game->inBattle) {
                    ml->disp = 4;
                    OpenInfo1(inBattleMenuWarn);
                    proccess = 10;
                }
                else {
                    ml->disp = 11;
                    OpenInfo1(gateoutMenuInfo);
                    SetKanji(menuKanji, dialogDefault);
                    ml->select = 1;
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 1:

                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 1) {
                        BackMenu();
                    }
                    else {
                        menuStatus = 3;
                        fade = menuFade->EntryFade(20, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                        menuWindow->InitCursol(1);
                        menuWindowPr->InitCursol(1);
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 2:
                if (!menuFade->CheckFade(fade)) {
                    CloseMenu();
                    i = game->town;
                    if (i < 0) {
                        i = 0;
                    }

                    ccSpcManager.DeleteNoPartyMember();
                    PC_PartyGateTown(i); // port/game/net_presence.cpp: a party follows
                    game->ChangeArea(0, i);
                }
                break;
            case 10:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::LogoutMenu()
        {
            ccMenuList* ml = &menuList[menu];
            int i;
            switch (proccess) {
            case 0:
                ml->disp = 11;
                OpenInfo1(logoutMenuInfo);
                SetKanji(menuKanji, dialogDefault);
                ml->select = 1;
                waitCount = 0;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 1) {
                        BackMenu();
                    }
                    else {
                        menuStatus = 3;
                        fade = menuFade->EntryFade(20, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                        menuWindow->InitCursol(1);
                        menuWindowPr->InitCursol(1);
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            case 2:
                if (!menuFade->CheckFade(fade)) {
                    CloseMenu();
                    game->ChangeRequest(4, 7);
                }
                break;
            }
        }

        // Camera control type; the diagram loads on its own thread
        void ccMenuCtrl::ControllerMenu()
        {
            ccMenuList* ml;
            const char* str;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                exceptionDisp = 0;
                menuStatus = 3;
                SetKanji(menuKanji, ctrlMenuStr);
                ml->select = saveData->camType;
                ml->index = ml->select;
                proccess++;
                break;
            case 1:

                tscb = ccStartThread(ccThControllerMenu, 0x22, 0x800);
                tscb->SetParam(0, 1);
                for (;;) {
                    if (!tscb->param[0]) {
                        ccDeleteThread(tscb);
                        break;
                    }
                    Disp();
                    ccBreathThread(1);
                }

                menuMask->SetTex("xcontrol", "TEX_xcontrol", 1);

                menuStatus = 1;
                exceptionDisp = 1;

                str = ctrlMenuHelp[ml->index];
                ChangeInfo2(ccKanjiStrSeparate(str, 0), ccKanjiStrSeparate(str, 1));
                ccMsg->SetDispPos(39.0f, 444.0f);

                proccess++;
                break;
            case 2:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuStatus = 3;
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    const char* str;
                    ml->index = ml->select;
                    SetCamType(saveData, ml->select);
                    setCameraCtrlType(ml->select);

                    str = ctrlMenuHelp[ml->index];
                    ChangeInfo2(ccKanjiStrSeparate(str, 0), ccKanjiStrSeparate(str, 1));
                    ccMsg->SetDispPos(39.0f, 444.0f);
                }
                break;
            case 3:
                if (!menuStatus) {
                    exceptionDisp = 0;
                    Disp();
                    ccBreathThread(1);
                    Disp();
                    ccBreathThread(1);
                    ccFileListDeleteOne(&flContMenu);
                    BackMenu();
                }
                break;
            }
        }

        static void ccThControllerMenu(ccTscb * tscb)
        {
            tscb->mask |= 2;
            tscb->name = "CONTROLLER LOAD";

            ccLoadFLAddOne(&flContMenu);
            tscb->param[0] = 0;
            for (;;) {
                tscb->Breath(1);
            }
        }

        void ccMenuCtrl::ControllerMenuDisp()
        {
            ccMenuList* ml = &menuList[menu];
            int sn;
            float x;
            float y;
            int i;
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            x = 39.0f;
            y = 56.0f;
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(ml->x, ml->y, TitleOf(ml));

            menuKanji->SetClm(16, 0, 0, 1);
            y += 16.0f;
            for (i = 0; i < ml->y; i++) {
                if (ml->select == i) {
                    sn = ml->select;
                    menuWindow->DispSelectCursol(x, y + i * 20, ml->x, sn, alpha, 3);
                } // ml->index is the current layout
                if (ml->index == i) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(14.0f + x, y + i * 20);
                menuKanji->MakePacket(i, 1);
            }

            x = 88.0f;
            y = 168.0f;
            menuMask->SetColor(7);
            menuMask->SetAlpha(alpha);
            menuMask->SetTexPos(0, 0, 1);
            menuMask->SetTexelSize(256, 128);
            menuMask->SetDrawSize(256.0f, 128.0f);
            menuMask->SetPos(x, y);
            menuMask->MakePacket(0, 1);

            x = 320.0f;
            y = 128.0f;

            menuWindow->SetColor(0);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetType(1);
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(9, 4, 0);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            settingKanji[0]->Extract(ctrlMenuStrBtn);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(alpha);

            menuWindow->SetType(2);

            x += 6.0f;
            y += 16.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x11, 1);
            settingKanji[0]->SetPos(16.0f + x, y);
            settingKanji[0]->MakePacket(0, 1);

            y += 20.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x12, 1);
            settingKanji[0]->SetPos(16.0f + x, y);
            settingKanji[0]->MakePacket(1, 1);

            y += 20.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x10, 1);
            settingKanji[0]->SetPos(16.0f + x, y);
            settingKanji[0]->MakePacket(3, 1);

            y += 20.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x13, 1);
            settingKanji[0]->SetPos(16.0f + x, y);
            settingKanji[0]->MakePacket(2, 1);

            x = 179.0f;
            y = 300.0f;

            menuWindow->SetColor(0);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetType(1);
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(10, 2, 0);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetType(2);
            x += 8.0f;
            y += 13.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(8, 1);
            settingKanji[0]->SetPos(22.0f + x, y - 6.0f);
            settingKanji[0]->MakePacket(4, 1);

            menuWindow->SetTexPos(0x70, 0xEC, 1);
            menuWindow->SetTexelSize(39, 12);
            menuWindow->SetDrawSize(39.0f, 12.0f);
            menuWindow->SetPos(6.0f + x, 10.0f + y);
            menuWindow->MakePacket(0, 1);

            menuWindow->SetType(2);
            y += 27.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(9, 1);
            settingKanji[0]->SetPos(22.0f + x, y - 6.0f);
            settingKanji[0]->MakePacket(5, 1);

            menuWindow->SetTexPos(0x40, 0xEC, 1);
            menuWindow->SetTexelSize(48, 12);
            menuWindow->SetDrawSize(48.0f, 12.0f);
            menuWindow->SetPos(6.0f + x, 10.0f + y);
            menuWindow->MakePacket(0, 1);

            x = 39.0f;
            y = 300.0f;

            menuWindow->SetColor(0);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetType(1);
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(8, 2, 0);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            settingKanji[1]->Extract(ctrlMenuStrMov);
            settingKanji[1]->SetClm(16, 0, 0, 1);
            settingKanji[1]->SetColor(7);
            settingKanji[1]->SetAlpha(alpha);

            menuWindow->SetType(3);

            x += 8.0f;
            y += 16.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0, 1);

            x += 24.0f;
            settingKanji[1]->SetPos(x, y);
            settingKanji[1]->MakePacket(0, 1);

            y += 20.0f;
            settingKanji[1]->SetPos(x, y);
            settingKanji[1]->MakePacket(1, 1);

            settingKanji[2]->Extract(ctrlMenuStrCam);
            settingKanji[2]->SetClm(16, 0, 0, 1);
            settingKanji[2]->SetColor(7);
            settingKanji[2]->SetAlpha(alpha);

            x = 347.0f;
            y = 300.0f;

            menuWindow->SetType(1);
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(7, 2, 0);

            menuWindow->SetType(3);

            x += 12.0f;
            y += 16.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(1, 1);

            x += 24.0f;
            switch (GetCamType(saveData)) {
            case 0:
            case 1:
                settingKanji[2]->SetPos(x, y);
                settingKanji[2]->MakePacket(0, 1);
                y += 20.0f;
                settingKanji[2]->SetPos(x, y);
                settingKanji[2]->MakePacket(1, 1);
                break;
            case 2:
            case 3:
                y += 10.0f;
                settingKanji[2]->SetPos(x, y);
                settingKanji[2]->MakePacket(2, 1);
                break;
            }

            x = 165.0f;
            y = 56.0f;

            menuWindow->SetType(1);
            menuWindow->SetPos(x, y);
            menuWindow->DispSquare(20, 2, 0);

            menuWindow->SetType(2);

            x += 14.0f;
            y += 16.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x20, 1);
            menuWindow->MakePacket(0x21, 1);
            settingKanji[2]->SetPos(32.0f + x, y);
            switch (saveData->camType) {
            case 0:
            case 1:
                settingKanji[2]->MakePacket(2, 1);
                break;
            case 2:
            case 3:
                settingKanji[2]->MakePacket(4, 1);
                break;
            }

            y += 20.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x22, 1);
            menuWindow->MakePacket(0x23, 1);
            settingKanji[2]->SetPos(32.0f + x, y);
            switch (saveData->camType) {
            case 0:
            case 1:
                settingKanji[2]->MakePacket(3, 1);
                break;
            case 2:
            case 3:
                settingKanji[2]->MakePacket(3, 1);
                break;
            }

            x = 323.0f;
            y = 56.0f;

            y += 16.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x24, 1);
            menuWindow->MakePacket(0x25, 1);
            switch (saveData->camType) {
            case 0:
            case 1:
                settingKanji[2]->SetPos(52.0f + x, y);
                settingKanji[2]->MakePacket(2, 1);
                break;
            case 2:
            case 3:
                settingKanji[2]->SetPos(32.0f + x, y);
                settingKanji[2]->MakePacket(0, 1);
                break;
            }

            y += 20.0f;
            menuWindow->SetPos(x, y);
            menuWindow->MakePacket(0x26, 1);
            menuWindow->MakePacket(0x27, 1);
            settingKanji[2]->SetPos(32.0f + x, y);
            switch (saveData->camType) {
            case 0:
            case 1:
                settingKanji[2]->MakePacket(4, 1);
                break;
            case 2:
            case 3:
                settingKanji[2]->MakePacket(1, 1);
                break;
            }

            // Arrows mark the camera type's buttons; ctrl 0x40/0x20 flip them

            menuWindow->SetType(1);
            switch (saveData->camType) {
            case 0:
                x = 165.0f;
                y = 60.0f;
                menuWindow->OnCtrl(0x20);
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->SetPos(165.0f, 76.0f);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->OffCtrl(0x20);

                x = 355.0f;
                y = 60.0f;
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->SetPos(355.0f, 76.0f);
                menuWindow->MakePacket(0x20, 1);
                break;
            case 1:
                x = 165.0f;
                y = 56.0f;
                menuWindow->OnCtrl(0x40);
                menuWindow->OnCtrl(0x20);
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->SetPos(165.0f, 72.0f);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->OffCtrl(0x20);

                x = 355.0f;
                y = 56.0f;
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->SetPos(355.0f, 72.0f);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->OffCtrl(0x40);
                break;
            case 2:
                x = 345.0f;
                y = 290.0f;
                menuWindow->OnCtrl(0x20);
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->SetPos(345.0f, 306.0f);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->OffCtrl(0x20);

                x = 375.0f;
                y = 290.0f;
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->SetPos(375.0f, 306.0f);
                menuWindow->MakePacket(0x20, 1);
                break;
            case 3:
                x = 345.0f;
                y = 286.0f;
                menuWindow->OnCtrl(0x40);
                menuWindow->OnCtrl(0x20);
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->SetPos(345.0f, 302.0f);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->OffCtrl(0x20);

                x = 375.0f;
                y = 286.0f;
                menuWindow->SetPos(x, y);
                menuWindow->MakePacket(0x20, 1);
                menuWindow->SetPos(375.0f, 302.0f);
                menuWindow->MakePacket(0xE, 1);
                menuWindow->OffCtrl(0x40);
                break;
            }
        }

        void ccMenuCtrl::VibrationMenu()
        {
            ccMenuList* ml;
            const char* str;
            int i;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                SetKanji(menuKanji, dialogOnOff);
                ml->select = saveData->vibration ? 0 : 1;
                ml->x = 6;
                ml->y = 2;
                if (saveData->vibration) {
                    str = ccKanjiStrSeparate(vibrationMenuInfo[0], 0);
                }
                else {
                    str = ccKanjiStrSeparate(vibrationMenuInfo[1], 0);
                }

                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                exceptionDisp = 1;
                proccess++;
                [[fallthrough]];
            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select == 0) {
                        ccPad::actuaterSw = saveData->vibration = 1;
                        ccSys->pad[0].SetActuater(1, 160, 200);
                        str = ccKanjiStrSeparate(vibrationMenuInfo[0], 0);
                    }
                    else {
                        ccPad::actuaterSw = saveData->vibration = 0;
                        str = ccKanjiStrSeparate(vibrationMenuInfo[1], 0);
                    }

                    ccMsg->ChangeInfo(str, 0, 0, 0, -1, -1);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                }
                break;
            }
        }

        void ccMenuCtrl::VibrationMenuDisp()
        {
            ccMenuList* ml;
            int n0;
            int n1;
            int n2;
            int i;
            ml = &menuList[menu];
            n0 = 214;
            n1 = 264;
            n2 = ml->x;

            menuWindow->SetPos(200.0f, 248.0f);
            menuWindow->DispSquare(ml->x, ml->y, 0);

            menuKanji->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                if (ml->select == i) {
                    menuWindow->DispSelectCursol(200.0f, i * 20 + n1, n2, ml->select, alpha, 3);
                } // Colour 6 marks the current setting
                if (i == 0) {
                    if (saveData->vibration) {
                        menuKanji->SetColor(6);
                    }
                    else {
                        menuKanji->SetColor(7);
                    }
                }
                else if (!saveData->vibration) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(n0, i * 20 + n1);
                menuKanji->MakePacket(i, 1);
            }
        }

        // sx/sy hold the screen offset biased by (48, 16)
        void ccMenuCtrl::ScreenMenu()
        {
            ccMenuList* ml;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                bgStatus = 1;
                ml->sx = saveData->screenX + 48;
                ml->sy = saveData->screenY + 16;
                exceptionDisp = 1;
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_IsFixedTick()) {
                    waitCount++;
                    waitCount %= 30;
                }

                SelectXY(0, 96, 0, 32, 3, 3, 1);
                ccSys->SetDisplayOffset(ml->sx - 48, ml->sy - 16);
                SaveScreenOffset(saveData, ml->sx - 48, ml->sy - 16);

                i = CancelPush();
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::ScreenMenuDisp()
        {
            ccMenuList* ml = &menuList[menu];
            int a;
            float x;
            float y;
            menuWindow->SetType(1);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(200.0f, 188.0f);
            menuWindow->DispSquare(6, 2, 0);
            font->SetColor(7);
            font->SetType(1);
            font->ctrl |= 0x10;
            font->SetAlpha(alpha);
            font->SetPos(216.0f, 204.0f);
            font->MakePacketStr((char*)"X :", 0);
            font->MakeSignedNum(3, ml->sx / 3 - 16);
            font->SetPos(216.0f, 224.0f);
            font->MakePacketStr((char*)"Y :", 0);
            font->MakeSignedNum(3, ml->sy - 16);

            menuWindowA->SetColor(10);
            a = waitCount;
            if (a > 15) {
                a = 30 - a;
            }
            a = a * 128 / 15;
            a += 16;
            if (alpha < a) {
                a = alpha;
            }
            menuWindowA->SetAlpha(a);
            menuWindowA->SetTexPos(0x54, 0x81, 1);
            menuWindowA->SetTexelSize(1, 1);
            menuWindowA->SetCenter(0.0f, 0.0f);

            menuWindowA->SetDrawSize(10.0f, 80.0f);
            menuWindowA->SetPos(0.0f, 0.0f);
            menuWindowA->MakePacket(0, 1);

            menuWindowA->SetDrawSize(70.0f, 10.0f);
            menuWindowA->SetPos(10.0f, 0.0f);
            menuWindowA->MakePacket(0, 1);
            x = 0.0f;

            y = 368.0f;
            menuWindowA->SetDrawSize(10.0f, 80.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            menuWindowA->SetDrawSize(70.0f, 10.0f);
            menuWindowA->SetPos(10.0f, 438.0f);
            menuWindowA->MakePacket(0, 1);

            x = 502.0f;
            y = 0.0f;
            menuWindowA->SetDrawSize(10.0f, 80.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            menuWindowA->SetDrawSize(70.0f, 10.0f);
            menuWindowA->SetPos(432.0f, 0.0f);
            menuWindowA->MakePacket(0, 1);

            x = 502.0f;
            y = 368.0f;
            menuWindowA->SetDrawSize(10.0f, 80.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            menuWindowA->SetDrawSize(70.0f, 10.0f);
            menuWindowA->SetPos(432.0f, 438.0f);
            menuWindowA->MakePacket(0, 1);

            x = 251.0f;
            y = 112.0f;
            menuWindowA->SetDrawSize(10.0f, 48.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            x = 251.0f;
            y = 288.0f;
            menuWindowA->SetDrawSize(10.0f, 48.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            x = 128.0f;
            y = 219.0f;
            menuWindowA->SetDrawSize(48.0f, 10.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);

            x = 336.0f;
            y = 219.0f;
            menuWindowA->SetDrawSize(48.0f, 10.0f);
            menuWindowA->SetPos(x, y);
            menuWindowA->MakePacket(0, 1);
        }

        // Volumes: 0..32 in temp[], 0..256 saved; temp[3] is output 0..1
        void ccMenuCtrl::SoundMenu()
        {
            ccMenuList* ml = &menuList[menu];
            int sel;
            int m;
            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                ml->y = 4;
                temp[0] = saveData->mainVol * 32 / 256;
                temp[1] = saveData->bgmVol * 32 / 256;
                temp[2] = saveData->seVol * 32 / 256;
                temp[3] = saveData->output;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);
                sel = 0;
                if (ccSys->pad[0].repeat & 0x8000) {
                    if (temp[ml->select] > 0) {
                        temp[ml->select]--;
                        if (temp[ml->select] < 0) {
                            temp[ml->select] = 0;
                        }
                        ccSeOn(17);
                        sel++;
                    }
                    else {
                        temp[ml->select] = 0;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    m = 0;
                    switch (ml->select) {
                    case 0:
                        m = 32;
                        break;
                    case 1:
                        m = 32;
                        break;
                    case 2:
                        m = 32;
                        break;
                    case 3:
                        m = 1;
                        break;
                    }
                    if (temp[ml->select] < m) {
                        temp[ml->select]++;
                        ccSeOn(17);
                        sel++;
                    }
                    else {
                        temp[ml->select] = m;
                    }
                }

                int i = CancelPush();
                if (i == saveData->assignPADcancel) {
                    BackMenu();
                }

                if (sel) {
                    saveData->mainVol = temp[0] * 256 / 32;
                    saveData->bgmVol = temp[1] * 256 / 32;
                    saveData->seVol = temp[2] * 256 / 32;
                    saveData->output = temp[3];
                    saveData->SetSoundEnv();
                }
                break;
            }
        }

        void ccMenuCtrl::SoundMenuDisp()
        {
            ccMenuList* ml;
            float n0;
            float n1;
            ml = &menuList[menu];

            menuWindow->SetType(1);
            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            n0 = 152.0f;
            n1 = 96.0f;

            menuWindow->SetPos(n0, n1);
            menuWindow->DispSquare(12, 10, TitleOf(ml));
            n0 += 14.0f;

            menuKanji->Extract(soundMenuStr);
            menuKanji->SetClm(16, 0, 0, 1);
            menuKanji->SetColor(7);
            menuKanji->SetAlpha(alpha);

            n1 += 20.0f;
            menuWindow->SetPos(12.0f + n0, 16.0f + n1);
            menuWindow->DispSlideBar(8, temp[0], 32);

            menuKanji->SetPos(n0, n1);
            if (ml->select == 0) {
                menuWindow->DispSelectCursol(n0 - 14.0f, n1, 12, ml->select, alpha, 3);
            }
            menuKanji->MakePacket(0, 1);

            n1 += 50.0f;
            menuWindow->SetPos(12.0f + n0, 16.0f + n1);
            menuWindow->DispSlideBar(8, temp[1], 32);

            menuKanji->SetPos(n0, n1);
            if (ml->select == 1) {
                menuWindow->DispSelectCursol(n0 - 14.0f, n1, 12, ml->select, alpha, 3);
            }
            menuKanji->MakePacket(1, 1);

            n1 += 50.0f;
            menuWindow->SetPos(12.0f + n0, 16.0f + n1);
            menuWindow->DispSlideBar(8, temp[2], 32);

            menuKanji->SetPos(n0, n1);
            if (ml->select == 2) {
                menuWindow->DispSelectCursol(n0 - 14.0f, n1, 12, ml->select, alpha, 3);
            }
            menuKanji->MakePacket(2, 1);

            n1 += 48.0f;
            menuKanji->SetPos(n0, n1);

            menuKanji->SetColor(7);

            menuKanji->SetAlpha(alpha);
            menuKanji->MakePacket(3, 1);

            if (saveData->output == 0) {
                menuKanji->SetColor(6);
                if (ml->select == 3) {
                    menuWindow->DispSelectCursol(12.0f + n0 - 14.0f, 16.0f + n1, 4, ml->select + saveData->output, alpha, 3);
                }
            }
            else {
                menuKanji->SetColor(7);
            }
            menuKanji->SetAlpha(alpha);
            menuKanji->SetPos(12.0f + n0, 16.0f + n1);
            menuKanji->MakePacket(4, 1);
            if (saveData->output == 1) {
                menuKanji->SetColor(6);
                if (ml->select == 3) {
                    menuWindow->DispSelectCursol(72.0f + (12.0f + n0) - 14.0f, 16.0f + n1, 4, ml->select + saveData->output, alpha, 3);
                }
            }
            else {
                menuKanji->SetColor(7);
            }
            menuKanji->SetAlpha(alpha);
            menuKanji->SetPos(72.0f + (12.0f + n0), 16.0f + n1);
            menuKanji->MakePacket(5, 1);
        }

        // Returns to the title after two confirmations
        void ccMenuCtrl::ResetMenu()
        {
            ccMenuList* ml = &menuList[menu];

            int i;
            switch (proccess) {
            case 0:
                bgStatus = 1;
                SetKanji(menuKanji, dialogDefault);
                ml->select = 1;
                waitCount = 0;
                OpenInfo1(resetMenuInfo[0]);
                proccess++;
                break;

            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 1) {
                        BackMenu();
                    }
                    else {
                        menuStatus = 3;
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;

            case 2:
                if (menuStatus == 0) {
                    menuStatus = 1;
                    OpenInfo2(ccKanjiStrSeparate(resetMenuInfo[1], 0), ccKanjiStrSeparate(resetMenuInfo[1], 1));
                    ml->select = 1;
                    waitCount = 0;
                    proccess++;
                }
                break;

            case 3:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 1) {
                        BackMenu();
                    }
                    else {
                        game->ChangeRequest(1, 7);
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::DataDrainDemoMenu()
        {
            ccMenuList* ml;
            ml = &menuList[menu];

            switch (proccess) {
            case 0: {
                int r;
                SetKanji(menuKanji, dialogOnOff);
                ml->select = saveData->drainDemo ? 0 : 1;
                ml->x = 6;
                ml->y = 2;

                r = 0;
                if (!saveData->drainDemo) {
                    r = 1;
                }
                OpenInfo1(ccKanjiStrSeparate(datadrainDemoMenuInfo[r], 0));

                exceptionDisp = 1;
                proccess++;
            }
                [[fallthrough]];
            case 1: {
                int i;
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    int r;

                    if (ml->select == 0) {
                        saveData->drainDemo = 1;
                        r = 0;
                    }
                    else {
                        saveData->drainDemo = 0;
                        r = 1;
                    }
                    ChangeInfo2(ccKanjiStrSeparate(datadrainDemoMenuInfo[r], 0), 0);

                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                }
                break;
            }
            }
        }

        void ccMenuCtrl::DataDrainDemoMenuDisp()
        {
            ccMenuList* ml;
            int n0;
            int n1;
            int n2;
            int i;
            ml = &menuList[menu];
            n0 = 214;
            n1 = 264;
            n2 = ml->x;

            menuWindow->SetPos(200.0f, 248.0f);
            menuWindow->DispSquare(ml->x, ml->y, 0);

            menuKanji->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                if (ml->select == i) {
                    menuWindow->DispSelectCursol(200.0f, i * 20 + n1, n2, ml->select, alpha, 3);
                } // Colour 6 marks the current setting
                if (i == 0) {
                    if (saveData->drainDemo) {
                        menuKanji->SetColor(6);
                    }
                    else {
                        menuKanji->SetColor(7);
                    }
                }
                else if (!saveData->drainDemo) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(n0, i * 20 + n1);
                menuKanji->MakePacket(i, 1);
            }
        }

        void ccMenuCtrl::VoiceMenu()
        {
            ccMenuList* ml = &menuList[menu];
            const char* str;
            int i;
            switch (proccess) {
            case 0:
                SetKanji(menuKanji, dialogVoice);
                ml->select = saveData->voice == 1 ? 0 : 1;
                ml->x = 6;
                ml->y = 2;
                if (saveData->voice == 1) {
                    str = ccKanjiStrSeparate(voiceMenuInfo[0], 0);
                }
                else {
                    str = ccKanjiStrSeparate(voiceMenuInfo[1], 0);
                }
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                exceptionDisp = 1;
                proccess++;
                [[fallthrough]];

            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select == 0) {
                        saveData->voice = 1;
                        str = ccKanjiStrSeparate(voiceMenuInfo[0], 0);
                    }
                    else {
                        saveData->voice = 0;
                        str = ccKanjiStrSeparate(voiceMenuInfo[1], 0);
                    }
                    ccMsg->ChangeInfo(str, 0, 0, 0, -1, -1);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                }
                break;
            }
        }

        void ccMenuCtrl::VoiceMenuDisp()
        {
            ccMenuList* ml;
            int n0;
            int n1;
            int n2;
            int i;
            ml = &menuList[menu];
            n0 = 214;
            n1 = 264;
            n2 = ml->x;

            menuWindow->SetPos(200.0f, 248.0f);
            menuWindow->DispSquare(ml->x, ml->y, 0);

            menuKanji->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                if (ml->select == i) {
                    menuWindow->DispSelectCursol(200.0f, i * 20 + n1, n2, ml->select, alpha, 3);
                } // Colour 6 marks the current setting
                if (i == 0) {
                    if (saveData->voice == 1) {
                        menuKanji->SetColor(6);
                    }
                    else {
                        menuKanji->SetColor(7);
                    }
                }
                else if (!saveData->voice) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(n0, i * 20 + n1);
                menuKanji->MakePacket(i, 1);
            }
        }

        void ccMenuCtrl::StrwinMenu()
        {
            ccMenuList* ml = &menuList[menu];
            const char* str;
            int i;
            switch (proccess) {
            case 0:
                SetKanji(menuKanji, dialogOnOff);
                ml->select = saveData->strWinMode ? 0 : 1;
                ml->x = 6;
                ml->y = 2;
                if (saveData->strWinMode) {
                    str = ccKanjiStrSeparate(strwinMenuInfo[0], 0);
                }
                else {
                    str = ccKanjiStrSeparate(strwinMenuInfo[1], 0);
                }
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                exceptionDisp = 1;
                proccess++;
                [[fallthrough]];

            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select == 0) {
                        saveData->strWinMode = 1;
                        str = ccKanjiStrSeparate(strwinMenuInfo[0], 0);
                    }
                    else {
                        saveData->strWinMode = 0;
                        str = ccKanjiStrSeparate(strwinMenuInfo[1], 0);
                    }
                    ccMsg->ChangeInfo(str, 0, 0, 0, -1, -1);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                }
                break;
            }
        }

        void ccMenuCtrl::StrwinMenuDisp()
        {
            ccMenuList* ml;
            int n0;
            int n1;
            int n2;
            int i;
            ml = &menuList[menu];
            n0 = 214;
            n1 = 264;
            n2 = ml->x;

            menuWindow->SetPos(200.0f, 248.0f);
            menuWindow->DispSquare(ml->x, ml->y, 0);

            menuKanji->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                if (ml->select == i) {
                    menuWindow->DispSelectCursol(200.0f, i * 20 + n1, n2, ml->select, alpha, 3);
                } // Colour 6 marks the current setting
                if (i == 0) {
                    if (saveData->strWinMode) {
                        menuKanji->SetColor(6);
                    }
                    else {
                        menuKanji->SetColor(7);
                    }
                }
                else if (!saveData->strWinMode) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(n0, i * 20 + n1);
                menuKanji->MakePacket(i, 1);
            }
        }

        // Player-character talk; the first opens their trade record
        void ccMenuCtrl::SpcMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;
                        msg = msgp[saveData->GetTalkNum(base->id)];
                        OpenEvMsg(msg, CharBaseName(cmndTarget), -31, base->id * 2);
                    }
                    ml->select = 0;

                    if (saveData->CheckTradeCount(CharBaseType(cmndTarget), CharBaseIdNoCSE(cmndTarget)) < 0) {
                        saveData->AddTradeCount(CharBaseType(cmndTarget), CharBaseIdNoCSE(cmndTarget));
                    }
                }

                talkNum = 1;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!ccCheckTarget(cmndTarget)) {
                    CloseMenu();
                    ccMsg->Close();
                    break;
                }
                if (game->inBattle) {
                    cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    CloseMenu();
                    ccMsg->Close();
                    break;
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccEvVoiceStop();
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    ccEvVoiceStop();

                    if (ml->select) {
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        // Town PCs: IDs 66..79 trade; 30..65, 120, 121 and 180..183 only chat
        void ccMenuCtrl::PcMenu()
        {
            ccMenuList* ml;
            int tf;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                tf = 0;
                base = cmndTarget->GetBaseParam();
                if (firstTime) {
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msg = (ccEvMsgData*)base->msg;

                        if (base->id >= 66 && base->id < 80) {
                            msgp = (ccEvMsgData**)msg;
                            msg = msgp[0];
                            tf = 1;
                            talkTradeFlag = 0;
                        }
                        else if ((base->id >= 30 && base->id <= 65) || base->id == 181 || base->id == 180 || base->id == 182 || base->id == 183 || base->id == 121
                                 || base->id == 120) {
                            talkNum = rand() % 3;
                            talkLoopCnt = 0;
                            msgp = (ccEvMsgData**)msg;
                            msg = msgp[0];
                            ml->y = 2;
                        }
                        else {
                            talkNum = 1;
                            ml->y = 1;
                        }
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    ml->select = 0;

                    if (CheckTradeCount(CharBaseType(cmndTarget), CharBaseIdNoCSE(cmndTarget)) < 0) {
                        AddTradeCount(CharBaseType(cmndTarget), CharBaseIdNoCSE(cmndTarget));
                    }
                }
                i = base->id;
                if (i >= 66 && i < 80) {
                    if (tf) {
                        tf = rand() % 3;
                    }
                    else {
                        tf = talkNum;
                        if (tf < 0) {
                            tf = 0;
                        }
                        if (tf > 2) {
                            tf = 2;
                        }
                    }
                    talkNum = -1;

                    for (i = 0; i < 3; i++) {
                        if (TpcTradeSW(saveData, base->id - 66, tf)) {
                            talkNum = tf;
                            break;
                        }
                        tf++;
                        if (tf > 2) {
                            tf = 0;
                        }
                    }
                    ml->y = 2;
                }
                proccess++;
                break;
            case 1: {
                int i;
                Select(0, 0, 0);

                if (!ccCheckTarget(cmndTarget) || game->inBattle) {
                    CloseMenu();
                    ccMsg->Close();
                    break;
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
            }
        }

        // Closes on talk end, lost target, or battle
        void ccMenuCtrl::NpcMenu()
        {
            ccCharBaseParam* base;
            ccEvMsgData* msg;
            switch (proccess) {
            case 0:
                if (ccCheckTarget(cmndTarget)) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 15, 0, 0, 0);
                        msg = (ccEvMsgData*)base->msg;
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    else {
                        CloseMenu();
                    }
                }
                else {
                    CloseMenu();
                }
                proccess++;
                break;
            case 1:
                if (!ccCheckTarget(cmndTarget) || game->inBattle) {
                    CloseMenu();
                    ccMsg->Close();
                }

                else if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::VenderMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;
                        msg = msgp[game->GetServer()];
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    ml->select = 0;
                }
                talkNum = 1;
                mapStatus = 3;
                SetMerchantCamera();
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }

                        ml->index = TypeOf(cmndTarget);
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        void ccMenuCtrl::RecorderMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;
                        msg = msgp[game->GetServer()];
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    ml->select = 0;
                }
                talkNum = 1;
                mapStatus = 3;
                SetMerchantCamera();
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        void ccMenuCtrl::FairyshopMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;
                        msg = msgp[game->GetServer()];
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    ml->select = 0;
                }
                talkNum = 1;
                mapStatus = 3;
                SetMerchantCamera();
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        // Grunty breeder: trade or one of three lessons
        void ccMenuCtrl::BreederMenu()
        {
            ccMenuList* ml;
            char str[177];
            short* dt;
            ccCharBaseParam* base;
            ccEvMsgData** msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                str[0] = 0;
                dt = ml->data;
                ccKanjiStrcat(str, NextListName(dt), 16);
                // With the Flag Race open the breeder offers its entry and records
                if (pgAdultCnt < 3 || saveData->mailList[324] < 3) {
                    ccKanjiStrcat(str, ccKanjiStrSeparate(breederMenuStr, 0), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(breederMenuStr, 1), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(breederMenuStr, 2), 16);
                    ml->y = 4;
                }
                else {
                    ccKanjiStrcat(str, ccKanjiStrSeparate(breederMenuStr, 3), 16);
                    ccKanjiStrcat(str, ccKanjiStrSeparate(breederMenuStr, 4), 16);
                    ml->y = 3;
                }
                menuKanji->Extract(str);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msg = (ccEvMsgData**)base->msg;
                        OpenTalk(msg[game->server], CharBaseName(cmndTarget));
                    }
                    ml->select = 0;
                }

                if (saveData->GetItemNum(0, 15, 49) <= 0) {
                    talkNum = 1;
                }
                else {
                    talkNum = 3;
                }
                mapStatus = 3;
                SetMerchantCamera();
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select != 0) {
                        if (pgAdultCnt < 3 || saveData->mailList[324] < 3) {
                            menuStatus = 3;
                            proccess++;
                        }
                        else if (ml->select == 1) {
                            ChangeMenu(kMenuGusoRace);
                            ccMsg->Close();
                        }
                        else {
                            ChangeMenu(kMenuGusoRecord);
                            ccMsg->Close();
                        }
                    }
                    else {
                        ChangeMenu();
                        ccMsg->Close();
                    }
                }
                break;
            case 2:
                if (ccCheckTarget(cmndTarget)) {
                    cmndTarget->EntryAffect(plw.pw, 15, 0, 0, 0);
                    if (game->town == 1) {
                        OpenTalk(breedTeachMsgTbl[ml->select - 1], CharBaseName(cmndTarget));
                    }
                    else {
                        OpenTalk(breedTeachMsgTbl2[ml->select - 1], CharBaseName(cmndTarget));
                    }
                }
                else {
                    changeCamera(1);
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                proccess++;
                break;
            case 3:
                if (ccMsg->Check()) {
                    menuStatus = 1;
                    proccess = 0;
                    firstTime = 0;
                }
                break;
            }
        }

        // A full stack loses the item; no free slot offers a swap
        void ccMenuCtrl::GetItemMenu()
        {
            ccMenuList* ml;
            char str[2][51];
            char* imp;
            int num;

            ml = &menuList[menu]; // Unused

            switch (proccess) {
            case 0:
                ml->disp = 4;
                menuStatus = 0;

                imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 0));
                imoq::AppendText(str[0], "#G");
                imoq::AppendText(str[0], ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                imoq::AppendText(str[0], "#W!");

                if ((itemNum >> 16) != 15) {
                    ccMsg->OpenInfo(str[0], 0, 0, 0, -1, -1);
                }
                else {
                    ccMsg->OpenInfo(str[0], ccKanjiStrSeparate(getItemMenuStr, 8), 0, 0, -1, -1);
                }
                ccSeOn(74);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 5) {
                    proccess++;
                }
                break;
            case 2:
                if (ccMsg->Check()) {
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 3:
                if ((itemNum >> 16) == 15) {
                    imp = saveData->GetImpItemList();
                    if (imp[itemNum & 0xFFFF] >= 99) {
                        proccess = 10;
                        break;
                    }
                }
                else {
                    num = saveData->GetItemNum(0, itemNum >> 16, itemNum & 0xFFFF);
                    if (num >= 99) {
                        proccess = 10;
                        break;
                    }
                    if (num <= 0 && saveData->GetItemSlot(0) < 0) {
                        proccess = 20;
                        break;
                    }
                }

                saveData->AddItem(0, itemNum >> 16, itemNum & 0xFFFF, 1);
                PC_UiPickup(itemNum, PC_PickupSource(ml->prev), 0); // (UI mods' on("pickup"))
                ccMsg->Close();
                waitCount = 0;
                proccess++;
                break;
            case 4:
                if (ml->prev == kMenuDataDrainSub) {
                    if (PC_MenuWait(waitCount) > 6) {
                        BackMenu();
                    }
                }
                else {
                    CloseMenu();
                    if (ml->prev == kMenuItemBoxT) {
                        panelStatus = 3;
                    }
                    if (ml->prev == -1) {
                        panelStatus = 3;
                    }
                    if (forbid) {
                        panelStatus = 3;
                    }
                }
                break;
            case 10:

                imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 1));
                imoq::AppendText(str[0], "#G");
                imoq::AppendText(str[0], ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                imoq::AppendText(str[0], "#W.");

                ccMsg->ChangeInfo(str[0], 0, 0, 0, -1, -1);
                waitCount = 0;
                menuWindow->InitCursol(0);
                menuWindowPr->InitCursol(0);
                proccess++;
                break;
            case 11:
                if (PC_MenuWait(waitCount) > 5) {
                    proccess++;
                }
                break;
            case 12:
                if (ccMsg->Check()) {
                    imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 4));
                    imoq::AppendText(str[0], "#G");
                    imoq::AppendText(str[0], ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                    imoq::AppendText(str[0], "#W.");

                    ccMsg->ChangeInfo(str[0], 0, 0, 0, -1, -1);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 13:
                if (PC_MenuWait(waitCount) > 5) {
                    proccess++;
                }
                break;
            case 14:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 15:
                if (ml->prev == kMenuDataDrainSub) {
                    if (PC_MenuWait(waitCount) > 6) {
                        BackMenu();
                    }
                }
                else {
                    CloseMenu();
                    if (ml->prev == -1) {
                        panelStatus = 3;
                    }
                    if (forbid) {
                        panelStatus = 3;
                    }
                }
                break;
            case 20:

                menuStatus = 1;
                ml->disp = 11;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);

                ChangeInfo2(ccKanjiStrSeparate(getItemMenuStr, 2), ccKanjiStrSeparate(getItemMenuStr, 3));
                menuWindow->InitCursol(0);
                menuWindowPr->InitCursol(0);
                proccess++;
                break;
            case 21:

                Select(0, 0, 0);

                if (OkPush()) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    if (ml->select == 1) {
                        proccess++;
                    }
                    else {
                        ccMsg->Close();
                        trapNum = itemNum;
                        ChangeMenu(kMenuReplaceItem);
                    }
                }
                break;
            case 22:

                imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 4));
                imoq::AppendText(str[0], "#G");
                imoq::AppendText(str[0], ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                imoq::AppendText(str[0], "#W.");

                ccMsg->ChangeInfo(str[0], 0, 0, 0, -1, -1);
                waitCount = 0;
                proccess++;
                break;
            case 23:
                if (PC_MenuWait(waitCount) > 5) {
                    proccess++;
                }
                break;
            case 24:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 25:
                if (ml->prev == kMenuDataDrainSub) {
                    if (PC_MenuWait(waitCount) > 6) {
                        BackMenu();
                    }
                }
                else {
                    CloseMenu();
                    if (ml->prev == -1) {
                        panelStatus = 3;
                    }
                    if (forbid) {
                        panelStatus = 3;
                    }
                }
                break;
            }
        }

        // item < 0 rolls from the table that type selects
        int ccMenuCtrl::AreaItem(int in, int ltype)
        {
            int ofs;
            int* il;
            EVENTAREA_INFO* info;
            WORDPARAM* wp;
            ofs = 0;

            if (in < 0) {
                switch (ltype) {
                case 0:
                    il = ItemBoxListVol()[AreaListIndex(game->server)];
                    break;
                case 1:
                    il = DangerItemBoxList[AreaListIndex(game->server)];
                    break;
                case 2:
                    il = SukaItemBoxList[game->server];
                    break;
                case 3:
                default:
                    il = areaItemList[AreaListIndex(game->server)];
                    break;
                case 4:
                    il = idolItemListVol()[AreaListIndex(game->server)];
                    break;
                case 5:
                    il = idolSubItemListVol()[game->server];
                    break;
                }

                if (game->field) {
                    info = worldman->GetEventAreaInfo();
                    ofs += info->item;
                }
                else {
                    wp = worldman->wordparam;
                    ofs += (wp->areaLevel - 1) * 25 + 10;
                    ofs += wp->itemOfs;
                }
                ofs += game->floor + 1;
                ofs += rand() % 5;
                if (ofs > kItemDropListLength - 1) {
                    ofs = kItemDropListLength - 1;
                }
                il += ofs;
                in = *il;
            }

            return in;
        }

        // Bag full: discard a stack to take the item in trapNum
        void ccMenuCtrl::ReplaceItemMenu()
        {
            ccMenuList* ml;
            ccMenuList* mlPrev;
            ccItemList itlist[40];
            ccItemList* il;
            char str[2][51];
            int i;
            int x;
            ccMsgData m;
            ml = &menuList[menu];
            mlPrev = &menuList[ml->prev];

            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetItemList(0, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:

                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess = 10;
                    break;
                }
                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);

#ifdef PC_PORT
                    if (il->category >= 0 && !PC_ItemRefused(il->category, il->id)) { // (locked by a UI mod)
#else
                    if (il->category >= 0) {
#endif
                        menuStatus = 3;
                        proccess++;
                        break;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:

                if (menuStatus == 0) {
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 11));
                    imoq::AppendText(str[0], "#G");
                    imoq::AppendText(str[0], ccGetItemName(il->category, il->id));
                    imoq::CopyText(str[1], ccKanjiStrSeparate(getItemMenuStr, 12));
                    imoq::AppendText(str[1], "#G");
                    imoq::AppendText(str[1], ccGetItemName(trapNum >> 16, trapNum & 0xFFFF));
                    imoq::AppendText(str[1], "#W?");

                    ccMsg->OpenInfo(str[0], str[1], 0, 0, -1, -1);
                    menuWindow->InitCursol(0);
                    menuWindowPr->InitCursol(0);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    waitCount = ml->select;
                    ml->select = 0;
                    ml->x = 6;
                    ml->y = 2;
                    SetKanji(menuKanji, dialogDefault);

                    proccess++;
                }
                break;
            case 3:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADok && ml->select == 0) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ccMsg->Close();
                    proccess++;
                }
                else if ((i == saveData->assignPADok && ml->select == 1) || i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 4:

                if (menuStatus == 0) {
                    ml->disp = 4;
                    ml->select = waitCount;
                    ml->x = ml->sx;
                    ml->y = ml->sy;

                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 5));
                    imoq::AppendText(str[0], "#G");
                    imoq::AppendText(str[0], ccGetItemName(il->category, il->id));

                    imoq::CopyText(str[1], ccKanjiStrSeparate(getItemMenuStr, 9));
                    imoq::AppendText(str[1], "#G");
                    imoq::AppendText(str[1], ccGetItemName(trapNum >> 16, trapNum & 0xFFFF));
                    imoq::AppendText(str[1], "#W!");

                    ccMsg->OpenInfo(str[0], str[1], 0, 0, -1, -1);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 5:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess++;
                }
                break;
            case 6:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 7:
                if (PC_MenuWait(waitCount) > 8) {
                    if (mlPrev->prev == kMenuDataDrainSub) {
                        ChangeMenu(kMenuDataDrainSub);
                    }
                    else {
                        CloseMenu();
                        if (mlPrev->prev == -1) {
                            panelStatus = 3;
                        }
                    }
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];
                    saveData->DelItem(0, il->category, il->id, 99);
                    saveData->AddItem(0, trapNum >> 16, trapNum & 0xFFFF, 1);
                }
                break;
            case 100:

                if (menuStatus == 0) {
                    menuStatus = 1;
                    ml->disp = 4;
                    ml->select = waitCount;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 0;
                }
                break;
            case 10:

                if (menuStatus == 0) {
                    SetItemList(0, ml->page, itlist, 0);

                    imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 10));
                    imoq::AppendText(str[0], "#G");
                    imoq::AppendText(str[0], ccGetItemName(trapNum >> 16, trapNum & 0xFFFF));
                    imoq::AppendText(str[0], "#W?");

                    ccMsg->OpenInfo(str[0], 0, 0, 0, -1, -1);
                    menuWindow->InitCursol(0);
                    menuWindowPr->InitCursol(0);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    waitCount = ml->select;
                    ml->select = 0;
                    ml->x = 6;
                    ml->y = 2;
                    SetKanji(menuKanji, dialogDefault);

                    proccess++;
                }
                break;
            case 11:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADok && ml->select == 0) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ccMsg->Close();
                    proccess++;
                }
                else if ((i == saveData->assignPADok && ml->select == 1) || i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 12:

                if (menuStatus == 0) {
                    ml->disp = 4;
                    ml->select = waitCount;
                    ml->x = ml->sx;
                    ml->y = ml->sy;

                    imoq::CopyText(str[0], ccKanjiStrSeparate(getItemMenuStr, 4));
                    imoq::AppendText(str[0], "#G");
                    imoq::AppendText(str[0], ccGetItemName(trapNum >> 16, trapNum & 0xFFFF));
                    imoq::AppendText(str[0], "#W.");

                    ccMsg->ChangeInfo(str[0], 0, 0, 0, -1, -1);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 13:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess++;
                }
                break;
            case 14:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 15:
                if (PC_MenuWait(waitCount) > 8) {
                    if (mlPrev->prev == kMenuDataDrainSub) {
                        ChangeMenu(kMenuDataDrainSub);
                    }
                    else {
                        CloseMenu();
                        if (mlPrev->prev == -1) {
                            panelStatus = 3;
                        }
                    }
                    proccess++;
                }
                break;
            }
        }

        // temp[0] picks the party member; Triangle opens equipment details
        void ccMenuCtrl::ItemStatusMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            int y;
            ccChar* cmnd;
            int i;
            int x;
            ccItemList* il;
            ml = &menuList[menu];

            y = 0;
            cmnd = 0;
            for (i = 0; i < 3; i++) {
                if ((cmnd = ccPartyManager.GetMemberChar(i))) {
                    if (y == temp[0]) {
                        break;
                    }
                    y++;
                }
            }

            switch (proccess) {
            case 0:
                if (!cmnd) {
                    BackMenu();
                    break;
                }
                exceptionDisp = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }

                SetItemList(cmnd->base->id, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:

                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetItemList(cmnd->base->id, ml->page, itlist, 1);
                il = &itlist[ml->select];

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                {
                    int i;
                    i = OkCancelPush();
                    if (i == saveData->assignPADcancel) {
                        BackMenu();
                        break;
                    }
                }
                ccMsgData m;
                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            }
        }

        void ccMenuCtrl::ItemStatusMenuDisp()
        {
            int y;
            int fn;
            ccChar* cmnd;
            ItemMenuDisp();

            y = 0;

            cmnd = 0;
            for (fn = 0; fn < 3; fn++) {
                if ((cmnd = ccPartyManager.GetMemberChar(fn)) != nullptr) {
                    if (y == temp[0]) {
                        break;
                    }
                    y++;
                }
            }

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(87.0f, 28.0f);
            menuWindow->DispTarget(ccKanjiStrlen(cmnd->base->name), 0);

            nameKanji->SetColor(7);
            nameKanji->SetAlpha(alpha);
            nameKanji->SetPos(112.0f, 33.0f);
            nameKanji->MakePacket(fn + 2, 1);
        }

        // trapNum set, or 1 in 8, rolls from the danger list
        void ccMenuCtrl::ItemBoxMenu()
        {
            ccEntryParam* ent;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                itemNum = -1;
                trapNum = -1;
                if (cmndTarget) {
                    PC_NetLootBox(cmndTarget);
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    ent = &((ccEntryObj*)cmndTarget)->entParam;
                    itemNum = ent->param[1];
                    trapNum = ent->param[2];
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (imoq_quick_pickup()) {
                    proccess++; // (quick pickup: no wait, no still screen)
                    break;
                }
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    proccess++;
                }
                break;
            case 2:
                // Quarantine gives Putrid Hot-blooded Scaffold's chests random items: its preset items are the
                // remedies for Infection's Piros quest (Vol. 1 main event 22), which they must still hold there
                if (game->field == 31 && volumeNum >= 2) {
                    itemNum = -1;
                }

                if (trapNum >= 0 || !(rand() & 7)) {
                    itemNum = AreaItem(itemNum, 1);
                }
                else {
                    itemNum = AreaItem(itemNum, 0);
                }

                AddItemBoxCount(saveData);
                if (PC_NetLootOpened(itemNum)) { // the party rolls for it (the overlay's loot window)
                    CloseMenu();
                    break;
                }
                ccSpcMessageOpenTreasureBox();
                if (PcQuickTake(itemNum, 2)) {
                    CloseMenu();
                    break;
                }
                PcQuickStill(this);
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        void ccMenuCtrl::TrapBoxMenu()
        {
            ccEntryParam* ent;
            int tn;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                itemNum = -1;
                trapNum = -1;
                if (cmndTarget) {
                    PC_NetLootBox(cmndTarget);
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    ent = &((ccEntryObj*)cmndTarget)->entParam;
                    itemNum = ent->param[1];
                    trapNum = cmndTarget->skillID;
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    if (trapNum == -1) {
                        proccess = 6;
                    }
                    else {
                        proccess++;
                    }
                }
                break;
            case 2:
                tn = -1;
                switch (trapNum) {
                case 1:
                    tn = 1;
                    break;
                case 156:
                    tn = 2;
                    break;
                case 162:
                    tn = 3;
                    break;
                }
                if (tn == -1) {
                    proccess = 6;
                }
                else {
                    OpenInfo2(ccKanjiStrSeparate(getTrapMenuStr, 0), ccKanjiStrSeparate(getTrapMenuStr, tn));
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 3:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess++;
                }
                break;
            case 4:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 5:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess++;
                }
                break;
            case 6:
                itemNum = AreaItem(itemNum, 2);
                AddItemBoxCount(saveData);
                if (PC_NetLootOpened(itemNum)) { // the party rolls for it (the overlay's loot window)
                    CloseMenu();
                    break;
                }
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        // Reports the skill effect the symbol grants
        void ccMenuCtrl::SymbolMenu()
        {
            char str[39];
            ccSkillParam* sk;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                trapNum = -1;
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    trapNum = cmndTarget->skillID;
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        mode = 0;
                        bgStatus = 1;
                        ccSleepAllThread();
                        StillOn();
                    }
                    proccess++;
                }
                break;
            case 2:

                sk = ccGetSkillParam(trapNum);

                imoq::CopyText(str, getSkillMenuStr);
                imoq::AppendText(str, sk->name);
                imoq::AppendText(str, "#W!");

                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                waitCount = 0;
                proccess++;
                break;
            case 3:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 4:
                if (ccMsg->Check()) {
                    AddSymbolCount(saveData);
                    ccMsg->Close();
                    CloseMenu();
                }
                break;
            }
        }

        // Collects the target's virus core
        void ccMenuCtrl::VirusMenu()
        {
            ccEntryParam* ent;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                itemNum = -1;
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    ent = &((ccEntryObj*)cmndTarget)->entParam;
                    itemNum = ent->param[1];
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    proccess++;
                }
                break;
            case 2:
                if (itemNum < 0) {
                    itemNum = 0xF0000;
                }
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        // Breaks the object; 1 in 3 yields an area item
        void ccMenuCtrl::ItemObjMenu()
        {
            ccEntryParam* ent;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                proccess++;
                waitCount = 0;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 2) {
                    itemNum = -1;
                    trapNum = -1;
                    if (cmndTarget) {
                        ent = &((ccEntryObj*)cmndTarget)->entParam;
                        itemNum = ent->param[1];
                        plw.pw->BreakSomething(0);
                    }
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_IsFixedTick()) {
                    waitCount++;
                }
                if (waitCount >= 12) {
                    plw.pw->AttackCancel();
                    proccess++;
                }
                break;
            case 3:
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                }
                ccChangeCmndTarget(0);

                AddItemObjCount(saveData);
                if (rand() % 3 == 0) {
                    waitCount = 0;
                    proccess++;
                }
                else {
                    cmndTargetFix = 0;
                    CloseMenu();
                }
                break;
            case 4:
                if (imoq_quick_pickup()) { // (quick pickup: no wait, no still screen)
                    itemNum = AreaItem(itemNum, 3);
                    if (PcQuickTake(itemNum, 3)) {
                        cmndTargetFix = 0;
                        CloseMenu();
                        break;
                    }
                    PcQuickStill(this); // (it didn't fit: the box)
                    ChangeMenu(kMenuGetItem);
                    break;
                }
                if (PC_MenuWait(waitCount) > 15) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    itemNum = AreaItem(itemNum, 3);
                    ChangeMenu(kMenuGetItem);
                }
                break;
            }
        }

        void ccMenuCtrl::TrapObjMenu()
        {
            ccEntryParam* ent;
            int tn;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 2) {
                    itemNum = -1;
                    trapNum = -1;
                    if (cmndTarget) {
                        ent = &((ccEntryObj*)cmndTarget)->entParam;
                        itemNum = ent->param[1];
                        trapNum = cmndTarget->skillID;
                        plw.pw->BreakSomething(0);
                    }
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_IsFixedTick()) {
                    waitCount++;
                }
                if (waitCount >= 12) {
                    plw.pw->AttackCancel();
                    proccess++;
                }
                break;
            case 3:
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 4:
                if (PC_MenuWait(waitCount) > 25) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    if (trapNum == -1) {
                        proccess = 4;
                    }
                    else {
                        proccess++;
                    }
                }
                break;
            case 5:
                tn = -1;
                switch (trapNum) {
                case 1:
                    tn = 1;
                    break;
                case 156:
                    tn = 2;
                    break;
                case 162:
                    tn = 3;
                    break;
                }
                if (tn == -1) {
                    proccess = 4;
                }
                else {
                    OpenInfo2(ccKanjiStrSeparate(getTrapMenuStr, 0), ccKanjiStrSeparate(getTrapMenuStr, tn));
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 6:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 7:
                if (OkPush()) {
                    ccMsg->Close();
                    proccess++;
                }
                break;
            case 8:
                itemNum = AreaItem(itemNum, 3);

                AddItemObjCount(saveData);
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        // Three items, shown by the data drain sub menu
        void ccMenuCtrl::ItemIdolMenu()
        {
            ccEntryParam* ent;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                itemNum = -1;
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    ent = &((ccEntryObj*)cmndTarget)->entParam;
                    itemNum = ent->param[1];
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                idolUse = 1;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    proccess++;
                }
                break;
            case 2:

                AddItemIdolCount(saveData);

                ccSpcMessageOpenTreasureBox();

                drainItemCnt = 3;
                drainItem[2] = AreaItem(itemNum, 4);
                drainItem[1] = AreaItem(-1, 5);
                drainItem[0] = AreaItem(-1, 5);
                ChangeMenu(kMenuDataDrainSub);
                break;
            }
        }

        // Time-ranking prizes, first place first; category << 16 | ID
        static int timeIdolItem[5] = { 0x00000040, 0x00090042, 0x00080041, 0x00070042, 0x00060043 };

        // Dungeon clear time; prizes for a new ranking
        void ccMenuCtrl::TimeIdolMenu()
        {
            int t;
            int th;
            int tm;
            int ts;
            char strT[20];
            char strTemp[33];
            int ro;
            int r;
            int i;
            char str[3][64];
            ccMsgData m;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    bgStatus = 1;
                    proccess++;
                }
                break;
            case 2:

                t = game->GetGameCnt(2);
                th = t / 216000;
                if (th > 99) {
                    th = 99;
                }
                tm = t % 216000 / 3600;
                ts = t % 3600 / 60;

                dec2sjis(th, strTemp, 2, 2);
                imoq::CopyText(strT, strTemp);
                imoq::AppendText(strT, ":");
                dec2sjis(tm, strTemp, 2, 2);
                imoq::AppendText(strT, strTemp);
                imoq::AppendText(strT, ":");
                dec2sjis(ts, strTemp, 2, 2);
                imoq::AppendText(strT, strTemp);

                ro = saveData->GetTimeIdolRank();
                if (ro < 0) {
                    ro = 5;
                }

                r = saveData->CheckTimeIdolRankIn(t);
                if (r >= 0) {
                    if (r < ro) {
                        // One prize per place gained
                        t = 2;
                        drainItemCnt = ro - r;
                        if (drainItemCnt > std::ssize(drainItem)) {
                            drainItem.resize(drainItemCnt, -1);
                        }
                        for (i = 0; i < drainItemCnt; i++) {
                            drainItem[i] = timeIdolItem[r + i];
                        }
                        saveData->SetTimeIdolRank(r, saveData->plName, strT);
                        proccess++;
                    }
                    else {
                        t = 1;
                        drainItemCnt = 1;
                        drainItem[0] = 0xB0036;
                        if (r == ro) {
                            saveData->SetTimeIdolRank(r, saveData->plName, strT);
                        }
                        proccess++;
                    }
                }
                else {
                    t = 0;
                    drainItemCnt = 1;
                    drainItem[0] = 0xB0038;
                    proccess++;
                }

                imoq::CopyText(str[0], ccKanjiStrSeparate(timeIdolMenuHelp[3], 0));
                imoq::AppendText(str[0], strT);
                if (t == 2) {
                    imoq::CopyText(str[1], ccKanjiStrSeparate(timeIdolMenuHelp[t], 0));
                    imoq::AppendText(str[1], ccKanjiStrSeparate(timeIdolMenuStr, r));
                    imoq::AppendText(str[1], ccKanjiStrSeparate(timeIdolMenuHelp[t], 1));

                    imoq::CopyText(str[2], ccKanjiStrSeparate(timeIdolMenuHelp[t], 1));
                    imoq::CopyText(str[2], ccKanjiStrSeparate(timeIdolMenuStr, r + 5));
                }
                else {
                    imoq::CopyText(str[1], ccKanjiStrSeparate(timeIdolMenuHelp[t], 0));
                    imoq::CopyText(str[2], ccKanjiStrSeparate(timeIdolMenuHelp[t], 1));
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = str[0];
                m.str[2] = str[1];
                m.str[3] = str[2];
                ccMsg->Open(&m, 0, -1, -1);

                break;
            case 3:

                if (ccMsg->Check()) {
                    ChangeMenu(kMenuDataDrainSub);
                }
                break;
            }
        }

        // Asks whether to throw an item in
        void ccMenuCtrl::FountainMenu()
        {
            ccMenuList* ml;
            const char* strH;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:

                bgStatus = 1;
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);

                strH = fountainMenuHelp[0];
                OpenInfo3(ccKanjiStrSeparate(strH, 0), ccKanjiStrSeparate(strH, 1), ccKanjiStrSeparate(strH, 2), -20, 0);

                SetKanji(menuKanji, dialogDefault);
                ml->select = 0;
                proccess++;
                break;
            case 1:

                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    ccEvVoiceStop();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        cmndTargetFix = 0;
                        CloseMenu();
                    }
                    else {
                        ChangeMenu(kMenuFountain2);
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    cmndTargetFix = 0;
                    ccEvVoiceStop();
                    CloseMenu();
                }
                break;
            }
        }

        // Picks the equipment to throw in
        void ccMenuCtrl::FountainMenu2()
        {
            ccMenuList* ml;
            ccItemList* il;
            ccItemList* ilist[40];
            int i;
            ccMsgData m;

            ml = &menuList[menu];
            il = saveData->GetItemList(0);
            ml->my = 0;
            for (i = 0; i < 40; il++, i++) {
                ilist[i] = 0;
                if (il->category == 6 || il->category == 7 || il->category == 8 || il->category == 9 || il->category == 0 || il->category == 1 || il->category == 2
                    || il->category == 3 || il->category == 4 || il->category == 5) {
                    ilist[ml->my] = il;
                    ml->my++;
                }
            }

            switch (proccess) {
            case 0:
                if (ml->my > 0) {
                    ml->y = ml->my;
                    if (ml->y > 8) {
                        ml->y = 8;
                    }

                    ml->dy = 0;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    proccess += 2;
                }
                else {
                    ccMsg->OpenInfo(ccKanjiStrSeparate(fountainMenuHelp[1], 0), 0, 0, 0, -1, -1);
                    proccess++;
                }
                break;
            case 1:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    cmndTargetFix = 0;
                    CloseMenu();
                }
                break;
            case 2:
                SelectScr(0, 0, 0);
                il = ilist[ml->select];
                if (ccSys->pad[0].push & 0x10) {
                    ccSeOn(18);
                    itemNum = (il->category << 16) | il->id;
                    ChangeMenu(kMenuEquipStatus);
                    break;
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    cmndTargetFix = 0;
                    CloseMenu();
                }
#ifdef PC_PORT
                else if (i == saveData->assignPADok && PC_ItemRefused(il->category, il->id)) {
                    // (locked by a UI mod: not thrown in)
                }
#endif
                else if (i == saveData->assignPADok) {
                    itemNum = (il->category << 16) | il->id;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ChangeMenu(kMenuFountain3);
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                ccMsg->DispMsg(&m, 0);
                break;
            }
        }

        // Spirit's question; honesty upgrades the piece by ground affinity
        void ccMenuCtrl::FountainMenu3()
        {
            ccMenuList* ml;
            char str[145];
            int i;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ml->select = 0;
                exceptionDisp = 0;
                SetKanji(menuKanji, dialogDefault);
                imoq::CopyText(str, ccKanjiStrSeparate(fountainMenuHelp[2], 0));
                imoq::AppendText(str, ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                imoq::AppendText(str, "#W?");
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 0) {
                        cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                        proccess++;
                    }
                    else {
                        BackMenu();
                    }
                }
                break;
            case 2:
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                mapStatus = 3;
                if (still) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                }

                ccStoreSpcCondition();
                for (i = 0; i < 3; i++) {
                    ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);

                    if (ch) {
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(0);
                        ccDeleteCmnd(ch);
                        ch->ClearCondition((ccSpcParam*)ch->personality);
                        if (ch != plw.pw) {
                            ch->cloak = 0.0f;
                        }
                    }
                }

                ccSpcConditionEffectOFF();
                ccClearConditionAllEnemy();
                imoq::CopyText(str, "#G");
                imoq::AppendText(str, ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                imoq::AppendText(str, ccKanjiStrSeparate(fountainMenuHelp[3], 0));
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 3:
                if (waitCount == 60) {
                    ccMsg->Close();
                }
                else if (PC_IsFixedTick()) {
                    waitCount++;
                }

                if (((ccGimmick*)cmndTargetPrev)->actNum == 3) {
                    saveData->DelItem(0, itemNum >> 16, itemNum & 0xFFFF, 1);
                    if (worldman->wordparam->areaLevel < 4) {
                        AddFountainCount(saveData, 0);
                        talkNum = 4;
                    }
                    else {
                        AddFountainCount(saveData, 1);
                        talkNum = 15;
                    }

                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    waitCount = 0;
                    ml->select = 0;
                    ml->x = 6;
                    ml->y = 3;
                    ml->disp = 11;
                    menuStatus = 1;
                    exceptionDisp = 1;
                    SetKanji(menuKanji, fountainMenuStr);
                    OpenInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum], 1), 0, -20, talkNum);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                if (OkPush()) {
                    menuStatus = 3;
                    ccEvVoiceStop();
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 5:

                if (PC_MenuWait(waitCount) > 10) {
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    if (((ccGimmick*)cmndTargetPrev)->actNum == 5) {
                        switch (ml->select) {
                        case 1:
                            OpenInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum + 1], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum + 1], 1), 0, -20, talkNum + 1);
                            proccess = 10;
                            break;
                        case 2:
                            OpenInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum + 2], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum + 2], 1), 0, -20, talkNum + 2);
                            proccess = 10;
                            break;
                        case 0:
                            OpenInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum + 3], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum + 3], 1), 0, -20, talkNum + 3);
                            waitCount = 0;
                            proccess++;
                            break;
                        }
                    }
                }
                break;
            case 6:
                if (ccMsg->Check()) {
                    if (waitCount++ > 1) {
                        proccess++;
                    }
                    else {
                        ChangeInfo3(
                            ccKanjiStrSeparate(fountainMenuHelp[talkNum + 3 + waitCount], 0),
                            ccKanjiStrSeparate(fountainMenuHelp[talkNum + 3 + waitCount], 1),
                            0,
                            -20,
                            talkNum + 3 + waitCount
                        );
                    }
                }
                break;
            case 7: {
                int elv;
                short* fet;
                int in;

                elv = game->GetServer();
                if (worldman->wordparam->areaLevel > 3) {
                    elv += 10;
                }

                if ((itemNum >> 16) == 2) {
                    elv += 5;
                }

                fet = feTblVol()[itemNum >> 16];
                in = -1;
                for (i = 0; i < f_limitTbl[elv]; i++) {
                    if ((itemNum & 0xFFFF) == fet[i]) {
                        in = i;
                        break;
                    }
                }

                if (in >= 0) {
                    menuStatus = 3;
                    ccEvVoiceStop();
                    ccMsg->Close();
                    cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                    waitCount = 0;
                    proccess = 11;
                }
                else {
                    menuStatus = 3;
                    ccEvVoiceStop();
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            }
            case 8:
                if (PC_MenuWait(waitCount) > 10) {
                    menuStatus = 1;
                    exceptionDisp = 1;
                    ChangeInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum + 6], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum + 6], 1), 0, -20, talkNum + 6);
                    proccess++;
                    waitCount = 0;
                }
                break;
            case 9:
                if (ccMsg->Check()) {
                    ChangeInfo3(
                        ccKanjiStrSeparate(fountainMenuHelp[talkNum + 7 + waitCount], 0),
                        ccKanjiStrSeparate(fountainMenuHelp[talkNum + 7 + waitCount], 1),
                        0,
                        -20,
                        talkNum + 7 + waitCount
                    );
                    if (waitCount++ > 1) {
                        proccess++;
                    }
                }
                break;
            case 10:
                if (ccMsg->Check()) {
                    menuStatus = 3;
                    ccMsg->Close();
                    cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 11:
                if (waitCount > 10) {
                    if (((ccGimmick*)cmndTargetPrev)->actNum == 7) {
                        proccess++;
                    }
                }
                else if (PC_IsFixedTick()) {
                    waitCount++;
                }
                break;
            case 12:
                cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                OpenInfo3(ccKanjiStrSeparate(fountainMenuHelp[talkNum + 10], 0), ccKanjiStrSeparate(fountainMenuHelp[talkNum + 10], 1), 0, -20, talkNum + 10);
                menuStatus = 1;
                exceptionDisp = 1;
                proccess++;
                break;
            case 13:
                if (ccMsg->Check()) {
                    menuStatus = 3;
                    cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                    proccess++;
                }
                break;
            case 14: {
                int i;

                if (ccCheckTarget(cmndTargetPrev) == 0) {
                    cmndTargetFix = 0;
                    changeCamera(1);
                    waitCount = 0;
                    for (i = 0; i < 3; i++) {
                        ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);

                        if (ch) {
                            ccEntryCmnd(ch);
                            ccRestoreSpcCondition(ch);
                            ch->ConditionAdjustment();
                            ch->skillID = 0;
                            ch->skillStatus = 0;
                            ch->ai->manualSW = 0;
                            if (ch != plw.pw && ch->condition.dead == 0) {
                                ch->cloak = 1.0f;
                            }
                        }
                    }

                    ccSpcConditionEffectON();
                    proccess++;
                }
                break;
            }
            case 15:
                if (PC_MenuWait(waitCount) > 10) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }

                    mapStatus = 1;
                    switch (ml->select) {
                    case 1:
                        drainItemCnt = 1;
                        drainItem[0] = 0x3003C;
                        waitCount = 10;
                        proccess = 17;
                        break;
                    case 2:
                        drainItemCnt = 1;
                        drainItem[0] = 0x3003D;
                        waitCount = 10;
                        proccess = 17;
                        break;
                    case 0: {
                        int ca;
                        int in;
                        int elv;
                        int inx;
                        short* fet;
                        int inp;

                        ca = itemNum >> 16;
                        in = itemNum & 0xFFFF;
                        elv = game->GetServer();
                        if (worldman->wordparam->areaLevel > 3) {
                            elv += 10;
                        }

                        if (ca == 2) {
                            elv += 5;
                        }

                        inx = -1;
                        fet = feTblVol()[ca];
                        for (i = 0; i < f_limitTbl[elv]; i++) {
                            if (in == fet[i]) {
                                inx = i;
                                break;
                            }
                        }

                        if (inx >= 0) {
                            if (ca < 6) {
                                if (worldman->GetBG() == 0 || worldman->GetBG() == 3) {
                                    inp = 2;
                                }
                                else if (worldman->GetBG() == 1 || worldman->GetBG() == 2) {
                                    inp = 1;
                                }
                                else {
                                    inp = -1;
                                }
                            }
                            else if (worldman->GetBG() == 0 || worldman->GetBG() == 3) {
                                inp = -1;
                            }
                            else if (worldman->GetBG() == 1 || worldman->GetBG() == 2) {
                                inp = 1;
                            }
                            else {
                                inp = 2;
                            }

                            inx += inp;
                            if (inx < 0) {
                                inx = 0;
                            }
                            else if (inx > f_limitTbl[elv]) {
                                inx = f_limitTbl[elv];
                            }

                            in = fet[inx];
                            drainItemCnt = 1;
                            drainItem[0] = (ca << 16) | in;
                            if (inp >= 2) {
                                inp = 26;
                                ccSeOn(92);
                            }
                            else if (inp == 1) {
                                inp = 27;
                                ccSeOn(91);
                            }
                            else {
                                inp = 28;
                                ccSeOn(93);
                            }

                            ccMsgData m;

                            m.emode = 0x100;
                            m.str[0] = 0;
                            m.str[1] = ccKanjiStrSeparate(fountainMenuHelp[inp], 0);
                            m.str[2] = ccKanjiStrSeparate(fountainMenuHelp[inp], 1);
                            m.str[3] = ccKanjiStrSeparate(fountainMenuHelp[inp], 2);
                            ccMsg->Open(&m, PlName(), -20, inp);
                            proccess++;
                        }
                        else {
                            drainItemCnt = 3;
                            drainItem[0] = itemNum;
                            drainItem[1] = 0x3003C;
                            drainItem[2] = 0x3003D;
                            waitCount = 10;
                            proccess = 17;
                        }
                        break;
                    }
                    }
                }
                break;
            case 16:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 17:
                if (PC_MenuWait(waitCount) > 6) {
                    ChangeMenu(kMenuDataDrainSub);
                }
                break;
            }

            if (proccess >= 2 && proccess < 15) {
                SetFountainCamera();
            }
        }

        // The spring only accepts equipment
        void ccMenuCtrl::FountainMenuDisp2()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            ccItemList* il;
            int my;
            int dy;
            int y;

            ml = &menuList[menu];
            menuWindow->SetPos(39.0f, 96.0f);
            if (ml->my > ml->y) {
                y = ml->y;
                menuWindow->DispSquareSB(11, y, ml->dy, ml->my, 0, TitleOf(ml));
            }
            else {
                menuWindow->DispSquare(11, ml->y, TitleOf(ml));
            }

            str[0] = 0;
            il = saveData->GetItemList(0);
            my = 0;
            dy = 0;
            menuKanji->SetClm(16, 0, 0, 1);
            menuKanji->SetColor(7);
            font->SetType(1);
            font->SetColor(7);
            for (i = 0; i < 40; i++) {
                if (il->category == 6 || il->category == 7 || il->category == 8 || il->category == 9 || il->category == 0 || il->category == 1 || il->category == 2
                    || il->category == 3 || il->category == 4 || il->category == 5) {
                    if (ml->dy <= my) {
                        ccKanjiStrcat(str, ccGetItemName(il->category, il->id), 16);
                        if (dy == ml->select - ml->dy) {
                            menuWindow->DispSelectCursol(39.0f, dy * 20 + 112, 11, ml->select, alpha, 3);
                        }

                        font->SetAlpha(alpha);
                        font->SetPos(161.0f, dy * 20 + 114);
                        font->MakeNum(0, 3, il->num);
                        menuKanji->SetAlpha(alpha);
                        menuKanji->SetPos(53.0f, dy * 20 + 112);
                        menuKanji->MakePacket(dy, 1);
                        dy++;
                        if (dy >= 8) {
                            break;
                        }
                    }

                    my++;
                }
                il++;
            }

            menuKanji->Extract(str);
        }

        // Spirit's name tag; area level 4+ uses the second name set
        void ccMenuCtrl::FountainMenuDisp3()
        {
            int elv;
            const char* strN;
            char str[32];
            if (imoq_hud_hidden(PC_HUD_NPC_NAMES)) { // (Monsieur's name plate: a UI mod draws its own, request 56)
                return;
            }
            elv = game->server;
            if (worldman->wordparam->areaLevel > 3) {
                elv += 5;
            }
            strN = ccKanjiStrSeparate(fountainNameStr, elv);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(35.0f, 96.0f);
            menuWindow->DispTarget(ccKanjiStrlen(strN), 0);

            str[0] = 0;
            ccKanjiStrcat(str, strN, 16);
            settingKanji[0]->Extract(str);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(alpha);
            settingKanji[0]->SetPos(60.0f, 101.0f);
            settingKanji[0]->MakePacket(0, 1);
        }

        // Grunty food: item 0xF0000 | (object ID + 4)
        void ccMenuCtrl::FoodMenu()
        {
            int gid;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                itemNum = -1;
                if (cmndTarget) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    gid = cmndTarget->base->id;
                    itemNum = ((gid + 4) & 0xFFFF) | 0xF0000;
                }
                ccChangeCmndTarget(0);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (imoq_quick_pickup()) {
                    proccess++; // (quick pickup: no wait, no still screen)
                    break;
                }
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }
                    proccess++;
                }
                break;
            case 2:
                if (itemNum < 0) {
                    itemNum = 0xF001A;
                }

                AddFoodCount(saveData, Low16(itemNum));
                if (PcQuickTake(itemNum, 1)) {
                    CloseMenu();
                    break;
                }
                PcQuickStill(this);
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        // Wild grunty: one of three random lines
        void ccMenuCtrl::NorainuMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = BaseOf(cmndTarget);
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msg = (ccEvMsgData*)base->msg;
                        OpenEvMsg(msg, CharBaseName(cmndTarget), ccCheckVoiceGrp(CharacterIDOf(cmndTarget)), 0);
                    }
                    ml->select = 0;
                }

                talkNum = ccRand() & 3;
                if (talkNum > 2) {
                    talkNum = 0;
                }
                talkNum++;
                talkNum = talkNum * 2 - 1;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    CloseMenu();
                    ccMsg->Close();
                    ccEvVoiceStop();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    CloseMenu();
                    ccMsg->Close();
                    ccEvVoiceStop();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                    ccEvVoiceStop();
                }
                break;
            }
        }

        // Grown grunty; msgNum picks its line
        void ccMenuCtrl::OtonainuMenu()
        {
            ccMenuList* ml;
            ccPGuso* pg;
            ccCharBaseParam* base;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];
            pg = (ccPGuso*)cmndTarget;

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msg = (ccEvMsgData*)base->msg;
                        OpenEvMsg(msg, CharBaseName(cmndTarget), ccCheckVoiceGrp(base->id), 0);
                    }
                    ml->select = 0;
                }
                ml->select = 0;
                talkNum = pg->msgNum;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!cmndTarget) {
                    ccEvVoiceStop();
                    CloseMenu();
                    ccMsg->Close();
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    ccEvVoiceStop();
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        ccChangeCmndTarget(0);
                    }
                    ccEvVoiceStop();
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        // Raised grunty: talk, or feed if food is carried
        void ccMenuCtrl::InuMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData* msg;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                cmndTargetFix = 1;
                ExtractListNames(this);

                if (firstTime) {
                    ml->select = 0;
                    fade = menuFade->EntryFade(10, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    mapStatus = 3;
                    menuStatus = 3;
                    cursolOff = 1;
                    ccChangeCmndTarget(0);
                    proccess++;
                }
                else {
                    proccess = 4;
                }
                break;
            case 1:
                if (!menuFade->CheckFade(fade)) {
                    cmndTargetPrev->EntryAffect(plw.pw, 11, 0, 0, 0);
                    proccess++;
                }
                break;
            case 2:
                menuFade->ContinueFade(fade, 10, 0);
                proccess++;
                break;
            case 3:
                if (!menuFade->CheckFade(fade)) {
                    ccPGuso* pg;
                    menuFade->DeleteFade(fade);

                    ccChangeCmndTarget(cmndTargetPrev);

                    base = BaseOf(cmndTarget);
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msg = (ccEvMsgData*)base->msg;
                        pg = (ccPGuso*)cmndTarget;
                        OpenEvMsg(msg, CharBaseName(cmndTarget), ccCheckVoiceGrp(base->id), pg->msgNum);
                    }
                    proccess++;
                }
                break;
            case 4: {
                ccPGuso* pg;
                exceptionDisp = 1;
                menuStatus = 1;
                proccess++;
                pg = (ccPGuso*)cmndTarget;
                pg->foodMode = 0;
                break;
            }
            case 5: {
                int i;
                Select(0, 0, 0);

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccEvVoiceStop();
                    ccMsg->Close();
                    menuStatus = 3;
                    proccess = 20;
                }
                else if (i == saveData->assignPADok) {
                    ccEvVoiceStop();
                    ccMsg->Close();
                    if (ml->select == 0) {
                        ccPGuso* pg;
                        cmndTarget->EntryAffect(plw.pw, 15, 0, 0, 0);
                        pg = (ccPGuso*)cmndTarget;
                        talkNum = pg->msgNum;
                    }
                    else {
                        char* imp;
                        int n;
                        ccPGuso* pg; // Food is key items 26..41
                        imp = saveData->GetImpItemList();
                        n = 0;
                        for (i = 26; i < 42; i++) {
                            if (imp[i] > 0) {
                                n++;
                                break;
                            }
                        }
                        if (!n) {
                            menuStatus = 3;
                            bgStatus = 1;
                            if (!still) {
                                ccSleepAllThread();
                                StillOn();
                            }
                            ccChangeCmndTarget(0);
                            proccess = 10;
                            break;
                        }
                        pg = (ccPGuso*)cmndTarget;
                        pg->foodMode = 1;
                        pg->chatFlag = 1;
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                }
                break;
            }
            case 10:

                if (!menuStatus) {
                    ccMsg->OpenInfo(ccKanjiStrSeparate(breedingMenuHelp[0], 0), 0, 0, 0, -1, -1);
                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    ccChangeCmndTarget(cmndTargetPrev);
                    bgStatus = 3;
                    proccess = 4;
                }
                break;
            case 20:

                fade = menuFade->EntryFade(10, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                proccess++;
                break;
            case 21:
                if (!menuFade->CheckFade(fade)) {
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    proccess++;
                }
                break;
            case 22:
                menuFade->ContinueFade(fade, 10, 0);
                proccess++;
                break;
            case 23:
                if (!menuFade->CheckFade(fade)) {
                    menuFade->DeleteFade(fade);
                    cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    mapStatus = 1;
                    cursolOff = 0;
                    CloseMenu();
                }
                break;
            }
        }

        // This town's grunty status panel
        void ccMenuCtrl::InuMenuDisp()
        {
            int i;
            GROWTH_PARAM* g;

            menuWindow->SetPos(336.0f, 36.0f);
            menuWindow->DispSquare(9, 6, "STATUS");

            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(alpha);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->Extract(breedingMenuStr);
            for (i = 0; i < 6; i++) {
                settingKanji[0]->SetPos(350.0f, i * 20 + 52);
                settingKanji[0]->MakePacket(i, 1);
            }

            g = saveData->GetGrowth(game->town);
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->SetPos(434.0f, 52.0f);
            font->MakeSignedNum(3, g->size);
            font->SetPos(434.0f, 72.0f);
            font->MakeSignedNum(3, g->smell);
            font->SetPos(434.0f, 92.0f);
            font->MakeSignedNum(3, g->crooked);
            font->SetPos(434.0f, 112.0f);
            font->MakeSignedNum(3, g->cruel);
            font->SetPos(434.0f, 132.0f);
            font->MakeSignedNum(3, g->iq);
            font->SetPos(434.0f, 152.0f);
            font->MakeSignedNum(3, g->pure);
        }

        // Feeds the grunty; evolving may give a Grunty Flute
        void ccMenuCtrl::BreedingMenu()
        {
            ccMenuList* ml;
            char str[145];
            int i;
            int my;
            ccPGuso* pg;
            char* imp;
            int mn;
            char strn[33];
            ccCharBaseParam* base;
            ccEvMsgData* msg;
            ml = &menuList[menu];

            pg = (ccPGuso*)cmndTargetPrev;

            switch (proccess) {
            case 0:
                ml->index = 0;
                ml->select = 0;
                ml->dy = 0;
                ml->my = 0;

                imp = saveData->GetImpItemList();
                for (i = 26; i < 42; i++) {
                    if (imp[i] > 0) {
                        ml->my++;
                    }
                }
                if (ml->my > 0) {
                    ml->y = ml->my;
                    if (ml->y > 8) {
                        ml->y = 8;
                    }
                    exceptionDisp = 1;
                    proccess++;
                }
                else {
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 1:
                if (g_pc_trade.phase == 21) { // (a mod's menu.act("grunty_feed"): its food and count, as chosen)
                    imp = saveData->GetImpItemList();
                    my = 0;
                    for (i = 26; i < 42; i++) {
                        if (imp[i] > 0) {
                            if (i == g_pc_trade.get) {
                                ml->select = (signed short)my;
                            }
                            my++;
                        }
                    }
                    itemNum = g_pc_trade.get | 0xF0000;
                    waitCount = g_pc_trade.count[0];
                    exceptionDisp = 2;
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    g_pc_trade.phase = 22;
                    proccess = 3;
                    break;
                }
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    exceptionDisp = 2;
                    waitCount = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 2:

                imp = saveData->GetImpItemList();
                my = 0;
                mn = 0;
                for (i = 26; i < 42; i++) {
                    if (imp[i] > 0) {
                        if (my == ml->select) {
                            mn = imp[i];
                            itemNum = i | 0xF0000;
                            break;
                        }
                        my++;
                    }
                }
                if (ccSys->pad[0].repeat & 0x1000) {
                    waitCount++;
                    if (waitCount > mn) {
                        waitCount = mn;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    waitCount--;
                    if (waitCount <= 0) {
                        waitCount = 1;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        waitCount -= 10;
                        ccSeOn(17);
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 3:

                if (menuStatus == 0) {
                    imoq::CopyText(str, ccKanjiStrSeparate(breedingMenuHelp[1], 0));

                    dec2sjis(waitCount, strn, 16, 0);
                    imoq::AppendText(str, strn);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                    imoq::AppendText(str, "#W.");

                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    SetKanji(menuKanji, dialogDefault);
                    ml->x = 6;
                    ml->y = 2;
                    ml->sx = ml->select;
                    ml->select = 0;
                    ml->disp = 11;
                    exceptionDisp = 0;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);

                i = OkCancelPush();
                if (g_pc_trade.phase == 22) { // (its question: Yes, the mod asked its own)
                    ml->select = 0;
                    i = saveData->assignPADok;
                    PcTradeEnd(1, 0);
                }
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    if (ml->select == 0) {
                        pg->EntryAffect(plw.pw, 19, (itemNum & 0xFFFF) - 26, waitCount, 0);
                        saveData->DelItem(0, itemNum >> 16, itemNum & 0xFFFF, waitCount);
                    }
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 5:
                menuStatus = 3;
                proccess++;
                break;
            case 6:
                if (menuStatus == 0) {
                    if (pg->growthNum) {
                        waitCount = 0;
                        proccess = 10;
                    }
                    else {
                        ml->disp = 4;
                        menuStatus = 1;
                        menuWindow->InitCursol(1);
                        menuWindowPr->InitCursol(1);
                        proccess = 0;
                    }
                }
                break;
            case 10:

                switch (pg->growthNum) {
                case 0:
                    proccess++;
                    break;
                case 1:
                    break;
                case 2:
                    if (!PC_IsFixedTick()) {
                        break;
                    }
                    if (waitCount == 0) {
                        OpenEvMsg(&pgEvoMsg[0], 0, -1, -1);
                    }
                    else if (waitCount == 60) {
                        ChangeEvMsg(&pgEvoMsg[1], 0, -1, -1);
                    }
                    else if (waitCount == 120) {
                        ccMsg->Close();
                    }
                    waitCount++;
                    break;
                case 3:
                    base = pg->GetBaseParam();
                    msg = (ccEvMsgData*)base->msg;
                    msg += pg->msgNum;
                    OpenEvMsg(msg, CharBaseName(pg), ccCheckVoiceGrp(base->id), pg->msgNum);
                    proccess += 2;
                    break;
                case 5:
                    ml->index = 1;
                    proccess = 20;
                    break;
                }
                break;
            case 11:
                ml->disp = 4;
                menuStatus = 1;
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess = 0;
                break;
            case 12:

                if (ccMsg->Check()) {
                    ml->index = 1;
                    if (pg->exist) {
                        proccess++;
                    }
                    else if (saveData->GetItemNum(0, 15, 49) > 0) {
                        proccess = 20;
                    }
                    else {
                        bgStatus = 1;
                        if (still == 0) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        waitCount = 0;
                        proccess += 2;
                    }

                    pg->growthNum = 4;
                }
                break;
            case 13:
                if (pg->growthNum == 5) {
                    proccess = 20;
                }
                break;
            case 14:

                if (PC_MenuWait(waitCount) > 8) {
                    imoq::CopyText(str, ccKanjiStrSeparate(getItemMenuStr, 0));
                    imoq::AppendText(str, "#G");
                    imoq::AppendText(str, ccGetItemName(15, 49));
                    imoq::AppendText(str, "#W!");

                    ccMsg->OpenInfo(str, ccKanjiStrSeparate(getItemMenuStr, 8), 0, 0, -1, -1);
                    saveData->AddItem(0, 15, 49, 1);
                    ccSeOn(74);
                    proccess++;
                }
                break;
            case 15:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    proccess = 20;
                }
                break;
            case 20:
                fade = menuFade->EntryFade(10, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                // Three adult grunties send mail 324 from volume 2 on
                if (volumeNum >= 2 && !saveData->mailList[324]) {
                    int n;
                    int j;

                    n = 0;
                    for (j = 0; j < 3; j++) {
                        if (ccPgAdultCheck(game->server, j) >= 0) {
                            n++;
                        }
                    }

                    if (n >= 3) {
                        saveData->NewMail(324);
                    }
                }

                proccess++;
                break;
            case 21:
                if (!menuFade->CheckFade(fade)) {
                    pg->EntryAffect(plw.pw, 11, 0, 0, 0);
                    proccess++;
                }
                break;
            case 22:
                menuFade->ContinueFade(fade, 10, 0);
                proccess++;
                break;
            case 23:
                if (!menuFade->CheckFade(fade)) {
                    menuFade->DeleteFade(fade);
                    if (!ml->index) {
                        ccChangeCmndTarget(cmndTargetPrev);
                        BackMenu();
                    }
                    else {
                        pg->EntryAffect(plw.pw, 0, 0, 0, 0);
                        mapStatus = 1;
                        cursolOff = 0;
                        menuNext = -1;
                        menuStatus = 3;
                        bgStatus = 3;
                        if (still == 1) {
                            ccWakeAllThread();
                            Disp();
                            ccBreathThread(1);
                            StillOff();
                        }
                        else {
                            Disp();
                            ccBreathThread(1);
                        }
                        firstTime = 0;
                    }
                }
                break;
            }
        }

        // Preview: green where a parameter rises, red where it falls
        void ccMenuCtrl::BreedingMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            char* imp;
            int impi = 0;
            int my;
            int dy;
            int x;
            int y;
            int df;
            GROWTH_PARAM* g;
            FOOD_PARAM* f;
            ml = &menuList[menu];

            if (exceptionDisp == 1) {
                menuWindow->SetColor(7);
                menuKanji->SetColor(7);
                font->SetColor(7);
            }
            else {
                menuWindow->SetColor(0);
                menuKanji->SetColor(0);
                font->SetColor(0);
            }
            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(alpha);
            menuKanji->SetClm(16, 0, 0, 1);
            font->SetAlpha(alpha);
            font->SetType(1);
            menuWindow->SetPos(39.0f, 36.0f);
            if (ml->my > ml->y) {
                menuWindow->DispSquareSB(11, ml->y, ml->dy, ml->my, 0, TitleOf(ml));
            }
            else {
                menuWindow->DispSquare(11, ml->y, TitleOf(ml));
            }

            str[0] = 0;
            imp = saveData->GetImpItemList();

            my = 0;
            dy = 0;

            for (i = 26; i < 42; i++) {
                if (imp[i] > 0) {
                    if (my >= ml->dy) {
                        ccKanjiStrcat(str, ccGetItemName(15, i), 16);
                        if (dy == ml->select - ml->dy) {
                            df = 3;
                            if (exceptionDisp == 2) {
                                df = 2;
                            }
                            menuWindow->DispSelectCursol(39.0f, dy * 20 + 52, 11, dy, alpha, df);
                            impi = i;
                        }
                        font->SetPos(175, dy * 20 + 52);
                        font->MakeNum(0, 3, imp[i]);
                        menuKanji->SetPos(53, dy * 20 + 52);
                        menuKanji->MakePacket(dy, 1);
                        dy++;
                        if (dy >= 8) {
                            break;
                        }
                    }
                    my++;
                }
            }
            menuKanji->Extract(str);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(336.0f, 36.0f);
            menuWindow->DispSquare(9, 6, "STATUS");

            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(alpha);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->Extract(breedingMenuStr);
            for (i = 0; i < 6; i++) {
                settingKanji[0]->SetPos(350.0f, i * 20 + 52);
                settingKanji[0]->MakePacket(i, 1);
            }

            g = saveData->GetGrowth(game->server);
            if (exceptionDisp == 2) {
                f = &foodTbl[impi - 26];
                if (f->size < 0) {
                    font->SetColor(23);
                }
                else if (f->size > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 52.0f);
                font->MakeSignedNum(3, g->size + f->size * waitCount);

                if (f->smell < 0) {
                    font->SetColor(23);
                }
                else if (f->smell > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 72.0f);
                font->MakeSignedNum(3, g->smell + f->smell * waitCount);

                if (f->crooked < 0) {
                    font->SetColor(23);
                }
                else if (f->crooked > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 92.0f);
                font->MakeSignedNum(3, g->crooked + f->crooked * waitCount);

                if (f->cruel < 0) {
                    font->SetColor(23);
                }
                else if (f->cruel > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 112.0f);
                font->MakeSignedNum(3, g->cruel + f->cruel * waitCount);

                if (f->iq < 0) {
                    font->SetColor(23);
                }
                else if (f->iq > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 132.0f);
                font->MakeSignedNum(3, g->iq + f->iq * waitCount);

                if (f->pure < 0) {
                    font->SetColor(23);
                }
                else if (f->pure > 0) {
                    font->SetColor(20);
                }
                else {
                    font->SetColor(7);
                }
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 152.0f);
                font->MakeSignedNum(3, g->pure + f->pure * waitCount);
            }
            else {
                font->SetColor(7);
                font->SetAlpha(alpha);
                font->SetPos(434.0f, 52.0f);
                font->MakeSignedNum(3, g->size);
                font->SetPos(434.0f, 72.0f);
                font->MakeSignedNum(3, g->smell);
                font->SetPos(434.0f, 92.0f);
                font->MakeSignedNum(3, g->crooked);
                font->SetPos(434.0f, 112.0f);
                font->MakeSignedNum(3, g->cruel);
                font->SetPos(434.0f, 132.0f);
                font->MakeSignedNum(3, g->iq);
                font->SetPos(434.0f, 152.0f);
                font->MakeSignedNum(3, g->pure);
            }

            if (exceptionDisp == 2) {
                x = 257;
                y = (ml->select - ml->dy) * 20 + 54;
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                menuWindowPr->SetPos(x, y - 16);
                menuWindowPr->DispSquare(2, 1, 0);
                menuWindowPr->DispSelectCursol(x, y, 2, ml->select - ml->dy, alpha, 6);
                font->SetColor(22);
                font->SetAlpha(alpha);

                font->SetPos(x + 20, y);
                font->MakeNum(0, 2, waitCount);
            }
        }

        // Opens the chosen line; traders describe an offer instead
        void ccMenuCtrl::TalkMenu()
        {
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int tf;
            int i;
            ccItemList* il;
            char str[3][62];
            char strN[33];
            int ln;
            int mn;
            switch (proccess) {
            case 0:
                if (ccCheckTarget(cmndTarget)) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 15, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;

                        if (base->type & 4) {
                            msg = &msgp[saveData->GetTalkNum(base->id)][talkNum];
                            OpenEvMsg(msg, CharBaseName(cmndTarget), -31, base->id * 2 + 1);
                        }
                        else if (base->type & 8) {
                            if (base->id >= 66 && base->id < 80) {
                                if (!talkTradeFlag) { // Next list that still has stock
                                    tf = talkNum;
                                    talkNum = -1;
                                    for (i = 0; i < 3; i++) {
                                        tf++;
                                        if (tf > 2) {
                                            tf = 0;
                                        }
                                        if (TpcTradeSW(saveData, base->id - 66, tf)) {
                                            talkNum = tf;
                                            break;
                                        }
                                    }
                                }

                                if (talkNum >= 0) {
                                    talkTradeFlag = 0;
                                    il = tpcTradeListVol()[base->id - 66][talkNum];

                                    ln = 0;
                                    str[0][0] = 0;
                                    str[1][0] = 0;
                                    str[2][0] = 0;
                                    mn = 0;
                                    {
                                        int i;
                                        for (i = 1; i < 3; i++) {
                                            if (il[i].category >= 0) {
                                                mn++;
                                            }
                                        }
                                    }
                                    imoq::CopyText(str[ln], ccKanjiStrSeparate(tpcTalkStr, 0));
                                    dec2sjis(il[0].num, strN, 16, 0);
                                    imoq::AppendText(str[ln], strN);
                                    imoq::AppendText(str[ln], " #G");
                                    imoq::AppendText(str[ln], ccGetItemName(il[0].category, il[0].id));
                                    imoq::AppendText(str[ln], ccKanjiStrSeparate(tpcTalkStr, 1));
                                    ln++;

                                    dec2sjis(il[1].num, strN, 16, 0);
                                    imoq::CopyText(str[ln], strN);
                                    imoq::AppendText(str[ln], " #G");
                                    imoq::AppendText(str[ln], ccGetItemName(il[1].category, il[1].id));
                                    if (mn == 1) {
                                        imoq::AppendText(str[ln], "#W.");
                                    }
                                    else {
                                        imoq::AppendText(str[ln], "#W, ");
                                    }

                                    if (mn >= 2) {
                                        dec2sjis(il[2].num, strN, 16, 0);
                                        imoq::AppendText(str[ln], strN);
                                        imoq::AppendText(str[ln], " #G");
                                        imoq::AppendText(str[ln], ccGetItemName(il[2].category, il[2].id));

                                        if (mn == 2) {
                                            imoq::AppendText(str[ln], "#W.");
                                        }
                                        else {
                                            imoq::AppendText(str[ln], "#W,");
                                        }
                                        ln++;
                                    }

                                    if (mn == 3) {
                                        dec2sjis(il[3].num, strN, 16, 0);
                                        imoq::CopyText(str[ln], strN);
                                        imoq::AppendText(str[ln], " #G");
                                        imoq::AppendText(str[ln], ccGetItemName(il[3].category, il[3].id));
                                        imoq::AppendText(str[ln], "#W.");
                                    }

                                    ccMsgData m;

                                    m.emode = 0;
                                    m.str[0] = 0;
                                    m.str[1] = str[0];
                                    m.str[2] = str[1];
                                    m.str[3] = str[2];
                                    OpenTalk(&m, CharBaseName(cmndTarget));
                                }
                                else {
                                    ccMsgData m;
                                    m.emode = 0;
                                    m.str[0] = 0;
                                    m.str[1] = ccKanjiStrSeparate(tradeMenuHelp[6], 0);
                                    m.str[2] = ccKanjiStrSeparate(tradeMenuHelp[6], 1);
                                    m.str[3] = ccKanjiStrSeparate(tradeMenuHelp[6], 2);
                                    OpenTalk(&m, CharBaseName(cmndTarget));
                                }
                            }
                            else {
                                int tn;
                                tn = 1;
                                if (talkLoopCnt < 3) {
                                    tn = talkNum + (saveData->GetTalkNum(0) + 1) * 3;
                                    talkLoopCnt++;
                                    talkNum++;
                                    if (talkNum > 2) {
                                        talkNum = 0;
                                    }
                                }
                                msg = msgp[tn];
                                OpenTalk(msg, CharBaseName(cmndTarget));
                            }
                        }
                        else if (base->type & 0x18001F00) {
                            if (base->type & 0x08000000) {
                                if (pgAdultCnt < 3 || saveData->mailList[324] < 3) {
                                    msg = &msgp[game->server][talkNum];
                                }
                                else {
                                    msg = pgAdultTalkMsg;
                                }
                            }
                            else {
                                msg = &msgp[game->server][talkNum];
                            }
                            OpenTalk(msg, CharBaseName(cmndTarget));
                        }
                        else {
                            msg = &((ccEvMsgData*)msgp)[talkNum];
                            OpenEvMsg(msg, CharBaseName(cmndTarget), ccCheckVoiceGrp(base->id), talkNum);
                        }
                    }
                    else {
                        BackMenu();
                    }
                }
                else {
                    CloseMenu();
                }
                proccess++;
                break;
            case 1:
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }

                if (ccMsg->Check()) {
                    BackMenu();
                }
                break;
            }
        }

// Saved trade lists; town traders 66..79 have three fixed deals
        // UI mods' trades and presents (issue #2, request 36.4: game.trade, menu.act "trade"/"present"):
        // the partner's list and values as TradeMenu/TradeSubMenu work them out, and a mod's trade or
        // present carried through their steps (the item and the offer chosen, their question answered Yes;
        // the notices and the partner's reply stay the player's, as dialogs).
        void PC_UiFlowEnd(int ok, const char* why); // port/game/ui_actions.cpp: the mod's result

        namespace {

            // The partner's list (TradeMenu's tsil), tf: a fixed trade's (tpcTradeList: 4 rows an offer, the
            // first what they give, the rest what they want); 0 when there's none.
            ccItemList* PcTradeList(ccChar* t, int* tf)
            {
                *tf = 0;
                if (!t || !t->base) {
                    return 0;
                }
                ccCharBaseParam* base = BaseOf(t);
                if (PC_NetTradeList(t)) { // (another player's own items, online)
                    return PC_NetTradeList(t);
                }
                if (base->type & 4) {
                    return saveData->GetSpcTradeList(base->id - 1);
                }
                if (base->type & 0x02000018) {
                    if (base->id >= 66 && base->id < 80) {
                        *tf = 1;
                        return tpcTradeListVol()[base->id - 66][0];
                    }
                    return saveData->npcTradeList[base->id >= 145 && base->id < 154 ? base->id - 109 : base->id - 30];
                }
                return 0;
            }

            // The offers shown (ts): their rows in the list; how many.
            int PcTradeSlots(ccChar* t, ccItemList* tsil, int tf, short* ts)
            {
                int n = 0;
                for (int i = 0; i < 16; i++) {
                    ccItemList* il = tf ? (i < 3 ? &tsil[i * 4] : 0) : &tsil[i];
                    if (il && il->category >= 0 && il->category != 15 && il->id >= 0 && (!tf || TpcTradeSW(saveData, BaseOf(t)->id - 66, i))) {
                        ts[n++] = (short)i;
                    }
                }
                return n;
            }

            // An item's worth to the partner, as TradeSubMenu weighs an offer (price x its rate; what Kite
            // gives a party member is worth more as they like him more): count of them.
            int PcTradeWorth(ccChar* t, int code, int count, int giving)
            {
                ccCharBaseParam* base = BaseOf(t);
                int ca = code >> 16, id = code & 0xFFFF;
                int pr = ccGetItemPrice(ca, id);
                int rate = 10;
                if (base->type & 4) {
                    if (giving && base->id == 1 && ca == 14 && id == 10) {
                        pr = 50000;
                    }
                    rate = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], ca, id);
                    if (giving) {
                        int fs = ((ccSpcParam*)t->personality)->friendship / 200;
                        rate += fs > 5 ? 5 : fs;
                    }
                }
                else if (base->type & 0x02000018) {
                    rate = ccGetItemTradeRate(npcTradeRateTbl[base->id >= 145 && base->id < 154 ? base->id - 109 : base->id - 30], ca, id);
                }
                return count * pr * rate;
            }

            // Would the partner take give[] for the offer in row (TradeSubMenu's checks)?
            bool PcTradeTakes(ccChar* t, ccItemList* tsil, int tf, int row, int get, int getn, const int* give, const int* count)
            {
                if (tf) { // (a fixed trade: each item they want, as many)
                    ccItemList* il = &tsil[row * 4] + 1;
                    for (int i = 0; i < 3; i++) {
                        if (il[i].category < 0 || il[i].id < 0 || il[i].num <= 0) {
                            continue;
                        }
                        bool met = false;
                        for (int j = 0; j < 3; j++) {
                            met = met || (give[j] == ((il[i].category << 16) | (il[i].id & 0xFFFF)) && il[i].num <= count[j]);
                        }
                        if (!met) {
                            return false;
                        }
                    }
                    return true;
                }
                if (PC_NetTradeList(t)) {
                    return give[0] >= 0 || give[1] >= 0 || give[2] >= 0; // (another player decides for themselves)
                }
                int offered = 0;
                for (int j = 0; j < 3; j++) {
                    if (give[j] >= 0 && give[j] != get) {
                        offered += PcTradeWorth(t, give[j], count[j], 1);
                    }
                }
                return PcTradeWorth(t, get, getn, 0) <= offered;
            }
        } // namespace

        // game.trade: the partner and their offers while the trade's lists wait for a choice (TradeMenu's
        // step 3: what Kite wants; TradeSubMenu's: what he gives). 0 when not.
        int PC_UiTradeFill(int* stage, ccChar** partner, int* codes, int* counts, int* worths, int (*needs)[3][2], int* fixed)
        {
            if (!ccMenu || !saveData) {
                return 0;
            }
            int t = ccMenu->CheckMenuType();
            if (!((t == 48 || t == 49) && ccMenu->proccess == 3 && cmndTargetPrev)) {
                return 0;
            }
            int tf;
            ccItemList* tsil = PcTradeList(cmndTargetPrev, &tf);
            if (!tsil) {
                return 0;
            }
            short ts[16];
            int n = PcTradeSlots(cmndTargetPrev, tsil, tf, ts);
            for (int k = 0; k < n; k++) {
                ccItemList* il = tf ? &tsil[ts[k] * 4] : &tsil[ts[k]];
                codes[k] = (il->category << 16) | (il->id & 0xFFFF);
                counts[k] = il->num;
                worths[k] = tf ? 0 : PcTradeWorth(cmndTargetPrev, codes[k], il->num, 0);
                for (int i = 0; i < 3; i++) {
                    ccItemList* w = tf ? &il[i + 1] : 0;
                    needs[k][i][0] = w && w->category >= 0 && w->id >= 0 && w->num > 0 ? ((w->category << 16) | (w->id & 0xFFFF)) : -1;
                    needs[k][i][1] = w ? w->num : 0;
                }
            }
            *stage = t == 48 ? 1 : 2;
            *partner = cmndTargetPrev;
            *fixed = tf;
            return n;
        }

        // What one of Kite's items is worth to the trade's partner now (game.trade.items' value).
        int PC_UiTradeWorth(int code)
        {
            return cmndTargetPrev && cmndTargetPrev->base ? PcTradeWorth(cmndTargetPrev, code, 1, 1) : 0;
        }

        // menu.act("trade"): the offer the partner shows (get) for Kite's give[] (up to three kinds), from
        // the list of what they offer (or the offer's list, for the same item).
        const char* PC_UiTradeStart(int get, const int* give, const int* count)
        {
            int t = ccMenu ? ccMenu->CheckMenuType() : -1;
            if (!((t == 48 || t == 49) && ccMenu->proccess == 3 && cmndTargetPrev) || g_pc_trade.phase) {
                return g_pc_trade.phase ? "busy" : "not now";
            }
            int tf;
            ccItemList* tsil = PcTradeList(cmndTargetPrev, &tf);
            short ts[16];
            int n = tsil ? PcTradeSlots(cmndTargetPrev, tsil, tf, ts) : 0;
            int row = -1, getn = 0;
            for (int k = 0; k < n; k++) {
                ccItemList* il = tf ? &tsil[ts[k] * 4] : &tsil[ts[k]];
                if (((il->category << 16) | (il->id & 0xFFFF)) == get) {
                    row = ts[k];
                    getn = il->num;
                }
            }
            if (row < 0) {
                return "they don't offer that";
            }
            if (t == 49 && ccMenu->drainItem[0] != get) {
                return "another offer is open";
            }
            int kinds = 0;
            for (int j = 0; j < 3; j++) {
                if (give[j] < 0) {
                    continue;
                }
                kinds++;
                if ((give[j] >> 16) == 15 || count[j] < 1 || saveData->GetItemNum(0, give[j] >> 16, give[j] & 0xFFFF) < count[j]) {
                    return (give[j] >> 16) == 15 ? "can't trade that" : "Kite hasn't that many";
                }
            }
            if (!kinds) {
                return "nothing offered";
            }
            if (!PcTradeTakes(cmndTargetPrev, tsil, tf, row, get, getn, give, count)) {
                return "not enough";
            }
            g_pc_trade.phase = t == 48 ? 1 : 2;
            g_pc_trade.get = get;
            for (int j = 0; j < 3; j++) {
                g_pc_trade.give[j] = give[j];
                g_pc_trade.count[j] = give[j] >= 0 ? count[j] : 0;
            }
            return 0;
        }

        // menu.act("present"): Kite's item x count to the party member, from the present list.
        const char* PC_UiPresentStart(int code, int count)
        {
            int t = ccMenu ? ccMenu->CheckMenuType() : -1;
            if (t != 50 || ccMenu->proccess != 1 || !cmndTargetPrev || g_pc_trade.phase) {
                return g_pc_trade.phase ? "busy" : "not now";
            }
            int have = saveData->GetItemNum(0, code >> 16, code & 0xFFFF);
            if ((code >> 16) == 15 || count < 1 || have < count) {
                return (code >> 16) == 15 ? "can't give that" : have <= 0 ? "Kite has none" : "Kite hasn't that many";
            }
            g_pc_trade.phase = 11;
            g_pc_trade.get = code;
            g_pc_trade.count[0] = count;
            return 0;
        }

        void PC_UiTradeCancel()
        {
            g_pc_trade.phase = 0;
        }

        // game.grunty (request 36.5): the Grunty being fed and the foods Kite has (key items 26-41, each
        // with what it does: foodTbl), while the feeding list waits for a choice (BreedingMenu's step 1).
        int PC_UiGruntyFill(ccChar * *who, short* growth, int* foods, int* counts, short (*effects)[6])
        {
            if (!ccMenu || !saveData || ccMenu->CheckMenuType() != 56 || ccMenu->proccess != 1 || !cmndTargetPrev) {
                return -1;
            }
            ccPGuso* pg = (ccPGuso*)cmndTargetPrev;
            growth[0] = pg->grow.level;
            growth[1] = pg->grow.size;
            growth[2] = pg->grow.smell;
            growth[3] = pg->grow.crooked;
            growth[4] = pg->grow.cruel;
            growth[5] = pg->grow.iq;
            growth[6] = pg->grow.pure;
            growth[7] = (short)pg->grow.foodNum;
            *who = cmndTargetPrev;
            char* imp = saveData->GetImpItemList();
            int n = 0;
            for (int i = 26; i < 42; i++) {
                if (imp[i] > 0) {
                    foods[n] = i;
                    counts[n] = imp[i];
                    FOOD_PARAM* f = &foodTbl[i - 26];
                    effects[n][0] = f->size, effects[n][1] = f->smell, effects[n][2] = f->crooked;
                    effects[n][3] = f->cruel, effects[n][4] = f->iq, effects[n][5] = f->pure;
                    n++;
                }
            }
            return n;
        }

        // menu.act("grunty_feed"): food (key item 26-41) x count, from the feeding list.
        const char* PC_UiFeedStart(int food, int count)
        {
            if (!ccMenu || ccMenu->CheckMenuType() != 56 || ccMenu->proccess != 1 || !cmndTargetPrev || g_pc_trade.phase) {
                return g_pc_trade.phase ? "busy" : "not now";
            }
            char* imp = saveData->GetImpItemList();
            if (food < 26 || food >= 42) {
                return "not a food";
            }
            if (count < 1 || imp[food] < count) {
                return imp[food] <= 0 ? "Kite has none" : "Kite hasn't that many";
            }
            g_pc_trade.phase = 21;
            g_pc_trade.get = food;
            g_pc_trade.count[0] = count;
            return 0;
        }

        static void PcTradeEnd(int ok, const char* why)
        {
            if (g_pc_trade.phase) {
                g_pc_trade.phase = 0;
                PC_UiFlowEnd(ok, why);
            }
        }

        void ccMenuCtrl::TradeMenu()
        {
            ccMenuList* ml;
            int i;
            short ts[16];
            int isn;
            int tsn;
            ccItemList* isil;
            ccItemList* tsil = nullptr;
            ccItemList* il;
            int tf;
            ccCharBaseParam* base;
            ccMsgData m;

            ml = &menuList[menu];
            isn = 0;
            tsn = 0;
            tf = 0;
            isil = saveData->GetItemList(0);
            il = isil;
            for (i = 0; i < 40; il++, i++) {
                if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                    isn++;
                }
            }

            if (!cmndTargetPrev) {
                proccess = 100;
            }
            else {
                base = BaseOf(cmndTargetPrev);
                if (PC_NetTradeList(cmndTargetPrev)) { // another player's own items
                    tsil = PC_NetTradeList(cmndTargetPrev);
                }
                else
                    if (base->type & 4) {
                    tsil = saveData->GetSpcTradeList(base->id - 1);
                }
                else if (base->type & 0x02000018) {
                    if (base->id >= 66 && base->id < 80) {
                        tsil = tpcTradeListVol()[base->id - 66][0];
                        tf = 1;
                    }
                    else {
                        tsil = saveData->GetNpcTradeList(base->id);
                    }
                }

                if (!tf) {
                    il = tsil;
                    for (i = 0; i < 16; il++, i++) {
                        ts[i] = -1;
                        if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                            ts[tsn] = i;
                            tsn++;
                        }
                    }
                }
                else {
                    for (i = 0; i < std::ssize(ts); i++) {
                        ts[i] = -1;
                        if (i < 3) {
                            il = &tsil[i * 4];
                            if (il->category >= 0 && il->category != 15 && il->id >= 0 && TpcTradeSW(saveData, base->id - 66, i)) {
                                ts[tsn] = i;
                                tsn++;
                            }
                        }
                    }
                }
            }

            switch (proccess) {
            case 0:
                talkTradeFlag = 1;
                ml->disp = 4;
                if (isn == 0) {
                    proccess = 20;
                    break;
                }
                if (tsn == 0) {
                    proccess = 30;
                    break;
                }

                if (ml->index == 0) {
                    temp[0] = 0;
                    temp[1] = 0;
                    temp[2] = 0;
                    temp[3] = 0;
                    temp[4] = 0;
                    temp[5] = 0;
                    temp[6] = 0;
                    temp[7] = 0;
                    drainItem[0] = -1;
                    drainItem[1] = -1;
                    drainItem[2] = -1;
                    drainItem[3] = -1;
                    OpenInfo2(ccKanjiStrSeparate(tradeMenuHelp[0], 0), ccKanjiStrSeparate(tradeMenuHelp[0], 1));
                }

                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                ml->my = 0;
                ml->y = 0;
                exceptionDisp = 0;
                proccess++;
                break;
            case 1:
                if (ml->index == 0) {
                    if (ccMsg->Check()) {
                        ccMsg->Close();
                        waitCount = 0;
                        ml->index = 1;
                        proccess++;
                    }
                    break;
                }

                waitCount = 6;
                proccess++;
                break;
            case 2:
                if (PC_MenuWait(waitCount) > 6) {
                    ml->my = tsn;
                    if (tsn < 8) {
                        ml->y = tsn;
                    }
                    else {
                        ml->y = 8;
                    }

                    menuStatus = 1;
                    exceptionDisp = 1;
                    menuWindow->InitCursol(0);
                    menuWindowPr->InitCursol(0);
                    proccess++;
                }
                break;
            case 3:
            {
                char why[96];

                if (PC_NetTradeRefused(why)) { // the other player turned the trade down
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ccMsg->OpenInfo(why, 0, 0, 0, -1, -1);
                    proccess = 31;
                    break;
                }
            }
                if (g_pc_trade.phase == 1) { // (a mod's menu.act("trade"): this offer, as OK on it)
                    for (int k = 0; k < tsn; k++) {
                        il = tf ? &tsil[ts[k] * 4] : &tsil[ts[k]];
                        if (((il->category << 16) | (il->id & 0xFFFF)) == g_pc_trade.get) {
                            temp[4] = k;
                        }
                    }
                    il = tf ? &tsil[ts[temp[4]] * 4] : &tsil[ts[temp[4]]];
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    drainItem[0] = (il->category << 16) | (il->id & 0xFFFF);
                    temp[0] = il->num;
                    menuStatus = 3;
                    ml->index = 0;
                    g_pc_trade.phase = 2;
                    ChangeMenu(49);
                    break;
                }
                ml->select = temp[4];
                ml->dy = temp[5];
                SelectScr(0, 0, 0);
                temp[4] = ml->select;
                temp[5] = ml->dy;
                if (tf) {
                    il = &tsil[ts[temp[4]] * 4];
                }
                else {
                    il = &tsil[ts[temp[4]]];
                }

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 100;
                }
                else if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    drainItem[0] = (il->category << 16) | (il->id & 0xFFFF);
                    temp[0] = il->num;
                    menuStatus = 3;
                    ml->index = 0;
                    ChangeMenu(kMenuTradeSub);
                    break;
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            case 20:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                ccMsg->OpenInfo(ccKanjiStrSeparate(tradeMenuHelp[3], 0), 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 21:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 30:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                ccMsg->OpenInfo(ccKanjiStrSeparate(tradeMenuHelp[3], 0), 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 31:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 40:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                OpenInfo2(ccKanjiStrSeparate(tradeMenuHelp[4], 0), ccKanjiStrSeparate(tradeMenuHelp[4], 1));
                proccess++;
                break;
            case 41:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 100:
                menuStatus = 3;
                bgStatus = 3;
                ml->index = 0;
                exceptionDisp = 0;
                {
                    int opened = PC_NetTradeList(cmndTargetPrev) != 0; // by itself (gamectrl.cpp): nothing to go back to

                    ccChangeCmndTarget(cmndTargetPrev);
                    if (mode == 1 && still == 1) {
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                    }

                    if (opened) {
                        PC_NetTradeClosed();
                        CloseMenu();
                    }
                    else {
                        BackMenu();
                    }
                }
                break;
            }
        }

        void ccMenuCtrl::TradeSubMenu()
        {
            ccMenuList* ml;
            int i;
            short is[40];
            short ts[16];
            int isn;
            int tsn;
            ccItemList* isil;
            ccItemList* tsil = nullptr;
            ccItemList* il;
            int tf;

            ml = &menuList[menu];
            isn = 0;
            tsn = 0;
            tf = 0;
            isil = saveData->GetItemList(0);
            il = isil;
            for (i = 0; i < std::ssize(is); i++) {
                is[i] = -1;
                if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                    is[isn] = i;
                    isn++;
                }

                il++;
            }

            if (!cmndTargetPrev) {
                proccess = 100;
            }
            else {
                ccCharBaseParam* base;

                base = BaseOf(cmndTargetPrev);
                if (PC_NetTradeList(cmndTargetPrev)) { // another player's own items
                    tsil = PC_NetTradeList(cmndTargetPrev);
                }
                else
                    if (base->type & 4) {
                    tsil = saveData->GetSpcTradeList(base->id - 1);
                }
                else if (base->type & 0x02000018) {
                    if (base->id >= 66 && base->id < 80) {
                        tsil = tpcTradeListVol()[base->id - 66][0];
                        tf = 1;
                    }
                    else {
                        tsil = saveData->GetNpcTradeList(base->id);
                    }
                }

                if (!tf) {
                    il = tsil;
                    for (i = 0; i < std::ssize(ts); i++) {
                        ts[i] = -1;
                        if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                            ts[tsn] = i;
                            tsn++;
                        }

                        il++;
                    }
                }
                else {
                    for (i = 0; i < std::ssize(ts); i++) {
                        ts[i] = -1;
                        if (i < 3) {
                            il = &tsil[i * 4];
                            if (il->category >= 0 && il->category != 15 && il->id >= 0 && TpcTradeSW(saveData, base->id - 66, i)) {
                                ts[tsn] = i;
                                tsn++;
                            }
                        }
                    }
                }
            }

            switch (proccess) {
            case 0:
                ml->disp = 4;
                if (ml->index == 0) {
                    OpenInfo3(ccKanjiStrSeparate(tradeMenuHelp[1], 0), ccKanjiStrSeparate(tradeMenuHelp[1], 1), ccKanjiStrSeparate(tradeMenuHelp[1], 2), -1, -1);
                }

                ml->my = 0;
                ml->y = 0;
                exceptionDisp = 0;
                proccess++;
                break;
            case 1:
                if (ml->index == 0) {
                    if (ccMsg->Check()) {
                        ccMsg->Close();
                        waitCount = 0;
                        ml->index = 1;
                        proccess++;
                    }
                    break;
                }

                waitCount = 6;
                proccess++;
                break;
            case 2:
                if (PC_MenuWait(waitCount) > 6) {
                    ml->my = isn;
                    if (isn < 8) {
                        ml->y = isn;
                    }
                    else {
                        ml->y = 8;
                    }

                    menuStatus = 1;
                    exceptionDisp = 2;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 3:
                if (g_pc_trade.phase == 2) { // (a mod's menu.act("trade"): its offer, taken as enough)
                    for (int j = 0; j < 3; j++) {
                        drainItem[j + 1] = g_pc_trade.give[j];
                        temp[j + 1] = g_pc_trade.give[j] >= 0 ? g_pc_trade.count[j] : 0;
                    }
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccSeOn(18);
                    menuStatus = 3;
                    g_pc_trade.phase = 3;
                    proccess++;
                    break;
                }
                ml->select = temp[6];
                ml->dy = temp[7];
                SelectScr(0, 0, 0);
                temp[6] = ml->select;
                temp[7] = ml->dy;
                il = &isil[is[temp[6]]];
                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }

                i = 0;
                if (ccSys->pad[0].repeat & saveData->assignPADcancel) {
                    i = saveData->assignPADcancel;
                }

                if (ccSys->pad[0].repeat & saveData->assignPADok) {
                    i = saveData->assignPADok;
                }

                if (i == saveData->assignPADcancel) {
                    int in;
                    int cf;

                    in = (il->category << 16) | (il->id & 0xFFFF);
                    cf = 0;
                    if (drainItem[1] == in) {
                        cf = 1;
                        temp[1]--;
                        if (temp[1] <= 0) {
                            drainItem[1] = -1;
                            temp[1] = 0;
                        }
                    }
                    else if (drainItem[2] == in) {
                        cf = 1;
                        temp[2]--;
                        if (temp[2] <= 0) {
                            drainItem[2] = -1;
                            temp[2] = 0;
                        }
                    }
                    else if (drainItem[3] == in) {
                        cf = 1;
                        temp[3]--;
                        if (temp[3] <= 0) {
                            drainItem[3] = -1;
                            temp[3] = 0;
                        }
                    }
                    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
                        cf = 1;
                        proccess = 100;
                    }

                    if (cf) {
                        menuWindow->InitCursol(1);
                        menuWindowPr->InitCursol(1);
                        ccSeOn(19);
                    }
                }
                else if (i == saveData->assignPADok) {
                    int cf;

                    cf = 0;
                    if (tf) {
                        int n;
                        int j;
                        int ca;
                        int id;

                        il = &tsil[ts[temp[4]] * 4] + 1;
                        n = 0;
                        for (i = 0; i < 3; i++) {
                            if (il[i].category < 0 || il[i].id < 0 || il[i].num <= 0) {
                                n++;
                            }
                            else {
                                for (j = 0; j < 3; j++) {
                                    ca = drainItem[j + 1] >> 16;
                                    id = drainItem[j + 1] & 0xFFFF;
                                    if (ca == il[i].category && id == il[i].id && il[i].num <= temp[j + 1]) {
                                        n++;
                                        break;
                                    }
                                }
                            }
                        }

                        if (n >= 3) {
                            if (ccSys->pad[0].push & saveData->assignPADok) {
                                menuWindow->InitCursol(1);
                                menuWindowPr->InitCursol(1);
                                ccSeOn(18);
                                menuStatus = 3;
                                proccess++;
                                break;
                            }

                            cf = -1;
                        }
                        else {
                            cf++;
                        }
                    }
                    else {
                        int rate0;
                        int rate1;
                        int rate2;
                        int rate3;
                        int pr0;
                        int pr1;
                        int pr2;
                        int pr3;
                        ccCharBaseParam* base;
                        int fs;
                        int id;

                        rate0 = 10;
                        rate1 = 10;
                        rate2 = 10;
                        rate3 = 10;
                        pr0 = temp[0] * ccGetItemPrice(drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                        pr1 = 0;
                        pr2 = 0;
                        pr3 = 0;
                        if (drainItem[1] != drainItem[0]) {
                            pr1 = temp[1] * ccGetItemPrice(drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                        }

                        if (drainItem[2] != drainItem[0]) {
                            pr2 = temp[2] * ccGetItemPrice(drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                        }

                        if (drainItem[3] != drainItem[0]) {
                            pr3 = temp[3] * ccGetItemPrice(drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                        }

                        if ((cmndTargetPrev->base->type & 4) && cmndTargetPrev->base->id == 1) {
                            if ((drainItem[1] >> 16) == 14 && (drainItem[1] & 0xFFFF) == 10) {
                                pr1 = temp[1] * 50000;
                            }

                            if ((drainItem[2] >> 16) == 14 && (drainItem[2] & 0xFFFF) == 10) {
                                pr2 = temp[2] * 50000;
                            }

                            if ((drainItem[3] >> 16) == 14 && (drainItem[3] & 0xFFFF) == 10) {
                                pr3 = temp[3] * 50000;
                            }
                        }

                        if (cmndTargetPrev) {
                            base = BaseOf(cmndTargetPrev);
                            if (base->type & 4) {
                                rate0 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                                rate1 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                                rate2 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                                rate3 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                                fs = ((ccSpcParam*)cmndTargetPrev->personality)->friendship / 200;
                                if (fs > 5) {
                                    fs = 5;
                                }

                                rate1 += fs;
                                rate2 += fs;
                                rate3 += fs;
                            }
                            else if (base->type & 0x02000018) {
                                id = saveData->GetNpcTradeIndex(base->id);

                                rate0 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                                rate1 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                                rate2 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                                rate3 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                            }
                        }

                        pr0 *= rate0;
                        pr1 *= rate1;
                        pr2 *= rate2;
                        pr3 *= rate3;
                        // Another player decides for themselves: one item offered will do (the marks still
                        // show the game's own rating).
                        if (pr0 <= pr1 + pr2 + pr3 || (PC_NetTradeList(cmndTargetPrev) && drainItem[1] >= 0)) {
                            if (ccSys->pad[0].push & saveData->assignPADok) {
                                menuWindow->InitCursol(1);
                                menuWindowPr->InitCursol(1);
                                ccSeOn(18);
                                menuStatus = 3;
                                proccess++;
                                break;
                            }

                            cf = -1;
                        }
                        else {
                            cf++;
                        }
                    }

#ifdef PC_PORT
                    if (cf >= 0 && PC_ItemRefused(isil[is[temp[6]]].category, isil[is[temp[6]]].id)) {
                        cf = -2; // (locked by a UI mod: not offered)
                    }
#endif
                    if (cf >= 0) {
                        int in;

                        il = &isil[is[temp[6]]];
                        in = (il->category << 16) | (il->id & 0xFFFF);
                        if (drainItem[1] == in) {
                            if (temp[1] < il->num) {
                                temp[1]++;
                                cf++;
                            }
                        }
                        else if (drainItem[2] == in) {
                            if (temp[2] < il->num) {
                                temp[2]++;
                                cf++;
                            }
                        }
                        else if (drainItem[3] == in) {
                            if (temp[3] < il->num) {
                                temp[3]++;
                                cf++;
                            }
                        }
                        else if (drainItem[1] == -1) {
                            drainItem[1] = in;
                            temp[1] = 1;
                            cf++;
                        }
                        else if (drainItem[2] == -1) {
                            drainItem[2] = in;
                            temp[2] = 1;
                            cf++;
                        }
                        else if (drainItem[3] == -1) {
                            drainItem[3] = in;
                            temp[3] = 1;
                            cf++;
                        }

                        if (cf >= 2) {
                            menuWindow->InitCursol(1);
                            menuWindowPr->InitCursol(1);
                            ccSeOn(18);
                        }
                    }
                }

                {
                    ccMsgData m;

                    il = &isil[is[temp[6]]];
                    m.emode = 0x100;
                    SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                    PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                    ccMsg->DispMsg(&m, 0);
                }
                break;
            case 4:
                if (menuStatus == 0) {
                    exceptionDisp = 3;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->x = 6;
                    ml->y = 2;
                    ml->select = 0;
                    waitCount = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    OpenInfo1(ccKanjiStrSeparate(tradeMenuHelp[2], 0));
                    proccess++;
                }
                break;
            case 5:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (g_pc_trade.phase == 3) { // (its question: Yes, the mod asked its own)
                    ml->select = 0;
                    i = saveData->assignPADok;
                    g_pc_trade.phase = 4;
                }
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 100;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess = 100;
                    }
                    else {
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 6:
                if (menuStatus == 0) {
                    int in0;
                    int in1;
                    int in2;
                    int in3;

                    in0 = saveData->GetItemNum(0, drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                    in1 = saveData->GetItemNum(0, drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                    in2 = saveData->GetItemNum(0, drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                    in3 = saveData->GetItemNum(0, drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                    if (in0 + temp[0] > 99) {
                        PcTradeEnd(0, "too many");
                        ml->index = 0;
                        waitCount = 5;
                        proccess = 40;
                        break;
                    }

                    if (saveData->GetItemSlot(0) < 0 && in0 <= 0 && (in1 == 0 || in1 - temp[1] > 0) && (in2 == 0 || in2 - temp[2] > 0)
                        && (in3 == 0 || in3 - temp[3] > 0)) {
                        PcTradeEnd(0, "Kite's items full");
                        ml->index = 0;
                        waitCount = 4;
                        proccess = 40;
                        break;
                    }

                    if (PC_NetTradeList(cmndTargetPrev)) { // another player: the offer is theirs to accept
                        PC_NetTradePropose(drainItem.data(), temp); // (drainItem: four slots, menu.cpp resizes it)
                        PcTradeEnd(1, 0); // (offered: the other player's answer comes as the game's notice)
                        waitCount = 0;
                        proccess = 60;
                        break;
                    }
                    if (drainItem[1] >= 0) {
                        saveData->DelItem(0, drainItem[1] >> 16, drainItem[1] & 0xFFFF, temp[1]);
                    }

                    if (drainItem[2] >= 0) {
                        saveData->DelItem(0, drainItem[2] >> 16, drainItem[2] & 0xFFFF, temp[2]);
                    }

                    if (drainItem[3] >= 0) {
                        saveData->DelItem(0, drainItem[3] >> 16, drainItem[3] & 0xFFFF, temp[3]);
                    }

                    saveData->AddItem(0, drainItem[0] >> 16, drainItem[0] & 0xFFFF, temp[0]);
                    ccSeOn(74);
                    PcTradeEnd(1, 0);
                    AddTradeCount(CharBaseType(cmndTargetPrev), CharBaseIdNoCSE(cmndTargetPrev));
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    {
                        ccCharBaseParam* base;
                        char str[39];

                        base = BaseOf(cmndTargetPrev);
                        if (base->type & 4) {
                            saveData->DelSpcTradeList(base->id - 1, ts[temp[4]]);
                        }
                        else if (base->type & 0x02000018) {
                            if (!tf) {
                                saveData->DelNpcTradeList(base->id, ts[temp[4]]);
                            }
                            else {
                                SetTpcTradeSW(saveData, base->id - 66, ts[temp[4]], 0);
                            }
                        }

                        imoq::CopyText(str, ccKanjiStrSeparate(getItemMenuStr, 0));
                        imoq::AppendText(str, "#G");
                        imoq::AppendText(str, ccGetItemName(drainItem[0] >> 16, drainItem[0] & 0xFFFF));
                        imoq::AppendText(str, "#W!");
                        ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                    }

                    proccess++;
                }
                break;
            case 7:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    ml->index = 0;
                    if (cmndTargetPrev->base->type & 4) {
                        bgStatus = 1;
                        waitCount = 0;
                        proccess++;
                    }
                    else {
                        CloseMenu();
                    }
                }
                break;
            case 8:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess = 10;
                }
                break;
            case 10:
                // A party member returns offered gifts with thanks
                for (int i = 1; i <= 3; i++) {
                    int ca;
                    int in;
                    char str[64];

                    if (drainItem[i] >= 0) {
                        ca = drainItem[i] >> 16;
                        if (ca == 12) {
                            in = drainItem[i] & 0xFFFF;
                            AddSpcItem(cmndTargetPrev, ca, in, temp[i], 1);
                            imoq::CopyText(str, CharBaseName(cmndTargetPrev));
                            imoq::AppendText(str, ccKanjiStrSeparate(presentMenuHelp[5], 0));
                            imoq::AppendText(str, "#G");
                            imoq::AppendText(str, ccGetItemName(drainItem[i] >> 16, drainItem[i] & 0xFFFF));
                            imoq::AppendText(str, "#W.");
                            ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                            ccSeOn(92);
                            drainItem[i] = -1;
                            proccess++;
                            break;
                        }
                    }
                }

                if (proccess == 10) {
                    proccess = 15;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess = 10;
                }
                break;
            case 15: {
                int ix;

                ix = 0;
                for (int i = 1; i <= 3; i++) {
                    int ca;
                    int in;

                    if (drainItem[i] >= 0) {
                        ca = drainItem[i] >> 16;
                        in = drainItem[i] & 0xFFFF;
                        if (ca >= 0 && ca < 10 && 0 < ccGetItemPrice(ca, in)) {
                            ix = i;
                            break;
                        }
                    }
                }

                if (ix) {
                    if (AddSpcItem(cmndTargetPrev, drainItem[ix] >> 16, drainItem[ix] & 0xFFFF, temp[ix], 1) == 1) {
                        char str[64];

                        imoq::CopyText(str, CharBaseName(cmndTargetPrev));
                        imoq::AppendText(str, ccKanjiStrSeparate(presentMenuHelp[4], 0));
                        imoq::AppendText(str, "#G");
                        imoq::AppendText(str, ccGetItemName(drainItem[ix] >> 16, drainItem[ix] & 0xFFFF));
                        imoq::AppendText(str, "#W.");
                        ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                        drainItem[ix] = -1;
                        proccess++;
                    }
                    else {
                        drainItem[ix] = -1;
                    }
                }
                else {
                    proccess = 19;
                }
                break;
            }
            case 16:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 17:
                if (PC_MenuWait(waitCount) > 8) {
                    proccess = 15;
                }
                break;
            case 19:
                for (int i = 1; i <= 3; i++) {
                    if (drainItem[i] >= 0) {
                        AddSpcItem(cmndTargetPrev, drainItem[i] >> 16, drainItem[i] & 0xFFFF, temp[i], 1);
                    }
                }

                cmndTargetFix = 0;
                if (cmndTargetPrev) {
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                }

                CloseMenu();
                break;
            case 20:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                ccMsg->OpenInfo(ccKanjiStrSeparate(tradeMenuHelp[3], 0), 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 21:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 30:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                ccMsg->OpenInfo(ccKanjiStrSeparate(tradeMenuHelp[3], 0), 0, 0, 0, -1, -1);
                proccess++;
                break;
            case 31:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 40:
                bgStatus = 1;
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                {
                    const char* strw;

                    strw = tradeMenuHelp[waitCount];
                    if (*ccKanjiStrSeparate(strw, 2) == 0) {
                        OpenInfo2(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1));
                    }
                    else {
                        OpenInfo3(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1), ccKanjiStrSeparate(strw, 2), -1, -1);
                    }
                }

                waitCount = 0;
                proccess++;
                break;
            case 41:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 60: { // another player's answer to the offer (port/game/net_trade.cpp)
                char str[96];
                int r = PC_NetTradeResult(str);

                if (r == 0) {
                    if (waitCount++ == 0) {
                        ml->disp = 4;
                        OpenInfo1(str);
                    }
                }
                else {
                    if (waitCount) {
                        ccMsg->Close();
                    }

                    if (r == 1) { // ours made too: as the game's own trade ends
                        ccSeOn(74);
                        strcpy(str, ccKanjiStrSeparate(getItemMenuStr, 0));
                        strcat(str, "#G");
                        strcat(str, ccGetItemName(drainItem[0] >> 16, drainItem[0] & 0xFFFF));
                        strcat(str, "#W!");
                    }

                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                    proccess = 61;
                }
                break;
            }
            case 61:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    proccess = 100;
                }
                break;
            case 100:
                menuStatus = 3;
                bgStatus = 3;
                ml->index = 0;
                exceptionDisp = 0;
                if (PC_NetTradeList(cmndTargetPrev)) {
                    // Opened by itself (gamectrl.cpp: no menu to go back to).
                    PC_NetTradeClosed();
                    ccChangeCmndTarget(cmndTargetPrev);
                    if (mode == 1 && still == 1) {
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                    }

                    CloseMenu();
                    break;
                }
                ccChangeCmndTarget(cmndTargetPrev);
                if (mode == 1 && still == 1) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                }

                ml->prev = menuList[ml->prev].prev;
                BackMenu();
                break;
            }
        }

        // Deal rating: 0..4 marks from prices, trade rates and friendship
        void ccMenuCtrl::TradeMenuDisp()
        {
            ccItemList* il;
            char str[177];
            int i;
            float x;
            float y;
            int isn;
            short is[40];
            ccItemList* isil;
            int tf;
            int tsn;
            short ts[16];
            ccItemList* tsil = nullptr;

            // Unused
            font->SetType(1);
            font->ctrl |= 0x10;
            font->SetColor(7);
            font->SetAlpha(alpha);
            isn = 0;
            isil = saveData->GetItemList(0);
            il = isil;
            for (i = 0; i < 40; ++i) {
                is[i] = -1;
                if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                    is[isn] = i;
                    isn++;
                }

                il++;
            }

            tf = 0;
            tsn = 0;
            if (cmndTargetPrev) {
                {
                    ccCharBaseParam* base;

                    base = cmndTargetPrev->base;
                    if (PC_NetTradeList(cmndTargetPrev)) { // another player's own items (as TradeMenu)
                        tsil = PC_NetTradeList(cmndTargetPrev);
                    }
                    else
                        if (base->type & 4) {
                        tsil = saveData->GetSpcTradeList(base->id - 1);
                    }
                    else if (base->type & 0x02000018) {
                        if (base->id >= 66 && base->id < 80) {
                            tsil = tpcTradeListVol()[base->id - 66][0];
                            tf = 1;
                        }
                        else {
                            tsil = saveData->GetNpcTradeList(base->id);
                        }
                    }

                    if (!tf) {
                        il = tsil;
                        for (i = 0; i < std::ssize(ts); i++) {
                            ts[i] = -1;
                            if (il->category >= 0 && il->category != 15 && il->id >= 0) {
                                ts[tsn] = i;
                                tsn++;
                            }

                            il++;
                        }
                    }
                    else {
                        for (i = 0; i < std::ssize(ts); i++) {
                            ts[i] = -1;
                            if (i < 3) {
                                il = &tsil[i * 4];
                                if (il->category >= 0 && il->category != 15 && il->id >= 0 && TpcTradeSW(saveData, base->id - 66, i)) {
                                    ts[tsn] = i;
                                    tsn++;
                                }
                            }
                        }
                    }
                }

                imoq::CopyText(str, tradeMenuStr);
                ccKanjiStrcat(str, NameOf(cmndTargetPrev), 16);
                ccKanjiStrcat(str, NameOf(plw.pw), 16);
                if (drainItem[0] < 0) {
                    ccKanjiStrcat(str, 0, 16);
                }
                else {
                    ccKanjiStrcat(str, ccGetItemName(drainItem[0] >> 16, drainItem[0] & 0xFFFF), 16);
                }

                if (drainItem[1] < 0) {
                    ccKanjiStrcat(str, 0, 16);
                }
                else {
                    ccKanjiStrcat(str, ccGetItemName(drainItem[1] >> 16, drainItem[1] & 0xFFFF), 16);
                }

                if (drainItem[2] < 0) {
                    ccKanjiStrcat(str, 0, 16);
                }
                else {
                    ccKanjiStrcat(str, ccGetItemName(drainItem[2] >> 16, drainItem[2] & 0xFFFF), 16);
                }

                if (drainItem[3] < 0) {
                    ccKanjiStrcat(str, 0, 16);
                }
                else {
                    ccKanjiStrcat(str, ccGetItemName(drainItem[3] >> 16, drainItem[3] & 0xFFFF), 16);
                }

                settingKanji[0]->Extract(str);
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[0]->SetColor(7);
                settingKanji[0]->SetAlpha(alpha);
                x = 24.0f;
                y = 24.0f;
                menuWindow->SetColor(7);
                menuWindow->SetAlpha(alpha);
                menuWindow->SetPos(x + 16.0f, y);
                menuWindow->DispTarget(ccKanjiStrlen(cmndTargetPrev->base->name), 0);
                settingKanji[0]->SetPos(x + 41.0f, y + 6.0f);
                settingKanji[0]->MakePacket(2, 1);
                menuWindow->SetType(1);
                menuWindow->SetPos(x, y + 32.0f);
                menuWindow->DispSquare(11, 2, 0);
                if (drainItem[0] >= 0) {
                    settingKanji[0]->SetPos(x + 14.0f, y + 40.0f);
                    settingKanji[0]->MakePacket(4, 1);
                    font->SetPos((int)x + 140, (int)y + 40);
                    font->MakeNum(0, 2, temp[0]);
                }

                if (exceptionDisp < 3) {
                    if (exceptionDisp == 1) {
                        menuWindow->SetColor(7);
                    }
                    else {
                        menuWindow->SetColor(0);
                    }

                    menuWindow->SetAlpha(alpha);
                    menuWindow->SetPos(24.0f, 128.0f);
                    menuWindow->DispSquareSB(12, 8, temp[5], tsn, 0, 0);
                }

                x = 306.0f;
                y = 24.0f;
                menuWindow->SetColor(7);
                menuWindow->SetAlpha(alpha);
                menuWindow->SetPos(x + 16.0f, y);
                menuWindow->DispTarget(ccKanjiStrlen(plw.pw->base->name), 0);
                settingKanji[0]->SetPos(x + 41.0f, y + 6.0f);
                settingKanji[0]->MakePacket(3, 1);
                menuWindow->SetType(1);
                menuWindow->SetPos(x, y + 32.0f);
                menuWindow->DispSquare(11, 2, 0);
                if (drainItem[1] >= 0) {
                    il = &isil[is[temp[6]]];
                    if (il->category == (drainItem[1] >> 16) && il->id == (drainItem[1] & 0xFFFF) && exceptionDisp < 3) {
                        settingKanji[0]->SetColor(22);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(22);
                        font->SetAlpha(alpha);
                    }
                    else {
                        settingKanji[0]->SetColor(7);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(7);
                        font->SetAlpha(alpha);
                    }

                    settingKanji[0]->SetPos(x + 14.0f, y + 40.0f);
                    settingKanji[0]->MakePacket(5, 1);
                    font->SetPos((int)x + 140, (int)y + 40);
                    font->MakeNum(0, 2, temp[1]);
                }

                if (drainItem[2] >= 0) {
                    il = &isil[is[temp[6]]];
                    if (il->category == (drainItem[2] >> 16) && il->id == (drainItem[2] & 0xFFFF) && exceptionDisp < 3) {
                        settingKanji[0]->SetColor(22);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(22);
                        font->SetAlpha(alpha);
                    }
                    else {
                        settingKanji[0]->SetColor(7);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(7);
                        font->SetAlpha(alpha);
                    }

                    settingKanji[0]->SetPos(x + 14.0f, y + 58.0f);
                    settingKanji[0]->MakePacket(6, 1);
                    font->SetPos((int)x + 140, (int)y + 58);
                    font->MakeNum(0, 2, temp[2]);
                }

                if (drainItem[3] >= 0) {
                    il = &isil[is[temp[6]]];
                    if (il->category == (drainItem[3] >> 16) && il->id == (drainItem[3] & 0xFFFF) && exceptionDisp < 3) {
                        settingKanji[0]->SetColor(22);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(22);
                        font->SetAlpha(alpha);
                    }
                    else {
                        settingKanji[0]->SetColor(7);
                        settingKanji[0]->SetAlpha(alpha);
                        font->SetColor(7);
                        font->SetAlpha(alpha);
                    }

                    settingKanji[0]->SetPos(x + 14.0f, y + 76.0f);
                    settingKanji[0]->MakePacket(7, 1);
                    font->SetPos((int)x + 140, (int)y + 76);
                    font->MakeNum(0, 2, temp[3]);
                }

                settingKanji[0]->SetColor(7);
                settingKanji[0]->SetAlpha(alpha);
                font->SetColor(7);
                font->SetAlpha(alpha);
                if (exceptionDisp < 3) {
                    if (exceptionDisp == 2) {
                        menuWindow->SetColor(7);
                    }
                    else {
                        menuWindow->SetColor(0);
                    }

                    menuWindow->SetAlpha(alpha);
                    menuWindow->SetPos(278.0f, 128.0f);
                    menuWindow->DispSquareSB(12, 8, temp[7], isn, 0, 0);
                }

                int pr0;

                pr0 = 0;
                if (tf) {
                    int n;
                    int j;
                    int ca;
                    int id;

                    il = &tsil[ts[temp[4]] * 4] + 1;
                    n = 0;
                    for (i = 0; i < 3; ++i) {
                        if (il[i].category < 0 || il[i].id < 0 || il[i].num <= 0) {
                            n++;
                        }
                        else {
                            for (j = 0; j < 3; j++) {
                                ca = drainItem[j + 1] >> 16;
                                id = drainItem[j + 1] & 0xFFFF;
                                if (ca == il[i].category && id == il[i].id && il[i].num <= temp[j + 1]) {
                                    n++;
                                    pr0++;
                                    break;
                                }
                            }
                        }
                    }

                    if (n >= 3) {
                        pr0 = 4;
                    }
                }
                else {
                    int rate0;
                    int rate1;
                    int rate2;
                    int rate3;
                    int pr1;
                    int pr2;
                    int pr3;
                    ccCharBaseParam* base;
                    int fs;
                    int id;

                    rate0 = 10;
                    rate1 = 10;
                    rate2 = 10;
                    rate3 = 10;
                    pr0 = temp[0] * ccGetItemPrice(drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                    pr1 = 0;
                    pr2 = 0;
                    pr3 = 0;
                    if (drainItem[1] != drainItem[0]) {
                        pr1 = temp[1] * ccGetItemPrice(drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                    }

                    if (drainItem[2] != drainItem[0]) {
                        pr2 = temp[2] * ccGetItemPrice(drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                    }

                    if (drainItem[3] != drainItem[0]) {
                        pr3 = temp[3] * ccGetItemPrice(drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                    }

                    if ((cmndTargetPrev->base->type & 4) && cmndTargetPrev->base->id == 1) {
                        if ((drainItem[1] >> 16) == 14 && (drainItem[1] & 0xFFFF) == 10) {
                            pr1 = temp[1] * 50000;
                        }

                        if ((drainItem[2] >> 16) == 14 && (drainItem[2] & 0xFFFF) == 10) {
                            pr2 = temp[2] * 50000;
                        }

                        if ((drainItem[3] >> 16) == 14 && (drainItem[3] & 0xFFFF) == 10) {
                            pr3 = temp[3] * 50000;
                        }
                    }

                    if (cmndTargetPrev) {
                        base = cmndTargetPrev->base;
                        if (base->type & 4) {
                            rate0 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                            rate1 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                            rate2 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                            rate3 = ccGetItemTradeRate(spcTradeRateTbl[base->id - 1], drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                            fs = ((ccSpcParam*)cmndTargetPrev->personality)->friendship / 200;
                            if (fs > 5) {
                                fs = 5;
                            }

                            rate1 += fs;
                            rate2 += fs;
                            rate3 += fs;
                        }
                        else if (base->type & 0x02000018) {
                            id = saveData->GetNpcTradeIndex(base->id);

                            rate0 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[0] >> 16, drainItem[0] & 0xFFFF);
                            rate1 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[1] >> 16, drainItem[1] & 0xFFFF);
                            rate2 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[2] >> 16, drainItem[2] & 0xFFFF);
                            rate3 = ccGetItemTradeRate(npcTradeRateTbl[id], drainItem[3] >> 16, drainItem[3] & 0xFFFF);
                        }
                    }

                    pr0 *= rate0;
                    pr1 *= rate1;
                    pr2 *= rate2;
                    pr3 *= rate3;
                    if (pr0) {
                        pr0 = (pr1 + pr2 + pr3) * 4 / pr0;
                        if (pr0 > 4) {
                            pr0 = 4;
                        }
                    }
                }

                if (exceptionDisp == 3 || pr0 == 4 || (PC_NetTradeList(cmndTargetPrev) && drainItem[1] >= 0)) { // approval: see TradeSubMenu
                    menuWindow->SetColor(7);
                    settingKanji[0]->SetColor(7);
                }
                else {
                    menuWindow->SetColor(0);
                    settingKanji[0]->SetColor(0);
                }

                menuWindow->SetAlpha(alpha);
                settingKanji[0]->SetAlpha(alpha);
                menuWindow->SetPos(214.0f, 56.0f);
                menuWindow->DispSquare(4, 2, 0);
                settingKanji[0]->SetPos(228.0f, 72.0f);
                settingKanji[0]->MakePacket(1, 1);
                switch (pr0) {
                case 0:
                    settingKanji[0]->SetColor(0);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(225.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    break;
                case 1:
                    settingKanji[0]->SetClm(2, 0, 0, 1);
                    settingKanji[0]->SetColor(6);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(225.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(6, 0, 0, 1);
                    settingKanji[0]->SetColor(0);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(241.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(16, 0, 0, 1);
                    break;
                case 2:
                    settingKanji[0]->SetClm(4, 0, 0, 1);
                    settingKanji[0]->SetColor(6);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(225.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(4, 0, 0, 1);
                    settingKanji[0]->SetColor(0);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(257.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(16, 0, 0, 1);
                    break;
                case 3:
                    settingKanji[0]->SetClm(6, 0, 0, 1);
                    settingKanji[0]->SetColor(6);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(225.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(2, 0, 0, 1);
                    settingKanji[0]->SetColor(0);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(273.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    settingKanji[0]->SetClm(16, 0, 0, 1);
                    break;
                case 4:
                    settingKanji[0]->SetClm(8, 0, 0, 1);
                    settingKanji[0]->SetColor(6);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(225.0f, 92.0f);
                    settingKanji[0]->MakePacket(0, 1);
                    break;
                }

                int my;

                if (exceptionDisp < 3) {
                    font->SetType(1);
                    font->ctrl |= 0x10;
                    menuWindow->SetColor(7);
                    menuWindow->SetAlpha(alpha);
                    settingKanji[1]->kt = 0;
                    settingKanji[1]->SetClm(16, 0, 0, 1);
                    itemIcon->SetTexPos(0, 288, 9);
                    itemIcon->SetSize(14, 16);
                    x = 24.0f;
                    y = 144.0f;
                    my = 0;
                    str[0] = 0;
                    for (i = 0; i < tsn; ++i) {
                        if (i >= temp[5]) {
                            if (tf) {
                                il = &tsil[ts[i] * 4];
                            }
                            else {
                                il = &tsil[ts[i]];
                            }

                            if (il->category >= 0 && il->id >= 0) {
                                int in;

                                ccKanjiStrcat(str, ccGetItemName(il->category, il->id), 16);
                                if (exceptionDisp != 1) {
                                    settingKanji[1]->SetColor(0);
                                    itemIcon->SetColor(0);
                                    font->SetColor(0);
                                }
                                else {
                                    settingKanji[1]->SetColor(7);
                                    itemIcon->SetColor(7);
                                    font->SetColor(7);
                                }

                                settingKanji[1]->SetAlpha(alpha);
                                settingKanji[1]->SetPos(x + 28.0f, y + my * 20);
                                settingKanji[1]->MakePacket(my, 1);
                                itemIcon->SetAlpha(alpha);
                                itemIcon->SetPos(x + 12.0f, (y + (float)(my * 20)) - 2.0f);
                                itemIcon->MakePacket(ccGetItemIcon(il), 1);
                                font->SetAlpha(alpha);
                                font->SetPos((int)x + 150, (int)y + my * 20);
                                in = (il->category << 16) | (unsigned short)il->id;
                                if (drainItem[0] == in) {
                                    in = il->num - temp[0];
                                }
                                else {
                                    in = il->num;
                                }

                                font->MakeNum(0, 2, in);
                            }
                            else {
                                ccKanjiStrcat(str, 0, 16);
                            }

                            if (my == temp[4] - temp[5] && exceptionDisp == 1) {
                                menuWindow->DispSelectCursol(x, y + my * 20, 12, my, alpha, 3);
                            }

                            my++;
                            if (my >= 8) {
                                break;
                            }
                        }
                    }

                    settingKanji[1]->Extract(str);
                    settingKanji[2]->kt = 0;
                    settingKanji[2]->SetClm(16, 0, 0, 1);
                    x = 278.0f;
                    y = 144.0f;
                    my = 0;
                    str[0] = 0;
                    for (i = 0; i < isn; i++) {
                        if (i >= temp[7]) {
                            il = &isil[is[i]];
                            if (il->category >= 0 && il->id >= 0) {
                                int in;

                                ccKanjiStrcat(str, ccGetItemName(il->category, il->id), 16);
                                if (exceptionDisp != 2) {
                                    settingKanji[2]->SetColor(0);
                                    itemIcon->SetColor(0);
                                    font->SetColor(0);
                                }
                                else {
                                    settingKanji[2]->SetColor(7);
                                    itemIcon->SetColor(7);
                                    font->SetColor(7);
                                }

                                settingKanji[2]->SetAlpha(alpha);
                                settingKanji[2]->SetPos(x + 28.0f, y + my * 20);
                                settingKanji[2]->MakePacket(my, 1);
                                itemIcon->SetAlpha(alpha);
                                itemIcon->SetPos(x + 12.0f, (y + (float)(my * 20)) - 2.0f);
                                itemIcon->MakePacket(ccGetItemIcon(il), 1);
                                font->SetAlpha(alpha);
                                font->SetPos((int)x + 150, (int)y + my * 20);
                                in = (il->category << 16) | (unsigned short)il->id;
                                if (drainItem[1] == in) {
                                    in = il->num - temp[1];
                                }
                                else if (drainItem[2] == in) {
                                    in = il->num - temp[2];
                                }
                                else if (drainItem[3] == in) {
                                    in = il->num - temp[3];
                                }
                                else {
                                    in = il->num;
                                }

                                font->MakeNum(0, 2, in);
                            }
                            else {
                                ccKanjiStrcat(str, 0, 16);
                            }

                            if (my == temp[6] - temp[7] && exceptionDisp == 2) {
                                menuWindow->DispSelectCursol(x, y + my * 20, 12, my, alpha, 3);
                            }

                            my++;
                            if (my >= 8) {
                                break;
                            }
                        }
                    }

                    settingKanji[2]->Extract(str);
                }
            }
        }

        // Friendship thresholds for a gift value: equipment upgrades, then other items
        static int presentFriendThreshold[8] = { -3000, 0, 1000, 3000, 100, 5000, 10000, 20000 };

        // The gift's trade value sets the friendship gained and the reply
        void ccMenuCtrl::PresentMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccMsgData m;
            ccItemList* il;
            int x;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                if (!still) {
                    ccSleepAllThread();
                    StillOn();
                }

                exceptionDisp = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetItemList(0, ml->page, itlist, 1);

                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];
                if (g_pc_trade.phase == 11) { // (a mod's menu.act("present"): its item and count, as chosen)
                    int ca = g_pc_trade.get >> 16;
                    ml->page = ca == 10 || ca == 13 ? 0 : ca == 11 ? 1 : ca == 12 ? 2 : ca == 14 ? 3 : 4; // (SetItemList's pages)
                    SetItemList(0, ml->page, itlist, 1);
                    for (int k = 0; k < 40; k++) {
                        if (itlist[k].category >= 0 && ((itlist[k].category << 16) | (itlist[k].id & 0xFFFF)) == g_pc_trade.get) {
                            ml->select = (signed short)k;
                        }
                    }
                    waitCount = g_pc_trade.count[0];
                    exceptionDisp = 2;
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    g_pc_trade.phase = 12;
                    proccess = 3;
                    break;
                }

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 10;
                }
                else if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
#ifdef PC_PORT
                    if (il->category >= 0 && !PC_ItemRefused(il->category, il->id)) { // (locked by a UI mod)
#else
                    if (il->category >= 0) {
#endif
                        exceptionDisp = 2;
                        waitCount = 1;
                        proccess++;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                ccMsg->DispMsg(&m, 0);
                break;
            case 2: {
                int mn;

                SetItemList(0, ml->page, itlist, 0);
                il = &itlist[ml->select];
                mn = il->num;
                if (ccSys->pad[0].repeat & 0x1000) {
                    waitCount++;
                    if (waitCount > mn) {
                        waitCount = mn;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    waitCount--;
                    if (waitCount <= 0) {
                        waitCount = 1;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        waitCount -= 10;
                        ccSeOn(17);
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(presentMenuHelp[0], 0);
                m.str[2] = ccKanjiStrSeparate(presentMenuHelp[0], 1);
                m.str[3] = ccKanjiStrSeparate(presentMenuHelp[0], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            }
            case 3:

                if (menuStatus == 0) {
                    char str[41];
                    char strN[33];
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    imoq::CopyText(str, ccKanjiStrSeparate(presentMenuHelp[1], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(il->category, il->id));
                    imoq::AppendText(str, "#W.");

                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (g_pc_trade.phase == 12) { // (its question: Yes, the mod asked its own)
                    ml->select = 0;
                    i = saveData->assignPADok;
                    PcTradeEnd(1, 0);
                }
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    if (ml->select == 1) {
                        proccess++;
                    }
                    else {
                        temp[0] = waitCount;
                        SetItemList(0, ml->page, itlist, 0);
                        il = &itlist[ml->index];

                        itemNum = (il->category << 16) | (unsigned short)il->id;

                        bgStatus = 3;
                        if (game->area == 0) {
                            ccWakeAllThread();
                            Disp();
                            ccBreathThread(1);
                            StillOff();
                        }
                        proccess += 2;
                    }
                }
                break;
            case 5:
                if (menuStatus == 0) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 6:
                if (menuStatus == 0) {
                    int price;
                    int fs;
                    int voiceOfs;
                    ccEvMsgData* m;
                    int ca;
                    int id;
                    ccSpcParam* sp;
                    int* th;
                    ccItemList* tl;
                    ccItemList* list;
                    int e;
                    int max;
                    int eq;
                    int p;

                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;

                    ca = itemNum >> 16;
                    id = itemNum & 0xFFFF;
                    sp = (ccSpcParam*)cmndTargetPrev->personality;
                    price = ccGetItemPrice(ca, id);
                    price *= ccGetItemTradeRate(spcTradeRateTbl2[CharacterIDOf(cmndTargetPrev) - 1], ca, id);
                    price /= 10;
                    th = presentFriendThreshold;

                    // A listed item is worth 50000 unless the member holds or wears one;
                    // equipment counts only by how much it beats the member's best of that kind
                    tl = spcTradeLimitListVol()[CharacterIDOf(cmndTargetPrev) - 1];
                    for (i = 0; i < 16; tl++, i++) {
                        if (tl->category == ca && tl->id == id) {
                            if (ca >= 0 && ca < 10) {
                                list = saveData->GetItemList(CharacterIDOf(cmndTargetPrev));
                                for (i = 0; i < 40; list++, i++) {
                                    if (list->category == ca && list->id == id) {
                                        list = 0;
                                        break;
                                    }
                                }
                                if (list) {
                                    e = 0;
                                    switch (ca) {
                                    case 0:
                                    case 1:
                                    case 2:
                                    case 3:
                                    case 4:
                                    case 5:
                                        e = sp->equipment.weapon;
                                        break;
                                    case 6:
                                        e = sp->equipment.head;
                                        break;
                                    case 7:
                                        e = sp->equipment.body;
                                        break;
                                    case 8:
                                        e = sp->equipment.arm;
                                        break;
                                    case 9:
                                        e = sp->equipment.leg;
                                        break;
                                    }
                                    if (e != id) {
                                        ca = -1;
                                        price = 50000;
                                    }
                                }
                            }
                            else {
                                ca = -1;
                                price = 50000;
                            }
                            break;
                        }
                    }

                    if (ca >= 0 && ca < 10) {
                        max = 0;
                        eq = 0;
                        if (ca >= 0 && ca < 6) {
                            switch (sp->job) {
                            case 0:
                                ca = 0;
                                break;
                            case 1:
                                ca = 1;
                                break;
                            case 2:
                                ca = 2;
                                break;
                            case 3:
                                ca = 3;
                                break;
                            case 4:
                                ca = 4;
                                break;
                            case 5:
                                ca = 5;
                                break;
                            }
                        }
                        list = saveData->GetItemList(CharacterIDOf(cmndTargetPrev));
                        for (i = 0; i < 40; list++, i++) {
                            if (list->category == ca && list->id >= 0) {
                                p = ccGetItemPrice(ca, list->id);
                                if (max < p) {
                                    max = p;
                                    id = list->id;
                                }
                            }
                        }
                        switch (ca) {
                        case 0:
                        case 1:
                        case 2:
                        case 3:
                        case 4:
                        case 5:
                            eq = sp->equipment.weapon;
                            break;
                        case 6:
                            eq = sp->equipment.head;
                            break;
                        case 7:
                            eq = sp->equipment.body;
                            break;
                        case 8:
                            eq = sp->equipment.arm;
                            break;
                        case 9:
                            eq = sp->equipment.leg;
                            break;
                        }
                        p = ccGetItemPrice(ca, eq);
                        if (max < p) {
                            max = p;
                            id = eq;
                        }
                        max *= ccGetItemTradeRate(spcTradeRateTbl2[CharacterIDOf(cmndTargetPrev) - 1], ca, id);
                        price -= max / 10;
                    }
                    else {
                        th += 4;
                    }

                    fs = 0;
                    voiceOfs = 0;

                    if (saveData->GetTalkNum(CharacterIDOf(cmndTargetPrev)) == 0) {
                        m = spcMsgPresent10[cmndTargetPrev->base->id];
                    }
                    else {
                        m = spcMsgPresent11[cmndTargetPrev->base->id];
                    }
                    if (price < th[0]) {
                        fs = 1;
                    }
                    else if (price < th[1]) {
                        m += 1;
                        fs = 10;
                        voiceOfs = 1;
                    }
                    else if (price < th[2]) {
                        m += 2;
                        fs = 20;
                        voiceOfs = 2;
                    }
                    else if (price < th[3]) {
                        m += 3;
                        fs = 50;
                        voiceOfs = 3;
                    }
                    else {
                        m += 4;
                        fs = 100;
                        voiceOfs = 4;
                    }
                    saveData->AddFriendship(CharacterIDOf(cmndTargetPrev), fs);
                    OpenEvMsg(m, CharBaseName(cmndTargetPrev), -32, voiceOfs + CharBaseIdNoCSE(cmndTargetPrev) * 5);
                    proccess++;
                }
                break;
            case 7:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    if (!still) {
                        ccSleepAllThread();
                        StillOn();
                    }

                    bgStatus = 1;
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 8:

                if (PC_MenuWait(waitCount) > 8) {
                    char str[64];

                    // The gift is handed over once the reply has closed
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->index];
                    saveData->AddSpcPresent(CharacterIDOf(cmndTargetPrev), temp[0] * ccGetItemPrice(il->category, il->id));
                    trapNum = AddSpcItem(cmndTargetPrev, il->category, il->id, temp[0], 1);
                    saveData->DelItem(0, il->category, il->id, temp[0]);

                    imoq::CopyText(str, CharBaseName(cmndTargetPrev));
                    imoq::AppendText(str, ccKanjiStrSeparate(presentMenuHelp[3 + trapNum], 0));

                    imoq::AppendText(str, "#G");
                    imoq::AppendText(str, ccGetItemName(itemNum >> 16, itemNum & 0xFFFF));
                    imoq::AppendText(str, "#W.");
                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    if (trapNum == 2) {
                        ccSeOn(92);
                    }
                    proccess++;
                }
                break;
            case 9:

                if (ccMsg->Check()) {
                    ccMsg->Close();
                    bgStatus = 3;
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();

                    cmndTargetFix = 0;
                    if (cmndTargetPrev) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);

                        ccSpcMessagePresentOtherFellow(cmndTargetPrev);
                    }
                    CloseMenu();
                }
                break;
            case 10:

                ccChangeCmndTarget(cmndTargetPrev);
                if (mode == 1 && still == 1) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                }
                bgStatus = 3;
                BackMenu();
                break;
            case 20:

                ccMsg->OpenInfo(ccKanjiStrSeparate(presentMenuHelp[2], 0), 0, 0, 0, -1, -1);
                waitCount = 0;
                proccess++;
                break;
            case 21:
                if (PC_MenuWait(waitCount) > 15) {
                    proccess++;
                }
                break;
            case 22:
                if (CancelPush()) {
                    ccMsg->Close();
                    proccess = 10;
                }
                break;
            }
        }

        // ThrowItemMenuDisp, labelled for giving
        void ccMenuCtrl::PresentMenuDisp()
        {
            ccMenuList* ml;
            int x;
            int y;
            ml = &menuList[menu];

            ItemMenuDisp();

            if (exceptionDisp == 2) {
                x = ml->x * 14 + 87;
                y = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                menuWindowPr->SetPos(x, y - 16);
                menuWindowPr->DispSquareW2(5, 2, 1, 0);
                menuWindowPr->DispSelectCursol(x, y, 8, 0, alpha, 6);
                menuKanjiPr->Extract(shopStr);
                menuKanjiPr->SetClm(16, 0, 0, 1);
                menuKanjiPr->SetColor(7);
                menuKanjiPr->SetAlpha(alpha);
                menuKanjiPr->SetPos(x + 14, y);
                menuKanjiPr->MakePacket(5, 1);
                font->SetColor(22);
                font->SetAlpha(alpha);

                font->SetPos(x + 106, y);
                font->MakeNum(0, 2, waitCount);
            }
        }

        // Sells at half price
        void ccMenuCtrl::SellMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccMsgData m;
            ccItemList* il;
            int x;
            int i;
            int mn;
            char str[65];
            char strN[33];

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                bgStatus = 1;
                ml->pageNum = 5;
                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }

                if (ml->page < 0) {
                    ml->page = 0;
                }

                SetItemList(0, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];
                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    BackMenu();
                    break;
                }

                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
#ifdef PC_PORT
                    if (il->category >= 0 && !PC_ItemRefused(il->category, il->id)) { // (locked by a UI mod)
#else
                    if (il->category >= 0) {
#endif
                        exceptionDisp = 2;
                        waitCount = 1;
                        proccess++;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
#ifdef PC_PORT
                PC_ItemLockedHelp(&m, il->category, il->id);
#endif
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                SetItemList(0, ml->page, itlist, 0);
                il = &itlist[ml->select];
                mn = il->num;
                if (ccSys->pad[0].repeat & 0x1000) {
                    waitCount++;
                    if (waitCount > mn) {
                        waitCount = mn;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    waitCount--;
                    if (waitCount <= 0) {
                        waitCount = 1;
                    }
                    else {
                        ccSeOn(17);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        waitCount -= 10;
                        ccSeOn(17);
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(sellMenuHelp[0], 0);
                m.str[2] = ccKanjiStrSeparate(sellMenuHelp[0], 1);
                m.str[3] = ccKanjiStrSeparate(sellMenuHelp[0], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:
                if (!menuStatus) {
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];
                    imoq::CopyText(str, ccKanjiStrSeparate(sellMenuHelp[1], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(il->category, il->id));
                    imoq::AppendText(str, ccKanjiStrSeparate(sellMenuHelp[1], 1));
                    i = waitCount * (ccGetItemPrice(il->category, il->id) / 2);
                    if (i > imoq::kMaxGold) {
                        i = imoq::kMaxGold;
                    }

                    dec2sjis(i, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, ccKanjiStrSeparate(sellMenuHelp[1], 2));
                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        SetItemList(0, ml->page, itlist, 0);
                        il = &itlist[ml->index];
                        mn = plw.pw->base->gold;
                        {
                            int g = mn + waitCount * (ccGetItemPrice(il) / 2);
                            SetGold(plw.pw, g);
                        }
                        saveData->DelItem(0, il->category, il->id, waitCount);
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 5:
                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            }
        }

        void ccMenuCtrl::SellMenuDisp()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccItemList* il;
            int n0;
            int n1;
            int pr;
            ItemMenuDisp();

            ml = &menuList[menu];

            SetItemList(0, ml->page, itlist, 0);
            il = &itlist[ml->select];

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(39.0f, 282.0f);
            menuWindow->DispSquareW2(3, 7, 1, 0);

            menuKanjiPr->Extract(shopStr);
            menuKanjiPr->SetClm(16, 0, 0, 1);
            menuKanjiPr->SetColor(7);
            menuKanjiPr->SetAlpha(alpha);
            menuKanjiPr->SetPos(51.0f, 298.0f);
            menuKanjiPr->MakePacket(0, 1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->SetPos(107, 298);
            font->MakeNum(0, 7, plw.pw->base->gold);
            font->MakePacketStr((char*)"GP", 0);

            if (exceptionDisp == 2) {
                n0 = ml->x * 14 + 87;
                n1 = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetPos(n0, n1 - 16);
                menuWindowPr->DispSquareW2(7, 2, 1, 0);
                menuWindowPr->DispSelectCursol(n0, n1, 10, ml->select - ml->dy, alpha, 6);
                font->SetColor(22);
                font->SetAlpha(alpha);

                font->SetPos(n0 + 8, n1);
                pr = waitCount * (ccGetItemPrice(il->category, il->id) / 2);
                if (pr > imoq::kMaxGold) {
                    pr = imoq::kMaxGold;
                }
                font->MakeNum(0, 7, pr);
                font->MakePacketStr((char*)"GP", 0);

                font->SetPos(n0 + 134, n1);
                font->MakeNum(0, 2, waitCount);

                menuWindow->SetPos(n0, n1 + 32);
                menuWindow->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(n0 + 28, n1 + 40);
                menuKanjiPr->MakePacket(1, 1);
                font->SetColor(7);
                font->SetAlpha(alpha);
                font->SetPos(n0 + 134, n1 + 40);
                font->MakeNum(0, 2, il->num);
            }
        }

        // Shop kind comes from the previous menu
        void ccMenuCtrl::BuyMenu()
        {
            ccMenuList* ml;
            ccMenuList* mlPrev;
            ccMsgData m;
            int* il;

            ml = &menuList[menu];
            mlPrev = &menuList[ml->prev];
            if (mlPrev->index & 0x100) {
                il = equipShopItemListVol()[game->server];
            }
            else if (mlPrev->index & 0x800) {
                il = magicShopItemListVol()[game->server];
            }
            else {
                il = itemShopItemListVol()[game->server];
            }
            if (int* script = PC_ShopList()) { // a server's script NPC's shop (port/game/net_presence.cpp)
                il = script;
            }

            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                ml->disp = 4;
                menuStatus = 1;
                bgStatus = 1;
                ml->x = 18;
                ml->my = 0;
                {
                    int i;

                    for (i = 0; i < ShopStockSlots; i++) {
                        if (il[i] >= 0) {
                            ml->my++;
                        }
                        else {
                            break;
                        }
                    }
                }

                ml->y = 8;
                if (ml->my > 8) {
                    if (ml->dy > ml->my - 8) {
                        ml->dy = ml->my - 8;
                    }
                }
                else {
                    ml->dy = 0;
                }

                if (ml->select > ml->my - 1) {
                    ml->select = ml->my - 1;
                }

                proccess++;
                [[fallthrough]];
            case 1:
                int i;

                SelectScr(0, 0, 0);
                il = &il[ml->select];
                if (ccSys->pad[0].push & 0x10) {
                    if ((*il >> 16) >= 0 && (*il >> 16) < 10) {
                        ccSeOn(18);
                        itemNum = *il;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    BackMenu();
                }
                else if (i == saveData->assignPADok && *il >= 0) {
                    exceptionDisp = 2;
                    if (saveData->GetItemNum(0, *il >> 16, *il & 0xFFFF) >= 99) {
                        waitCount = 0;
                    }
                    else {
                        waitCount = 1;
                    }

                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                if (*il >= 0) {
                    const char* str;

                    str = ccGetItemComment(*il >> 16, *il & 0xFFFF);
                    m.str[0] = ccGetItemName(*il >> 16, *il & 0xFFFF);
                    m.str[1] = ccKanjiStrSeparate(str, 0);
                    m.str[2] = ccKanjiStrSeparate(str, 1);
                    m.str[3] = ccKanjiStrSeparate(str, 2);
                }
                else {
                    m.str[0] = 0;
                    m.str[1] = 0;
                    m.str[2] = 0;
                    m.str[3] = 0;
                }

                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                int mn;
                char str[65];
                char strN[33];
                int gold;

                il = &il[ml->select];
                mn = 99 - saveData->GetItemNum(0, *il >> 16, *il & 0xFFFF);
                if (mn > 0) {
                    if (ccSys->pad[0].repeat & 0x1000) {
                        waitCount++;
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                        else {
                            ccSeOn(17);
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x4000) {
                        waitCount--;
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                        else {
                            ccSeOn(17);
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x8000) {
                        if (waitCount < mn) {
                            waitCount += 10;
                            ccSeOn(17);
                            if (waitCount > mn) {
                                waitCount = mn;
                            }
                        }
                        else {
                            waitCount = mn;
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x2000) {
                        if (waitCount > 1) {
                            waitCount -= 10;
                            ccSeOn(17);
                            if (waitCount <= 0) {
                                waitCount = 1;
                            }
                        }
                        else {
                            waitCount = 1;
                        }
                    }
                }
                else {
                    waitCount = 0;
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 0;
                    break;
                }

                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    gold = GetGold(plw.pw);
                    if (gold < waitCount * ccGetItemPrice(*il >> 16, *il & 0xFFFF)) {
                        temp[0] = 2;
                        proccess = 10;
                        break;
                    }
                    if (saveData->GetItemSlot(0) < 0 && saveData->GetItemNum(0, *il >> 16, *il & 0xFFFF) <= 0) {
                        temp[0] = 3;
                        proccess = 10;
                        break;
                    }
                    if (mn <= 0) {
                        temp[0] = 4;
                        proccess = 10;
                        break;
                    }

                    proccess++;
                    break;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(buyMenuHelp[0], 0);
                m.str[2] = ccKanjiStrSeparate(buyMenuHelp[0], 1);
                m.str[3] = ccKanjiStrSeparate(buyMenuHelp[0], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:
                if (!menuStatus) {
                    il = &il[ml->select];
                    imoq::CopyText(str, ccKanjiStrSeparate(buyMenuHelp[1], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(*il >> 16, *il & 0xFFFF));
                    imoq::AppendText(str, ccKanjiStrSeparate(buyMenuHelp[1], 1));
                    i = waitCount * ccGetItemPrice(*il >> 16, *il & 0xFFFF);
                    if (i > imoq::kMaxGold) {
                        i = imoq::kMaxGold;
                    }

                    dec2sjis(i, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, ccKanjiStrSeparate(buyMenuHelp[1], 2));
                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 4:
                il = &il[ml->index];
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        {
                            int mn2 = plw.pw->base->gold;
                            int g = mn2 - waitCount * ccGetItemPrice(*il >> 16, *il & 0xFFFF);
                            SetGold(plw.pw, g);
                        }
                        saveData->AddItem(0, *il >> 16, *il & 0xFFFF, waitCount);
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 5:
                if (!menuStatus) {
                    ml->select = ml->index;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 0;
                }
                break;
            case 10:
                if (!menuStatus) {
                    if (temp[0] == 2) {
                        ccMsg->OpenInfo(ccKanjiStrSeparate(buyMenuHelp[temp[0]], 0), 0, 0, 0, -1, -1);
                    }
                    else {
                        const char* strw;

                        strw = buyMenuHelp[temp[0]];
                        OpenInfo3(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1), ccKanjiStrSeparate(strw, 2), -1, -1);
                    }

                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 7) {
                    proccess = 0;
                }
                break;
            }
        }

        void ccMenuCtrl::BuyMenuDisp()
        {
            ccMenuList* ml;
            ccMenuList* mlPrev;
            int i;

            ml = &menuList[menu];
            mlPrev = &menuList[ml->prev];
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            {
                int in;
                ccItemList* il1;
                int i;

                in = 0;
                il1 = saveData->GetItemList(0);
                for (i = 0; i < 40; il1++, i++) {
                    if (il1->category >= 0 && il1->id >= 0 && il1->num > 0) {
                        in++;
                    }
                }

                font->SetPos(87, 56);
                font->MakeNum(0, 2, in);
                font->MakePacketStr((char*)menuSlashStr, 0);
                font->MakeNum(0, 2, 40);
                {
                    int ins;
                    int i;

                    ins = 0;
                    std::span<ccItemList> stored = saveData->GetPlItemList();
                    il1 = stored.data();
                    for (i = 0; i < std::ssize(stored); il1++, i++) {
                        if (il1->category >= 0 && il1->id >= 0 && il1->num > 0) {
                            ins++;
                        }
                    }

                    font->SetPos(159, 56);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), ins);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), std::ssize(stored));
                }
            }

            int* il;
            char str[177];
            int y;
            const char* strI;
            int n0;
            int n1;
            int x;
            int df;

            if (mlPrev->index & 0x100) {
                il = equipShopItemListVol()[game->server];
            }
            else if (mlPrev->index & 0x800) {
                il = magicShopItemListVol()[game->server];
            }
            else {
                il = itemShopItemListVol()[game->server];
            }
            if (int* script = PC_ShopList()) { // a server's script NPC's shop (port/game/net_presence.cpp)
                il = script;
            }

            str[0] = 0;
            y = 0;
            for (i = ml->dy; i < ml->my; i++) {
                if (il[i] < 0) {
                    ccKanjiStrcat(str, 0, 16);
                }
                else {
                    strI = ccGetItemName(il[i] >> 16, il[i] & 0xFFFF);
                    ccKanjiStrcat(str, strI, 16);
                }

                if (++y >= ml->y) {
                    break;
                }
            }

            settingKanji[0]->Extract(str);
            menuWindow->SetType(1);
            if (exceptionDisp == 1) {
                menuWindow->SetColor(7);
                menuKanji->SetColor(7);
            }
            else {
                menuWindow->SetColor(0);
                menuKanji->SetColor(0);
            }

            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(alpha);
            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, 0, 1, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuKanji->SetClm(16, 0, 0, 1);
            menuKanji->SetPos(71.0f, 84.0f);
            menuKanji->MakePacket(0, 1);
            x = ml->x;
            if (ml->y < ml->my) {
                x--;
            }

            df = 3;
            if (exceptionDisp == 2) {
                df = 2;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, x, ml->select + (ml->page << 8), alpha, df);
            if (mlPrev->index & 0x100) {
                i = 4;
            }
            else if (mlPrev->index & 0x800) {
                i = 1;
            }
            else {
                i = 0;
            }

            menuKanji->Extract(ccKanjiStrSeparate(itemMenuTag, i));
            font->SetType(1);
            font->ctrl |= 0x10;
            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                n0 = i + ml->dy;
                if (il[n0] >= 0) {
                    if (exceptionDisp == 2) {
                        font->SetColor(0);
                        itemIcon->SetColor(0);
                        settingKanji[0]->SetColor(0);
                    }
                    else {
                        font->SetColor(7);
                        itemIcon->SetColor(7);
                        settingKanji[0]->SetColor(7);
                    }

                    font->SetAlpha(alpha);
                    font->SetPos(187, i * 20 + 112);
                    font->MakeNum(0, 7, ccGetItemPrice(il[n0] >> 16, il[n0] & 0xFFFF));
                    font->MakePacketStr((char*)"GP", 0);
                    itemIcon->SetAlpha(alpha);
                    itemIcon->SetPos(51.0f, i * 20 + 110);
                    itemIcon->MakePacket(ccGetItemIcon(il[n0] >> 16, il[n0] & 0xFFFF), 1);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->SetPos(67.0f, i * 20 + 112);
                    settingKanji[0]->MakePacket(i, 1);
                }
            }

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(39.0f, 282.0f);
            menuWindow->DispSquareW2(3, 7, 1, 0);
            str[0] = 0;
            imoq::AppendText(str, shopStr);
            menuKanjiPr->Extract(str);
            menuKanjiPr->SetClm(16, 0, 0, 1);
            menuKanjiPr->SetColor(7);
            menuKanjiPr->SetAlpha(alpha);
            menuKanjiPr->SetPos(51.0f, 298.0f);
            menuKanjiPr->MakePacket(0, 1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            font->SetPos(107, 298);
            font->MakeNum(0, 7, plw.pw->base->gold);
            font->MakePacketStr((char*)"GP", 0);
            if (exceptionDisp == 2) {
                n0 = ml->x * 14 + 87;
                n1 = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetPos(n0, n1 - 16);
                menuWindowPr->DispSquareW2(7, 2, 1, 0);
                menuWindowPr->DispSelectCursol(n0, n1, 10, ml->select, alpha, 6);
                i = waitCount * ccGetItemPrice(il[ml->select] >> 16, il[ml->select] & 0xFFFF);
                if (i > plw.pw->base->gold || waitCount == 0) {
                    font->SetColor(23);
                }
                else {
                    font->SetColor(22);
                }

                if (i > imoq::kMaxGold) {
                    i = imoq::kMaxGold;
                }

                font->SetAlpha(alpha);
                font->SetPos(n0 + 8, n1);
                font->MakeNum(0, 7, i);
                font->MakePacketStr((char*)"GP", 0);
                font->SetPos(n0 + 134, n1);
                font->MakeNum(0, 2, waitCount);
                menuWindow->SetPos(n0, n1 + 32);
                menuWindow->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(n0 + 28, n1 + 40);
                menuKanjiPr->MakePacket(1, 1);
                font->SetColor(7);
                font->SetAlpha(alpha);
                font->SetPos(n0 + 134, n1 + 40);
                font->MakeNum(0, 2, saveData->GetItemNum(0, il[ml->select] >> 16, il[ml->select] & 0xFFFF));
            }
        }

        static inline void ClearEmptyLine(const char*& line)
        {
            if (!*line) {
                line = 0;
            }
        }

// Saving; card work runs in saveSys and reports through result
        int PC_UiSaveFile(); // port/game/ui_actions.cpp: the file a mod's menu.act("save") asked for, -1 none
        int PC_UiSaveIssued(); // ... its data request made
        void PC_UiSaveIssue();
        int PC_UiSaveConfirm(); // ... a notice confirmed for it now (after a moment)
        void PC_UiSaveEnd(int ok, const char* why);
        void ccMenuCtrl::RecordMenu()
        {
            ccMenuList* ml = &menuList[menu];
            int i;
            // A UI mod's menu.act("save", file) (port/game/ui_actions.cpp): the steps below confirmed for
            // it, the file chosen, the overwrite question answered Yes (the mod asked its own), the notices
            // confirmed after a moment; its result once the save is done or has failed.
            const int pcSave = PC_UiSaveFile(); // -1 none
            switch (proccess) {
            case 0:

                saveSys->StartReq(3);
                menuStatus = 0;
                bgStatus = 1;
                ml->disp = 4;
                ml->index = saveSys->GetPort();
                ml->page = saveSys->GetFileNum();
                ml->select = ml->index;
                ml->sx = 4;
                waitCount = 0;
                proccess++;
                [[fallthrough]];
            case 1:
                if (pcSave >= 0 && PC_UiSaveIssued()) {
                    PC_UiSaveEnd(0, "couldn't save"); // (back to the card's choice: the save failed)
                }

                if (menuStatus == 0 && waitCount == 0) {
                    exceptionDisp = 1;
                    menuStatus = 1;
                    ml->disp = 4;

                    ml->x = 11;

                    ml->y = 2;
                    saveSys->SlotSelectReq();
                    menuWindow->InitCursol(1);
                    proccess++;
                }
                break;
            case 2:

                ml->select = ml->index;
                Select(0, 0, 0);
                ml->index = ml->select;
                i = OkCancelPush();
                if (pcSave >= 0) {
                    i = saveData->assignPADok; // (the card chosen: the one already chosen)
                }
                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    saveSys->LoadInfoReq(ml->index);
                    menuStatus = 3;
                    ml->select = 0;
                    waitCount = 10;
                    proccess++;
                }
                else if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    proccess = 100;
                }
                break;
            case 3:
                if (saveSys->result == 1) {
                    proccess++;
                }
                break;
            case 4:

                if (menuStatus == 0 && waitCount == 0) {
                    exceptionDisp = 0;

                    ml->disp = 4;
                    ml->x = 27;
                    ml->y = 12;
                    ml->select = ml->page;
                    menuWindow->InitCursol(1);
                    saveSys->SaveSelectReq();
                    proccess++;
                }
                break;
            case 5:

                if (saveSys->result == 0x19) {
                    exceptionDisp = 2;
                    menuStatus = 1;

                    ml->select = ml->page;
                    Select(0, 0, 0);
                    ml->page = ml->select;

                    i = OkCancelPush();
                    if (pcSave >= 0) {
                        if (PC_UiSaveIssued()) {
                            PC_UiSaveEnd(1, 0); // (back at the file list after saving: done)
                            i = 0;
                        }
                        else {
                            ml->page = (signed short)pcSave;
                            i = saveData->assignPADok;
                        }
                    }
                    if (i == saveData->assignPADok) {
                        menuWindow->InitCursol(1);
                        if (pcSave >= 0) {
                            PC_UiSaveIssue();
                        }

                        saveSys->SaveDataReq(ml->page);
                        menuStatus = 3;
                        ml->select = 0;
                        waitCount = 10;
                        proccess++;
                    }
                    else if (i == saveData->assignPADcancel) {
                        menuWindow->InitCursol(1);

                        menuStatus = 3;
                        waitCount = 10;
                        proccess = 1;
                    }
                }
                break;
            case 6:
                if (saveSys->result == 1) {
                    proccess++;
                }
                break;
            case 7:

                if (waitCount == 0) {
                    if (saveSys->result == 1) {
                        proccess = 4;
                    }
                }
                break;
            case 100:
                if (pcSave >= 0) {
                    PC_UiSaveEnd(0, "cancelled");
                }

                saveSys->EndReq();
                menuStatus = 3;
                bgStatus = 3;
                proccess++;
                break;
            case 101:
                if (menuStatus == 0) {
                    exceptionDisp = 0;
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();

                    BackMenu();
                }
                break;
            }

            if (waitCount > 0) {
                if (PC_IsFixedTick()) {
                    waitCount--;
                }
            }
            else {
                waitCount = 0;
            }

            if (proccess && (int)proccess < 100) {
                int pn;
                int pns;
                int i;
                const char* str;
                const char* str0;
                const char* str1;
                const char* str2;
                const char* str3;
                ccMsgData m;
                pn = saveSys->GetResult();
                pns = pn & 0xFFF;

                if (pns == 0) {
                    if (proccess != 1) {
                        saveSys->NextProccess(0);
                        menuStatus = 3;
                        waitCount = 10;
                        proccess = 1;
                    }
                }

                if (pns == 2) {
                    saveSys->LoadInfoReq(ml->index);
                }

                // Keep the full previous result so each error sounds once.
                if (pns == 0x1C) {
                    if (pn != ml->sx) {
                        ccSeOn(0x4A);
                        waitCount = 10;
                        if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                            waitCount = 0;
                        }
                    }
                }
                else if (pns == 0x26) {
                    if (pn != ml->sx) {
                        ccSeOn(0x4A);
                        waitCount = 10;
                        if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                            waitCount = 0;
                        }
                    }
                }
                else if (pns == 0x22) {
                    if (pn != ml->sx) {
                        ccSeOn(0x4A);
                        waitCount = 10;
                        if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                            waitCount = 0;
                        }
                    }
                }
                else if (pns == 0 || pns == 0x1D || pns == 0x18 || pns == 0x27 || pns == 0x23) {
                    if (pn != ml->sx) {
                        waitCount = 10;
                    }
                }

                if ((pns = pn & 0x3000) != 0) {
                    if (menuStatus != 0 && menuStatus != 3) {
                        menuStatus = 3;
                        waitCount = 10;
                    }
                    if (waitCount == 0) {
                        if (OkPush() || (pcSave >= 0 && PC_UiSaveConfirm())) {
                            saveSys->NextProccess(0);
                            waitCount = 10;
                            ccMsg->cursol = 0;
                        }
                    }
                }

                if (pn & 0x8000) {
                    if (menuStatus == 0 && waitCount == 0) {
                        exceptionDisp = 0;
                        menuStatus = 1;
                        ml->disp = 11;
                        ml->x = 6;
                        ml->y = 2;
                        ml->select = 1;
                        menuWindow->InitCursol(1);
                        SetKanji(menuKanji, dialogDefault);
                    }

                    if (waitCount == 0) {
                        Select(0, 0, 0);

                        i = OkCancelPush();
                        if (pcSave >= 0 && PC_UiSaveIssued()) {
                            ml->select = 0; // (overwrite: Yes, the mod asked its own question; one before the save, a card's, is the player's)
                            i = saveData->assignPADok;
                        }
                        if (i == saveData->assignPADok) {
                            saveSys->NextProccess(1 - ml->select);
                            menuStatus = 3;
                            waitCount = 10;
                        }
                        else if (i == saveData->assignPADcancel) {
                            saveSys->NextProccess(0);
                            menuStatus = 3;
                            waitCount = 10;
                        }
                    }
                }
                ml->sx = pn;

                if (waitCount == 0) {
                    str = saveSys->GetMessage(pn);
                    if (str) {
                        if (pn & 0x1B000) {
                            str0 = ccKanjiStrSeparate(str, 0);
                            str1 = ccKanjiStrSeparate(str, 1);
                            str2 = ccKanjiStrSeparate(str, 2);
                            str3 = ccKanjiStrSeparate(str, 3);
                            ClearEmptyLine(str0);
                            ClearEmptyLine(str1);
                            ClearEmptyLine(str2);
                            ClearEmptyLine(str3);
                            ccMsg->DispInfo(str0, str1, str2, str3);
                            if (pn & 0x3000) {
                                SetCursol(ccMsg, 1);
                            }
                            else if (!(pn & 0x8000)) {
                                SetCursol(ccMsg, 3);
                            }
                        }
                        else if (menuStatus) {
                            m.emode = 0x100;
                            m.str[0] = 0;
                            m.str[1] = ccKanjiStrSeparate(str, 0);
                            m.str[2] = ccKanjiStrSeparate(str, 1);
                            m.str[3] = ccKanjiStrSeparate(str, 2);
                            ccMsg->DispMsg(&m, 0);
                        }
                    }
                }
            }
        }

        // exceptionDisp: 1 lists card slots, 2 lists files
        void ccMenuCtrl::RecordMenuDisp()
        {
            ccMenuList* ml;
            int i;
            char str[177];
            int n0;
            int n1;
            int sk;
            ccSaveDataInfo* info;
            int pt;
            int hour;
            int minute;
            int sec;
            ml = &menuList[menu];

            menuKanji->Extract(recordMenuStr);
            menuKanji->SetClm(16, 0, 0, 1);
            menuKanji->SetColor(7);
            menuKanji->SetAlpha(alpha);

            switch (exceptionDisp) {
            case 1:

                menuWindow->SetType(1);
                menuWindow->SetColor(7);
                menuWindow->SetAlpha(alpha);
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispSquare(ml->x, ml->y, 0);

                for (i = 0; i < ml->y; i++) {
                    if (ml->index == i) {
                        menuWindow->DispSelectCursol(39.0f, i * 20 + 112, 11, ml->index, alpha, 3);
                    }
                    menuKanji->SetPos(53.0f, i * 20 + 112);
                    menuKanji->MakePacket(4, 1);
                    menuKanji->SetPos(149.0f, i * 20 + 112);
                    menuKanji->MakePacket(i, 1);
                }
                break;
            case 2:

                n0 = 256 - (ml->x + 2) * 14 / 2;

                menuWindow->SetType(1);
                menuWindow->SetColor(7);
                menuWindow->SetAlpha(alpha);
                menuWindow->SetPos(n0, 64.0f);
                menuWindow->DispSquare(ml->x, ml->y, 0);
                font->SetType(1);
                font->ctrl &= ~0x10; // Eight file names per settingKanji
                sk = 0;

                for (i = 0; i < 12; i++) {
                    if (i % 8 == 0) {
                        str[0] = 0;
                        settingKanji[sk]->SetClm(16, 0, 0, 1);
                    }
                    n1 = i % 8;
                    if (ml->page == i) {
                        menuWindow->DispSelectCursol(n0, i * 20 + 80, ml->x, ml->page, alpha, 3);
                    }

                    info = saveSys->GetInfo(i);

                    if (info->clearFlag > 0) {
                        menuKanji->SetColor(6);
                        settingKanji[sk]->SetColor(6);
                        font->SetColor(6);
                    }
                    else if (info->parodyFlag) {
                        menuKanji->SetColor(18);
                        settingKanji[sk]->SetColor(18);
                        font->SetColor(18);
                    }
                    else {
                        menuKanji->SetColor(7);
                        settingKanji[sk]->SetColor(7);
                        font->SetColor(7);
                    }
                    menuKanji->SetAlpha(alpha);
                    settingKanji[sk]->SetAlpha(alpha);
                    font->SetAlpha(alpha);

                    menuKanji->SetPos(n0 + 14, i * 20 + 80);
                    menuKanji->MakePacket(3, 1);
                    font->SetPos(n0 + 56, i * 20 + 80);
                    if (i < 9) {
                        font->MakeNum(0, 1, 0);
                        font->MakeNum(0, 1, i + 1);
                    }
                    else {
                        font->MakeNum(0, 2, i + 1);
                    }
                    font->MakePacketStr((char*)":", 0);
                    if (info->status) {
                        ccKanjiStrcat(str, info->name, 16);
                        settingKanji[sk]->SetPos(n0 + 95, i * 20 + 80);
                        settingKanji[sk]->MakePacket(n1, 1);
                        font->SetPos(n0 + 220, i * 20 + 80);
                        font->MakePacketStr((char*)"Lv.", 0);
                        font->SetPos(n0 + 250, i * 20 + 80);
                        if (info->level < 10) {
                            font->MakeNum(0, 1, 0);
                            font->MakeNum(0, 1, info->level);
                        }
                        else {
                            font->MakeNum(0, imoq::DecimalDigits(info->level), info->level);
                        }
                        font->SetPos(n0 + 282, i * 20 + 80); // Play time is frames at 60/s; adding 100 forces a leading zero
                        if (info->playtime < 999 * 216000 + 59 * 3600 + 59 * 60) {
                            pt = info->playtime;
                            hour = pt / 216000;
                            pt -= hour * 216000;
                            minute = pt / 3600;
                            pt -= minute * 3600;
                            sec = pt / 60;

                            if (minute < 10) {
                                minute += 100;
                            }
                            if (sec < 10) {
                                sec += 100;
                            }
                            font->MakeNum(0, 3, hour);
                            font->MakePacketStr((char*)":", 0);
                            font->MakeNum(0, 2, minute);
                            font->MakePacketStr((char*)":", 0);
                            font->MakeNum(0, 2, sec);
                        }
                        else {
                            font->MakePacketStr((char*)"999:59:59", 0);
                        }
                    }
                    else {
                        ccKanjiStrcat(str, recordMenuStr + 32, 16);

                        settingKanji[sk]->SetPos(n0 + 95, i * 20 + 80);
                        settingKanji[sk]->MakePacket(n1, 1);
                    }
                    if (n1 == 7) {
                        settingKanji[sk]->Extract(str);
                        sk++;
                    }
                }
                if (i % 8) {
                    settingKanji[sk]->Extract(str);
                }
                break;
            }
        }

        // Stack cap 99; rows that cannot be deposited set reverseHead bits
        void ccMenuCtrl::ItemDepositMenu()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccMsgData m;
            ccItemList* il;
            int x;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                menuStatus = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetItemList(0, ml->page, itlist, 1);
                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetItemList(0, ml->page, itlist, 1);
                il = &itlist[ml->select];

                reverseHead = 0;
                for (int i = ml->dy; i < ml->y + ml->dy; i++) {
                    if (itlist[i].category >= 0 && itlist[i].id >= 0 && itlist[i].num > 0) {
                        int in;
                        in = saveData->GetPlItemNum(itlist[i].category, itlist[i].id);
                        if (in > 0) {
                            if (in >= 99) {
                                reverseHead |= 1 << (i - ml->dy);
                            }
                        }

                        else if (saveData->GetPlItemSlot() < 0) {
                            reverseHead |= 1 << (i - ml->dy);
                        }
                    }
                }

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                int i;
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();

                    bgStatus = 3;
                    BackMenu();
                    break;
                }
                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (il->id >= 0 && il->num > 0) {
                        if (saveData->GetPlItemSlot() < 0 && saveData->GetPlItemNum(il->category, il->id) <= 0) {
                            menuStatus = 3;
                            waitCount = 2;
                            proccess = 10;
                            break;
                        }
                        if (saveData->GetPlItemNum(il->category, il->id) >= 99) {
                            menuStatus = 3;
                            waitCount = 3;
                            proccess = 10;
                            break;
                        }
                        exceptionDisp = 2;
                        waitCount = 1;
                        proccess++;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                int mn;
                int sn;
                SetItemList(0, ml->page, itlist, 0);
                il = &itlist[ml->select];
                mn = il->num;
                sn = 99 - saveData->GetPlItemNum(il->category, il->id);
                if (sn < mn) {
                    mn = sn;
                }
                if (ccSys->pad[0].repeat & 0x1000) {
                    if (waitCount < mn) {
                        ccSeOn(17);
                        waitCount++;
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    if (waitCount > 1) {
                        ccSeOn(17);
                        waitCount--;
                    }
                    else {
                        waitCount = 1;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        waitCount -= 10;
                        ccSeOn(17);
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(itemDepositMenuHelp[0], 0);
                m.str[2] = ccKanjiStrSeparate(itemDepositMenuHelp[0], 1);
                m.str[3] = ccKanjiStrSeparate(itemDepositMenuHelp[0], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:

                if (!menuStatus) {
                    char str[41];
                    char strN[33];
                    SetItemList(0, ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    imoq::CopyText(str, ccKanjiStrSeparate(itemDepositMenuHelp[1], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(il->category, il->id));
                    imoq::AppendText(str, "#W.");
                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    reverseHead = 0;
                    proccess++;
                }
                break;
            case 4:

                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        SetItemList(0, ml->page, itlist, 0);
                        il = &itlist[ml->index];
                        saveData->AddPlItem(il->category, il->id, waitCount);
                        saveData->DelItem(0, il->category, il->id, waitCount);
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 5:

                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 10:

                if (!menuStatus) {
                    const char* strw;
                    strw = itemDepositMenuHelp[waitCount];

                    OpenInfo2(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1));

                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 7) {
                    proccess = 0;
                }
                break;
            }
        }

        void ccMenuCtrl::ItemDepositMenuDisp()
        {
            ccMenuList* ml;
            ccItemList itlist[40];
            ccItemList* il;
            int x;
            int y;
            ItemMenuDisp();

            ml = &menuList[menu];

            SetItemList(0, ml->page, itlist, 0);
            il = &itlist[ml->select];

            if (exceptionDisp == 2) {
                x = ml->x * 14 + 87;
                y = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                menuKanjiPr->Extract(shopStr);
                menuKanjiPr->SetClm(16, 0, 0, 1);
                menuKanjiPr->SetColor(7);
                menuKanjiPr->SetAlpha(alpha);

                menuWindowPr->SetPos(x, y - 16);
                menuWindowPr->DispSquareW2(7, 2, 1, 0);
                menuWindowPr->DispSelectCursol(x, y, 10, 0, alpha, 6);

                menuKanjiPr->SetPos(x + 12, y);
                menuKanjiPr->MakePacket(2, 1);
                font->SetColor(22);
                font->SetAlpha(alpha);

                font->SetPos(x + 136, y);
                font->MakeNum(0, 2, waitCount);

                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                font->SetColor(7);
                font->SetAlpha(alpha);

                menuWindowPr->SetPos(x, y + 32);
                menuWindowPr->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(x + 12, y + 40);
                menuKanjiPr->MakePacket(4, 1);
                font->SetPos(x + 136, y + 40);
                font->MakeNum(0, 2, saveData->GetPlItemNum(il->category, il->id));

                menuWindowPr->SetPos(x, y + 64);
                menuWindowPr->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(x + 12, y + 72);
                menuKanjiPr->MakePacket(1, 1);
                font->SetPos(x + 136, y + 72);
                font->MakeNum(0, 2, il->num);
            }
        }

        // Withdraws from storage; same limits as depositing
        void ccMenuCtrl::ItemDrawMenu()
        {
            ccMenuList* ml;
            std::vector<ccItemList> itlist(saveData->GetPlItemList().size());
            ccMsgData m;
            ccItemList* il;
            int x;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                menuStatus = 1;
                bgStatus = 1;
                ml->pageNum = 5;

                if (ml->page >= ml->pageNum) {
                    ml->page = ml->pageNum - 1;
                }
                if (ml->page < 0) {
                    ml->page = 0;
                }
                SetPlItemList(ml->page, itlist, 1);
                proccess++;
                break;
            case 1:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }
                SetPlItemList(ml->page, itlist, 1);
                il = &itlist[ml->select];

                reverseHead = 0;
                for (int i = ml->dy; i < ml->y + ml->dy; i++) {
                    if (itlist[i].category >= 0 && itlist[i].id >= 0 && itlist[i].num > 0) {
                        int in;
                        in = saveData->GetItemNum(0, itlist[i].category, itlist[i].id);
                        if (in > 0) {
                            if (in >= 99) {
                                reverseHead |= 1 << (i - ml->dy);
                            }
                        }

                        else if (saveData->GetItemSlot(0) < 0) {
                            reverseHead |= 1 << (i - ml->dy);
                        }
                    }
                }

                if (ccSys->pad[0].push & 0x10) {
                    if (il->category >= 0 && il->category < 10) {
                        ccSeOn(18);
                        itemNum = (il->category << 16) | il->id;
                        ChangeMenu(kMenuEquipStatus);
                        break;
                    }
                }
                int i;
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();

                    bgStatus = 3;
                    BackMenu();
                    break;
                }
                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (il->id >= 0 && il->num > 0) {
                        if (saveData->GetItemSlot(0) < 0 && saveData->GetItemNum(0, il->category, il->id) <= 0) {
                            menuStatus = 3;
                            waitCount = 2;
                            proccess = 10;
                            break;
                        }
                        if (saveData->GetItemNum(0, il->category, il->id) >= 99) {
                            menuStatus = 3;
                            waitCount = 3;
                            proccess = 10;
                            break;
                        }
                        exceptionDisp = 2;
                        waitCount = 1;
                        proccess++;
                    }
                }

                m.emode = 0x100;
                SetItemHelp(&m, il->category, il->id);
                ccMsg->DispMsg(&m, 0);
                break;
            case 2:
                int mn;
                int sn;
                SetPlItemList(ml->page, itlist, 0);
                il = &itlist[ml->select];
                mn = il->num;
                sn = 99 - saveData->GetItemNum(0, il->category, il->id);
                if (sn < mn) {
                    mn = sn;
                }
                if (ccSys->pad[0].repeat & 0x1000) {
                    if (waitCount < mn) {
                        ccSeOn(17);
                        waitCount++;
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    if (waitCount > 1) {
                        ccSeOn(17);
                        waitCount--;
                    }
                    else {
                        waitCount = 1;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    if (waitCount < mn) {
                        waitCount += 10;
                        ccSeOn(17);
                        if (waitCount > mn) {
                            waitCount = mn;
                        }
                    }
                    else {
                        waitCount = mn;
                    }
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    if (waitCount > 1) {
                        ccSeOn(17);
                        waitCount -= 10;
                        if (waitCount <= 0) {
                            waitCount = 1;
                        }
                    }
                    else {
                        waitCount = 1;
                    }
                }

                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    exceptionDisp = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                else if (i == saveData->assignPADok) {
                    menuStatus = 3;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(itemDrawMenuHelp[0], 0);
                m.str[2] = ccKanjiStrSeparate(itemDrawMenuHelp[0], 1);
                m.str[3] = ccKanjiStrSeparate(itemDrawMenuHelp[0], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:

                if (!menuStatus) {
                    char str[41];
                    char strN[33];
                    SetPlItemList(ml->page, itlist, 0);
                    il = &itlist[ml->select];

                    imoq::CopyText(str, ccKanjiStrSeparate(itemDrawMenuHelp[1], 0));
                    dec2sjis(waitCount, strN, 16, 0);
                    imoq::AppendText(str, strN);
                    imoq::AppendText(str, " #G");
                    imoq::AppendText(str, ccGetItemName(il->category, il->id));
                    imoq::AppendText(str, "#W.");
                    ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);

                    exceptionDisp = 0;
                    menuStatus = 1;
                    ml->disp = 11;
                    ml->sx = ml->x;
                    ml->sy = ml->y;
                    ml->x = 6;
                    ml->y = 2;
                    ml->index = ml->select;
                    ml->select = 0;
                    SetKanji(menuKanji, dialogDefault);
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    reverseHead = 0;
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        SetPlItemList(ml->page, itlist, 0);
                        il = &itlist[ml->index];
                        saveData->AddItem(0, il->category, il->id, waitCount);
                        saveData->DelPlItem(il->category, il->id, waitCount);
                        menuStatus = 3;
                        proccess++;
                    }
                }
                break;
            case 5:
                if (!menuStatus) {
                    ml->select = ml->index;
                    ml->x = ml->sx;
                    ml->y = ml->sy;
                    ml->disp = 4;
                    exceptionDisp = 1;
                    menuStatus = 1;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 10:

                if (!menuStatus) {
                    const char* strw;
                    strw = itemDrawMenuHelp[waitCount];
                    OpenInfo3(ccKanjiStrSeparate(strw, 0), ccKanjiStrSeparate(strw, 1), ccKanjiStrSeparate(strw, 2), -1, -1);
                    proccess++;
                }
                break;
            case 11:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 12:
                if (PC_MenuWait(waitCount) > 7) {
                    proccess = 0;
                }
                break;
            }
        }

        // Two columns of eight; reverseHead bits dim uncarriable items
        void ccMenuCtrl::ItemDrawMenuDisp()
        {
            ccMenuList* ml;

            ml = &menuList[menu];
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            {
                int in;
                ccItemList* il;
                int i;

                in = 0;
                il = saveData->GetItemList(0);
                for (i = 0; i < 40; il++, i++) {
                    if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                        in = in + 1;
                    }
                }

                font->SetPos(87, 56);
                font->MakeNum(0, 2, in);
                font->MakePacketStr((char*)menuSlashStr, 0);
                font->MakeNum(0, 2, 40);
                {
                    int ins;
                    int i;

                    ins = 0;
                    std::span<ccItemList> stored = saveData->GetPlItemList();
                    il = stored.data();
                    for (i = 0; i < std::ssize(stored); il++, i++) {
                        if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                            ins++;
                        }
                    }

                    font->SetPos(159, 56);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), ins);
                    font->MakePacketStr((char*)menuSlashStr, 0);
                    font->MakeNum(0, imoq::DecimalDigits(std::ssize(stored)), std::ssize(stored));
                }
            }

            int n1;
            int df;
            std::vector<ccItemList> itlist(saveData->GetPlItemList().size());
            int kn;
            int ski;
            char str[177];
            int my;

            if (exceptionDisp == 1) {
                menuWindow->SetColor(7);
                menuKanji->SetColor(7);
                settingKanji[0]->SetColor(7);
                itemIcon->SetColor(7);
                font->SetColor(7);
            }
            else {
                menuWindow->SetColor(0);
                menuKanji->SetColor(0);
                settingKanji[0]->SetColor(0);
                itemIcon->SetColor(0);
                font->SetColor(0);
            }

            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(kanjiAlpha);
            settingKanji[0]->SetAlpha(kanjiAlpha);
            itemIcon->SetAlpha(kanjiAlpha);
            font->SetAlpha(kanjiAlpha);
            menuWindow->SetType(1);
            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);
            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos((ml->x + 2) * 14 + 23, 64.0f);
            menuWindow->DispButton(6);
            menuWindow->SetCenter(0.0f, 0.0f);
            if (kanjiAlpha > 0) {
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->SetPos((ml->page + 2) * 14 + 39, 84.0f);
                my = 0;
                menuKanji->MakePacket(my, 1);
                menuKanji->Extract(ccKanjiStrSeparate(itemMenuTag, ml->page));
            }

            n1 = ml->x;
            if (ml->y < ml->my) {
                n1--;
            }

            df = 3;
            if (exceptionDisp == 2) {
                df = 2;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, n1, ml->select + (ml->page << 8), alpha, df);
            SetPlItemList(ml->page, itlist, 0);
            if (kanjiAlpha > 0) {
                int i;
                ccItemList* il;
                int x;
                int y;

                kn = 0;
                ski = 0;
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[1]->SetClm(16, 0, 0, 1);
                font->SetType(1);
                str[0] = 0;
                for (i = 0; i < std::ssize(itlist); i++) {
                    il = &itlist[i];
                    if (il->category >= 0 && ml->dy <= i) {
                        ccKanjiStrcat(str, ccGetItemName(il), 16);
                        y = (kn + ski * 8) * 20 + 112;
                        if (exceptionDisp == 1) {
                            if (reverseHead & (1 << (i - ml->dy))) {
                                settingKanji[ski]->SetColor(0);
                                itemIcon->SetColor(0);
                                font->SetColor(0);
                            }
                            else {
                                settingKanji[ski]->SetColor(7);
                                itemIcon->SetColor(7);
                                font->SetColor(7);
                            }
                        }
                        else if (reverseHead & (1 << (i - ml->dy))) {
                            settingKanji[ski]->SetColor(8);
                            itemIcon->SetColor(8);
                            font->SetColor(8);
                        }
                        else {
                            settingKanji[ski]->SetColor(0);
                            itemIcon->SetColor(0);
                            font->SetColor(0);
                        }

                        settingKanji[ski]->SetAlpha(kanjiAlpha);
                        itemIcon->SetAlpha(kanjiAlpha);
                        font->SetAlpha(kanjiAlpha);
                        itemIcon->SetPos(51.0f, y - 2);
                        itemIcon->MakePacket(ccGetItemIcon(il->category, il->id), 1);
                        settingKanji[ski]->SetPos(67.0f, y);
                        settingKanji[ski]->MakePacket(kn, 1);
                        x = 235;
                        font->SetPos(x, y);
                        font->MakeNum(0, 2, il->num);
                        kn++;
                        if (kn >= 8) {
                            settingKanji[ski]->Extract(str);
                            str[0] = 0;
                            kn = 0;
                            ski++;
                        }

                        if (ski > 0) {
                            break;
                        }
                    }
                }

                if (kn) {
                    settingKanji[ski]->Extract(str);
                }
            }

            if (exceptionDisp == 2) {
                ccItemList* il;
                int x;
                int y;

                il = &itlist[ml->select];
                x = ml->x * 14 + 87;
                y = (ml->select - ml->dy) * 20 + 112;
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                menuKanjiPr->Extract(shopStr);
                menuKanjiPr->SetClm(16, 0, 0, 1);
                menuKanjiPr->SetColor(7);
                menuKanjiPr->SetAlpha(alpha);
                menuWindowPr->SetPos(x, y - 16);
                menuWindowPr->DispSquareW2(7, 2, 1, 0);
                menuWindowPr->DispSelectCursol(x, y, 10, 0, alpha, 6);
                menuKanjiPr->SetPos(x + 12, y);
                menuKanjiPr->MakePacket(3, 1);
                font->SetColor(22);
                font->SetAlpha(alpha);
                font->SetPos(x + 136, y);
                font->MakeNum(0, 2, waitCount);
                menuWindowPr->SetColor(7);
                menuWindowPr->SetAlpha(alpha);
                font->SetColor(7);
                font->SetAlpha(alpha);
                menuWindowPr->SetPos(x, y + 32);
                menuWindowPr->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(x + 12, y + 40);
                menuKanjiPr->MakePacket(4, 1);
                font->SetPos(x + 136, y + 40);
                font->MakeNum(0, 2, il->num);
                menuWindowPr->SetPos(x, y + 64);
                menuWindowPr->DispSquareW2(7, 2, 0, 0);
                menuKanjiPr->SetPos(x + 12, y + 72);
                menuKanjiPr->MakePacket(1, 1);
                font->SetPos(x + 136, y + 72);
                font->MakeNum(0, 2, saveData->GetItemNum(0, il->category, il->id));
            }
        }

        // Chaos Gate; greys out entries with nothing to show
        void ccMenuCtrl::GateMenu()
        {
            ccMenuList* ml = &menuList[menu];
            int i, y;
            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (firstTime) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                        menuFade->EntryFlash(8, 0x3040C0C0, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    }
                }
                ExtractListNames(this);
                y = 0;
                for (i = 0; i < std::ssize(saveData->gateOrderList[0]); i++) {
                    if (saveData->gateOrderList[game->GetServer()][i] >= 0) {
                        y++;
                    }
                }
                if (!y) {
                    reverseHead |= 4;
                }
                y = 0;
                for (i = 0; i < 20; i++) {
                    if (GateRecord(saveData, game->GetServer(), i) >= 0) {
                        y++;
                    }
                }
                if (!y) {
                    reverseHead |= 8;
                }
                y = 0;
                for (i = 0; i < 5; i++) {
                    if (saveData->townMoveFlag & (1 << i)) {
                        if (i != game->town) {
                            y++;
                        }
                    }
                }
                if (!y) {
                    reverseHead |= 0x10;
                }
                ++proccess;
                break;
            case 1:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                        menuFade->EntryFlash(8, 0x3040C0C0, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    }
                    cmndTargetFix = 0;
                    CloseMenu();
                }
                else if (i == saveData->assignPADok) {
                    ccChangeCmndTarget(0);

                    if (ml->select != 4 || eventMng->CheckOperate(16, 0)) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                    }
                    ChangeMenu();
                }
                break;
            }

            ccMsgData m;
            const char* str;

            m.emode = 0x100;
            str = gateMenuHelp[ml->select];
            m.str[0] = 0;
            m.str[1] = ccKanjiStrSeparate(str, 0);
            m.str[2] = ccKanjiStrSeparate(str, 1);
            m.str[3] = ccKanjiStrSeparate(str, 2);
            ccMsg->DispMsg(&m, 0);
        }

        // Event areas the gates refuse once event 40 has run
        static int gtClosedAreaTbl[16] = { 101, 92, 93, 94, 95, 96, 97, 98, 99, 118, 119, 123, 108, 16, 66, 91 };
        static int gtClosedAreaNum = 16;

        static inline int GtClosedArea(int area)
        {
            int closed;
            int i;

            closed = 0;
            if (EventStatus(saveData, 40)) {
                for (i = 0; i < gtClosedAreaNum; i++) {
                    if (area == gtClosedAreaTbl[i]) {
                        closed = 1;
                        break;
                    }
                }
            }

            return closed;
        }

        // Random learned words until unused; protected areas hack first
        void ccMenuCtrl::GtRandomMenu()
        {
            ccMenuList* ml;
            int i;
            int my;
            int ry;
            char str[177];
            WORDPARAM* wp;
            EVENTAREA_INFO* info;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                menuStatus = 0;
                bgStatus = 1;
                exceptionDisp = 0;
                proccess++;
                [[fallthrough]];
            case 1:
                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 0 && worldman->GetWordParamPtr(i)) {
                        my++;
                    }
                }

                ry = rand() % my;
                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 0 && worldman->GetWordParamPtr(i)) {
                        if (my == ry) {
                            temp[0] = i;
                            break;
                        }

                        my++;
                    }
                }

                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 1 && worldman->GetWordParamPtr(i)) {
                        my++;
                    }
                }

                ry = rand() % my;
                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 1 && worldman->GetWordParamPtr(i)) {
                        if (my == ry) {
                            temp[1] = i;
                            break;
                        }

                        my++;
                    }
                }

                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 2 && worldman->GetWordParamPtr(i)) {
                        my++;
                    }
                }

                ry = rand() % my;
                my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 2 && worldman->GetWordParamPtr(i)) {
                        if (my == ry) {
                            temp[2] = i;
                            break;
                        }

                        my++;
                    }
                }

                worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                if (!worldman->GetEventAreaNumber()) {
                    proccess++;
                }
                break;
            case 2:
                menuStatus = 1;
                exceptionDisp = 4;
                ml->y = 2;
                ml->select = 0;
                imoq::CopyText(str, "#B");
                imoq::AppendText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[0]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[1]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[2]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                OpenInfo2(gtMenuInfo, str);
                ccMsg->SetDispPos(39.0f, 444.0f);
                worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                proccess++;
                break;
            case 3:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 0) {
                        proccess++;
                    }
                    else {
                        proccess = 20;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 20;
                }
                break;
            case 4:
                if (!eventMng->CheckAreaCode(temp[0], temp[1], temp[2])) {
                    PC_GateRefused(temp[0], temp[1], temp[2]); // port/game/net_story.cpp: a solo area's message for the party
                    if (ccCheckTarget(cmndTargetPrev)) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    cmndTargetFix = 0;
                    CloseMenu();
                    break;
                }

                if (worldman->GetEventAreaNumber()) {
                    // Some event areas are closed once event 40 has run
                    if (GtClosedArea(worldman->GetEventAreaNumber())) {
                        proccess = 30;
                        break;
                    }

                    info = worldman->GetEventAreaInfo();
                    if (!CheckProtect(saveData, info->code) && info->server == game->GetServer()
                        && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7])) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                        ChangeMenu(kMenuGtHack);
                        break;
                    }
                }

                menuStatus = 3;
                bgStatus = 3;
                waitCount = 0;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 5:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];

                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    ccSpcManager.DeleteNoPartyMember();
                    if (!worldman->GetEventAreaNumber()) {
                        saveData->SetGateRecord(game->GetServer(), temp[0] * 1000000 + temp[1] * 1000 + temp[2]);
                    }

                    AddAreaCount(saveData);
                    PC_PartyGateOut(temp[0], temp[1], temp[2]); // port/game/net_presence.cpp: a party follows
                    worldman->SetGenerateCode(temp[0], temp[1], temp[2]);
                }
                break;
            case 20:
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 21:
                if (menuStatus == 0) {
                    exceptionDisp = 0;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 30:
                if (ccCheckTarget(cmndTargetPrev)) {
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                }

                cmndTargetFix = 0;
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 31:
                if (PC_MenuWait(waitCount) > 6) {
                    OpenTalk(&kiteSelfTalk[1], kiteSelfTalk[1].name);
                    proccess++;
                }
                break;
            case 32:
                if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        // UI mods' menu.act("gate", w1, w2, w3) (port/game/ui_actions.cpp, docs/ui-mods-api.md): a warp to
        // three words, from the gate's first page. It starts New Keyword as the page's OK does, and New
        // Keyword goes straight to its warp (step 9: the area code's check, the hack for a protected area,
        // the party's transfer out, the warp history): the mod's click was the confirm. The words: three
        // Kite knows, one of each column (as New Keyword lists them), or one of this server's event
        // keywords (Word List), or a warp in its history (Warp History). Null when it began, else why not.
        static int g_pcGateWarp[3] = { -1, -1, -1 };
        // UI mods' game.gate_status (port/game/ui_actions.cpp): what the gate's Warp/Cancel screen shows for
        // three words (GtNewMenuDisp: Battle Level, Element), and whether the warp would stop at the hack
        // questions (GtNewMenu step 9's check), worked out by generating the area as that screen does, then
        // putting the world manager back as it was (the generation rewrites its seeds, wordparam, area
        // number, field and dungeon types, and the field generator's seed and count). enemies: the area's
        // enemy group, what Battle Level is the highest of. From the gate's first page only. 0 when done.
        int PC_UiGatePreview(int w0, int w1, int w2, int* level, int* element, int* prot, int* story, short enemies[3])
        {
            if (!ccMenu || ccMenu->CheckMenuType() != 28 || !worldman || !worldman->wordparam || !game || !saveData) {
                return -1;
            }
            if (w0 < 0 || w1 < 0 || w2 < 0 || !worldman->GetWordParamPtr(w0) || !worldman->GetWordParamPtr(w1) || !worldman->GetWordParamPtr(w2)) {
                return -1;
            }
            static char keepMan[sizeof(WORLD_MAN)]; // (bytes: no constructor runs for a copy)
            static char keepParam[sizeof(WORDPARAM)];
            memcpy(keepMan, worldman, sizeof keepMan);
            memcpy(keepParam, worldman->wordparam, sizeof keepParam);
            unsigned int keepSeed = seed;
            int keepCount = randcnt;
            worldman->SimGenerateCode(w0, w1, w2);
            WORDPARAM* wpm = worldman->wordparam;
            int attr = worldman->GetFieldAttrb();
            int ltp;
            int lv;
            EVENTAREA_INFO* info = 0;
            if (worldman->GetEventAreaNumber() == 0) {
                ltp = wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
                lv = attr;
            }
            else {
                info = worldman->GetEventAreaInfo();
                ltp = info->enemy != 0xFF ? info->enemy : wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
                if (ltp < 0) {
                    ltp = 0;
                }
                lv = 6;
            }
            *level = ccAnalyzeEnemyList(game->server, lv, ltp);
            PC_EnemyGroupIds(game->server, lv, ltp, enemies);
            *element = attr;
            *story = info != 0;
            *prot = info && !CheckProtect(saveData, info->code) && info->server == game->GetServer()
                && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7]);
            memcpy(worldman->wordparam, keepParam, sizeof keepParam);
            memcpy(worldman, keepMan, sizeof keepMan);
            seed = keepSeed;
            randcnt = keepCount;
            return 0;
        }
        const char* PC_UiGateWarp(int w0, int w1, int w2)
        {
            int w[3] = { w0, w1, w2 };
            int server = game->GetServer();
            int i;
            bool ok;
            if (ccMenu->CheckMenuType() != 28 || ccMenu->proccess != 1) {
                return "not on the first page";
            }
            ok = true;
            for (i = 0; i < 3; i++) {
                ok = ok && w[i] >= 0 && w[i] < 480 && CheckWord(saveData, w[i]) && worldman->GetWordParamPart(w[i]) == i && worldman->GetWordParamPtr(w[i]);
            }
            if (!ok && w0 >= 0 && w1 >= 0 && w2 >= 0 && server >= 0 && server < 5) {
                for (i = 0; i < 20 && !ok; i++) {
                    ok = GateRecord(saveData, server, i) == w0 * 1000000 + w1 * 1000 + w2;
                }
                for (i = 0; i < 64 && !ok; i++) {
                    int a = saveData->gateOrderList[server][i];
                    EVENTAREA_INFO* e = a >= 0 ? worldman->GetEventAreaInfo(a) : 0;
                    ok = e && worldman->GetWordParamID(e->wordA) == w0 && worldman->GetWordParamID(e->wordB) == w1 && worldman->GetWordParamID(e->wordC) == w2;
                }
            }
            if (!ok) {
                return "unknown words";
            }
            ccChangeCmndTarget(0); // (GateMenu's OK, as for its pages)
            if (!ccMenu->still) {
                ccSleepAllThread();
                ccMenu->StillOn();
            }
            for (i = 0; i < 3; i++) {
                g_pcGateWarp[i] = w[i];
            }
            ccMenu->ChangeMenu(58);
            return 0;
        }
        // UI mods' menu.act("gate_town", server): Other Servers' warp to that server's root town, from the
        // gate's first page (port/game/ui_actions.cpp). It starts Other Servers as the page's OK does, and
        // Other Servers goes straight to its warp (step 10: the transfer out, the change of area), after its
        // own check that the story lets Kite leave. Null when it began, else why not.
        static int g_pcGateTown = -1;
        const char* PC_UiGateTown(int town)
        {
            if (ccMenu->CheckMenuType() != 28 || ccMenu->proccess != 1) {
                return "not on the first page";
            }
            if (town < 0 || town >= 5 || !(saveData->townMoveFlag & (1 << town)) || town == game->town) {
                return "can't go there";
            }
            if (!eventMng->CheckOperate(16, 0)) {
                return "not now"; // (the story keeps Kite here: Other Servers would close the menu)
            }
            ccChangeCmndTarget(0);
            if (!ccMenu->still) {
                ccSleepAllThread();
                ccMenu->StillOn();
            }
            g_pcGateTown = town;
            ccMenu->ChangeMenu(61);
            return 0;
        }
        // Address from one learned word per list; protected areas hack first
        void ccMenuCtrl::GtNewMenu()
        {
            ccMenuList* ml;
            int i;
            const char* strI;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ml->disp = 4;
                exceptionDisp = 0;
                menuStatus = 0;
                bgStatus = 1;
                temp[0] = 0;
                temp[1] = 0;
                temp[2] = 0;
                temp[3] = 0;
                temp[4] = 0;
                temp[5] = 0;
                reverseHead = 0;
                if (g_pcGateWarp[0] >= 0) { // (a UI mod's warp, PC_UiGateWarp: its words, then the warp)
                    for (i = 0; i < 3; i++) {
                        temp[i] = g_pcGateWarp[i];
                        g_pcGateWarp[i] = -1;
                    }
                    worldman->SimGenerateCode(temp[0], temp[1], temp[2]); // (as step 7, for step 9's checks)
                    proccess = 9;
                    break;
                }
                proccess++;
                [[fallthrough]];
            case 1:
                strI = gtNewInfo[0];
                ChangeInfo2(ccKanjiStrSeparate(strI, 0), ccKanjiStrSeparate(strI, 1));
                ccMsg->SetDispPos(39.0f, 444.0f);
                menuStatus = 1;
                exceptionDisp = 1;
                kanjiAlpha = -24;
                ml->index = 0;
                ml->y = 8;
                ml->dy = temp[3];
                ml->my = 0;
                ml->select = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 2:
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    int my;

                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    my = 0;
                    for (i = 0; i < ccKeywordIdLimit(); i++) {
                        if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (my == ml->select) {
                                temp[ml->index] = i;
                                temp[ml->index + 3] = ml->dy;
                                break;
                            }

                            my++;
                        }
                    }

                    proccess++;
                }
                else if (i == saveData->assignPADcancel) {
                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccMsg->Close();
                    proccess = 20;
                }
                break;
            case 3:
                strI = gtNewInfo[1];
                ChangeInfo2(ccKanjiStrSeparate(strI, 0), ccKanjiStrSeparate(strI, 1));
                ccMsg->SetDispPos(39.0f, 444.0f);
                menuStatus = 1;
                exceptionDisp = 2;
                kanjiAlpha = -24;
                ml->index = 1;
                ml->y = 8;
                ml->dy = temp[4];
                ml->my = 0;
                ml->select = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 4:
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    int my;

                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    my = 0;
                    for (i = 0; i < ccKeywordIdLimit(); i++) {
                        if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (my == ml->select) {
                                temp[ml->index] = i;
                                temp[ml->index + 3] = ml->dy;
                                break;
                            }

                            my++;
                        }
                    }

                    proccess++;
                }
                else if (i == saveData->assignPADcancel) {
                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 5:
                strI = gtNewInfo[2];
                ChangeInfo2(ccKanjiStrSeparate(strI, 0), ccKanjiStrSeparate(strI, 1));
                ccMsg->SetDispPos(39.0f, 444.0f);
                menuStatus = 1;
                exceptionDisp = 3;
                kanjiAlpha = -24;
                ml->index = 2;
                ml->y = 8;
                ml->dy = temp[5];
                ml->my = 0;
                ml->select = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 6:
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    int my;

                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    my = 0;
                    for (i = 0; i < ccKeywordIdLimit(); i++) {
                        if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (my == ml->select) {
                                temp[ml->index] = i;
                                temp[ml->index + 3] = ml->dy;
                                break;
                            }

                            my++;
                        }
                    }

                    proccess++;
                }
                else if (i == saveData->assignPADcancel) {
                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 3;
                }
                break;
            case 7: {
                char str[177];
                WORDPARAM* wp;

                imoq::CopyText(str, "#B");
                imoq::AppendText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[0]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[1]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                imoq::AppendText(str, " ");
                wp = worldman->GetWordParamPtr(temp[2]);
                ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                ChangeInfo2(gtMenuInfo, str);
                ccMsg->SetDispPos(39.0f, 444.0f);
                menuStatus = 1;
                exceptionDisp = 4;
                kanjiAlpha = -24;
                ml->y = 2;
                ml->select = 0;
                worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                proccess++;
                break;
            }
            case 8:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 0) {
                        proccess++;
                    }
                    else {
                        proccess = 5;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    kanjiAlpha = -24;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 5;
                }
                break;
            case 9:
                ccMsg->Close();
                if (!eventMng->CheckAreaCode(temp[0], temp[1], temp[2])) {
                    PC_GateRefused(temp[0], temp[1], temp[2]); // port/game/net_story.cpp: a solo area's message for the party
                    if (ccCheckTarget(cmndTargetPrev)) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    cmndTargetFix = 0;
                    CloseMenu();
                    break;
                }

                if (worldman->GetEventAreaNumber()) {
                    EVENTAREA_INFO* info;

                    // Some event areas are closed once event 40 has run
                    if (GtClosedArea(worldman->GetEventAreaNumber())) {
                        proccess = 30;
                        break;
                    }

                    info = worldman->GetEventAreaInfo();
                    if (!CheckProtect(saveData, info->code) && info->server == game->GetServer()
                        && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7])) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                        ChangeMenu(kMenuGtHack);
                        break;
                    }
                }

                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 10:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];

                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    int fn;

                    ccSpcManager.DeleteNoPartyMember();
                    fn = worldman->GetEventAreaNumber();
                    if (fn == 0 || fn == 36 || fn == 37 || fn == 38 || fn == 68 || fn == 69 || fn == 70 || fn == 92 || fn == 93 || fn == 94 || fn == 95 || fn == 96
                        || fn == 97 || fn == 98 || fn == 99 || fn == 118 || fn == 119) {
                        saveData->SetGateRecord(game->GetServer(), temp[0] * 1000000 + temp[1] * 1000 + temp[2]);
                    }

                    AddAreaCount(saveData);
                    PC_PartyGateOut(temp[0], temp[1], temp[2]); // port/game/net_presence.cpp: a party follows
                    worldman->SetGenerateCode(temp[0], temp[1], temp[2]);
                }
                break;
            case 20:
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 21:
                if (menuStatus == 0) {
                    exceptionDisp = 0;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 30:
                if (ccCheckTarget(cmndTargetPrev)) {
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                }

                cmndTargetFix = 0;
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 31:
                if (PC_MenuWait(waitCount) > 6) {
                    OpenTalk(&kiteSelfTalk[1], kiteSelfTalk[1].name);
                    proccess++;
                }
                break;
            case 32:
                if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        // Colour of word n by how many other chosen words exceed it
        static int ccGetGtNewColor(int w0, int w1, int w2, int x0, int x1, int x2, int n)
        {
            int col[3] = { 2, 4, 17 };
            int i;
            i = 0;

            switch (n) {
            case 0:
                if (x1 != 255 && w0 < w1) {
                    i++;
                }
                if (x2 != 255 && w0 < w2) {
                    i++;
                }
                break;
            case 1:
                if (x0 != 255 && w1 < w0) {
                    i++;
                }
                if (x2 != 255 && w1 < w2) {
                    i++;
                }
                break;
            case 2:
                if (x0 != 255 && w2 < w0) {
                    i++;
                }
                if (x1 != 255 && w2 < w1) {
                    i++;
                }
                break;
            }
            return col[i];
        }

        // Markers coloured by rank against the other two words
        extern "C" const char menuWordTitleStr[] = "WORD";
        void ccMenuCtrl::GtNewMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int i;
            int a = 0;
            int wi;
            int wn = 0;
            WORDPARAM* wp;
            int yb;
            int x;
            int y;
            int my;
            int dy;
            int lv;
            int ltp;
            WORDPARAM* wpm;
            EVENTAREA_INFO* info;
            WORDPARAM* twp[3] = {};
            WORDPARAM dwp;
            int aa;
            int aa1;
            float spd;

            ml = &menuList[menu];
            yb = 32;
            if (menu == kMenuGtNewT) {
                yb = 16;
            }

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuWindow->SetPos(39.0f, yb);
            menuWindow->DispSquare(29, 3, 0);
            menuWindow->SetType(1);
            if (exceptionDisp != 4) {
                y = yb + 112;
                menuWindow->SetPos(39.0f, y);
                if (ml->my > ml->y) {
                    menuWindow->DispSquareSB(8, 8, ml->dy, ml->my, 0, (char*)menuWordTitleStr);
                }
                else {
                    menuWindow->DispSquare(8, 8, (char*)menuWordTitleStr);
                }

                menuKanji->SetClm(16, 0, 0, 1);
                str[0] = 0;
                my = 0;
                dy = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && (wp = worldman->GetWordParamPtr(i)) != 0) {
                        if (ml->dy <= my) {
                            ccKanjiStrcat(str, wp->word, 16);
                            if (ml->select == my) {
                                wn = i;
                                menuWindow->DispSelectCursol(39.0f, y + 16 + dy * 20, 8, ml->select - ml->dy, alpha, 3);
                            }

                            if (reverseHead & (1 << dy)) {
                                menuKanji->SetColor(0);
                            }
                            else {
                                menuKanji->SetColor(7);
                            }

                            menuKanji->SetAlpha(kanjiAlpha);
                            menuKanji->SetPos(53.0f, y + 16 + dy * 20);
                            menuKanji->MakePacket(dy, 1);
                            dy++;
                        }

                        my++;
                        if (dy >= 8) {
                            break;
                        }
                    }
                }

                menuKanji->Extract(str);
            }
            else {
                imoq::CopyText(str, ccKanjiStrSeparate(gtNewStr0, 0));
                imoq::AppendText(str, ccKanjiStrSeparate(gtNewStr0, 1));
                imoq::AppendText(str, ccKanjiStrSeparate(gtNewStr0, 2));
                imoq::AppendText(str, ccKanjiStrSeparate(gtNewStr0, 3));
                imoq::AppendText(str, ccKanjiStrSeparate(gtNewStr0, worldman->GetFieldAttrb() + 4));
                ccKanjiStrcat(str, "Area Information", 16);
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->Extract(str);
                y = yb + 112;
                menuWindow->SetPos(39.0f, y);
                menuWindow->DispSquare(8, 2, 0);
                if (ml->y) {
                    for (i = 0; i < ml->y; i++) {
                        if (ml->select == i) {
                            menuWindow->DispSelectCursol(39.0f, y + 16 + i * 20, 8, ml->select, alpha, 3);
                        }

                        if (reverseHead & (1 << i)) {
                            menuKanji->SetColor(0);
                        }
                        else {
                            menuKanji->SetColor(7);
                        }

                        menuKanji->SetAlpha(kanjiAlpha);
                        menuKanji->SetPos(53.0f, y + 16 + i * 20);
                        menuKanji->MakePacket(i, 1);
                    }
                }
                else {
                    menuKanji->SetColor(7);
                    menuKanji->SetAlpha(kanjiAlpha);
                    menuKanji->SetPos(53.0f, y + 16);
                    menuKanji->MakePacket(5, 1);
                }

                y = yb + 192;
                menuWindow->SetPos(39.0f, y);
                menuWindow->DispSquare(8, 5, 0);
                menuKanji->SetColor(7);
                menuKanji->SetAlpha(kanjiAlpha);
                menuKanji->SetPos(53.0f, y + 16);
                menuKanji->MakePacket(2, 1);
                menuKanji->SetPos(53.0f, y + 76);
                menuKanji->MakePacket(3, 1);
                menuKanji->SetPos(109.0f, y + 96);
                menuKanji->MakePacket(4, 1);
                font->SetType(1);
                font->ctrl |= 0x10;
                font->SetColor(7);
                font->SetAlpha(kanjiAlpha);
                font->ccSprite::SetPos(95, y + 36);
                font->MakePacketStr((char*)"Lv.", 0);
                ltp = game->areaLevel;
                if (ltp <= 0 || game->area == 0) {
                    wpm = worldman->wordparam;
                    if (worldman->eventAreaNumber == 0) {
                        ltp = wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
                        lv = worldman->GetFieldAttrb();
                    }
                    else {
                        info = worldman->GetEventAreaInfo();
                        if (info->enemy != 0xFF) {
                            ltp = info->enemy;
                        }
                        else {
                            ltp = wpm->enemyOfs + ((wpm->areaLevel - 1) * 25 + 10);
                        }
                        if (ltp < 0) {
                            ltp = 0;
                        }

                        lv = 6;
                    }

                    ltp = ccAnalyzeEnemyList(game->server, lv, ltp);
                    game->areaLevel = ltp;
                }

                font->MakeNum(0, 2, ltp);
                itemIcon->SetTexPos(0, 320, 9);
                itemIcon->SetTexelSize(14, 16);
                itemIcon->SetDrawSize(14.0f, 16.0f);
                itemIcon->SetColor(7);
                itemIcon->SetAlpha(kanjiAlpha);
                itemIcon->SetPos(92.0f, y + 94);
                itemIcon->MakePacket(worldman->GetFieldAttrb(), 1);
            }

            y = yb + 112;
            menuWindow->SetPos(206.0f, y);
            menuWindow->DispSquare(17, 9, "STATUS");
            str[0] = 0;
            for (i = 0; i < 8; i++) {
                ccKanjiStrcat(str, gtNewStr1[i], 16);
            }

            settingKanji[4]->Extract(str);
            settingKanji[4]->SetClm(16, 0, 0, 1);
            str[0] = 0;
            for (i = 0; i < 4; i++) {
                ccKanjiStrcat(str, gtNewStr1[i + 8], 16);
            }

            settingKanji[5]->Extract(str);
            settingKanji[5]->SetClm(16, 0, 0, 1);
            settingKanji[4]->SetColor(7);
            settingKanji[4]->SetAlpha(alpha);
            for (i = 0; i < 8; i++) {
                settingKanji[4]->SetPos(220.0f, y + 16 + i * 20);
                settingKanji[4]->MakePacket(i, 1);
            }

            settingKanji[5]->SetColor(7);
            settingKanji[5]->SetAlpha(alpha);
            settingKanji[5]->SetPos(220.0f, y + 176);
            settingKanji[5]->MakePacket(0, 1);
            y = yb + 8;
            settingKanji[5]->SetColor(17);
            settingKanji[5]->SetAlpha(alpha);
            settingKanji[5]->SetPos(104.0f, y);
            settingKanji[5]->MakePacket(1, 1);
            settingKanji[5]->SetPos(216.0f, y);
            settingKanji[5]->MakePacket(2, 1);
            settingKanji[5]->SetPos(328.0f, y);
            settingKanji[5]->MakePacket(3, 1);
            if (exceptionDisp != 4) {
                x = (exceptionDisp - 1) * 112 + 92;
                y = yb + 27;
                menuWindow->SetTexPos(0, 216, 4);
                menuWindow->SetTexelSize(16, 16);
                a = ccSys->count % 24;
                if (a < 12) {
                    a = (a << 7) / 12;
                }
                else {
                    a = ((24 - a) << 7) / 12;
                }

                if (alpha < a) {
                    a = alpha;
                }

                menuWindow->SetAlpha(a);
                menuWindow->SetPos(x, y);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(0, 1);
                menuWindow->SetDrawSize(96.0f, 16.0f);
                menuWindow->MakePacket(4, 1);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(1, 1);
                menuWindow->SetPos(x, y + 16);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(2, 1);
                menuWindow->SetPos(x + 112, y + 16);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(3, 1);
                menuWindow->SetPos(x, y + 32);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(6, 1);
                menuWindow->SetDrawSize(96.0f, 16.0f);
                menuWindow->MakePacket(5, 1);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(7, 1);
            }

            x = 64;
            y = yb + 44;
            SetKanjiType(settingKanji[3], 2);
            settingKanji[3]->SetColor(7);
            settingKanji[3]->SetAlpha(alpha);
            settingKanji[3]->SetPos(64.0f, y);
            settingKanji[3]->Disp(ccKanjiStrSeparate(serverStr, game->GetServer()), 1);
            settingKanjiSend[3] = 0;
            settingKanji[3]->kt = 0;
            if (exceptionDisp > 0) {
                wi = exceptionDisp == 1 ? wn : temp[0];
                wp = worldman->GetWordParamPtr(wi);
                if (wp) {
                    x = 104;
                    settingKanji[0]->SetPos(104.0f, y + 2);
                    settingKanji[0]->SetColor(7);
                    settingKanji[0]->SetAlpha(alpha);
                    settingKanji[0]->Disp(wp->word);
                    settingKanjiSend[0] = 0;
                    settingKanji[0]->kt = 0;
                }
            }

            if (exceptionDisp >= 2) {
                wi = exceptionDisp == 2 ? wn : temp[1];
                wp = worldman->GetWordParamPtr(wi);
                if (wp) {
                    x += 112;
                    settingKanji[1]->SetPos(x, y + 2);
                    settingKanji[1]->SetColor(7);
                    settingKanji[1]->SetAlpha(alpha);
                    settingKanji[1]->Disp(wp->word);
                    settingKanjiSend[1] = 0;
                    settingKanji[1]->kt = 0;
                }
            }

            if (exceptionDisp >= 3) {
                wi = exceptionDisp == 3 ? wn : temp[2];
                wp = worldman->GetWordParamPtr(wi);
                if (wp) {
                    settingKanji[2]->SetPos(x + 112, y + 2);
                    settingKanji[2]->SetColor(7);
                    settingKanji[2]->SetAlpha(alpha);
                    settingKanji[2]->Disp(wp->word);
                    settingKanjiSend[2] = 0;
                    settingKanji[2]->kt = 0;
                }
            }

            y = yb + 116;
            for (i = 0; i < 3; i++) {
                x = i * 44 + 336;
                menuWindow->SetTexPos(0, 216, 4);
                menuWindow->SetTexelSize(16, 16);
                if (i == exceptionDisp - 1) {
                    menuWindow->SetAlpha(a);
                }
                else {
                    menuWindow->SetAlpha(alpha);
                }

                menuWindow->SetPos(x, y);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(0, 1);
                menuWindow->SetDrawSize(10.0f, 16.0f);
                menuWindow->MakePacket(4, 1);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(1, 1);
                menuWindow->SetPos(x, y + 16);
                menuWindow->SetDrawSize(16.0f, 168.0f);
                menuWindow->MakePacket(2, 1);
                menuWindow->SetPos(26.0f + x, 16.0f + y);
                menuWindow->SetDrawSize(16.0f, 168.0f);
                menuWindow->MakePacket(3, 1);
                menuWindow->SetPos(x, y + 184);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(6, 1);
                menuWindow->SetDrawSize(10.0f, 16.0f);
                menuWindow->MakePacket(5, 1);
                menuWindow->SetDrawSize(16.0f, 16.0f);
                menuWindow->MakePacket(7, 1);
            }

            dwp.pri = 0;
            dwp.fieldType = 0xFF;
            dwp.dungeonSize = 0;
            dwp.weather = 0xFF;
            dwp.ground = 0xFF;
            dwp.object = 0xFF;
            dwp.areaLevel = 0xFF;
            dwp.enemyOfs = 0xFF;
            dwp.itemOfs = 0xFF;
            dwp.circleOfs = 0xFF;
            switch (exceptionDisp) {
            case 1:
                twp[0] = worldman->GetWordParamPtr(wn);
                twp[1] = &dwp;
                twp[2] = &dwp;
                break;
            case 2:
                twp[0] = worldman->GetWordParamPtr(temp[0]);
                twp[1] = worldman->GetWordParamPtr(wn);
                twp[2] = &dwp;
                break;
            case 3:
                twp[0] = worldman->GetWordParamPtr(temp[0]);
                twp[1] = worldman->GetWordParamPtr(temp[1]);
                twp[2] = worldman->GetWordParamPtr(wn);
                break;
            case 4:
                twp[0] = worldman->GetWordParamPtr(temp[0]);
                twp[1] = worldman->GetWordParamPtr(temp[1]);
                twp[2] = worldman->GetWordParamPtr(temp[2]);
                break;
            }

            y = yb + 136;
            menuWindowA->SetTexPos(0, 192, 2);
            menuWindowA->SetTexelSize(32, 24);
            aa = alpha - (alpha >> 3);
            aa1 = alpha - (alpha >> 1);
            for (i = 0; i < std::ssize(twp); i++) {
                x = i * 44 + 357;
                if (twp[i]->fieldType != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->fieldType, twp[1]->fieldType, twp[2]->fieldType, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->dungeonSize != 0) {
                    int ds0;
                    int ds1;
                    int ds2;

                    // An unset dungeon size is 0; the ranking still skips 255
                    ds0 = twp[0]->dungeonSize;
                    ds1 = twp[1]->dungeonSize;
                    ds2 = twp[2]->dungeonSize;
                    if (ds0 == 0) {
                        ds0 = 255;
                    }
                    if (ds1 == 0) {
                        ds1 = 255;
                    }
                    if (ds2 == 0) {
                        ds2 = 255;
                    }
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 20);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, ds0, ds1, ds2, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 20);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->weather != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 40);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->weather, twp[1]->weather, twp[2]->weather, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 40);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->ground != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 60);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->ground, twp[1]->ground, twp[2]->ground, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 60);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->object != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 80);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->object, twp[1]->object, twp[2]->object, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 80);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->areaLevel != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 100);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->areaLevel, twp[1]->areaLevel, twp[2]->areaLevel, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 100);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->enemyOfs != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 120);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->enemyOfs, twp[1]->enemyOfs, twp[2]->enemyOfs, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 120);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->itemOfs != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 140);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->itemOfs, twp[1]->itemOfs, twp[2]->itemOfs, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 140);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }

                if (twp[i]->circleOfs != 0xFF) {
                    menuWindowA->SetColor(7);
                    menuWindowA->SetAlpha(aa);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 160);
                    menuWindowA->Scale(0.5f);
                    menuWindowA->MakePacket(0, 1);
                    menuWindowA->SetColor(ccGetGtNewColor(twp[0]->pri, twp[1]->pri, twp[2]->pri, twp[0]->circleOfs, twp[1]->circleOfs, twp[2]->circleOfs, i));
                    menuWindowA->SetAlpha(aa1);
                    menuWindowA->SetDrawSize(32.0f, 24.0f);
                    menuWindowA->SetCenter(-16.0f, -12.0f);
                    menuWindowA->SetPos(x, y + 160);
                    spd = 1.2f + (rand() % 600) / 1000.0f;
                    menuWindowA->Scale(spd);
                    menuWindowA->MakePacket(1, 1);
                }
            }
        }

        // Gate from the order list; protected areas hack first
        void ccMenuCtrl::GtListMenu()
        {
            ccMenuList* ml;
            int i;
            short gateList[64];
            ccEvMsgData m;
            EVENTAREA_INFO* info;
            char str[177];
            WORDPARAM* wp;

            ml = &menuList[menu];
            ml->my = 0;
            for (i = 0; i < std::ssize(saveData->gateOrderList[0]); i++) {
                if (saveData->gateOrderList[game->GetServer()][i] >= 0) {
                    gateList[ml->my] = saveData->gateOrderList[game->GetServer()][i];
                    ml->my++;
                }
            }

            switch (proccess) {
            case 0:
                bgStatus = 1;
                ml->disp = 4;
                if (ml->my == 0) {
                    OpenInfo1(gtListMenuWarn);
                    proccess = 10;
                    break;
                }

                ml->index = 0;
                ml->dy = 0;
                proccess++;
                break;
            case 1:
                ml->x = 23;
                ml->select = ml->index;
                if (ml->my > 8) {
                    ml->y = 8;
                }
                else {
                    ml->y = ml->my;
                }

                ml->disp = 4;
                menuStatus = 1;
                exceptionDisp = 1;
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 2:
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ml->index = ml->select;
                    proccess++;
                }

                m.emode = 0x100;
                m.name = 0;
                m.str = gateWordListMsg[gateList[ml->select]];
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:
                if (menuStatus == 0) {
                    info = ccGetEventAreaInfo(gateList[ml->index]);
                    temp[0] = worldman->GetWordParamID(info->wordA);
                    temp[1] = worldman->GetWordParamID(info->wordB);
                    temp[2] = worldman->GetWordParamID(info->wordC);
                    menuStatus = 1;
                    exceptionDisp = 4;
                    ml->y = 2;
                    ml->select = 0;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    imoq::CopyText(str, "#B");
                    imoq::AppendText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[0]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[1]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[2]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    OpenInfo2(gtMenuInfo, str);
                    ccMsg->SetDispPos(39.0f, 444.0f);
                    worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 0) {
                        proccess += 2;
                    }
                    else {
                        menuStatus = 3;
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                }
                break;
            case 5:
                if (menuStatus == 0) {
                    proccess = 1;
                }
                break;
            case 6:
                if (!eventMng->CheckAreaCode(temp[0], temp[1], temp[2])) {
                    PC_GateRefused(temp[0], temp[1], temp[2]); // port/game/net_story.cpp: a solo area's message for the party
                    if (ccCheckTarget(cmndTargetPrev)) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    cmndTargetFix = 0;
                    CloseMenu();
                    break;
                }

                if (worldman->GetEventAreaNumber()) {
                    EVENTAREA_INFO* info;

                    // Some event areas are closed once event 40 has run
                    if (GtClosedArea(worldman->GetEventAreaNumber())) {
                        proccess = 30;
                        break;
                    }

                    info = worldman->GetEventAreaInfo();
                    if (!CheckProtect(saveData, info->code) && info->server == game->GetServer()
                        && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7])) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                        ChangeMenu(kMenuGtHack);
                        break;
                    }
                }

                menuStatus = 3;
                bgStatus = 3;
                waitCount = 0;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 7:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];

                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    ccSpcManager.DeleteNoPartyMember();
                    AddAreaCount(saveData);
                    PC_PartyGateOut(temp[0], temp[1], temp[2]); // port/game/net_presence.cpp: a party follows
                    worldman->SetGenerateCode(temp[0], temp[1], temp[2]);
                }
                break;
            case 10:
                if (ccMsg->Check()) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 30:
                if (ccCheckTarget(cmndTargetPrev)) {
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                }

                cmndTargetFix = 0;
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 31:
                if (PC_MenuWait(waitCount) > 6) {
                    OpenTalk(&kiteSelfTalk[1], kiteSelfTalk[1].name);
                    proccess++;
                }
                break;
            case 32:
                if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        // Marks gates already opened
        void ccMenuCtrl::GtListMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            short gateList[64];
            int my;
            int dy;
            int i;
            int y;
            EVENTAREA_INFO* info;

            if (exceptionDisp == 4) {
                GtNewMenuDisp();
                return;
            }

            ml = &menuList[menu];
            my = 0;

            for (i = 0; i < std::ssize(saveData->gateOrderList[0]); i++) {
                if (saveData->gateOrderList[game->GetServer()][i] >= 0) {
                    gateList[my] = saveData->gateOrderList[game->GetServer()][i];
                    my++;
                }
            }

            font->SetType(1);
            font->ctrl |= 0x10;

            menuWindow->SetPos(39.0f, 96.0f);
            if (ml->my > ml->y) {
                menuWindow->DispSquareSB(ml->x, ml->y, ml->dy, ml->my, 0, (char*)menuWordTitleStr);
            }
            else {
                menuWindow->DispSquare(ml->x, ml->y, (char*)menuWordTitleStr);
            }
            for (i = 0; i < my; i++) {
                if (i >= ml->dy) {
                    dy = i - ml->dy;
                    if (dy < ml->y) {
                        y = dy * 20 + 112;
                        if (ml->select == i) {
                            menuWindow->DispSelectCursol(39.0f, y, ml->x, ml->select, alpha, 3);
                        }
                        settingKanji[dy]->SetColor(7);
                        settingKanji[dy]->SetAlpha(alpha);

                        imoq::CopyText(str, " ");
                        imoq::AppendText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));
                        info = worldman->GetEventAreaInfo(gateList[i]);
                        imoq::AppendText(str, " ");
                        imoq::AppendText(str, info->wordA);
                        imoq::AppendText(str, " ");
                        imoq::AppendText(str, info->wordB);
                        imoq::AppendText(str, " ");
                        imoq::AppendText(str, info->wordC);
                        imoq::AppendText(str, "                ");

                        settingKanji[dy]->SetAlpha(alpha);
                        settingKanji[dy]->SetPos(67.0f, y);
                        settingKanji[dy]->Disp(str);
                        settingKanjiSend[dy] = 0;

                        if (GateMark(saveData, game->GetServer(), gateList[i])) {
                            menuWindow->SetType(1);
                            menuWindow->SetColor(7);
                            menuWindow->SetAlpha(alpha);
                            menuWindow->SetPos(53.0f, y);
                            menuWindow->MakePacket(28, 1);
                        }
                    }
                    else {
                        break;
                    }
                }
            }
        }

        // Record = w0 * 1000000 + w1 * 1000 + w2
        void ccMenuCtrl::GtRecordMenu()
        {
            ccMenuList* ml;
            int i;
            int y;
            int wi;
            char str[177];
            WORDPARAM* wp;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                bgStatus = 1;
                ml->disp = 4;
                ml->my = 0;
                for (i = 0; i < 20; i++) {
                    if (GateRecord(saveData, game->GetServer(), i) >= 0) {
                        ml->my++;
                    }
                }

                if (ml->my == 0) {
                    OpenInfo1(gtListMenuWarn);
                    proccess = 10;
                    break;
                }

                ml->index = 0;
                ml->dy = 0;
                proccess++;
                break;
            case 1:
                ml->x = 23;
                ml->select = ml->index;
                if (ml->my > 8) {
                    ml->y = 8;
                }
                else {
                    ml->y = ml->my;
                }

                ml->disp = 4;
                menuStatus = 1;
                exceptionDisp = 1;
                proccess++;
                break;
            case 2:
                SelectScr(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ml->index = ml->select;
                    proccess++;
                }
                break;
            case 3:
                if (menuStatus == 0) {
                    y = 0;
                    for (i = 0; i < 20; i++) {
                        wi = GateRecord(saveData, game->GetServer(), i);
                        if (wi >= 0) {
                            if (y >= ml->dy && ml->index == y) {
                                break;
                            }

                            y++;
                        }
                    }

                    temp[0] = wi / 1000000;
                    temp[1] = wi % 1000000 / 1000;
                    temp[2] = wi % 1000;
                    menuStatus = 1;
                    exceptionDisp = 4;
                    ml->y = 2;
                    ml->select = 0;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    imoq::CopyText(str, "#B");
                    imoq::AppendText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[0]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[1]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    imoq::AppendText(str, " ");
                    wp = worldman->GetWordParamPtr(temp[2]);
                    ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                    OpenInfo2(gtMenuInfo, str);
                    ccMsg->SetDispPos(39.0f, 444.0f);
                    worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 0) {
                        proccess += 2;
                    }
                    else {
                        menuStatus = 3;
                        proccess++;
                    }
                }
                else if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                }
                break;
            case 5:
                if (menuStatus == 0) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 1;
                }
                break;
            case 6:
                if (!eventMng->CheckAreaCode(temp[0], temp[1], temp[2])) {
                    PC_GateRefused(temp[0], temp[1], temp[2]); // port/game/net_story.cpp: a solo area's message for the party
                    if (ccCheckTarget(cmndTargetPrev)) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    cmndTargetFix = 0;
                    CloseMenu();
                    break;
                }

                if (worldman->GetEventAreaNumber()) {
                    EVENTAREA_INFO* info;

                    // Some event areas are closed once event 40 has run
                    if (GtClosedArea(worldman->GetEventAreaNumber())) {
                        proccess = 30;
                        break;
                    }

                    info = worldman->GetEventAreaInfo();
                    if (!CheckProtect(saveData, info->code) && info->server == game->GetServer()
                        && (info->protect[1] || info->protect[3] || info->protect[5] || info->protect[7])) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                        ChangeMenu(kMenuGtHack);
                        break;
                    }
                }

                menuStatus = 3;
                bgStatus = 3;
                waitCount = 0;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 7:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];

                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    ccSpcManager.DeleteNoPartyMember();
                    AddAreaCount(saveData);
                    PC_PartyGateOut(temp[0], temp[1], temp[2]); // port/game/net_presence.cpp: a party follows
                    worldman->SetGenerateCode(temp[0], temp[1], temp[2]);
                }
                break;
            case 10:
                if (ccMsg->Check()) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 30:
                if (ccCheckTarget(cmndTargetPrev)) {
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                }

                cmndTargetFix = 0;
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 31:
                if (PC_MenuWait(waitCount) > 6) {
                    OpenTalk(&kiteSelfTalk[1], kiteSelfTalk[1].name);
                    proccess++;
                }
                break;
            case 32:
                if (ccMsg->Check()) {
                    CloseMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::GtRecordMenuDisp()
        {
            ccMenuList* ml;
            char str[177];
            int y;
            int i;
            int wi;
            int dy;
            WORDPARAM* wp;

            if (exceptionDisp == 4) {
                GtNewMenuDisp();
                return;
            }

            ml = &menuList[menu];

            font->SetType(1);
            font->ctrl |= 0x10;

            menuWindow->SetPos(39.0f, 96.0f);
            if (ml->my > ml->y) {
                menuWindow->DispSquareSB(ml->x, ml->y, ml->dy, ml->my, 0, (char*)menuWordTitleStr);
            }
            else {
                menuWindow->DispSquare(ml->x, ml->y, (char*)menuWordTitleStr);
            }

            y = 0;
            for (i = 0; i < 20; i++) {
                wi = GateRecord(saveData, game->GetServer(), i);
                if (wi >= 0) {
                    if (y >= ml->dy) {
                        dy = y - ml->dy;
                        if (dy < ml->y) {
                            if (ml->select == y) {
                                menuWindow->DispSelectCursol(39.0f, dy * 20 + 112, ml->x, ml->select, alpha, 3);
                            }
                            settingKanji[dy]->SetColor(7);
                            imoq::CopyText(str, ccKanjiStrSeparate(serverStr, game->GetServer()));

                            imoq::AppendText(str, " ");
                            wp = worldman->GetWordParamPtr(wi / 1000000);
                            ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                            imoq::AppendText(str, " ");
                            wp = worldman->GetWordParamPtr(wi % 1000000 / 1000);
                            ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));
                            imoq::AppendText(str, " ");
                            wp = worldman->GetWordParamPtr(wi % 1000);
                            ccKanjiStrcat(str, wp->word, ccKanjiStrlen(wp->word));

                            settingKanji[dy]->SetAlpha(alpha);
                            settingKanji[dy]->SetPos(53.0f, dy * 20 + 112);
                            settingKanji[dy]->Disp(str);
                            settingKanjiSend[dy] = 0;
                        }
                        else {
                            break;
                        }
                    }

                    y++;
                }
            }
        }

        // Travel to another root town
        void ccMenuCtrl::GtTownMenu()
        {
            ccMenuList* ml;
            short townList[5];
            char str[177];
            int i;
            int y;
            ccMsgData m;
            const char* strh;
            ccSpcChar* spc;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                i = g_pcGateTown; // (a UI mod's warp, PC_UiGateTown: after the check below, straight to it)
                g_pcGateTown = -1;
                if (!eventMng->CheckOperate(16, 0)) {
                    if (ccCheckTarget(cmndTargetPrev)) {
                        cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }

                    cmndTargetFix = 0;
                    CloseMenu();
                    break;
                }
                if (i >= 0) {
                    ml->index = i; // (as step 5's OK)
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    menuStatus = 3;
                    waitCount = 0;
                    proccess = 10;
                    break;
                }

                bgStatus = 1;
                ml->y = 0;
                str[0] = 0;
                for (i = 0; i < 5; i++) {
                    if ((saveData->townMoveFlag & (1 << i)) && i != game->town) {
                        townList[ml->y] = i;
                        ml->y++;
                        ccKanjiStrcat(str, ccKanjiStrSeparate(gtTownMenuStr, i), 16);
                    }
                }

                if (ml->y == 0) {
                    OpenInfo1(gtTownMenuWarn);
                    proccess = 1;
                    break;
                }

                ml->disp = 8;
                menuStatus = 1;
                exceptionDisp = 1;
                menuKanji->Extract(str);
                proccess = 2;
                break;
            case 1:
                if (ccMsg->Check()) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccMsg->Close();
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                break;
            case 2:
                y = 0;
                for (i = 0; i < 5; i++) {
                    if ((saveData->townMoveFlag & (1 << i)) && i != game->town) {
                        townList[y] = i;
                        y++;
                    }
                }

                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    ccChangeCmndTarget(cmndTargetPrev);
                    BackMenu();
                }
                else if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    ml->index = townList[ml->select];
                    proccess++;
                }

                m.emode = 0x100;
                strh = gtTownMenuHelp[townList[ml->select]];
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(strh, 0);
                m.str[2] = ccKanjiStrSeparate(strh, 1);
                m.str[3] = ccKanjiStrSeparate(strh, 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 3:
                if (!menuStatus) {
                    proccess++;
                }
                break;
            case 4:
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->page = ml->select;
                ml->select = 0;
                SetKanji(menuKanji, dialogDefault);
                imoq::CopyText(str, gtMenuInfo);
                imoq::AppendText(str, ccKanjiStrSeparate(gtTownMenuStr, ml->index));
                imoq::AppendText(str, ".");
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 5:
                Select(0, 0, 0);
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                }
                else if (i == saveData->assignPADok) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    if (ml->select == 1) {
                        menuStatus = 3;
                        proccess++;
                    }
                    else {
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                        bgStatus = 3;
                        menuStatus = 3;
                        waitCount = 0;
                        proccess = 10;
                    }
                }
                break;
            case 6:
                if (!menuStatus) {
                    ml->x = 9;
                    ml->select = ml->page;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 0;
                }
                break;
            case 10:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        spc = (ccSpcChar*)ccPartyManager.memberChar[i];
                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    ccSpcManager.DeleteNoPartyMember();
                    if (ml->index == 4 && saveData->eventStatus[51]) {
                        ml->index = 5;
                    }

                    PC_PartyGateTown(ml->index); // port/game/net_presence.cpp: a party follows
                    game->ChangeArea(0, ml->index);
                }
                break;
            }
        }

        // Marks towns with an unread gate word
        void ccMenuCtrl::GtTownMenuDisp()
        {
            int i;
            short townList[5];
            int ty;
            int j;
            ty = 0;
            for (i = 0; i < 5; i++) {
                if (saveData->townMoveFlag & (1 << i)) {
                    if (i != game->town) {
                        townList[ty] = i;
                        ty++;
                    }
                }
            }

            for (i = 0; i < ty; i++) {
                for (j = 0; j < 160; j++) {
                    if (GateMark(saveData, townList[i], j)) {
                        menuWindowPr->SetType(1);
                        menuWindowPr->SetColor(7);
                        menuWindowPr->SetAlpha(alpha);
                        menuWindowPr->SetPos(53.0f, i * 20 + 112);
                        menuWindowPr->MakePacket(28, 1);
                        break;
                    }
                }
            }
        }

        static const char* hackCrystalOn[16] = {
            "OBJ_xdhon05", "OBJ_xdhon06", "OBJ_xdhon07", "OBJ_xdhon08", "OBJ_xdhon09", "OBJ_xdhon10", "OBJ_xdhon11", "OBJ_xdhon12",
            "OBJ_xdhon13", "OBJ_xdhon14", "OBJ_xdhon15", "OBJ_xdhon16", "OBJ_xdhon01", "OBJ_xdhon02", "OBJ_xdhon03", "OBJ_xdhon04",
        };
        static const char* hackCrystalOnF[16] = {
            "OBJ_xdhon05f", "OBJ_xdhon06f", "OBJ_xdhon07f", "OBJ_xdhon08f", "OBJ_xdhon09f", "OBJ_xdhon10f", "OBJ_xdhon11f", "OBJ_xdhon12f",
            "OBJ_xdhon13f", "OBJ_xdhon14f", "OBJ_xdhon15f", "OBJ_xdhon16f", "OBJ_xdhon01f", "OBJ_xdhon02f", "OBJ_xdhon03f", "OBJ_xdhon04f",
        };
        static const char* hackCrystalOff[16] = {
            "OBJ_xdhoff05", "OBJ_xdhoff06", "OBJ_xdhoff07", "OBJ_xdhoff08", "OBJ_xdhoff09", "OBJ_xdhoff10", "OBJ_xdhoff11", "OBJ_xdhoff12",
            "OBJ_xdhoff13", "OBJ_xdhoff14", "OBJ_xdhoff15", "OBJ_xdhoff16", "OBJ_xdhoff01", "OBJ_xdhoff02", "OBJ_xdhoff03", "OBJ_xdhoff04",
        };
        // Hides crystals beyond each core's protect count
        ccHackMenu::ccHackMenu(ccStream * c)
        {
            int i;
            ccObj* obj;
            EVENTAREA_INFO* info;

            crystal = 0;
            frame = 0;
            complete = 0;
            fontStatus = 0;
            fontAlpha = 0;
            select = 0;
            selectOld = 0;
            selectCnt = 0;
            info = worldman->GetEventAreaInfo();
            for (i = 0; i < std::ssize(setNum); i++) {
                setNum[i] = 0;
            }

            ccs = c;
            layer = new ccLayer(127, 0);
            maskLayer = new ccLayer(128, 0);
            camAnm = new ccAnm;
            camAnm->SetAnm(ccs, "ANM_xdhcamer", 0);
            camAnm->AnimateForward();
            backAnm = new ccAnm;
            backAnm->SetAnm(ccs, "ANM_xdhback0", 0);
            backAnm->AnimateForward();
            backAnm->SetFogSw(0);
            crystalAnm = new ccAnm;
            crystalAnm->SetAnm(ccs, "ANM_xdhcrys0", 0);
            crystalAnm->AnimateForward();
            crystalAnm->SetFogSw(0);
            ccSubstSearchResult resultOn;
            int s;

            crystalAnm->GetSubstAdrs("OBJ_xdhon*", &resultOn);
            for (const auto& match : resultOn.entries) {
                static_cast<ccObj*>(match.adrs)->dispSW = 0;
            }

            for (s = 0; s < 4; s++) {
                for (i = 0; i < 4; i++) {
                    if (i >= info->protect[s * 2 + 1]) {
                        obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOff[s * 4 + i], 0);
                        obj->dispSW = 0;
                    }
                }
            }

            sceVu0CopyMatrix(mat, ((ccObj*)crystalAnm->GetSubstAdrsF("OBJ_xdhroll", 0))->matrix);
            frameAnm = new ccAnm;
            frameAnm->SetAnm(ccs, "ANM_xdhfram0", 0);
            frameAnm->AnimateForward();
            frameAnm->SetFogSw(0);
            compAnm = new ccAnm;
            compAnm->SetAnm(ccs, "ANM_xdhcomp0", 0);
            compAnm->AnimateForward();
            compAnm->SetFogSw(0);
            hackMask = new ccSprite;
            hackMask->SetPrim(4, 0);
            SetAlphaBlendType(hackMask, 1);
            hackMask->SetTex("xdhhack", "TEX_xdhroma1", 1);
            hackMask->SetDrawLayer(maskLayer);
            hackMask->SetTexPos(0, 0, 4);
            hackMask->SetTexelSize(56, 48);
            hackMask->SetDrawSize(56.0f, 50.0f);
        }

        // Crystals show as unused, set, or beyond the protect count
        void ccHackMenu::Draw()
        {
            EVENTAREA_INFO* info;
            int anm;

            info = worldman->GetEventAreaInfo();
            SetView(layer);
            anm = backAnm->AnimateForward();
            backAnm->Draw();
            if (anm) {
                backAnm->SetAnm(ccs, "ANM_xdhback1", 0);
                backAnm->SetFogSw(0);
            }

            if (crystal) {
                float p2;
                ccObj* obj;
                sceVu0FMATRIX m;
                int s;
                int i;
                int ix;

                crystalAnm->AnimateForward();

                p2 = -1.5707964f;
                p2 = p2 * select + selectCnt * p2 / 10.0f;
                if (p2 > 3.1415927f) {
                    p2 = p2 - 3.1415927f - 3.1415927f;
                }
                else if (p2 < -3.1415927f) {
                    p2 = 3.1415927f + (3.1415927f + p2);
                }

                obj = (ccObj*)crystalAnm->GetSubstAdrsF("OBJ_xdhroll", 0);
                sceVu0UnitMatrix(m);
                sceVu0RotMatrixZ(m, m, p2);
                sceVu0MulMatrix(obj->matrix, mat, m);
                obj->matCalcSW = 1;
                for (s = 0; s < std::ssize(setNum); s++) {
                    for (i = 0; i < 4; i++) {
                        ix = s * 4 + i;
                        if (i >= info->protect[s * 2 + 1]) {
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOff[ix], 0);
                            obj->dispSW = 0;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOn[ix], 0);
                            obj->dispSW = 0;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOnF[ix], 0);
                            obj->dispSW = 0;
                        }
                        else if (i < setNum[s]) {
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOff[ix], 0);
                            obj->dispSW = 0;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOn[ix], 0);
                            obj->dispSW = 3;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOnF[ix], 0);
                            obj->dispSW = 3;
                        }
                        else {
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOff[ix], 0);
                            obj->dispSW = 3;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOn[ix], 0);
                            obj->dispSW = 0;
                            obj = (ccObj*)crystalAnm->GetSubstAdrsF(hackCrystalOnF[ix], 0);
                            obj->dispSW = 0;
                        }
                    }
                }

                crystalAnm->Draw();
            }

            if (frame) {
                frameAnm->AnimateForward();
                frameAnm->Draw();
            }

            if (complete) {
                compAnm->AnimateForward();
                compAnm->Draw();
            }
            if (PC_IsFixedTick()) {
                switch (fontStatus) {
                case 0:
                    fontAlpha = 0;
                    break;
                case 1:
                    fontAlpha += 16;
                    if (fontAlpha >= 128) {
                        fontAlpha = 128;
                        fontStatus = 2;
                    }
                    break;
                case 2:
                    fontAlpha = 128;
                    break;
                case 3:
                    fontAlpha -= 6;
                    if (fontAlpha <= 0) {
                        fontAlpha = 0;
                        fontStatus = 0;
                    }
                    break;
                }
            }

            if (fontAlpha) {
                {
                    int c;
                    int l;
                    int i;
                    int num0;
                    int num1;
                    int req;
                    char str[4];

                    font->SetType(2);
                    for (c = 0; c < 2; c++) {
                        for (l = 0; l < 13; l++) {
                            i = c * 13 + l;
                            num0 = saveData->GetItemNum(0, 15, i);
                            num1 = num0;
                            req = 0;
                            if (info->protect[1] && info->protect[0] == i) {
                                req = info->protect[1];
                                num1 = num0 - setNum[0];
                            }
                            else if (info->protect[3] && info->protect[2] == i) {
                                req = info->protect[3];
                                num1 = num0 - setNum[1];
                            }
                            else if (info->protect[5] && info->protect[4] == i) {
                                req = info->protect[5];
                                num1 = num0 - setNum[2];
                            }
                            else if (info->protect[7] && info->protect[6] == i) {
                                req = info->protect[7];
                                num1 = num0 - setNum[3];
                            }

                            if (req) {
                                if (req <= num0) {
                                    font->SetColor(22);
                                }
                                else {
                                    font->SetColor(18);
                                }
                            }
                            else {
                                font->SetColor(17);
                            }

                            font->SetAlpha(fontAlpha);
                            font->ccSprite::SetPos(365.0f + 61.0f * c, 58.0f + 21.4f * l);
                            str[0] = c * 13 + 'A' + l;
                            str[1] = ' ';
                            str[2] = 0;
                            font->MakePacketStr((char*)str, 0);
                            font->MakeNum(0, 2, num1);
                        }
                    }
                }

                {
                    int sn;
                    int alpha;
                    int sc;
                    int n;

                    sn = select;
                    alpha = fontAlpha - (fontAlpha >> 3);
                    if (selectCnt) {
                        sc = selectCnt;
                        if (sc < 0) {
                            sc = -sc;
                        }

                        if (sc < 5) {
                            alpha = alpha * (5 - sc) / 5;
                        }
                        else {
                            alpha = alpha * (sc - 5) / 5;
                            sn = selectOld;
                        }
                    }

                    hackMask->SetColor(7);
                    hackMask->SetAlpha(alpha);
                    n = info->protect[sn * 2 + 1];
                    if (n > 0) {
                        n -= setNum[sn];
                        hackMask->SetPos(180.0f, 272.0f);
                        hackMask->MakePacket(n / 10 + 26, 1);
                        hackMask->MakePacket(n % 10 + 26, 1);
                        hackMask->SetPos(116.0f, 272.0f);
                        hackMask->MakePacket(info->protect[sn * 2], 1);
                    }
                }

                hackMask->SendPacket();
            }
        }

        // Returns the pressed button; confirm needs every count to match
        // Test hook (TestCommand::FillGateHack): fill each core slot to what the area needs, as the player
        // does with the D-pad, when the player holds enough of every core
        static void FillGateHack(ccHackMenu * hm)
        {
            const EVENTAREA_INFO* info = worldman->GetEventAreaInfo();
            for (int i = 0; i < std::ssize(hm->setNum); i++) {
                if (saveData->GetItemNum(0, 15, info->protect[i * 2]) < info->protect[i * 2 + 1]) {
                    return;
                }
            }
            for (int i = 0; i < std::ssize(hm->setNum); i++) {
                hm->setNum[i] = info->protect[i * 2 + 1];
            }
        }

        int ccHackMenu::Select()
        {
            int ret;
            EVENTAREA_INFO* info;
            int num0;

            ret = 0;
            if (!eventMng->CheckOperate(15, 0)) {
                return 0;
            }

            info = worldman->GetEventAreaInfo();
            if (selectCnt == 0) {
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (info->protect[1] == setNum[0] && info->protect[3] == setNum[1] && info->protect[5] == setNum[2] && info->protect[7] == setNum[3]) {
                        ret = saveData->assignPADok;
                        ccSeOn(222);
                    }
                    else {
                        ccSeOn(220);
                    }
                }
                else if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    ret = saveData->assignPADcancel;
                }
                else if (ccSys->pad[0].repeat & 0x8000) {
                    ccSeOn(221);
                    selectOld = select;
                    select++;
                    if (select > 3) {
                        select = 0;
                    }

                    selectCnt = -10;
                }
                else if (ccSys->pad[0].repeat & 0x2000) {
                    ccSeOn(221);
                    selectOld = select;
                    select--;
                    if (select < 0) {
                        select = 3;
                    }

                    selectCnt = 10;
                }
                else if (ccSys->pad[0].repeat & 0x1000) {
                    num0 = saveData->GetItemNum(0, 15, info->protect[select * 2]);
                    num0 -= setNum[select];
                    if (num0 > 0) {
                        setNum[select]++;
                        if (setNum[select] > info->protect[select * 2 + 1]) {
                            setNum[select] = info->protect[select * 2 + 1];
                            ccSeOn(220);
                        }
                        else {
                            ccSeOn(219);
                        }
                    }
                }
                else if (ccSys->pad[0].repeat & 0x4000) {
                    setNum[select]--;
                    if (setNum[select] < 0) {
                        setNum[select] = 0;
                        ccSeOn(220);
                    }
                    else {
                        ccSeOn(219);
                    }
                }
            }
            else if (PC_IsFixedTick()) {
                if (selectCnt > 0) {
                    selectCnt--;
                }
                else {
                    selectCnt++;
                }
            }

            return ret;
        }

        // GtHackMenu: a cleared gate uses the virus cores and breaks the protect
        static inline void SetSetupMode(ccGame * g, int mode)
        {
            g->setupMode = mode;
        }

        void ccMenuCtrl::GtHackMenu()
        {
            int i;
            EVENTAREA_INFO* info;

            switch (proccess) {
            case 0:
#ifdef IMOQ_DEBUG_BUILD
                if (IMOQ_DEBUG_ON()) {
                    ccDebugRefill(saveData);
                }
#endif
                menuStatus = 3;
                exceptionDisp = 0;
                waitCount = 30;
                temp[4] = 0;
                proccess = proccess + 1;
                ccSndGateHack(0);
                break;
            case 1:
                waitCount += PC_FixedTicks();
                if (waitCount < 25) {
                    DispInfo2(ccKanjiStrSeparate(gtHackInfo, 0), ccKanjiStrSeparate(gtHackInfo, 1));
                }
                else if (waitCount > 30) {
                    waitCount = 0;
                    menuFade->EntryFlash2(2, 8, 0x1C4040FF, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    ccSeOn(20);
                    temp[4]++;
                }

                if (temp[4] > 3) {
                    bgStatus = 3;
                    proccess++;
                }
                break;
            case 2: {
                info = worldman->GetEventAreaInfo();
                tscb = ccStartThread(ccThGtHackMenu, 0x22, 0x800);
                SetThreadParam(tscb, 0, 1);
                fade = -1;
                waitCount = 0;
                for (;;) {
                    int tick = PC_IsFixedTick();

                    if (tick && waitCount > 25 && waitCount < 60 && waitCount % 6 == 0) {
                        int r = rand() % 4 + 3;

                        menuNoiz->SetNoiz(r, r, r);
                    }

                    if (tick && waitCount == 45) {
                        fade = menuFade->EntryFade(20, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    }

                    if (fade >= 0 && !menuFade->CheckFade(fade)) {
                        break;
                    }

                    if (tick) {
                        // After the end test, as retail.
                        waitCount++;
                    }

                    Disp();
                    ccBreathThread(1);
                }

                int bgcol;
                ccStream* ccs;
                ccHackMenu* hm;
                int d;

                ccChat->CloseChat();
                menuNoiz->SetNoiz(0, 0, 0);
                StillOff();
                bgcol = ccSys->bgColor;
                ccSys->SetClearColor(0);
                ccBreathThread(2);
                menuFade->DeleteFade(fade);
                for (;;) {
                    if (!tscb->param[0]) {
                        ccDeleteThread(tscb);
                        break;
                    }

                    ccBreathThread(1);
                }

                menuFade->EntryFlash(10, 0x50E0C000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                ccs = ccStream::GetCCSAdrs("xdhhack");
                hm = new ccHackMenu(ccs);

                for (i = 0; i < 55; i += PC_IsFixedTick()) {
                    hm->Draw();
                    Disp();
                    ccBreathThread(1);
                }

                menuFade->EntryFlash(10, 0x50E0C000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                hm->crystal = 1;

                for (i = 0; i < 60; i += PC_IsFixedTick()) {
                    hm->Draw();
                    Disp();
                    ccBreathThread(1);
                }

                menuFade->EntryFlash(10, 0x50E0C000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                hm->frame = 1;
                hm->fontStatus = 1;
                menuStatus = 1;
                exceptionDisp = 1;
                for (;;) {
                    if (ccTestTakeGateHackFill()) {
                        FillGateHack(hm);
                    }
                    d = hm->Select();
                    if (d) {
                        break;
                    }

                    hm->Draw();
                    Disp();
                    ccBreathThread(1);
                }

                if (d != saveData->assignPADcancel) {
                    hm->complete = 1;
                    for (i = 0; i < 90; i += PC_IsFixedTick()) {
                        hm->Draw();
                        Disp();
                        ccBreathThread(1);
                    }
                }

                fade = menuFade->EntryFade(20, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
                menuStatus = 3;
                hm->frame = 1;
                hm->frameAnm->SetAnm(hm->ccs, (char*)anmXdhfram1, 0);
                hm->frameAnm->SetFogSw(0);
                hm->fontStatus = 3;
                for (;;) {
                    if (!menuFade->CheckFade(fade)) {
                        break;
                    }

                    hm->Draw();
                    Disp();
                    ccBreathThread(1);
                }

                ccBreathThread(2);
                menuFade->DeleteFade(fade);
                delete hm;
                ccBreathThread(2);
                ccFileListDeleteOne(&flGtHackMenu);
                if (d == saveData->assignPADcancel) {
                    ccSndGateHack(1);
                    ccSys->SetClearColor(bgcol & 0xFFFFFF);
                    fade = menuFade->EntryFade(20, 0x80000000, 0, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    ccWakeAllThread();
                    waitCount = 0;
                    for (;;) {
                        int tick = PC_IsFixedTick();
                        if (tick && waitCount % 6 == 0) {
                            int r = rand() % 4 + 3;

                            menuNoiz->SetNoiz(r, r, r);
                        }

                        if (waitCount >= 40) {
                            break;
                        }
                        if (tick) {
                            // After the end test, as retail.
                            waitCount++;
                        }
                        Disp();
                        ccBreathThread(1);
                    }

                    menuNoiz->SetNoiz(0, 0, 0);
                    menuFade->DeleteFade(fade);
                    ccSndGateHack(2);
                    Disp();
                    ccBreathThread(1);
                    Disp();
                    ccBreathThread(1);
                    menuNext = -1;
                    menuStatus = 3;
                    bgStatus = 3;
                    if (still == 1) {
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                    }
                    else {
                        Disp();
                        ccBreathThread(1);
                    }
                    firstTime = 0;
                    return;
                }
            }

                if (info->protect[1]) {
                    saveData->DelItem(0, 15, info->protect[0], info->protect[1]);
                }

                if (info->protect[3]) {
                    saveData->DelItem(0, 15, info->protect[2], info->protect[3]);
                }

                if (info->protect[5]) {
                    saveData->DelItem(0, 15, info->protect[4], info->protect[5]);
                }

                if (info->protect[7]) {
                    saveData->DelItem(0, 15, info->protect[6], info->protect[7]);
                }

                BreakProtect(saveData, info->code);
                ccSpcManager.DeleteNoPartyMember();
                SetSetupMode(game, 1);
                ccSetGtHack();
                ccSndGateHack(2);
                AddAreaCount(saveData);
                PC_PartyGateOut(temp[0], temp[1], temp[2]); // port/game/net_presence.cpp: a party follows
                worldman->SetGenerateCode(temp[0], temp[1], temp[2]);
                break;
            }
        }

        static void ccThGtHackMenu(ccTscb * tscb)
        {
            tscb->mask |= 2;
            tscb->name = "GATE HACK";

            ccLoadFLAddOne(&flGtHackMenu);
            tscb->param[0] = 0;
            for (;;) {
                tscb->Breath(1);
            }
        }

        // Button legend only
        void ccMenuCtrl::GtHackMenuDisp()
        {
            menuKanji->kt = 0;
            menuKanji->Extract(gtHackStr);
            menuKanji->SetClm(12, 0, 0, 1);

            menuKanji->SetColor(7);
            menuKanji->SetAlpha(alpha);

            menuKanji->SetPos(68.0f, 402.0f);
            menuKanji->MakePacket(0, 1);
            menuKanji->SetPos(180.0f, 402.0f);
            menuKanji->MakePacket(1, 1);
            menuKanji->SetPos(314.0f, 402.0f);
            menuKanji->MakePacket(2, 1);
            menuKanji->SetPos(418.0f, 402.0f);
            menuKanji->MakePacket(3, 1);

            menuWindow->SetType(2);

            menuWindow->SetColor(18);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetPos(32.0f, 404.0f);
            menuWindow->MakePacket(20, 1);
            menuWindow->SetPos(50.0f, 404.0f);
            menuWindow->MakePacket(22, 1);

            menuWindow->SetPos(153.0f, 395.0f);
            menuWindow->MakePacket(21, 1);
            menuWindow->SetPos(153.0f, 413.0f);
            menuWindow->MakePacket(23, 1);

            menuWindow->SetColor(7);
            menuWindow->SetAlpha(alpha);

            menuWindow->SetPos(144.0f, 404.0f);
            menuWindow->MakePacket(20, 1);
            menuWindow->SetPos(162.0f, 404.0f);
            menuWindow->MakePacket(22, 1);

            menuWindow->SetPos(41.0f, 395.0f);
            menuWindow->MakePacket(21, 1);
            menuWindow->SetPos(41.0f, 413.0f);
            menuWindow->MakePacket(23, 1);

            menuWindow->SetPos(296.0f, 402.0f);
            menuWindow->MakePacket(19, 1);

            menuWindow->SetPos(400.0f, 402.0f);
            menuWindow->MakePacket(16, 1);
        }

        // Tutorial: only the seventh entry is accepted
        void ccMenuCtrl::PersonalMenuT()
        {
            ccMenuList* ml;
            ccEvMsgData* em;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[2];
            }
            else {
                em = evMsgTblM1[2];
            }

            switch (proccess) {
            case 0:
                ExtractListNames(this);
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                menuStatus = 0;
                OpenEvMsg(EvMsgAt(em, 12), em[12].name, 2, 12);
                proccess++;
                break;
            case 1:
                if (ccSys->pad[0].push & saveData->assignPADpersonal) {
                    ccSeOn(16);
                    bgStatus = 1;
                    menuStatus = 1;
                    if (!still) {
                        ccSleepAllThread();
                        StillOn();
                    }

                    reverseHead = 191;
                    ccEvVoiceStop();
                    ChangeEvMsg(EvMsgAt(em, 13), em[13].name, 2, 13);
                    proccess++;
                }
                break;
            case 2:
                Select(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 6) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        ccMsg->Close();
                        ChangeMenu();
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            }
        }

        // Tutorial: only the first entry is accepted
        void ccMenuCtrl::PartyMenuT()
        {
            ccMenuList* ml;
            ccEvMsgData* em;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[2];
            }
            else {
                em = evMsgTblM1[2];
            }

            switch (proccess) {
            case 0:
                ExtractListNames(this);
                reverseHead = 6;
                OpenEvMsg(EvMsgAt(em, 14), em[14].name, 2, 14);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 2:
                Select(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        ccMsg->Close();
                        ChangeMenu();
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            }
        }

        // Tutorial: invites the first companion
        void ccMenuCtrl::PartyInMenuT()
        {
            ccMenuList* ml;
            ccEvMsgData* em;
            char str[145];
            ml = &menuList[menu];

            if (saveData->parodyFlag) {
                em = evMsgTblM1p[2];
            }
            else {
                em = evMsgTblM1[2];
            }

            switch (proccess) {
            case 0:
                ml->x = 9;
                ml->my = 1;
                ml->y = ml->my;
                ml->dy = 0;
                ml->index = 0;
                ml->select = ml->index;
                ml->disp = 7;
                menuStatus = 1;
                exceptionDisp = 1;
                waitCount = 0;
                faceNum = 2;

                OpenEvMsg(EvMsgAt(em, 15), em[15].name, 2, 15);

                proccess++;
                break;
            case 1:
                if (ccMsg->Check()) {
                    if (waitCount++ > 1) {
                        em = &em[waitCount + 15];
                        ChangeEvMsg(em, em->name, 2, waitCount + 15);
                        proccess++;
                    }
                    else {
                        em = &em[waitCount + 15];
                        ChangeEvMsg(em, em->name, 2, waitCount + 15);
                    }
                }
                break;
            case 2:

                SelectScr(0, 0, 0);

                if (ccSys->pad[0].push & saveData->assignPADok) {
                    ccEvVoiceStop();
                    ccMsg->Close();
                    ccSeOn(18);
                    menuStatus = 3;
                    panelStatus = 3;
                    ml->index = ml->select;
                    proccess++;
                }
                break;
            case 3:
                if (!menuStatus) {
                    exceptionDisp = 0;
                    proccess++;
                }
                break;
            case 4:
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 0;
                reverseHead = 2;
                SetKanji(menuKanji, dialogDefault);

                imoq::CopyText(str, ccKanjiStrSeparate(partyInMenuInfo[0], 0));
                imoq::AppendText(str, saveData->GetSpcParam(faceNum)->base.name);
                imoq::AppendText(str, ccKanjiStrSeparate(partyInMenuInfo[0], 1));

                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 5:
                Select(0, 0, 0);

                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 1) {
                        ccSeOn(20);
                    }
                    else {
                        ccMsg->Close();
                        ccSeOn(18);
                        menuStatus = 3;
                        proccess = 10;
                    }
                }
                break;
            case 10:

                if (!menuStatus) {
                    ml->x = 9;
                    OpenInfo2(ccKanjiStrSeparate(partyInMenuInfo[1], 0), ccKanjiStrSeparate(partyInMenuInfo[1], 1));
                    waitCount = 0;

                    tscb = ccStartThread(ccThPartyAdd, 0x22, 0x1000);
                    if (tscb) {
                        tscb->SetParam(0, 1);
                        tscb->SetParam(1, faceNum);
                    }
                    proccess++;
                }
                break;
            case 11:
                if (tscb) {
                    if (!tscb->param[0]) {
                        ccDeleteThread(tscb);
                        SetMenuFace(faceNum);
                        proccess++;
                    }
                    if (waitCount < 30 && PC_IsFixedTick()) {
                        waitCount++;
                    }
                }
                else {
                    ccMsg->Close();
                    CloseMenu();
                }
                break;
            case 12:
                if (!PC_IsFixedTick()) {
                    break;
                }
                if (waitCount == 30) {
                    ccMsg->Close();
                }
                else if (waitCount > 40) {
                    OpenEvMsg(EvMsgAt(em, 19), em[19].name, 2, 19);
                    proccess++;
                }
                waitCount++;
                break;
            case 13:
                if (ccMsg->Check()) {
                    bgStatus = 3;
                    if (still == 1) {
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                    }
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 14:
                if (PC_MenuWait(waitCount) > 6) {
                    waitCount = 0;
                    panelStatus = 1;
                    proccess++;
                }
                break;
            case 15:
                if (PC_MenuWait(waitCount) > 60) {
                    waitCount = 0;
                    panelStatus = 3;
                    proccess++;
                }
                break;
            case 16:
                if (PC_MenuWait(waitCount) > 6) {
                    CloseMenu();
                }
                break;
            }
        }

        void ccMenuCtrl::GateMenuT()
        {
            ccMenuList* ml;
            ccEvMsgData* em;
            ccChar* cmnd;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[2];
            }
            else {
                em = evMsgTblM1[2];
            }

            switch (proccess) {
            case 0:
                cmnd = ccCheckTargetTypeId(0x2000, 16);
                if (cmnd == 0) {
                    CloseMenu();
                    break;
                }

                cmndTargetFix = 1;
                ccChangeCmndTarget(cmnd);
                menuStatus = 0;
                OpenEvMsg(EvMsgAt(em, 30), em[30].name, 2, 30);
                proccess++;
                break;
            case 1:
                if (ccMsg->Check()) {
                    ChangeEvMsg(EvMsgAt(em, 31), em[31].name, 2, 31);
                    proccess++;
                }
                break;
            case 2:
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    ccEvVoiceStop();
                    ccSeOn(16);
                    cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                    menuFade->EntryFlash(8, 0x3040C0C0, 0.0f, 0.0f, SCREEN_W, 448.0f);
                    menuStatus = 1;
                    ExtractListNames(this);
                    reverseHead |= 29;
                    targetForbid = 0;
                    ChangeEvMsg(EvMsgAt(em, 32), em[32].name, 2, 32);
                    proccess++;
                }
                break;
            case 3:
                if (ccMsg->Check()) {
                    ChangeEvMsg(EvMsgAt(em, 33), em[33].name, 2, 33);
                    proccess++;
                }
                break;
            case 4:
                Select(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 1) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        ccChangeCmndTarget(0);
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }

                        ccMsg->Close();
                        ChangeMenu();
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            }
        }

        // Tutorial: only the first word of each list is accepted
        void ccMenuCtrl::GtNewMenuT()
        {
            ccMenuList* ml;
            ccEvMsgData* em;
            int i;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[2];
            }
            else {
                em = evMsgTblM1[2];
            }

            switch (proccess) {
            case 0:
                ml->disp = 4;
                exceptionDisp = 0;
                menuStatus = 0;
                bgStatus = 1;
                temp[0] = 0;
                temp[1] = 0;
                temp[2] = 0;
                temp[3] = 0;
                temp[4] = 0;
                temp[5] = 0;
                menuStatus = 1;
                exceptionDisp = 1;
                ml->select = 0;
                ml->index = 0;
                ml->y = 8;
                ml->dy = temp[3];
                ml->my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i) && worldman->GetWordParamPart(i) == 0 && worldman->GetWordParamPtr(i)) {
                        ml->my++;
                    }
                }

                reverseHead = 0xFE;
                waitCount = 0;
                OpenInfo3(ccKanjiStrSeparate(em[35].str, 0), ccKanjiStrSeparate(em[35].str, 1), ccKanjiStrSeparate(em[35].str, 2), -1, -1);
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 35);
                proccess++;
                break;
            case 1:
                if (ccMsg->Check()) {
                    if (waitCount++ > 3) {
                        proccess++;
                    }
                    else {
                        em += waitCount + 35;
                        ChangeInfo3(ccKanjiStrSeparate(em->str, 0), ccKanjiStrSeparate(em->str, 1), ccKanjiStrSeparate(em->str, 2));
                        ccMsg->SetDispPos(39.0f, 444.0f);
                        ccEvVoiceRequest(2, waitCount + 35);
                    }
                }
                break;
            case 2:
                ChangeInfo3(ccKanjiStrSeparate(em[40].str, 0), ccKanjiStrSeparate(em[40].str, 1), ccKanjiStrSeparate(em[40].str, 2));
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 40);
                ml->my = 0;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 3:
                SelectScr(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        int my;

                        ccEvVoiceStop();
                        ccSeOn(18);
                        my = 0;
                        for (i = 0; i < ccKeywordIdLimit(); i++) {
                            if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                                if (my == ml->select) {
                                    temp[ml->index] = i;
                                    temp[ml->index + 3] = ml->dy;
                                    break;
                                }

                                my++;
                            }
                        }

                        proccess++;
                    }
                    else {
                        ccSeOn(20);
                    }
                }

                if (ml->dy == 0) {
                    reverseHead = 0xFE;
                }
                else {
                    reverseHead = 0xFF;
                }
                break;
            case 4:
                ChangeInfo3(ccKanjiStrSeparate(em[41].str, 0), ccKanjiStrSeparate(em[41].str, 1), ccKanjiStrSeparate(em[41].str, 2));
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 41);
                exceptionDisp = 2;
                ml->index = 1;
                ml->y = 8;
                ml->dy = temp[4];
                ml->my = 0;
                ml->select = 0;
                reverseHead = 0xFE;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 5:
                SelectScr(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        int my;

                        ccEvVoiceStop();
                        ccSeOn(18);
                        my = 0;
                        for (i = 0; i < ccKeywordIdLimit(); i++) {
                            if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                                if (my == ml->select) {
                                    temp[ml->index] = i;
                                    temp[ml->index + 3] = ml->dy;
                                    break;
                                }

                                my++;
                            }
                        }

                        proccess++;
                    }
                    else {
                        ccSeOn(20);
                    }
                }

                if (ml->dy == 0) {
                    reverseHead = 0xFE;
                }
                else {
                    reverseHead = 0xFF;
                }
                break;
            case 6:
                ChangeInfo3(ccKanjiStrSeparate(em[42].str, 0), ccKanjiStrSeparate(em[42].str, 1), ccKanjiStrSeparate(em[42].str, 2));
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 42);
                exceptionDisp = 3;
                ml->index = 2;
                ml->y = 8;
                ml->dy = temp[5];
                ml->my = 0;
                ml->select = 0;
                reverseHead = 0xFE;
                for (i = 0; i < ccKeywordIdLimit(); i++) {
                    if (CheckWord(saveData, i)) {
                        if (ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                            if (temp[ml->index] == i) {
                                ml->select = ml->my;
                            }

                            ml->my++;
                        }
                    }
                }

                proccess++;
                break;
            case 7:
                SelectScr(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        int my;

                        ccEvVoiceStop();
                        ccSeOn(18);
                        my = 0;
                        for (i = 0; i < ccKeywordIdLimit(); i++) {
                            if (CheckWord(saveData, i) && ml->index == worldman->GetWordParamPart(i) && worldman->GetWordParamPtr(i)) {
                                if (my == ml->select) {
                                    temp[ml->index] = i;
                                    temp[ml->index + 3] = ml->dy;
                                    break;
                                }

                                my++;
                            }
                        }

                        proccess++;
                    }
                    else {
                        ccSeOn(20);
                    }
                }

                if (ml->dy == 0) {
                    reverseHead = 0xFE;
                }
                else {
                    reverseHead = 0xFF;
                }
                break;
            case 8:
                exceptionDisp = 4;
                ml->y = 2;
                ml->select = 0;
                reverseHead = 2;
                worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                waitCount = 0;
                ChangeInfo3(ccKanjiStrSeparate(em[43].str, 0), ccKanjiStrSeparate(em[43].str, 1), ccKanjiStrSeparate(em[43].str, 2));
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 43);
                proccess++;
                break;
            case 9:
                if (ccMsg->Check()) {
                    if (waitCount++ > 11) {
                        proccess++;
                    }
                    else {
                        em += waitCount + 43;
                        ChangeInfo3(ccKanjiStrSeparate(em->str, 0), ccKanjiStrSeparate(em->str, 1), ccKanjiStrSeparate(em->str, 2));
                        ccMsg->SetDispPos(39.0f, 444.0f);
                        ccEvVoiceRequest(2, waitCount + 43);
                    }
                }
                break;
            case 10:
                ChangeInfo3(ccKanjiStrSeparate(em[56].str, 0), ccKanjiStrSeparate(em[56].str, 1), ccKanjiStrSeparate(em[56].str, 2));
                ccMsg->SetDispPos(39.0f, 444.0f);
                ccEvVoiceRequest(2, 56);
                waitCount = 0;
                proccess++;
                break;
            case 11:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 12:
                Select(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        proccess++;
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            case 13:
                ccMsg->Close();
                worldman->SimGenerateCode(temp[0], temp[1], temp[2]);
                waitCount = 0;
                menuStatus = 3;
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                proccess++;
                break;
            case 14:
                if (!PC_IsFixedTick()) {
                    break;
                }
                waitCount++;
                for (i = 0; i < 3; i++) {
                    if (waitCount == i * 30 + 5) {
                        ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];

                        if (spc) {
                            spc->TransferOut();
                        }
                    }
                }

                if (waitCount++ > 210) {
                    CloseMenu();
                    panelStatus = 3;
                }
                break;
            }
        }

        // Tutorial skill lesson: only the first entry is accepted
        void ccMenuCtrl::PersonalMenuTS()
        {
            ccMenuList* ml;
            ccEvMsgData* em;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[3];
            }
            else {
                em = evMsgTblM1[3];
            }

            switch (proccess) {
            case 0:
                ExtractListNames(this);
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                menuStatus = 0;
                reverseHead = 254;
                OpenEvMsg(EvMsgAt(em, 34), em[34].name, 3, 34);
                proccess++;
                break;
            case 1:
                if (ccSys->pad[0].push & saveData->assignPADpersonal) {
                    ccSeOn(16);
                    bgStatus = 1;
                    menuStatus = 1;
                    if (!still) {
                        ccSleepAllThread();
                        StillOn();
                    }

                    proccess++;
                }
                break;
            case 2:
                Select(0, 0, 0);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->select == 0) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        ccMsg->Close();
                        ChangeMenu();
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            }
        }

        // Tutorial: only the third page's first skill is accepted
        void ccMenuCtrl::SkillMenuT()
        {
            ccMenuList* ml;
            short sl[20];
            ccEvMsgData* em;
            int x;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[3];
            }
            else {
                em = evMsgTblM1[3];
            }

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                ccChangeCmndTarget(0);
                exceptionDisp = 1;
                ml->pageNum = 5;
                ml->select = 0;
                ml->page = 0;
                bgStatus = 1;
                OpenEvMsg(EvMsgAt(em, 35), em[35].name, 3, 35);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 2:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                SetSkillList(0, ml->page, sl, 1);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->page == 2 && ml->select == 0) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        ccMsg->Close();
                        ChangeMenu(kMenuTargetT);
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            }
        }

        void ccMenuCtrl::TargetMenuT()
        {
            ccChar* cmndList[std::size(ccPartyManager.memberChar)];
            ccMenuList* ml;
            char str[177];
            ccChar* cmnd;
            ccEvMsgData* em;
            int i;

            ml = &menuList[menu];
            // Unused
            str[0] = 0;
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[3];
            }
            else {
                em = evMsgTblM1[3];
            }

            ml->y = 0;
            for (i = 0; i < 3; i++) {
                cmnd = ccPartyManager.GetMemberChar(i);
                if (cmnd) {
                    ccKanjiStrcat(str, CharName(cmnd), 16);
                    cmndList[ml->y] = cmnd;
                    ml->y++;
                }
            }

            menuKanji->Extract(str);
            switch (proccess) {
            case 0:
                bgStatus = 3;
                ml->disp = 6;
                ml->select = 0;
                cmndTargetFix = 1;
                ccChangeCmndTarget(cmndList[ml->select]);
                targetForbid = 0;
                OpenEvMsg(EvMsgAt(em, 36), em[36].name, 3, 36);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess++;
                }
                break;
            case 2:
                Select(0, 0, 0);
                cmndTargetFix = 1;
                ccChangeCmndTarget(cmndList[ml->select]);
                if (ccSys->pad[0].push & saveData->assignPADok) {
                    ccEvVoiceStop();
                    ccMsg->Close();
                    proccess++;
                }
                break;
            case 3:
                ccSkillRequest(plw.pw, cmndTarget, 150);
                CloseMenu();
                panelStatus = 3;
                break;
            }
        }

        // Tutorial: order "First Aid!" from the party commands
        void ccMenuCtrl::ChatMenuT()
        {
            ccMenuList* ml;
            int i;
            ccEvMsgData* em;
            ccChar* cmnd;
            int x;

            ml = &menuList[menu];
            if (saveData->parodyFlag) {
                em = evMsgTblM1p[3];
            }
            else {
                em = evMsgTblM1[3];
            }

            switch (proccess) {
            case 0:
                OpenEvMsg(EvMsgAt(em, 45), em[45].name, 3, 45);
                proccess++;
                break;
            case 1:
                if (ccSys->pad[0].push & saveData->assignPADchat) {
                    ccEvVoiceStop();
                    ccSeOn(16);
                    if (!still) {
                        ccSleepAllThread();
                        StillOn();
                    }

                    cmndTargetFix = 1;
                    targetForbid = 0;
                    ccChangeCmndTarget(0);
                    bgStatus = 1;
                    menuStatus = 1;
                    ml->disp = 9;
                    ml->select = 0;
                    ml->page = 0;
                    ml->pageNum = 3;
                    ml->x = 12;
                    ml->y = 7;
                    ml->my = 7;
                    exceptionDisp = 2;
                    reverseHead = 0xFFD;
                    ChangeEvMsg(EvMsgAt(em, 46), em[46].name, 3, 46);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_MenuWait(waitCount) > 10) {
                    proccess = 20;
                }
                break;
            case 20:
                x = ml->page;
                SelectScr(3, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                switch (ml->page) {
                case 0:
                    reverseHead = 0xFFD;
                    ml->my = 7;
                    break;
                case 1:
                    reverseHead = 0xFFF;
                    ml->my = 4;
                    if (ml->select >= ml->my) {
                        ml->select = ml->my - 1;
                    }
                    break;
                case 2:
                    reverseHead = 0xFFF;
                    if (ccPartyManager.num < 3) {
                        ml->my = 1;
                    }
                    else {
                        ml->my = 2;
                    }

                    if (ml->select >= ml->my) {
                        ml->select = ml->my - 1;
                    }
                    break;
                }

                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (ml->page == 0 && ml->select == 1) {
                        ccEvVoiceStop();
                        ccSeOn(18);
                        cmnd = ccPartyManager.GetMemberChar(1);
                        ((ccSpcChar*)cmnd)->ai->manualSW = 0;
                        ccChat->OpenChat(plw.pw, ccKanjiStrSeparate(chatMenuStr, ml->select));
                        ccChangeCmndTarget(0);
                        ccMsg->Close();
                        menuStatus = 3;
                        bgStatus = 3;
                        panelStatus = 3;
                        if (still == 1) {
                            ccWakeAllThread();
                            Disp();
                            ccBreathThread(1);
                            StillOff();
                        }

                        for (i = 0; i < 4; i += PC_IsFixedTick()) {
                            Disp();
                            ccBreathThread(1);
                        }

                        ((ccSpcChar*)cmnd)->RequestChatCmd(5, plw.pw, 155);
                        waitCount = 0;
                        proccess++;
                    }
                    else {
                        ccSeOn(20);
                    }
                }
                break;
            case 21:
                if (PC_MenuWait(waitCount) > 10) {
                    cmnd = ccPartyManager.GetMemberChar(1);
                    ((ccSpcChar*)cmnd)->ManualModeAI(1);
                    ((ccSpcChar*)cmnd)->ai->SetRemoteCmd(0);
                    CloseMenu();
                    panelStatus = 3;
                }
                break;
            }
        }

        // Tutorial treasure box
        void ccMenuCtrl::ItemBoxMenuT()
        {
            ccEvMsgData* em;
            ccEntryParam* ent;

            switch (proccess) {
            case 0:
                if (saveData->parodyFlag) {
                    em = evMsgTblM1p[4];
                }
                else {
                    em = evMsgTblM1[4];
                }

                if (menu == kMenuItemBoxT) {
                    OpenEvMsg(EvMsgAt(em, 16), em[16].name, 4, 16);
                }
                else {
                    OpenEvMsg(EvMsgAt(em, 20), em[20].name, 4, 20);
                }

                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 8 && (ccSys->pad[0].push & saveData->assignPADaction)) {
                    ccSeOn(16);
                    ccEvVoiceStop();
                    ccMsg->Close();
                    cmndTargetFix = 1;
                    itemNum = -1;
                    trapNum = -1;
                    if (cmndTarget) {
                        cmndTarget->EntryAffect(plw.pw, 11, 0, 0, 0);
                        ent = &((ccEntryObj*)cmndTarget)->entParam;
                        itemNum = ent->param[1];
                    }

                    ccChangeCmndTarget(0);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_MenuWait(waitCount) > 20) {
                    if (!still) {
                        bgStatus = 1;
                        mode = 0;
                        ccSleepAllThread();
                        StillOn();
                    }

                    proccess++;
                }
                break;
            case 3:
                itemNum = AreaItem(itemNum, 0);
                AddItemBoxCount(saveData);
                ChangeMenu(kMenuGetItem);
                break;
            }
        }

        void ccMenuCtrl::TransFieldMenu()
        {
            switch (proccess) {
            case 0:
                menuStatus = 3;
                bgStatus = 3;

                if (still == 1) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                }
                waitCount = 0;
                proccess++;
                break;
            case 1:
                if (PC_MenuWait(waitCount) > 120) {
                    waitCount = 120;
                    if (!checkPartyAnnihilation() && !compulsionGameOver) {
                        CloseMenu();
                        PC_NetOcarinaUsed(); // online: a member's takes the whole party (port/game/net_presence.cpp)
                        worldman->GoField();
                    }
                }
                break;
            }
        }

        void ccOpenGameOverMenu()
        {
            game->ChangeRequest(1, 7);
        }

        void ccMenuCtrl::AreaInfoMenu()
        {
            switch (proccess) {
            case 0:
                exceptionDisp = 4;
                temp[0] = worldman->A;
                temp[1] = worldman->B;
                temp[2] = worldman->C;
                proccess++;
                break;
            case 1:
                if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    ccSeOn(19);
                    BackMenu();
                }
                break;
            }
        }

        static ccItemList gusoRaceFirstPrize[4][5] = {
            { { 0, 13, 1 }, { 30, 12, 1 }, { 31, 12, 1 }, { 59, 11, 1 }, { 56, 11, 1 } },
            { { 0, 13, 1 }, { 30, 12, 1 }, { 31, 12, 1 }, { 20, 10, 1 }, { 2, 13, 1 } },
            { { 0, 13, 1 }, { 30, 12, 1 }, { 31, 12, 1 }, { 59, 11, 1 }, { 54, 11, 1 } },
            { { 0, 13, 1 }, { 30, 12, 1 }, { 31, 12, 1 }, { 20, 10, 1 }, { 55, 11, 1 } },
        };
        static ccItemList gusoRaceRepeatPrize[4][5] = {
            { { 0, 13, 1 }, { 4, 14, 1 }, { 3, 14, 1 }, { 2, 14, 1 }, { 56, 11, 1 } },
            { { 0, 13, 1 }, { 66, 11, 1 }, { 61, 11, 1 }, { 57, 11, 1 }, { 2, 13, 1 } },
            { { 0, 13, 1 }, { 68, 11, 1 }, { 63, 11, 1 }, { 58, 11, 1 }, { 54, 11, 1 } },
            { { 0, 13, 1 }, { 70, 11, 1 }, { 65, 11, 1 }, { 59, 11, 1 }, { 55, 11, 1 } },
        };
        static short gusoRaceWallTbl[5] = { 55, 51, 52, 53, 54 };

        void ccMenuCtrl::GusoRaceMenu()
        {
            ccMenuList* ml;
            int i;
            int pad;
            ccMsgData m;

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ml->disp = 4;
                menuStatus = 0;
                OpenTalk(raceEntryMsg, CharBaseName(cmndTarget));
                proccess++;
                break;
            case 1:
                if (ccMsg->Check()) {
                    ccChangeCmndTarget(0);
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_MenuWait(waitCount) >= 6) {
                    ml->x = 6;
                    ml->y = 2;
                    ml->my = ml->y;
                    ml->disp = 11;
                    menuStatus = 1;
                    exceptionDisp = 0;
                    ml->select = 0;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    SetKanji(menuKanji, dialogDefault);
                    OpenInfo1(ccKanjiStrSeparate(raceMenuHelp[0], 0));
                    proccess++;
                }
                break;
            case 3:
                Select(0, 0, 0);
                pad = OkCancelPush();
                if ((pad == saveData->assignPADok && ml->select == 1) || pad == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    waitCount = 0;
                    proccess += 2;
                }
                else if (pad == saveData->assignPADok && ml->select == 0) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    int gold;
                    ccChar* pw;
                    pw = *(ccChar* volatile*)&plw.pw;
                    gold = pw->base->gold;
                    if (gold >= 100) {
                        gold -= 100;
                        if (gold > 9999999) {
                            gold = 9999999;
                        }
                        (*(ccCharBaseParam* volatile*)&pw->base)->gold = gold;
                        proccess++;
                        break;
                    }

                    waitCount = 1;
                    proccess += 2;
                }
                break;
            case 4:
                if (!menuStatus) {
                    ml->select = 0;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 10;
                }
                break;
            case 5:
                if (!menuStatus) {
                    ccChangeCmndTarget(cmndTargetPrev);
                    m.emode = 0;
                    m.str[0] = 0;
                    m.str[1] = ccKanjiStrSeparate(raceMenuHelp[waitCount + 1], 0);
                    m.str[2] = ccKanjiStrSeparate(raceMenuHelp[waitCount + 1], 1);
                    m.str[3] = ccKanjiStrSeparate(raceMenuHelp[waitCount + 1], 2);
                    OpenTalk(&m, CharBaseName(cmndTarget));
                    proccess++;
                }
                break;
            case 6:
                if (ccMsg->Check()) {
                    BackMenu();
                }
                break;
            case 10:
                ml->x = 24;
                ml->y = 3;
                ml->my = ml->y;
                if (ml->select < 0) {
                    ml->select = 0;
                }

                if (ml->select >= ml->y) {
                    ml->select = ml->y - 1;
                }

                menuStatus = 1;
                ml->disp = 4;
                exceptionDisp = 1;
                ccChangeCmndTarget(0);
                proccess++;
                break;
            case 11:
                Select(0, 0, 0);
                if (OkPush()) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                    break;
                }

                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(raceMenuHelp[3], 0);
                m.str[2] = 0;
                m.str[3] = 0;
                DispTalk(&m, CharBaseName(cmndTargetPrev));
                break;
            case 12:
                if (!menuStatus) {
                    ml->page = ml->select;
                    ml->select = 0;
                    ml->x = 6;
                    ml->y = 2;
                    ml->my = ml->y;
                    ml->disp = 11;
                    menuStatus = 1;
                    exceptionDisp = 0;
                    SetKanji(menuKanji, dialogDefault);
                    OpenInfo1(ccKanjiStrSeparate(raceMenuHelp[4], 0));
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 13:
                Select(0, 0, 0);
                pad = OkCancelPush();
                if ((pad == saveData->assignPADok && ml->select == 1) || pad == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                }
                else if (pad == saveData->assignPADok && ml->select == 0) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    cmndTargetPrev->EntryAffect(plw.pw, 0, 0, 0, 0);
                    proccess = 20;
                }
                break;
            case 14:
                if (!menuStatus) {
                    ml->select = ml->page;
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess = 10;
                }
                break;
            case 20:
                ccStartGusoRace(ccGetGusoRaceRival(game->server)[ml->page].npcNum - 145);
                proccess++;
                break;
            case 21:
                if (gusoRace) {
                    if (gusoRace->finishFlag == 2 || gusoRace->finishFlag == 3) {
                        proccess = 30;
                        break;
                    }

                    if (gusoRace->startFlag && CancelPush()) {
                        ccSleepAllThread();
                        StillOn();
                        bgStatus = 1;
                        ml->select = 0;
                        proccess++;
                    }
                }
                break;
            case 22:
                menuStatus = 1;
                ml->x = 8;
                ml->y = 2;
                ml->my = ml->y;
                SetKanji(menuKanji, dialogContinue);
                OpenInfo1(ccKanjiStrSeparate(raceMenuHelp[5], 0));
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 23:
                Select(0, 0, 0);
                pad = OkCancelPush();
                if ((pad == saveData->assignPADok && ml->select == 0) || pad == saveData->assignPADcancel) {
                    menuStatus = 3;
                    bgStatus = 3;
                    ccMsg->Close();
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    proccess++;
                }
                else if (pad == saveData->assignPADok && ml->select == 1) {
                    ml->page = ml->select;
                    ccMsg->Close();
                    menuStatus = 3;
                    proccess += 2;
                }
                break;
            case 24:
                if (!menuStatus) {
                    proccess = 21;
                }
                break;
            case 25:
                if (!menuStatus) {
                    menuStatus = 1;
                    ml->x = 6;
                    ml->y = 2;
                    ml->my = ml->y;
                    ml->select = 1;
                    SetKanji(menuKanji, dialogDefault);
                    OpenInfo1(ccKanjiStrSeparate(raceMenuHelp[6], 0));
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    proccess++;
                }
                break;
            case 26:
                Select(0, 0, 0);
                pad = OkCancelPush();
                if ((pad == saveData->assignPADok && ml->select == 1) || pad == saveData->assignPADcancel) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    proccess++;
                }
                else if (pad == saveData->assignPADok && ml->select == 0) {
                    ccMsg->Close();
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    bgStatus = 3;
                    ccMsg->Close();
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    gusoRace->startFlag = 0;
                    gusoRace->finishFlag = 1;
                    proccess += 2;
                }
                break;
            case 27:
                if (!menuStatus) {
                    ml->select = ml->page;
                    proccess = 22;
                }
                break;
            case 28:
                if (gusoRace->finishFlag == 2 || gusoRace->finishFlag == 3) {
                    proccess = 40;
                }
                break;
            case 30: {
                char str[48];
                char num[8];
                int t;
                int n;

                // Times count 30 per second
                str[0] = 0;
                t = gusoRace->time;
                n = t / 1800;
                dec2sjis(n, num, 2, 2);
                imoq::AppendText(str, num);
                imoq::AppendText(str, ccKanjiStrSeparate(raceMenuHelp[7], 1));
                t -= n * 1800;
                n = t / 30;
                dec2sjis(n, num, 2, 2);
                imoq::AppendText(str, num);
                imoq::AppendText(str, ccKanjiStrSeparate(raceMenuHelp[7], 2));
                t -= n * 30;
                dec2sjis(t * 100 / 30, num, 2, 2);
                imoq::AppendText(str, num);
                imoq::AppendText(str, ccKanjiStrSeparate(raceMenuHelp[7], 3));
                m.emode = 0;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(raceMenuHelp[7], 0);
                m.str[2] = str;
                m.str[3] = 0;
                OpenTalk(&m, CharBaseName(cmndTargetPrev));
                proccess++;
                break;
            }
            case 31:
                if (ccMsg->Check()) {
                    if (gusoRace->rank > 0 && gusoRace->rank < 4) {
                        menuStatus = 1;
                        ml->disp = 4;
                        exceptionDisp = 2;
                        proccess++;
                        break;
                    }

                    proccess = 40;
                }
                break;
            case 32:
                if (OkCancelPush()) {
                    menuStatus = 3;
                    proccess = 40;
                }
                break;
            case 40:
                i = gusoRace->rank;
                if (i == 1 && !RacePrizeCount(game->server, i)) {
                    i = 8;
                }

                ChangeEvMsg(raceResultMsgTbl[i], CharBaseName(cmndTargetPrev), -1, -1);
                proccess++;
                break;
            case 41:
                if (ccMsg->Check()) {
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 42:
                if (PC_MenuWait(waitCount) > 6) {
                    char rank = gusoRace->rank;

                    if (rank == 1 && !RacePrizeCount(game->server, rank)) {
                        proccess = 50;
                        break;
                    }

                    if (rank <= 0 || rank >= 4 || RacePrizeCount(game->server, rank) < 3) {
                        proccess += 2;
                        break;
                    }

                    ChangeEvMsg(raceResultMsgTbl[5], CharBaseName(cmndTargetPrev), -1, -1);
                    proccess++;
                }
                break;
            case 43:
                if (ccMsg->Check()) {
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 44:
                if (PC_MenuWait(waitCount) > 6) {
                    int rank = gusoRace->rank;
                    ccItemList* il;

                    gusoRace->overFlag = 1;
                    ccMenu->SetMenuForbid(1);
                    ccSleepAllThread();
                    StillOn();
                    bgStatus = 1;
                    if (rank <= 0 || rank >= 4 || RacePrizeCount(game->server, rank) < 3) {
                        il = &gusoRaceFirstPrize[game->server - 1][rank];
                        itemNum = il->category << 16 | il->id;
                        if (rank > 0 && rank < 4) {
                            ++RacePrizeCount(game->server, rank);
                        }
                    }
                    else {
                        il = &gusoRaceRepeatPrize[game->server - 1][rank];
                        itemNum = il->category << 16 | il->id;
                    }

                    ChangeMenu(kMenuGetItem);
                }
                break;
            case 50: {
                char str[64];
                char num[8];

                ccSleepAllThread();
                StillOn();
                bgStatus = 1;
                imoq::CopyText(str, bookWallPaperAdd);
                dec2sjis(gusoRaceWallTbl[game->server], num, 3, 0);
                imoq::AppendText(str, num);
                OpenInfo2(str, bookItemAddMsg);
                ccSeOn(74);
                SetWallFlag(saveData, gusoRaceWallTbl[game->server] - 1);
                proccess++;
                break;
            }
            case 51:
                if (ccMsg->Check()) {
                    bgStatus = 3;
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 52:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess++;
                }
                break;
            case 53:
                waitCount = 0;
                for (i = 1; i <= 4; i++) {
                    if (saveData->raceRankFlag[i - 1][0] > 0) {
                        waitCount++;
                    }
                }

                if (waitCount >= 3) {
                    ChangeEvMsg(raceResultMsgTbl[7], CharBaseName(cmndTargetPrev), -1, -1);
                    waitCount = 0;
                    proccess++;
                    break;
                }

                proccess = 60;
                break;
            case 54:
                if (ccMsg->Check()) {
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 55:
                if (PC_MenuWait(waitCount) > 6) {
                    char str[56];
                    char num[8];

                    ccSleepAllThread();
                    StillOn();
                    bgStatus = 1;
                    imoq::CopyText(str, bookWallPaperAdd);
                    dec2sjis(gusoRaceWallTbl[0], num, 3, 0);
                    imoq::AppendText(str, num);
                    OpenInfo2(str, bookItemAddMsg);
                    ccSeOn(74);
                    SetWallFlag(saveData, gusoRaceWallTbl[0] - 1);
                    proccess++;
                }
                break;
            case 56:
                if (ccMsg->Check()) {
                    bgStatus = 3;
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 57:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess = 60;
                }
                break;
            case 60:
                ChangeEvMsg(raceResultMsgTbl[6], CharBaseName(cmndTargetPrev), -1, -1);
                waitCount = 0;
                proccess = 43;
                break;
            }
        }

        // The Flag Race course list beside each course's three rivals and their placings
        void ccMenuCtrl::GusoRaceMenuDisp()
        {
            ccMenuList* ml;
            char str[160];
            int x;
            ccGusoRaceRival* rv;
            int i;
            int ox;

            ml = &menuList[menu];
            switch (exceptionDisp) {
            case 1:
                menuWindow->SetColor(7);
                x = 256 - (ml->x + 2) * 14 / 2;
                menuWindow->SetType(1);
                menuWindow->SetPos(x, 144.0f);
                menuWindow->DispSquare(ml->x, ml->y + 1, 0);
                settingKanji[0]->SetColor(7);
                settingKanji[0]->SetAlpha(alpha);
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[0]->SetPos(x + 28, 180.0f);
                settingKanji[0]->MakePacket(0, 1);
                settingKanji[0]->SetPos(x + 28, 200.0f);
                settingKanji[0]->MakePacket(1, 1);
                settingKanji[0]->SetPos(x + 28, 220.0f);
                settingKanji[0]->MakePacket(2, 1);
                settingKanji[0]->SetPos(x + 150, 160.0f);
                settingKanji[0]->MakePacket(3, 1);
                settingKanji[0]->SetPos(x + 204, 160.0f);
                settingKanji[0]->MakePacket(4, 1);
                settingKanji[0]->SetPos(x + 300, 160.0f);
                settingKanji[0]->MakePacket(5, 1);
                settingKanji[1]->SetColor(7);
                settingKanji[1]->SetAlpha(alpha);
                SetKanjiType(settingKanji[1], 3);
                settingKanji[1]->SetClm(2, 0, 0, 8);
                str[0] = 0;
                rv = ccGetGusoRaceRival(game->server);
                for (i = 0; i < 3; i++) {
                    ccKanjiStrcat(str, ccGetNpcParam(rv[i].npcNum)->base.name, 16);
                    if (rv[i].param[0] == 3) {
                        ox = x + 21;
                    }
                    else if (rv[i].param[0] == 0) {
                        ox = x + 24;
                    }
                    else {
                        ox = x + 28;
                    }
                    settingKanji[1]->SetPos(ox + 140, i * 20 + 178);
                    settingKanji[1]->MakePacket(rv[i].param[0], 1);
                    if (rv[i].param[1] == 3) {
                        ox = x + 21;
                    }
                    else if (rv[i].param[0] == 0) {
                        ox = x + 24;
                    }
                    else {
                        ox = x + 28;
                    }
                    settingKanji[1]->SetPos(ox + 216, i * 20 + 178);
                    settingKanji[1]->MakePacket(rv[i].param[1], 1);
                    if (rv[i].param[2] == 3) {
                        ox = x + 21;
                    }
                    else if (rv[i].param[0] == 0) {
                        ox = x + 24;
                    }
                    else {
                        ox = x + 28;
                    }
                    settingKanji[1]->SetPos(ox + 292, i * 20 + 178);
                    settingKanji[1]->MakePacket(rv[i].param[2], 1);
                }
                imoq::AppendText(str, raceMenuStr[2]);
                settingKanji[0]->Extract(str);
                settingKanji[1]->Extract(raceMenuStr[3]);
                SetKanjiType(settingKanji[1], 0);
                menuWindow->DispSelectCursol(x + 14, ml->select * 20 + 180, ml->x - 2, ml->select, alpha, 3);
                break;
            case 2:
                GusoRecordMenuDisp();
                break;
            }
        }

        // The Flag Race records stay up until a button is pressed
        void ccMenuCtrl::GusoRecordMenu()
        {
            switch (proccess) {
            case 0:
                exceptionDisp = 1;
                ccChangeCmndTarget(0);
                proccess++;
                break;
            case 1:
                if (OkCancelPush()) {
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccSeOn(19);
                    BackMenu();
                }
                break;
            }
        }

        // The current course's best three Flag Race times, filled up with the default
        // rankings; the line just set blinks after a race
        void ccMenuCtrl::GusoRecordMenuDisp()
        {
            int y;
            int n;
            ccGusoRaceRank* rec;
            char str[64];
            ccGusoRaceRecord* def;
            int t;
            int k;
            int m;
            int s;
            int f;
            int i;

            menuWindow->SetColor(7);
            menuKanji->SetColor(7);
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(alpha);
            y = 96;
            menuWindow->SetType(1);
            menuWindow->SetPos(67.0f, y);
            menuWindow->DispSquare(24, 12, 0);
            menuWindow->SetPos(67.0f, y + 32);
            menuWindow->DispLineH(24);
            settingKanji[0]->Extract(raceMenuStr[0]);
            settingKanji[0]->SetColor(7);
            settingKanji[0]->SetAlpha(alpha);
            settingKanji[0]->SetClm(16, 0, 0, 1);
            settingKanji[0]->SetPos(95.0f, y + 16);
            settingKanji[0]->MakePacket(0, 1);
            settingKanji[0]->SetPos(95.0f, y + 64);
            settingKanji[0]->MakePacket(1, 1);
            settingKanji[0]->SetPos(95.0f, y + 128);
            settingKanji[0]->MakePacket(2, 1);
            settingKanji[0]->SetPos(95.0f, y + 192);
            settingKanji[0]->MakePacket(3, 1);
            y += 80;
            n = 0;
            rec = RaceRecord(saveData, game->server);
            def = ccGetGusoRaceRecord(game->server);
            for (i = 0; i < 3; i++) {
                str[0] = 0;
                if (rec[i].time) {
                    ccKanjiStrcat(str, PlName(), 16);
                    ccKanjiStrcat(str, ccGetNpcParam(rec[i].npcNum)->base.name, 16);
                    t = rec[i].time;
                }
                else {
                    ccKanjiStrcat(str, def[n].name, 16);
                    ccKanjiStrcat(str, ccGetNpcParam(def[n].npcNum)->base.name, 16);
                    t = def[n].time;
                    n++;
                }

                // Times count 30 per second
                m = t / 1800;
                t -= m * 1800;
                s = t / 30;
                t -= s * 30;
                f = t * 100 / 30;
                k = i + 1;
                settingKanji[k]->Extract(str);
                settingKanji[k]->SetColor(7);
                settingKanji[k]->SetAlpha(alpha);
                settingKanji[k]->SetClm(16, 0, 0, 1);
                settingKanji[k]->SetPos(123.0f, y);
                settingKanji[k]->MakePacket(0, 1);
                settingKanji[k]->SetPos(123.0f, y + 16);
                settingKanji[k]->MakePacket(1, 1);
                font->SetPos(291, y);
                font->MakeNum(0, 2, m + 100);
                font->SetPos(315, y);
                font->MakePacketStr((char*)":", 0);
                font->SetPos(323, y);
                font->MakeNum(0, 2, s + 100);
                font->SetPos(347, y);
                font->MakePacketStr((char*)":", 0);
                font->SetPos(355, y);
                font->MakeNum(0, 2, f + 100);
                if (exceptionDisp == 2 && gusoRace->rank - 1 == i) {
                    int t2 = ccSys->count % 24;
                    if (t2 > 12) {
                        t2 = 24 - t2;
                    }

                    t2 = alpha * t2 / 12;
                    settingKanji[k]->SetColor(6);
                    settingKanji[k]->SetAlpha(t2);
                    settingKanji[k]->SetPos(123.0f, y);
                    settingKanji[k]->MakePacket(0, 1);
                    settingKanji[k]->SetPos(123.0f, y + 16);
                    settingKanji[k]->MakePacket(1, 1);
                    font->SetColor(6);
                    font->SetAlpha(t2);
                    font->SetPos(291, y);
                    font->MakeNum(0, 2, m + 100);
                    font->SetPos(315, y);
                    font->MakePacketStr((char*)":", 0);
                    font->SetPos(323, y);
                    font->MakeNum(0, 2, s + 100);
                    font->SetPos(347, y);
                    font->MakePacketStr((char*)":", 0);
                    font->SetPos(355, y);
                    font->MakeNum(0, 2, f + 100);
                    font->SetColor(7);
                    font->SetAlpha(alpha);
                }

                y += 64;
            }
        }

        // The registry keeper; talk, or open the item registry
        void ccMenuCtrl::RegistNpcMenu()
        {
            ccMenuList* ml;
            ccCharBaseParam* base;
            ccEvMsgData** msgp;
            ccEvMsgData* msg;
            int i;
            ml = &menuList[menu];

            switch (proccess) {
            case 0:
                cmndTargetFix = 1;
                if (ccCheckTarget(cmndTarget) == 0) {
                    CloseMenu();
                    break;
                }
                ExtractListNames(this);
                if (firstTime) {
                    base = cmndTarget->GetBaseParam();
                    if (base->msg) {
                        cmndTarget->EntryAffect(plw.pw, 14, 0, 0, 0);
                        msgp = (ccEvMsgData**)base->msg;
                        msg = msgp[game->GetServer()];
                        OpenTalk(msg, CharBaseName(cmndTarget));
                    }
                    ml->select = 0;
                }
                talkNum = 1;
                mapStatus = 3;
                proccess++;
                break;
            case 1:
                Select(0, 0, 0);

                if (!ccCheckTarget(cmndTarget)) {
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                    break;
                }
                i = OkCancelPush();
                if (i == saveData->assignPADcancel) {
                    if (ccCheckTarget(cmndTarget)) {
                        cmndTarget->EntryAffect(plw.pw, 0, 0, 0, 0);
                    }
                    mapStatus = 1;
                    CloseMenu();
                    ccMsg->Close();
                }
                else if (i == saveData->assignPADok) {
                    if (ml->select) {
                        if (!still) {
                            ccSleepAllThread();
                            StillOn();
                        }
                        ccChangeCmndTarget(0);
                    }
                    ChangeMenu();
                    ccMsg->Close();
                }
                break;
            }
        }

        static int ccGetRegistItemEnd(int type);
        static int ccGetRegistItemStart(int type);
        static int ccCheckRegistItem(int type, int id);
        static void ccUpdateRegistItem(int type, int* newNum, int* newBoxNum, int* num, int* max);

        static int registPageNum[4] = { 6, 4, 3, 2 };
        static int registCategoryTbl[4][6] = {
            { 0, 1, 2, 3, 4, 5 },
            { 6, 7, 8, 9, -1, -1 },
            { -2, 11, 14, -1, -1, -1 },
            { -3, -4, -1, -1, -1, -1 },
        };

        // The item registry. Opening it flags everything the player holds, reports the new
        // entries, and completing it once gives a wallpaper, a BGM and seven movies
        void ccMenuCtrl::RegistMenu()
        {
            ccMenuList* ml;
            int i;
            int x;
            ccEquipment* eq;
            int id;
            int type;
            char str[2][80];
            ccMsgData m;
            char num[8];

            ml = &menuList[menu];
            switch (proccess) {
            case 0:
                ml->disp = 4;
                menuStatus = 3;
                bgStatus = 1;
                ml->select = 0;
                ml->index = 0;
                itemNum = 0;
                trapNum = 0;
                temp[0] = 0;
                temp[1] = 0;
                ccUpdateRegistItem(0, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(1, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(2, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(3, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(4, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(5, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(6, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(7, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(8, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(9, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(11, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(14, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(-2, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(-3, &itemNum, &trapNum, &temp[0], &temp[1]);
                ccUpdateRegistItem(-4, &itemNum, &trapNum, &temp[0], &temp[1]);

                // Kite's equipment counts as held
                eq = &saveData->GetSpcParam(0)->equipment;
                type = 0;
                id = eq->weapon;
                if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                    itemNum++;
                    temp[0]++;
                    saveDataEx->SetFlag(type, id);
                }

                type = 6;
                id = eq->head;
                if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                    itemNum++;
                    temp[0]++;
                    saveDataEx->SetFlag(type, id);
                }

                type = 7;
                id = eq->body;
                if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                    itemNum++;
                    temp[0]++;
                    saveDataEx->SetFlag(type, id);
                }

                type = 8;
                id = eq->arm;
                if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                    itemNum++;
                    temp[0]++;
                    saveDataEx->SetFlag(type, id);
                }

                type = 9;
                id = eq->leg;
                if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                    itemNum++;
                    temp[0]++;
                    saveDataEx->SetFlag(type, id);
                }

                if (!itemNum && !trapNum) {
                    if (temp[0] >= temp[1]) {
                        proccess = 40;
                        break;
                    }

                    OpenInfo2(ccKanjiStrSeparate(registMenuHelp[0], 0), ccKanjiStrSeparate(registMenuHelp[0], 1));
                    proccess++;
                    break;
                }

                proccess += 3;
                break;
            case 1:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 2:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess = 40;
                }
                break;
            case 3:
                if (itemNum) {
                    dec2sjis(itemNum, num, 2, 0);
                    imoq::CopyText(str[0], num);
                    imoq::AppendText(str[0], ccKanjiStrSeparate(registMenuHelp[1], 0));
                    OpenInfo2(str[0], ccKanjiStrSeparate(registMenuHelp[1], 1));
                    proccess++;
                    break;
                }

                proccess += 3;
                break;
            case 4:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 5:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess++;
                }
                break;
            case 6:
                if (trapNum) {
                    dec2sjis(trapNum, num, 2, 0);
                    imoq::CopyText(str[0], num);
                    imoq::AppendText(str[0], ccKanjiStrSeparate(registMenuHelp[2], 0));
                    OpenInfo2(str[0], ccKanjiStrSeparate(registMenuHelp[2], 1));
                    proccess++;
                    break;
                }

                proccess = 10;
                break;
            case 7:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 8:
                if (PC_MenuWait(waitCount) > 6) {
                    proccess = 10;
                }
                break;
            case 10:
                if (temp[0] < temp[1]) {
                    proccess = 40;
                    break;
                }

                ccChangeCmndTarget(cmndTargetPrev);
                bgStatus = 3;
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                StillOff();
                waitCount = 0;
                proccess++;
                break;
            case 11:
                if (PC_MenuWait(waitCount) > 6) {
                    OpenTalk(registCompleteMsg, CharBaseName(cmndTarget));
                    proccess++;
                }
                break;
            case 12:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    ccChangeCmndTarget(0);
                    bgStatus = 1;
                    ccSleepAllThread();
                    StillOn();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 13:
                if (PC_MenuWait(waitCount) > 6) {
                    imoq::CopyText(str[0], bookWallPaperAdd);
                    dec2sjis(56, num, 3, 0);
                    imoq::AppendText(str[0], num);
                    OpenInfo2(str[0], bookItemAddMsg);
                    ccSeOn(74);
                    SetWallFlag(saveData, 55);
                    proccess++;
                }
                break;
            case 14:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    proccess++;
                }
                break;
            case 15:
                if (PC_MenuWait(waitCount) > 6) {
                    imoq::CopyText(str[0], bookBgmAdd);
                    dec2sjis(51, num, 3, 0);
                    imoq::AppendText(str[0], num);
                    ChangeInfo2(str[0], bookItemAddMsg);
                    ccSeOn(74);
                    SetBgmFlag(saveData, 51);
                    proccess++;
                }
                break;
            case 16:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    waitCount = 0;
                    temp[2] = 0;
                    proccess++;
                }
                break;
            case 17:
                if (PC_MenuWait(waitCount) > 6) {
                    imoq::CopyText(str[0], bookMovieAdd);
                    dec2sjis(temp[2] + 90, num, 3, 0);
                    imoq::AppendText(str[0], num);
                    ChangeInfo2(str[0], bookItemAddMsg);
                    ccSeOn(74);
                    SetStrFlag(saveData, temp[2] + 89);
                    proccess++;
                }
                break;
            case 18:
                if (ccMsg->Check()) {
                    ccMsg->Close();
                    if (temp[2] >= 6) {
                        saveData->eventStatus[52] = 0;
                        bgStatus = 3;
                        ccWakeAllThread();
                        Disp();
                        ccBreathThread(1);
                        StillOff();
                        waitCount = 0;
                        proccess++;
                        break;
                    }

                    waitCount = 0;
                    temp[2]++;
                    proccess--;
                }
                break;
            case 19:
                if (PC_MenuWait(waitCount) > 90) {
                    mapStatus = 1;
                    CloseMenu();
                }
                break;
            case 40:
                ml->disp = 7;
                menuStatus = 1;
                ml->x = 9;
                ml->my = 4;
                ml->y = 4;
                ml->select = ml->index;
                SetKanji(menuKanji, registMenuTag);
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 41:
                Select(0, 0, 0);
                i = OkCancelPush();

                if (i == saveData->assignPADcancel) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    ccChangeCmndTarget(cmndTargetPrev);
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    StillOff();
                    bgStatus = 3;
                    BackMenu();
                    break;
                }

                if (i == saveData->assignPADok) {
                    menuWindow->InitCursol(1);
                    menuWindowPr->InitCursol(1);
                    menuStatus = 3;
                    waitCount = 0;
                    proccess++;
                    break;
                }

                imoq::CopyText(str[0], ccKanjiStrSeparate(registMenuHelp[3], 0));
                dec2sjis(temp[0], num, 3, 0);
                imoq::AppendText(str[0], num);
                dec2sjis(temp[1] - temp[0], num, 3, 0);
                imoq::CopyText(str[1], num);
                imoq::AppendText(str[1], ccKanjiStrSeparate(registMenuHelp[3], 1));
                m.emode = 0x100;
                m.str[0] = 0;
                m.str[1] = str[0];
                m.str[2] = str[1];
                m.str[3] = ccKanjiStrSeparate(registMenuHelp[3], 2);
                ccMsg->DispMsg(&m, 0);
                break;
            case 42:
                if (PC_MenuWait(waitCount) > 6) {
                    ml->index = ml->select;
                    ml->select = 0;
                    proccess = 50;
                }
                break;
            case 50:
                exceptionDisp = 1;
                ml->disp = 4;
                menuStatus = 1;
                ml->pageNum = registPageNum[ml->index];
                ml->page = 0;
                ml->x = 15;
                ml->y = 8;
                ml->my = ccGetRegistItemStart(registCategoryTbl[ml->index][ml->page]);
                ml->select = 0;
                ml->dy = 0;
                menuWindow->InitCursol(1);
                menuWindowPr->InitCursol(1);
                proccess++;
                break;
            case 51:
                x = ml->page;
                SelectScr(ml->pageNum, 0, 0);
                if (x != ml->page) {
                    kanjiAlpha = -24;
                }

                x = ml->select - ml->dy;
                ml->my = ccGetRegistItemStart(registCategoryTbl[ml->index][ml->page]);
                if (ml->dy > ml->my - ml->y) {
                    ml->dy = ml->my - ml->y;
                    ml->select = ml->dy + x;
                }

                i = CancelPush();
                if (i == saveData->assignPADcancel) {
                    menuStatus = 3;
                    proccess++;
                }
                break;
            case 52:
                if (!menuStatus) {
                    exceptionDisp = 0;
                    proccess = 40;
                }
                break;
            }
        }

        // One page of a registry list; ids the player never had stay dark
        void ccMenuCtrl::RegistMenuDisp()
        {
            ccMenuList* ml;
            int n1;
            char str[177];
            int kn;
            int ski;
            int my;
            int type;
            int end;
            int i;
            int ca;
            int id;
            int y;

            ml = &menuList[menu];
            font->SetType(1);
            font->SetColor(7);
            font->SetAlpha(kanjiAlpha);
            menuWindow->SetColor(7);
            menuKanji->SetColor(7);
            itemIcon->SetColor(7);
            menuWindow->SetAlpha(alpha);
            menuKanji->SetAlpha(kanjiAlpha);
            itemIcon->SetAlpha(kanjiAlpha);
            menuWindow->SetType(1);
            itemIcon->SetTexPos(0, 288, 9);
            itemIcon->SetSize(14, 16);
            menuWindow->SetPos(39.0f, 96.0f);
            menuWindow->DispSquareTag(ml->x, ml->y, ml->page, ml->pageNum, 8);
            if (ml->y < ml->my) {
                menuWindow->SetPos(39.0f, 96.0f);
                menuWindow->DispScrollBar(ml->x, ml->y, ml->dy, ml->my);
            }

            menuWindow->SetPos(55.0f, 64.0f);
            menuWindow->DispButton(4);
            menuWindow->SetPos((ml->x + 2) * 14 + 23, 64.0f);
            menuWindow->DispButton(6);
            menuWindow->SetCenter(0.0f, 0.0f);
            if (kanjiAlpha > 0) {
                menuKanji->SetClm(16, 0, 0, 1);
                menuKanji->SetPos((ml->page + 2) * 14 + 39, 84.0f);
                menuKanji->MakePacket(0, 1);
                menuKanji->Extract(ccKanjiStrSeparate(registMenuSubTag[ml->index], ml->page));
            }

            n1 = ml->x;
            if (ml->y < ml->my) {
                n1--;
            }

            menuWindow->DispSelectCursol(39.0f, (ml->select - ml->dy) * 20 + 112, n1, ml->select + (ml->page << 8), alpha, 3);
            if (kanjiAlpha > 0) {
                kn = 0;
                ski = 0;
                settingKanji[0]->SetClm(16, 0, 0, 1);
                settingKanji[1]->SetClm(16, 0, 0, 1);
                str[0] = 0;
                my = 0;
                type = registCategoryTbl[ml->index][ml->page];
                end = ccGetRegistItemEnd(type);
                for (i = 0; i < end; i++) {
                    if (ccCheckRegistItem(type, i)) {
                        continue;
                    }

                    if (ml->dy <= my) {
                        // Types 0 to 14 are item categories; the others map onto them
                        ca = type;
                        id = i;
                        switch (type) {
                        case -1:
                        case 0:
                        case 1:
                        case 2:
                        case 3:
                        case 4:
                        case 5:
                        case 6:
                        case 7:
                        case 8:
                        case 9:
                        case 10:
                        case 11:
                        case 12:
                        case 13:
                        case 14:
                            break;
                        case -2:
                            if (i < 24) {
                                ca = 10;
                            }
                            else {
                                ca = 13;
                                id = i - 24;
                            }
                            break;
                        case -3:
                            ca = 15;
                            id = i + 26;
                            break;
                        case -4:
                            ca = 15;
                            break;
                        }

                        ccKanjiStrcat(str, ccGetItemName(ca, id), 16);
                        if (!saveDataEx->CheckFlag(type, i)) {
                            settingKanji[ski]->SetColor(0);
                            itemIcon->SetColor(0);
                        }
                        else {
                            settingKanji[ski]->SetColor(7);
                            itemIcon->SetColor(7);
                        }

                        settingKanji[ski]->SetAlpha(kanjiAlpha);
                        itemIcon->SetAlpha(kanjiAlpha);
                        y = (kn + ski * 8) * 20 + 112;
                        if (ca != 15) {
                            itemIcon->SetPos(51.0f, y);
                            itemIcon->MakePacket(ccGetItemIcon(ca, id), 1);
                        }

                        settingKanji[ski]->SetPos(67.0f, y);
                        settingKanji[ski]->MakePacket(kn, 1);
                        kn++;
                        if (kn >= 8) {
                            settingKanji[ski]->Extract(str);
                            str[0] = 0;
                            kn = 0;
                            ski++;
                        }

                        if (ski > 0) {
                            break;
                        }
                    }

                    my++;
                }

                if (kn) {
                    settingKanji[ski]->Extract(str);
                }
            }
        }

        // End of registry list type's item ids
        static int ccGetRegistItemEnd(int type)
        {
            int n;

            n = 0;
            switch (type) {
            case 0:
                n = 83;
                break;
            case 1:
                n = 77;
                break;
            case 2:
                n = 97;
                break;
            case 3:
                n = 76;
                break;
            case 4:
                n = 74;
                break;
            case 5:
                n = 77;
                break;
            case 6:
                n = 69;
                break;
            case 7:
                n = 68;
                break;
            case 8:
                n = 67;
                break;
            case 9:
                n = 68;
                break;
            case 11:
                n = 72;
                break;
            case 14:
                n = 22;
                break;
            case -2:
                n = 27;
                break;
            case -3:
                n = 16;
                break;
            case -4:
                n = 12;
                break;
            }

            return n;
        }

        // First item id of registry list type
        static int ccGetRegistItemStart(int type)
        {
            int n;

            n = 0;
            switch (type) {
            case 0:
                n = 60;
                break;
            case 1:
                n = 60;
                break;
            case 2:
                n = 80;
                break;
            case 3:
                n = 62;
                break;
            case 4:
                n = 60;
                break;
            case 5:
                n = 60;
                break;
            case 6:
                n = 60;
                break;
            case 7:
                n = 60;
                break;
            case 8:
                n = 60;
                break;
            case 9:
                n = 60;
                break;
            case 11:
                n = 72;
                break;
            case 14:
                n = 10;
                break;
            case -2:
                n = 26;
                break;
            case -3:
                n = 16;
                break;
            case -4:
                n = 12;
                break;
            }

            return n;
        }

        static short registExcludeHead[9] = { 60, 61, 62, 63, 64, 65, 66, 67, 68 };
        static short registExcludeArmor[8] = { 60, 61, 62, 63, 64, 65, 66, 67 };
        static short registExcludeHand[7] = { 60, 61, 62, 63, 64, 65, 66 };
        static short registExcludeFoot[8] = { 60, 61, 62, 63, 64, 65, 66, 67 };
        static short registExcludeTwinBlade[23] = { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82 };
        static short registExcludeBlade[17] = { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76 };
        static short registExcludeHeavyBlade[17] = { 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96 };
        static short registExcludeHeavyAxe[14] = { 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75 };
        static short registExcludeLongArm[14] = { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73 };
        static short registExcludeRod[17] = { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76 };
        static short registExcludeScroll[12] = { 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21 };
        static short registExcludeItem[1] = { 22 };

        // Whether id is on the registry list of type
        static int ccCheckRegistItem(int type, int id)
        {
            short* list;
            int num;
            int ret;
            int i;

            list = 0;
            num = 0;
            ret = 0;
            switch (type) {
            case -4:
                break;
            case 0:
                list = registExcludeTwinBlade;
                num = 23;
                break;
            case 1:
                list = registExcludeBlade;
                num = 17;
                break;
            case 2:
                list = registExcludeHeavyBlade;
                num = 17;
                break;
            case 3:
                list = registExcludeHeavyAxe;
                num = 14;
                break;
            case 4:
                list = registExcludeLongArm;
                num = 14;
                break;
            case 5:
                list = registExcludeRod;
                num = 17;
                break;
            case 6:
                list = registExcludeHead;
                num = 9;
                break;
            case 7:
                list = registExcludeArmor;
                num = 8;
                break;
            case 8:
                list = registExcludeHand;
                num = 7;
                break;
            case 9:
                list = registExcludeFoot;
                num = 8;
                break;
            case 14:
                list = registExcludeScroll;
                num = 12;
                break;
            case -2:
                if (id < 24) {
                    list = registExcludeItem;
                    num = 1;
                }
                break;
            }

            if (num) {
                for (i = 0; i < num; i++) {
                    if (id == list[i]) {
                        ret = 1;
                        break;
                    }
                }
            }

            return ret;
        }

        // Flags the type's items that the player carries or keeps in the item box, counting
        // the newly flagged ones, then counts the type's flagged and flaggable ids
        static void ccUpdateRegistItem(int type, int* newNum, int* newBoxNum, int* num, int* max)
        {
            int i;
            int id;
            ccItemList* il;
            int end;

            end = ccGetRegistItemEnd(type);
            if (end <= 0) {
                return;
            }

            if (type == -2) {
                il = saveData->GetItemList(0);
                for (i = 0; i < 40; i++) {
                    if (il->category == 10 && il->id >= 0 && !ccCheckRegistItem(type, il->id) && !saveDataEx->CheckFlag(type, il->id)) {
                        (*newNum)++;
                        saveDataEx->SetFlag(type, il->id);
                    }

                    if (il->category == 13 && il->id >= 0) {
                        id = il->id + 24;
                        if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                            (*newNum)++;
                            saveDataEx->SetFlag(type, id);
                        }
                    }

                    il++;
                }

                std::span<ccItemList> stored = saveData->GetPlItemList();
                il = stored.data();
                for (i = 0; i < std::ssize(stored); i++) {
                    if (il->category == 10 && il->id >= 0 && !ccCheckRegistItem(type, il->id) && !saveDataEx->CheckFlag(type, il->id)) {
                        (*newBoxNum)++;
                        saveDataEx->SetFlag(type, il->id);
                    }

                    if (il->category == 13 && il->id >= 0) {
                        id = il->id + 24;
                        if (!ccCheckRegistItem(type, id) && !saveDataEx->CheckFlag(type, id)) {
                            (*newBoxNum)++;
                            saveDataEx->SetFlag(type, id);
                        }
                    }

                    il++;
                }
            }
            else if (type == -3) {
                char* imp;

                imp = saveData->GetImpItemList();
                imp += 26;
                for (i = 26; i <= 41; i++) {
                    if (*imp > 0) {
                        id = i - 26;
                        if (!saveDataEx->CheckFlag(type, id)) {
                            (*newNum)++;
                            saveDataEx->SetFlag(type, id);
                        }
                    }

                    imp++;
                }
            }
            else if (type == -4) {
                char* imp;

                imp = saveData->GetImpItemList();
                for (i = 0; i <= 11; i++) {
                    if (*imp > 0 && !saveDataEx->CheckFlag(type, i)) {
                        (*newNum)++;
                        saveDataEx->SetFlag(type, i);
                    }

                    imp++;
                }
            }
            else {
                il = saveData->GetItemList(0);
                for (i = 0; i < 40; i++) {
                    if (il->category == type && il->id >= 0 && !ccCheckRegistItem(type, il->id) && !saveDataEx->CheckFlag(type, il->id)) {
                        (*newNum)++;
                        saveDataEx->SetFlag(type, il->id);
                    }

                    il++;
                }

                std::span<ccItemList> stored = saveData->GetPlItemList();
                il = stored.data();
                for (i = 0; i < std::ssize(stored); i++) {
                    if (il->category == type && il->id >= 0 && !ccCheckRegistItem(type, il->id) && !saveDataEx->CheckFlag(type, il->id)) {
                        (*newBoxNum)++;
                        saveDataEx->SetFlag(type, il->id);
                    }

                    il++;
                }
            }

            for (i = 0; i < end; i++) {
                if (!ccCheckRegistItem(type, i)) {
                    if (saveDataEx->CheckFlag(type, i)) {
                        (*num)++;
                    }

                    (*max)++;
                }
            }
        }

        int PC_FaceId(int id); // port/game/body.cpp: Kite in another body shows its owner's face
        static const char* const* ccCheckMenuFaceName(int num)
        {
            num = PC_FaceId(num);
            if (num < 0 || num > 21) { // not a face row (another player's id gone stale; 21: menuFaceTbl's last, menuwin.cpp)
                return 0;
            }
            return ccMenuFace(num);
        }

        static const char* const* ccCheckMenuFaceNameParty(int num)
        {
            int id = ccPartyManager.GetMemberID(num);
            if (id != -1) {
                id = PC_FaceId(id);
            }
            return id == -1 ? 0 : ccMenuFace(id);
        }
        // port/game/ui_state.cpp (UI mods' portraits): the face row party slot num's panel shows (its
        // texture TEX_xwin_f<row>), or -1.
        int PC_MenuFaceTblRow(const char* const* entry); // menuwin.cpp
        int PC_MenuFaceRow(int num)
        {
            return PC_MenuFaceTblRow(ccCheckMenuFaceNameParty(num));
        }

        // Colour of a stat against its base
        int ccGetParamColor(int n0, int n1)
        {
            int col;

            if (n0 > 990) {
                n0 = 990;
            }
            if (n1 > 990) {
                n1 = 990;
            }

            if (n0 > n1) {
                col = 20;
            }
            else if (n0 < n1) {
                col = 23;
            }
            else {
                col = 7;
            }

            return col;
        }

        // Gauge colour by fill percentage
        int ccGetNowMaxColor(int n, int m)
        {
            int col;

            n = PS2_DIV(n * 100, m);

            if (n < 20) {
                col = 2;
            }
            else if (n < 40) {
                col = 23;
            }
            else if (n < 60) {
                col = 6;
            }
            else {
                col = 22;
            }
            return col;
        }

        static const char* spcAnmTbl[] = {
            "ANM_ctu1nut2", "ANM_cbu3nut2", "ANM_cbu4nut2", "ANM_cbu2nut2", "ANM_chb2nut2", "ANM_cla1nut2", "ANM_cbu1nut2",
            "ANM_ctu3nut2", "ANM_cha1nut2", "ANM_cwm3nut2", "ANM_cwm1nut2", "ANM_ctu2nut2", "ANM_cbu5nut2", "ANM_cla2nut2",
            "ANM_cha2nut2", "ANM_chb1nut2", "ANM_cwm4nut2", "ANM_cwm2nut2", "ANM_cwm5nut2", "ANM_cha3nut2", "ANM_ctu4nut2",
        };
        static_assert(std::size(spcAnmTbl) == imoq::kTotalCharacterCount);
        static const char* spcDmyTbl[3] = {
            "OBJ_dmy_spc0",
            "OBJ_dmy_spc1",
            "OBJ_dmy_spc2",
        };

        static void ccThStrPartyDelete(void* t)
        {
            ccStrParty* wk;
            int i;
            wk = (ccStrParty*)t;

            for (i = 0; i < std::ssize(wk->anm); i++) {
                delete wk->anm[i];
                delete wk->cmp[i];
            }
            delete wk;
        }

        static inline int LayerReady(ccLayer * layer)
        {
            if (layer->flipFlag > 0) {
                return 0;
            }
            else {
                return 1;
            }
        }

        // param: [0] draw switch, [1] party slot bits, [2] scene stream
        static void ccThStrParty(ccTscb * tscb)
        {
            ccStrParty* wk;
            int i;
            int strFlag;
            ccStream* strmccs;

            wk = new ccStrParty;
            for (i = 0; i < std::ssize(wk->cmp); i++) {
                wk->cmp[i] = 0;
                wk->anm[i] = 0;
            }

            tscb->mask |= 2;
            tscb->name = "STR PARTY";
            SetDeleteFunc(tscb, ccThStrPartyDelete, wk);
            strFlag = tscb->GetParamValue(1);
            strmccs = tscb->GetPointer<ccStream>(2);
            while (!(strmccs->state & 8)) {
                tscb->Breath(1);
            }

            {
                int i;
                ccChar* ch;
                ccStream* ccs;

                for (i = 0; i < std::ssize(wk->cmp); i++) {
                    if (strFlag & (1 << i)) {
                        ch = ccPartyManager.GetMemberChar(i);
                        if (ch) {
                            ccs = ch->ccsc;
                            wk->cmp[i] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_trall", 0));
                            wk->anm[i] = new ccAnm;
                            wk->anm[i]->ApplyClump(wk->cmp[i], ccs);
                            wk->anm[i]->SetAnm(PC_IdleAnimChunk(ccs, ch->base->id, spcAnmTbl[ch->base->id]), 0);
                            wk->anm[i]->AnimateForward();
                            wk->anm[i]->SetShadowSw(0);
                        }
                    }
                }
            }

            for (;;) {
                tscb->Breath(1);
                if (!strPtr || !ccStream::GetCCSAdrs(strmccs) || !(strmccs->state & 0x40)) {
                    break;
                }

                if (strmccs->defaultLayer) {
                    if (!LayerReady(strmccs->defaultLayer)) {
                        continue;
                    }

                    ccLayer::active = strmccs->defaultLayer;
                }

                switch (tscb->param[0]) {
                case 0:
                    break;
                case 1: {
                    int pn;
                    int i;
                    ccObj* obj;

                    ccDrawEnv::active = strmccs->drawEnv;
                    pn = 0;
                    for (i = 0; i < std::ssize(wk->anm); i++) {
                        if (wk->anm[i]) {
                            obj = (ccObj*)strmccs->GetSubstAdrsF(spcDmyTbl[pn], 0);
                            if (obj) {
                                int frame;

                                sceVu0CopyMatrix(wk->anm[i]->matrix, obj->matrix);
                                frame = ccGetStreamFrame();
                                // Stream 0x67 grows the party in from frame 70
                                if (tscb->param[3] == 0x67) {
                                    float sz;
                                    sceVu0FMATRIX m;

                                    sz = frame;
                                    sz -= 70.0f;
                                    if (sz < 0.0f) {
                                        sz = 0.0f;
                                    }

                                    sz *= 2.0f;
                                    sz += 40.0f;
                                    if (!(sz < 100.0f)) {
                                        sz = 100.0f;
                                    }

                                    sceVu0UnitMatrix(m);
                                    m[0][0] = 1.0f;
                                    m[1][1] = 1.0f;
                                    m[2][2] = sz / 100.0f;
                                    sceVu0MulMatrix(wk->anm[i]->matrix, wk->anm[i]->matrix, m);
                                }

                                wk->anm[i]->AnimateForward();
                                wk->anm[i]->UpdateLWMatrix();
                                // and fades it out into fog from frame 410
                                if (tscb->param[3] == 0x67) {
                                    float fog;

                                    fog = frame;
                                    fog -= 410.0f;
                                    if (fog < 0.0f) {
                                        fog = 0.0f;
                                    }

                                    if (!(fog <= 40.0f)) {
                                        fog = 40.0f;
                                    }

                                    fog = 80.0f - 2.0f * fog;
                                    ccDrawEnv::active->SetFogBlend(fog, 0x103090);
                                    wk->anm[i]->Draw();
                                    ccDrawEnv::active->ResetFogBlend();
                                }
                                else {
                                    wk->anm[i]->Draw();
                                }
                            }

                            pn++;
                        }
                    }
                    break;
                }
                }
            }

            for (;;) {
                tscb->Breath(1);
            }
        }

        const char anmXdhfram1[] = "ANM_xdhfram1";

#include "pc_text.h"
#include "source/menu_registry.inc"
