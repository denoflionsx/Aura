#ifdef PC_PORT
#include "pc_hud.h"
#endif
// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 937 after 99
#pragma name_counter 1030 after 182
#pragma name_counter 1303 after 435
#pragma name_counter 900099 after 464
#pragma name_counter 1334 after 471
#pragma name_counter 1332 after 472
#pragma name_counter 900106 after 474
#pragma name_counter 1378 after 499
#pragma name_counter 1560 after 679
#pragma name_counter 1841 after 912
#include "source/town01.h"

#include "portability.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/dungeon.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/sobj.h"
#include "source/vector.h"
#include "source/water.h"
#include "source/world_man.h"

#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/sysview.h"

#include "libvu0.h"
#include "math.h"
#ifdef PC_PORT
void PC_HudBegin(int part); // port/game/hud_scale.cpp
void PC_HudEnd();
#endif

STATIC_MODEL_INFO RT_MODELTABLE00[32] = {
    { 1, "MDL_floor_01", 1, "DMY_floor_01pos", 100000.0f },  { 1, "MDL_floor_02", 1, "DMY_floor_02pos", 100000.0f },
    { 1, "MDL_floor_03", 1, "DMY_floor_03pos", 100000.0f },  { 1, "MDL_floor_04", 1, "DMY_floor_04pos", 100000.0f },
    { 1, "MDL_floor_05", 1, "DMY_floor_05pos", 100000.0f },  { 1, "MDL_floor_06", 1, "DMY_floor_06pos", 100000.0f },
    { 1, "MDL_floor_07", 1, "DMY_floor_07pos", 100000.0f },  { 2, "MDL_obj_01", 1, "DMY_floor_01pos", 100000.0f },
    { 2, "MDL_obj_02", 1, "DMY_floor_02pos", 100000.0f },    { 2, "MDL_obj_03", 1, "DMY_floor_03pos", 100000.0f },
    { 2, "MDL_obj_04", 1, "DMY_floor_04pos", 100000.0f },    { 2, "MDL_obj_05", 1, "DMY_floor_05pos", 100000.0f },
    { 2, "MDL_obj_06", 1, "DMY_floor_06pos", 100000.0f },    { 2, "MDL_obj_07", 1, "DMY_floor_07pos", 100000.0f },
    { 2, "MDL_obj_29", 1, "DMY_floor_29pos", 100000.0f },    { 2, "MDL_obj_30", 1, "DMY_floor_30pos", 100000.0f },
    { 2, "MDL_obj_31", 1, "DMY_floor_31pos", 100000.0f },    { 2, "MDL_obj_32", 1, "DMY_floor_32pos", 100000.0f },
    { 3, "MDL_obj2_01", 1, "DMY_floor_01pos", 100000.0f },   { 3, "MDL_obj2_02", 1, "DMY_floor_02pos", 100000.0f },
    { 3, "MDL_obj2_03", 1, "DMY_floor_03pos", 100000.0f },   { 3, "MDL_obj2_04", 1, "DMY_floor_04pos", 100000.0f },
    { 3, "MDL_obj2_05", 1, "DMY_floor_05pos", 100000.0f },   { 3, "MDL_obj2_06", 1, "DMY_floor_06pos", 100000.0f },
    { 3, "MDL_obj2_07", 1, "DMY_floor_07pos", 100000.0f },   { 3, "MDL_obj2_29", 1, "DMY_floor_29pos", 100000.0f },
    { 3, "MDL_obj2_30", 1, "DMY_floor_30pos", 100000.0f },   { 3, "MDL_obj2_31", 1, "DMY_floor_31pos", 100000.0f },
    { 3, "MDL_obj2_32", 1, "DMY_floor_32pos", 100000.0f },   { 2, "MDL_obj_05lod", 1, "DMY_floor_05pos", 100000.0f },
    { 2, "MDL_obj_02lod", 1, "DMY_floor_02pos", 100000.0f }, { 0, "MDL_sr1tow01", 1, "DMY_floor_05pos", 100000.0f },
};

