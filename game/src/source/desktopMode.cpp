#include "portability.h"
#include <iterator>
#include "source/desktop.h"
#include "source/namemsg.h"
#include "source/mailer.h"
#include "source/webnews.h"
#include "source/acces.h"
#include "source/audio.h"
#include "source/savedata.h"
#include "source/ccSaveData.h"
#include "source/sndlib.h"
#include "source/walltbl.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/thread.h"
#include "source/mother.h"
#include "source/event.h"
#include "source/htmltbl.h"
#include "source/MediaTbl.h"
#include "source/mailtbl.h"
#include "source/menuwin.h"
#include "source/wavetbl.h"
#include "system/fade.h"
#include "source/vector.h"

#include "source/dtmenu.h"
#include "pc_input.h"
#include "pc_desktop.h" // (The World's sign-in)
int PC_QuickWorldTake(); // port/game/quickstart.cpp: the quick start came by the desktop for The World's sign-in
void PC_QuickEnterWorld(); // ... and goes on into its town
int PC_RandomizerLogin(); // port/game/randomizer.cpp: a randomizer's question before the login
int PC_RandomizerLoginEnd();
void PC_WorldLeft(); // port/game/net_saves.cpp: a server's character put away once its session ends
static int pc_quick_world; // (The World opened for it)

// The desktop with the mouse: its six icons (measured as drawn, DrawBack). Pointing at one moves
// the selection to it a step at a time, as the pad does (each step waits for the page's slide); a
// click on one goes there and opens it (the OK button, once it's there).
static PcHitItems<6> pc_icons;
// The taskbar along the desktop's bottom (part of its background, Back[1]): its start button opens
// the Options menu, as the Start button does (ccThDtMenu, with the game's own checks). Where it is:
// a part of the background as drawn (measured), so it follows the picture.
static PcHitItems<1> pc_back;
static int pc_start_hover;
#define PC_ROW_BACK(call)                                                                                                                                                \
    do {                                                                                                                                                                 \
        pc_back.Begin();                                                                                                                                                 \
        call;                                                                                                                                                            \
        pc_back.End(0);                                                                                                                                                  \
    } while (0)
static const float pc_start_box[4] = { 0.022f, 0.948f, 0.092f, 1.0f }; // (of the background: left, top, right, bottom)
static int PC_StartAt(float x, float y)
{
    if (!pc_back.Shown(0)) {
        return 0;
    }
    const float* b = pc_back.box[0];
    float u = (x - b[0]) / (b[2] - b[0]), v = (y - b[1]) / (b[3] - b[1]);
    return u >= pc_start_box[0] && u <= pc_start_box[2] && v >= pc_start_box[1] && v <= pc_start_box[3];
}
static int pc_icon_target = -1; // where the selection is going
static int pc_icon_open; // and opening it there
#define PC_ICON_DRAW(n, call)                                                                                                                                            \
    do {                                                                                                                                                                 \
        pc_icons.Begin();                                                                                                                                                \
        call;                                                                                                                                                            \
        pc_icons.End(n);                                                                                                                                                 \
    } while (0)

Desktop_control::Desktop_control()
{
    Mailer = new MailList_control;

    weber = new Web_control;

    acces = new Acces_control;

    audio = new Audio_control;

    save = new SaveData_control;

    dsel = 1;
    App = -1;
    flg = 1;
    LRflg = 1;
    check = 0;
    DrawFlg = 0;
    StartFlg = 0;
    Lock = 1;
    OpenFlg = 1;
    NewMail = 0;
    tmpIrot = 0;
    IconY = 0;
    fl = 0;
    TmpCou = 126;

    ZERO_VECTOR(IconPos[0]);
    ZERO_VECTOR(IconPos[1]);
}

Desktop_control::~Desktop_control()
{
    delete Mailer;
    delete weber;
    delete acces;
    delete audio;
    delete save;

    delete[] Back;
    delete[] Icon;
    delete NewIcon;
    delete PageTitle_IN;
    delete PageTitle_OUT;
    delete Logo;
    delete Opening;
    delete Webnews;
    delete Acces;
    delete Audio;
    delete[] Mailview;
    delete[] Data;
    delete mask;

    delete ScrBack;

    delete backlayer;
    delete kanjilayer;

    delete BackBar;
    delete Title;
}

inline void SetView(ccCam* cam)
{
    ccLayer::active->view->SetView(*cam, 0);
}

