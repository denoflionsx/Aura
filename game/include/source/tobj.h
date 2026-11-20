#ifndef TOBJ_H
#define TOBJ_H

#include "libvu0.h"

class ccAnm;
class ccClump;
class ccStream;

class TOBJ {
public:
    /* 0x00 */ int type;
    /* 0x04 */ int life;
    /* 0x08 */ int clip;
    /* 0x0C */ int sleep;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ float r;
    /* 0x34 */ float speed;
    /* 0x38 */ float alpha;
    /* 0x3C */ float pai;
    /* 0x40 */ ccAnm* anm;
    /* 0x44 */ ccAnm* dog[2];
    /* 0x4C */ ccStream* ccs;

    TOBJ();
    ~TOBJ();
    void Init(ccStream* ccsp, char* name, int t);
    void Draw();
    void Move();
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_TOBJ[sizeof(TOBJ) == 0x50 ? 1 : -1];
#endif

class BIRD {
public:
    /* 0x00 */ int type;
    /* 0x04 */ int clip;
    /* 0x08 */ int speed;
    /* 0x0C */ float center;
    /* 0x10 */ float step;
    /* 0x14 */ float bank;
    /* 0x20 */ sceVu0FVECTOR startpos;
    /* 0x30 */ sceVu0FVECTOR pos;
    /* 0x40 */ float rot;
    /* 0x44 */ ccClump* clump;

    BIRD();
    ~BIRD();
    void Init(ccStream* ccs, char* name, int t);
    void SetPos(float x, float y);
    void Draw();
    void Move();
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_BIRD[sizeof(BIRD) == 0x50 ? 1 : -1];
#endif

#endif
