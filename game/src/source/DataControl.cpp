#include "pc_loc.h"
#include "source/constants.h"
#include "source/DataControl.h"
#include "stdio.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/mother.h"
#include "source/sdmng.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"

#include "source/namemsg.h"
#include <iterator>
#include "imoq/text.h"

#include "pc_input.h"

// The save screens with the mouse: the item under it is the cursor (the slot, the data, Yes or
// No), a click on one chooses it (the OK button, PC_PadPress), a click anywhere on a message
// waiting for a button goes on, and the right button is Cancel.
static PcHitItems<2> pc_slots;
static PcHitItems<12> pc_datas;
static PcHitItems<2> pc_answers; // (by m_dialog: 0 No, 1 Yes)
#define PC_HIT_BEGIN(items) (items).Begin()
#define PC_HIT_END(items, n) (items).End(n)

static inline void SetPosII(ccSprite* s, int x, int y)
{
    s->dx = x;
    s->dy = y;
}

void Data_Control::Main()
{
    m_SW = 0;
    {
        float x, y, cx, cy;
        int moved = PC_PointerMoved(&x, &y);
        int clicked = PC_PointerClicked(&cx, &cy);
        int ok = 0;
        if (m_Mask & 2) { // a question or a message (last frame's)
            if (pc_answers.Any()) {
                int n = moved ? pc_answers.At(x, y) : -1;
                if (clicked && (ok = pc_answers.At(cx, cy) >= 0)) {
                    n = pc_answers.At(cx, cy);
                }
                if (n >= 0 && n != m_dialog) {
                    m_dialog = n;
                    ccSeOn(6);
                }
            }
            else {
                ok = clicked;
            }
        }
        else if (!(m_Mask & 0x10) && (m_SlotProc == 0 || m_SlotProc == 2)) {
            int n = -1;
            if (moved) {
                n = m_SlotProc == 0 ? pc_slots.At(x, y) : pc_datas.At(x, y);
            }
            if (clicked) {
                int c = m_SlotProc == 0 ? pc_slots.At(cx, cy) : pc_datas.At(cx, cy);
                if (c >= 0) {
                    n = c;
                    ok = 1;
                }
            }
            if (n >= m_Min && n <= m_Max && n != m_CurNo) {
                m_CurNo = n;
                ccSeOn(6);
            }
        }
        if (ok) {
            PC_PadPress(saveData->assignPADok);
        }
        else if (PC_PointerBack()) {
            PC_PadPress(saveData->assignPADcancel);
        }
    }
    if (!(m_Mask & 2)) {
        if (!(m_Mask & 0x10)) {
            if (CurRepeat(0x1000)) {
                m_CurNo--;
                if (!(m_Mask & 8)) {
                    ccSeOn(6);
                }
            }

            else if (CurRepeat(0x4000)) {
                m_CurNo++;
                if (!(m_Mask & 8)) {
                    ccSeOn(6);
                }
            }
        }
    }
    else {
        if (CurRepeat(0x1000)) {
            m_dialog++;
            if (!(m_Mask & 8)) {
                ccSeOn(6);
            }
        }

        else if (CurRepeat(0x4000)) {
            m_dialog--;
            if (!(m_Mask & 8)) {
                ccSeOn(6);
            }
        }
    }

    if (!(m_Mask & 1)) {
        if (CurRepeat(saveData->assignPADok)) {
            m_SW = 1;
            if (!(m_Mask & 4)) {
                ccSeOn(4);
            }
        }

        else if (CurRepeat(saveData->assignPADcancel)) {
            m_SW = -1;
        }
    }

    m_Mask = 0;

    if (m_CurNo > m_Max) {
        m_CurNo = m_Min;
    }
    if (m_CurNo < m_Min) {
        m_CurNo = m_Max;
    }

    if (m_dialog > 1) {
        m_dialog = 0;
    }
    if (m_dialog < 0) {
        m_dialog = 1;
    }
}

