// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 832 after 156
#pragma name_counter 900156 after 391
#pragma name_counter 1067 after 397
#pragma name_counter 1233 after 507
#pragma name_counter 1292 after 535
#pragma name_counter 1525 after 639
#pragma name_counter 1684 after 771
#pragma name_counter 2014 after 1098
#pragma name_counter 2810 after 1773
#include "source/particle.h"

#include "source/common.h"
#include "source/player.h"
#include "source/camera.h"
#include "source/vector.h"
#include "source/world_man.h"
#include "source/effect.h"
#include "source/gamectrl.h"
#include "source/effect2.h"
#include "source/filelib.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "system/libhit.h"

#include "math.h"
#include "portability.h"
#include "stdlib.h"

class P_CCS {
public:
    /* 0x00 */ char* ccs;
    /* 0x04 */ char* anm;
}; /* size 0x8 */

class ccParticleCtrl {
public:
    /* 0x00 */ ccParticleGenerator* gTop;
    /* 0x04 */ ccParticleGenerator* gTail;
    /* 0x08 */ ccParticle* pWork;
    /* 0x0C */ signed short gNum;
    /* 0x0E */ signed short pNum;
    /* 0x10 */ signed short pMax;
    /* 0x12 */ signed short strFlag;
    /* 0x14 */ signed int particleSearch;

    ccParticleCtrl(int strFlag);
    ~ccParticleCtrl();
    void InitParticleCtrl(int strFlag);
    void FreeParticleCtrl();
    void Main();
    ccParticle* GenerateParticle();
    int SearchGenerator(ccParticleGenerator* gp)
    {
        ccParticleGenerator* g;

        if (!gTop || !gp) {
            return 0;
        }

        for (g = gTop; g; g = g->next) {
            if (g == gp) {
                return 1;
            }
        }

        return 0;
    }

    void DelGenerator(ccParticleGenerator* gp);
    void AddGenerator(ccParticleGenerator* gp)
    {
        gp->next = 0;
        if (!gTop) {
            gTop = gp;
        }

        if (gTail) {
            gTail->next = gp;
        }

        gTail = gp;
        gNum++;
    }
}; /* size 0x18 */

ccParticle particles[2000];
ccParticle particlesStr[150];
void* particleCcsAdrs[245];

// Sync 2: head height; 3: half height

static ccParticleCtrl* particleSystem;
static ccParticleCtrl* particleSystemStr;
static unsigned int generatorSerialNum;
static unsigned int particleSerialNum;
static unsigned short particleThreadStrFlag;
static unsigned short p2Num;

float DEG2RAD(short d);
int RAD2DEG(float r);
int ccCheckCameraDeg(float* pos, short pdeg);

static sceVu0FVECTOR oneVector = { 1.0f, 1.0f, 1.0f, 0.0f };

static const P_CCS particleCcsAnmTbl[245] = {
    { "particle", "EFF_x000" },    { "particle", "EFF_x001" },   { "particle", "EFF_x002" },    { "particle", "EFF_x003" },    { "particle", "EFF_x004" },
    { "particle", "EFF_x005" },    { "particle", "EFF_x006" },   { "particle", "EFF_x007" },    { "particle", "EFF_x008" },    { "particle", "EFF_x009" },
    { "particle", "EFF_x010" },    { "particle", "EFF_x011" },   { "particle", "CMP_x012" },    { "particle", "CMP_x013a" },   { "particle", "CMP_x013b" },
    { "particle", "CMP_x013c" },   { "particle", "EFF_x014" },   { "particle", "EFF_x015" },    { "particle", "EFF_x016" },    { "particle", "EFF_x017" },
    { "particle", "EFF_x018" },    { "particle", "EFF_x019" },   { "particle", "EFF_x020" },    { "particle", "EFF_x021" },    { "particle", "EFF_x022" },
    { "particle", "EFF_x023" },    { "particle", "EFF_x024" },   { "particle", "EFF_x025" },    { "particle", "EFF_x026" },    { "particle", "EFF_x027" },
    { "particle", "EFF_x028" },    { "particle", "EFF_x029" },   { "particle", "CMP_x030" },    { "particle", "CMP_x031" },    { "particle", "CMP_x032" },
    { "particle", "CMP_x033" },    { "particle", "EFF_x034" },   { "particle", "EFF_x035" },    { "particle", "CMP_x036a" },   { "particle", "CMP_x036b" },
    { "particle", "CMP_x036c" },   { "particle", "CMP_x036d" },  { "particle", "CMP_x037" },    { "particle", "CMP_x038" },    { "particle", "EFF_x039" },
    { "particle", "ANM_x040" },    { "particle", "CMP_x041" },   { "particle", "CMP_x042" },    { "drain", "CMP_x043" },       { "drain", "EFF_x044" },
    { "particle", "EFF_x047" },    { "particle", "CMP_x048" },   { "particle", "CMP_x049" },    { "particle", "CMP_x050" },    { "particle", "CMP_x051" },
    { "particle", "ANM_x052" },    { "particle", "CMP_x053" },   { "particle", "EFF_x054" },    { "particle", "CMP_x060" },    { "particle", "EFF_x061" },
    { "particle", "EFF_x063" },    { "particle", "EFF_x064" },   { "particle", "EFF_x065" },    { "particle", "EFF_x066" },    { "particle", "EFF_x067" },
    { "particle", "EFF_x068" },    { "particle", "ANM_x071" },   { "particle", "CMP_x100" },    { "particle", "CMP_x101a" },   { "particle", "CMP_x101b" },
    { "particle", "CMP_x101c" },   { "particle", "CMP_x101d" },  { "particle", "CMP_x102a" },   { "particle", "CMP_x102b" },   { "particle", "CMP_x102c" },
    { "particle", "CMP_x102d" },   { "particle", "CMP_x201a" },  { "particle", "CMP_x201b" },   { "particle", "CMP_x201c" },   { "particle", "CMP_x201d" },
    { "particle", "CMP_x202a" },   { "particle", "CMP_x202b" },  { "particle", "CMP_x202c" },   { "particle", "CMP_x202d" },   { "particle", "CMP_x300" },
    { "particle", "CMP_x302" },    { "particle", "ANM_x305" },   { "particle", "CMP_x401a_1" }, { "particle", "CMP_x401b_1" }, { "particle", "CMP_x401c_1" },
    { "particle", "CMP_x401d_1" }, { "particle", "EFF_x402" },   { "particle", "CMP_x403" },    { "particle", "CMP_x500" },    { "particle", "ANM_x501" },
    { "particle", "ANM_x502" },    { "particle", "CMP_x601" },   { "particle", "CMP_x604" },    { "particle", "ANM_x603" },    { "particle", "EFF_x701" },
    { "particle", "EFF_x702" },    { "particle", "CLT_x000" },   { "particle", "CLT_x000c1" },  { "particle", "CLT_x000c2" },  { "particle", "CLT_x000c3" },
    { "particle", "CLT_x000c4" },  { "particle", "CLT_x000c5" }, { "particle", "CLT_x000c6" },  { "particle", "CLT_x000c7" },  { "particle", "CLT_x001" },
    { "particle", "CLT_x001c1" },  { "particle", "CLT_x001c2" }, { "particle", "CLT_x001c3" },  { "particle", "CLT_x001c4" },  { "particle", "CLT_x001c5" },
    { "particle", "CLT_x001c6" },  { "particle", "CLT_x001c7" }, { "particle", "CLT_x001c8" },  { "particle", "CLT_x002" },    { "particle", "CLT_x002c1" },
    { "particle", "CLT_x002c2" },  { "particle", "CLT_x002c3" }, { "particle", "CLT_x002c4" },  { "particle", "CLT_x002c5" },  { "particle", "CLT_x002c6" },
    { "particle", "CLT_x003" },    { "particle", "CLT_x003c1" }, { "particle", "CLT_x003c2" },  { "particle", "CLT_x003c3" },  { "particle", "CLT_x003c4" },
    { "particle", "CLT_x003c5" },  { "particle", "CLT_x003c6" }, { "particle", "CLT_x004" },    { "particle", "CLT_x004c1" },  { "particle", "CLT_x005" },
    { "particle", "CLT_x005c1" },  { "particle", "CLT_x005c2" }, { "particle", "CLT_x005c3" },  { "particle", "CLT_x005c4" },  { "particle", "CLT_x005c5" },
    { "particle", "CLT_x005c6" },  { "particle", "CLT_x006" },   { "particle", "CLT_x006c1" },  { "particle", "CLT_x007" },    { "particle", "CLT_x007c1" },
    { "particle", "CLT_x007c2" },  { "particle", "CLT_x007c3" }, { "particle", "CLT_x007c4" },  { "particle", "CLT_x008" },    { "particle", "CLT_x008c1" },
    { "particle", "CLT_x009" },    { "particle", "CLT_x009c1" }, { "particle", "CLT_x009c2" },  { "particle", "CLT_x009c3" },  { "particle", "CLT_x010" },
    { "particle", "CLT_x010c1" },  { "particle", "CLT_x011" },   { "particle", "CLT_x011c1" },  { "particle", "CLT_x011c2" },  { "particle", "CLT_x012" },
    { "particle", "CLT_x012c1" },  { "particle", "CLT_x030" },   { "particle", "CLT_x030c1" },  { "particle", "CLT_x030c2" },  { "particle", "CLT_x030c3" },
    { "particle", "CLT_x030c4" },  { "particle", "CLT_x030c5" }, { "particle", "CLT_x030c6" },  { "particle", "CLT_x031" },    { "particle", "CLT_x031c1" },
    { "particle", "CLT_x031c2" },  { "particle", "CLT_x031c3" }, { "particle", "CLT_x031c4" },  { "particle", "CLT_x031c5" },  { "particle", "CLT_x031c6" },
    { "particle", "CLT_x033" },    { "particle", "CLT_x033c1" }, { "particle", "CLT_x033c2" },  { "particle", "CLT_x033c3" },  { "particle", "CLT_x033c4" },
    { "particle", "CLT_x033c5" },  { "particle", "CLT_x033c6" }, { "particle", "CLT_x036" },    { "particle", "CLT_x036c1" },  { "particle", "CLT_x036" },
    { "particle", "CLT_x036c1" },  { "particle", "CLT_x036" },   { "particle", "CLT_x036c1" },  { "particle", "CLT_x036" },    { "particle", "CLT_x036c1" },
    { "particle", "CLT_x037" },    { "particle", "CLT_x037c1" }, { "particle", "CLT_x037c2" },  { "particle", "CLT_x037c3" },  { "particle", "CLT_x037c4" },
    { "particle", "CLT_x037c5" },  { "particle", "CLT_x037c6" }, { "particle", "CLT_x003" },    { "particle", "CLT_x003c1" },  { "particle", "CLT_x003c2" },
    { "particle", "CLT_x003c3" },  { "particle", "CLT_x003c4" }, { "particle", "CLT_x003c5" },  { "particle", "CLT_x003c6" },  { "particle", "CLT_x039" },
    { "particle", "CLT_x039c1" },  { "particle", "CLT_x039c2" }, { "particle", "CLT_x039c3" },  { "particle", "CLT_x039c4" },  { "particle", "CLT_x039c5" },
    { "particle", "CLT_x041" },    { "particle", "CLT_x041c1" }, { "particle", "CLT_x041c2" },  { "particle", "CLT_x041c3" },  { "particle", "CLT_x041c4" },
    { "particle", "CLT_x041c5" },  { "particle", "CLT_x041c6" }, { "particle", "CLT_x030" },    { "particle", "CLT_x030c1" },  { "particle", "CLT_x030c2" },
    { "particle", "CLT_x030c3" },  { "particle", "CLT_x030c4" }, { "particle", "CLT_x030c5" },  { "particle", "CLT_x030c6" },  { "particle", "CLT_x031" },
    { "particle", "CLT_x031c1" },  { "particle", "CLT_x031c2" }, { "particle", "CLT_x031c3" },  { "particle", "CLT_x031c4" },  { "particle", "CLT_x031c5" },
    { "particle", "CLT_x031c6" },  { "particle", "CLT_x007" },   { "particle", "CLT_x007c1" },  { "particle", "CLT_x007c2" },  { "particle", "CLT_x007c3" },
    { "particle", "CLT_x007c4" },  { "particle", "CLT_x007c5" }, { "particle", "CLT_x061" },    { "particle", "CLT_x061c1" },  { "particle", "CLT_x061c2" },
    { "particle", "CLT_x061c3" },  { "particle", "CLT_x061c4" }, { "particle", "CLT_x061c5" },  { "particle", "CLT_x300" },    { "particle", "CLT_x300c1" },
};
// Unused; retail's link dropped them
static ccFileList particleFileList[2];
static ccFileList particleFileList2[2];
static short conditionEffectTbl[5];

