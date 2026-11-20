#include "stdio.h"
#include "string.h"
#include "source/savedata.h"
#include "source/ccSaveData.h"
#include "source/menuwin.h"
#include "source/mother.h"
#include "source/sdmng.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"

#include "source/namemsg.h"

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

int SaveData_control::MainSaveData_control()
{
    switch (SaveMode) {
    case 0:
        SaveMode = 1;
        saveSys->SlotSelectReq();
        break;
    case 1:
        SlotSelect();
        break;
    case 7:
        if (delcount < 0) {
            delcount++;
            break;
        }

        ResetData();
        DelData();
        return -1;
    case 2:
        SlotStateData();
        break;
    case 4:
        Slot_control();
        break;
    case 5:
        Slot_control();
        break;
    case 6:
        SaveData();
        break;
    case 8:
        ReCheckData();
    }

    return 0;
}

void SaveData_control::SetData(ccStream* ccsc, ccLayer* TempLay)
{
    mask = new ccMask(10, 0);
    info = new ccMask(WID * HI, 0);
    icon = new ccMask(3, 0);
    Layer = TempLay;
    SetFrameOf(0.0f, 0.0f, 512.0f, 448.0f, 256.0f, 224.0f, 1.0f, 1.0f, Layer);
    infoLayer = new ccLayer(0x81, 0);
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 1)
    SetFrameOf(0.0f, 0.0f, 512.0f, 448.0f, 256.0f, 224.0f, 1.0f, 0.85714287f, infoLayer);
    CurLayer = new ccLayer(0x80, 0);
    CurLayer->view->SetFrame(0.0f, 0.0f, 512.0f, 448.0f, 256.0f, 224.0f, 1.0f, 1.0f);
    menuWindow = new ccMenuWindow;
    menuWindow->SetPrim(0xC0, 0);
    menuWindow->SetDrawLayer(infoLayer);
    mask->SetDrawLayer(Layer);
    mask->SetTex("xddesk01", "TEX_xddcurs1", 1);
    mask->SetTexPos(13, 0, 1);
    mask->SetSize(14, 11);
    info->SetDrawLayer(Layer);
    info->SetTex("xddesk01", "TEX_xddcurs1", 1);
    info->SetTexPos(13, 0, 1);
    info->SetSize(14, 11);
    icon->SetDrawLayer(infoLayer);
    icon->SetTex("xddesk01", "TEX_xddcurs1", 1);
    icon->SetTexPos(13, 0, 1);
    icon->SetSize(14, 11);
    Back = new ccAnm[3];
    Back[0].SetAnm(ccsc, "ANM_xddsel60", 0);
    Back[1].SetAnm(ccsc, "ANM_xddsel61", 0);
    Back[2].SetAnm(ccsc, "ANM_xddsel62", 0);
    Back[0].AnimateForward();
    Back[1].AnimateForward();
    Back[2].AnimateForward();
    kanji = new ccKanji[5];
    for (int m = 0; m < 5; m++) {
        kanji[m].SetDrawLayer(infoLayer);
        kanji[m].SetColor(7);
    }

    infokanji = new ccKanji[4];
    for (int m = 0; m < 4; m++) {
        infokanji[m].SetDrawLayer(infoLayer);
        infokanji[m].SetColor(7);
    }

    diakanji = new ccKanji[2];
    for (int m = 0; m < 2; m++) {
        diakanji[m].SetDrawLayer(CurLayer);
        diakanji[m].SetColor(7);
    }
}

void SaveData_control::DelData()
{
    if (icon) {
        delete icon;
    }

    if (info) {
        delete info;
    }

    if (infokanji) {
        delete[] infokanji;
    }

    if (kanji) {
        delete[] kanji;
    }

    if (diakanji) {
        delete[] diakanji;
    }

    if (CurLayer) {
        delete CurLayer;
    }

    if (menuWindow) {
        delete menuWindow;
    }

    delete mask;
    delete[] Back;
    delete infoLayer;
    icon = 0;
    mask = 0;
    Back = 0;
    infoLayer = 0;
    info = 0;
    infokanji = 0;
    kanji = 0;
    PacketFlg = 0;
    CurLayer = 0;
    diakanji = 0;
    menuWindow = 0;
}