int Data_Control::Slot_Select()
{
    char colortitle[2][34] = { "" };

    char colortitleMEMORY[2][34] = { "" };
    int n;
    int StrPos;
    int pn;

    if (m_SelInitFlg) {
        saveSys->SlotSelectReq();
        m_SelInitFlg = 0;
    }

    pn = saveSys->GetResult();

    if (m_CurNo == 0) {
        imoq::CopyText(colortitle[0], "#G");
        imoq::CopyText(colortitleMEMORY[0], "#G");
    }
    if (m_CurNo == 1) {
        imoq::CopyText(colortitle[1], "#G");
        imoq::CopyText(colortitleMEMORY[1], "#G");
    }

    imoq::AppendText(colortitleMEMORY[0], STR_MEMORYCARD);
    imoq::AppendText(colortitleMEMORY[1], STR_MEMORYCARD);

    imoq::AppendText(colortitle[0], STR_SLOT1);
    imoq::AppendText(colortitle[1], STR_SLOT2);

    // PAL puts the slot number on its own line. Korean splits the card name.
    const int language = PC_Language();
    const bool split_card = PC_TextLines(STR_MEMORYCARD, 1) > 1;
    const char* numbers[] = { PC_Text("STR_SLOT1_NO"), PC_Text("STR_SLOT2_NO") };
    const int step = m_hi * (split_card || numbers[0] || numbers[1] ? 4 : 3);
    const bool card_first = split_card || language == 0 || language == 2;
    for (n = 0; n < 2; n++) {
        StrPos = Slot_Y + n * step;
        PC_HIT_BEGIN(pc_slots);
        if (split_card || numbers[n]) {
            char number[34] = "";
            if (n == m_CurNo) {
                imoq::CopyText(number, "#G");
            }
            imoq::AppendText(number, split_card ? ccKanjiStrSeparate(STR_MEMORYCARD, 1) : numbers[n]);
            m_KanjiSlotNo[n].SetDrawPos(Slot_X - 7, split_card ? StrPos : StrPos + m_hi);
            m_KanjiSlotNo[n].Disp(number, -1, 1.0f, 1.0f);
        }
        m_MEMORYCARD[n].SetDrawPos(Slot_X - 7, card_first ? StrPos - m_hi : StrPos);
        m_MEMORYCARD[n].Disp(colortitleMEMORY[n], -1, 1.0f, 1.0f);

        m_KanjiSlot[n].SetDrawPos(Slot_X, split_card ? StrPos + m_hi : card_first ? StrPos : StrPos - m_hi);
        m_KanjiSlot[n].Disp(colortitle[n], -1, 1.0f, 1.0f);
        PC_HIT_END(pc_slots, n);
    }

    m_CurXY.X = Slot_X - 12;
    m_CurXY.Y = Slot_Y + m_CurNo * step + (split_card ? m_hi + 3 : card_first ? 3 : 4 - m_hi);

    TimeAlphaCurDraw(m_CurXY.X, m_CurXY.Y, 0);

    if (m_SW == 1) {
        m_SlotProc = 1;
        m_SlotNO = m_CurNo;
        m_CurNo = 0;
        m_Max = 11;
        m_Min = 0;

        if (m_ImportVolume) {
            saveSys->LoadInfoPrevReq(m_SlotNO, m_ImportVolume);
        }
        else {
            saveSys->LoadInfoReq(m_SlotNO);
        }
    }

    InfoMessage(pn, 0);

    return 0;
}

int Data_Control::SlotStateData()
{
    int pn;

    pn = saveSys->GetResult();

    if (pn == 0) {
        m_SlotProc = 0;
        m_dialog = 0;
        m_CurNo = saveSys->GetPort();
        m_Max = 1;
        m_Min = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 2) {
        m_dialog = 0;
        m_CurNo = 0;
        m_SlotProc = 1;

        if (m_ImportVolume) {
            saveSys->LoadInfoPrevReq(m_SlotNO, m_ImportVolume);
        }
        else {
            saveSys->LoadInfoReq(m_SlotNO);
        }
    }

    if (pn == 1) {
        m_SlotProc = 2;
        m_dialog = 0;

        saveSys->LoadSelectReq();
    }

    if (pn & 0x3000) {
        m_Mask |= 2;

        if (m_tempPN && (pn & 0xFFF) == 0x17) {
            ccSeOn(0x4A);
            m_tempPN = 0;
        }

        if (ccSys->pad[0].push & saveData->assignPADok) {
            saveSys->NextProccess(0);
            m_tempPN = 1;
        }
    }

    if (pn & 0x8000) {
        m_Mask |= 2;

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (!(m_Mask & 4)) {
                ccSeOn(7);
            }
            m_dialog = 0;
            saveSys->NextProccess(m_dialog);
        }

        else if (ccSys->pad[0].push & saveData->assignPADok) {
            saveSys->NextProccess(m_dialog);
        }

        YesNoDialogue(m_dialog, 0);
    }

    InfoMessage(pn, 0);

    return pn;
}