void Desktop_control::PlayOpening()
{
    int view;

    ccSeOn(0);
    do {
        ccBreathThread(1);
        if (Opening->frameNow == 60 && OpenFlg) {
            ccSeOn(1);
            OpenFlg = 0;
        }

        SetView(Back->cam);
        view = Opening->AnimateForward();
        Opening->Draw();
        ScrBack->Draw();
        if (acces->PhantomFlg) {
            acces->PhantomDrawBack();
        }
    } while (!view && !(ccSys->pad[0].push & (saveData->assignPADcancel | saveData->assignPADok)));
}

void Desktop_control::SelectMode()
{
    if (App == -1) {
        PC_WorldLeft();
    }
    // A quick start that came here for The World's sign-in: The World opens by itself once the
    // desktop is ready.
    if (App == -1 && check == 1 && StartFlg && PC_QuickWorldTake()) {
        pc_quick_world = 1;
        game->enableReset = 0;
        App = 0;
        return;
    }
    if (App == -1 && check && StartFlg && dtMenu && dtMenu->CheckMenuType() == -1 && dtMenu->openReqNum < 0 && (ccSys->pad[0].push & SCE_PADRup)
        && game->enableReset && !dtMenu->forbid && eventMng->CheckOperate(11, 0) && eventMng->CheckOperate(0x1C, 0)) {
        dtMenu->openReqNum = kDtMenuAura;
        return;
    }
    int pc_step = 0; // -1: a step left, 1: right (the pointer's, as the pad's)
    {
        float sx, sy;
        if (PC_PointerMoved(&sx, &sy)) {
            pc_start_hover = PC_StartAt(sx, sy);
        }
        if (App == -1 && PC_PointerClicked(&sx, &sy) && PC_StartAt(sx, sy)) {
            PC_PadPress(0x800); // (the start button: Start, which opens the Options menu)
        }
    }
    {
        float x, y;
        int n = PC_PointerMoved(&x, &y) ? pc_icons.At(x, y) : -1;
        if (n >= 0 && n != pc_icon_target) { // (pointing elsewhere: not opening the one clicked)
            pc_icon_target = n;
            pc_icon_open = 0;
        }
        if (PC_PointerClicked(&x, &y) && (n = pc_icons.At(x, y)) >= 0) {
            pc_icon_target = n;
            pc_icon_open = 1;
        }
        if (App != -1) {
            pc_icon_target = -1;
        }
        else if (pc_icon_target >= 0 && check == 1 && dsel >= 0 && dsel <= 5) {
            if (pc_icon_target != dsel) {
                pc_step = pc_icon_target < dsel ? -1 : 1;
            }
            else {
                if (pc_icon_open) {
                    PC_PadPress(saveData->assignPADok);
                }
                pc_icon_target = -1;
                pc_icon_open = 0;
            }
        }
    }
    if (check == 1) {
        if (App == -1) {
            if (pc_step < 0 || (!pc_step && (ccSys->pad[0].push & 0x3000))) {
                ccSeOn(2);
                DrawFlg = 0;
                LRflg = 0;
                dsel--;
                Lock = 1;
                check = 0;
                if (dsel < 0) {
                    dsel = 7;
                }
            }
            else if (pc_step > 0 || (ccSys->pad[0].push & 0xC000)) {
                ccSeOn(2);
                DrawFlg = 0;
                LRflg = 1;
                dsel++;
                Lock = 1;
                check = 0;
                if (5 < dsel) {
                    dsel = 6;
                }

                if (flg) {
                    flg = 0;
                }
            }
            else if (check && StartFlg && (ccSys->pad[0].push & saveData->assignPADok) && !(ccSys->pad[0].push & SCE_PADstart) && eventMng->CheckOperate(dsel, 0)
                     && eventMng->CheckOperate(dsel + 19, 0)) {
                DrawFlg = 0;
                NewMail = 0;
                App = dsel;
                if (dsel == 0) {
                    game->enableReset = 0;
                }
            }
        }

        if (ccSys->pad[0].push & 0x100) {
            if (DrawFlg != 1) {
                DrawFlg = 1;
                return;
            }

            DrawFlg = 0;
        }
    }
}

