#ifndef FOBJECT_H
#define FOBJECT_H

#include "libvu0.h"

class FIELD;
class ccAnm;
class ccClump;
class ccModel;
class ccStream;

class FOBJECT {
public:
    /* 0x00 */ int type;
    /* 0x04 */ int idx;
    /* 0x08 */ int mx;
    /* 0x0C */ int my;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ sceVu0FVECTOR wp;
    /* 0x40 */ float x;
    /* 0x44 */ float y;
    /* 0x48 */ ccClump* clump;
    /* 0x4C */ ccAnm* anm;

    FOBJECT();
    ~FOBJECT();
    void SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, char* name, char* anmname);
    void Draw(float*);
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_FOBJECT[sizeof(FOBJECT) == 0x50 ? 1 : -1];
#endif

class FOBJECT2 {
public:
    /* 0x00 */ int type;
    /* 0x04 */ int idx;
    /* 0x08 */ int mx;
    /* 0x0C */ int my;
    /* 0x10 */ int flag;
    /* 0x14 */ int disp;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ sceVu0FVECTOR rot;
    /* 0x40 */ sceVu0FVECTOR wp;
    /* 0x50 */ sceVu0FVECTOR lp;
    /* 0x60 */ int x;
    /* 0x64 */ int y;
    /* 0x68 */ float w;
    /* 0x6C */ float h;
    /* 0x70 */ ccClump* clump;
    /* 0x74 */ ccModel* model;
    /* 0x78 */ ccAnm* anm;

    FOBJECT2();
    ~FOBJECT2();
    void SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, char* name, char* anmname);
    void Draw();
    void HitEnable();
}; /* size 0x80 */
#ifndef PC_PORT
typedef char check_size_FOBJECT2[sizeof(FOBJECT2) == 0x80 ? 1 : -1];
#endif

class FCOVER {
public:
    /* 0x00 */ int type;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ float x;
    /* 0x34 */ float y;
    /* 0x38 */ ccModel* model;

    FCOVER();
    ~FCOVER();
    void SetPosition(int, int, int t, FIELD* f, ccStream* ccs, char* name, float z);
    void Draw(float* p);
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_FCOVER[sizeof(FCOVER) == 0x40 ? 1 : -1];
#endif

#endif