int Data_Control::Data_Select()
{
    int pn;
    pn = saveSys->GetResult();

    if (pn == 0) {
        m_SlotProc = 0;
        m_dialog = 0;
        m_CurNo = saveSys->GetPort();
        m_Max = 1;
        m_Min = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 2) {
        m_SlotProc = 1;
        m_dialog = 0;

        if (m_ImportVolume) {
            saveSys->LoadInfoPrevReq(m_SlotNO, m_ImportVolume);
        }
        else {
            saveSys->LoadInfoReq(m_SlotNO);
        }
    }

    if (pn == 1) {
        m_SlotProc = 1;
        m_dialog = 0;

        if (m_ImportVolume) {
            saveSys->LoadInfoPrevReq(m_SlotNO, m_ImportVolume);
        }
        else {
            saveSys->LoadInfoReq(m_SlotNO);
        }
    }

    if (pn & 0x3000) {
        m_Mask |= 2;

        if (ccSys->pad[0].push & saveData->assignPADok) {
            if ((pn & 0xFFF) == 5 || (pn & 0xFFF) == 6) {
                m_SlotProc = 1;
            }

            saveSys->NextProccess(0);
        }
    }

    if (pn & 0x8000) {
        m_Mask |= 2;

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (!(m_Mask & 4)) {
                ccSeOn(7);
            }
            m_dialog = 0;
            saveSys->NextProccess(m_dialog);
        }

        else if (ccSys->pad[0].push & saveData->assignPADok) {
            saveSys->NextProccess(m_dialog);
        }

        YesNoDialogue(m_dialog, 0);
    }

    InfoMessage(pn, 0);

    if (pn == 1 || pn == 0x10) {
        m_DataNO = m_CurNo;
        if (m_ImportVolume) {
            m_infoState = saveSys->GetInfoPrev(m_DataNO);
        }
        else {
            m_infoState = saveSys->GetInfo(m_DataNO);
        }

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (!(m_Mask & 4)) {
                ccSeOn(7);
            }
            m_dialog = 0;
            m_CurNo = saveSys->GetPort();
            m_SlotProc = 0;
            saveSys->SlotSelectReq();

            m_Max = 1;
            m_Min = 0;
        }
        else if (ccSys->pad[0].push & saveData->assignPADok) {
            m_Mask |= 0x10;

            if (!m_ImportVolume) {
                if (m_infoState->status) {
                    m_DataNO = m_CurNo;
                    m_SlotProc = 3;
                    m_dialog = 0;

                    saveSys->LoadDataReq(m_DataNO);
                }
            }

            else if (m_infoState->status && m_infoState->clearFlag == m_ImportVolume) {
                m_DataNO = m_CurNo;
                m_SlotProc = 3;
                m_dialog = 0;

                saveSys->LoadDataPrevReq(m_DataNO);
            }
        }

        if (pn != 1 && m_SlotProc) {
            SetLoadPar(m_infoState, m_DataNO);
        }
    }

    return 0;
}

void Data_Control::LoadData()
{
    int pn;

    m_Mask |= 0x10;

    pn = saveSys->GetResult();

    if (pn == 0) {
        m_SlotProc = 0;
        m_dialog = 0;
        m_CurNo = saveSys->GetPort();
        m_Max = 1;
        m_Min = 0;
        saveSys->SlotSelectReq();
    }

    if (pn == 1) {
        m_SlotProc = 2;

        if (m_dialog) {
            m_CurNo = 0;
            m_dialog = 0;
        }
    }

    if (pn & 0x3000) {
        if (m_tempPN && (pn & 0xFFF) == 0x17) {
            ccSeOn(0x4A);
            m_tempPN = 0;
        }

        if (ccSys->pad[0].push & saveData->assignPADok) {
            if ((pn & 0xFFF) == 0x17) {
                m_LoadFlg = 1;
            }
            m_tempPN = 1;

            saveSys->NextProccess(0);
        }

        m_Mask |= 2;
    }

    if (pn & 0x8000) {
        m_Mask |= 2;

        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            if (!(m_Mask & 4)) {
                ccSeOn(7);
            }
            m_dialog = 0;
            saveSys->NextProccess(m_dialog);
        }

        else if (ccSys->pad[0].push & saveData->assignPADok) {
            saveSys->NextProccess(m_dialog);
        }

        YesNoDialogue(m_dialog, 0);
        SetLoadPar(m_infoState, m_DataNO);
    }

    InfoMessage(pn, 0);

    if (pn == 4) {
        SetLoadPar(m_infoState, m_DataNO);
    }
}