inline int FadeScreen(int t, int c0, int c1)
{
    return scFadeDef->EntryFade(t, c0, c1, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
}

void Desktop_control::ChooseMode()
{
    int exitFlg;
    int fn;
    int No;
    switch (App) {
    case 0:
        // The World's sign-in (docs/desktop.md): alone, hosting, joining an address or a lobby's
        // session, in the desktop's own menu window; not while a session runs, nor again once the
        // player went in alone (the story brings them back to the desktop often). Cancel: back to
        // the desktop.
        if (dtMenu && !imoq_dt_world_skip()) {
            imoq_dt_world_begin();
            dtMenu->openReqNum = kDtMenuWorld;
            do {
                DrawBack();
                ccBreathThread(1);
            } while (dtMenu->openReqNum >= 0 || dtMenu->CheckMenuType() != -1);
            if (!imoq_dt_world_result()) {
                pc_quick_world = 0; // (cancelled: the desktop, as it is)
                game->SetEnableResetFlag(1);
                goto redraw;
            }
        }
        // A save to play with a randomizer: asked before the story starts.
        if (dtMenu) {
            int ask;
            while ((ask = PC_RandomizerLogin()) == 1) {
                DrawBack();
                ccBreathThread(1);
            }
            if (ask) {
                dtMenu->openReqNum = kDtMenuWorld;
                do {
                    DrawBack();
                    ccBreathThread(1);
                } while (dtMenu->openReqNum >= 0 || dtMenu->CheckMenuType() != -1);
                if (!PC_RandomizerLoginEnd()) {
                    pc_quick_world = 0;
                    game->SetEnableResetFlag(1);
                    goto redraw;
                }
            }
        }
        game->enableReset = 0;
        ccSeOn(8);
        fn = FadeScreen(20, 0, 0x80000000);
        ccSoundFadeOut();
        while (scFadeDef->CheckFade(fn)) {
            DrawLogo();
            DrawBack();
            ccBreathThread(1);
        }

        if (pc_quick_world) {
            pc_quick_world = 0;
            PC_QuickEnterWorld(); // (the quick start: straight into the town, as it goes without a sign-in)
            break;
        }
        game->ChangeRequest(4, 7);
        break;
    case 1:

        if (DrawFlg == 1) {
            DrawFlg = 0;
        }
        Mailer->SetBack(ccsc, kanjilayer, mask);

        ccSeOn(4);
        for (;;) {
            PC_BackToCancel(saveData->assignPADcancel); // (the right button: the app's Cancel)
            exitFlg = Mailer->MainMailer();

            if (exitFlg == -1) {
                ccSeOn(7);
                break;
            }

            Mailer->DrawBack();
            DrawMailer();

            ccBreathThread(1);
        }

        goto redraw;

    case 2:

        if (DrawFlg == 1) {
            DrawFlg = 0;
        }
        weber->SetData(ccsc, kanjilayer);

        ccSeOn(4);
        for (;;) {
            PC_BackToCancel(saveData->assignPADcancel); // (the right button: the app's Cancel)
            exitFlg = weber->MainWebNews();

            if (exitFlg == -1) {
                ccSeOn(7);
                break;
            }

            weber->DrawBack();

            if (exitFlg != 3) {
                DrawWebnews(1);
            }
            else {
                DrawWebnews(0);
            }

            ccBreathThread(1);
        }

        goto redraw;

    case 3:

        No = saveData->dtWallpaper;
        tempWall = &WallTbl[No];
        acces->ControlDataSet(kanjilayer, ScrBack, tempWall);

        ccSeOn(4);

        if (DrawFlg == 1) {
            DrawFlg = 0;
        }

        for (;;) {
            PC_BackToCancel(saveData->assignPADcancel); // (the right button: the app's Cancel)
            exitFlg = acces->MainAcces_control();

            if (exitFlg == -1) {
                ccSeOn(7);
                break;
            }

            DrawAccess();
            acces->DrawBack();

            ccBreathThread(1);
        }

        goto redraw;

    case 4:

        if (DrawFlg == 1) {
            DrawFlg = 0;
        }
        audio->ControlDataSet(kanjilayer);

        ccSeOn(4);
        for (;;) {
            PC_BackToCancel(saveData->assignPADcancel); // (the right button: the app's Cancel)
            exitFlg = audio->MainAudio_control();

            if (exitFlg == -1) {
                ccSeOn(7);
                break;
            }

            audio->DrawBack();
            DrawAudio();
            ccBreathThread(1);
        }

        goto redraw;

    case 5:

        if (DrawFlg == 1) {
            DrawFlg = 0;
        }

        game->enableReset = 0;

        ccSeOn(4);

        saveSys->StartReq(3);

        save->SetData(ccsc, kanjilayer);
        for (;;) {
            PC_BackToCancel(saveData->assignPADcancel); // (the right button: the app's Cancel)
            exitFlg = save->MainSaveData_control();

            if (exitFlg == -1) {
                ccSeOn(7);

                game->SetEnableResetFlag(1);

                saveSys->EndReq();
                break;
            }

            save->DrawBack();
            DrawData();

            ccBreathThread(1);
        }

        goto redraw;
    default:

    redraw:

        check = DrawLogo();

        DrawBack();
        break;
    }

    App = -1;
}

void Desktop_control::SetWall()
{
    int No;
    ccStream* Backccsc;
    ScrBack = new ccAnm;

    No = saveData->dtWallpaper;

    tempWall = &WallTbl[No];

    Backccsc = ccStream::GetCCSAdrs(WallTbl[No].name);

    ScrBack->SetAnm(Backccsc, WallTbl[No].AnmName, 0);
    ScrBack->AnimateForward();

    acces->CheckPhantomWall(&WallTbl[No]);
}

inline void SetLayer(ccSprite* sprite, ccLayer* layer)
{
    sprite->layer = layer;
}

void Desktop_control::SetStream(ccStream* ccsc1)
{
    int n;
    ccsc = ccsc1;

    Back = new ccAnm[5];
    Icon = new ccAnm[12];
    Logo = new ccAnm;
    Opening = new ccAnm;
    Webnews = new ccAnm;
    Acces = new ccAnm;
    Audio = new ccAnm;
    Data = new ccAnm[4];
    Mailview = new ccAnm[2];
    BackBar = new ccAnm;
    Title = new ccAnm;
    NewIcon = new ccAnm;

    PageTitle_IN = new ccAnm;
    PageTitle_OUT = new ccAnm;

    mask = new ccMask(64, 0);

    backlayer = new ccLayer(126, 0);
    kanjilayer = new ccLayer(127, 0);

    ccLayer::active = backlayer;

    IconPos[0][0] = -13500.0f;
    IconPos[0][1] = 8300.0f;
    IconPos[0][2] = 90000.0f;
    IconPos[0][3] = 1.0f;

    IconPos[1][0] = -13500.0f;
    IconPos[1][1] = 5300.0f;
    IconPos[1][2] = 90000.0f;
    IconPos[1][3] = 1.0f;

    NewIcon->SetAnm(ccsc, "ANM_xddnew0", 0);
    NewIcon->AnimateForward();

    BackBar->SetAnm(ccsc, "ANM_xddback1", 0);
    BackBar->AnimateForward();

    BackAnm[0] = "ANM_xddcamer";
    BackAnm[1] = "ANM_xddback0";
    BackAnm[2] = "ANM_xddtunne";
    BackAnm[3] = "ANM_xddwave0";
    BackAnm[4] = "ANM_xddrainb";

    Back[0].SetAnm(ccsc, BackAnm[0], 0);
    Back[0].AnimateForward();

    Back[1].SetAnm(ccsc, BackAnm[1], 0);
    Back[1].AnimateForward();

    Back[2].SetAnm(ccsc, BackAnm[2], 0);
    Back[3].SetAnm(ccsc, BackAnm[3], 0);
    Back[4].SetAnm(ccsc, BackAnm[4], 0);

    OpenAnm[0] = "ANM_xddesk01";

    Opening->SetAnm(ccsc, OpenAnm[0], 0);

    IconAnm[0] = "ANM_xddroll1";
    IconAnm[1] = "ANM_xddroll2";
    IconAnm[2] = "ANM_xddroll3";
    IconAnm[3] = "ANM_xddroll4";
    IconAnm[4] = "ANM_xddroll5";
    IconAnm[5] = "ANM_xddroll6";

    IconAnm_ON[0] = "ANM_xddsele1";
    IconAnm_ON[1] = "ANM_xddsele2";
    IconAnm_ON[2] = "ANM_xddsele3";
    IconAnm_ON[3] = "ANM_xddsele4";
    IconAnm_ON[4] = "ANM_xddsele5";
    IconAnm_ON[5] = "ANM_xddsele6";

    for (n = 0; n < 6; n++) {
        Icon[n].SetAnm(ccsc, IconAnm[n], 0);
        (Icon + n)[6].SetAnm(ccsc, IconAnm_ON[n], 0);
    }

    PageTitleAnm_L_O[0] = "ANM_xddl_ou1";
    PageTitleAnm_L_O[1] = "ANM_xddl_ou2";
    PageTitleAnm_L_O[2] = "ANM_xddl_ou3";
    PageTitleAnm_L_O[3] = "ANM_xddl_ou4";
    PageTitleAnm_L_O[4] = "ANM_xddl_ou5";
    PageTitleAnm_L_O[5] = "ANM_xddl_ou6";

    PageTitleAnm_R_O[0] = "ANM_xddr_ou1";
    PageTitleAnm_R_O[1] = "ANM_xddr_ou2";
    PageTitleAnm_R_O[2] = "ANM_xddr_ou3";
    PageTitleAnm_R_O[3] = "ANM_xddr_ou4";
    PageTitleAnm_R_O[4] = "ANM_xddr_ou5";
    PageTitleAnm_R_O[5] = "ANM_xddr_ou6";

    PageTitleAnm_L_I[0] = "ANM_xddl_in1";
    PageTitleAnm_L_I[1] = "ANM_xddl_in2";
    PageTitleAnm_L_I[2] = "ANM_xddl_in3";
    PageTitleAnm_L_I[3] = "ANM_xddl_in4";
    PageTitleAnm_L_I[4] = "ANM_xddl_in5";
    PageTitleAnm_L_I[5] = "ANM_xddl_in6";

    PageTitleAnm_R_I[0] = "ANM_xddr_in1";
    PageTitleAnm_R_I[1] = "ANM_xddr_in2";
    PageTitleAnm_R_I[2] = "ANM_xddr_in3";
    PageTitleAnm_R_I[3] = "ANM_xddr_in4";
    PageTitleAnm_R_I[4] = "ANM_xddr_in5";
    PageTitleAnm_R_I[5] = "ANM_xddr_in6";

    PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[0], 0);
    PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[0], 0);

    LogoAnm[0] = "ANM_xddlogo1";
    LogoAnm[1] = "ANM_xddlogo2";
    LogoAnm[2] = "ANM_xddlogo3";
    LogoAnm[3] = "ANM_xddlogo4";
    LogoAnm[4] = "ANM_xddlogo5";
    LogoAnm[5] = "ANM_xddlogo6";

    Logo->SetAnm(ccsc, LogoAnm[0], 0);

    TitleLogo[0] = "ANM_xddfade1";
    TitleLogo[1] = "ANM_xddfade2";
    TitleLogo[2] = "ANM_xddfade3";
    TitleLogo[3] = "ANM_xddfade4";
    TitleLogo[4] = "ANM_xddfade5";
    TitleLogo[5] = "ANM_xddfade6";

    Title->SetAnm(ccsc, TitleLogo[0], 0);

    MailviewAnm[0] = "ANM_xddpage2";
    MailviewAnm[1] = "ANM_xddphot0";

    for (n = 0; n < static_cast<int>(std::size(MailviewAnm)); n++) {
        Mailview[n].SetAnm(ccsc, MailviewAnm[n], 0);
    }

    static const char* const kWebnewsAnms[4] = {
        "ANM_xddpage3_1",
        "ANM_xddpage3_2",
        "ANM_xddpage3_3",
        "ANM_xddpage3_4",
    };
    const int volIdx = (volumeNum >= 1 && volumeNum <= 4) ? (volumeNum - 1) : 0;
    WebnewsAnm = const_cast<char*>(kWebnewsAnms[volIdx]);

    Webnews->SetAnm(ccsc, WebnewsAnm, 0);

    AccesAnm = "ANM_xddpage4";

    Acces->SetAnm(ccsc, AccesAnm, 0);

    AudioAnm = "ANM_xddpage5";

    Audio->SetAnm(ccsc, AudioAnm, 0);

    DataAnm[0] = "ANM_xddpage6";
    DataAnm[1] = "ANM_xddsel60";
    DataAnm[2] = "ANM_xddsel61";
    DataAnm[3] = "ANM_xddsel62";

    for (n = 0; n < static_cast<int>(std::size(DataAnm)); n++) {
        Data[n].SetAnm(ccsc, DataAnm[n], 0);
    }

    SetLayer(mask, kanjilayer);
    mask->SetTex("xddesk01", "TEX_xddcurs1", 1);
    mask->SetTexPos(0, 0, 1);
    mask->SetSize(12, 9);
}

