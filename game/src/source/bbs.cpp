#include "string.h"
#include "pc_language.h"
#include "source/bbs.h"
#include "source/bbsmsg.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/sndlib.h"
#include "source/toppage.h"
#include "system/libccs.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include <algorithm>
#include <iterator>
#include "imoq/text.h"
ccBBSThreadList* PC_PlayerThread(int k);    // port/game/net_bbs.cpp: players' threads, after the game's
int PC_BbsFlag(int th, int msg);            // ... a post's mark (players' kept there, the game's in the save)
void PC_SetBbsFlag(int th, int msg, int v);
int PC_BbsNew();                            // ... a player's post is new
extern "C" int imoq_board_online(void);      // port/net/presence.h
extern "C" void imoq_board_ask(const char* thread, int mail);
extern "C" int imoq_board_answer(void);
static const int kPcFirstPlayerThread = 0x40000000; // players' threads are numbered from here (net_bbs.cpp)

#include "pc_board.h"
#include "pc_input.h"
#include "pc_loc.h"

// The thread page's tabs, in the title strip of the board's frame (y 35 to 57), from its right end
static const PC_LocText kPcTabName[2] = { TRGN("bbs.tab_story", "Story"), TRGN("bbs.tab_players", "Players") };
static const PC_LocText kPcTabEmpty = TRGN("bbs.tab_empty", "No posts yet.");
static const int kPcTabRight = 466;
static const int kPcTabTop = 38;
static const int kPcTabBottom = 57;
static PcHitItems<2> pc_tabs;
static const PC_LocText kPcNewThread = TRGN("bbs.new_thread", "New thread");
static const PC_LocText kPcReply = TRGN("bbs.reply", "Reply");

// The board with the mouse: the thread (or message) under the pointer is the cursor, a click opens
// it, the right button is Cancel (DrawBBS); the wheel steps through lists and scrolls a message
// (ccIsKeyRepeat, toppage.cpp).
static PcHitItems<18> pc_thread_rows;
static PcHitItems<8> pc_msg_rows;

static void PC_BoardPick(int row, int click, int* index, int first, int count)
{
    if (row >= 0 && first + row < count && first + row != *index) {
        *index = first + row;
        ccSeOn(6);
    }
    if (row >= 0 && click) {
        PC_PadPress(saveData->assignPADok);
    }
}

static inline void SetScaleI(ccSprite* s, float w, int h)
{
    s->sx = w;
    s->sy = h;
}

static inline void SetPosFI(ccSprite* s, float x, int y)
{
    s->dx = x;
    s->dy = y;
}

static inline int BbsFlagSD(ccSaveData* sd, int th, int msg)
{
    if (th >= kPcFirstPlayerThread) {
        return PC_BbsFlag(th, msg);
    }
    return ccBbsState(sd, th, msg);
}

static inline int BbsFlagLocal(int th, int msg)
{
    if (th >= kPcFirstPlayerThread) {
        return PC_BbsFlag(th, msg);
    }
    return ccBbsState(saveData, th, msg);
}

static inline void SetBbsFlag(int th, int msg, int v)
{
    if (th >= kPcFirstPlayerThread) {
        PC_SetBbsFlag(th, msg, v);
        return;
    }
    ccSetBbsState(saveData, th, msg, v);
}

static inline void BlinkMark(ccScrollMark* m, float y)
{
    ccSprite* mk;

    if (m->m_blinkFlag) {
        mk = m->m_setMask;
        if (mk) {
            mk->SetTexPos(0, 64, 1);
            mk->SetTexelSize(16, 16);
            mk->SetDrawSize(16.0f, 16.0f);
            mk->SetDrawPos(240.0f, y);
            mk->MakePacket(0, 1);
        }
    }

    if (PC_IsFixedTick() && m->m_count++ > m->m_blinkInterval) {
        m->m_blinkFlag ^= 1;
        m->m_count = 0;
    }
}

ccThBBSCtrl::ccThBBSCtrl()
{
    m_tab = m_storyNum = 0;
    m_writeFrom = m_writeFast = 0;
    m_tabFill = 0;
    m_tabLayer = 0;
    m_tabName[0] = m_tabName[1] = 0;
    m_initialized = 0;
}

ccThBBSCtrl::~ccThBBSCtrl()
{
    Release();
}

void ccThBBSCtrl::Init(ccThToppageCtrl* tc)
{
    ccStream* lpStrm;
    int i;
    Release();

    lpStrm = ccStream::GetCCSAdrs("xdttopen0");

    m_lpToppage = tc;

    m_ThreadPage.index = 0;
    m_MsgPage.index = 0;

    m_ThreadPage.m_sb.Init(62, 329, 18);
    m_MsgPage.m_sbHigh.Init(62, 133, 7);
    m_MsgPage.m_sbLow.Init(225, 165, 10);

    m_lpLayer = new ccLayer(127, 0);
    SetFrameOf(m_lpLayer, 0.0f, 0.0f, 512.0f, 448.0f, 256.0f, 224.0f, 1.0f, 0.85714287f);

    m_maskBbs = new ccMask(0x60, 0);
    m_maskBbs->SetDrawLayer(m_lpLayer);
    m_maskBbs->SetTex("xdttopen0", "TEX_xdtbbsp1", 1);

    for (i = 0; i < std::ssize(m_ThreadPage.m_kanjiTbl); i++) {
        m_ThreadPage.m_kanjiTbl[i] = new ccKanji;
        m_ThreadPage.m_kanjiTbl[i]->SetDrawLayer(m_lpLayer);
    }

    m_tabLayer = new ccLayer(126, 0); // (under the names)
    SetFrameOf(m_tabLayer, 0.0f, 0.0f, 512.0f, 448.0f, 256.0f, 224.0f, 1.0f, 0.85714287f);
    m_tabFill = new ccSprite;
    m_tabFill->SetPrim(8, 4); // (one plain colour)
    m_tabFill->SetDrawLayer(m_tabLayer);
    for (i = 0; i < 2; i++) {
        m_tabName[i] = new ccKanji;
        m_tabName[i]->SetDrawLayer(m_lpLayer);
    }

    for (i = 0; i < std::ssize(m_MsgPage.m_kTitleTbl); i++) {
        m_MsgPage.m_kTitleTbl[i] = new ccKanji;
        m_MsgPage.m_kTitleTbl[i]->SetDrawLayer(m_lpLayer);
    }

    for (i = 0; i < std::ssize(m_MsgPage.m_kMsgTbl); i++) {
        m_MsgPage.m_kMsgTbl[i] = new ccKanji;
        m_MsgPage.m_kMsgTbl[i]->SetDrawLayer(m_lpLayer);
        m_MsgPage.m_kMsgTbl[i]->SetPrim(0x20, 0);
    }

    m_MsgPage.m_kThread.layer = m_lpLayer;

    m_MsgPage.m_kNoMsg.layer = m_lpLayer;

    m_ThreadPage.m_Anm.SetAnm(lpStrm, "ANM_xdtbbsa1", 0);
    m_ThreadPage.m_Anm.AnimateForward();
    m_MsgPage.m_Anm.SetAnm(lpStrm, "ANM_xdtbbsa0", 0);
    m_MsgPage.m_Anm.AnimateForward();

    m_iDrawState = 0;

    m_ThreadTbl.clear();
    _CreateReadTable();
    m_tab = m_storyNum ? 0 : 1; // (a new game's board has none of its own yet)
    m_tabIndex[0] = m_tabStart[0] = 0;
    m_tabIndex[1] = m_tabStart[1] = m_storyNum;
    m_ThreadPage.index = m_ThreadPage.startLine = TabFirst();
    m_writeFast = 0;
    imoq_board_ask(0, 0);

    InitWritingMsgPage();

    m_scrollMark.m_setMask = m_maskBbs;
    m_scrollMark.m_blinkInterval = 30;
    m_scrollMark.m_count = 0;

    m_exit = 0;

    m_initialized = 1;
}

