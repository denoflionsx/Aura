#ifndef SOURCE_NAMEENTRY_H
#define SOURCE_NAMEENTRY_H

#include "source/NameCodeTbl.h"
#include "source/cur_xy.h"

class ccLayer;
class ccKanji;
class ExtCutInData;
class ccMenuWindow;
class ccFacePanel;

// The typedef name is ours
typedef char NameBuf[20];

class NameEntry_Control {
public:
    /* 0x000 */ short m_NowMode;
    /* 0x002 */ short m_TmpNowMode;
    /* 0x004 */ int m_NO;
    /* 0x008 */ NameBlock* m_Blockbuf;
    /* 0x00C */ NameBlockL* m_Blockbuf_L;
    /* 0x010 */ NameBuf m_MyName;
    /* 0x024 */ NameBuf m_SurName;
    /* 0x038 */ NameBuf m_GameName;
    /* 0x04C */ NameBuf m_TempName;
    /* 0x060 */ NameBuf m_TrueName;
    /* 0x074 */ NameBuf m_TrueSurName;
    /* 0x088 */ NameBuf m_TrueGameName;
    /* 0x09C */ NameBlockL m_EntryName;
    /* 0x0C2 */ NameBlockL m_EntrySurName;
    /* 0x0E8 */ NameBlockL m_EntryGameName;
    /* 0x10E */ short m_NameNum;
    /* 0x110 */ short m_Pushflg;
    /* 0x112 */ short m_Pushcnt;
    /* 0x114 */ short m_RepeatCount;
    /* 0x118 */ ccLayer* m_KanjiLayer;
    /* 0x11C */ ccKanji* m_menu;
    /* 0x120 */ ccKanji* m_List;
    /* 0x124 */ ccKanji* m_EnterEnd;
    /* 0x128 */ ccKanji* m_KanjiList;
    /* 0x12C */ ccKanji* m_kanjiName;
    /* 0x130 */ ccKanji* m_Info;
    /* 0x134 */ ccKanji* m_NameInfo;
    /* 0x138 */ ccKanji* m_RealName;
    /* 0x13C */ ccKanji* m_NamePrev;
    /* 0x140 */ ccKanji* m_KanjiInfo;
    /* 0x144 */ ccKanji* m_DamyList;
    /* 0x148 */ short m_SW;
    /* 0x14C */ CUR_XY m_CurPos;
    /* 0x154 */ CUR_XY m_Max;
    /* 0x15C */ CUR_XY m_Min;
    /* 0x164 */ CUR_XY m_tempCur;
    /* 0x16C */ CUR_XY m_DispCurPos;
    /* 0x174 */ CUR_XY m_DispMax;
    /* 0x17C */ CUR_XY m_ListPos;
    /* 0x184 */ CUR_XY m_EnterEndPos;
    /* 0x18C */ CUR_XY m_NamePos;
    /* 0x194 */ CUR_XY m_ModePos;
    /* 0x19C */ CUR_XY m_InfoPos;
    /* 0x1A4 */ CUR_XY m_MsgInfoPos;
    /* 0x1AC */ CUR_XY m_AffPos;
    /* 0x1B4 */ CUR_XY m_F_AffPos;
    /* 0x1BC */ CUR_XY m_NameInfoPos;
    /* 0x1C4 */ CUR_XY m_NamePrevPos;
    /* 0x1CC */ CUR_XY m_KanjiInfoPos;
    /* 0x1D4 */ CUR_XY m_FacePos;
    /* 0x1DC */ int m_hi;
    /* 0x1E0 */ short ReserveACT;
    /* 0x1E2 */ char m_cbuf[3];
    /* 0x1E8 */ int m_XY;
    /* 0x1EC */ unsigned char Cur_SW;
    /* 0x1F0 */ int m_TmpX;
    /* 0x1F4 */ short m_dialog;
    /* 0x1F8 */ int m_Transparency;
    /* 0x1FC */ int m_SubTrans;
    /* 0x200 */ int m_winTrans;
    /* 0x204 */ int m_KanjiFlg;
    /* 0x208 */ int m_ChangeFLg;
    /* 0x20C */ int m_InfoCount;
    /* 0x210 */ int m_Play_Lock;
    /* 0x214 */ int m_Move_Lock;
    /* 0x218 */ short m_ALL_Lock;
    /* 0x21A */ short m_NameFlg;
    /* 0x21C */ int m_Err;
    /* 0x220 */ int m_winFlg;
    /* 0x224 */ int m_TimeCount;
    /* 0x228 */ int m_switch;
    /* 0x22C */ short m_StrMaxNum;
    /* 0x22E */ unsigned char m_ExKanjiLock;
    /* 0x230 */ short m_MainAct;
    /* 0x232 */ short m_TempMainAct;
    /* 0x234 */ short m_KanjiAct;
    /* 0x236 */ short m_CurAct;
    /* 0x238 */ short m_TmpCurAct;
    /* 0x23A */ short m_NameAct;
    /* 0x23C */ short m_WinAct;
    /* 0x23E */ short m_TmpWinAct;
    /* 0x240 */ short m_Q_Act;
    /* 0x242 */ short m_Tlans_Act;
    /* 0x244 */ int* m_ListNum;
    /* 0x248 */ int* m_KanjiCordNum;
    /* 0x24C */ int m_BreakNum;
    /* 0x250 */ int m_MaxLine;
    /* 0x254 */ int m_RemitLine;
    /* 0x258 */ ExtCutInData* m_dat;
    /* 0x25C */ ccMenuWindow* m_Windows;
    /* 0x260 */ ccMenuWindow* m_WinWaku;
    /* 0x264 */ ccFacePanel* m_Face;

    int Main();
    void MoveCur();
    void NormalMoveCur();
    void MenuMoveCUr();
    void EXMoveCur(int key, int Cur_SW);
    void DiaMoveCur();
    void InfoMoveCur();
    int CheckSpace();
    void SetSaveData();
    void NameSelSet();
    void SelName();
    void AllTlans();
    void DrawWindow();
    void KanjiDraw();
    void DrawCur();
    void JudgmentProcess();
    int CheckName(NameBuf* TmpName, int NameAct);
    void SetBufBlock();
    void CutInBlock(char* cblk, int point);
    NameEntry_Control();
    ~NameEntry_Control();
    void Init();
    void Delete();
    void SetALLPos();
    void SearchPoint();
    void InitCurXY(CUR_XY& xypos);
    void ChangeACT();
    unsigned char CurRepeat(unsigned int key);
    void SetNameOne();
    void PlayNameOne();
    void SetNameTwo();
    void PlayNameTwo();
    void SetNameThree();
    void PlayNameThree();
    void SetStartInfoMsg();
    void PlayStartInfoMsg();
    void SetInfoMsg();
    void PlayInfoMsg();
    void SetKana();
    void PlayKana();
    void SetHira();
    void PlayHira();
    void SetEigo();
    void PlayEigo();
    void SetKanji();
    void PlayKanji();
    void SubSetKanji(int mode);
    void SetKigou();
    void PlayKigou();
    void SetReserveACT();
}; /* size 0x268 */
#ifndef PC_PORT
typedef char check_size_NameEntry_Control[sizeof(NameEntry_Control) == 0x268 ? 1 : -1];
#endif

class ExtCutInData {
public:
    /* 0x0 */ int Wid;
    /* 0x4 */ int NullFlg;
    /* 0x8 */ int ResetFlg;
}; /* size 0xC */

#endif
