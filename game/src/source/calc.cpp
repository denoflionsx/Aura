// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 752 after 87
#include "libvu0.h"
#include "math.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/player.h"
#include "system/system.h"

#define N 624
#define M 397
#define MATRIX_A 0x9908B0DF
#define UPPER_MASK 0x80000000
#define LOWER_MASK 0x7FFFFFFF
#define TEMPERING_MASK_B 0x9D2C5680
#define TEMPERING_MASK_C 0xEFC60000

static ulong mt[N];
static int mti = N + 1;

inline void sgenrand(ulong seed)
{
    int i;

    for (i = 0; i < N; i++) {
        mt[i] = seed & 0xFFFF0000;
        seed = 69069 * seed + 1;
        mt[i] |= (seed & 0xFFFF0000) >> 16;
        seed = 69069 * seed + 1;
    }

    mti = N;
}

static ulong genrand()
{
    ulong y;
    static ulong mag01[2] = { 0x0, MATRIX_A };
    int kk;

    if (mti >= N) {



        if (mti == N + 1) {

            sgenrand(0x1100);
        }
        for (kk = 0; kk < N - M; kk++) {
            y = (mt[kk] & UPPER_MASK) | (mt[kk + 1] & LOWER_MASK);
            mt[kk] = mt[kk + M] ^ (y >> 1) ^ mag01[y & 0x1];
        }
        for (; kk < N - 1; kk++) {
            y = (mt[kk] & UPPER_MASK) | (mt[kk + 1] & LOWER_MASK);
            mt[kk] = mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1];
        }
        y = (mt[N - 1] & UPPER_MASK) | (mt[0] & LOWER_MASK);
        mt[N - 1] = mt[M - 1] ^ (y >> 1) ^ mag01[y & 0x1];
        mti = 0;
    }
    y = mt[mti++];
    y ^= y >> 11;
    y ^= (y << 7) & TEMPERING_MASK_B;
    y ^= (y << 15) & TEMPERING_MASK_C;
    y ^= y >> 18;
    return y;
}

void ccInitRand()
{
    int i;

    sgenrand(0x1100);
    // Retail bug: parses as (i < count) & 0x1F
    for (i = 0; i < ccSys->count & 0x1F; i++) {
        ccRand();
        ccRandS();
    }
}

int ccRand()
{
    int rnd;

    rnd = genrand();
    return rnd;
}

float ccRandF()
{

    return (int)genrand() / 4294967296.0f;
}

float ccRandF(float sc)
{


    return sc * (ccRand() / 2147483648.0);
}

float ccRandF(float sc, float abs)
{
    float ret;

    ret = sc * (ccRand() / 2147483648.0);
    if (ret < 0.0f) {
        if (ret < -abs) {
            ret = -abs;
        }
    }
    else if (ret > abs) {
        ret = abs;
    }

    return ret;
}

static unsigned short lastRnd;

signed short ccRandS()
{
    lastRnd = (unsigned short)((lastRnd ^ 0x1100) - 0x6553) << 2 | (slong)((unsigned short)((lastRnd ^ 0x1100) - 0x6553) >> 14);
    return lastRnd;
}

float ccGetDirc0(float* pos0, float* pos1)
{
    struct S {
        signed short deg;
        float xx;
        float yy;
        float zz;
    };
    float dirc;
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    s->xx = pos1[0] - pos0[0];
    s->yy = pos1[1] - pos0[1];
    s->zz = atan2f(s->yy, s->xx);
    s->deg = RAD2DEG(s->zz);

    dirc = DEG2RAD(s->deg + 0x4000);


    ccSys->spadAdrs = (upointer)s;
    return dirc;
}

float ccGetDirc(float* pos0, float* pos1)
{
    struct S {
        float xx;
        float yy;
        float zz;
    };
    float dirc;
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    s->xx = pos1[0] - pos0[0];
    s->yy = pos1[1] - pos0[1];
    s->zz = atan2f(s->yy, s->xx);
    dirc = 1.5707964f + s->zz;

    if (dirc > 3.1415927f) {
        dirc -= 6.2831855f;
    }
    if (dirc < -3.1415927f) {
        dirc += 6.2831855f;
    }


    ccSys->spadAdrs = (upointer)s;
    return dirc;
}

