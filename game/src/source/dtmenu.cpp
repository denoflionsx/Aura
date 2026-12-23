#include "pc_loc.h"
#include "imoq/text.h"
#include "pc_language.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/constants.h"
#include "source/dtmenu.h"
#include "source/event.h"
#include "source/filelib.h"
#include "source/menumsg.h"
#include "source/menuwin.h"
#include "source/message.h"
#include "source/mother.h"
#include "source/sdmng.h"
#include "source/sndlib.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include <array>
#include <iterator>

#include "pc_input.h"
#include "pc_desktop.h" // (the port's own pages)
#include "stdio.h"
#include "string.h"

// The settings menu with the mouse: its rows (each page's lines, measured as drawn) take the cursor
// from the mouse, a click on one is OK for it (Select), the right button is Cancel; on the sound
// page a click on a bar sets that volume there, and a click on an output choice takes it.
static PcHitItems<16> pc_dt_rows;
static PcHitItems<3> pc_dt_bars;
static PcHitItems<2> pc_dt_outputs; // (the sound page's two output choices)
#define PC_DT_ROW(k, call)                                                                                                                                               \
    do {                                                                                                                                                                 \
        pc_dt_rows.Begin();                                                                                                                                              \
        call;                                                                                                                                                            \
        pc_dt_rows.End(k);                                                                                                                                               \
    } while (0)
#define PC_DT_BAR(k, call)                                                                                                                                               \
    do {                                                                                                                                                                 \
        pc_dt_bars.Begin();                                                                                                                                              \
        call;                                                                                                                                                            \
        pc_dt_bars.End(k);                                                                                                                                               \
    } while (0)
#define PC_DT_OUT(k, call)                                                                                                                                               \
    do {                                                                                                                                                                 \
        pc_dt_outputs.Begin();                                                                                                                                           \
        call;                                                                                                                                                            \
        pc_dt_outputs.End(k);                                                                                                                                            \
    } while (0)

ccDtMenu* dtMenu;

static void ccThControllerMenu(ccTscb* tscb);

static inline void SetScreenOffset(ccSaveData* sd, int x, int y)
{
    sd->screenX = x;
    sd->screenY = y;
}

static inline void SetThreadParam(ccTscb* t, int p)
{
    t->param[0] = p;
}

static inline ccMenuList* CurList(ccDtMenu* m)
{
    return &m->menuListDt[m->menu];
}

static inline const char* NextName(ccDtMenu* m, short*& d)
{
    ccMenuList* l = &m->menuListDt[*d];

    d++;
    return l->element->str;
}

// Layout: disp type, width, item count, then item pages
// (and PC Settings, 19: the port's own pages, 13 on: Display, Game, Data, Updates (18) from it,
// Mods (16) from Data, The World's sign-in (17) from its icon. One entry: the menu's text holds
// eight lines.)
static signed short defOptionMenu[11] = { 7, 9, 8, 2, 3, 4, 5, 10, 11, 19, 6 };
static signed short defTitleOptionMenu[10] = { 5, 9, 7, 2, 3, 4, 5, 10, 11, 19 };
static signed short defDialogMenu[5] = { 11, 6, 2, -1, -1 };
static signed short defNothingMenu[3] = { 4, 0, 0 };
static ccMenuElement dtMenuElementData[] = {
    { "Options", "OPTION", defOptionMenu },
    { "Options", 0, defTitleOptionMenu },
    { "Controller", 0, defNothingMenu },
    { "Vibrate", 0, defNothingMenu },
    { "Adjust Screen", 0, defNothingMenu },
    { "Sound", 0, defNothingMenu },
    { "Title Screen", 0, defDialogMenu },
    { "\x83\x74\x83\x46\x81\x5B\x83\x68", 0, defNothingMenu },
    { "\x83\x5A\x81\x5B\x83\x75\x91\x49\x91\xF0", 0, defDialogMenu },
    { "\x83\x5A\x81\x5B\x83\x75", 0, defNothingMenu },
    { "Voiceover", 0, defNothingMenu },
    { "Movie Text", 0, defNothingMenu },
    { 0, 0, defNothingMenu },
    { "Display", "DISPLAY", defNothingMenu }, // (PC: the port's pages, PortMenu)
    { "Game", "GAME", defNothingMenu },
    { "Data", "DATA", defNothingMenu },
    { "Mods", "MODS", defNothingMenu },
    { "The World", "THE WORLD", defNothingMenu }, // (opened by The World's icon: its sign-in, desktopMode.cpp)
    { "Updates", "UPDATES", defNothingMenu },
    { "PC Settings", "PC SETTINGS", defNothingMenu },
};
static_assert(std::size(dtMenuElementData) == kDtMenuCount);
static void ccThDtMenuDelete(void* p)
{
    delete (ccDtMenu*)p;
    dtMenu = 0;
}

static void ccThDtMenuDeleteInstant(void* p)
{
    if (((ccDtMenu*)p)->still) {
        ((ccDtMenu*)p)->StillOff();
    }
}

static ccFileList flContMenu = { 5, "XCONTROL.CCS" };

// scePadGetState's result; 0 is a disconnected pad
float PC_CardNameWidth(); // (menu.cpp)

static inline int PadConnected(ccPad* pad)
{
    int ret = pad->status == 0 ? 0 : 1;
    return ret;
}

ccDtMenu::ccDtMenu()
{
    int i;

    menuNext = menu = -1;
    menuStatus = 0;
    proccess = 0;
    waitCount = 0;
    externFlag = 0;
    openReqNum = -1;
    still = 0;
    alpha = 0;
    noiz = 0;
    fade = -1;
    forbid = 0;
    dispFlag = 1;
    menuLayer = new ccLayer(0xF2, 0);
    ccLayer::active = menuLayer;
    {
        ccLayer* layer = menuLayer;
        float origin = 0.0f;
        float width = 512.0f;
        float height = 384.0f;
        float centerX = 256.0f;
        float centerY = 192.0f;
        float scaleX = 1.0f;

        layer->SetFrame(origin, origin, width, height, centerX, centerY, scaleX, 0.85714287f);
    }

    ccInitMenuWindow(menuLayer);
    menuWindow = new ccMenuWindow;
    menuWindow->SetPrim(0xC0, 0);
    menuWindow->SetDrawLayer(menuLayer);
    menuWindowA = new ccSprite;
    menuWindowA->SetPrim(0x30, 0);
    menuWindowA->CopyTex(menuWin);
    menuWindowA->SetDrawLayer(menuLayer);
    SetAlphaBlendType(menuWindowA, 1);
    menuKanji = new ccKanji(3, 0x18);
    menuKanji->SetDrawLayer(menuLayer);
    for (i = 0; i < std::ssize(settingKanji); i++) {
        settingKanji[i] = new ccKanji(3, 0x20);
        settingKanji[i]->SetDrawLayer(menuLayer);
    }

    menuFont = new ccFont;
    menuFont->SetPrim(0x140, 0);
    menuFont->CopyTex(fontTex);
    menuFont->SetDrawLayer(menuLayer);
    menuFade = new ccScFade;
    menuFade->SetDrawLayer(menuLayer);
    menuMask = new ccSprite;
    menuMask->SetPrim(0x40, 0);
    menuMask->SetDrawLayer(menuLayer);
    menuNoiz = new ccNoiz;
    ccMsg = new ccMessage;
    ccMsg->layer = menuLayer;
    InitMenuList();
}

static void PC_DtPortTextFree(ccDtMenu* menu);

ccDtMenu::~ccDtMenu()
{
    int i;

    PC_DtPortTextFree(this); // (before the layer they draw in)
    delete ccMsg;
    delete menuNoiz;
    delete menuMask;
    delete menuFade;
    delete menuFont;
    for (i = 0; i < std::ssize(settingKanji); i++) {
        delete settingKanji[i];
    }

    delete menuKanji;
    delete menuWindowA;
    delete menuWindow;
    delete menuWin;
    delete menuLayer;
}

