#ifndef BBS_H
#define BBS_H

#include <vector>
#include "system/libccs2.h"
#include "system/font.h"
#include "system/sprite.h"
#include "pc_board.h"

class ccBltData;
class ccLayer;

class ccBBSMsgList;
class ccBBSMsgObj;
class ccBBSThreadList;
class ccBBSThreadObj;
class ccThToppageCtrl;

class ccScrollBar {
public:
    /* 0x00 */ int m_sPos;
    /* 0x04 */ int m_sLength;
    /* 0x08 */ int m_bPos;
    /* 0x0C */ int m_bLength;
    /* 0x10 */ int m_lPos;
    /* 0x14 */ int m_lmin;
    /* 0x18 */ int m_lmax;
    /* 0x1C */ int m_nPage;

    ccScrollBar();
    ~ccScrollBar();
    void Init(int sPos, int sLength, int nPage);
    void SetRange(int lmin, int lmax);
    void SetPos(int lpos);
}; /* size 0x20 */

class ccThreadPage {
public:
    /* 0x00 */ ccAnm m_Anm;
    /* 0x110 */ ccScrollBar m_sb;
    /* 0x130 */ ccKanji* m_kanjiTbl[18];
    /* 0x178 */ int index;
    /* 0x17C */ int startLine;

    ccThreadPage()
    {
        int i;

        index = 0;
        startLine = 0;
        for (i = 0; i < 18; i++) {
            m_kanjiTbl[i] = 0;
        }
    }
}; /* size 0x180 */

class ccMsgPage {
public:
    /* 0x00 */ ccScrollBar m_sbLow;
    /* 0x20 */ ccScrollBar m_sbHigh;
    /* 0x40 */ ccAnm m_Anm;
    /* 0x150 */ ccKanji m_kNoMsg;
    /* 0x238 */ ccKanji m_kThread;
    /* 0x320 */ ccKanji* m_kTitleTbl[7];
    /* 0x33C */ ccKanji* m_kMsgTbl[10];
    /* 0x364 */ int index;
    /* 0x368 */ int thStart;
    /* 0x36C */ int thExtra;
    /* 0x370 */ int iDrawState;
    /* 0x374 */ int msgStart;
    /* 0x378 */ int msgLast;

    ccMsgPage()
    {
        int i;

        for (i = 0; i < 7; i++) {
            m_kTitleTbl[i] = 0;
        }

        for (i = 0; i < 10; i++) {
            m_kMsgTbl[i] = 0;
        }

        thStart = 0;
        thExtra = 0;
        index = 0;
        iDrawState = 0;
        msgStart = 0;
        msgLast = 0;
    }
}; /* size 0x380 */

class ccWriteMsgPage {
public:
    /* 0x00 */ ccBBSThreadObj* thObj;
    /* 0x04 */ ccBBSMsgObj* msgObj;
    /* 0x08 */ ccKanji kNewMsg;
    /* 0xF0 */ int thIndex;
    /* 0xF4 */ int msgIndex;
    /* 0xF8 */ int frameCnt;
    /* 0xFC */ int lineIndex;
    /* 0x100 */ int strCnt;
    /* 0x104 */ int noColLength;
    /* 0x108 */ int bDrawEnd;
    /* 0x10C */ int startLine;
    /* 0x110 */ int bWrite;

    ccWriteMsgPage()
    {
        thObj = 0;
        msgObj = 0;
        thIndex = -1;
        msgIndex = -1;
        frameCnt = 0;
        lineIndex = 3;
        strCnt = 0;
        noColLength = -1;
        bDrawEnd = 0;
        startLine = 0;
        bWrite = 0;
    }
}; /* size 0x118 */

class ccScrollMark {
public:
    /* 0x00 */ int m_blinkFlag;
    /* 0x04 */ int m_blinkInterval;
    /* 0x08 */ int m_count;
    /* 0x0C */ ccMask* m_setMask;

