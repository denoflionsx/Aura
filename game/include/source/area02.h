#ifndef AREA02_H
#define AREA02_H

#include "libvu0.h"
#include "source/eventarea.h"

class ccEff;

class EVENTAREA02 : public EVENTAREA {
public:
    /* 0x1C4 */ ccEff* LensFlare[6];
    /* 0x1DC */ ccStream* effccs;
    /* 0x1E0 */ int blk;
    /* 0x1E4 */ ccAnm* revAnm;

    EVENTAREA02();
    ~EVENTAREA02();
    void ChangeBlock(int block);
    void DrawLensFlare();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void Draw();
}; /* size 0x1e8 */
#ifndef PC_PORT
typedef char check_size_EVENTAREA02[sizeof(EVENTAREA02) == 0x1e8 ? 1 : -1];
#endif

#endif