float ccGetDist(float* pos0, float* pos1)
{
    struct S {
        float xx;
        float yy;
        sceVu0FVECTOR fv;
    };
    float dist;
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));








    sceVu0SubVector(s->fv, pos1, pos0);
    s->fv[2] = 0.0f;
    s->fv[3] = 1.0f;
    dist = sqrtf(sceVu0InnerProduct(s->fv, s->fv));



    ccSys->spadAdrs = (upointer)s;
    return dist;
}

float ccGetDist3D(float* pos0, float* pos1)
{
    struct S {
        float xx;
        float yy;
        float zz;
        sceVu0FVECTOR fv;
    };
    float dist;
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));








    sceVu0SubVector(s->fv, pos1, pos0);
    s->fv[3] = 1.0f;
    dist = sqrtf(sceVu0InnerProduct(s->fv, s->fv));



    ccSys->spadAdrs = (upointer)s;
    return dist;
}

signed short ccGetDircChg(short nd, short td, int param)
{
    slong d;
    slong hd;
    slong fd;
    slong ld;
    slong rd;
    if ((d = rd = td - nd) == 0) {
        return 0;
    }
    d &= 0xFFFF;



    d <<= 4;
    ld = d;
    fd = 0x100000;












    if (d > 0x80000) {
        d = fd - d;
        fd = 1;
    }
    else {
        fd = 0;
    }
    hd = d;
    float dt = PC_ActiveDt();
    if (dt != 1.0f) {
        int div = param & 0xFFFF;
        if (div > 0) {
            d = (slong)((float)(d >> 4) * PC_DampFactor(16.0f / (float)div, dt));
            if (d == 0 && PC_IsFixedTick()) {
                d = 1;
            }
        }
        if (d > 0x6000) {
            d = 0x6000;
        }
        return fd ? -d : d;
    }
    switch (param & 0xF0000) {
    case 0:


        d /= param & 0xFFFF;
        if (d == 0) {
            d = 1;
        }
        break;
    case 1:


        if (d < 0x400) {
            d = 0;
        }
        else {
            d /= param & 0xFFFF;
            if (d == 0) {
                d = 1;
            }
        }
        break;
    case 2:


        if (d < 0x400) {
            d >>= 4;
        }
        else {
            d /= param & 0xFFFF;
            if (d == 0) {
                d = 1;
            }
        }
        break;
    }








    if (d > 0x6000) {
        d = 0x6000;
    }



    if (fd) {
        d = -d;
    }


    return d;
}

float ccGetDircChgF(float nd, float td, int param)
{
    signed short deg0;
    signed short deg1;

    deg0 = RAD2DEG(nd);
    deg1 = RAD2DEG(td);
    deg0 = ccGetDircChg(deg0, deg1, param);

    return DEG2RAD(deg0);
}

