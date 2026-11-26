// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 965 after 120
#pragma name_counter 1084 after 194
#pragma name_counter 1182 after 269
#include "source/merchan.h"

#include "portability.h"
#include "source/calc.h"
#include "source/effect.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/vector.h"

#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "system/syshelper.h"

#include "libvu0.h"
#include "math.h"

static char* merchan1AnmTbl[3] = { "ANM_ctr1nut0", "ANM_ctr1act0", "ANM_ctr1act2" };
static char* merchan2AnmTbl[3] = { "ANM_ctr2nut0", "ANM_ctr2act0", "ANM_ctr2act2" };
static char* merchan3AnmTbl[3] = { "ANM_ctr3nut0", "ANM_ctr3act0", "ANM_ctr3act2" };
static char* merchan4AnmTbl[3] = { "ANM_ctr4nut0", "ANM_ctr4act0", "ANM_ctr4act2" };
static char* sysopeAnmTbl[3] = { "ANM_ctr1nut0", "ANM_ctr1act0", "ANM_ctr1act2" };
static char* quizmanAnmTbl[3] = { "ANM_ctr2nut0", "ANM_ctr2act0", "ANM_ctr2act2" };
static char** merchanAnmPtr[4] = { merchan1AnmTbl, merchan2AnmTbl, merchan3AnmTbl, merchan4AnmTbl };

sceVu0FVECTOR breederCamPos[4] = {
    { -2031.13f, -5310.77f, 195.58f, 1.0f },
    { -3274.86f, -3477.22f, 227.6f, 1.0f },
    { -95.21f, -7404.06f, -145.67f, 1.0f },
    { 1132.04f, -2664.61f, 193.2f, 1.0f },
};
sceVu0FVECTOR breederCamView[4] = {
    { -2202.21f, -5772.92f, 111.04f, 1.0f },
    { -3761.74f, -3430.21f, 123.95f, 1.0f },
    { -151.72f, -7895.55f, -218.04f, 1.0f },
    { 912.82f, -2220.86f, 122.25f, 1.0f },
};

static void breederInfluence(ccChar* p);

void ccRegisterMerchant()
{

    switch (game->town) {
    case 0:
        ccRegisterNpc(0);
        ccRegisterNpc(1);
        ccRegisterNpc(2);
        ccRegisterNpc(3);
        ccRegisterNpc(4);
        break;
    case 1:
        ccRegisterNpc(5);
        ccRegisterNpc(6);
        ccRegisterNpc(7);
        ccRegisterNpc(8);
        ccRegisterNpc(9);
        break;
    case 2:
        ccRegisterNpc(11);
        ccRegisterNpc(12);
        ccRegisterNpc(13);
        ccRegisterNpc(14);
        ccRegisterNpc(15);
        break;
    case 3:
        ccRegisterNpc(17);
        ccRegisterNpc(18);
        ccRegisterNpc(19);
        ccRegisterNpc(20);
        ccRegisterNpc(21);
        break;
    case 4:
        ccRegisterNpc(23);
        ccRegisterNpc(24);
        ccRegisterNpc(25);
        ccRegisterNpc(26);
        ccRegisterNpc(27);
        break;
    }
}

inline int GameArea()
{
    return game->area;
}

static ccEntryObj* setMerchant(int npcId)
{
    ccEntryParam ep;
    ccDummyPosRotChunk* dmy;
    int i;

    ccEntryParamClear(&ep);


    ep.type = 2;
    ep.id = npcId;
    ep.area = GameArea();
    switch (game->area) {
    case 0:
        ep.areaNum = game->town;
        break;
    case 1:
        ep.areaNum = game->field;
        break;
    case 2:
        ep.areaNum = game->dungeon;
        break;
    }
    ep.floor = game->floor;
    ep.block = game->block;
    ep.entRoot = -1;



    for (i = 0; i < 3; i++) {
        ep.pos[i] = 0.0f;
        ep.dirc[i] = 0.0f;
    }
    switch (npcId) {
    case 0:
    case 5:
    case 11:
    case 17:
    case 23:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant1", 0);
        break;
    case 3:
    case 8:
    case 14:
    case 20:
    case 26:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant2", 0);
        break;
    case 2:
    case 7:
    case 13:
    case 19:
    case 25:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant3", 0);
        break;
    case 1:
    case 6:
    case 12:
    case 18:
    case 24:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant4", 0);
        break;
    case 4:
    case 9:
    case 15:
    case 21:
    case 27:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant5", 0);
        break;
    case 10:
    case 16:
    case 22:
    case 28:
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant6", 0);
        break;
    }
    if (npcId != 0x1D && npcId != 0x9E) {
        sceVu0CopyVector(ep.pos, dmy->pos);
        sceVu0CopyVector(ep.dirc, dmy->rot);
    }

    return g_entCtrl->entryObject(&ep);
}

