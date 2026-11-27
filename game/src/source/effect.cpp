// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1013 after 213
#pragma name_counter 1130 after 319
#pragma name_counter 1226 after 387
#pragma name_counter 1383 after 505
#pragma name_counter 900213 after 572
#pragma name_counter 1450 after 579
#pragma name_counter 1616 after 689
#pragma name_counter 900220 after 883
#pragma name_counter 1810 after 892
#pragma name_counter 1881 after 962
#pragma name_counter 2357 after 1436
#pragma name_counter 900229 after 1663
#pragma name_counter 2584 after 1670
#pragma name_counter 3115 after 2090
#pragma name_counter 3408 after 2358
#pragma name_counter 3494 after 2420
#pragma name_counter 3524 after 2448
#pragma name_counter 3555 after 2476
#pragma name_counter 3610 after 2516
#pragma name_counter 3966 after 2775
#pragma name_counter 6449 after 4648
#pragma name_counter 6651 after 4834
#include "source/effect.h"
#include "cchalt.h"
#include "libvu0.h"
#include "portability.h"
#include "source/common.h"
#include "math.h"
#include "stdlib.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/particle.h"
#include "source/sndlib.h"
#include "source/hit.h"
#include "source/world_man.h"
#include "system/syslayer.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/mother.h"
#include "source/skillparam.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/entctrl.h"
#include "source/gamectrl.h"
#include "system/libhit.h"
#include "source/player.h"
#include "source/effect2.h"
#include "source/vector.h"
#include "source/skill.h"
#ifdef PC_PORT
#include "pc_hud.h"
#endif

class THUNDER_T;

class ccEffTimeTbl {
public:
    /* 0x0 */ signed char time;
    /* 0x1 */ signed char param;
}; /* size 0x2 */

class ccEffect2 {
public:
    /* 0x00 bit 0 */ unsigned char endFlag : 1;
    /* 0x02 */ signed short id;
    /* 0x04 */ signed short status;
    /* 0x06 */ signed short lifeTime;
    /* 0x08 */ signed short age;
    /* 0x0A */ signed short cnt;
    /* 0x0C */ ccChar* targetPtr;
    /* 0x10 */ void* effPtr;

    void InitEffect(int effectID);
    void Main();
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_ccEffect2[sizeof(ccEffect2) == 0x14 ? 1 : -1];
#endif

class ccEffectTbl {
public:
    /* 0x0 */ char* ccs;
    /* 0x4 */ char* anm;
    /* 0x8 */ int type;
}; /* size 0xC */

static inline void OverrideEffectLayer(ccEffect* eff, ccLayer* layerPtr)
{
    if (layerPtr) {
        eff->layer = layerPtr;
    }
}

class ccEffectCtrl {
public:
    /* 0x000 */ ccEffect* eff;
    /* 0x004 */ ccEffect2* eff2;
    /* 0x008 */ signed int strFlag;
    /* 0x00C */ void* adrs[173];

    ccEffectCtrl(int sw);
    ~ccEffectCtrl();
    void Main();
    void MainStr();

    ccEffect* NewEffect(int e, int sw)
    {
        int i;
        ccEffect* ep = 0;

        for (i = 0; i < 500; i++) {
            if (!eff[i].status) {
                ep = &eff[i];
                ep->InitEffect(e, sw);
                break;
            }
        }

        return ep;
    }

    ccEffect2* NewEffect2(int e)
    {
        int i;
        ccEffect2* ep = 0;

        for (i = 0; i < 100; i++) {
            if (!eff2[i].status) {
                ep = &eff2[i];
                ep->InitEffect(e);
                break;
            }
        }

        return ep;
    }

