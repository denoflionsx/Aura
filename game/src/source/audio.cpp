// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 978 after 16
#pragma name_counter 985 after 22
#pragma name_counter 1498 after 200
#pragma name_counter 1556 after 248
#pragma name_counter 1837 after 447
#pragma name_counter 1961 after 542
#pragma name_counter 900016 after 611
#pragma name_counter 2030 after 613
#pragma name_counter 2132 after 698
#pragma name_counter 2370 after 887
#pragma name_counter 2413 after 926
#pragma name_counter 2518 after 1022
#include "source/namemsg.h"
#include "msl_vector.h"
#include "string.h"
#include "source/desktop_media.h"
#include "source/MediaTbl.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/stream.h"
#include "source/wavetbl.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "source/audio.h"

#ifdef PC_PORT
#include "pc_input.h"

// The audio player with the mouse: its two modes, then the list (music or movies) by row: the one
// under the pointer is the cursor, a click chooses it.
static PcHitItems<2> pc_audio_modes;
static PcHitItems<16> pc_audio_rows;
#define PC_ROW(items, n, stmt)                                                                                                                                           \
    do {                                                                                                                                                                 \
        (items).Begin();                                                                                                                                                 \
        stmt;                                                                                                                                                            \
        (items).End(n);                                                                                                                                                  \
    } while (0)
#else
#define PC_ROW(items, n, stmt) stmt
#endif

static void BgmRead(void* data);

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

inline void SetViewFrame(ccLayer* l, float x, float y, float w, float h, float ay)
{
#pragma stale_hascall(0, 0, 1)
    l->view->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, ay);
}

inline void SetDtBgm(ccSaveData* data, int number)
{
    data->dtBgm = number;
}

int Audio_control::MainAudio_control()
{
    int TempAccesmode;
    ccTscb* tsmWake;
    int m;
    switch (Accesmode) {
    case 0:




        SetData();
        Accesmode = 2;

        break;
    case 2:

        TempAccesmode = SelectMode();
        if (TempAccesmode) {
            Accesmode = TempAccesmode;
        }
        break;
    case 4:



        if (StrNumList.size() == 0) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                Accesmode = 2;
                ccSeOn(7);
            }
            return 0;
        }
        Strlist();
        break;
    case 5:


        if (PreviewCount == 30) {

            DrawBack();








            if (Strkanji) {
                delete[] Strkanji;
                Strkanji = 0;
            }
            if (kanji) {
                delete[] kanji;
                kanji = 0;
            }

            ccSndMoviePlayer(0, NowNum);
            ccSys->SetFrameRate(2);

            tsmWake = ccCheckThreadMovingName("DESKTOP");


            tsmWake->mask |= 2;



            ccSleepAllThread();

            SimplePlayStream(TempStr->StrNum);


            ccWakeAllThread();








            kanji = new ccKanji[Numremit];
            Strkanji = new ccKanji[Numremit];

            for (m = 0; m < Numremit; m++) {
                kanji[m].SetDrawLayer(layer);
                kanji[m].SetColor(7);
                Strkanji[m].SetDrawLayer(layer);
                Strkanji[m].SetColor(7);
            }


            ccSndMoviePlayer(1, NowNum);
            ccSys->SetFrameRate(1);

            tsmWake->mask &= ~2;

            scFadeDef->EntryFlash(30, 0x80000000);
        }


        Strlist();
        // The count leaves 30 on the frame the movie plays, tick or not, so it plays once.
        if ((PreviewCount == 30 || PC_IsFixedTick()) && --PreviewCount == -1) {
            Accesmode = 4;
            pushflg = 0;
            pushcnt = 0;
            game->SetEnableResetFlag(1);
        }
        break;
    case 1:


        if (WaveList.size() == 0) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                Accesmode = 2;
                ccSeOn(7);
            }
            return 0;
        }
        Wavelist();
    case 3:
        // FAKEMATCH
        TempAccesmode = Accesmode;
        break;
    case 6:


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

Audio_control::Audio_control()
{
    int checkListNo;
    int flg;
    char* Null; // Unused locals
    Null = "NULL";
    flg = 0;
    checkListNo = 0;
    NowNum = saveData->dtBgm;
    Strkanji = 0;
    kanji = 0;
    Infokanji = 0;
    mask = 0;
    scrmask = 0;
    ScrLayer = 0;
    PreviewCount = -1;
    AccsMode = 1;

    StrNumber = 0;
    WaveNumber = 0;

    Tmpsize.x = 130.0f;
    Tmpsize.y = 131.0f;
    Tmpsize.wid = 155.0f;
    Tmpsize.hi = 153.0f;

    laysize.x = 130.0f;
    laysize.y = 131.0f;
    laysize.wid = 305.0f;
    laysize.hi = 153.0f;

    scrsize.x = 246.0f;
    scrsize.y = 8.0f;
    scrsize.hi = 138.0f;
    scrsize.wid = 5.0f;
    loadFlag = 0;
    Numremit = 10;
    shiftRemit = 7;
    UpRemit = 2;
    RepeatCount = 30;

    ResetData();
}

