#include <vector>
#include "pc_language.h"
#include "string.h"
#include "stdio.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/mailtbl.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"

#include "source/mailer.h"

#include "source/namemsg.h"
#include "imoq/text.h"
#include <iterator>
#include <algorithm>
#include "pc_input.h"
#include "pc_loc.h"
#include "pc_mail.h"
extern "C" int imoq_online_active(void); // port/net/presence.h
extern "C" int imoq_board_online(void);
extern "C" void imoq_board_ask(const char* thread, int mail);
extern "C" int imoq_board_answer(void);

// The tabs, in the bar over the list, whose cells are empty there
static const PC_LocText kPcTabName[2] = { TRGN("bbs.tab_story", "Story"), TRGN("bbs.tab_players", "Players") };
static const PC_LocText kPcNoMail = TRGN("mail.none", "No mail yet.");
static const PC_LocText kPcReply = TRGN("bbs.reply", "Reply");
static const PC_LocText kPcMailSent = TRGN("mail.sent", "Mail sent.");
static const int kPcTabLeft[2] = { 17, 137 };
static const int kPcTabRight[2] = { 133, 253 };
enum { kPcWriting = 5, kPcSent = 6 }; // MailMode
static PcHitItems<2> pc_mail_tabs;
static PcHitItems<1> pc_mail_reply;

// The mail list with the mouse: the mail under the pointer is the cursor, a click opens it (MoveLine).
static PcHitItems<16> pc_mail_rows;

static inline float GetTransparency(ccCoord* c)
{
    if (c->flag & 1) {
        return c->_GetTransparency();
    }

    return c->worldtp;
}

static inline void SetLayer(ccSprite* s, ccLayer* l)
{
    s->layer = l;
}

int MailList_control::MainMailer()
{
    ccMailData* tempmail;
    int m;
    switch (MailMode) {
    case 0:
        ListPlayerMail();
        if (maillist.empty() && !m_otherList.empty()) {
            SetTab(m_tab ^ 1); // (a new game has none of its own yet)
        }
        if (maillist.size() == 0) {
            if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
                MailMode = 4;
                return 0;
            }
            return 0;
        }

        ccSeOn(5);
        SetPhot();

        kanji = new ccKanji[Numremit * 2];

        MailMode = 1;

        for (m = 0; m < Numremit * 2; m++) {
            SetLayer(&kanji[m], kanjiLayer);
            kanji[m].SetColor(7);
        }
        [[fallthrough]];

    case 1:

        tempmail = MailList();

        if (tempmail) {
            mail = tempmail;
            FlgCheck(mail); // selects the reply mode for this mail
        }
        OpenWriter();

        break;

    case 2:
        PreviewMail(mail);
        OpenWriter();
        break;

    case kPcWriting: {
        const PcWriter::Result result = m_writer.Update(dtMenu->CheckMenuType() == -1);
        if (result == PcWriter::Writing) {
            m_writer.Draw();
        }
        else {
            m_writer.Close();
            MailMode = result == PcWriter::Sent ? kPcSent : m_writeFrom;
            alpha = 0;
        }
        break;
    }

    case kPcSent: { // (the game's own notice, as after a reply)
        if (PC_IsFixedTick()) {
            if (alpha == 0) {
                ccSeOn(15);
            }
            alpha = std::min(alpha + 5, 128);
        }
        SetA(InfoKanji, alpha);
        InfoWindowEnd();
        float x, y;
        if (((ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel)) || PC_PointerClicked(&x, &y)) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(4);
            MailMode = m_writeFrom;
        }
        break;
    }

    case 3:
        ReplyMail(mail);
        break;

    case 4:
        Resetmail();
        return -1;
    }

    return 0;
}

MailList_control::MailList_control()
{
    int n;

    reflg = 0;
    mailnumber = 0;
    mail = 0;
    preMode = 5;
    MailMode = 1;
    mailNO = 0;
    pushflg = 0;
    pushcnt = 0;
    counter = 0;
    kanji = 0;
    Numremit = 14;
    Mailview = 0;
    kMail = 0;
    NowPhot = 0;
    OldPhot = 0;
    kMail = 0;
    sentence = 0;
    ResSentence = 0;
    ResSen = 0;
    shiftRemit = 9;
    UpRemit = 4;
    IconScale = 1.0f;
    IconSFlg = 1;
    NewMailNum = 0;
    reskanji = 0;
    RepeatCount = 30;
    tmp_ResSen = 0;
    tmp_ResSentence = 0;
    m_tab = m_otherNO = m_otherMin = 0;
    m_writeFrom = 1;
    Resetmail();

    laysize.x = 167.0f;
    laysize.y = 70.0f;
    laysize.wid = 318.0f;
    laysize.hi = 250.0f;

    scrsize.x = 5.0f;
    scrsize.y = 0.0f;
    scrsize.wid = 4.0f;
    scrsize.hi = 224.0f;

    resLayer = new ccLayer(128, 0);
    reskLayer = new ccLayer(129, 0);

    ressize.x = 90.0f;
    ressize.y = 230.0f;
    ressize.wid = 224.0f;
    ressize.hi = 72.0f;

    reLaysize.x = 90.0f;
    reLaysize.y = 270.0f;
    reLaysize.wid = 224.0f;
    reLaysize.hi = 80.0f;

    SetViewFrame(resLayer, reLaysize.x, reLaysize.y, reLaysize.wid, reLaysize.hi, 0.85714287f);
    SetViewFrame(reskLayer, reLaysize.x, reLaysize.y, reLaysize.wid, reLaysize.hi, 0.85714287f);

    resmask = new ccMask(300, 0);
    resmask->layer = resLayer;
    resmask->SetTex("xddesk01", "TEX_xddcurs1", 1);

    InfoKanji = new ccKanji[1];

    for (n = 0; n < 1; n++) {
        InfoKanji[n].SetDrawLayer(resLayer);
        InfoKanji[n].SetColor(7);
    }

    MailnumKanji = new ccKanji;

    m_tabLayer = new ccLayer(126, 0); // (under the names)
    m_tabFill = new ccSprite;
    m_tabFill->SetPrim(8, 4); // (one plain colour)
    m_tabFill->SetDrawLayer(m_tabLayer);
    for (n = 0; n < 2; n++) {
        m_tabName[n] = new ccKanji;
    }

    PhotName[0] = "CMP_xddphot01";
    PhotName[1] = "CMP_xddphot02";
    PhotName[2] = "CMP_xddphot03";
    PhotName[3] = "CMP_xddphot04";
    PhotName[4] = "CMP_xddphot05";
    PhotName[5] = "CMP_xddphot06";
    PhotName[6] = "CMP_xddphot07";
    PhotName[7] = "CMP_xddphot08";
    PhotName[8] = "CMP_xddphot09";
    PhotName[9] = "CMP_xddphot10";
    PhotName[10] = "CMP_xddphot11";
    PhotName[11] = "CMP_xddphot12";
    PhotName[12] = "CMP_xddphot13";
    PhotName[13] = "CMP_xddphot14";
    PhotName[14] = "CMP_xddphot15";
    PhotName[15] = "CMP_xddphot16";
    PhotName[16] = "CMP_xddphot17";
    PhotName[17] = "CMP_xddphot18";
    PhotName[18] = "CMP_xddphot19";
    PhotName[19] = "CMP_xddphot20";
    PhotName[20] = "CMP_xddphot21";
    PhotName[21] = "CMP_xddphot22";
    PhotName[22] = "CMP_xddphot23";
    PhotName[23] = "CMP_xddphot24";
    PhotName[24] = "CMP_xddphot25";
    PhotName[25] = "CMP_xddphot26";
    PhotName[26] = "CMP_xddphot27";
    PhotName[27] = "CMP_xddphot28";
    PhotName[28] = "CMP_xddphot29";
    PhotName[29] = "CMP_xddphot30";
}

