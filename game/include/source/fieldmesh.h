#ifndef FIELDMESH_H
#define FIELDMESH_H

#include "libvu0.h"

class FIELD;
class ccModel;
class ccStream;

class FIELD_MESH {
public:
    /* 0x00 */ FIELD* parent;
    /* 0x04 */ float minz;
    /* 0x08 */ float maxz;
    /* 0x0C */ int dispSW;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ sceVu0FVECTOR wp;
    /* 0x40 */ int disp;
    /* 0x44 */ int mx;
    /* 0x48 */ int my;
    /* 0x4C */ ccModel* model;
    /* 0x50 */ float ofs_x;
    /* 0x54 */ float ofs_y;

    FIELD_MESH();
    ~FIELD_MESH();
    void SetParent(FIELD* p);
    void SetClump(ccStream* ccs, char* name);
    void draw();
    void SetMESH2(int x, int y, int, int);
    void RelocateMesh(int x, int y);
}; /* size 0x60 */
#ifndef PC_PORT
typedef char check_size_FIELD_MESH[sizeof(FIELD_MESH) == 0x60 ? 1 : -1];
#endif

#endif
