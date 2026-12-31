#ifndef SOURCE_MAILER_H
#define SOURCE_MAILER_H

#include <vector>
#include "source/rect.h"
#include "system/syslayer.h"
#include "pc_write.h"

class ccAnm;
class ccClump;
class ccStream;
class ccMask;
class ccKanji;
class ccMailData;
class ccReMailData;
class ccSprite;

class MailList_control {
public:
    /* 0x0 */ ccAnm* Mailview;
    /* 0x4 */ const char* MailviewList;
    /* 0x8 */ ccClump* NowPhot;
    /* 0xC */ ccClump* OldPhot;
    /* 0x10 */ const char* PhotName[30];
    /* 0x88 */ ccStream* Tempstream;
    /* 0x8C */ int PrePos;
    /* 0x90 */ int Predel;
    /* 0x94 */ int MinMax;
    /* 0x98 */ int RePos;
    /* 0x9C */ int Redel;
    /* 0xA0 */ int shiftRemit;
    /* 0xA4 */ int UpRemit;
    /* 0xA8 */ float IconScale;
    /* 0xAC */ unsigned char IconSFlg;
    /* 0xAE */ signed short NewMailNum;
    /* 0xB0 */ int ResNo;
    /* 0xB4 */ int checkNo;
    /* 0xB8 */ int lock;
    /* 0xBC */ int ResMode;
    /* 0xC0 */ int PreResMode;
    /* 0xC4 */ int PreResPos;
    /* 0xC8 */ unsigned char ChangePhotFlg;
    /* 0xC9 */ unsigned char ResW_RDEL_Flg;
    /* 0xCA */ unsigned char ResW_DEL_Flg;
    /* 0xCC */ signed short RepeatCount;
    /* 0xD0 */ ccMask* mask;
    /* 0xD4 */ std::vector<ccMailData*> NEWmaillist;
    /* 0xE0 */ std::vector<ccMailData*> maillist;
    /* 0xEC */ ccLayer* kanjiLayer;
    /* 0xF0 */ ccLayer* resLayer;
    /* 0xF4 */ ccLayer* reskLayer;
    /* 0xF8 */ int counter;
    /* 0xFC */ int mailnumber;
    /* 0x100 */ int Numremit;
    /* 0x104 */ ccKanji* kMail;
    /* 0x108 */ ccKanji* kanji;
    /* 0x10C */ ccKanji* reskanji;
    /* 0x110 */ ccKanji* ResSen;
    /* 0x114 */ ccMask* resmask;
    /* 0x118 */ const char** sentence;
    /* 0x11C */ const char** ResSentence;
    /* 0x120 */ int ResubMode;
    /* 0x124 */ int preMode;
    /* 0x128 */ int MailMode;
    /* 0x12C */ int reflg;
    /* 0x130 */ int alpha;
    /* 0x134 */ int mailNO;
    /* 0x138 */ int pushflg;
    /* 0x13C */ int pushcnt;
    /* 0x140 */ int damyflg;
    /* 0x144 */ ccMailData* mail;
    /* 0x148 */ RECT scrsize;
    /* 0x158 */ RECT laysize;
    /* 0x168 */ RECT ressize;
    /* 0x178 */ RECT reLaysize;
    /* 0x188 */ ccKanji* tmp_ResSen;
    /* 0x18C */ const char** tmp_ResSentence;
    /* 0x190 */ ccKanji* InfoKanji;
    /* 0x194 */ ccKanji* MailnumKanji;
    // The list's tabs: 0 the game's mail, 1 other players'. maillist is the open one's; the other's is
    // kept with its place.
    int m_tab;
    std::vector<ccMailData*> m_otherList;
    int m_otherNO;
    int m_otherMin;
    ccLayer* m_tabLayer;
    ccSprite* m_tabFill;
    ccKanji* m_tabName[2];
    PcWriter m_writer; // writing to a player
    int m_writeFrom;   // the mode it was opened from
    int m_mailState;   // PC_PlayerMailState when the tab was listed

    int MainMailer();
    MailList_control();
    ~MailList_control();
    void SetBack(ccStream* ccsc, ccLayer* layer, ccMask* mask1);
    void DrawBack();
    void TimeAlphaCurDraw(int x, int y, int Modeflg, ccMask* MaskData);
    unsigned char CurRepeat(unsigned int key);
    void SetPhot();
    void SetResPhot();
    void Resetmail();
    int AddMailList();
    void ListPlayerMail();
    bool HasTabs() const;
    int TabNew(int tab) const;
    void SetTab(int tab);
    void DrawTabs();
    void SelectTab();
    void AskToWrite();
    void OpenWriter();
    void WriteReplyRow(ccMailData* mail);
    ccMailData* MailList();
    void SetMailData(ccMailData* mail);
    void SetMailData(ccReMailData* mail);
    unsigned char TempResDataDel();
    void WriteMail(int pos, ccMailData* mail);
    void WriteMail(int pos, ccReMailData* mail);
    void WriteTitle(int breakRemit);
    void PreviewMail(ccMailData* mail);
    void ReplyMail(ccMailData* mail);
    void ReplyMailDel(ccMailData* mail);
    void SubReplyMail(ccMailData* Mail);
    int ResWindow_Control(ccMailData* mail);
    void PreviewRes(ccReMailData* mail, int flg);
    void SetA(ccKanji* kanji, int alpha);
    void ResWindow(RECT* SetSize, int Sety);
    void SetLength(int breakRemit);
    void SetLength(int pos, int breakRemit, ccMailData* mail);
    void SetLength(int pos, int breakRemit, ccReMailData* mail);
    void MoveLine();
    void MoveLine(int& pos, int line);
    int ReplyList(ccMailData* mail, int ResNo);
    void CheckList(int CheckNo);
    int InfoWindow();
    void InfoWindowEnd();
    int FlgCheck(ccMailData* flgmail);

    ccKanji* ResKanji()
    {
        return reskanji;
    }

    void SetViewFrame(ccLayer* l, float x, float y, float w, float h, float ay)
    {
        l->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, ay);
    }

    void SetViewFrameAx(ccLayer* l, float x, float y, float w, float h, float ax, float ay)
    {
        l->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, ax, ay);
    }
}; /* size 0x198 */

#endif