void ccThBBSCtrl::Release()
{
    int i;

    if (m_initialized) {
        delete m_maskBbs;
        m_maskBbs = 0;
        delete m_lpLayer;
        m_lpLayer = 0;

        for (auto* th : m_ThreadTbl) {
            delete th;
        }
        m_ThreadTbl.clear();
        m_thNum = 0;
        m_storyNum = 0;

        m_writer.Close();
        imoq_board_ask(0, 0);
        delete m_tabFill;
        m_tabFill = 0;
        delete m_tabLayer;
        m_tabLayer = 0;
        for (i = 0; i < 2; i++) {
            delete m_tabName[i];
            m_tabName[i] = 0;
        }

        for (i = 0; i < std::ssize(m_ThreadPage.m_kanjiTbl); i++) {
            delete m_ThreadPage.m_kanjiTbl[i];
            m_ThreadPage.m_kanjiTbl[i] = 0;
        }

        for (i = 0; i < std::ssize(m_MsgPage.m_kTitleTbl); i++) {
            delete m_MsgPage.m_kTitleTbl[i];
            m_MsgPage.m_kTitleTbl[i] = 0;
        }

        for (i = 0; i < std::ssize(m_MsgPage.m_kMsgTbl); i++) {
            delete m_MsgPage.m_kMsgTbl[i];
            m_MsgPage.m_kMsgTbl[i] = 0;
        }
    }

    m_scrollMark.m_setMask = 0;

    m_initialized = 0;
}

void ccThBBSCtrl::_CreateReadTable()
{
    ccBBSThreadList* thTbl = CheckThreadData();
    const int maxThreads = ccGetBbsThreadCount(SaveOf()->parodyFlag != 0);

    for (auto* th : m_ThreadTbl) {
        delete th;
    }
    m_ThreadTbl.clear();

    for (int i = 0; i < maxThreads; ++i) {
        for (int k = 0; k < thTbl[i].msgNum; ++k) {
            if (BbsFlagLocal(i, k)) {
                ccBBSThreadObj* obj = new ccBBSThreadObj;
                obj->Init(&thTbl[i], i);
                m_ThreadTbl.push_back(obj);
                break;
            }
        }
    }
    m_storyNum = static_cast<int>(m_ThreadTbl.size());
    {
        ccBBSThreadList* pt;

        for (int i = 0; (pt = PC_PlayerThread(i)) != 0; i++) { // after the game's: the players' threads
            ccBBSThreadObj* obj = new ccBBSThreadObj;
            obj->Init(pt, kPcFirstPlayerThread + i); // far past the save's board marks: never stored
            m_ThreadTbl.push_back(obj);
        }
    }
    m_thNum = static_cast<int>(m_ThreadTbl.size());
}

ccBBSThreadList* ccThBBSCtrl::CheckThreadData()
{
    if (SaveOf()->parodyFlag) {
        return bbsThreadTblP;
    }
    return bbsThreadTbl;
}

int ccThBBSCtrl::CheckNewMessage()
{
    ccBBSThreadList* thList = CheckThreadData();
    const int maxThreads = ccGetBbsThreadCount(SaveOf()->parodyFlag != 0);

    for (int i = 0; i < maxThreads; ++i) {
        for (int k = 0; k < thList[i].msgNum; ++k) {
            if (BbsFlagLocal(i, k) == 1) {
                return 1;
            }
        }
    }

    return PC_BbsNew();
}

void ccThBBSCtrl::DrawBBS()
{
    if (dtMenu->CheckMenuType() == -1) {
        PC_BackToCancel(saveData->assignPADcancel);
    }
    if (m_iDrawState < 2 && imoq_board_answer()) {
        const int thread = m_writeFrom && m_iDrawState == 1;
        m_writer.Open(PcWriter::Board, m_lpLayer, m_tabLayer, thread ? m_ThreadTbl[m_ThreadPage.index]->m_thList->title : "");
        m_iDrawState = 4;
    }
    switch (m_iDrawState) {
    case 4:
        DrawComposePage();
        break;
    case 0:
        DrawThreadPage();
        break;
    case 1:
        DrawMessagePage();
        break;
    case 2:
        DrawWritingMsgPage();
        break;
    case 3:
        m_exit = 1;
        return;
    }

    m_maskBbs->SendPacket();
}

static inline ccBBSThreadObj* FindThread(ccThBBSCtrl* c, int index)
{
    int i;

    for (i = 0; i < c->m_thNum; i++) {
        if (index == c->m_ThreadTbl[i]->m_logicalindex) {
            return c->m_ThreadTbl[i];
        }
    }

    return 0;
}