void ccSetDirc(float* ndp, float td, int param)
{
    float nd;
    signed short deg0;
    signed short deg1;
    nd = *ndp;
    float dt = PC_ActiveDt();
    if (dt != 1.0f) {
        int div = param & 0xFFFF;
        float diff = td - nd;
        while (diff > 3.1415927f) {
            diff -= 6.2831855f;
        }
        while (diff < -3.1415927f) {
            diff += 6.2831855f;
        }
        float absd = diff < 0.0f ? -diff : diff;
        if (absd == 0.0f) {
            return;
        }
        const float kMaxStep = 0x6000 * 3.1415927f / 32768.0f;
        float step = 0.0f;
        if (div > 0) {
            step = absd * PC_DampFactor(16.0f / (float)div, dt);
            // At least one unit a frame, as the integer path's d = 1, so the turn arrives.
            const float kMinStep = dt * (3.1415927f / 32768.0f);
            if (step < kMinStep) {
                step = kMinStep;
            }
        }
        if (step > kMaxStep) {
            step = kMaxStep;
        }
        if (step >= absd) {
            nd = td;
            while (nd > 3.1415927f) {
                nd -= 6.2831855f;
            }
            while (nd < -3.1415927f) {
                nd += 6.2831855f;
            }
            *ndp = nd;
            return;
        }
        nd += (diff < 0.0f) ? -step : step;
        if (nd > 3.1415927f) {
            nd -= 6.2831855f;
        }
        if (nd < -3.1415927f) {
            nd += 6.2831855f;
        }
        *ndp = nd;
        return;
    }
    deg0 = RAD2DEG(nd);
    deg1 = RAD2DEG(td);

    deg0 = deg0 + ccGetDircChg(deg0, deg1, param);


    *ndp = DEG2RAD(deg0);
}

void ccSetRad(float* ndp, float td, float param)
{
    float d;
    float nd;
    float hd;
    float fd;
    float ld;
    float rd;
    int flg;

    hd = 3.1415927f;
    fd = 6.2831855f;
    ld = -3.1415927f;
    rd = 3.1415927f;
    nd = *ndp;






    if (param > 1.0f) {
        param = 1.0f;
    }
    if (param < -1.0f) {
        param = -1.0f;
    }


    if (param < 0.0f) {











        td += 3.1415927f;
        if (td > rd) {
            td -= 6.2831855f;
        }
        if (td < ld) {
            td += 6.2831855f;
        }
        param = -param;

        d = td - nd;

        if (d > hd) {
            d = fd - d;
            flg = 1;
        }
        else if (d < -hd) {
            d = fd + d;
            flg = 0;
        }
        else {
            flg = 0;
        }

        d *= PC_DampFactor(param, PC_ActiveDt());
        if (flg) {
            d = -d;
        }


        td = nd + d;
        if (td > rd) {
            td -= 6.2831855f;
        }
        if (td < ld) {
            td += 6.2831855f;
        }


        param = 1.0f;
    }



    if (nd < 0.0f) {
        nd += 6.2831855f;
    }
    if (td < 0.0f) {
        td += 6.2831855f;
    }






    d = td - nd;


    if (d != 0.0f) {


        if (d > hd) {

            d = fd - d;
            flg = 1;
        }
        else if (d < -hd) {

            d = fd + d;
            flg = 0;
        }
        else {
            flg = 0;
        }

        d *= PC_DampFactor(param, PC_ActiveDt());
        if (flg) {
            d = -d;
        }



        nd = *ndp + d;


        if (nd > rd) {
            nd -= 6.2831855f;
        }
        if (nd < ld) {
            nd += 6.2831855f;
        }

        *ndp = nd;
    }
}

void ccSetRadDisperse(float* nrp, float dsp)
{
    float nr;

    nr = *nrp;
    nr += ccRandF(dsp);
    if (nr > 3.1415927f) {
        nr -= 6.2831855f;
    }
    if (nr < -3.1415927f) {
        nr += 6.2831855f;
    }
    *nrp = nr;
}

void ccSetDist(float* ndp, float td, float param)
{
    float nd;
    float d;

    nd = *ndp;

    if (d = td - *ndp) {



        d *= PC_DampFactor(param, PC_ActiveDt());



        nd += d;
        *ndp = nd;
    }
}

float ccGetDircPL(float* pos)
{
    struct S {
        sceVu0FVECTOR fv;
    };
    float dirc;
    S* s;


    s = (S*)ccSpadAlloc(sizeof(S));


    ccTransPosW2P(s->fv, pos);

    s->fv[0] *= -1.0f;
    s->fv[1] *= -1.0f;
    s->fv[2] = 0.0f;



    dirc = 1.5707964f + atan2f(s->fv[1], s->fv[0]);

    if (dirc > 3.1415927f) {
        dirc -= 6.2831855f;
    }
    if (dirc < -3.1415927f) {
        dirc += 6.2831855f;
    }


    ccSys->spadAdrs = (upointer)s;
    return dirc;
}

