#ifndef EVENTAREA_H
#define EVENTAREA_H

#include "imoq/vector.h"

#include "source/sobj.h"

class ccAnm;
class ccBltGrpChunk;
class ccClump;
class ccLight;
class ccStream;

class EVENTAREA {
public:
    int modelNum;
    int anmNum;

    float cx;
    float cy;

    int lightNum;
    imoq::Vector<ccLight*> lightList;

    ccBltGrpChunk* bgTexGrp;
    ccBltGrpChunk* objTexGrp;
    ccBltGrpChunk* objTexGrp2;
    ccBltGrpChunk* floorTexGrp;
    ccAnm* lgtAnm;

    imoq::Vector<STATICMODEL*> modelArray;
    imoq::Vector<STATICOBJECT*> anmArray;
    ccStream* ccs;
    ccClump* bg[6];

    EVENTAREA();
    virtual ~EVENTAREA();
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

#endif