void Data_Control::DispButton(int dx, int dy)
{
    float spd;
    int bn;
    float sp0;
    float sp1;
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
    spd = 16.0f + 112.0f * spd / sp0;
    bn = spd;
    spd = 128.0f - bn;
    spd /= 600.0f;
    spd += 0.9f;

    spd = spd * 0.9f;

    x = dx;
    y = dy;

    m_Cur->SetTexPos(28, 0, 1);
    m_Cur->SetSize(16, 16);
    m_Cur->SetPos(x, y);
    m_Cur->SetCenter(-8.0f, -8.0f);
    m_Cur->Scale(spd);
    m_Cur->MakePacket(0, 1);
    m_Cur->SetCenter(0.0f, 0.0f);
    m_Cur->SendPacket();
}

void Data_Control::TimeAlphaCurDraw(int x, int y, int Modeflg)
{
    int TmpAlpha;
    int tp0;
    int tp1;
    int Sw;
    int pn;
    if ((Sw = ccSys->GetFrameRate()) == 2) {
        TmpAlpha = ccSys->count & 0x7F;
        tp0 = 0x40;
        tp1 = 0x80;
    }
    else {
        TmpAlpha = (ccSys->count * 4) % 0xA0;
        tp0 = 0x50;
        tp1 = 0xA0;
    }

    if (TmpAlpha >= tp0) {
        TmpAlpha = tp1 - TmpAlpha;
    }

    if (Modeflg) {
        m_Cur->SetAlpha((int)(48.0f + TmpAlpha));
        m_Cur->SetTexPos(0, 0, 1);
        m_Cur->SetSize(13, 10);
    }
    else {
        pn = saveSys->GetResult();
        if (pn & 0x8000) {
            TmpAlpha = 0x50;
        }
        if (pn & 0x3000) {
            TmpAlpha = 0x50;
        }

        m_Cur->SetAlpha((int)(48.0f + TmpAlpha));
        m_Cur->SetTexPos(13, 0, 1);
        m_Cur->SetSize(14, 11);
    }
    m_Cur->SetPos(x, y);
    m_Cur->MakePacket(0, 1);
    m_Cur->SendPacket();

    m_Cur->SetAlpha(0x80);
}

void Data_Control::InfoMessage(int pn, bool FLG)
{
    int n = 0;
    int Max = 4;

    const char* str = saveSys->GetMessage(pn);

    switch (pn & 0xFFF) {
    case 0x13:
    case 0x14:
    case 0x15:
    case 0x16:
    case 0x20:
    case 0x21:
    case 0x24:
    case 0x25:
    case 0x10000:
        m_Mask |= 8;
        m_Mask |= 4;
    }

    if (pn & 0x3000) {
        m_Mask |= 8;
    }

    if (FLG) {
        Max = 5;
    }

    if (str) {
        for (n = 0; n < Max; n++) {
            SetPosII(&m_KanjiInfo[n], Info_X, Info_Y + n * m_hi);
            if (strcmp(ccKanjiStrSeparate(str, n), "") != 0) {
                m_KanjiInfo[n].Disp(ccKanjiStrSeparate(str, n), -1, 1.0f, 1.0f);
            }
            else {
                break;
            }
        }
    }

    if (pn & 0x3000) {
        DispButton(static_cast<int>(Info_X + m_hi * 7.5f), Info_Y + n * m_hi + m_hi);
    }
}

