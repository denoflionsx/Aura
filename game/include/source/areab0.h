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
    /* 0x2B0 */ ccClump* lastFloor;
    /* 0x2B4 */ int stageSW;
    /* 0x2B8 */ int layerSw;
    /* 0x2BC */ int floorSw;

    EVENTAREAB0();
    ~EVENTAREAB0();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void SwitchLayer();
    void SetFloorSw(int sw);
    void NextStage();
}; /* size 0x2c0 */

#endif
