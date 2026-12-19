#include "source/NameEntry.h"
#include "pc_language.h"
#include "source/NameCodeTbl.h"
#include "string.h"
#include "stdio.h"
#include "source/ccSaveData.h"
#include "source/sndlib.h"
#include "source/sndSYS.h"
#include "system/system.h"
#include "system/font.h"
#include "system/syslayer.h"
#include "source/menuwin.h"

#include "source/namemsg.h"
#include <iterator>
#include "imoq/text.h"

#include "pc_input.h"
#include "pc_hud.h"
static void PcNameEntryFrame(NameEntry_Control* e); // UI mods' game.name_entry and its actions (the end of this file)
// A character the name entry's grids have (EigoBlock: letters, digits, these symbols).
static int PC_NameChar(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c && strchr(".,&<>()+-*/:;$|=?!{}'\"~^", c));
}

int NameEntry_Control::Main()
{
    if (saveData->newGameFlag) {
        return 1;
    }

    ChangeACT();
    PcNameEntryFrame(this);

    switch (m_MainAct) {
    case 0:
        SetStartInfoMsg();
        break;

    case 1:
        PlayStartInfoMsg();
        break;

    case 2:
        SetHira();
        break;

    case 3:
        PlayHira();
        break;

    case 4:
        SetKana();
        break;

    case 5:
        PlayKana();
        break;

    case 6:
        SetEigo();
        break;

    case 7:
        PlayEigo();
        break;

    case 8:
        SetKigou();
        break;

    case 9:
        PlayKigou();
        break;

    case 10:
        SetKanji();
        break;

    case 11:
        PlayKanji();
        break;

    case 12:
        SetNameOne();
        break;

    case 13:
        PlayNameOne();
        break;

    case 14:
        SetNameTwo();
        break;

    case 15:
        PlayNameTwo();
        break;

    case 16:
        SetNameThree();
        break;

    case 17:
        PlayNameThree();
        break;

    case 18:
        SetInfoMsg();
        break;

    case 19:
        PlayInfoMsg();
        break;

    case 20:
        SetSaveData();
        return 1;
    }

    MoveCur();

    NameSelSet();

    if (m_ALL_Lock == 0) {
        JudgmentProcess();

        SetBufBlock();

        SelName();
    }

    AllTlans();

    // UI mods' hud.hide("name_entry"): the screen not drawn while it runs (a mod draws its own).
    if (!imoq_hud_hidden(PC_HUD_NAME_ENTRY))
    {
        DrawCur();

        KanjiDraw();

        DrawWindow();
    }

    if (m_ChangeFLg) {
        m_ChangeFLg = 0;
    }
    if (m_ExKanjiLock) {
        m_ExKanjiLock = 0;
    }
    return 0;
}

void NameEntry_Control::MoveCur()
{
    m_SW = 0;
    Cur_SW = 0;
    m_XY = 0;

    if (m_Play_Lock != 1) {
        if (m_Move_Lock != 1) {
            if (m_Tlans_Act == 0) {
                switch (m_CurAct) {
                case 0:
                    NormalMoveCur();
                    break;
                case 1:
                case 2:
                case 3:

                    MenuMoveCUr();
                    break;
                case 4:

                    DiaMoveCur();
                    break;
                case 5:

                    InfoMoveCur();
                    break;
                }

                if (m_KanjiFlg == 1) {
                    EXMoveCur(m_XY, Cur_SW);
                }
            }
        }
    }
}

void NameEntry_Control::NormalMoveCur()
{
    unsigned char PushFlg;
    PushFlg = 0;

    if (CurRepeat(0x1000)) {
        m_CurPos.Y--;
        m_XY = -1;
        Cur_SW = 1;
        PushFlg = 1;
        ccSeOn(6);
    }

    else if (CurRepeat(0x4000)) {
        m_CurPos.Y++;
        m_XY = 1;
        Cur_SW = 1;
        PushFlg = 1;
        ccSeOn(6);
    }

    else if (CurRepeat(0x8000)) {
        m_CurPos.X--;
        Cur_SW = 1;
        m_XY = 2;
        PushFlg = 1;
        ccSeOn(6);
    }

    else if (CurRepeat(0x2000)) {
        m_CurPos.X++;
        Cur_SW = 1;
        m_XY = 3;
        PushFlg = 1;
        ccSeOn(6);
    }

    else if (CurRepeat(saveData->assignPADok)) {
        m_SW = 1;
        PushFlg = 1;
        ccSeOn(4);
    }

    else if (CurRepeat(saveData->assignPADcancel)) {
        m_SW = -1;
        PushFlg = 1;
        ccSeOn(7);
    }

    if (PushFlg == 0 && m_KanjiFlg == 0) {
        if (CurRepeat(0x800)) {
            m_CurPos.Y = m_Max.Y;
            m_CurAct = 3;
            ccSeOn(6);
        }
    }

    if (m_CurPos.Y > m_Max.Y) {
        if (m_KanjiFlg == 0) {
            if ((m_Max.X + 1) / 3 > m_CurPos.X) {
                m_CurAct = 1;
            }
            else if (m_CurPos.X < ((m_Max.X + 1) / 3) * 2) {
                m_CurAct = 2;
            }
            else {
                m_CurAct = 3;
            }
            m_TmpCurAct = m_CurAct;
            m_TmpX = m_CurPos.X;
        }
    }

    if (m_CurPos.Y < m_Min.Y) {
        if (m_KanjiFlg == 0) {
            if ((m_Max.X + 1) / 3 > m_CurPos.X) {
                m_CurAct = 1;
            }
            else if (m_CurPos.X < ((m_Max.X + 1) / 3) * 2) {
                m_CurAct = 2;
            }
            else {
                m_CurAct = 3;
            }
            m_TmpCurAct = m_CurAct;
            m_TmpX = m_CurPos.X;
        }
    }

    if (m_CurPos.X > m_Max.X) {
        m_CurPos.X = m_Min.X;
    }
    if (m_CurPos.X < m_Min.X) {
        m_CurPos.X = m_Max.X;
    }

    if (m_NowMode < 0) {
        m_NowMode = 4;
    }
    if (4 < m_NowMode) {
        m_NowMode = 0;
    }
}

void NameEntry_Control::MenuMoveCUr()
{
    int n;
    if (CurRepeat(0x1000)) {
        n = (m_Max.X / 3) / 2;

        if (m_TmpCurAct == m_CurAct) {
            m_CurPos.X = m_TmpX;
        }
        else {
            if (m_CurAct == 1) {
                m_CurPos.X = n;
            }
            if (m_CurAct == 2) {
                m_CurPos.X = m_Max.X / 3 + n;
            }
            if (m_CurAct == 3) {
                m_CurPos.X = n + (m_Max.X / 3) * 2;
            }
        }

        m_CurAct = 0;
        m_CurPos.Y = m_Max.Y;
        m_Err = 0;
        ccSeOn(6);
    }

    else if (CurRepeat(0x4000)) {
        n = (m_Max.X / 3) / 2;

        if (m_TmpCurAct == m_CurAct) {
            m_CurPos.X = m_TmpX;
        }
        else {
            if (m_CurAct == 1) {
                m_CurPos.X = n;
            }
            if (m_CurAct == 2) {
                m_CurPos.X = m_Max.X / 3 + n;
            }
            if (m_CurAct == 3) {
                m_CurPos.X = n + (m_Max.X / 3) * 2;
            }
        }

        m_CurAct = 0;
        m_CurPos.Y = m_Min.Y;
        m_Err = 0;
        ccSeOn(6);
    }

    else if (CurRepeat(0x8000)) {
        m_CurAct--;
        m_Err = 0;
        if (m_CurAct <= 0) {
            m_CurAct = 3;
        }
        ccSeOn(6);
    }

    else if (CurRepeat(0x2000)) {
        m_CurAct++;
        m_Err = 0;
        if (3 < m_CurAct) {
            m_CurAct = 1;
        }
        ccSeOn(6);
    }
    else if (CurRepeat(0x800)) {
        m_Err = 0;
        m_CurAct = 3;
        ccSeOn(6);
    }

    else if (CurRepeat(saveData->assignPADok)) {
        m_SW = 1;
        ccSeOn(4);
    }

    else if (CurRepeat(saveData->assignPADcancel)) {
        m_SW = -1;
        ccSeOn(7);
    }

    if (m_NowMode < 0) {
        m_NowMode = 4;
    }
    if (4 < m_NowMode) {
        m_NowMode = 0;
    }
}

void NameEntry_Control::EXMoveCur(int key, int Cur_SW)
{
    unsigned char ReFlg;
    ReFlg = 0;

retry:
    int FLG = CheckSpace();

    if (FLG) {
        switch (key) {
        case -1:
            m_CurPos.Y--;
            ReFlg = 1;
            break;

        case 1:
            m_CurPos.Y++;
            ReFlg = 1;
            break;

        case 2:
            m_CurPos.X--;
            ReFlg = 1;
            if (m_CurPos.X < m_Min.X) {
                m_CurPos.X = m_Max.X;
            }
            break;

        case 3:
            m_CurPos.X++;
            ReFlg = 1;
            if (m_CurPos.X > m_Max.X) {
                m_CurPos.X = m_Min.X;
            }
            break;
        }
    }

    if (m_CurPos.Y > m_Max.Y) {
        m_CurPos.Y = m_Min.Y;
        m_BreakNum = 0;
    }

    if (m_CurPos.Y < m_Min.Y) {
        if (m_BreakNum > 0) {
            m_BreakNum = 0;
            m_CurPos.Y = 1;
        }
        else {
            m_CurPos.Y = m_Max.Y;
            m_BreakNum = m_CurPos.Y - 6;
        }
    }

    int Listremit = m_MaxLine - m_BreakNum;
    if (5 < m_CurPos.Y - m_BreakNum) {
        if (Cur_SW == 1 && Listremit > 0) {
            m_BreakNum++;
        }
    }

    if (m_BreakNum > m_CurPos.Y) {
        m_BreakNum--;
    }

    if (ReFlg) {
        ReFlg = 0;

        goto retry;
    }
}