MailList_control::~MailList_control()
{
    if (kanji) {
        delete[] kanji;
    }
    if (Mailview) {
        delete Mailview;
    }

    if (OldPhot) {
        delete OldPhot;
        OldPhot = 0;
    }
    if (NowPhot) {
        delete NowPhot;
        NowPhot = 0;
    }

    if (reskanji) {
        delete[] reskanji;
    }
    if (sentence) {
        delete[] sentence;
    }
    if (kMail) {
        delete[] kMail;
    }

    if (ResSentence) {
        delete[] ResSentence;
        ResSentence = 0;
    }
    if (ResSen) {
        delete[] ResSen;
        ResSen = 0;
    }

    TempResDataDel();

    delete[] InfoKanji;
    delete MailnumKanji;
    imoq_board_ask(0, 0);
    m_writer.Close();
    delete m_tabFill;
    delete m_tabLayer;
    delete m_tabName[0];
    delete m_tabName[1];
    delete resLayer;
    delete reskLayer;
    delete resmask;
}

void MailList_control::SetBack(ccStream* ccsc, ccLayer* layer, ccMask* mask1)
{
    mask = mask1;
    kanjiLayer = layer;
    SetViewFrameAx(kanjiLayer, laysize.x, laysize.y, laysize.wid, laysize.hi, 1.0f, 0.85714287f);

    SetViewFrameAx(m_tabLayer, laysize.x, laysize.y, laysize.wid, laysize.hi, 1.0f, 0.85714287f);
    m_tabName[0]->SetDrawLayer(kanjiLayer);
    m_tabName[1]->SetDrawLayer(kanjiLayer);

    MailnumKanji->SetDrawLayer(kanjiLayer);
    MailnumKanji->SetColor(7);

    MailviewList = "ANM_xddphot0";

    Mailview = new ccAnm;

    Mailview->SetAnm(ccsc, MailviewList, 0);
    Mailview->AnimateForward();

    Tempstream = ccsc;
}

void MailList_control::DrawBack()
{
    ccObj* tmp;

    tmp = (ccObj*)Mailview->GetSubstAdrsF("OBJ_xddphoto", 0);

    if (NowPhot) {
        NowPhot->SetTransparency(GetTransparency(tmp));

        NowPhot->Draw();
    }
    if (Mailview) {
        Mailview->AnimateForward();
        Mailview->Draw();
    }

    mask->SendPacket();
    resmask->SendPacket();
}

void MailList_control::TimeAlphaCurDraw(int x, int y, int Modeflg, ccMask* MaskData)
{
    int TmpAlpha;
    int tp0;
    int tp1;
    int Sw;
    ccMask* TempMask;

    if (MaskData) {
        TempMask = MaskData;
    }
    else {
        TempMask = mask;
    }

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
        TempMask->SetAlpha((int)(48.0f + TmpAlpha));
        TempMask->SetTexPos(0, 0, 1);
        TempMask->SetSize(13, 10);
    }
    else {
        TempMask->SetAlpha((int)(48.0f + TmpAlpha));
        TempMask->SetTexPos(13, 0, 1);
        TempMask->SetSize(14, 11);
    }
    TempMask->SetPos(x, y);
    TempMask->MakePacket(0, 1);
    TempMask->SendPacket();

    TempMask->SetAlpha(0x80);
}

unsigned char MailList_control::CurRepeat(unsigned int key)
{
    if (dtMenu->CheckMenuType() == -1 && ((key == 0x1000 && PC_WheelStep(-1)) || (key == 0x4000 && PC_WheelStep(1)))) {
        return 1; // (the mouse wheel: a step, pc_input.h)
    }
    if ((ccSys->pad[0].push & key) && dtMenu->CheckMenuType() == -1) {
        pushflg = 1;
        return 1;
    }
    if ((ccSys->pad[0].unpush & key) && dtMenu->CheckMenuType() == -1) {
        RepeatCount = 30;
        pushflg = 0;
        return 0;
    }

    if ((ccSys->pad[0].repeat & key) && dtMenu->CheckMenuType() == -1 && PC_IsFixedTick()) {
        pushcnt++;
        if (pushcnt == RepeatCount) {
            RepeatCount = 9;
            pushcnt = 2;
            return 1;
        }
    }

    return 0;
}

void MailList_control::SetPhot()
{
    sceVu0FVECTOR pos;
    ccMailData* tempmail;
    if (maillist.empty()) {
        return; // (an empty tab keeps the last photo)
    }
    tempmail = maillist.at(mailNO);

    if (OldPhot) {
        delete OldPhot;
        OldPhot = 0;
    }

    if (NowPhot == 0) {
        ccObj* tmp;
        NowPhot = new ccClump(Tempstream, PhotName[tempmail->fromNO]);

        tmp = (ccObj*)Mailview->GetSubstAdrsF("OBJ_xddphoto", 0);
        sceVu0CopyVector(pos, tmp->matrix[3]);
        NowPhot->SetTransMatrix(pos);
    }
    else {
        ccObj* tmp;

        OldPhot = NowPhot;

        NowPhot = new ccClump(Tempstream, PhotName[tempmail->fromNO]);

        tmp = (ccObj*)Mailview->GetSubstAdrsF("OBJ_xddphoto", 0);
        sceVu0CopyVector(pos, tmp->matrix[3]);
        NowPhot->SetTransMatrix(pos);
    }
}

