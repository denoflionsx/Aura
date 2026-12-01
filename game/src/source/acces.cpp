#include <iterator>
#include "source/acces.h"
#include "source/namemsg.h"
#include "imoq/vector.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/filelib.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/desktop_media.h"
#include "source/walltbl.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/thread.h"

#ifdef PC_PORT
#include "pc_input.h"

// The wallpaper list with the mouse: the one under the pointer is the cursor, a click takes it.
static PcHitItems<16> pc_wall_rows;
#define PC_ROW(items, n, stmt)                                                                                                                                           \
    do {                                                                                                                                                                 \
        (items).Begin();                                                                                                                                                 \
        stmt;                                                                                                                                                            \
        (items).End(n);                                                                                                                                                  \
    } while (0)
#else
#define PC_ROW(items, n, stmt) stmt
#endif
#include "imoq/text.h"

inline void SetViewFrame(ccLayer* l, float x, float y, float w, float h, float ay)
{
    l->view->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, ay);
}

int Acces_control::MainAcces_control()
{
    switch (Accesmode) {
    case 0:
        if (wallList.size() == 0) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                Accesmode = 3;
            }
            return 0;
        }

        SetData();
        Accesmode = 1;

        break;

    case 1:
        WallList();

    case 2:
        break;

    case 3:
        if (KillFlg == 0) {
            KillFlg++;
            break;
        }
        DelData();
        ResetData();
        return -1;
    }

    return Accesmode;
}

Acces_control::Acces_control()
{
    ResetData();
    listNO = 0;
    kanji = 0;
    mask = 0;
    scrmask = 0;
    ScrLayer = 0;
    ChangeFlg = 0;

    laysize.x = 180.0f;
    laysize.y = 130.0f;
    laysize.wid = 192.0f;
    laysize.hi = 178.0f;

    scrsize.x = 240.0f;
    scrsize.y = 12.0f;
    scrsize.hi = 156.0f;
    scrsize.wid = 5.0f;

    RepeatCount = 30;

    Numremit = 9;
    UpRemit = 2;
    shiftRemit = 6;

    PhantomFlg = 0;

    PhantomAnm = 0;
    int i;
    for (i = 0; i < std::ssize(PhantomCharFlg); i++) {
        PhantomCharFlg[i] = 0;
    }

    HideCharStr[0] = "ANM_xddw_tk0_a";
    HideCharStr[1] = "ANM_xddw_mm0_a";
    HideCharStr[2] = "ANM_xddw_ba0_a";
    HideCharStr[3] = "ANM_xddw_sb0_a";
    HideCharStr[4] = "ANM_xddw_cr0_a";
    HideCharStr[5] = "ANM_xddw_gk0_a";
    HideCharStr[6] = "ANM_xddw_bt0_a";
    HideCharStr[7] = "ANM_xddw_sr0_a";
    HideCharStr[8] = "ANM_xddw_an0_a";

    ViewCharStr[0] = "ANM_xddw_tk1_a";
    ViewCharStr[1] = "ANM_xddw_mm1_a";
    ViewCharStr[2] = "ANM_xddw_ba1_a";
    ViewCharStr[3] = "ANM_xddw_sb1_a";
    ViewCharStr[4] = "ANM_xddw_cr1_a";
    ViewCharStr[5] = "ANM_xddw_gk1_a";
    ViewCharStr[6] = "ANM_xddw_bt1_a";
    ViewCharStr[7] = "ANM_xddw_sr1_a";
    ViewCharStr[8] = "ANM_xddw_an1_a";

    wallProccess = 0;
}

Acces_control::~Acces_control()
{
    if (PhantomAnm) {
        delete[] PhantomAnm;
        PhantomAnm = 0;
    }
    if (kanji) {
        delete[] kanji;
        kanji = 0;
    }
    if (mask) {
        delete mask;
        mask = 0;
    }
    if (scrmask) {
        delete scrmask;
        scrmask = 0;
    }
    if (ScrLayer) {
        delete ScrLayer;
        ScrLayer = 0;
    }
}