SaveData_control::SaveData_control()
{
    ResetData();
    laysize.x = 114.0f;
    laysize.y = 125.0f;
    laysize.wid = 285.0f;
    laysize.hi = 175.0f;
    MoveY = 11.3f;
    WID = 20;
    HI = 7;
    dialog = 0;
    Windowsize.x = 204.0f;
    Windowsize.y = 260.0f;
    Windowsize.wid = WID * 8;
    Windowsize.hi = HI * 8;
    Mojipos.x = 177.0f;
    Mojipos.y = 153.0f;
    Mojipos.wid = 285.0f;
    Mojipos.hi = 175.0f;
    InfoMojipos.x = 177.0f;
    InfoMojipos.y = 240.0f;
    InfoMojipos.wid = WID * 8;
    InfoMojipos.hi = HI * 8;
    YNpos.x = 204.0f;
    YNpos.y = 260.0f;
    YNpos.wid = WID * 8;
    YNpos.hi = HI * 8;
    CurLayer = 0;
    diakanji = 0;
    mask = 0;
    Back = 0;
    info = 0;
    icon = 0;
    infoLayer = 0;
    kanji = 0;
    Oldkanji = 0;
    ProcChar = 0;
    infokanji = 0;
    PacketFlg = 0;
    RecheckFlg = 0;
    menuWindow = 0;
    alpha = 0;
    ParFlg = 1;
    RepeatCount = 30;
    tempPN = 1;
}

SaveData_control::~SaveData_control()
{
    if (icon) {
        delete icon;
    }

    if (diakanji) {
        delete[] diakanji;
    }

    if (CurLayer) {
        delete CurLayer;
    }

    if (mask) {
        delete mask;
    }

    if (info) {
        delete info;
    }

    if (Back) {
        delete[] Back;
    }

    if (infoLayer) {
        delete infoLayer;
    }

    if (kanji) {
        delete[] kanji;
    }

    if (infokanji) {
        delete[] infokanji;
    }

    if (menuWindow) {
        delete menuWindow;
    }
}

void SaveData_control::ReCheckData()
{
    SetSavePar(&m_DammyInfoState, TempListNo);
    InfoWindow(SubCh, 0);
    SlotStateData();
}

void SaveData_control::ResetData()
{
    fn = -1;
    NowSaveNo = 0;
    listNO = 1;
    SaveMode = 0;
    pushflg = 0;
    pushcnt = 0;
    Slot = saveSys->port;
    SubMode = 0;
    Slot1Max = 12;
    Slot2Max = 12;
    delcount = 0;
}

void SaveData_control::DrawBack()
{
    switch (SaveMode) {
    case 0:
        if (Back) {
            Back->Draw();
        }
        break;
    case 2:
        if (Back) {
            Back->Draw();
        }
        break;
    case 1:
        if (Back) {
            Back->Draw();
        }
        break;
    case 4:
        DrawCur();
        Back[1].Draw();
        break;
    case 5:
        DrawCur();
        Back[2].Draw();
        break;
    case 6:
        DrawCur();
        tempback->Draw();
        break;
    case 7:
        Back->Draw();
        break;
    case 8:
        DrawCur();
        tempback->Draw();
        break;
    }
}