Audio_control::~Audio_control()
{



    if (kanji) {
        delete[] kanji;
        kanji = 0;
    }
    if (Strkanji) {
        delete[] Strkanji;
        Strkanji = 0;
    }
    if (Infokanji) {
        delete[] Infokanji;
        Infokanji = 0;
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

void Audio_control::ResetData()
{
    pushflg = 0;
    MinMax = 0;
    pushcnt = 0;
    listNO = 0;

    Accesmode = 0;
    KillFlg = 0;
    if (NowNum == -1) {
        NowNum = -1;
    }
}

void Audio_control::SetData()
{
    int m;











    if (WaveNumber) {
        kanji = new ccKanji[Numremit];
    }
    if (StrNumber) {
        Strkanji = new ccKanji[Numremit];
    }
    Infokanji = new ccKanji[7];

    mask = new ccMask(2, 0);
    scrmask = new ccMask(2, 0);


    if (WaveNumber) {
        for (m = 0; m < Numremit; m++) {
            kanji[m].SetDrawLayer(layer);
            kanji[m].SetColor(7);
        }
    }

    if (StrNumber) {
        for (m = 0; m < Numremit; m++) {
            Strkanji[m].SetDrawLayer(layer);
            Strkanji[m].SetColor(7);
        }
    }

    for (m = 0; m < 7; m++) {
        Infokanji[m].SetDrawLayer(layer);
        Infokanji[m].SetColor(7);
    }

    ScrLayer = new ccLayer(0x81, 0);
    ScrLayer->SetFrame(Tmpsize.x, Tmpsize.y, Tmpsize.wid, Tmpsize.hi);

    mask->SetDrawLayer(layer);
    mask->SetTex("xddesk01", "TEX_xddcurs1", 1);

    scrmask->SetDrawLayer(ScrLayer);
    scrmask->SetTex("xddesk01", "TEX_xddcurs1", 1);
}

void Audio_control::ControlDataSet(ccLayer* TempLayer)
{

    layer = TempLayer;
    SetViewFrame(layer, laysize.x, laysize.y, laysize.wid, laysize.hi, 0.85714287f);

    ClearFlg = saveData->clearFlag;
}

void Audio_control::DelData()
{










    if (Infokanji) {
        delete[] Infokanji;
        Infokanji = 0;
    }
    if (Strkanji) {
        delete[] Strkanji;
        Strkanji = 0;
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

static inline int StrOn(ccSaveData* sd, int no)
{
    return *(no / 32 + sd->dtStrList) & (1 << (no % 32));
}

void Audio_control::AddWaveList()
{
    int Flg;
    int checkListNo;
    checkListNo = 0;


    for (;;) {
        if (strncmp(Wave[checkListNo].title, DESKTOP_MEDIA_END, sizeof(DESKTOP_MEDIA_END)) == 0) {
            break;
        }

        Flg = BgmOn(saveData, checkListNo);






        if (checkListNo < MAX_WAVE_NUM && Flg) {
            WaveList.push_back(&Wave[checkListNo]);
            WaveNumber = WaveList.size();
        }

        checkListNo++;
    }


    WaveList.push_back(&Wave[MAX_WAVE_NUM]);
    WaveNumber = WaveList.size();
}

void Audio_control::AddStrList()
{
    int Flg;

    int checkListNo = 0;
    int StrNum = 0;
    int StreamListNum[3] = { 18, 42, 63 };


    for (;;) {
        if (strncmp(Stream[checkListNo].name, DESKTOP_MEDIA_END, sizeof(DESKTOP_MEDIA_END)) == 0) {
            break;
        }

        Flg = StrOn(saveData, checkListNo);








        if (Flg) {
            StrList.push_back(&Stream[checkListNo]);
            StrNumber = StrList.size();




            if (checkListNo < StreamListNum[0]) {
                StrNum = 1;
            }
            else if (checkListNo < StreamListNum[1]) {
                StrNum = 2;
            }
            else if (checkListNo < StreamListNum[2]) {
                StrNum = 3;
            }
            else if (StreamListNum[2] <= checkListNo) {
                StrNum = 4;
            }

            StrNumList.push_back(StrNum);
        }

        checkListNo++;
    }
}

int Audio_control::SelectMode()
{
    char colortitle[30] = "";
    char NO[10] = "";
    char STR[20] = "";
    int Mode;
    Mode = 0;

    strcpy(colortitle, "#G");
#ifdef PC_PORT
    {
        int row = -1;
        int r = PC_ListPointer(pc_audio_modes, &row);
        if (r && row + 1 != AccsMode) {
            AccsMode = row + 1;
            ccSeOn(6);
        }
        if (r == 2) {
            PC_PadPress(saveData->assignPADok);
        }
    }
#endif
    if (KeyRepeat(0x1000)) {
        AccsMode--;
        ccSeOn(6);
    }
    else if (KeyRepeat(0x4000)) {
        AccsMode++;
        ccSeOn(6);
    }


    if (AccsMode <= 0) {
        AccsMode = 2;
    }
    if (AccsMode > 2) {
        AccsMode = 1;
    }
    if (ccSys->pad[0].push & saveData->assignPADok) {


        if (AccsMode == 2 && saveData->parodyFlag) {
            ccSeOn(20);
        }
        else {
            switch (AccsMode) {
            case 1:
                Mode = 1;
                break;
            case 2:
                Mode = 4;
                break;
            }
            listNO = 0;
            MinMax = 0;
            ccSeOn(4);
        }
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        Mode = 6;
    }

    switch (AccsMode) {
    case 1:
        strcat(colortitle, STR_SND_MODE);


        Infokanji[0].SetPos(34.0f, 60.0f);
        PC_ROW(pc_audio_modes, 0, Infokanji[0].Disp(colortitle));
        Infokanji[1].SetPos(34.0f, 95.0f);
        PC_ROW(pc_audio_modes, 1, Infokanji[1].Disp(STR_STR_MODE));
        TimeAlphaCurDraw(21, 65, 0);








        Infokanji[2].SetPos(165.0f, 140.0f);
        Infokanji[2].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 5));

        Infokanji[3].SetPos(165.0f, 157.0f);
        Infokanji[3].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 6));

        break;
    case 2:


        strcat(colortitle, STR_STR_MODE);

        Infokanji[0].SetPos(34.0f, 60.0f);
        PC_ROW(pc_audio_modes, 0, Infokanji[0].Disp(STR_SND_MODE));
        Infokanji[1].SetPos(34.0f, 95.0f);
        PC_ROW(pc_audio_modes, 1, Infokanji[1].Disp(colortitle));
        TimeAlphaCurDraw(21, 100, 0);

        if (saveData->clearFlag >= volumeNum) {








            Infokanji[2].SetPos(165.0f, 140.0f);
            Infokanji[2].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 3));

            Infokanji[3].SetPos(165.0f, 157.0f);
            Infokanji[3].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 4));
        }

        else if (saveData->parodyFlag) {








            Infokanji[2].SetPos(165.0f, 140.0f);
            Infokanji[2].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 9));

            Infokanji[3].SetPos(165.0f, 157.0f);
            Infokanji[3].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 10));
        }
        else {



            dec2sjis(volumeNum, NO, 2, 0);











            Infokanji[2].SetPos(165.0f, 140.0f);
            Infokanji[2].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 0));

            strcpy(STR, ccKanjiStrSeparate(STR_STR_LOCK, 1));
            strcat(STR, NO);
            strcat(STR, ccKanjiStrSeparate(STR_STR_LOCK, 2));

            Infokanji[3].SetPos(165.0f, 157.0f);
            Infokanji[3].Disp(STR);
        }
        break;
    }





    return Mode;
}