static inline ccBBSMsgObj* FindMsg(ccBBSThreadObj* t, int index)
{
    int i;

    for (i = 0; i < t->m_maxVisibles; i++) {
        if (index == t->m_msgTbl[i]->m_logicalindex) {
            return t->m_msgTbl[i];
        }
    }

    return 0;
}

void ccThBBSCtrl::InitWritingMsgPage()
{
    int thIndex;
    int msgIndex;
    ccBBSThreadObj* pth;
    ccBBSMsgObj* pmsg;
    thIndex = -1;
    msgIndex = -1;

    m_WriteMsgPage.thObj = 0;
    m_WriteMsgPage.msgObj = 0;
    m_WriteMsgPage.thIndex = -1;
    m_WriteMsgPage.msgIndex = -1;
    m_WriteMsgPage.frameCnt = 0;
    m_WriteMsgPage.lineIndex = 3;
    m_WriteMsgPage.strCnt = 0;
    m_WriteMsgPage.noColLength = -1;
    m_WriteMsgPage.bDrawEnd = 0;
    m_WriteMsgPage.startLine = 0;
    m_WriteMsgPage.bWrite = 0;

    saveData->CheckWriteBbs(thIndex, msgIndex);

    if (thIndex == -1) {
        InitThreadPage();
    }
    else {
        pth = FindThread(this, thIndex);

        pmsg = FindMsg(pth, msgIndex);

        m_WriteMsgPage.thObj = pth;
        m_WriteMsgPage.msgObj = pmsg;
        m_WriteMsgPage.thIndex = thIndex;
        m_WriteMsgPage.msgIndex = msgIndex;
        m_WriteMsgPage.noColLength = pmsg->GetLineLengthNoColor(0);
        m_WriteMsgPage.bWrite = 1;

        m_iDrawState = 2;
    }
}

void ccThBBSCtrl::DrawWritingMsgPage()
{
    int x;
    int y;
    int my;
    int line;
    int start;
    int last;
    int nkanji;
    ccBBSMsgObj* pmsg;
    int frameCnt;
    int strCnt;
    int lineIndex;
    int noColLength;
    int bDrawEnd;
    int dateX;
    int dateY;
    int rmax;
    ccKanji* kanjiTmp;
    int maxline;
    const char* sentence;
    my = 216;

    pmsg = m_WriteMsgPage.msgObj;

    m_MsgPage.m_Anm.Draw();
    x = 100;
    y = 100;
    m_WriteMsgPage.kNewMsg.SetDrawPos(x, y);
    m_WriteMsgPage.kNewMsg.Disp("\x90\x56\x8B\x4B\x93\xFC\x97\xCD\x89\xE6\x96\xCA", -1, 1.0f, 1.0f);

    frameCnt = m_WriteMsgPage.frameCnt;
    strCnt = m_WriteMsgPage.strCnt;
    lineIndex = m_WriteMsgPage.lineIndex;
    noColLength = m_WriteMsgPage.noColLength;
    bDrawEnd = m_WriteMsgPage.bDrawEnd;
    start = m_WriteMsgPage.startLine;

    if (lineIndex < start) {
        start = lineIndex;
    }
    if (!bDrawEnd && start + 9 < lineIndex) {
        start++;
    }
    last = lineIndex;
    if (start + 10 < lineIndex) {
        last = start + 10;
    }

    if (!start) {
        dateX = ccKanjiStrlen(pmsg->m_msgList->title) * 8 + 54;
        dateY = 216;

        m_maskBbs->SetTexPos(32, pmsg->m_msgList->dateindex << 4, 1);
        m_maskBbs->SetTexelSize(64, 16);
        m_maskBbs->SetDrawSize(64.0f, 16.0f);
        m_maskBbs->SetDrawPos(dateX, dateY);
        m_maskBbs->MakePacket(0, 1);
    }

    rmax = pmsg->m_msgList->maxLines + 3;
    m_MsgPage.m_sbLow.SetRange(0, rmax);
    m_MsgPage.m_sbLow.SetPos(start);
    m_maskBbs->SetTexPos(16, 16, 1);
    m_maskBbs->SetTexelSize(8, 5);
    SetScaleI(m_maskBbs, 5.0f, m_MsgPage.m_sbLow.m_bLength);
    m_maskBbs->SetDrawPos(472.0f, m_MsgPage.m_sbLow.m_bPos + 225);
    m_maskBbs->MakePacket(0, 1);

    for (nkanji = 0, line = start; line < last; line++, my += 18) {
        if (pmsg->m_sentenceTbl[line]) {
            kanjiTmp = m_MsgPage.m_kMsgTbl[nkanji++];
            kanjiTmp->SetDrawPos(40.0f, my);
            kanjiTmp->Disp(pmsg->m_sentenceTbl[line], -1, 1.0f, 1.0f);
        }
    }

    maxline = pmsg->m_msgList->maxLines + 3;

    if (lineIndex < maxline) {
        sentence = pmsg->m_sentenceTbl[lineIndex];
        if (sentence) {
            kanjiTmp = m_MsgPage.m_kMsgTbl[nkanji];
            kanjiTmp->SetDrawPos(40.0f, my);
            kanjiTmp->Disp(sentence, strCnt * 2);
        }
    }

    frameCnt += PC_IsFixedTick();
    if (frameCnt > (m_writeFast ? 1 : 5)) {
        strCnt++;
        frameCnt = 0;
    }
    if (noColLength >> 1 < strCnt) {
        lineIndex++;
        noColLength = -1;
        if (lineIndex < pmsg->m_msgList->maxLines + 3) {
            noColLength = pmsg->GetLineLengthNoColor(lineIndex - 3);
        }
        strCnt = 0;
    }
    if (pmsg->m_msgList->maxLines + 2 < lineIndex) {
        bDrawEnd = 1;
        lineIndex = pmsg->m_msgList->maxLines + 3;
    }

    if ((ccSys->pad[0].push & (saveData->assignPADok | (m_writeFast ? saveData->assignPADcancel : 0))) && dtMenu->CheckMenuType() == -1) {
        if (bDrawEnd) {
            ExitWritingMsgPage();
        }
        else {
            lineIndex = pmsg->m_msgList->maxLines + 3;
        }
    }

    m_WriteMsgPage.frameCnt = frameCnt;
    m_WriteMsgPage.strCnt = strCnt;
    m_WriteMsgPage.lineIndex = lineIndex;
    m_WriteMsgPage.noColLength = noColLength;
    m_WriteMsgPage.bDrawEnd = bDrawEnd;
    m_WriteMsgPage.startLine = start;
}

