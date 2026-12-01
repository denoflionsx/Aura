#ifndef BREAKMIRROR_H
#define BREAKMIRROR_H

#include "libvu0.h"

class ccBoss02Slave;
class ccClump;
class ccStream;

class BreakMirror {
public:
    /* 0x000 */ ccClump* Mirclump[60];
    /* 0x0f0 */ const char* CluName[5];
    /* 0x104 */ int flg;
    /* 0x108 */ int cou;
    /* 0x10c */ ccStream* ccsc;
    /* 0x110 */ char f;
    /* 0x111 */ unsigned char SetPointFlg;
    /* 0x114 */ float g;
    /* 0x118 */ float dt;
    /* 0x11c */ float bound;
    /* 0x120 */ float V0[60];
    /* 0x210 */ float theta[60];
    /* 0x300 */ float Zrot[60];
    /* 0x3f0 */ float AX;
    /* 0x3f4 */ float AZ;
    /* 0x3f8 */ float VX[60];
    /* 0x4e8 */ float VZ[60];
    /* 0x5d8 */ float X[60];
    /* 0x6c8 */ float Z[60];
    /* 0x7c0 */ sceVu0FVECTOR spin[60];
    /* 0xb80 */ sceVu0FVECTOR m_pos[60];
    /* 0xf40 */ sceVu0FVECTOR m_rot[60];
    /* 0x1300 */ sceVu0FVECTOR m_scale[60];
    /* 0x16c0 */ sceVu0FVECTOR Nut_Pos;
    /* 0x16d0 */ sceVu0FVECTOR Nut_Rot;
    /* 0x16e0 */ ccBoss02Slave* SlaveMaster;

    void MainMirror();
    void SetStream(ccStream* Setccs, int ID);
    BreakMirror();
    ~BreakMirror();
    void SetData();
    void Mbreak();
    void EndData();
    unsigned char CheckAnmEnd();
#ifdef PC_PORT
    unsigned char pcDrawn[60]; // the shards drawn on the last tick
    void PcRedraw();
#endif
}; /* size 0x16f0 */

#endif
