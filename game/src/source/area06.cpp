// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 940 after 12
#pragma name_counter 1122 after 179
#include "eetypes.h"
#include "source/eventarea.h"
#include "source/mother.h"
#include "source/snow.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "source/area06.h"

static STATIC_MODEL_INFO EA_MODELTABLE06[3] = {
    { 0, "MDL_se3_5fl1", 0, 0, 100000.0f },
    { 0, "MDL_se3_5ob1", 0, 0, 100000.0f },
    { 0, "MDL_se3_5ob2", 0, 0, 100000.0f },
};

STATIC_OBJ_INFO EA_OBJTABLE06[21] = {
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy00", 100000.0f },  { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy01", 100000.0f },
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy02", 100000.0f },  { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy03", 100000.0f },
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy04", 100000.0f },  { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy05", 100000.0f },
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy06", 100000.0f },  { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy07", 100000.0f },
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy08", 100000.0f },  { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy09", 100000.0f },
    { 0, 0, "ANM_se3_5fe1a", 2, "DMY_fe_dummy10", 100000.0f },  { 0, 0, "ANM_se3_5pl1a", 2, "DMY_pl1_dummy00", 100000.0f },
    { 0, 0, "ANM_se3_5pl1a", 2, "DMY_pl1_dummy01", 100000.0f }, { 0, 0, "ANM_se3_5pl1a", 2, "DMY_pl1_dummy02", 100000.0f },
    { 0, 0, "ANM_se3_5pl1a", 2, "DMY_pl1_dummy03", 100000.0f }, { 0, 0, "ANM_se3_5pl1a", 2, "DMY_pl1_dummy04", 100000.0f },
    { 0, 0, "ANM_se3_5pl2a", 2, "DMY_pl2_dummy00", 100000.0f }, { 0, 0, "ANM_se3_5pl2a", 2, "DMY_pl2_dummy01", 100000.0f },
    { 0, 0, "ANM_se3_5pl2a", 2, "DMY_pl2_dummy02", 100000.0f }, { 0, 0, "ANM_se3_5pl2a", 2, "DMY_pl2_dummy03", 100000.0f },
    { 0, 0, "ANM_se3_5pl2a", 2, "DMY_pl2_dummy04", 100000.0f },
};

static char* EA_BGNAME06[5] = {
    "CMP_se3_5bac1", "CMP_se3_5clo1_1", "CMP_se3_5clo1_2", "CMP_se3_5clo2", "CMP_se3_5su1",
};

MOVETEX EA_moveTex06[1] = {
    { 0.0f, 0.0f, -0.03f, 0.0025f, "MAT_se3_5clo2" },
};

static LIGHT_INFO eventarea06Light[1] = {
    { 0, "LGT_se3_5lig1" },
};

EVENTAREA06::EVENTAREA06()
{
    int i;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;

    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccDummyPosRotChunk* dmy;
    int r;
    int g;
    int b;
    anmFlag = 0;
    cloudFlag = 0;




    ccs = ccStream::GetCCSAdrs("se3_5_1");
    effccs = ccStream::GetCCSAdrs("town_z");

    for (i = 0; i < 25; i++) {
        cloud[i] = 0;
    }

    for (i = 0; i < 50; i++) {
        modelArray[i] = 0;
    }
    for (i = 0; i < 25; i++) {
        anmArray[i] = 0;
    }
    for (i = 0; i < 5; i++) {
        bg[i] = 0;
    }

    lgtAnm = 0;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    dirc = 0;
    lightNum = 0;
    r = 0x6D;
    g = 0x7A;
    b = 0xA7;




    unsigned int fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(15000.0f, 35000.0f, 0.0f, 80.0f, fogcolor);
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

    modelNum = 3;
    anmNum = 21;

    for (i = 0; i < modelNum; i++) {
        modelArray[i] = new STATICMODEL(ccs, &EA_MODELTABLE06[i]);
    }
    for (i = 0; i < anmNum; i++) {
        anmArray[i] = new STATICOBJECT(ccs, &EA_OBJTABLE06[i]);
    }



    for (i = 0; i < sizeof(EA_BGNAME06) / sizeof(char*); i++) {
        bg[i] = new ccClump((ccClumpChunk*)GetChunk(ccs, EA_BGNAME06[i]));
        bg[i]->SetFogSw(0);
    }



    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se3_5_1a", 0), 0);
    GetSubst(lgtAnm, eventarea06Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(eventarea06Light) / sizeof(LIGHT_INFO); i++) {
        switch (eventarea06Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventarea06Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventarea06Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList[lightNum] = omni;
            lightNum++;
            break;
        }
    }



    if (game->areaPrev == 2) {
        dmy = (ccDummyPosRotChunk*)GetChunk(ccs, "DMY_marker02");
    }
    else {
        dmy = (ccDummyPosRotChunk*)GetChunk(ccs, "DMY_marker01");
    }
    dmy->pos[3] = dmy->rot[2];





    worldman->SetStartPos(dmy->pos);

    for (i = 0; i < 25; i++) {
        cloud[i] = new CLOUD;
    }
}

EVENTAREA06::~EVENTAREA06()
{
    int i;

    for (i = 0; i < 25; i++) {
        delete cloud[i];
    }
}

void EVENTAREA06::DrawBG()
{
    int i;

    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };



    for (i = 0; i < sizeof(EA_moveTex06) / sizeof(MOVETEX); i++) {
        MoveTexture(&EA_moveTex06[i], ccs);
    }

    for (i = 0; i < 5; i++) {
        ccLayer::active = worldman->bgLayer[i];
        bg[i]->SetMatrix_PosRotZYX(pos, rot);

        bg[i]->Draw();
    }
}

void EVENTAREA06::DrawObj()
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

void EVENTAREA06::DrawObj2()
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

void EVENTAREA06::DrawFloor()
{

    int i;

    floorTexGrp->LockBlt();
    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 1) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < anmNum; i++) {
        if (anmArray[i]->type == 1) {
            anmArray[i]->Draw();
        }
    }

    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
}

void EVENTAREA06::Draw()
{
    int i;

    if (!cloudFlag) {
        cloudFlag = 1;
        for (i = 0; i < 25; i++) {
            cloud[i]->Init(effccs, 3);
        }
    }

    DrawBG();
    worldman->SetActiveLayer(1);





    worldman->SetActiveLayer(4);
    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 0) {
            modelArray[i]->Draw();
        }
    }
    worldman->SetActiveLayer(1);
    for (i = 0; i < anmNum; i++) {
        if (anmArray[i]->type == 0) {
            anmArray[i]->Draw();
        }
    }


    worldman->SetActiveLayer(3);
    for (i = 0; i < 25; i++) {
        cloud[i]->Move();
        cloud[i]->Draw();
    }
}
