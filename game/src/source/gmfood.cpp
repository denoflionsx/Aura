#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "source/calc.h"
#include "source/effect.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "source/vector.h"

class ccGimFood : public ccGimmick {
public:
    /* 0x1E0 */ unsigned char perceive : 1;
    /* 0x1E4 */ int foodId;
    /* 0x1F0 */ sceVu0FVECTOR scale;
    /* 0x200 */ sceVu0FVECTOR roll;
    /* 0x210 */ float springCnt;
    /* 0x214 */ float springDec;
    /* 0x218 */ float springZoom;
    /* 0x21C */ int rollCnt;
    /* 0x220 */ int rollStab;
    /* 0x224 */ int rollDump;
    /* 0x228 */ signed short deg[4];
    /* 0x230 */ float initDirc;

    ccGimFood(ccEntry* ent);
    void actRolling();
    unsigned char main();
}; /* size 0x240 */
#ifndef PC_PORT
typedef char check_size_ccGimFood[sizeof(ccGimFood) == 0x240 ? 1 : -1];
#endif

const ccChunkName foodAnimTbl[16][1] = {
    "ANM_xgfood00a", "ANM_xgfood01a", "ANM_xgfood02a", "ANM_xgfood03a", "ANM_xgfood04a", "ANM_xgfood05a", "ANM_xgfood06a", "ANM_xgfood07a",
    "ANM_xgfood08a", "ANM_xgfood09a", "ANM_xgfood0aa", "ANM_xgfood0ba", "ANM_xgfood0ca", "ANM_xgfood0da", "ANM_xgfood0ea", "ANM_xgfood0fa",
};

inline void InitBodyHit(ccEntryObj* o)
{
    ccCharBaseParam* b;

    b = o->base;
    sceVu0CopyVector(o->bodyHit.pos, o->pos);
    o->bodyHit.radius = b->width;
    o->bodyHit.height = b->height / 2.0f;
    o->bodyHit.type = b->type;
    o->bodyHit.SetHitSW(1);
}

static void ccDestGimFood(ccEntryObj* obj);

ccChar* ccEntryGimFood(ccEntry* ent)
{
    ccGimFood* gw;

    gw = new ccGimFood(ent);
    return gw;
}

static void ccDestGimFood(ccEntryObj* obj)
{
    ccGimFood* gw;

    gw = (ccGimFood*)obj;
}

ccGimFood::ccGimFood(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lposp;
    ccCharBaseParam* bParam;
    ccStream* lccsc;
    ccClump* lclump;
    ccAnm* lanm;

    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);
    sceVu0CopyVector(pos, lep->pos);
    ccTransPosW2P(lposp, lep->pos);
    sceVu0CopyVector(posP, lposp);
    sceVu0CopyVector(dirc, lep->dirc);
    gimId = lep->id;
    foodId = gimId - 0x16;
    bParam = (ccCharBaseParam*)ccGetGimmickParam(gimId);
    SetBaseParam((ccGimmickParam*)bParam);
    actNum = 0;
    scale[0] = scale[1] = scale[2] = scale[3] = 1.0f;
    deg[0] = 0;
    deg[1] = 0;
    deg[2] = 0;
    initDirc = dirc[2];
    springCnt = springDec = springZoom = 0.0f;
    rollCnt = rollStab = rollDump = 0;
    ZERO_VECTOR(roll);
    perceive = 0;
    InitBodyHit(this);
    lccsc = ent->ccsc;
    ccsc = lccsc;
    lclump = new ccClump((ccClumpChunk*)lccsc->GetChunkAdrsF("CMP_trall", 0));
    clump = lclump;
    lanm = anm = new ccAnm;
    lanm->ApplyClump(lclump, lccsc);
    lanm->SetAnm((ccAnmChunk*)lccsc->GetChunkAdrsF(foodAnimTbl[foodId][0], 0), 0);
    destFunc = ccDestGimFood;
}

void ccGimFood::actRolling()
{
    int yrollEnd;

    yrollEnd = 0;
    if (fabs(roll[1]) < 0.01f) {
        roll[1] = ccGetDircChgF(dirc[1], 0.0f, rollStab);
        if (fabs(roll[1]) < 0.01f) {
            yrollEnd = 1;
        }
    }
    else {
        dirc[1] += roll[1];
        if (dirc[1] > 3.1415927f) {
            dirc[1] -= 6.2831855f;
        }

        if (dirc[1] < -3.1415927f) {
            dirc[1] += 6.2831855f;
        }

        ccSetDirc(&roll[1], 0.0f, rollDump);
    }

    if (yrollEnd) {
        roll[1] = 0.0f;
        roll[0] = 0.0f;
        dirc[1] = 0.0f;
        dirc[0] = 0.0f;
        rollCnt = 0;
    }
}