sceVu0FVECTOR Polyhedron82Table[42] = {
    { 0.0f, 0.0f, -1.414214f, 1.0f },
    { 1.023325f, -0.74348f, -0.632457f, 1.0f },
    { -0.390867f, -1.202987f, -0.632457f, 1.0f },
    { -1.264908f, 0.0f, -0.632457f, 1.0f },
    { -0.390867f, 1.202987f, -0.632457f, 1.0f },
    { 1.023325f, 0.74348f, -0.632457f, 1.0f },
    { 0.390867f, -1.202987f, 0.632457f, 1.0f },
    { -1.023325f, -0.74348f, 0.632457f, 1.0f },
    { -1.023325f, 0.74348f, 0.632457f, 1.0f },
    { 0.390867f, 1.202987f, 0.632457f, 1.0f },
    { 1.264908f, 0.0f, 0.632457f, 1.0f },
    { 0.0f, 0.0f, 1.414214f, 1.0f },
    { 0.601497f, -0.437008f, -1.203007f, 1.0f },
    { -0.229747f, -0.7071f, -1.203007f, 1.0f },
    { 0.371753f, -1.144115f, -0.743505f, 1.0f },
    { 0.601497f, 0.437008f, -1.203007f, 1.0f },
    { 1.202998f, 0.0f, -0.743503f, 1.0f },
    { -0.743494f, 0.0f, -1.203003f, 1.0f },
    { -0.973247f, -0.707102f, -0.743503f, 1.0f },
    { -0.229747f, 0.7071f, -1.203007f, 1.0f },
    { -0.973247f, 0.707102f, -0.743503f, 1.0f },
    { 0.371753f, 1.144115f, -0.743505f, 1.0f },
    { 1.344999f, 0.43701f, 0.0f, 1.0f },
    { 1.344999f, -0.43701f, 0.0f, 1.0f },
    { 0.831254f, -1.144122f, 0.0f, 1.0f },
    { 0.0f, -1.414214f, 0.0f, 1.0f },
    { -0.831254f, -1.144122f, 0.0f, 1.0f },
    { -1.344999f, -0.43701f, 0.0f, 1.0f },
    { -1.344999f, 0.43701f, 0.0f, 1.0f },
    { -0.831254f, 1.144122f, 0.0f, 1.0f },
    { 0.0f, 1.414214f, 0.0f, 1.0f },
    { 0.831254f, 1.144122f, 0.0f, 1.0f },
    { 0.973247f, -0.707102f, 0.743503f, 1.0f },
    { -0.371753f, -1.144115f, 0.743505f, 1.0f },
    { -1.202998f, 0.0f, 0.743503f, 1.0f },
    { -0.371753f, 1.144115f, 0.743505f, 1.0f },
    { 0.973247f, 0.707102f, 0.743503f, 1.0f },
    { 0.743494f, 0.0f, 1.203003f, 1.0f },
    { 0.229747f, -0.7071f, 1.203007f, 1.0f },
    { -0.601497f, -0.437008f, 1.203007f, 1.0f },
    { -0.601497f, 0.437008f, 1.203007f, 1.0f },
    { 0.229747f, 0.7071f, 1.203007f, 1.0f },
};

// FAKEMATCH: the original generator factory signature is unknown.
static void CreateParticleGenerator(ccParticleGenerator*& generator, ccParticleGeneratorParam* parameters)
{
    generator = new ccParticleGenerator(parameters, 0, 0, 0, 0);
}

void ccThParticle(void* data)
{







    ccTscb* tsm = (ccTscb*)data;
    ccParticleCtrl* pcp;
    int num;
    int strFlag;
    num = 0; // UNUSED: for DWARF
    strFlag = tsm->GetParamValue(0);


    pcp = new ccParticleCtrl(strFlag);

    if (strFlag) {

        particleSystemStr = pcp;
        tsm->name = "PARTICLE(STR)";
        SetDeleteFunc(tsm, ccThParticleStrDelete, 0);
        particleThreadStrFlag = 1;
    }
    else {
        particleSystem = pcp;
        tsm->name = "PARTICLE";
        SetDeleteFunc(tsm, ccThParticleDelete, 0);
    }

    for (;;) {
        tsm->Breath(1);












        pcp->Main();
    }
}

void ccThParticleDelete(void*)
{


    delete particleSystem;
    particleSystem = 0;
}

void ccThParticleStrDelete(void*)
{

    delete particleSystemStr;
    particleSystemStr = 0;
    particleThreadStrFlag = 0;
}

void ccParticleHitMark(float* pos)
{

    ccParticleGenerator* gp;

    CreateParticleGenerator(gp, &particleGeneratorTbl[1]);

    sceVu0CopyVector(gp->pos, pos);
    ccParticleCtrlAddGenerator(gp);
}

void ccParticleHeal(ccChar* target, int)
{
    ccParticleGenerator* gp;









    CreateParticleGenerator(gp, &particleGeneratorTbl[2]);

    gp->SyncPos(PosOf(target));
    ccParticleCtrlAddGenerator(gp);
}

void ccParticleCritical(ccChar* target)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;



    ZeroVector(pos);
    pos[2] = 0.5f * target->base->height;



    gp = new ccParticleGenerator(&particleGeneratorTbl[59], 0, 0, 0, 0);

    gp->SyncPos(PosOf(target));
    sceVu0CopyVector(gp->offset, pos);
    ccParticleCtrlAddGenerator(gp);


    eff = ccNewEffect(0x97);

    if (eff) {

        sceVu0CopyVector(pos, target->pos);

        pos[2] += 0.5f * target->base->height;
        sceVu0CopyVector(eff->offset, pos);

        eff->lifeTime = 50;
        eff->velocity = 10.0f;
        eff->temp[0].i = 0;


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }


    sceVu0CopyVector(pos, target->pos);
    if (checkCameraShakeRange(pos)) {


        cameraShake(0, 2, 2, 0);
    }
}

void ccParticleDying(ccChar* target)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;


    ZeroVector(pos);
    pos[2] = 15.0f + target->base->height;



    gp = new ccParticleGenerator(&particleGeneratorTbl[60], 0, 0, 0, 0);

    gp->SyncPos(PosOf(target));
    sceVu0CopyVector(gp->offset, pos);
    ccParticleCtrlAddGenerator(gp);


    ZeroVector(pos);
    pos[2] = 0.5f * target->base->height;



    gp = new ccParticleGenerator(&particleGeneratorTbl[206], 0, 0, 0, 0);

    gp->SyncPos(PosOf(target));
    sceVu0CopyVector(gp->offset, pos);
    ccParticleCtrlAddGenerator(gp);


    eff = ccNewEffect(0x96);

    if (eff) {

        sceVu0CopyVector(pos, target->pos);

        pos[2] += 0.5f * target->base->height;
        sceVu0CopyVector(eff->offset, pos);

        eff->lifeTime = 50;
        eff->velocity = 10.0f;
        eff->temp[0].i = 0;


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }
}

void ccParticleNoDamage(ccChar* target)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;


    ZeroVector(pos);
    pos[2] = 15.0f + target->base->height;



    gp = new ccParticleGenerator(&particleGeneratorTbl[207], 0, 0, 0, 0);

    gp->SyncPos(PosOf(target));
    sceVu0CopyVector(gp->offset, pos);
    ccParticleCtrlAddGenerator(gp);



    gp = new ccParticleGenerator(&particleGeneratorTbl[208], 0, 0, 0, 0);

    gp->SyncPos(PosOf(target));
    sceVu0CopyVector(gp->offset, pos);
    ccParticleCtrlAddGenerator(gp);


    eff = ccNewEffect(0x98);

    if (eff) {

        sceVu0CopyVector(pos, target->pos);

        pos[2] += 0.5f * target->base->height;
        sceVu0CopyVector(eff->offset, pos);

        eff->lifeTime = 50;
        eff->velocity = 10.0f;
        eff->temp[0].i = 0;


        static_cast<ccEff*>(eff->effPtr)->SetRenderState(CCRS_ZENABLE, 0);


        eff->layer = effSBL;
    }
}