void SaveData_control::DiaWindow()
{
    char ColStr[10] = "";

    strcpy(ColStr, "#G");
    diakanji[0].SetAlpha(alpha);
    diakanji[1].SetAlpha(alpha);
    if (KeyRepeat(0x1000)) {
        ccSeOn(6);
        dialog++;
    }
    else if (KeyRepeat(0x4000)) {
        ccSeOn(6);
        dialog--;
    }

    if (dialog > 1) {
        dialog = 0;
    }

    if (dialog < 0) {
        dialog = 1;
    }

    if (!dialog) {
        strcat(ColStr, STR_NO);
        diakanji[1].SetPos(YNpos.x + 50.0f, YNpos.y + 16.0f);
        diakanji[1].Disp(STR_YES, -1, 1.0f, 1.0f);
        diakanji[0].SetPos(YNpos.x + 50.0f, YNpos.y + 32.0f);
        diakanji[0].Disp(ColStr, -1, 1.0f, 1.0f);
        TimeAlphaCurDraw(YNpos.x + 35.0f, YNpos.y + 32.0f + 2.0f, 1);
    }
    else {
        strcat(ColStr, STR_YES);
        diakanji[1].SetPos(YNpos.x + 50.0f, YNpos.y + 16.0f);
        diakanji[1].Disp(ColStr, -1, 1.0f, 1.0f);
        diakanji[0].SetPos(YNpos.x + 50.0f, YNpos.y + 32.0f);
        diakanji[0].Disp(STR_NO, -1, 1.0f, 1.0f);
        TimeAlphaCurDraw(YNpos.x + 35.0f, YNpos.y + 16.0f + 2.0f, 1);
    }

    info->SetAlpha(alpha);
    ResWindow();
    info->SendPacket();
    alpha += 8;
    if (alpha >= 0x80) {
        alpha = 0x80;
    }
}

void SaveData_control::DrawCur()
{
    float X;
    float Y;

    X = laysize.x;
    Y = (float)(laysize.y) + MoveY * listNO + MoveY + 3.0f;
    TimeAlphaCurDraw(X, Y, 0);
}

void SaveData_control::TimeAlphaCurDraw(int x, int y, int Modeflg)
{
    int TmpAlpha;
    int TmpAlpha2;
    int tp0;
    int tp1;
    int Sw;
    int pn;

    Sw = ccSys->GetFrameRate();
    if (Sw == 2) {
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
        TmpAlpha2 = alpha < 48.0f + TmpAlpha ? alpha : (int)(48.0f + TmpAlpha);
        mask->SetAlpha(TmpAlpha2);
        mask->SetTexPos(0, 0, 1);
        mask->SetSize(13, 10);
    }
    else {
        pn = saveSys->GetResult();
        if (pn & 0x8000) {
            TmpAlpha = 0x50;
        }

        if (pn & 0x3000) {
            TmpAlpha = 0x50;
        }

        if (pn & 0x10000) {
            TmpAlpha = 0x50;
        }

        mask->SetAlpha((int)(48.0f + TmpAlpha));
        mask->SetTexPos(13, 0, 1);
        mask->SetSize(14, 11);
    }

    mask->SetPos(x, y);
    mask->MakePacket(0, 1);
    mask->SendPacket();
    mask->SetAlpha(0x80);
}

void SaveData_control::DispButton(int dx, int dy)
{
    float spd;
    int bn;
    float sp0;
    float sp1;
    int cc;
    float x;
    float y;

    if (ccSys->GetFrameRate() == 2) {
        spd = ccSys->count % 24;
        sp0 = 12.0f;
        sp1 = 24.0f;
    }
    else {
        spd = ccSys->count % 48;
        sp0 = 24.0f;
        sp1 = 48.0f;
    }

    if (spd >= sp0) {
        spd = sp1 - spd;
    }

    bn = 16.0f + 112.0f * spd / sp0;
    cc = bn;
    spd = 128.0f - cc;
    spd /= 600.0f;
    spd += 0.9f;
    spd = spd * 0.9;
    x = dx;
    y = dy;
    icon->SetTexPos(28, 0, 1);
    icon->SetSize(16, 16);
    icon->SetPos(x, y);
    icon->SetCenter(-8.0f, -8.0f);
    icon->Scale(spd);
    icon->MakePacket(0, 1);
    icon->SetCenter(0.0f, 0.0f);
    icon->SendPacket();
}

