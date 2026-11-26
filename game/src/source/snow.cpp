// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 953 after 213
#pragma name_counter 1142 after 376
#pragma name_counter 1333 after 550
#pragma name_counter 900213 after 596
#pragma name_counter 1379 after 597
#pragma name_counter 1414 after 631
#include "source/snow.h"

#include "source/calc.h"
#include "source/camera.h"
#include "source/event.h"
#include "source/player.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "math.h"

static inline void SetTransp(ccEff* e, float t)
{
    e->transparency = t;
}

static void calcPos(float* pos, float* direc, float range, float speed)
{
    float r;
    float h;
    sceVu0FVECTOR cp;

    worldman->GetCenter(cp);

    pos[0] = fieldrand(2600);
    pos[1] = fieldrand(2600);
    pos[0] = cp[0] + (pos[0] - 1300.0f);
    pos[1] = cp[1] + (pos[1] - 1300.0f);
    h = worldman->GetHeight(pos[0], pos[1]);
    if (h < 0.0f) {
        h = 0.0f;
    }
    pos[2] = 800.0f + h;
    pos[3] = 1.0f;

    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[0] = r;
    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[1] = r;
    r = fieldrand(5) + 1;
    r = -1.0f * r;
    direc[2] = r * speed;
    direc[3] = 1.0f;

    return;
}

static void calcPos2(float* pos, float* direc, float range, float speed)
{
    float r;
    sceVu0FVECTOR cp;

    worldman->GetCenter(cp);

    pos[0] = fieldrand(2600);
    pos[1] = fieldrand(2600);
    pos[0] = cp[0] + (pos[0] - 1300.0f);
    pos[1] = cp[1] + (pos[1] - 1300.0f);
    pos[2] = worldman->GetHeight(pos[0], pos[1]);

    pos[3] = 1.0f;

    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[0] = r;
    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[1] = r;
    r = fieldrand(3) + 2;
    direc[2] = r * speed;
    direc[3] = 1.0f;

    return;
}

static void calcPos3(float* base, float* pos, float* direc, float range, float speed)
{
    float r;

    // The two position samples advance the field RNG.
    pos[0] = fieldrand(300);
    pos[1] = fieldrand(300);
    pos[0] = pos[0] - 150.0f + base[0];
    pos[1] = pos[1] - 150.0f + base[1];
    pos[2] = base[2];

    sceVu0CopyVector(pos, base);

    pos[3] = 1.0f;

    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[0] = r;
    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[1] = r;
    r = fieldrand(3) + 2;
    direc[2] = r * speed;
    direc[3] = 1.0f;

    return;
}

LENSFLARE::LENSFLARE(ccStream* ccs)
{
    int i;

    eff[0] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_2", 0), 1);
    eff[1] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_3", 0), 1);
    eff[2] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_4", 0), 1);
    eff[3] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_5", 0), 1);
    eff[4] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_6", 0), 1);
    eff[5] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sflenz_1", 0), 1);

    for (i = 0; i < 6; i++) {
        eff[i]->SetRenderState(CCRS_ZENABLE, 0);
        eff[i]->prim = eff[i]->prim & ~0x20U;
    }
}
LENSFLARE::~LENSFLARE()
{
    int i;

    for (i = 0; i < 6; i++) {
        delete eff[i];
    }
}
void LENSFLARE::Draw(ccStream* flare, char* target, int flag)
{
    int i;
    sceVu0FVECTOR cpos, crot;
    sceVu0FVECTOR lpos;
    ccDummyPosChunk* dmy;
    sceVu0FMATRIX m;
    sceVu0FVECTOR viewPos;
    sceVu0FVECTOR targetPos;
    float dist[6] = {
        0.2f, 0.3f, 0.5f, 0.55f, 0.75f, 0.8f,
    };


    if (eventMng->puppetShow == 1) {
        return;
    }

    cameraGetPos(cpos, camID);
    if (ccCheckCameraDeg(cpos, 0x3000) || !flag) {
        dmy = (ccDummyPosChunk*)GetChunk(flare, target);

        if (!flag && !ccCheckCameraDeg(dmy->pos, 0x3000)) {
            return;
        }

        for (i = 0; i < 6; i++) {
            sceVu0CopyVector(lpos, dmy->pos);

            if (flag) {
                ccTransPosP2W(lpos, lpos);
            }
            cameraGetPos(cpos, camID);
            if (checkCameraType() == 1) {
                cameraGetRot2(crot, 1);
            }
            else {
                cameraGetRot(crot, 1);
            }




            cameraGetView(viewPos, camID);
            viewPos[0] = 0.0f;
            viewPos[1] = -2500.0f;
            viewPos[2] = 0.0f;

            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, crot);
            sceVu0ApplyMatrix(viewPos, m, viewPos);
            sceVu0AddVector(viewPos, viewPos, cpos);
            viewPos[2] += 500.0f;

            sceVu0SubVector(targetPos, lpos, viewPos);
            targetPos[0] *= -0.2f;
            targetPos[1] *= -0.2f;
            targetPos[2] = 0.0f;

            sceVu0AddVector(targetPos, targetPos, viewPos);
            targetPos[2] = -200.0f;

            sceVu0SubVector(cpos, targetPos, lpos);
            sceVu0ScaleVector(cpos, cpos, dist[i]);
            sceVu0AddVector(cpos, cpos, lpos);
            if (flag) {
                ccTransPosW2P(lpos, cpos);
                ccTransPosP2W(cpos, lpos);
            }
            eff[i]->Draw(cpos, 0);
        }
    }
}