void Data_Control::YesNoDialogue(int dialog, bool FLG)
{
    char ColStr[64] = "";
    int Y;
    int Y2;
    imoq::CopyText(ColStr, "#G");

    Y = 3;
    Y2 = 4;

    if (FLG) {
        Y = 5;
        Y2 = 6;
    }

    if (!dialog) {
        imoq::AppendText(ColStr, STR_NO);

        m_KanjiDia[1].SetDrawPos(Info_X, Info_Y + Y * m_hi);
        PC_HIT_BEGIN(pc_answers);
        m_KanjiDia[1].Disp(STR_YES, -1, 1.0f, 1.0f);
        PC_HIT_END(pc_answers, 1);
        m_KanjiDia[0].SetDrawPos(Info_X, Info_Y + Y2 * m_hi);
        PC_HIT_BEGIN(pc_answers);
        m_KanjiDia[0].Disp(ColStr, -1, 1.0f, 1.0f);
        PC_HIT_END(pc_answers, 0);
        m_CurXY.X = Info_X - 12;
        m_CurXY.Y = Info_Y + Y2 * m_hi + 3;
    }
    else {
        imoq::AppendText(ColStr, STR_YES);

        m_KanjiDia[1].SetDrawPos(Info_X, Info_Y + Y * m_hi);
        PC_HIT_BEGIN(pc_answers);
        m_KanjiDia[1].Disp(ColStr, -1, 1.0f, 1.0f);
        PC_HIT_END(pc_answers, 1);
        m_KanjiDia[0].SetDrawPos(Info_X, Info_Y + Y2 * m_hi);
        PC_HIT_BEGIN(pc_answers);
        m_KanjiDia[0].Disp(STR_NO, -1, 1.0f, 1.0f);
        PC_HIT_END(pc_answers, 0);
        m_CurXY.X = Info_X - 12;
        m_CurXY.Y = Info_Y + Y * m_hi + 3;
    }

    TimeAlphaCurDraw(m_CurXY.X, m_CurXY.Y, 1);
}

void Data_Control::WriteDataList()
{
    int pn = saveSys->GetResult();
    int n;

    if ((pn & 0xFFF) != 5) {
        if ((pn & 0xFFF) != 6) {
            char StrNo[10] = "", StrDataList[12][20] = { "" };

            for (n = 0; n < std::ssize(StrDataList); n++) {
                dec2sjis(n + 1, StrNo, 2, 2);
                if (n == m_CurNo) {
                    imoq::FormatText(StrDataList[n], "%s%s%s", "#G", STR_DATA, StrNo);
                }
                else {
                    imoq::FormatText(StrDataList[n], "%s%s", STR_DATA, StrNo);
                }

                m_KanjiData[n].SetDrawPos(Data_X, Data_Y + m_hi * n);
                PC_HIT_BEGIN(pc_datas);
                m_KanjiData[n].Disp(StrDataList[n], -1, 1.0f, 1.0f);
                PC_HIT_END(pc_datas, n);
            }

            m_CurXY.X = Data_X - 14;
            m_CurXY.Y = Data_Y + m_hi * m_CurNo + 3;

            TimeAlphaCurDraw(m_CurXY.X, m_CurXY.Y, 0);
        }
    }
}

