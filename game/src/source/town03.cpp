#ifdef PC_PORT
#include "pc_hud.h"
#endif
#include "source/town03.h"

#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/dungeon.h"
#include "source/effect.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/sndlib.h"
#include "source/sobj.h"
#include "source/pgrace.h"
#include "source/vector.h"
#ifdef PC_PORT
void PC_HudBegin(int part); // port/game/hud_scale.cpp
void PC_HudEnd();
#endif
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
#include "system/fade.h"

#include "libvu0.h"
#include "math.h"
#include <iterator>
#include "portability.h"

class AIRSHIP {
public:
    /* 0x00 */ unsigned char isMove;
    /* 0x04 */ int turn;
    /* 0x08 */ int point;
    /* 0x0C */ int sleep;
    /* 0x10 */ int sleep2;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ sceVu0FVECTOR rot;
    /* 0x40 */ sceVu0FVECTOR dist;
    /* 0x50 */ sceVu0FVECTOR target[4];
    /* 0x90 */ sceVu0FVECTOR startPos;
    /* 0xA0 */ sceVu0FVECTOR goalPos;
    /* 0xB0 */ float speed;
    /* 0xB4 */ int smokeCnt;
    /* 0xB8 */ int smokeSleep;
    /* 0xBC */ ccAnm* ship[2];
    /* 0xC4 */ ccClump* light[2];

    AIRSHIP(ccStream* ccs);
    ~AIRSHIP()
    {
        delete ship[0];
    }

    void Move();
}; /* size 0xD0 */

extern STATIC_MODEL_INFO RT_MODELTABLE03[34];

static AIRSHIP* town03Ship;

// Town map window origin on screen
static const float mapX = 340.0f;
static const float mapY = 36.0f;
static const float iconW = 54.0f;
static const float iconH = 59.0f;

AIRSHIP::AIRSHIP(ccStream* ccs)
{
    ccDummyPosChunk* dmy;

    smokeCnt = 0;
    smokeSleep = 1;

    isMove = 1;
    turn = 0;
    speed = 0.0f;

    point = 0;

    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = 0.0f;

    sleep = 0;
    sleep2 = 0;

    dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF("DMY_marker69", 0);
    sceVu0CopyVector(target[0], dmy->pos);
    sceVu0CopyVector(startPos, dmy->pos);
    sceVu0CopyVector(pos, dmy->pos);
    dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF("DMY_marker70", 0);
    sceVu0CopyVector(target[1], dmy->pos);
    sceVu0CopyVector(goalPos, dmy->pos);
    dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF("DMY_marker71", 0);
    sceVu0CopyVector(target[2], dmy->pos);
    sceVu0CopyVector(target[3], ((ccDummyPosChunk*)ccs->GetChunkAdrsF("DMY_marker72", 0))->pos);

    sceVu0SubVector(dist, goalPos, pos);

    ship[0] = new ccAnm;
    ship[0]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr3shi01_a", 0), 0);
}

