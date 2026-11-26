#ifndef MENUWIN_H
#define MENUWIN_H

#include "system/sprite.h"
#include "stdlib.h"

class ccBufferReverce;
class ccBufferSampling;
class ccKanji;
class ccLayer;
class ccRasterNoizeMenuSDM;

class ccNoiz {
public:
    /* 0x00 */ int cntRn;
    /* 0x04 */ int cntBs;
    /* 0x08 */ int cntBsRem;
    /* 0x0C */ int cntBr;
    /* 0x10 */ ccLayer* noizLayer;
    /* 0x14 */ ccRasterNoizeMenuSDM* raster;
    /* 0x18 */ ccBufferSampling* bsample;
    /* 0x1C */ ccBufferReverce* breverse;
#ifdef PC_PORT
    // What the last tick drew, repeated until the next.
    unsigned char pcDrawRn;
    unsigned char pcDrawBs;
    unsigned char pcDrawBr;
#endif

    ccNoiz();
    ~ccNoiz();
    void SetNoizRn(int rn);
    void SetNoizBs(int bs);
    void SetNoizBr(int br);
    void SetNoiz(int rn, int bs, int br);
    void Draw();
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_ccNoiz[sizeof(ccNoiz) == 0x20 ? 1 : -1];
#endif

class ccMenuWindow : public ccSprite {
public:
    /* 0x0D0 */ signed short cursolSelNum;
    /* 0x0D2 */ signed short cursolIndex;
    /* 0x0D4 */ signed short cursolAlpha[12];
    /* 0x0EC */ float cursolW[12];
    /* 0x11C */ float cursolX[12];
    /* 0x14C */ float cursolY[12];
    /* 0x17C */ float wingX[6];
    /* 0x194 */ float wingY[6];
    /* 0x1AC */ signed short pageCursolAlpha;
    /* 0x1AE */ signed short pageCursolAlphaCnt;

    ccMenuWindow();
    void InitCursol(int f);
    void DispSelectCursol(float x, float y, int w, int sn, int a, int df);
    void SetType(int t);
    void DispLine(int cn, int len, char* str);
    void DispSquare(int w, int h, char* str);
    void DispSquareName(spointer w, int h);
    void DispSquareTag(int w, int h, int n, int m, int sn);
    void DispSquareW2(int w0, int w1, int h, char* str);
    void DispSquareSB(int w, int h, int n0, int n1, int, char* str);
    void DispScrollBar(int w, int h, int n, int m);
    void DispSlideBar(int w, int now, int m);
    void DispLineH(int h);
    void DispLineV(int v);
    void DispButton(int bn);
    void DispTarget(int sn, int df);
    void DispPageCursol(int f);

    void SetScale(int w, int h)
    {
        sx = w;
        sy = h;
    }
}; /* size 0x1b0 */
#ifndef PC_PORT
typedef char check_size_ccMenuWindow[sizeof(ccMenuWindow) == 0x1b0 ? 1 : -1];
#endif

class ccRasterNoize {
public:
    /* 0x00 */ ccLayer* layer;
    /* 0x04 */ short y;
    /* 0x06 */ short h;
    /* 0x08 */ unsigned int color;
    /* 0x0C */ unsigned short tbp0;
    /* 0x0E */ unsigned short tbw;
    /* 0x10 */ unsigned short tpsm;
    /* 0x12 */ short ampli[32];

    void Init(ccLayer* l_layer);
    void SetYH(int l_y, int l_h);
    void SetY(int l_y);
    void SetTex(unsigned int fx, unsigned int fy);
    void SetNoize(int max);
    void MakePacket();
}; /* size 0x54 */

class ccRasterNoizeMenuSD : public ccRasterNoize {
public:
    /* 0x54 */ unsigned int moveY;
    /* 0x58 */ unsigned int offsY;
    /* 0x5C */ unsigned int posY;

    ccRasterNoizeMenuSD()
    {
    }

    void Setup(int py, int ph)
    {
        offsY = 0;
        posY = py;
        moveY = rand() % 32 - 16;
        SetYH(py, ph);
    }
}; /* size 0x60 */

// Horizontal wave, one offset per line band
class ccRasterNoizeMenuSDM {
public:
    /* 0x000 */ ccRasterNoizeMenuSD noize[8];

    ccRasterNoizeMenuSDM(ccLayer* layer)
    {
        int i;

        for (i = 0; i < 8; i++) {
            ccRasterNoizeMenuSD* n = &noize[i];

            n->Init(layer);
            n->moveY = 0;
            n->offsY = 0;
            n->posY = 0;
        }
    }

    void SetTex(unsigned int fx, unsigned int fy)
    {
        int i;

        for (i = 0; i < 8; i++) {
            noize[i].SetTex(fx, fy);
        }
    }

    void Setup()
    {
        int i;
        int py;
        int ph;

        for (i = 0; i < 8; i++) {
            py = rand() % 50;
            py += i * 48;
            ph = rand() % 11 + 2;
            noize[i].Setup(py, ph);
        }
    }

    void MakePacket()
    {
        int i;

        for (i = 0; i < 8; i++) {
            noize[i].MakePacket();
        }
    }
}; /* size 0x300 */

void ccInitMenuWindow(ccLayer* layer);
void ccDelMenuWindow();

class ccFacePanel {
public:
    /* 0x0 */ ccSprite* face;
    /* 0x4 */ ccMenuWindow* win;
    /* 0x8 */ ccKanji* kanji;

    ccFacePanel(ccLayer* layer);
    ~ccFacePanel();
    void Draw(float x, float y, int a);
}; /* size 0xc */

extern ccSprite* menuWin;

#endif