void SaveData_control::SlotSelect()
{
    int pn;
    char* str;

    if (SaveMode == 1) {
        TimeAlphaCurDraw(laysize.x - 2.0f, laysize.y + Slot * 36 + 14.0f, 0);
    }

    if (KeyRepeat(0x1000)) {
        Slot--;
        ccSeOn(6);
    }
    else if (KeyRepeat(0x4000)) {
        Slot++;
        ccSeOn(6);
    }
    else if (ccSys->pad[0].push & saveData->assignPADok) {
        SaveMode = 2;
        listNO = saveSys->fileNum + 1;
        dialog = 0;
        ccSeOn(4);
        saveSys->LoadInfoReq(Slot);
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        SaveMode = 7;
    }

    if (Slot < 0) {
        Slot = 1;
    }

    if (Slot > 1) {
        Slot = 0;
    }

    pn = saveSys->GetResult();
    str = saveSys->GetMessage(pn);
    if (str) {
        InfoWindow(str, pn);
    }
}

void SaveData_control::SlotStateData()
{
    int pn;
    char* str;

    pn = saveSys->GetResult();
    if (pn == 0) {
        SaveMode = 1;
        dialog = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 2) {
        SaveMode = 2;
        listNO = 1;
        dialog = 0;
        saveSys->LoadInfoReq(Slot);
    }

    if (pn == 1) {
        if (Slot == 0) {
            SaveMode = 4;
        }
        else {
            SaveMode = 5;
        }

        dialog = 0;
        saveSys->SaveSelectReq();
    }

    if (pn & 0x3000) {
        if (tempPN && (pn & 0xFFF) == 0x22) {
            ccSeOn(0x4A);
            tempPN = 0;
        }

        if (tempPN && (pn & 0xFFF) == 0x26) {
            ccSeOn(0x4A);
            tempPN = 0;
        }

        if (ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel)) {
            ccSeOn(4);
            saveSys->NextProccess(0);
            alpha = 0;
            tempPN = 1;
        }
    }

    if (pn & 0x8000) {
        PacketFlg = 1;
        DiaWindow();
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            dialog = 0;
            ccSeOn(7);
            saveSys->NextProccess(dialog);
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            alpha = 0;
            ccSeOn(4);
            saveSys->NextProccess(dialog);
        }
    }

    str = saveSys->GetMessage(pn);
    if (str) {
        InfoWindow(str, pn);
    }
}

void SaveData_control::Slot_control()
{
    int pn;
    char* str;

    pn = saveSys->GetResult();
    if (pn == 0) {
        SaveMode = 1;
        dialog = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 2) {
        SaveMode = 2;
        listNO = 1;
        dialog = 0;
        saveSys->LoadInfoReq(Slot);
    }

    if (pn == 1) {
        SaveMode = 2;
        listNO = 1;
        dialog = 0;
        saveSys->LoadInfoReq(Slot);
    }

    if (pn & 0x3000) {
        if (ccSys->pad[0].push & saveData->assignPADok) {
            alpha = 0;
            ccSeOn(4);
            saveSys->NextProccess(0);
        }
    }

    if (pn & 0x8000) {
        PacketFlg = 1;
        DiaWindow();
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            dialog = 0;
            ccSeOn(7);
            saveSys->NextProccess(dialog);
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            ccSeOn(4);
            saveSys->NextProccess(dialog);
        }
    }

    str = saveSys->GetMessage(pn);
    if (str) {
        InfoWindow(str, pn);
    }

    if (pn == 4 || pn == 0x19) {
        ListMove();
        fn = listNO - 1;
        infoState = saveSys->GetInfo(fn);
        if (ParFlg) {
            if (SaveMode != 1) {
                SetSavePar(infoState, fn);
            }
        }
        else {
            ParFlg = 1;
        }

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            listNO = 1;
            SaveMode = 1;
            ccSeOn(7);
            saveSys->SlotSelectReq();
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            if (Slot == 0) {
                tempback = &Back[1];
            }
            else {
                tempback = &Back[2];
            }

            fn = listNO - 1;
            TempListNo = fn;
            SaveMode = 6;
            dialog = 0;
            alpha = 0;
            ccSeOn(4);
            saveSys->SaveDataReq(fn);
        }
    }
}