void ccThBBSCtrl::ExitWritingMsgPage()
{
    m_writeFast = 0;
    int index;
    ccBBSThreadObj* pth = nullptr;
    ccBBSMsgObj* pmsg;

    SetBbsFlag(m_WriteMsgPage.thIndex, m_WriteMsgPage.msgIndex, 3);

    InitMessagePage();

    for (index = 0; index < m_thNum; index++) {
        pth = m_ThreadTbl[index];
        if (m_WriteMsgPage.thIndex == pth->GetLogicalIndex()) {
            break;
        }
    }
    m_ThreadPage.index = index;
    m_tab = index >= m_storyNum; // (a story post, written on its own tab)

    for (index = 0; index < pth->m_maxVisibles; index++) {
        pmsg = pth->m_msgTbl[index];
        if (m_WriteMsgPage.msgIndex == pmsg->GetLogicalIndex()) {
            break;
        }
    }
    m_MsgPage.index = index;
}

void ccThBBSCtrl::InitThreadPage()
{
    int i;
    if (m_WriteMsgPage.bWrite) {
        InitWritingMsgPage();
        m_WriteMsgPage.bWrite = 0;
    }
    else {
        m_iDrawState = 0;

        for (i = 0; i < m_thNum; i++) {
            m_ThreadTbl[i]->m_read = m_ThreadTbl[i]->BbsCheck();
        }
    }
}

// Whether a tab has a new post.
int ccThBBSCtrl::TabNew(int tab)
{
    for (int i = tab ? m_storyNum : 0; i < (tab ? m_thNum : m_storyNum); i++) {
        if (m_ThreadTbl[i]->BbsCheck() == 1) {
            return 1;
        }
    }
    return 0;
}

void ccThBBSCtrl::SetTab(int tab)
{
    if (tab == m_tab) {
        return;
    }
    ccSeOn(6);
    m_tabIndex[m_tab] = m_ThreadPage.index;
    m_tabStart[m_tab] = m_ThreadPage.startLine;
    m_tab = tab;
    m_ThreadPage.index = m_tabIndex[tab];
    m_ThreadPage.startLine = m_tabStart[tab];
}

// The open tab is cut out of the strip down to the list, the other a darker shade of the strip.
void ccThBBSCtrl::DrawTabs()
{
    int x[2];
    int w[2];
    int isNew[2];
    const char* name[2];
    int right = kPcTabRight;
    for (int i = 1; i >= 0; i--) {
        name[i] = PC_LocGameText(kPcTabName[i]);
        isNew[i] = TabNew(i);
        w[i] = ccKanjiStrWidth(name[i], m_tabName[i]->kt) + 16 + (isNew[i] ? 34 : 0);
        x[i] = right - w[i];
        right = x[i] - 4;
    }
    for (int i = 0; i < 2; i++) {
        int open = i == m_tab;
        m_tabFill->SetColor(static_cast<ulong>(open ? 0x192024 : 0x46627A));
        m_tabFill->SetAlpha(0x80);
        m_tabFill->SetDrawPos(x[i], kPcTabTop);
        m_tabFill->SetDrawSize(w[i], (open ? kPcTabBottom : kPcTabBottom - 4) - kPcTabTop);
        pc_tabs.Begin();
        m_tabFill->MakePacket(0, 1);
        pc_tabs.End(i);
    }
    m_tabFill->SendPacket();
    for (int i = 0; i < 2; i++) {
        int tx = x[i] + 8;
        if (isNew[i]) {
            m_maskBbs->SetTexPos(0, 0, 1);
            m_maskBbs->SetSize(32, 16);
            m_maskBbs->SetDrawPos(tx - 2, kPcTabTop);
            m_maskBbs->MakePacket(0, 1);
            tx += 34;
        }
        m_tabName[i]->SetColor(i == m_tab ? 4 : 7);
        m_tabName[i]->SetDrawPos(tx, kPcTabTop);
        m_tabName[i]->Disp(name[i], -1, 1.0f, 1.0f);
    }
}

// Left and right, L1 and R1, or a click on a tab.
void ccThBBSCtrl::SelectTab()
{
    if (dtMenu->CheckMenuType() != -1) {
        return;
    }
    int tab = -1;
    if (PC_ListPointer(pc_tabs, &tab) == 2) {
        SetTab(tab);
    }
    else if (ccSys->pad[0].push & (0x8000 | 0x2000)) {
        SetTab(m_tab ^ 1);
    }
    else if (ccSys->pad[0].push & 0x0004) {
        SetTab(0);
    }
    else if (ccSys->pad[0].push & 0x0008) {
        SetTab(1);
    }
}

int ccThBBSCtrl::NewThreadRow()
{
    return m_tab && imoq_board_online() ? m_storyNum - 1 : -2;
}

// The overlay has the terms of use accepted first; DrawBBS opens the page when it answers.
void ccThBBSCtrl::AskToWrite(int from)
{
    ccSeOn(4);
    m_writeFrom = from;
    imoq_board_ask(from ? m_ThreadTbl[m_ThreadPage.index]->m_thList->title : "", 0);
}

void ccThBBSCtrl::DrawComposePage()
{
    m_MsgPage.m_Anm.Draw();
    const PcWriter::Result result = m_writer.Update(dtMenu->CheckMenuType() == -1);
    if (result == PcWriter::Writing) {
        m_writer.Draw();
    }
    m_MsgPage.m_sbLow.SetRange(0, std::max(m_writer.Lines(), m_writer.Rows()));
    m_MsgPage.m_sbLow.SetPos(m_writer.First());
    m_maskBbs->SetTexPos(16, 16, 1);
    m_maskBbs->SetTexelSize(8, 5);
    SetScaleI(m_maskBbs, 5.0f, m_MsgPage.m_sbLow.m_bLength);
    m_maskBbs->SetDrawPos(472.0f, m_MsgPage.m_sbLow.m_bPos + 225);
    m_maskBbs->MakePacket(0, 1);
    if (result == PcWriter::Left) {
        m_writer.Close();
        m_iDrawState = m_writeFrom;
    }
    else if (result == PcWriter::Sent) {
        ShowPosted();
    }
}