void NameEntry_Control::DiaMoveCur()
{
    if (CurRepeat(0x1000)) {
        m_dialog = 1;
        ccSeOn(17);
    }

    else if (CurRepeat(0x4000)) {
        m_dialog = 0;
        ccSeOn(17);
    }

    else if (ccSys->pad[0].push & saveData->assignPADok) {
        m_SW = 1;
        ccSeOn(18);
    }

    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        m_SW = -1;
        ccSeOn(19);
    }
}

void NameEntry_Control::InfoMoveCur()
{
    if (ccSys->pad[0].push & saveData->assignPADok) {
        m_SW = 1;
        ccSeOn(0x12);
    }
}

int NameEntry_Control::CheckSpace()
{
    int res;
    char cbuf[3];
    NameBlockL L_buf;
    ARRAY_ASSIGN(L_buf, KanjiCodeBlock[m_CurPos.Y]);

    cbuf[0] = L_buf[m_CurPos.X * 2];
    cbuf[1] = L_buf[m_CurPos.X * 2 + 1];
    cbuf[2] = 0;

    res = strcmp(cbuf, "");
    if (res != 0) {
        res = strcmp(cbuf, "@A");
    }
    if (res != 0) {
        res = strcmp(cbuf, "ct");
    }
    if (res != 0) {
        res = strcmp(cbuf, "Sp");
    }
    if (res == 0) {
        return 1;
    }
    return 0;
}

inline void SetRealName(ccSaveData* data, char* name)
{
    imoq::CopyText(data->plRealName, name);
}

void NameEntry_Control::SetSaveData()
{
    imoq::CopyText(saveData->plName, m_EntryGameName);
    SetRealName(saveData, m_EntryName);
}

void NameEntry_Control::NameSelSet()
{
    const char* cbuf = nullptr;
    if (m_Play_Lock || m_CurAct == 4) {
        return;
    }

    if (m_TimeCount++ == 30) {
        m_TimeCount = 0;
        m_switch = -m_switch;
    }

    switch (m_switch) {
    case 1:
        cbuf = "_";
        break;

    case -1:
        cbuf = " ";
        break;
    }
    switch (m_NameAct) {
    case 0:
        imoq::CopyText(m_TempName, m_MyName);
        break;
    case 1:
        imoq::CopyText(m_TempName, m_SurName);
        break;
    case 2:
        imoq::CopyText(m_TempName, m_GameName);
        break;
    }
    if (m_NameNum < m_StrMaxNum) {
        m_TempName[m_NameNum] = *cbuf;
    }
}

inline void FillName(char* name, int count)
{
    int n;

    for (n = 0; n < count; n++) {
        name[n] = '_';
    }

    name[n] = 0;
}

inline void FillName(char* name, const char* str, int count)
{
    int n;

    strcpy(name, str);
    for (n = strlen(str); n < count; n++) {
        name[n] = '_';
    }

    name[n] = 0;
}

void NameEntry_Control::SelName()
{
    char* mname = nullptr;
    const char* cbuf;

    // Typing (port/ps2/text_input.h): in the letter modes, with no dialog up, the keyboard's
    // characters go into the name as the grid's would (those the grids have), Backspace takes the
    // last one off. Return is the grid's Enter, pressed (the cursor to it, then OK: the name done,
    // on to the next or the question); Tab the same while another name follows (issue #8).
    if (m_NowMode != 4 && m_MainAct != 11 && m_CurAct != 4 && !m_dialog) {
        imoq_text_want();
        for (int c; (c = imoq_text_take()) != 0;) {
            char* name = m_NameAct == 0 ? (char*)m_MyName : m_NameAct == 1 ? (char*)m_SurName : (char*)m_GameName;
            if (c == 8) {
                if (m_NameNum > 0) {
                    name[m_NameNum - 1] = '_';
                    m_NameNum--;
                }
                continue;
            }
            if (c == 13 || (c == 9 && m_NameAct != 2)) {
                m_CurPos.Y = m_Max.Y; // (the cursor on Enter, as Start puts it)
                m_CurAct = 3;
                PC_PadPress(saveData->assignPADok); // (and OK on it, as the pad's)
                break;
            }
            if (c == 11 && m_NameAct == 2) { // (Shift+Tab: the grid's One Back, "Start from previous field")
                m_CurPos.Y = m_Max.Y;
                m_CurAct = 2;
                PC_PadPress(saveData->assignPADok);
                break;
            }
            if (c == 9 || c == 11) {
                continue; // (Tab on the last name, Shift+Tab on the first)
            }
            if (!PC_NameChar(c) || m_NameNum >= m_StrMaxNum) {
                continue;
            }
            name[m_NameNum] = (char)c;
            m_NameNum++;
            if (m_NameNum == m_StrMaxNum) {
                m_CurPos.Y = m_Max.Y; // (full: the cursor to OK, as the grid's last letter does)
                m_CurAct = 3;
            }
        }
    }

    if (m_SW == 1 && m_CurAct == 0) {
        if (m_NowMode != 4) {
            if (m_MainAct == 11) {
                return;
            }

            if (m_NameNum < m_StrMaxNum) {
                switch (m_NameAct) {
                case 0:
                    mname = m_MyName;
                    break;
                case 1:
                    mname = m_SurName;
                    break;
                case 2:
                    mname = m_GameName;
                    break;
                }
                mname[m_NameNum] = m_cbuf[0];
                m_NameNum++;
            }
        }

        else if (m_KanjiFlg == 1) {
            switch (m_NameAct) {
            case 0:
                if (m_NameNum < m_StrMaxNum) {
                    m_MyName[m_NameNum * 2] = m_cbuf[0];
                    m_MyName[m_NameNum * 2 + 1] = m_cbuf[1];
                    m_NameNum++;
                }
                break;

            case 1:
                if (m_NameNum < m_StrMaxNum) {
                    m_SurName[m_NameNum * 2] = m_cbuf[0];
                    m_SurName[m_NameNum * 2 + 1] = m_cbuf[1];
                    m_NameNum++;
                }
                break;

            case 2:
                if (m_NameNum < m_StrMaxNum) {
                    m_GameName[m_NameNum * 2] = m_cbuf[0];
                    m_GameName[m_NameNum * 2 + 1] = m_cbuf[1];
                    m_NameNum++;
                }
                break;
            }
        }

        if (m_NameNum == m_StrMaxNum) {
            m_CurPos.Y = m_Max.Y;
            m_CurAct = 3;
        }
    }

    else if (m_SW == -1 && m_KanjiFlg == 0 && m_CurAct != 4) {
        cbuf = "_";
        switch (m_NameAct) {
        case 0:
            if (m_NameNum > 0) {
                m_MyName[m_NameNum - 1] = *cbuf;
            }
            break;

        case 1:
            if (m_NameNum > 0) {
                m_SurName[m_NameNum - 1] = *cbuf;
            }
            break;

        case 2:
            if (m_NameNum > 0) {
                m_GameName[m_NameNum - 1] = *cbuf;
            }
            break;
        }

        m_NameNum--;
        if (m_NameNum < 0) {
            m_NameNum = 0;
        }
    }

    if (m_SW == 1 && m_CurAct == 1) {
        switch (m_NameAct) {
        case 0:
            m_NameNum = 0;
            FillName(m_MyName, 7);
            return;

        case 1:
            m_NameNum = 0;
            FillName(m_SurName, 18);
            return;

        case 2:
            m_NameNum = 4;
            FillName(m_GameName, "Kite", 14);
            break;
        }
    }
}

