// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 940 after 18
#pragma name_counter 1527 after 446
#pragma name_counter 1595 after 510
#pragma name_counter 1652 after 535
#pragma name_counter 1705 after 582
#include "source/areab0.h"

#include "eetypes.h"
#include "portability.h"
#include "source/calc.h"
#include "source/fractal.h"
#include "source/mother.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "source/vector.h"

STATIC_MODEL_INFO EA_MODELTABLEB0[9] = {
    { 1, "MDL_se1_5fl0", 0, 0, 100000.0f }, { 1, "MDL_se1_5fl1", 0, 0, 100000.0f }, { 1, "MDL_se1_5fl2", 0, 0, 100000.0f },
    { 1, "MDL_se1_5fl3", 0, 0, 100000.0f }, { 1, "MDL_se1_5fl4", 0, 0, 100000.0f }, { 0, "MDL_se1_5ob0", 0, 0, 100000.0f },
    { 2, "MDL_se1_5ob1", 0, 0, 100000.0f }, { 2, "MDL_se1_5ob2", 0, 0, 100000.0f }, { 2, "MDL_se1_5ob3", 0, 0, 100000.0f },
};

static LIGHT_INFO eventareaB0Light[20] = {
    { 0, "LGT_se1_5lig1" },  { 1, "LGT_se1_5omn01" }, { 1, "LGT_se1_5omn02" }, { 1, "LGT_se1_5omn03" }, { 1, "LGT_se1_5omn04" },
    { 1, "LGT_se1_5omn05" }, { 1, "LGT_se1_5omn06" }, { 1, "LGT_se1_5omn07" }, { 1, "LGT_se1_5omn08" }, { 1, "LGT_se1_5omn09" },
    { 1, "LGT_se1_5omn10" }, { 1, "LGT_se1_5omn11" }, { 1, "LGT_se1_5omn12" }, { 1, "LGT_se1_5omn13" }, { 1, "LGT_se1_5omn14" },
    { 1, "LGT_se1_5omn15" }, { 1, "LGT_se1_5omn16" }, { 1, "LGT_se1_5omn17" }, { 1, "LGT_se1_5omn18" }, { 1, "LGT_se1_5omn19" },
};

// The field number selects the effect. Slot zero is unused.
static char* bossFireFlyEff[9] = {
    0, "EFF_se1_5fir1", "EFF_se2_3fir1", "EFF_se2_4fir1", "EFF_se3_2fir1", "EFF_se3_4fir1", "EFF_se4_3fir1", "EFF_se4_5fir1", "EFF_se4_7fir1",
};