// The post, typed out as the story's are, then its thread with the post picked.
void ccThBBSCtrl::ShowPosted()
{
    int thread;
    int post;
    _CreateReadTable();
    const bool listed = PC_BoardNewest(m_writer.Thread(), &thread, &post);
    m_writer.Close();
    m_MsgPage.thStart = m_MsgPage.thExtra = m_MsgPage.index = m_MsgPage.iDrawState = m_MsgPage.msgStart = m_MsgPage.msgLast = 0;
    ccBBSThreadObj* pth = listed ? FindThread(this, thread) : 0;
    ccBBSMsgObj* pmsg = pth ? FindMsg(pth, post) : 0;
    if (!pmsg) {
        m_ThreadPage.index = m_ThreadPage.startLine = TabFirst();
        InitThreadPage();
        return;
    }
    m_WriteMsgPage.thObj = pth;
    m_WriteMsgPage.msgObj = pmsg;
    m_WriteMsgPage.thIndex = thread;
    m_WriteMsgPage.msgIndex = post;
    m_WriteMsgPage.frameCnt = 0;
    m_WriteMsgPage.lineIndex = 3;
    m_WriteMsgPage.strCnt = 0;
    m_WriteMsgPage.noColLength = pmsg->GetLineLengthNoColor(0);
    m_WriteMsgPage.bDrawEnd = 0;
    m_WriteMsgPage.startLine = 0;
    m_WriteMsgPage.bWrite = 0;
    m_writeFast = 1;
    m_iDrawState = 2;
}

void ccThBBSCtrl::DrawThreadPage()
{
    int i;
    int startLine;
    int maxLine;
    int y;
    ccKanji* kanjiTmp;
    m_ThreadPage.m_Anm.Draw();

    SelectTab();
    DrawTabs();

    const int newRow = NewThreadRow();
    const int tabFirst = newRow != -2 ? newRow : TabFirst();
    if (m_ThreadPage.index < tabFirst) {
        m_ThreadPage.index = tabFirst; // (the session ended on New thread)
    }
    if (m_ThreadPage.startLine < tabFirst || (m_ThreadPage.startLine == TabFirst() && m_ThreadPage.index < tabFirst + 18)) {
        m_ThreadPage.startLine = tabFirst;
    }
    const int tabEnd = TabEnd();
    if (tabFirst == tabEnd) {
        kanjiTmp = m_ThreadPage.m_kanjiTbl[0];
        kanjiTmp->SetColor(7);
        kanjiTmp->SetDrawPos(100, 65);
        kanjiTmp->Disp(PC_LocGameText(kPcTabEmpty), -1, 1.0f, 1.0f);
        if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(7);
            m_iDrawState = 3;
        }
        return;
    }

    y = 65;

    startLine = m_ThreadPage.startLine;
    if (m_ThreadPage.index < startLine) {
        startLine = m_ThreadPage.index;
    }
    if (m_ThreadPage.index >= startLine + 18) {
        startLine = m_ThreadPage.index - 17;
    }
    m_ThreadPage.startLine = startLine;

    maxLine = startLine + 18;
    if (tabEnd < maxLine) {
        maxLine = tabEnd;
    }

    m_ThreadPage.m_kanjiTbl[m_ThreadPage.index - startLine]->SetColor(4);

    for (i = startLine; i < maxLine; i++, y += 18) {
        if (i != newRow && m_ThreadTbl[i]->BbsCheck() == 1) {
            m_maskBbs->SetTexPos(0, 0, 1);
            m_maskBbs->SetSize(32, 16);
            SetPosFI(m_maskBbs, 50.0f, y);
            m_maskBbs->MakePacket(0, 1);
        }

        kanjiTmp = m_ThreadPage.m_kanjiTbl[i - startLine];
        kanjiTmp->SetDrawPos(100.0f, y);
        pc_thread_rows.Begin();
        kanjiTmp->Disp(i == newRow ? PC_LocGameText(kPcNewThread) : m_ThreadTbl[i]->m_thList->title, -1, 1.0f, 1.0f);
        pc_thread_rows.End(i - startLine);
        kanjiTmp->SetColor(7);
    }

    m_ThreadPage.m_sb.SetRange(0, tabEnd - tabFirst);
    m_ThreadPage.m_sb.SetPos(m_ThreadPage.startLine - tabFirst);
    m_maskBbs->SetTexPos(16, 16, 1);
    m_maskBbs->SetTexelSize(8, 5);
    SetScaleI(m_maskBbs, 5.0f, m_ThreadPage.m_sb.m_bLength);
    SetPosFI(m_maskBbs, 472.0f, m_ThreadPage.m_sb.m_bPos + 62);
    m_maskBbs->MakePacket(0, 1);

    if (tabEnd - maxLine > 0) {
        BlinkMark(&m_scrollMark, 390.0f);
    }

    if (dtMenu->CheckMenuType() == -1) {
        int row = -1;
        int r = PC_ListPointer(pc_thread_rows, &row);
        PC_BoardPick(r ? row : -1, r == 2, &m_ThreadPage.index, m_ThreadPage.startLine, tabEnd);
    }
    if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
        if (m_ThreadPage.index == newRow) {
            AskToWrite(0);
            return;
        }
        ccSeOn(4);
        InitMessagePage();
        return;
    }

    if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
        ccSeOn(7);
        m_iDrawState = 3;
        return;
    }

    if (ccIsKeyRepeat(0x1000, 6)) {
        ccSeOn(6);
        m_ThreadPage.index--;
        if (m_ThreadPage.index < tabFirst) {
            m_ThreadPage.index = tabEnd - 1;
        }
    }
    if (ccIsKeyRepeat(0x4000, 6)) {
        ccSeOn(6);
        m_ThreadPage.index++;
        if (m_ThreadPage.index > tabEnd - 1) {
            m_ThreadPage.index = tabFirst;
        }
    }
}

void ccThBBSCtrl::InitMessagePage()
{
    m_iDrawState = 1;
}