ccEntryObj* ccSetMerchant(int flag)
{
    ccEntryObj* e;
    e = 0;
    if (game->area == 0 && flag == 0) {

        switch (game->town) {
        case 0:
            setMerchant(0);
            setMerchant(1);
            setMerchant(2);
            setMerchant(3);
            setMerchant(4);
            break;
        case 1:
            setMerchant(5);
            setMerchant(6);
            setMerchant(7);
            setMerchant(8);
            setMerchant(9);
            e = setMerchant(10);
            break;
        case 2:
            setMerchant(11);
            setMerchant(12);
            setMerchant(13);
            setMerchant(14);
            setMerchant(15);
            e = setMerchant(16);
            break;
        case 3:
            setMerchant(17);
            setMerchant(18);
            setMerchant(19);
            setMerchant(20);
            setMerchant(21);
            e = setMerchant(22);
            break;
        case 4:
            setMerchant(23);
            setMerchant(24);
            setMerchant(25);
            setMerchant(26);
            setMerchant(27);
            e = setMerchant(28);
            break;
        }
    }
    else {
        switch (flag) {
        case 0x1D:
            e = setMerchant(0x1D);
            break;
        case 0x9E:
            e = setMerchant(0x9E);
            break;
        }
    }
    return e;
}

ccChar* ccEntryRtownMerchant(ccEntry* ent)
{

    ccMerchan* rtmc;

    rtmc = new ccMerchan(ent);
    return rtmc;
}

ccMerchan::ccMerchan(ccEntry* ent)
{
    ccEntryParam* lep;
    int npcNum;





    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);



    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);

    sceVu0CopyVector(defaultDirc, lep->dirc);



    npcNum = lep->id;



    SetBaseParam(ccGetNpcParam(npcNum));


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 35.0f;
    bodyHit.height = 120.0f;
    bodyHit.type = 2;



    ccsc = ent->ccsc;
    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));






    switch (npcNum) {
    case 0x1D:
        anmTbl = sysopeAnmTbl;
        break;
    case 0x9E:
        anmTbl = quizmanAnmTbl;
        break;
    default:
        if (game->town <= 3) {
            anmTbl = merchanAnmPtr[game->town];
        }
        else {
            switch (npcNum) {
            case 23:
            case 24:
                anmTbl = merchanAnmPtr[1];
                break;
            case 25:
            case 26:
                anmTbl = merchanAnmPtr[2];
                break;
            case 27:
            case 28:
                anmTbl = merchanAnmPtr[3];
                break;
            }
        }
        break;
    }

    switch (npcNum) {
    case 10:
    case 16:
    case 22:
    case 28:
    case 0x1D:
    case 0x9E:
        bodyHit.HitEnable();


        affectFunc = breederInfluence;
        break;
    default:
        bodyHit.HitDisable();
        break;
    }
    anm = new ccAnm;



    ChangeAnm(anmTbl[0]);


    anmOld = 0;

    actNum = 0;
    actProcess = 0;
    bodyHitFlag = 0;
    bodyHitCnt = 0;
    transrate = 1.0f;

    npcID = npcNum;
}

unsigned char ccMerchan::main()
{
    int camFlag;
    float l;
    ccTransPosW2P(posP, pos);

    l = sqrt(posP[0] * posP[0] + posP[1] * posP[1] + posP[2] * posP[2]);

    camFlag = ccCheckCameraDeg(pos, 0x3000);





    if (npcID == 0x1D || npcID == 0x9E) {
        if (sysopeAct()) {
            return 1;
        }
    }
    else {
        breederAct();
    }








    sceVu0CopyVector(bodyHit.pos, pos);
    if (bodyHit.CollisionDetection()) {



        bodyHitFlag = 1;
        if (PC_IsFixedTick()) {
            bodyHitCnt++;
        }
    }
    else {
        bodyHitFlag = 0;
        bodyHitCnt = 0;
    }


    if (l < 4600.0f && camFlag) {
        anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);


        setTransparency = transparency = transrate;
        Draw();
    }









    return 0;
}