void MailList_control::SetResPhot()
{
    sceVu0FVECTOR pos;

    if (OldPhot) {
        delete OldPhot;
        OldPhot = 0;
    }

    if (NowPhot == 0) {
        ccObj* tmp;
        NowPhot = new ccClump(Tempstream, PhotName[0]);

        tmp = (ccObj*)Mailview->GetSubstAdrsF("OBJ_xddphoto", 0);
        sceVu0CopyVector(pos, tmp->matrix[3]);
        NowPhot->SetTransMatrix(pos);
    }
    else {
        ccObj* tmp;

        OldPhot = NowPhot;

        NowPhot = new ccClump(Tempstream, PhotName[0]);

        tmp = (ccObj*)Mailview->GetSubstAdrsF("OBJ_xddphoto", 0);
        sceVu0CopyVector(pos, tmp->matrix[3]);
        NowPhot->SetTransMatrix(pos);
    }
}

void MailList_control::Resetmail()
{
    MailMode = 0;
    PreResMode = 16;
    ResMode = 8;
    ResubMode = 8;

    reflg = 0;
    mailNO = 0;
    pushflg = 0;
    pushcnt = 0;
    PreResPos = 0;
    lock = 0;
    ResNo = 0;
    checkNo = 0;
    RePos = 0;
    Redel = 0;
    PrePos = 0;
    Predel = 0;
    MinMax = 0;
    alpha = 0;
    m_otherNO = m_otherMin = 0;
    imoq_board_ask(0, 0);
    m_writer.Close();
    delete[] kanji;
    kanji = 0;

    delete Mailview;
    Mailview = 0;

    if (OldPhot) {
        delete OldPhot;
        OldPhot = 0;
    }
    if (NowPhot) {
        delete NowPhot;
        NowPhot = 0;
    }
}

int MailList_control::AddMailList()
{
    int Flg;
    int NewFlg;
    int mn;
    int parodyFlag;
    int no;
    NewFlg = 0;

    parodyFlag = saveData->parodyFlag;

    // The tables' read and reply marks are game-long memory: a character loaded earlier in the
    // session left its mails read, so a new game's (or another save's) new mail had no mark and
    // opening it didn't take it off the count (issue #11). Start from the tables' own marks; the
    // save's statuses below put back what this character has read or answered.
    {
        static std::vector<int> orig[2]; // (read, reply per mail)
        static bool kept;
        ccMailData* tbls[2] = { MailTbl, MailTblp };
        for (int t = 0; t < 2; t++) {
            const int count = ccGetMailCount(t != 0);
            if (!kept) {
                orig[t].resize(count * 2);
            }
            for (int i = 0; i < count && i * 2 < std::ssize(orig[t]); i++) {
                if (!kept) {
                    orig[t][i * 2] = tbls[t][i].reFlg;
                    orig[t][i * 2 + 1] = tbls[t][i].mailFlg;
                }
                tbls[t][i].reFlg = orig[t][i * 2];
                tbls[t][i].mailFlg = orig[t][i * 2 + 1];
            }
        }
        kept = true;
    }

    const int mailCount = ccGetMailCount(parodyFlag != 0);
    for (no = 0;; no++) {
        mn = saveData->GetMailOrder(no);

        if (mn < 0) {
            break;
        }
        if (mn >= mailCount) {
            continue; // no table entry for this mail
        }

        Flg = saveData->CheckMail(mn);

        if (Flg == 0) {
            continue;
        }
        switch (Flg) {
        case 4:
        case 5:
        case 6:

            if (parodyFlag) {
                MailTblp[mn].reFlg = 0;
                MailTblp[mn].mailFlg = 1;
            }
            else {
                MailTbl[mn].reFlg = 0;
                MailTbl[mn].mailFlg = 1;
            }

            break;

        case 2:
            NewMailNum++;
            break;

        case 1:
            NewFlg = 1;

            NewMailNum++;
            break;
        }

        if (parodyFlag) {
            ccMailData* p = &MailTblp[mn];
            std::vector<ccMailData*>::iterator it = maillist.begin();
            maillist.insert(it, p);
            mailnumber = maillist.size();
        }
        else {
            ccMailData* p = &MailTbl[mn];
            std::vector<ccMailData*>::iterator it = maillist.begin();
            maillist.insert(it, p);
            mailnumber = maillist.size();
        }
    }

    ListPlayerMail();
    if (TabNew(1)) {
        NewFlg = 1;
    }
    return NewFlg;
}

// The players' tab, anew: their mail, the newest on top, under the row that writes one.
void MailList_control::ListPlayerMail()
{
    std::vector<ccMailData*>& list = m_tab ? maillist : m_otherList;
    const int at = m_tab && mailNO < mailnumber ? maillist[mailNO]->NO : 0;
    NewMailNum -= TabNew(1);
    list.clear();
    ccMailData* pm;
    for (int k = 0; (pm = PC_PlayerMail(k)) != 0; k++) {
        list.insert(list.begin(), pm);
    }
    if ((pm = PC_NewMailRow()) != 0) {
        list.insert(list.begin(), pm);
    }
    NewMailNum += TabNew(1);
    mailnumber = maillist.size();
    m_mailState = PC_PlayerMailState();
    if (m_tab) {
        ChangePhotFlg = 1;
        for (int i = 0; i < mailnumber; i++) { // (newer mail moves the picked one down)
            if (maillist[i]->NO == at) {
                MinMax += i - mailNO;
                mailNO = i;
                break;
            }
        }
        mailNO = std::max(0, std::min(mailNO, mailnumber - 1));
        MinMax = std::max(0, std::min(MinMax, mailnumber - Numremit));
    }
}

// The new mail on a tab.
int MailList_control::TabNew(int tab) const
{
    int count = 0;
    for (const ccMailData* p : tab == m_tab ? maillist : m_otherList) {
        count += p->mailFlg == 0;
    }
    return count;
}

// Offline there's no players' mail: the mailbox as the game has it.
bool MailList_control::HasTabs() const
{
    return m_tab || imoq_online_active() || !m_otherList.empty();
}

void MailList_control::SetTab(int tab)
{
    if (tab == m_tab) {
        return;
    }
    m_tab = tab;
    maillist.swap(m_otherList);
    std::swap(mailNO, m_otherNO);
    std::swap(MinMax, m_otherMin);
    mailnumber = maillist.size();
    ChangePhotFlg = 1;
}

