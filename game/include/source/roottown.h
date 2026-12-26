#ifndef ROOTTOWN_H
#define ROOTTOWN_H

#include <span>
#include <vector>

#include "source/sobj.h"

class ccAnm;
class ccBltGrpChunk;
class ccClump;
class ccLayer;
class ccMask;
class ccStream;

class ROOTTOWN {
public:
    /* 0x00 */ int townCode;
    /* 0x04 */ int cloudFlag;
    /* 0x08 */ float cx;
    /* 0x0C */ float cy;
    ccMask* map[4]{};
    ccClump* cbg[3]{};
    /* 0x80 */ int mapw;
    /* 0x84 */ int maph;
    /* 0x88 */ float stepw;
    /* 0x8C */ float steph;
    /* 0x90 */ ccBltGrpChunk* bgTexGrp;
    /* 0x94 */ ccBltGrpChunk* objTexGrp;
    /* 0x98 */ ccBltGrpChunk* objTexGrp2;
    /* 0x9C */ ccBltGrpChunk* floorTexGrp;
    /* 0xA0 */ ccAnm* lgtAnm;
    /* 0xA4 */ std::vector<STATICMODEL*> modelArray;
    /* 0x16C */ std::vector<STATICOBJECT*> anmArray;
    /* 0x1A8 */ ccStream* ccs;
    /* 0x1AC */ ccClump* bg;

    virtual ~ROOTTOWN();
    static ccLayer* Create_Map_Layer(short priority);
    void Init_Lighting(const char* animation, std::span<const LIGHT_INFO> lights);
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
    /* 0x1B0: vtable pointer */
}; /* size 0x1b4 */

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

void PC_UiTownMap(std::span<const ICONPOS> places, int top, float x, float y, float sx, float sy);

#endif