void ccMerchan::breederAct()
{

    switch (actNum) {
    case 0:
        if (actProcess == 0) {

            if (anmOld) {
                ChangeAnm(anmTbl[0]);
            }
            anmOld = 0;
            actProcess++;
        }
        break;
    case 1:
        if (actProcess == 0) {

            if (anmOld != 2) {
                ChangeAnm(anmTbl[2]);
            }
            anmOld = 2;
            actProcess++;
        }

        ccSetDirc(&dirc[2], plDirc, 0x40);
        if (anm->frameNow >= 0x78) {
            actProcess = 0;
            actNum = 0;
        }
        break;
    case 2:
        if (actProcess == 0) {

            if (anmOld) {
                ChangeAnm(anmTbl[0]);
            }
            anmOld = 0;
            actProcess++;
        }
        ccSetDirc(&dirc[2], defaultDirc[2], 0x80);
        break;
    }
}

int ccMerchan::sysopeAct()
{
    sceVu0FVECTOR offs;
    int attr;
    switch (actNum) {





    default:
    case 2:
        if (actProcess == 0) {

            transrate = 1.0f;




            ChangeAnm(anmTbl[0]);
            actProcess++;
        }
        break;




    case -3:
        if (actProcess == 0) {



            ChangeAnm(anmTbl[2]);
            actProcess++;
        }

        ccSetDirc(&dirc[2], plDirc, 0x40);
        if (anm->frameNow >= 0x78) {
            actProcess = 0;
            actNum = 0;
        }
        break;

    case 5:
    case 4:
        switch (actProcess) {

        case 0:
            transrate = 1.0f;



            deleteCmnd(1);


            effTransfer(this);

            actProcess++;
            actCnt = 0;
            break;
        case 1:
            transrate -= 0.02f * PC_DtScale();
            if (transrate < 0.0f) {
                transrate = 0.0f;
            }

            if (PC_IsFixedTick() && actCnt++ > 140) {
                if (actNum == 5) {
                    return 1;
                }
                actProcess++;
            }
            break;
        }
        break;


































    case 6:
        if (actProcess == 0) {
            transrate = 0.0f;
        }

        break;

    case 7:
        transrate = 1.0f;



        actNum = 2;
        break;

    case 3:
        switch (actProcess) {

        case 0:
            ChangeAnm(anmTbl[0]);
            actProcess++;
            transrate = 0.0f;
            break;
        case 1:
            effTransfer(this);
            actProcess++;
            break;
        case 2:
            transrate += 0.02f * PC_DtScale();
            if (transrate > 1.0f) {
                transrate = 1.0f;
                actProcess++;
                actCnt = 0;







                actNum = 2;
            }
            break;
        }
        break;






    case -5:
        switch (actProcess) {
        case 0:
            transrate = 1.0f;
            ChangeAnm(anmTbl[2]);

            anm->frameSpd = 0x180;

            ccSeOn(0xD9);


            attr = 4;
            ZERO_VECTOR(offs);


            effSkillExecForceRing(this, attr, 1);
            effSkillExecForceRing2(this, attr, 1);


            effSkillTornadeRings(this, attr, 3);

            actProcess++;
            actCnt = 0;
            break;

        case 1:
            if (PC_IsFixedTick() && actCnt++ > 30) {
                ccMenu->interNoiz = 2;



                actProcess++;
                actCnt = 0;
            }
            break;
        case 2:
            break;
        }
        break;
    }
















    return 0;
}

static void breederInfluence(ccChar* p)
{
    ccMerchan* mp;

    mp = (ccMerchan*)p;
    switch (mp->affectType) {
    case 15:
        mp->actNum = 1;
        mp->actProcess = 0;
        break;
    case 14:
        mp->actNum = 1;
        mp->actProcess = 0;
        break;
    case 0:
        mp->actNum = 2;
        mp->actProcess = 0;
        break;
    }
}

// FAKEMATCH
static void DroppedDebugDisp()
{
    font->SetType(0);
}