// The open tab is the list's colour, the other the bar's.
void MailList_control::DrawTabs()
{
    if (!HasTabs()) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        const int open = i == m_tab;
        m_tabFill->SetColor(static_cast<ulong>(open ? 0x192024 : 0x104070));
        m_tabFill->SetAlpha(0x80);
        m_tabFill->SetDrawPos(kPcTabLeft[i], 23);
        m_tabFill->SetDrawSize(kPcTabRight[i] - kPcTabLeft[i], open ? 21 : 17);
        pc_mail_tabs.Begin();
        m_tabFill->MakePacket(0, 1);
        pc_mail_tabs.End(i);
    }
    m_tabFill->SendPacket();
    for (int i = 0; i < 2; i++) {
        int x = kPcTabLeft[i] + 6;
        if (TabNew(i)) {
            mask->SetTexPos(0, 13, 1);
            mask->SetSize(13, 10);
            mask->SetPos(x, 27.0f);
            mask->MakePacket(0, 1);
            x += 17;
        }
        m_tabName[i]->SetColor(i == m_tab ? 4 : 7);
        m_tabName[i]->SetPos(x, 24.0f);
        m_tabName[i]->Disp(PC_LocGameText(kPcTabName[i]));
    }
}

// Left and right, L1 and R1, or a click on a tab.
void MailList_control::SelectTab()
{
    if (!HasTabs() || dtMenu->CheckMenuType() != -1) {
        return;
    }
    int tab = -1;
    const auto push = ccSys->pad[0].push;
    if (PC_ListPointer(pc_mail_tabs, &tab) != 2) {
        tab = push & (0x8000 | 0x2000) ? m_tab ^ 1 : push & 0x0004 ? 0 : push & 0x0008 ? 1 : m_tab;
    }
    if (tab != m_tab) {
        ccSeOn(6);
        SetTab(tab);
        SetPhot();
    }
}

// The overlay has the terms of use accepted first; OpenWriter opens the page when it answers.
void MailList_control::AskToWrite()
{
    ccSeOn(4);
    imoq_board_ask("", 1);
}

void MailList_control::OpenWriter()
{
    if ((MailMode != 1 && MailMode != 2) || !imoq_board_answer()) {
        return;
    }
    m_writeFrom = MailMode;
    const bool reply = MailMode == 2;
    m_writer.Open(PcWriter::Mail, kanjiLayer, m_tabLayer, reply ? mail->from : "", reply ? mail->title : "");
    MailMode = kPcWriting;
}

// Under a player's mail, in the bar that holds the count over the list: OK or a click answers it.
void MailList_control::WriteReplyRow(ccMailData* mail)
{
    if (!PC_IsPlayerMail(mail->NO) || !imoq_board_online()) {
        return;
    }
    MailnumKanji->SetColor(4);
    MailnumKanji->SetPos(20.0f, 3.0f);
    pc_mail_reply.Begin();
    MailnumKanji->Disp(PC_LocGameText(kPcReply));
    pc_mail_reply.End(0);
    MailnumKanji->SetColor(7);
    TimeAlphaCurDraw(4, 7, 1, 0);
    if (dtMenu->CheckMenuType() != -1) {
        return;
    }
    int row = -1;
    if (PC_ListPointer(pc_mail_reply, &row) == 2 || (ccSys->pad[0].push & saveData->assignPADok)) {
        AskToWrite();
    }
}

ccMailData* MailList_control::MailList()
{
    ccMailData* mail;

    if (m_mailState != PC_PlayerMailState()) { // (one came, or the session ended)
        ListPlayerMail();
    }
    SelectTab();
    if (maillist.empty()) { // (nobody has written, and there's no session to write in)
        kanji[0].SetPos(20.0f, 48.0f);
        kanji[0].Disp(PC_LocGameText(kPcNoMail));
        DrawTabs();
        if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            MailMode = 4;
        }
        return 0;
    }
    MoveLine();

    if (ChangePhotFlg) {
        SetPhot();
    }

    SetLength(MinMax);
    DrawTabs();

    WriteTitle(MinMax);

    if (reflg == 1 && (ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
        mail = maillist.at(mailNO);
        if (mail->NO == kPcNewMail) {
            AskToWrite();
            return 0;
        }
        ccSeOn(4);

        pushflg = 0;
        pushcnt = 0;

        return mail;
    }
    if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
        MailMode = 4;
        return 0;
    }
    return 0;
}

void MailList_control::SetMailData(ccMailData* mail)
{
    const char* token;
    int n;
    sentence = new const char*[mail->line];
    kMail = new ccKanji[mail->line + 2];
    token = mail->sentence;

    for (n = 0; n < mail->line; n++) {
        sentence[n] = token;
        token = strchr(token, 0);
        token++;
        kMail[n].SetDrawLayer(kanjiLayer);
        kMail[n].SetColor(7);
    }

    kMail[mail->line].SetDrawLayer(kanjiLayer);

    kMail[mail->line].SetColor(7);

    kMail[mail->line].OffCtrl(0x10);

    (&(kMail + mail->line)[1])->SetDrawLayer(kanjiLayer);

    (kMail + mail->line)[1].SetColor(7);

    (&(kMail + mail->line)[1])->OffCtrl(0x10);
}

void MailList_control::SetMailData(ccReMailData* mail)
{
    const char* token;
    int n;
    ResSentence = new const char*[mail->line];
    ResSen = new ccKanji[mail->line + 2];
    token = mail->sentence;

    for (n = 0; n < mail->line; n++) {
        ResSentence[n] = token;
        token = strchr(token, 0);
        token++;
        ResSen[n].SetDrawLayer(kanjiLayer);
        ResSen[n].SetColor(7);
    }

    ResSen[mail->line].SetDrawLayer(kanjiLayer);

    ResSen[mail->line].SetColor(7);

    ResSen[mail->line].OffCtrl(0x10);

    (&(ResSen + mail->line)[1])->SetDrawLayer(kanjiLayer);

    (ResSen + mail->line)[1].SetColor(7);

    (&(ResSen + mail->line)[1])->OffCtrl(0x10);
}

unsigned char MailList_control::TempResDataDel()
{
    unsigned char flg;
    flg = 0;
    if (tmp_ResSen) {
        delete[] tmp_ResSen;
        tmp_ResSen = 0;
        flg = 1;
    }
    if (tmp_ResSentence) {
        delete[] tmp_ResSentence;
        tmp_ResSentence = 0;
        flg = 1;
    }

    return flg;
}

void MailList_control::WriteMail(int pos, ccMailData* mail)
{
    int remitpos;
    int n;
    remitpos = 0;

    for (n = pos; n < mail->line; n++) {
        kMail[n].SetPos(8.0f, remitpos * 17 + 48);
        kMail[n].Disp(sentence[n]);
        remitpos++;
        if (Numremit == remitpos) {
            break;
        }
    }

    kMail[mail->line].SetPos(140.0f, 24.0f);
    kMail[mail->line].Disp(mail->title);

    (kMail + mail->line)[1].SetPos(22.0f, 24.0f);
    (kMail + mail->line)[1].Disp(mail->from);

    if (mail->mailFlg == 0) {
        mask->SetTexPos(0, 13, 1);
        mask->SetSize(13, 10);
        mask->SetPos(0.0f, 27.0f);
        mask->MakePacket(0, 1);
    }
    else {
        mask->SetTexPos(12, 13, 1);
        mask->SetSize(13, 10);
        mask->SetPos(0.0f, 27.0f);
        mask->MakePacket(0, 1);
    }
}