#ifdef PC_PORT
void PC_UiElementalHit(ccChar* t, int element); // port/game/ui_state.cpp: UI mods' on("damage") elemental
#endif
// Critical-hit sparks, tinted by target attribute
void ccParticleAttributeCritical(ccChar* target)
{
    ccParticleGenerator* gp;
    ccEffect* eff;
    sceVu0FVECTOR pos;
    int col1;
    int col2;


#ifdef PC_PORT
    PC_UiElementalHit(target, target->CheckCharAttribute(1));
#endif
    switch (col1 = target->CheckCharAttribute(1)) {
    case 2:

        col2 = 0xD1;
        break;
    case 3:


        col2 = 0xCD;
        break;
    case 4:


        col2 = 0x2C;
        break;
    case 5:


        col2 = 0xCF;
        break;
    case 6:


        col2 = 0xCE;
        break;
    case 7:


        col2 = 0xD0;
        break;
    default:


        col2 = 0xD1;
        break;
    }


    ZeroVector(pos);


    eff = effAttributeCritical(target);

    if (eff) {























        pos[2] = 0.5f * target->base->height;



        gp = new ccParticleGenerator(&particleGeneratorTbl[59], 0, 0, 0, 0);


        gp->SyncPos(eff->posT);
        sceVu0CopyVector(gp->offset, pos);

        gp->pTexMod = col2;

        ccParticleCtrlAddGenerator(gp);

        sceVu0CopyVector(pos, target->pos);
        if (checkCameraShakeRange(pos)) {


            cameraShake(0, 2, 2, 0);
        }
    }
}

void ccParticleAttributeGuard(ccChar* target, ccChar* attacker)
{
    ccEffect* eff;








    if (ccCheckTarget(target)) {


        if (ccCheckTarget(attacker)) {


            if (effCheckAttributeGuardEntry(target) == -1) {


                eff = effAttributeGuard(target, attacker);

                if (eff) {


















































































                    effAddAttributeGuardEntry(target);
                }
            }
        }
    }
}

void ccParticleExplode(float* pos, float* speed, float scale, int type)
{
    ccParticle* pp;

    int pt;

    switch (type) {
    case 0:
        pt = 10;
        break;

    case 1:
        pt = 155;
        break;

    case 2:
        pt = 44;
        break;

    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
        pt = type + 202;
        break;
    }

    pp = ccParticleSetup(pt, pos, -1, 0, 0);

    if (pp) {
        sceVu0CopyVector(pp->velocity, speed);
        pp->speed = fabs(sqrtf(sceVu0InnerProduct(pp->velocity, pp->velocity)));
        pp->scale[0] = pp->scale[1] = scale;
    }
}
// v0 += v1 * s
static inline void PcAddScaledVector(sceVu0FVECTOR v0, sceVu0FVECTOR v1, float s)
{
    sceVu0FVECTOR t;
    sceVu0ScaleVector(t, v1, s);
    sceVu0AddVector(v0, v0, t);
}
// rotate[k] turns by the field's 16-bit rate a game frame, the fraction carried.
static inline void PcRotateStep(ccParticle* p, int k, unsigned short rate, float dt)
{
    p->rotate[k] = (unsigned short)(p->rotate[k] + PC_StepFrac((float)(signed short)rate * dt, &p->rotFrac[k]));
}

// Returns 1 when a decelerating particle stops
int ccParticleForceField::Calc(void* p)
{
    ccParticle* p2;
    ccParticleGenerator* gp;
    sceVu0FVECTOR tt;
    sceVu0FVECTOR nv;
    sceVu0FVECTOR qq;
    sceVu0FMATRIX mm;
    float f1;
    float f2;
    signed short ss;
    int i;
    int j;
    int k;
    int n[3];
    int ff;
    int nf;
    float rr;
    float dt = PC_ActiveDt();
    p2 = (ccParticle*)p;
    gp = p2->gene;








    switch (param->fieldType) {
    case 0:
    case 1:
    case 2:
    case 3:
        break;
    default:










        return 0;
    }



    switch (param->forceType) {
    case 0:
        if (param->calcType == 1) {
            sceVu0ScaleVector(tt, p2->dirc, param->force[0] * dt);
            sceVu0AddVector(p2->pos, p2->pos, tt);
        }
        else if (param->calcType == 0) {
            PcAddScaledVector(p2->pos, param->force, dt);
        }
        break;
    case 1:

        if (param->calcType == 1) {
            p2->speed += param->force[0] * dt;
            sceVu0ScaleVector(tt, p2->dirc, param->force[0] * dt);
            sceVu0AddVector(p2->velocity, p2->velocity, tt);
        }
        else if (param->calcType == 0) {
            PcAddScaledVector(p2->velocity, param->force, dt);
        }
        break;
    case 2:


        if (param->calcType == 1) {
            PcRotateStep(p2, 1, param->rotate, dt);
            f1 = DEG2RAD(p2->rotate[1]);
            p2->offset[0] = param->radius * cosf(f1);
            p2->offset[1] = param->radius * sinf(f1);
        }
        else if (param->calcType == 0) {
            if (p2->syncFlag) {
                sceVu0SubVector(tt, FZeroVector, p2->pos);
            }
            else {
                sceVu0SubVector(tt, p2->gene->pos, p2->pos);
            }
            tt[2] = 0.0f;
            PcRotateStep(p2, 1, param->rotate, dt);
            ss = RAD2DEG(atan2f(tt[1], tt[0]));
            f1 = DEG2RAD(p2->rotate[1] + ss);
            f2 = sqrtf(sceVu0InnerProduct(tt, tt));
            p2->offset[0] = tt[0] + f2 * cosf(f1);
            p2->offset[1] = tt[1] + f2 * sinf(f1);
        }
        break;
    case 3:

        if (p2->style == 1) {
            for (i = 0; i < 3; i++) {
                if (dt == 1.0f) {
                    ss = RAD2DEG(p2->rot[i]) + RAD2DEG(param->force[i]);
                    p2->rot[i] = DEG2RAD(ss);
                }
                else {
                    // The step is a 16-bit angle and wraps as one; its fraction is carried.
                    short step = RAD2DEG(param->force[i]);
                    p2->rot[i] = DEG2RAD((short)(RAD2DEG(p2->rot[i]) + PC_StepFrac((float)step * dt, &p2->rot3Frac[i])));
                }
            }
        }
        break;
    case 4:

        PcAddScaledVector(p2->pos, param->force, dt);
        break;
    case 6:
    case 7:
    case 8:





        f1 = p2->cnt;
        if (!(f1 <= param->force[2])) {
            f1 = param->force[2];
        }
        f1 = f1 * (param->force[1] - param->force[0]) / param->force[2];
        f1 += param->force[0];

        if (param->forceType == 6) {
            sceVu0ScaleVector(p2->scale, oneVector, f1);

            sceVu0ScaleVector(p2->scale, p2->scale, p2->size);

            sceVu0CopyVector(tt, oneVector);
            if (param->force[3] < 1.0f) {
                tt[0] = param->force[3];
            }
            else {
                tt[1] = 1.0f / param->force[3];
            }
            sceVu0MulVector(p2->scale, p2->scale, tt);
            p2->scale[3] = 1.0f;
        }
        else if (param->forceType == 7) {
            p2->scale[0] = p2->size * f1;
        }
        else if (param->forceType == 8) {
            p2->scale[1] = p2->size * f1;
        }

        break;
    case 9:

        sceVu0CopyVector(p2->scale, param->force);

        sceVu0CopyVector(tt, oneVector);
        if (param->force[3] < 1.0f) {
            tt[0] = param->force[3];
        }
        else {
            tt[1] = 1.0f / param->force[3];
        }

        sceVu0MulVector(p2->scale, p2->scale, tt);
        p2->scale[3] = 1.0f;
        break;
    case 10:

        i = param->force[3];
        if (!i) {
            i = p2->cnt;
            j = param->force[2];
            k = i / (j / 2);
            i = i % (j / 2);
            if (k & 1) {
                i = j / 2 - i;
            }
            f1 = param->force[0] + i * (param->force[1] - param->force[0]) / param->force[2];
        }

        sceVu0ScaleVector(p2->scale, oneVector, f1);
        p2->scale[3] = 1.0f;
        break;
    case 11:

        PcRotateStep(p2, 3, param->rotate, dt);
        break;
    case 12:

        p2->rotate[3] = param->rotate;
        p2->rotFrac[3] = 0.0f;
        break;
    case 13:

        sceVu0CopyVector(p2->rot, param->force);
        p2->rot[3] = 1.0f;
        break;
    case 14:

        sceVu0SubVector(tt, gp->pos2, gp->pos);
        rr = sqrtf(sceVu0InnerProduct(tt, tt));
        sceVu0Normalize(tt, tt);
        sceVu0ScaleVectorXYZ(p2->pos, tt, p2->temp);
        p2->pos[3] = 1.0f;
        break;
    case 15:





        ff = param->force[0] + param->force[1] + param->force[2] + param->force[3];
        n[0] = param->force[0];
        n[1] = n[0] + (int)param->force[1];
        n[2] = n[1] + (int)param->force[2];
        nf = p2->cnt % ff;


        if ((int)param->force[0] && nf < n[0]) {
            p2->transparency = nf / param->force[0];
        }
        else if ((int)param->force[1] && nf < n[1]) {
            p2->transparency = 1.0f;
        }
        else if ((int)param->force[2] && nf < n[2]) {
            p2->transparency = (param->force[2] - (nf - n[1])) / param->force[2];
        }
        else {
            p2->transparency = 0.0f;
        }

        break;
    case 16:


        if (param->calcType == 1) {
            if (gp) {

                sceVu0SubVector(tt, gp->pos2, gp->pos);


                f1 = sqrtf(sceVu0InnerProduct(tt, tt));


                sceVu0Normalize(nv, tt);


                normal2Angle(tt, nv);
                sceVu0UnitMatrix(mm);
                sceVu0RotMatrixX(mm, mm, tt[0]);
                sceVu0RotMatrixZ(mm, mm, tt[2]);


                ClearVector(tt);
                tt[0] = 0.01f * (p2->ofstR * (gp->param ? gp->param->gRadius : 0.0f));
                tt[1] = -0.01f * (f1 * p2->ofstD);


                sceVu0ApplyMatrix(tt, mm, tt);


                PcRotateStep(p2, 1, param->rotate, dt);
                ccSetQuaternion(qq, nv, DEG2RAD(p2->rotate[1]));
                ccQuaternionToMatrix(mm, qq);


                sceVu0ApplyMatrix(p2->pos, mm, tt);
                p2->pos[3] = 1.0f;
            }
        }
        break;
    }






    if (param->forceType == 1) {
        if (param->force[0] < 0.0f) {
            if (p2->speed <= 0.0f) {
                p2->speed = 0.0f;
                *(u_long128*)p2->velocity = 0;
                return 1;
            }
        }


        if (param->fieldType == 3) {


            sceVu0SubVector(tt, p2->pos, p2->gene->pos);
            f1 = sqrtf(sceVu0InnerProduct(tt, tt));
            rr = sqrtf(sceVu0InnerProduct(p2->velocity, p2->velocity));
            if (f1 <= 2.0f * rr) {
                p2->endFlag = 1;
            }
        }
    }

    return 0;
}

