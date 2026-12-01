#include "eetypes.h"
#include "source/eventarea.h"
#include "source/calc.h"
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

#include "source/areabk0.h"
#include "source/vector.h"
#include <iterator>

STATIC_MODEL_INFO EA_MODELTABLEB8[1] = {
    { 1, "MDL_se1_6flo1", 0, 0, 100000.0f },
};

STATIC_OBJ_INFO EA_OBJTABLEB8[1] = {
    { 2, 0, "ANM_se1_6ob1a", 0, 0, 100000.0f },
};

LIGHT_INFO eventareaB8Light[1] = {
    { 0, "LGT_se1_6lig1" },
};

static const char* rockname[6] = {
    "CMP_se1_6ro1", "CMP_se1_6ro2", "CMP_se1_6ro3", "CMP_se1_6ro4", "CMP_se1_6ro5", "CMP_se1_6ro6",
};

// Occupancy grid
static char floatRockPos[10][10];

static void SetFloatRockParam(FLOATROCK* rock);

static void SetFloatRockParam(FLOATROCK* rock)
{
    int i;
    int j;
    rock->cnt = 0;
    rock->rot = 0;

    rock->life = fieldrand(150) + 90;
    rock->speed = fieldrand(20) + 5;

    switch (worldman->eventAreaNumber) {
    case 10:
    case 11:
    case 12:
        for (j = 0; j < 6; j++) {
            for (i = 0; i < 6; i++) {
                floatRockPos[i + 2][j + 2] = 1;
            }
        }

        rock->pos[0] = fieldrand(2000) + 6000;
        rock->pos[1] = fieldrand(2000) + 6000;
        break;

    default:
        for (j = 0; j < 4; j++) {
            for (i = 0; i < 4; i++) {
                floatRockPos[i + 3][j + 3] = 1;
            }
        }

        rock->pos[0] = fieldrand(6000) + 2000;
        rock->pos[1] = fieldrand(6000) + 2000;
        break;
    }

    if (fieldrand(100) > 50) {
        rock->pos[0] *= -1.0f;
    }
    if (fieldrand(100) > 50) {
        rock->pos[1] *= -1.0f;
    }

    rock->pos[2] = fieldrand(7400) + 600;
    rock->pos[3] = 1.0f;
    do {
        rock->x = ccRand();
        rock->y = ccRand();
        rock->x %= 10;
        rock->y %= 10;
    } while (floatRockPos[rock->x][rock->y] == 1);

    floatRockPos[rock->x][rock->y] = 1;

    rock->pos[0] = rock->x;
    rock->pos[0] -= 5.0f;
    if (worldman->eventAreaNumber == 10) {
        rock->pos[0] = 1500.0f * rock->pos[0];
    }
    else {
        rock->pos[0] = 800.0f * rock->pos[0];
    }
    rock->pos[1] = rock->y;
    rock->pos[1] -= 5.0f;
    if (worldman->eventAreaNumber == 10) {
        rock->pos[1] = 1500.0f * rock->pos[1];
    }
    else {
        rock->pos[1] = 800.0f * rock->pos[1];
    }

    i = fieldrand(15);

    rock->dirc = i / 1000.0f;
    if (fieldrand(100) > 50) {
        rock->dirc *= -1.0f;
    }
}