STATIC_OBJ_INFO RT_OBJTABLE00[11] = {
    { 3, "CMP_sr1sim1_00", "ANM_sr1sim1_a", 0, 0, 5500.0f },    { 3, "CMP_sr1sim2_00", "ANM_sr1sim2_a", 0, 0, 5500.0f },
    { 3, "CMP_sr1sim3_00", "ANM_sr1sim3_a", 0, 0, 5500.0f },    { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_01pos", 5500.0f },
    { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_02pos", 5500.0f }, { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_03pos", 5500.0f },
    { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_04pos", 5500.0f }, { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_05pos", 5500.0f },
    { 3, 0, "ANM_sr1fla1_a", 2, "DMY_sr1fla1_06pos", 5500.0f }, { 0, 0, "ANM_sr1shi1_a", 2, "DMY_sr1shi01", 7500.0f },
    { 0, 0, "ANM_sr1shi1_a", 2, "DMY_sr1shi02", 7500.0f },
};

char* watername[4] = { "OBJ_wat00", "OBJ_wat2_00", "OBJ_wat3_00", "OBJ_wat4_00" };

char* wateranmname[4] = { "ANM_sr1wat1_a", "ANM_sr1wat2_a", "ANM_sr1wat3_a", "ANM_sr1wat4_a" };

LIGHT_INFO town00Light[6] = {
    { 0, "LGT_sr1lig1" }, { 1, "LGT_sr1omn01" }, { 1, "LGT_sr1omn02" }, { 1, "LGT_sr1omn03" }, { 1, "LGT_sr1omn04" }, { 1, "LGT_sr1omn05" },
};

// Town map window origin on screen
static const float mapX = 340.0f;
static const float mapY = 36.0f;

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

inline void SetMapFrame(ccLayer* l)
{
#pragma stale_hascall(1, 0, 0, 1, 0, 1, 0, 1)
    l->view->SetFrame(340.0f, 36.0f, 160.0f, 160.0f, 80.0f, 80.0f, 1.0f, 1.0f);
}

// Describes the null texture the water surfaces draw through
static inline void SetWaterTexDesc(ccTexChunkDesc& d)
{
    d.flag = 0x50;
    d.psm = 0;
    d.tw = 7;
    d.th = 7;
    d.aref = 0x70;
    d.mipmap = 0;
}

ROOTTOWN01::ROOTTOWN01()
{
    int i, r, g, b;
    ccObj* obj;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;

    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    unsigned int fogcolor;
    ccTexChunk* texc;
    townCode = 0;


    worldman->mapLayer = new ccLayer(50, 0);
    SetMapFrame(worldman->mapLayer);




    mapw = 140;
    maph = 256;
    stepw = 1.55f;
    steph = 1.6f;




    if (saveData->crisis) {
        ccs = ccStream::GetCCSAdrs("town01d");
    }
    else {
        ccs = ccStream::GetCCSAdrs("town01");
    }
    wat1 = ccStream::GetCCSAdrs("wat1");
    r = 0x70;
    g = 0x48;
    b = 0x14;




    fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(1000.0f, 7500.0f, 0.0f, 85.0f, fogcolor);




    for (i = 0; i < 50; i++) {
        modelArray[i] = 0;
    }
    for (i = 0; i < 15; i++) {
        anmArray[i] = 0;
    }

    for (i = 0; i < sizeof(RT_MODELTABLE00) / sizeof(STATIC_MODEL_INFO); i++) {
        modelArray[i] = new STATICMODEL(ccs, &RT_MODELTABLE00[i]);
    }
    for (i = 0; i < sizeof(RT_OBJTABLE00) / sizeof(STATIC_OBJ_INFO); i++) {
        anmArray[i] = new STATICOBJECT(ccs, &RT_OBJTABLE00[i]);
    }




    bg = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_sr1bac1", 0));
    bg->SetFogSw(0);

    cbg[0] = 0;
    cbg[1] = 0;
    cbg[2] = 0;

    if (saveData->crisis) {
        cbg[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_sr1dat1_1", 0));
        cbg[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_sr1dat1_2", 0));
        cbg[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_sr1dat1_3", 0));
        cbg[0]->SetFogSw(0);
        cbg[1]->SetFogSw(0);
        cbg[2]->SetFogSw(0);
    }








    waterAnm[0] = new ccAnm;
    waterAnm[0]->SetAnm((ccAnmChunk*)GetChunk(wat1, wateranmname[0]), 0);
    waterAnm[0]->SetFogSw(0);
    obj = (ccObj*)waterAnm[0]->GetSubstAdrsF("OBJ_wat00", 0);
    obj->Duplicate(0x2008);

    waterAnm[1] = new ccAnm;
    waterAnm[1]->SetAnm((ccAnmChunk*)GetChunk(wat1, wateranmname[0]), 0);
    waterAnm[1]->SetFogSw(0);
    obj = (ccObj*)waterAnm[1]->GetSubstAdrsF("OBJ_wat00", 0);
    obj->Duplicate(0x2000);

    waterAnm[2] = new ccAnm;
    waterAnm[2]->SetAnm((ccAnmChunk*)GetChunk(wat1, wateranmname[0]), 0);
    waterAnm[2]->SetFogSw(0);
    obj = (ccObj*)waterAnm[2]->GetSubstAdrsF("OBJ_wat00", 0);
    obj->Duplicate(0x2000);

    waterAnm[0]->SetMatrix_PosRotZYX(pos, rot);
    waterAnm[0]->AnimateForward();
    waterAnm[1]->SetMatrix_PosRotZYX(pos, rot);
    waterAnm[1]->AnimateForward();
    waterAnm[2]->SetMatrix_PosRotZYX(pos, rot);
    waterAnm[2]->AnimateForward();



    SetWaterTexDesc(desc);
    desc.pos[0].x = 0x380;
    desc.pos[0].y = 0;
    texChunk = texc = new ccTexChunk(&nullTexIndex, &nullClutIndex, &desc);
    obj = (ccObj*)GetSubst(waterAnm[0], watername[0]);
    ChangeTexOf(obj, texChunk, 0);
    waterObj[0] = obj;





    if (saveData->crisis) {
        map[0] = new ccMask(0x80, 0x20);
        map[0]->layer = worldman->mapLayer;
        map[0]->SetTex("town01d", "TEX_sr1map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town01d", "TEX_sr1map1", 1);
    }
    else {
        map[0] = new ccMask(0x80, 0x20);
        map[0]->layer = worldman->mapLayer;
        map[0]->SetTex("town01", "TEX_sr1map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town01", "TEX_sr1map1", 1);
    }

    map[2] = new ccMask(6, 6);
    map[2]->layer = worldman->mapLayer;
    map[2]->SetTex("xallow0", "TEX_xallow0", 1);




    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr1town1a", 0), 0);
    GetSubst(lgtAnm, town00Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(town00Light) / sizeof(LIGHT_INFO); i++) {
        switch (town00Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, town00Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, town00Light[i].lightName);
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
}

ROOTTOWN01::~ROOTTOWN01()
{
    int i;



    for (i = 0; i < 3; i++) {
        delete waterAnm[i];
    }
    delete texChunk;
}

void ROOTTOWN01::DrawBG()
{
    static float v[2] = { 0.0f, 0.0f };
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccMaterial* mat;

    float dt = PC_DtScale();
    v[0] += 0.01f * dt;
    v[1] += 0.002f * dt;
    if (v[0] > 1.0f) {
        v[0] = PC_WrapUV(v[0]);
    }
    if (v[1] > 1.0f) {
        v[1] = PC_WrapUV(v[1]);
    }

    bgTexGrp->LockBlt();

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    bg->SetMatrix_PosRotZYX(pos, rot);

    bg->Draw();

    bgTexGrp->UnlockBlt();
    bgTexGrp->MakePacketLoadData(ccLayer::active);

    if (saveData->crisis) {
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr1dat1_2", 0);
        mat->u = Ftoi12(v[1]) - mat->chunk->cropU;
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr1dat1_3", 0);
        mat->u = Ftoi12(v[1]) - mat->chunk->cropU;
        mat->v = Ftoi12(v[1]) - mat->chunk->cropV;

        ccLayer::active = worldman->bgLayer[2];
        cbg[0]->SetMatrix_PosRotZYX(pos, rot);
        cbg[0]->Draw();
        ccLayer::active = worldman->bgLayer[3];
        cbg[1]->SetMatrix_PosRotZYX(pos, rot);
        cbg[1]->Draw();
        ccLayer::active = worldman->bgLayer[4];
        cbg[2]->SetMatrix_PosRotZYX(pos, rot);
        cbg[2]->Draw();
    }
}

ICONPOS RT01ICONPOS[6] = {
    { 66, 31, 231, 120, -1, -1, -1, -1, 128 }, { 53, 73, 231, 96, -1, -1, -1, -1, 128 },  { 27, 91, 231, 48, -1, -1, -1, -1, 128 },
    { 107, 91, 231, 24, -1, -1, -1, -1, 128 }, { 26, 164, 231, 72, -1, -1, -1, -1, 128 }, { 107, 163, 231, 0, -1, -1, -1, -1, 128 },
};

void ROOTTOWN01::DrawObj(float* camPos)
{

    int i;

    objTexGrp->LockBlt();

    for (i = 0; i < sizeof(RT_MODELTABLE00) / sizeof(STATIC_MODEL_INFO); i++) {
        if (modelArray[i]->type == 2) {
            if (clip[0]) {
                if (i != 7 && i != 9 && i != 10 && i != 12 && i != 14 && i != 15) {
                    if (i == 11 && camPos[1] > 2000.0f) {
                        modelArray[29]->Draw();
                    }
                    else if (i == 8 && camPos[1] > 2200.0f) {
                        modelArray[30]->Draw();
                    }
                    else if (i != 29 && i != 30) {
                        modelArray[i]->Draw();
                    }
                }
            }
            else if (clip[1]) {
                if (i != 7 && i != 9 && i != 10 && i != 16 && i != 17) {
                    if (!clip[2]) {
                        if (i == 11 && camPos[1] > 2000.0f) {
                            modelArray[29]->Draw();
                        }
                        else if (i == 8 && camPos[1] > 2200.0f) {
                            modelArray[30]->Draw();
                        }
                        else if (i != 29 && i != 30) {
                            modelArray[i]->Draw();
                        }
                    }
                    else if (i != 12) {
                        if (i == 11 && camPos[1] > 2000.0f) {
                            modelArray[29]->Draw();
                        }
                        else if (i == 8 && camPos[1] > 2200.0f) {
                            modelArray[30]->Draw();
                        }
                        else if (i != 29 && i != 30) {
                            modelArray[i]->Draw();
                        }
                    }
                }
            }
            else if (camPos[1] <= 1600.0f || i != 23) {
                if (i == 11 && camPos[1] > 1600.0f) {
                    modelArray[29]->Draw();
                }
                else if (i == 8 && camPos[1] > 2400.0f) {
                    modelArray[30]->Draw();
                }
                else if (i != 29 && i != 30) {
                    modelArray[i]->Draw();
                }
            }
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

inline void DrawVisibleObj2(STATICMODEL* model, int i, float* camPos)
{
    if (camPos[1] > 2600.0f && (i == 12 || (unsigned int)(i - 25) <= 1)) {
        return;
    }

    if (camPos[0] < -3000.0f && camPos[1] < -3200.0f && (i == 21 || i == 25 || i == 28)) {
        return;
    }

    model->Draw();
}

void ROOTTOWN01::DrawObj2(float* camPos)
{
    int i;


    objTexGrp2->LockBlt();

    for (i = 0; i < sizeof(RT_MODELTABLE00) / sizeof(STATIC_MODEL_INFO); i++) {
        if (modelArray[i]->type == 3) {
            if (clip[0]) {
                if (i != 18 && i != 20 && i != 21 && i != 23 && i != 25 && i != 26) {
                    modelArray[i]->Draw();
                }
            }
            else if (clip[1]) {
                if (i != 18 && i != 20 && i != 21 && i != 27 && i != 28) {
                    modelArray[i]->Draw();
                }
            }
            else {
                DrawVisibleObj2(modelArray[i], i, camPos);
            }
        }
    }
    for (i = 0; i < sizeof(RT_OBJTABLE00) / sizeof(STATIC_OBJ_INFO); i++) {
        if (anmArray[i]->type == 3) {
            if (!(camPos[0] < -3000.0f && camPos[1] < -3200.0f)) {
                anmArray[i]->Draw();
            }
        }
    }

    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN01::DrawFloor(float* camPos)
{
    const int floorType = 1;
    int i;

    floorTexGrp->LockBlt();
    for (i = 0; i < sizeof(RT_MODELTABLE00) / sizeof(STATIC_MODEL_INFO); i++) {
        if (modelArray[i]->type == floorType) {
            if (clip[0]) {
                if (i != 0 && i != 2 && i != 3 && i != 5) {
                    modelArray[i]->Draw();
                }
            }
            else if (clip[1]) {
                if (i != 0 && i != 2 && i != 3) {
                    modelArray[i]->Draw();
                }
            }
            else {
                if (camPos[1] <= 1600.0f || i != 5) {
                    modelArray[i]->Draw();
                }
            }
        }
    }

    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
}

#ifdef PC_PORT
void PC_UiMapBegin(int kind); // port/game/ui_map.cpp: UI mods' game.map
void PC_UiMapKite(float x, float y, float sx, float sy);
void PC_UiMapIcon(int kind, float x, float y, int index, const char* name, const float* pos, int faded);
void PC_UiMapRoom(float x, float y);
#endif
void ROOTTOWN01::DrawMap()
{
    sceVu0FVECTOR direc, pos;
    int i, addy, cy;
    float x, y;
    int alpha, coveralpha;
    addy = 0;
    cy = (maph - 160) / 2;

    static float r = 0.0f;

    if (worldman->townMapMode == 1) {
        return;
    }
#ifdef PC_PORT
    PC_UiMapBegin(1);
#endif

    ccRotate(r, 0.31415927f * PC_DtScale());
    alpha = (int)(64.0f * cosf(r)) + 80;
    if (alpha > 128) {
        alpha = 128;
    }

    if (cy < 0) {
        cy = 0;
    }

    map[0]->transp = worldman->GetMapAlpha();
    map[1]->transp = worldman->GetMapAlpha();
    map[2]->transp = worldman->GetMapAlpha();

    sceVu0CopyVector(direc, plw.pw->dirc);
    sceVu0CopyVector(pos, plw.pw->pos);

    x = pos[0] / 100.0f;
    x *= stepw;

    y = -1.0f * pos[1];
    y /= 100.0f;
    y *= steph;




    if (cy) {
        addy = (int)y;
        if (addy > cy) {
            addy = cy;
            y -= cy;
        }
        else if (addy < -cy) {
            addy = -cy;
            y += cy;
        }
        else {
            y = 0.0f;
        }
    }




    map[0]->SetDrawSize(140.0f, 160.0f);
    map[0]->SetTexelSize(140, 160);
    map[0]->SetTexPos(0, cy + addy, 1);
    map[0]->SetPos(0.0f, 0.0f);
    map[0]->SetCenter(0.0f, 0.0f);
    map[0]->SetAlpha(128);
    map[0]->MakePacket(0, 1);



    map[2]->SetTexPos(0, 0, 1);
    map[2]->SetTexelSize(16, 16);
    map[2]->SetDrawSize(16.0f, 16.0f);
    map[2]->SetPos(68.0f + x, 4.0f + (80.0f + y));
    map[2]->rot = direc[2];
#ifdef PC_PORT
    PC_UiMapKite(map[2]->dx, map[2]->dy, stepw / 100.0f, -steph / 100.0f); // (x, y above: pos / 100 * step)
#endif
    map[2]->SetCenter(-8.0f, -10.0f);
    map[2]->SetAlpha(alpha);

#ifdef PC_PORT
    if (!imoq_hud_hidden(PC_HUD_MAP_ARROW)) // (a UI mod draws its own: docs/ui-mods.md)
#endif
        map[2]->MakePacketS(0, 1);





    map[1]->SetCenter(0.0f, 0.0f);
    for (i = 0; i < sizeof(RT01ICONPOS) / sizeof(ICONPOS); i++) {
        if (cy + addy < RT01ICONPOS[i].y) {



            map[1]->SetTexPos(0xA4, 0, 1);
            map[1]->SetTexelSize(54, 59);
            map[1]->SetDrawSize(54.0f, 59.0f);
            if (RT01ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(mapX + RT01ICONPOS[i].x, mapY + RT01ICONPOS[i].y - cy - addy - 59.0f);
                RT01ICONPOS[i].tmpx = (int)(mapX + RT01ICONPOS[i].x);
                RT01ICONPOS[i].tmpy = (int)(mapY + RT01ICONPOS[i].y - cy - addy - 59.0f);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT01ICONPOS[i].x, RT01ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
            }
            else {
                map[1]->SetPos(6.0f + (mapX + RT01ICONPOS[i].x) - 54.0f, mapY + RT01ICONPOS[i].y - cy - addy - 59.0f);
                RT01ICONPOS[i].tmpx = (int)(6.0f + (mapX + RT01ICONPOS[i].x) - 54.0f);
                RT01ICONPOS[i].tmpy = (int)(mapY + RT01ICONPOS[i].y - cy - addy - 59.0f);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT01ICONPOS[i].x, RT01ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
                map[1]->ctrl |= 0x20;
            }
            map[1]->SetAlpha(RT01ICONPOS[i].alpha);
            map[1]->MakePacket(0, 1);
            map[1]->ctrl &= ~0x20;




            map[1]->SetTexPos(RT01ICONPOS[i].u, RT01ICONPOS[i].v, 1);
            map[1]->SetDrawSize(25.0f, 24.0f);
            map[1]->SetTexelSize(25, 24);
            if (RT01ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(15.0f + (mapX + RT01ICONPOS[i].x), 14.0f + (mapY + RT01ICONPOS[i].y - cy - addy - 59.0f));
                RT01ICONPOS[i].tmpx2 = (int)(15.0f + (mapX + RT01ICONPOS[i].x));
                RT01ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT01ICONPOS[i].y - cy - addy - 59.0f));
            }
            else {
                map[1]->SetPos(6.0f + (15.0f + (mapX + RT01ICONPOS[i].x) - 54.0f), 14.0f + (mapY + RT01ICONPOS[i].y - cy - addy - 59.0f));
                RT01ICONPOS[i].tmpx2 = (int)(6.0f + (15.0f + (mapX + RT01ICONPOS[i].x) - 54.0f));
                RT01ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT01ICONPOS[i].y - cy - addy - 59.0f));
            }
            map[1]->SetAlpha(RT01ICONPOS[i].alpha);
            map[1]->MakePacket(0, 1);
            if (PC_IsFixedTick() && RT01ICONPOS[i].alpha != 128) {
                RT01ICONPOS[i].alpha += 4;
                if (RT01ICONPOS[i].alpha > 128) {
                    RT01ICONPOS[i].alpha = 128;
                }
            }
        }
        else {


            if (RT01ICONPOS[i].alpha != 0 && RT01ICONPOS[i].tmpx != -1) {



                map[1]->SetTexPos(0xA4, 0, 1);
                map[1]->SetTexelSize(54, 59);
                map[1]->SetDrawSize(54.0f, 59.0f);
                map[1]->SetDrawPos(RT01ICONPOS[i].tmpx, RT01ICONPOS[i].tmpy);
                map[1]->SetCenter(0.0f, 0.0f);
                map[1]->SetAlpha(RT01ICONPOS[i].alpha);
                if (RT01ICONPOS[i].x > mapw / 2) {
                    map[1]->ctrl &= ~0x20;
                }
                else {
                    map[1]->ctrl |= 0x20;
                }
                map[1]->MakePacket(0, 1);
                map[1]->ctrl &= ~0x20;




                map[1]->SetTexPos(RT01ICONPOS[i].u, RT01ICONPOS[i].v, 1);
                map[1]->SetDrawSize(25.0f, 24.0f);
                map[1]->SetTexelSize(25, 24);
                map[1]->SetDrawPos(RT01ICONPOS[i].tmpx2, RT01ICONPOS[i].tmpy2);
                map[1]->SetCenter(0.0f, 0.0f);
                map[1]->SetAlpha(RT01ICONPOS[i].alpha);
                map[1]->MakePacket(0, 1);
                if (PC_IsFixedTick()) {
                    RT01ICONPOS[i].alpha -= 4;
                    if (RT01ICONPOS[i].alpha < 0) {
                        RT01ICONPOS[i].alpha = 0;
                    }
                }
            }
            else {
                RT01ICONPOS[i].alpha = 0;
            }
        }
    }




    coveralpha = 128;
    map[0]->SetTexPos(0x8C, 0, 1);
    map[0]->SetDrawSize(24.0f, 140.0f);
    map[0]->SetTexelSize(24, 140);
    map[0]->SetPos(71.0f, 12.0f);
    map[0]->SetRotate(-1.5707964f);
    map[0]->SetCenter(-12.0f, -70.0f);

    if (cy + addy <= 9) {
        coveralpha = ((cy + addy) << 7) / 10;
    }
    map[0]->SetAlpha(coveralpha);
    map[0]->MakePacketS(0, 1);



    map[0]->SetTexPos(0x8C, 0, 1);
    map[0]->SetDrawSize(24.0f, 140.0f);
    map[0]->SetTexelSize(24, 140);
    map[0]->SetPos(71.0f, 148.0f);
    map[0]->SetRotate(1.5707964f);
    map[0]->SetCenter(-12.0f, -70.0f);
    coveralpha = 128;
    if (addy > 38) {
        coveralpha = ((cy - addy) << 7) / 10;
    }
    map[0]->SetAlpha(coveralpha);
    map[0]->MakePacketS(0, 1);

    map[2]->SendPacketS();
    map[0]->SendPacketS();
    map[1]->SendPacketS();
}

// Offsets are 0 to 1
inline void SetUVOf(ccAnm* a, float u, float v, int n)
{
    unsigned short iu = Ftoi12(u);
    unsigned short iv = Ftoi12(v);

    a->SetUV(iu, iv, 0, n);
}

// NearestWater: one water object in this town
inline void ObjPos(ccObj* o, float* pos)
{
    sceVu0CopyVector(pos, o->matrix[3]);
}

inline int NearestWater(ccObj** obj, float* pos, float* cpos)
{
    int k;
    int n;
    float d;
    float dist;

    n = 0;
    d = 600000.0f;
    for (k = 0; k < 1; k++) {
        ObjPos(obj[k], pos);
        dist = ccGetDist(pos, cpos);
        if (dist < d) {
            n = k;
            d = dist;
        }
    }

    return n;
}

void ROOTTOWN01::Draw()
{
    static float u = 0.0f;
    int i;
    sceVu0FVECTOR camPos;
    clip[0] = 0;
    clip[1] = 0;
    clip[2] = 0;

    cameraGetPos(camPos, camID);

    if (camPos[1] > 1600.0f) {
        clip[2] = 1;
    }
    if (camPos[0] > -600.0f && camPos[0] < 600.0f && camPos[1] > 4900.0f && camPos[1] < 6900.0f) {
        clip[0] = 1;
    }
    if (camPos[0] > -1200.0f && camPos[0] < 1200.0f && camPos[1] > -6300.0f && camPos[1] < -4600.0f) {
        clip[1] = 2;
    }

    sceVu0FVECTOR cpos;
    sceVu0FVECTOR pos;
    cpos[0] = cx;
    cpos[1] = cy;
    cpos[2] = 0.0f;
    ObjPos(waterObj[NearestWater(waterObj, pos, cpos)], pos);

    worldman->SetActiveLayer(1);

    const int ungroupedType = 0;

    for (i = 0; i < sizeof(RT_OBJTABLE00) / sizeof(STATIC_OBJ_INFO); i++) {
        if (anmArray[i]->type == ungroupedType) {
            anmArray[i]->Draw();
        }
    }
    DrawBG();
    worldman->SetActiveLayer(1);
    DrawObj2(camPos);
    worldman->SetActiveLayer(1);
    DrawObj(camPos);

    const int keepU = 1;
    const int keepV = 2;

    SetUVOf(waterAnm[1], u, 0.0f, keepV);
    SetUVOf(waterAnm[2], 0.0f, u, keepU);
    u += 0.005f * PC_DtScale();
    if (u > 1.0f) {
        u -= 1.0f;
    }
    worldman->SetActiveLayer(1);

    waterUVModifi2(waterObj[0], camPos, 9000.0f);
    waterAnm[2]->AnimateForward();
    waterAnm[2]->Draw();
    waterAnm[1]->AnimateForward();
    waterAnm[1]->Draw();
    waterAnm[0]->AnimateForward();
    waterAnm[0]->Draw();

    worldman->objLayer->MakePacketDrawBuffTrans(texChunk);

    DrawFloor(camPos);
#ifdef PC_PORT
    PC_HudBegin(1); // the HUD scale option: icons drawn over the map in the font layer follow it
#endif
    DrawMap();
#ifdef PC_PORT
    PC_HudEnd();
#endif
    for (i = 0; i < sizeof(RT_MODELTABLE00) / sizeof(STATIC_MODEL_INFO); i++) {
        if (modelArray[i]->type == ungroupedType) {
            modelArray[i]->Draw();
        }
    }
}
