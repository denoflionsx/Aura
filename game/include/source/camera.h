#ifndef CAMERA_H
#define CAMERA_H

#include "libvu0.h"

class ccCam;

class CAMERA {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ sceVu0FVECTOR view;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ sceVu0FVECTOR rot2;
    /* 0x40 */ sceVu0FVECTOR rot3;
    /* 0x50 */ ccCam* cptr;
    /* 0x54 */ float dist;
    /* 0x58 */ signed short deg[2];
    /* 0x5C */ int type;
    /* 0x60 */ int resetFlag;
    /* 0x64 */ float resetDirc;
}; /* size 0x70 */

extern CAMERA* activeCamPtr;

#include "pc_timestep.h"
// deg += dv / 4 a game frame (retail's dv >> 2 in classic); damp is PC_DampFactor(0.25f, dt).
static inline void ccDampShort(short& deg, short dv, float damp)
{
    if (PC_DynamicTimestepActive()) {
        short step = (short)((float)dv * damp);
        if (step == 0 && dv != 0 && PC_IsFixedTick()) {
            step = (dv > 0) ? 1 : -1;
        }
        deg += step;
    }
    else {
        deg += (short)(dv >> 2);
    }
}

int checkCameraID();
int checkCameraType();
int checkCameraCtrlType();
bool PC_FreeCamera();
bool PC_StickZoom();
float checkCameraDistModValue();
void changeCamera(int id);
void cameraGetPos(float* pos, int id);
void cameraGetView(float* view, int id);
void cameraGetRot(float* rot, int id);
void cameraGetRot2(float* rot, int id);
void cameraSetPos(float* pos, int id);
void cameraSetView(float* view, int id);
void cameraSet();
void cameraSetManual(float* pos);
void cameraSetEyeLevel(float* pos, float* rot);
void cameraInit(int type);
void cameraMain();
void setCameraCtrlType(int n);
void cameraSetRot(float* rot, int id);
void cameraPosCalc(float* target, CAMERA* cam);
void cameraParamChange(float* view, float* pos);
void cameraShockAbsorber();
void cameraShake(int power, int cycle, int time, int dirc);
unsigned char checkCameraShakeRange(float* pos);
void cameraSoftReset();
void cameraSoftResetParam(short dz, short dx, float dist);
void ccTransPosW2CZW(float* np, float* bp, float dist);
void ccThCamera(void* data);
void ccThCameraDelete(void*);

extern short camTypeLock;
extern short camID;

extern CAMERA bcam;
extern int camCtrlType;
extern short camResetFlag;
extern int camRevLR;
extern int camRevUD;
extern CAMERA ecam;
extern CAMERA tcam;
extern sceVu0FVECTOR vibrateOffset;
extern sceVu0FMATRIX vibrateMatrix;

#endif