void MailList_control::WriteTitle(int breakRemit)
{
    int counter = 0;
    int n = 0;
    char colortitle[98] = "";
    char colorfrom[56] = "";
    int csr;
    std::vector<ccMailData*>::iterator theIterator;
    csr = 0;

    imoq::CopyText(colortitle, "#G");
    imoq::CopyText(colorfrom, "#G");

    if (IconSFlg) {
        IconScale += 0.012f * PC_DtScale();
        if (!(IconScale <= 1.3f)) {
            IconScale = 1.3f;
            IconSFlg = 0;
        }
    }
    else {
        IconScale -= 0.012f * PC_DtScale();
        if (IconScale < 1.0f) {
            IconScale = 1.0f;
            IconSFlg = 1;
        }
    }
    if (maillist.size()) {
        for (theIterator = maillist.begin() + breakRemit; theIterator != maillist.end(); theIterator++) {
            mail = *theIterator;
            pc_mail_rows.Begin();
            if (mailNO == counter + breakRemit) {
                imoq::AppendText(colortitle, mail->title);
                kanji[n].SetPos(139.0f, counter * 17 + 48);
                kanji[n].Disp(colortitle);

                imoq::AppendText(colorfrom, mail->from);
                (kanji + n)[1].SetPos(20.0f, counter * 17 + 48);
                (kanji + n)[1].Disp(colorfrom);

                csr = counter;
            }
            else {
                kanji[n].SetPos(139.0f, counter * 17 + 48);
                kanji[n].Disp(mail->title);

                (kanji + n)[1].SetPos(20.0f, counter * 17 + 48);
                (kanji + n)[1].Disp(mail->from);
            }
            pc_mail_rows.End(counter);

            if (mail->NO == kPcNewMail) { // (no envelope)
            }
            else if (mail->mailFlg == 0) {
                mask->SetTexPos(0, 13, 1);
                mask->SetSize(13, 10);

                mask->SetCenter(-6.0f, -17.0f);
                mask->Scale(IconScale);
                mask->SetPos(8.0f, 48.0f + 9.0f * (IconScale - 1.0f) + (counter + 1) * 17);

                mask->MakePacket(0, 1);

                mask->SetCenter(0.0f, 0.0f);
            }
            else {
                mask->SetTexPos(12, 13, 1);
                mask->SetSize(13, 10);
                mask->SetPos(0.0f, counter * 17 + 48);
                mask->MakePacket(0, 1);
            }
            counter++;
            if (counter == Numremit) {
                break;
            }
            n += 2;
        }
    }

    char NUM[10] = "";
    char STR[80] = "";
    if (NewMailNum > 0) {
        dec2sjis(NewMailNum, NUM, 3, 0);
        if (NewMailNum == 1) {
            imoq::FormatText(STR, "%s%s%s", ccKanjiStrSeparate(STR_MAIL, 0), NUM, ccKanjiStrSeparate(STR_MAIL, 1));
        }
        else {
            imoq::FormatText(STR, "%s%s%s", ccKanjiStrSeparate(STR_MAIL, 0), NUM, ccKanjiStrSeparate(STR_MAIL, 3));
        }
        MailnumKanji->SetPos(20.0f, 3.0f);
        MailnumKanji->Disp(STR);
    }
    else {
        MailnumKanji->SetPos(20.0f, 3.0f);
        MailnumKanji->Disp(ccKanjiStrSeparate(STR_MAIL, 2));
    }

    TimeAlphaCurDraw(0, csr * 17 + 53, 0, 0);
}

void MailList_control::PreviewMail(ccMailData* mail)
{
    int breakRemit;

    switch (preMode) {
    case 5:

        SetMailData(mail);

        preMode = 6;
        [[fallthrough]];
    case 6:

        MoveLine(PrePos, mail->line);

        breakRemit = PrePos;

        SetLength(PrePos, breakRemit, mail);

        WriteMail(PrePos, mail);
        WriteReplyRow(mail);

        if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            preMode = 7;
            ccSeOn(7);
        }
        break;
    case 7:

        if (preMode == 7) {
            if (Redel < 3) {
                SetLength(PrePos, 0, mail);
                Redel++;
            }
            else {
                SetLength(PrePos, 0, mail);
                Redel = 0;
                PrePos = 0;
                if (PC_PlayerMailRead(mail->NO)) { // another player's: its own read mark
                }
                else
                {
                    const int state = saveData->GetMailStatus(mail->NO);
                    if (state != 5 && state != 6) {
                        saveData->SetMailStatus(mail->NO, 4);
                    }
                }
                if (mail->mailFlg == 0) {
                    NewMailNum--;
                }
                mail->mailFlg = 1;
                delete[] sentence;
                delete[] kMail;

                sentence = 0;
                kMail = 0;

                preMode = 5;
                MailMode = 1;
                if (PC_IsPlayerMail(mail->NO)) {
                    ListPlayerMail(); // (with what came meanwhile)
                }
            }
        }
        break;
    }
}

void MailList_control::ReplyMail(ccMailData* mail)
{
    switch (preMode) {
    case 5:
        preMode = 6;

        SetMailData(mail);
        alpha = 0;
        if (ResSentence) {
            delete[] ResSentence;
            ResSentence = 0;
        }
        if (ResSen) {
            delete[] ResSen;
            ResSen = 0;
        }
        PreResMode = 16;

        SetViewFrame(resLayer, reLaysize.x, reLaysize.y, reLaysize.wid, reLaysize.hi, 0.85714287f);
        [[fallthrough]];

    case 6:
        SubReplyMail(mail);

        break;
    case 7:

        if (preMode == 7) {
            if (Redel != 1) {
                Redel = 1;
                break;
            }

            if (lock != 1) {
                if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
                    SetPhot();
                    pushflg = 0;
                    pushcnt = 0;
                }
                else {
                    if (PC_IsFixedTick()) {
                        if (alpha == 0) {
                            ccSeOn(15);
                        }
                        alpha += 5;
                        if (alpha >= 128) {
                            alpha = 128;
                        }
                    }
                    SetA(InfoKanji, alpha);
                    InfoWindowEnd();
                    break;
                }
            }

            ReplyMailDel(mail);
        }
    }
}

