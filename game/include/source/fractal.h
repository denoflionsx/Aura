#ifndef FRACTAL_H
#define FRACTAL_H

#include "libvu0.h"

class ccEff;
class ccStream;
class FIREFLY2;

// Natural cubic spline key; t = (frame - frameno) / framespan
class tagNSPLINEDATA {
public:
    /* 0x00 */ float val;
    /* 0x04 */ float a;
    /* 0x08 */ float b;
    /* 0x0C */ float c;
    /* 0x10 */ float d;
    /* 0x14 */ float framespan;
    /* 0x18 */ int frameno;
}; /* size 0x1C */
#ifndef PC_PORT
typedef char check_size_tagNSPLINEDATA[sizeof(tagNSPLINEDATA) == 0x1C ? 1 : -1];
#endif

class NSPLINE {
public:
    /* 0x00 */ tagNSPLINEDATA* path;
    /* 0x04 */ int keyNum;
    /* 0x08 */ int nowFrame;
    /* 0x0C */ int nowKey;
    /* 0x10 */ int size;
    /* 0x14 */ int end;

    NSPLINE()
    {
        end = 0;
        path = 0;
        size = 100;
        keyNum = 4;
        nowFrame = 0;
        nowKey = 0;
    }

    ~NSPLINE()
    {
        if (path) {
            delete[] path;
        }
    }

    void SetKey(int index, float value)
    {
        if (index < keyNum) {
            if (!path) {
                path = new tagNSPLINEDATA[keyNum];
            }

            path[index].val = value;
        }
    }

    void SetKeyNum(int num)
    {
        keyNum = num;
    }

    void SetSize(int length)
    {
        size = length;
    }

    float GetValue(float step)
    {
        float t;
        float t2;
        float t3;

        end = 0;
        nowFrame += step;
        if (!(nowFrame < path[nowKey].frameno + path[nowKey].framespan)) {
            nowKey++;
            if (nowKey >= keyNum) {
                nowKey = 0;
                nowFrame = 0;
                end = 1;
            }
        }

        t = (nowFrame - path[nowKey].frameno) / path[nowKey].framespan;
        t2 = t * t;
        t3 = t2 * t;
        return path[nowKey].d + (t3 * path[nowKey].a + t2 * path[nowKey].b + t * path[nowKey].c);
    }

    void PreCalc();
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_NSPLINE[sizeof(NSPLINE) == 0x18 ? 1 : -1];
#endif

class FIREFLY {
public:
    /* 0x000 */ ccStream* ccs;
    /* 0x004 */ ccEff* eff;
    /* 0x008 */ ccEff* blur[16];
    /* 0x048 */ float t;
    /* 0x04C */ int flag;
    /* 0x050 */ int anum;
    /* 0x054 */ int dist;
    /* 0x058 */ int sparkNum;
    /* 0x05C */ int blurNum;
    /* 0x060 */ int alpha;
    /* 0x064 */ int dirc;
    /* 0x068 */ int sleep;
    /* 0x06C */ int step;
    /* 0x070 */ int blurMax;
    /* 0x074 */ unsigned char hack;
#ifdef PC_PORT
    unsigned char pcBlurPat[16]; // hacked-field trail patterns, kept between ticks
#endif
    /* 0x080 */ sceVu0FVECTOR pos;
    /* 0x090 */ sceVu0FVECTOR base;
    /* 0x0A0 */ sceVu0FVECTOR oldPos;
    /* 0x0B0 */ sceVu0FVECTOR blurPos[16];
    /* 0x1B0 */ FIREFLY2* spark[6];
    /* 0x1C8 */ NSPLINE* pathX1;
    /* 0x1CC */ NSPLINE* pathY1;
    /* 0x1D0 */ NSPLINE* pathZ1;

    FIREFLY();
    ~FIREFLY();
    void SetBasePosition(float* p);
    void Init(ccStream* c, char* name, char* name2, int l);
    void Init(ccStream* c, int l);
    void Move();
    void Draw();
}; /* size 0x1E0 */
#ifndef PC_PORT
typedef char check_size_FIREFLY[sizeof(FIREFLY) == 0x1E0 ? 1 : -1];
#endif

// Square hill height patch: random-key splines by row, then column
class FRACTAL2 {
public:
    /* 0x00 */ int keyNum;
    /* 0x04 */ int nowFrame;
    /* 0x08 */ int nowKey;
    /* 0x0C */ int size;
    /* 0x10 */ int min;
    /* 0x14 */ int max;
    /* 0x18 */ float* height;
    /* 0x1C */ tagNSPLINEDATA* splineData;

    FRACTAL2(int len);
    ~FRACTAL2();
    float getHeight(int x, int y);
    void InitNaturalSpline(tagNSPLINEDATA* data);
    void Generate();
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_FRACTAL2[sizeof(FRACTAL2) == 0x20 ? 1 : -1];
#endif

class FIREFLY2 {
public:
    /* 0x000 */ int type;
    /* 0x004 */ ccStream* ccs;
    /* 0x008 */ ccEff* eff[5];
    /* 0x01C */ FIREFLY2* spark[3];
    /* 0x028 */ char effname[64];
    /* 0x070 */ sceVu0FVECTOR vec;
    /* 0x080 */ float t;
    /* 0x084 */ float speed;
    /* 0x088 */ float range;
    /* 0x08C */ int flag;
    /* 0x090 */ int anum;
    /* 0x094 */ int dist;
    /* 0x098 */ int sparkNum;
    /* 0x09C */ int isSpark;
    /* 0x0A0 */ int cnt;
    /* 0x0A4 */ int life;
    /* 0x0B0 */ sceVu0FVECTOR pos[5];
    /* 0x100 */ sceVu0FVECTOR base;
    /* 0x110 */ sceVu0FVECTOR ofs;

    FIREFLY2();
    ~FIREFLY2();
    void SetBasePosition(float* b);
    void SetBasePosition2(float* b);
    void Init(ccStream* c, char* name);
    void Init(ccStream* c, char* name, float* p, float* d);
    void Init(ccStream* c, char* name, float* p, float* d, int l);
    void SetDirc(float* v);
    void Move();
    void Draw();
}; /* size 0x120 */
#ifndef PC_PORT
typedef char check_size_FIREFLY2[sizeof(FIREFLY2) == 0x120 ? 1 : -1];
#endif

#endif
