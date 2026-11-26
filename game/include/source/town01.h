#ifndef TOWN01_H
#define TOWN01_H

#include "source/dungeon.h"
#include "source/roottown.h"

class ccObj;

class ROOTTOWN01 : public ROOTTOWN {
public:
    /* 0x1B0 */ int clip[3];
    /* 0x1BC */ ccAnm* waterAnm[5];
    /* 0x1D0 */ ccTexChunkDesc desc;
    /* 0x1E8 */ ccTexChunk* texChunk;
    /* 0x1EC */ ccStream* wat1;
    /* 0x1F0 */ ccObj* waterObj[12];

    ROOTTOWN01();
    ~ROOTTOWN01();
    void Draw();
    void DrawBG();
    void DrawObj(float* camPos);
    void DrawObj2(float* camPos);
    void DrawFloor(float* camPos);
    void DrawMap();
}; /* size 0x220 */
#ifndef PC_PORT
typedef char check_size_ROOTTOWN01[sizeof(ROOTTOWN01) == 0x220 ? 1 : -1];
#endif

#endif