// Explicit f1-f4 override the table's force fields
ccParticleGenerator::ccParticleGenerator(
    ccParticleGeneratorParam* p,
    ccParticleForceFieldParam* f1,
    ccParticleForceFieldParam* f2,
    ccParticleForceFieldParam* f3,
    ccParticleForceFieldParam* f4
)
{
    int i;
    ccParticleForceFieldParam* f;

    param = p;

    pCnt = 0;
    gAge = 0;
    pcAgeFrac = 0.0f;
    pNum = 0;
    regularlyOfst = 0;

    distSW = 1;

    syncRot = 0;
    syncPos = 0;
    syncPos2 = 0;
    syncSW = 0;

    if (p) {
        gRate = param->pGenRate / 30.0f;
    }
    else {
        gRate = 0.0f;
    }

    if (gRate < 1.0f) {
        gRateCnt = 1.0f - gRate;
    }
    else {
        gRateCnt = 0.0f;
    }

    syncPosType = 0;
    syncPosType2 = 0;
    strFlag = 0;
    pauseFlag = 0;

    next = 0;

    if (param) {
        for (i = 0; i < 4; i++) {

            f = 0;
            switch (i) {
            case 0:
                f = f1;
                break;
            case 1:
                f = f2;
                break;
            case 2:
                f = f3;
                break;
            case 3:
                f = f4;
                break;
            }


            if (f == 0) {
                if (param->ffNum[i] != -1) {
                    f = &particleForceFieldTbl[param->ffNum[i]];
                }
            }

            if (f) {

                ff[i] = new ccParticleForceField(f);
            }
            else {
                ff[i] = 0;
            }
        }

        gSyncFlag = param->gSync;
        pSyncFlag = param->pSync;
        gLife = param->gLife;
        pLife = param->pLife;
    }
    else {
        for (i = 0; i < 4; i++) {
            ff[i] = 0;
        }
        gSyncFlag = 0;
        pSyncFlag = 0;
        gLife = -999;
        pLife = -999;
    }

    layer = 0;
    pStopFlag = 0;

    ZeroVector(rot);
    ZERO_VECTOR(pos);
    ZERO_VECTOR(pos2);
    ZERO_VECTOR(offset);
    ZERO_VECTOR(offset2);
    killFlag = 0;
    endFlag = 0;
    sn = generatorSerialNum++;
    pTexMod = -1;
}

ccParticleGenerator::~ccParticleGenerator()
{

    int i;

    for (i = 0; i < 4; i++) {
        if (ff[i]) {
            delete ff[i];
        }
    }
}

void* ccParticleGenerator::Generate()
{
    int n;
    int i;
    float f;
    float r;
    float rr;
    sceVu0FVECTOR fc;
    sceVu0FVECTOR tt;
    sceVu0FMATRIX mm;
    ccParticle* pp;
    pp = ccParticleCtrlGenerateParticle();


    if (!pp) {
        return 0;
    }


    n = rand() >> 3;


    if ((i = pTexMod) == -1) {
        i = param->pTex;
    }



    pp->Setup(this, i, param->pPatRnd, distSW);


    ccParticleCtrlParticleCountUp();
    p2Num++;
    pCnt++;
    pNum++;


    switch (param->rType) {
    case 0:
        if (param->pSync) {
            ClearVector(pp->pos);
        }
        else {
            sceVu0CopyVector(pp->pos, pos);
            pp->pos[3] = 1.0f;
        }
        break;
    case 1:

        r = param->gRadius - (n % 101) * (param->gRadius * param->gRadiusRR) / 100.0f;


        if (param->dType == 3) {
            i = param->pGenRate;
            i = regularlyOfst + param->pDirc + (pNum << 16) / i;
            f = DEG2RAD(i);
            fc[0] = r * sinf(f);
            fc[1] = -r * cosf(f);
            fc[2] = 0.0f;
        }
        else {







            f = DEG2RAD((n << 8) & 0xFF00);
            fc[0] = r * sinf(f);
            fc[1] = -r * cosf(f);
            fc[2] = 0.0f;
        }

        if (param->pSync) {
            sceVu0CopyVector(pp->pos, fc);
        }
        else {
            sceVu0AddVector(pp->pos, pos, fc);
            pp->pos[3] = 1.0f;
        }

        break;
    case 2:

        r = param->gRadius - (n % 101) * (param->gRadius * param->gRadiusRR) / 100.0f;

        f = DEG2RAD(n % 0x7000 - 0x3000);
        fc[2] = r * sinf(f);

        rr = r * cosf(f);
        f = DEG2RAD((n << 8) & 0xFF00);
        fc[0] = rr * sinf(f);
        fc[1] = -rr * cosf(f);

        if (param->pSync) {
            sceVu0CopyVector(pp->pos, fc);
        }
        else {
            sceVu0AddVector(pp->pos, pos, fc);
            pp->pos[3] = 1.0f;
        }
        break;
    case 3:

        r = param->gRadius - (n % 101) * (param->gRadius * param->gRadiusRR) / 100.0f;
        sceVu0ScaleVector(fc, Polyhedron82Table[(n >> 5) % 42], r);

        if (param->pSync) {
            sceVu0CopyVector(pp->pos, fc);
        }
        else {
            sceVu0AddVector(pp->pos, pos, fc);
            pp->pos[3] = 1.0f;
        }
        break;
    case 4:

        sceVu0SubVector(fc, pos2, pos);
        r = sqrtf(sceVu0InnerProduct(fc, fc));
        sceVu0Normalize(fc, fc);


        if (param->dType == 3) {
            pp->temp = r * pNum / (1.0f + param->pGenRate);
        }
        else {
            i = n & 0x3F00;
            pp->temp = r * i / 16128.0f;
        }

        sceVu0ScaleVectorXYZ(fc, fc, pp->temp);


        if (param->pSync) {
            sceVu0CopyVector(pp->pos, fc);
        }
        else {
            sceVu0AddVector(pp->pos, pos, fc);
            pp->pos[3] = 1.0f;
        }
        break;
    case 5:

        sceVu0SubVector(fc, pos2, pos);
        sceVu0CopyVector(tt, fc);
        sceVu0Normalize(fc, fc);
        normal2Angle(fc, fc);
        sceVu0UnitMatrix(mm);
        sceVu0RotMatrixX(mm, mm, fc[0]);
        sceVu0RotMatrixZ(mm, mm, fc[2]);
        i = param->gRadiusRR * (n % 101);
        r = param->gRadius - param->gRadius * i / 100.0f;
        f = DEG2RAD((n << 8) & 0xFF00);
        fc[0] = r * sinf(f);
        fc[1] = 0.0f;
        fc[2] = -r * cosf(f);
        fc[3] = 1.0f;
        sceVu0ApplyMatrix(fc, mm, fc);

        rr = sqrtf(sceVu0InnerProduct(tt, tt));
        sceVu0Normalize(tt, tt);


        if (param->dType == 3) {
            f = rr * pNum / (1.0f + param->pGenRate);
        }
        else {
            f = rr * (n & 0x3F00) / 16128.0f;
        }

        sceVu0ScaleVectorXYZ(tt, tt, f);
        sceVu0AddVector(fc, fc, tt);
        fc[3] = 1.0f;

        if (param->pSync) {
            sceVu0CopyVector(pp->pos, fc);
            pp->rotate[1] = rand() & 0xFC00;
            pp->ofstR = 100 - i;
            pp->ofstD = 100.0f * f / rr;
        }
        else {
            sceVu0AddVector(pp->pos, pos, fc);
            pp->pos[3] = 1.0f;
        }
        break;
    }




    n = rand() >> 3;


    switch (param->dType) {
    case 0:
    case 5:
        f = DEG2RAD(param->pRange - param->pRangeRR / 2 + param->pRangeRR * (n & 0xFF) / 256);

        fc[2] = sinf(f);

        r = cosf(f);
        f = DEG2RAD(param->pDirc - param->pDircRR / 2 + param->pDircRR * ((n >> 12) & 0xFF) / 256);

        fc[0] = r * sinf(f);
        fc[1] = -r * cosf(f);
        sceVu0Normalize(pp->dirc, fc);
        pp->dirc[3] = 1.0f;


        sceVu0ApplyMatrix(pp->dirc, mat, pp->dirc);
        pp->dirc[3] = 1.0f;


        if (param->dType == 5) {
            normal2Angle(pp->rot, pp->dirc);
        }

        pp->speed = param->pIV - (n % 101) * (param->pIV * param->pIVRR) / 100.0f;
        sceVu0ScaleVector(pp->velocity, pp->dirc, pp->speed);

        break;
    case 1:

        if (param->rType == 5) {

            if (param->pSync) {
                sceVu0SubVector(pp->dirc, pp->pos, tt);
                sceVu0Normalize(pp->dirc, pp->dirc);
            }
            else {
                sceVu0AddVector(tt, tt, pos);
                sceVu0SubVector(pp->dirc, pp->pos, tt);
                sceVu0Normalize(pp->dirc, pp->dirc);
            }
            pp->dirc[3] = 1.0f;
        }
        else {
            if (param->pSync) {
                sceVu0Normalize(pp->dirc, pp->pos);
            }
            else {
                sceVu0SubVector(pp->dirc, pp->pos, pos);
                sceVu0Normalize(pp->dirc, pp->dirc);
            }
            pp->dirc[3] = 1.0f;
        }


        sceVu0ApplyMatrix(pp->dirc, mat, pp->dirc);
        pp->dirc[3] = 1.0f;

        pp->speed = param->pIV - ((n >> 16) % 101) * (param->pIV * param->pIVRR) / 100.0f;
        sceVu0ScaleVector(pp->velocity, pp->dirc, pp->speed);
        break;
    case 2:

        if (param->pSync) {
            sceVu0SubVector(pp->dirc, FZeroVector, pp->pos);
            sceVu0Normalize(pp->dirc, pp->dirc);
        }
        else {
            sceVu0SubVector(pp->dirc, pos, pp->pos);
            sceVu0Normalize(pp->dirc, pp->dirc);
        }

        pp->dirc[3] = 1.0f;


        sceVu0ApplyMatrix(pp->dirc, mat, pp->dirc);
        pp->dirc[3] = 1.0f;

        pp->speed = param->pIV - ((n >> 16) % 101) * (param->pIV * param->pIVRR) / 100.0f;
        sceVu0ScaleVector(pp->velocity, pp->dirc, pp->speed);
        break;
    case 4:

        f = DEG2RAD((n & 0x7F00) - 0x4000);
        fc[2] = sinf(f);

        r = cosf(f);
        f = DEG2RAD((n >> 5) & 0xFF00);
        fc[0] = r * sinf(f);
        fc[1] = -r * cosf(f);

        sceVu0Normalize(pp->dirc, fc);
        pp->dirc[3] = 1.0f;


        sceVu0ApplyMatrix(pp->dirc, mat, pp->dirc);
        pp->dirc[3] = 1.0f;

        pp->speed = param->pIV - (n % 101) * (param->pIV * param->pIVRR) / 100.0f;
        sceVu0ScaleVector(pp->velocity, pp->dirc, pp->speed);
        break;
    }


    n = rand() >> 3;


    if (param->pRotRnd == 1 && pp->style == 0) {
        pp->rotate[3] = n & 0xFFF0;
    }


    n = rand() >> 3;


    pp->lifeTime = param->pLife - (n % 101) * (param->pLife * param->pLifeRR) / 100.0f;


    pp->layer = layer;


    pp->strFlag = strFlag;


    return pp;
}