void PC_UpdateDesktopLabels()
{
    static const auto originals = std::to_array(dtMenuElementData);
    // PC: the port's pages, translated (pc_loc.h). Untranslated: as they are, or as a mod's TEXT made them.
    static const struct {
        int at;
        PC_LocText str, strT;
    } kPages[] = {
        { 13, TRGN("options.display", "Display"), TRGN("options.title_display", "DISPLAY") },
        { 14, TRGN("options.game", "Game"), TRGN("options.title_game", "GAME") },
        { 15, TRGN("options.data", "Data"), TRGN("options.title_data", "DATA") },
        { 16, TRGN("options.mods", "Mods"), TRGN("options.title_mods", "MODS") },
        { 17, TRGN("options.the_world", "The World"), TRGN("options.title_the_world", "THE WORLD") },
        { 18, TRGN("options.updates", "Updates"), TRGN("options.title_updates", "UPDATES") },
        { 19, TRGN("options.pc_settings", "PC Settings"), TRGN("options.title_pc_settings", "PC SETTINGS") },
    };

    for (const auto& p : kPages) {
        auto& entry = dtMenuElementData[p.at];
        const char* label = PC_LocGameText(p.str);
        const char* title = PC_LocGameText(p.strT);
        entry.str = label == p.str.text ? originals[p.at].str : const_cast<char*>(label);
        entry.strT = title == p.strT.text ? originals[p.at].strT : const_cast<char*>(title);
    }
}

void ccDtMenu::InitMenuList()
{
    for (int i = 0; i < kDtMenuCount; i++) {
        INIT_MENU_LIST_ENTRY(menuListDt[i], dtMenuElementData[i]);
    }
}

void ccDtMenu::Disp()
{
    // menu is -1 while closed, its alpha 0, so ml isn't read then; the same address without
    // indexing the array out of its bounds.
    ccMenuList* ml = (ccMenuList*)((char*)menuListDt + menu * (int)sizeof(ccMenuList));
    int i;
    int x = 0;
    int y = 0;
    int w = 0;
    const char* str;

    font = menuFont;
    if (PC_IsFixedTick()) {
        switch (menuStatus) {
        case 0:
            alpha = 0;
            break;
        case 1:
            alpha += 12;
            if (alpha >= 128) {
                alpha = 128;
                menuStatus = 2;
            }
            break;
        case 2:
            alpha = 128;
            break;
        case 3:
            alpha -= 14;
            if (alpha <= 0) {
                alpha = 0;
                menuStatus = 0;
            }
            break;
        }
    }

    menuWindow->SetAlpha(alpha);
    menuWindow->SetType(1);
    if (exceptionDisp) {
        ExceptionDisp();
    }

    if (alpha) {
        switch (ml->disp) {
        case 4:
            break;
        case 5:
            x = 0xC1;
            y = 0x98;
            if (game->status == 1) {
                y += 12;
            }

            w = ml->x;
            break;
        case 7:
            x = 0xC1;
            y = 0x98;
            w = ml->x;
            menuWindow->SetPos(179.0f, 136.0f);
            str = ml->element->strT;
            menuWindow->DispSquare(ml->x, ml->y, str);
            break;
        case 11:
            x = 0xD6;
            y = 0x108;
            w = ml->x;
            menuWindow->SetPos(200.0f, 248.0f);
            menuWindow->DispSquare(PC_Loc(ml->x, 14, 13, 12, 13), ml->y, 0);
            break;
        }

        if (ml->disp != 4) {
            menuKanji->SetClm(16, 0, 0, 1);
            for (i = 0; i < ml->y; i++) {
                menuKanji->SetColor(7);
                if (ml->select == i) {
                    if (ml->disp != 5) {
                        menuWindow->DispSelectCursol(x - 14, y + i * 20, w, ml->select, alpha, 3);
                    }

                    if (game->status == 1) {
                        menuKanji->SetColor(20);
                    }
                }

                menuKanji->SetAlpha(alpha);
                if (game->status == 1) {
                    menuKanji->SetPos(x, y + i * 24);
                }
                else if (ml->disp == 10) {
                    menuKanji->SetPos(x + 14, y + i * 20);
                }
                else {
                    menuKanji->SetPos(x, y + i * 20);
                }

                PC_DT_ROW(i, menuKanji->MakePacket(i, 1));
            }
        }
    }

    ccMsg->Disp();
    menuKanji->SendPacket();
    for (i = 0; i < std::ssize(settingKanji); i++) {
        settingKanji[i]->SendPacket();
    }

    menuFont->SendPacket();
    menuWindowA->SendPacket();
    menuWindow->SendPacket();
    menuMask->SendPacket();
    menuWin->Trans();
    menuFade->SendPacket();
    menuNoiz->Draw();
    font = fontDef;
}

void ccDtMenu::ExceptionDisp()
{
    switch (menu) {
    case kDtMenuController:
        ControllerMenuDisp();
        break;
    case kDtMenuVibration:
        VibrationMenuDisp();
        break;
    case kDtMenuScreen:
        ScreenMenuDisp();
        break;
    case kDtMenuSound:
        SoundMenuDisp();
        break;
    case kDtMenuSave:
        SaveMenuDisp();
        break;
    case kDtMenuVoice:
        VoiceMenuDisp();
        break;
    case kDtMenuStrwin:
        StrwinMenuDisp();
        break;
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
        PortMenuDisp();
        break;
    }
}

void ccDtMenu::StillOff()
{
    still = 0;
    fontOnFlip();
    menuLayer->OnFlipExcept();
}

void ccDtMenu::OpenMenu(short n)
{
    openReqNum = -1;
    menu = menuNext = n;
    menuListDt[menu].prev = -1;
    menuStatus = 1;
    proccess = 0;
    waitCount = 0;
    if (game->GetStatus() != 1) {
        if (!still) {
            ccSleepAllThread();
            still = 1;
            fontOffFlip();
            menuLayer->OffFlipExcept();
            DecFlip(menuNoiz->noizLayer);
            DecFlip(&ccSys->stillLayer);
            DecFlip(game->layer);
        }

        if (menu != kDtMenuFade) {
            ccSeOn(0x10);
        }
    }

    menuWindow->InitCursol(0);
    externFlag = 0;
}

int ccDtMenu::CheckMenuType()
{
    return menu != menuNext ? 12 : menu;
}

// Flag bit 1: clamp instead of wrap
void ccDtMenu::Select(int a, int flag)
{
    ccMenuList* ml = &menuListDt[menu];

    if (ml->y > 0) {
        float x, y;
        int n = PC_PointerMoved(&x, &y) ? pc_dt_rows.At(x, y) : -1;
        int ok = 0;
        if (PC_PointerClicked(&x, &y)) {
            int c = pc_dt_rows.At(x, y);
            if (menu == 5) { // the sound page (SoundMenu's temp: three volumes 0-32, the output 0-1)
                int bar = pc_dt_bars.At(x, y), out = pc_dt_outputs.At(x, y);
                if (bar >= 0) {
                    float f = (x - pc_dt_bars.box[bar][0]) / (pc_dt_bars.box[bar][2] - pc_dt_bars.box[bar][0]);
                    int v = (int)(f * 32.0f + 0.5f);
                    c = bar;
                    temp[bar] = v < 0 ? 0 : v > 32 ? 32 : v;
                }
                else if (out >= 0) {
                    c = 3;
                    temp[3] = out;
                }
                if (bar >= 0 || out >= 0) {
                    ccSeOn(0x11);
                    saveData->mainVol = temp[0] * 256 / 32;
                    saveData->bgmVol = temp[1] * 256 / 32;
                    saveData->seVol = temp[2] * 256 / 32;
                    saveData->output = temp[3];
                    saveData->SetSoundEnv();
                }
            }
            else if (c >= 0) {
                ok = 1;
            }
            if (c >= 0) {
                n = c;
            }
        }
        if (n >= 0 && n < ml->y && n != ml->select) {
            ml->select = n;
            ccSeOn(0x11);
        }
        if (ok) {
            PC_PadPress(saveData->assignPADok);
        }
    }
    if (PC_PointerBack()) {
        PC_PadPress(saveData->assignPADcancel);
    }
    if (ml->y > 0) {
        if (ccSys->pad[0].repeat & 0x1000) {
            ml->select--;
            ccSeOn(0x11);
        }
        else if (ccSys->pad[0].repeat & 0x4000) {
            ml->select++;
            ccSeOn(0x11);
        }

        if (ml->select < 0) {
            if (flag & 2) {
                ml->select = 0;
            }
            else {
                ml->select = ml->y - 1;
            }
        }
        else if (ml->select >= ml->y) {
            if (flag & 2) {
                ml->select = ml->y - 1;
            }
            else {
                ml->select = 0;
            }
        }
    }
}