void AIRSHIP::Move()
{
    sceVu0FMATRIX m;
    sceVu0FVECTOR add;
    sceVu0FVECTOR smokePos;
    sceVu0FVECTOR pos2;
    float dt = PC_DtScale();
    pos[2] = -500.0f;
    ship[0]->SetMatrix_PosRotXYZ(pos, rot);
    ship[0]->AnimateForward();
    pos[2] = 0.0f;

    if (sleep) {
        if (PC_IsFixedTick()) {
            sleep--;
        }

        switch (turn) {
        case 0:
            rot[2] -= 0.010471975f * dt;
            if (sleep == 0) {
                rot[2] = 0.0f;
            }
            break;
        case 1:
            rot[2] += -0.0052359877f * dt;
            if (sleep == 0) {
                rot[2] = -1.5707964f;
            }
            break;
        case 2:
            rot[2] += -0.0052359877f * dt;
            if (sleep == 0) {
                rot[2] = 3.1415927f;
            }
            break;
        case 3:
            rot[2] += -0.010471975f * dt;
            if (sleep == 0) {
                rot[2] = 0.0f;
            }
            break;
        case 4:
            rot[2] -= -0.0052359877f * dt;
            if (sleep == 0) {
                rot[2] = 1.5707964f;
            }
            break;
        case 5:
            rot[2] -= -0.0052359877f * dt;
            if (sleep == 0) {
                rot[2] = 3.1415927f;
            }
            break;
        }

        if (sleep == 0) {
            sleep2 = 300;
        }

        return;
    }

    if (sleep2) {
        if (!PC_IsFixedTick()) {
            return;
        }
        sleep2--;

        if (smokeSleep == 0) {
            smokePos[0] = -180.0f;
            smokePos[1] = 500.0f;
            smokePos[2] = 900.0f;
            pos2[0] = -2.0f;
            pos2[1] = 1.0f;
            pos2[2] = -8.0f;

            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, rot);
            sceVu0ApplyMatrix(smokePos, m, smokePos);
            sceVu0ApplyMatrix(pos2, m, pos2);
            sceVu0AddVector(smokePos, smokePos, pos);

            effSmokeN(smokePos, pos2, (float)(fieldrand(3) + 3), fieldrand(40) + 40, 109, 0x200, 0x20);

            smokePos[0] = 180.0f;
            smokePos[1] = 500.0f;
            smokePos[2] = 900.0f;
            pos2[0] = 2.0f;
            pos2[1] = 1.0f;
            pos2[2] = -8.0f;

            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, rot);
            sceVu0ApplyMatrix(smokePos, m, smokePos);
            sceVu0ApplyMatrix(pos2, m, pos2);
            sceVu0AddVector(smokePos, smokePos, pos);

            effSmokeN(smokePos, pos2, (float)(fieldrand(3) + 3), fieldrand(40) + 40, 109, 0x200, 0x20);

            ccSeOn3D(257, pos);

            smokeSleep = fieldrand(8) + 6;
        }
        else {
            smokeSleep--;
        }

        return;
    }

    speed = 0.0005f * dt + speed;
    if (speed >= 1.0f) {
        speed = 0.0f;
        sceVu0CopyVector(pos, goalPos);

        sleep = 300;
        turn++;

        if (turn == 6) {
            turn = 0;
        }

        switch (turn) {
        case 0:
            sceVu0CopyVector(startPos, target[0]);
            sceVu0CopyVector(goalPos, target[1]);
            break;
        case 1:
            sceVu0CopyVector(startPos, target[1]);
            sceVu0CopyVector(goalPos, target[2]);
            break;
        case 2:
            sceVu0CopyVector(startPos, target[2]);
            sceVu0CopyVector(goalPos, target[3]);
            break;
        case 3:
            sceVu0CopyVector(startPos, target[3]);
            sceVu0CopyVector(goalPos, target[2]);
            break;
        case 4:
            sceVu0CopyVector(startPos, target[2]);
            sceVu0CopyVector(goalPos, target[1]);
            break;
        case 5:
            sceVu0CopyVector(startPos, target[1]);
            sceVu0CopyVector(goalPos, target[0]);
            break;
        }
        sceVu0SubVector(dist, goalPos, pos);

        return;
    }
    sceVu0ScaleVector(add, dist, speed);
    sceVu0AddVector(pos, add, startPos);
    if (!PC_IsFixedTick()) {
        return;
    }

    if (smokeSleep == 0) {
        smokePos[0] = -180.0f;
        smokePos[1] = 500.0f;
        smokePos[2] = 900.0f;
        pos2[0] = -2.0f;
        pos2[1] = 3.0f;
        pos2[2] = 5.0f;

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, rot);
        sceVu0ApplyMatrix(smokePos, m, smokePos);
        sceVu0ApplyMatrix(pos2, m, pos2);
        sceVu0AddVector(smokePos, smokePos, pos);

        effSmokeN(smokePos, pos2, (float)(fieldrand(3) + 3), fieldrand(40) + 40, 109, 0x200, 0x20);

        smokePos[0] = 180.0f;
        smokePos[1] = 500.0f;
        smokePos[2] = 900.0f;
        pos2[0] = 2.0f;
        pos2[1] = 3.0f;
        pos2[2] = 5.0f;

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, rot);
        sceVu0ApplyMatrix(smokePos, m, smokePos);
        sceVu0ApplyMatrix(pos2, m, pos2);
        sceVu0AddVector(smokePos, smokePos, pos);

        effSmokeN(smokePos, pos2, (float)(fieldrand(3) + 3), fieldrand(40) + 40, 109, 0x200, 0x20);

        smokeSleep = fieldrand(8) + 6;
    }
    else {
        smokeSleep--;
    }
}