void Data_Control::SetLoadPar(ccSaveDataInfo* infoState, int no)
{
    char LV[10] = "", H[10] = "", M[10] = "", S[10] = "", VOLNUM[10] = "";
    char NO[10] = "";
    char Str_LV[20] = "", Str_TIME[40] = "";
    char Str_Par[50] = "";
    int DispFlg;
    int playtime;
    int hour;
    int minute;
    int second;
    int n;
    DispFlg = 1;

    playtime = infoState->playtime;

    hour = playtime / imoq::kFramesPerHour;
    playtime -= hour * imoq::kFramesPerHour;

    minute = playtime / imoq::kFramesPerMinute;
    playtime -= minute * imoq::kFramesPerMinute;

    second = playtime / imoq::kFramesPerSecond;

    if (m_ImportVolume == 0) {
        if (infoState->clearFlag > 0) {
            dec2sjis(infoState->clearFlag, VOLNUM, 1, 0);
            dec2sjis(no + 1, NO, 2, 2);

            imoq::FormatText(Str_Par, "%s%s  %s%s%s", STR_DATA, NO, "Vol.", VOLNUM, STR_CLEAR);

            for (n = 0; n < 4; n++) {
                m_KanjiPar[n].SetColor(6);
            }
        }
        else if (infoState->parodyFlag) {
            dec2sjis(no + 1, NO, 2, 2);
            imoq::FormatText(Str_Par, "%s%s\x81\x40\x81\x40%s", STR_DATA, NO, STR_PARODY);

            for (n = 0; n < 4; n++) {
                m_KanjiPar[n].SetColor(18);
            }
        }
        else {
            dec2sjis(no + 1, NO, 2, 2);

            imoq::FormatText(Str_Par, "%s%s", STR_DATA, NO);

            for (n = 0; n < 4; n++) {
                m_KanjiPar[n].SetColor(7);
            }
        }
    }

    else if (infoState->clearFlag == m_ImportVolume) {
        dec2sjis(infoState->clearFlag, VOLNUM, 1, 0);
        dec2sjis(no + 1, NO, 2, 2);

        imoq::FormatText(Str_Par, "%s%s  %s%s%s", STR_DATA, NO, "Vol.", VOLNUM, STR_CLEAR);

        for (n = 0; n < 4; n++) {
            m_KanjiPar[n].SetColor(6);
        }
    }
    else {
        DispFlg = 0;
    }

    if (infoState->status && DispFlg) {
        dec2sjis(infoState->level, LV, 2, 2);
        dec2sjis(hour, H, 3, 1);
        dec2sjis(minute, M, 2, 2);
        dec2sjis(second, S, 2, 2);

        imoq::CopyText(Str_LV, STR_LV);
        imoq::AppendText(Str_LV, LV);

        imoq::FormatText(Str_TIME, "%s %s:%s:%s", STR_ALLTIME, H, M, S);

        m_KanjiPar[3].SetDrawPos(Par_X, Par_Y);
        m_KanjiPar[3].Disp(Str_Par, -1, 1.0f, 1.0f);

        SetPosII(&m_KanjiPar[0], Par_X, Par_Y + m_hi);
        m_KanjiPar[0].Disp(Str_LV, -1, 1.0f, 1.0f);

        SetPosII(&m_KanjiPar[1], Par_X, Par_Y + m_hi * 2);
        m_KanjiPar[1].Disp(infoState->name, -1, 1.0f, 1.0f);

        SetPosII(&m_KanjiPar[2], Par_X, Par_Y + m_hi * 3);
        m_KanjiPar[2].Disp(Str_TIME, -1, 1.0f, 1.0f);
    }
    else {
        for (n = 0; n < 4; n++) {
            m_KanjiPar[n].SetColor(7);
        }

        SetPosII(&m_KanjiPar[0], Par_X, Par_Y + m_hi);

        if (m_ImportVolume) {
            if (infoState->status) {
                m_KanjiPar[0].Disp(STR_NOFLG_DETA, -1, 1.0f, 1.0f);
            }
            else {
                m_KanjiPar[0].Disp(STR_NODETA, -1, 1.0f, 1.0f);
            }
        }
        else {
            m_KanjiPar[0].Disp(STR_NODETA, -1, 1.0f, 1.0f);
        }
    }
}

Data_Control::Data_Control()
{
    m_pri = 0;
    m_MEMORYCARD = 0;
}

Data_Control::~Data_Control()
{
}