// Flag bit 0 clamps x, bit 1 clamps y, instead of wrapping
void ccDtMenu::SelectXY(int xmin, int xmax, int ymin, int ymax, int flag, int dx, int dy)
{
    ccMenuList* ml = &menuListDt[menu];

    if (ccSys->pad[0].repeat & 0x4000) {
        ccSeOn(0x11);
        ml->sy += dy;
        if (ml->sy > ymax) {
            if (flag & 2) {
                ml->sy = ymax;
            }
            else {
                ml->sy = ymin;
            }
        }
    }
    else if (ccSys->pad[0].repeat & 0x1000) {
        ccSeOn(0x11);
        ml->sy -= dy;
        if (ml->sy < ymin) {
            if (flag & 2) {
                ml->sy = ymin;
            }
            else {
                ml->sy = ymax;
            }
        }
    }

    if (ccSys->pad[0].repeat & 0x2000) {
        ccSeOn(0x11);
        ml->sx += dx;
        if (ml->sx > xmax) {
            if (flag & 1) {
                ml->sx = xmax;
            }
            else {
                ml->sx = xmin;
            }
        }
    }
    else if (ccSys->pad[0].repeat & 0x8000) {
        ccSeOn(0x11);
        ml->sx -= dx;
        if (ml->sx < xmin) {
            if (flag & 1) {
                ml->sx = xmin;
            }
            else {
                ml->sx = xmax;
            }
        }
    }
}

// Switches pages once the old one has closed
static inline void ChangeMenu()
{
    if (dtMenu->CheckMenuType() == 12) {
        ccDtMenu* m = dtMenu;
        if (m->menuStatus == 0) {
            m->menu = m->menuNext;
            if (m->menu != -1) {
                m->menuStatus = 1;
            }
        }

        m->menuWindow->InitCursol(1);
    }
}

void ccThDtMenu(void* data)
{
    ccTscb* tscb = (ccTscb*)data;

    tscb->name = "DT MENU";
    tscb->mask |= 2;
    dtMenu = new ccDtMenu;
    SetDeleteFunc(tscb, ccThDtMenuDelete, dtMenu);
    SetInstantFunc(tscb, ccThDtMenuDeleteInstant, dtMenu);
    while (1) {
        tscb->Breath(1);
        if (dtMenu->openReqNum >= 0) {
            dtMenu->OpenMenu(dtMenu->GetOpenReqNum());
        }

        ChangeMenu();
        switch (dtMenu->CheckMenuType()) {
        case -1:
            if (game->enableReset && game->GetStatus() != 1 && (ccSys->pad[0].push & SCE_PADstart) && !dtMenu->forbid && eventMng->CheckOperate(11, 0)
                && eventMng->CheckOperate(0x1C, 0)) {
                dtMenu->OpenMenu(kDtMenuOption);
            }
            break;
        case kDtMenuOption:
            dtMenu->SystemMenu();
            break;
        case kDtMenuTitleOption:
            dtMenu->SystemMenu();
            break;
        case kDtMenuController:
            dtMenu->ControllerMenu();
            break;
        case kDtMenuVibration:
            dtMenu->VibrationMenu();
            break;
        case kDtMenuScreen:
            dtMenu->ScreenMenu();
            break;
        case kDtMenuSound:
            dtMenu->SoundMenu();
            break;
        case kDtMenuReset:
            dtMenu->ResetMenu();
            break;
        case kDtMenuVoice:
            dtMenu->VoiceMenu();
            break;
        case kDtMenuStrwin:
            dtMenu->StrwinMenu();
            break;
        case kDtMenuFade:
            dtMenu->FadeMenu();
            break;
        case kDtMenuSaveSelect:
            dtMenu->SaveSelMenu();
            break;
        case kDtMenuSave:
            dtMenu->SaveMenu();
            break;
        case kDtMenuIdle:
            break;
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            dtMenu->PortMenu();
            break;
        }

        if (dtMenu->dispFlag) {
            dtMenu->Disp();
        }
    }
}

void ccDtMenu::SystemMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    char str[385];
    short* data;
    short n;
    int i;
    int key;

    switch (proccess) {
    case 0:
        data = CurList(this)->data;
        n = CurList(this)->y;
        str[0] = 0;
        for (i = 0; i < n; i++) {
            ccKanjiStrcat(str, NextName(this, data), 16);
        }

        menuKanji->Extract(str);
        if (game->GetStatus() != 1) {
            if (fade == -1) {
                fade = menuFade->EntryFade(6, 0, 0x60000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
            }
        }
        else {
            fade = -1;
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
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            menuWindow->InitCursol(1);
            if (fade != -1) {
                menuFade->ContinueFade(fade, 6, 0);
                proccess++;
            }
            else {
                menuNext = -1;
                menuStatus = 3;
                if (still == 1) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    still = 0;
                    fontOnFlip();
                    menuLayer->OnFlipExcept();
                }
            }
        }
        else if (key == saveData->assignPADok) {
            menuWindow->InitCursol(1);
            if ((menuNext = CurList(this)->data[CurList(this)->select]) != -1) {
                menuListDt[menuNext].prev = menu;
                proccess = 0;
                waitCount = 0;
            }

            menuStatus = 3;
        }
        break;
    case 2:
        if (!menuFade->CheckFade(fade)) {
            menuFade->DeleteFade(fade);
            fade = -1;
            menuNext = -1;
            menuStatus = 3;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                still = 0;
                fontOnFlip();
                menuLayer->OnFlipExcept();
            }
        }
        break;
    }
}

void ccDtMenu::ControllerMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;
    const char* m1;

    switch (proccess) {
    case 0:
        exceptionDisp = 0;
        menuStatus = 3;
        str = ctrlMenuStr;
        menuKanji->Extract(str);
        ml->select = saveData->camType;
        ml->index = ml->select;
        ml->x = 6;
        ml->y = 4;
        proccess++;
        break;
    case 1:
        tscb = ccStartThread(ccThControllerMenu, 0x22, 0x800);
        SetThreadParam(tscb, 1);
        for (;;) {
            if (!tscb->param[0]) {
                ccDeleteThread(tscb);
                break;
            }

            Disp();
            ccBreathThread(1);
        }

        ccStream::GetCCSAdrs("xcontrol");
        menuMask->SetTex("xcontrol", "TEX_xcontrol", 1);
        menuStatus = 1;
        exceptionDisp = 1;
        str = ctrlMenuHelp[ml->index];
        m1 = ccKanjiStrSeparate(str, 1);
        ccMsg->ChangeInfo(ccKanjiStrSeparate(str, 0), m1, 0, 0, -1, -1);
        ccMsg->SetDispPos(39.0f, 444.0f);
        proccess++;
        break;
    case 2:
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            menuWindow->InitCursol(1);
            ccMsg->Close();
            menuStatus = 3;
            proccess++;
        }
        else if (key == saveData->assignPADok) {
            menuWindow->InitCursol(1);
            ml->index = ml->select;
            SetCamType(saveData, ml->select);
            setCameraCtrlType(ml->select);
            {
                const char* help = ctrlMenuHelp[ml->index];
                const char* line1 = ccKanjiStrSeparate(help, 1);

                ccMsg->ChangeInfo(ccKanjiStrSeparate(help, 0), line1, 0, 0, -1, -1);
            }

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
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        break;
    }
}