SNOW::SNOW(ccStream* ccs, int tp)
{
    int rd;
    float r;
    type = tp;



    switch (type) {
    case 0:
        range = 50.0f;
        speed = 2.0f;
        break;
    case 1:
        range = 360.0f;
        speed = 9.6f;

        range = 200.0f;
        speed = 4.0f;


        break;
    case 2:
    case 3:
        range = 15.0f;
        speed = 1.0f;
        cnt = fieldrand(10) + 3;
        life = fieldrand(50) + 10;
        break;
    }






    if (type == 0 || type == 1) {
        r = fieldrand(100);
        if (worldman->GetFieldType() == 5) {
            if (r < 25.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfg8sno1", 0), 1);
            }
            else if (r < 50.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfg8sno2", 0), 1);
            }
            else if (r < 75.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfg8sno3", 0), 1);
            }
            else {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfg8sno4", 0), 1);
            }
        }
        else {
            if (r < 25.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfh8sno1", 0), 1);
            }
            else if (r < 50.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfh8sno2", 0), 1);
            }
            else if (r < 75.0f) {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfh8sno3", 0), 1);
            }
            else {
                eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfh8sno4", 0), 1);
            }
        }

        calcPos(pos, direc, range, speed);
        rd = fieldrand(800);
        if (worldman->GetHeight(pos[0], pos[1] != -500.0f)) {
            pos[2] = rd + worldman->GetHeight(pos[0], pos[1]);
        }
        else {
            pos[2] = rd;
        }

        if (type == 1) {
            rd = fieldrand(40);


            direc[2] = -(rd + 10);
        }
    }
    else {
        if (type == 3) {
            eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_o_spark_s0_", 0), 1);
        }
        else {
            eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfa8fir1", 0), 1);
        }
        eff->scaleX = 0.5f;
        eff->scaleY = 0.5f;
        calcPos2(pos, direc, range, speed);
    }

    eff->prim = eff->prim & ~0x20U;
}

SNOW::SNOW(ccStream* ccs, float* base)
{

    type = 3;


    range = 15.0f;
    speed = 1.0f;
    cnt = fieldrand(10) + 3;
    life = fieldrand(50) + 10;

    sceVu0CopyVector(basePos, base);
    eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_o_spark_s0_", 0), 1);
    eff->scaleX = 0.5f;
    eff->scaleY = 0.5f;
    calcPos3(basePos, pos, direc, range, speed);

    eff->prim = eff->prim & ~0x20U;
}

SNOW::~SNOW()
{
    delete eff;
}

// v0 += v1 * s
static inline void PcAddScaledVector(sceVu0FVECTOR v0, sceVu0FVECTOR v1, float s)
{
    sceVu0FVECTOR t;

    sceVu0ScaleVector(t, v1, s);
    sceVu0AddVector(v0, v0, t);
}