void Audio_control::Strlist()
{


    switch (Accesmode) {


    case 4:
        StartStream();

        if (PreviewCount == -1) {

            ListMove(listNO, MinMax, StrNumber);
        }


    case 5:
        SetLength(MinMax, StrNumber);


        WriteStrList(listNO, MinMax);
        break;
    }
}

void Audio_control::StartStream()
{


    if (PreviewCount == -1 && (ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1 && dtMenu->openReqNum < 0) {

        if (StrNumList[listNO] <= ClearFlg) {
            PreviewCount = 0;
            scFadeDef->EntryFlash3(30, 1, 1, 0x80000000, 0.0f, 0.0f, 512.0f, 384.0f);
            game->enableReset = 0;
        }
    }
    else if (PreviewCount == -1 && (ccSys->pad[0].push & saveData->assignPADcancel)) {
        Accesmode = 2;
        ccSeOn(7);
    }

    if (PC_IsFixedTick() && PreviewCount >= 0) {
        PreviewCount++;
    }
    if (PreviewCount == 30) {
        Accesmode = 5;
    }
}

#ifdef PC_PORT
#include "pc_vk_render.h"
void PC_RefreshLayerScreens();
#endif

void Audio_control::SimplePlayStream(int num)
{
    unsigned int bgcol;
    ccTscb* tsmStrm;
    ccStream* ccs;

#ifdef PC_PORT
    PC_SetStream3DOverride(1);
    PC_RefreshLayerScreens();
#endif
    bgcol = ccSys->bgColor;
    ccSys->SetClearColor(0);


    tsmStrm = ccStartThread((void (*)(void*))ccThExecuteStream, 0x21, 0x1000);



    tsmStrm->SetParam(0, num);




    while ((ccs = ccGetStreamAdrs()) == 0) {
        ccBreathThread(1);
    }

    while (!(ccs->state & 8)) {
        ccBreathThread(1);
    }




    for (;;) {

        if (tsmStrm->GetParamValue(0) == -1) {
            break;
        }


        ccBreathThread(1);
    }





    ccDeleteThread(tsmStrm);


    ccSys->SetClearColor(bgcol & 0xFFFFFF);
#ifdef PC_PORT
    PC_SetStream3DOverride(0);
    PC_RefreshLayerScreens();
#endif
}

void Audio_control::Wavelist()
{

    ListMove(listNO, MinMax, WaveNumber);


    SetLength(MinMax, WaveNumber);


    WriteList();


    ChangeWeve();
}

void Audio_control::ChangeWeve()
{
    int NO;
    if (loadFlag == 1) {
        if (bgmLoad->GetParamValue(1) == 1) {

            ccDeleteThread(bgmLoad);
            loadFlag = 0;



            game->SetEnableResetFlag(1);

            return;
        }
        return;
    }



    if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1 && dtMenu->openReqNum < 0) {
        ccSeOn(4);






        NO = WaveList[listNO]->NO;

        if (NO != NowNum && loadFlag != 1) {

            bgmLoad = ccStartThread(BgmRead, 0x10, 0x800);
            bgmLoad->SetParam(0, reinterpret_cast<spointer>(&Wave[NO]));
            bgmLoad->SetParam(1, 0);
            bgmLoad->SetParam(2, NowNum);
            loadFlag = 1;
            NowNum = NO;


            SetDtBgm(saveData, NowNum);


            game->enableReset = 0;
        }
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        Accesmode = 2;
        ccSeOn(7);
    }
}

