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
#include <iterator>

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

    ccs = ccStream::GetCCSAdrs("se1_1");
    r = 30;
    g = 30;
    b = 30;

    unsigned int fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(150.0f, 4000.0f, 0.0f, 80.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);
    for (i = 0; i < 5; i++) {
        bg[i] = 0;
    }

    modelNum = 7;
    anmNum = 1;

    for (i = 0; i < modelNum; i++) {
        modelArray.push_back(new STATICMODEL(ccs, &EA_MODELTABLE01[i]));
    }
    for (i = 0; i < anmNum; i++) {
        anmArray.push_back(new STATICOBJECT(ccs, &EA_OBJTABLE01[i]));
    }

    bg[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_se1_1bg1"));
    bg[0]->SetFogSw(0);

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se1_1bac1a", 0), 0);
    GetSubst(lgtAnm, eventarea01Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(eventarea01Light); i++) {
        switch (eventarea01Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventarea01Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList.push_back(dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventarea01Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList.push_back(omni);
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

    const char* effPosName[7] = {
        "DMY_effpoint01", "DMY_effpoint02", "DMY_effpoint03", "DMY_effpoint04", "DMY_effpoint05", "DMY_effpoint06", "DMY_effpoint07",
    };

    for (i = 0; i < std::ssize(eff); i++) {
        eff[i] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_se1_1ef1", 0), 1);
        eff[i]->prim = eff[i]->GetPrim() & ~(ulong)0x20;
        effCnt[i] = fieldrand(eff[i]->patNum);
        effLife[i] = fieldrand(100) + 30;
        effLife2[i] = fieldrand(15) + 1;
    }

    for (i = 0; i < std::ssize(effPosName); i++) {
        ccDummyPosChunk* dmyPos = (ccDummyPosChunk*)GetChunk(ccs, effPosName[i]);
        sceVu0CopyVector(effPos[i], dmyPos->pos);
    }
}

EVENTAREA01::~EVENTAREA01()
{
    int i;
    for (i = 0; i < std::ssize(eff); i++) {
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

    for (i = 0; i < std::ssize(effLife); i++) {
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

#ifdef PC_PORT
#include "pc_text.h"
#include "source/area01_registry.inc" // (the asset tools' text and tables)
#endif
