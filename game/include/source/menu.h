#ifndef MENU_H
#define MENU_H

#include <vector>
#include "source/common.h"
#include "source/inventory.h"
#include "source/menuwin.h"

// Menu screens; each is a row of menuElementData in menu.cpp, in this order.
enum MenuId : int {
    kMenuPersonalTown,
    kMenuPersonalField,
    kMenuPersonalDungeon,
    kMenuChat,
    kMenuSkill,
    kMenuItem,
    kMenuImportantItem,
    kMenuThrowItem,
    kMenuStatus,
    kMenuParty,
    kMenuGateout,
    kMenuLogout,
    kMenuOption,
    kMenuController,
    kMenuVibration,
    kMenuScreen,
    kMenuSound,
    kMenuReset,
    kMenuDataDrainDemo,
    kMenuVoice,
    kMenuStrwin,
    kMenuSpc,
    kMenuPc,
    kMenuNpc,
    kMenuVender,
    kMenuRecorder,
    kMenuFairyshop,
    kMenuBreeder,
    kMenuGate,
    kMenuGetItem,
    kMenuReplaceItem,
    kMenuItemStatus,
    kMenuItemBox,
    kMenuTrapBox,
    kMenuItemObj,
    kMenuTrapObj,
    kMenuSymbol,
    kMenuVirus,
    kMenuItemIdol,
    kMenuTimeIdol,
    kMenuFountain,
    kMenuFountain2,
    kMenuFountain3,
    kMenuFood,
    kMenuNorainu,
    kMenuOtonainu,
    kMenuInu,
    kMenuTalk,
    kMenuTrade,
    kMenuTradeSub,
    kMenuPresent,
    kMenuSell,
    kMenuBuy,
    kMenuRecord,
    kMenuItemDeposit,
    kMenuItemDraw,
    kMenuBreeding,
    kMenuGtRandom,
    kMenuGtNew,
    kMenuGtList,
    kMenuGtRecord,
    kMenuGtTown,
    kMenuGtHack,
    kMenuEquipment,
    kMenuEquipStatus,
    kMenuTarget,
    kMenuDataDrain,
    kMenuDataDrainSub,
    kMenuPartyIn,
    kMenuPartyOut,
    kMenuPartyDisband,
    kMenuChat1,
    kMenuChat2,
    kMenuChat3,
    kMenuStream,
    kMenuPersonalT,
    kMenuPartyT,
    kMenuPartyInT,
    kMenuGateT,
    kMenuGtNewT,
    kMenuPersonalTS,
    kMenuSkillT,
    kMenuTargetT,
    kMenuChatT,
    kMenuItemBoxT,
    kMenuItemBoxT2,
    kMenuTransField,
    kMenuAreaInfo,
    kMenuGusoRace,
    kMenuGusoRecord,
    kMenuRegistNpc,
    kMenuRegist,
    kMenuIdle,
    kMenuAura,
    kMenuCount,
};
// openReqNum flag: open the menu without the window animation
inline constexpr int kMenuOpenNoWindow = 0x1000;

class ccFont;
class ccKanji;
class ccLayer;
class ccScFade;
class ccSprite;
class ccTscb;