void NameEntry_Control::AllTlans()
{
    int n;
    int fixed = PC_IsFixedTick();

    switch (m_Tlans_Act) {
    case 2:

        m_Transparency = 0;
        m_Tlans_Act = 6;
        m_Move_Lock = 1;
        break;
    case 1:
        m_Tlans_Act = 5;
        m_Move_Lock = 1;
        break;
    case 5:

        if (m_WinAct == 0) {
            m_Transparency = 128;
            m_Tlans_Act = 3;
        }
        else if (fixed) {
            m_Transparency -= m_SubTrans;
        }
        if (m_Transparency < 0) {
            m_Transparency = 0;
            m_Tlans_Act = 3;
        }
        break;
    case 3:

        m_Tlans_Act = 6;
        break;
    case 6:
        if (fixed) {
            m_Transparency += m_SubTrans;
        }
        if (128 < m_Transparency) {
            m_Transparency = 128;
            m_Tlans_Act = 4;
        }
        break;
    case 4:

        m_Tlans_Act = 9;
        break;
    case 9:

        m_Move_Lock = 0;
        m_Tlans_Act = 0;
        break;
    }

    switch (m_WinAct) {
    case 0:

        for (n = 0; n < 4; n++) {
            m_Info[n].SetAlpha(m_Transparency);
        }

        m_Windows->SetAlpha(m_Transparency);
        return;
    case 1:

        for (n = 0; n < 4; n++) {
            m_Info[n].SetAlpha(m_Transparency);
        }
        m_menu->SetAlpha(m_Transparency);
        m_kanjiName->SetAlpha(m_Transparency);
        m_EnterEnd->SetAlpha(m_Transparency);
        m_KanjiInfo->SetAlpha(m_Transparency);
        for (n = 0; n < 6; n++) {
            m_NamePrev[n].SetAlpha(m_Transparency);
        }

        if (m_List) {
            for (n = 0; n < 18; n++) {
                m_List[n].SetAlpha(m_Transparency);
            }
        }

        if (m_winFlg) {
            if (fixed) {
                m_winTrans += m_SubTrans >> 1;
            }
            if (128 < m_winTrans) {
                m_winTrans = 128;
                m_winFlg = 0;
            }
        }
        else {
            if (fixed) {
                m_winTrans -= m_SubTrans >> 1;
            }
            if (m_winTrans < 0.0f) {
                m_winTrans = 0;
                m_winFlg = 1;
            }
        }
        if (m_Transparency < 128) {
            m_WinWaku->SetAlpha(m_Transparency);
            m_winTrans = 128;
        }
        else {
            m_WinWaku->SetAlpha(m_winTrans);
        }
        m_Windows->SetAlpha(m_Transparency);
        return;
    case 2:

        m_menu->SetAlpha(m_Transparency);
        m_kanjiName->SetAlpha(m_Transparency);
        m_EnterEnd->SetAlpha(m_Transparency);
        for (n = 0; n < 4; n++) {
            m_Info[n].SetAlpha(m_Transparency);
        }

        if (m_List) {
            for (n = 0; n < 18; n++) {
                m_List[n].SetAlpha(m_Transparency);
            }
        }
        m_Windows->SetAlpha(m_Transparency);
        return;
    case 3:

        m_menu->SetAlpha(m_Transparency);
        m_kanjiName->SetAlpha(m_Transparency);
        m_EnterEnd->SetAlpha(m_Transparency);
        for (n = 0; n < 4; n++) {
            m_Info[n].SetAlpha(m_Transparency);
            m_NameInfo[n].SetAlpha(m_Transparency);
        }

        for (n = 0; n < 2; n++) {
            m_RealName[n].SetAlpha(m_Transparency);
        }

        if (m_List) {
            for (n = 0; n < 18; n++) {
                m_List[n].SetAlpha(m_Transparency);
            }
        }
        m_Windows->SetAlpha(m_Transparency);
        break;
    }
}

void NameEntry_Control::DrawWindow()
{
    int x;
    int y;
    float wid;
    float hi;
    m_Windows->SetType(1);
    m_WinWaku->SetType(1);

    x = 240;
    y = 10;
    wid = 70.0f;
    hi = 16.0f;

    switch (m_NameAct) {
    case 1:
        x = m_NamePrevPos.X - 6;
        y = m_NamePrevPos.Y - 4;
        wid = 200.0f;
        hi = 16.0f;
        break;
    case 2:

        x = m_NamePrevPos.X - 6;
        y = m_NamePrevPos.Y + 41;
        wid = 160.0f;
        hi = 16.0f;
        break;
    }

    switch (m_WinAct) {
    case 0:

        m_Windows->SetDrawPos(m_InfoPos.X - 49, m_InfoPos.Y - 14);
        m_Windows->DispSquare(25, 2, 0);
        m_Windows->SetDrawPos(m_InfoPos.X + 140, m_InfoPos.Y + 40);
        m_Windows->DispPageCursol(0);

        break;
    case 1:

        m_Windows->SetDrawPos(m_NamePrevPos.X - 10, m_NamePrevPos.Y - 14);
        m_Windows->DispSquare(15, 4, 0);

        m_Windows->SetDrawPos(m_ListPos.X - 14, m_ListPos.Y - 14);
        m_Windows->DispSquare(27, 7, 0);

        m_Windows->SetDrawPos(m_MsgInfoPos.X - 14, m_MsgInfoPos.Y - 14);
        m_Windows->DispSquare(27, 2, 0);

        m_WinWaku->SetTexPos(0, 216, 4);
        m_WinWaku->SetTexelSize(16, 16);

        m_WinWaku->SetDrawPos(x, y);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(0, 1);
        m_WinWaku->SetDrawSize(wid, hi);
        m_WinWaku->MakePacket(4, 1);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(1, 1);

        m_WinWaku->SetDrawPos(x, y + 16);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(2, 1);
        m_WinWaku->SetDrawPos((int)(x + 16 + wid), y + 16);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(3, 1);

        m_WinWaku->SetDrawPos(x, y + 32);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(6, 1);
        m_WinWaku->SetDrawSize(wid, hi);
        m_WinWaku->MakePacket(5, 1);
        m_WinWaku->SetDrawSize(16.0f, 16.0f);
        m_WinWaku->MakePacket(7, 1);

        m_Face->Draw(m_FacePos.X, m_FacePos.Y, m_Transparency);

        break;
    case 2:

        m_Windows->SetDrawPos(m_NamePos.X - 40, m_NamePos.Y - 14);
        m_Windows->DispSquare(10, 1, 0);

        m_Windows->SetDrawPos(m_AffPos.X - 14, m_AffPos.Y - 14);
        m_Windows->DispSquare(15, 2, 0);

        m_Windows->SetDrawPos(m_AffPos.X + 45, m_AffPos.Y + 60);

        m_Windows->DispSquare(6, 2, 0);
        if (m_dialog == 0) {
            m_Windows->DispSelectCursol(m_AffPos.X + 45, m_AffPos.Y + 92, 6, 0, m_Transparency, 3);
        }
        else {
            m_Windows->DispSelectCursol(m_AffPos.X + 45, m_AffPos.Y + 72, 6, 1, m_Transparency, 3);
        }
        break;
    case 3:

        m_Windows->SetDrawPos(m_F_AffPos.X - 14, m_F_AffPos.Y - 14);
        m_Windows->DispSquare(17, 2, 0);

        m_Windows->SetDrawPos(m_NameInfoPos.X - 14, m_NameInfoPos.Y - 14);
        m_Windows->DispSquare(17, 5, 0);

        m_Windows->SetDrawPos(m_F_AffPos.X + 55, m_F_AffPos.Y + 60);

        m_Windows->DispSquare(6, 2, 0);
        if (m_dialog == 0) {
            m_Windows->DispSelectCursol(m_F_AffPos.X + 55, m_F_AffPos.Y + 92, 6, 0, m_Transparency, 3);
        }
        else {
            m_Windows->DispSelectCursol(m_F_AffPos.X + 55, m_F_AffPos.Y + 72, 6, 1, m_Transparency, 3);
        }
        break;
    }

    m_WinWaku->SendPacket();
    m_Windows->SendPacket();
    menuWin->Trans();
}

// The registration's messages are placed one by one for the English words: how far right another
// language's line starts to have the same middle.
static int PcInfoCentre(int message, int line)
{
    static const char* const english[] = {
        "Registration process for\0\"The World\" is finished.\0",
        "Reconfirming your name and\0character name.\0",
        "User registration is approved.\0\0",
        "To start the game, select\0\"The World\" from your desktop.\0",
        "Please enjoy \"The World.\"\0\0",
        "Registering your first name.\0\0",
        "Registering character name.\0for use in the game.\0",
    };
    if (!PC_Language() || message < 0 || message >= 7) {
        return 0;
    }
    return (ccKanjiStrWidth(ccKanjiStrSeparate(english[message], line), 2) - ccKanjiStrWidth(ccKanjiStrSeparate(InfoMsg(message), line), 2)) / 2;
}

// The grid's last row in another language: its words where the English ones start (the hand points
// there), the chosen one green.
static const char* PcEnterRow(char (&row)[96], int chosen)
{
    static const char* const words[3] = { "Default       ", "One Back       ", "Enter" };
    static const int places[3] = { 0, 108, 226 };
    int n = 0, x = 0;
    for (int i = 0; i < 3; i++) {
        char word[24] = {};
        strncpy(word, PC_Tr(words[i]), sizeof word - 1);
        for (int k = (int)strlen(word) - 1; k >= 0 && word[k] == ' '; k--) {
            word[k] = 0;
        }
        const int space = ccKanjiStrWidth(" ", 0) > 0 ? ccKanjiStrWidth(" ", 0) : 8;
        for (int first = i; n < 60 && (first || x + space / 2 < places[i]); first = 0) { // (one space at least)
            row[n++] = ' ';
            x += space;
        }
        n += snprintf(row + n, sizeof row - n, i + 1 == chosen ? "#G%s#W" : "%s", word);
        x += ccKanjiStrWidth(word, 0);
    }
    return row;
}

