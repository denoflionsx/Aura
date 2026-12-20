#ifndef TOWN05_H
#define TOWN05_H

#include "source/dungeon.h"
#include "source/roottown.h"

class CLOUD;
class HOLIDAY;
class ccEff;

class ROOTTOWN05 : public ROOTTOWN {
public:
    // Flickering effects at the town's omni light points
    /* 0x1B4 */ ccEff* omniEff[19];
    /* 0x200 */ sceVu0FVECTOR omniPos[19];
    /* 0x330 */ int omniFrame[19];
    /* 0x37C */ int omniWait[19];
    /* 0x3C8 */ int omniCnt[19];
    /* 0x414 */ ccLayer* mapBaseLayer;
    /* 0x418 */ ccLayer* fullMapLayer;
    /* 0x41C */ ccAnm* waterAnm[3];
    /* 0x428 */ ccTexChunkDesc desc;
    /* 0x440 */ ccTexChunk* texChunk;
    /* 0x444 */ class CLOUD* cloud[25];
    /* 0x4A8 */ ccEff* LensFlare[6];
    /* 0x4C0 */ ccStream* effccs;
    /* 0x4C4 */ ccClump* bg2[5];
    HOLIDAY* holiday = nullptr;

    ROOTTOWN05();
    ~ROOTTOWN05();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x4e0 */

#endif
