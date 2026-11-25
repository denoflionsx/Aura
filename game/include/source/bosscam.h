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
    /* 0x0DC */ float Xrot;
    /* 0x0E0 */ signed short deg;
    /* 0x0E2 */ signed short memDircZ;
    /* 0x0E4 */ signed short RemitRotMax;
    /* 0x0E6 */ signed short RemitRot;
    /* 0x0E8 */ int count;
    /* 0x0EC */ int Pushcount;
    /* 0x0F0 */ sceVu0FVECTOR RotZ;
    /* 0x100 */ float ZrotCont;
    /* 0x104 */ float BasisRot;
    /* 0x108 */ float LimitRot;
    /* 0x10C */ int CameraType;
    /* 0x110 */ sceVu0FVECTOR ExVec;
    /* 0x120 */ unsigned char ExFlg;
    /* 0x124 */ float ExTransfer;
    /* 0x128 */ char ExLock;
    /* 0x129 */ unsigned char ZrotControlFlg;
    /* 0x12C */ ccChar* tempChar;
    /* 0x130 */ sceVu0FVECTOR* test;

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
}; /* size 0x140 */
#ifndef PC_PORT
typedef char check_size_ccBossCam[sizeof(ccBossCam) == 0x140 ? 1 : -1];
#endif

#endif