void Acces_control::ResetData()
{
    pushflg = 0;
    pushcnt = 0;
    listNO = 0;
    MinMax = 0;
    Accesmode = 0;
    KillFlg = 0;
}

void Acces_control::SetData()
{
    int m;
    kanji = new ccKanji[WallNumber + 2];
    mask = new ccMask(2, 0);
    scrmask = new ccMask(3, 0);

    for (m = 0; m < WallNumber + 2; m++) {
        kanji[m].SetDrawLayer(layer);
        kanji[m].SetColor(7);
    }

    ScrLayer = new ccLayer(0x81, 0);
    SetViewFrame(ScrLayer, laysize.x, laysize.y, laysize.wid, laysize.hi, 1.0f);

    mask->SetDrawLayer(layer);
    mask->SetTex("xddesk01", "TEX_xddcurs1", 1);
    mask->SetTexPos(13, 0, 1);
    mask->SetSize(14, 11);

    scrmask->SetDrawLayer(ScrLayer);
    scrmask->SetTex("xddesk01", "TEX_xddcurs1", 1);
}

void Acces_control::ControlDataSet(ccLayer* TempLayer, ccAnm* Back, WallData* wall)
{
    layer = TempLayer;
    SetViewFrame(layer, laysize.x, laysize.y, laysize.wid, laysize.hi, 0.85714287f);
    OldWall = wall;
    ScrBack = Back;
}

void Acces_control::DelData()
{
    if (kanji) {
        delete[] kanji;
        kanji = 0;
    }
    if (mask) {
        delete mask;
        mask = 0;
    }
    if (scrmask) {
        delete scrmask;
        scrmask = 0;
    }
    if (ScrLayer) {
        delete ScrLayer;
        ScrLayer = 0;
    }
}

void Acces_control::AddWallList()
{
    const int totalWalls = ccGetWallCount();
    int unlockIdx = 0;
    for (int i = 0; i < totalWalls; ++i) {
        if (i == ORIGINAL_WALL_1 || i == ORIGINAL_WALL_2 || i == ORIGINAL_WALL_3) {
            continue;
        }
        if (WallOn(saveData, unlockIdx)) {
            wallList.push_back(&WallTbl[i]);
        }
        unlockIdx++;
    }

    wallList.push_back(&WallTbl[ORIGINAL_WALL_1]);
    wallList.push_back(&WallTbl[ORIGINAL_WALL_2]);
    wallList.push_back(&WallTbl[ORIGINAL_WALL_3]);
    WallNumber = static_cast<int>(wallList.size());
}

void Acces_control::WallList()
{
    if (ChangeFlg == 0) {
        ListMove();
    }

    SetLength();

    WriteList();

    if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1 && dtMenu->openReqNum < 0) {
        ccSeOn(4);
        if (ChangeFlg == 0) {
            ChangeFlg = 1;
        }
        game->enableReset = 0;
    }
    else if (ChangeFlg == 0 && (ccSys->pad[0].push & saveData->assignPADcancel)) {
        Accesmode = 3;
        ChangeFlg = 0;
    }

    if (ChangeFlg == 1) {
        ChangeFlg = ChangeWall();

        if (ChangeFlg == 0) {
            pushflg = 0;
            pushcnt = 0;
            game->SetEnableResetFlag(1);
        }
    }
}

