#ifndef FONT_H
#define FONT_H

#include "eetypes.h"
#include "system/sprite.h"

class ccBltData;

class ccFont : public ccSprite {
public:
    void SetType(int t);
    void MakeNum(int t, int clm, ulong num);
    void MakeSignedNum(int clm, slong num);

    void Scale(float sx, float sy)
    {
        this->sx *= sx;
        this->sy *= sy;
        cx *= sx;
        cy *= sy;
    }

    void SetPos(int x, int y)
    {
        dx = x;
        dy = y;
    }

    void SetLocate(float x, float y)
    {
        dx = x * sx;
        dy = y * sy;
    }
}; /* size 0xd0 */
#ifndef PC_PORT
typedef char check_size_ccFont[sizeof(ccFont) == 0xd0 ? 1 : -1];
#endif

class ccKanji : public ccSprite {
public:
    /* 0xD0 */ ccBltData* biT;
    /* 0xD4 */ signed short kt;
    /* 0xD6 */ signed short clm;
    /* 0xD8 */ int texAdrsIndex;
    /* 0xDC */ u_long128* texAdrs[2];

    ccKanji()
    {
        Init(3, 16);
    }

    ccKanji(int l, int m)
    {
        Init(l, m);
    }

    ~ccKanji();
    void Init(int l, int m);
    void Disp(char* str, int c = -1, float sx = 1.0f, float sy = 1.0f);
    void SetClm(int c, int u, int v, int wi);
    void Extract(char* str);
}; /* size 0xe8 */
#ifdef __MWERKS__
typedef char check_size_ccKanji[sizeof(ccKanji) == 0xe8 ? 1 : -1];
#endif

void fontInit();
void fontSend(ccLayer* layer);
ccKanji* ccInitKanji(int m, int t);
int ccKanjiStrlen(char* str);
char* ccKanjiStrSeparate(char* str, int n);
char* dec2sjis(int num, char* sj, int clm, int ctrl);
int ccKanjiStrWidth(char* m, int kt);

extern ccFont* font;
extern ccFont* fontDef;
extern ccFont* fontSys;

void fontSetup();
void fontOnFlip();
void fontOffFlip();
void ccKanjiStrcat(char* s0, char* s1, int m);
int sjis2dec(char* sj);

extern ccLayer* fontLayer;
extern ccSprite* fontTex;

inline void SetKanjiType(ccKanji* k, int t)
{
    k->kt = t;
}

inline void SetKanjiKt(ccKanji* k, short kt)
{
    k->kt = kt;
}

#endif