static void ccThControllerMenu(ccTscb* tscb)
{
    tscb->mask |= 2;
    tscb->name = "CONTROLLER LOAD";
    ccLoadFLAddOne(&flContMenu);
    tscb->param[0] = 0;
    for (;;) {
        tscb->Breath(1);
    }
}

void ccDtMenu::ControllerMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    float x;
    float y;
    int i;
    const char* str;

    menuWindow->SetColor(7);
    menuWindow->SetAlpha(alpha);
    x = 39.0f;
    y = 56.0f;
    menuWindow->SetPos(x, y);
    str = ml->element->strT;
    menuWindow->DispSquare(ml->x, ml->y, str);
    menuKanji->SetClm(16, 0, 0, 1);
    y += 16.0f;
    for (i = 0; i < ml->y; i++) {
        if (game->status == 1) {
            if (ml->select == i) {
                menuKanji->SetColor(20);
            }
            else {
                menuKanji->SetColor(7);
            }
        }
        else {
            if (ml->select == i) {
                menuWindow->DispSelectCursol(x, y + i * 20, ml->x, ml->select, alpha, 3);
            }

            // Highlight the current layout
            if (ml->index == i) {
                menuKanji->SetColor(6);
            }
            else {
                menuKanji->SetColor(7);
            }
        }

        menuKanji->SetAlpha(alpha);
        menuKanji->SetPos(14.0f + x, y + i * 20);
        PC_DT_ROW(i, menuKanji->MakePacket(i, 1));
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

    // Camera-type button arrows; ctrl 0x40/0x20 flip them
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

void ccDtMenu::VibrationMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;

    switch (proccess) {
    case 0:
        str = dialogOnOff;
        menuKanji->Extract(str);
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
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            menuWindow->InitCursol(1);
            ccMsg->Close();
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        else if (key == saveData->assignPADok) {
            menuWindow->InitCursol(1);

            // Short rumble as feedback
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
        }
        break;
    }
}

void ccDtMenu::VibrationMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int w = ml->x;
    int i;

    menuWindow->SetPos(200.0f, 248.0f);
    menuWindow->DispSquare(ml->x, ml->y, 0);
    menuKanji->SetClm(16, 0, 0, 1);
    for (i = 0; i < ml->y; i++) {
        if (game->status == 1) {
            if (ml->select == i) {
                menuKanji->SetColor(20);
            }
            else {
                menuKanji->SetColor(7);
            }
        }
        else {
            if (ml->select == i) {
                float x = 200.0f;

                menuWindow->DispSelectCursol(x, i * 20 + 264, w, ml->select, alpha, 3);
            }

            // Highlight the current setting
            if (i == 0) {
                if (saveData->vibration) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
            else {
                if (!saveData->vibration) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
        }

        menuKanji->SetAlpha(alpha);
        menuKanji->SetPos(214.0f, i * 20 + 264);
        PC_DT_ROW(i, menuKanji->MakePacket(i, 1));
    }
}

// Display offset; the cursor is biased by (48, 16)
void ccDtMenu::ScreenMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;

    switch (proccess) {
    case 0:
        ml->sx = saveData->screenX + 48;
        ml->sy = saveData->screenY + 16;
        exceptionDisp = 1;
        waitCount = 0;
        proccess++;
        break;
    case 1:
        waitCount += PC_IsFixedTick();
        waitCount %= 60;
        SelectXY(0, 96, 0, 32, 3, 3, 1);
        ccSys->SetDisplayOffset(ml->sx - 48, ml->sy - 16);
        SetScreenOffset(saveData, ml->sx - 48, ml->sy - 16);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        break;
    }
}

void ccDtMenu::ScreenMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int n;
    float x;
    float y;

    menuWindow->SetType(1);
    menuWindow->SetColor(7);
    menuWindow->SetAlpha(alpha);
    menuWindow->SetPos(200.0f, 188.0f);
    menuWindow->DispSquare(6, 2, 0);
    font = menuFont;
    font->SetColor(7);
    font->SetType(1);
    font->ctrl |= 0x10;
    font->SetAlpha(alpha);
    font->SetPos(216.0f, 204.0f);
    font->MakePacketStr("X :", 0);
    font->MakeSignedNum(3, ml->sx / 3 - 16);
    font->SetPos(216.0f, 224.0f);
    font->MakePacketStr("Y :", 0);
    font->MakeSignedNum(3, ml->sy - 16);
    font = fontDef;
    menuWindowA->SetColor(10);
    n = waitCount;
    if (n > 30) {
        n = 60 - n;
    }

    n = n * 128 / 15;
    n += 16;
    if (alpha < n) {
        n = alpha;
    }

    menuWindowA->SetAlpha(n);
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

// temp[0..2]: main, BGM, SE volume (0-32); temp[3]: output mode
void ccDtMenu::SoundMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int changed;
    int max;
    int key;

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
        Select(0, 0);
        changed = 0;
        if (ccSys->pad[0].repeat & 0x8000) {
            if (temp[ml->select] > 0) {
                temp[ml->select]--;
                if (temp[ml->select] < 0) {
                    temp[ml->select] = 0;
                }

                ccSeOn(0x11);
                changed++;
            }
            else {
                temp[ml->select] = 0;
            }
        }
        else if (ccSys->pad[0].repeat & 0x2000) {
            max = 0;
            switch (ml->select) {
            case 0:
                max = 32;
                break;
            case 1:
                max = 32;
                break;
            case 2:
                max = 32;
                break;
            case 3:
                max = 1;
                break;
            }

            if (temp[ml->select] < max) {
                temp[ml->select]++;
                ccSeOn(0x11);
                changed++;
            }
            else {
                temp[ml->select] = max;
            }
        }

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            menuWindow->InitCursol(1);
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }

        if (changed) {
            saveData->mainVol = temp[0] * 256 / 32;
            saveData->bgmVol = temp[1] * 256 / 32;
            saveData->seVol = temp[2] * 256 / 32;
            saveData->output = temp[3];
            saveData->SetSoundEnv();
        }
        break;
    }
}