void Desktop_control::AddAllList()
{
    NewMail = Mailer->AddMailList();
    if (NewMail) {
        alpha = 0;
        infoFlg = 0;

        ccSeOn(3);
    }

    weber->AddHtmlList();
    acces->AddWallList();
    audio->AddWaveList();
    audio->AddStrList();
}

inline int HasNewMail(MailList_control* mailer)
{
    if (mailer->NewMailNum <= 0) {
        return 0;
    }

    return 1;
}

inline int HasNewWeb(Web_control* weber)
{
    if (weber->NewWebNum <= 0) {
        return 0;
    }

    return 1;
}

void Desktop_control::NewIconDraw()
{
    sceVu0FVECTOR IconRot;
    sceVu0FMATRIX IconMat;
    unsigned int color;
    int tp0;
    int tp1;
    int tp2;
    int Tmpcolor;
    ZERO_VECTOR(IconRot);
    sceVu0UnitMatrix(IconMat);
    tp2 = 40;
    Tmpcolor = 0;

    int tc0 = 128;
    int tc1 = tc0 + tc0;

    if (fl) {
        float dt = PC_DtScale();
        IconY += (12.566371f / tp2) * dt;
        tmpIrot += (12.566371f / tp2) * dt;
        if (tmpIrot > 3.1415927f) {
            tmpIrot -= 6.2831855f;
        }

        if (IconY >= 12.566371f) {
            fl++;
            IconY = 0;
            tmpIrot = 0;
            TmpCou = 126;
        }

        if (fl == 2) {
            fl = 0;
        }
    }
    else if (PC_IsFixedTick()) {
        TmpCou--;
        if (TmpCou == 0) {
            fl = 1;
        }
    }

    if (fl) {
        IconRot[0] = tmpIrot;
    }
    else {
        Tmpcolor = tc1 - TmpCou * 2;
        if (Tmpcolor >= tc0) {
            Tmpcolor = TmpCou * 2;
        }
    }

    color = ((255 - Tmpcolor) << 8) | 0xFF0000 | (255 - Tmpcolor);

    ccDrawEnv::active->SetFogBlend(90, color);

    if ((tp0 = HasNewMail(Mailer)) != 0) {
        NewIcon->SetMatrix_PosRotXYZ(IconPos[0], IconRot);
        NewIcon->Draw();
    }

    if ((tp1 = HasNewWeb(weber)) != 0) {
        NewIcon->SetMatrix_PosRotXYZ(IconPos[1], IconRot);
        NewIcon->Draw();
    }

    ccDrawEnv::active->ResetFogBlend();
}