void Acces_control::TimeAlphaCurDraw(int x, int y, int Modeflg)
{
    int TmpAlpha;
    int tp0;
    int tp1;
    int Sw;
    if ((Sw = ccSys->GetFrameRate()) == 2) {
        TmpAlpha = ccSys->count & 0x7F;
        tp0 = 0x40;
        tp1 = 0x80;
    }
    else {
        TmpAlpha = (ccSys->count * 5) % 0xA0;
        tp0 = 0x50;
        tp1 = 0xA0;
    }

    if (TmpAlpha >= tp0) {
        TmpAlpha = tp1 - TmpAlpha;
    }

    if (Modeflg) {
        mask->SetAlpha((int)(48.0f + TmpAlpha));
        mask->SetTexPos(0, 0, 1);
        mask->SetSize(13, 10);
    }
    else {
        mask->SetAlpha((int)(48.0f + TmpAlpha));
        mask->SetTexPos(13, 0, 1);
        mask->SetSize(14, 11);
    }

    mask->SetPos(x, y);
    mask->MakePacket(0, 1);
    mask->SendPacket();

    mask->SetAlpha(0x80);
}

void Acces_control::CheckPhantomWall(WallData* Data)
{
    static constexpr int kPhantomCharIds[] = { 42, 43, 44, 45, 46, 47, 48, 49, 50 };
    constexpr int kCount = static_cast<int>(std::size(kPhantomCharIds));

    if (strncmp("ANM_xddwal49_a", Data->AnmName, strlen("ANM_xddwal49_a")) == 0) {
        PhantomFlg = 1;

        if (PhantomAnm == nullptr) {
            PhantomAnm = new ccAnm[kCount];

            for (int i = 0; i < kCount; ++i) {
                PhantomCharFlg[i] = EventStatus(saveData, kPhantomCharIds[i]);
            }

            ccStream* phantCcsc = ccStream::GetCCSAdrs(Data->name);

            for (int i = 0; i < kCount; ++i) {
                PhantomAnm[i].SetAnm(phantCcsc, PhantomCharFlg[i] == 6 ? ViewCharStr[i] : HideCharStr[i], 0);
            }
        }
    }
    else {
        PhantomFlg = 0;
        delete[] PhantomAnm;
        PhantomAnm = nullptr;
    }
}

int Acces_control::ChangeWall()
{
    WallData* NewWall;
    ccStream* Backccsc;

    NewWall = wallList.at(listNO);

    switch (wallProccess) {
    case 0:

        if (NewWall->No != OldWall->No) {
            pushflg = 0;
            pushcnt = 0;

            tscb = ccStartThread(ccThWallLoad, 2, 0x800);
            tscb->param[0] = 0;
            tscb->SetParam(1, (spointer)NewWall->Wall);
            wallProccess++;
            break;
        }
        return 0;
    case 1:

        if (tscb->param[0]) {
            ccDeleteThread(tscb);

            Backccsc = ccStream::GetCCSAdrs(NewWall->name);

            ScrBack->SetAnm(Backccsc, NewWall->AnmName, 0);
            ScrBack->AnimateForward();

            saveData->dtWallpaper = NewWall->No;

            CheckPhantomWall(NewWall);

            wallProccess++;
        }
        break;
    case 2:

        ccFileListDeleteOne(OldWall->Wall);

        OldWall = NewWall;

        wallProccess = 0;

        return 0;
    }

    return 1;
}

void Acces_control::ccThWallLoad(void* tscbtemp)
{
    ccTscb* tsm;

    tsm = (ccTscb*)tscbtemp;

    tsm->name = "WALL LOAD";

    ccLoadFLAddOne((ccFileList*)tsm->param[1]);
    tsm->param[0] = 1;
    for (;;) {
        tsm->Breath(1);
    }
}

void Acces_control::DrawBack()
{
    if (mask) {
        mask->SendPacket();
    }
    if (scrmask) {
        scrmask->SendPacket();
    }
}

void Acces_control::PhantomDrawBack()
{
    for (int i = 0; i < static_cast<int>(std::size(PhantomCharFlg)); ++i) {
        PhantomAnm[i].AnimateForward();
        PhantomAnm[i].Draw();
    }
}