// Three volume bars, then mono/stereo
void ccDtMenu::SoundMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    float x;
    float y;

    menuWindow->SetType(1);
    menuWindow->SetColor(7);
    menuWindow->SetAlpha(alpha);
    x = 152.0f;
    y = 96.0f;
    menuWindow->SetPos(x, y);
    menuWindow->DispSquare(12, 10, 0);
    x += 14.0f;
    menuKanji->Extract(soundMenuStr);
    menuKanji->SetClm(16, 0, 0, 1);
    y += 20.0f;
    menuWindow->SetPos(12.0f + x, 16.0f + y);
    PC_DT_BAR(0, menuWindow->DispSlideBar(8, temp[0], 32));
    menuKanji->SetPos(x, y);
    menuKanji->SetColor(7);
    if (ml->select == 0) {
        if (game->status != 1) {
            menuWindow->DispSelectCursol(x - 14.0f, y, 12, ml->select, alpha, 3);
        }
        else {
            menuKanji->SetColor(20);
        }
    }

    menuKanji->SetAlpha(alpha);
    PC_DT_ROW(0, menuKanji->MakePacket(0, 1));
    y += 50.0f;
    menuWindow->SetPos(12.0f + x, 16.0f + y);
    PC_DT_BAR(1, menuWindow->DispSlideBar(8, temp[1], 32));
    menuKanji->SetPos(x, y);
    menuKanji->SetColor(7);
    if (ml->select == 1) {
        if (game->GetStatus() != 1) {
            menuWindow->DispSelectCursol(x - 14.0f, y, 12, ml->select, alpha, 3);
        }
        else {
            menuKanji->SetColor(20);
        }
    }

    menuKanji->SetAlpha(alpha);
    PC_DT_ROW(1, menuKanji->MakePacket(1, 1));
    y += 50.0f;
    menuWindow->SetPos(12.0f + x, 16.0f + y);
    PC_DT_BAR(2, menuWindow->DispSlideBar(8, temp[2], 32));
    menuKanji->SetPos(x, y);
    menuKanji->SetColor(7);
    if (ml->select == 2) {
        if (game->status != 1) {
            menuWindow->DispSelectCursol(x - 14.0f, y, 12, ml->select, alpha, 3);
        }
        else {
            menuKanji->SetColor(20);
        }
    }

    menuKanji->SetAlpha(alpha);
    PC_DT_ROW(2, menuKanji->MakePacket(2, 1));
    y += 48.0f;
    menuKanji->SetPos(x, y);
    menuKanji->SetColor(7);
    if (ml->select == 3 && game->status == 1) {
        menuKanji->SetColor(20);
    }

    menuKanji->SetAlpha(alpha);
    PC_DT_ROW(3, menuKanji->MakePacket(3, 1));
    if (saveData->output == 0) {
        menuKanji->SetColor(22);
        if (ml->select == 3 && game->GetStatus() != 1) {
            menuWindow->DispSelectCursol(12.0f + x - 14.0f, 16.0f + y, 4, ml->select + saveData->output, alpha, 3);
        }
    }
    else {
        menuKanji->SetColor(16);
    }

    menuKanji->SetAlpha(alpha);
    menuKanji->SetPos(12.0f + x, 16.0f + y);
    PC_DT_ROW(3, PC_DT_OUT(0, menuKanji->MakePacket(4, 1)));
    if (saveData->output == 1) {
        menuKanji->SetColor(22);
        if (ml->select == 3 && game->status != 1) {
            menuWindow->DispSelectCursol(72.0f + (12.0f + x) - 14.0f, 16.0f + y, 4, ml->select + saveData->output, alpha, 3);
        }
    }
    else {
        menuKanji->SetColor(16);
    }

    menuKanji->SetAlpha(alpha);
    menuKanji->SetPos(72.0f + (12.0f + x), 16.0f + y);
    PC_DT_ROW(3, PC_DT_OUT(1, menuKanji->MakePacket(5, 1)));
}

// The port's own pages (docs/desktop.md; menu 13 on: Display), in the game's window and with its
// cursor: rows of a label and its value, the rows given by the host (port/include/pc_desktop.h).
// Up and Down choose a row, Left and Right step its value; OK steps it on too; a row under the
// mouse takes the cursor and a click steps it (Select); Cancel or the right button goes back.

static ccKanji* pc_dt_label[16];
static ccKanji* pc_dt_value[16];
static ccDtMenu* pc_dt_made_for; // (the text objects draw in its layer: made again for a new one)

// The menu's going (its layer with it): its rows' text objects go too. A menu made later can
// land at the same address, so pc_dt_made_for alone can't tell they're stale (issue #3: PC
// Settings after The World drew through the old layer).
static void PC_DtPortTextFree(ccDtMenu* menu)
{
    if (pc_dt_made_for != menu) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        delete pc_dt_label[i];
        delete pc_dt_value[i];
        pc_dt_label[i] = pc_dt_value[i] = 0;
    }
    pc_dt_made_for = 0;
}

// A text row being typed into (the keyboard: the game's text input, pc_input.h), and what it holds.
static int pc_dt_editing = -1;
static char pc_dt_edit[64];
void PC_RandomizerPage(); // port/game/randomizer.cpp: a program's question on The World's page
static const int pc_dt_value_fit = 24; // the letters a row's value has room for

void ccDtMenu::PortMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int page = menu - 13;
    int key;
    int kind;

    switch (proccess) {
    case 0:
        exceptionDisp = 1;
        pc_dt_editing = -1;
        imoq_dt_page_opened(page);
        if (ml->select < 0) {
            ml->select = 0;
        }
        proccess++;
        // fall through
    case 1:
        ml->y = imoq_dt_rows(page); // (rows may come and go: Restart now)
        if (ml->y > 16) {
            ml->y = 16;
        }
        if (page == PC_DT_PAGE_WORLD) {
            PC_RandomizerPage();
            int row = imoq_dt_world_cursor(); // (its character screen opened, or a step of it)
            if (row >= 0) {
                ml->select = row;
                pc_dt_editing = -1;
            }
        }
        if (int row = imoq_dt_cursor(page); row >= 0) { // (a long list went on a page)
            ml->select = row;
        }
        if (ml->select >= ml->y) {
            ml->select = ml->y - 1;
        }

        if (pc_dt_editing >= 0) {
            // Typing: letters into the text, Backspace takes one off; Return, Start or OK keeps it,
            // Esc or Cancel leaves it as it was. (While typing the keyboard's keys are letters, not
            // the pad's buttons: Return and Esc come as typed codes, and before they did nothing
            // here, so a keyboard alone couldn't leave the row.)
            int c;
            int keep = 0;
            int n = (int)strlen(pc_dt_edit);
            imoq_text_want();
            while ((c = imoq_text_take()) != 0) {
                if (c == 27) {
                    pc_dt_editing = -2; // (Esc: as Cancel)
                    break;
                }
                if (c == 13) {
                    keep = 1; // (Return: as OK)
                    break;
                }
                if (c == 8) {
                    if (n > 0) {
                        pc_dt_edit[--n] = 0;
                    }
                }
                else if (c >= 0x20 && c < 0x7F && n < imoq_dt_text_max(page, pc_dt_editing) && n < static_cast<int>(sizeof pc_dt_edit) - 1) {
                    pc_dt_edit[n++] = (char)c;
                    pc_dt_edit[n] = 0;
                }
            }
            if (pc_dt_editing == -2) {
                ccSeOn(0x13);
                pc_dt_editing = -1;
            }
            else if (keep || (ccSys->pad[0].push & (0x800 | saveData->assignPADok))) {
                imoq_dt_set_text(page, pc_dt_editing, pc_dt_edit);
                ccSeOn(0x12);
                pc_dt_editing = -1;
            }
            else if (ccSys->pad[0].push & saveData->assignPADcancel) {
                ccSeOn(0x13);
                pc_dt_editing = -1;
            }
            break;
        }

        Select(0, 0);
        kind = imoq_dt_kind(page, ml->select);
        if (ccSys->pad[0].push & (0x4 | 0x8)) { // (L1, R1: moves the row up or down, in a list that has an order: the mods)
            int to = imoq_dt_move(page, ml->select, (ccSys->pad[0].push & 0x4) ? -1 : 1);
            if (to != ml->select) {
                ml->select = to;
                ccSeOn(0x11);
            }
        }
        if (kind == PC_DT_CHOICE && (ccSys->pad[0].repeat & 0x8000)) {
            if (imoq_dt_step(page, ml->select, -1)) {
                ccSeOn(0x11);
            }
        }
        else if (kind == PC_DT_CHOICE && (ccSys->pad[0].repeat & 0x2000)) {
            if (imoq_dt_step(page, ml->select, 1)) {
                ccSeOn(0x11);
            }
        }

        if ((ccSys->pad[0].push & saveData->assignPADok) && imoq_dt_opens(page, ml->select) >= 0) {
            // A row that opens another page (Data's Mods): as the Options menu opens its pages.
            ccSeOn(0x12);
            menuWindow->InitCursol(1);
            menuNext = 13 + imoq_dt_opens(page, ml->select);
            menuListDt[menuNext].prev = menu;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            break;
        }

        if (ccSys->pad[0].push & saveData->assignPADok) {
            if (kind == PC_DT_INFO) {
                // (information only)
            }
            else if (kind == PC_DT_TEXT) {
                imoq_dt_text(page, ml->select, pc_dt_edit, sizeof pc_dt_edit);
                pc_dt_editing = ml->select;
                ccSeOn(0x12);
            }
            else if (imoq_dt_step(page, ml->select, 1)) {
                ccSeOn(kind == PC_DT_ACTION ? 0x12 : 0x11);
            }
        }

        key = 0;
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            ccSeOn(game->status != 1 ? 0x13 : 7);
            if (page != PC_DT_PAGE_WORLD || !imoq_dt_world_back()) { // (a step back within the page)
                key = saveData->assignPADcancel;
            }
        }

        if (key == saveData->assignPADcancel || (page == PC_DT_PAGE_WORLD && imoq_dt_world_result())) {
            menuWindow->InitCursol(1);
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            if (menuNext == -1 && still == 1) {
                // A page opened by itself (The World's sign-in), not from Options: the game's threads
                // wake as Options' Cancel wakes them.
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                still = 0;
                fontOnFlip();
                menuLayer->OnFlipExcept();
            }
        }
        break;
    }
}

