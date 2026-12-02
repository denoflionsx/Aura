#ifndef BOSSCAM_H
#define BOSSCAM_H

#include "libvu0.h"

class ccChar;

class ccBossCam {
public:
    /* 0x000 */ unsigned char lock;
    /* 0x001 */ unsigned char InitLock;
    /* 0x002 */ unsigned char QuakeFlg;
    /* 0x003 */ unsigned char RenXrotFlg;
    /* 0x004 */ int ResetFlg;
    /* 0x010 */ sceVu0FVECTOR CamView;
    /* 0x020 */ sceVu0FVECTOR CamPos;
    /* 0x030 */ sceVu0FVECTOR CamRot;
    /* 0x040 */ sceVu0FVECTOR TempCamView;
    /* 0x050 */ sceVu0FVECTOR TempCamPos;
    /* 0x060 */ sceVu0FVECTOR TempCamRot;
    /* 0x070 */ sceVu0FVECTOR NewPos;
    /* 0x080 */ sceVu0FVECTOR OldPos;
    /* 0x090 */ sceVu0FVECTOR* PView;
    /* 0x094 */ sceVu0FVECTOR* PPos;
    /* 0x098 */ sceVu0FVECTOR* TempPPos;
    /* 0x0A0 */ sceVu0FVECTOR transfer;
    /* 0x0B0 */ sceVu0FVECTOR MoveTransfer;
    /* 0x0C0 */ sceVu0FVECTOR Quakevector;
    /* 0x0D0 */ int Range;
    /* 0x0D4 */ int HiRange;
    /* 0x0D8 */ float MaxRenge;
    // CamMain raises CamPos by this height, scaled by 1 - Renp.
    /* 0x0DC */ float ZOffset;
    /* 0x0E0 */ float Xrot;
    /* 0x0E4 */ signed short deg;
    /* 0x0E6 */ signed short memDircZ;
    /* 0x0E8 */ signed short RemitRotMax;
    /* 0x0EA */ signed short RemitRot;
    /* 0x0EC */ int count;
    /* 0x0F0 */ int Pushcount;
    /* 0x100 */ sceVu0FVECTOR RotZ;
    /* 0x110 */ float ZrotCont;
    /* 0x114 */ float BasisRot;
    /* 0x118 */ float LimitRot;
    /* 0x11C */ int CameraType;
    /* 0x120 */ sceVu0FVECTOR ExVec;
    /* 0x130 */ unsigned char ExFlg;
    /* 0x134 */ float ExTransfer;
    /* 0x138 */ char ExLock;
    /* 0x139 */ unsigned char ZrotControlFlg;
    /* 0x13C */ ccChar* tempChar;
    /* 0x140 */ sceVu0FVECTOR* test;

    void CamMain();
    void QuakeCam(float* vec);
    void SetRotXLimit(float rot);
    void GetPosViewDirc(float* SetRot);
    void SetMode(int mode, float SetRenge, float* SetHi, ccChar* tmpchar);
    void SetFreeCamPosView(float* pos, float* view);
    void Pad_Control();
    void SetTransfer();
    int CheckMoveCamera();
    ccBossCam(float* pos, float (*view)[4]);
    float CamZRotDeg2Dad(short memDircZ, short deg);
    ~ccBossCam();

    float GetXrot()
    {
        return Xrot;
    }

    // The kyvia constructors set the camera pitch through a setter.
    void SetXrot(float x)
    {
        Xrot = x;
    }

    void SetInitLockFlag(unsigned char f)
    {
        InitLock = f;
    }

    void SetZrotControlFlag(unsigned char f)
    {
        ZrotControlFlg = f;
    }

#ifdef PC_PORT
    // QuakeCam's tick; the offset is held until the next (CamMain).
    unsigned int pcQuakeTick;
    unsigned char pcQuakeShown;
#endif

    // Inferred setter; it evaluates the camera before the range.
    void SetMaxRenge(float r)
    {
        MaxRenge = r;
    }
}; /* size 0x150 */

#endif
