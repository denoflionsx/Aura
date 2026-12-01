#ifndef SOBJ_H
#define SOBJ_H

#include "system/libcc3d.h"

class ccAnm;
class ccStream;

class STATIC_MODEL_INFO {
public:
    /* 0x00 */ int type;
    /* 0x04 */ const char* modelname;
    /* 0x08 */ int postype;
    /* 0x0C */ const char* posname;
    /* 0x10 */ float clip;
}; /* size 0x14 */

class STATIC_OBJ_INFO {
public:
    /* 0x00 */ int type;
    /* 0x04 */ const char* clumpname;
    /* 0x08 */ const char* anmname;
    /* 0x0C */ int postype;
    /* 0x10 */ const char* posname;
    /* 0x14 */ float clip;
}; /* size 0x18 */

class STATICMODEL {
public:
    /* 0x00 */ int type;
    /* 0x04 */ ccModel* model;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ float clip;
    /* 0x40 */ sceVu0FMATRIX local_world;
    /* 0x80 */ ccDrawModelParam param;

    STATICMODEL(ccStream* ccs, STATIC_MODEL_INFO* info);
    ~STATICMODEL();
    void Draw();
    void DrawWithOutFog();
    void SetPos(float* p);
    void GetPos(float* p);
}; /* size 0x220 */

class STATICOBJECT {
public:
    /* 0x00 */ int type;
    /* 0x04 */ ccClump* clump;
    /* 0x08 */ ccAnm* anm;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ float clip;

    STATICOBJECT(ccStream* ccs, STATIC_OBJ_INFO* info);
    STATICOBJECT(ccStream* ccs, STATIC_OBJ_INFO* info, int);
    ~STATICOBJECT();
    void Draw();
    void SetPos(float* p);
}; /* size 0x40 */

class LIGHT_INFO {
public:
    /* 0x00 */ int type;
    /* 0x04 */ const char* lightName;
}; /* size 0x8 */

#endif
