#ifndef GAMEOVER_H
#define GAMEOVER_H

#include "source/menuwin.h"

class ccLayer;
class ccScFade;
class ccTscb;
class ccView;

class FrameRECT {
public:
    /* 0x00 */ float scx;
    /* 0x04 */ float scy;
    /* 0x08 */ float ax;
    /* 0x0C */ float ay;
    /* 0x10 */ float cx;
    /* 0x14 */ float cy;
    /* 0x18 */ float x;
    /* 0x1C */ float y;
    /* 0x20 */ float w;
    /* 0x24 */ float h;
}; /* size 0x28 */
#ifndef PC_PORT
typedef char check_size_FrameRECT[sizeof(FrameRECT) == 0x28 ? 1 : -1];
#endif

class ccGameOverNoise {
public:
    /* 0x00 */ ccNoiz* noiz;
    /* 0x04 */ int noiztime;
    /* 0x08 */ int noizSW;
    /* 0x0C */ int S_Sw;
    /* 0x10 */ int NoiseAct;
    /* 0x14 */ int NoiseCount;
    /* 0x18 */ int RnSW;
    /* 0x1C */ int BsSW;
    /* 0x20 */ int FlashSW;
    /* 0x24 */ ccLayer* lay;
    /* 0x28 */ ccView* view;
    /* 0x2C */ ccView* mview;
    /* 0x30 */ unsigned char MainSW;
    /* 0x34 */ FrameRECT Mrect;
    /* 0x5C */ FrameRECT Srect;
    /* 0x84 */ int Ax;
    /* 0x88 */ int Ay;
    /* 0x8C */ int Cx;
    /* 0x90 */ int Cy;
    /* 0x94 */ float h;
    /* 0x98 */ float w;
    /* 0x9C */ float as;
    /* 0xA0 */ float as2;
    /* 0xA4 */ ccScFade* SF1;

    ccGameOverNoise();
    ~ccGameOverNoise();
    unsigned char Main();
    void NOISE();
    void TV();
    void Noise();
    void Noise2();
    void Noise3();
    void Noise4();
    void StretchTV_Y();
    void StretchTV_X();
    void StretchTV_Init();
    void InitData();
    void GetLayerState(ccView* view, FrameRECT* rect);
}; /* size 0xa8 */
#ifndef PC_PORT
typedef char check_size_ccGameOverNoise[sizeof(ccGameOverNoise) == 0xa8 ? 1 : -1];
#endif

void ccAddRequestFileListGameOver();
void ccThGameOver(ccTscb* tscb);

#endif