void Data_Control::Init()
{
    int n;

    m_CurXY.X = 0;
    m_CurXY.Y = 0;
    m_ImportVolume = 0;
    m_StratProc = 1;
    m_LoadFlg = 0;
    m_CurNo = saveSys->GetPort();
    m_DataNO = saveSys->GetFileNum();

    m_Max = 1;
    m_Min = 0;
    m_dialog = 0;
    m_Pushflg = 0;
    m_Pushcnt = 0;
    m_RepeatCount = 30;

    if (m_pri > 0) {
        m_KanjiLayer = new ccLayer(m_pri, 0);
    }
    else if (m_pri < 0) {
        m_KanjiLayer = new ccLayer(0x81, sysLayer.view);
    }
    else {
        m_KanjiLayer = new ccLayer(0x81, 0);
    }

    m_KanjiLayer->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f);
    m_SlotProc = 0;

    m_Cur = new ccMask(10, 0);
    m_Cur->SetDrawLayer(m_KanjiLayer);

    switch (volumeNum) {
    case 1:
        m_Cur->SetTex("title1", "TEX_xgtcur00", 1);
        break;
    case 2:
        m_Cur->SetTex("title2", "TEX_xgtcur00", 1);
        break;
    case 3:
        m_Cur->SetTex("title3", "TEX_xgtcur00", 1);
        break;
    case 4:
        m_Cur->SetTex("title4", "TEX_xgtcur00", 1);
        break;
    }

    m_hi = 17;

    Slot_X = 75;
    Slot_Y = m_hi * 7;
    Data_X = 75;
    Data_Y = m_hi * 6;
    Info_X = 165;
    Info_Y = m_hi * 13.5;
    Par_X = 165;
    Par_Y = m_hi * 6;

    m_KanjiInfo = new ccKanji[4];
    m_KanjiSlot = new ccKanji[2];
    m_KanjiData = new ccKanji[12];
    m_KanjiDia = new ccKanji[2];
    m_KanjiPar = new ccKanji[4];

    m_MEMORYCARD = new ccKanji[2];
    m_KanjiSlotNo = new ccKanji[2];

    for (n = 0; n < 2; n++) {
        m_MEMORYCARD[n].SetDrawLayer(m_KanjiLayer);
        m_MEMORYCARD[n].SetColor(7);
        m_KanjiSlotNo[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiSlotNo[n].SetColor(7);

        m_KanjiSlot[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiSlot[n].SetColor(7);
    }

    for (n = 0; n < 4; n++) {
        m_KanjiPar[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiPar[n].SetColor(7);
    }

    for (n = 0; n < 2; n++) {
        m_KanjiDia[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiDia[n].SetColor(7);
    }

    for (n = 0; n < 4; n++) {
        m_KanjiInfo[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiInfo[n].SetColor(7);
    }

    for (n = 0; n < 12; n++) {
        m_KanjiData[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiData[n].SetColor(7);
    }

    m_SelInitFlg = 1;
    saveSys->SlotSelectReq();
}

void Data_Control::Delete()
{
    delete m_Cur;
    delete m_KanjiLayer;
    delete[] m_KanjiInfo;
    delete[] m_KanjiPar;
    delete[] m_KanjiDia;
    delete[] m_KanjiSlot;
    delete[] m_KanjiData;
    if (m_MEMORYCARD) {
        delete[] m_MEMORYCARD;
        delete[] m_KanjiSlotNo;
    }
}

inline unsigned int KeyIn(unsigned int m, unsigned int key)
{
    return m & key;
}

unsigned char Data_Control::CurRepeat(unsigned int key)
{
    if (ccSys->pad[0].push & key) {
        m_Pushflg = 1;
        return 1;
    }
    else if (ccSys->pad[0].unpush & key) {
        m_RepeatCount = 30;
        m_Pushflg = 0;
        return 0;
    }
    else if (ccSys->pad[0].repeat & key) {
        if (!PC_IsFixedTick() || KeyIn(saveData->assignPADcancel | saveData->assignPADok, key)) {
            return 0;
        }
        m_Pushcnt++;
        if (m_Pushcnt == m_RepeatCount) {
            m_RepeatCount = 9;
            m_Pushcnt = 2;
            return 1;
        }
    }

    return 0;
}

int DataLoad_Control::Main_Control()
{
    Main();

    switch (m_SlotProc) {
    case 0: {
        const char* const kSources[] = {
            TRG("dataload.load_imoq", "Load IMOQ"), TRG("dataload.import_infection_clear_data", "Import Infection clear data"), TRG("dataload.import_mutation_clear_data", "Import Mutation clear data"), TRG("dataload.import_outbreak_clear_data", "Import Outbreak clear data"),
        };
        static_assert(std::size(kSources) == imoq::kUnifiedSaveVolume);
        if (ccSys->pad[0].push & 0xA000) {
            const int direction = (ccSys->pad[0].push & 0x2000) ? 1 : -1;
            m_ImportVolume = (m_ImportVolume + direction + imoq::kUnifiedSaveVolume) % imoq::kUnifiedSaveVolume;
            ccSeOn(6);
        }
        m_KanjiPar[0].SetDrawPos(Par_X, Par_Y);
        m_KanjiPar[0].SetColor(6);
        m_KanjiPar[0].Disp(kSources[m_ImportVolume], -1, 1.0f, 1.0f);
        m_KanjiPar[1].SetDrawPos(Par_X, Par_Y + m_hi);
        m_KanjiPar[1].SetColor(7);
        m_KanjiPar[1].Disp(TRG("dataload.left_right_to_change_source", "Left/Right to change source."), -1, 1.0f, 1.0f);

        Slot_Select();
        if (m_SW == -1) {
            return -1;
        }
        break;
    }

    case 1:
        SlotStateData();

        break;

    case 2:
        WriteDataList();
        Data_Select();
        break;

    case 3:
        WriteDataList();
        LoadData();

        if (m_LoadFlg) {
            return 1;
        }
        break;
    }

    return 0;
}

DataLoad_Control::DataLoad_Control()
{
    m_DataAct = 0;
    Init();
}

DataLoad_Control::~DataLoad_Control()
{
    Delete();
}

int NextDataLoad_Control::Main_Control()
{
    Main();

    switch (m_SlotProc) {
    case 0:
        Slot_Select();
        if (m_SW == -1) {
            return -1;
        }
        break;

    case 1:
        SlotStateData();

        break;

    case 2:
        WriteDataList();
        Data_Select();
        break;

    case 3:
        WriteDataList();
        LoadData();

        if (m_LoadFlg) {
            return 1;
        }
        break;
    }

    return 0;
}

NextDataLoad_Control::NextDataLoad_Control()
{
    m_DataAct = 0;
    Init();
    m_ImportVolume = volumeNum - 1;
}

NextDataLoad_Control::~NextDataLoad_Control()
{
    Delete();
}

int BootMem_Control::Main_Control()
{
    switch (m_DataAct) {
    case 0:
        saveSys->BootCheckReq();
        m_DataAct++;

        break;
    case 1:
        m_Mask |= 2;
        m_Mask |= 8;
        m_Mask |= 1;
        BootCheck();
        m_DataAct++;
        break;

    case 2:
        m_Mask |= 2;
        m_Mask |= 8;
        m_Mask |= 1;

        BootCheck();
        Main();

        break;
    case 3:
        if (m_DrawFlg == -1) {
            return 1;
        }
        else {
            return 2;
        }
    }

    return m_DrawFlg;
}

void BootMem_Control::BootCheck()
{
    int pn;

    pn = saveSys->GetResult();

    if (pn == 1) {
        m_DataAct++;
    }

    if (pn & 0x8000) {
        m_DrawFlg = 0;
        m_Mask &= ~8;
        m_Mask &= ~1;

        if (!(m_Mask & 1)) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                if (!(m_Mask & 4)) {
                    ccSeOn(7);
                }
                m_dialog = 0;
                saveSys->NextProccess(m_dialog);
            }

            else if (ccSys->pad[0].push & saveData->assignPADok) {
                saveSys->NextProccess(m_dialog);
            }
        }

        YesNoDialogue(m_dialog, 1);
    }

    InfoMessage(pn, 1);
}

void BootMem_Control::Init()
{
    int n;

    m_CurXY.X = 0;
    m_CurXY.Y = 0;

    m_ImportVolume = 0;
    m_StratProc = 1;
    m_CurNo = 0;
    m_Max = 1;
    m_Min = 0;
    m_dialog = 0;
    m_Pushflg = 0;
    m_Pushcnt = 0;
    m_RepeatCount = 30;
    m_SlotProc = 0;

    m_KanjiLayer = new ccLayer(0x82, 0);
    SetFrameOf(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f, m_KanjiLayer);

    m_Cur = new ccMask(10, 0);
    m_Cur->SetDrawLayer(m_KanjiLayer);

    switch (volumeNum) {
    case 1:
        m_Cur->SetTex("title1", "TEX_xgtcur00", 1);
        break;
    case 2:
        m_Cur->SetTex("title2", "TEX_xgtcur00", 1);
        break;
    case 3:
        m_Cur->SetTex("title3", "TEX_xgtcur00", 1);
        break;
    case 4:
        m_Cur->SetTex("title4", "TEX_xgtcur00", 1);
        break;
    }

    m_hi = 17;

    Info_X = 85;
    Info_Y = m_hi * 7.5;

    m_KanjiInfo = new ccKanji[5];
    m_KanjiDia = new ccKanji[2];

    for (n = 0; n < 5; n++) {
        m_KanjiInfo[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiInfo[n].SetColor(7);
    }

    for (n = 0; n < 2; n++) {
        m_KanjiDia[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiDia[n].SetColor(7);
    }

    m_DataAct = 0;
    m_DrawFlg = -1;
}

void BootMem_Control::Delete()
{
    delete m_Cur;
    delete m_KanjiLayer;
    delete[] m_KanjiInfo;
    delete[] m_KanjiDia;

    m_KanjiLayer = 0;
    m_KanjiInfo = 0;
    m_KanjiDia = 0;
}

BootMem_Control::BootMem_Control()
{
    Init();
}

BootMem_Control::~BootMem_Control()
{
    Delete();
}
