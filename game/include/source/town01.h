#ifndef TOWN01_H
#define TOWN01_H

#include "source/dungeon.h"
#include "source/roottown.h"

class ccObj;
class HOLIDAY;

class ROOTTOWN01 : public ROOTTOWN {
public:
    /* 0x1B4 */ int clip[3];
    /* 0x1C0 */ ccAnm* waterAnm[5];
    /* 0x1D4 */ ccTexChunkDesc desc;
    /* 0x1EC */ ccTexChunk* texChunk;
    /* 0x1F0 */ ccStream* wat1;
    /* 0x1F4 */ ccObj* waterObj[12];
    HOLIDAY* holiday = nullptr; // (none in the crisis town: its story's)

    ROOTTOWN01();
    ~ROOTTOWN01();
    void Draw();
    void DrawBG();
    void DrawObj(float* camPos);
    void DrawObj2(float* camPos);
    void DrawFloor(float* camPos);
    void DrawMap();
}; /* size 0x224 */

#endif