    ccScrollMark()
    {
        m_blinkFlag = 0;
        m_setMask = 0;
        m_blinkInterval = 0;
        m_count = 0;
    }
}; /* size 0x10 */

class ccThBBSCtrl {
public:
    ccThreadPage m_ThreadPage;
    ccMsgPage m_MsgPage;
    ccWriteMsgPage m_WriteMsgPage;
    int m_iDrawState;
    std::vector<ccBBSThreadObj*> m_ThreadTbl;
    ccThToppageCtrl* m_lpToppage;
    ccLayer* m_lpLayer;
    ccMask* m_maskBbs;
    ccScrollMark m_scrollMark;
    int m_thNum;
    int m_initialized;
    int m_exit;
    // The thread page's tabs: 0 the game's own threads, 1 the players' (the last ones of m_ThreadTbl)
    int m_tab;
    int m_storyNum; // the game's own threads
    int m_tabIndex[2]; // each tab's place while the other is shown
    int m_tabStart[2];
    ccLayer* m_tabLayer;
    ccSprite* m_tabFill;
    ccKanji* m_tabName[2];
    // Writing a post (port/game/board_write.cpp): the page, what it was opened from (0 the threads,
    // 1 a thread), and whether the board's posts are being typed out as the story's
    PcBoardWriter m_writer;
    int m_writeFrom;
    int m_writeFast;

    ccThBBSCtrl();
    ~ccThBBSCtrl();
    void Init(ccThToppageCtrl* tc);
    void Release();
    void _CreateReadTable();
    ccBBSThreadList* CheckThreadData();
    int CheckNewMessage();
    void DrawBBS();
    void InitWritingMsgPage();
    void DrawWritingMsgPage();
    void ExitWritingMsgPage();
    void InitThreadPage();
    void DrawThreadPage();
    int TabFirst() const { return m_tab ? m_storyNum : 0; }
    int TabEnd() const { return m_tab ? m_thNum : m_storyNum; }
    int TabNew(int tab);
    void SetTab(int tab);
    void DrawTabs();
    void SelectTab();
    int NewThreadRow(); // the players' tab's first row, one before its threads; none: -2
    void AskToWrite(int from);
    void DrawComposePage();
    void ShowPosted();
    void InitMessagePage();
    void DrawMessagePage();
    void SelectMessage();
    void ShowMessage();
}; /* size 0x850 */

class ccBBSMsgObj {
public:
    /* 0x00 */ char m_timeRankName[5][61];
    /* 0x131 */ char m_timeRankTime[5][61];
    /* 0x264 */ ccBBSThreadObj* m_lpParent;
    /* 0x268 */ ccBBSMsgList* m_msgList;
    /* 0x26C */ int m_MaxMsgTbl;
    /* 0x270 */ int m_read;
    /* 0x274 */ const char* m_sentenceTbl[128];
    /* 0x474 */ char* m_lpTransName;
    /* 0x478 */ int m_logicalindex;
    /* 0x47C */ int m_selectColorF;

    ccBBSMsgObj();
    ~ccBBSMsgObj();
    void Init(ccBBSThreadObj* parent, int logic, ccBBSMsgList* list, int state);
    void _SetupTimeIdolMessage();
    int GetLineLengthNoColor(int line);
    const char* GetLineText(int line);
    void SetSaveState(int state);
    int GetLogicalIndex()
    {
        return m_logicalindex;
    }
}; /* size 0x480 */

class ccBBSThreadObj {
public:
    /* 0x00 */ int m_logicalindex;
    /* 0x04 */ ccBBSThreadList* m_thList;
    std::vector<ccBBSMsgObj*> m_msgTbl; // visible posts, m_maxVisibles of them
    /* 0x208 */ int m_maxVisibles;
    /* 0x20C */ int m_read;

    ccBBSThreadObj();
    ~ccBBSThreadObj();
    void Init(ccBBSThreadList* th, int logic);
    void CreateViewTbl();
    int BbsCheck();
    int GetLogicalIndex()
    {
        return m_logicalindex;
    }
}; /* size 0x210 */

#endif
