#ifdef PC_PORT
#include "pc_hud.h"
#endif
#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/dungeon.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/snow.h"
#include "source/sobj.h"
#include "source/pgrace.h"
#include "source/world_man.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/fade.h"
#include "system/system.h"

#include "source/town04.h"
#include "source/vector.h"
#include <iterator>
#ifdef PC_PORT
void PC_HudBegin(int part); // port/game/hud_scale.cpp
void PC_HudEnd();
#endif

STATIC_MODEL_INFO RT_MODELTABLE04[16] = {
    { 1, "MDL_sr4flo1", 2, "DMY_sr4flo1pos", 100000.0f },     { 1, "MDL_sr4flo2", 2, "DMY_sr4flo2pos", 100000.0f },
    { 1, "MDL_sr4flo3", 2, "DMY_sr4flo3pos", 100000.0f },     { 2, "MDL_sr4obj1_1", 2, "DMY_sr4obj1_1pos", 100000.0f },
    { 2, "MDL_sr4obj1_2", 2, "DMY_sr4obj1_2pos", 100000.0f }, { 2, "MDL_sr4obj1_3", 2, "DMY_sr4obj1_3pos", 100000.0f },
    { 2, "MDL_sr4wep1", 2, "DMY_sr4wep1pos", 100000.0f },     { 2, "MDL_sr4mag1", 2, "DMY_sr4mag1pos", 100000.0f },
    { 2, "MDL_sr4fai1", 2, "DMY_sr4fai1pos", 100000.0f },     { 2, "MDL_sr4ite1", 2, "DMY_sr4ite1pos", 100000.0f },
    { 2, "MDL_sr4sav1", 2, "DMY_sr4sav1pos", 100000.0f },     { 3, "MDL_sr4obj2_1", 2, "DMY_sr4obj2_1pos", 100000.0f },
    { 3, "MDL_sr4obj2_2", 2, "DMY_sr4obj2_2pos", 100000.0f }, { 3, "MDL_sr4obj2_3", 2, "DMY_sr4obj2_3pos", 100000.0f },
    { 3, "MDL_sr4obj2_2", 2, "DMY_sr4obj2_2pos", 100000.0f }, { 3, "MDL_sr4obj2_2", 2, "DMY_sr4obj2_2pos", 100000.0f },
};

STATIC_OBJ_INFO RT_OBJTABLE04[1] = {
    { 2, 0, "ANM_sr4tre1a", 0, 0, 100000.0f },
};

LIGHT_INFO town04Light[6] = {
    { 0, "LGT_sr4lig1" }, { 1, "LGT_sr4omn1" }, { 1, "LGT_sr4omn2" }, { 1, "LGT_sr4omn3" }, { 1, "LGT_sr4omn4" }, { 1, "LGT_sr4omn5" },
};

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
    px = (int)(70.0f + (mapX + x));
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

