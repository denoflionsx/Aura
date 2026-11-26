#ifndef AREA05_H
#define AREA05_H

#include "libvu0.h"
#include "source/eventarea.h"

class CLOUD;
class LENSFLARE;

class EVENTAREA05 : public EVENTAREA {
public:
    /* 0x1C4 */ int dirc;
    /* 0x1D0 */ sceVu0FVECTOR pos;
    /* 0x1E0 */ int anmFlag;
    /* 0x1E4 */ int cloudFlag;
    /* 0x1E8 */ int blk;
    /* 0x1EC */ LENSFLARE* lensflare;
    /* 0x1F0 */ CLOUD* cloud[25];
    /* 0x254 */ ccStream* effccs;

    EVENTAREA05();
    ~EVENTAREA05();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
}; /* size 0x260 */
#ifndef PC_PORT
typedef char check_size_EVENTAREA05[sizeof(EVENTAREA05) == 0x260 ? 1 : -1];
#endif

#endif