void ccDtMenu::PortMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int page = menu - 13;
    int n = ml->y;
    char label[48];
    char value[48];
    float x;
    float y;
    int i;

    if (pc_dt_made_for != this) {
        pc_dt_made_for = this;
        for (i = 0; i < 16; i++) {
            pc_dt_label[i] = new ccKanji(1, 40);
            pc_dt_label[i]->SetDrawLayer(menuLayer);
            pc_dt_value[i] = new ccKanji(1, 40);
            pc_dt_value[i]->SetDrawLayer(menuLayer);
        }
    }

    // The window: 24 cells wide (14 px each, with its 14 px edges), a row of 20 px a line.
    x = 74.0f;
    y = 40.0f;
    menuWindow->SetType(1);
    menuWindow->SetColor(7);
    menuWindow->SetAlpha(alpha);
    menuWindow->SetPos(x, y);
    menuWindow->DispSquare(24, n, ml->element->strT); // (a cell of height a row)
    x += 28.0f;
    y += 22.0f;
    for (i = 0; i < n; i++) {
        imoq_dt_row(page, i, label, sizeof label, value, sizeof value);
        if (i == pc_dt_editing) {
            const int typed = static_cast<int>(strlen(pc_dt_edit));
            const int first = typed >= pc_dt_value_fit ? typed - pc_dt_value_fit + 1 : 0;
            snprintf(value, sizeof value, "%s%c", pc_dt_edit + first, (ccSys->count & 0x20) ? '_' : ' ');
        }
        else if (imoq_dt_kind(page, i) == PC_DT_TEXT && strlen(value) > pc_dt_value_fit) {
            strcpy(value + pc_dt_value_fit - 2, "..");
        }
        if (ml->select == i && game->status != 1) {
            menuWindow->DispSelectCursol(x - 14.0f, y + i * 20, 23, ml->select, alpha, 3);
        }

        pc_dt_label[i]->SetPos(x, y + i * 20);
        pc_dt_label[i]->SetColor(ml->select == i && game->status == 1 ? 20 : 7);
        pc_dt_label[i]->SetAlpha(alpha);
        pc_dt_value[i]->SetPos(x + 150.0f, y + i * 20);
        pc_dt_value[i]->SetColor(imoq_dt_kind(page, i) == PC_DT_INFO ? 7 : 22);
        pc_dt_value[i]->SetAlpha(alpha);
        PC_DT_ROW(i, {
            pc_dt_label[i]->Disp(label, -1, 1.0f, 1.0f);
            pc_dt_value[i]->Disp(value, -1, 1.0f, 1.0f);
        });
    }
    // The rows' boxes, one against the next (no gaps between the lines for the mouse to fall in).
    for (i = 1; i < n; i++) {
        if (pc_dt_rows.Shown(i) && pc_dt_rows.Shown(i - 1) && pc_dt_rows.box[i][1] > pc_dt_rows.box[i - 1][3]) {
            float mid = (pc_dt_rows.box[i][1] + pc_dt_rows.box[i - 1][3]) / 2.0f;
            pc_dt_rows.box[i - 1][3] = mid;
            pc_dt_rows.box[i][1] = mid;
        }
    }
}

// Two confirmations, then back to the title
void ccDtMenu::ResetMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;
    const char* m1;

    switch (proccess) {
    case 0:
        str = dialogDefault;
        menuKanji->Extract(str);
        ml->select = 1;
        waitCount = 0;
        str = resetMenuInfo[0];
        ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
        proccess++;
        break;
    case 1:
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADok) {
            ccMsg->Close();
            if (ml->select == 1) {
                menuNext = menuListDt[menu].prev;
                menuStatus = 3;
                proccess = 0;
                waitCount = 0;
                menuWindow->InitCursol(1);
            }
            else {
                menuStatus = 3;
                proccess++;
            }
        }
        else if (key == saveData->assignPADcancel) {
            ccMsg->Close();
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        break;
    case 2:
        if (menuStatus == 0) {
            menuStatus = 1;
            m1 = ccKanjiStrSeparate(resetMenuInfo[1], 1);
            ccMsg->OpenInfo(ccKanjiStrSeparate(resetMenuInfo[1], 0), m1, 0, 0, -1, -1);
            ml->select = 1;
            waitCount = 0;
            proccess++;
        }
        break;
    case 3:
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADok) {
            ccMsg->Close();
            if (ml->select == 1) {
                menuNext = menuListDt[menu].prev;
                menuStatus = 3;
                proccess = 0;
                waitCount = 0;
                menuWindow->InitCursol(1);
            }
            else {
                game->ChangeRequest(1, 7);
                proccess++;
            }
        }
        else if (key == saveData->assignPADcancel) {
            ccMsg->Close();
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        break;
    }
}

// Dims, waits for externFlag, then fades back in
void ccDtMenu::FadeMenu()
{
    switch (proccess) {
    case 0:
        if (fade == -1) {
            fade = menuFade->EntryFade(6, 0, 0x60000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
        }

        menuStatus = 0;
        proccess++;
        break;
    case 1:
        if (externFlag) {
            menuFade->ContinueFade(fade, 10, 0);
            proccess++;
        }
        break;
    case 2:
        if (!menuFade->CheckFade(fade)) {
            menuFade->DeleteFade(fade);
            fade = -1;
            menuNext = -1;
            menuStatus = 3;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                still = 0;
                fontOnFlip();
                menuLayer->OnFlipExcept();
            }
        }
        break;
    }
}

// Asks whether to save before leaving
void ccDtMenu::SaveSelMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;
    int n;
    const char* m1;
    const char* m2;

    switch (proccess) {
    case 0:
        str = dialogDefault;
        menuKanji->Extract(str);
        ml->select = 0;
        proccess++;
        break;
    case 1:
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADok) {
            if (ml->select == 1) {
                menuNext = -1;
                menuStatus = 3;
                if (still == 1) {
                    ccWakeAllThread();
                    Disp();
                    ccBreathThread(1);
                    still = 0;
                    fontOnFlip();
                    menuLayer->OnFlipExcept();
                }
            }
            else {
                menuNext = kDtMenuSave;
                menuListDt[menuNext].prev = menu;
                proccess = 0;
                waitCount = 0;
                menuStatus = 3;
                menuWindow->InitCursol(1);
            }
        }
        else if (key == saveData->assignPADcancel) {
            menuNext = -1;
            menuStatus = 3;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                still = 0;
                fontOnFlip();
                menuLayer->OnFlipExcept();
            }
        }
        break;
    }

    n = volumeNum - 1;
    if (n < 0) {
        n = 0;
    }

    str = clearFlagStr[n];
    m2 = ccKanjiStrSeparate(str, 2);
    m1 = ccKanjiStrSeparate(str, 1);
    ccMsg->DispInfo(ccKanjiStrSeparate(str, 0), m1, m2, 0);
}