int ccCheckCameraDeg(float* pos, short pdeg)
{
    struct S {
        sceVu0FVECTOR pos;
        sceVu0FVECTOR camPos;
        sceVu0FVECTOR viewPos;
        float deg;
        float degCam;
        signed short deg2;
        signed short degCam2;
        signed short cdeg;
    };
    int ret;
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0CopyVector(s->pos, pos);

    sceVu0CopyVector(s->camPos, activeCamPtr->pos);
    sceVu0CopyVector(s->viewPos, activeCamPtr->view);




    ccTransPosW2P(s->camPos, s->camPos);
    ccTransPosW2P(s->viewPos, s->viewPos);
    ccTransPosW2P(s->pos, pos);



    s->deg = atan2f(s->pos[1] - s->camPos[1], s->pos[0] - s->camPos[0]);



    s->deg2 = RAD2DEG(s->deg);


    s->degCam = atan2f(s->viewPos[1] - s->camPos[1], s->viewPos[0] - s->camPos[0]);


    s->degCam2 = RAD2DEG(s->degCam);


    s->cdeg = pdeg + (s->deg2 - s->degCam2);


    if (s->cdeg > 0 && s->cdeg < pdeg * 2) {
        ret = 1;
    }
    else {
        ret = 0;
    }


    ccSys->spadAdrs = (upointer)s;
    return ret;
}

float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans)
{
    int near = 0;
    return ccGetCameraTransparency(pos, lw, lh, farDist, farTrans, near);
}

float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans, int& near)
{
    struct S {
        sceVu0FVECTOR pos;
        sceVu0FVECTOR camPos;
        float dd;
        float dist;
        float dist0;
        float dist1;
    };
    float trans;
    S s0;
    S* s;
    signed short d;
    s = &s0;

    ccTransPosW2P(s->pos, pos);
    ccTransPosW2P(s->camPos, activeCamPtr->pos);

    s->dd = ccGetDist3D(s->pos, s->camPos);


    d = activeCamPtr->deg[1];
    s->dist0 = 0x2000 - d;
    s->dist0 /= 8192.0f;
    s->dist1 = 1.0f - s->dist0;
    s->dist = lw * s->dist0 + lh * s->dist1;
    if (s->dist < 180.0f) {
        s->dist = 180.0f;
    }

    s->dist1 = 1.25f * s->dist;
    if (near == 0 && s->dd < s->dist1) {
        near = 1;
        s->dist0 = 0.8f * s->dist;
        if (s->dd - s->dist0 <= 0.0f) {

            return 0.0f;
        }
        trans = (s->dd - s->dist0) / (s->dist1 - s->dist0);
    }
    else if (farDist > 0.0f && s->dd > farDist) {
        near = 0;
        s->dist0 = s->dd - farDist;
        if (s->dist0 > farTrans) {

            return 0.0f;
        }
        trans = (farTrans - s->dist0) / farTrans;
    }
    else {
        near = 0;
        trans = 1.0f;
    }

    return trans;
}

// MWCC emits out-of-line copies for the angle conversions used by other files.
#ifdef __MWERKS__
inline short RAD2DEG(float r);
inline float DEG2RAD(short d);
#endif

// FAKEMATCH
signed short RAD2DEG(float r)
{
    volatile signed short result;

    float t;

    t = 32768.0f * (3.1415927f + r) / 3.1415927f - 32768.0f;
    result = t;

    return result;
}

// FAKEMATCH
float DEG2RAD(short d)
{
    volatile signed short t;

    float result;

    t = d;
    result = 3.1415927f * t / 32768.0f;
    return result;
}

// FAKEMATCH
static void DroppedCopy(float* p)
{
    struct S {
        sceVu0FVECTOR fv;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0CopyVector(s->fv, p);
    ccSys->spadAdrs = (upointer)s;
}
