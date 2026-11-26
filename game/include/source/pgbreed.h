#ifndef PGBREED_H
#define PGBREED_H

#include "libvu0.h"
#include "source/ccSaveData.h"
#include "source/gimmick.h"

class ccAnm;
class ccClump;
class ccEntry;
class ccStream;

// A food's effect on grunty growth
class FOOD_PARAM {
public:
    /* 0x0 */ signed short size;
    /* 0x2 */ signed short smell;
    /* 0x4 */ signed short crooked;
    /* 0x6 */ signed short cruel;
    /* 0x8 */ signed short iq;
    /* 0xA */ signed short pure;
}; /* size 0xc */

// Grunty on the ranch or, once grown, in a field
class ccPGuso : public ccGimmick {
public:
    /* 0x1E0 */ ccClump* clumpB;
    /* 0x1E4 */ ccAnm* anmB;
    /* 0x1E8 */ ccStream* ccscB;
    /* 0x1EC */ ccClump* clumpC;
    /* 0x1F0 */ ccAnm* anmC;
    /* 0x1F4 */ ccStream* ccscC;
    /* 0x200 */ sceVu0FVECTOR nextPos;
    /* 0x210 */ sceVu0FVECTOR oldPos;
    /* 0x220 */ sceVu0FVECTOR scale;
    /* 0x230 */ sceVu0FVECTOR plPos;
    /* 0x240 */ sceVu0FVECTOR plDir;
    /* 0x250 */ sceVu0FVECTOR camPos;
    /* 0x260 */ sceVu0FVECTOR camView;
    /* 0x270 */ int inuID;
    /* 0x274 */ int localID;
    /* 0x278 */ int actNum;
    /* 0x27C */ int actNumOld;
    /* 0x280 */ int actChange;
    /* 0x284 */ int actProcess;
    /* 0x288 */ int actCnt;
    /* 0x28C */ int anmNum;
    /* 0x290 */ int discNum;
    /* 0x294 */ signed short bodyHitFlag;
    /* 0x296 */ signed short bodyHitCnt;
    /* 0x298 */ signed short posCnt;
    /* 0x29A */ signed short foodKind;
    /* 0x29C */ signed short foodNum;
    /* 0x29E */ signed short gpSub[5];
    /* 0x2A8 */ signed short adultType;
    /* 0x2AA */ signed short dmylevel;
    /* 0x2AC */ unsigned short spdeg;
    /* 0x2AE */ char growthNum;
    /* 0x2AF */ char msgNum;
    /* 0x2B0 */ float dist;
    /* 0x2B4 */ float speed;
    /* 0x2B8 */ float pgScale;
    /* 0x2BC */ float camdist;
    /* 0x2C0 */ float camdeg;
    /* 0x2C4 */ char** markPos;
    /* 0x2C8 */ char** markPosRes;
    /* 0x2CC */ char** anmTbl;
    /* 0x2D0 */ GROWTH_PARAM grow;
    /* 0x2E8 */ GROWTH_PARAM* gSaveParam;
    /* 0x2EC */ int camFlag;
    /* 0x2F0 */ int delFlag;
    /* 0x2F4 */ int evolevel;
    /* 0x2F8 */ int evonum;
    /* 0x2FC */ int evocnt;
    /* 0x300 */ int chatcnt;
    /* 0x304 */ unsigned char evoflag;
    /* 0x305 */ unsigned char exist;
    /* 0x306 */ unsigned char chatFlag;
    /* 0x307 */ unsigned char foodMode;
    /* 0x308 */ float transrate[2];
    /* 0x310 */ int selFood;
    /* 0x314 */ float testScale;
    /* 0x320 */ sceVu0FVECTOR testpos;

    ccPGuso(ccEntry* ent);
    unsigned char main();
    void adultMain();
    void move();
    void JudgeGrowth(GROWTH_PARAM* gp, short (&judge)[6]);
    void paramCalc();
    void evoAct();
    void evoActChibi2();
    void evoActPon1();
    void evoActPon2();
    void evoActAdult();
    void runAway();
    void pgDead();
    void adultSetup();
    void changeAnmPG(int anmNo, int level);
    void burpEff();
    void evoEff();
    void effect();
    void moveCam();
    void testDisp();
}; /* size 0x330 */
#ifndef PC_PORT
typedef char check_size_ccPGuso[sizeof(ccPGuso) == 0x330 ? 1 : -1];
#endif

extern FOOD_PARAM foodTbl[];

void ccRegisterInu();
void ccSetChibiGuso();
int ccPgAdultCheck(int townNum, int pgType);

void ccAddRequestFileListInu();

#endif