void ccParticleGenerator::Main()
{
    int a;
    int b;
    if (strEffectStopFlag && strFlag) {
        return;
    }
    if (gSyncFlag && syncRot) {
        sceVu0CopyVector(rot, (float*)syncRot);
    }


    if (syncPosType) {
        if (gSyncFlag && syncPos) {
            sceVu0AddVector(pos, offset, ((ccDummyPosRotChunk*)syncPos)->pos);
            pos[3] = 1.0f;
        }
    }
    else if (gSyncFlag && syncPos) {
        sceVu0AddVector(pos, offset, (float*)syncPos);
        pos[3] = 1.0f;
    }


    if (syncPosType2) {
        if (gSyncFlag && syncPos2) {
            sceVu0AddVector(pos2, offset2, ((ccDummyPosRotChunk*)syncPos2)->pos);
            pos2[3] = 1.0f;
        }
    }
    else if (gSyncFlag && syncPos2) {
        sceVu0AddVector(pos2, offset2, (float*)syncPos2);
        pos2[3] = 1.0f;
    }








    sceVu0UnitMatrix(mat);
    sceVu0RotMatrix(mat, mat, rot);


    if (pauseFlag) {
        return;
    }

    if (killFlag > 1 || (syncSW && !*syncSW) || (gLife != -1 && gAge >= gLife)) {











        if (killFlag < 2) {
            ParticleKill();
        }




        if (pCnt <= 0) {
            endFlag = 1;
        }
    }
    else {








        a = gRateCnt;
        gRateCnt += gRate * PC_DtScale();
        b = gRateCnt;


        switch (param->gType) {
        case 0:
            if (a != b) {
                b -= a;
                for (a = 0; a < b; a++) {
                    Generate();
                }
            }
            break;

        case 1:
            if (PC_IsFixedTick()) {
                Generate();
            }
            break;

        case 2:
            if (pNum == 0) {
                for (a = 0; a < param->pGenRate; a++) {
                    Generate();
                }
            }
            break;
        }
    }
    // gAge counts game frames by dt (fraction carried), the same clock as the emission above.


    if (param->gLife != -1) {
        if (gAge >= 0) {
            gAge += PC_StepFrac(PC_DtScale(), &pcAgeFrac);
        }
    }
}

void ccParticleGenerator::ParticleKill()
{



    if (ccCheckParticleGenerator(this)) {
        killFlag = 2;
    }
}

void ccParticleGenerator::ParticleDelete()
{



    if (ccCheckParticleGenerator(this)) {
        killFlag = 3;
    }
}

static inline char ParticleStyle(int t)
{
    return particleTbl[t].style;
}

static inline char ParticleAnm(int t)
{
    return particleTbl[t].anm;
}

// Recoloured variants share a base texture via CLUT
void ccParticle::Setup(ccParticleGenerator* genPtr, int pTex, int patNum, int distCheck)
{
    int texture;
    int orgCLUT;
    int texOffset;
    int rt;
    ccEff* tex;
    rt = 0;


    gene = genPtr;
    dispSW = 1;
    distSW = distCheck != 0;
    strFlag = 0;

    if (gene) {

        killFlag = gene->killFlag != 0;


        syncFlag = gene->pSyncFlag;
    }
    else {
        killFlag = 0;
        syncFlag = 0;
    }
retry:


    switch (pTex) {
    case 101:
    case 102:
    case 103:
    case 104:
    case 105:
    case 106:
    case 107:
    case 108:
        texture = 0;
        orgCLUT = 101;
        break;
    case 109:
    case 110:
    case 111:
    case 112:
    case 113:
    case 114:
    case 115:
    case 116:
    case 117:

        texture = 1;
        orgCLUT = 109;
        break;
    case 118:
    case 119:
    case 120:
    case 121:
    case 122:
    case 123:
    case 124:

        texture = 2;
        orgCLUT = 118;
        break;
    case 125:
    case 126:
    case 127:
    case 128:
    case 129:
    case 130:
    case 131:

        texture = 3;
        orgCLUT = 125;
        break;
    case 132:
    case 133:

        texture = 4;
        orgCLUT = 132;
        break;
    case 134:
    case 135:
    case 136:
    case 137:
    case 138:
    case 139:
    case 140:












        texture = 5;
        orgCLUT = 134;
        break;
    case 141:
    case 142:

        texture = 6;
        orgCLUT = 141;
        break;
    case 143:
    case 144:
    case 145:
    case 146:
    case 147:

        texture = 7;
        orgCLUT = 143;
        break;
    case 148:
    case 149:

        texture = 8;
        orgCLUT = 148;
        break;
    case 150:
    case 151:
    case 152:
    case 153:

        texture = 9;
        orgCLUT = 150;
        break;
    case 154:
    case 155:

        texture = 10;
        orgCLUT = 154;
        break;
    case 156:
    case 157:
    case 158:

        texture = 11;
        orgCLUT = 156;
        break;
    case 159:
    case 160:

        texture = 12;
        orgCLUT = 159;
        break;
    case 161:
    case 162:
    case 163:
    case 164:
    case 165:
    case 166:
    case 167:

        texture = 32;
        orgCLUT = 161;
        break;
    case 168:
    case 169:
    case 170:
    case 171:
    case 172:
    case 173:
    case 174:

        texture = 33;
        orgCLUT = 168;
        break;
    case 175:
    case 176:
    case 177:
    case 178:
    case 179:
    case 180:
    case 181:

        texture = 35;
        orgCLUT = 175;
        break;
    case 182:
    case 183:

        texture = 38;
        orgCLUT = 182;
        break;
    case 184:
    case 185:

        texture = 39;
        orgCLUT = 184;
        break;
    case 186:
    case 187:

        texture = 40;
        orgCLUT = 186;
        break;
    case 188:
    case 189:

        texture = 41;
        orgCLUT = 188;
        break;
    case 190:
    case 191:
    case 192:
    case 193:
    case 194:
    case 195:
    case 196:

        texture = 42;
        orgCLUT = 190;
        break;
    case 197:
    case 198:
    case 199:
    case 200:
    case 201:
    case 202:
    case 203:

        texture = 43;
        orgCLUT = 197;
        break;
    case 204:
    case 205:
    case 206:
    case 207:
    case 208:
    case 209:

        texture = 44;
        orgCLUT = 204;
        break;
    case 210:
    case 211:
    case 212:
    case 213:
    case 214:
    case 215:
    case 216:

        texture = 46;
        orgCLUT = 210;
        break;
    case 217:
    case 218:
    case 219:
    case 220:
    case 221:
    case 222:
    case 223:

        texture = 47;
        orgCLUT = 217;
        break;
    case 224:
    case 225:
    case 226:
    case 227:
    case 228:
    case 229:
    case 230:

        texture = 50;
        orgCLUT = 224;
        break;
    case 231:
    case 232:
    case 233:
    case 234:
    case 235:
    case 236:

        texture = 57;
        orgCLUT = 143;
        break;
    case 238:
    case 239:
    case 240:
    case 241:
    case 242:

        texture = 59;
        orgCLUT = 237;
        break;
    case 243:
    case 244:










        texture = 84;
        orgCLUT = 243;
        break;
    case 91:
    case 92:
    case 93:
    case 94:
    case 95:
    case 96:
    case 97:
    case 98:
    case 99:
    case 100:
    default:
        texture = pTex;
        orgCLUT = 0;
        break;
    }

    if (!rt) {


        if (patNum) {
            texOffset = rand() % patNum;
            if (!particleTbl[texture].style) {
                if (particleTbl[texture].anm == 0 || particleTbl[texture].anm == 1) {
                    pTex += texOffset;
                }
            }
            else {
                pTex += texOffset;
            }

            rt = 1;
            goto retry;
        }
    }

    anmPat = 0;
    texID = pTex;










    style = ParticleStyle(texture);
    endFlag = 0;
    fadeFlag = 0;
    anmType = ParticleAnm(texture);

    switch (style) {
    case 0:


        pChar = new ccEff((ccEffChunk*)particleCcsAdrs[texture], 1);

        static_cast<ccEff*>(pChar)->SetPrim(static_cast<ccEff*>(pChar)->GetPrim() & ~0x20U);

        if (orgCLUT) {
            ((ccEff*)pChar)->tex.clutChunk = (ccClutChunk*)particleCcsAdrs[pTex];
        }

        break;
    case 1:



        pChar = new ccClump((ccClumpChunk*)particleCcsAdrs[texture]);

        ((ccClump*)pChar)->Duplicate(0x3800);
        ((ccClump*)pChar)->SetFogSw(0);

        if (orgCLUT) {
            ((ccClump*)pChar)->ChangeClut((ccClutChunk*)particleCcsAdrs[pTex], (ccClutChunk*)particleCcsAdrs[orgCLUT]);
        }

        break;
    case 2:


        pChar = new ccAnm;



        ((ccAnm*)pChar)->SetAnm((ccAnmChunk*)particleCcsAdrs[texture], 0);
        ((ccAnm*)pChar)->SetFogSw(0);

        if (orgCLUT) {
            ((ccAnm*)pChar)->ChangeClut((ccClutChunk*)particleCcsAdrs[pTex], (ccClutChunk*)particleCcsAdrs[orgCLUT]);
        }
        break;
    }



    if (particleTbl[texture].pat) {


        if (particleTbl[texture].anm == 3 || (!particleTbl[texture].style && particleTbl[texture].anm)) {





            anmPat = rand() % ((ccEff*)pChar)->patNum;
        }
    }

    sn = particleSerialNum++;

    ZeroVector(dirc);
    ZeroVector(rot);
    ZeroVector(offset);
    ZeroVector(velocity);
    scale[0] = scale[1] = scale[2] = 1.0f;
    scale[3] = 1.0f;

    transparency = 1.0f;
    speed = 0.0f;
    size = 1.0f;
    color = 0;

    if (gene) {
        fadeInD = gene->param ? gene->param->pFadeIn : 0x200;
        fadeOutD = gene->param ? gene->param->pFadeOut : 0x100;
    }
    else {
        fadeInD = 0x200;
        fadeOutD = 0x100;
    }

    lifeTime = 1;
    age = 0;
    cnt = 0;
    rotate[0] = 0;
    rotate[1] = 0;
    rotate[2] = 0;
    rotate[3] = 0;
    colorFrac = 0.0f;
    rotFrac[0] = rotFrac[1] = rotFrac[2] = rotFrac[3] = 0.0f;
    rot3Frac[0] = rot3Frac[1] = rot3Frac[2] = 0.0f;
    ofstD = 0;
    ofstR = 0;

    layer = 0;


    if (style == 0) {

        tex = static_cast<ccEff*>(pChar);



        tex->transparency = color / 2048.0f;
    }
}