unsigned char ccGimFood::main()
{
    float spr_zoom;
    int spr_time;
    int spr_loop;
    float rol_disp;
    int rol_lsf;
    int rol_ldf;
    float lcv;

    if (freezeFlag) {
        return 0;
    }

    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);
    if (plDist > 1000.0f) {
        ccSetDirc(&dirc[2], initDirc, 0x80);
        ccSetDirc(&dirc[2], DEG2RAD(RAD2DEG(plDirc) + 0x8000), 0x80);
        perceive = 0;
    }
    else {
        if (!perceive) {
            rollCnt = 0;
            springCnt = 0.0f;
            ccVoicePgFood(foodId);
        }

        ccSetDirc(&dirc[2], plDirc, 0x80);
        perceive = 1;
    }

    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        if (springCnt) {
            if (springCnt < 0.01f) {
                springCnt = 0.0f;
            }
            else {
                springCnt = springCnt - springDec;
                scale[2] = 1.0f + springZoom * (springCnt * sinf(6.2831855f * springCnt));
            }
        }
        else {
            switch (perceive) {
            case 0:
                spr_loop = ccRand() & 3;
                if (spr_loop == 0) {
                    spr_time = ccRand() & 3;
                    springCnt = spr_time;
                    spr_zoom = 0.2f;
                    springZoom = spr_zoom / springCnt;
                    springDec = springCnt / 90.0f;
                }
                break;
            case 1:
                if (actNum != 2) {
                    ccSeOn3D(0xA4, pos);
                }

                spr_time = ccRand() & 7;
                springCnt = spr_time;
                spr_zoom = 0.3f;
                springZoom = spr_zoom / springCnt;
                springDec = springCnt / 30.0f;
                break;
            }
        }

        if (rollCnt) {
            actRolling();
        }
        else {
            switch (perceive) {
            case 0:
                if (!(ccRand() & 3)) {
                    rol_disp = 0.7853982f;
                    rol_lsf = 0x80;
                    rol_ldf = 0x100;
                    rollStab = rol_lsf;
                    rollDump = rol_ldf;
                    rollCnt = 1;
                    roll[0] = ccGetDircChgF(dirc[0], ccRandF(rol_disp), rollDump);
                    roll[1] = ccGetDircChgF(dirc[1], ccRandF(rol_disp), rollDump);
                }
                break;
            case 1:
                rol_disp = 0.7853982f;
                rol_lsf = 0x30;
                rol_ldf = 0x4C;
                rollStab = rol_lsf;
                rollDump = rol_ldf;
                rollCnt = 1;
                roll[0] = ccGetDircChgF(dirc[0], ccRandF(rol_disp), rollDump);
                roll[1] = ccGetDircChgF(dirc[1], ccRandF(rol_disp), rollDump);
                break;
            }
        }

        switch (actNum) {
        case 0:
            switch (actCnt++) {
            case 0:
                deg[0] = ccRandS();
                break;
            }

            if (affectFlag) {
                affectFlag = 0;
                switch (affectType) {
                case 11:
                    actNum = 1;
                    actCnt = 0;
                    break;
                }
            }
            break;
        case 1:
            switch (actCnt++) {
            case 0:
                deleteCmnd(1);
                ccSeOn3DNote(0xB3, pos, 0x46);
                break;
            case 20:
                actNum = 2;
                actCnt = 0;
                break;
            }
            break;
        case 2:
            switch (actCnt++) {
            case 0:
                effOpenBox(pos);
                ccSeOn3D(0x4D, pos);
                fadeFlag = 2;
                fadeCnt = 30;
                deg[2] = 0;
                deg[3] = 0;
            default:
                rollCnt = 0;
                springCnt = 0.0f;
                deg[2] += 0x2345;
                lcv = sinf(DEG2RAD(deg[2]));
                if (lcv < 0.0f) {
                    lcv *= -1.0f;
                }

                scale[2] = 0.5f + 0.02f * actCnt + lcv * (0.01f * actCnt);
                break;
            case 30:
                return 1;
            }
            break;
        }
    }

    if (dispSW) {
        dispSW = ccCheckCameraDeg(pos, 0x3000) != 0;
        if (dispSW) {
            anmFlag = anm->AnimateForward();
            anm->SetMatrix_PosRotZYXScale(pos, dirc, scale);
            Draw();
        }
    }

    return 0;
}
