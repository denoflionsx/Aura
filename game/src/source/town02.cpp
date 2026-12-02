#ifdef PC_PORT
#include "pc_hud.h"
#endif
#include "source/town02.h"

#include "portability.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/dungeon.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/snow.h"
#include "source/sobj.h"
#include "source/pgrace.h"
#include "source/water.h"
#include "source/world_man.h"
#include "source/vector.h"

#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/fade.h"

#include "libvu0.h"
#include "math.h"
#include <iterator>
#ifdef PC_PORT
void PC_HudBegin(int part); // port/game/hud_scale.cpp
void PC_HudEnd();
#endif

// Town map window origin on screen
static const float mapX = 340.0f;
static const float mapY = 36.0f;

// A world coordinate in map steps
static inline int MapStep(float v, float step)
{
    int t = v / 100.0f;
    return t * step;
}

// Player marker x, in screen pixels
static inline void IconX(int& px, float x)
{
    px = (int)(68.0f + (mapX + x));
}

inline void SetMapFrame(ccLayer* l)
{
    l->view->SetFrame(340.0f, 36.0f, 160.0f, 160.0f, 80.0f, 80.0f, 1.0f, 1.0f);
}

// The enlarged map covers the whole screen.
inline void SetFullMapFrame(ccLayer* l)
{
    l->view->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
}

STATIC_MODEL_INFO RT_MODELTABLE02[20] = {
    { 1, "MDL_floor_01", 2, "DMY_floor_01pos", 100000.0f }, { 1, "MDL_floor_02", 2, "DMY_floor_02pos", 100000.0f },
    { 1, "MDL_floor_03", 2, "DMY_floor_03pos", 100000.0f }, { 1, "MDL_floor_04", 2, "DMY_floor_04pos", 100000.0f },
    { 1, "MDL_floor_05", 2, "DMY_floor_05pos", 100000.0f }, { 2, "MDL_obj_01", 2, "DMY_floor_01pos", 100000.0f },
    { 2, "MDL_obj_02", 2, "DMY_floor_02pos", 100000.0f },   { 2, "MDL_obj_03", 2, "DMY_floor_03pos", 100000.0f },
    { 2, "MDL_obj_04", 2, "DMY_floor_04pos", 100000.0f },   { 2, "MDL_obj_05", 2, "DMY_floor_05pos", 100000.0f },
    { 2, "MDL_sr2wep1", 2, "DMY_sr2wep1pos", 100000.0f },   { 2, "MDL_sr2mag1", 2, "DMY_sr2mag1pos", 100000.0f },
    { 2, "MDL_sr2fai1", 2, "DMY_sr2fai1pos", 100000.0f },   { 2, "MDL_sr2ite1", 2, "DMY_sr2ite1pos", 100000.0f },
    { 2, "MDL_sr2sav1", 2, "DMY_sr2sav1pos", 100000.0f },   { 3, "MDL_obj2_01", 2, "DMY_floor_01pos", 100000.0f },
    { 3, "MDL_obj2_02", 2, "DMY_floor_02pos", 100000.0f },  { 3, "MDL_obj2_03", 2, "DMY_floor_03pos", 100000.0f },
    { 3, "MDL_obj2_04", 2, "DMY_floor_04pos", 100000.0f },  { 3, "MDL_obj2_05", 2, "DMY_floor_05pos", 100000.0f },
};

STATIC_OBJ_INFO RT_OBJTABLE02[9] = {
    { 2, 0, "ANM_sr2win1a", 2, "DMY_sr2win1_1pos", 100000.0f }, { 2, 0, "ANM_sr2win1a", 2, "DMY_sr2win1_2pos", 100000.0f },
    { 2, 0, "ANM_sr2win1a", 2, "DMY_sr2win1_3pos", 100000.0f }, { 2, 0, "ANM_sr2win1a", 2, "DMY_sr2win1_4pos", 100000.0f },
    { 2, 0, "ANM_sr2win2a", 2, "DMY_sr2win2_1pos", 100000.0f }, { 2, 0, "ANM_sr2win2a", 2, "DMY_sr2win2_2pos", 100000.0f },
    { 2, 0, "ANM_sr2win2a", 2, "DMY_sr2win2_3pos", 100000.0f }, { 2, 0, "ANM_sr2win2a", 2, "DMY_sr2win2_4pos", 100000.0f },
    { 3, "CMP_sr2bal1", "ANM_sr2bal1a", 0, 0, 100000.0f },
};

