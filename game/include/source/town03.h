#ifndef TOWN03_H
#define TOWN03_H

#include "source/dungeon.h"
#include "source/roottown.h"

class HOLIDAY;

class ROOTTOWN03 : public ROOTTOWN {
public:
    /* 0x1B4 */ ccLayer* mapBaseLayer;
    /* 0x1B8 */ ccLayer* fullMapLayer;
    /* 0x1BC */ ccAnm* waterAnm[3];
    /* 0x1C8 */ ccClump* bg2[5];
    /* 0x1DC */ ccTexChunkDesc desc;
    /* 0x1F4 */ ccTexChunk* texChunk;
    /* 0x1F8 */ ccStream* effccs;
    HOLIDAY* holiday = nullptr;

    ROOTTOWN03();
    ~ROOTTOWN03();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x1FC */

#endif