void Desktop_control::DrawBack()
{
    int view;
    int f;
    int n;

    SetView(Back->cam);
    ScrBack->Draw();
    if (acces->PhantomFlg) {
        acces->PhantomDrawBack();
    }

    NewIconDraw();
    if (DrawFlg != 1) {
        PC_ROW_BACK(Back[1].Draw());
        for (n = 2; n < 5; n++) {
            view = Back[n].AnimateForward();
            Back[n].Draw();
            if (view) {
                f = 0;
                Back[n].SetAnm(ccsc, BackAnm[n], f);
            }
        }

        Title->Draw();
    }
    else {
        BackBar->Draw();
    }
    // The start button under the mouse: lit, as the game's menus light a choice (the plain texel of
    // the menu window, as the panels' bars are drawn), over the taskbar.
    // ... and pulsing while an update waits (the Options menu's Updates page).
    int pc_pulse = imoq_dt_update_waiting() ? (int)(ccSys->count & 0x3F) : -1;
    if (pc_pulse > 0x1F) {
        pc_pulse = 0x3F - pc_pulse;
    }
    if ((pc_start_hover || pc_pulse >= 0) && DrawFlg != 1 && App == -1 && dtMenu && dtMenu->CheckMenuType() == -1 && pc_back.Shown(0)) {
        const float* b = pc_back.box[0];
        float x0 = (b[0] + pc_start_box[0] * (b[2] - b[0])) * 512.0f, x1 = (b[0] + pc_start_box[2] * (b[2] - b[0])) * 512.0f;
        float y0 = (b[1] + pc_start_box[1] * (b[3] - b[1])) * 448.0f, y1 = (b[1] + pc_start_box[3] * (b[3] - b[1])) * 448.0f;
        ccMenuWindow* w = dtMenu->menuWindow;
        w->SetTexPos(0x54, 0x80, 1);
        w->SetTexelSize(8, 8);
        w->SetDrawSize(x1 - x0, y1 - y0);
        w->SetPos(x0, y0);
        w->SetColor((ulong)0x80C0A060);
        w->SetAlpha(pc_start_hover ? 40 : 8 + pc_pulse * 2);
        w->MakePacket(0, 1);
    }

    for (n = 0; n < 6; n++) {
        view = Icon[n].AnimateForward();
        (Icon + n)[6].AnimateForward();
        switch (dsel) {
        case 7:
            if (n == 5) {
                PC_ICON_DRAW(n, Icon[11].Draw());
            }
            else {
                PC_ICON_DRAW(n, Icon[n].Draw());
            }
            break;
        case 6:
            if (n == 0) {
                PC_ICON_DRAW(n, Icon[6].Draw());
            }
            else {
                PC_ICON_DRAW(n, Icon[n].Draw());
            }
            break;
        default:
            if (n == dsel) {
                PC_ICON_DRAW(n, (Icon + dsel)[6].Draw());
            }
            else {
                PC_ICON_DRAW(n, Icon[n].Draw());
            }
            break;
        }
    }

    if (NewMail) {
        if (200 < infoFlg) {
            if (NewMail == 1) {
                Mailer->SetA(Mailer->InfoKanji, alpha);
                alpha -= 5 * PC_IsFixedTick();
            }

            if (alpha <= 0) {
                NewMail = 0;
            }
        }

        if (infoFlg < 200) {
            if (NewMail == 1) {
                if (alpha < 128) {
                    alpha += 5 * PC_IsFixedTick();
                    if (alpha >= 128) {
                        alpha = 128;
                    }

                    Mailer->SetA(Mailer->InfoKanji, alpha);
                }
            }
        }

        infoFlg = Mailer->InfoWindow();
    }
}