void SaveData_control::SetSavePar(ccSaveDataInfo* infoState, int no)
{
    char LV[10] = "";
    char H[10] = "";
    char M[10] = "";
    char S[10] = "";
    char VOLNUM[10] = "";
    char NO[10] = "";
    char Str_LV[20] = "";
    char Str_TIME[40] = "";
    char Str_Info[30] = "";
    char Str_Par[50] = "";
    int playtime;
    int hour;
    int minute;
    int second;
    int n;

    playtime = infoState->playtime;
    hour = playtime / 216000;
    playtime -= hour * 216000;
    minute = playtime / 3600;
    playtime -= minute * 3600;
    second = playtime / 60;
    if (infoState->clearFlag >= volumeNum) {
        dec2sjis(infoState->clearFlag, VOLNUM, 1, 0);
        dec2sjis(no + 1, NO, 2, 2);
        sprintf(Str_Par, "%s%s", STR_DATA, NO);
        sprintf(Str_Info, "%s%s%s", "Vol.", VOLNUM, STR_CLEAR);
        for (n = 0; n < 5; n++) {
            kanji[n].SetColor(6);
        }
    }
    else if (infoState->parodyFlag) {
        dec2sjis(no + 1, NO, 2, 2);
        sprintf(Str_Par, "%s%s", STR_DATA, NO);
        sprintf(Str_Info, "%s", STR_PARODY);
        for (n = 0; n < 5; n++) {
            kanji[n].SetColor(18);
        }
    }
    else {
        dec2sjis(no + 1, NO, 2, 2);
        sprintf(Str_Par, "%s%s", STR_DATA, NO);
        for (n = 0; n < 5; n++) {
            kanji[n].SetColor(7);
        }
    }

    if (infoState->status) {
        dec2sjis(infoState->level, LV, 2, 2);
        dec2sjis(hour, H, 3, 1);
        dec2sjis(minute, M, 2, 2);
        dec2sjis(second, S, 2, 2);
        strcpy(Str_LV, STR_LV);
        strcat(Str_LV, LV);
        sprintf(Str_TIME, "%s %s:%s:%s", STR_ALLTIME, H, M, S);
        kanji[3].SetPos(Mojipos.x, Mojipos.y);
        kanji[3].Disp(Str_Par, -1, 1.0f, 1.0f);
        kanji[4].SetPos(Mojipos.x, Mojipos.y + 16.0f);
        kanji[4].Disp(Str_Info, -1, 1.0f, 1.0f);
        kanji[0].SetPos(Mojipos.x, Mojipos.y + 32.0f);
        kanji[0].Disp(Str_LV, -1, 1.0f, 1.0f);
        kanji[1].SetPos(Mojipos.x, Mojipos.y + 48.0f);
        kanji[1].Disp(infoState->name, -1, 1.0f, 1.0f);
        kanji[2].SetPos(Mojipos.x, Mojipos.y + 64.0f);
        kanji[2].Disp(Str_TIME, -1, 1.0f, 1.0f);
    }
    else {
        for (n = 0; n < 5; n++) {
            kanji[n].SetColor(7);
        }

        kanji[2].SetPos(Mojipos.x, Mojipos.y + 16.0f);
        kanji[2].Disp(STR_NODETA, -1, 1.0f, 1.0f);
    }
}

void SaveData_control::SaveData()
{
    unsigned char LV[10] = "";
    int pn;
    char* str;

    pn = saveSys->GetResult();
    if (pn == 0) {
        SaveMode = 1;
        dialog = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 1) {
        pushflg = 0;
        pushcnt = 0;
        RecheckFlg = 1;
        SaveMode = 8;
        dialog = 0;
        saveSys->LoadInfoReq(Slot);
    }

    if (pn & 0x3000) {
        if (tempPN && (pn & 0xFFF) == 0x1C) {
            ccSeOn(0x4A);
            tempPN = 0;
        }

        if (ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel)) {
            alpha = 0;
            tempPN = 1;
            ccSeOn(4);
            saveSys->NextProccess(0);
            m_DammyInfoState = *infoState;
        }
    }

    if (pn & 0x8000) {
        if (!PacketFlg) {
            PacketFlg = 1;
        }

        DiaWindow();
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            dialog = 0;
            ccSeOn(7);
            saveSys->NextProccess(dialog);
            m_DammyInfoState = *infoState;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            ccSeOn(4);
            saveSys->NextProccess(dialog);
            m_DammyInfoState = *infoState;
        }

        SetSavePar(infoState, fn);
    }

    str = saveSys->GetMessage(pn);
    if (str) {
        SubCh = str;
    }

    if (str) {
        InfoWindow(str, pn);
    }

    if (RecheckFlg == 1) {
        SetSavePar(&m_DammyInfoState, TempListNo);
        InfoWindow(SubCh, 0);
        RecheckFlg = 0;
    }

    if (pn == 4) {
        SetSavePar(infoState, fn);
    }
}

