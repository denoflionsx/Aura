#include "system/libcc3d.h"
#include "system/system.h"
#include "portability.h"

class PriorityTblItem {
public:
    /* 0x00 */ signed char pri;
    /* 0x01 */ signed char num;
}; /* size 0x2 */
#ifndef PC_PORT
typedef char check_size_PriorityTblItem[sizeof(PriorityTblItem) == 0x2 ? 1 : -1];
#endif

// Moving one word keeps the light priority paired with its slot
// in the normal and color matrices.
union PriorityTbl {
    /* 0x00 */ unsigned int value;
    /* 0x00 */ PriorityTblItem item;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_PriorityTbl[sizeof(PriorityTbl) == 0x4 ? 1 : -1];
#endif

class SetLightMatrixWork {
public:
    /* 0x00 */ ccLightSetInfo lightInfo;
    /* 0x30 */ sceVu0FMATRIX* lightNormalPtr;
    /* 0x34 */ sceVu0FMATRIX* lightColorPtr;
    /* 0x38 */ PriorityTbl ptbl[3];
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_SetLightMatrixWork[sizeof(SetLightMatrixWork) == 0x50 ? 1 : -1];
#endif

sceVu0FVECTOR ccDefAmbientColor = { 0.35f, 0.35f, 0.35f, 0.0f };
sceVu0FVECTOR ccDefLightColor = { 0.65f, 0.65f, 0.65f, 0.0f };
sceVu0FVECTOR ccDefBlackColor = { 0.0f, 0.0f, 0.0f, 0.0f };
ccDrawEnv* cc3d;
ccDrawEnv* ccDrawEnv::active;

ccDrawEnv::ccDrawEnv()
{
    lightGrp.begin = 0;
    lightGrp.end = 0;
    Reset();
}

void ccDrawEnv::Reset()
{
    SetFog(0.1f, 16777215.0f, 0.0f, 0.0f, 0);


    SetLightNormal(lightVector, lightVector, lightVector);
    SetLightColor(ccDefLightColor, ccDefBlackColor, ccDefBlackColor, ccDefAmbientColor);
    *(ulong*)&tex1 = 0;

    SetMipmapMode(1, 5);
    SetMipmap(0xFF18, 0);
    ResetFogBlend();

    localLightGrp = 0;
    shadowPacket = 0;
    sceVu0CopyVector(shadowVector, lightVector);
    shadowLength = 1000.0f;
    shadowAlpha = 0x80;
}

// FAKEMATCH
static ccDistantLight* DroppedDefaultLight()
{
    return &defaultDistantLight;
}

void ccDrawEnv::SetMipmap(int k, int l)
{
    tex1.L = l;
    tex1.K = k;
}
void ccDrawEnv::SetMipmapMode(int mmag, int mmin)
{
    tex1.MMAG = mmag;
    tex1.MMIN = mmin;
}

void ccDrawEnv::SetLightNormal(float* n1, float* n2, float* n3)
{
    sceVu0NormalLightMatrix(lightNormal, n1, n2, n3);
}

void ccDrawEnv::SetLightColor(float* c1, float* c2, float* c3, float* ambient)
{
    struct S {
        /* 0x00 */ sceVu0FVECTOR c1;
        /* 0x10 */ sceVu0FVECTOR c2;
        /* 0x20 */ sceVu0FVECTOR c3;
    }; /* size 0x30 */
#ifndef PC_PORT
    typedef char check_size_S[sizeof(S) == 0x30 ? 1 : -1];
#endif
    S* s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0CopyVector(s->c1, c1);
    sceVu0CopyVector(s->c2, c2);
    sceVu0CopyVector(s->c3, c3);
    sceVu0LightColorMatrix(lightColor, s->c1, s->c2, s->c3, ambient);

    ccSys->spadAdrs = reinterpret_cast<upointer>(s);
}

void ccDrawEnv::SetAmbient(float* ambient)
{
    lightColor[3][0] = ambient[0];
    lightColor[3][1] = ambient[1];
    lightColor[3][2] = ambient[2];
}

void ccDrawEnv::SetAmbient(unsigned int amb)
{
    sceVu0FVECTOR ambient;
    ccSetColor(ambient, amb, 1.0f);
    SetAmbient(ambient);
}

unsigned int ccDrawEnv::GetAmbient()
{
    return (unsigned int)(255.0f * lightColor[3][0]) + ((unsigned int)(255.0f * lightColor[3][1]) << 8) + ((unsigned int)(255.0f * lightColor[3][2]) << 16);
}

void ccDrawEnv::GetAmbient(float* amb)
{
    amb[0] = lightColor[3][0];
    amb[1] = lightColor[3][1];
    amb[2] = lightColor[3][2];
}

void ccDrawEnv::SetFogBlend(float rate, unsigned int color)
{
    blendRate = rate;
    blendColor = color & 0xFFFFFF;
}

void ccDrawEnv::ResetFogBlend()
{
    blendRate = 0.0f;
}

void ccDrawEnv::SetFog(float fogNear, float fogFar, float fogMin, float fogMax, unsigned int color)
{
    float fMin;
    float fMax;

    this->fogNear = fogNear;
    this->fogFar = fogFar;
    nearRate = fogMin;
    farRate = fogMax;

    fMin = 2.55f * (100.0f - fogMax);
    fMax = 2.55f * (100.0f - fogMin);






    fogA = (fMin - fMax) / (fogFar - fogNear);
    fogB = fMax - fogNear * (fMin - fMax) / (fogFar - fogNear);

    this->fMin = fMin;
    this->fMax = fMax;
    fogColor = color & 0xFFFFFF;
}

void ccDrawEnv::SetFog(float fogNear, float fogFar, unsigned int color)
{
    SetFog(fogNear, fogFar, 0.0f, 100.0f, color);
}

// Keeps the three highest-priority lights that reach checkPos
inline void AddLight(SetLightMatrixWork* s, ccLight* light, float* checkPos)
{
    int num;
    signed char pri;
    signed char n;

    if (light->priority > s->ptbl[2].item.pri && light->CheckRange(&s->lightInfo, checkPos)) {
        pri = light->priority;
        n = s->ptbl[2].item.num;
        if (pri > s->ptbl[1].item.pri) {
            if (pri > s->ptbl[0].item.pri) {
                s->ptbl[2].value = s->ptbl[1].value;
                s->ptbl[1].value = s->ptbl[0].value;
                s->ptbl[0].item.pri = pri;
                s->ptbl[0].item.num = n;
                num = n;
            }
            else {
                s->ptbl[2].value = s->ptbl[1].value;
                s->ptbl[1].item.pri = pri;
                s->ptbl[1].item.num = n;
                num = n;
            }
        }
        else {
            s->ptbl[2].item.pri = pri;
            s->ptbl[2].item.num = n;
            num = n;
        }

        s->lightInfo.normal[3] = 1.0f;
        s->lightInfo.color[3] = 0.0f;
        sceVu0CopyVector((*s->lightNormalPtr)[num], s->lightInfo.normal);
        sceVu0CopyVector((*s->lightColorPtr)[num], s->lightInfo.color);
    }
}

#pragma global_optimizer off
void ccDrawEnv::SetLightMatrix(sceVu0FMATRIX lightNormal, sceVu0FMATRIX lightColor, float* checkPos)
{
    ccLight* light;
    SetLightMatrixWork* s;

    s = (SetLightMatrixWork*)ccSpadAlloc(sizeof(SetLightMatrixWork));
    s->lightNormalPtr = (float (*)[4][4])lightNormal;
    s->lightColorPtr = (float (*)[4][4])lightColor;
    sceVu0UnitMatrix(lightNormal);
#ifdef __MWERKS__
    asm { sq zero, 0x00(lightColor); sq zero, 0x10(lightColor); sq zero, 0x20(lightColor); sq zero, 0x30(lightColor) }
#else
    *(u_long128*)lightColor[0] = 0;
    *(u_long128*)lightColor[1] = 0;
    *(u_long128*)lightColor[2] = 0;
    *(u_long128*)lightColor[3] = 0;
#endif

    sceVu0CopyVector(lightColor[3], this->lightColor[3]);
    s->ptbl[0].value = 0x80;
    s->ptbl[1].value = 0x180;
    s->ptbl[2].value = 0x280;
    if (localLightGrp) {
        for (light = localLightGrp->begin; light; light = light->GetNext()) {
            AddLight(s, light, checkPos);
        }
    }

    for (light = lightGrp.begin; light; light = light->GetNext()) {
        AddLight(s, light, checkPos);
    }

    sceVu0NormalLightMatrix(lightNormal, lightNormal[0], lightNormal[1], lightNormal[2]);
    ccSys->spadAdrs = (upointer)s;
}
#pragma global_optimizer reset