STATIC_MODEL_INFO RT_MODELTABLE03[34] = {
    { 1, "MDL_sr3flo1_1", 2, "DMY_sr3flo1_1pos", 100000.0f },
    { 1, "MDL_sr3flo1_2", 2, "DMY_sr3flo1_2pos", 100000.0f },
    { 1, "MDL_sr3flo1_3", 2, "DMY_sr3flo1_3pos", 100000.0f },
    { 1, "MDL_sr3flo1_4", 2, "DMY_sr3flo1_4pos", 100000.0f },
    { 1, "MDL_sr3flo2_1", 2, "DMY_sr3flo1_1pos", 100000.0f },
    { 1, "MDL_sr3flo2_2", 2, "DMY_sr3flo1_2pos", 100000.0f },
    { 1, "MDL_sr3flo2_3", 2, "DMY_sr3flo1_3pos", 100000.0f },
    { 1, "MDL_sr3flo2_4", 2, "DMY_sr3flo1_4pos", 100000.0f },
    { 2, "MDL_sr3wep1", 2, "DMY_sr3wep1pos", 100000.0f },
    { 2, "MDL_sr3mag1", 2, "DMY_sr3mag1pos", 100000.0f },
    { 2, "MDL_sr3fai1", 2, "DMY_sr3fai1pos", 100000.0f },
    { 2, "MDL_sr3ite1", 2, "DMY_sr3ite1pos", 100000.0f },
    { 2, "MDL_sr3sav1", 2, "DMY_sr3sav1pos", 100000.0f },
    { 3, "MDL_sr3oba1_1", 2, "DMY_sr3oba1_1pos", 100000.0f },
    { 3, "MDL_sr3oba1_2", 2, "DMY_sr3oba1_2pos", 100000.0f },
    { 3, "MDL_sr3oba1_3", 2, "DMY_sr3oba1_3pos", 100000.0f },
    { 3, "MDL_sr3oba1_4", 2, "DMY_sr3oba1_4pos", 100000.0f },
    { 3, "MDL_sr3oba2_1", 2, "DMY_sr3oba1_1pos", 100000.0f },
    { 3, "MDL_sr3oba2_2", 2, "DMY_sr3oba1_2pos", 100000.0f },
    { 3, "MDL_sr3oba2_3", 2, "DMY_sr3oba1_3pos", 100000.0f },
    { 3, "MDL_sr3oba2_4", 2, "DMY_sr3oba1_4pos", 100000.0f },
    { 2, "MDL_sr3obj1_1", 2, "DMY_sr3obj1_1pos", 100000.0f },
    { 2, "MDL_sr3obj1_2", 2, "DMY_sr3obj1_2pos", 100000.0f },
    { 2, "MDL_sr3obj2_2", 2, "DMY_sr3obj1_2pos", 100000.0f },
    { 0, "MDL_sr3ray1_1", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray1_2", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray1_3", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray1_4", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray1_5", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray2_1", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray2_2", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray2_3", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray2_4", 0, 0, 100000.0f },
    { 0, "MDL_sr3ray2_5", 0, 0, 100000.0f },
};

LIGHT_INFO town03Light[12] = {
    { 0, "LGT_sr3lig1" }, { 1, "LGT_omni01" }, { 1, "LGT_omni02" }, { 1, "LGT_omni03" }, { 1, "LGT_omni04" }, { 1, "LGT_omni05" },
    { 1, "LGT_omni06" },  { 1, "LGT_omni07" }, { 1, "LGT_omni08" }, { 1, "LGT_omni09" }, { 1, "LGT_omni10" }, { 1, "LGT_omni11" },
};

inline void SetMapFrame(ccLayer* l)
{
    l->view->SetFrame(340.0f, 36.0f, 160.0f, 160.0f, 80.0f, 80.0f, 1.0f, 1.0f);
}