int Desktop_control::DrawLogo()
{
    int Inflg;
    int Outflg;
    int Titleflg;
    Inflg = 0;
    Outflg = 0;
    Titleflg = 0;

    switch (dsel) {
    case 6:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[0], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[0], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[5], 0);
                Title->SetAnm(ccsc, TitleLogo[0], 0);

                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();
            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
        }

        if ((Titleflg == 1) && (Inflg == 1) && (Outflg == 1)) {
            dsel = 0;
        }
        break;
    case 0:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[0], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[0], 0);
                Title->SetAnm(ccsc, TitleLogo[0], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Titleflg = Title->AnimateForward();
            Outflg = 1;

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[0], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[1], 0);
            Title->SetAnm(ccsc, TitleLogo[0], 0);
            Lock = 0;
        }

        Outflg = PageTitle_OUT->AnimateForward();
        Inflg = PageTitle_IN->AnimateForward();
        Titleflg = Title->AnimateForward();

        if (DrawFlg != 1) {
            PageTitle_OUT->Draw();

            PageTitle_IN->Draw();
        }
        else {
            return 1;
        }
        break;
    case 1:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[1], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                Title->SetAnm(ccsc, TitleLogo[1], 0);
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[1], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[0], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();

                if (StartFlg) {
                    PageTitle_OUT->Draw();
                }
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            Title->SetAnm(ccsc, TitleLogo[1], 0);
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[1], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[2], 0);
            Lock = 0;
        }

        Titleflg = Title->AnimateForward();
        Inflg = PageTitle_IN->AnimateForward();
        Outflg = PageTitle_OUT->AnimateForward();

        if (DrawFlg != 1) {
            PageTitle_IN->Draw();

            PageTitle_OUT->Draw();
        }
        else {
            return 1;
        }
        break;
    case 2:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[2], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[2], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[1], 0);
                Title->SetAnm(ccsc, TitleLogo[2], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();

                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[2], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[3], 0);
            Title->SetAnm(ccsc, TitleLogo[2], 0);
            Lock = 0;
        }

        Inflg = PageTitle_IN->AnimateForward();
        Outflg = PageTitle_OUT->AnimateForward();
        Titleflg = Title->AnimateForward();

        if (DrawFlg != 1) {
            PageTitle_IN->Draw();
            PageTitle_OUT->Draw();
        }
        else {
            return 1;
        }
        break;
    case 3:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[3], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[3], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[2], 0);
                Title->SetAnm(ccsc, TitleLogo[3], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[3], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[4], 0);
            Title->SetAnm(ccsc, TitleLogo[3], 0);
            Lock = 0;
        }

        Inflg = PageTitle_IN->AnimateForward();
        Outflg = PageTitle_OUT->AnimateForward();
        Titleflg = Title->AnimateForward();

        if (DrawFlg != 1) {
            PageTitle_IN->Draw();
            PageTitle_OUT->Draw();
        }
        else {
            return 1;
        }
        break;
    case 4:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[4], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                Title->SetAnm(ccsc, TitleLogo[4], 0);

                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[4], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[3], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            Title->SetAnm(ccsc, TitleLogo[4], 0);
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[4], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[5], 0);
            Lock = 0;
        }

        Inflg = PageTitle_IN->AnimateForward();
        Outflg = PageTitle_OUT->AnimateForward();
        Titleflg = Title->AnimateForward();

        if (DrawFlg != 1) {
            PageTitle_IN->Draw();
            PageTitle_OUT->Draw();
        }
        else {
            return 1;
        }
        break;
    case 5:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[5], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg) {
            if (Lock) {
                Title->SetAnm(ccsc, TitleLogo[5], 0);
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_R_I[5], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_L_O[4], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();
            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
            break;
        }
        if (Lock) {
            Title->SetAnm(ccsc, TitleLogo[5], 0);
            PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[4], 0);
            PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[5], 0);
            Lock = 0;
        }

        Inflg = PageTitle_IN->AnimateForward();
        Outflg = PageTitle_OUT->AnimateForward();
        Titleflg = Title->AnimateForward();
        if (DrawFlg != 1) {
            PageTitle_IN->Draw();
            PageTitle_OUT->Draw();
        }
        else {
            return 1;
        }
        break;
    case 7:

        if (Lock) {
            Logo->SetAnm(ccsc, LogoAnm[5], 0);
        }
        Logo->AnimateForward();
        Logo->Draw();

        if (LRflg != 1) {
            if (Lock) {
                Title->SetAnm(ccsc, TitleLogo[5], 0);
                PageTitle_IN->SetAnm(ccsc, PageTitleAnm_L_I[5], 0);
                PageTitle_OUT->SetAnm(ccsc, PageTitleAnm_R_O[0], 0);
                Lock = 0;
            }

            Inflg = PageTitle_IN->AnimateForward();
            Outflg = PageTitle_OUT->AnimateForward();
            Titleflg = Title->AnimateForward();

            if (DrawFlg != 1) {
                PageTitle_IN->Draw();
                PageTitle_OUT->Draw();
            }
            else {
                return 1;
            }
        }

        if ((Titleflg == 1) && (Inflg == 1) && (Outflg == 1)) {
            dsel = 5;
        }
        break;
    }

    if ((Titleflg == 1) && (Inflg == 1) && (Outflg == 1)) {
        StartFlg = 1;
        return 1;
    }

    PageTitle_IN->frameSpd = 768;
    PageTitle_OUT->frameSpd = 768;
    Title->frameSpd = 768;

    return 0;
}

void Desktop_control::DrawMailer()
{
    DrawBack();

    Logo->Draw();

    Mailview->AnimateForward();
}

void Desktop_control::DrawWebnews(int)
{
    int view;
    DrawBack();
    Logo->Draw();

    view = Webnews->AnimateForward();
    if (weber->PreMode == 3) {
        Webnews->Draw();
    }

    Webnews->Draw();

    if (view) {
        Webnews->SetAnm(ccsc, WebnewsAnm, 0);
    }
}

void Desktop_control::DrawAccess()
{
    int view;
    DrawBack();
    Logo->Draw();

    view = Acces->AnimateForward();

    Acces->Draw();

    if (view) {
        Acces->SetAnm(ccsc, AccesAnm, 0);
    }
}

void Desktop_control::DrawAudio()
{
    int view;

    DrawBack();
    Logo->Draw();

    view = Audio->AnimateForward();

    Audio->Draw();

    if (view) {
        Audio->SetAnm(ccsc, AudioAnm, 0);
    }
}

void Desktop_control::DrawData()
{
    int view;
    DrawBack();
    Logo->Draw();

    view = Data->AnimateForward();

    Data->Draw();

    if (view) {
        Data->SetAnm(ccsc, DataAnm[0], 0);
    }
}