EVENTAREAB8::EVENTAREAB8()
{
    int i;
    int j;
    int r;
    int g;
    int b;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    unsigned int fogcolor;
    ccDummyPosRotChunk* dmy;
    sceVu0FVECTOR pos2;
    ccCoord* coord = nullptr;
    for (j = 0; j < 10; ++j) {
        for (i = 0; i < 10; ++i) {
            floatRockPos[i][j] = 0;
        }
    }

    ccs = ccStream::GetCCSAdrs("se1_6");

    if (game->field == 12) {
        bodyccs = ccStream::GetCCSAdrs("se4_9");
    }

    r = 0;
    g = 0;
    b = 0;
    fogcolor = r | (g << 8) | (b << 16);

    cc3d->SetFog(6000.0f, 20000.0f, 0.0f, 90.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);
    for (i = 0; i < 5; i++) {
        bg[i] = 0;
    }

    modelNum = 1;
    anmNum = 1;

    for (i = 0; i < modelNum; i++) {
        modelArray.push_back(new STATICMODEL(ccs, &EA_MODELTABLEB8[i]));
    }
    for (i = 0; i < anmNum; i++) {
        anmArray.push_back(new STATICOBJECT(ccs, &EA_OBJTABLEB8[i], 1));
    }

    if (game->field != 12) {
        anmArray[0]->anm->HitEnable();
        anmArray[0]->anm->SetHitMatrix();
    }

    bg[0] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_se1_6bac1"));
    bg[0]->SetFogSw(0);
    bg[1] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_se1_6clo1_1"));
    bg[1]->SetFogSw(0);
    bg[2] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_se1_6clo1_2"));
    bg[2]->SetFogSw(0);
    bg[3] = new ccClump((ccClumpChunk*)GetChunk(ccs, "CMP_se1_6moo1"));
    bg[3]->SetFogSw(0);

    discAnm = new ccAnm;

    switch (game->field) {
    case 9:
        discCnt = 2;
        discAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se2_4_1_c", 0), 0);
        break;
    case 10:
        discCnt = 0;
        discAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se3_3_1_c", 0), 0);
        break;
    case 11:
        discCnt = 0;
        discAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se4_4_1_c", 0), 0);
        break;
    }

    move = 1;
    discAnm->AnimateForward();

    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se1_6bg1a", 0), 0);
    GetSubst(lgtAnm, eventareaB8Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lightList.clear();

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < std::ssize(eventareaB8Light); i++) {
        switch (eventareaB8Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventareaB8Light[i].lightName);
            cc3d->lightGrp.AddGrp((ccLight*)dist);
            worldman->SetLightDirection(dist);
            lightList.push_back((ccLight*)dist);
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventareaB8Light[i].lightName);
            cc3d->lightGrp.AddGrp((ccLight*)omni);
            lightList.push_back((ccLight*)omni);
            lightNum++;
            break;
        }
    }

    bgTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_bg", 0);
    objTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj", 0);
    floorTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_floor", 0);

    if (game->field != 12) {
        dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_marker01", 0);
    }
    else {
        dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_marker01", 0);
        sceVu0CopyVector(pos2, dmy->pos);
        pos2[0] = 82.0f;
        pos2[1] = -11122.0f;
        pos2[2] = 910.0f;
        pos2[3] = 3.1415927f;
    }

    sceVu0CopyVector(discPos, dmy->pos);

    if (game->field != 12) {
        worldman->SetTransMode(1);
    }

    switch (game->field) {
    case 9:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera2_4", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy2_4", 0);

        if (game->GetFieldPrev() == game->GetField()) {
            discAnm->_AnimateFrame(0x1A300);
            discAnm->AnimateForward();
        }

        break;
    case 10:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera3_3", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy3_3", 0);
        break;
    case 11:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera4_4", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy4_4", 0);

        if (game->GetFieldPrev() == game->GetField()) {
            discAnm->_AnimateFrame(0x92300);
            discAnm->AnimateForward();
        }
        break;
    }

    for (i = 0; i < std::ssize(body); i++) {
        body[i] = 0;
    }
    bodyanm = 0;

    if (game->field != 12) {
        coord->GetWorldPos(pos);
        sceVu0AddVector(pos, pos, discPos);
        worldman->SetStartPos(pos);
    }
    else {
        worldman->SetStartPos(pos2);

        body[0] = new ccClump((ccClumpChunk*)GetChunk(bodyccs, "CMP_hit01"));
        body[1] = new ccClump((ccClumpChunk*)GetChunk(bodyccs, "CMP_hit02"));
        body[2] = new ccClump((ccClumpChunk*)GetChunk(bodyccs, "CMP_hit03"));

        pos2[0] = -1587.0f;
        pos2[1] = -9111.0f;
        pos2[2] = 0.0f;
        body[0]->SetTransMatrix(pos2);

        pos2[0] = -2919.8f;
        pos2[1] = -6224.6f;
        pos2[2] = 0.0f;
        body[1]->SetTransMatrix(pos2);

        pos2[0] = -390.7f;
        pos2[1] = -3812.4f;
        pos2[2] = 0.0f;
        body[2]->SetTransMatrix(pos2);

        body[0]->HitDisable();
        body[1]->HitDisable();
        body[2]->HitDisable();
        body[0]->HitEnable();
        body[1]->HitEnable();
        body[2]->HitEnable();

        body[0]->SetHitMatrix(body[0]->matrix);
        body[1]->SetHitMatrix(body[1]->matrix);
        body[2]->SetHitMatrix(body[2]->matrix);

        bodyanm = new ccAnm;
        bodyanm->SetAnm(bodyccs, "ANM_se4_7_1a", 0);
        bodyanm->HitEnable();
    }

    for (i = 0; i < std::ssize(rock); i++) {
        SetFloatRockParam(&rock[i]);
        rock[i].rock = new ccClump((ccClumpChunk*)GetChunk(ccs, rockname[fieldrand(6)]));
    }

    effccs = ccStream::GetCCSAdrs("town_z");

    for (i = 0; i < std::ssize(cloud); i++) {
        cloud[i] = 0;
    }
    for (i = 0; i < std::ssize(cloud); i++) {
        cloud[i] = new CLOUD;
        cloud[i]->Init(effccs, 1);
    }

    if (game->field != 12) {
        sceVu0FVECTOR diff = { 0.0f, 0.0f, 0.0f, 0.0f };
        worldman->SetTransCenter(pos);
        worldman->SetTransDiff(diff);
        sceVu0CopyVector(discPrevPos, pos);
    }
}