void ccParticle::Main()
{
    class S {
    public:
        /* 0x00 */ sceVu0FVECTOR tt;
        /* 0x10 */ float dist;
        /* 0x14 */ float tRate;
        /* 0x20 */ sceVu0FVECTOR camPos;
    };
    S* s;
    ccEff* tex = 0;
    ccClump* clump = 0;
    ccAnm* anm = 0;
    float NO_DISP_FC = 7000.0f;
    float RANGE_T = 2000.0f;
    float DISP_FC = 5000.0f;
    int i;


    if (killFlag) {
        if (gene->killFlag == 2) {


            if (fadeFlag == 3) {
                age = lifeTime;
            }
            else {
                fadeFlag = 2;
            }
        }
        else if (gene->killFlag == 3) {


            age = lifeTime;
            fadeFlag = 3;
        }
    }



    if (!(age < lifeTime)) {
        if (fadeFlag == 3) {
            endFlag = 1;
        }
    }


    if (endFlag == 1) {
        texID = -1;

        switch (style) {
        case 0:
            delete (ccEff*)pChar;
            break;
        case 1:

            delete (ccClump*)pChar;
            break;
        case 2:

            delete (ccAnm*)pChar;
            break;
        }

        pChar = 0;
        return;
    }


    s = (S*)ccSpadAlloc(sizeof(S));


    switch (style) {
    case 0:
        tex = (ccEff*)pChar;
        break;
    case 1:

        clump = (ccClump*)pChar;
        break;
    case 2:

        anm = (ccAnm*)pChar;
        break;
    }







    if (gene) {
        for (i = 0; i < 4; i++) {
            if (gene->ff[i]) {
                if (gene->ff[i]->Calc(this)) {
                    lifeTime = -1;
                    fadeFlag = 2;
                }
            }
        }
    }


    PcAddScaledVector(pos, velocity, PC_DtScale());
    pos[3] = 1.0f;



    cameraGetPos(s->camPos, camID);


    if (tex) {
        tex->rotate = DEG2RAD(rotate[3]);
        tex->scaleX = scale[0];
        tex->scaleY = scale[1];
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }
        ccTransPosFW2LW(tex->pos, s->tt);


        if (ccCheckCameraDeg(tex->pos, 0x3000)) {
            dispSW = 1;
        }
        else {
            dispSW = 0;
        }


        if (distSW) {
            sceVu0SubVector(s->camPos, s->camPos, tex->pos);
            s->dist = sqrtf(sceVu0InnerProduct(s->camPos, s->camPos));
            if (s->dist < NO_DISP_FC) {

                s->tRate = (DISP_FC - s->dist) / RANGE_T;
                if (s->tRate < 0.0f) {
                    s->tRate = 0.0f;
                }
                if (s->tRate > 1.0f) {
                    s->tRate = 1.0f;
                }
                if (dispSW && s->tRate != 0.0f) {
                    dispSW = 1;
                    tex->transparency = transparency * (color / 2048.0f) * s->tRate;
                    tex->Draw(anmPat);
                }
                else {
                    dispSW = 0;
                }
            }
            else {
                dispSW = 0;
            }
        }
        else if (dispSW) {
            tex->transparency = transparency * (color / 2048.0f);
            tex->Draw(anmPat);
        }
    }


    if (clump) {
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }
        ccTransPosFW2LW(s->tt, s->tt);
        clump->SetMatrix_PosRotZYXScale(s->tt, rot, scale);


        if (ccCheckCameraDeg(s->tt, 0x3000)) {
            dispSW = 1;
        }
        else {
            dispSW = 0;
        }


        if (distSW) {
            sceVu0SubVector(s->camPos, s->camPos, s->tt);
            s->dist = sqrtf(sceVu0InnerProduct(s->camPos, s->camPos));

            if (s->dist < NO_DISP_FC) {
                s->tRate = (DISP_FC - s->dist) / RANGE_T;
                if (s->tRate < 0.0f) {
                    s->tRate = 0.0f;
                }
                if (s->tRate > 1.0f) {
                    s->tRate = 1.0f;
                }
                if (dispSW && s->tRate != 0.0f) {
                    dispSW = 1;
                    clump->SetTransparency(transparency * (color / 2048.0f) * s->tRate);
                    clump->Draw();
                }
                else {
                    dispSW = 0;
                }
            }
            else {
                dispSW = 0;
            }
        }
        else if (dispSW) {
            clump->SetTransparency(transparency * (color / 2048.0f));
            clump->Draw();
        }
    }


    if (anm) {
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }
        ccTransPosFW2LW(s->tt, s->tt);
        anm->SetMatrix_PosRotZYXScale(s->tt, rot, scale);




        if (!endFlag) {
            endFlag = anm->AnimateForward() ? 1 : 0;
        }


        if (ccCheckCameraDeg(s->tt, 0x3000)) {
            dispSW = 1;
        }
        else {
            dispSW = 0;
        }


        if (distSW) {
            sceVu0SubVector(s->camPos, s->camPos, s->tt);
            s->dist = sqrtf(sceVu0InnerProduct(s->camPos, s->camPos));

            if (s->dist < NO_DISP_FC) {
                s->tRate = (DISP_FC - s->dist) / RANGE_T;
                if (s->tRate < 0.0f) {
                    s->tRate = 0.0f;
                }
                if (s->tRate > 1.0f) {
                    s->tRate = 1.0f;
                }
                if (dispSW && s->tRate != 0.0f) {
                    dispSW = 1;
                    anm->localtp = transparency * (color / 2048.0f) * s->tRate;
                    anm->Draw();
                }
                else {
                    dispSW = 0;
                }
            }
            else {
                dispSW = 0;
            }
        }
        else if (dispSW) {
            anm->localtp = transparency * (color / 2048.0f);
            anm->Draw();
        }
    }







    if (PC_IsFixedTick() && lifeTime != -1) {

        age++;


        if (!(age < lifeTime)) {
            lifeTime = -1;
            fadeFlag = 2;
        }
    }


    if (PC_IsFixedTick() && tex) {

        if (!endFlag && (anmType == 2 || anmType == 3)) {
            anmPat++;

            if (!(anmPat < tex->patNum)) {
                if (anmType == 3) {
                    anmPat = 0;
                }
                else {
                    endFlag = 1;
                }
            }
        }
    }


    switch (fadeFlag) {
    case 0:
        color += PC_StepFrac(fadeInD * PC_DtScale(), &colorFrac);
        if (color >= 0x800) {
            color = 0x800;
            colorFrac = 0.0f;
            fadeFlag++;
        }
        break;
    case 1:
    case 3:
        break;
    case 2:


        color -= PC_StepFrac(fadeOutD * PC_DtScale(), &colorFrac);
        if (color <= 0) {
            color = 1;
            colorFrac = 0.0f;
            fadeFlag++;
        }
        break;
    }



















    if (PC_IsFixedTick()) {
        cnt++;
    }
    ccSys->spadAdrs = (upointer)s;
}

