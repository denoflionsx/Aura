#ifndef DTMENU_H
#define DTMENU_H

#include "source/menuwin.h"

// Desktop menu screens; each is a row of dtMenuElementData in dtmenu.cpp, in this order.
enum DtMenuId : int {
    kDtMenuOption,
    kDtMenuTitleOption,
    kDtMenuController,
    kDtMenuVibration,
    kDtMenuScreen,
    kDtMenuSound,
    kDtMenuReset,
    kDtMenuFade,
    kDtMenuSaveSelect,
    kDtMenuSave,
    kDtMenuVoice,
    kDtMenuStrwin,
    kDtMenuIdle,
    // The port's pages after the game's (dtmenu.cpp, PortMenu)
    kDtMenuPcDisplay,
    kDtMenuPcGame,
    kDtMenuPcData,
    kDtMenuPcMods,
    kDtMenuPcWorld,
    kDtMenuPcUpdates,
    kDtMenuPcSettings,
    kDtMenuPcArchipelago,
    kDtMenuCount,
};

class ccFont;
class ccKanji;
class ccLayer;
class ccScFade;
class ccSprite;
class ccTscb;

class ccMenuElement {
public:
    /* 0x00 */ const char* str;
    /* 0x04 */ const char* strT;
    /* 0x08 */ signed short* data;
}; /* size 0xC */

class ccMenuList {
public:
    /* 0x00 */ ccMenuElement* element;
    /* 0x04 */ signed short* data;
    /* 0x08 */ signed short prev;
    /* 0x0A */ signed short select;
    /* 0x0C */ signed short page;
    /* 0x0E */ signed short pageNum;
    /* 0x10 */ signed short index;
    /* 0x12 */ signed short disp;
    /* 0x14 */ signed short x;
    /* 0x16 */ signed short y;
    /* 0x18 */ signed short sx;
    /* 0x1A */ signed short sy;
    /* 0x1C */ signed short dy;
    /* 0x1E */ signed short my;

    ccMenuList();
}; /* size 0x20 */

class ccDtMenu {
public:
    /* 0x00 */ signed short menu;
    /* 0x02 */ signed short menuNext;
    /* 0x04 */ signed short menuStatus;
    /* 0x06 */ signed short openReqNum;
    /* 0x08 */ signed short still;
    /* 0x0A */ signed short proccess;
    /* 0x0C */ signed short waitCount;
    /* 0x0E */ signed short exceptionDisp;
    /* 0x10 */ signed short externFlag;
    /* 0x12 */ signed short noiz;
    /* 0x14 */ signed short fade;
    /* 0x16 */ signed short forbid;
    /* 0x18 */ signed short dispFlag;
    /* 0x1C */ int alpha;
    /* 0x20 */ ccLayer* menuLayer;
    /* 0x24 */ ccMenuWindow* menuWindow;
    /* 0x28 */ ccSprite* menuWindowA;
    /* 0x2C */ ccKanji* menuKanji;
    /* 0x30 */ ccKanji* settingKanji[4];
    /* 0x40 */ ccFont* menuFont;
    /* 0x44 */ ccScFade* menuFade;
    /* 0x48 */ ccSprite* menuMask;
    /* 0x4C */ ccNoiz* menuNoiz;
    ccMenuList menuListDt[kDtMenuCount];
    /* 0x210 */ ccTscb* tscb;
    /* 0x214 */ int temp[8];

    void SetDispFlag(short f);
    int CheckMenuType();
    ccDtMenu();
    ~ccDtMenu();
    void InitMenuList();
    void StillOff();
    void Select(int a, int flag);
    void SelectXY(int xmin, int xmax, int ymin, int ymax, int flag, int dx, int dy);
    void OpenMenu(short n);
    void FadeMenu();
    void SystemMenu();
    void ResetMenu();
    void SaveMenu();
    void ScreenMenu();
    void VoiceMenu();
    void StrwinMenu();
    void VibrationMenu();
    void SaveSelMenu();
    void SoundMenu();
    void ControllerMenu();
    void Disp();
    void ExceptionDisp();
    void ControllerMenuDisp();
    void VibrationMenuDisp();
    void ScreenMenuDisp();
    void SoundMenuDisp();
    void SaveMenuDisp();
    void VoiceMenuDisp();
    void StrwinMenuDisp();
    void PortMenu(); // (PC: the port's own pages, docs/desktop.md)
    void PortMenuDisp();
    int GetOpenReqNum()
    {
        return openReqNum;
    }
}; /* size 0x234 */

extern ccDtMenu* dtMenu;

void ccThDtMenu(void* data);

#define INIT_MENU_LIST_ENTRY(list, entry)                                                                                                                                \
    do {                                                                                                                                                                 \
        (list).element = &(entry);                                                                                                                                       \
        (list).data = (entry).data;                                                                                                                                      \
        (list).disp = *(list).data++;                                                                                                                                    \
        (list).x = *(list).data++;                                                                                                                                       \
        (list).y = *(list).data++;                                                                                                                                       \
    } while (0)

#endif