EVENTAREAB8::~EVENTAREAB8()
{
    int i;
    worldman->SetTransMode(0);
    delete discAnm;
    for (i = 0; i < std::ssize(rock); i++) {
        delete rock[i].rock;
    }
    for (i = 0; i < std::ssize(cloud); i++) {
        delete cloud[i];
    }

    for (i = 0; i < std::ssize(body); i++) {
        delete body[i];
    }
    delete bodyanm;
}

void EVENTAREAB8::DrawBG()
{
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    static float v = 1.0f;
    ccMaterial* mat;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    // Scroll the cloud texture outside the final field.
    if (game->field != 12) {
        v -= 0.003f;
        if (v < 0.0f) {
            v = 1.0f;
        }
        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_se1_6clo1", 0);
        mat->v = Ftoi12(v) - mat->chunk->cropV;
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
    ccLayer::active = worldman->bgLayer[3];
    bg[3]->SetMatrix_PosRotZYX(pos, rot);

    bg[3]->Draw();
}

void EVENTAREAB8::DrawObj()
{
    int i;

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
}

void EVENTAREAB8::DrawObj2()
{
}

void EVENTAREAB8::DrawFloor()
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

void EVENTAREAB8::Move()
{
    if (game->field != 9) {
        discCnt++;
        if (game->field == 10) {
            if (discCnt == 3) {
                discCnt = 2;
            }
        }
        if (game->field == 11) {
            if (discCnt == 4) {
                discCnt = 3;
            }
        }
    }
}

int EVENTAREAB8::IsMove()
{
    return move;
}

void EVENTAREAB8::HitDisable(int num)
{
    if (game->field == 12) {
        switch (num) {
        case 0:
        case 1:
        case 2:
            body[num]->HitDisable();
            break;
        }
    }
}

void EVENTAREAB8::HitEnable(int num)
{
    if (game->field == 12) {
        switch (num) {
        case 0:
        case 1:
        case 2:
            body[num]->HitEnable();
            break;
        }
    }
}

// While the world manager carries the field, the disc animation and
// its position advance here as well.
void EVENTAREAB8::UpdateDisc()
{
    sceVu0FVECTOR pos;
    ccCoord* coord = nullptr;
    int flg;

    move = 1;

    switch (game->field) {
    case 9:
        flg = discAnm->AnimateForward();
        if (flg == 1) {
            move = 0;
        }
        break;
    case 10:
        switch (discCnt) {
        case 0:
            if (discAnm->frameNow < 420) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 1:
            if (discAnm->frameNow < 800) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 2:
            flg = discAnm->AnimateForward();
            if (flg == 1) {
                move = 0;
            }
            break;
        }
        break;
    case 11:
        switch (discCnt) {
        case 0:
            if (discAnm->frameNow < 400) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 1:
            if (discAnm->frameNow < 1270) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 2:
            if (discAnm->frameNow < 2340) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 3:
            flg = discAnm->AnimateForward();
            if (flg == 1) {
                move = 0;
            }
            break;
        }
        break;
    }

    switch (game->field) {
    case 9:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera2_4", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy2_4", 0);
        break;
    case 10:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera3_3", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy3_3", 0);
        break;
    case 11:
        cam = (ccCam*)discAnm->GetSubstAdrsF("CAM_camera4_4", 0);
        coord = (ccCoord*)discAnm->GetSubstAdrsF("OBJ_dummy4_4", 0);
        break;
    }

    if (game->field != 12) {
        coord->GetWorldPos(pos);
        sceVu0AddVector(pos, pos, discPos);
        pos[3] = 1.0f;
        anmArray[0]->SetPos(discPrevPos);
        anmArray[0]->anm->SetHitMatrix();
        worldman->SetTransCenter(discPrevPos);
        sceVu0CopyVector(discPrevPos, pos);
    }
}