void Audio_control::TimeAlphaCurDraw(int x, int y, int Modeflg)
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

inline void BgmChange(WaveData* w, int old)
{
    ccSndChangeData(w, old);
}

static void BgmRead(void* data)
{
    ccTscb* tsm;


    tsm = (ccTscb*)data;
    tsm->name = "LOAD_BGM";

    BgmChange((WaveData*)tsm->param[0], tsm->param[2]);
    tsm->param[1] = 1;
    for (;;) {
        tsm->Breath(1);
    }
}

void Audio_control::DrawBack()
{

    if (mask) {
        mask->SendPacket();
    }
    if (scrmask) {
        scrmask->SendPacket();
    }
}

void Audio_control::SetLength(int MinMax, int Number)
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float moveY;
    float Len;
    h = (float)(Number << 4);
    T = (float)(Numremit << 4) / h;

    h = scrsize.hi;
    Len = h * T;
    if (Len > h) {
        Len = h;
    }

    scrmask->SetTexPos(0, 23, 1);
    scrmask->SetTexelSize(7, 7);
    scrmask->SetDrawSize(scrsize.wid, Len);

    x = Tmpsize.wid - scrsize.wid - 3.0f;

    moveY = (float)(Number - Numremit);
    Temp = (scrsize.hi - Len) / moveY;
    if (listNO == Number - 1) {
        y = scrsize.y + (scrsize.hi - Len);
    }
    else {
        y = scrsize.y + Temp * MinMax;
    }

    scrmask->SetPos(x, y);

    scrmask->MakePacket(0, 1);
}
void Audio_control::WriteStrList(int listNO, int MinMax)
{
    int counter, n = 0;
    int BookLockFlg;



    char colortitle[34] = "";
    char colorfrom[20] = "";
    int csr;
    StrData* strList;
    StrData** theIterator;
    counter = 0; // UNUSED: for DWARF
    strcpy(colortitle, "#G");
    strcpy(colorfrom, "#G");






    for (theIterator = StrList.begin() + MinMax; theIterator != StrList.end(); theIterator++) {


        strList = *theIterator;
        BookLockFlg = StrNumList[n + MinMax];


        if (BookLockFlg <= ClearFlg) {

            if (listNO == n + MinMax) {

                strcat(colortitle, strList->name);
                Strkanji[n].SetPos(32.0f, n * 17 + 5);
                PC_ROW(pc_audio_rows, n, Strkanji[n].Disp(colortitle));
                csr = n * 17 + 10;
                TempStr = strList;







                Infokanji[2].SetPos(165.0f, 140.0f);
                Infokanji[2].Disp(strList->comment);

                Infokanji[3].SetPos(165.0f, 157.0f);
                Infokanji[3].Disp(ccKanjiStrSeparate(strList->comment, 1));
            }
            else {

                Strkanji[n].SetColor(7);
                Strkanji[n].SetPos(32.0f, n * 17 + 5);
                PC_ROW(pc_audio_rows, n, Strkanji[n].Disp(strList->name));
            }
        }
        else {

            if (listNO == n + MinMax) {

                strcat(colortitle, strList->name);
                Strkanji[n].SetPos(32.0f, n * 17 + 5);
                PC_ROW(pc_audio_rows, n, Strkanji[n].Disp(colortitle));
                csr = n * 17 + 10;
                TempStr = strList;







                Infokanji[2].SetPos(165.0f, 140.0f);
                Infokanji[2].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 7));

                Infokanji[3].SetPos(165.0f, 157.0f);
                Infokanji[3].Disp(ccKanjiStrSeparate(STR_STR_LOCK, 8));
            }
            else {

                Strkanji[n].SetColor(0);
                Strkanji[n].SetPos(32.0f, n * 17 + 5);
                PC_ROW(pc_audio_rows, n, Strkanji[n].Disp(strList->name));
                Strkanji[n].SetColor(7);
            }
        }

        n++;
        if (n == Numremit) {
            break;
        }
    }



    TimeAlphaCurDraw(20, csr + 1, 0);
}

