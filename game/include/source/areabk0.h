#ifndef AREABK0_H
#define AREABK0_H

#include "libvu0.h"
#include "source/eventarea.h"

class CLOUD;
class ccCam;

class FLOATROCK {
public:
    /* 0x00 */ unsigned int x;
    /* 0x04 */ unsigned int y;
    /* 0x08 */ int cnt;
    /* 0x0C */ int life;
    /* 0x10 */ float dirc;
    /* 0x14 */ float rot;
    /* 0x18 */ float speed;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ ccClump* rock;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_FLOATROCK[sizeof(FLOATROCK) == 0x40 ? 1 : -1];
#endif

class EVENTAREAB8 : public EVENTAREA {
public:
    /* 0x1C4 */ int discCnt;
    /* 0x1C8 */ int move;
    /* 0x1CC */ ccCam* cam;
    /* 0x1D0 */ ccStream* effccs;
    /* 0x1D4 */ ccStream* bodyccs;
    /* 0x1D8 */ ccClump* body[6];
    /* 0x1F0 */ ccAnm* bodyanm;
    /* 0x200 */ FLOATROCK rock[40];
    /* 0xC00 */ CLOUD* cloud[25];
    /* 0xC70 */ sceVu0FVECTOR discCenter;
    /* 0xC80 */ sceVu0FVECTOR discDiff;
    /* 0xC90 */ sceVu0FVECTOR discPos;
    /* 0xCA0 */ sceVu0FVECTOR discPrevPos;
    /* 0xCB0 */ ccAnm* discAnm;

    EVENTAREAB8();
    ~EVENTAREAB8();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void Move();
    int IsMove();
    void HitDisable(int num);
    void HitEnable(int num);
    void Draw();
    void DrawRock();
}; /* size 0xcc0 */
#ifndef PC_PORT
typedef char check_size_EVENTAREAB8[sizeof(EVENTAREAB8) == 0xcc0 ? 1 : -1];
#endif

class ThunderData {
public:
    /* 0x00 */ float DefaultAngle;
    /* 0x04 */ float RandAngle;
    /* 0x08 */ int DefaultScale;
    /* 0x0C */ int RandScale;
    /* 0x10 */ int Mode;
    /* 0x14 */ unsigned char EFF_SW;
    /* 0x20 */ sceVu0FVECTOR RndPoint;
    /* 0x30 */ sceVu0FVECTOR OffSet;
}; /* size 0x40 */

#endif
