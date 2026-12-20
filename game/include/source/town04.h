#ifndef TOWN04_H
#define TOWN04_H

#include "source/dungeon.h"
#include "source/roottown.h"

class CLOUD;
class HOLIDAY;
class LENSFLARE;

class ROOTTOWN04 : public ROOTTOWN {
public:
    /* 0x1B4 */ ccLayer* mapBaseLayer;
    /* 0x1B8 */ ccLayer* fullMapLayer;
    /* 0x1BC */ LENSFLARE* lensflare;
    /* 0x1C0 */ ccStream* effccs;
    /* 0x1C4 */ CLOUD* cloud[25];
    /* 0x228 */ ccClump* bg2[5];
    HOLIDAY* holiday = nullptr;

    ROOTTOWN04();
    ~ROOTTOWN04();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x23C */

#endif