void SNOW::Move()
{
    int rd;
    float r;
    sceVu0FVECTOR lp;

    PcAddScaledVector(pos, direc, PC_DtScale());
    pos[3] = 1.0f;
    if (type != 3) {
        ccTransPosW2P(lp, pos);
    }

    if (type != 3) {
        if (lp[0] > 1300.0f) {
            lp[0] -= 2600.0f;
            ccTransPosP2W(pos, lp);
        }
        if (lp[0] < -1300.0f) {
            lp[0] += 2600.0f;
            ccTransPosP2W(pos, lp);
        }
        if (lp[1] > 1300.0f) {
            lp[1] -= 2600.0f;
            ccTransPosP2W(pos, lp);
        }
        if (lp[1] < -1300.0f) {
            lp[1] += 2600.0f;
            ccTransPosP2W(pos, lp);
        }
    }

    if (type != 3) {
        ccTransPosP2W(eff->pos, lp);
    }
    else {
        sceVu0CopyVector(eff->pos, pos);
    }

    if (type == 0 || type == 1) {
        if (pos[2] < 0.0f) {
            calcPos(pos, direc, range, speed);

            if (type == 1) {
                rd = fieldrand(40);


                direc[2] = -(rd + 10);
            }
        }
    }
    else if (PC_IsFixedTick()) {
        life--;
        cnt--;
        if (cnt == 0) {
            cnt = fieldrand(10) + 3;

            r = fieldrand((int)range);
            r = (r - range / 2.0f) / 10.0f;
            direc[0] = r;
            r = fieldrand((int)range);
            r = (r - range / 2.0f) / 10.0f;
            direc[1] = r;
        }

        if (life == 0) {
            if (type == 3) {
                calcPos3(basePos, pos, direc, range, speed);
            }
            else {
                calcPos2(pos, direc, range, speed);
            }
            if (type != 3) {
                ccTransPosW2P(lp, pos);
            }
            if (type != 3) {
                ccTransPosP2W(eff->pos, lp);
            }
            else {
                sceVu0CopyVector(eff->pos, pos);
            }
            life = fieldrand(60) + 20;
        }
    }
}

void SNOW::Draw()
{

    if (type == 2 || type == 3) {
        if (life <= 31) {


            eff->transparency = life / 100.0f;
        }
        else {
            SetTransp(eff, 1.0f);
        }
    }

    eff->Draw(0);
}

CLOUD::CLOUD()
{
}

CLOUD::~CLOUD()
{
    delete eff;
}

// Quantize to a 16-bit angle; the pointer keeps it in memory
static inline float CloudRad(float deg)
{
    signed short t;
    signed short* p;

    p = &t;
    *p = 182.04445f * deg;
    return 9.58738e-05f * *p;
}

void CLOUD::SetPos()
{
    int p;
    sceVu0FVECTOR ppos;

    eff->scaleX = 2.0f;
    eff->scaleY = 2.0f;

    switch (type) {

    case 0:
        sceVu0CopyVector(ppos, plw.pw->pos);

        SetTransp(eff, 0.8f);

        p = fieldrand(5000);

        pos[0] = (p - 2500) + ppos[0];

        p = fieldrand(5000);

        pos[1] = (p - 2500) + ppos[1];

        p = fieldrand(400);

        pos[2] = (p - 200) + ppos[2];

        speed = fieldrand(15) + 5;

        p = fieldrand(360);
        rot = p;
        break;

    case 1:
        p = fieldrand(25000);

        pos[0] = p - 12500;

        p = fieldrand(25000);

        pos[1] = p - 12500;

        p = fieldrand(300);


        pos[2] = -800 - p;

        speed = fieldrand(100);
        speed += 100;

        p = fieldrand(360);
        rot = p;
        break;

    case 2:
        eff->scaleX = 0.5f;
        eff->scaleY = 0.5f;

        p = fieldrand(15000);

        pos[0] = p - 7500;

        p = fieldrand(15000);

        pos[1] = p - 7500;

        pos[2] = 0.0f;

        speed = fieldrand(20);
        speed += 60;

        p = fieldrand(360);
        rot = p;
        break;

    case 3:
        sceVu0CopyVector(ppos, plw.pw->pos);

        SetTransp(eff, 0.8f);

        p = fieldrand(1000);

        if (fieldrand(100) > 50) {
            pos[0] = ppos[0] + (p + 500);
        }
        else {
            pos[0] = ppos[0] - (p + 500);
        }

        p = fieldrand(1000);

        if (fieldrand(100) > 50) {
            pos[1] = ppos[1] + (p + 500);
        }
        else {
            pos[1] = ppos[1] - (p + 500);
        }

        p = fieldrand(400);

        pos[2] = (p - 200) + ppos[2];

        speed = fieldrand(15) + 20;

        p = fieldrand(360);
        rot = p;
        break;
    }

    eff->rotate = CloudRad(rot);
    patNum = fieldrand(eff->patNum);
}

void CLOUD::Init(ccStream* ccs, int t)
{
    type = t;

    patNum = 0;

    rotSpeed = 0.25f;

    switch (type) {
    case 0:
    case 3:
        eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_srzsmo1", 0), 1);
        break;
    case 1:
        eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_srzsmo1", 0), 1);
        break;
    case 2:
        rotSpeed = 5.0f;
        eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfsmo1", 0), 1);
        break;
    }

    eff->SetRenderState(CCRS_ZENABLE, 0);
    eff->prim = eff->prim & ~0x20U;

    SetPos();
}

