#ifndef TOWN05_H
#define TOWN05_H

#include "source/dungeon.h"
#include "source/roottown.h"

class CLOUD;
class ccEff;

class ROOTTOWN05 : public ROOTTOWN {
public:
    /* 0x1B0 */ ccAnm* waterAnm[3];
    /* 0x1BC */ ccTexChunkDesc desc;
    /* 0x1D4 */ ccTexChunk* texChunk;
    /* 0x1D8 */ class CLOUD* cloud[25];
    /* 0x23C */ ccEff* LensFlare[6];
    /* 0x254 */ ccStream* effccs;
    /* 0x258 */ ccClump* bg2[5];

    ROOTTOWN05();
    ~ROOTTOWN05();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x26c */
#ifndef PC_PORT
typedef char check_size_ROOTTOWN05[sizeof(ROOTTOWN05) == 0x26C ? 1 : -1];
#endif

#endif
