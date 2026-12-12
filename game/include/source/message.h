#ifndef MESSAGE_H
#define MESSAGE_H

#include "libvu0.h"

class ccEvMsgData;
class ccKanji;
class ccLayer;
class ccMenuWindow;

class ccMsgData {
public:
    /* 0x00 */ int emode;
    /* 0x04 */ ccMsgData* chain;
    /* 0x08 */ const char* str[4];
}; /* size 0x18 */

class ccMessage {
public:
    /* 0x00 */ ccMenuWindow* window;
    /* 0x04 */ ccKanji* kanji[4];
    /* 0x14 */ signed short sf[4];
    /* 0x1C */ signed short kanjiStatus;
    /* 0x1E */ signed short windowStatus;
    /* 0x20 */ signed short mode;
    /* 0x22 */ signed short type;
    /* 0x24 */ signed short cursol;
    /* 0x26 */ signed short strCnt;
    /* 0x28 */ signed short strLine;
    /* 0x2A */ signed short strClm[4];
    /* 0x32 */ signed short kanjiAlpha;
    /* 0x34 */ signed short windowAlpha;
    /* 0x36 */ signed short select;
    /* 0x38 */ signed short waitCnt;
    /* 0x3A */ signed short waitCloseCnt;
    const char* name;
    /* 0x40 */ ccLayer* layer;
    const ccMsgData* messageData = nullptr;
    const ccEvMsgData* eventData = nullptr;
    /* 0x48 */ ccMsgData msg;
    /* 0x60 */ char msgStr[4][73];
    /* 0x184 */ float dx;
    /* 0x188 */ float dy;
    /* 0x18C */ int ln;
    /* 0x190 */ int grpNum;
    /* 0x194 */ int msgNum;

    ccMessage();
    ~ccMessage();
    void Disp();
    void Close();
    void CloseInstant();
    void SetMsg(const ccMsgData* m, const char* n);
    void Open(const ccMsgData* m, const char* n, int grp, int msgnum);
    void Change(const ccMsgData* m, const char* n, int grp, int msgnum);
    void SetMsg(const ccEvMsgData* m, const char* n);
    void Open(const ccEvMsgData* m, const char* n, int grp, int msgnum);
    void Change(const ccEvMsgData* m, const char* n, int grp, int msgnum);
    int Check();
    void DispMsg(const ccMsgData* m, const char* n);
    void DispMsg(const ccEvMsgData* m, const char* n);
    void SetInfo(const char** mc);
    void OpenInfo(const char* m0, const char* m1, const char* m2, const char* m3, int grp, int msgnum);
    void ChangeInfo(const char* m0, const char* m1, const char* m2, const char* m3, int grp, int msgnum);
    void ChangeEpitaph(const char* m0, const char* m1, const char* m2);
    void DispInfo(const char* m0, const char* m1, const char* m2, const char* m3);

    void SetDispPos(float x, float y)
    {
        dx = x;
        dy = y;
    }

private:
    void Prepare_Dialogue(bool opening, int group, int number);
};

class ccEvMsgData {
public:
    /* 0x00 */ int emode;
    /* 0x04 */ const char* name;
    /* 0x08 */ const char* str;
    const char* GetName()
    {
        return name;
    }
}; /* size 0xc */

class ccChar;
class ccSprite;

class ccChatMsg {
public:
    /* 0x000 */ ccSprite* window;
    /* 0x004 */ ccKanji* chat[4];
    /* 0x014 */ char data[4][71];
    /* 0x130 */ signed short cf[4];
    /* 0x138 */ signed short cn[4];
    /* 0x140 */ ccChar* chatChar[4];
    /* 0x150 */ ccLayer* layer;
    /* 0x160 */ sceVu0IVECTOR scope[4];

    ccChatMsg();
    ~ccChatMsg();
    void Disp(int t);
    void CheckScope();
    int OpenChat(ccChar* c, const char* m);
    void CloseChat();
    void DrawWindow(int h, int v, int n, int col, int a);
}; /* size 0x1a0 */

extern ccMessage* ccMsg;
extern ccChatMsg* ccChat;

inline void SetCursol(ccMessage* m, int c)
{
    m->cursol = c;
}

#endif