void ccThBBSCtrl::DrawMessagePage()
{
    int i;
    int mx;
    int my;
    int dateX;
    int dateY;
    ccBBSThreadObj* pth;
    ccBBSMsgObj* pmsg;
    int sbPos;
    int startLine;
    int maxLine;
    int extraLines;
    int y;
    ccKanji* kanjiTmp;
    int thLine;
    m_MsgPage.m_Anm.Draw();

    dateY = 81;

    pth = m_ThreadTbl[m_ThreadPage.index];

    const int rows = pth->m_maxVisibles + (imoq_board_online() && PC_BoardTakesReplies(pth->GetLogicalIndex())); // (Reply, the last)
    if (m_MsgPage.index >= rows && rows) {
        m_MsgPage.index = rows - 1;
    }

    if (!pth->m_maxVisibles) {
        m_MsgPage.m_kNoMsg.SetDrawPos(151, 100);
        m_MsgPage.m_kNoMsg
            .Disp("\x83\x81\x83\x62\x83\x5A\x81\x5B\x83\x57\x82\xCD\x88\xEA\x82\xC2\x82\xE0\x82\xA0\x82\xE8\x82\xDC\x82\xB9\x82\xF1\x81\x42", -1, 1.0f, 1.0f);
        if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
            ccSeOn(7);
            m_MsgPage.msgLast = m_MsgPage.msgStart = m_MsgPage.iDrawState = m_MsgPage.index = m_MsgPage.thExtra = m_MsgPage.thStart = 0;
            InitThreadPage();
            return;
        }

        return;
    }

    sbPos = 0;
    if (m_MsgPage.thExtra) {
        sbPos = m_MsgPage.thStart + 1;
    }

    m_MsgPage.m_sbHigh.SetRange(0, rows + 1);
    m_MsgPage.m_sbHigh.SetPos(sbPos);
    m_maskBbs->SetTexPos(16, 16, 1);
    m_maskBbs->SetTexelSize(8, 5);
    SetScaleI(m_maskBbs, 5.0f, m_MsgPage.m_sbHigh.m_bLength);
    SetPosFI(m_maskBbs, 472.0f, m_MsgPage.m_sbHigh.m_bPos + 62);
    m_maskBbs->MakePacket(0, 1);

    extraLines = m_MsgPage.thExtra;

    startLine = m_MsgPage.thStart;
    if (m_MsgPage.index < startLine) {
        startLine = m_MsgPage.index;
    }
    if (m_MsgPage.index >= extraLines + (startLine + 6)) {
        startLine = m_MsgPage.index - 6 - extraLines++;
        if (extraLines > 1) {
            extraLines = 1;
            startLine++;
        }
    }
    m_MsgPage.thStart = startLine;
    m_MsgPage.thExtra = extraLines;

    maxLine = extraLines + (startLine + 6);
    if (rows < maxLine) {
        maxLine = rows;
    }

    if (!extraLines) {
        m_MsgPage.m_kThread.SetDrawPos(80, 65);
        m_MsgPage.m_kThread.Disp(pth->m_thList->title, -1, 1.0f, 1.0f);
    }

    if (extraLines == 0 || extraLines == 1) {
        y = 16 - (extraLines << 4);
        my = y + 65;

        m_maskBbs->SetTexPos(0, 16, 1);
        m_maskBbs->SetSize(16, 16);
        m_maskBbs->SetDrawPos(80.0f, my);
        m_maskBbs->MakePacket(0, 1);

        if (!extraLines && pth->BbsCheck() == 1) {
            m_maskBbs->SetTexPos(0, 0, 1);
            m_maskBbs->SetSize(32, 16);
            m_maskBbs->SetPos(48.0f, 65.0f);
            m_maskBbs->MakePacket(0, 1);
        }
    }

    if (!extraLines) {
        dateY = 97;
    }
    else if (extraLines > 0) {
        dateY = 81;
    }

    kanjiTmp = m_MsgPage.m_kTitleTbl[m_MsgPage.index - startLine];
    kanjiTmp->SetColor(4);

    thLine = 0;
    for (i = startLine; i < maxLine; i++, dateY += 16) {
        pmsg = i < pth->m_maxVisibles ? pth->m_msgTbl[i] : 0;

        kanjiTmp = m_MsgPage.m_kTitleTbl[thLine++];
        kanjiTmp->SetDrawPos(112.0f, dateY);
        pc_msg_rows.Begin();
        kanjiTmp->Disp(pmsg ? pmsg->m_msgList->title : PC_LocGameText(kPcReply), -1, 1.0f, 1.0f);
        pc_msg_rows.End(thLine - 1);
        kanjiTmp->SetColor(7);

        if (pmsg && BbsFlagSD(saveData, pth->GetLogicalIndex(), pmsg->GetLogicalIndex()) == 1) {
            m_maskBbs->SetTexPos(0, 0, 1);
            m_maskBbs->SetSize(32, 16);
            m_maskBbs->SetDrawPos(48.0f, dateY);
            m_maskBbs->MakePacket(0, 1);
        }

        if (i == rows - 1) {
            m_maskBbs->SetTexPos(0, 48, 1);
            m_maskBbs->SetSize(16, 16);
            m_maskBbs->SetDrawPos(80.0f, dateY);
            m_maskBbs->MakePacket(0, 1);
        }
        else {
            m_maskBbs->SetTexPos(0, 32, 1);
            m_maskBbs->SetSize(16, 16);
            m_maskBbs->SetDrawPos(80.0f, dateY);
            m_maskBbs->MakePacket(0, 1);
        }

        m_maskBbs->SetTexPos(16, 32, 1);
        m_maskBbs->SetSize(16, 16);
        m_maskBbs->SetDrawPos(96.0f, dateY);
        m_maskBbs->MakePacket(0, 1);

        if (!pmsg) {
            continue;
        }
        dateX = ccKanjiStrlen(pmsg->m_msgList->title) * 8 + 126;

        m_maskBbs->SetTexPos(32, pmsg->m_msgList->dateindex << 4, 1);
        m_maskBbs->SetTexelSize(64, 16);
        mx = 64.0f;
        m_maskBbs->SetDrawSize(mx, 16.0f);
        m_maskBbs->SetDrawPos(dateX, dateY);
        m_maskBbs->MakePacket(0, 1);
    }

    switch (m_MsgPage.iDrawState) {
    case 0:

        if (rows - maxLine > 0) {
            BlinkMark(&m_scrollMark, 195.0f);
        }
        SelectMessage();
        break;
    case 1:
        ShowMessage();
        break;
    }
}

