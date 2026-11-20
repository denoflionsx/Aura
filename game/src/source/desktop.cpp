#include "source/namemsg.h"
#include "source/desktop.h"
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

unsigned char DESKTOP_FLG;

static ccFileList desktopFileList[2] = { { 3, "xddesk01.CCS" }, { -1, 0 } };

void ccThDesktopDelete(void* data)
{
    delete (Desktop_control*)data;
    DESKTOP_FLG = 0;
}

void ccAddRequestFileListDesktop()
{
    int No;

    No = saveData->GetDtWallpaper();
    ccAddFileList(desktopFileList);
    ccAddFileListOne(WallTbl[No].Wall);
}

void ccThDesktop(void* data)
{
    ccTscb* tsm;
    ccStream* ccsc;
    Desktop_control* desk;

    DESKTOP_FLG = 1;
    tsm = (ccTscb*)data;
    tsm->name = "DESKTOP";
    ccsc = ccStream::GetCCSAdrs("xddesk01");
    desk = new Desktop_control;
    tsm->func = ccThDesktopDelete;
    tsm->tmng = desk;
    desk->SetStream(ccsc);
    desk->SetWall();
    ccBreathThread(1);
    desk->PlayOpening();
    desk->AddAllList();
    for (;;) {
        tsm->Breath(1);
        desk->SelectMode();
        desk->ChooseMode();
    }
}
