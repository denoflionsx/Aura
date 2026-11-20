#ifndef BBS_H
#define BBS_H

#include "system/libccs2.h"
#include "system/font.h"
#include "system/sprite.h"

class ccBltData;
class ccLayer;
class ccMask;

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
#ifndef PC_PORT
typedef char check_size_ccScrollBar[sizeof(ccScrollBar) == 0x20 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccThreadPage[sizeof(ccThreadPage) == 0x180 ? 1 : -1];
#endif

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
#ifdef __MWERKS__
typedef char check_size_ccMsgPage[sizeof(ccMsgPage) == 0x380 ? 1 : -1];
#endif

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
#ifdef __MWERKS__
typedef char check_size_ccWriteMsgPage[sizeof(ccWriteMsgPage) == 0x118 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccScrollMark[sizeof(ccScrollMark) == 0x10 ? 1 : -1];
#endif

class ccThBBSCtrl {
public:
    /* 0x00 */ ccThreadPage m_ThreadPage;
    /* 0x180 */ ccMsgPage m_MsgPage;
    /* 0x500 */ ccWriteMsgPage m_WriteMsgPage;
    /* 0x618 */ int m_iDrawState;
    /* 0x61C */ ccBBSThreadObj* m_ThreadTbl[128];
    /* 0x81C */ ccThToppageCtrl* m_lpToppage;
    /* 0x820 */ ccLayer* m_lpLayer;
    /* 0x824 */ ccMask* m_maskBbs;
    /* 0x828 */ ccScrollMark m_scrollMark;
    /* 0x838 */ int m_thNum;
    /* 0x83C */ int m_initialized;
    /* 0x840 */ int m_exit;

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
    void InitMessagePage();
    void DrawMessagePage();
    void SelectMessage();
    void ShowMessage();
}; /* size 0x850 */
#ifdef __MWERKS__
typedef char check_size_ccThBBSCtrl[sizeof(ccThBBSCtrl) == 0x850 ? 1 : -1];
#endif

class ccBBSMsgObj {
public:
    /* 0x00 */ char m_timeRankName[5][61];
    /* 0x131 */ char m_timeRankTime[5][61];
    /* 0x264 */ ccBBSThreadObj* m_lpParent;
    /* 0x268 */ ccBBSMsgList* m_msgList;
    /* 0x26C */ int m_MaxMsgTbl;
    /* 0x270 */ int m_read;
    /* 0x274 */ char* m_sentenceTbl[128];
    /* 0x474 */ char* m_lpTransName;
    /* 0x478 */ int m_logicalindex;
    /* 0x47C */ int m_selectColorF;

    ccBBSMsgObj();
    ~ccBBSMsgObj();
    void Init(ccBBSThreadObj* parent, int logic, ccBBSMsgList* list, int state);
    void _SetupTimeIdolMessage();
    int GetLineLengthNoColor(int line);
    char* GetLineText(int line);
    void SetSaveState(int state);
    int GetLogicalIndex()
    {
        return m_logicalindex;
    }
}; /* size 0x480 */
#ifndef PC_PORT
typedef char check_size_ccBBSMsgObj[sizeof(ccBBSMsgObj) == 0x480 ? 1 : -1];
#endif

class ccBBSThreadObj {
public:
    /* 0x00 */ int m_logicalindex;
    /* 0x04 */ ccBBSThreadList* m_thList;
    /* 0x08 */ ccBBSMsgObj* m_msgTbl[128];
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
#ifndef PC_PORT
typedef char check_size_ccBBSThreadObj[sizeof(ccBBSThreadObj) == 0x210 ? 1 : -1];
#endif

#endif