void NameEntry_Control::KanjiDraw()
{
    int n;
    int pointX;
    int pointY;
    char TempList[80];
    unsigned char NameFlg;
    unsigned char EntEndFlg;
    unsigned char MsgFlg;
    unsigned char AffName;
    int DmyMain;
    ccKanji* mlist;

    static const char* MenuBlockE[4] = {
        "Default        One Back        Enter",
        "#GDefault#W        One Back        Enter",
        "Default        #GOne Back#W        Enter",
        "Default        One Back        #GEnter#W",
    };

    pointX = 0;
    pointY = 0;
    NameFlg = 0;
    EntEndFlg = 0;
    MsgFlg = 0;
    AffName = 0;
    DmyMain = m_MainAct;
    switch (m_MainAct) {
    case 12:
    case 14:
    case 16:
        DmyMain = m_TempMainAct;
        break;
    }

    switch (DmyMain) {
    case 3:
        NameFlg = 1;
        EntEndFlg = 1;
        MsgFlg = 1;
        if (ReserveACT == -1) {
            for (n = 0; n < 18; n++) {
                pointX = n / 6;
                m_List[n].SetDrawPos(m_ListPos.X + 20 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + pointX * 120 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, HiraBlock[n]);
                }

                m_List[n].Disp(TempList);
                pointY++;
                if (pointY > 5) {
                    pointY = 0;
                }
            }
        }
        else {
            for (n = 0; n < 18; n++) {
                pointX = n / 6;
                m_DamyList[n].SetDrawPos(m_ListPos.X + 20 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + pointX * 120 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, HiraBlock[n]);
                }

                m_DamyList[n].Disp(TempList);
                pointY++;
                if (pointY > 5) {
                    pointY = 0;
                }
            }
        }
        break;
    case 5:
        NameFlg = 1;
        EntEndFlg = 1;
        MsgFlg = 1;
        if (ReserveACT == -1) {
            for (n = 0; n < 18; n++) {
                pointX = n / 6;
                m_List[n].SetDrawPos(m_ListPos.X + 20 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + pointX * 120 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, KanaBlock[n]);
                }

                m_List[n].Disp(TempList);
                pointY++;
                if (pointY > 5) {
                    pointY = 0;
                }
            }
        }
        else {
            for (n = 0; n < 18; n++) {
                pointX = n / 6;
                m_DamyList[n].SetDrawPos(m_ListPos.X + 20 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + pointX * 120 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, KanaBlock[n]);
                }

                m_DamyList[n].Disp(TempList);
                pointY++;
                if (pointY > 5) {
                    pointY = 0;
                }
            }
        }
        break;
    case 7:
        NameFlg = 1;
        EntEndFlg = 1;
        MsgFlg = 1;
        mlist = ReserveACT == -1 ? m_List : m_DamyList;

        for (n = 0; n < 18; n++) {
            pointY = n / 3;
            mlist[n].SetDrawPos(m_ListPos.X + 18 + pointX * 120, m_ListPos.Y - 4 + m_hi * pointY);
            if (n == m_NO) {
                imoq::CopyText(TempList, m_Blockbuf[0]);
                m_DispCurPos.X = (m_CurPos.X % 5) * 24 + (m_ListPos.X - 6 + pointX * 120);
                m_DispCurPos.Y = m_ListPos.Y - 14 + m_hi * pointY;
            }
            else {
                imoq::CopyText(TempList, EigoBlock[n]);
            }

            mlist[n].Disp(TempList);
            pointX++;
            if (pointX > 2) {
                pointX = 0;
            }
        }
        break;
    case 9:
        NameFlg = 1;
        EntEndFlg = 1;
        MsgFlg = 1;
        if (ReserveACT == -1) {
            for (n = 0; n < 15; n++) {
                pointY = n / 3;
                m_List[n].SetDrawPos(m_ListPos.X + 50 + pointX * 100, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + 30 + pointX * 100 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, KigouBlock[n]);
                }

                m_List[n].Disp(TempList);
                pointX++;
                if (pointX > 2) {
                    pointX = 0;
                }
            }
        }
        else {
            for (n = 0; n < 15; n++) {
                pointY = n / 3;
                m_DamyList[n].SetDrawPos(m_ListPos.X + 50 + pointX * 100, m_ListPos.Y + m_hi * pointY);
                if (n == m_NO) {
                    imoq::CopyText(TempList, m_Blockbuf[0]);
                    m_DispCurPos.X = m_ListPos.X + 30 + pointX * 100 + (m_CurPos.X % 5) * 20;
                    m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                }
                else {
                    imoq::CopyText(TempList, KigouBlock[n]);
                }

                m_DamyList[n].Disp(TempList);
                pointX++;
                if (pointX > 2) {
                    pointX = 0;
                }
            }
        }
        break;
    case 11:
        if (m_KanjiFlg == 0) {
            NameFlg = 1;
            EntEndFlg = 1;
            MsgFlg = 1;
            if (ReserveACT == -1) {
                for (n = 0; n < 10; n++) {
                    pointX = n / 5;
                    m_List[n].SetDrawPos(m_ListPos.X + 80 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                    if (n == m_NO) {
                        imoq::CopyText(TempList, m_Blockbuf[0]);
                        m_DispCurPos.X = m_ListPos.X + 60 + pointX * 120 + (m_CurPos.X % 5) * 20;
                        m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                    }
                    else {
                        imoq::CopyText(TempList, KanjiBlock[n]);
                    }

                    m_List[n].Disp(TempList);
                    pointY++;
                    if (pointY > 4) {
                        pointY = 0;
                    }
                }
            }
            else {
                for (n = 0; n < 10; n++) {
                    pointX = n / 5;
                    m_DamyList[n].SetDrawPos(m_ListPos.X + 80 + pointX * 120, m_ListPos.Y + m_hi * pointY);
                    if (n == m_NO) {
                        imoq::CopyText(TempList, m_Blockbuf[0]);
                        m_DispCurPos.X = m_ListPos.X + 60 + pointX * 120 + (m_CurPos.X % 5) * 20;
                        m_DispCurPos.Y = m_ListPos.Y + m_hi * pointY - 10;
                    }
                    else {
                        imoq::CopyText(TempList, KanjiBlock[n]);
                    }

                    m_DamyList[n].Disp(TempList);
                    pointY++;
                    if (pointY > 4) {
                        pointY = 0;
                    }
                }
            }

            m_KanjiInfo->SetDrawPos(m_KanjiInfoPos.X, m_KanjiInfoPos.Y);
            m_KanjiInfo->Disp(STR_WARNING);
        }
        else {
            NameFlg = 1;
            EntEndFlg = 0;
            MsgFlg = 1;
            for (n = 0; n < 6; n++) {
                if (m_MaxLine <= n + m_BreakNum) {
                    break;
                }

                if (m_ListNum[n + m_BreakNum] == -1) {
                    m_KanjiList[n].SetDrawPos(m_ListPos.X, m_ListPos.Y + m_hi * n);
                    if (m_NO == n + m_BreakNum) {
                        imoq::CopyText(TempList, m_Blockbuf_L[0]);
                        m_DispCurPos.X = m_ListPos.X + m_CurPos.X * 20;
                        m_DispCurPos.Y = m_ListPos.Y + m_hi * n - 10;
                    }
                    else {
                        imoq::CopyText(TempList, KanjiCodeBlock[n + m_BreakNum]);
                    }

                    m_KanjiList[n].Disp(TempList);
                }
                else {
                    m_KanjiList[n].SetDrawPos(m_ListPos.X, m_ListPos.Y + m_hi * n);
                    imoq::CopyText(TempList, KanjiList[m_ListNum[n + m_BreakNum]]);
                    m_KanjiList[n].Disp(TempList);
                }
            }
        }
        break;
    case 13:
        m_Info[0].SetDrawPos(m_InfoPos.X - 35 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y + 7);
        m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
        break;
    case 15:
        m_Info[0].SetDrawPos(m_InfoPos.X - 21 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y);
        m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
        m_Info[1].SetDrawPos(m_InfoPos.X - 21 + PcInfoCentre(m_InfoCount, 1), m_InfoPos.Y + 20);
        m_Info[1].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 1));
        break;
    case 17:
        AffName = 1;
        m_NameInfo[0].SetDrawPos(m_NameInfoPos.X, m_NameInfoPos.Y);
        m_NameInfo[0].Disp(STR_ENTRY_NAME);
        m_NameInfo[1].SetDrawPos(m_NameInfoPos.X, m_NameInfoPos.Y + 50);
        m_NameInfo[1].Disp(STR_ENTRY_GAME_NAME);
        m_Info[0].SetDrawPos(m_F_AffPos.X, m_F_AffPos.Y);
        m_Info[0].Disp(ccKanjiStrSeparate(STR_AFFIRMATION2, 0));
        m_Info[1].SetDrawPos(m_F_AffPos.X, m_F_AffPos.Y + 20);
        m_Info[1].Disp(ccKanjiStrSeparate(STR_AFFIRMATION2, 1));
        m_Info[2].SetDrawPos(m_F_AffPos.X + 80, m_F_AffPos.Y + 70);
        m_Info[2].Disp(STR_YES_J);
        m_Info[3].SetDrawPos(m_F_AffPos.X + 80, m_F_AffPos.Y + 90);
        m_Info[3].Disp(STR_NO_J);
        break;
    case 1:
    case 19:
        switch (m_InfoCount) {
        case 0:
            m_Info[0].SetDrawPos(m_InfoPos.X + 18 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y);
            m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
            m_Info[1].SetDrawPos(m_InfoPos.X + 26 + PcInfoCentre(m_InfoCount, 1), m_InfoPos.Y + 20);
            m_Info[1].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 1));
            break;
        case 1:
            m_Info[0].SetDrawPos(m_InfoPos.X + 4 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y);
            m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
            m_Info[1].SetDrawPos(m_InfoPos.X + 56 + PcInfoCentre(m_InfoCount, 1), m_InfoPos.Y + 20);
            m_Info[1].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 1));
            break;
        case 2:
            m_Info[0].SetDrawPos(m_InfoPos.X - 10 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y + 10);
            m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
            break;
        case 3:
            m_Info[0].SetDrawPos(m_InfoPos.X + 12 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y);
            m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
            m_Info[1].SetDrawPos(m_InfoPos.X - 18 + PcInfoCentre(m_InfoCount, 1), m_InfoPos.Y + 20);
            m_Info[1].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 1));
            break;
        case 4:
            m_Info[0].SetDrawPos(m_InfoPos.X + 10 + PcInfoCentre(m_InfoCount, 0), m_InfoPos.Y + 10);
            m_Info[0].Disp(ccKanjiStrSeparate(InfoMsg(m_InfoCount), 0));
            break;
        }
        break;
    }

    if (EntEndFlg) {
        m_EnterEnd->SetDrawPos(m_EnterEndPos.X, m_EnterEndPos.Y);
        char row[96];
        m_EnterEnd->Disp(PC_Language() ? PcEnterRow(row, m_CurAct) : MenuBlockE[m_CurAct]);
        switch (m_CurAct) {
        case 1:
            m_DispCurPos.X = m_EnterEndPos.X - 26;
            m_DispCurPos.Y = m_EnterEndPos.Y - 16;
            break;
        case 2:
            m_DispCurPos.X = m_EnterEndPos.X + 82;
            m_DispCurPos.Y = m_EnterEndPos.Y - 16;
            break;
        case 3:
            m_DispCurPos.X = m_EnterEndPos.X + 200;
            m_DispCurPos.Y = m_EnterEndPos.Y - 16;
            break;
        }
    }

    if (MsgFlg) {
        if (m_Err != 0) {
            m_Info[0].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y);
            m_Info[1].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y + 20);
            switch (m_Err) {
            case 1:
                m_Info[0].Disp(ccKanjiStrSeparate(StrMsg(3), 0));
                break;
            case 2:
                m_Info[0].Disp(ccKanjiStrSeparate(StrMsg(3), 1));
                break;
            case 3:
                m_Info[0].Disp(ccKanjiStrSeparate(StrMsg(3), 2));
                m_Info[1].Disp(ccKanjiStrSeparate(StrMsg(3), 3));
                break;
            }
        }
        else {
            switch (m_CurAct) {
            case 1:
                m_Info[0].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y);
                m_Info[0].Disp(ResetMsg(m_NameAct));
                break;
            case 2:
                m_Info[0].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y);
                m_Info[0].Disp(STR_ALLNAME_RESET);
                break;
            case 3:
                m_Info[0].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y);
                m_Info[0].Disp(STR_ENTER2);
                break;
            default:
                m_Info[0].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y);
                m_Info[0].Disp(ccKanjiStrSeparate(StrMsg(m_NameAct), 0));
                m_Info[1].SetDrawPos(m_MsgInfoPos.X + 7, m_MsgInfoPos.Y + 20);
                m_Info[1].Disp(ccKanjiStrSeparate(StrMsg(m_NameAct), 1));
                break;
            }
        }
    }

    if (AffName) {
        switch (m_NameAct) {
        case 0:
        case 1:
            break;
        case 2:
            m_RealName[0].SetDrawPos(m_NameInfoPos.X, m_NameInfoPos.Y + 20);
            m_RealName[0].Disp(m_EntryName);
            m_RealName[1].SetDrawPos(m_NameInfoPos.X, m_NameInfoPos.Y + 70);
            m_RealName[1].Disp(m_EntryGameName);
            break;
        }
    }

    if (NameFlg) {
        m_NamePrev[1].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y);
        m_NamePrev[1].Disp(ccKanjiStrSeparate(NameInfoBlock(m_NameAct), 1));
        m_NamePrev[2].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 45);
        m_NamePrev[2].Disp(ccKanjiStrSeparate(NameInfoBlock(m_NameAct), 2));
        switch (m_NameAct) {
        case 0:
            m_NamePrev[4].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 20);
            m_NamePrev[4].Disp(m_SurName);
            m_NamePrev[5].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 60);
            m_NamePrev[5].Disp(m_GameName);
            return;
        case 1:
            m_NamePrev[4].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 20);
            m_NamePrev[4].Disp(m_TempName);
            m_NamePrev[5].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 60);
            m_NamePrev[5].Disp(m_GameName);
            return;
        case 2:
            m_NamePrev[4].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 20);
            m_NamePrev[4].Disp(m_SurName);
            m_NamePrev[5].SetDrawPos(m_NamePrevPos.X, m_NamePrevPos.Y + 60);
            m_NamePrev[5].Disp(m_TempName);
            break;
        }
    }
}

