#include "libvu0.h"
#include "math.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/player.h"
#include "system/system.h"
#include <algorithm>
#include <iterator>

namespace {

constexpr float kPiF = 3.14159265358979323846f;
constexpr float kRadToShortScale = 32768.0f / kPiF;
constexpr float kShortToRadScale = kPiF / 32768.0f;

} // namespace

#define N 624
#define M 397
#define MATRIX_A 0x9908B0DF
#define UPPER_MASK 0x80000000
#define LOWER_MASK 0x7FFFFFFF
#define TEMPERING_MASK_B 0x9D2C5680
#define TEMPERING_MASK_C 0xEFC60000

static u32 mt[N];
static int mti = N + 1;

static void sgenrand(u32 seed)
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

static u32 genrand()
{
    u32 y;
    static constexpr u32 mag01[2] = {0, MATRIX_A};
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
    for (i = 0; i < static_cast<int>((ccSys->count & 0x1F)); i++) {
        ccRand();
        ccRandS();
    }
}

void PC_OracleCcRand(int r); // port/game/oracle.cpp: an enemy tick's draws, for its "think" record
int ccRand()
{
    int rnd;

    rnd = genrand();
    PC_OracleCcRand(rnd);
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
    unsigned short rnd = lastRnd ^ 0x1100;

    rnd -= 0x6553;
    lastRnd = rnd << 2 | (slong)(rnd >> 14);
    return lastRnd;
}

float ccGetDirc0(float* from, float* to)
{
    const s16 angle = RAD2DEG(atan2f(to[1] - from[1], to[0] - from[0]));
    return DEG2RAD(angle + 0x4000);
}

float ccGetDirc(float* from, float* to)
{
    float direction = 1.5707964f + atan2f(to[1] - from[1], to[0] - from[0]);
    if (direction > kPiF) {
        direction -= 2.0f * kPiF;
    }
    if (direction < -kPiF) {
        direction += 2.0f * kPiF;
    }
    return direction;
}

float ccGetDist(float* from, float* to)
{
    sceVu0FVECTOR delta;
    sceVu0SubVector(delta, to, from);
    delta[2] = 0.0f;
    delta[3] = 1.0f;
    return sqrtf(sceVu0InnerProduct(delta, delta));
}

float ccGetDist3D(float* from, float* to)
{
    sceVu0FVECTOR delta;
    sceVu0SubVector(delta, to, from);
    delta[3] = 1.0f;
    return sqrtf(sceVu0InnerProduct(delta, delta));
}

signed short ccGetDircChg(short nd, short td, int param)
{
    slong d;
    slong fd;
    slong rd;
    if ((d = rd = td - nd) == 0) {
        return 0;
    }
    d &= 0xFFFF;

    d <<= 4;
    fd = 0x100000;

    if (d > 0x80000) {
        d = fd - d;
        fd = 1;
    }
    else {
        fd = 0;
    }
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

    deg0 += ccGetDircChg(deg0, deg1, param);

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

    if ((d = td - *ndp) != 0.0f) {
        d *= PC_DampFactor(param, PC_ActiveDt());

        nd += d;
        *ndp = nd;
    }
}

float ccGetDircPL(float* pos)
{
    sceVu0FVECTOR relative;
    ccTransPosW2P(relative, pos);
    float direction = 1.5707964f + atan2f(-relative[1], -relative[0]);
    if (direction > kPiF) {
        direction -= 2.0f * kPiF;
    }
    if (direction < -kPiF) {
        direction += 2.0f * kPiF;
    }
    return direction;
}

int ccCheckCameraDeg(float* pos, short range)
{
    sceVu0FVECTOR camera_pos;
    sceVu0FVECTOR view_pos;
    sceVu0FVECTOR target_pos;
    ccTransPosW2P(camera_pos, activeCamPtr->pos);
    ccTransPosW2P(view_pos, activeCamPtr->view);
    ccTransPosW2P(target_pos, pos);

    const s16 target = RAD2DEG(atan2f(target_pos[1] - camera_pos[1], target_pos[0] - camera_pos[0]));
    const s16 view = RAD2DEG(atan2f(view_pos[1] - camera_pos[1], view_pos[0] - camera_pos[0]));
    const s16 angle = range + target - view;
    return angle > 0 && angle < range * 2;
}

float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans)
{
    int near = 0;
    return ccGetCameraTransparency(pos, lw, lh, farDist, farTrans, near);
}

float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans, int& near)
{
    sceVu0FVECTOR player_pos;
    sceVu0FVECTOR camera_pos;
    ccTransPosW2P(player_pos, pos);
    ccTransPosW2P(camera_pos, activeCamPtr->pos);

    const float distance = ccGetDist3D(player_pos, camera_pos);
    const float width_weight = (0x2000 - activeCamPtr->deg[1]) / 8192.0f;
    const float limit = std::max(180.0f, lw * width_weight + lh * (1.0f - width_weight));
    const float fade_start = 0.8f * limit;
    const float fade_end = 1.25f * limit;

    if (!near && distance < fade_end) {
        near = 1;
        return std::max(0.0f, distance - fade_start) / (fade_end - fade_start);
    }
    near = 0;
    if (farDist > 0.0f && distance > farDist) {
        const float delta = distance - farDist;
        return delta > farTrans ? 0.0f : (farTrans - delta) / farTrans;
    }
    return 1.0f;
}

signed short RAD2DEG(float r)
{
    return static_cast<s16>(static_cast<s32>(r * kRadToShortScale));
}

float DEG2RAD(short d)
{
    return static_cast<float>(d) * kShortToRadScale;
}