void EVENTAREAB8::Draw()
{
    int flg;

    if (game->field != 12) {
        DrawBG();
        worldman->SetActiveLayer(3);
        DrawObj();
    }
    worldman->SetActiveLayer(1);
    if (game->field != 12) {
        if (game->field != 11) {
            DrawRock();
        }
        DrawFloor();
    }

    move = 1;

    switch (game->field) {
    case 9:
        flg = discAnm->AnimateForward();
        if (flg == 1) {
            move = 0;
        }
        break;
    case 10:
        switch (discCnt) {
        case 0:
            if (discAnm->frameNow < 420) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 1:
            if (discAnm->frameNow < 800) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 2:
            flg = discAnm->AnimateForward();
            if (flg == 1) {
                move = 0;
            }
            break;
        }
        break;
    case 11:
        switch (discCnt) {
        case 0:
            if (discAnm->frameNow < 400) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 1:
            if (discAnm->frameNow < 1270) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 2:
            if (discAnm->frameNow < 2340) {
                discAnm->AnimateForward();
            }
            else {
                move = 0;
            }
            break;
        case 3:
            flg = discAnm->AnimateForward();
            if (flg == 1) {
                move = 0;
            }
            break;
        }
        break;
    }

    if (game->field == 12) {
        bodyanm->AnimateForward();
        bodyanm->Draw();

        worldman->SetActiveLayer(1);

        body[0]->Draw();
        body[1]->Draw();
        body[2]->Draw();
    }

    if (worldman->GetTransMode() == 1) {
        ((EVENTAREAB8*)worldman->eventmap)->UpdateDisc();
    }
}

void EVENTAREAB8::DrawRock()
{
    int i;
    float t;
    sceVu0FVECTOR r = { 0.0f, 0.0f, 0.0f, 1.0f };

    for (i = 0; i < std::ssize(rock); i++) {
        if (rock[i].cnt != 40) {
            rock[i].cnt += PC_IsFixedTick();
            t = rock[i].cnt;
            t *= 0.025f;
            rock[i].rock->SetTransparency(t);
        }
        if (rock[i].life < 40) {
            t = rock[i].life;
            t *= 0.025f;
            rock[i].rock->SetTransparency(t);
        }

        ccRotate(rock[i].rot, rock[i].dirc * PC_DtScale());
        r[0] = rock[i].rot;
        rock[i].pos[2] += rock[i].speed * PC_DtScale();
        rock[i].life -= PC_IsFixedTick();
        if (ccCheckCameraDeg(rock[i].pos, 0x3000)) {
            rock[i].rock->SetMatrix_PosRotXYZ(rock[i].pos, r);
            rock[i].rock->Draw();
        }

        if (rock[i].life == 0) {
            floatRockPos[rock[i].x][rock[i].y] = 0;
            SetFloatRockParam(&rock[i]);
        }
    }
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/areabk0_registry.inc" // (the asset tools' text and tables)
#endif