void NameEntry_Control::DrawCur()
{
    if (m_WinAct == 1) {
        if (m_KanjiFlg == 0) {
            m_DispCurPos.X += 20.0f;
            m_DispCurPos.Y += 20.0f;
        }
        else {
            m_DispCurPos.Y += 20.0f;
        }

        if (m_Transparency) {
            m_Windows->DispSelectCursol(m_DispCurPos.X, m_DispCurPos.Y, 1, 1, m_Transparency, 1);
            m_Windows->SendPacket();
        }
    }
}

static inline int NameCount(NameEntry_Control* entry, char* name)
{
    int num;
    const char* cbuf;

    num = 0;
    cbuf = strstr(name, "_");
    if (cbuf) {
        num = strlen(cbuf);
    }

    num = entry->m_StrMaxNum - num;
    return num;
}

void NameEntry_Control::JudgmentProcess()
{
    int ErrFlg;
    NameBuf TempName;
    int num = 0;
    ErrFlg = 0;

    switch (m_CurAct) {
    case 2:

        if (m_SW == 1) {
            switch (m_NameAct) {
            case 0:
                m_Err = 2;
                break;
            case 1:

                m_Err = 2;

                break;
            case 2:

                m_TempMainAct = m_MainAct;
                m_TmpWinAct = m_WinAct;
                m_TmpNowMode = m_NowMode;
                m_SW = 0;
                imoq::CopyText(m_TempName, m_SurName);
                if (m_Play_Lock == 0) {
                    m_Tlans_Act = 3;
                    m_Play_Lock = 2;
                }
                break;
            }
        }

        break;
    case 3:

        if (m_SW == 1) {
            if (m_NameNum > 0) {
                switch (m_NameAct) {
                case 1:
                    num = NameCount(this, m_SurName);
                    strncpy(TempName, m_SurName, num);
                    break;
                case 2:

                    num = NameCount(this, m_GameName);
                    strncpy(TempName, m_GameName, num);
                    break;
                }
                TempName[num] = 0;

                ErrFlg = CheckName(&TempName, m_NameAct);

                if (ErrFlg == 2) {
                    ErrFlg = 0;
                    m_Err = 1;
                }
                else if (ErrFlg != 1) {
                    m_TempMainAct = m_MainAct;
                    m_TmpWinAct = m_WinAct;
                    m_TmpNowMode = m_NowMode;
                    m_SW = 0;

                    if (m_Play_Lock == 0) {
                        if (m_NameAct == 2) {
                            m_Tlans_Act = 1;
                        }
                        else {
                            m_Tlans_Act = 3;
                        }
                        m_Play_Lock = 1;
                    }
                }
            }
            else {
                m_Err = 1;
            }
        }
        break;
    }

    if (ErrFlg) {
        m_Err = 3;
    }

    if (m_Play_Lock == 1 && m_Tlans_Act == 3) {
        if (m_Q_Act == 0) {
            m_MainAct = 12;
        }
        if (m_Q_Act == 1) {
            m_MainAct = 14;
        }
        if (m_Q_Act == 2) {
            m_MainAct = 16;
        }
        m_Play_Lock = 0;
    }

    if (m_Play_Lock == 2 && m_Tlans_Act == 3) {
        if (m_Q_Act == 2) {
            m_NameAct = 1;
            m_Q_Act = 1;

            m_StrMaxNum = 18;

            m_Windows->InitCursol(0);
            m_CurAct = 0;
            InitCurXY(m_CurPos);
            m_NameNum = NameCount(this, m_SurName);
            m_MainAct = m_TempMainAct;
            m_WinAct = m_TmpWinAct;
            m_NowMode = m_TmpNowMode;
        }

        switch (m_NowMode) {
        case 0:
            SetHira();
            break;
        case 1:

            SetKana();
            break;
        case 2:

            SetEigo();
            break;
        case 3:

            SetKigou();
            break;
        case 4:

            SetKanji();
            break;
        }
        m_Play_Lock = 0;
    }
}