    ccEffect* NewEffectStr(int e, ccLayer* layerPtr)
    {
        int i;
        ccEffect* ep = 0;

        for (i = 0; i < 50; i++) {
            if (!eff[i].status) {
                ep = &eff[i];
                ep->InitEffect(e, 1);
                OverrideEffectLayer(ep, layerPtr);
                break;
            }
        }

        return ep;
    }
}; /* size 0x2C0 */
#ifndef PC_PORT
typedef char check_size_ccEffectCtrl[sizeof(ccEffectCtrl) == 0x2C0 ? 1 : -1];
#endif

int strEffectStopFlag;

static inline void SetEffClut(void* eff, ccClutChunk* clut)
{
    static_cast<ccEff*>(eff)->tex.clutChunk = clut;
}

static inline ccEff* TexOf(ccEffect* e)
{
    return static_cast<ccEff*>(e->effPtr);
}

static inline void SetOffset(ccEffect* e, float* o)
{
    sceVu0CopyVector(e->offset, o);
}

static inline void SetTarget(ccEffect* e, ccChar* c)
{
    e->targetPtr = c;
    e->targetPtr->GetPos(e->posT);
}

static sceVu0FVECTOR oneVector = { 1.0f, 1.0f, 1.0f, 0.0f };
static ccEffectCtrl* effc;
static ccEffect effWork[500];
static ccEffect2 effWork2[100];
static ccClutChunk* WoodClt1;
static ccClutChunk* WoodClt2;
static ccAnmChunk* effTCDrillNut;
static ccAnmChunk* effTCDrillAct;
static ccStream* effTCDrillCcs;
static ccEffectCtrl* effcStr;
static ccEffect effStrWork[50];
ccLayer* effSBL;
static unsigned int effectSerialNum;

static inline ccEffect* AllocEffect(int e)
{
    ccEffect* ep = 0;
    ccEffectCtrl* cp = effc;

    for (int i = 0; i < 500; i++) {
        if (!cp->eff[i].status) {
            ep = &cp->eff[i];
            ep->InitEffect(e, 0);
            break;
        }
    }

    return ep;
}

ccEffectTbl effectTbl[173] = {
    { "particle", "ANM_x300", 1 },
    { "particle", "CMP_x403", 0 },
    { "particle", "EFF_x035", 2 },
    { "particle", "CMP_x032", 0 },
    { 0, 0, 6 },
    { "particle", "CMP_x100", 0 },
    { "particle", "CMP_x300", 0 },
    { "particle", "CMP_x037", 0 },
    { "particle", "CMP_x038", 0 },
    { "particle", "CMP_x013a", 0 },
    { "particle", "CMP_x013b", 0 },
    { "particle", "CMP_x013c", 0 },
    { "drain", "ANM_xdhdref0", 1 },
    { "drain", "ANM_xdhdref1", 1 },
    { "drain", "ANM_xdhdref2", 1 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "drain", "ANM_xdhpros0", 1 },
    { "drain", "ANM_xdhprom0", 1 },
    { "drain", "ANM_xdhprol0", 1 },
    { "drain", "ANM_xdhpros1", 1 },
    { "drain", "ANM_xdhprom1", 1 },
    { "drain", "ANM_xdhprol1", 1 },
    { "particle", "CMP_x036a", 0 },
    { "particle", "CMP_x036b", 0 },
    { "particle", "CMP_x036c", 0 },
    { "particle", "CMP_x036d", 0 },
    { "particle", "CMP_x101a", 0 },
    { "particle", "CMP_x101b", 0 },
    { "particle", "CMP_x101c", 0 },
    { "particle", "CMP_x101d", 0 },
    { "particle", "CMP_x201a", 0 },
    { "particle", "CMP_x201b", 0 },
    { "particle", "CMP_x201c", 0 },
    { "particle", "CMP_x201d", 0 },
    { "particle", "CMP_x401a_1", 0 },
    { "particle", "CMP_x401b_1", 0 },
    { "particle", "CMP_x401c_1", 0 },
    { "particle", "CMP_x401d_1", 0 },
    { "particle", "CMP_x601", 0 },
    { "particle", "CMP_x102a", 0 },
    { "particle", "CMP_x102b", 0 },
    { "particle", "CMP_x102c", 0 },
    { "particle", "CMP_x102d", 0 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x402", 2 },
    { "particle", "EFF_x009", 4 },
    { "particle", "EFF_x002", 4 },
    { "particle", "EFF_x002", 4 },
    { "particle", "EFF_x002", 4 },
    { "particle", "EFF_x002", 4 },
    { "particle", "CMP_x030", 0 },
    { "x104", "ANM_x104", 1 },
    { "x204", "ANM_x204", 1 },
    { "x304", "ANM_x304", 1 },
    { "x404", "ANM_x404", 1 },
    { "x504", "ANM_x504", 1 },
    { "x604", "ANM_x604", 1 },
    { "x704", "ANM_x704", 1 },
    { "particle", "CMP_x042", 0 },
    { "particle", "CMP_x041", 0 },
    { "particle", "CMP_x102a", 0 },
    { "particle", "CMP_x102b", 0 },
    { "particle", "CMP_x102c", 0 },
    { "particle", "CMP_x102d", 0 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x010", 3 },
    { "particle", "EFF_x402", 2 },
    { "particle", "EFF_x011", 3 },
    { "particle", "EFF_x029", 4 },
    { "particle", "EFF_x018", 2 },
    { "particle", "CMP_x030", 0 },
    { "particle", "CMP_x042", 0 },
    { "particle", "CMP_x041", 0 },
    { "particle", "CMP_x038", 0 },
    { "particle", "CMP_x033", 0 },
    { "particle", "CMP_x030", 0 },
    { "particle", "EFF_x047", 2 },
    { "particle", "EFF_x003", 2 },
    { "particle", "CMP_x102d", 0 },
    { "particle", "CMP_x604", 0 },
    { "particle", "CMP_x033", 0 },
    { "particle", "CMP_x042", 0 },
    { "particle", "CMP_x041", 0 },
    { "particle", "CMP_x102a", 0 },
    { "particle", "CMP_x102b", 0 },
    { "particle", "CMP_x102c", 0 },
    { "particle", "CMP_x102d", 0 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x008", 4 },
    { "particle", "EFF_x402", 2 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x008", 4 },
    { "particle", "CMP_x403", 0 },
    { "particle", "CMP_x403", 0 },
    { "particle", "CMP_x403", 0 },
    { "particle", "CMP_x403", 0 },
    { "particle", "ANM_x502", 1 },
    { "particle", "CMP_x604", 0 },
    { "particle", "CMP_x042", 0 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x009", 4 },
    { "particle", "EFF_x009", 4 },
    { "particle", "EFF_x007", 3 },
    { "particle", "EFF_x029", 2 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x008", 4 },
    { "particle", "EFF_x402", 2 },
    { "particle", "ANM_x502", 1 },
    { "particle", "EFF_x029", 2 },
    { "particle", "CMP_x060", 0 },
    { "particle", "CMP_x037", 0 },
    { "particle", "EFF_x000", 2 },
    { "particle", "EFF_x002", 4 },
    { "particle", "CMP_x102a", 0 },
    { "particle", "CMP_x102b", 0 },
    { "particle", "CMP_x102c", 0 },
    { "particle", "CMP_x102d", 0 },
    { "particle", "CMP_xgbegg2a", 0 },
    { "particle", "CMP_xgbegg2b", 0 },
    { "particle", "CMP_xgbegg2c", 0 },
    { "particle", "CMP_xgbegg2d", 0 },
    { "particle", "CMP_xgbpot2a", 0 },
    { "particle", "CMP_xgbpot2b", 0 },
    { "particle", "CMP_xgbpot2c", 0 },
    { "particle", "CMP_xgbpot2d", 0 },
    { "particle", "CMP_xgbske2a", 0 },
    { "particle", "CMP_xgbske2b", 0 },
    { "particle", "CMP_xgbske2c", 0 },
    { "particle", "CMP_xgbske2d", 0 },
    { "particle", "EFF_x055", 2 },
    { "particle", "EFF_x056", 2 },
    { "particle", "EFF_x057", 2 },
    { "particle", "EFF_x058", 2 },
    { "particle", "EFF_x059", 2 },
    { "particle", "CMP_x202a", 0 },
    { "particle", "CMP_x202b", 0 },
    { "particle", "CMP_x202c", 0 },
    { "particle", "CMP_x202d", 0 },
    { "particle", "EFF_x009", 4 },
    { "particle", "EFF_x009", 4 },
    { "particle", "EFF_x007", 3 },
    { "particle", "EFF_x029", 2 },
    { "particle", "EFF_x018", 2 },
    { "x706", "ANM_x706", 1 },
    { "x705", "ANM_x705", 1 },
    { "particle", "EFF_x701", 2 },
    { "particle", "EFF_x702", 2 },
    { 0, 0, 6 },
    { "particle", "EFF_x061", 2 },
    { "particle", "ANM_x071", 1 },
    { "particle", "CMP_x037", 0 },
    { "particle", "CMP_x707", 0 },
};
ccEffectTbl effectTbl2[4] = {
    { 0, 0, 6 },
    { 0, 0, 6 },
    { 0, 0, 6 },
    { "particle", "CMP_x032", 0 },
};
ccEffectTbl effectStrTbl[4] = {
    { "particle", "EFF_x007", 3 },
    { "particle", "CMP_x037", 0 },
    { "particle", "CMP_x032", 0 },
    { 0, 0, 6 },
};
// Unused; retail's link dropped them
static ccFileList effectFileList[12];
static ccFileList effectFileList2[12];
ccParticleForceFieldParam ccpffpSmoke1 = { 1, 0, 6, 0, 0.0f, { 0.5f, 20.0f, 900.0f, 1.0f } };
ccParticleForceFieldParam ccpffpSmoke2 = { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, -0.02f, 1.0f } };
ccParticleForceFieldParam ccpffpSmoke3 = { 1, 0, 11, 0xFFD0, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } };
ccParticleForceFieldParam ccpffpSmoke4 = { 1, 0, 11, 0xFF80, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } };
ccParticleForceFieldParam skillTornadeSmokePFF1[4] = {
    { 0, 0, 0, 0, 0.0f, { 0.0f, 0.0f, 18.0f, 1.0f } },
    { 0, 0, 0, 0, 0.0f, { 0.0f, 0.0f, 20.0f, 1.0f } },
    { 0, 0, 0, 0, 0.0f, { 0.0f, 0.0f, 22.0f, 1.0f } },
    { 0, 0, 0, 0, 0.0f, { 0.0f, 0.0f, 24.0f, 1.0f } },
};
ccParticleForceFieldParam skillTornadeSmokePFF2[4] = {
    { 0, 0, 2, 0x400, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 0, 0, 2, 0x440, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 0, 0, 2, 0x480, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 0, 0, 2, 0x4C0, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};
ccParticleForceFieldParam skillTornadeSmokePFF3[4] = {
    { 1, 0, 6, 0, 0.0f, { 1.0f, 6.0f, 20.0f, 1.0f } },
    { 1, 0, 6, 0, 0.0f, { 1.5f, 6.5f, 20.0f, 1.0f } },
    { 1, 0, 6, 0, 0.0f, { 2.0f, 7.0f, 20.0f, 1.0f } },
    { 1, 0, 6, 0, 0.0f, { 2.5f, 7.5f, 20.0f, 1.0f } },
};
ccEffThunderData skillThunderEff = { 1.5707964f, 0.3926991f, 2.0f, 2.0f, 0, 0, { 25.0f, 25.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
ccEffThunderData skillThunderEff2 = { 1.5707964f, 0.3926991f, 2.0f, 2.0f, 0, 0, { 50.0f, 50.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
ccEffTimeTbl tt10Tbl[8] = { { 0, 1 }, { 4, 1 }, { 8, 1 }, { 12, 1 }, { 16, 1 }, { 20, 1 }, { 24, 1 }, { 28, 1 } };
ccEffTimeTbl tt20Tbl[10] = { { 0, 1 }, { 4, 1 }, { 8, 1 }, { 12, 1 }, { 14, 1 }, { 16, 1 }, { 18, 1 }, { 20, 1 }, { 24, 1 }, { 28, 1 } };
ccEffTimeTbl tt30Tbl[12] = { { 0, 1 }, { 4, 1 }, { 8, 1 }, { 10, 1 }, { 12, 1 }, { 14, 1 }, { 15, 1 }, { 16, 1 }, { 18, 1 }, { 20, 1 }, { 24, 1 }, { 28, 1 } };
ccEffTimeTbl tt40Tbl[14] = { { 0, 1 },  { 4, 1 },  { 8, 1 },  { 12, 1 }, { 16, 1 }, { 17, 1 }, { 18, 1 },
                             { 19, 1 }, { 20, 1 }, { 21, 1 }, { 22, 1 }, { 23, 1 }, { 24, 1 }, { 28, 1 } };
ccEffTimeTbl* tornadeThunderTbl[16] = {
    tt10Tbl, tt10Tbl, tt10Tbl, tt10Tbl, tt20Tbl, tt20Tbl, tt20Tbl, tt20Tbl, tt30Tbl, tt30Tbl, tt30Tbl, tt30Tbl, tt40Tbl, tt40Tbl, tt40Tbl, tt40Tbl,
};
int tableAbilityUpS1[7] = { 107, 0, 102, 104, 103, 105, 106 };
int tableAbilityUpS2[7] = { 202, 198, 199, 43, 200, 201, 203 };
int tableAbilityUpS3[7] = { 123, 2, 120, 119, 121, 122, 123 };
int tableAbilityUpS4[7] = { 136, 5, 135, 137, 136, 138, 136 };
int tableAbilityDownS1[7] = { 107, 0, 102, 104, 103, 105, 106 };
int tableAbilityDownS2[7] = { 114, 110, 111, 112, 114, 113, 1 };
int tableAbilityDownS3[7] = { 202, 198, 199, 43, 200, 201, 203 };
ccClutChunk* hitMarkStrClut;
ccClutChunk* hitRingStrClut1;
ccClutChunk* hitRingStrClut2;
ccChar* effAttributeGuardEntry[20];
ccParticleForceField ccpfSmoke1(0);
ccParticleForceField ccpfSmoke2(0);
ccParticleForceField ccpfSmoke3(0);
ccParticleForceField ccpfSmoke4(0);
ccParticleGenerator ccpgSmoke(0, 0, 0, 0, 0);
ccParticleGenerator ccpgPawSmoke(0, 0, 0, 0, 0);
ccParticleForceFieldParam hitPhotonDummyF1 = { 1, 0, 1, 0, 0.0f, { -0.2f, 0.0f, 0.0f, 1.0f } };
ccParticleForceFieldParam hitPhotonDummyF2 = { 1, 0, 6, 0, 0.0f, { 4.0f, 1.0f, 30.0f, 1.0f } };
ccParticleGenerator hitPhotonDummyG(0, 0, 0, 0, 0);
ccParticleGenerator hitPhotonDummyStrG(0, 0, 0, 0, 0);

void ccSetQuaternion(float* q, float* v, float w)
{
    sceVu0FVECTOR t;

    sceVu0ScaleVector(t, v, sin(0.5f * w));
    t[3] = cos(0.5f * w);
    sceVu0CopyVector(q, t);
}

const int QX = 0;
const int QY = 1;
const int QZ = 2;
const int QW = 3;

// Commas keep it within the 14-statement auto-inline limit
void ccQuaternionToMatrix(sceVu0FVECTOR* m, float* q)
{
    float norm;
    float s;
    float xx;
    float yy;
    float zz;
    float xy;
    float xz;
    float yz;
    float wx;
    float wy;
    float wz;

    norm = q[QX] * q[QX] + q[QY] * q[QY] + q[QZ] * q[QZ] + q[QW] * q[QW];
    s = (norm > 0.0f) ? 2.0f / norm : 0.0f;
    xx = s * (q[QX] * q[QX]), yy = s * (q[QY] * q[QY]), zz = s * (q[QZ] * q[QZ]);
    xy = s * (q[QX] * q[QY]), xz = s * (q[QX] * q[QZ]), yz = s * (q[QY] * q[QZ]);
    wx = s * (q[QW] * q[QX]), wy = s * (q[QW] * q[QY]), wz = s * (q[QW] * q[QZ]);
    sceVu0UnitMatrix(m);
    m[0][0] = 1.0f - (yy + zz), m[1][0] = xy + wz, m[2][0] = xz - wy;
    m[0][1] = xy - wz, m[1][1] = 1.0f - (xx + zz), m[2][1] = yz + wx;
    m[0][2] = xz + wy, m[1][2] = yz - wx, m[2][2] = 1.0f - (xx + yy);
}

// Shortest-arc rotation from a to b
static inline void ccQuaternionArc(float* q, float* a, float* b)
{
    float axis[4];
    float d;
    float f;

    ClearVector(q);
    sceVu0OuterProduct(axis, a, b);
    d = sceVu0InnerProduct(a, b);
    f = sqrtf(2.0f * (1.0f + d));
    if (f == 0.0f) {
        q[2] = 1.0f;
        ccSetQuaternion(q, q, DEG2RAD(0x7FFF));
    }
    else {
        float r = 1.0f / f;

        q[0] = axis[0] * r;
        q[1] = axis[1] * r;
        q[2] = axis[2] * r;
        q[3] = 0.5f * f;
    }
}

static inline float ccQuaternionAngle(float* q)
{
    return 2.0f * acosf(q[3]);
}

static inline void ccQuaternionAxis(float* v, float* q)
{
    float t[4];

    sceVu0ScaleVectorXYZ(t, q, 1.0f / sinf(acosf(q[3])));
    t[3] = 1.0f;
    sceVu0CopyVector(v, t);
}

// FAKEMATCH: the original placement of this effect helper is unknown.
static int PawSmoke(float* pos, float* speed, float scale, int life, int id, unsigned short f_in, unsigned short f_out)
{
    ccParticle* pp;
    int rn;

    rn = rand() >> 3;
    pp = ccParticleSetup(id, pos, life - 0.5f * life * (rn % 101) / 100.0f, 0, &ccpgPawSmoke);
    if (pp) {
        sceVu0CopyVector(pp->velocity, speed);
        pp->speed = fabs(sqrtf(sceVu0InnerProduct(pp->velocity, pp->velocity)));
        pp->scale[0] = pp->scale[1] = pp->size = scale;
        pp->fadeInD = f_in;
        pp->fadeOutD = f_out;
        pp->rotate[3] = (rn >> 3) & 0xFFF0;
        return 1;
    }

    return 0;
}

void ccThEffect(void* data)
{
    ccTscb* tsm;
    ccEffectElementManager* elmMngr = ccEffectElementManager::GetInstance();
    tsm = (ccTscb*)data;
    effc = new ccEffectCtrl(0);


    tsm->name = "EFFECT";
    SetDeleteFunc(tsm, ccThEffectDelete, 0);
    for (;;) {




















        tsm->Breath(1);

        effc->Main();
        elmMngr->Main();
    }
}

void ccThEffectDelete(void*)
{













    delete effc;
    if (ccEffectElementManager::m_instance) {
        delete ccEffectElementManager::m_instance;
    }
    ccEffectElementManager::m_instance = 0;
}

void ccThEffectStr(void* data)
{

    ccTscb* tsm;

    effcStr = new ccEffectCtrl(1);
    tsm = (ccTscb*)data;

    tsm->name = "EFFECT(STR)";
    SetDeleteFunc(tsm, ccThEffectStrDelete, 0);
    for (;;) {

        tsm->Breath(1);

        if (!strEffectStopFlag) {
            effcStr->MainStr();
        }
    }
}

void ccThEffectStrDelete(void*)
{

    delete effcStr;
}

ccEffectCtrl::ccEffectCtrl(int sw)
{
    int i;
    int j;
    ccStream* ccs;
    ccEffectTbl* et;

    strFlag = sw;


    if (strFlag) {
        et = effectStrTbl;


        for (i = 0; i < 3; i++) {
            if (et[i].type != 6) {
                ccs = ccStream::GetCCSAdrs(et[i].ccs);
                adrs[i] = ccs->GetChunkAdrsF(et[i].anm, 0);
            }
        }


        eff = effStrWork;
        for (i = 0; i < 50; i++) {
            eff[i].status = 0;
            eff[i].effPtr = 0;
            eff[i].layer = 0;
        }

        ccs = ccStream::GetCCSAdrs(et[0].ccs);
        hitMarkStrClut = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_x007c1", 0);
        ccs = ccStream::GetCCSAdrs(et[1].ccs);
        hitRingStrClut1 = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_x037", 0);
        hitRingStrClut2 = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_x037c1", 0);


        eff2 = 0;
    }
    else {
        if (!game->area) {
            et = effectTbl2;
            j = 4;
        }
        else {
            et = effectTbl;
            j = 173;
        }

        for (i = 0; i < j; i++) {
            if (et[i].type != 6) {
                ccs = ccStream::GetCCSAdrs(et[i].ccs);
                adrs[i] = ccs->GetChunkAdrsF(et[i].anm, 0);
            }
        }

        if (game->area) {
            ccs = ccStream::GetCCSAdrs(et[25].ccs);
            WoodClt1 = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_x036", 0);
            WoodClt2 = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_x036c1", 0);

            ccs = ccStream::GetCCSAdrs("x703");
            effTCDrillCcs = ccs;
            effTCDrillNut = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_x703nut0", 0);
            effTCDrillAct = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_x703atc0", 0);
        }


        eff = effWork;
        for (i = 0; i < 500; i++) {
            eff[i].status = 0;
            eff[i].effPtr = 0;
        }


        eff2 = effWork2;
        for (i = 0; i < 100; i++) {
            eff2[i].status = 0;
            eff2[i].effPtr = 0;
        }


        for (i = 0; i < 20; i++) {
            effAttributeGuardEntry[i] = 0;
        }


        effSBL = new ccLayer(60, sysLayer.view);
        effSBL->view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);
    }


    ccpfSmoke1.param = &ccpffpSmoke1;
    ccpfSmoke2.param = &ccpffpSmoke2;
    ccpfSmoke3.param = &ccpffpSmoke3;
    ccpfSmoke4.param = &ccpffpSmoke4;

    ccpgSmoke.ff[0] = &ccpfSmoke1;
    ccpgSmoke.ff[1] = &ccpfSmoke2;
    ccpgSmoke.ff[2] = &ccpfSmoke3;

    ccpgPawSmoke.ff[0] = &ccpfSmoke1;
    ccpgPawSmoke.ff[1] = &ccpfSmoke2;
    ccpgPawSmoke.ff[2] = &ccpfSmoke4;



    if (strFlag) {
        hitPhotonDummyStrG.ff[0] = new ccParticleForceField(&hitPhotonDummyF1);
        hitPhotonDummyStrG.ff[1] = new ccParticleForceField(&hitPhotonDummyF2);
    }
    else {
        hitPhotonDummyG.ff[0] = new ccParticleForceField(&hitPhotonDummyF1);
        hitPhotonDummyG.ff[1] = new ccParticleForceField(&hitPhotonDummyF2);
    }
}

ccEffectCtrl::~ccEffectCtrl()
{
    int i;
    int j;
    ccEffectTbl* et;
    ccThunderBoltElement* bep;
    if (strFlag) {
        j = 50;
        et = effectStrTbl;
    }
    else {
        j = 500;
        et = effectTbl;
    }


    for (i = 0; i < j; i++) {
        if (eff[i].effPtr) {
            switch (et[eff[i].id].type) {
            case 2:
            case 3:
            case 4:
            case 5:
                delete (ccEff*)eff[i].effPtr;
                break;
            case 1:

                delete (ccAnm*)eff[i].effPtr;
                break;

            case 0:
                delete (ccClump*)eff[i].effPtr;
                break;
            }
        }
    }


    if (!strFlag) {

        for (i = 0; i < 100; i++) {
            if (eff2[i].effPtr) {
                switch (eff2[i].id) {
                case 0:

                case 1:
                    bep = (ccThunderBoltElement*)eff2[i].effPtr;





                    if (bep) {
                        delete bep;
                    }
                    break;
                }
            }
        }
    }


    if (strFlag) {
        if (hitPhotonDummyStrG.ff[0]) {
            delete hitPhotonDummyStrG.ff[0];
        }
        if (hitPhotonDummyStrG.ff[0]) {
            delete hitPhotonDummyStrG.ff[1]; // Retail bug: tests ff[0] before deleting ff[1]
        }
        hitPhotonDummyStrG.ff[0] = 0;
        hitPhotonDummyStrG.ff[1] = 0;
    }
    else {
        if (hitPhotonDummyG.ff[0]) {
            delete hitPhotonDummyG.ff[0];
        }
        if (hitPhotonDummyG.ff[0]) {
            delete hitPhotonDummyG.ff[1];
        }
        hitPhotonDummyG.ff[0] = 0;
        hitPhotonDummyG.ff[1] = 0;
        delete effSBL;
        effSBL = 0;
    }
}

void ccEffectCtrl::Main()
{
    int i;
    ccLayer* alp;
    alp = ccLayer::GetActive(); // never restored





    worldman->SetActiveLayer(3);


    for (i = 0; i < 500; i++) {
        if (eff[i].status) {


            if (eff[i].layer) {
                ccLayer::active = eff[i].layer;
            }
            else {

                worldman->SetActiveLayer(3);
            }

            eff[i].Main();
        }
    }


    worldman->SetActiveLayer(3);


    for (i = 0; i < 100; i++) {
        if (eff2[i].status) {
            eff2[i].Main();
        }
    }
}

void ccEffectCtrl::MainStr()
{
    int i;
    ccLayer* alp;



    alp = ccLayer::GetActive();


    for (i = 0; i < 50; i++) {
        if (eff[i].status) {


            if (eff[i].layer) {
                ccLayer::active = eff[i].layer;
            }


            eff[i].MainStr();
        }
    }


    ccLayer::active = alp;
}

ccEffect* ccNewEffect(int e)
{

    return effc->NewEffect(e, 0);
}

void ccEffect::InitEffect(int effectID, int sw)
{
    int t;
    ccEffectCtrl* cp;
    int i;

    ZeroVector(offset);
    ZeroVector(rot);
    ZeroVector(speed);
    sceVu0CopyVector(scale, oneVector);

    dispSW = 1;
    distSW = 1;
    zyxFlag = 1;
    pauseSW = 0;

    param = 0;
    level = 0;

    id = effectID;
    status = 1;
    flags = 0;
    lifeTime = -1;
    age = 0;
    cnt = 0;
    texAnmPat = 0;
    endFlag = 0;
    rotSpeed[0] = rotSpeed[1] = rotSpeed[2] = rotSpeed[3] = 0;
    velocity = 0.0f;
    transparency = 1.0f;


    sn = effectSerialNum;
    effectSerialNum++;


    targetPtr = 0;
    effPtr = 0;
    posPtr = 0;
    rotPtr = 0;
    linkPtr = 0;
    layer = 0;

    for (i = 0; i < 4; i++) {
        temp[i].i = 0;
    }
    pcSyncValid = 0;
    pcTicked = 0;

    if (effectID < 0) {
        return;
    }
    if (sw) {
        t = effectStrTbl[effectID].type;
        cp = effcStr;
    }
    else {
        t = effectTbl[effectID].type;
        cp = effc;
    }

    switch (t) {
    case 2:
    case 3:
    case 4:
    case 5:
        effPtr = new ccEff((ccEffChunk*)cp->adrs[effectID], 1);
        static_cast<ccEff*>(effPtr)->SetPrim(static_cast<ccEff*>(effPtr)->GetPrim() & ~0x20);
        break;
    case 1:

        effPtr = new ccAnm;
        static_cast<ccAnm*>(effPtr)->SetAnm((ccAnmChunk*)cp->adrs[effectID], 0);
        static_cast<ccAnm*>(effPtr)->SetFogSw(0);
        break;
    case 0:

        effPtr = new ccClump((ccClumpChunk*)cp->adrs[effectID]);
        static_cast<ccClump*>(effPtr)->SetFogSw(0);
        break;
    }
}

static inline void SetShadowLength(ccDrawEnv* e, float l)
{
    e->shadowLength = l;
}

static inline float* PosOf(ccEffect* e)
{
    return e->pos;
}

static inline void EffHalt()
{
    CC_HALT()
}

static float effSR = 0.8f;
static float panelCamDist = 1000.0f;
// The transfer ring's timings in ticks (effect 3, stream effect 2).
static const int ringZoomTime = 10;
static const int ringFadeInTime = 10;
static const int ringFadeOutTime = 5;
static void ccUpdateTransferRingVisual(ccEffect* e)
{
    const float zoomStart = 0.1f;
    if (PC_DynamicTimestepActive()) {
        float fcnt = e->temp[0].f;
        if (fcnt < (float)ringZoomTime) {
            sceVu0ScaleVector(e->scale, oneVector, zoomStart + ((1.0f - zoomStart) * fcnt) / (float)ringZoomTime);
        }
        else {
            sceVu0CopyVector(e->scale, oneVector);
        }
        if (fcnt < (float)ringFadeInTime) {
            e->transparency = fcnt / (float)ringFadeInTime;
        }
        else if (fcnt >= (float)(e->lifeTime - ringFadeOutTime)) {
            float rem = (float)e->lifeTime - fcnt;
            e->transparency = rem > 0.0f ? (rem / (float)ringFadeOutTime) : 0.0f;
        }
        else {
            e->transparency = 1.0f;
        }
    }
    else {
        if (e->cnt < ringZoomTime) {
            sceVu0ScaleVector(e->scale, oneVector, zoomStart + ((1.0f - zoomStart) * e->cnt) / ringZoomTime);
        }
        else if (e->cnt == ringZoomTime) {
            sceVu0CopyVector(e->scale, oneVector);
        }
        e->FadeInOut(ringFadeInTime, ringFadeOutTime, e->lifeTime);
    }
}
static void ccStepTransferRingDynamic(ccEffect* e)
{
    float dt = PC_DtScale();
    if (e->cnt < e->lifeTime - ringFadeOutTime) {
        e->offset[2] += e->speed[2] * dt;
    }
    e->rot[2] += (0x800 * (3.1415927f / 32768.0f)) * dt;
    if (e->rot[2] > 3.1415927f) {
        e->rot[2] -= 6.2831855f;
    }
    e->temp[0].f += dt;
}

#ifdef PC_PORT
// UI mods' hud.hide (port/include/pc_hud.h): "level_up", the LEVEL UP text (effLevelUp, effect 2),
// and "elemental_hit", the Elemental Hit popup (effAttributeCritical, effect 169), of the field's
// "critical_hit", the CRITICAL text (ccParticleCritical's effect 151), of the field's table (the
// scenes' has its own numbers), aren't drawn. They still run their course (the sparks stay).
static inline bool PcHudHides(ccEffect* e)
{
    if (!effc || e < effc->eff || e >= effc->eff + 500) {
        return false;
    }
    return (e->id == 2 && imoq_hud_hidden(PC_HUD_LEVEL_UP)) || (e->id == 169 && imoq_hud_hidden(PC_HUD_ELEMENTAL_HIT))
        || (e->id == 151 && imoq_hud_hidden(PC_HUD_CRITICAL_HIT));
}
#endif

void ccEffect::Main()
{
    class S {
    public:
        /* 0x00 */ float tt;
        /* 0x04 */ float dist;
        /* 0x08 */ float tRate;
        /* 0x10 */ sceVu0FVECTOR camPos;
        /* 0x20 */ sceVu0FVECTOR tPos;
    };
    S* s;
    ccAnm* anm = 0;
    ccEff* tex = 0;
    ccClump* clump = 0;
    float NO_DISP_FC = 7000.0f;
    float RANGE_T = 2000.0f;
    float DISP_FC = NO_DISP_FC - RANGE_T;

    if (id >= 0) {
        switch (effectTbl[id].type) {
        case 2:
        case 3:
        case 4:
        case 5:
            tex = (ccEff*)effPtr;
            break;
        case 1:
            anm = (ccAnm*)effPtr;
            break;
        case 0:
            clump = (ccClump*)effPtr;
            break;
        }
    }

    if (endFlag == 1) {
        status = 0;
        if (anm) {
            delete anm;
        }

        if (tex) {
            delete tex;
        }

        if (clump) {
            delete clump;
        }

        effPtr = 0;
        return;
    }

    // An effect made between ticks is not drawn until its first tick has placed it.
    if (!pcTicked && !PC_IsFixedTick()) {
        return;
    }

    s = (S*)ccSpadAlloc(sizeof(S));
    s->tt = 1.0f;
    // State machines and spawners run on ticks; drawing and attached positions every rendered frame.
    if (PC_IsFixedTick()) {
        PcFixedDtScope pcFixedEffectPre;
        pcTicked = 1;
        if (posPtr) {
            sceVu0CopyVector(pos, *posPtr);
        }

        if (rotPtr) {
            sceVu0CopyVector(rot, *rotPtr);
        }

        if (linkPtr) {
            sceVu0CopyVector(pos, PosOf(linkPtr));
            sceVu0CopyVector(rot, linkPtr->rot);
        }

        switch (id) {
        case -15:
        case 9:
        case 10:
        case 11:
        case 15:
        case 16:
        case 17:
        case 18:
        case 25:
        case 26:
        case 27:
        case 28:
        case 42:
        case 43:
        case 44:
        case 45:
        case 46:
        case 47:
        case 48:
        case 49:
        case 50:
        case 51:
        case 52:
        case 53:
        case 54:
        case 55:
        case 66:
        case 67:
        case 68:
        case 69:
        case 70:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75:
        case 76:
        case 77:
        case 78:
        case 114:
        case 115:
        case 116:
        case 117:
        case 118:
        case 119:
        case 120:
        case 121:
        case 122:
        case 123:
        case 124:
        case 125:
        case 126:
        case 127:
        case 128:
        case 129:
        case 134:
        case 135:
        case 136:
        case 137:
        case 138:
        case 139:
        case 140:
        case 141:
        case 142:
        case 143:
        case 144:
        case 145:
        case 146:
        case 147:
        case 148:
        case 149:
        case 155:
        case 156:
        case 157:
        case 158:
        case 159:
        case 160:
        case 161:
        case 162:
        case 163:
            rot[0] = DEG2RAD(RAD2DEG(rot[0]) + rotSpeed[0]);
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + rotSpeed[2]);
            sceVu0AddVector(pos, pos, speed);
            if ((flags & 3) != 3 && pos[2] < -500.0f) {
                flags |= 3;
                age = cnt = 80;
            }

            pos[3] = 1.0f;
            if (!(flags & 1)) {
                speed[2] -= 2.0f;
            }
            break;
        case 5: {
            int fadeInTime = 10;
            int fadeOutTime = 3;

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            if (linkPtr) {
                sceVu0CopyVector(pos, PosOf(linkPtr));
                sceVu0CopyVector(rot, linkPtr->rot);
                flags = linkPtr->flags;
                if (flags == 0) {
                    age = cnt = linkPtr->cnt;
                }
            }
            break;
        }
        case 0:
        case 6:
        case 87:
        case 88: {
            int fadeInTime = 10;
            int fadeOutTime = 3;

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            if (id != 88) {
                rot[1] = DEG2RAD(RAD2DEG(rot[1]) + 0x400);
            }

            if (ccCheckTarget(targetPtr)) {
                sceVu0CopyVector(posT, targetPtr->pos);
            }

            sceVu0AddVector(pos, posT, offset);
            pos[2] = offset[2];
            pos[3] = 1.0f;
            break;
        }
        case 3:
            ccUpdateTransferRingVisual(this);
            sceVu0CopyVector(pos, targetPtr->pos);
            pos[2] += offset[2];
            break;
        case 7: {
            float zoomRate = 0.9f;
            float zoomRate2 = 0.03f;
            int fadeOutTime = 10;
            float sc;

            sc = 1.0f + static_cast<float>(cnt) * (zoomRate - zoomRate2 * static_cast<float>(cnt));
            sceVu0ScaleVector(scale, oneVector, sc);
            FadeOut(fadeOutTime, lifeTime);
            break;
        }
        case 171: {
            float zoomRate = 2.9f;
            float zoomRate2 = 0.03f;
            int fadeOutTime = 10;
            float sc;

            sc = 1.0f + static_cast<float>(cnt) * (zoomRate - zoomRate2 * static_cast<float>(cnt));
            sceVu0ScaleVector(scale, oneVector, sc);
            FadeOut(fadeOutTime, lifeTime);
            break;
        }
        case 172: {
            int fadeOutTime = 6;
            float sc;

            sc = temp[0].f - temp[1].f;
            sc *= 0.3f;
            temp[1].f += sc;
            sceVu0ScaleVector(scale, oneVector, temp[1].f);
            FadeOut(fadeOutTime, lifeTime);
            break;
        }
        case 29:
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        case 35:
        case 36:
        case 37:
        case 38:
        case 39:
        case 40:
        case 41: {
            int LIFTUP = 14;
            int STOP = 17;
            int WAIT = 27;
            int fadeInTime = 6;
            int fadeOutTime = 55;
            float t;
            sceVu0FVECTOR pp;
            sceVu0FMATRIX mm;
            int atr;

            t = 0.0f; // UNUSED: for DWARF
            if (cnt == 0) {
                offset[3] = -500.0f;
                speed[0] = 45.0f;
            }
            else if (cnt < LIFTUP) {
                speed[0] += -1.1f;
                offset[3] += speed[0];
            }
            else if (cnt < STOP) {
                speed[0] = -0.5f * speed[0];
                offset[3] += speed[0];
            }
            else if (cnt < WAIT) {
                speed[0] = -10.0f;
            }
            else {
                offset[3] += speed[0];
            }

            sceVu0UnitMatrix(mm);
            sceVu0RotMatrix(mm, mm, rot);
            ClearVector(pp);
            pp[2] = offset[3];
            sceVu0ApplyMatrix(pp, mm, pp);
            sceVu0AddVector(pos, offset, pp);
            pos[3] = 1.0f;
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            if (cnt == LIFTUP) {
                switch (id) {
                case 29:
                case 30:
                case 31:
                case 32:
                    atr = 0;
                    break;
                case 33:
                case 34:
                case 35:
                case 36:
                    atr = 1;
                    break;
                case 37:
                case 38:
                case 39:
                case 40:
                    atr = 2;
                    break;
                case 41:
                    atr = 3;
                    break;
                }

                ClearVector(pp);
                pp[0] = DEG2RAD(-0x4000);
                effUpheavalFragment(pos, pp, 40.0f, 6, atr);
                ClearVector(pp);
                pp[0] = DEG2RAD(-0x4000);
                effUpheavalFlash(pos, pp, 40.0f, 6, atr);
            }
            break;
        }
        case 56: {
            float SXY = 2.6f;
            float SZ_S = 0.5f;
            float SZ_E = 2.2f;
            int fadeInTime = 3;
            int fadeOutTime = 5;

            scale[0] = scale[1] = SXY;
            scale[2] = SZ_S + cnt * ((SZ_E - SZ_S) / lifeTime);
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x333);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 57:
        case 58:
        case 59:
        case 60:
        case 61:
        case 62:
        case 63:
        case 164:
        case 165: {
            int fadeInTime = 10;
            int fadeOutTime = 15;
            int liftTime = 10;
            int rotStopTime = 20;

            if (cnt < rotStopTime) {
                rot[2] = DEG2RAD(rotSpeed[2] + ((rotStopTime - cnt) << 15) / rotStopTime);
            }
            else {
                rot[2] = DEG2RAD(rotSpeed[2]);
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            if (cnt < liftTime) {
                pos[2] = offset[0] + (offset[1] * cnt) / liftTime;
            }
            else {
                pos[2] = offset[0] + offset[1];
            }
            break;
        }
        case 64: {
            float SXY_S[3] = { 2.2f, 3.0f, 3.8f };
            float SXY_E[3] = { 3.0f, 6.0f, 9.0f };
            float SZ_S[3] = { 0.6f, 0.5f, 0.4f };
            float SZ_E[3] = { 8.0f, 7.0f, 6.0f };
            int fadeInTime = 5;
            int fadeOutTime = 10;
            float sxy_lim;
            float sz_lim;

            sxy_lim = SXY_S[param] + (level * (SXY_E[param] - SXY_S[param])) / 5.0f;
            sz_lim = SZ_S[param] + (level * (SZ_E[param] - SZ_S[param])) / 5.0f;
            scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / lifeTime);
            if (scale[0] > sxy_lim) {
                scale[0] = sxy_lim;
            }

            scale[1] = scale[0];
            scale[2] = SZ_S[param] + cnt * ((SZ_E[param] - SZ_S[param]) / lifeTime);
            if (scale[2] > sz_lim) {
                scale[2] = sz_lim;
            }

            if (param == 1) {
                rot[2] = DEG2RAD(RAD2DEG(rot[2]) - 0x333);
            }
            else {
                rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x333);
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 65: {
            float SXY_S = 0.5f;
            float SXY_E = 2.2f;
            float SZ_S = 0.0f;
            float SZ_E = 9.0f;
            int fadeInTime = 5;
            int fadeOutTime = 10;
            float sxy_lim;
            float sz_lim;
            float t;

            t = 0.0f; // UNUSED: for DWARF
            sxy_lim = SXY_S + (level * (SXY_E - SXY_S)) / 5.0f;
            sz_lim = SZ_S + (level * (SZ_E - SZ_S)) / 5.0f;
            scale[0] = SXY_S + cnt * ((SXY_E - SXY_S) / lifeTime);
            if (scale[0] > sxy_lim) {
                scale[0] = sxy_lim;
            }

            scale[1] = scale[0];
            scale[2] = SZ_S + cnt * ((SZ_E - SZ_S) / lifeTime);
            if (scale[2] > sz_lim) {
                scale[2] = sz_lim;
            }

            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x333);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 79: {
            float SXY_S = 0.5f;
            float SXY_E = 2.8f;
            float SZ_S = 0.5f;
            float SZ_E = 1.5f;
            int fadeInTime = 5;
            int fadeOutTime = 5;

            scale[1] = scale[0] = SXY_S + cnt * ((SXY_E - SXY_S) / lifeTime);
            scale[2] = SZ_S + cnt * ((SZ_E - SZ_S) / lifeTime);
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x444);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 80: {
            float SXY_S[2] = { 1.0f, 1.0f };
            float SXY_E[2] = { 2.8f, 3.6f };
            float SZ_S[2] = { 1.0f, 1.0f };
            float SZ_E[2] = { 2.1f, 2.3f };
            int fadeInTime = 5;
            int fadeOutTime = 5;
            short ROT_Z[2] = { -0x888, 0x888 };

            scale[1] = scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / lifeTime);
            scale[2] = SZ_S[param] + cnt * ((SZ_E[param] - SZ_S[param]) / lifeTime);
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + ROT_Z[param]);
            if (param) {
                pos[2] += 12.6f;
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 81: {
            float SXY_S[2] = { 1.0f, 1.0f };
            float SXY_E[2] = { 3.0f, 2.0f };
            float SZ_S[2] = { 1.0f, 1.0f };
            float SZ_M[2] = { 4.5f, 6.8f };
            float SZ_E[2] = { 5.3f, 8.9f };
            int fadeInTime = 5;
            int fadeOutTime = 5;
            short ROT_Z[2] = { -0x444, 0x444 };

            scale[1] = scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / lifeTime);
            scale[2] = SZ_S[param] + cnt * ((SZ_E[param] - SZ_S[param]) / lifeTime);
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + ROT_Z[param]);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 82: {
            float SXYZ_S[2] = { 0.0f, 2.0f };
            float SXYZ_E[2] = { 2.0f, 0.0f };
            int fadeInTime = 2;
            int fadeOutTime = 15;

            pos[2] += offset[2];
            scale[2] = scale[1] = scale[0] = SXYZ_S[param] + cnt * ((SXYZ_E[param] - SXYZ_S[param]) / lifeTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 83: {
            float SXY_S[2] = { 0.5f, 2.5f };
            float SXY_E[2] = { 2.5f, 0.5f };
            int fadeInTime = 5;
            int fadeOutTime = 15;

            scale[1] = scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / lifeTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 84: {
            float SXY_S[2] = { 1.0f, 3.0f };
            float SXY_E[2] = { 3.0f, 1.0f };
            float SZ_S[2] = { 0.2f, 1.2f };
            float SZ_E[2] = { 1.2f, 0.2f };
            int fadeInTime = 5;
            int fadeOutTime = 15;

            scale[1] = scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / lifeTime);
            scale[2] = SZ_S[param] + cnt * ((SZ_E[param] - SZ_S[param]) / lifeTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 85:
        case 86: {
            float SXYZ_S[2] = { 0.0f, 2.0f };
            float SXYZ_E[2] = { 2.0f, 0.0f };
            int fadeInTime[2] = { 2, 12 };
            int fadeOutTime[2] = { 15, 2 };

            pos[2] += offset[2];
            tex->scaleX = tex->scaleY = SXYZ_S[param] + cnt * ((SXYZ_E[param] - SXYZ_S[param]) / lifeTime);
            FadeInOut(fadeInTime[param], fadeOutTime[param], lifeTime);
            break;
        }
        case 89: {
            int anmTime = 30;
            int fadeInTime = 5;
            int fadeOutTime = 25;
            float SXY_S[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
            float SXY_E[4] = { 0.6f, 1.5f, 2.0f, 2.5f };
            float SZ_S[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
            float SZ_E[4] = { 0.5625f, 0.625f, 0.6875f, 0.75f };
            short ROT_Z = 0x4000;

            if (temp[0].i) {
                sceVu0AddVector(pos, posT, offset);
            }
            else {
                sceVu0AddVector(pos, pos, offset);
            }

            pos[3] = 1.0f;
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + ROT_Z / anmTime);
            scale[1] = scale[0] = SXY_S[param] + cnt * ((SXY_E[param] - SXY_S[param]) / anmTime);
            scale[2] = SZ_S[param] + cnt * ((SZ_E[param] - SZ_S[param]) / anmTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 90: {
            int anmCnt;
            int anmTime = 30;
            int fadeInTime = 5;
            int fadeOutTime = 25;
            float SXY_S[2][4] = { { 1.0f, 1.0f, 2.6f, 2.6f }, { 1.0f, 1.0f, 1.0f, 1.0f } };
            float SXY_E[2][4] = { { 1.55f, 1.55f, 6.06f, 6.06f }, { 1.5f, 1.5f, 6.1f, 6.1f } };
            float SZ_S[2][4] = { { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } };
            float SZ_E[2][4] = { { 3.25f, 5.5f, 7.75f, 10.0f }, { 4.625f, 8.25f, 10.875f, 15.5f } };
            float TRANS_Z[2][4] = { { 50.0f, 60.0f, 70.0f, 80.0f }, { 93.75f, 112.5f, 131.25f, 150.0f } };
            short ROT_Z[2] = { 0x4000, -0x4000 };

            anmCnt = cnt;
            if (anmCnt > anmTime) {
                anmCnt = anmTime;
            }

            if (temp[0].i) {
                sceVu0AddVector(pos, posT, offset);
            }
            else {
                sceVu0AddVector(pos, pos, offset);
            }

            pos[2] += (anmCnt * TRANS_Z[flags][param]) / anmTime;
            pos[3] = 1.0f;
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + ROT_Z[flags] / anmTime);
            scale[1] = scale[0] = SXY_S[flags][param] + cnt * ((SXY_E[flags][param] - SXY_S[flags][param]) / anmTime);
            scale[2] = SZ_S[flags][param] + cnt * ((SZ_E[flags][param] - SZ_S[flags][param]) / anmTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 91: {
            int anmCnt;
            int anmTime = 30;
            int fadeInTime = 5;
            int fadeOutTime = 25;

            float SXY_S[4][4] = {
                { 0.1f, 0.1f, 1.0f, 1.0f },
                { 0.1f, 0.1f, 1.0f, 1.0f },
                { 0.1f, 0.1f, 1.0f, 1.0f },
                { 0.6f, 0.6f, 1.0f, 1.0f },
            };
            float SXY_E[4][4] = {
                { 0.525f, 0.05f, 6.0f, 8.0f },
                { 0.8f, 0.6f, 6.4f, 6.2f },
                { 1.05f, 0.524f, 6.0f, 6.0f },
                { 1.0f, 0.524f, 7.0f, 7.0f },
            };
            float SZ_S[4][4] = {
                { 1.0f, 1.0f, 1.0f, 1.0f },
                { 1.0f, 1.0f, 1.0f, 1.0f },
                { 1.0f, 1.0f, 1.0f, 1.0f },
                { 1.0f, 1.0f, 1.0f, 1.0f },
            };
            float SZ_E[4][4] = {
                { 1.475f, 1.95f, 2.425f, 2.9f },
                { 1.6f, 2.2f, 2.8f, 3.4f },
                { 1.875f, 2.75f, 3.625f, 4.5f },
                { 1.6f, 2.2f, 2.8f, 3.4f },
            };
            float TRANS_Z[4][4] = {
                { 56.25f, 67.5f, 78.75f, 90.0f },
                { 150.0f, 180.0f, 210.0f, 240.0f },
                { 250.0f, 300.0f, 350.0f, 400.0f },
                { 350.0f, 420.0f, 490.0f, 560.0f },
            };
            short ROT_Z[4] = { 0x4000, -0x4000, 0x4000, -0x4000 };

            anmCnt = cnt;
            if (anmCnt > anmTime) {
                anmCnt = anmTime;
            }

            if (temp[0].i) {
                sceVu0AddVector(pos, posT, offset);
            }
            else {
                sceVu0AddVector(pos, pos, offset);
            }

            pos[2] += (anmCnt * TRANS_Z[flags][param]) / anmTime;
            pos[3] = 1.0f;
            rot[2] = DEG2RAD(RAD2DEG(rot[2]) + ROT_Z[flags] / anmTime);
            scale[1] = scale[0] = SXY_S[flags][param] + cnt * ((SXY_E[flags][param] - SXY_S[flags][param]) / anmTime);
            scale[2] = SZ_S[flags][param] + cnt * ((SZ_E[flags][param] - SZ_S[flags][param]) / anmTime);
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 100:
        case 101:
            tex->scaleX = tex->scaleY = scale[0];
        case 92:
        case 93:
        case 94:
        case 95:
        case 96:
        case 97:
        case 98:
        case 99: {
            float r;
            short d;
            int fadeInTime = 5;
            int fadeOutTime = 10;

            velocity += speed[1];
            d = RAD2DEG((speed[0] * speed[3]) / velocity);
            rotSpeed[2] += d;
            r = DEG2RAD(rotSpeed[2]);
            offset[0] = velocity * cosf(r);
            offset[1] = velocity * sinf(r);
            offset[2] += speed[2];
            sceVu0AddVector(pos, posT, offset);
            rot[2] = -r;
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 102:
        case 103:
        case 104:
        case 105:
        case 106:
        case 107:
        case 108:
        case 109:
        case 110:
        case 111:
        case 112: {
            int fadeInTime = 20;
            int fadeOutTime = 10;
            int downTime = 20;
            int* sw;
            sceVu0FVECTOR sp;

            sw = (int*)temp[0].i;
            if (flags == 0 && *sw) {
                if (temp[1].i-- < 0) {
                    flags = 1;
                    if (ccCheckTarget(targetPtr)) {
                        sceVu0CopyVector(sp, targetPtr->pos);
                        sp[2] += 0.5f * targetPtr->base->height;
                        sceVu0SubVector(speed, sp, pos);
                        sceVu0Normalize(speed, speed);
                    }
                    else {
                        *(u_long128*)speed = 0;
                    }
                }
            }

            if (flags == 0) {
                if (cnt < downTime) {
                    pos[2] += speed[2];
                    if (cnt >= downTime - 13) {
                        speed[2] *= effSR;
                    }
                }
                else if (cnt == downTime) {
                    *(u_long128*)speed = 0;
                }
            }
            else {
                velocity += 10.0f;
                sceVu0ScaleVector(sp, speed, velocity);
                sceVu0AddVector(pos, pos, sp);
                pos[3] = 1.0f;
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 113: {
            float SXY = 2.6f;
            float SZ_S = 2.5f;
            float SZ_M = 2.2f;
            float SZ_E = 0.5f;
            int fadeInTime = 5;
            int fadeOutTime = 0;
            int szInTime = 5;
            int szOutTime = 15;

            scale[0] = scale[1] = SXY;
            if (cnt < szInTime) {
                scale[2] = SZ_S + (cnt * (SZ_M - SZ_S)) / szInTime;
            }
            else if (cnt >= lifeTime - szOutTime) {
                scale[2] = SZ_E + ((SZ_M - SZ_E) * (lifeTime - cnt)) / szOutTime;
            }
            else {
                scale[2] = SZ_M;
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 130: {
            float SZ_S = 1.0f;
            float SZ_E = 10.0f;
            float SZ_M = 2.3f;
            float SXY_S = 0.2f;
            float SXY_M = 1.2f;
            float SXY_E = 4.0f;
            int fadeInTime = 5;
            int fadeOutTime = 5;
            int sxyInTime = 10;
            int sxyOutTime = 10;

            if (cnt < lifeTime - sxyOutTime) {
                scale[2] = SZ_S + cnt * ((SZ_M - SZ_S) / (lifeTime - sxyOutTime));
            }
            else {
                scale[2] = SZ_M - ((SZ_M / sxyOutTime) * (sxyOutTime - (lifeTime - cnt)));
            }

            if (cnt < sxyInTime) {
                scale[0] = SXY_S + (cnt * (SXY_M - SXY_S)) / sxyInTime;
            }
            else if (cnt >= lifeTime - sxyOutTime) {
                scale[0] = SXY_E + ((SXY_M - SXY_E) * (lifeTime - cnt)) / sxyOutTime;
            }
            else {
                scale[0] = SXY_M;
            }

            scale[1] = scale[0];
            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 131: {
            float SXZ_S = 0.5f;
            float SXZ_E = 2.5f;
            float SY_S = 0.4f;
            float SY_E = 2.0f;
            int fadeOutTime = 8;

            scale[2] = scale[0] = SXZ_S + cnt * ((SXZ_E - SXZ_S) / lifeTime);
            scale[1] = SY_S + cnt * ((SY_E - SY_S) / lifeTime);
            FadeOut(fadeOutTime, lifeTime);
            break;
        }
        case 150:
        case 151:
        case 152:
        case 153:
        case 154: {
            int ttt;
            int fadeInTime = 3;
            int fadeOutTime = 5;
            int startTime = 3;

            if (cnt < startTime) {
                tex->scaleX = tex->scaleY = 0.0f;
            }
            else {
                tex->scaleX = tex->scaleY = 2.5f;
                ttt = cnt - startTime;
                if (ttt <= fadeInTime) {
                    FadeIn(fadeInTime, ttt);
                }

                if (ttt > fadeInTime) {
                    FadeOut(fadeOutTime, lifeTime);
                }

                sceVu0CopyVector(pos, offset);
                ccTransPosW2CZW(pos, pos, panelCamDist);
                short os0;
                short os1;
                int vibrateCycle = 5;
                float vibrateOffset;

                os0 = temp[0].s[0];
                temp[0].i += 0x10000 / vibrateCycle;
                os1 = temp[0].s[0];
                vibrateOffset = velocity * sinf(DEG2RAD(os1));
                pos[2] -= vibrateOffset;
                if ((os0 >= 0 && os1 < 0) || (os0 < 0 && os1 >= 0)) {
                    velocity *= 0.7f;
                }

                if (velocity < 0.5f) {
                    velocity = 0.0f;
                }
            }
            break;
        }
        case 169: {
            int ttt;
            int fadeInTime = 3;
            int fadeOutTime = 5;
            int startTime = 3;

            if (cnt < startTime) {
                tex->scaleX = tex->scaleY = 0.0f;
            }
            else {
                tex->scaleX = tex->scaleY = 2.5f;
                ttt = cnt - startTime;
                if (ttt <= fadeInTime) {
                    FadeIn(fadeInTime, ttt);
                }

                if (ttt > fadeInTime) {
                    FadeOut(fadeOutTime, lifeTime);
                }

                if (ccCheckTarget(targetPtr)) {
                    sceVu0CopyVector(posT, targetPtr->pos);
                }

                sceVu0CopyVector(pos, posT);
                sceVu0AddVector(pos, pos, offset);
                pos[3] = 1.0f;
                ccTransPosW2CZW(pos, pos, panelCamDist);
                short os0;
                short os1;
                int vibrateCycle = 5;
                float vibrateOffset;

                os0 = temp[0].s[0];
                temp[0].i += 0x10000 / vibrateCycle;
                os1 = temp[0].s[0];
                vibrateOffset = velocity * sinf(DEG2RAD(os1));
                pos[2] -= vibrateOffset;
                if ((os0 >= 0 && os1 < 0) || (os0 < 0 && os1 >= 0)) {
                    velocity *= 0.7f;
                }

                if (velocity < 0.5f) {
                    velocity = 0.0f;
                }
            }
            break;
        }
        case 2: {
            int ttt;
            int fadeInTime = 3;
            int fadeOutTime = 5;

            if (cnt < 50) {
                tex->scaleX = tex->scaleY = 0.0f;
            }
            else {
                tex->scaleX = tex->scaleY = 3.0f;
                ttt = cnt - 50;
                if (ttt <= fadeInTime) {
                    FadeIn(fadeInTime, ttt);
                }

                if (ttt > fadeInTime) {
                    FadeOut(fadeOutTime, lifeTime);
                }

                if (ccCheckTarget(targetPtr)) {
                    sceVu0CopyVector(posT, targetPtr->pos);
                }

                sceVu0CopyVector(pos, posT);
                pos[2] += temp[1].f;
                ccTransPosW2CZW(pos, pos, panelCamDist);
                short os0;
                short os1;
                int vibrateCycle = 5;
                float vibrateOffset;

                os0 = temp[0].s[0];
                temp[0].i += 0x10000 / vibrateCycle;
                os1 = temp[0].s[0];
                vibrateOffset = velocity * sinf(DEG2RAD(os1));
                pos[2] -= vibrateOffset;
                if ((os0 >= 0 && os1 < 0) || (os0 < 0 && os1 >= 0)) {
                    velocity *= 0.7f;
                }

                if (velocity < 0.5f) {
                    velocity = 0.0f;
                }
            }
            break;
        }
        case 132:
        case 133: {
            unsigned short dd;
            float deg;
            sceVu0FVECTOR q;
            sceVu0FVECTOR v;
            sceVu0FMATRIX m;

            if (age >= lifeTime - 1 || !ccCheckTarget(targetPtr)) {
                endFlag = 1;
                temp[1].f = 0.0f;
            }
            else {
                if (cnt > 30) {
                    temp[0].s[0] += 0x30;
                    if (temp[0].s[0] > 0x4000) {
                        temp[0].s[0] = 0x4000;
                    }
                }

                if (cnt < 3) {
                    sceVu0AddVector(pos, pos, speed);
                    pos[3] = 1.0f;
                    ccTransPosFW2LW(pos, pos);
                }
                else {
                    sceVu0CopyVector(v, targetPtr->pos);
                    v[2] += 0.5f * targetPtr->base->height;
                    ccTransPosFW2LW(v, v);
                    ccTransPosFW2LW(q, pos);
                    sceVu0SubVector(v, v, q);
                    if (sqrtf(sceVu0InnerProduct(v, v)) <= BaseOf(targetPtr)->width) {
                        endFlag = 1;
                        temp[1].f = 0.0f;
                    }
                    else {
                        sceVu0Normalize(v, v);
                        ccQuaternionArc(q, v, rot);
                        deg = ccQuaternionAngle(q);
                        ccQuaternionAxis(v, q);
                        dd = RAD2DEG(deg);
                        if (temp[0].s[0] < dd) {
                            dd = temp[0].s[0];
                        }

                        ccSetQuaternion(q, v, DEG2RAD(dd));
                        ccQuaternionToMatrix(m, q);
                        sceVu0ApplyMatrix(rot, m, rot);
                        sceVu0Normalize(rot, rot);
                        sceVu0ScaleVector(speed, rot, velocity);
                        sceVu0AddVector(pos, pos, speed);
                        pos[3] = 1.0f;
                        ccTransPosFW2LW(pos, pos);
                    }
                }
            }
            break;
        }
        case 166: {
            int fadeInTime = 8;
            int fadeOutTime = 10;
            int startTime = 15;
            int animTime = startTime + 5;
            // Unused
            int countTime = animTime + 10;

            if (cnt < startTime) {
                tex->scaleX = tex->scaleY = (2.0f * (16.0f * (startTime - cnt))) / startTime;
            }
            else if (cnt > animTime) {
                tex->scaleX = tex->scaleY = 2.0f;
                texAnmPat++;
                if (texAnmPat >= tex->patNum) {
                    texAnmPat = tex->patNum - 1;
                }
            }

            FadeInOut(fadeInTime, fadeOutTime, lifeTime);
            break;
        }
        case 167: {
            int fadeOutTime = 10;

            tex->scaleX = tex->scaleY = 2.0f;
            if (texAnmPat >= tex->patNum) {
                texAnmPat = tex->patNum - 1;
            }

            FadeOut(fadeOutTime, lifeTime);
            break;
        }
        case 168: {
            float TC_DRILL_RADIUS = 53.5f; // UNUSED: for DWARF
            ccParticleGenerator* gp;
            sceVu0FVECTOR pp;
            sceVu0FVECTOR sp;

            switch (flags) {
            case 0:
                if (cnt >= temp[3].i) {
                    flags++;
                    offset[3] = 150.0f + pos[2];
                    speed[2] = 40.0f;
                    texAnmPat = 1;
                    ClearVector(sp);
                    sp[0] = DEG2RAD(-0x4000);
                    sceVu0CopyVector(pp, pos);
                    pp[2] = (offset[3] - 53.5f) - 30.0f;
                    effSmmonsFragment(pp, sp, 40.0f, 3, 4);
                    sceVu0CopyVector(pp, pos);
                    pp[2] += 150.0f;
                    ccSeOn3D(0x27, pp);
                    if (checkCameraShakeRange(pp)) {
                        cameraShake(0, 2, 8, 0);
                    }

                    gp = new ccParticleGenerator(&particleGeneratorTbl[241], 0, 0, 0, 0);
                    sceVu0CopyVector(gp->pos, pp);
                    startParticleGenerator(gp);
                }
                break;
            case 1:
                pos[2] += speed[2];
                speed[2] -= 3.5f;
                if (pos[2] <= offset[3] && speed[2] < 0.0f) {
                    flags++;
                    texAnmPat = 0;
                    pos[2] = offset[3];
                }
                break;
            case 2:
                if (cnt >= 40) {
                    flags++;
                    cnt = 0;
                }
                break;
            case 3:
                if (cnt >= 5) {
                    flags++;
                    cnt = 0;
                }
                else {
                    short sd = RAD2DEG(rot[2]);

                    sd -= 0xCCC;
                    rot[2] = DEG2RAD(sd);
                }
                break;
            case 4:
                if (cnt >= 40) {
                    flags++;
                    cnt = 0;
                }
                else {
                    float rd;
                    float df;
                    float oz;

                    param += 0x100;
                    rd = DEG2RAD(param);
                    oz = pos[2];
                    sceVu0CopyVector(pos, posT);
                    pos[0] += scale[3] * cosf(rd);
                    pos[1] += scale[3] * sinf(rd);
                    pos[2] += scale[3];
                    pos[3] = 1.0f;
                    rd = ccLandHitCheck(pos, 0x20000001);
                    df = rd - oz;
                    if (rd == pos[2] || fabs(df) > 100.0) {
                        pos[2] -= scale[3];
                    }
                    else {
                        pos[2] = rd;
                    }

                    pos[2] += 53.5f;
                    rot[2] = DEG2RAD(param + 0x8000);
                    if (temp[2].i == 0 && cnt % 25 == 1) {
                        ccSeOn3D(0x64, pos);
                    }
                }
                break;
            case 5:
                if (cnt >= 5) {
                    flags++;
                    cnt = 0;
                    rot[2] = DEG2RAD(param + 0x8000 + 0x4000);
                    temp[3].i = (sn % 5) * 10 + 3;
                }
                else {
                    short sd = RAD2DEG(rot[2]);

                    sd += 0xCCC;
                    rot[2] = DEG2RAD(sd);
                }
                break;
            case 6:
                if (cnt >= temp[3].i) {
                    float v;
                    float t;
                    float rd;

                    flags++;
                    cnt = 0;
                    texAnmPat = 1;
                    speed[2] = 30.0f;
                    t = 2.0f * (speed[2] / 3.5f);
                    v = (scale[3] - 25.0f) / t;
                    rd = DEG2RAD(param + 0x8000);
                    speed[0] = v * cosf(rd);
                    speed[1] = v * sinf(rd);
                    speed[3] = 0.0f;
                    offset[0] = v;
                    offset[3] = ccLandHitCheck(posT, 0x20000001);
                    ccSeOn3D(0x65, pos);
                }
                break;
            case 7: {
                ccParticleGenerator* gp;
                sceVu0FVECTOR op;
                float r;
                float d;
                short sd;

                sceVu0CopyVector(op, pos);
                sceVu0AddVector(pos, pos, speed);
                sceVu0SubVector(op, pos, op);
                d = sqrtf(sceVu0InnerProduct(op, op));
                r = asinf(op[2] / d);
                sd = 0x4000 - RAD2DEG(r);
                rot[0] = DEG2RAD(sd);
                speed[2] -= 3.5f;
                if ((pos[2] <= offset[3] || pos[2] <= -500.0f) && speed[2] < 0.0f) {
                    flags++;
                    texAnmPat = 0;
                    pos[2] = offset[3];
                    cnt = 0;
                    effSkillBreakSE(pos, 0x10);
                    ccMenu->menuNoiz->SetNoizBs(30);
                    if (checkCameraShakeRange(pos)) {
                        cameraShake(2, 1, 10, 2);
                    }

                    ClearVector(op);
                    op[0] = DEG2RAD(-0x4000);
                    effSmokeRock(pos, op, 50.0f, 2, 3, 0);
                    sceVu0CopyVector(op, pos);
                    op[2] += 20.0f;
                    effFlareRing(op, 1);
                    gp = new ccParticleGenerator(&particleGeneratorTbl[239], 0, 0, 0, 0);
                    sceVu0CopyVector(op, pos);
                    op[2] += 20.0f;
                    sceVu0CopyVector(gp->pos, op);
                    startParticleGenerator(gp);
                    gp = new ccParticleGenerator(&particleGeneratorTbl[240], 0, 0, 0, 0);
                    sceVu0CopyVector(gp->pos, pos);
                    startParticleGenerator(gp);
                }
                break;
            }
            case 8:
            case 9:
                flags++;
                anm = (ccAnm*)temp[0].i;
                delete anm;
                temp[0].i = 0;
                anm = (ccAnm*)temp[1].i;
                delete anm;
                temp[1].i = 0;
            default:
                goto end;
            }

            anm = (ccAnm*)temp[texAnmPat].i;
            (ccDrawEnv::active)->ResetShadowAlpha(0x80);
            SetShadowLength(ccDrawEnv::active, 450.0f);
            break;
        }
        }
        if (posPtr) {
            sceVu0CopyVector(pcLastSyncPos, *posPtr);
            pcSyncValid = 1;
        }
    }
    else {
        if (posPtr && pcSyncValid) {
            sceVu0FVECTOR delta;
            sceVu0SubVector(delta, *posPtr, pcLastSyncPos);
            sceVu0AddVector(pos, pos, delta);
            sceVu0CopyVector(pcLastSyncPos, *posPtr);
        }
        if (id == 3) {
            ccUpdateTransferRingVisual(this);
            sceVu0CopyVector(pos, targetPtr->pos);
            pos[2] += offset[2];
        }
        if (id == 168) {
            if (flags < 8) {
                anm = (ccAnm*)temp[texAnmPat].i;
                (ccDrawEnv::active)->ResetShadowAlpha(0x80);
                SetShadowLength(ccDrawEnv::active, 450.0f);
            }
            else {
                goto end;
            }
        }
    }

    if (!pauseSW && anm) {
        ccTransPosFW2LW(pos, pos);
        if (zyxFlag) {
            anm->SetMatrix_PosRotZYXScale(pos, rot, scale);
        }
        else {
            anm->SetMatrix_PosRotXYZScale(pos, rot, scale);
        }

        if (anm->AnimateForward()) {
            if (id == 170 && effCheckAttributeGuardEntry(targetPtr) != -1) {
                effDelAttributeGuardEntry(targetPtr);
            }

            endFlag = 1;
        }
    }

    if (!pauseSW) {
        cameraGetPos(s->camPos, camID);
        ccTransPosFW2LW(s->tPos, pos);
        if (ccCheckCameraDeg(pos, 0x3000)) {
            dispSW = 1;
        }
        else {
            dispSW = 0;
        }

        if (distSW) {
            sceVu0SubVector(s->camPos, s->camPos, s->tPos);
            s->dist = sqrtf(sceVu0InnerProduct(s->camPos, s->camPos));
            if (s->dist < NO_DISP_FC) {
                s->tRate = (DISP_FC - s->dist) / RANGE_T;
                if (s->tRate < 0.0f) {
                    s->tRate = 0.0f;
                }

                if (s->tRate > 1.0f) {
                    s->tRate = 1.0f;
                }

                if (dispSW && s->tRate == 0.0f) {
                    dispSW = 0;
                }
            }
            else {
                dispSW = 0;
            }
        }
        else {
            s->tRate = 1.0f;
        }

        if (anm && dispSW) {
            anm->localtp = transparency * s->tRate;
            anm->Draw();
        }

        if (tex) {
#ifdef PC_PORT
            if (dispSW && !PcHudHides(this)) {
#else
            if (dispSW) {
#endif
                ccTransPosFW2LW(tex->pos, pos);
                tex->transparency = transparency * s->tRate;
                tex->Draw(texAnmPat);
            }
            if (PC_IsFixedTick()) {

                switch (effectTbl[id].type) {
                case 3:
                    if (++texAnmPat >= tex->patNum) {
                        endFlag = 1;
                    }
                    break;
                case 4:
                    if (++texAnmPat >= tex->patNum) {
                        texAnmPat = 0;
                    }
                    break;
                case 5:
                    if (++texAnmPat >= tex->patNum) {
                        texAnmPat = tex->patNum - 1;
                    }
                    break;
                }
            }
        }
        if (clump && dispSW) {
            ccTransPosFW2LW(s->tPos, pos);
            if (zyxFlag) {
                clump->SetMatrix_PosRotZYXScale(s->tPos, rot, scale);
            }
            else {
                clump->SetMatrix_PosRotXYZScale(s->tPos, rot, scale);
            }

            clump->SetTransparency(transparency * s->tRate);
            clump->Draw();
        }
    }

    if (!pauseSW && tex && PC_IsFixedTick()) {
        switch (effectTbl[id].type) {
        case 3:
            if (++texAnmPat >= tex->patNum) {
                endFlag = 1;
            }
            break;
        case 4:
            if (++texAnmPat >= tex->patNum) {
                texAnmPat = 0;
            }
            break;
        case 5:
            if (++texAnmPat >= tex->patNum) {
                texAnmPat = tex->patNum - 1;
            }
            break;
        }
    }

    if (PC_IsFixedTick()) {
        PcFixedDtScope pcFixedEffectPost;
        switch (id) {
        case 9:
        case 10:
        case 11:
        case 25:
        case 26:
        case 27:
        case 28:
        case -15:
        case 114:
        case 115:
        case 116:
        case 117:
        case 118:
        case 119:
        case 120:
        case 121:
        case 122:
        case 123:
        case 124:
        case 125:
        case 126:
        case 127:
        case 128:
        case 129:
        case 138:
        case 139:
        case 140:
        case 141:
        case 142:
        case 143:
        case 144:
        case 145:
        case 146:
        case 147:
        case 148:
        case 149: {
            float zz;
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            if (speed[2] < -3.0f && (cnt & 3) == (sn & 3)) {
                zz = ccLandHitCheck2(pos, speed[2] - 20.0f, 0x20000000);
                if ((flags & 1) || zz != 9900.0f) {
                    pos[2] = zz;
                    speed[0] *= 0.8f;
                    speed[1] *= 0.8f;
                    speed[2] = -0.5f * speed[2];
                    if (fabs(speed[0]) < 4.0) {
                        speed[0] = 0.0f;
                    }

                    if (fabs(speed[1]) < 4.0) {
                        speed[1] = 0.0f;
                    }

                    if (fabs(speed[2]) < 8.0) {
                        speed[2] = 0.0f;
                        flags |= 1;
                    }

                    rotSpeed[0] = 0.8f * rotSpeed[0];
                    rotSpeed[2] = 0.8f * rotSpeed[2];
                    if (abs(rotSpeed[0]) < 16) {
                        rotSpeed[0] = 0;
                    }

                    if (abs(rotSpeed[2]) < 16) {
                        rotSpeed[2] = 0;
                    }

                    if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                        rotSpeed[0] = rotSpeed[2] = 0;
                        age = cnt = FADE_TIME;
                        flags |= 2;
                    }
                }
            }
            else if ((cnt & 1) && (flags & 3) == 1) {
                speed[0] *= 0.8f;
                speed[1] *= 0.8f;
                speed[2] = -0.5f * speed[2];
                if (fabs(speed[0]) < 4.0) {
                    speed[0] = 0.0f;
                }

                if (fabs(speed[1]) < 4.0) {
                    speed[1] = 0.0f;
                }

                if (fabs(speed[2]) < 8.0) {
                    speed[2] = 0.0f;
                    flags |= 1;
                }

                rotSpeed[0] = 0.8f * rotSpeed[0];
                rotSpeed[2] = 0.8f * rotSpeed[2];
                if (abs(rotSpeed[0]) < 16) {
                    rotSpeed[0] = 0;
                }

                if (abs(rotSpeed[2]) < 16) {
                    rotSpeed[2] = 0;
                }

                if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                    rotSpeed[0] = rotSpeed[2] = 0;
                    age = cnt = FADE_TIME;
                    flags |= 2;
                }
            }

            FadeOut((int)DELAY, lifeTime);
            break;
        }
        case 155:
        case 156:
        case 157:
        case 158:
        case 159:
        case 160:
        case 161:
        case 162:
        case 163: {
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            FadeOut((int)DELAY, FADE_TIME);
            break;
        }
        case 15:
        case 16:
        case 17:
        case 18: {
            float zz;
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            if (speed[2] < -3.0f && (cnt & 3) == (sn & 3)) {
                zz = ccLandHitCheck2(pos, speed[2] - 20.0f, 0x20000000);
                if ((flags & 1) || zz != 9900.0f) {
                    pos[2] = zz;
                    speed[0] *= 0.75f;
                    speed[1] *= 0.75f;
                    speed[2] = -0.75f * speed[2];
                    if (fabs(speed[0]) < 4.0) {
                        speed[0] = 0.0f;
                    }

                    if (fabs(speed[1]) < 4.0) {
                        speed[1] = 0.0f;
                    }

                    if (fabs(speed[2]) < 8.0) {
                        speed[2] = 0.0f;
                        flags |= 1;
                    }

                    rotSpeed[0] = 0.75f * rotSpeed[0];
                    rotSpeed[2] = 0.75f * rotSpeed[2];
                    if (abs(rotSpeed[0]) < 16) {
                        rotSpeed[0] = 0;
                    }

                    if (abs(rotSpeed[2]) < 16) {
                        rotSpeed[2] = 0;
                    }

                    if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                        rotSpeed[0] = rotSpeed[2] = 0;
                        age = cnt = FADE_TIME;
                        flags |= 2;
                    }
                }
            }
            else if ((cnt & 1) && (flags & 3) == 1) {
                speed[0] *= 0.75f;
                speed[1] *= 0.75f;
                speed[2] = -0.75f * speed[2];
                if (fabs(speed[0]) < 4.0) {
                    speed[0] = 0.0f;
                }

                if (fabs(speed[1]) < 4.0) {
                    speed[1] = 0.0f;
                }

                if (fabs(speed[2]) < 8.0) {
                    speed[2] = 0.0f;
                    flags |= 1;
                }

                rotSpeed[0] = 0.75f * rotSpeed[0];
                rotSpeed[2] = 0.75f * rotSpeed[2];
                if (abs(rotSpeed[0]) < 16) {
                    rotSpeed[0] = 0;
                }

                if (abs(rotSpeed[2]) < 16) {
                    rotSpeed[2] = 0;
                }

                if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                    rotSpeed[0] = rotSpeed[2] = 0;
                    age = cnt = FADE_TIME;
                    flags |= 2;
                }
            }

            FadeOut((int)DELAY, lifeTime);
            break;
        }
        case 87:
        case 88:
        case 6:
        case 0:
            if (flags) {
                if (!(temp[0].f < pos[2])) {
                    ccParticleGenerator* gp;
                    sceVu0FVECTOR tp;
                    sceVu0FVECTOR rp;
                    int sr = -1;
                    int rc;

                    effSkillBreakSE(pos, param);
                    sceVu0CopyVector(tp, pos);
                    tp[2] = temp[0].f;
                    if (checkCameraShakeRange(tp)) {
                        cameraShake(0, 1, 10, 0);
                    }

                    if (param & 0x14) {
                        ClearVector(rp);
                        rp[0] = DEG2RAD(-0x4000);
                        effSmokeRock(tp, rp, 45.0f, 2, 9, sr);
                    }
                    else if (param & 0x80) {
                        ClearVector(rp);
                        rp[0] = DEG2RAD(-0x4000);
                        effDarkSmoke(tp, rp, 45.0f, 9);
                    }

                    switch (param) {
                    case 0x4:
                        rc = 6;
                        break;
                    case 0x10:
                        rc = 1;
                        break;
                    case 0x80:
                        rc = 4;
                        break;
                    default:
                        rc = 1;
                        break;
                    }

                    tp[2] += 20.0f;
                    effFlareRing(tp, rc);
                    if (rc == 1) {
                        gp = new ccParticleGenerator(&particleGeneratorTbl[91], 0, 0, 0, 0);
                        sceVu0CopyVector(gp->pos, tp);
                        startParticleGenerator(gp);
                        gp = new ccParticleGenerator(&particleGeneratorTbl[93], 0, 0, 0, 0);
                        sceVu0CopyVector(gp->pos, tp);
                        startParticleGenerator(gp);
                    }

                    flags = 0;
                    age = cnt = lifeTime - 3;
                }
                else {
                    speed[2] -= 3.2f;
                    offset[2] += speed[2];
                }
            }
            break;
        case -14:
            if (cnt == 20) {
                sceVu0FVECTOR tp;
                ccEffect2* eff2;
                ccParticleGenerator* gp;
                ccThunderBoltElement* bep;

                pos[2] = temp[0].f;
                eff2 = effc->NewEffect2(0);
                bep = new ccThunderBoltElement(pos, 1, 1.0f, 1, &skillThunderEff);
                eff2->effPtr = bep;
                ccSeOn3D(0x29, pos);
                effSkillBreakSE(pos, param);
                if (checkCameraShakeRange(pos)) {
                    cameraShake(0, 1, 10, 0);
                }

                sceVu0CopyVector(tp, pos);
                tp[2] += 20.0f;
                effFlareRing(tp, 2);
                gp = new ccParticleGenerator(&particleGeneratorTbl[190], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, tp);
                startParticleGenerator(gp);
                gp = new ccParticleGenerator(&particleGeneratorTbl[191], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, tp);
                startParticleGenerator(gp);
                age = cnt = lifeTime;
            }
            break;
        case 2:
            if (!(ccCheckTarget(targetPtr) & 0xFF) || (targetPtr->condition.dead != 0 && targetPtr->condition.dead != 5)) {
                endFlag = 1;
            }
            else {
                ccParticleGenerator* gp;
                sceVu0FVECTOR pp;

                if (cnt == 0) {
                    ZeroVector(pp);
                    pp[2] = temp[1].f;
                    gp = new ccParticleGenerator(&particleGeneratorTbl[222], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    sceVu0CopyVector(gp->offset, pp);
                    startParticleGenerator(gp);
                }
                else if (cnt == 15) {
                    ZeroVector(pp);
                    pp[2] = temp[1].f;
                    gp = new ccParticleGenerator(&particleGeneratorTbl[223], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    sceVu0CopyVector(gp->offset, pp);
                    startParticleGenerator(gp);
                }
                else if (cnt == 25) {
                    ZeroVector(pp);
                    pp[2] = temp[1].f;
                    gp = new ccParticleGenerator(&particleGeneratorTbl[224], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    sceVu0CopyVector(gp->offset, pp);
                    startParticleGenerator(gp);
                }
                else if (cnt == 40) {
                    gp = new ccParticleGenerator(&particleGeneratorTbl[225], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                    gp = new ccParticleGenerator(&particleGeneratorTbl[226], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                }
                else if (cnt == 50) {
                    ccSeOn3D(0x54, posT);
                }
            }
            break;
        case 3: {
            int fadeInTime = 10;
            int fadeOutTime = 5;

            if (cnt == fadeInTime) {
                speed[2] = (20.0f - offset[2]) / (lifeTime - fadeInTime - fadeOutTime);
            }
            if (!PC_DynamicTimestepActive()) {

                if (cnt < lifeTime - fadeOutTime) {
                    offset[2] += speed[2];
                }

                rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x800);
            }
            break;
        }
        case 4: {
            ccParticleGenerator* gp;
            sceVu0FVECTOR pp;

            if (cnt == 0) {
                effTransferRing(targetPtr, temp[0].f);
            }
            else if (cnt == 3) {
                effTransferRing(targetPtr, temp[0].f);
            }
            else if (cnt == 6) {
                effTransferRing(targetPtr, temp[0].f);
            }
            else if (cnt == 10) {
                ZeroVector(pp);
                pp[2] = temp[0].f;
                gp = new ccParticleGenerator(&particleGeneratorTbl[82], 0, 0, 0, 0);
                gp->SyncPos(PosOf(targetPtr));
                sceVu0CopyVector(gp->offset, pp);
                startParticleGenerator(gp);
            }
            break;
        }
        case -25:
            if (cnt == 0) {
                ccParticleGenerator* gp;
                sceVu0FVECTOR pp;

                ZeroVector(pp);
                pp[2] = temp[0].f;
                gp = new ccParticleGenerator(&particleGeneratorTbl[82], 0, 0, 0, 0);
                gp->SyncPos(PosOf(targetPtr));
                sceVu0CopyVector(gp->offset, pp);
                startParticleGenerator(gp);
            }
            break;
        case -1:
        case -2:
        case -3: {
            sceVu0FVECTOR pp;
            int pgt1[3] = { 95, 99, 103 };
            int pgt2[3] = { 97, 101, 105 };
            int pgt3[3] = { 96, 100, 104 };
            int pgt4[3] = { 98, 102, 106 };
            ccParticleGenerator* gp;

            if (!(ccCheckTarget(targetPtr) & 0xFF)) {
                endFlag = 1;
            }
            else {
                switch (cnt) {
                case 12:
                    gp = new ccParticleGenerator(&particleGeneratorTbl[pgt1[-id - 1]], 0, 0, 0, 0);
                    ZeroVector(pp);
                    pp[2] = temp[0].f;
                    sceVu0CopyVector(gp->offset, pp);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                    gp = new ccParticleGenerator(&particleGeneratorTbl[pgt2[-id - 1]], 0, 0, 0, 0);
                    ZeroVector(pp);
                    pp[2] = temp[0].f;
                    sceVu0CopyVector(gp->offset, pp);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                    break;
                case 55:
                    gp = new ccParticleGenerator(&particleGeneratorTbl[pgt3[-id - 1]], 0, 0, 0, 0);
                    ZeroVector(pp);
                    pp[2] = temp[0].f;
                    sceVu0CopyVector(gp->offset, pp);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                    break;
                case 30:
                    gp = new ccParticleGenerator(&particleGeneratorTbl[pgt4[-id - 1]], 0, 0, 0, 0);
                    ZeroVector(pp);
                    pp[2] = temp[0].f;
                    sceVu0CopyVector(gp->offset, pp);
                    gp->SyncPos(PosOf(targetPtr));
                    startParticleGenerator(gp);
                    break;
                }
            }
            break;
        }
        case -4:
            if (cnt == 13 || cnt == 20) {
                ccParticleGenerator* gp;

                gp = new ccParticleGenerator(&particleGeneratorTbl[109], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, pos);
                startParticleGenerator(gp);
            }
            break;
        case -5: {
            sceVu0FMATRIX m;
            sceVu0FVECTOR sp;
            sceVu0FVECTOR a;
            int rn;
            float r = 75.0f;
            float sc = 1.8f;

            rn = rand() >> 3;
            a[0] = 0.0f;
            a[1] = DEG2RAD((rn << 8) & 0xFC00);
            a[2] = DEG2RAD(rn % 0x3000 + 0x1000);
            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, a);
            ClearVector(a);
            a[1] = -1.0f * ((100.0f - (rn >> 16) % 20) / 100.0f) * r;
            sceVu0ApplyMatrix(a, m, a);
            sceVu0AddVector(a, a, pos);
            a[3] = 1.0f;
            ZeroVector(sp);
            ccParticleExplode(a, speed, sc, param);
            break;
        }
        case -6:
            if (cnt == lifeTime) {
                ccParticleGenerator* gp;

                gp = new ccParticleGenerator(&particleGeneratorTbl[119], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, pos);
                gp->pTexMod = param;
                startParticleGenerator(gp);
            }
            break;
        case -7: {
            ccParticleGenerator* gp;
            sceVu0FVECTOR pos;

            switch (cnt) {
            case 12:
                gp = new ccParticleGenerator(&particleGeneratorTbl[126], 0, 0, 0, 0);
                ZeroVector(pos);
                pos[2] = 0.5f * targetPtr->base->height;
                sceVu0CopyVector(gp->offset, pos);
                gp->SyncPos(PosOf(targetPtr));
                startParticleGenerator(gp);
                gp = new ccParticleGenerator(&particleGeneratorTbl[127], 0, 0, 0, 0);
                ZeroVector(pos);
                pos[2] = 0.5f * targetPtr->base->height;
                sceVu0CopyVector(gp->offset, pos);
                gp->SyncPos(PosOf(targetPtr));
                startParticleGenerator(gp);
                break;
            case 30:
                gp = new ccParticleGenerator(&particleGeneratorTbl[128], 0, 0, 0, 0);
                ZeroVector(pos);
                pos[2] = 0.5f * targetPtr->base->height;
                sceVu0CopyVector(gp->offset, pos);
                gp->SyncPos(PosOf(targetPtr));
                startParticleGenerator(gp);
                break;
            }
            break;
        }
        case -8:
        case -9:
        case -10:
        case -11:
            EffHalt();
            break;
        case 42:
        case 43:
        case 44:
        case 45: {
            float zz;
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            if (speed[2] < -3.0f && (cnt & 3) == (sn & 3)) {
                zz = ccLandHitCheck2(pos, speed[2] - 20.0f, 0x20000000);
                if ((flags & 1) || zz != 9900.0f) {
                    pos[2] = zz;
                    speed[0] *= 0.75f;
                    speed[1] *= 0.75f;
                    speed[2] = -0.75f * speed[2];
                    if (fabs(speed[0]) < 4.0) {
                        speed[0] = 0.0f;
                    }

                    if (fabs(speed[1]) < 4.0) {
                        speed[1] = 0.0f;
                    }

                    if (fabs(speed[2]) < 8.0) {
                        speed[2] = 0.0f;
                        flags |= 1;
                    }

                    rotSpeed[0] = 0.75f * rotSpeed[0];
                    rotSpeed[2] = 0.75f * rotSpeed[2];
                    if (abs(rotSpeed[0]) < 16) {
                        rotSpeed[0] = 0;
                    }

                    if (abs(rotSpeed[2]) < 16) {
                        rotSpeed[2] = 0;
                    }

                    if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                        rotSpeed[0] = rotSpeed[2] = 0;
                        age = cnt = FADE_TIME;
                        flags |= 2;
                    }
                }
            }
            else if ((cnt & 1) && (flags & 3) == 1) {
                speed[0] *= 0.75f;
                speed[1] *= 0.75f;
                speed[2] = -0.75f * speed[2];
                if (fabs(speed[0]) < 4.0) {
                    speed[0] = 0.0f;
                }

                if (fabs(speed[1]) < 4.0) {
                    speed[1] = 0.0f;
                }

                if (fabs(speed[2]) < 8.0) {
                    speed[2] = 0.0f;
                    flags |= 1;
                }

                rotSpeed[0] = 0.75f * rotSpeed[0];
                rotSpeed[2] = 0.75f * rotSpeed[2];
                if (abs(rotSpeed[0]) < 16) {
                    rotSpeed[0] = 0;
                }

                if (abs(rotSpeed[2]) < 16) {
                    rotSpeed[2] = 0;
                }

                if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                    rotSpeed[0] = rotSpeed[2] = 0;
                    age = cnt = FADE_TIME;
                    flags |= 2;
                }
            }

            FadeOut((int)DELAY, lifeTime);
            break;
        }
        case 46:
        case 47:
        case 48:
        case 49: {
            float zz;
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            if (speed[2] < -3.0f && (cnt & 3) == (sn & 3)) {
                zz = ccLandHitCheck2(pos, speed[2] - 20.0f, 0x20000000);
                if ((flags & 1) || zz != 9900.0f) {
                    pos[2] = zz;
                    speed[0] *= 0.75f;
                    speed[1] *= 0.75f;
                    speed[2] = -0.75f * speed[2];
                    if (fabs(speed[0]) < 4.0) {
                        speed[0] = 0.0f;
                    }

                    if (fabs(speed[1]) < 4.0) {
                        speed[1] = 0.0f;
                    }

                    if (fabs(speed[2]) < 8.0) {
                        speed[2] = 0.0f;
                        flags |= 1;
                    }

                    rotSpeed[0] = 0.75f * rotSpeed[0];
                    rotSpeed[2] = 0.75f * rotSpeed[2];
                    if (abs(rotSpeed[0]) < 16) {
                        rotSpeed[0] = 0;
                    }

                    if (abs(rotSpeed[2]) < 16) {
                        rotSpeed[2] = 0;
                    }

                    if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                        rotSpeed[0] = rotSpeed[2] = 0;
                        age = cnt = FADE_TIME;
                        flags |= 2;
                    }
                }
            }
            else if ((cnt & 1) && (flags & 3) == 1) {
                speed[0] *= 0.75f;
                speed[1] *= 0.75f;
                speed[2] = -0.75f * speed[2];
                if (fabs(speed[0]) < 4.0) {
                    speed[0] = 0.0f;
                }

                if (fabs(speed[1]) < 4.0) {
                    speed[1] = 0.0f;
                }

                if (fabs(speed[2]) < 8.0) {
                    speed[2] = 0.0f;
                    flags |= 1;
                }

                rotSpeed[0] = 0.75f * rotSpeed[0];
                rotSpeed[2] = 0.75f * rotSpeed[2];
                if (abs(rotSpeed[0]) < 16) {
                    rotSpeed[0] = 0;
                }

                if (abs(rotSpeed[2]) < 16) {
                    rotSpeed[2] = 0;
                }

                if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                    rotSpeed[0] = rotSpeed[2] = 0;
                    age = cnt = FADE_TIME;
                    flags |= 2;
                }
            }

            FadeOut((int)DELAY, lifeTime);
            break;
        }
        case 50:
        case 51:
        case 52:
        case 53:
        case 54:
        case 55:
            FadeOut(5, lifeTime);
            break;
        case 19:
        case 20:
        case 21:
            if (cnt == 30) {
                ccSeOn3D(0x4F, pos);
            }
            break;
        case 56:
            if (cnt == 12) {
                effSummonsShockWave(pos, param, level);
            }

            if (flags == 0 && cnt == 22) {
                sceVu0FVECTOR pp;

                ClearVector(pp);
                pp[0] = DEG2RAD(-0x4000);
                effSmmonsFragment(pos, pp, 40.0f, level * 2 + 6, param);
            }
            break;
        case 66:
        case 67:
        case 68:
        case 69:
        case 70:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75:
        case 76:
        case 77:
        case 78: {
            float zz;
            float DELAY = 10.0f;
            short FADE_TIME = lifeTime - (int)DELAY;

            if (speed[2] < -3.0f && (cnt & 3) == (sn & 3)) {
                zz = ccLandHitCheck2(pos, speed[2] - 20.0f, 0x20000000);
                if ((flags & 1) || zz != 9900.0f) {
                    pos[2] = zz;
                    speed[0] *= 0.75f;
                    speed[1] *= 0.75f;
                    speed[2] = -0.75f * speed[2];
                    if (fabs(speed[0]) < 4.0) {
                        speed[0] = 0.0f;
                    }

                    if (fabs(speed[1]) < 4.0) {
                        speed[1] = 0.0f;
                    }

                    if (fabs(speed[2]) < 8.0) {
                        speed[2] = 0.0f;
                        flags |= 1;
                    }

                    rotSpeed[0] = 0.75f * rotSpeed[0];
                    rotSpeed[2] = 0.75f * rotSpeed[2];
                    if (abs(rotSpeed[0]) < 16) {
                        rotSpeed[0] = 0;
                    }

                    if (abs(rotSpeed[2]) < 16) {
                        rotSpeed[2] = 0;
                    }

                    if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                        rotSpeed[0] = rotSpeed[2] = 0;
                        age = cnt = FADE_TIME;
                        flags |= 2;
                    }
                }
            }
            else if ((cnt & 1) && (flags & 3) == 1) {
                speed[0] *= 0.75f;
                speed[1] *= 0.75f;
                speed[2] = -0.75f * speed[2];
                if (fabs(speed[0]) < 4.0) {
                    speed[0] = 0.0f;
                }

                if (fabs(speed[1]) < 4.0) {
                    speed[1] = 0.0f;
                }

                if (fabs(speed[2]) < 8.0) {
                    speed[2] = 0.0f;
                    flags |= 1;
                }

                rotSpeed[0] = 0.75f * rotSpeed[0];
                rotSpeed[2] = 0.75f * rotSpeed[2];
                if (abs(rotSpeed[0]) < 16) {
                    rotSpeed[0] = 0;
                }

                if (abs(rotSpeed[2]) < 16) {
                    rotSpeed[2] = 0;
                }

                if (speed[0] == 0.0f && speed[1] == 0.0f && speed[2] == 0.0f) {
                    rotSpeed[0] = rotSpeed[2] = 0;
                    age = cnt = FADE_TIME;
                    flags |= 2;
                }
            }

            FadeOut((int)DELAY, lifeTime);
            break;
        }
        case -12:
        case -13:
            if (!(ccCheckTarget(targetPtr) & 0xFF)) {
                endFlag = 1;
            }
            else if (age == lifeTime) {
                int sw;

                if (id == -13) {
                    sw = 1;
                }
                else {
                    sw = 0;
                }

                if (flags) {
                    effSkillExecSummonsCircle(targetPtr, offset, param, sw);
                }
                else {
                    effSkillExecCircle(targetPtr, offset, param, sw);
                }
            }
            break;
        case -16: {
            int a;
            int b;

            a = velocity;
            switch (level) {
            case 1:
                velocity += 8.0f / lifeTime;
                break;
            case 2:
                velocity += 14.0f / lifeTime;
                break;
            case 3:
                velocity += 20.0f / lifeTime;
                break;
            case 4:
                velocity += 26.0f / lifeTime;
                break;
            }

            b = velocity;
            b -= a;
            for (; b != 0; b--) {
                effSkillTornadeObjPos(posT, offset, speed, param);
            }
            break;
        }
        case -17: {
            int i;
            sceVu0FVECTOR tp;
            ccEffect2* eff2;
            ccEffTimeTbl* ttp;
            ccThunderBoltElement* bep;

            ttp = tornadeThunderTbl[param];
            if (cnt == (int)(float)ttp[flags].time) {
                i = ttp[flags].param;
                ccTransPosW2P(tp, posT);
                sceVu0AddVector(tp, tp, offset);
                tp[3] = 1.0f;
                ccTransPosP2W(tp, tp);
                for (; i != 0; i--) {
                    eff2 = effc->NewEffect2(1);
                    bep = new ccThunderBoltElement(tp, 1, 250.0f, abs(ccRand() & 7) + 1, &skillThunderEff2);
                    eff2->effPtr = bep;
                }

                flags++;
            }
            break;
        }
        case 102:
        case 103:
        case 104:
        case 105:
        case 106:
        case 107:
        case 108:
        case 109:
        case 110:
        case 111:
        case 112:
            if (flags) {
                float dd;
                sceVu0FVECTOR sp;
                int* sw = (int*)temp[0].i;
                int maxFragmentTbl[4] = { 6, 8, 10, 12 };

                if (ccCheckTarget(targetPtr)) {
                    sceVu0CopyVector(sp, targetPtr->pos);
                    sp[2] += 0.5f * targetPtr->base->height;
                    sceVu0SubVector(sp, sp, pos);
                    dd = sqrtf(sceVu0InnerProduct(sp, sp));
                    if (dd < fabs(velocity)) {
                        (*sw)++;
                        endFlag = 1;
                    }
                }
                else {
                    (*sw)++;
                    endFlag = 1;
                }

                if (endFlag != 1 && age >= lifeTime - 1) {
                    (*sw)++;
                    endFlag = 1;
                }
            }
            break;
        case -18: {
            int maxTbl[4] = { 8, 16, 24, 32 };
            float rr;
            float c;
            int td;
            int a;
            int b;

            if (temp[3].i == 0) {
                a = temp[2].f;
                if (maxTbl[level - 1] < 20) {
                    c = 1.0f;
                }
                else {
                    c = maxTbl[level - 1] / 20.0f;
                }

                temp[2].f += c;
                b = temp[2].f;
                b -= a;
                while (b != 0) {
                    rr = 15.0f * cnt;
                    td = 0.033f * rr;
                    rr += 100.0f;
                    if (ccCheckTarget(targetPtr)) {
                        effSkillChargeObj(targetPtr, rr, param, (int*)&temp[0], cnt >> 1);
                    }

                    b--;
                    if (++temp[1].i >= maxTbl[level - 1]) {
                        temp[3].i = 1;
                    }
                }
            }
            else if (temp[0].i >= maxTbl[level - 1] + 1) {
                endFlag = 1;
            }

            if (age >= lifeTime - 2) {
                temp[0].i = 99;
            }
            break;
        }
        case -19:
            if (!(cnt & 3)) {
                if (flags++ < level) {
                    ccParticleGenerator* gp;

                    gp = new ccParticleGenerator(&particleGeneratorTbl[211], 0, 0, 0, 0);
                    gp->SyncPos(*posPtr);
                    startParticleGenerator(gp);
                }
                else {
                    endFlag = 1;
                }
            }
            break;
        case -20:
            if (!(ccCheckTarget(targetPtr) & 0xFF)) {
                endFlag = 1;
            }
            else {
                ccParticleGenerator* gp;

                if (cnt == 4) {
                    gp = new ccParticleGenerator(&particleGeneratorTbl[214], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    gp->pTexMod = tableAbilityUpS3[checkEffAbilityColor(param)];
                    startParticleGenerator(gp);
                }
                else if (cnt == 10) {
                    gp = new ccParticleGenerator(&particleGeneratorTbl[215], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    gp->pTexMod = tableAbilityUpS4[checkEffAbilityColor(param)];
                    startParticleGenerator(gp);
                }

                if (10 < cnt) {
                    endFlag = 1;
                }
            }
            break;
        case -21:
            if (!(ccCheckTarget(targetPtr) & 0xFF)) {
                endFlag = 1;
            }
            else {
                ccParticleGenerator* gp;
                sceVu0FVECTOR p;

                if ((cnt - 30) % 45 == 0) {
                    gp = new ccParticleGenerator(&particleGeneratorTbl[212], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    gp->pTexMod = tableAbilityUpS1[checkEffAbilityColor(param)];
                    startParticleGenerator(gp);
                    gp = new ccParticleGenerator(&particleGeneratorTbl[213], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    ZeroVector(p);
                    p[2] += 50.0f;
                    sceVu0CopyVector(gp->offset, p);
                    gp->pTexMod = tableAbilityUpS2[checkEffAbilityColor(param)];
                    startParticleGenerator(gp);
                }
                else if ((cnt - 30) % 45 == 20) {
                    gp = new ccParticleGenerator(&particleGeneratorTbl[214], 0, 0, 0, 0);
                    gp->SyncPos(PosOf(targetPtr));
                    gp->pTexMod = tableAbilityUpS3[checkEffAbilityColor(param)];
                    startParticleGenerator(gp);
                }
            }
            break;
        case -22:
            if (!(ccCheckTarget(targetPtr) & 0xFF)) {
                endFlag = 1;
            }
            else if ((cnt - 30) % 30 == 0) {
                ccParticleGenerator* gp;
                sceVu0FVECTOR p;

                gp = new ccParticleGenerator(&particleGeneratorTbl[220], 0, 0, 0, 0);
                gp->SyncPos(PosOf(targetPtr));
                gp->pTexMod = tableAbilityDownS1[checkEffAbilityColor(param)];
                startParticleGenerator(gp);
                gp = new ccParticleGenerator(&particleGeneratorTbl[221], 0, 0, 0, 0);
                gp->SyncPos(PosOf(targetPtr));
                gp->pTexMod = tableAbilityDownS2[checkEffAbilityColor(param)];
                startParticleGenerator(gp);
                gp = new ccParticleGenerator(&particleGeneratorTbl[219], 0, 0, 0, 0);
                gp->SyncPos(PosOf(targetPtr));
                ZeroVector(p);
                p[2] += 50.0f;
                sceVu0CopyVector(gp->offset, p);
                gp->pTexMod = tableAbilityDownS3[checkEffAbilityColor(param)];
                startParticleGenerator(gp);
            }
            break;
        case -23:
            if (cnt < 2) {
                int i;
                int n;
                float f;
                sceVu0FVECTOR fc;
                sceVu0FMATRIX mat;
                ccParticle* p;

                for (i = 0; i < 5; i++) {
                    p = ccParticleSetup(0x66, pos, 12, 0, 0);
                    if (p) {
                        n = rand() >> 3;
                        ZeroVector(fc);
                        f = DEG2RAD(n & 0x7C0);
                        fc[0] = sinf(f);
                        fc[1] = -1.0f * cosf(f);
                        f = DEG2RAD((n >> 3) & 0xFF00);
                        sceVu0UnitMatrix(mat);
                        sceVu0RotMatrixY(mat, mat, f);
                        sceVu0ApplyMatrix(fc, mat, fc);
                        sceVu0Normalize(p->dirc, fc);
                        p->dirc[3] = 1.0f;
                        sceVu0UnitMatrix(mat);
                        sceVu0RotMatrixX(mat, mat, rot[0]);
                        sceVu0RotMatrixZ(mat, mat, rot[2]);
                        sceVu0ApplyMatrix(p->dirc, mat, p->dirc);
                        p->dirc[3] = 1.0f;
                        p->speed = 30.0f - 21.0f * ((rand() >> 3) % 101) / 100.0f;
                        sceVu0ScaleVector(p->velocity, p->dirc, p->speed);
                        p->fadeInD = 0x400;
                        p->fadeOutD = 0x71;
                        p->gene = &hitPhotonDummyG;
                    }
                }
            }
            else {
                endFlag = 1;
            }
            break;
        case -24: {
            int a;
            int b;

            a = temp[2].f;
            temp[2].f += temp[1].f;
            b = temp[2].f;
            b -= a;
            if (b > 0) {
                if (ccCheckTarget(targetPtr) && ccCheckTarget((ccChar*)temp[0].i)) {
                    effDrain(targetPtr, (ccChar*)temp[0].i, param, b);
                }

                flags -= b;
            }

            if (flags <= 0) {
                endFlag = 1;
            }
            break;
        }
        case -26: {
            ccEffect* ep;
            // Unused
            int fadeInTime = 8;
            int fadeOutTime = 10;
            int startTime = 0;
            int animTime = startTime + 20;
            int countTime = animTime + 10;
            int damageTime = countTime + 50;
            ccParticleGenerator* gp;
            sceVu0FVECTOR op;

            if (cnt == 0) {
                effSBLockonMark(pos);
                ccSeOn3D(0x66, pos);
            }

            if (cnt == countTime) {
                temp[0].i = (spointer)effSBStackNum(pos);
                ccSeOn3D(0x67, pos);
                effStackRangeRing(pos, flags + 1);
            }

            if (cnt > countTime && (cnt - countTime - 1) % 5 == 4) {
                ep = (ccEffect*)temp[0].i;
                ep->texAnmPat++;
                flags++;
                if (flags < 8) {
                    ccSeOn3D(0x67, pos);
                    effStackRangeRing(pos, flags + 1);
                }
            }

            if (cnt == damageTime) {
                effSkillBreakSE(pos, 0x10);
                ccMenu->menuNoiz->SetNoizBs(50);
                if (checkCameraShakeRange(pos)) {
                    cameraShake(2, 1, 50, 2);
                }

                ClearVector(op);
                op[0] = DEG2RAD(-0x4000);
                effSmokeRock(pos, op, 55.0f, 2, 12, 0);
                sceVu0CopyVector(op, pos);
                effHugeFlareRing(op, 1);
                gp = new ccParticleGenerator(&particleGeneratorTbl[242], 0, 0, 0, 0);
                sceVu0CopyVector(op, pos);
                op[2] += 20.0f;
                sceVu0CopyVector(gp->pos, op);
                startParticleGenerator(gp);
                gp = new ccParticleGenerator(&particleGeneratorTbl[243], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, pos);
                startParticleGenerator(gp);
            }
            break;
        }
        case 168:
            (ccDrawEnv::active)->ResetShadowAlpha(0x80);
            break;
        }
    }
    else if (id == 168) {
        (ccDrawEnv::active)->ResetShadowAlpha(0x80);
    }
    if (id == 3 && PC_DynamicTimestepActive()) {
        ccStepTransferRingDynamic(this);
    }
end:
    if (PC_IsFixedTick()) {
        cnt++;
        if (lifeTime != -1 && age++ > lifeTime) {
            endFlag = 1;
        }
    }

    ccSys->spadAdrs = (upointer)s;
}

void ccEffect::FadeIn(int fadeInTime, int tt)
{
    int timeCnt = tt;

    if (timeCnt < 0) {
        timeCnt = cnt;
    }



    if (timeCnt <= fadeInTime) {
        transparency = (float)timeCnt / fadeInTime;
    }
    else {
        transparency = 1.0f;
    }
}

void ccEffect::FadeOut(int fadeOutTime, int tt)
{
    if (cnt >= tt - fadeOutTime) {
        transparency = (float)(tt - cnt) / fadeOutTime;
        if (transparency < 0.0f) {
            transparency = 0.0f;
        }
    }
    else {
        transparency = 1.0f;
    }
}

void ccEffect::FadeInOut(int fadeInTime, int fadeOutTime, int life)
{
    if (cnt <= fadeInTime) {
        transparency = (float)cnt / fadeInTime;
    }
    else if (cnt >= life - fadeOutTime) {
        transparency = (float)(life - cnt) / fadeOutTime;
        if (transparency < 0.0f) {
            transparency = 0.0f;
        }
    }
    else {
        transparency = 1.0f;
    }
}

void ccEffect2::InitEffect(int effectID)
{
    id = effectID;
    status = 1;
    lifeTime = -1;
    age = 0;
    cnt = 0;
    endFlag = 0;

    targetPtr = 0;
    effPtr = 0;
}

void ccEffect2::Main()
{



    if (endFlag == 1) {
        status = 0;

        switch (id) {
        case 0:
        case 1: {
            ccThunderBoltElement* bep;



            bep = (ccThunderBoltElement*)effPtr;


            if (bep) {
                delete bep;
            }
            break;
        }
        }

        effPtr = 0;
        return;
    }







    switch (id) {
    case 0:
    case 1: {
        ccThunderBoltElement* bep;



        bep = (ccThunderBoltElement*)effPtr;

        if (!bep->EndFlg) {
            bep->Draw();
        }
        else {
            endFlag = 1;
            delete bep;
            effPtr = 0;
        }
        break;
    }
    }
    if (PC_IsFixedTick()) {




        cnt++;


        if (lifeTime != -1) {
            if (age++ > lifeTime) {
                endFlag = 1;
            }
        }
    }
}

ccEffect* effHitMark(float* pos)
{



    ccParticleHitMark(pos);

    return 0;
}

ccEffect* effHitRing(float* pos, float* rot)
{
    ccEffect* eff;



    eff = effc->NewEffect(131, 0);

    if (eff) {


        eff->lifeTime = 15;


        sceVu0CopyVector(eff->pos, pos);


        sceVu0CopyVector(eff->rot, rot);


        eff->zyxFlag = 0;


        static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
        static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(0xBF), (ccClutChunk*)ccParticleAdrs(0xBE));
    }

    return eff;
}

ccEffect* effHitPhoton(float* pos, float* rot)
{
    ccEffect* eff;


    eff = effc->NewEffect(-23, 0);

    if (eff) {


        sceVu0CopyVector(eff->pos, pos);


        sceVu0CopyVector(eff->rot, rot);
    }


    return eff;
}

ccEffect* effHitMarkStr(float* pos, float* rot, ccLayer* layerPtr)
{
    ccEffect* eff;



    eff = effcStr->NewEffectStr(0, layerPtr);

    if (eff) {


        sceVu0CopyVector(eff->pos, pos);


        SetEffClut(eff->effPtr, hitMarkStrClut);
    }



    eff = effcStr->NewEffectStr(1, layerPtr);

    if (eff) {


        eff->lifeTime = 15;


        sceVu0CopyVector(eff->pos, pos);


        sceVu0CopyVector(eff->rot, rot);


        eff->zyxFlag = 0;


        static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
        static_cast<ccClump*>(eff->effPtr)->ChangeClut(hitRingStrClut2, hitRingStrClut1);
    }


    eff = effcStr->NewEffectStr(-1, layerPtr);

    if (eff) {


        sceVu0CopyVector(eff->pos, pos);


        sceVu0CopyVector(eff->rot, rot);
    }

    return eff;
}

ccEffect* effAttributeGuard(ccChar* target, ccChar* attacker)
{
    ccEffect* eff;
    float size;
    sceVu0FVECTOR pos, rot, a, b, scale;



    if (!ccCheckTarget(target)) {
        return 0;
    }


    if (!ccCheckTarget(attacker)) {
        return 0;
    }

    eff = effc->NewEffect(170, 0);

    if (eff) {


        SetTarget(eff, target);

        sceVu0CopyVector(pos, target->pos);
        pos[2] += 0.5f * target->base->height;
        ZeroVector(rot);


        if (target == attacker) {
            sceVu0CopyVector(b, target->dirc);
            rot[2] = b[2];
        }
        else {
            sceVu0CopyVector(a, target->pos);
            a[2] = 0.0f;
            sceVu0CopyVector(b, attacker->pos);
            b[2] = 0.0f;
            sceVu0SubVector(b, b, a);
            rot[2] = DEG2RAD(RAD2DEG(atan2f(b[1], b[0])) + 0x4000);
        }


        sceVu0CopyVector(eff->pos, pos);


        sceVu0CopyVector(eff->rot, rot);


        switch (ccCheckObjectSize(target)) {
        case 4:
            size = 1.0f;
            break;
        case 3:

            size = 2.0f;
            break;
        case 1:

            size = 3.5f;
            break;
        }


        sceVu0ScaleVector(scale, oneVector, size);
        sceVu0CopyVector(eff->scale, scale);


        sceVu0CopyVector(pos, target->pos);
        ccSeOn3D(0x63, pos);
    }

    return eff;
}

ccEffect* effAttributeCritical(ccChar* target)
{
    ccEffect* eff;
    int col1;
    sceVu0FVECTOR pos;



    eff = effc->NewEffect(169, 0);

    if (eff) {
        SetTarget(eff, target);


        ZeroVector(pos);

        pos[2] = 0.5f * target->base->height;
        sceVu0CopyVector(eff->offset, pos);

        eff->lifeTime = 50;
        eff->velocity = 10.0f;
        eff->temp[0].f = 0.0f;


        switch (target->CheckCharAttribute(1)) {
        case 2:
            col1 = 0xED;
            break;

        case 3:
            col1 = 0xEE;
            break;

        case 4:
            col1 = 0xEF;
            break;

        case 5:
            col1 = 0xF0;
            break;

        case 6:
            col1 = 0xF1;
            break;

        case 7:
            col1 = 0xF2;
            break;

        default:
            col1 = 0xED;
            break;
        }


        SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(col1));


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }


    return eff;
}

ccEffect* effHealSkill(ccChar* target, int id)
{
    int level = id - 0x95;





    return effHeal(target, level);
}

ccEffect* effHeal(ccChar* target, int level)
{
    ccEffect* eff;
    sceVu0FVECTOR p;


    eff = effc->NewEffect(130, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->posPtr = (float (*)[4])target->pos;
    }

    eff = effc->NewEffect(-19, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->level = level;


        eff->posPtr = (float (*)[4])target->pos;


        ccParticleHeal(target, 1);


        sceVu0CopyVector(p, target->pos);
        ccSeOn3D(0x4B, p);
    }

    return 0;
}

ccEffect* effFlareRing(float* pos, int col)
{
    ccEffect* eff;
    int clt;

    eff = AllocEffect(7);
    if (eff) {
        eff->lifeTime = 15;
        sceVu0CopyVector(eff->pos, pos);
        if (col > 0 && col < 7) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            switch (col) {
            case 1:
                clt = 0xBF;
                break;
            case 2:
                clt = 0xC0;
                break;
            case 3:
                clt = 0xC1;
                break;
            case 4:
                clt = 0xC2;
                break;
            case 5:
                clt = 0xC3;
                break;
            case 6:
                clt = 0xC4;
                break;
            }

            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(clt), (ccClutChunk*)ccParticleAdrs(0xBE));
        }
    }

    return eff;
}

ccEffect* effHugeFlareRing(float* pos, int col)
{
    ccEffect* eff;
    int clt;

    eff = AllocEffect(171);
    if (eff) {
        eff->lifeTime = 20;
        sceVu0CopyVector(eff->pos, pos);
        if (col > 0 && col < 7) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            switch (col) {
            case 1:
                clt = 0xBF;
                break;
            case 2:
                clt = 0xC0;
                break;
            case 3:
                clt = 0xC1;
                break;
            case 4:
                clt = 0xC2;
                break;
            case 5:
                clt = 0xC3;
                break;
            case 6:
                clt = 0xC4;
                break;
            }

            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(clt), (ccClutChunk*)ccParticleAdrs(0xBE));
        }
    }

    return eff;
}

ccEffect* effStackRangeRing(float* pos, int range)
{ // FAKEMATCH
    ccEffect* eff = 0;
    int life = 9;


    eff = AllocEffect(172);

    if (eff) {
        sceVu0CopyVector(eff->pos, pos);

        eff->temp[0].f = 1.0f;
        eff->temp[1].f = 0.0f;
        eff->param = range;

        switch (range) {
        case 1:
            eff->temp[0].f = 1.0f;
            break;
        case 2:

            eff->temp[0].f = 1.5f;
            break;
        case 3:

            eff->temp[0].f = 2.0f;
            break;
        case 4:

            eff->temp[0].f = 2.5f;
            break;
        case 5:

            eff->temp[0].f = 3.0f;
            break;
        case 6:

            eff->temp[0].f = 3.5f;
            break;
        case 7:

            eff->temp[0].f = 4.0f;
            break;
        case 8:

            eff->temp[0].f = 4.5f;
            life += 11;
            break;
        }


        eff->lifeTime = (float)life;
    }





    return eff;
}

ccEffect* effAfterDrain(ccChar* target, int size)
{
    ccEffect* eff;
    int t;



    if (size == -1) {
        switch (ccCheckObjectSize(target)) {
        case 4:
            size = 0;
            break;

        case 3:
            size = 1;
            break;

        case 1:
            size = 2;
            break;
        }
    }

    switch (size) {
    case 0:
    case 1:
    case 2:
        t = size + 12;
        break;
    }

    eff = effc->NewEffect(t, 0);

    if (eff) {
        sceVu0CopyVector(eff->pos, target->pos);

        SetTarget(eff, target);
    }

    return eff;
}

static inline void EffAssert(unsigned char c)
{
    if (!c) {
        CC_HALT()
    }
}

ccEffect* effMeteoFireBall2(float* p, ccChar* t, int atr)
{
    ccParticleGenerator* gp;
    ccEffect* eff1;
    ccEffect* eff2;
    sceVu0FVECTOR r, pp;
    float z0, z1, z2;
    int i;
    int p1 = -1;
    int p2 = -1;
    int p3 = -1;
    short et[4][3] = { { 185, 186, 187 }, { 87, 88, 89 }, { -1, -1, -1 }, { 188, -1, -1 } };
    int rn;


    switch (atr) {
    case 0x4:
        p1 = 0x57;
        p3 = 0;
        break;
    case 0x10:

        p1 = 6;
        p2 = 5;
        p3 = 1;
        break;
    case 0x40:

        p1 = -14;
        p3 = 2;
        break;
    case 0x80:

        p1 = 0x58;
        p3 = 3;
        break;
    }




    EffAssert(ccCheckTarget(t));

    eff1 = effc->NewEffect(p1, 0);

    if (eff1) {
        eff1->lifeTime = 300;
        eff1->param = atr;
        sceVu0CopyVector(eff1->offset, p);
        SetTarget(eff1, t);

        switch (p3) {
        case 1:
            ClearVector(r);
            r[0] = DEG2RAD(0x4000);
            sceVu0CopyVector(eff1->rot, r);
            break;
        case 3:

            ClearVector(r);
            r[0] = DEG2RAD(0x2000);
            sceVu0CopyVector(eff1->rot, r);
            sceVu0ScaleVector(eff1->scale, oneVector, 4.0f);



            static_cast<ccClump*>(eff1->effPtr)->SetFogSw(1);

            break;
        default:




            ClearVector(r);
            rn = rand() >> 3;
            r[0] = DEG2RAD(rn & 0x7000);
            r[1] = DEG2RAD((rn << 4) & 0x7000);
            r[2] = DEG2RAD((rn << 8) & 0xF000);
            sceVu0CopyVector(eff1->rot, r);




            if (p3 == 0) {
                static_cast<ccClump*>(eff1->effPtr)->SetFogSw(1);
            }
            break;
        }



        eff1->speed[2] = -20.0f;

        t->GetPos(r);
        sceVu0AddVector(r, r, p);
        r[2] = p[2];
        sceVu0CopyVector(eff1->pos, r);

        eff1->flags = 1;

        if (p2 > 0) {
            eff2 = effc->NewEffect(p2, 0);

            if (eff2) {
                eff2->lifeTime = 300;
                eff2->linkPtr = eff1;
            }
        }



        t->GetPos(pp);
        z0 = pp[2];
        sceVu0AddVector(pp, pp, p);
        pp[3] = 1.0f;
        z2 = -1.0f * (500.0f + pp[2]);
        z1 = ccLandHitCheck2(pp, z2, 0x20000000);
        if (z1 == 9900.0f) {
            eff1->temp[0].f = z0;
        }
        else {
            eff1->temp[0].f = z1;
        }



        for (i = 0; i < 3; i++) {
            if (et[p3][i] > 0) {

                gp = new ccParticleGenerator(&particleGeneratorTbl[et[p3][i]], 0, 0, 0, 0);

                gp->SyncPos(eff1->pos);
                gp->syncSW = &eff1->flags;
                startParticleGenerator(gp);
            }
        }
    }

    return eff1;
}

ccEffect* effSmokeRock(float* p, float* r, float v, int, int n, int c)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn, i, ts, tf;
    float x;


    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);


        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        eff = effc->NewEffect((rn & 0xF) % 3 + 9, 0);
        if (eff) {
            eff->lifeTime = 90;
            sceVu0CopyVector(eff->pos, p);
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;

            tf = -1;
            switch (c) {
            case 0:
                ts = 0xBD;

                break;
            case -1:
            default:
                ts = 0x55;
                tf = 0x56;
                break;
            }



            static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);




            gp = new ccParticleGenerator(&particleGeneratorTbl[ts], 0, 0, 0, 0);

            gp->SyncPos(eff->pos);
            startParticleGenerator(gp);


            if (tf > 0) {

                gp = new ccParticleGenerator(&particleGeneratorTbl[tf], 0, 0, 0, 0);

                gp->SyncPos(eff->pos);
                startParticleGenerator(gp);
            }
        }
    }

    return eff;
}

ccEffect* effLevelUp(ccChar* t)
{
    ccEffect* eff;

    eff = AllocEffect(2);
    if (eff) {
        SetTarget(eff, t);
        eff->lifeTime = 80;
        eff->velocity = 10.0f;
        eff->temp[0].f = 0.0f;
        eff->temp[1].f = t->base->height + 20.0f;
        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);
        eff->layer = effSBL;
    }

    return eff;
}

ccEffect* effTransferRing(ccChar* t, float offZ)
{
    ccEffect* eff;

    sceVu0FVECTOR p;

    eff = effc->NewEffect(3, 0);

    if (eff) {
        eff->lifeTime = 40;
        ClearVector(p);
        sceVu0CopyVector(eff->scale, p);
        p[2] = offZ;
        sceVu0CopyVector(eff->offset, p);
        p[2] = DEG2RAD(rand() & 0x3F00);
        sceVu0CopyVector(eff->rot, p);

        SetTarget(eff, t);
        eff->temp[0].f = 0.0f;
    }

    return eff;
}

ccEffect* effTransfer(ccChar* t)
{
    ccEffect* eff;
    sceVu0FVECTOR p;

    eff = AllocEffect(4);
    if (eff) {
        SetTarget(eff, t);
        eff->lifeTime = 12;
        eff->temp[0].f = t->base->height + 20.0f;
        sceVu0CopyVector(p, t->pos);
        ccSeOn3D(0x4C, p);
    }

    return eff;
}

ccEffect* effWarpTransfer(ccChar* t)
{
    ccEffect* eff;
    sceVu0FVECTOR p;

    eff = AllocEffect(-25);
    if (eff) {
        SetTarget(eff, t);
        eff->lifeTime = 2;
        eff->temp[0].f = t->base->height + 20.0f;
        sceVu0CopyVector(p, t->pos);
        ccSeOn3D(0x4C, p);
    }

    return eff;
}

ccEffect* effTransferStr(float* pos, float offZ, ccLayer* layerPtr)
{
    ccEffect* eff;



    eff = effcStr->NewEffectStr(-2, layerPtr);

    if (eff) {
        eff->lifeTime = 50;
        sceVu0CopyVector(eff->pos, pos);
        eff->offset[2] = offZ;
    }

    return eff;
}

int effSmoke(float* pos, float* speed, float scale, int life, int id, unsigned short f_in, unsigned short f_out)
{
    ccParticle* pp;
    int rn;

    rn = rand() >> 3;
    pp = ccParticleSetup(id, pos, life - 0.5f * life * (rn % 101) / 100.0f, 0, &ccpgSmoke);
    if (pp) {
        sceVu0CopyVector(pp->velocity, speed);
        pp->speed = fabs(sqrtf(sceVu0InnerProduct(pp->velocity, pp->velocity)));
        pp->scale[0] = pp->scale[1] = pp->size = scale;
        pp->fadeInD = f_in;
        pp->fadeOutD = f_out;
        pp->rotate[3] = (rn >> 3) & 0xFFF0;
        return 1;
    }

    return 0;
}

int effSmokeN(float* pos, float* speed, float scale, int life, int id, unsigned short f_in, unsigned short f_out)
{
    ccParticle* pp;
    int rn;

    rn = rand() >> 3;
    pp = ccParticleSetup(id, pos, life - 0.5f * life * (rn % 101) / 100.0f, 0, &ccpgSmoke);
    if (pp) {
        pp->distSW = 0;
        sceVu0CopyVector(pp->velocity, speed);
        pp->speed = fabs(sqrtf(sceVu0InnerProduct(pp->velocity, pp->velocity)));
        pp->scale[0] = pp->scale[1] = pp->size = scale;
        pp->fadeInD = f_in;
        pp->fadeOutD = f_out;
        pp->rotate[3] = (rn >> 3) & 0xFFF0;
        return 1;
    }

    return 0;
}


static inline float* WorldPosOf(ccCoord* c)
{
    return c->lwMatrix[3];
}

int ccEffPawSmoke(ccChar* tp, float speed)
{
    int c;
    int ha;
    ccObj* op;
    sceVu0FVECTOR lp;
    sceVu0FVECTOR rp;
    sceVu0FVECTOR p;
    sceVu0FVECTOR s;
    sceVu0FMATRIX m;

    sceVu0CopyVector(p, tp->dirc);
    sceVu0UnitMatrix(m);
    sceVu0RotMatrixZ(m, m, p[2]);
    op = (ccObj*)tp->clump->GetObjAdrsF("OBJ_t0 l foot", 0, 0);
    op->UpdateLWMatrix();
    sceVu0CopyVector(lp, WorldPosOf(op));
    lp[3] = 1.0f;
    op = (ccObj*)tp->clump->GetObjAdrsF("OBJ_t0 r foot", 0, 0);
    op->UpdateLWMatrix();
    sceVu0CopyVector(rp, WorldPosOf(op));
    rp[3] = 1.0f;
    if (lp[2] < rp[2]) {
        sceVu0CopyVector(p, lp);
    }
    else {
        sceVu0CopyVector(p, rp);
    }

    ccLandHitCheck(p, 0x20000000);
    switch (ha = checkHitResultAttlibute() & 0xF0F0F0) {
    case 0x606060:
    case 0x505050:
    case 0x404040:
    case 0xE0E0E0:
    case 0xD0D0D0:
    case 0xC0C0C0:
    case 0x90B0C0:
    case 0x7090A0:
    case 0x507080:
    case 0x405060:
    case 0x304050:
        c = 4;
        break;
    case 0x8080F0:
    case 0x70C0E0:
    case 0x60B0D0:
    case 0xC0D000:
    case 0xB0C000:
        return 0;
    default:
        c = 0x85;
        break;
    }

    ClearVector(s);
    s[1] = 0.1f * (0.0375f * (-1.0f * speed) * (10 - rand() % 5));
    sceVu0ApplyMatrix(s, m, s);
    return PawSmoke(p, s, 1.5f, 10, c, 0x400, 0x40);
}

ccEffect* effIceRock(float* p, float* r, float v, float s, int n)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FVECTOR scale;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;
    scale[0] = scale[1] = scale[2] = s;
    scale[3] = 1.0f;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);


        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        eff = effc->NewEffect(rn % 4 + 15, 0);
        if (eff) {
            eff->lifeTime = 90;
            sceVu0CopyVector(eff->pos, p);
            sceVu0CopyVector(eff->scale, scale);
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);


            eff->speed[2] *= 0.6f;
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0xF00;
            eff->rotSpeed[2] = (rn >> 8) & 0xF00;



            static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
        }
    }

    return eff;
}

int effOpenBox(float* pos)
{





    ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[94], 0, 0, 0, 0);

    sceVu0CopyVector(gp->pos, pos);
    startParticleGenerator(gp);

    return 1;
}

ccEffect* effResurrect(ccChar* tp)
{
    ccEffect* eff;
    ccParticleGenerator* gp;
    sceVu0FVECTOR pos;


    eff = effc->NewEffect(-1, 0);

    if (eff) {

        eff->lifeTime = 120;
        SetTarget(eff, tp);
        eff->temp[0].f = 0.5f * tp->base->height;



        gp = new ccParticleGenerator(&particleGeneratorTbl[61], 0, 0, 0, 0);


        ZeroVector(pos);
        pos[2] = 100.0f + tp->base->height;
        sceVu0CopyVector(gp->offset, pos);
        gp->SyncPos(PosOf(tp));
        startParticleGenerator(gp);
    }

    return eff;
}

ccEffect* effCure(ccChar* tp)
{
    ccEffect* eff;
    ccParticleGenerator* gp;
    sceVu0FVECTOR pos;


    eff = effc->NewEffect(-2, 0);

    if (eff) {

        eff->lifeTime = 120;
        SetTarget(eff, tp);
        eff->temp[0].f = 0.5f * tp->base->height;



        gp = new ccParticleGenerator(&particleGeneratorTbl[107], 0, 0, 0, 0);


        ZeroVector(pos);
        pos[2] = 100.0f + tp->base->height;
        sceVu0CopyVector(gp->offset, pos);
        gp->SyncPos(PosOf(tp));
        startParticleGenerator(gp);
    }

    return eff;
}

ccEffect* effSanity(ccChar* tp)
{
    ccEffect* eff;
    ccParticleGenerator* gp;
    sceVu0FVECTOR pos;


    eff = effc->NewEffect(-3, 0);

    if (eff) {

        eff->lifeTime = 120;
        SetTarget(eff, tp);
        eff->temp[0].f = 0.5f * tp->base->height;



        gp = new ccParticleGenerator(&particleGeneratorTbl[108], 0, 0, 0, 0);


        ZeroVector(pos);
        pos[2] = 100.0f + tp->base->height;
        sceVu0CopyVector(gp->offset, pos);
        gp->SyncPos(PosOf(tp));
        startParticleGenerator(gp);
    }

    return eff;
}

ccEffect* effProtect(ccChar* target, int sw, int size)
{
    ccEffect* eff;
    int t;




    if (size == -1) {
        switch (ccCheckObjectSize(target)) {
        case 4:
            size = 0;
            break;

        case 3:
            size = 1;
            break;

        case 1:
            size = 2;
            break;
        }
    }


    if (sw) {

        switch (size) {









        case 0:
        case 1:
        case 2:
            t = size + 0x16;
            break;
        }
    }
    else {
        switch (size) {








        case 0:
        case 1:
        case 2:
            t = size + 0x13;
            break;
        }
    }

    eff = effc->NewEffect(t, 0);

    if (eff) {
        sceVu0CopyVector(eff->pos, target->pos);
        SetTarget(eff, target);
        eff->posPtr = (float (*)[4])target->pos;


        if (sw) {
            ccSeOn3D(0x50, eff->pos);
        }
    }

    return eff;
}

ccEffect* effVirusCrystal(float* pos)
{
    ccEffect* eff;



    eff = effc->NewEffect(-4, 0);

    if (eff) {

        eff->lifeTime = 60;
        sceVu0CopyVector(eff->pos, pos);



        ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[109], 0, 0, 0, 0);


        sceVu0CopyVector(gp->pos, pos);
        startParticleGenerator(gp);
    }

    return eff;
}

static inline void InitFragment(ccEffect* eff, float* p, float* a, float speed, float v, float r, int rn, int c)
{
    sceVu0ScaleVector(eff->speed, a, speed);
    eff->velocity = v;
    eff->rotSpeed[0] = (rn >> 4) & 0x3C00;
    eff->rotSpeed[2] = (rn >> 8) & 0x3C00;
    eff->rot[0] += DEG2RAD(eff->rotSpeed[0] * 3);
    eff->rot[2] += DEG2RAD(eff->rotSpeed[2] * 3);
    sceVu0Normalize(a, eff->speed);
    sceVu0ScaleVector(a, a, r * ((100.0f - (rn >> 16) % 50) / 100.0f));
    sceVu0AddVector(a, a, p);
    eff->lifeTime = 90;
    sceVu0CopyVector(eff->pos, a);
    if (c) {
        static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
        static_cast<ccClump*>(eff->effPtr)->ChangeClut(WoodClt2, WoodClt1);
    }
}

ccEffect* effWoodFragment(float* p, float* d, float v, float r, int n, int c)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(rn % 0x3000 + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);
        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, d);
        sceVu0ApplyMatrix(a, m, a);
        eff = effc->NewEffect((rn & 0xF) % 3 + 0x19, 0);
        if (eff) {
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            InitFragment(eff, p, a, v * x, v, r, rn, c);
        }
    }

    return eff;
}

ccEffect* effEggshellFragment(float* p, float* d, float v, float r, int n, int c)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(rn % 0x3000 + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);
        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, d);
        sceVu0ApplyMatrix(a, m, a);
        eff = effc->NewEffect((rn & 0xF) % 3 + 0x8a, 0);
        if (eff) {
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            InitFragment(eff, p, a, v * x, v, r, rn, c);
        }
    }

    return eff;
}