void ccThBBSCtrl::SelectMessage()
{
    ccBBSThreadObj* pth;
    pth = m_ThreadTbl[m_ThreadPage.index];
    const int rows = pth->m_maxVisibles + (imoq_board_online() && PC_BoardTakesReplies(pth->GetLogicalIndex()));
    if (dtMenu->CheckMenuType() == -1) {
        int row = -1;
        int r = PC_ListPointer(pc_msg_rows, &row);
        PC_BoardPick(r ? row : -1, r == 2, &m_MsgPage.index, m_MsgPage.thStart, rows);
    }
    if (ccIsKeyRepeat(0x1000, 6)) {
        m_MsgPage.index--;
        ccSeOn(6);
    }
    if (ccIsKeyRepeat(0x4000, 6)) {
        m_MsgPage.index++;
        ccSeOn(6);
    }

    if (m_MsgPage.index < 0) {
        m_MsgPage.thExtra--;
        m_MsgPage.index = 0;
        if (m_MsgPage.thExtra == -1) {
            m_MsgPage.index = rows - 1;
            if (m_MsgPage.thStart) {
                m_MsgPage.thExtra = 1;
            }
        }
    }
    if (m_MsgPage.index > rows - 1) {
        m_MsgPage.index = 0;
        m_MsgPage.thExtra = 0;
    }

    if (m_MsgPage.thExtra < 0) {
        m_MsgPage.thExtra = 0;
    }
    if (m_MsgPage.thExtra > 1) {
        m_MsgPage.thExtra = 1;
    }

    if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1) {
        if (m_MsgPage.index == pth->m_maxVisibles) {
            AskToWrite(1);
            return;
        }
        m_MsgPage.iDrawState = 1;

        ccSeOn(4);
        return;
    }

    if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
        ccSeOn(7);
        m_MsgPage.thStart = 0;
        m_MsgPage.thExtra = 0;
        m_MsgPage.index = 0;
        m_MsgPage.iDrawState = 0;
        m_MsgPage.msgStart = 0;
        m_MsgPage.msgLast = 0;
        InitThreadPage();
        return;
    }
}

void ccThBBSCtrl::ShowMessage()
{
    ccBBSThreadObj* pth;
    ccBBSMsgObj* pmsg;
    int i;
    int tx;
    int ty;
    int rmin;
    int rmax;
    int startLine;
    int lastLine;
    int msgLine;
    int my;
    ccKanji* kanjiTmp;
    pth = m_ThreadTbl[m_ThreadPage.index];

    pmsg = pth->m_msgTbl[m_MsgPage.index];

    int n1 = pmsg->m_msgList->maxLines;
    if (m_MsgPage.msgStart > n1 - 7) {
        m_MsgPage.msgStart = n1 - 7;
    }
    if (m_MsgPage.msgStart < 0) {
        m_MsgPage.msgStart = 0;
    }
    m_MsgPage.msgLast = m_MsgPage.msgStart + 10;
    int n2 = pmsg->m_msgList->maxLines;
    if (m_MsgPage.msgLast > n2 + 3) {
        m_MsgPage.msgLast = n2 + 3;
    }

    rmin = 0;
    rmax = pmsg->m_msgList->maxLines + 3;
    m_MsgPage.m_sbLow.SetRange(rmin, rmax);
    m_MsgPage.m_sbLow.SetPos(m_MsgPage.msgStart);
    tx = 16;
    ty = 16;
    m_maskBbs->SetTexPos(tx, ty, 1);
    m_maskBbs->SetTexelSize(8, 5);
    SetScaleI(m_maskBbs, 5.0f, m_MsgPage.m_sbLow.m_bLength);
    m_maskBbs->SetDrawPos(472.0f, m_MsgPage.m_sbLow.m_bPos + 225);
    m_maskBbs->MakePacket(0, 1);

    if (pmsg->m_msgList->maxLines + 3 - m_MsgPage.msgLast > 0) {
        BlinkMark(&m_scrollMark, 395.0f);
    }

    if (!m_MsgPage.msgStart) {
        m_maskBbs->SetTexPos(32, pmsg->m_msgList->dateindex << 4, 1);
        m_maskBbs->SetTexelSize(64, 16);
        m_maskBbs->SetDrawSize(64.0f, 16.0f);

        m_maskBbs->SetDrawPos(ccKanjiStrlen(pmsg->m_msgList->title) * 8 + 54, 216.0f);

        m_maskBbs->MakePacket(0, 1);
    }

    my = 216;

    startLine = m_MsgPage.msgStart;
    lastLine = m_MsgPage.msgLast;
    msgLine = 0;

    for (i = startLine; i < lastLine; i++) {
        if (pmsg->m_sentenceTbl[i]) {
            kanjiTmp = m_MsgPage.m_kMsgTbl[msgLine];

            kanjiTmp->SetDrawPos(48.0f, my);

            kanjiTmp->Disp(pmsg->m_sentenceTbl[i], -1, 1.0f, 1.0f);

            msgLine++;
        }
        my += 18;
    }

    if (ccIsKeyRepeat(0x1000, 6)) {
        m_MsgPage.msgStart--;
        if (m_MsgPage.msgStart < 0) {
            m_MsgPage.msgStart = 0;
        }
    }
    if (ccIsKeyRepeat(0x4000, 6)) {
        m_MsgPage.msgStart++;
    }

    if ((ccSys->pad[0].push & saveData->assignPADcancel) && dtMenu->CheckMenuType() == -1) {
        ccSeOn(7);
        m_MsgPage.msgStart = 0;
        m_MsgPage.msgLast = 0;
        m_MsgPage.iDrawState = 0;
        pmsg->SetSaveState(3);
    }
}

ccBBSThreadObj::ccBBSThreadObj()
    : m_maxVisibles(0)
{
}

ccBBSThreadObj::~ccBBSThreadObj()
{
    int i;
    ccBBSMsgObj* p;

    for (i = 0; i < m_maxVisibles; i++) {
        p = m_msgTbl[i];

        if (p->m_read == 3) {
            SetBbsFlag(m_logicalindex, p->m_logicalindex, 3);
        }
        delete p;
    }
    m_msgTbl.clear();
}