int NameEntry_Control::CheckName(NameBuf* TmpName, int NameAct)
{
    const char* List[24] = {
        "mia",      "orca",          "marlo",     "sanjuro", "nukeusagimaru", "balmung", "moonstone",         "piros", "wiseman",  "elk",     "natsume", "rachel",
        "gardenia", "terajimaryoko", "blackrose", "mistral", "helba",         "lios",    "bandai@uchiyamada", "linda", "tartarga", "tsukasa", "subaru",  "sora",
    };
    int n;
    int i;
    NameBuf name;
    NameBuf J_buf;

    imoq::CopyText(J_buf, *TmpName);
    strlwr(J_buf);
    name[0] = 0;

    for (n = i = 0; n < static_cast<int>(sizeof(name) - 1); n++) {
        if (J_buf[n] == 0) {
            break;
        }
        if (J_buf[n] != ' ') {
            name[i++] = J_buf[n];
        }
    }
    name[i] = 0;

    if (name[0] == 0) {
        return 2;
    }

    if (NameAct == 2) {
        for (n = 0; n < std::ssize(List); n++) {
            if (strcmp(name, List[n]) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

void NameEntry_Control::SetBufBlock()
{
    switch (m_MainAct) {
    case 3:
        m_NO = m_CurPos.Y + (m_CurPos.X / 5) * 5 + (m_CurPos.X / 5);
        ARRAY_ASSIGN(m_Blockbuf[0], HiraBlock[m_NO]);

        if (m_CurAct == 0) {
            CutInBlock(m_Blockbuf[0], m_CurPos.X % 5);
        }
        break;

    case 5:
        m_NO = m_CurPos.Y + (m_CurPos.X / 5) * 5 + (m_CurPos.X / 5);
        ARRAY_ASSIGN(m_Blockbuf[0], KanaBlock[m_NO]);
        if (m_CurAct == 0) {
            CutInBlock(m_Blockbuf[0], m_CurPos.X % 5);
        }
        break;

    case 7:
        m_NO = m_CurPos.X / 5 + m_CurPos.Y * 3;
        ARRAY_ASSIGN(m_Blockbuf[0], EigoBlock[m_NO]);
        if (m_CurAct == 0) {
            CutInBlock(m_Blockbuf[0], m_CurPos.X % 5);
        }
        break;

    case 9:
        m_NO = m_CurPos.X / 5 + m_CurPos.Y * 3;
        ARRAY_ASSIGN(m_Blockbuf[0], KigouBlock[m_NO]);
        if (m_CurAct == 0) {
            CutInBlock(m_Blockbuf[0], m_CurPos.X % 5);
        }
        break;

    case 11:
        if (m_KanjiFlg == 0) {
            m_NO = m_CurPos.Y + (m_CurPos.X / 5) * 5;
            ARRAY_ASSIGN(m_Blockbuf[0], KanjiBlock[m_NO]);
            if (m_CurAct == 0) {
                CutInBlock(m_Blockbuf[0], m_CurPos.X % 5);
            }
        }
        else {
            m_NO = m_CurPos.Y;
            ARRAY_ASSIGN(m_Blockbuf_L[0], KanjiCodeBlock[m_NO]);
            if (m_CurAct == 0) {
                CutInBlock(m_Blockbuf_L[0], m_CurPos.X);
            }
        }
        break;
    }
}

void NameEntry_Control::CutInBlock(char* cblk, int point)
{
    int n;
    int res;
    char cbuf[3];
    char set[3] = "";
    char* torken;
    NameBlockL dummy;
    NameBlockL bufBlock;
    imoq::CopyText(set, "#G");
    imoq::CopyText(dummy, cblk);

    for (n = point * 2; n < m_dat->Wid; n += 2) {
        dummy[n] = 0;
        dummy[n + 1] = 0;
    }

    cbuf[0] = cblk[point * 2];
    cbuf[1] = cblk[point * 2 + 1];
    cbuf[2] = 0;

    imoq::CopyText(m_cbuf, cbuf);

    res = strcmp(cbuf, "  ");

    if (m_dat->NullFlg) {
        if (res == 0) {
            imoq::CopyText(cbuf, "  ");
        }
        if (res == 0 && m_dat->ResetFlg && m_SW == 1) {
            m_SW = 0;
        }
    }

    else if (res == 0) {
        m_SW = 0;
    }

    torken = cblk + point * 2 + 2;

    imoq::CopyText(bufBlock, torken);
    sprintf(cblk, "%s%s%s#W%s", dummy, set, cbuf, bufBlock);
}

NameEntry_Control::NameEntry_Control()
{
    Init();
}

NameEntry_Control::~NameEntry_Control()
{
    Delete();
}

void NameEntry_Control::Init()
{
    int n;

    m_hi = 20;
    m_NO = 0;
    m_Pushflg = 0;
    m_Pushcnt = 0;
    m_RepeatCount = 30;

    m_NowMode = 2;
    m_NameAct = 1;
    m_Q_Act = 1;
    m_StrMaxNum = 18;

    m_WinAct = 0;
    m_CurAct = 5;
    m_ChangeFLg = 1;
    m_winFlg = 1;
    m_List = 0;
    m_NameNum = 0;
    m_dialog = 0;
    m_InfoCount = 0;
    m_Play_Lock = 0;
    m_ALL_Lock = 1;
    m_Move_Lock = 0;
    m_Err = 0;
    m_TimeCount = 0;
    m_switch = 1;
    SetALLPos();

    imoq::CopyText(m_MyName, "\0");
    imoq::CopyText(m_SurName, "\0");
    imoq::CopyText(m_GameName, "\0");
    imoq::CopyText(m_TempName, "\0");
    imoq::CopyText(m_TrueName, "\0");
    imoq::CopyText(m_TrueGameName, "\0");

    FillName(m_MyName, 7);
    FillName(m_SurName, 18);
    FillName(m_GameName, "Kite", 14);
    m_NowMode = 2;
    m_NameNum = NameCount(this, m_SurName);

    m_KanjiLayer = new ccLayer(131, 0);
    m_MainAct = 0;
    ReserveACT = -1;

    m_menu = new ccKanji;
    m_menu->SetDrawLayer(m_KanjiLayer);
    m_menu->SetColor(7);

    m_kanjiName = new ccKanji;
    m_kanjiName->SetDrawLayer(m_KanjiLayer);
    m_kanjiName->SetColor(7);

    SetKanjiType(m_kanjiName, 3);

    m_EnterEnd = new ccKanji;
    m_EnterEnd->SetDrawLayer(m_KanjiLayer);
    m_EnterEnd->SetColor(7);

    m_KanjiInfo = new ccKanji;
    m_KanjiInfo->SetDrawLayer(m_KanjiLayer);
    m_KanjiInfo->SetColor(18);
    m_KanjiInfo->ctrl &= ~0x10;
    // CutInBlock writes the cursor's row back with its colour codes (#G, #W: four bytes more) and
    // its end: a full 14-byte row (EigoBlock's ten letters and spaces) needs 15. Room for the codes,
    // in both (retail's single rows, in the heap's rounding).
    m_Blockbuf = new NameBlock[2];
    ARRAY_ASSIGN(m_Blockbuf[0], HiraBlock[m_NO]);
    m_Blockbuf_L = new NameBlockL[2];
    m_KanjiAct = 0;
    m_KanjiFlg = 0;

    SearchPoint();

    m_RealName = new ccKanji[2];

    for (n = 0; n < 2; n++) {
        m_RealName[n].SetDrawLayer(m_KanjiLayer);
        m_RealName[n].SetColor(7);

        SetKanjiType(&m_RealName[n], 3);
    }

    m_KanjiList = new ccKanji[6];
    m_BreakNum = 0;
    for (n = 0; n < 6; n++) {
        m_KanjiList[n].SetDrawLayer(m_KanjiLayer);
        m_KanjiList[n].SetColor(7);

        SetKanjiType(&m_KanjiList[n], 3);
    }

    m_RemitLine = 6;

    m_dat = new ExtCutInData;
    m_dat->Wid = 14;
    m_dat->NullFlg = 1;
    m_dat->ResetFlg = 0;

    ccInitMenuWindow(m_KanjiLayer);
    m_Windows = new ccMenuWindow;
    m_Windows->SetPrim(300, 0);
    m_Windows->SetDrawLayer(m_KanjiLayer);
    m_Windows->SetType(1);
    m_Windows->InitCursol(0);

    m_WinWaku = new ccMenuWindow;
    m_WinWaku->SetPrim(300, 0);
    m_WinWaku->SetDrawLayer(m_KanjiLayer);
    m_WinWaku->SetType(1);

    m_Face = new ccFacePanel(m_KanjiLayer);

    m_Info = new ccKanji[4];
    m_NameInfo = new ccKanji[4];

    for (n = 0; n < 4; n++) {
        m_Info[n].SetDrawLayer(m_KanjiLayer);
        m_Info[n].SetColor(7);

        SetKanjiType(&m_Info[n], 2);

        m_NameInfo[n].SetDrawLayer(m_KanjiLayer);
        m_NameInfo[n].SetColor(7);

        SetKanjiType(&m_NameInfo[n], 2);
    }

    m_List = new ccKanji[18];
    m_DamyList = new ccKanji[18];

    for (n = 0; n < 18; n++) {
        m_List[n].SetDrawLayer(m_KanjiLayer);
        m_List[n].SetColor(7);

        SetKanjiType(&m_List[n], 3);

        m_DamyList[n].SetDrawLayer(m_KanjiLayer);
        m_DamyList[n].SetColor(7);

        SetKanjiType(&m_DamyList[n], 3);
    }

    m_NamePrev = new ccKanji[6];
    for (n = 0; n < 6; n++) {
        m_NamePrev[n].SetDrawLayer(m_KanjiLayer);
        m_NamePrev[n].SetColor(7);

        if (n > 2) {
            SetKanjiType(&m_NamePrev[n], 3);
        }
    }

    m_Tlans_Act = 2;
    m_Transparency = 128;
    m_SubTrans = 10;
    m_winTrans = 128;

    ccPortVolSet(0, hdSynPortVol[0]);
}

void NameEntry_Control::Delete()
{
    ccDelMenuWindow();

    delete[] m_KanjiList;
    delete m_KanjiLayer;
    delete m_menu;
    delete[] m_Blockbuf;
    delete[] m_Blockbuf_L;
    delete[] m_KanjiCordNum;
    delete[] m_List;
    delete[] m_DamyList;
    delete m_dat;
    delete m_EnterEnd;
    delete[] m_NameInfo;
    delete[] m_Info;
    delete m_kanjiName;
    delete m_Windows;
    delete m_WinWaku;
    delete m_Face;
    delete[] m_ListNum;
    delete[] m_RealName;
    delete[] m_NamePrev;
    delete m_KanjiInfo;
}

void NameEntry_Control::SetALLPos()
{
    InitCurXY(m_NamePos);
    InitCurXY(m_ModePos);
    InitCurXY(m_CurPos);
    InitCurXY(m_ListPos);
    InitCurXY(m_EnterEndPos);

    m_InfoPos.X = 0x78;
    m_InfoPos.Y = 0xAA;

    m_ListPos.X = 0x46;
    m_ListPos.Y = 0x91;

    m_MsgInfoPos.X = 0x46;
    m_MsgInfoPos.Y = 0x13B;

    m_NamePos.X = 0xD4;
    m_NamePos.Y = 0x5A;

    m_ModePos.X = 0x4D;
    m_ModePos.Y = 0x75;

    m_EnterEndPos.X = 0x7C;
    m_EnterEndPos.Y = 0x10E;

    m_DispCurPos.X = 0;
    m_DispCurPos.Y = 0;

    m_AffPos.X = 0x96;
    m_AffPos.Y = 0x96;

    m_F_AffPos.X = 0x96;
    m_F_AffPos.Y = 0xC8;

    m_NameInfoPos.X = 0x96;
    m_NameInfoPos.Y = 0x32;

    m_NamePrevPos.X = 0xEA;
    m_NamePrevPos.Y = 0x18;

    m_KanjiInfoPos.X = 0xB9;
    m_KanjiInfoPos.Y = 0xFA;

    m_FacePos.X = 0x32;
    m_FacePos.Y = 0xE;
}

void NameEntry_Control::SearchPoint()
{
    m_ListNum = 0;
    m_KanjiCordNum = 0;
}

void NameEntry_Control::InitCurXY(CUR_XY& xypos)
{
    xypos.X = 0;
    xypos.Y = 0;
}

void NameEntry_Control::ChangeACT()
{
    if (ReserveACT != -1) {
        m_MainAct = ReserveACT;
        ReserveACT = -1;
        m_ChangeFLg = 1;

        m_dat->ResetFlg = 0;
        m_CurPos.Y = 0;
        m_CurPos.X = 0;

        m_CurAct = 0;

        m_ALL_Lock = 0;
    }
}

unsigned char NameEntry_Control::CurRepeat(unsigned int key)
{
    if (ccSys->pad[0].push & key) {
        m_Pushflg = 1;
        return 1;
    }
    if (ccSys->pad[0].unpush & key) {
        m_RepeatCount = 0x1E;
        m_Pushflg = 0;
        return 0;
    }

    if ((ccSys->pad[0].repeat & key) && PC_IsFixedTick()) {
        m_Pushcnt += 1;
        if (m_Pushcnt == m_RepeatCount) {
            m_RepeatCount = 9;
            m_Pushcnt = 2;
            return 1;
        }
    }

    return 0;
}

void NameEntry_Control::SetNameOne()
{
    int num;

    m_dialog = 0;

    imoq::CopyText(m_MyName, "\0");

    strncpy(m_MyName, m_TempName, m_NameNum);

    num = NameCount(this, m_MyName);

    imoq::CopyText(m_TrueName, m_MyName);

    m_InfoCount += 1;
    m_Windows->InitCursol(0);
    m_CurAct = 0;
    InitCurXY(m_CurPos);

    m_MainAct = m_TempMainAct;
    m_WinAct = m_TmpWinAct;
    m_NameNum = num = NameCount(this, m_SurName);
    m_NameAct = 1;
    m_Q_Act = 1;
    m_NowMode = m_TmpNowMode;
    m_InfoCount = 2;

    m_MainAct = m_TempMainAct;
    m_WinAct = m_TmpWinAct;

    switch (m_NowMode) {
    case 0:
        SetHira();
        return;

    case 1:
        SetKana();
        return;

    case 2:
        SetEigo();
        return;

    case 3:
        SetKigou();
        return;

    case 4:
        SetKanji();
        break;
    }
}

void NameEntry_Control::PlayNameOne()
{
    int num;

    imoq::CopyText(m_MyName, "\0");

    strncpy(m_MyName, m_TempName, m_NameNum);

    num = NameCount(this, m_MyName);

    imoq::CopyText(m_TrueName, m_MyName);

    m_InfoCount += 1;
    m_Windows->InitCursol(0);
    m_CurAct = 0;
    InitCurXY(m_CurPos);

    m_MainAct = m_TempMainAct;
    m_WinAct = m_TmpWinAct;
    m_NameNum = num = NameCount(this, m_SurName);
    m_NameAct = 1;
    m_Q_Act = 1;
    m_NowMode = 0;

    m_InfoCount = 2;
}

void NameEntry_Control::SetNameTwo()
{
    int num;
    m_dialog = 0;

    imoq::CopyText(m_SurName, "\0");

    strncpy(m_SurName, m_TempName, m_NameNum);

    num = NameCount(this, m_SurName);

    imoq::CopyText(m_TrueSurName, m_SurName);

    m_InfoCount += 1;
    m_Windows->InitCursol(0);
    m_CurAct = 0;
    InitCurXY(m_CurPos);

    m_InfoCount = 2;

    m_StrMaxNum = 0xE;
    m_NameNum = num = NameCount(this, m_GameName);
    m_NameAct = 2;
    m_Q_Act = 2;
    m_MainAct = m_TempMainAct;
    m_WinAct = m_TmpWinAct;
    m_NowMode = m_TmpNowMode;

    switch (m_NowMode) {
    case 0:
        SetHira();
        return;

    case 1:
        SetKana();
        return;

    case 2:
        SetEigo();
        return;

    case 3:
        SetKigou();
        return;

    case 4:
        SetKanji();
        break;
    }
}

void NameEntry_Control::PlayNameTwo()
{
    int num;

    imoq::CopyText(m_SurName, "\0");

    strncpy(m_SurName, m_TempName, m_NameNum);

    num = NameCount(this, m_SurName);

    imoq::CopyText(m_TrueSurName, m_SurName);

    m_InfoCount += 1;
    m_Windows->InitCursol(0);
    m_CurAct = 0;
    InitCurXY(m_CurPos);

    m_MainAct = m_TempMainAct;
    m_WinAct = m_TmpWinAct;

    m_InfoCount = 2;

    m_StrMaxNum = 0xE;
    m_NameNum = num = NameCount(this, m_GameName);
    m_NameAct = 2;
    m_Q_Act = 2;
    m_NowMode = 0;
}

void NameEntry_Control::SetNameThree()
{
    m_TmpWinAct = m_WinAct;
    m_MainAct = 0x11;
    m_WinAct = 3;
    m_CurAct = 4;
    m_dialog = 0;

    m_StrMaxNum = 0x12;
    imoq::CopyText(m_EntryName, m_TrueSurName);
    int num = NameCount(this, m_TrueSurName);
    m_EntryName[num] = 0;

    m_StrMaxNum = 0x12;
    imoq::CopyText(m_EntrySurName, m_TrueSurName);
    num = NameCount(this, m_TrueSurName);
    m_EntrySurName[num] = 0;

    m_StrMaxNum = 0xE;
    imoq::CopyText(m_EntryGameName, m_GameName);
    num = NameCount(this, m_GameName);
    m_EntryGameName[num] = 0;
}

void NameEntry_Control::PlayNameThree()
{
    switch (m_SW) {
    case 1:
        if (m_dialog != 0) {
            m_NameFlg = 1;
        }
        else {
            m_NameFlg = -1;
        }

        m_Tlans_Act = 1;
        break;

    case -1:
        m_NameFlg = -1;
        m_Tlans_Act = 1;
        m_SW = 0;
        break;
    }

    if ((m_NameFlg != 0) && (m_Tlans_Act == 3)) {
        m_Windows->InitCursol(0);
        m_CurAct = 0;
        InitCurXY(m_CurPos);

        switch (m_NameFlg) {
        case 1:
            m_NameNum = 0;
            m_MainAct = 0x12;

            imoq::AppendText(m_TrueGameName, m_TempName);
            return;

        case -1:
            m_MainAct = m_TempMainAct;
            m_WinAct = m_TmpWinAct;
            m_CurAct = 3;
            break;
        }
    }
}

void NameEntry_Control::SetStartInfoMsg()
{
    m_MainAct = 1;
}

void NameEntry_Control::PlayStartInfoMsg()
{
    switch (m_SW) {
    case 1:
        m_Tlans_Act = 1;
        break;

    case -1:
        m_SW = 0;
        break;
    }

    if (m_Tlans_Act == 3) {
        m_InfoCount += 1;
    }

    if (1 < m_InfoCount) {
        m_Tlans_Act = 2;
        m_MainAct = 6;
        m_WinAct = 1;
        m_CurAct = 0;
        m_Max.X = 0xE;
        m_Max.Y = 5;
        m_Min.X = 0;
        m_Min.Y = 0;
    }
}

void NameEntry_Control::SetInfoMsg()
{
    m_CurAct = 5;
    m_MainAct = 0x13;
    m_WinAct = 0;
}

void NameEntry_Control::PlayInfoMsg()
{
    switch (m_SW) {
    case 1:
        m_Tlans_Act = 1;
        break;

    case -1:
        m_SW = 0;
        break;
    }

    if (m_Tlans_Act == 3) {
        m_InfoCount += 1;
    }

    if (4 < m_InfoCount) {
        m_MainAct = 0x14;
    }
}

inline void NameEntry_Control::SetReserveACT()
{
    switch (m_NowMode) {
    case 0:
        ReserveACT = 2;
        break;
    case 1:
        ReserveACT = 4;
        break;
    case 2:
        ReserveACT = 6;
        break;
    case 3:
        ReserveACT = 8;
        break;
    case 4:
        ReserveACT = 0xA;
        break;
    case 5:
        break;
    }

    m_ALL_Lock = 1;
}

void NameEntry_Control::SetKana()
{
    if (m_ALL_Lock != 0) {
        m_ALL_Lock = 0;
    }

    m_MainAct = 5;

    m_Max.X = 0xE;
    m_Max.Y = 5;
    m_Min.X = 0;
    m_Min.Y = 0;
}

void NameEntry_Control::PlayKana()
{
    if (m_NowMode != 1) {
        SetReserveACT();
    }
}

void NameEntry_Control::SetHira()
{
    m_MainAct = 3;

    if (m_ALL_Lock != 0) {
        m_ALL_Lock = 0;
    }

    m_Max.X = 0xE;
    m_Max.Y = 5;
    m_Min.X = 0;
    m_Min.Y = 0;
}

void NameEntry_Control::PlayHira()
{
    if (m_NowMode != 0) {
        SetReserveACT();
    }
}

void NameEntry_Control::SetEigo()
{
    if (m_ALL_Lock != 0) {
        m_ALL_Lock = 0;
    }

    m_MainAct = 7;

    m_Max.X = 0xE;
    m_Max.Y = 5;
    m_Min.X = 0;
    m_Min.Y = 0;
}

void NameEntry_Control::PlayEigo()
{
    if (m_NowMode != 2) {
        SetReserveACT();
    }
}

void NameEntry_Control::SetKanji()
{
    if (m_ALL_Lock != 0) {
        m_ALL_Lock = 0;
    }

    m_MainAct = 0xB;

    m_Max.X = 9;
    m_Max.Y = 4;
    m_Min.X = 0;
    m_Min.Y = 0;

    m_dat->ResetFlg = 1;
    m_ExKanjiLock = 1;
}

void NameEntry_Control::PlayKanji()
{
    switch (m_KanjiAct) {
    case 0:

        if ((m_SW == 1) && (m_NameNum < m_StrMaxNum) && (m_CurAct == 0)) {
            SubSetKanji(0);
        }
        break;
    case 1:

        if (m_SW != 0) {
            SubSetKanji(1);
        }
        break;
    }

    if (m_NowMode != 4) {
        if (m_KanjiAct != 0) {
            SubSetKanji(1);
        }
        SetReserveACT();
    }
}

void NameEntry_Control::SubSetKanji(int mode)
{
    int num;

    switch (mode) {
    case 0:
        m_ExKanjiLock = 0;
        m_KanjiFlg = 1;
        m_KanjiAct = 1;
        m_Max.X = 16;
        m_Max.Y = m_MaxLine - 1;
        m_Min.X = 0;
        m_Min.Y = 1;
        m_tempCur = m_CurPos;

        num = (m_CurPos.X % 5) + m_CurPos.Y * 5 + (m_CurPos.X / 5) * 25;
        m_CurPos.Y = m_KanjiCordNum[num];
        m_CurPos.X = 0;

        if (m_CurPos.Y == 0) {
            m_dat->Wid = 38;
        }

        m_dat->Wid = 38;
        m_dat->NullFlg = 0;
        m_RemitLine = 0;
        m_DispMax.Y = 5;
        m_DispMax.X = 17;

        m_BreakNum = m_CurPos.Y;
        if (m_BreakNum < 0) {
            m_BreakNum = 0;
        }

        m_CurPos.Y++;

        while (m_MaxLine < m_BreakNum + 6) {
            m_BreakNum--;
        }

        return;

    case 1:
        m_KanjiFlg = 0;
        m_CurPos = m_tempCur;
        m_KanjiAct = 0;
        m_Max.X = 9;
        m_Max.Y = 4;
        m_Min.X = 0;
        m_Min.Y = 0;

        m_dat->Wid = 14;
        m_dat->NullFlg = 1;

        m_RemitLine = 6;

        m_ExKanjiLock = 1;
        break;
    }
}

void NameEntry_Control::SetKigou()
{
    if (m_ALL_Lock != 0) {
        m_ALL_Lock = 0;
    }

    m_MainAct = 9;

    m_Max.X = 0xC;
    m_Max.Y = 4;
    m_Min.X = 0;
    m_Min.Y = 0;
}

void NameEntry_Control::PlayKigou()
{
    if (m_NowMode != 3) {
        SetReserveACT();
    }
}

// UI mods (issue #2, request 43): what the registration screen shows, each frame it runs
// (game.name_entry), and a mod's action on it, taken here on the screen's own thread.
void PC_UiNameEntryShown(
    int stage,
    int waiting,
    int field,
    int selected,
    int max_user,
    int max_char,
    const char* const* lines,
    int nlines,
    const char* user,
    int user_len,
    const char* chr,
    int chr_len
); // port/game/ui_state.cpp
extern "C" int imoq_ui_name_take(char* text, int size); // port/ps2/ui_state.cpp: 0 none, else the kind (IMOQ_NAME_*)

// The screen's stage: 1 a message (OK goes on), 2 typing a name, 3 the Proceed? question; 0 between.
static int PcNameStage(NameEntry_Control* e)
{
    switch (e->m_MainAct) {
    case 1:
    case 13:
    case 15:
    case 19:
        return 1;
    case 17:
        return 3;
    default:
        return e->m_MainAct >= 2 && e->m_MainAct <= 11 ? 2 : 0;
    }
}

static void PcNameEntryFrame(NameEntry_Control* e)
{
    int stage = PcNameStage(e);
    // A mod's action (menu.act "name_next", "name_set", "name_enter", "name_default", "name_confirm").
    char text[32];
    int kind = imoq_ui_name_take(text, sizeof text);
    if (kind) {
        if (kind == 1 && stage == 1) { // (OK on the message)
            PC_PadPress(saveData->assignPADok);
        }
        else if ((kind == 2 || kind == 3 || kind == 4) && stage == 2 && !e->m_dialog) {
            int field = kind == 2 ? 1 : kind == 3 ? 2 : e->m_NameAct; // (the user name, the character's, or the one being typed)
            if (kind != 4 || text[0]) {
                char* name = field == 1 ? (char*)e->m_SurName : field == 2 ? (char*)e->m_GameName : (char*)e->m_MyName;
                int max = field == 1 ? 18 : 14;
                int n = 0;
                for (; text[n] && n < max; n++) {
                    name[n] = text[n];
                }
                for (int k = n; k < max; k++) {
                    name[k] = '_';
                }
                name[max] = 0;
                if (field == e->m_NameAct) {
                    e->m_NameNum = (short)n;
                }
            }
            if (kind == 4) { // (and the grid's Enter: the name done)
                e->m_CurPos.Y = e->m_Max.Y;
                e->m_CurAct = 3;
                PC_PadPress(saveData->assignPADok);
            }
        }
        else if ((kind == 5 || kind == 8) && stage == 2) { // (the grid's Default; its One Back: the name before)
            e->m_CurPos.Y = e->m_Max.Y;
            e->m_CurAct = kind == 5 ? 1 : 2;
            PC_PadPress(saveData->assignPADok);
        }
        else if ((kind == 6 || kind == 7) && stage == 3) { // (YES or NO on Proceed?)
            e->m_dialog = kind == 6 ? 1 : 0;
            PC_PadPress(saveData->assignPADok);
        }
    }
    // What it shows.
    const char* lines[3] = { "", "", "" };
    int nl = 0;
    if (stage == 1) {
        lines[nl++] = ccKanjiStrSeparate(InfoMsg(e->m_InfoCount), 0);
        lines[nl++] = ccKanjiStrSeparate(InfoMsg(e->m_InfoCount), 1);
    }
    else if (stage == 3) {
        lines[nl++] = ccKanjiStrSeparate(STR_AFFIRMATION2, 0);
        lines[nl++] = ccKanjiStrSeparate(STR_AFFIRMATION2, 1);
    }
    else if (stage == 2) {
        if (e->m_Err) {
            lines[nl++] = ccKanjiStrSeparate(StrMsg(3), e->m_Err == 1 ? 0 : e->m_Err == 2 ? 1 : 2);
            if (e->m_Err == 3) {
                lines[nl++] = ccKanjiStrSeparate(StrMsg(3), 3);
            }
        }
        else if (e->m_CurAct == 1) {
            lines[nl++] = ResetMsg(e->m_NameAct);
        }
        else if (e->m_CurAct == 2) {
            lines[nl++] = STR_ALLNAME_RESET;
        }
        else if (e->m_CurAct == 3) {
            lines[nl++] = STR_ENTER2;
        }
        else {
            lines[nl++] = ccKanjiStrSeparate(StrMsg(e->m_NameAct), 0);
            lines[nl++] = ccKanjiStrSeparate(StrMsg(e->m_NameAct), 1);
        }
    }
    PC_UiNameEntryShown(
        stage,
        stage == 1 && e->m_Tlans_Act != 1,
        e->m_NameAct == 2 ? 2 : 1,
        e->m_dialog ? 1 : 2,
        18,
        14,
        lines,
        nl,
        e->m_SurName,
        (int)strcspn(e->m_SurName, "_"),
        e->m_GameName,
        (int)strcspn(e->m_GameName, "_")
    ); // (NameCount counts against the name being typed)
}