ccEffect* effPotFragment(float* p, float* d, float v, float r, int n, int c)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(rn % 0x3000 + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);
        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, d);
        sceVu0ApplyMatrix(a, m, a);
        eff = effc->NewEffect((rn & 0xF) % 3 + 0x8e, 0);
        if (eff) {
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            InitFragment(eff, p, a, v * x, v, r, rn, c);
        }
    }

    return eff;
}

ccEffect* effBoneFragment(float* p, float* d, float v, float r, int n, int c)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(rn % 0x3000 + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);
        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, d);
        sceVu0ApplyMatrix(a, m, a);
        eff = effc->NewEffect((rn & 0xF) % 3 + 0x92, 0);
        if (eff) {
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            InitFragment(eff, p, a, v * x, v, r, rn, c);
        }
    }

    return eff;
}

static inline void StartTableGenerator(int n, float* pos)
{
    ccParticleGenerator* gp;

    gp = new ccParticleGenerator(&particleGeneratorTbl[n], 0, 0, 0, 0);
    if (gp) {
        sceVu0CopyVector(gp->pos, pos);
        startParticleGenerator(gp);
    }
}

int effCrushBarrel(float* p, int c)
{
    sceVu0FVECTOR pp, tt;
    int n = 15;
    float r = 50.0f, v = 18.0f;

    sceVu0CopyVector(pp, p);
    pp[2] += r;
    ZeroVector(tt);
    tt[0] = DEG2RAD(-0x4000);
    effWoodFragment(p, tt, v, r, n, c);
    StartTableGenerator(110, p);

    return 1;
}