// Main for streamed-demo particles
void ccParticle::MainStr()
{
    class S {
    public:
        /* 0x00 */ sceVu0FVECTOR tt;
        /* 0x10 */ float dist;
        /* 0x14 */ float tRate;
        /* 0x20 */ sceVu0FVECTOR camPos;
    };
    S* s;
    ccEff* tex = 0;
    ccClump* clump = 0;
    ccAnm* anm = 0;
    float NO_DISP_FC = 7000.0f;
    float RANGE_T = 2000.0f;
    float DISP_FC = 5000.0f;
    int i;


    if (strEffectStopFlag && strFlag) {
        return;
    }


    if (killFlag) {
        if (gene->killFlag == 2) {


            if (fadeFlag == 3) {
                age = lifeTime;
            }
            else {
                fadeFlag = 2;
            }
        }
        else if (gene->killFlag == 3) {


            age = lifeTime;
            fadeFlag = 3;
        }
    }



    if (!(age < lifeTime)) {
        if (fadeFlag == 3) {
            endFlag = 1;
        }
    }


    if (endFlag == 1) {
        texID = -1;

        switch (style) {
        case 0:
            delete (ccEff*)pChar;
            break;

        case 1:
            delete (ccClump*)pChar;
            break;

        case 2:
            delete (ccAnm*)pChar;
            break;
        }

        pChar = 0;
        return;
    }


    s = (S*)ccSpadAlloc(sizeof(S));


    switch (style) {
    case 0:
        tex = (ccEff*)pChar;
        break;

    case 1:
        clump = (ccClump*)pChar;
        break;

    case 2:
        anm = (ccAnm*)pChar;
        break;
    }







    if (gene) {
        for (i = 0; i < 4; i++) {
            if (gene->ff[i]) {
                if (gene->ff[i]->Calc(this)) {
                    lifeTime = -1;
                    fadeFlag = 2;
                }
            }
        }
    }


    PcAddScaledVector(pos, velocity, PC_DtScale());
    pos[3] = 1.0f;






    if (tex) {
        tex->rotate = DEG2RAD(rotate[3]);
        tex->scaleX = scale[0];
        tex->scaleY = scale[1];
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }

        sceVu0CopyVector(tex->pos, s->tt);





























        if (dispSW) {
            tex->transparency = transparency * (color / 2048.0f);
            tex->Draw(anmPat);
        }
    }


    if (clump) {
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }

        clump->SetMatrix_PosRotZYXScale(s->tt, rot, scale);




























        if (dispSW) {
            clump->SetTransparency(transparency * (color / 2048.0f));
            clump->Draw();
        }
    }

    if (anm) {
        sceVu0AddVector(s->tt, pos, offset);
        if (syncFlag && gene) {
            sceVu0AddVector(s->tt, s->tt, gene->pos);
        }

        anm->SetMatrix_PosRotZYXScale(s->tt, rot, scale);




        if (!endFlag) {
            endFlag = anm->AnimateForward() ? 1 : 0;
        }




























        if (dispSW) {
            anm->localtp = transparency * (color / 2048.0f);
            anm->Draw();
        }
    }






    if (PC_IsFixedTick() && lifeTime != -1) {

        age++;


        if (!(age < lifeTime)) {
            lifeTime = -1;
            fadeFlag = 2;
        }
    }


    if (PC_IsFixedTick() && tex) {

        if (!endFlag && (anmType == 2 || anmType == 3)) {
            anmPat++;

            if (!(anmPat < tex->patNum)) {
                if (anmType == 3) {
                    anmPat = 0;
                }
                else {
                    endFlag = 1;
                }
            }
        }
    }


    switch (fadeFlag) {
    case 0:
        color += PC_StepFrac(fadeInD * PC_DtScale(), &colorFrac);
        if (color >= 0x800) {
            color = 0x800;
            colorFrac = 0.0f;
            fadeFlag++;
        }
        break;
    case 1:
    case 3:
        break;


    case 2:
        color -= PC_StepFrac(fadeOutD * PC_DtScale(), &colorFrac);
        if (color <= 0) {
            color = 1;
            colorFrac = 0.0f;
            fadeFlag++;
        }
        break;
    }



















    if (PC_IsFixedTick()) {
        cnt++;
    }
    ccSys->spadAdrs = (upointer)s;
}

ccParticleCtrl::ccParticleCtrl(int n)
{

    InitParticleCtrl(n);
}

ccParticleCtrl::~ccParticleCtrl()
{

    FreeParticleCtrl();
}

void ccParticleCtrl::InitParticleCtrl(int sw)
{
    int i;
    ccStream* ccs;
    ccParticle* p2;


    for (i = 0; i < 245; i++) {
        ccs = ccStream::GetCCSAdrs(particleCcsAnmTbl[i].ccs);

        particleCcsAdrs[i] = ccs->GetChunkAdrsF(particleCcsAnmTbl[i].anm, 0);
    }


    gTop = 0;
    gTail = 0;
    strFlag = sw;

    if (sw) {
        pWork = particlesStr;
        pMax = 150;
    }
    else {
        pWork = particles;
        pMax = 2000;
    }

    gNum = 0;
    pNum = 0;
    particleSearch = 0;


    for (i = 0, p2 = pWork; i < pMax; i++, p2++) {
        p2->texID = -1;
    }
}

void ccParticleCtrl::FreeParticleCtrl()
{
    int i;
    ccParticle* p2;
    ccParticleGenerator* gp;
    ccParticleGenerator* gpNext;



    gp = gTop;
    while (gp) {
        gpNext = gp->next;

        DelGenerator(gp);
        delete gp;
        gp = gpNext;
    }


    p2 = pWork;
    for (i = 0; i < pMax; i++, p2++) {
        if (pWork[i].texID != -1) {
            if (p2->pChar) {
                switch (p2->style) {
                case 0:
                    delete p2->pChar;
                    break;

                case 1:
                    delete (ccClump*)p2->pChar;
                    break;

                case 2:
                    delete (ccAnm*)p2->pChar;
                    break;
                }

                p2->pChar = 0;
            }
        }
    }
}

// Free particles have texID -1; search direction alternates
ccParticle* ccParticleCtrl::GenerateParticle()
{
    int i;
    ccParticle* p2;

    particleSearch = (unsigned short)(particleSearch ? 0 : 1);

    if (particleSearch) {
        p2 = pWork;
        for (i = 0; i < pMax; i++, p2++) {
            if (p2->texID == -1) {
                return p2;
            }
        }
    }
    else {
        p2 = &pWork[pMax - 1];
        for (i = pMax - 1; i > -1; i--, p2--) {
            if (p2->texID == -1) {
                return p2;
            }
        }
    }

    return 0;
}
#pragma dont_inline on

void ccParticleCtrl::DelGenerator(ccParticleGenerator* p)
{
    ccParticleGenerator* gp;

    gp = gTop;
    if (!gTop) {
        return;
    }

    if (gp == p) {
        gTop = gp->next;
        if (!gTop) {
            gTail = 0;
        }
    }
    else {
        while (gp->next != p) {
            gp = gp->next;
        }

        gp->next = gp->next->next;
        if (!gp->next) {
            gTail = gp;
        }
    }

    gNum--;
}

#pragma dont_inline off

void ccParticleCtrl::Main()
{
    int i;
    ccParticleGenerator* gp;
    ccParticleGenerator* gpNext;
    ccParticle* p2;
    ccLayer* alp;






    gp = gTop;



    while (gp) {
        gp->Main();
        gpNext = gp->next;
        if (gp->endFlag) {

            DelGenerator(gp);
            delete gp;
        }




        gp = gpNext;
    }





    alp = ccLayer::GetActive();


    p2 = pWork;
    for (i = 0; i < pMax; i++, p2++) {
        if (p2->texID != -1) {


            if (p2->layer) {
                ccLayer::active = p2->layer;
            }
            else {
                ccLayer::active = worldman->effLayer;
            }


            if (p2->strFlag) {
                p2->MainStr();
            }
            else {
                p2->Main();
            }
            // Finished this frame
            if (p2->texID == -1) {

                if (p2->gene) {
                    p2->gene->pCnt--;
                }
                pNum--;
            }
        }
    }


    ccLayer::active = alp;
}

// Pass -1 to keep the generator's texture
static inline void SetTexMod(ccParticleGenerator* gp, int tx)
{
    if (tx != -1) {
        gp->pTexMod = tx;
    }
}

