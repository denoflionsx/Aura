#ifndef LIBHIT_H
#define LIBHIT_H

#include "libvu0.h"

class HIT_MODEL;
class ccClump;
class ccModelHit;

class HIT_FACE {
public:
    /* 0x00 */ int objectNum;
    /* 0x04 */ int polygonNum;
    /* 0x08 */ unsigned int attlibute;
    /* 0x10 */ sceVu0FVECTOR nv;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_HIT_FACE[sizeof(HIT_FACE) == 0x20 ? 1 : -1];
#endif

class HIT_RESULT {
public:
    /* 0x00 */ sceVu0FVECTOR cp;
    /* 0x10 */ sceVu0FVECTOR nv;
    /* 0x20 */ float dist;
    /* 0x24 */ int step;
    /* 0x28 */ int evFlag;
    /* 0x2C */ int temp;
    /* 0x30 */ ccModelHit* model;
    /* 0x40 */ HIT_FACE face;
}; /* size 0x60 */
#ifndef PC_PORT
typedef char check_size_HIT_RESULT[sizeof(HIT_RESULT) == 0x60 ? 1 : -1];
#endif

class ccModelHit {
public:
    /* 0x00 */ int hitSW;
    /* 0x04 */ ccModelHit* next;
    /* 0x08 */ int type;
    /* 0x0C */ HIT_MODEL* data;
    /* 0x10 */ sceVu0FMATRIX rm;
    /* 0x50 */ sceVu0FMATRIX im;
    /* 0x90 */ unsigned int hitObjMask;
    /* 0x94 */ signed short sn;
    /* 0x96 */ signed short age;

    ccModelHit();
    ~ccModelHit();
    void HitEnable(int t);
    void HitDisable();
    void MultiplexEntryCheck();

    ccModelHit* GetNext()
    {
        return next;
    }
}; /* size 0xa0 */
#ifndef PC_PORT
typedef char check_size_ccModelHit[sizeof(ccModelHit) == 0xa0 ? 1 : -1];
#endif

extern int hitResultNum;
extern HIT_RESULT hitResult[];
extern HIT_RESULT hitResultNearest;

void initHitCheck1();
float ccHitCheckLM2(float* sp, float* ep, unsigned int mask);
float ccHitCheckLM(float* sp, float* ep, unsigned int mask);
float ccModelHitCheckQZ(float* offset, float* pos, float radius, unsigned int mask, int maskType);

class ccAnmClumpList {
public:
    /* 0x00 */ ccAnmClumpList* next;
    /* 0x04 */ ccClump* clump;
}; /* size 0x8 */

class HIT_MODEL {
public:
    /* 0x00 */ float xmin;
    /* 0x04 */ float ymin;
    /* 0x08 */ float zmin;
    /* 0x0C */ float dummy;
    /* 0x10 */ float xmax;
    /* 0x14 */ float ymax;
    /* 0x18 */ float zmax;
    /* 0x1C */ int objectNum;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_HIT_MODEL[sizeof(HIT_MODEL) == 0x20 ? 1 : -1];
#endif

class HIT_OBJECT {
public:
    /* 0x00 */ float xmin;
    /* 0x04 */ float ymin;
    /* 0x08 */ float zmin;
    /* 0x0C */ float dummy;
    /* 0x10 */ float xmax;
    /* 0x14 */ float ymax;
    /* 0x18 */ float zmax;
    /* 0x1C */ int polygonNum;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_HIT_OBJECT[sizeof(HIT_OBJECT) == 0x20 ? 1 : -1];
#endif

float collisionLP(float* ls, float* le, float* pv1, float* pv2, float* pv3, float* pn);
void makeNormal(float* v1, float* v2, float* v3, float* nv);
void normal2Angle(float* av, float* nv);

extern unsigned int hitResultCharType;

float _ccHitCheckLM(float* sp, float* ep, unsigned int mask, int maskType);
int ccHitResultGrouping();
float ccModelHitCheckQ(float* offset, float* pos, float radius, unsigned int mask, int maskType);

#endif