// The enlarged map covers the whole screen.
inline void SetFullMapFrame(ccLayer* l)
{
    l->view->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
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

ROOTTOWN03::ROOTTOWN03()
{
    int i;
    int r;
    int g;
    int b;
    ccObj* obj;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    unsigned int fogcolor;
    ccTexChunk* texc;
    townCode = 2;

    worldman->mapLayer = new ccLayer(50, 0);
    SetMapFrame(worldman->mapLayer);
    mapBaseLayer = new ccLayer(40, 0);
    SetMapFrame(mapBaseLayer);
    fullMapLayer = new ccLayer(45, 0);
    SetFullMapFrame(fullMapLayer);
    map[0] = 0;
    map[1] = 0;
    map[2] = 0;
    map[3] = 0;
    bg = 0;
    cbg[0] = 0;
    cbg[1] = 0;
    cbg[2] = 0;

    mapw = 140;
    maph = 256;
    stepw = 1.02f;
    steph = 1.013f;

    if (saveData->crisis) {
        ccs = ccStream::GetCCSAdrs("town03d");
    }
    else {
        ccs = ccStream::GetCCSAdrs("town03");
    }

    town03Ship = new AIRSHIP(ccs);
    r = 12;
    g = 20;
    b = 20;

    fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(3000.0f, 15000.0f, 0.0f, 85.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);

    for (i = 0; i < std::ssize(RT_MODELTABLE03); i++) {
        modelArray.push_back(new STATICMODEL(ccs, &RT_MODELTABLE03[i]));
    }

    bg2[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3bac1"));
    bg2[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3bac2"));
    bg2[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3mou1"));
    bg2[3] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3mou2"));
    bg2[0]->SetFogSw(0);
    bg2[1]->SetFogSw(0);
    bg2[2]->SetFogSw(0);
    bg2[3]->SetFogSw(0);

    if (saveData->crisis) {
        cbg[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3dat1_1"));
        cbg[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3dat1_2"));
        cbg[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_sr3dat1_3"));
        cbg[0]->SetFogSw(0);
        cbg[1]->SetFogSw(0);
        cbg[2]->SetFogSw(0);
    }

    if (saveData->crisis) {
        map[0] = new ccMask(0x80, 0x20);
#ifdef PC_PORT
        // The map picture on the minimap's own layer, as the Infection towns have it: the port's
        // widescreen and HUD layout place that view; mapBaseLayer's, laid out apart, cut it in half
        map[0]->layer = worldman->mapLayer;
#else
        map[0]->layer = mapBaseLayer;
#endif
        map[0]->SetTex("town03d", "TEX_sr3map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town03d", "TEX_sr3map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town03d", "TEX_sr3map1", 1);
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
        map[0]->SetTex("town03", "TEX_sr3map1", 1);
        map[1] = new ccMask(0x80, 0x20);
        map[1]->layer = fontLayer;
        map[1]->SetTex("town03", "TEX_sr3map1", 1);
        map[3] = new ccMask(0x80, 0x20);
        map[3]->layer = fullMapLayer;
        map[3]->SetTex("town03", "TEX_sr3map1", 1);
    }
    map[2] = new ccMask(6, 6);
    map[2]->layer = worldman->mapLayer;
    map[2]->SetTex("xallow0", "TEX_xallow0", 1);

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr3bac1a", 0), 0);
    GetSubst(lgtAnm, town03Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(town03Light); i++) {
        switch (town03Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, town03Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList.push_back(dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, town03Light[i].lightName);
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

    waterAnm[0] = new ccAnm;
    waterAnm[0]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr3wat1a", 0), 0);
    waterAnm[0]->SetFogSw(0);
    obj = (ccObj*)waterAnm[0]->GetSubstAdrsF("OBJ_sr3wat00", 0);
    obj->Duplicate(0x2008);

    waterAnm[1] = new ccAnm;
    waterAnm[1]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr3wat1a", 0), 0);
    waterAnm[1]->SetFogSw(0);
    obj = (ccObj*)waterAnm[1]->GetSubstAdrsF("OBJ_sr3wat00", 0);
    obj->Duplicate(0x2000);

    waterAnm[2] = new ccAnm;
    waterAnm[2]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sr3wat1a", 0), 0);
    waterAnm[2]->SetFogSw(0);
    obj = (ccObj*)waterAnm[2]->GetSubstAdrsF("OBJ_sr3wat00", 0);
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
    obj = (ccObj*)waterAnm[0]->GetSubstAdrsF("OBJ_sr3wat00", 0);
    ChangeTexOf(obj, texChunk, 0);
}

static ccObj* GetWaterObj(ccAnm* a)
{
    return (ccObj*)a->GetSubstAdrsF("OBJ_sr3wat00", 0);
}

ROOTTOWN03::~ROOTTOWN03()
{
    int i;

    delete bg2[0];
    delete bg2[1];
    delete bg2[2];
    delete bg2[3];

    for (i = 0; i < std::ssize(waterAnm); i++) {
        delete waterAnm[i];
    }
    delete mapBaseLayer;
    delete fullMapLayer;

    delete texChunk;
    delete town03Ship;
}

void ROOTTOWN03::DrawBG()
{
    static float v[2] = { 0.0f, 0.0f };
    int i;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccMaterial* mat;

    float dt = PC_DtScale();
    v[0] += 0.001f * dt;
    v[1] += 0.002f * dt;

    if (v[0] > 1.0f) {
        v[0] = PC_WrapUV(v[0]);
    }
    if (v[1] > 1.0f) {
        v[1] = PC_WrapUV(v[1]);
    }

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    for (i = 0; i < 4; i++) {
        ccLayer::active = worldman->bgLayer[i];
        bg2[i]->SetMatrix_PosRotZYX(pos, rot);
        bg2[i]->Draw();
    }

    if (saveData->crisis) {
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr3dat1_2", 0);
        mat->u = Ftoi12(v[1]) - mat->chunk->cropU;
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sr3dat1_3", 0);
        mat->u = Ftoi12(v[1]) - mat->chunk->cropU;
        mat->v = Ftoi12(v[1]) - mat->chunk->cropV;

        ccLayer::active = worldman->bgLayer[4];
        cbg[0]->SetMatrix_PosRotZYX(pos, rot);
        cbg[0]->Draw();
        ccLayer::active = worldman->bgLayer[5];
        cbg[1]->SetMatrix_PosRotZYX(pos, rot);
        cbg[1]->Draw();
        ccLayer::active = worldman->bgLayer[6];
        cbg[2]->SetMatrix_PosRotZYX(pos, rot);
        cbg[2]->Draw();
    }
}

ICONPOS RT03ICONPOS[6] = {
    { 86, 160, 231, 120, -1, -1, -1, -1, 128 }, { 112, 98, 231, 96, -1, -1, -1, -1, 128 }, { 49, 74, 231, 48, -1, -1, -1, -1, 128 },
    { 49, 181, 231, 24, -1, -1, -1, -1, 128 },  { 86, 49, 231, 72, -1, -1, -1, -1, 128 },  { 11, 98, 231, 0, -1, -1, -1, -1, 128 },
};

void ROOTTOWN03::DrawObj()
{
    int i;

    objTexGrp->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE03); i++) {
        if (modelArray[i]->type == 2) {
            modelArray[i]->Draw();
        }
    }

    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN03::DrawObj2()
{
    int i;

    objTexGrp2->LockBlt();

    for (i = 0; i < std::ssize(RT_MODELTABLE03); i++) {
        if (modelArray[i]->type == 3) {
            modelArray[i]->Draw();
        }
    }

    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);
}

void ROOTTOWN03::DrawFloor()
{
    floorTexGrp->LockBlt();
    modelArray[0]->Draw();
    modelArray[1]->Draw();
    modelArray[2]->Draw();
    modelArray[3]->Draw();

    modelArray[4]->Draw();
    modelArray[5]->Draw();
    modelArray[6]->Draw();
    modelArray[7]->Draw();

    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
}

static inline void AddIconAlpha(ICONPOS* icon, int change)
{
    icon->alpha += change;
}

#ifdef PC_PORT
void PC_UiMapBegin(int kind); // port/game/ui_map.cpp: UI mods' game.map
void PC_UiMapKite(float x, float y, float sx, float sy);
void PC_UiMapIcon(int kind, float x, float y, int index, const char* name, const float* pos, int faded);
void PC_UiMapRoom(float x, float y);
#endif
void ROOTTOWN03::DrawMap()
{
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
    float fy;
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
    x += 16.0f;

    y = -1.0f * pos[1];
    y /= 100.0f;
    y *= steph;
    y += 46.0f;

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

    // During a Grunty race the map shows its checkpoint flags, fading
    // them out at the top and bottom edges of the map window.
    map[3]->SetCenter(0.0f, 0.0f);
    if (ccCheckGusoRace()) {
        for (i = 0; i < std::ssize(raceFlag); i++) {
            if (raceFlag[i]) {
                sceVu0CopyVector(fpos, raceFlag[i]->pos);
                fx = (int)((int)(fpos[0] / 100.0f) * stepw);
                fy = (int)((int)((int)(-1.0f * fpos[1]) / 100.0f) * steph) + 46;
                if (24.0f + (80.0f + (mapY + fy) - cy - addy) > mapY) {
                    fz = 24.0f + (80.0f + (mapY + fy) - cy - addy);
                    if (fz < 196.0f) {
                        map[3]->SetTexPos(0xE8, i * 24 + 0x90, 1);
                        map[3]->SetDrawSize(24.0f, 24.0f);
                        map[3]->SetTexelSize(24, 24);
                        map[3]->SetPos(12.0f + (mapX + 80.0f + (fx + 16) - 24.0f), fz - 12.0f);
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

    // The race hides the facility icons, keeping only their fades.
    map[1]->SetCenter(0.0f, 0.0f);
    for (i = 0; i < std::ssize(RT03ICONPOS); i++) {
        if (cy + addy < RT03ICONPOS[i].y) {
            map[1]->SetTexPos(0xA4, 0, 1);
            map[1]->SetTexelSize(54, 59);
            map[0]->SetCenter(-27.0f, -29.0f);
            map[1]->SetDrawSize(54.0f, 59.0f);

            if (!ccCheckGusoRace()) {
                if (i == 3) {
                    map[1]->SetDrawSize(54.0f, 59.0f);
                    map[1]->ctrl |= 0x20;
                    map[1]->ctrl |= 0x40;
                }
                else {
                    map[1]->ctrl &= ~0x20;
                    map[1]->ctrl &= ~0x40;
                }
            }

            if (RT03ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(mapX + RT03ICONPOS[i].x, mapY + RT03ICONPOS[i].y - cy - addy - iconH);
                RT03ICONPOS[i].tmpx = (int)(mapX + RT03ICONPOS[i].x);
#ifdef PC_PORT
                PC_UiMapIcon(5, RT03ICONPOS[i].x, RT03ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
                RT03ICONPOS[i].tmpy = (int)(mapY + RT03ICONPOS[i].y - cy - addy - iconH);
            }
            else {
#ifdef PC_PORT
                PC_UiMapIcon(5, RT03ICONPOS[i].x, RT03ICONPOS[i].y - cy - addy, i, 0, 0, 0); // (the bubble's point, on the map: drawn at mapX, mapY on the screen)
#endif
                map[1]->SetPos(6.0f + (mapX + RT03ICONPOS[i].x) - iconW, mapY + RT03ICONPOS[i].y - cy - addy - iconH);
                RT03ICONPOS[i].tmpx = (int)(6.0f + (mapX + RT03ICONPOS[i].x) - iconW);
                RT03ICONPOS[i].tmpy = (int)(mapY + RT03ICONPOS[i].y - cy - addy - iconH);
                if (!ccCheckGusoRace()) {
                    map[1]->ctrl |= 0x20;
                }
            }
            if (!ccCheckGusoRace()) {
                map[1]->SetAlpha(RT03ICONPOS[i].alpha);
                map[1]->MakePacket(0, 1);
                map[1]->ctrl &= ~0x20;
            }

            if (!ccCheckGusoRace()) {
                map[1]->SetTexPos(RT03ICONPOS[i].u, RT03ICONPOS[i].v, 1);
                map[1]->SetDrawSize(25.0f, 24.0f);
                map[1]->SetTexelSize(25, 24);
                map[1]->ctrl &= ~0x20;
                map[1]->ctrl &= ~0x40;
            }
            if (RT03ICONPOS[i].x > mapw / 2) {
                map[1]->SetPos(15.0f + (mapX + RT03ICONPOS[i].x), 14.0f + (mapY + RT03ICONPOS[i].y - cy - addy - iconH));
                RT03ICONPOS[i].tmpx2 = (int)(15.0f + (mapX + RT03ICONPOS[i].x));
                RT03ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT03ICONPOS[i].y - cy - addy - iconH));
            }
            else {
                if (i == 3) {
                    map[1]->SetPos(6.0f + (15.0f + (mapX + RT03ICONPOS[i].x) - iconW), 6.0f + (14.0f + (mapY + RT03ICONPOS[i].y - cy - addy - iconH)));
                }
                else {
                    map[1]->SetPos(6.0f + (15.0f + (mapX + RT03ICONPOS[i].x) - iconW), 14.0f + (mapY + RT03ICONPOS[i].y - cy - addy - iconH));
                }
                RT03ICONPOS[i].tmpx2 = (int)(6.0f + (15.0f + (mapX + RT03ICONPOS[i].x) - iconW));
                RT03ICONPOS[i].tmpy2 = (int)(14.0f + (mapY + RT03ICONPOS[i].y - cy - addy - iconH));
            }
            if (!ccCheckGusoRace()) {
                map[1]->SetAlpha(RT03ICONPOS[i].alpha);
                map[1]->MakePacket(0, 1);
            }

            if (PC_IsFixedTick() && RT03ICONPOS[i].alpha != 128) {
                AddIconAlpha(&RT03ICONPOS[i], 4);
                if (RT03ICONPOS[i].alpha > 128) {
                    RT03ICONPOS[i].alpha = 128;
                }
            }
        }
        else {
            if (RT03ICONPOS[i].alpha != 0 && RT03ICONPOS[i].tmpx != -1) {
                if (!ccCheckGusoRace()) {
                    map[1]->SetTexPos(0xA4, 0, 1);
                    map[1]->SetTexelSize(54, 59);
                    map[1]->SetDrawSize(54.0f, 59.0f);
                    map[1]->SetDrawPos(RT03ICONPOS[i].tmpx, RT03ICONPOS[i].tmpy);
                    map[1]->SetAlpha(RT03ICONPOS[i].alpha);
                    if (RT03ICONPOS[i].x > mapw / 2) {
                        map[1]->ctrl &= ~0x20;
                    }
                    else {
                        map[1]->ctrl |= 0x20;
                    }
                    map[1]->MakePacket(0, 1);
                    map[1]->ctrl &= ~0x20;
                }

                if (!ccCheckGusoRace()) {
                    map[1]->SetTexPos(RT03ICONPOS[i].u, RT03ICONPOS[i].v, 1);
                    map[1]->SetDrawSize(25.0f, 24.0f);
                    map[1]->SetTexelSize(25, 24);
                    map[1]->SetDrawPos(RT03ICONPOS[i].tmpx2, RT03ICONPOS[i].tmpy2);
                    map[1]->SetAlpha(RT03ICONPOS[i].alpha);
                    map[1]->MakePacket(0, 1);
                }

                if (PC_IsFixedTick()) {
                    AddIconAlpha(&RT03ICONPOS[i], -4);
                    if (RT03ICONPOS[i].alpha < 0) {
                        RT03ICONPOS[i].alpha = 0;
                    }
                }
            }
            else {
                RT03ICONPOS[i].alpha = 0;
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

void ROOTTOWN03::Draw()
{
    ccObj* obj;
    static float u = 0.0f;
    int i;
    sceVu0FVECTOR camPos;

    worldman->SetActiveLayer(1);

    cameraGetPos(camPos, camID);

    worldman->SetActiveLayer(3);
    obj = GetWaterObj(waterAnm[0]);
    waterUVModifi2(obj, camPos, 32000.0f);

    worldman->SetActiveLayer(1);
    waterAnm[0]->AnimateForward();
    waterAnm[0]->Draw();

    worldman->objLayer->MakePacketDrawBuffTrans(texChunk);

    town03Ship->Move();
    town03Ship->ship[0]->Draw();

    DrawBG();
    worldman->SetActiveLayer(2);
    DrawObj2();
    DrawObj();
    DrawFloor();

    modelArray[29]->DrawWithOutFog();
    modelArray[30]->DrawWithOutFog();
    modelArray[31]->DrawWithOutFog();
    modelArray[32]->DrawWithOutFog();
    modelArray[33]->DrawWithOutFog();

    for (i = 0; i < std::ssize(RT_MODELTABLE03); i++) {
        if (modelArray[i]->type == 0) {
            if (i < 29) {
                modelArray[i]->DrawWithOutFog();
            }
        }
    }

#ifdef PC_PORT
    PC_HudBegin(1); // the HUD scale option: icons drawn over the map in the font layer follow it
#endif
    DrawMap();

#ifdef PC_PORT
    PC_HudEnd();
#endif
    u += 0.005f * PC_DtScale();
    if (u >= 1.0f) {
        u = PC_WrapUV(u);
    }

    worldman->SetActiveLayer(0);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/town03_registry.inc" // (the asset tools' text and tables)
#endif