int effCrushEgg(float* p, int c)
{
    sceVu0FVECTOR pp, tt;
    int n = 15;
    float r = 50.0f, v = 18.0f;

    sceVu0CopyVector(pp, p);
    pp[2] += r;
    ZeroVector(tt);
    tt[0] = DEG2RAD(-0x4000);
    effEggshellFragment(p, tt, v, r, n, c);
    StartTableGenerator(110, p);

    return 1;
}

int effCrushPot(float* p, int c)
{
    sceVu0FVECTOR pp, tt;
    int n = 15;
    float r = 50.0f, v = 18.0f;

    sceVu0CopyVector(pp, p);
    pp[2] += r;
    ZeroVector(tt);
    tt[0] = DEG2RAD(-0x4000);
    effPotFragment(p, tt, v, r, n, c);
    StartTableGenerator(110, p);

    return 1;
}

int effCrushCorpse(float* p, int c)
{
    sceVu0FVECTOR pp, tt;
    int n = 15;
    float r = 50.0f, v = 18.0f;

    sceVu0CopyVector(pp, p);
    pp[2] += r;
    ZeroVector(tt);
    tt[0] = DEG2RAD(-0x4000);
    effBoneFragment(p, tt, v, r, n, c);
    StartTableGenerator(110, p);

    return 1;
}