void MailList_control::ReplyMailDel(ccMailData* mail)
{
    Redel = 0;
    RePos = 0;
    MailMode = 1;

    if (lock != 1) {
        if (mail->mailFlg == 0) {
            NewMailNum--;
        }
        mail->reFlg = 0;
        mail->mailFlg = 1;
    }
    ResubMode = 8;
    lock = 0;
    delete[] sentence;
    delete[] kMail;

    sentence = 0;
    kMail = 0;

    preMode = 5;
}

void MailList_control::SubReplyMail(ccMailData* Mail)
{
    int breakRemit;
    int Resflg;
    Resflg = -1;

    switch (ResubMode) {
    case 8:
        MoveLine(RePos, Mail->line);
        [[fallthrough]];

    case 9:
        damyflg = 1;

        if (ResubMode == 9) {
            Resflg = ResWindow_Control(Mail);
        }
        if (Resflg == 1 || Resflg == 0) {
            ResubMode = 13;
        }

        if (Resflg == 2) {
            ResubMode = 8;
        }

        if (Resflg == 5) {
            preMode = 7;
        }

        breakRemit = RePos;

        SetLength(RePos, breakRemit, Mail);

        WriteMail(RePos, Mail);

        if (ResubMode == 8 && (ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel)) && dtMenu->CheckMenuType() == -1) {
            if (Resflg != 2) {
                ccSeOn(4);
                ResubMode = 9;
            }
        }
        break;

    case 13:
        Resflg = ResWindow_Control(Mail);

        if (damyflg == 1) {
            SetLength(RePos, 0, Mail);
            damyflg = 0;
        }

        if (Resflg == 2) {
            ResubMode = 9;
        }

        else if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
            ResubMode = 14;
        }

        break;

    case 14:
        Resflg = ResWindow_Control(Mail);
        if (Resflg == 1) {
            ResubMode = 13;
        }
        if (Resflg == 3) {
            preMode = 7;
        }

        break;
    }
}

int MailList_control::ResWindow_Control(ccMailData* mail)
{
    int endflg;
    int n;
    endflg = 0;

    switch (ResMode) {
    case 8:

        reskanji = new ccKanji[4];
        for (n = 0; n < 4; n++) {
            reskanji[n].SetDrawLayer(reskLayer);
            reskanji[n].SetColor(7);
        }
        alpha = 0;
        ResMode = 10;
        ResW_RDEL_Flg = 0;
        ResW_DEL_Flg = 0;
        [[fallthrough]];
    case 10:
        if (PC_IsFixedTick()) {
            alpha += 8;
            if (alpha >= 128) {
                alpha = 128;
                if (TempResDataDel() == 0) {
                    ResMode = 9;
                }
            }
        }
        SetA(reskanji, alpha);
        ResWindow(&reLaysize, 0);
        ReplyList(mail, ResNo);
        break;
    case 9:

        if (CurRepeat(0x1000)) {
            ResNo--;
            ccSeOn(6);
        }

        if (CurRepeat(0x4000)) {
            ResNo++;
            ccSeOn(6);
        }

        if (ResNo > 2) {
            ResNo = 0;
        }
        if (ResNo < 0) {
            ResNo = 2;
        }

        if (lock > 0 && (ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
            pushflg = 0;
            pushcnt = 0;
            ccSeOn(4);

            if (ResNo == 0 || ResNo == 1) {
                SetResPhot();

                ResMode = 13;
                return ResNo;
            }

            else if (ResNo == 2) {
                ResMode = 15;
                lock = 1;

                return 4;
            }
        }
        else if (lock > 0 && (ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(7);
            alpha = 0;
            ResMode = 10;
            lock = 1;

            return 2;
        }

        ResWindow(&reLaysize, 0);

        ReplyList(mail, ResNo);
        break;
    case 13:

        if (ResNo == 0) {
            PreviewRes(&mail->oneRes, -1);
        }
        if (ResNo == 1) {
            PreviewRes(&mail->twoRes, -1);
        }

        if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(4);
            ResMode = 11;
            alpha = 0;
        }
        else if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(7);
            ResW_RDEL_Flg = 1;

            alpha = 0;
            ResMode = 10;
            lock = 1;

            SetPhot();

            if (ResW_RDEL_Flg) {
                if (ResNo == 0) {
                    PreviewRes(&mail->oneRes, -1);
                }
                if (ResNo == 1) {
                    PreviewRes(&mail->twoRes, -1);
                }
                ResW_RDEL_Flg = 0;
            }
            return 2;
        }
        break;
    case 11:
        if (PC_IsFixedTick()) {
            alpha += 8;
            if (alpha >= 128) {
                alpha = 128;
                ResMode = 14;
            }
        }
        SetA(reskanji, alpha);
        ResWindow(0, 0);
        CheckList(checkNo);
        if (ResNo == 0) {
            PreviewRes(&mail->oneRes, -1);
        }
        if (ResNo == 1) {
            PreviewRes(&mail->twoRes, -1);
        }
        break;
    case 14:

        if (CurRepeat(0x1000)) {
            checkNo++;
            ccSeOn(6);
        }
        else if (CurRepeat(0x4000)) {
            checkNo--;
            ccSeOn(6);
        }
        if (checkNo > 1) {
            checkNo = 0;
        }
        if (checkNo < 0) {
            checkNo = 1;
        }

        if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(4);

            if (checkNo == 1) {
                if (ResNo == 0) {
                    PreviewRes(&mail->oneRes, checkNo);
                    saveData->SetMailStatus(mail->NO, 5);
                }
                if (ResNo == 1) {
                    PreviewRes(&mail->twoRes, checkNo);
                    saveData->SetMailStatus(mail->NO, 6);
                }

                if (ResNo == 0) {
                    PreviewRes(&mail->oneRes, checkNo);
                }
                if (ResNo == 1) {
                    PreviewRes(&mail->twoRes, checkNo);
                }
                alpha = 0;
                ResMode = 15;
                ResW_DEL_Flg = 1;
            }

            if (checkNo == 0) {
                if (ResNo == 0) {
                    PreviewRes(&mail->oneRes, checkNo);
                }
                if (ResNo == 1) {
                    PreviewRes(&mail->twoRes, checkNo);
                }
                ResMode = 13;
                return 1;
            }
        }

        else if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            if (ResNo == 0) {
                PreviewRes(&mail->oneRes, -1);
            }
            if (ResNo == 1) {
                PreviewRes(&mail->twoRes, -1);
            }
            ccSeOn(7);
            ResMode = 13;
            return 1;
        }
        if (ResMode != 15) {
            if (ResNo == 0) {
                PreviewRes(&mail->oneRes, -1);
            }
            if (ResNo == 1) {
                PreviewRes(&mail->twoRes, -1);
            }
        }

        if (ResMode != 15) {
            ResWindow(0, 0);
            CheckList(checkNo);
        }

        break;
    case 15:
        if (ResMode == 15) {
            TempResDataDel();

            if (lock == 1) {
                endflg = 3;
            }
            ResMode = 8;
            ResNo = 0;
            checkNo = 0;

            if (ResW_DEL_Flg) {
                endflg = 1;
            }
            delete[] reskanji;

            reskanji = 0;

            if (endflg == 0) {
                return 2;
            }

            if (endflg == 1) {
                return 3;
            }

            if (endflg == 3) {
                return 5;
            }
        }
        break;
    }

    if ((ccSys->pad[0].unpush & (saveData->assignPADok | saveData->assignPADcancel)) && dtMenu->CheckMenuType() == -1) {
        lock = 2;
    }
    return -1;
}