ccConditionEffect::ccConditionEffect(ccChar* cp, int num)
{
    int i;
    int tx1;
    int tx2;
    int tx3;
    int tx4;
    int gp1;
    int gp2;
    ccParticleGenerator* gp;
    sceVu0FVECTOR pos;
    float head;
    ccParticleEffectParam* ep;
    ccParticleForceFieldParam* ffp0;
    ccParticleForceFieldParam* ffp1;
    ccParticleForceFieldParam* ffp2;
    ccParticleForceFieldParam* ffp3;
    ffp3 = ffp2 = ffp1 = ffp0 = 0; // UNUSED: for DWARF
    tx4 = tx3 = 0; /* UNUSED: for DWARF */
    tx2 = tx1 = -1;







    now = num;


    for (i = 0; i < 5; i++) {
        gene[i] = 0;
    }
    eff = 0;


    head = cp->base->height;

    ep = &particleEffectTbl[num];


    switch (num) {
    case 5:



        gp1 = 0xC7;
        tx2 = 0x91;

        goto cond0;
    case 3:

        tx1 = 0x11;
        tx2 = 0x90;
    case 0:

        gp1 = 0xC5;
    cond0:



        gp = new ccParticleGenerator(&particleGeneratorTbl[gp1], 0, 0, 0, 0);


        SetTexMod(gp, tx1);


        ZeroVector(pos);
        pos[2] += head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[0] = gp;



        gp = new ccParticleGenerator(&particleGeneratorTbl[0xC6], 0, 0, 0, 0);


        SetTexMod(gp, tx2);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[1] = gp;
        break;
    case 1:




        tx1 = 0x9E;
        tx2 = 0x8F;


        gp = new ccParticleGenerator(&particleGeneratorTbl[0xC6], 0, 0, 0, 0);


        SetTexMod(gp, tx1);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[0] = gp;



        gp = new ccParticleGenerator(&particleGeneratorTbl[0xC6], 0, 0, 0, 0);


        SetTexMod(gp, tx2);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[1] = gp;
        break;
    case 22:




        gp2 = 0xCA;
        tx1 = 0x10;
        tx2 = 0x91;
        goto cond2;
    case 6:

        gp2 = 0xC9;
        tx1 = 0x24;
        tx2 = 0x93;
        goto cond2;
    case 4:

        gp2 = 0xC9;
        tx1 = 0x12;
        tx2 = 0x91;
        goto cond2;
    case 2:

        gp2 = 0xC9;
        tx1 = 0x10;
        tx2 = 0x91;
    cond2:

        gp = new ccParticleGenerator(&particleGeneratorTbl[0xC8], 0, 0, 0, 0);


        SetTexMod(gp, tx1);


        ZeroVector(pos);
        pos[2] += head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[0] = gp;

        for (i = 0; i < 3; i++) {

            gp = new ccParticleGenerator(&particleGeneratorTbl[gp2], 0, 0, 0, 0);


            SetTexMod(gp, tx1);


            ZeroVector(pos);
            pos[2] += head;
            sceVu0CopyVector(gp->offset, pos);


            gp->SyncPos(PosOf(cp));


            if (!ccCheckParticleGenerator(gp)) {
                gp->killFlag = 1;
            }


            ccParticleCtrlAddGenerator(gp);
            gene[i + 1] = gp;
        }


        gp = new ccParticleGenerator(&particleGeneratorTbl[0xC6], 0, 0, 0, 0);


        SetTexMod(gp, tx2);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[4] = gp;
        break;
    case 13:





        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x6B;
        tx2 = 0xCA;
        goto cond13;
    case 14:


        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x0;
        tx2 = 0xC6;
        goto cond13;
    case 15:


        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x66;
        tx2 = 0xC7;
        goto cond13;
    case 16:


        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x68;
        tx2 = 0x2B;
        goto cond13;
    case 17:


        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x67;
        tx2 = 0xC8;
        goto cond13;
    case 18:


        gp2 = 0xCC;
        gp1 = 0x1F;
        tx1 = 0x69;
        tx2 = 0xC9;
        goto cond13;
    case 29:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x6B;
        tx2 = 0xCA;
        goto cond13;
    case 30:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x0;
        tx2 = 0xC6;
        goto cond13;
    case 31:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x66;
        tx2 = 0xC7;
        goto cond13;
    case 32:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x68;
        tx2 = 0x2B;
        goto cond13;
    case 33:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x67;
        tx2 = 0xC8;
        goto cond13;
    case 34:

        gp1 = 0x25;
        gp2 = 0xCB;
        tx1 = 0x69;
        tx2 = 0xC9;
    cond13:

        gp = new ccParticleGenerator(&particleGeneratorTbl[gp1], 0, 0, 0, 0);


        SetTexMod(gp, tx1);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[0] = gp;



        gp = new ccParticleGenerator(&particleGeneratorTbl[gp2], 0, 0, 0, 0);


        SetTexMod(gp, tx2);


        ZeroVector(pos);
        pos[2] += 0.5f * head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[1] = gp;
        break;
    case 21:


        tx1 = 0x76;
        goto cond20;
    case 20:

        tx1 = 0x77;
    cond20:

        gp = new ccParticleGenerator(&particleGeneratorTbl[0xCD], 0, 0, 0, 0);


        SetTexMod(gp, tx1);


        ZeroVector(pos);
        pos[2] += head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[4] = gp;
        goto def;
    case -1:




        for (i = 0; i < 2; i++) {


            gp = new ccParticleGenerator(&particleGeneratorTbl[0xD1], &particleForceFieldTbl[i + 0x69], &particleForceFieldTbl[i + 0x6B], 0, 0);




            ZeroVector(pos);
            pos[2] += head;
            sceVu0CopyVector(gp->offset, pos);


            gp->SyncPos(PosOf(cp));


            if (!ccCheckParticleGenerator(gp)) {
                gp->killFlag = 1;
            }


            ccParticleCtrlAddGenerator(gp);
            gene[i] = gp;
        }


        gp = new ccParticleGenerator(&particleGeneratorTbl[0xD2], 0, 0, 0, 0);


        ZeroVector(pos);
        pos[2] += 50.0f + head;
        sceVu0CopyVector(gp->offset, pos);


        gp->SyncPos(PosOf(cp));


        if (!ccCheckParticleGenerator(gp)) {
            gp->killFlag = 1;
        }


        ccParticleCtrlAddGenerator(gp);
        gene[2] = gp;
        break;
    default:
    def:




        for (i = 0; i < 4; i++) {
            if (ep->geneNum[i] != -1) {

                gp = new ccParticleGenerator(&particleGeneratorTbl[ep->geneNum[i]], 0, 0, 0, 0);
                if (gp->gSyncFlag) {
                    ZeroVector(pos);
                    pos[2] = ep->offset[i];
                    if (ep->sync[i] == 2) {
                        pos[2] += head;
                    }
                    sceVu0CopyVector(gp->offset, pos);
                    gp->SyncPos(PosOf(cp));
                }
                else {
                    sceVu0CopyVector(pos, cp->pos);
                    pos[2] += ep->offset[i];
                    sceVu0CopyVector(gp->pos, pos);
                }


                if (!ccCheckParticleGenerator(gp)) {
                    gp->killFlag = 1;
                }


                ccParticleCtrlAddGenerator(gp);

                gene[i] = gp;
            }
        }
        break;
    }


    switch (num) {
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
    case 30:
    case 31:
    case 32:
    case 33:
    case 34:
        eff = effAbilityUp(cp, num);

        if (eff) {
            effSN = ((ccEffect*)eff)->sn;
        }

        break;
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:

        eff = effAbilityDown(cp, num);

        if (eff) {
            effSN = ((ccEffect*)eff)->sn;
        }
        break;
    }
}

// Fade out if now is 0, remove at once if -1
ccConditionEffect::~ccConditionEffect()
{
    int i;
    ccEffect* ep;

    for (i = 0; i < 5; i++) {
        if (gene[i]) {
            if (now == 0) {
                gene[i]->ParticleKill();
            }
            else if (now == -1) {
                gene[i]->ParticleDelete();
            }
            gene[i] = 0;
        }
    }

    if (eff) {
        ep = (ccEffect*)eff;



        if (effSN == ep->sn) {
            ep->endFlag = 1;
        }
    }
}

ccConditionEffect* setConditionEffect(ccChar* cp)
{
    ccConditionEffect* ep;



    ep = new ccConditionEffect(cp, cp->GetConditionNum());
    return ep;
}

void killConditionEffect(ccConditionEffect* ep)
{


    if (ep) {
        ep->now = 0;
        delete ep;
    }
}

void deleteConditionEffect(ccConditionEffect* ep)
{

    if (ep) {
        ep->now = -1;
        delete ep;
    }
}

void startParticleEffect(ccChar* cp, int num)
{
    int i;
    ccParticleGenerator* gp;
    sceVu0FVECTOR pos;
    float head;
    float half;
    ccParticleEffectParam* ep;


    head = cp->base->height;
    half = 0.5f * head;

    ep = &particleEffectTbl[num];


    for (i = 0; i < 4; i++) {
        if (ep->geneNum[i] != -1) {


            gp = new ccParticleGenerator(&particleGeneratorTbl[ep->geneNum[i]], 0, 0, 0, 0);


            if (gp->gSyncFlag) {
                ZeroVector(pos);
                pos[2] = ep->offset[i];
                if (ep->sync[i] == 2) {
                    pos[2] += head;
                }
                else if (ep->sync[i] == 3) {
                    pos[2] += half;
                }
                sceVu0CopyVector(gp->offset, pos);
                gp->SyncPos(PosOf(cp));
            }
            else {
                sceVu0CopyVector(pos, cp->pos);
                pos[2] += ep->offset[i];
                sceVu0CopyVector(gp->pos, pos);
            }


            ccParticleCtrlAddGenerator(gp);
        }
    }
}

inline void SetSyncPos2(ccParticleGenerator* gp, float* p)
{
    gp->syncPosType2 = 0;
    gp->syncPos2 = p;
}

void startParticleEffect2(sceVu0FVECTOR* s, sceVu0FVECTOR* e, int num, int* sw)
{
    int i;
    ccParticleGenerator* gp;
    ccParticleEffectParam* ep;


    ep = &particleEffectTbl[num];


    for (i = 0; i < 4; i++) {
        if (ep->geneNum[i] != -1) {


            gp = new ccParticleGenerator(&particleGeneratorTbl[ep->geneNum[i]], 0, 0, 0, 0);


            gp->syncSW = sw;

            if (gp->gSyncFlag) {
                gp->SyncPos(*s);
                SetSyncPos2(gp, *e);
            }
            else {
                sceVu0CopyVector(gp->pos, *s);
                sceVu0CopyVector(gp->pos2, *e);
            }


            if (!ccCheckParticleGenerator(gp)) {
                gp->killFlag = 1;
            }


            ccParticleCtrlAddGenerator(gp);
        }
    }
}

void startParticleGenerator(ccParticleGenerator* gp)
{


    ccParticleCtrlAddGenerator(gp);
}

ccParticle* ccParticleSetup(int t, float* p, int life, int pat, ccParticleGenerator* gp)
{



    ccParticle* pp = ccParticleCtrlGenerateParticle();


    if (pp) {

        pp->Setup(gp, t, pat, 1);


        sceVu0CopyVector(pp->pos, p);


        pp->lifeTime = life;


        ccParticleCtrlParticleCountUp();
        p2Num++;
    }


    return pp;
}

void* ccParticleAdrs(int t)
{
    return particleCcsAdrs[t];
}

void ccParticleCtrlAddGenerator(ccParticleGenerator* gp)
{
    if (particleThreadStrFlag) {

        particleSystemStr->AddGenerator(gp);
    }
    else {
        particleSystem->AddGenerator(gp);
    }
}

void ccParticleCtrlParticleCountUp()
{
    if (particleThreadStrFlag) {

        particleSystemStr->pNum++;
    }
    else {
        particleSystem->pNum++;
    }
}

ccParticle* ccParticleCtrlGenerateParticle()
{
    ccParticle* result;



    if (particleThreadStrFlag) {

        result = particleSystemStr->GenerateParticle();
    }
    else {
        result = particleSystem->GenerateParticle();
    }

    return result;
}

int ccCheckParticleGenerator(ccParticleGenerator* gp)
{
    if (particleSystem) {
        if (particleSystem->SearchGenerator(gp)) {
            return 1;
        }
    }

    if (particleSystemStr) {
        if (particleSystemStr->SearchGenerator(gp)) {
            return 1;
        }
    }

    return 0;
}
