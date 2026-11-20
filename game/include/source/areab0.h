#ifndef AREAB0_H
#define AREAB0_H

#include "source/eventarea.h"

class FIREFLY2;

class EVENTAREAB0 : public EVENTAREA {
public:
    /* 0x1C4 */ FIREFLY2* fly[54];
    /* 0x29C */ int sw[3];
    /* 0x2A8 */ ccStream* ccs2;
    /* 0x2AC */ ccAnm* lastStage;
    /* 0x2B0 */ int stageSW;
    /* 0x2B4 */ int layerSw;

    EVENTAREAB0();
    ~EVENTAREAB0();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void SwitchLayer();
    void Draw();
    void NextStage();
}; /* size 0x2b8 */
#ifndef PC_PORT
typedef char check_size_EVENTAREAB0[sizeof(EVENTAREAB0) == 0x2b8 ? 1 : -1];
#endif

#endif
