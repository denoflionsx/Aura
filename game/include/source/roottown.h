#ifndef ROOTTOWN_H
#define ROOTTOWN_H

#include "source/sobj.h"

class ccAnm;
class ccBltGrpChunk;
class ccClump;
class ccLight;
class ccMask;
class ccStream;

class ROOTTOWN {
public:
    /* 0x00 */ int townCode;
    /* 0x04 */ int cloudFlag;
    /* 0x08 */ float cx;
    /* 0x0C */ float cy;
    /* 0x10 */ ccMask* map[3];
    /* 0x1C */ int lightNum;
    /* 0x20 */ ccLight* lightList[20];
    /* 0x70 */ ccClump* cbg[3];
    /* 0x7C */ int mapw;
    /* 0x80 */ int maph;
    /* 0x84 */ float stepw;
    /* 0x88 */ float steph;
    /* 0x8C */ ccBltGrpChunk* bgTexGrp;
    /* 0x90 */ ccBltGrpChunk* objTexGrp;
    /* 0x94 */ ccBltGrpChunk* objTexGrp2;
    /* 0x98 */ ccBltGrpChunk* floorTexGrp;
    /* 0x9C */ ccAnm* lgtAnm;
    /* 0xA0 */ STATICMODEL* modelArray[50];
    /* 0x168 */ STATICOBJECT* anmArray[15];
    /* 0x1A4 */ ccStream* ccs;
    /* 0x1A8 */ ccClump* bg;

    ~ROOTTOWN();
    void SetCenter(float x, float y);
    void AddCenter(float x, float y);
    float GetHeight(float x, float y);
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

    virtual void DrawMap()
    {
    }

    virtual void DrawObj(float*)
    {
    }

    virtual void DrawObj2(float*)
    {
    }

    virtual void DrawFloor(float*)
    {
    }
    /* 0x1AC: vtable pointer */
}; /* size 0x1b0 */
#ifndef PC_PORT
typedef char check_size_ROOTTOWN[sizeof(ROOTTOWN) == 0x1b0 ? 1 : -1];
#endif

class ICONPOS {
public:
    /* 0x00 */ int x;
    /* 0x04 */ int y;
    /* 0x08 */ int u;
    /* 0x0C */ int v;
    /* 0x10 */ int tmpx;
    /* 0x14 */ int tmpy;
    /* 0x18 */ int tmpx2;
    /* 0x1C */ int tmpy2;
    /* 0x20 */ int alpha;
}; /* size 0x24 */
#ifndef PC_PORT
typedef char check_size_ICONPOS[sizeof(ICONPOS) == 0x24 ? 1 : -1];
#endif

#endif