// Result bits 0x3000: wait for OK; 0x8000: yes/no prompt
void ccDtMenu::SaveMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* msg;
    const char* m0;
    const char* m1;
    const char* m2;
    const char* m3;
    ccMsgData m;

    switch (proccess) {
    case 0:
        saveSys->StartReq(3);
        menuStatus = 0;
        ml->disp = 4;
        ml->index = saveSys->GetPort();
        ml->page = saveSys->GetFileNum();
        ml->select = ml->index;
        ml->sx = 4;
        waitCount = 0;
        proccess++;
        [[fallthrough]];
    case 1:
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
        Select(0, 0);
        ml->index = ml->select;
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADok) {
            menuWindow->InitCursol(1);
            saveSys->LoadInfoReq(ml->index);
            menuStatus = 3;
            ml->select = 0;
            waitCount = 10;
            proccess++;
        }
        else if (key == saveData->assignPADcancel) {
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
            ml->x = 24;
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
            Select(0, 0);
            ml->page = ml->select;
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                if (game->status != 1) {
                    ccSeOn(0x13);
                }
                else {
                    ccSeOn(7);
                }

                key = saveData->assignPADcancel;
            }
            else if (ccSys->pad[0].push & saveData->assignPADok) {
                if (game->status != 1) {
                    ccSeOn(0x12);
                }
                else {
                    ccSeOn(4);
                }

                key = saveData->assignPADok;
            }
            else {
                key = 0;
            }

            if (key == saveData->assignPADok) {
                menuWindow->InitCursol(1);
                saveSys->SaveDataReq(ml->page);
                menuStatus = 3;
                ml->select = 0;
                waitCount = 10;
                proccess++;
            }
            else if (key == saveData->assignPADcancel) {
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
        if (waitCount == 0 && saveSys->result == 1) {
            proccess = 4;
        }
        break;
    case 100:
        saveSys->EndReq();
        menuStatus = 3;
        proccess++;
        break;
    case 101:
        if (menuStatus == 0) {
            exceptionDisp = 0;
            menuNext = -1;
            menuStatus = 3;
            if (still == 1) {
                ccWakeAllThread();
                Disp();
                ccBreathThread(1);
                still = 0;
                fontOnFlip();
                menuLayer->OnFlipExcept();
            }
        }
        break;
    }

    if (waitCount > 0) {
        waitCount -= PC_IsFixedTick();
    }
    else {
        waitCount = 0;
    }

    if (proccess < 100) {
        int result;
        int status;
        int code;
        int ask;

        result = saveSys->result;
        status = result & 0xFFF;
        if (status == 0 && proccess != 1) {
            saveSys->NextProccess(0);
            menuStatus = 3;
            waitCount = 10;
            proccess = 1;
        }

        if (status == 2) {
            saveSys->LoadInfoReq(ml->index);
        }

        // Last result kept in ml->sx; each error sounds once
        if (status == 0x1C) {
            if (result != ml->sx) {
                ccSeOn(0x4A);
                waitCount = 10;
                if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                    waitCount = 0;
                }
            }
        }
        else if (status == 0x26) {
            if (result != ml->sx) {
                ccSeOn(0x4A);
                waitCount = 10;
                if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                    waitCount = 0;
                }
            }
        }
        else if (status == 0x22) {
            if (result != ml->sx) {
                ccSeOn(0x4A);
                waitCount = 10;
                if (!game->pauseFlag && !PadConnected(&ccSys->pad[0])) {
                    waitCount = 0;
                }
            }
        }

        code = result & 0x3000;
        if (code) {
            if (menuStatus != 0 && menuStatus != 3) {
                menuStatus = 3;
                waitCount = 10;
            }

            if (waitCount == 0) {
                int ok;

                if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (game->status != 1) {
                        ccSeOn(0x12);
                    }
                    else {
                        ccSeOn(4);
                    }

                    ok = saveData->assignPADok;
                }
                else {
                    ok = 0;
                }

                if (ok) {
                    saveSys->NextProccess(0);
                    waitCount = 10;
                    ccMsg->cursol = 0;
                }
            }
        }

        ask = result & 0x8000;
        if (ask) {
            if (menuStatus == 0 && waitCount == 0) {
                exceptionDisp = 0;
                menuStatus = 1;
                ml->disp = 11;
                ml->x = 6;
                ml->y = 2;
                ml->select = 1;
                menuWindow->InitCursol(1);
                msg = dialogDefault;
                menuKanji->Extract(msg);
            }

            if (waitCount == 0) {
                Select(0, 0);
                if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    if (game->status != 1) {
                        ccSeOn(0x13);
                    }
                    else {
                        ccSeOn(7);
                    }

                    key = saveData->assignPADcancel;
                }
                else if (ccSys->pad[0].push & saveData->assignPADok) {
                    if (game->status != 1) {
                        ccSeOn(0x12);
                    }
                    else {
                        ccSeOn(4);
                    }

                    key = saveData->assignPADok;
                }
                else {
                    key = 0;
                }

                if (key == saveData->assignPADok) {
                    saveSys->NextProccess(1 - ml->select);
                    menuStatus = 3;
                    waitCount = 10;
                }
                else if (key == saveData->assignPADcancel) {
                    saveSys->NextProccess(0);
                    menuStatus = 3;
                    waitCount = 10;
                }
            }
        }

        ml->sx = result;
        if (waitCount == 0) {
            msg = saveSys->GetMessage(result);
            if (msg) {
                if (result & 0x1B000) {
                    m0 = ccKanjiStrSeparate(msg, 0);
                    m1 = ccKanjiStrSeparate(msg, 1);
                    m2 = ccKanjiStrSeparate(msg, 2);
                    m3 = ccKanjiStrSeparate(msg, 3);
                    if (!*m0) {
                        m0 = 0;
                    }

                    if (!*m1) {
                        m1 = 0;
                    }

                    if (!*m2) {
                        m2 = 0;
                    }

                    if (!*m3) {
                        m3 = 0;
                    }

                    ccMsg->DispInfo(m0, m1, m2, m3);
                    if (code) {
                        SetCursol(ccMsg, 1);
                    }
                    else if (!ask) {
                        SetCursol(ccMsg, 3);
                    }
                }
                else if (menuStatus) {
                    m.emode = 0x100;
                    m.str[0] = 0;
                    m.str[1] = ccKanjiStrSeparate(msg, 0);
                    m.str[2] = ccKanjiStrSeparate(msg, 1);
                    m.str[3] = ccKanjiStrSeparate(msg, 2);
                    ccMsg->DispMsg(&m, 0);
                }
            }
        }
    }
}

