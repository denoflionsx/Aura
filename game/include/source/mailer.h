#ifndef SOURCE_MAILER_H
#define SOURCE_MAILER_H

#include "msl_vector.h"
#include "source/rect.h"
#include "system/syslayer.h"

class ccAnm;
class ccClump;
class ccStream;
class ccMask;
class ccLayer;
class ccKanji;
class ccMailData;
class ccReMailData;

class MailList_control {
public:
    /* 0x0 */ ccAnm* Mailview;
    /* 0x4 */ char* MailviewList;
    /* 0x8 */ ccClump* NowPhot;
    /* 0xC */ ccClump* OldPhot;
    /* 0x10 */ char* PhotName[27];
    /* 0x7C */ ccStream* Tempstream;
    /* 0x80 */ int PrePos;
    /* 0x84 */ int Predel;
    /* 0x88 */ int MinMax;
    /* 0x8C */ int RePos;
    /* 0x90 */ int Redel;
    /* 0x94 */ int shiftRemit;
    /* 0x98 */ int UpRemit;
    /* 0x9C */ float IconScale;
    /* 0xA0 */ unsigned char IconSFlg;
    /* 0xA2 */ signed short NewMailNum;
    /* 0xA4 */ int ResNo;
    /* 0xA8 */ int checkNo;
    /* 0xAC */ int lock;
    /* 0xB0 */ int ResMode;
    /* 0xB4 */ int PreResMode;
    /* 0xB8 */ int PreResPos;
    /* 0xBC */ unsigned char ChangePhotFlg;
    /* 0xBD */ unsigned char ResW_RDEL_Flg;
    /* 0xBE */ unsigned char ResW_DEL_Flg;
    /* 0xC0 */ signed short RepeatCount;
    /* 0xC4 */ ccMask* mask;
    /* 0xC8 */ std::vector<ccMailData*> NEWmaillist;
    /* 0xD4 */ std::vector<ccMailData*> maillist;
    /* 0xE0 */ ccLayer* kanjiLayer;
    /* 0xE4 */ ccLayer* resLayer;
    /* 0xE8 */ ccLayer* reskLayer;
    /* 0xEC */ int counter;
    /* 0xF0 */ int mailnumber;
    /* 0xF4 */ int Numremit;
    /* 0xF8 */ ccKanji* kMail;
    /* 0xFC */ ccKanji* kanji;
    /* 0x100 */ ccKanji* reskanji;
    /* 0x104 */ ccKanji* ResSen;
    /* 0x108 */ ccMask* resmask;
    /* 0x10C */ char** sentence;
    /* 0x110 */ char** ResSentence;
    /* 0x114 */ int ResubMode;
    /* 0x118 */ int preMode;
    /* 0x11C */ int MailMode;
    /* 0x120 */ int reflg;
    /* 0x124 */ int alpha;
    /* 0x128 */ int mailNO;
    /* 0x12C */ int pushflg;
    /* 0x130 */ int pushcnt;
    /* 0x134 */ int damyflg;
    /* 0x138 */ ccMailData* mail;
    /* 0x13C */ RECT scrsize;
    /* 0x14C */ RECT laysize;
    /* 0x15C */ RECT ressize;
    /* 0x16C */ RECT reLaysize;
    /* 0x17C */ ccKanji* tmp_ResSen;
    /* 0x180 */ char** tmp_ResSentence;
    /* 0x184 */ ccKanji* InfoKanji;
    /* 0x188 */ ccKanji* MailnumKanji;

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
}; /* size 0x18C */
#ifndef PC_PORT
typedef char check_size_MailList_control[sizeof(MailList_control) == 0x18C ? 1 : -1];
#endif

#endif