inline void MailList_control::WriteMail(int pos, ccReMailData* mail)
{
    int remitpos;
    int n;

    remitpos = 0;
    for (n = pos; n < mail->line; n++) {
        ResSen[n].SetDrawPos(20, remitpos * 17 + 48);
        ResSen[n].Disp(ResSentence[n]);
        remitpos++;
        if (Numremit == remitpos) {
            break;
        }
    }

    ResSen[mail->line].SetDrawPos(139, 22);
    ResSen[mail->line].Disp(mail->title);
    (&(ResSen + mail->line)[1])->SetDrawPos(20, 22);
    (ResSen + mail->line)[1].Disp(mail->from);
}

void MailList_control::PreviewRes(ccReMailData* mail, int flg)
{
    int breakRemit;
    breakRemit = 0;

    switch (PreResMode) {
    case 16:
        if (tmp_ResSen == 0) {
            SetMailData(mail);
            PreResMode = 17;
        }
        else {
            break;
        }
    case 17:
        MoveLine(PreResPos, mail->line);

        if (Numremit < PreResPos + Numremit) {
            breakRemit = PreResPos;
        }
        SetLength(PreResPos, breakRemit, mail);

        if (ResMode == 13) {
            if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
                PreResMode = 18;
            }
            else if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
                PreResPos = 0;
                PreResMode = 19;
            }
        }

        if (PreResMode != 19) {
            WriteMail(PreResPos, mail);
        }
        break;

    case 18:
        if (ResMode == 14) {
            if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
                if (flg == 1) {
                    PreResMode = 19;
                }
                if (flg == 0) {
                    PreResMode = 17;
                }
            }
            else if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
                PreResMode = 17;
            }
        }

        if (flg == -1 || flg == 0) {
            WriteMail(PreResPos, mail);
            SetLength(PreResPos, 0, mail);
        }
        break;
    case 19:
        if (PreResMode == 19) {
            mail->mailFlg = 1;

            tmp_ResSen = ResSen;
            tmp_ResSentence = ResSentence;

            ResSentence = 0;
            ResSen = 0;

            PreResMode = 16;
        }

        break;
    }
}

void MailList_control::SetA(ccKanji* kanji, int alpha)
{
    resmask->SetAlpha(alpha);
    kanji->SetAlpha(alpha);

    if (ResMode == 10 || ResMode == 11) {
        reskanji[0].SetAlpha(alpha);
        reskanji[1].SetAlpha(alpha);
        reskanji[2].SetAlpha(alpha);
        reskanji[3].SetAlpha(alpha);
    }
}

void MailList_control::ResWindow(RECT* SetSize, int Sety)
{
    int X;
    int Y;
    RECT size;
    resmask->SetSize(8, 8);

    if (SetSize == 0) {
        size.hi = ressize.hi;
        size.wid = ressize.wid;
    }
    else {
        size.hi = SetSize->hi;
        size.wid = SetSize->wid;
    }

    for (X = 0; X <= size.wid; X += 8) {
        if (X > 7) {
            resmask->SetTexPos(8, 31, 1);
        }
        else {
            resmask->SetTexPos(0, 31, 1);
        }
        if (!(X < size.wid - 8.0f)) {
            resmask->SetTexPos(16, 31, 1);
        }

        resmask->SetPos(X, Sety);
        resmask->MakePacket(0, 1);
    }

    for (Y = 8; Y < size.hi - 8.0f; Y += 8) {
        for (X = 0; X <= size.wid; X += 8) {
            if (X == 0) {
                resmask->SetTexPos(0, 39, 1);
            }
            else {
                resmask->SetTexPos(8, 39, 1);
            }
            if (!(X < size.wid - 8.0f)) {
                resmask->SetTexPos(16, 39, 1);
            }

            resmask->SetPos(X, Y + Sety);
            resmask->MakePacket(0, 1);
        }
    }

    for (X = 0; X <= size.wid; X += 8) {
        if (X > 7) {
            resmask->SetTexPos(8, 47, 1);
        }
        else {
            resmask->SetTexPos(0, 47, 1);
        }
        if (!(X < size.wid - 8.0f)) {
            resmask->SetTexPos(16, 47, 1);
        }

        resmask->SetPos(X, size.hi - 8.0f + Sety);
        resmask->MakePacket(0, 1);
    }
}

void MailList_control::SetLength(int breakRemit)
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float Len;
    T = static_cast<float>(Numremit << 4) / static_cast<float>(mailnumber << 4);

    h = scrsize.hi * T;
    Temp = h;
    if (h > scrsize.hi) {
        Temp = scrsize.hi;
    }

    mask->SetTexPos(0, 23, 1);
    mask->SetTexelSize(7, 7);
    mask->SetDrawSize(scrsize.wid, Temp);

    x = laysize.wid - scrsize.wid - 3.0f;
    h = scrsize.hi - Temp;
    Len = mailnumber != Numremit ? h / static_cast<float>(mailnumber - Numremit) : 0.0f;
    if (mailNO == mailnumber - 1) {
        y = 52.0f + (scrsize.hi - Temp);
    }
    else {
        y = 52.0f + Len * breakRemit;
    }
    mask->SetPos(x, y);

    mask->MakePacket(0, 1);
}

void MailList_control::SetLength(int pos, int breakRemit, ccMailData* mail)
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float Len;
    T = static_cast<float>(Numremit << 4) / static_cast<float>(mail->line << 4);

    h = scrsize.hi * T;
    Temp = h;
    if (h > scrsize.hi) {
        Temp = scrsize.hi;
    }

    mask->SetTexPos(0, 23, 1);
    mask->SetTexelSize(7, 7);
    mask->SetDrawSize(scrsize.wid, Temp);

    x = laysize.wid - scrsize.wid - 3.0f;
    h = scrsize.hi - Temp;
    Len = h / static_cast<float>(mail->line - Numremit);
    if (pos + Numremit >= mail->line) {
        y = 52.0f + (scrsize.hi - Temp);
    }
    else {
        y = 52.0f + Len * breakRemit;
    }
    mask->SetPos(x, y);

    mask->MakePacket(0, 1);
}