void ccBBSThreadObj::Init(ccBBSThreadList* th, int logic)
{
    m_thList = th;
    m_logicalindex = logic;

    CreateViewTbl();

    m_read = BbsCheck();
}

void ccBBSThreadObj::CreateViewTbl()
{
    int i;
    int state;

    ccBBSMsgObj* p;

    m_maxVisibles = 0;
    m_msgTbl.clear();

    for (i = 0; i < m_thList->msgNum; i++) {
        state = BbsFlagLocal(m_logicalindex, i);
        if (state) {
            if (state == 7) {
                state = 1;
            }
            p = new ccBBSMsgObj;
            p->Init(this, i, &m_thList->msgList[i], state);
            m_msgTbl.push_back(p);
            m_maxVisibles++;
        }
    }
}

int ccBBSThreadObj::BbsCheck()
{
    ccBBSMsgObj** tbl;
    int i;

    tbl = m_msgTbl.data();

    for (i = 0; i < m_maxVisibles; i++) {
        if (BbsFlagSD(saveData, GetLogicalIndex(), tbl[i]->GetLogicalIndex()) == 1) {
            return 1;
        }
    }

    return 3;
}

ccBBSMsgObj::ccBBSMsgObj()
{
    m_read = 0;
    m_lpParent = 0;
    m_lpTransName = 0;
    m_msgList = 0;
    m_MaxMsgTbl = 0;
    m_selectColorF = 7;
}

ccBBSMsgObj::~ccBBSMsgObj()
{
    delete[] m_lpTransName;
}

void ccBBSMsgObj::Init(ccBBSThreadObj* parent, int logic, ccBBSMsgList* list, int state)
{
    int i;
    int buffsize;
    m_lpParent = parent;
    m_logicalindex = logic;
    m_msgList = list;
    m_read = state;

    m_MaxMsgTbl = m_msgList->maxLines + 3;
    if (m_MaxMsgTbl > 10) {
        m_MaxMsgTbl = 10;
    }

    buffsize = strlen(m_msgList->transname) + strlen(PC_Tr("Author: ")) + 1;
    m_lpTransName = new char[buffsize];
    strcpy(m_lpTransName, PC_Tr("Author: "));
    strcat(m_lpTransName, m_msgList->transname);

    for (i = 0; i < std::ssize(m_sentenceTbl); i++) {
        m_sentenceTbl[i] = 0;
    }
    m_sentenceTbl[0] = m_msgList->title;
    m_sentenceTbl[1] = m_lpTransName;
    m_sentenceTbl[2] = 0;

    if (m_lpParent->m_logicalindex == 0x1D && m_logicalindex == 1) {
        _SetupTimeIdolMessage();
    }
    else {
        // Lines past the sentence table are not shown
        for (i = 3; i < std::min(m_msgList->maxLines + 3, int(std::ssize(m_sentenceTbl))); i++) {
            m_sentenceTbl[i] = GetLineText(i - 3);
        }
    }
}

void ccBBSMsgObj::_SetupTimeIdolMessage()
{
    int rank;
    int i;

    for (i = 3; i < std::min(m_msgList->maxLines + 3, int(std::ssize(m_sentenceTbl))); i++) {
        m_sentenceTbl[i] = GetLineText(i - 3);
    }

    i = 7;
    for (rank = 0; rank < std::ssize(m_timeRankTime); rank++) {
        memset(m_timeRankTime[rank], 0, 61);
        memset(m_timeRankName[rank], 0, 61);

        imoq::CopyText(m_timeRankTime[rank], PC_Tr("Time:   "));
        imoq::CopyText(m_timeRankName[rank], PC_Tr("Player: "));

        imoq::AppendText(m_timeRankTime[rank], (const char*)(upointer)saveData->timeIdolRankStr[rank][1]);
        imoq::AppendText(m_timeRankName[rank], (const char*)(upointer)saveData->timeIdolRankStr[rank][0]);

        m_sentenceTbl[i] = m_timeRankTime[rank];
        m_sentenceTbl[(int)(i + 1)] = m_timeRankName[rank];

        i += 5;
    }
}

int ccBBSMsgObj::GetLineLengthNoColor(int line)
{
    return ccKanjiStrlen(m_sentenceTbl[line + 3]);
}

const char* ccBBSMsgObj::GetLineText(int line)
{
    const char* start;
    const char* tmp;
    int i;

    start = m_msgList->message;
    tmp = start;
    i = 0;
    while (i != line) {
        if (*tmp == 0) {
            i++;
            start = ++tmp;
        }
        else {
            tmp++;
        }
    }
    return start;
}

void ccBBSMsgObj::SetSaveState(int state)
{
    int thNum;
    int msgNum;

    thNum = m_lpParent->GetLogicalIndex();
    msgNum = GetLogicalIndex();

    m_read = state;
    switch (state) {
    case 0:
        SetBbsFlag(thNum, msgNum, 0);
        break;

    case 1:
        SetBbsFlag(thNum, msgNum, 1);
        break;

    case 3:
        SetBbsFlag(thNum, msgNum, 3);
        break;
    }
}

ccScrollBar::ccScrollBar()
{
}

ccScrollBar::~ccScrollBar()
{
}

void ccScrollBar::Init(int sPos, int sLength, int nPage)
{
    m_sPos = sPos;
    m_sLength = sLength;
    m_nPage = nPage;
}

void ccScrollBar::SetRange(int lmin, int lmax)
{
    m_lmin = lmin;
    m_lmax = lmax;

    if ((lmax = lmax - lmin) <= 0 || lmax < m_nPage) {
        m_bLength = m_sLength;
    }
    else {
        m_bLength = m_nPage * m_sLength / lmax;
    }
}

void ccScrollBar::SetPos(int lpos)
{
    m_lPos = lpos;

    // PC: a list exactly one page long has nothing to scroll; the original divided by zero there (no
    // trap on the PS2, but a crash on a PC and in a browser).
    if (m_lmax - m_lmin <= 0 || m_lmax - m_lmin - m_nPage <= 0) {
        m_bPos = 0;
    }

    else {
        m_bPos = m_lPos * (m_sLength - m_bLength) / (m_lmax - m_lmin - m_nPage);
    }
}
