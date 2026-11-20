#ifndef TOWN03_H
#define TOWN03_H

#include "source/dungeon.h"
#include "source/roottown.h"

class ROOTTOWN03 : public ROOTTOWN {
public:
    /* 0x1B0 */ ccAnm* waterAnm[3];
    /* 0x1BC */ ccClump* bg2[5];
    /* 0x1D0 */ ccTexChunkDesc desc;
    /* 0x1E8 */ ccTexChunk* texChunk;
    /* 0x1EC */ ccStream* effccs;

    ROOTTOWN03();
    ~ROOTTOWN03();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x1F0 */
#ifndef PC_PORT
typedef char check_size_ROOTTOWN03[sizeof(ROOTTOWN03) == 0x1F0 ? 1 : -1];
#endif

#endif