void Acces_control::SetLength()
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float Len;
    T = (float)(Numremit << 4) / (float)(WallNumber << 4);

    h = scrsize.hi * T;
    Temp = h;
    if (h > scrsize.hi) {
        Temp = scrsize.hi;
    }

    scrmask->SetTexPos(0, 23, 1);
    scrmask->SetTexelSize(7, 7);
    scrmask->SetDrawSize(scrsize.wid, Temp);

    x = laysize.wid - scrsize.wid;

    h = scrsize.hi - Temp;
    Len = h / (float)(WallNumber - Numremit);
    if (MinMax == WallNumber - Numremit) {
        y = scrsize.y + (scrsize.hi - Temp);
    }
    else {
        y = scrsize.y + Len * MinMax;
    }

    scrmask->SetPos(x, y);

    scrmask->MakePacket(0, 1);

    scrmask->SetTexPos(0, 23, 1);
    scrmask->SetTexelSize(7, 7);
    scrmask->SetDrawSize(laysize.wid - 21.0f, 2.0f);

    scrmask->SetPos(12.0f, 135.0f);

    scrmask->MakePacket(0, 1);
}

void Acces_control::WriteList()
{
    int counter;
    int n = counter = 0;
    char colortitle[34] = "";
    char colorfrom[20] = "";
    int csr;
    imoq::Vector<WallData*>::iterator theIterator;
    csr = 0;

    imoq::CopyText(colortitle, "#G");
    imoq::CopyText(colorfrom, "#G");

    for (theIterator = wallList.begin() + MinMax; theIterator != wallList.end(); theIterator++) {
        TempWall = *theIterator;

        if (listNO == n + MinMax) {
            imoq::AppendText(colortitle, TempWall->title);
            kanji[n].SetPos(32.0f, n * 17 + 3);
            PC_ROW(pc_wall_rows, n, kanji[n].Disp(colortitle, -1, 1.0f, 1.0f));
            csr = n * 17 + 7;

            kanji[WallNumber].SetPos(18.0f, 165.0f);
            kanji[WallNumber].Disp(TempWall->comment, -1, 1.0f, 1.0f);

            (kanji + WallNumber)[1].SetPos(18.0f, 186.0f);
            (kanji + WallNumber)[1].Disp(ccKanjiStrSeparate(TempWall->comment, 1), -1, 1.0f, 1.0f);
        }
        else {
            kanji[n].SetPos(32.0f, n * 17 + 3);
            PC_ROW(pc_wall_rows, n, kanji[n].Disp(TempWall->title, -1, 1.0f, 1.0f));
        }

        n++;
        if (n == Numremit) {
            break;
        }
    }

    TimeAlphaCurDraw(20, csr + 3, 0);
}

void Acces_control::ListMove()
{
    int SW;
    SW = 0;
#ifdef PC_PORT
    if (dtMenu->CheckMenuType() == -1) {
        int row = -1;
        int r = PC_ListPointer(pc_wall_rows, &row);
        if (r && row + MinMax < WallNumber && row + MinMax != listNO) {
            listNO = row + MinMax;
            ccSeOn(6);
        }
        if (r == 2) {
            PC_PadPress(saveData->assignPADok);
        }
    }
#endif
    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
    }

    if (KeyRepeat(0x1000)) {
        ccSeOn(6);
        listNO--;
        SW = 2;

        if (listNO < 0) {
            listNO = WallNumber - 1;
            MinMax = listNO - Numremit + 1;
            if (MinMax < 0) {
                MinMax = 0;
            }
        }
    }
    else if (KeyRepeat(0x4000)) {
        ccSeOn(6);
        listNO++;
        SW = 1;

        if (listNO > WallNumber - 1) {
            listNO = 0;
            MinMax = 0;
        }
    }

    int Listremit = WallNumber - (MinMax + Numremit);
    if (shiftRemit < listNO - MinMax) {
        if (SW == 1 && Listremit > 0) {
            MinMax++;
        }
    }

    if (SW == 2 && MinMax > 0) {
        if (listNO - UpRemit < MinMax) {
            MinMax--;
        }
    }
}