ROOTTOWN04::ROOTTOWN04()
{
    int i;
    int r;
    int g;
    int b;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    unsigned int fogcolor;
    townCode = 3;
    cloudFlag = 0;

    worldman->mapLayer = new ccLayer(50, 0);
    SetMapFrame(worldman->mapLayer);
    mapBaseLayer = new ccLayer(40, 0);
    SetMapFrame(mapBaseLayer);
    fullMapLayer = new ccLayer(45, 0);
    SetFullMapFrame(fullMapLayer);

    mapw = 140;
    maph = 256;
    stepw = 0.8f;
    steph = 0.8f;

    if (saveData->crisis) {
        ccs = ccStream::GetCCSAdrs("town04d");
    }
    else {
        ccs = ccStream::GetCCSAdrs("town04");
    }

    r = 0xFB;
    g = 0xF0;
    b = 0xC8;

    fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(1500.0f, 10000.0f, 0.0f, 30.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);

    for (i = 0; i < std::ssize(RT_MODELTABLE04); i++) {
        modelArray.push_back(new STATICMODEL(ccs, &RT_MODELTABLE04[i]));
    }
    for (i = 0; i < std::ssize(RT_OBJTABLE04); i++) {
        anmArray.push_back(new STATICOBJECT(ccs, &RT_OBJTABLE04[i]));
    }

    bg = 0;
    cbg[0] = 0;
    cbg[1] = 0;
    cbg[2] = 0;

    bg2[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4bac1"));
    bg2[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4clo1_1"));
    bg2[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4clo1_2"));
    bg2[3] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4clo2"));
    bg2[4] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4sun1"));
    bg2[0]->SetFogSw(0);
    bg2[1]->SetFogSw(0);
    bg2[2]->SetFogSw(0);
    bg2[3]->SetFogSw(0);
    bg2[4]->SetFogSw(0);

    map[3] = 0;
    if (saveData->crisis) {
        cbg[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4dat1_1"));
        cbg[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4dat1_2"));
        cbg[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr4dat1_3"));
        cbg[0]->SetFogSw(0);
        cbg[1]->SetFogSw(0);
        cbg[2]->SetFogSw(0);

        map[0] = new ccMask(0x80, 0x20);
#ifdef PC_PORT
        // The map picture on the minimap's own layer, as the Infection towns have it: the port's
        // widescreen and HUD layout place that view; mapBaseLayer's, laid out apart, cut it in half
        map[0]->layer = worldman->mapLayer;
#else
        map[0]->layer = mapBaseLayer;
#endif
        map[0]->SetTex("town04d", "TEX_sr4map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town04d", "TEX_sr4map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town04d", "TEX_sr4map1", 1);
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
        map[0]->SetTex("town04", "TEX_sr4map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town04", "TEX_sr4map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town04", "TEX_sr4map1", 1);
    }
    map[2] = new ccMask(6, 6);
    map[2]->layer = worldman->mapLayer;
    map[2]->SetTex("xallow0", "TEX_xallow0", 1);

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr4bac1a", 0), 0);
    GetSubst(lgtAnm, town04Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(town04Light); i++) {
        switch (town04Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, town04Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList.push_back(dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, town04Light[i].lightName);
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
    for (i = 0; i < std::ssize(cloud); i++) {
        cloud[i] = new CLOUD;
    }

    lensflare = new LENSFLARE(effccs);
}

ROOTTOWN04::~ROOTTOWN04()
{
    int i;

    delete bg2[0];
    delete bg2[1];
    delete bg2[2];
    delete bg2[3];
    delete bg2[4];

    delete lensflare;
    delete mapBaseLayer;
    delete fullMapLayer;

    for (i = 0; i < std::ssize(cloud); i++) {
        delete cloud[i];
    }
}

void ROOTTOWN04::DrawBG()
{
    static float v[2] = { 0.0f, 0.0f };
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccMaterial* mat;
    ccDummyPosChunk* dmy;

    float dt = PC_DtScale();
    v[0] += 0.01f * dt;
    v[1] += 0.002f * dt;
    if (v[0] > 1.0f) {
        v[0] = PC_WrapUV(v[0]);
    }
    if (v[1] > 1.0f) {
        v[1] = PC_WrapUV(v[1]);
    }
    mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr4clo1", 0);
    mat->u = Ftoi12(v[0]) - mat->chunk->cropU;
    mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr4clo2", 0);
    mat->u = Ftoi12(v[0]) - mat->chunk->cropU;

    pos[0] = cx;
    pos[1] = cy;
    pos[2] = 0.0f;
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    ccLayer::active = worldman->bgLayer[0];
    bg2[0]->SetMatrix_PosRotZYX(pos, rot);

    bg2[0]->Draw();
    ccLayer::active = worldman->bgLayer[1];

    dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF("DMY_sr4lig1point", 0);
    bg2[4]->SetMatrix_PosRotZYX(dmy->pos, rot);

    bg2[4]->Draw();

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    if (saveData->crisis) {
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr4dat1_2", 0);
        mat->u = Ftoi12(v[1]) - mat->chunk->cropU;
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr4dat1_3", 0);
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

    ccLayer::active = worldman->bgLayer[5];
    bg2[1]->SetMatrix_PosRotZYX(pos, rot);

    bg2[1]->Draw();
    bg2[2]->SetMatrix_PosRotZYX(pos, rot);

    bg2[2]->Draw();
    bg2[3]->SetMatrix_PosRotZYX(pos, rot);

    bg2[3]->Draw();
}

ICONPOS RT04ICONPOS[6] = {
    { 70, 74, 231, 120, -1, -1, -1, -1, 128 }, { 70, 121, 231, 96, -1, -1, -1, -1, 128 }, { 28, 50, 231, 48, -1, -1, -1, -1, 128 },
    { 17, 128, 231, 24, -1, -1, -1, -1, 128 }, { 112, 50, 231, 72, -1, -1, -1, -1, 128 }, { 121, 128, 231, 0, -1, -1, -1, -1, 128 },
};

void ROOTTOWN04::DrawObj()
{
    int i;

    objTexGrp->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE04); i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }
    for (i = 0; i < std::ssize(RT_OBJTABLE04); i++) {
        if (anmArray[i]->type == 2) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN04::DrawObj2()
{
    int i;

    objTexGrp2->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE04); i++) {
        if (modelArray[i]->type == 3) {
            modelArray[i]->Draw();
        }
    }

    for (i = 0; i < std::ssize(RT_OBJTABLE04); i++) {
        if (anmArray[i]->type == 3) {
            anmArray[i]->Draw();
        }
    }

    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN04::DrawFloor()
{
    int i;

    floorTexGrp->LockBlt();
    for (i = 0; i < std::ssize(RT_MODELTABLE04); i++) {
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
void ROOTTOWN04::DrawMap()
{
    int bx1;
    int bx2;
    int by1;
    int by2;
    int px;
    int py;
    int alpha2;
    sceVu0FVECTOR direc;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR fpos;
    int i;
    int addy;
    int cy;
    float x;
    float y;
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

    y += 16.0f;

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
    map[2]->SetDrawSize(16.0f, 16.0f);
    map[2]->SetTexelSize(16, 16);
    map[2]->SetPos(70.0f + x, 80.0f + y - 14.0f);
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
    map[1]->SetCenter(0.0f, 0.0f);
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
                        map[3]->SetPos(12.0f + (mapX + 80.0f + fx - 24.0f), 12.0f + fz);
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

    // The race hides the facility icons.
    map[1]->SetCenter(0.0f, 0.0f);
    for (i = 0; i < std::ssize(RT04ICONPOS); i++) {
        if (cy + addy < RT04ICONPOS[i].y) {
            if (ccCheckGusoRace() != 1) {
                map[1]->SetTexPos(0xA4, 0, 1);
                map[1]->SetTexelSize(54, 59);
                map[0]->SetCenter(-27.0f, -29.0f);
                map[1]->SetDrawSize(54.0f, 59.0f);
            }
            if (RT04ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(mapX + RT04ICONPOS[i].x, mapY + RT04ICONPOS[i].y - cy - addy - 59.0f);
                RT04ICONPOS[i].tmpx = (int)(mapX + RT04ICONPOS[i].x);
                RT04ICONPOS[i].tmpy = (int)(mapY + RT04ICONPOS[i].y - cy - addy - 59.0f);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT04ICONPOS[i].x, RT04ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
            }
            else {
                map[1]->SetPos(6.0f + (mapX + RT04ICONPOS[i].x) - 54.0f, mapY + RT04ICONPOS[i].y - cy - addy - 59.0f);
                RT04ICONPOS[i].tmpx = (int)(6.0f + (mapX + RT04ICONPOS[i].x) - 54.0f);
                RT04ICONPOS[i].tmpy = (int)(mapY + RT04ICONPOS[i].y - cy - addy - 59.0f);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT04ICONPOS[i].x, RT04ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
                if (ccCheckGusoRace() != 1) {
                    map[1]->ctrl |= 0x20;
                }
            }

            bx1 = RT04ICONPOS[i].tmpx;
            by1 = RT04ICONPOS[i].tmpy + 10;
            bx2 = bx1 + 46;
            by2 = by1 + 35;

            if (bx1 + 8 <= px && bx2 >= px && by1 <= py && by2 >= py) {
                alpha2 = 64;
            }
            else {
                alpha2 = 128;
            }

            if (ccCheckGusoRace() != 1) {
                if (alpha2 == 128) {
                    map[1]->SetAlpha(RT04ICONPOS[i].alpha);
                }
                else {
                    map[1]->SetAlpha(alpha2);
                }

                map[1]->MakePacket(0, 1);
                map[1]->ctrl &= ~0x20;
            }

            if (ccCheckGusoRace() != 1) {
                map[1]->SetTexPos(RT04ICONPOS[i].u, RT04ICONPOS[i].v, 1);
                map[1]->SetDrawSize(25.0f, 24.0f);
                map[1]->SetTexelSize(25, 24);
            }
            if (RT04ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(15.0f + (mapX + RT04ICONPOS[i].x), 14.0f + (mapY + RT04ICONPOS[i].y - cy - addy - 59.0f));
                RT04ICONPOS[i].tmpx2 = (int)(15.0f + (mapX + RT04ICONPOS[i].x));
                RT04ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT04ICONPOS[i].y - cy - addy - 59.0f));
            }
            else {
                map[1]->SetPos(6.0f + (15.0f + (mapX + RT04ICONPOS[i].x) - 54.0f), 14.0f + (mapY + RT04ICONPOS[i].y - cy - addy - 59.0f));
                RT04ICONPOS[i].tmpx2 = (int)(6.0f + (15.0f + (mapX + RT04ICONPOS[i].x) - 54.0f));
                RT04ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT04ICONPOS[i].y - cy - addy - 59.0f));
            }

            if (ccCheckGusoRace() != 1) {
                if (alpha2 == 128) {
                    map[1]->SetAlpha(RT04ICONPOS[i].alpha);
                }
                else {
                    map[1]->SetAlpha(alpha2);
                }

                map[1]->MakePacket(0, 1);
                if (PC_IsFixedTick() && RT04ICONPOS[i].alpha != 128) {
                    RT04ICONPOS[i].alpha += 4;
                    if (RT04ICONPOS[i].alpha > 128) {
                        RT04ICONPOS[i].alpha = 128;
                    }
                }
            }
        }
        else {
            if (RT04ICONPOS[i].alpha != 0 && RT04ICONPOS[i].tmpx != -1) {
                if (ccCheckGusoRace() != 1) {
                    map[1]->SetTexPos(0xA4, 0, 1);
                    map[1]->SetTexelSize(54, 59);
                    map[1]->SetDrawSize(54.0f, 59.0f);
                    map[1]->SetDrawPos(RT04ICONPOS[i].tmpx, RT04ICONPOS[i].tmpy);
                    map[1]->SetAlpha(RT04ICONPOS[i].alpha);
                    if (RT04ICONPOS[i].x > mapw / 2) {
                        map[1]->ctrl &= ~0x20;
                    }
                    else {
                        map[1]->ctrl |= 0x20;
                    }
                    map[1]->MakePacket(0, 1);
                    map[1]->ctrl &= ~0x20;

                    map[1]->SetTexPos(RT04ICONPOS[i].u, RT04ICONPOS[i].v, 1);
                    map[1]->SetDrawSize(25.0f, 24.0f);
                    map[1]->SetTexelSize(25, 24);
                    map[1]->SetDrawPos(RT04ICONPOS[i].tmpx2, RT04ICONPOS[i].tmpy2);
                    map[1]->SetAlpha(RT04ICONPOS[i].alpha);
                    map[1]->MakePacket(0, 1);
                }

                if (PC_IsFixedTick()) {
                    RT04ICONPOS[i].alpha -= 4;
                    if (RT04ICONPOS[i].alpha < 0) {
                        RT04ICONPOS[i].alpha = 0;
                    }
                }
            }
            else {
                RT04ICONPOS[i].alpha = 0;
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

void ROOTTOWN04::Draw()
{
    int i;
    sceVu0FVECTOR camPos;

    if (!cloudFlag) {
        cloudFlag = 1;
        for (i = 0; i < std::ssize(cloud); i++) {
            cloud[i]->Init(effccs, 0);
        }
    }

    cameraGetPos(camPos, camID);
    worldman->SetActiveLayer(1);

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
    worldman->SetActiveLayer(3);
    lensflare->Draw(ccs, "DMY_sr4lig1point", 0);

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
#include "source/town04_registry.inc" // (the asset tools' text and tables)
#endif