void MailList_control::SetLength(int pos, int breakRemit, ccReMailData* mail)
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float Len;
    T = static_cast<float>(Numremit << 4) / static_cast<float>(mail->line << 4);

    h = scrsize.hi * T;
    Temp = h;
    if (h > scrsize.hi) {
        Temp = scrsize.hi;
    }

    mask->SetTexPos(0, 23, 1);
    mask->SetTexelSize(7, 7);
    mask->SetDrawSize(scrsize.wid, Temp);

    x = laysize.wid - scrsize.wid - 3.0f;

    h = scrsize.hi - Temp;
    Len = h / static_cast<float>(mail->line - Numremit);
    if (pos + Numremit >= mail->line) {
        y = 52.0f + (scrsize.hi - Temp);
    }
    else {
        y = 52.0f + Len * breakRemit;
    }
    mask->SetPos(x, y);

    mask->MakePacket(0, 1);
}

void MailList_control::MoveLine()
{
    int SW;
    int Listremit;
    ChangePhotFlg = 0;

    SW = 0;
    if (dtMenu->CheckMenuType() == -1) {
        int row = -1;
        int r = PC_ListPointer(pc_mail_rows, &row);
        if (r && row + MinMax < mailnumber && row + MinMax != mailNO) {
            mailNO = row + MinMax;
            ChangePhotFlg = 1;
            ccSeOn(6);
        }
        if (r == 2) {
            PC_PadPress(saveData->assignPADok);
        }
    }
    if (reflg == 0 && !(ccSys->pad[0].direct & saveData->assignPADok)) {
        reflg = 1;
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
    }

    if (CurRepeat(0x1000)) {
        SW = 2;
        ccSeOn(6);
        mailNO--;
        ChangePhotFlg = 1;

        if (mailNO < 0) {
            mailNO = mailnumber - 1;
            MinMax = mailNO - Numremit + 1;
            if (MinMax < 0) {
                MinMax = 0;
            }
        }
    }
    else if (CurRepeat(0x4000)) {
        ccSeOn(6);
        mailNO++;
        SW = 1;
        ChangePhotFlg = 1;

        if (mailNO > mailnumber - 1) {
            mailNO = 0;
            MinMax = 0;
        }
    }

    Listremit = mailnumber - (MinMax + Numremit);
    if (shiftRemit < mailNO - MinMax) {
        if (SW == 1 && Listremit > 0) {
            MinMax++;
        }
    }

    if (SW == 2 && MinMax > 0) {
        if (mailNO - UpRemit < MinMax) {
            MinMax--;
        }
    }
}

void MailList_control::MoveLine(int& pos, int line)
{
    if (reflg == 0 && !(ccSys->pad[0].direct & saveData->assignPADok)) {
        reflg = 1;
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
    }

    if (CurRepeat(0x1000)) {
        pos--;

        if (0 > pos) {
            pos = 0;
        }
        else {
            ccSeOn(6);
        }
    }

    else if (CurRepeat(0x4000)) {
        pos++;

        if (pos + Numremit > line) {
            pos--;
        }
        else {
            ccSeOn(6);
        }

        if (0 > pos) {
            pos = 0;
        }
    }
}

int MailList_control::ReplyList(ccMailData* mail, int ResNo)
{
    ccReMailData* one;
    ccReMailData* two;

    one = &mail->oneRes;
    two = &mail->twoRes;

    reskanji[0].SetPos(24.0f, 22.0f);
    reskanji[0].Disp(one->title, -1, 1.0f, 1.0f);

    reskanji[1].SetPos(24.0f, 40.0f);
    ResKanji()[1].Disp(two->title, -1, 1.0f, 1.0f);

    reskanji[2].SetPos(24.0f, 58.0f);
    ResKanji()[2].Disp(STR_NORES, -1, 1.0f, 1.0f);

    reskanji[3].SetPos(10.0f, 5.0f);
    ResKanji()[3].Disp(STR_SEL_REMAIL, -1, 1.0f, 1.0f);

    TimeAlphaCurDraw(8, ResNo * 17 + 26, 1, resmask);
    return 0;
}

void MailList_control::CheckList(int CheckNo)
{
    reskanji[0].SetPos(10.0f, 10.0f);
    reskanji[0].Disp(STR_SEND_MAIL, -1, 1.0f, 1.0f);

    reskanji[1].SetPos(24.0f, 28.0f);
    ResKanji()[1].Disp(STR_YES, -1, 1.0f, 1.0f);

    reskanji[2].SetPos(24.0f, 46.0f);
    ResKanji()[2].Disp(STR_NO, -1, 1.0f, 1.0f);

    TimeAlphaCurDraw(8, 49 - CheckNo * 17, 1, resmask);
}

int MailList_control::InfoWindow()
{
    SetViewFrame(resLayer, 160.0f, 50.0f, ressize.wid, ressize.hi, 0.85714287f);

    InfoKanji->SetPos(PC_Loc(48.0f, 48.0f, 67.0f, 72.0f, 48.0f), 28.0f);

    InfoKanji->Disp(STR_NEWMAIL, -1, 1.0f, 1.0f);
    ResWindow(0, 0);
    resmask->SendPacket();
    if (PC_IsFixedTick()) {
        counter++;
    }
    return counter;
}

void MailList_control::InfoWindowEnd()
{
    SetViewFrame(resLayer, 200.0f, 150.0f, ressize.wid, ressize.hi, 0.85714287f);

    InfoKanji->SetPos(PC_Loc(72.0f, 52.0f, 52.0f, 55.0f, 46.0f), 30.0f);

    if (MailMode == kPcSent && m_writeFrom == 1) { // (a new mail, no reply: centred like the game's)
        const char* text = PC_LocGameText(kPcMailSent);
        const int letters = std::count_if(text, text + strlen(text), [](char c) { return (c & 0xc0) != 0x80; });
        InfoKanji->SetPos(111 - letters * 36 / 10, 30);
        InfoKanji->Disp(text);
    }
    else {
        InfoKanji->Disp(STR_SEND_COMP, -1, 1.0f, 1.0f);
    }
    ResWindow(0, 0);
}

int MailList_control::FlgCheck(ccMailData* flgmail)
{
    switch (flgmail->reFlg) {
    case 0:

        MailMode = 2;
        break;
    case 1:

        MailMode = 3;
        break;
    }

    return flgmail->reFlg;
}
