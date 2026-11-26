// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 940 after 12
#pragma name_counter 1099 after 156
#pragma name_counter 1241 after 281
#include "eetypes.h"
#include "source/eventarea.h"
#include "source/snow.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "source/area05.h"

static STATIC_MODEL_INFO EA_MODELTABLE05[9] = {
    { 0, "MDL_se2_6_2f01", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2f02", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2f03", 0, 0, 100000.0f },
    { 0, "MDL_se2_6_2f04", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2f05", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2ob1", 0, 0, 100000.0f },
    { 0, "MDL_se2_6_2ob2", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2ob3", 0, 0, 100000.0f }, { 0, "MDL_se2_6_2ob5", 0, 0, 100000.0f },
};

STATIC_OBJ_INFO EA_OBJTABLE05[1] = {
    { 0, 0, "ANM_se2_6_2sp1", 0, 0, 100000.0f },
};

static char* EA_BGNAME05[6] = {
    "CMP_se2_6bg1", "CMP_se2_6bg2", "CMP_se2_6bg05", "CMP_se2_6cl1", "CMP_se2_6cl2", "CMP_se2_6cl3",
};

MOVETEX EA_moveTex05[1] = {
    { 0.0f, 0.0f, 0.0f, 0.01f, "MAT_se1_7clo1" },
};

static LIGHT_INFO eventarea05Light[1] = {
    { 0, "LGT_se2_6lig1" },
};

EVENTAREA05::EVENTAREA05()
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



    ccs = ccStream::GetCCSAdrs("se2_6");
    effccs = ccStream::GetCCSAdrs("town_z");

    lensflare = new LENSFLARE(effccs);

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
    r = 0xBD;
    g = 0xB9;
    b = 0xC8;
#pragma stale_hascall(0, 0, 0, 1)



    unsigned int fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(9000.0f, 14000.0f, 0.0f, 70.0f, fogcolor);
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

    modelNum = 9;
    anmNum = 1;

    for (i = 0; i < modelNum; i++) {
        modelArray[i] = new STATICMODEL(ccs, &EA_MODELTABLE05[i]);
    }
    for (i = 0; i < anmNum; i++) {
        anmArray[i] = new STATICOBJECT(ccs, &EA_OBJTABLE05[i]);
    }



    for (i = 0; i < sizeof(EA_BGNAME05) / sizeof(char*); i++) {
        bg[i] = new ccClump((ccClumpChunk*)GetChunk(ccs, EA_BGNAME05[i]));
        bg[i]->SetFogSw(0);
    }




    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se2_6a", 0), 0);
    GetSubst(lgtAnm, eventarea05Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(eventarea05Light) / sizeof(LIGHT_INFO); i++) {
        switch (eventarea05Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventarea05Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventarea05Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList[lightNum] = omni;
            lightNum++;
            break;
        }
    }










    dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_dummy3", 0);
    dmy->pos[1] = 9000.0f;
    dmy->pos[2] = 800.0f;

    dmy->pos[3] = dmy->rot[2];
    worldman->SetStartPos(dmy->pos);

    for (i = 0; i < 25; i++) {
        cloud[i] = new CLOUD;
    }
}

EVENTAREA05::~EVENTAREA05()
{
    int i;

    for (i = 0; i < 25; i++) {
        delete cloud[i];
    }

    delete lensflare;
}

void EVENTAREA05::DrawBG()
{
    int i;

    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };



    for (i = 0; i < sizeof(EA_moveTex05) / sizeof(MOVETEX); i++) {
        MoveTexture(&EA_moveTex05[i], ccs);
    }

    for (i = 0; i < 5; i++) {
        ccLayer::active = worldman->bgLayer[i];
        bg[i]->SetMatrix_PosRotZYX(pos, rot);

        bg[i]->Draw();
    }
}

void EVENTAREA05::DrawObj()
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

void EVENTAREA05::DrawObj2()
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

void EVENTAREA05::DrawFloor()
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

void EVENTAREA05::Draw()
{
    int i;

    if (!cloudFlag) {
        cloudFlag = 1;
        for (i = 0; i < 25; i++) {
            cloud[i]->Init(effccs, 0);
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
    lensflare->Draw(ccs, "DMY_dummy5", 0);


    for (i = 0; i < 25; i++) {
        cloud[i]->Move();
        cloud[i]->Draw();
    }
}