EVENTAREAB0::EVENTAREAB0()
{
    int i;
    int r, g, b;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;

    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };

    sw[0] = sw[2] = 0;
    sw[1] = 1;

    layerSw = 0;

    // The same model and light tables serve all eight boss fields.
    // Bytes 6 and 8 select the scene in both the MDL and LGT chunk names.

    switch (game->field) {
    case 1:
        ccs = ccStream::GetCCSAdrs("se1_5");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '1';
            EA_MODELTABLEB0[i].modelname[8] = '5';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '1';
            eventareaB0Light[i].lightName[8] = '5';
        }
        break;
    case 2:
        ccs = ccStream::GetCCSAdrs("se2_3");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '2';
            EA_MODELTABLEB0[i].modelname[8] = '3';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '2';
            eventareaB0Light[i].lightName[8] = '3';
        }
        break;
    case 3:
        ccs = ccStream::GetCCSAdrs("se2_4");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '2';
            EA_MODELTABLEB0[i].modelname[8] = '4';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '2';
            eventareaB0Light[i].lightName[8] = '4';
        }
        break;
    case 4:
        ccs = ccStream::GetCCSAdrs("se3_2");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '3';
            EA_MODELTABLEB0[i].modelname[8] = '2';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '3';
            eventareaB0Light[i].lightName[8] = '2';
        }
        break;
    case 5:
        ccs = ccStream::GetCCSAdrs("se3_4");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '3';
            EA_MODELTABLEB0[i].modelname[8] = '4';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '3';
            eventareaB0Light[i].lightName[8] = '4';
        }
        break;
    case 6:
        ccs = ccStream::GetCCSAdrs("se4_3");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '4';
            EA_MODELTABLEB0[i].modelname[8] = '3';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '4';
            eventareaB0Light[i].lightName[8] = '3';
        }
        break;
    case 7:
        ccs = ccStream::GetCCSAdrs("se4_5");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '4';
            EA_MODELTABLEB0[i].modelname[8] = '5';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '4';
            eventareaB0Light[i].lightName[8] = '5';
        }
        break;
    case 8:
        ccs = ccStream::GetCCSAdrs("se4_7");
        for (i = 0; i < sizeof(EA_MODELTABLEB0) / sizeof(STATIC_MODEL_INFO); i++) {
            EA_MODELTABLEB0[i].modelname[6] = '4';
            EA_MODELTABLEB0[i].modelname[8] = '7';
        }
        for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
            eventareaB0Light[i].lightName[6] = '4';
            eventareaB0Light[i].lightName[8] = '7';
        }
        ccs2 = ccStream::GetCCSAdrs("se4_8");
        lastStage = new ccAnm;
        lastStage->SetAnm((ccAnmChunk*)ccs2->GetChunkAdrsF("ANM_se4_8bac1a", 0), 0);
        break;
    }

    unsigned int fogcolor;

    r = 0x1E;
    g = 0x1E;
    b = 0x1E;

    fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);

    // The base destructor visits every model and animation slot.
    // Its constructor already cleared the sixth background slot.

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
    anmNum = 0;

    for (i = 0; i < modelNum; i++) {
        modelArray[i] = new STATICMODEL(ccs, &EA_MODELTABLEB0[i]);
    }

    // The lighting animation supplies the ambient color and the stage lights.
    // The world manager keeps the directional light so it can change its intensity.

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    // DrawBG submits the sky and both cloud clumps to separate layers.

    switch (game->field) {
    case 1:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se1_5bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se1_5bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se1_5clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se1_5clo2", 0));
        break;
    case 2:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se2_3bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_3bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_3clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_3clo2", 0));
        break;
    case 3:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se2_4bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_4bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_4clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se2_4clo2", 0));
        break;
    case 4:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se3_2bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_2bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_2clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_2clo2", 0));
        break;
    case 5:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se3_4bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_4bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_4clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se3_4clo2", 0));
        break;
    case 6:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se4_3bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_3bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_3clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_3clo2", 0));
        break;
    case 7:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se4_5bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_5bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_5clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_5clo2", 0));
        break;
    case 8:
        lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se4_7bac1a", 0), 0);
        bg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_7bac1", 0));
        bg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_7clo1", 0));
        bg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_se4_7clo2", 0));
        break;
    }
    bg[0]->SetFogSw(0);
    bg[1]->SetFogSw(0);
    bg[2]->SetFogSw(0);

    // Sample the first animation frame before reading ambient color and light direction.
    GetSubst(lgtAnm, eventareaB0Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(eventareaB0Light) / sizeof(LIGHT_INFO); i++) {
        switch (eventareaB0Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventareaB0Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventareaB0Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList[lightNum] = omni;
            lightNum++;
            break;
        }
    }

    // The object and floor passes build separate texture packets. Each pass
    // locks its group while drawing models, then queues the uploads together.

    bgTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_bg", 0);
    objTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj", 0);
    floorTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_floor", 0);

    ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_center01", 0);
    dmy->pos[3] = dmy->rot[2];
    worldman->SetStartPos(dmy->pos);
    {
        char* dmyname[18] = {
            "DMY_marker01", "DMY_marker02", "DMY_marker03", "DMY_marker04", "DMY_marker05", "DMY_marker06", "DMY_marker07", "DMY_marker08", "DMY_marker09",
            "DMY_marker10", "DMY_marker11", "DMY_marker12", "DMY_marker13", "DMY_marker14", "DMY_marker15", "DMY_marker16", "DMY_marker17", "DMY_marker18",
        };

        for (i = 0; i < 54; i++) {
            dmy = (ccDummyPosRotChunk*)GetChunk(ccs, dmyname[i % 18]);
            fly[i] = new FIREFLY2;
            fly[i]->Init(ccs, bossFireFlyEff[game->GetField()]);
            fly[i]->SetBasePosition(dmy->pos);
        }
    }
    stageSW = 0;
}