ccEffect* effOpenTrapBox(float* p, int bc, int sc)
{
    ccEffect* eff;
    sceVu0FVECTOR pp, tt;
    int n = 15;
    int m;
    float r = 50.0f;
    float v = 18.0f;


    eff = effc->NewEffect(-5, 0);

    if (eff) {

        eff->lifeTime = 5;
        sceVu0CopyVector(eff->pos, p);
        if (sc == 0) {
            m = 1;
        }
        else {
            m = 0;
        }
        eff->param = m;

        sceVu0CopyVector(pp, p);
        pp[2] += r;


        if (bc) {
            ZeroVector(tt);
            tt[0] = DEG2RAD(-0x4000);
            effWoodFragment(p, tt, v, r, n, bc);
        }


        StartTableGenerator(sc + 110, p);


        ccSeOn3D(0x27, p);
    }

    return eff;
}

ccEffect* effRemoveTrap(float* p, int t1, int t2)
{
    int tx1 = 0x65;
    int tx2 = 0x76;
    ccEffect* eff;
    ccParticleGenerator* gp;

    if (t1 != -1) {
        tx1 = t1;
    }
    if (t2 != -1) {
        tx2 = t2;
    }

    eff = effc->NewEffect(-6, 0);

    if (eff) {

        eff->lifeTime = 5;
        sceVu0CopyVector(eff->pos, p);
        eff->param = tx2;



        gp = new ccParticleGenerator(&particleGeneratorTbl[118], 0, 0, 0, 0);


        sceVu0CopyVector(gp->pos, p);
        gp->pTexMod = tx1;
        startParticleGenerator(gp);
    }

    return eff;
}

