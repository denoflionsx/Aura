#ifndef AREA07_H
#define AREA07_H

#include "libvu0.h"
#include "source/eventarea.h"

class CLOUD;
class LENSFLARE;

class EVENTAREA07 : public EVENTAREA {
public:
    /* 0x1C4 */ int dirc;
    /* 0x1D0 */ sceVu0FVECTOR pos;
    /* 0x1E0 */ int anmFlag;
    /* 0x1E4 */ int blk;
    /* 0x1E8 */ LENSFLARE* lensflare;
    /* 0x1EC */ CLOUD* cloud[25];
    /* 0x250 */ ccStream* effccs;

    EVENTAREA07();
    ~EVENTAREA07();
    void ChangeBlock(int block);
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void Draw();
}; /* size 0x260 */
#ifndef PC_PORT
typedef char check_size_EVENTAREA07[sizeof(EVENTAREA07) == 0x260 ? 1 : -1];
#endif

#endif