void SaveData_control::ListMove()
{
    if (KeyRepeat(saveData->assignPADcancel)) {
        pushflg = 0;
        pushcnt = 0;
    }

    if (KeyRepeat(0x1000)) {
        listNO--;
        if (listNO <= 0) {
            listNO = 12;
        }

        ccSeOn(6);
        ParFlg = 0;
    }
    else if (KeyRepeat(0x4000)) {
        listNO++;
        ccSeOn(6);
        if (listNO > 12) {
            listNO = 1;
        }

        ParFlg = 0;
    }
}

void SaveData_control::InfoWindow(char* str, int pn)
{
    int hi;
    int Max;
    int n;
    ccLayer* lw;

    hi = 16;
    Max = 4;
    n = 0;
    if (str) {
        for (; n < Max; n++) {
            infokanji[n].SetPos(InfoMojipos.x, InfoMojipos.y + n * hi);
            if (strcmp(ccKanjiStrSeparate(str, n), "") == 0) {
                break;
            }

            infokanji[n].Disp(ccKanjiStrSeparate(str, n), -1, 1.0f, 1.0f);
        }
    }

    if (pn & 0x3000) {
        DispButton(InfoMojipos.x + hi * 7.5, InfoMojipos.y + n * hi + 16.0f);
    }

    switch (pn & 0xFFF) {
    case 0x1A:
    case 0x1B:
    case 0x20:
    case 0x21:
    case 0x24:
    case 0x25:
        if (!(pn & 0xB000)) {
            menuWindow->SetType(1);
            menuWindow->SetPos(InfoMojipos.x + hi * 7.5, InfoMojipos.y + n * hi + 16.0f);
            menuWindow->DispPageCursol(1);
            menuWindow->SendPacket();
            lw = menuWin->GetDrawLayer();
            menuWin->SetDrawLayer(infoLayer);
            menuWin->Trans();
            menuWin->layer = lw;
        }
    }
}

// Frame behind the yes/no question
void SaveData_control::ResWindow()
{
    int X;
    int Y;
    int na;

    na = 0; // UNUSED: for DWARF
    X = 0;
    info->SetSize(8, 8);
    Y = 0;
    for (; X < Windowsize.wid; X += 8) {
        if (X > 7) {
            info->SetTexPos(8, 31, 1);
        }
        else {
            info->SetTexPos(0, 31, 1);
        }

        if (X >= Windowsize.wid - 8.0f) {
            info->SetTexPos(16, 31, 1);
        }

        info->SetPos(Windowsize.x + X, Y + Windowsize.y);
        info->MakePacket(0, 1);
    }

    for (Y = 8; Y < Windowsize.hi - 8.0f; Y += 8) {
        for (X = 0; X < Windowsize.wid; X += 8) {
            if (X == 0) {
                info->SetTexPos(0, 39, 1);
            }
            else {
                info->SetTexPos(8, 39, 1);
            }

            if (X >= Windowsize.wid - 8.0f) {
                info->SetTexPos(16, 39, 1);
            }

            info->SetPos(X + Windowsize.x, Y + Windowsize.y);
            info->MakePacket(0, 1);
        }
    }

    for (X = 0; X < Windowsize.wid; X += 8) {
        if (X > 7) {
            info->SetTexPos(8, 47, 1);
        }
        else {
            info->SetTexPos(0, 47, 1);
        }

        if (X >= Windowsize.wid - 8.0f) {
            info->SetTexPos(16, 47, 1);
        }

        info->SetPos(X + Windowsize.x, Y + Windowsize.y);
        info->MakePacket(0, 1);
    }
}