int effFountain(float* p, int* sw)
{
    ccParticleGenerator* gp;




    gp = new ccParticleGenerator(&particleGeneratorTbl[120], 0, 0, 0, 0);


    sceVu0CopyVector(gp->pos, p);
    gp->syncSW = sw;
    startParticleGenerator(gp);



    gp = new ccParticleGenerator(&particleGeneratorTbl[121], 0, 0, 0, 0);


    sceVu0CopyVector(gp->pos, p);
    gp->syncSW = sw;
    startParticleGenerator(gp);

    return 1;
}

int effBossRoomEntrance(float* p, int* sw)
{






    ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[122], 0, 0, 0, 0);


    if (gp) {
        sceVu0CopyVector(gp->pos, p);
        gp->syncSW = sw;
        startParticleGenerator(gp);
    }
    return 1;
}

int effDungeonEntranceColor[7] = { -1, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B };

int effDungeonEntrance(float* p, int* sw, int col)
{






    ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[238], 0, 0, 0, 0);
    int tx;

    if (gp) {
        sceVu0CopyVector(gp->pos, p);
        gp->syncSW = sw;

        tx = effDungeonEntranceColor[col];
        if (tx != -1) {
            gp->pTexMod = tx;
        }
        startParticleGenerator(gp);
    }
    return 1;
}

int effUseSymbol(float* p)
{
    ccParticleGenerator* gp;




    gp = new ccParticleGenerator(&particleGeneratorTbl[123], 0, 0, 0, 0);


    sceVu0CopyVector(gp->pos, p);
    startParticleGenerator(gp);



    gp = new ccParticleGenerator(&particleGeneratorTbl[124], 0, 0, 0, 0);


    sceVu0CopyVector(gp->pos, p);
    startParticleGenerator(gp);

    return 1;
}

int effStatueOfGod(float* p, int* sw)
{





    ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[125], 0, 0, 0, 0);


    sceVu0CopyVector(gp->pos, p);
    gp->syncSW = sw;
    startParticleGenerator(gp);

    return 1;
}

ccEffect* effEvolvePG(ccChar* tp)
{

    ccEffect* eff;

    eff = effc->NewEffect(-7, 0);

    if (eff) {
        eff->lifeTime = 120;
        SetTarget(eff, tp);
    }

    return eff;
}

int effGrowPG(ccChar* tp)
{






    ccParticleGenerator* gp = new ccParticleGenerator(&particleGeneratorTbl[129], 0, 0, 0, 0);
    sceVu0FVECTOR p;

    sceVu0CopyVector(p, tp->pos);
    p[2] = 0.5f * tp->base->height;
    sceVu0CopyVector(gp->pos, p);
    startParticleGenerator(gp);

    return 1;
}

int effMagicAttackSign(ccChar* tp, int atr)
{
    ccParticleGenerator* gp;
    sceVu0FVECTOR pp;
    int p1;
    int p2;

    switch (atr) {
    case 0x4:
        p1 = 0x88;
        p2 = 0x8C;
        break;

    case 0x8:
        p1 = 0x82;
        p2 = 0x89;
        break;

    case 0x10:
        p1 = 0x83;
        p2 = 0x8B;
        break;

    case 0x20:
        p1 = 0x85;
        p2 = 0x8A;
        break;

    case 0x40:
        p1 = 0x84;
        p2 = 0x8C;
        break;

    case 0x80:
        p1 = 0x86;
        p2 = 0x8D;
        break;

    default:
        return 0;
    }



    gp = new ccParticleGenerator(&particleGeneratorTbl[p1], 0, 0, 0, 0);


    ZeroVector(pp);
    pp[2] = 20.0f;
    sceVu0CopyVector(gp->offset, pp);
    gp->SyncPos(PosOf(tp));
    startParticleGenerator(gp);



    gp = new ccParticleGenerator(&particleGeneratorTbl[p2], 0, 0, 0, 0);


    gp->SyncPos(PosOf(tp));
    startParticleGenerator(gp);

    return 1;
}

ccEffect* effUpheavalFragment(sceVu0FVECTOR p, sceVu0FVECTOR r, float v, int n, int atr)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn, i;
    int life = -1;
    float x;
    int p1;
    int p2 = -1;
    int p3 = -1;
    ccEff* tex;


    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(0x1800 - (rn & 0xFC0));
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        switch (atr) {
        case 0:
            p1 = (rand() >> 3) % 4 + 0x2A;
            life = 45;
            break;

        case 1:
            p1 = (rand() >> 3) % 4 + 0x2E;
            life = 45;
            break;

        case 2:
            p1 = 0x32;
            p2 = (rand() >> 3) % 4;
            life = 25;
            break;

        case 3:
            p1 = 0x33;
            p2 = 0x97;
            p3 = 0x96;
            life = 25;
            break;
        }


        eff = effc->NewEffect(p1, 0);
        if (eff) {
            eff->lifeTime = life;
            sceVu0CopyVector(eff->pos, p);
            if (atr == 2) {


                tex = TexOf(eff);
                tex->patNum = p2;
                tex->rotate = DEG2RAD((rand() >> 3) & 0xF800);
            }
            if (atr == 3) {
                static_cast<ccEff*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(p3));
            }

            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0x3C0;
            eff->rotSpeed[2] = (rn >> 8) & 0x3C0;

            if (atr == 0) {
                sceVu0ScaleVector(a, oneVector, 0.3f);
                sceVu0CopyVector(eff->scale, a);
            }

            if (atr == 1) {
                sceVu0ScaleVector(a, oneVector, 0.3f);
                sceVu0CopyVector(eff->scale, a);
            }



            if (atr == 0 || atr == 1) {
                static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
            }


            if (atr == 2) {
                static_cast<ccEff*>(eff->effPtr)->SetPrim((static_cast<ccEff*>(eff->effPtr)->GetPrim() & ~0x20) | 0x20);
            }
        }
    }

    return eff;
}

ccEffect* effUpheavalFlash(float* p, sceVu0FVECTOR r, float v, int n, int atr)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn, i;
    float x;
    int p1;
    int p2 = -1;
    int p3 = -1;



    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(0x1800 - (rn & 0xFC0));
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        switch (atr) {
        case 0:
            p1 = 0x34;
            p2 = 0x79;
            p3 = 0x76;
            break;

        case 1:
            p1 = 0x35;
            break;

        case 2:
            p1 = 0x36;
            p2 = 0x77;
            p3 = 0x76;
            break;

        case 3:
            p1 = 0x37;
            p2 = 0x78;
            p3 = 0x76;
            break;
        }

        eff = effc->NewEffect(p1, 0);
        if (eff) {
            sceVu0CopyVector(eff->pos, p);
            eff->lifeTime = 25;
            static_cast<ccEff*>(eff->effPtr)->patNum = (rand() >> 3) % 4;
            if (p2 != -1) {
                static_cast<ccEff*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(p3));
            }

            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0x3C0;
            eff->rotSpeed[2] = (rn >> 8) & 0x3C0;
        }
    }

    return eff;
}

ccEffect* effSummonsRing(float* p, int atr, int lvl, int sw)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    int p1;
    int p2;

    eff = effc->NewEffect(0x38, 0);

    if (eff) {


        eff->lifeTime = 40;

        switch (atr) {
        case 0x4:
            p1 = 0;
            p2 = 0xA7;
            break;

        case 0x8:
            p1 = 1;
            p2 = 0;
            break;

        case 0x10:
            p1 = 2;
            p2 = 0xA2;
            break;

        case 0x20:
            p1 = 3;
            p2 = 0xA4;
            break;

        case 0x40:
            p1 = 4;
            p2 = 0xA3;
            break;

        case 0x80:
            p1 = 5;
            p2 = 0xA5;
            break;

        default:
            p1 = 6;
            p2 = 0xA6;
            break;
        }

        eff->param = atr;
        eff->level = lvl;
        sceVu0CopyVector(eff->pos, p);
        eff->flags = sw;

        if (p2) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xA1));
        }



        gp = new ccParticleGenerator(&particleGeneratorTbl[p1 + 150], 0, 0, 0, 0);


        sceVu0CopyVector(gp->pos, p);
        startParticleGenerator(gp);
    }

    return eff;
}

ccEffect* effSummonsElement(float* p, float ofs, float dd, int atr, int sp)
{
    ccEffect* eff;
    sceVu0FVECTOR pos;
    int p2;


    switch (atr) {
    case 0x4:
        p2 = 0x39;
        break;

    case 0x8:
        p2 = 0x3A;
        break;

    case 0x10:
        p2 = 0x3B;
        break;

    case 0x20:
        p2 = 0x3C;
        break;

    case 0x40:
        p2 = 0x3D;
        break;

    case 0x80:
        p2 = 0x3E;
        break;

    default:
        p2 = 0x3F;


        if (sp == 1) {
            p2 = 0xA4;
        }


        if (sp == 2) {
            p2 = 0xA5;
        }
        break;
    }


    eff = effc->NewEffect(p2, 0);

    if (eff) {



        eff->lifeTime = 65;
        sceVu0CopyVector(eff->pos, p);

        pos[0] = 0.5f * ofs;
        pos[1] = 50.0f + pos[0];
        pos[0] = pos[0] + p[2];
        sceVu0CopyVector(eff->offset, pos);

        eff->rotSpeed[2] = RAD2DEG(dd);
    }



    return eff;
}

ccEffect* effSummonsShockWave(float* p, int atr, int lvl)
{
    ccEffect* eff;
    int i;
    int p1;
    int p2;
    for (i = 0; i < 3; i++) {
        p1 = 0x40;
        eff = effc->NewEffect(p1, 0);

        if (eff) {


            eff->lifeTime = 20;

            switch (atr) {

            case 0x4:
                p2 = 0xDF;
                break;

            case 0x8:

                p2 = 0;
                break;

            case 0x10:

                p2 = 0xDA;
                break;

            case 0x20:

                p2 = 0xDC;
                break;

            case 0x40:

                p2 = 0xDB;
                break;

            case 0x80:

                p2 = 0xDD;
                break;

            default:

                p2 = 0xDE;
                break;
            }

            eff->param = i;
            eff->level = lvl;
            sceVu0CopyVector(eff->pos, p);

            if (p2) {
                static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xD9));
            }
        }
    }

    eff = effc->NewEffect(0x41, 0);

    if (eff) {

        eff->lifeTime = 40;

        switch (atr) {

        case 0x4:
            p2 = 0xD8;
            break;


        case 0x8:
            p2 = 0;
            break;


        case 0x10:
            p2 = 0xD3;
            break;


        case 0x20:
            p2 = 0xD5;
            break;


        case 0x40:
            p2 = 0xD4;
            break;


        case 0x80:
            p2 = 0xD6;
            break;


        default:
            p2 = 0xD7;
            break;
        }

        sceVu0CopyVector(eff->pos, p);

        if (p2) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xD2));
        }
    }

    return eff;
}

ccEffect* effSmmonsFragment(float* p, float* r, float v, int num, int atr)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn, i, t;
    float x;
    int p1;
    int p2;
    ccEff* tex;
    for (i = 0; i < num; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD(0x1800 - (rn & 0xFC0));
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        t = 0;

        switch (atr) {


        case 0x4:
            p1 = (rand() >> 3) % 4 + 0x42;
            break;
        case 0x8:


            p1 = (rand() >> 3) % 4 + 0x46;
            break;
        case 0x10:


            p1 = 0x4A;
            p2 = 0x9B;

            t = 1;
            break;


        case 0x20:
            p1 = 0x4B;
            p2 = (rand() >> 3) % 4;
            t = 2;
            break;


        case 0x40:
            p1 = 0x4C;
            break;


        case 0x80:
            p1 = 0x4D;
            break;


        default:
            p1 = 0x4E;
            break;
        }

        eff = effc->NewEffect(p1, 0);
        if (eff) {
            eff->lifeTime = 45;
            sceVu0CopyVector(eff->pos, p);
            if (t == 1) {
                static_cast<ccEff*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0x9A));
            }
            if (t == 2) {
                static_cast<ccEff*>(eff->effPtr)->patNum = p2;
            }

            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0x3C0;
            eff->rotSpeed[2] = (rn >> 8) & 0x3C0;

            if (atr == 0x4) {
                sceVu0ScaleVector(a, oneVector, 0.3f);
                sceVu0CopyVector(eff->scale, a);
            }

            if (atr == 0x8) {
                sceVu0ScaleVector(a, oneVector, 0.3f);
                sceVu0CopyVector(eff->scale, a);
            }

            if (atr == 0x20) {


                tex = TexOf(eff);
                tex->rotate = DEG2RAD((rand() >> 3) & 0xF800);
            }



            switch (atr & 0xFC) {
            case 0x4:
            case 0x8:
                static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
                break;
            }
        }
    }

    return eff;
}