class ccMenuCtrl {
public:
    /* 0x00 */ unsigned char panelBure[3];
    /* 0x03 */ unsigned char panelFlash[3];
    /* 0x06 */ signed short menu;
    /* 0x08 */ signed short menuNext;
    /* 0x0A */ signed short menuStatus;
    /* 0x0C */ signed short panelStatus;
    /* 0x0E */ signed short bgStatus;
    /* 0x10 */ signed short mapStatus;
    /* 0x12 */ signed short drainStatus;
    /* 0x14 */ signed short openReqNum;
    /* 0x16 */ signed short mode;
    /* 0x18 */ signed short still;
    /* 0x1A */ signed short proccess;
    /* 0x1C */ signed short waitCount;
    /* 0x1E */ signed short exceptionDisp;
    /* 0x20 */ signed short battleCnt;
    /* 0x22 */ signed short teachCnt;
    /* 0x24 */ signed short cursolInit;
    /* 0x26 */ signed short cursolOff;
    /* 0x28 */ signed short fade;
    /* 0x2A */ signed short bgCol;
    /* 0x2C */ signed short faceNum;
    /* 0x30 */ ccTscb* tscb;
    /* 0x34 */ int alpha;
    /* 0x38 */ int kanjiAlpha;
    /* 0x3C */ int targetAlpha;
    /* 0x40 */ int panelAlpha;
    /* 0x44 */ int bgAlpha;
    /* 0x48 */ int mapAlpha;
    /* 0x4C */ int cursolAlpha;
    /* 0x50 */ int drainAlpha;
    /* 0x54 */ ccChar* cursolTarget;
    /* 0x58 */ ccLayer* menuLayer;
    /* 0x5C */ ccMenuWindow* menuWindow;
    /* 0x60 */ ccMenuWindow* menuWindowPr;
    /* 0x64 */ ccSprite* menuWindowA;
    /* 0x68 */ ccSprite* eneLife;
    /* 0x6C */ ccSprite* targetCursol;
    /* 0x70 */ ccKanji* menuKanji;
    /* 0x74 */ ccKanji* menuKanjiPr;
    /* 0x78 */ ccKanji* nameKanji;
    /* 0x7C */ ccKanji* nameKanjiPr;
    /* 0x80 */ ccKanji* settingKanji[8];
    /* 0xA0 */ signed short settingKanjiSend[8];
    /* 0xB0 */ ccFont* menuFont;
    /* 0xB4 */ ccFont* flyFont;
    /* 0xB8 */ ccScFade* menuFade;
    /* 0xBC */ ccSprite* menuFace[4];
    /* 0xCC */ ccSprite* menuIcon;
    /* 0xD0 */ ccSprite* itemIcon;
    /* 0xD4 */ ccSprite* conIcon;
    /* 0xD8 */ ccSprite* menuBg;
    /* 0xDC */ ccSprite* menuDrain;
    /* 0xE0 */ ccSprite* menuProtect;
    /* 0xE4 */ ccSprite* menuMask;
    /* 0xE8 */ ccNoiz* menuNoiz;
    /* 0xEC */ int reverseHead;
    /* 0xF0 */ signed short streamFlag;
    /* 0xF2 */ signed short streamNum;
    /* 0xF4 */ signed short plAttack;
    /* 0xF6 */ signed short talkNum;
    /* 0xF8 */ signed short firstTime;
    /* 0xFA */ signed short talkTradeFlag;
    /* 0xFC */ signed short talkLoopCnt;
    /* 0xFE */ signed short forbid;
    /* 0x100 */ signed short forbidChatExcept;
    /* 0x102 */ signed short targetForbid;
    /* 0x104 */ signed short interNoiz;
    /* 0x106 */ signed short chatMember;
    /* 0x108 */ signed short chatAction;
    /* 0x10A */ signed short chatSkill;
    /* 0x10C */ signed short equipSpcNum;
    /* 0x10E */ signed short chatEquipStatus[2];
    /* 0x112 */ ccEquipment chatEquip[2];
    /* 0x12A */ signed short mailCnt;
    // Adult grunties counted when the menu opens in town
    /* 0x12C */ signed short pgAdultCnt;
    /* 0x12E */ signed short protect[12];
    /* 0x146 */ signed short protectCnt[12];
    /* 0x160 */ ccChar* protectChar[12];
    /* 0x190 */ int temp[8];
    std::vector<int> drainItem; // reward slots: the target, then one per extra drained enemy
    /* 0x1F4 */ int drainItemCnt;
    std::vector<ccChar*> subTarget;
    std::vector<ccChar*> hudTargets;
    std::vector<ccChar*> menuTargets;
    std::vector<ccItemList> importantItems;
    ccChar* dummyTarget;
    // Set while an idol is used from the menu; party chat commands wait for it
    int idolUse;
    int itemNum;
    int trapNum;
    bool merchantCamera = false;
    bool closingRequested = false;
    int closeTries = 0;
    int closeWait = 0;
    bool mailNotice = false;

