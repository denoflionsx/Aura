#ifndef EVENTAREA_H
#define EVENTAREA_H

#include "source/sobj.h"

class ccAnm;
class ccBltGrpChunk;
class ccClump;
class ccLight;
class ccStream;

class EVENTAREA {
public:
    // 0x00
    int modelNum;
    // 0x04
    int anmNum;

    // 0x08
    float cx;
    // 0x0C
    float cy;

    // 0x10
    int lightNum;
    // 0x14
    ccLight* lightList[20];

    // 0x64
    ccBltGrpChunk* bgTexGrp;
    // 0x68
    ccBltGrpChunk* objTexGrp;
    // 0x6C
    ccBltGrpChunk* objTexGrp2;
    // 0x70
    ccBltGrpChunk* floorTexGrp;
    // 0x74
    ccAnm* lgtAnm;

    // 0x78
    STATICMODEL* modelArray[50];
    // 0x140
    STATICOBJECT* anmArray[25];
    // 0x1A4
    ccStream* ccs;
    // 0x1A8
    ccClump* bg[6];

    EVENTAREA();
    ~EVENTAREA();
    void SetCenter(float x, float y);
    void AddCenter(float x, float y);
    virtual void Draw()
    {
    }
    virtual void DrawBG()
    {
    }
    virtual void DrawObj()
    {
    }
    virtual void DrawObj2()
    {
    }
    virtual void DrawFloor()
    {
    }
    // 0x1C0 vtable pointer
}; // size 0x1C4
#ifndef PC_PORT
typedef char check_size_EVENTAREA[sizeof(EVENTAREA) == 0x1c4 ? 1 : -1];
#endif

#endif