ccEffect* effPhysicalSkillHitShockWave(float* p, int atr)
{
    ccEffect* eff;
    sceVu0FVECTOR sp;
    int i;
    int p1;
    int p2;
    int p3;
    int af = 1;


    ZeroVector(sp);
    sp[0] = DEG2RAD(-0x4000);


    switch (atr) {
    case 0x4:
        p1 = 0xA7;
        p2 = 0xDB;
        p3 = 0xD4;
        effSmokeRock(p, sp, 30.0f, 0, 8, -1);
        break;
    case 0x8:

        p1 = 0;
        p2 = 0;
        p3 = 0;
        effSmokeIce(p, sp, 30.0f, 0.5f, 8);
        break;
    case 0x10:
#pragma stale_hascall(0, 0, 0, 0, 1)
        p1 = 0xA2;
        p2 = 0xDA;
        p3 = 0xD3;
        effSmokeSparks(p, sp, 30.0f, 2.0f, 8);
        break;
    case 0x20:
#pragma stale_hascall(0, 0, 0, 0, 1)
        p1 = 0xA4;
        p2 = 0xDC;
        p3 = 0xD5;
        effSmokeLeaf(p, sp, 30.0f, 1.0f, 16);
        break;
    case 0x40:

        p1 = 0xA3;
        p2 = 0xDB;
        p3 = 0xD4;
        effSmokeElectric(p, sp, 30.0f, 1.0f, 16);
        break;
    case 0x80:

        p1 = 0xA5;
        p2 = 0xDD;
        p3 = 0xD6;
        effSmokeSmoke(p, sp, 30.0f, 2.0f, 8);
        break;
    default:

        p1 = 0xA6;
        p2 = 0xDE;
        p3 = 0xD7;
        af = 0;
        break;
    }


    if (af) {
        effRadiateSomething(p, sp, 30.0f, atr, 8);
    }

    if (checkCameraShakeRange(p)) {


        cameraShake(0, 2, 10, 0);
    }


    ccSeOn3D(0x23, p);

    for (i = 0; i < 5; i++) {

        switch (i) {

        case 0:
            eff = effc->NewEffect(0x4F, 0);

            if (eff) {

                eff->lifeTime = 15;
                eff->param = i;
                eff->level = 1;
                sceVu0CopyVector(eff->pos, p);

                if (p1) {
                    static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                    static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p1), (ccClutChunk*)ccParticleAdrs(0xA1));
                }
            }
            break;

        case 1:
        case 2:
            eff = effc->NewEffect(0x50, 0);

            if (eff) {

                eff->lifeTime = 15;
                eff->param = i - 1;
                eff->level = 1;
                sceVu0CopyVector(eff->pos, p);

                if (p2) {
                    static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                    static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xD9));
                }
            }
            break;
        case 3:
        case 4:

            eff = effc->NewEffect(0x51, 0);

            if (eff) {

                eff->lifeTime = 20;
                eff->param = i - 3;
                eff->level = 1;
                sceVu0CopyVector(eff->pos, p);

                if (p3) {
                    static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                    static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p3), (ccClutChunk*)ccParticleAdrs(0xD2));
                }
            }
            break;
        }
    }

    return eff;
}

ccEffect* effSkillExecRing(ccChar* tp, float* ofst, int atr, int flag)
{
    ccEffect* eff;
    int p2;


    switch (atr & 0xFC) {
    case 0x4:
        p2 = 0xC8;
        break;

    case 0x8:
        p2 = 0xC6;
        break;

    case 0x10:
        p2 = 0xC7;
        break;

    case 0x20:
        p2 = 0;
        break;

    case 0x40:
        p2 = 0xC8;
        break;

    case 0x80:
        p2 = 0xC9;
        break;

    default:
        p2 = 0xCB;
        break;
    }

    eff = effc->NewEffect(0x52, 0);

    if (eff) {


        eff->lifeTime = 20;
        eff->param = flag;
        sceVu0CopyVector(eff->offset, ofst);
        eff->posPtr = (float (*)[4])tp->pos;

        if (p2) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xC5));
        }
    }

    return eff;
}

ccEffect* effSkillExecForceRing(ccChar* tp, int atr, int flag)
{
    ccEffect* eff;
    int p2;


    switch (atr & 0xFC) {
    case 0x4:
        p2 = 0xB5;
        break;

    case 0x8:
        p2 = 0;
        break;

    case 0x10:
        p2 = 0xB0;
        break;

    case 0x20:
        p2 = 0xB2;
        break;

    case 0x40:
        p2 = 0xB1;
        break;

    case 0x80:
        p2 = 0xB3;
        break;

    default:
        p2 = 0xB4;
        break;
    }

    eff = effc->NewEffect(0x53, 0);

    if (eff) {


        eff->lifeTime = 30;
        eff->param = flag;
        eff->posPtr = (float (*)[4])tp->pos;

        if (p2) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xAF));
        }
    }

    return eff;
}

ccEffect* effSkillExecForceRing2(ccChar* tp, int atr, int flag)
{
    ccEffect* eff;
    int p2;


    switch (atr & 0xFC) {
    case 0x4:
        p2 = 0xA7;
        break;

    case 0x8:
        p2 = 0;
        break;

    case 0x10:
        p2 = 0xA2;
        break;

    case 0x20:
        p2 = 0xA4;
        break;

    case 0x40:
        p2 = 0xA3;
        break;

    case 0x80:
        p2 = 0xA5;
        break;

    default:
        p2 = 0xA6;
        break;
    }

    eff = effc->NewEffect(0x54, 0);

    if (eff) {


        eff->lifeTime = 30;
        eff->param = flag;
        eff->posPtr = (float (*)[4])tp->pos;

        if (p2) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(p2), (ccClutChunk*)ccParticleAdrs(0xA1));
        }
    }

    return eff;
}

ccEffect* effSkillExecSummonsCircle(ccChar* tp, float* ofst, int atr, int flag)
{
    ccEffect* eff;
    int p2;


    switch (atr & 0xFC) {
    case 0x4:
        p2 = 0xE6;
        break;

    case 0x8:
        p2 = 0;
        break;

    case 0x10:
        p2 = 0xE1;
        break;

    case 0x20:
        p2 = 0xE3;
        break;

    case 0x40:
        p2 = 0xE2;
        break;

    case 0x80:
        p2 = 0xE4;
        break;

    default:
        p2 = 0xE5;
        break;
    }

    eff = effc->NewEffect(0x55, 0);

    if (eff) {


        eff->lifeTime = 25;
        eff->param = flag;
        sceVu0CopyVector(eff->offset, ofst);
        eff->posPtr = (float (*)[4])tp->pos;

        if (p2) {
            SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(p2));
        }
    }

    return eff;
}

ccEffect* effSkillExecCircle(ccChar* tp, float* ofst, int atr, int flag)
{
    ccEffect* eff;
    int p2;


    switch (atr & 0xFC) {
    case 0x4:
        p2 = 0x82;
        break;

    case 0x8:
        p2 = 0x7E;
        break;

    case 0x10:
        p2 = 0x7F;
        break;

    case 0x20:
        p2 = 0;
        break;
    case 0x40:
        p2 = 0x80;

        break;

    case 0x80:
        p2 = 0x81;
        break;

    default:
        p2 = 0x83;
        break;
    }

    eff = effc->NewEffect(0x56, 0);

    if (eff) {


        eff->lifeTime = 25;
        eff->param = flag;
        sceVu0CopyVector(eff->offset, ofst);
        eff->posPtr = (float (*)[4])tp->pos;

        if (p2) {
            SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(p2));
        }
    }

    return eff;
}

ccEffect* effSkillStart(ccChar* tp, int id, int item, int sw)
{

    return effSkillStart(tp, ccGetSkillParam(id), item, sw);
}

ccEffect* effSkillStart(ccChar* tp, ccSkillParam* skp, int item, int sw)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;
    int atr;
    int p1;

    atr = skp->type;


    if (ccSkillCheckType(skp)) {


        if (sw) {
            p1 = 0xB2;
        }
        else {
            p1 = 0xA4;
        }
    }


    else if (sw) {
        p1 = 0xAB;
    }
    else {
        p1 = 0x9D;
    }


    switch (atr & 0xFC) {
    case 0x4:
        break;
    case 0x8:


        p1 += 1;
        break;
    case 0x10:

        p1 += 2;
        break;
    case 0x20:

        p1 += 3;
        break;
    case 0x40:

        p1 += 4;
        break;
    case 0x80:

        p1 += 5;
        break;
    default:

        p1 += 6;
        break;
    }



    gp = new ccParticleGenerator(&particleGeneratorTbl[p1], 0, 0, 0, 0);


    if (gp) {
        ZeroVector(pos);
        if (sw) {
            pos[2] = tp->base->height;
        }
        sceVu0CopyVector(gp->offset, pos);
        gp->SyncPos(PosOf(tp));
        startParticleGenerator(gp);
    }


    ZeroVector(pos);
    pos[2] = tp->base->height;
    effSkillExecRing(tp, pos, atr, sw);


    if (sw) {
        p1 = -13;
    }
    else {
        p1 = -12;
    }

    eff = effc->NewEffect(p1, 0);

    if (eff) {
        eff->lifeTime = 7;

        eff->param = atr;
        eff->flags = ccSkillCheckType(skp);
        sceVu0CopyVector(eff->offset, pos);
        SetTarget(eff, tp);
    }


    if (!item) {


        effSkillExecForceRing2(tp, atr, sw);


        effSkillExecForceRing(tp, atr, sw);
    }


    sceVu0CopyVector(pos, tp->pos);
    if (tp->base->type & 0x0700000F) {
        ccSeOn3D(0x68, pos);
    }
    else if (tp->base->type & 0xE0) {
        ccSeOn3D(0x9F, pos);
    }

    return eff;
}

ccEffect* effSkillStartEffect(ccChar* tp, int atr, int sw)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;
    int p1;




    if (sw) {
        p1 = 0xB2;
    }
    else {
        p1 = 0xA4;
    }

    switch (atr & 0xFC) {
    case 0x4:
        break;
    case 0x8:


        p1 += 1;
        break;
    case 0x10:

        p1 += 2;
        break;
    case 0x20:

        p1 += 3;
        break;
    case 0x40:

        p1 += 4;
        break;
    case 0x80:

        p1 += 5;
        break;
    default:

        p1 += 6;
        break;
    }



    gp = new ccParticleGenerator(&particleGeneratorTbl[p1], 0, 0, 0, 0);


    if (gp) {
        ZeroVector(pos);
        if (sw) {
            pos[2] = tp->base->height;
        }
        sceVu0CopyVector(gp->offset, pos);
        gp->SyncPos(PosOf(tp));
        startParticleGenerator(gp);
    }


    ZeroVector(pos);
    pos[2] = tp->base->height;
    effSkillExecRing(tp, pos, atr, sw);


    if (sw) {
        p1 = -13;
    }
    else {
        p1 = -12;
    }

    eff = effc->NewEffect(p1, 0);

    if (eff) {
        eff->lifeTime = 7;

        eff->param = atr;
        eff->flags = 1;
        sceVu0CopyVector(eff->offset, pos);
        SetTarget(eff, tp);
    }


    effSkillExecForceRing2(tp, atr, sw);


    effSkillExecForceRing(tp, atr, sw);


    sceVu0CopyVector(pos, tp->pos);
    if (tp->base->type & 0x0700000F) {
        ccSeOn3D(0x68, pos);
    }
    else if (tp->base->type & 0xE0) {
        ccSeOn3D(0x9F, pos);
    }

    return eff;
}

ccEffect* effSkillTornadeRings(ccChar* tp, int atr, int level)
{
    sceVu0FVECTOR tt;



    if (ccCheckTarget(tp)) {
        sceVu0CopyVector(tt, tp->pos);
        return effSkillTornadeRingsPos(tt, atr, level);
    }

    return 0;
}

// CLUT (c1-c3) and texture (tx) selectors
struct TornadeClut {
    int c1;
    int c2;
    int c3;
    int tx;
};

ccEffect* effSkillTornadeRingsPos(float* tpos, int atr, int level)
{
    ccEffect* eff;
    ccParticleGenerator* gp;
    sceVu0FVECTOR p;
    int i;
    TornadeClut c;








    switch (atr & 0xFC) {
    case 0x4:
        c.c1 = 0xB5;
        c.c2 = 0xDF;
        c.c3 = 0xD8;
        c.tx = 0x72;

        break;

    case 0x8:
        c.c1 = 0;
        c.c2 = 0;
        c.c3 = 0;
        c.tx = 0x6E;

        break;

    case 0x10:
        c.c1 = 0xB0;
        c.c2 = 0xDA;
        c.c3 = 0xD3;
        c.tx = 0x97;

        break;

    case 0x20:
        c.c1 = 0xB2;
        c.c2 = 0xDC;
        c.c3 = 0xD5;
        c.tx = 0x99;

        break;

    case 0x40:
        c.c1 = 0xB1;
        c.c2 = 0xDB;
        c.c3 = 0xD4;
        c.tx = 0x98;
        break;
    }









    eff = effc->NewEffect(0x59, 0);

    if (eff) {
        eff->lifeTime = 60;
        eff->param = level - 1;


        eff->temp[0].i = 1;
        sceVu0CopyVector(eff->posT, tpos);
        sceVu0CopyVector(eff->pos, tpos);





        if (c.c1) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c1), (ccClutChunk*)ccParticleAdrs(0xAF));
        }
    }

    for (i = 0; i < 2; i++) {






        eff = effc->NewEffect(0x5A, 0);

        if (eff) {
            eff->lifeTime = 60;
            eff->param = level - 1;
            eff->flags = i;


            eff->temp[0].i = 1;
            sceVu0CopyVector(eff->posT, tpos);
            sceVu0CopyVector(eff->pos, tpos);





            if (c.c2) {
                static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c2), (ccClutChunk*)ccParticleAdrs(0xD9));
            }
        }
    }

    for (i = 0; i < 4; i++) {






        eff = effc->NewEffect(0x5B, 0);

        if (eff) {
            eff->lifeTime = 60;
            eff->param = level - 1;
            eff->flags = i;


            eff->temp[0].i = 1;
            sceVu0CopyVector(eff->posT, tpos);
            sceVu0CopyVector(eff->pos, tpos);





            if (c.c3) {
                static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c3), (ccClutChunk*)ccParticleAdrs(0xD2));
            }
        }
    }



    if (level >= 2) {



        gp = new ccParticleGenerator(
            &particleGeneratorTbl[level + 191],
            &skillTornadeSmokePFF1[level - 1],
            &skillTornadeSmokePFF2[level - 1],
            &skillTornadeSmokePFF3[level - 1],
            0
        );
        sceVu0CopyVector(p, tpos);



        sceVu0CopyVector(gp->pos, p);
        gp->pTexMod = c.tx;
        startParticleGenerator(gp);



        if (atr & 0x40) {

            effSkillTornadeThunderPos(tpos, level);
        }
        else {
            p[0] = DEG2RAD(skillTornadeSmokePFF2[level - 1].rotate * 2);
            p[1] = 0.25f * particleGeneratorTbl[level + 191].pIV;
            p[2] = 0.75f * skillTornadeSmokePFF1[level - 1].force[2];
            p[3] = particleGeneratorTbl[level + 191].gRadius;

            effSkillTornadeObjectPos(tpos, p, atr, level);
        }
    }




    return eff;
}

ccEffect* effSkillTornadeRingsPos(float* tpos, float* offset, int atr, int level)
{
    ccEffect* eff;
    sceVu0FVECTOR pos;
    int i;
    sceVu0FVECTOR p;
    TornadeClut c;



    ccTransPosFW2LW(pos, tpos);






    switch (atr & 0xFC) {
    case 0x4:
        c.c1 = 0xB5;
        c.c2 = 0xDF;
        c.c3 = 0xD8;


        break;

    case 0x8:
        c.c1 = 0;
        c.c2 = 0;
        c.c3 = 0;


        break;

    case 0x10:
        c.c1 = 0xB0;
        c.c2 = 0xDA;
        c.c3 = 0xD3;


        break;

    case 0x20:
        c.c1 = 0xB2;
        c.c2 = 0xDC;
        c.c3 = 0xD5;


        break;

    case 0x40:
        c.c1 = 0xB1;
        c.c2 = 0xDB;
        c.c3 = 0xD4;
        break;
    }










    eff = effc->NewEffect(0x59, 0);

    if (eff) {
        eff->lifeTime = 60;
        eff->param = level - 1;


        eff->temp[0].i = 1;
        sceVu0CopyVector(eff->pos, pos);
        sceVu0CopyVector(eff->posT, pos);





        sceVu0CopyVector(eff->offset, offset);
        if (c.c1) {
            static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
            static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c1), (ccClutChunk*)ccParticleAdrs(0xAF));
        }
    }

    for (i = 0; i < 2; i++) {






        eff = effc->NewEffect(0x5A, 0);

        if (eff) {
            eff->lifeTime = 60;
            eff->param = level - 1;
            eff->flags = i;


            eff->temp[0].i = 1;
            sceVu0CopyVector(eff->pos, pos);
            sceVu0CopyVector(eff->posT, pos);




            sceVu0CopyVector(eff->offset, offset);

            if (c.c2) {
                static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c2), (ccClutChunk*)ccParticleAdrs(0xD9));
            }
        }
    }

    for (i = 0; i < 4; i++) {






        eff = effc->NewEffect(0x5B, 0);

        if (eff) {
            eff->lifeTime = 60;
            eff->param = level - 1;
            eff->flags = i;


            eff->temp[0].i = 1;
            sceVu0CopyVector(eff->pos, pos);
            sceVu0CopyVector(eff->posT, pos);




            sceVu0CopyVector(eff->offset, offset);

            if (c.c3) {
                static_cast<ccClump*>(eff->effPtr)->Duplicate(0x3800);
                static_cast<ccClump*>(eff->effPtr)->ChangeClut((ccClutChunk*)ccParticleAdrs(c.c3), (ccClutChunk*)ccParticleAdrs(0xD2));
            }
        }
    }




    if (level >= 2) {



















        if (atr & 0x40) {

            effSkillTornadeThunderPos(pos, offset, level);
        }
        else {
            p[0] = DEG2RAD(skillTornadeSmokePFF2[level - 1].rotate * 2);
            p[1] = 0.25f * particleGeneratorTbl[level + 191].pIV;
            p[2] = 0.75f * skillTornadeSmokePFF1[level - 1].force[2];
            p[3] = particleGeneratorTbl[level + 191].gRadius;

            effSkillTornadeObjectPos(pos, offset, p, atr, level);
        }
    }




    return eff;
}

void effSkillTornadeSmoke(float* tpos, float* offset, int atr, int)
{
    ccParticleGenerator* gp;
    int c = 1;
    sceVu0FVECTOR p;
    sceVu0FVECTOR tposP;
    switch (atr & 0xFC) {
    case 0x4:
        c = 0x72;
        break;

    case 0x8:
        c = 0x6E;
        break;

    case 0x10:
        c = 0x8;
        break;

    case 0x20:
        c = 0x70;
        break;

    case 0x40:
        c = 0xB;
        break;
    }



    gp = new ccParticleGenerator(&particleGeneratorTbl[196], 0, 0, 0, 0);




    ccTransPosW2P(tposP, tpos);
    sceVu0AddVector(p, tposP, offset);
    ccTransPosP2W(p, p);
    p[2] += 40.0f;
    sceVu0CopyVector(gp->pos, p);
    gp->pTexMod = c;
    startParticleGenerator(gp);
}

ccEffect* effDarkSmoke(float* p, float* r, float v, int n)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        eff = effc->NewEffect(-15, 0);
        if (eff) {
            eff->lifeTime = 60;
            sceVu0CopyVector(eff->pos, p);
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;



            gp = new ccParticleGenerator(&particleGeneratorTbl[189], 0, 0, 0, 0);

            gp->pTexMod = 0x1F;
            gp->SyncPos(eff->pos);
            startParticleGenerator(gp);
        }
    }

    return eff;
}

ccEffect* effRadiateSomething(float* p, float* r, float v, int atr, int n)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    int tex;
    int pat = 0, clt = 0;
    float x;
    float sc;


    switch (atr & 0xFC) {
    case 0x4:
        tex = ((rand() >> 3) & 3) + 0x86;
        sc = 0.5f;
        break;
    case 0x8:

        tex = ((rand() >> 3) & 3) + 0x72;
        sc = 0.5f;
        break;
    case 0x10:

        tex = 0x76;
        pat = (rand() >> 3) & 7;
        clt = 0x97;
        sc = 1.0f;
        break;
    case 0x20:

        tex = 0x77;
        pat = (rand() >> 3) & 3;
        clt = 0x99;
        sc = 1.0f;
        break;
    case 0x40:

        tex = 0x78;
        pat = (rand() >> 3) & 7;
        clt = 0x91;
        sc = 1.0f;
        break;
    case 0x80:

        tex = 0x79;
        pat = (rand() >> 3) & 3;
        sc = 1.0f;
        break;
    }
























    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        eff = effc->NewEffect(tex, 0);
        if (eff) {
            eff->lifeTime = 25;
            sceVu0CopyVector(eff->pos, p);
            eff->texAnmPat = pat;
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, sc * x);
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;
            if (clt) {
                SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(clt));
            }



            switch (atr & 0xFC) {
            case 0x4:
            case 0x8:
                static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
                break;
            }
        }
    }

    return eff;
}

ccEffect* effRadiateSomething2(float* p, float* r, float v, int atr, int n)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    int tex;
    int pat = 0, clt = 0;
    float x;
    float sc;


    switch (atr & 0xFC) {
    case 0x4:
        tex = ((rand() >> 3) & 3) + 0x86;
        sc = 0.5f;
        break;
    case 0x8:

        tex = ((rand() >> 3) & 3) + 0x9B;
        sc = 0.5f;
        break;
    case 0x10:

        tex = 0x9F;
        pat = (rand() >> 3) & 7;
        clt = 0x97;
        sc = 1.0f;
        break;
    case 0x20:

        tex = 0xA0;
        pat = (rand() >> 3) & 3;
        clt = 0x99;
        sc = 1.0f;
        break;
    case 0x40:

        tex = 0xA1;
        pat = (rand() >> 3) & 7;
        clt = 0x91;
        sc = 1.0f;
        break;
    case 0x80:

        tex = 0xA2;
        pat = (rand() >> 3) & 3;
        sc = 1.0f;
        break;
    default:

        tex = 0xA3;


        sc = 1.0f;
        break;
    }



    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);

        eff = effc->NewEffect(tex, 0);
        if (eff) {
            eff->lifeTime = 25;
            sceVu0CopyVector(eff->pos, p);
            eff->texAnmPat = pat;
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, sc * x);
            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v;
            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;
            if (clt) {
                SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(clt));
            }



            switch (atr & 0xFC) {
            case 0x4:
            case 0x8:
                static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
                break;
            }
        }
    }

    return eff;
}

void effSkillTornadeObjectPos(float* tpos, float* v, int atr, int level)
{
    ccEffect* eff;



    eff = effc->NewEffect(-16, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->level = level;


        eff->param = atr;



        sceVu0CopyVector(eff->speed, v);



        sceVu0CopyVector(eff->posT, tpos);
    }
}

void effSkillTornadeObjectPos(float* tpos, float* offset, float* v, int atr, int level)
{
    ccEffect* eff;


    eff = effc->NewEffect(-16, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->level = level;


        eff->param = atr;



        sceVu0CopyVector(eff->speed, v);



        sceVu0CopyVector(eff->posT, tpos);





        sceVu0CopyVector(eff->offset, offset);
    }
}

void effSkillTornadeObjPos(float* tpos, float* offset, float* v, int atr)
{
    ccEffect* eff;
    ccEff* tex;
    float s;
    int rn;
    int p1;
    int en;
    int tn;



    rn = rand() >> 3;
    p1 = rn & 3;

    tn = atr & 0xFC;
    switch (tn) {
    case 0x4:
        en = p1 + 0x5C;

        s = 0.1f * (0.5f * ((rn >> 2) % 7 + 3));
        break;
    case 0x8:

        en = p1 + 0x60;

        s = 0.1f * ((rn >> 2) % 7 + 3);
        break;
    case 0x10:

        en = 0x64;

        s = 0.1f * (4.0f * ((rn >> 2) % 7 + 3));
        break;
    case 0x20:

        en = 0x65;

        s = 1.0f;
        break;
    }

    eff = effc->NewEffect(en, 0);

    if (eff) {


        eff->lifeTime = 35;



        sceVu0CopyVector(eff->speed, v);



        sceVu0CopyVector(eff->posT, tpos);





        eff->velocity = 0.1f * (v[3] * ((rn & 0xFF0) % 7 + 1));


        eff->rotSpeed[2] = rn & 0xF000;


        sceVu0ScaleVector(eff->scale, oneVector, s);


        if (atr & 0x30) {
            tex = TexOf(eff);
            eff->texAnmPat = p1;
            tex->rotate = DEG2RAD((rand() >> 3) & 0xF100);
        }
        else {
            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[1] = (rn >> 8) & 0xF000;
        }



        switch (atr & 0xFC) {
        case 0x4:
        case 0x8:
            static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
            break;
        }



        SetOffset(eff, offset);
    }
}

void effSkillTornadeThunderPos(float* tpos, int level)
{
    ccEffect* eff;



    eff = effc->NewEffect(-17, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->level = level;



        sceVu0CopyVector(eff->posT, tpos);





        eff->param = (level - 1) * 4 + rand() % 4;



        ccSeOn3D(0x44, tpos);
    }
}

