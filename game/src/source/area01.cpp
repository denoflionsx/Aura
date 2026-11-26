// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 795 after 12
#pragma name_counter 975 after 153
#include "eetypes.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "source/area01.h"

STATIC_MODEL_INFO EA_MODELTABLE01[7] = {
    { 1, "MDL_se1_1fl1", 1, "DMY_se1_1fl1pos", 100000.0f }, { 2, "MDL_se1_1o_1", 1, "DMY_se1_1o_1pos", 100000.0f },
    { 2, "MDL_se1_1o_2", 1, "DMY_se1_1o_2pos", 100000.0f }, { 2, "MDL_se1_1o_3", 1, "DMY_se1_1o_3pos", 100000.0f },
    { 2, "MDL_se1_1o_4", 1, "DMY_se1_1o_4pos", 100000.0f }, { 2, "MDL_se1_1o_5", 1, "DMY_se1_1o_5pos", 100000.0f },
    { 3, "MDL_se11obj2", 1, "DMY_se11obj2pos", 5500.0f },
};

STATIC_OBJ_INFO EA_OBJTABLE01[1] = {
    { 2, 0, "ANM_se1_1obj1a", 1, "DMY_se1_1fl1pos", 100000.0f },
};

LIGHT_INFO eventarea01Light[11] = {
    { 0, "LGT_se1_1lig1" },  { 1, "LGT_se1_1omn01" }, { 1, "LGT_se1_1omn02" }, { 1, "LGT_se1_1omn03" }, { 1, "LGT_se1_1omn04" }, { 1, "LGT_se1_1omn05" },
    { 1, "LGT_se1_1omn06" }, { 1, "LGT_se1_1omn07" }, { 1, "LGT_se1_1omn08" }, { 1, "LGT_se1_1omn09" }, { 1, "LGT_se1_1omn10" },
};

EVENTAREA01::EVENTAREA01()
{
    int i;
    int r;
    int g;
    int b;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };




    ccs = ccStream::GetCCSAdrs("se1_1");
    r = 30;
    g = 30;
    b = 30;




    unsigned int fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(150.0f, 4000.0f, 0.0f, 80.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);




    for (i = 0; i < 50; i++) {
        modelArray[i] = 0;
    }
    for (i = 0; i < 25; i++) {
        anmArray[i] = 0;
    }
    for (i = 0; i < 5; i++) {
        bg[i] = 0;
    }

    modelNum = 7;
    anmNum = 1;

    for (i = 0; i < modelNum; i++) {
        modelArray[i] = new STATICMODEL(ccs, &EA_MODELTABLE01[i]);
    }
    for (i = 0; i < anmNum; i++) {
        anmArray[i] = new STATICOBJECT(ccs, &EA_OBJTABLE01[i]);
    }




    bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se1_1bg1", 0));
    bg[0]->SetFogSw(0);




    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se1_1bac1a", 0), 0);
    GetSubst(lgtAnm, eventarea01Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(eventarea01Light) / sizeof(LIGHT_INFO); i++) {
        switch (eventarea01Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventarea01Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventarea01Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList[lightNum] = omni;
            lightNum++;
            break;
        }
    }




    bgTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_bg", 0);
    objTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj", 0);
    objTexGrp2 = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj2", 0);
    floorTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_floor", 0);

    ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_marker_ev01", 0);

    dmy->pos[3] = dmy->rot[2];
    worldman->SetStartPos(dmy->pos);




    char* effPosName[7] = {
        "DMY_effpoint01", "DMY_effpoint02", "DMY_effpoint03", "DMY_effpoint04", "DMY_effpoint05", "DMY_effpoint06", "DMY_effpoint07",
    };







    for (i = 0; i < 7; i++) {
        eff[i] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_se1_1ef1", 0), 1);
        eff[i]->prim = (unsigned int)eff[i]->prim & ~0x20;
        effCnt[i] = fieldrand(eff[i]->patNum);
        effLife[i] = fieldrand(100) + 30;
        effLife2[i] = fieldrand(15) + 1;
    }


    for (i = 0; i < 7; i++) {
        ccDummyPosChunk* dmyPos = (ccDummyPosChunk*)GetChunk(ccs, effPosName[i]);
        sceVu0CopyVector(effPos[i], dmyPos->pos);
    }
}

EVENTAREA01::~EVENTAREA01()
{
    int i;
    for (i = 0; i < 7; i++) {
        delete eff[i];
    }
}

void EVENTAREA01::DrawBG()
{
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };



    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    ccLayer::active = worldman->bgLayer[0];
    bg[0]->SetMatrix_PosRotZYX(pos, rot);

    bg[0]->Draw();
}

void EVENTAREA01::DrawObj()
{

    int i;

    objTexGrp->LockBlt();

    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < anmNum; i++) {
        if (anmArray[i]->type == 2) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

void EVENTAREA01::DrawObj2()
{

    int i;

    objTexGrp2->LockBlt();

    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 3) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < anmNum; i++) {
        if (anmArray[i]->type == 3) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void EVENTAREA01::DrawFloor()
{
    int i;

    // Type 1 models draw from the floor texture group on the active layer.
    floorTexGrp->LockBlt();
    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 1) {
            modelArray[i]->Draw();
        }
    }

    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
    return;
}

void EVENTAREA01::Draw()
{
    int i;

    DrawBG();
    worldman->SetActiveLayer(1);
    DrawObj2();
    DrawObj();
    DrawFloor();


    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 0) {
            modelArray[i]->Draw();
        }
    }


    worldman->SetActiveLayer(3);
    // Stepped on ticks, drawn every frame; pcPat keeps a glitch's random pattern between ticks.
    static int pcPat[7];
    const int tick = PC_IsFixedTick();

    for (i = 0; i < 7; i++) {
        if (effLife[i] == 0) {
            if (tick) {
                pcPat[i] = fieldrand(eff[i]->patNum);
            }

            eff[i]->Draw(effPos[i], pcPat[i]);
            if (tick) {
                effLife2[i]--;
                if (effLife2[i] == 0) {
                    effLife[i] = fieldrand(100) + 30;
                    effLife2[i] = fieldrand(15) + 1;
                }
            }
        }
        else {
            effLife[i] -= tick;

            eff[i]->Draw(effPos[i], effCnt[i]);
            if (tick) {
                pcPat[i] = effCnt[i];
                effCnt[i]++;
                if (effCnt[i] == eff[i]->patNum) {
                    effCnt[i] = 0;
                }
            }
        }
    }
}
