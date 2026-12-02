#include "source/testhook.h"
#include "source/desktop.h"
#include "source/namemsg.h"
#include "source/filelib.h"
#include "source/walltbl.h"
#include "source/ccSaveData.h"
#include "source/acces.h"
#include "source/audio.h"
#include "source/mailer.h"
#include "source/savedata.h"
#include "source/webnews.h"
#include "source/htmltbl.h"
#include "source/MediaTbl.h"
#include "source/mailtbl.h"
#include "source/menuwin.h"
#include "source/wavetbl.h"
#include "system/libccs.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

unsigned char DESKTOP_FLG;

void ccThDesktopDelete(void* data)
{
    delete (Desktop_control*)data;
    DESKTOP_FLG = 0;
    ccTestHook.desktopIdle = 0;
}

static ccFileList desktopFileList[2] = { { 3, "xddesk01.CCS" }, { -1, 0 } };

void ccAddRequestFileListDesktop()
{
    int No = saveData->GetDtWallpaper();

    ccAddFileList(desktopFileList);
    ccAddFileListOne(WallTbl[No].Wall);
}

void ccThDesktop(void* data)
{
    ccTscb* tsm;
    ccStream* ccsc;
    DESKTOP_FLG = 1;

    tsm = (ccTscb*)data;
    tsm->name = "DESKTOP";

    ccsc = ccStream::GetCCSAdrs("xddesk01");

    Desktop_control* desk = new Desktop_control;
    SetDeleteFunc(tsm, ccThDesktopDelete, desk);

    desk->SetStream(ccsc);
    desk->SetWall();

    ccBreathThread(1);

    desk->PlayOpening();

    desk->AddAllList();
    for (;;) {
        tsm->Breath(1);
        ccTestHook.desktopIdle = desk->check == 1 && desk->App == -1 && desk->StartFlg;
        if (ccTestHook.desktopIdle && ccTestHook.desktopLaunch > 0) {
            desk->App = ccTestHook.desktopLaunch - 1; // as confirming that icon does
            ccTestHook.desktopLaunch = 0;
            ccTestHook.desktopIdle = 0;
        }

        desk->SelectMode();

        desk->ChooseMode();
    }
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/desktop_registry.inc" // (the asset tools' text and tables)
#endif