void effSkillTornadeThunderPos(float* tpos, float* offset, int level)
{
    ccEffect* eff;



    eff = effc->NewEffect(-17, 0);

    if (eff) {


        eff->lifeTime = 30;


        eff->level = level;



        sceVu0CopyVector(eff->posT, tpos);





        eff->param = (level - 1) * 4 + rand() % 4;


        sceVu0CopyVector(eff->offset, offset);



        ccSeOn3D(0x44, tpos);
    }
}

ccEffect* effSkillChargeObject(ccChar* tp, int atr, int lvl)
{
    ccEffect* eff;


    eff = effc->NewEffect(-18, 0);

    if (eff) {


        eff->lifeTime = 200;


        SetTarget(eff, tp);


        eff->param = atr;


        eff->level = lvl;



        eff->temp[0].f = 0.0f;


        eff->temp[1].f = 0.0f;
    }


    return eff;
}

static float effIV = -4.0f;

void effSkillChargeObj(ccChar* tp, float r, int atr, int* sw, int wait)
{
    ccEffect* eff;
    float sc;
    float rr;
    float rz;
    float d1;
    float d2;
    float v = -40.0f;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR deg;
    sceVu0FVECTOR ap;
    int rn;
    int p1;
    int en;
    ccEff* tex;
    rn = rand() >> 3;
    p1 = rn & 3;

    switch (atr & 0xFC) {
    case 0x8:

        en = p1 + 0x66;
        sc = 0.1f * (0.5f * ((rn >> 2) % 7 + 3));
        break;
    case 0x10:

        en = 0x6A;
        sc = 0.1f * (4.0f * ((rn >> 2) % 7 + 3));
        break;
    case 0x20:

        en = p1 + 0x6B;
        sc = 1.0f;
        break;
    case 0x40:

        en = 0x6F;
        sc = 0.1f * (0.5f * ((rn >> 2) % 7 + 3));
        break;
    case 0x80:

        en = 0x70;
        sc = 0.1f * (2.0f * ((rn >> 2) % 7 + 3));
        break;
    }

    eff = effc->NewEffect(en, 0);

    if (eff) {




        sceVu0CopyVector(cp, tp->pos);
        cp[2] += 0.5f * tp->base->height;


        rr = (r + (rn & 0xFF0) % 20) - 10.0f;
        d1 = DEG2RAD(rn % 0x6000 - 0x2400);
        rz = rr * cosf(d1);
        d2 = DEG2RAD((rn >> 8) & 0xFC00);

        sp[0] = rz * cosf(d2);
        sp[1] = rz * sinf(d2);
        sp[2] = rr * sinf(d1);
        sceVu0AddVector(sp, sp, cp);



        sp[2] += 50.0f;



        if (atr & 0x20) {


            tex = TexOf(eff);
            tex->rotate = DEG2RAD((rand() >> 3) & 0xF800);
        }


        if (atr & 0x80) {
            ZeroVector(deg);
            sceVu0CopyVector(ap, tp->pos);
            sceVu0SubVector(ap, ap, sp);
            deg[2] = DEG2RAD(RAD2DEG(atan2f(ap[1], ap[0])) + 0x4000);
            sceVu0CopyVector(eff->rot, deg);
        }



        switch (atr & 0xFC) {
        case 0x8:
        case 0x20:
        case 0x80:
            static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);
            break;
        }



        sceVu0CopyVector(eff->pos, sp);



        eff->lifeTime = 60;


        eff->velocity = v;
        eff->speed[2] = effIV;


        SetTarget(eff, tp);


        sceVu0ScaleVector(eff->scale, oneVector, sc);












        eff->temp[0].i = (spointer)sw;


        eff->temp[1].i = wait;


        eff->temp[2].f = rr;


        eff->param = atr;
    }
}

ccEffect* effSmokeIce(float* p, float* r, float v, float s, int n)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);


        eff = effc->NewEffect((rn & 0xF) % 3 + 0x7A, 0);

        if (eff) {

            eff->lifeTime = 60;


            sceVu0CopyVector(eff->pos, p);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, s * x);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v * x;


            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;



            static_cast<ccClump*>(eff->effPtr)->SetFogSw(1);



            gp = new ccParticleGenerator(&particleGeneratorTbl[85], 0, 0, 0, 0);

            gp->SyncPos(eff->pos);
            gp->pTexMod = 0x6E;
            startParticleGenerator(gp);
        }
    }

    return eff;
}

ccEffect* effSmokeSparks(float* p, float* r, float v, float s, int n)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);


        eff = effc->NewEffect(0x7E, 0);

        if (eff) {

            eff->lifeTime = 60;


            sceVu0CopyVector(eff->pos, p);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, s * x);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v * x;


            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;



            gp = new ccParticleGenerator(&particleGeneratorTbl[85], 0, 0, 0, 0);

            gp->SyncPos(eff->pos);
            gp->pTexMod = 0x97;
            startParticleGenerator(gp);
        }
    }

    return eff;
}

ccEffect* effSmokeLeaf(float* p, float* r, float v, float s, int n)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    ccEff* tex;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);


        eff = effc->NewEffect(0x7F, 0);

        if (eff) {

            eff->lifeTime = 60;


            sceVu0CopyVector(eff->pos, p);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, s * x);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v * x;


            tex = TexOf(eff);
            tex->rotate = DEG2RAD((rand() >> 3) & 0xF100);





            tex->SetPrim((tex->GetPrim() & ~0x20) | 0x20);



            gp = new ccParticleGenerator(&particleGeneratorTbl[85], 0, 0, 0, 0);

            gp->SyncPos(eff->pos);
            gp->pTexMod = 1;
            startParticleGenerator(gp);
        }
    }

    return eff;
}

ccEffect* effSmokeElectric(float* p, float* r, float v, float s, int n)
{
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;


    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);


        eff = effc->NewEffect(0x80, 0);

        if (eff) {

            eff->lifeTime = 60;


            sceVu0CopyVector(eff->pos, p);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, s * x);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v * x;


            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;
        }
    }

    return eff;
}

ccEffect* effSmokeSmoke(float* p, float* r, float v, float s, int n)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR a;
    sceVu0FMATRIX m;
    int rn;
    int i;
    float x;

    for (i = 0; i < n; i++) {
        rn = rand() >> 3;
        a[0] = 0.0f;
        a[1] = DEG2RAD((rn << 8) & 0xFC00);
        a[2] = DEG2RAD((rn & 0xF00) + 0x1000);
        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, a);

        ClearVector(a);
        a[1] = -1.0f;
        sceVu0ApplyMatrix(a, m, a);

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, r);
        sceVu0ApplyMatrix(a, m, a);


        eff = effc->NewEffect(0x81, 0);

        if (eff) {

            eff->lifeTime = 60;


            sceVu0CopyVector(eff->pos, p);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->scale, oneVector, s * x);


            x = (100.0f - (rn >> 8) % 50) / 100.0f;
            sceVu0ScaleVector(eff->speed, a, v * x);
            eff->velocity = v * x;


            eff->rotSpeed[0] = (rn >> 4) & 0xF000;
            eff->rotSpeed[2] = (rn >> 8) & 0xF000;



            gp = new ccParticleGenerator(&particleGeneratorTbl[85], 0, 0, 0, 0);

            gp->SyncPos(eff->pos);
            gp->pTexMod = 0x1F;
            startParticleGenerator(gp);
        }
    }

    return eff;
}

ccEffect* effAbilityUp(ccChar* tp, int ab)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR p;



    eff = effc->NewEffect(-20, 0);

    if (eff) {


        SetTarget(eff, tp);


        eff->param = ab;



        gp = new ccParticleGenerator(&particleGeneratorTbl[212], 0, 0, 0, 0);

        gp->SyncPos(PosOf(tp));
        gp->pTexMod = tableAbilityUpS1[checkEffAbilityColor(ab)];
        startParticleGenerator(gp);



        gp = new ccParticleGenerator(&particleGeneratorTbl[213], 0, 0, 0, 0);

        gp->SyncPos(PosOf(tp));
        ZeroVector(p);
        p[2] += 50.0f;
        sceVu0CopyVector(gp->offset, p);
        gp->pTexMod = tableAbilityUpS2[checkEffAbilityColor(ab)];
        startParticleGenerator(gp);
    }



    eff = effc->NewEffect(-21, 0);

    if (eff) {



        eff->lifeTime = -1;




        SetTarget(eff, tp);


        eff->param = ab;
    }

    return eff;
}

ccEffect* effAbilityDown(ccChar* tp, int ab)
{
    ccParticleGenerator* gp;
    ccEffect* eff;






    gp = new ccParticleGenerator(&particleGeneratorTbl[217], 0, 0, 0, 0);

    gp->SyncPos(PosOf(tp));
    gp->pTexMod = tableAbilityDownS1[checkEffAbilityColor(ab)];
    startParticleGenerator(gp);



    gp = new ccParticleGenerator(&particleGeneratorTbl[218], 0, 0, 0, 0);

    gp->SyncPos(PosOf(tp));
    gp->pTexMod = tableAbilityDownS2[checkEffAbilityColor(ab)];
    startParticleGenerator(gp);


    // Retail: third generator reuses tableAbilityDownS2
    gp = new ccParticleGenerator(&particleGeneratorTbl[219], 0, 0, 0, 0);

    gp->SyncPos(PosOf(tp));
    gp->pTexMod = tableAbilityDownS2[checkEffAbilityColor(ab)];
    startParticleGenerator(gp);



    eff = effc->NewEffect(-22, 0);

    if (eff) {



        eff->lifeTime = -1;




        SetTarget(eff, tp);


        eff->param = ab;
    }

    return eff;
}

int checkEffAbilityColor(int ab)
{

    int col = 6;
    switch (ab) {
    case 29:
    case 13:
        col = 0;
        break;

    case 30:
    case 14:
    case 21:
        col = 1;
        break;

    case 31:
    case 15:
        col = 2;
        break;

    case 32:
    case 16:
    case 20:
        col = 3;
        break;

    case 33:
    case 17:
        col = 4;
        break;

    case 34:
    case 18:
    case 0:
    case 1:
    case 4:
    case 6:
        col = 5;
        break;
    }






    return col;
}

ccEffect* effDrainCtrl(ccChar* ap, ccChar* bp, int type, int time, int num)
{
    ccEffect* eff;
    sceVu0FVECTOR tp;
    int en;



    eff = effc->NewEffect(-24, 0);

    if (eff) {


        eff->param = type;


        eff->lifeTime = (float)time;


        eff->flags = num;


        SetTarget(eff, ap);


        eff->temp[0].i = (spointer)bp;


        eff->temp[1].f = (float)num / (float)time;
    }


    switch (type) {
    case 0:
        en = 0x9A;
        break;

    case 1:
        en = 0x99;
        break;
    }

    eff = effc->NewEffect(en, 0);

    if (eff) {

        sceVu0CopyVector(tp, bp->pos);

        tp[2] += 0.5f * bp->base->height;
        sceVu0CopyVector(eff->offset, tp);

        eff->lifeTime = 50;
        eff->velocity = 10.0f;
        eff->temp[0].f = 0.0f;


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }


    return eff;
}

ccEffect* effDrain(ccChar* ap, ccChar* bp, int type, int num)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR av;
    sceVu0FVECTOR bv;
    sceVu0FVECTOR p;
    sceVu0FVECTOR q;
    sceVu0FMATRIX mat;
    int en;
    int tn;
    int rn;
    int i;
    float f;
    float sc;
    switch (type) {
    case 0:
        en = 0x84;
        tn = 0x68;
        sc = 3.0f;
        break;
    case 1:

        en = 0x85;
        tn = 0x76;
        sc = 3.0f;
        break;
    }

    for (i = 0; i < num; i++) {


        eff = effc->NewEffect(en, 0);

        if (eff) {


            eff->lifeTime = 240;


            SetTarget(eff, ap);

            ap->GetPos(av);
            av[2] += 0.5f * ap->base->height;

            bp->GetPos(bv);
            bv[2] += 0.5f * bp->base->height;


            sceVu0CopyVector(eff->pos, bv);


            sceVu0SubVector(p, bv, av);
            normal2Angle(q, p);


            rn = rand() >> 3;

            ZeroVector(p);
            f = DEG2RAD(rn & 0x1F00);
            p[0] = sinf(f);
            p[1] = -1.0f * cosf(f);
            f = DEG2RAD((rn << 8) & 0xFF00);
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, f);
            sceVu0ApplyMatrix(p, mat, p);
            p[3] = 1.0f;


            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixX(mat, mat, DEG2RAD(-0x2000));
            sceVu0RotMatrixZ(mat, mat, q[2]);
            sceVu0ApplyMatrix(p, mat, p);
            p[3] = 1.0f;
            sceVu0Normalize(eff->rot, p);

            eff->velocity = 33.0f - 3.3f * (rn % 101) / 100.0f;
            sceVu0ScaleVector(eff->speed, eff->rot, eff->velocity);

            eff->temp[0].s[0] = 0x800;
            eff->temp[1].i = 1;

            SetEffClut(eff->effPtr, (ccClutChunk*)ccParticleAdrs(tn));
            static_cast<ccEff*>(eff->effPtr)->scaleX = static_cast<ccEff*>(eff->effPtr)->scaleY = sc;


            eff->texAnmPat = eff->sn % static_cast<ccEff*>(eff->effPtr)->patNum;



            gp = new ccParticleGenerator(&particleGeneratorTbl[type + 227], 0, 0, 0, 0);

            if (gp) {
                gp->syncSW = &eff->temp[1].i;
                gp->SyncPos(eff->pos);
                startParticleGenerator(gp);
            }
        }
    }

    return eff;
}

void effSkillBreakSE(float* pos, int attr)
{
    int id = -1;

    switch (attr & 0xFC) {
    case 0x4:
        id = 0x41;
        break;
    case 0x8:
        id = 0x42;
        break;
    case 0x20:
        id = 0x43;
        break;
    case 0x40:
        id = 0x44;
        break;
    case 0x80:
        id = 0x45;
        break;
    case 0x10:
        id = 0x23;
        break;
    }

    if (id >= 0) {
        ccSeOn3D(id, pos);
    }
}

ccEffect* effSBLockon(float* p)
{
    ccEffect* eff;


    eff = effc->NewEffect(-26, 0);

    if (eff) {


        eff->lifeTime = 80;
        sceVu0CopyVector(eff->pos, p);
    }

    return eff;
}

ccEffect* effSBLockonMark(float* p)
{
    ccEffect* eff;


    eff = effc->NewEffect(166, 0);

    if (eff) {


        eff->lifeTime = 90;
        sceVu0CopyVector(eff->pos, p);


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }

    return eff;
}

ccEffect* effSBStackNum(float* p)
{
    ccEffect* eff;


    eff = effc->NewEffect(167, 0);

    if (eff) {


        eff->lifeTime = 60;
        sceVu0CopyVector(eff->pos, p);


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }

    return eff;
}

ccEffect* effTCDrillMissile(float* p, float* c, int size)
{
    ccEffect* eff;
    ccAnm* ap;
    sceVu0FVECTOR r;
    short ds;
    short dd;
    int i;
    int tcdMax = 5;
    float zd;
    float rd;
    float tcdRadius[3] = { 300.0f, 400.0f, 500.0f };


    sceVu0SubVector(r, c, p);
    r[2] = atan2f(r[1], r[0]);
    dd = RAD2DEG(r[2]);


    size %= 3;

    for (i = 0; i < tcdMax; i++) {

        eff = effc->NewEffect(168, 0);

        if (eff) {

            ZeroVector(r);
            ds = (i << 16) / tcdMax;
            r[2] = DEG2RAD(dd + ds + 0x4000);

            rd = DEG2RAD(dd + ds + 0x8000);
            p[0] = tcdRadius[size] * cosf(rd);
            p[1] = tcdRadius[size] * sinf(rd);
            sceVu0AddVector(p, p, c);
            p[2] += 300.0f;
            p[3] = 1.0f;
            zd = p[2];
            p[2] = ccLandHitCheck(p, 0x20000001);
            if (zd == p[2]) {
                p[2] = zd - 300.0f;
            }
            p[2] += -96.5f;

            sceVu0CopyVector(eff->pos, p);
            sceVu0CopyVector(eff->posT, c);
            sceVu0CopyVector(eff->rot, r);
            eff->scale[3] = tcdRadius[size];



            eff->temp[3].i = (eff->sn % 5) * 5 + 1;
            eff->param = RAD2DEG(rd);


            eff->zyxFlag = 0;


            ap = new ccAnm;
            ap->SetAnm(effTCDrillNut, 0);
            ap->SetShadowSw(1);
            eff->temp[0].i = (spointer)ap;

            ap = new ccAnm;
            ap->SetAnm(effTCDrillAct, 0);
            ap->SetShadowSw(1);
            eff->temp[1].i = (spointer)ap;

            eff->temp[2].i = i;
        }
    }
    return eff;
}

static inline ccEffect* effTransferRingStr(float* pos, float offZ, ccLayer* layerPtr)
{
    ccEffect* eff;
    float p[4];

    ccEffectCtrl* cp = effcStr;
    int i;

    eff = 0;
    for (i = 0; i < 50; i++) {
        if (!cp->eff[i].status) {
            eff = &cp->eff[i];
            eff->InitEffect(2, 1);
            OverrideEffectLayer(eff, layerPtr);
            break;
        }
    }

    if (eff) {
        eff->lifeTime = 40;
        eff->posPtr = (float (*)[4])pos;
        eff->offset[2] = offZ;
        ClearVector(p);
        sceVu0CopyVector(eff->scale, p);
        p[2] = DEG2RAD(rand() & 0x3F00);
        sceVu0CopyVector(eff->rot, p);
        eff->temp[0].f = 0.0f;
    }

    return eff;
}

void ccEffect::MainStr()
{
    class S {
    public:
        /* 0x00 */ float tt;
        /* 0x04 */ float dist;
        /* 0x08 */ float tRate;
        /* 0x10 */ sceVu0FVECTOR camPos;
        /* 0x20 */ sceVu0FVECTOR tPos;
    };
    S* s;
    ccAnm* anm = 0;
    ccEff* tex = 0;
    ccClump* clump = 0;

    // Unused
    float NO_DISP_FC = 7000.0f;
    float RANGE_T = 2000.0f;
    float DISP_FC = 5000.0f;

    if (id >= 0) {
        switch (effectStrTbl[id].type) {
        case 2:
        case 3:
        case 4:
        case 5:
            tex = (ccEff*)effPtr;
            break;
        case 1:
            anm = (ccAnm*)effPtr;
            break;
        case 0:
            clump = (ccClump*)effPtr;
            break;
        }
    }

    if (endFlag == 1) {
        status = 0;
        if (anm) {
            delete anm;
        }

        if (tex) {
            delete tex;
        }

        if (clump) {
            delete clump;
        }

        effPtr = 0;
        return;
    }

    s = (S*)ccSpadAlloc(sizeof(S));
    s->tt = 1.0f;
    if (posPtr) {
        sceVu0CopyVector(pos, *posPtr);
    }

    if (rotPtr) {
        sceVu0CopyVector(rot, *rotPtr);
    }

    if (linkPtr) {
        sceVu0CopyVector(pos, linkPtr->pos);
        sceVu0CopyVector(rot, linkPtr->rot);
    }

    switch (id) {
    case 1: {
        float SXZ_S = 0.5f;
        float SXZ_E = 2.5f;
        float SY_S = 0.4f;
        float SY_E = 2.0f;
        int fadeOutTime = 8;

        scale[0] = SXZ_S + cnt * ((SXZ_E - SXZ_S) / lifeTime);
        scale[2] = scale[0];
        scale[1] = SY_S + cnt * ((SY_E - SY_S) / lifeTime);
        FadeOut(fadeOutTime, lifeTime);
        break;
    }
    case 2:
        ccUpdateTransferRingVisual(this);
        pos[2] += offset[2];
        break;
    }

    if (!pauseSW && anm) {
        anm->SetMatrix_PosRotZYXScale(pos, rot, scale);
        if (anm->AnimateForward()) {
            endFlag = 1;
        }
    }

    if (!pauseSW) {
        s->tRate = 1.0f;
        if (anm && dispSW) {
            anm->localtp = transparency * s->tRate;
            anm->Draw();
        }

        if (tex) {
            if (dispSW) {
                sceVu0CopyVector(tex->pos, pos);
                tex->transparency = transparency * s->tRate;
                tex->Draw(texAnmPat);
            }
            if (PC_IsFixedTick()) {

                switch (effectStrTbl[id].type) {
                case 3:
                    if (++texAnmPat >= tex->patNum) {
                        endFlag = 1;
                    }
                    break;
                case 4:
                    if (++texAnmPat >= tex->patNum) {
                        texAnmPat = 0;
                    }
                    break;
                case 5:
                    if (++texAnmPat >= tex->patNum) {
                        texAnmPat = tex->patNum - 1;
                    }
                    break;
                }
            }
        }
        if (clump && dispSW) {
            sceVu0CopyVector(s->tPos, pos);
            if (zyxFlag) {
                clump->SetMatrix_PosRotZYXScale(s->tPos, rot, scale);
            }
            else {
                clump->SetMatrix_PosRotXYZScale(s->tPos, rot, scale);
            }

            clump->SetTransparency(transparency * s->tRate);
            clump->Draw();
        }
    }

    if (!pauseSW && tex && PC_IsFixedTick()) {
        switch (effectStrTbl[id].type) {
        case 3:
            if (++texAnmPat >= tex->patNum) {
                endFlag = 1;
            }
            break;
        case 4:
            if (++texAnmPat >= tex->patNum) {
                texAnmPat = 0;
            }
            break;
        case 5:
            if (++texAnmPat >= tex->patNum) {
                texAnmPat = tex->patNum - 1;
            }
            break;
        }
    }

    if (PC_IsFixedTick()) {
        PcFixedDtScope pcFixedStrPost;
        switch (id) {
        case -1:
            if (cnt < 2) {
                int i;
                int n;
                float f;
                sceVu0FVECTOR fc;
                sceVu0FMATRIX mat;
                ccParticle* p;

                for (i = 0; i < 5; i++) {
                    p = ccParticleSetup(0x66, pos, 12, 0, 0);
                    if (p) {
                        p->strFlag = 1;
                        n = rand() >> 3;
                        ZeroVector(fc);
                        f = DEG2RAD(n & 0x7C0);
                        fc[0] = sinf(f);
                        fc[1] = -1.0f * cosf(f);
                        f = DEG2RAD((n >> 3) & 0xFF00);
                        sceVu0UnitMatrix(mat);
                        sceVu0RotMatrixY(mat, mat, f);
                        sceVu0ApplyMatrix(fc, mat, fc);
                        sceVu0Normalize(p->dirc, fc);
                        p->dirc[3] = 1.0f;
                        sceVu0UnitMatrix(mat);
                        sceVu0RotMatrixX(mat, mat, rot[0]);
                        sceVu0RotMatrixZ(mat, mat, rot[2]);
                        sceVu0ApplyMatrix(p->dirc, mat, p->dirc);
                        p->dirc[3] = 1.0f;
                        p->speed = 30.0f - 21.0f * ((rand() >> 3) % 101) / 100.0f;
                        sceVu0ScaleVector(p->velocity, p->dirc, p->speed);
                        p->fadeInD = 0x400;
                        p->fadeOutD = 0x71;
                        p->gene = &hitPhotonDummyStrG;
                        p->layer = layer;
                    }
                }
            }
            else {
                endFlag = 1;
            }
            break;
        case 2: {
            int fadeInTime = 10;
            int fadeOutTime = 5;

            if (cnt == fadeInTime) {
                speed[2] = (20.0f - offset[2]) / (lifeTime - fadeInTime - fadeOutTime);
            }
            if (!PC_DynamicTimestepActive()) {

                if (cnt < lifeTime - fadeOutTime) {
                    offset[2] += speed[2];
                }

                rot[2] = DEG2RAD(RAD2DEG(rot[2]) + 0x800);
            }
            break;
        }
        case -2:
            if (cnt == 0 || cnt == 3 || cnt == 6) {
                effTransferRingStr(pos, 20.0f + offset[2], layer);
            }
            else if (cnt == 10) {
                ccParticleGenerator* gp;
                sceVu0FVECTOR p;

                sceVu0CopyVector(p, pos);
                p[2] += offset[2];
                gp = new ccParticleGenerator(&particleGeneratorTbl[82], 0, 0, 0, 0);
                sceVu0CopyVector(gp->pos, p);
                gp->layer = layer;
                gp->strFlag = 1;
                startParticleGenerator(gp);
            }
            break;
        }
    }
    if (id == 2 && PC_DynamicTimestepActive()) {
        ccStepTransferRingDynamic(this);
    }
    if (PC_IsFixedTick()) {

        cnt++;
        if (lifeTime != -1 && age++ > lifeTime) {
            endFlag = 1;
        }
    }

    ccSys->spadAdrs = (upointer)s;
}

int effCheckAttributeGuardEntry(ccChar* tp)
{
    int i;

    for (i = 0; i < 20; i++) {
        if (effAttributeGuardEntry[i] == tp) {
            return i;
        }
    }

    return -1;
}

int effAddAttributeGuardEntry(ccChar* tp)
{
    int i;

    for (i = 0; i < 20; i++) {
        if (!effAttributeGuardEntry[i]) {
            effAttributeGuardEntry[i] = tp;
            return i;
        }
    }

    return -1;
}

int effDelAttributeGuardEntry(ccChar* tp)
{
    int i;

    for (i = 0; i < 20; i++) {
        if (effAttributeGuardEntry[i] == tp) {
            effAttributeGuardEntry[i] = 0;
            return i;
        }
    }

    return -1;
}

// FAKEMATCH: locals of dropped code; retail keeps their array types
static void DroppedArrays()
{
    int a0[5];

    SyncDCache(a0, a0);
}
