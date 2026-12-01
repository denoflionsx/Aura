#include "libvu0.h"
#include "math.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/player.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "source/town06.h"
#include <iterator>

STATIC_MODEL_INFO RT_MODELTABLE06[3] = {
    { 1, "MDL_sr6flo1", 0, 0, 100000.0f },
    { 2, "MDL_sr6obj1", 0, 0, 100000.0f },
    { 3, "MDL_sr6obj2", 0, 0, 100000.0f },
};
LIGHT_INFO town06Light[1] = {
    { 0, "LGT_sr6lig1" },
};

ROOTTOWN06::ROOTTOWN06()
{
    int i;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    unsigned int fogcolor;
    townCode = 5;

    if (saveData->crisis) {
        ccs = ccStream::GetCCSAdrs("town06");
    }
    else {
        ccs = ccStream::GetCCSAdrs("town06");
    }

    fogcolor = 0xF0C080;
    cc3d->SetFog(1500.0f, 10000.0f, 0.0f, 75.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);

    for (i = 0; i < std::ssize(RT_MODELTABLE06); i++) {
        modelArray.push_back(new STATICMODEL(ccs, &RT_MODELTABLE06[i]));
    }

    cbg[0] = 0;
    cbg[1] = 0;
    cbg[2] = 0;
    worldman->mapLayer = 0;

    bg = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr6met1"));
    bg->SetFogSw(0);
    bg2[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr6bac1"));
    bg2[0]->SetFogSw(0);
    bg2[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr6cro1"));
    bg2[1]->SetFogSw(0);
    bg2[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr6cro2"));
    bg2[2]->SetFogSw(0);
    bg2[3] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr6cro3"));
    bg2[3]->SetFogSw(0);

    map[0] = 0;
    map[1] = 0;
    map[2] = 0;
    map[3] = 0;

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr6town1a", 0), 0);
    GetSubst(lgtAnm, town06Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(town06Light); i++) {
        switch (town06Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, town06Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList.push_back(dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, town06Light[i].lightName);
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
}

ROOTTOWN06::~ROOTTOWN06()
{
    delete bg2[0];
    delete bg2[1];
    delete bg2[2];
    delete bg2[3];
}

void ROOTTOWN06::DrawBG()
{
    static float v[2] = { 0.0f, 0.0f };
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    static float v2 = 0.0f;
    int i;

    float dt = PC_DtScale();
    v[0] += 0.01f * dt;
    v[1] += 0.02f * dt;
    v2 += 0.001f * dt;

    if (v[0] > 1.0f) {
        v[0] = PC_WrapUV(v[0]);
    }
    if (v[1] > 1.0f) {
        v[1] = PC_WrapUV(v[1]);
    }
    if (v2 > 1.0f) {
        v2 = PC_WrapUV(v2);
    }

    pos[0] = cx;
    pos[1] = cy;
    pos[2] = 0.0f;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    for (i = 0; i < 4; i++) {
        if (i == 0) {
            ccLayer::active = worldman->bgLayer[i];
        }
        else {
            worldman->SetActiveLayer(6);
        }
        bg2[i]->SetMatrix_PosRotZYX(pos, rot);
        bg2[i]->Draw();
    }
    ccLayer::active = worldman->bgLayer[1];
    bg->SetMatrix_PosRotZYX(pos, rot);
    bg->Draw();
}

void ROOTTOWN06::DrawObj()
{
    int i;

    objTexGrp->LockBlt();
    for (i = 0; i < std::ssize(RT_MODELTABLE06); i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }
    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN06::DrawObj2()
{
    int i;

    objTexGrp2->LockBlt();
    for (i = 0; i < std::ssize(RT_MODELTABLE06); i++) {
        if (modelArray[i]->type == 3) {
            modelArray[i]->Draw();
        }
    }
    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN06::DrawFloor()
{
    int i;

    floorTexGrp->LockBlt();
    for (i = 0; i < std::ssize(RT_MODELTABLE06); i++) {
        if (modelArray[i]->type == 1) {
            modelArray[i]->Draw();
        }
    }
    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN06::DrawMap()
{
}

void ROOTTOWN06::Draw()
{
    int i;

    DrawBG();
    worldman->SetActiveLayer(1);

    DrawObj2();
    DrawObj();
    DrawFloor();

    DrawMap();

    for (i = 0; i < std::ssize(RT_MODELTABLE06); i++) {
        if (modelArray[i]->type == 0) {
            modelArray[i]->Draw();
        }
    }

    worldman->SetActiveLayer(0);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/town06_registry.inc" // (the asset tools' text and tables)
#endif
