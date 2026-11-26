// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 883 after 101
#pragma name_counter 945 after 142
#pragma name_counter 1006 after 186
#include "source/gmgate.h"

#include "source/calc.h"
#include "source/entctrl.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/sndlib.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"

#include "libvu0.h"
#include "math.h"

// Unused; retail's link dropped them
static char chaosgateAnimTbl1[1][30];
static char chaosgateAnimTbl2[3][30];
static ccChgate* chgate;

static void ccDestChaosGate(ccEntryObj* obj);
static void chaosGateInfluence(ccChar* p);

void ccSetChaosGate()
{
    ccEntryParam ep;
    sceVu0FVECTOR ldirc;
    ccDummyPosChunk* dmy;


    dmy = (ccDummyPosChunk*)GetChunk(worldman->roottown->ccs, "DMY_gate");





    ldirc[0] = 0.0f;
    ldirc[1] = 0.0f;
    ldirc[2] = DEG2RAD(-0x8000);


    sceVu0CopyVector(ep.pos, dmy->pos);
    sceVu0CopyVector(ep.dirc, ldirc);


    ep.id = 0x10;
    ep.type = 1;
    ep.area = 0;
    ep.areaNum = game->town;
    ep.floor = game->floor;
    ep.block = game->block;
    ep.entRoot = -1;


    g_entCtrl->entryObject(&ep);
}

ccChar* ccEntryGimGate(ccEntry* ent)
{
    ccChgate* rtgt;

    rtgt = new ccChgate(ent);
    chgate = rtgt;
    return rtgt;
}

static void ccDestChaosGate(ccEntryObj* obj)
{
    ccChgate* gw;

    gw = (ccChgate*)obj;


    delete gw->anm1;
    delete gw->clump1;
}

ccChgate::ccChgate(ccEntry* ent)
{
    ccEntryParam* lep;




    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);



    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);



    gimId = lep->id;



    SetBaseParam(ccGetGimmickParam(0x10));


    affectFunc = chaosGateInfluence;


    gateSw = 0;
    seCnt = 0;
    anm1end = 0;



    ccsc = ent->ccsc;


    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_xmgtwav0", 0));


    anm = new ccAnm;

    anm->SetLightEnv(LIGHT_ENV_GLOBAL);
    anm->ApplyClump(clump, ccsc);
    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmgtcir1", 0), 0);
    anm->SetFogSw(0);


    clump1 = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_xmgtcir0", 0));


    anm1 = new ccAnm;

    anm1->SetLightEnv(LIGHT_ENV_GLOBAL);
    anm1->ApplyClump(clump1, ccsc);
    anm1->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmgtcir2", 0), 0);
    anm1->SetFogSw(0);

    sceVu0CopyVector(gatePos, pos);
    sceVu0CopyVector(gateDirc, dirc);



    destFunc = ccDestChaosGate;
}

unsigned char ccChgate::main()
{
    float l;
    gateAnm();
    ccTransPosW2P(posP, pos);

    l = sqrt(posP[0] * posP[0] + posP[1] * posP[1] + posP[2] * posP[2]);

    if (l < 4500.0f) {
        anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);

        worldman->SetActiveLayer(5);
        Draw();


        if (gateSw) {
            anm1end = anm1->AnimateForward() != 0;
            anm1->SetMatrix_PosRotZYX(pos, dirc);
            anm1->Draw();
        }

        worldman->SetActiveLayer(0);
    }

    return 0;
}

void ccChgate::gateAnm()
{
    switch (gateSw) {
    case 0:
        break;
    case 1:
        anm1->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmgtcir2", 0), 0);
        gateSw++;

        seCnt = 0;
        break;
    case 2:
        if (anm1end) {
            anm1end = 0;
            gateSw++;
        }

        if (PC_IsFixedTick() && seCnt++ == 30) {
            ccSeOn3D(0x47, pos);
        }
        break;
    case 3:
        anm1->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmgtcir3", 0), 0);
        gateSw++;
        break;
    case 4:
        break;
    case 5:
        anm1->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmgtcir4", 0), 0);
        gateSw++;
        ccSeOn3D(0x48, pos);
        break;
    case 6:
        if (anm1end) {
            anm1end = 0;
            gateSw = 0;
        }
        break;
    }
}

static void chaosGateInfluence(ccChar* p)
{
    ccChgate* gt;

    gt = (ccChgate*)p;
    switch (gt->affectType) {
    case 0xB:
        if (gt->gateSw == 0) {
            gt->gateSw = 1;
        }
        else {
            gt->gateSw = 3;
        }
        break;
    case 0:
        gt->gateSw = 5;
        break;
    }
}

void ccGetChgatePosDirc(float* p, float* d)
{

    sceVu0CopyVector(p, chgate->pos);
    sceVu0CopyVector(d, chgate->dirc);
}

// FAKEMATCH
static int DroppedDebugDisp()
{
    int n;

    n = ccSys->count;
    font->SetColor(7);
    font->SetType(0);
    return n;
}