LIGHT_INFO town02Light[6] = {
    { 0, "LGT_sr2lig1" }, { 1, "LGT_sr2omn01" }, { 1, "LGT_sr2omn02" }, { 1, "LGT_sr2omn03" }, { 1, "LGT_sr2omn04" }, { 1, "LGT_sr2omn05" },
};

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

ROOTTOWN02::ROOTTOWN02()
{
    int i;
    int r;
    int g;
    int b;
    ccObj* obj;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    sceVu0FVECTOR pos = { 0.0f, 4200.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    unsigned int fogcolor;
    ccTexChunk* texc;
    townCode = 1;
    cloudFlag = 0;

    worldman->mapLayer = new ccLayer(50, 0);
    SetMapFrame(worldman->mapLayer);
    mapBaseLayer = new ccLayer(40, 0);
    SetMapFrame(mapBaseLayer);
    fullMapLayer = new ccLayer(45, 0);
    SetFullMapFrame(fullMapLayer);

    mapw = 140;
    maph = 256;
    stepw = 1.28f;
    steph = 1.296f;

    if (saveData->crisis) {
        ccs = ccStream::GetCCSAdrs("town02d");
    }
    else {
        ccs = ccStream::GetCCSAdrs("town02");
    }

    r = 0x80;
    g = 0xC0;
    b = 0xF0;

    fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(1500.0f, 10000.0f, 0.0f, 75.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);

    for (i = 0; i < std::ssize(RT_MODELTABLE02); i++) {
        modelArray.push_back(new STATICMODEL(ccs, &RT_MODELTABLE02[i]));
    }
    for (i = 0; i < std::ssize(RT_OBJTABLE02); i++) {
        anmArray.push_back(new STATICOBJECT(ccs, &RT_OBJTABLE02[i]));
    }

    bg = 0;
    cbg[0] = 0;
    cbg[1] = 0;
    cbg[2] = 0;

    bg2[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2bac1"));
    bg2[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2clo_1_1"));
    bg2[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2clo_1_2"));
    bg2[3] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2sun1"));
    bg2[0]->SetFogSw(0);
    bg2[1]->SetFogSw(0);
    bg2[2]->SetFogSw(0);
    bg2[3]->SetFogSw(0);

    if (saveData->crisis) {
        cbg[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2dat1_1"));
        cbg[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2dat1_2"));
        cbg[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr2dat1_3"));
        cbg[0]->SetFogSw(0);
        cbg[1]->SetFogSw(0);
        cbg[2]->SetFogSw(0);
    }

    map[3] = 0;
    if (saveData->crisis) {
        map[0] = new ccMask(0x80, 0x20);
#ifdef PC_PORT
        // The map picture on the minimap's own layer, as the Infection towns have it: the port's
        // widescreen and HUD layout place that view; mapBaseLayer's, laid out apart, cut it in half
        map[0]->layer = worldman->mapLayer;
#else
        map[0]->layer = mapBaseLayer;
#endif
        map[0]->SetTex("town02d", "TEX_sr2map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town02d", "TEX_sr2map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town02d", "TEX_sr2map1", 1);
    }
    else {
        map[0] = new ccMask(0x80, 0x20);
#ifdef PC_PORT
        // The map picture on the minimap's own layer, as the Infection towns have it: the port's
        // widescreen and HUD layout place that view; mapBaseLayer's, laid out apart, cut it in half
        map[0]->layer = worldman->mapLayer;
#else
        map[0]->layer = mapBaseLayer;
#endif
        map[0]->SetTex("town02", "TEX_sr2map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town02", "TEX_sr2map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town02", "TEX_sr2map1", 1);
    }

    map[2] = new ccMask(6, 6);

    map[2]->layer = worldman->mapLayer;
    map[2]->SetTex("xallow0", "TEX_xallow0", 1);

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr2bac1a", 0), 0);
    GetSubst(lgtAnm, town02Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(town02Light); i++) {
        switch (town02Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, town02Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList.push_back(dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, town02Light[i].lightName);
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

    effccs = ccStream::GetCCSAdrs("town_z");

    lensflare = new LENSFLARE(effccs);

    for (i = 0; i < std::ssize(cloud); i++) {
        cloud[i] = new CLOUD;
    }

    waterAnm[0] = new ccAnm;
    waterAnm[0]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr2wat1a", 0), 0);
    waterAnm[0]->SetFogSw(0);
    obj = (ccObj*)waterAnm[0]->GetSubstAdrsF("OBJ_sr2wat00", 0);
    obj->Duplicate(0x2008);

    waterAnm[1] = new ccAnm;
    waterAnm[1]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr2wat1a", 0), 0);
    waterAnm[1]->SetFogSw(0);
    obj = (ccObj*)waterAnm[1]->GetSubstAdrsF("OBJ_sr2wat00", 0);
    obj->Duplicate(0x2000);

    waterAnm[2] = new ccAnm;
    waterAnm[2]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr2wat1a", 0), 0);
    waterAnm[2]->SetFogSw(0);
    obj = (ccObj*)waterAnm[2]->GetSubstAdrsF("OBJ_sr2wat00", 0);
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
    obj = (ccObj*)waterAnm[0]->GetSubstAdrsF("OBJ_sr2wat00", 0);
    ChangeTexOf(obj, texChunk, 0);
}

static ccObj* GetWaterObj(ccAnm* a)
{
    return (ccObj*)a->GetSubstAdrsF("OBJ_sr2wat00", 0);
}

ROOTTOWN02::~ROOTTOWN02()
{
    int i;

    delete bg2[0];
    delete bg2[1];
    delete bg2[2];
    delete bg2[3];

    delete lensflare;
    delete mapBaseLayer;
    delete fullMapLayer;

    for (i = 0; i < std::ssize(cloud); i++) {
        delete cloud[i];
    }

    for (i = 0; i < std::ssize(waterAnm); i++) {
        delete waterAnm[i];
    }
    delete texChunk;
}

// Where the sun and lens flare sit
static ccDummyPosChunk* GetLightPoint(ccStream* s)
{
    return (ccDummyPosChunk*)s->GetChunkAdrsF("DMY_sr2lig_1point", 0);
}

void ROOTTOWN02::DrawBG()
{
    static float v[2] = { 0.0f, 0.0f };
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccMaterial* mat;
    ccDummyPosChunk* dmy;
    static float v2 = 0.0f;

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

    mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr2clo_1", 0);
    mat->v = Ftoi12(v[0]) - mat->chunk->cropV;
    mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr2clo_2", 0);
    mat->v = Ftoi12(v[1]) - mat->chunk->cropV;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    ccLayer::active = worldman->bgLayer[0];
    bg2[0]->SetMatrix_PosRotZYX(pos, rot);

    bg2[0]->Draw();
    ccLayer::active = worldman->bgLayer[1];

    dmy = GetLightPoint(ccs);
    bg2[3]->SetMatrix_PosRotZYX(dmy->pos, rot);

    bg2[3]->Draw();

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    worldman->SetActiveLayer(7);
    bg2[1]->SetMatrix_PosRotZYX(pos, rot);

    bg2[1]->Draw();
    bg2[2]->SetMatrix_PosRotZYX(pos, rot);

    bg2[2]->Draw();

    if (saveData->crisis) {
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr2dat1_2", 0);
        mat->u = Ftoi12(v2) - mat->chunk->cropU;
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr2dat1_3", 0);
        mat->u = Ftoi12(v2) - mat->chunk->cropU;
        mat->v = Ftoi12(v2) - mat->chunk->cropV;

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

ICONPOS RT02ICONPOS[6] = {
    { 65, 58, 231, 120, -1, -1, -1, -1, 128 }, { 110, 84, 231, 96, -1, -1, -1, -1, 128 }, { 116, 167, 231, 48, -1, -1, -1, -1, 128 },
    { 84, 155, 231, 24, -1, -1, -1, -1, 128 }, { 16, 120, 231, 72, -1, -1, -1, -1, 128 }, { 46, 108, 231, 0, -1, -1, -1, -1, 128 },
};

void ROOTTOWN02::DrawObj()
{
    int i;

    objTexGrp->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE02); i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < std::ssize(RT_OBJTABLE02); i++) {
        if (anmArray[i]->type == 2) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN02::DrawObj2()
{
    int i;

    objTexGrp2->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE02); i++) {
        if (modelArray[i]->type == 3) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < std::ssize(RT_OBJTABLE02); i++) {
        if (anmArray[i]->type == 3) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN02::DrawFloor()
{
    int i;

    floorTexGrp->LockBlt();
    for (i = 0; i < std::ssize(RT_MODELTABLE02); i++) {
        if (modelArray[i]->type == 1) {
            modelArray[i]->Draw();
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
void ROOTTOWN02::DrawMap()
{
    sceVu0FVECTOR direc;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR fpos;
    int i;
    int addy;
    int cy;
    float x;
    float y;
    int bx1;
    int bx2;
    int by1;
    int by2;
    int px;
    int py;
    int alpha2;
    int alpha;
    int coveralpha;
    int fx;
    int fy;
    float fz;
    int fa;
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
    map[3]->transp = worldman->GetMapAlpha();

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

    // The player marker draws in the map layer's own frame.
    map[2]->SetTexPos(0, 0, 1);
    map[2]->SetDrawSize(16.0f, 16.0f);
    map[2]->SetTexelSize(16, 16);
    map[2]->SetPos(68.0f + x, 80.0f + y - 14.0f);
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

    IconX(px, x);
    py = (int)(116.0f + y - 14.0f);

    // During a Grunty race the map shows its checkpoint flags, fading
    // them out at the top and bottom edges of the map window.
    map[3]->SetCenter(0.0f, 0.0f);
    if (ccCheckGusoRace()) {
        for (i = 0; i < std::ssize(raceFlag); i++) {
            if (raceFlag[i]) {
                sceVu0CopyVector(fpos, raceFlag[i]->pos);
                fx = (int)((int)(fpos[0] / 100.0f) * stepw);
                fy = MapStep((int)(-1.0f * fpos[1]), steph);
                if (24.0f + (80.0f + (mapY + fy) - cy - addy) > mapY) {
                    fz = 24.0f + (80.0f + (mapY + fy) - cy - addy);
                    if (fz < 196.0f) {
                        map[3]->SetTexPos(0xE8, i * 24 + 0x90, 1);
                        map[3]->SetDrawSize(24.0f, 24.0f);
                        map[3]->SetTexelSize(24, 24);
                        map[3]->SetPos(12.0f + (mapX + 80.0f + fx - 24.0f), fz - 12.0f);
                        map[3]->SetAlpha((int)(128.0f * raceFlag[i]->GetAlpha()));

                        fa = (int)(fz - mapY);
                        if (fa < 11) {
                            map[3]->SetAlpha((int)((fa * 12) * raceFlag[i]->GetAlpha()));
                        }
                        fa = (int)(172.0f - fz);
                        if (fa < 0) {
                            fa = 0;
                        }
                        if (fa < 11) {
                            map[3]->SetAlpha((int)((fa * 12) * raceFlag[i]->GetAlpha()));
                        }
                        map[3]->MakePacket(0, 1);
                        map[3]->ctrl &= ~0x20;
                    }
                }
            }
        }
    }

    // The race hides the facility icons, keeping only their fades.
    map[1]->SetCenter(0.0f, 0.0f);
    for (i = 0; i < std::ssize(RT02ICONPOS); i++) {
        if (cy + addy < RT02ICONPOS[i].y) {
            map[1]->SetTexPos(0xA4, 0, 1);
            map[1]->SetTexelSize(54, 59);

            map[1]->SetDrawSize(54.0f, 59.0f);
            if (RT02ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(mapX + RT02ICONPOS[i].x, mapY + RT02ICONPOS[i].y - cy - addy - 59.0f);

                RT02ICONPOS[i].tmpx = (int)(mapX + RT02ICONPOS[i].x);
                RT02ICONPOS[i].tmpy = (int)(mapY + RT02ICONPOS[i].y - cy - addy - 59.0f);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT02ICONPOS[i].x, RT02ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
            }
            else {
                map[1]->SetPos(6.0f + (mapX + RT02ICONPOS[i].x) - 54.0f, mapY + RT02ICONPOS[i].y - cy - addy - 59.0f);

                RT02ICONPOS[i].tmpx = (int)(6.0f + (mapX + RT02ICONPOS[i].x) - 54.0f);
                RT02ICONPOS[i].tmpy = (int)(mapY + RT02ICONPOS[i].y - cy - addy - 59.0f);
                if (ccCheckGusoRace() != 1) {
#ifdef PC_PORT
                    PC_UiMapIcon(5, RT02ICONPOS[i].x, RT02ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
                    map[1]->ctrl |= 0x20;
                }
            }

            bx1 = RT02ICONPOS[i].tmpx;
            by1 = RT02ICONPOS[i].tmpy + 10;
            bx2 = bx1 + 54;
            by2 = by1 + 39;

            if (bx1 <= px && bx2 >= px && by1 <= py && by2 >= py) {
                alpha2 = 64;
            }
            else {
                alpha2 = 128;
            }

            if (ccCheckGusoRace() != 1) {
                if (alpha2 == 128) {
                    map[1]->SetAlpha(RT02ICONPOS[i].alpha);
                }
                else {
                    map[1]->SetAlpha(alpha2);
                }

                map[1]->MakePacket(0, 1);
                map[1]->ctrl &= ~0x20;
            }

            map[1]->SetTexPos(RT02ICONPOS[i].u, RT02ICONPOS[i].v, 1);
            map[1]->SetDrawSize(25.0f, 24.0f);
            map[1]->SetTexelSize(25, 24);
            if (RT02ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(15.0f + (mapX + RT02ICONPOS[i].x), 14.0f + (mapY + RT02ICONPOS[i].y - cy - addy - 59.0f));
                RT02ICONPOS[i].tmpx2 = (int)(15.0f + (mapX + RT02ICONPOS[i].x));
                RT02ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT02ICONPOS[i].y - cy - addy - 59.0f));
            }
            else {
                map[1]->SetPos(6.0f + (15.0f + (mapX + RT02ICONPOS[i].x) - 54.0f), 14.0f + (mapY + RT02ICONPOS[i].y - cy - addy - 59.0f));
                RT02ICONPOS[i].tmpx2 = (int)(6.0f + (15.0f + (mapX + RT02ICONPOS[i].x) - 54.0f));
                RT02ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT02ICONPOS[i].y - cy - addy - 59.0f));
            }

            if (ccCheckGusoRace() != 1) {
                if (alpha2 == 128) {
                    map[1]->SetAlpha(RT02ICONPOS[i].alpha);
                }
                else {
                    map[1]->SetAlpha(alpha2);
                }

                map[1]->MakePacket(0, 1);
            }

            if (PC_IsFixedTick() && RT02ICONPOS[i].alpha != 128) {
                RT02ICONPOS[i].alpha += 4;
                if (RT02ICONPOS[i].alpha > 128) {
                    RT02ICONPOS[i].alpha = 128;
                }
            }
        }
        else {
            if (RT02ICONPOS[i].alpha != 0 && RT02ICONPOS[i].tmpx != -1) {
                map[1]->SetTexPos(0xA4, 0, 1);
                map[1]->SetTexelSize(54, 59);
                map[1]->SetDrawSize(54.0f, 59.0f);
                map[1]->SetDrawPos(RT02ICONPOS[i].tmpx, RT02ICONPOS[i].tmpy);
                if (ccCheckGusoRace() != 1) {
                    map[1]->SetAlpha(RT02ICONPOS[i].alpha);
                }
                if (RT02ICONPOS[i].x > mapw / 2) {
                    if (ccCheckGusoRace() != 1) {
                        map[1]->ctrl &= ~0x20;
                    }
                }
                else {
                    if (ccCheckGusoRace() != 1) {
                        map[1]->ctrl |= 0x20;
                    }
                }
                if (ccCheckGusoRace() != 1) {
                    map[1]->MakePacket(0, 1);
                    map[1]->ctrl &= ~0x20;
                }

                map[1]->SetTexPos(RT02ICONPOS[i].u, RT02ICONPOS[i].v, 1);
                map[1]->SetDrawSize(25.0f, 24.0f);
                map[1]->SetTexelSize(25, 24);
                map[1]->SetDrawPos(RT02ICONPOS[i].tmpx2, RT02ICONPOS[i].tmpy2);
                if (ccCheckGusoRace() != 1) {
                    map[1]->SetAlpha(RT02ICONPOS[i].alpha);
                }
                if (ccCheckGusoRace() != 1) {
                    map[1]->MakePacket(0, 1);
                }

                if (PC_IsFixedTick()) {
                    RT02ICONPOS[i].alpha -= 4;
                    if (RT02ICONPOS[i].alpha < 0) {
                        RT02ICONPOS[i].alpha = 0;
                    }
                }
            }
            else {
                RT02ICONPOS[i].alpha = 0;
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
    map[3]->SendPacketS();
    map[0]->SendPacketS();
    map[1]->SendPacketS();
}

inline void SetUVOf(ccAnm* a, float u, float v, int n)
{
    unsigned short iu = Ftoi12(u);
    unsigned short iv = Ftoi12(v);

    a->SetUV(iu, iv, 0, n);
}

void ROOTTOWN02::Draw()
{
    int i;
    static float u = 0.0f;
    ccObj* obj;
    sceVu0FVECTOR camPos;

    if (!cloudFlag) {
        cloudFlag = 1;
        for (i = 0; i < std::ssize(cloud); i++) {
            cloud[i]->Init(effccs, 0);
        }
    }

    cameraGetPos(camPos, camID);
    worldman->SetActiveLayer(1);

    SetUVOf(waterAnm[1], u, 0.0f, 2);
    SetUVOf(waterAnm[2], 0.0f, u, 1);
    worldman->SetActiveLayer(3);
    obj = GetWaterObj(waterAnm[0]);
    waterUVModifi2(obj, camPos, 32000.0f);
    waterAnm[2]->AnimateForward();
    waterAnm[2]->Draw();
    waterAnm[1]->AnimateForward();
    waterAnm[1]->Draw();
    worldman->SetActiveLayer(1);
    waterAnm[0]->AnimateForward();
    waterAnm[0]->Draw();
    worldman->objLayer->MakePacketDrawBuffTrans(texChunk);
    u += 0.005f * PC_DtScale();
    if (u >= 1.0f) {
        u = PC_WrapUV(u);
    }

    DrawBG();
    worldman->SetActiveLayer(1);
    DrawObj2();
    DrawObj();
    DrawFloor();
#ifdef PC_PORT
    PC_HudBegin(1); // the HUD scale option: icons drawn over the map in the font layer follow it
#endif
    DrawMap();
#ifdef PC_PORT
    PC_HudEnd();
#endif

    for (i = 0; i < std::ssize(RT_MODELTABLE02); i++) {
        if (modelArray[i]->type == 0) {
            modelArray[i]->Draw();
        }
    }

    worldman->SetActiveLayer(3);
    lensflare->Draw(ccs, "DMY_sr2lig_1point", 0);

    if (cloudFlag) {
        for (i = 0; i < std::ssize(cloud); i++) {
            cloud[i]->Move();
            cloud[i]->Draw();
        }
    }

    worldman->SetActiveLayer(0);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/town02_registry.inc" // (the asset tools' text and tables)
#endif
