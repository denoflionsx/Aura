// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 985 after 22
#pragma name_counter 900022 after 70
#pragma name_counter 1033 after 74
#pragma name_counter 1101 after 130
#include "source/namemsg.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/evmng.h"
#include "source/filelib.h"
#include "source/mother.h"
#include "source/opening.h"
#include "source/sndlib.h"
#include "source/DataControl.h"
#include "source/sdmng.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

static ccFileList DemoFileList[5] = {
    { 2, "TITLE1.CCS" }, { 2, "TITLE2.CCS" }, { 2, "TITLE3.CCS" }, { 2, "TITLE4.CCS" }, { -1, 0 },
};
static ccFileList DemoFileWINDOWList[2] = { { 2, "XWINDO10.CCS" }, { -1, 0 } };

void ccAddRequestFileListDemo()
{

    ccAddFileListOne(&DemoFileList[volumeNum - 1]);
    ccAddFileListOne(DemoFileWINDOWList);
}

// Unused; retail's link dropped it
ccMenuWindow* g_Windows;

static void ccThDemoDelete(void* data)
{
    ccOpening_Control* open;

    open = (ccOpening_Control*)data;
    delete open;
}

inline void ccDtMenu::SetDispFlag(short f)
{
    dispFlag = f;
}

void ccThDemo(void* data)
{
    int cnt;
    ccTscb* tsm;
    int flg = 0, ExitFlg = 0;
    char str[20] = "";
    ccOpening_Control* open;
    tsm = (ccTscb*)data;
    tsm->name = "DEMO";

    ccSqStop(0);

    open = new ccOpening_Control;


    open->SetVolCcs();





    while (!flg) {
        tsm->Breath(1);
        flg = open->PlayBootMemCard();
    }





    if (!ResetOpFlg) {
        flg = 0;
        ResetOpFlg = 1;

        dtMenu->dispFlag = 0;
    }
    else {
        flg = 1;
        dtMenu->dispFlag = flg;
        ccSetMainVol(saveData->mainVol);
        ccSqPlay(0);
    }





    SetDeleteFunc(tsm, ccThDemoDelete, open);
    do {








        while (!flg) {




            flg = open->LogoMain();
            tsm->Breath(1);
            if (flg) {
                dtMenu->SetDispFlag(1);
            }
        }




        open->PlayOpeningStream();

        flg = 0;


        while (!flg) {
            tsm->Breath(1);
            flg = cnt = open->Main();
        }

        switch (flg) {
        case 2:
            saveData->NewGame(0);
            ExitFlg = 1;
            break;

        case 3:
            saveData->LoadGame();
            ExitFlg = 1;
            break;

        case 4:
            ccStartEventConvert();
            saveData->ConvGame();
            ExitFlg = 1;
            break;

        case 5:
            ccSqStop(0);
            flg = 0;
            dtMenu->dispFlag = 0;
            open->m_LogoAct = 3;
            break;
        }

    } while (!ExitFlg);


    ccSqFade(0, 0, 8, 3);

    tsm->Breath(2);

    game->ChangeRequest(3, 7);
    for (;;) {
        tsm->Breath(1);
    }
}