    ccMenuCtrl();
    ~ccMenuCtrl();
    void InitMenuList();
    void Disp();
    void SetPanelBure(int id, short bure);
    void ExceptionDisp();
    void ConditionIconDisp(ccChar* cmnd, float x, float y, int a);
    void FacePanelDisp(float x, float y, int a, int cnum, int id, int hp, int mhp, int sp, int msp, int fcol, int fcol2);
    void LevelDisp(float x, float y, int cnum, int wf);
    void ParameterDisp(float x, float y, ccBattleAbility* btr, ccBattleAbility* bto, ccAttribute* atr, ccAttribute* ato, ccTolerance* tor, ccTolerance* too);
    void SkillDisp(float x, float y, short* sklist);
    void BeffDisp(float x, float y, ccCondition* cono, ccCondition* con);
    void BeffDisp(float x, float y, ccBattleEffect* cono, ccBattleEffect* con);
    void StillOff();
    void StillOn();
    void OpenMenu(int t);
    void OpenMenuNWD(int t);
    void CloseMenu();
    void CloseMenuDisp();
    void ChangeMenu();
    void ChangeMenu(int m);
    int CheckMenuType();
    int Select(int pn, int lim, int af);
    int SelectScr(int pn, int lim, int ofs);
    int SelectXY(int x0, int x1, int y0, int y1, int lim, int xs, int ys);
    void SetMenuFace(int code);
    void SetMerchantCamera();
    void SetFountainCamera();
    void SetProtect(int pn, ccChar* c);
    void SetSkillList(int sid, int ca, short* sklist, int flag);
    void SetItemList(int sid, int ca, ccItemList* itlist, int flag);
    void SetImportantItemList(int page, bool updateSelection);
    void SetPlItemList(int ca, std::span<ccItemList> itlist, int flag);
    int AddSpcItem(ccChar* spc, int ca, int id, int num, int tf);
    void AddSpcItemSub(ccChar* spc, int ca, int id, int num);
    void SystemMenu();
    void ChatMenu();
    void ChatMenuDisp();
    void ChatMenu1();
    void ChatMenu2();
    void ChatMenu3();
    void DrawTargetNames();
    void SkillMenu();
    void SkillMenuDisp();
    void ItemMenu();
    void ItemMenuDisp();
    void ImportantItemMenu();
    void ImportantItemMenuDisp();
    void ThrowItemMenu();
    void ThrowItemMenuDisp();
    void TargetMenu();
    void DataDrainMenu();
    void DataDrainSubMenu();
    void StreamMenu();
    void StatusMenu();
    void StatusMenuDisp();
    void EquipmentMenu();
    void EquipmentMenuDisp();
    void EquipStatusMenu();
    void EquipStatusMenuDisp();
    void PartyMenu();
    void PartyInMenu();
    void PartyInMenuDisp();
    void PartyOutMenu();
    void PartyDisbandMenu();
    void GateoutMenu();
    void LogoutMenu();
    void ControllerMenu();
    void ControllerMenuDisp();
    void VibrationMenu();
    void VibrationMenuDisp();
    void ScreenMenu();
    void ScreenMenuDisp();
    void SoundMenu();
    void SoundMenuDisp();
    void ResetMenu();
    void DataDrainDemoMenu();
    void DataDrainDemoMenuDisp();
    void VoiceMenu();
    void VoiceMenuDisp();
    void StrwinMenu();
    void StrwinMenuDisp();
    void SpcMenu();
    void PcMenu();
    void NpcMenu();
    void VenderMenu();
    void RecorderMenu();
    void FairyshopMenu();
    void BreederMenu();
    void GetItemMenu();
    int AreaItem(int in, int ltype);
    void ReplaceItemMenu();
    void ItemStatusMenu();
    void ItemStatusMenuDisp();
    void ItemBoxMenu();
    void TrapBoxMenu();
    void SymbolMenu();
    void VirusMenu();
    void ItemObjMenu();
    void TrapObjMenu();
    void ItemIdolMenu();
    void TimeIdolMenu();
    void FountainMenu();
    void FountainMenu2();
    void FountainMenu3();
    void FountainMenuDisp2();
    void FountainMenuDisp3();
    void FoodMenu();
    void NorainuMenu();
    void OtonainuMenu();
    void InuMenu();
    void InuMenuDisp();
    void BreedingMenu();
    void BreedingMenuDisp();
    void TalkMenu();
    void TradeMenu();
    void TradeSubMenu();
    void TradeMenuDisp();
    void PresentMenu();
    void PresentMenuDisp();
    void SellMenu();
    void SellMenuDisp();
    void BuyMenu();
    void BuyMenuDisp();
    void RecordMenu();
    void RecordMenuDisp();
    void ItemDepositMenu();
    void ItemDepositMenuDisp();
    void ItemDrawMenu();
    void ItemDrawMenuDisp();
    void GateMenu();
    void GtRandomMenu();
    void GtNewMenu();
    void GtNewMenuDisp();
    void GtListMenu();
    void GtListMenuDisp();
    void GtRecordMenu();
    void GtRecordMenuDisp();
    void GtTownMenu();
    void GtTownMenuDisp();
    void GtHackMenu();
    void GtHackMenuDisp();
    void PersonalMenuT();
    void PartyMenuT();
    void PartyInMenuT();
    void GateMenuT();
    void GtNewMenuT();
    void PersonalMenuTS();
    void SkillMenuT();
    void TargetMenuT();
    void ChatMenuT();
    void ItemBoxMenuT();
    void TransFieldMenu();
    void AreaInfoMenu();
    // Grunty race entry and records, the item registry and its NPC
    void GusoRaceMenu();
    void GusoRaceMenuDisp();
    void GusoRecordMenu();
    void GusoRecordMenuDisp();
    void RegistNpcMenu();
    void RegistMenu();
    void RegistMenuDisp();

    void BackMenu();

    void SetMenuForbid(short f)
    {
        forbid = f;
    }

    void RequestStreamMenu(int n, int flag)
    {
        streamNum = n;
        streamFlag = flag;
        openReqNum = kMenuOpenNoWindow | kMenuStream;
        mode = 0;
        firstTime = 1;
    }

    ccLayer* GetMenuLayer()
    {
        return menuLayer;
    }

    ccScFade* GetMenuFade()
    {
        return menuFade;
    }
}; /* size 0x238 */

extern ccMenuCtrl* ccMenu;

void ccOpenGameOverMenu();

int ccGetNowMaxColor(int n, int m);
int ccGetParamColor(int n0, int n1);

void ccThMenu(void* data);

inline void SetPlAttack(short f, ccMenuCtrl* m)
{
    m->plAttack = f;
}

inline void SetForbid(short f, ccMenuCtrl* m)
{
    m->forbid = f;
}

inline void SetPanelStatus(ccMenuCtrl* m, short st)
{
    m->panelStatus = st;
}

inline void SetPanelStatus(short st, ccMenuCtrl* m)
{
    m->panelStatus = st;
}

inline void SetMapStatus(short st, ccMenuCtrl* m)
{
    m->mapStatus = st;
}

#endif