EVENTAREAB0::~EVENTAREAB0()
{
    int i;
    for (i = 0; i < 54; i++) {
        delete fly[i];
    }
    if (game->field == 8) {
        delete lastStage;
    }
}

void EVENTAREAB0::DrawBG()
{
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    static float v = 0.0f;
    ccMaterial* mat = 0;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    switch (game->field) {
    case 1:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se1_5clo1", 0);
        break;
    case 2:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se2_3clo1", 0);
        break;
    case 3:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se2_4clo1", 0);
        break;
    case 4:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se3_2clo1", 0);
        break;
    case 5:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se3_4clo1", 0);
        break;
    case 6:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se4_3clo1", 0);
        break;
    case 7:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se4_5clo1", 0);
        break;
    case 8:
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se4_7clo1", 0);
        break;
    }

    if (mat) {
        mat->v = Ftoi12(v) - mat->chunk->cropV;
        v += 0.0015f * PC_DtScale();
        if (v > 1.0f) {
            v -= 1.0f;
        }
    }

    ccLayer::active = worldman->bgLayer[0];
    bg[0]->SetMatrix_PosRotZYX(pos, rot);

    bg[0]->Draw();
    ccLayer::active = worldman->bgLayer[1];
    bg[1]->SetMatrix_PosRotZYX(pos, rot);

    bg[1]->Draw();
    ccLayer::active = worldman->bgLayer[2];
    bg[2]->SetMatrix_PosRotZYX(pos, rot);

    bg[2]->Draw();
    return;
}

void EVENTAREAB0::DrawObj()
{
    int i;

    // Locking the object textures defers their individual transfers until this pass ends.
    objTexGrp->LockBlt();

    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
    return;
}

void EVENTAREAB0::DrawObj2()
{
}

void EVENTAREAB0::DrawFloor()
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

// Model 5 alternates between render layers 6 and 1.
void EVENTAREAB0::SwitchLayer()
{
    if (!layerSw) {
        layerSw = 1;
    }
    else {
        layerSw = 0;
    }
}

// The second stage uses only its own animation and bypasses the field model passes.

void EVENTAREAB0::Draw()
{
    int i;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (!stageSW) {
        DrawBG();
        worldman->SetActiveLayer(1);

        DrawObj();
        worldman->SetActiveLayer(4);
        DrawFloor();

        if (!layerSw) {
            worldman->SetActiveLayer(6);
        }
        else {
            worldman->SetActiveLayer(1);
        }
        modelArray[5]->Draw();

        worldman->SetActiveLayer(3);
        for (i = 0; i < 54; i++) {
            fly[i]->Draw();
            fly[i]->Move();
        }

        for (i = 0; i < 3 && PC_IsFixedTick(); i++) { // the bobbing steps on ticks
            modelArray[6 + i]->GetPos(pos);
            if (!sw[i]) {
                pos[2] += fieldrand(5);
                if (pos[2] > 50.0f) {
                    sw[i] = 1;
                }
            }
            else {
                pos[2] -= fieldrand(5);
                if (pos[2] < -50.0f) {
                    sw[i] = 0;
                }
            }
            modelArray[6 + i]->SetPos(pos);
        }
    }
    else {
        sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
        lastStage->AnimateForward();
        lastStage->SetMatrix_PosRotZYX(pos, rot);
        lastStage->Draw();
    }
}
void EVENTAREAB0::NextStage()
{
    int i;
    if (game->field == 8 && !stageSW) {
        for (i = 0; i < 50; i++) {
            delete modelArray[i];
            modelArray[i] = 0;
        }
        for (i = 0; i < 25; i++) {
            delete anmArray[i];
            anmArray[i] = 0;
        }
        for (i = lightNum - 1; i > 0; i--) {
            RemoveLight(lightList[i]);
        }
        stageSW = 1;
        lastStage->HitEnable();
        lastStage->SetHitMatrix();
    }
}