void Audio_control::WriteList()
{
    int counter;
    int n = counter = 0;
    char colortitle[34] = "";
    char colorfrom[20] = "";
    int csr;
    WaveData** theIterator;
    strcpy(colortitle, "#G");
    strcpy(colorfrom, "#G");





    for (theIterator = WaveList.begin() + MinMax; theIterator != WaveList.end(); theIterator++) {


        TempWave = *theIterator;


        if (listNO == n + MinMax) {


            strcat(colortitle, TempWave->title);

            kanji[n].SetPos(32.0f, n * 17 + 5);
            PC_ROW(pc_audio_rows, n, kanji[n].Disp(colortitle));
            csr = n * 17 + 10;








            Infokanji[2].SetPos(165.0f, 140.0f);
            Infokanji[2].Disp(TempWave->comment);

            Infokanji[3].SetPos(165.0f, 157.0f);
            Infokanji[3].Disp(ccKanjiStrSeparate(TempWave->comment, 1));
        }
        else {



            kanji[n].SetPos(32.0f, n * 17 + 5);
            PC_ROW(pc_audio_rows, n, kanji[n].Disp(TempWave->title));
        }

        n++;
        if (n == Numremit) {
            break;
        }
    }


    TimeAlphaCurDraw(20, csr + 1, 0);
}

void Audio_control::ListMove(int& listNO, int& MinMax, int& Number)
{
    int SW;
    int Listremit;
    SW = 0;


    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
    }


    if (!loadFlag) {
#ifdef PC_PORT
        if (dtMenu->CheckMenuType() == -1) {
            int row = -1;
            int r = PC_ListPointer(pc_audio_rows, &row);
            if (r && row + MinMax < Number && row + MinMax != listNO) {
                listNO = row + MinMax;
                ccSeOn(6);
            }
            if (r == 2) {
                PC_PadPress(saveData->assignPADok);
            }
        }
#endif
        if (KeyRepeat(0x1000)) {

            listNO--;
            SW = 2;

            if (listNO < 0) {
                listNO = Number - 1;
                MinMax = listNO - Numremit + 1;
                if (MinMax < 0) {
                    MinMax = 0;
                }
            }
            ccSeOn(6);
        }
        else if (KeyRepeat(0x4000)) {

            listNO++;
            ccSeOn(6);
            SW = 1;

            if (listNO > Number - 1) {
                listNO = 0;
                MinMax = 0;
            }
        }
    }
    else {


        return;
    }













































































    Listremit = Number - (MinMax + Numremit);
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

// FAKEMATCH
static WaveData* DroppedWaveAt(Audio_control* ac, int n)
{
    return ac->WaveList.at(n);
}