void CLOUD::Move()
{
    sceVu0FVECTOR lp;
    float l;
    float dt = PC_DtScale();

    if (PC_IsFixedTick()) {
        patNum++;
        if (patNum == eff->patNum) {
            patNum = 0;
        }
    }

    rot += rotSpeed * dt;
    if (PC_DynamicTimestepActive()) {
        if (rot >= 360.0f) {
            rot -= 360.0f;
        }
    }
    else if (rot == 360.0f) { // classic: only on exactly 360, as retail
        rot = 0.0f;
    }
    eff->rotate = CloudRad(rot);


    switch (type) {
    case 0:
        pos[0] += speed * dt;
        ccTransPosW2P(lp, pos);
        l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);

        if (l > 5000.0f) {
            SetPos();
        }
        break;
    case 1:
        pos[1] -= speed * dt;
        if (pos[1] < -25000.0f) {
            SetPos();
        }
        break;
    case 2:
        pos[0] -= speed * dt;
        pos[1] -= speed * dt;
        ccTransPosW2P(lp, pos);
        ccTransPosP2W(pos, lp);

        pos[2] = l = worldman->GetHeight(pos[0], pos[1]);
        if (l < 0.0f) {
            pos[2] = 0.0f;
        }
        break;
    case 3:
        pos[0] += speed * dt;
        ccTransPosW2P(lp, pos);
        l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);

        if (l > 3000.0f) {
            SetPos();
        }
        break;
    }
}

void CLOUD::Draw()
{
    sceVu0FVECTOR lp;
    float l;

    if (ccCheckCameraDeg(pos, 0x3000) == 1) {

        ccTransPosW2P(lp, pos);
        l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);

        if (l < 7000.0f) {
            eff->Draw(pos, patNum);
        }
    }
}

static void calcLeafPos(float* pos, float* direc, float range, float speed)
{
    float r;


    sceVu0FVECTOR cp = { 0.0f, 0.0f, 0.0f, 1.0f };
    pos[0] = fieldrand(100);
    pos[1] = fieldrand(100);
    pos[0] -= 50.0f;
    pos[1] -= 50.0f;
    pos[2] = fieldrand(600) + 400;
    pos[3] = 1.0f;

    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[0] = r;
    r = fieldrand((int)range);
    r = (r - range / 2.0f) / 10.0f;
    direc[1] = r;
    r = fieldrand(5) + 1;
    r = -1.0f * r;
    direc[2] = r * speed;
    direc[3] = 1.0f;
}

LEAF::LEAF(ccStream* ccs, float* p)
{



    sceVu0CopyVector(base, p);

    range = 15.0f;
    speed = 0.6f;

    cnt = fieldrand(20) + 10;
    roll = 0.0f;
    if (fieldrand(100) > 50) {
        rollspeed = 0.05f;
    }
    else {
        rollspeed = -0.05f;
    }

    pitch = -2.0f * ccRandF();

    model = new ccModel((ccModelChunk*)ccs->GetChunkAdrsF("MDL_se4_2lea", 0));

    calcLeafPos(pos, direc, range, speed);
}

LEAF::~LEAF()
{
    delete model;
}

// Fills a model's draw parameters for the active layer and draw environment
static inline void SetStaticDrawParam(ccDrawModelParam* p, float (*lw)[4], int prim)
{
    p->modifier = 0;
    p->local_world = (float (*)[4][4])lw;
    p->layer = ccLayer::active;
    p->view = p->layer->view;
    p->env = ccDrawEnv::active;
    p->transparency = 1.0f;
    p->tex1 = *(ulong*)&p->env->tex1;
    p->prim = prim;
}

void LEAF::Draw()
{
    struct S {
        sceVu0FMATRIX local_world;
        ccDrawModelParam param;
    };
    sceVu0FVECTOR p;
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0AddVector(p, base, pos);

    sceVu0UnitMatrix(s->local_world);
    sceVu0RotMatrixZ(s->local_world, s->local_world, roll);
    sceVu0RotMatrixX(s->local_world, s->local_world, pitch);
    sceVu0TransMatrix(s->local_world, s->local_world, p);
    roll += rollspeed * PC_DtScale();
    if (PC_IsFixedTick()) {
        cnt--;
        if (cnt == 0) {
            cnt = fieldrand(20) + 10;
            if (roll < 0.0f) {
                rollspeed = 0.05f;
            }
            else {
                rollspeed = -0.05f;
            }
        }
    }

    SetStaticDrawParam(&s->param, s->local_world, 12);

    model->Draw(&s->param);

    ccSys->spadAdrs = (upointer)s;
}

void LEAF::Move()
{
    PcAddScaledVector(pos, direc, PC_DtScale());
    pos[3] = 1.0f;

    if (pos[2] < 300.0f) {
        calcLeafPos(pos, direc, range, speed);
    }
}