// exceptionDisp 1: card slots; 2: file list
void ccDtMenu::SaveMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int i;
    int k;
    ccSaveDataInfo* info;
    int x;
    int t;
    int h;
    int m;
    int sec;
    int col;
    char buf[385];

    switch (exceptionDisp) {
    case 1:
        menuKanji->Extract(recordMenuStr);
        menuKanji->SetClm(16, 0, 0, 1);
        menuWindow->SetType(1);
        menuWindow->SetColor(7);
        menuWindow->SetAlpha(alpha);
        menuWindow->SetPos(179.0f, 136.0f);
        menuWindow->DispSquare(ml->x, ml->y, 0);
        for (i = 0; i < ml->y; i++) {
            if (ml->index == i) {
                menuWindow->DispSelectCursol(179.0f, i * 20 + 152, PC_Loc(11, 14, 13, 12, 13), ml->index, alpha, 3);
            }

            menuKanji->SetColor(7);
            menuKanji->SetAlpha(alpha);
            menuKanji->SetPos(193.0f, i * 20 + 152);
            menuKanji->MakePacket(4, 1);
            menuKanji->SetPos(193.0f + PC_CardNameWidth(), i * 20 + 152);
            menuKanji->MakePacket(i, 1);
        }
        break;
    case 2:
        x = 256 - (ml->x + 2) * 14 / 2;
        menuWindow->SetType(1);
        menuWindow->SetColor(7);
        menuWindow->SetAlpha(alpha);
        menuWindow->SetPos(x, 80.0f);
        menuWindow->DispSquare(ml->x, ml->y, 0);
        font->SetType(1);
        font->ctrl &= ~0x10;

        // Eight file names per settingKanji
        k = 0;
        for (i = 0; i < std::ssize(saveSys->info); i++) {
            col = i % 8;
            if (col == 0) {
                buf[0] = 0;
                settingKanji[k]->SetClm(16, 0, 0, 1);
            }

            if (ml->page == i) {
                menuWindow->DispSelectCursol(x, i * 20 + 96, ml->x, ml->page, alpha, 3);
            }

            info = &saveSys->info[i];
            if (info->clearFlag > 0) {
                settingKanji[k]->SetColor(6);
                font->SetColor(6);
            }
            else if (info->parodyFlag) {
                settingKanji[k]->SetColor(18);
                font->SetColor(18);
            }
            else {
                settingKanji[k]->SetColor(7);
                font->SetColor(7);
            }

            settingKanji[k]->SetAlpha(alpha);
            font->SetAlpha(alpha);
            font->SetPos(x + 14, i * 20 + 96);
            font->MakeNum(0, 2, i + 1);
            font->MakePacketStr((char*)":", 0);
            if (info->status) {
                ccKanjiStrcat(buf, info->name, 16);
                settingKanji[k]->SetPos(x + 56, i * 20 + 96);
                settingKanji[k]->MakePacket(col, 1);
                font->SetPos(x + 182, i * 20 + 96);
                font->MakePacketStr((char*)"LV", 0);
                if (info->level < 10) {
                    font->MakeNum(0, 1, info->level);
                }
                else {
                    font->MakeNum(0, imoq::DecimalDigits(info->level), info->level);
                }

                font->SetPos(x + 238, i * 20 + 96);

                // Play time is in frames (60/s); +100 forces a leading zero
                if (info->playtime < imoq::kMaxPlayTimeFrames) {
                    t = info->playtime;
                    h = t / imoq::kFramesPerHour;
                    t -= h * imoq::kFramesPerHour;
                    m = t / imoq::kFramesPerMinute;
                    t -= m * imoq::kFramesPerMinute;
                    sec = t / imoq::kFramesPerSecond;
                    if (m < 10) {
                        m += 100;
                    }

                    if (sec < 10) {
                        sec += 100;
                    }

                    font->MakeNum(0, 3, h);
                    font->MakePacketStr((char*)":", 0);
                    font->MakeNum(0, 2, m);
                    font->MakePacketStr((char*)":", 0);
                    font->MakeNum(0, 2, sec);
                }
                else {
                    font->MakePacketStr((char*)"999:59:59", 0);
                }
            }
            else {
                ccKanjiStrcat(buf, ccKanjiSkipCells(recordMenuStr, 32), 16);
                settingKanji[k]->SetPos(x + 56, i * 20 + 96);
                settingKanji[k]->MakePacket(col, 1);
            }

            if (col == 7) {
                settingKanji[k]->Extract(buf);
                k++;
            }
        }

        if (i % 8) {
            settingKanji[k]->Extract(buf);
        }
        break;
    }
}

void ccDtMenu::VoiceMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;

    switch (proccess) {
    case 0:
        str = dialogVoice;
        menuKanji->Extract(str);
        ml->select = saveData->voice == 1 || PC_Executable_Assets().JapaneseOnly ? 0 : 1;
        ml->x = 6;
        ml->y = PC_Executable_Assets().JapaneseOnly ? 1 : 2;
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
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            ccMsg->Close();
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        else if (key == saveData->assignPADok) {
            if (ml->select == 0 && !PC_Executable_Assets().JapaneseOnly) {
                saveData->voice = 1;
                str = ccKanjiStrSeparate(voiceMenuInfo[0], 0);
            }
            else {
                saveData->voice = 0;
                str = ccKanjiStrSeparate(voiceMenuInfo[1], 0);
            }

            ccMsg->ChangeInfo(str, 0, 0, 0, -1, -1);
            menuWindow->InitCursol(1);
        }
        break;
    }
}

void ccDtMenu::VoiceMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int w = ml->x;
    int i;

    menuWindow->SetPos(200.0f, 248.0f);
    menuWindow->DispSquare(ml->x, ml->y, 0);
    menuKanji->SetClm(16, 0, 0, 1);
    for (i = 0; i < ml->y; i++) {
        if (game->status == 1) {
            if (ml->select == i) {
                menuKanji->SetColor(20);
            }
            else {
                menuKanji->SetColor(7);
            }
        }
        else {
            if (ml->select == i) {
                menuWindow->DispSelectCursol(200, i * 20 + 264, w, ml->select, alpha, 3);
            }

            // Highlight the current setting
            if (i == 0 && !PC_Executable_Assets().JapaneseOnly) {
                if (saveData->voice == 1) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
            else {
                if (!saveData->voice) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
        }

        menuKanji->SetAlpha(alpha);
        menuKanji->SetPos(214.0f, i * 20 + 264);
        PC_DT_ROW(i, menuKanji->MakePacket(PC_Executable_Assets().JapaneseOnly ? 1 : i, 1));
    }
}

void ccDtMenu::StrwinMenu()
{
    ccMenuList* ml = &menuListDt[menu];
    int key;
    const char* str;

    switch (proccess) {
    case 0:
        str = dialogOnOff;
        menuKanji->Extract(str);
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
        Select(0, 0);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (game->status != 1) {
                ccSeOn(0x13);
            }
            else {
                ccSeOn(7);
            }

            key = saveData->assignPADcancel;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (game->status != 1) {
                ccSeOn(0x12);
            }
            else {
                ccSeOn(4);
            }

            key = saveData->assignPADok;
        }
        else {
            key = 0;
        }

        if (key == saveData->assignPADcancel) {
            ccMsg->Close();
            menuNext = menuListDt[menu].prev;
            menuStatus = 3;
            proccess = 0;
            waitCount = 0;
            menuWindow->InitCursol(1);
        }
        else if (key == saveData->assignPADok) {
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
        }
        break;
    }
}

void ccDtMenu::StrwinMenuDisp()
{
    ccMenuList* ml = &menuListDt[menu];
    int w = ml->x;
    int i;

    menuWindow->SetPos(200.0f, 248.0f);
    menuWindow->DispSquare(ml->x, ml->y, 0);
    menuKanji->SetClm(16, 0, 0, 1);
    for (i = 0; i < ml->y; i++) {
        if (game->status == 1) {
            if (ml->select == i) {
                menuKanji->SetColor(20);
            }
            else {
                menuKanji->SetColor(7);
            }
        }
        else {
            if (ml->select == i) {
                menuWindow->DispSelectCursol(200, i * 20 + 264, w, ml->select, alpha, 3);
            }

            // Highlight the current setting
            if (i == 0) {
                if (saveData->strWinMode) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
            else {
                if (!saveData->strWinMode) {
                    menuKanji->SetColor(6);
                }
                else {
                    menuKanji->SetColor(7);
                }
            }
        }

        menuKanji->SetAlpha(alpha);
        menuKanji->SetPos(214.0f, i * 20 + 264);
        PC_DT_ROW(i, menuKanji->MakePacket(i, 1));
    }
}

#include "pc_text.h"
#include "source/dtmenu_registry.inc"
