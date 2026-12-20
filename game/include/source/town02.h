#ifndef TOWN02_H
#define TOWN02_H

#include "source/dungeon.h"
#include "source/roottown.h"

class CLOUD;
class HOLIDAY;
class LENSFLARE;

class ROOTTOWN02 : public ROOTTOWN {
public:
    /* 0x1B4 */ ccLayer* mapBaseLayer;
    /* 0x1B8 */ ccLayer* fullMapLayer;
    /* 0x1BC */ ccAnm* waterAnm[3];
    /* 0x1C8 */ ccTexChunkDesc desc;
    /* 0x1E0 */ ccTexChunk* texChunk;
    /* 0x1E4 */ CLOUD* cloud[25];
    /* 0x248 */ LENSFLARE* lensflare;
    /* 0x24C */ ccStream* effccs;
    /* 0x250 */ ccClump* bg2[5];
    HOLIDAY* holiday = nullptr;

    ROOTTOWN02();
    ~ROOTTOWN02();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x264 */

#endif
