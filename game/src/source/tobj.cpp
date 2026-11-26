// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 831 after 137
#pragma name_counter 973 after 245
#pragma name_counter 1046 after 306
#pragma name_counter 1083 after 342
#include "source/tobj.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "source/calc.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/vector.h"
#include "math.h"
#include "portability.h"

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

TOBJ::TOBJ()
{
    anm = 0;
}

TOBJ::~TOBJ()
{
    delete anm;
    delete dog[0];
    delete dog[1];
}

void TOBJ::Init(ccStream* ccsp, char* name, int t)
{
    int tmp;

    type = t;

    pai = 0.0f;

    ccs = ccsp;

    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = 0.0f;
    rot[3] = 1.0f;

    anm = new ccAnm;
    anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(name, 0), 0);

    dog[0] = 0;
    dog[1] = 0;

    if (type == 4) {
        dog[0] = new ccAnm;
        dog[0]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sft5run0", 0), 0);
        dog[1] = new ccAnm;
        dog[1]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sft5run0", 0), 0);
    }

    tmp = fieldrand(360) - 180;
    r = tmp / 57.295776f;

    speed = 10.0f;
    life = fieldrand(600) + 630;

    if (type != 3) {
        pos[0] = fieldrand(12000);
        pos[1] = fieldrand(12000);
    }
    else {
        pos[0] = fieldrand(5000);
        pos[1] = fieldrand(5000);

        pos[0] -= 2500.0f;
        pos[1] -= 2500.0f;
    }

    alpha = 0.0f;

    rot[2] = r;

    sleep = 0;

    if (type == 3) {
        rot[0] = 1.0471976f;
        rot[1] = 0.0f;
        rot[2] = 0.0f;
        life = 1;
    }


    if (type == 0 || type == 2) {
        tobjSeLoopStart(pos);
    }
}

inline void SetShadowPacket(ccDrawEnv* e, ccShadowPacket* p)
{
    e->shadowPacket = p;
}

void TOBJ::Draw()
{
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FVECTOR dogPos;
    sceVu0FVECTOR dogRot;
    if (sleep) {
        return;
    }

    anm->AnimateForward();
    if (type == 4) {
        dog[0]->AnimateForward();
        dog[1]->AnimateForward();
    }

    if (type == 0) {
        anm->SetLocalTp(0.8f);
    }
    else {
        anm->SetLocalTp(1.0f);
    }

    if (life > 100 && alpha < 1.0f) {
        alpha += 0.01f * PC_DtScale();

        if (type == 0 || type == 2) {
            if (alpha > 0.8f) {
                alpha = 0.8f;
            }
        }
        else {
            if (alpha > 1.0f) {
                alpha = 1.0f;
            }
        }
        anm->localtp = alpha;

        if (type == 4) {
            dog[0]->localtp = alpha;
            dog[1]->localtp = alpha;
        }
    }

    if (life < 100) {
        alpha -= 0.01f * PC_DtScale();
        if (alpha < 0.0f) {
            alpha = 0.0f;
        }
        anm->localtp = alpha;

        if (type == 4) {
            dog[0]->localtp = alpha;
            dog[1]->localtp = alpha;
        }
    }


    if (type != 3) {











        anm->SetMatrix_PosRotZYX(pos, rot);
        if (type == 4) {





            dogRot[0] = rot[0];
            dogRot[1] = 0.0f;
            dogRot[2] = rot[2];

            result.num = 0;
            anm->GetSubstAdrs("OBJ_dummy_rei0", &result);
            coord = (ccCoord*)result.tbl[0].adrs;
            coord->GetWorldPos(dogPos);
            dog[0]->SetMatrix_PosRotZYX(dogPos, dogRot);

            result.num = 0;
            anm->GetSubstAdrs("OBJ_dummy_rei1", &result);
            coord = (ccCoord*)result.tbl[0].adrs;
            coord->GetWorldPos(dogPos);
            dog[1]->SetMatrix_PosRotZYX(dogPos, dogRot);
        }
    }
    else {
        rot[0] = 1.0471976f;
        rot[1] = 0.0f;
        rot[2] = 0.0f;
        anm->SetMatrix_PosRotZYX(pos, rot);
    }


    if ((type == 0 || type == 2 || type == 4) && alpha != 0.0f) {
        tobjSeLoop(pos, alpha);
    }
    if (clip == 0) {
        ccDrawEnv::active->shadowLength = 3.0f * pos[2];
        (ccDrawEnv::active)->SetShadowAlpha(alpha);



        SetShadowPacket(ccDrawEnv::active, worldman->shadow2);
        anm->Draw();

        if (type == 4) {
            dog[0]->Draw();
            dog[1]->Draw();
        }


        SetShadowPacket(ccDrawEnv::active, worldman->shadow);
    }
}

void TOBJ::Move()
{
    ccMaterial* mat;
    int tmp;
    sceVu0FVECTOR add = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR lp;
    float h;
    sceVu0FVECTOR tp;
    static float u = 0.0f;
    static float v = 0.0f;
    float dt = PC_DtScale();


    if (sleep) {
        if (PC_IsFixedTick()) {
            sleep--;
        }
        return;
    }

    switch (type) {



    case 0:
    case 2:
    case 4:
        add[0] = speed * dt * sinf(r);
        add[1] = -speed * dt * cosf(r);

        sceVu0AddVector(pos, pos, add);

        ccTransPosW2P(lp, pos);

        ccTransPosP2W(pos, lp);

        clip = 0;
        if (sqrt(lp[0] * lp[0] + lp[1] * lp[1]) > 19200.0) {
            clip = 1;
        }

        h = worldman->GetHeight(pos[0], pos[1]);
        if (h > 0.0f) {
            pos[2] = 2400.0f + h;
        }
        else {
            pos[2] = 2400.0f;
        }

        break;




    case 1:
        clip = 0;

        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sft2clo1", 0);
        mat->v = Ftoi12(u) - mat->chunk->cropV;
        u += 0.003f * dt;
        if (u > 1.0f) {
            u -= 1.0f;
        }

        mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sft2clo2", 0);
        mat->v = Ftoi12(v) - mat->chunk->cropV;
        v += 0.0015f * dt;
        if (v > 1.0f) {
            v -= 1.0f;
        }

        ccTransPosW2P(lp, pos);
        ccTransPosP2W(pos, lp);


        h = worldman->GetHeight(pos[0], pos[1]);
        if (h > 0.0f) {
            pos[2] = 4000.0f + h;
        }
        else {
            pos[2] = 4000.0f;
        }

        break;
    case 3:
        clip = 0;

        ccTransPosW2P(lp, pos);
        ccTransPosP2W(pos, lp);


        h = worldman->GetHeight(pos[0], pos[1]);
        if (h > 0.0f) {
            pos[2] = 6000.0f + h;
        }
        else {
            pos[2] = 6000.0f;
        }
        break;
    }
    if (PC_IsFixedTick()) {




























        life--;
    }
    if (life == 0) {
        tmp = fieldrand(360) - 180;
        r = tmp / 57.295776f;
        rot[2] = r;

        life = fieldrand(500) + 230;

        alpha = 0.0f;

        sceVu0CopyVector(pos, plw.pw->pos);
        tmp = fieldrand(15000) - 7500;
        pos[0] = pos[0] + tmp;
        tmp = fieldrand(15000) - 7500;
        pos[1] = pos[1] + tmp;


        h = worldman->GetHeight(pos[0], pos[1]);
        if (h > 0.0f) {
            pos[2] = 2400.0f + h;
        }
        else {
            pos[2] = 2400.0f;
        }

        if (type == 1) {
            pos[2] += 1600.0f;
            rot[2] = 0.0f;

            tp[0] = pos[0];
            tp[1] = pos[1];
            rot[0] = ccGetDirc(tp, lp);
            rot[0] = rot[0] / 4.0f;
            tp[0] = pos[0];
            tp[1] = pos[2];
        }



        if (type == 3) {

            sceVu0CopyVector(pos, plw.pw->pos);

            tmp = fieldrand(4000);
            pos[0] = pos[0] + (tmp - 2000.0f);
            tmp = fieldrand(4000);
            pos[1] = pos[1] + (tmp - 2000.0f);
        }


        sleep = fieldrand(100) + 30;
    }
}

BIRD::BIRD()
{
    clump = 0;
}

BIRD::~BIRD()
{
    delete clump;
}

void BIRD::Init(ccStream* ccs, char* name, int t)
{

    type = t;

    clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));

    step = 0.031415928f;
    rot = 3.1415927f;
    center = -200.0f;
    bank = 0.785f;

    startpos[0] = 24000.0f;
    startpos[1] = 24000.0f;
    startpos[2] = 800.0f;

    pos[0] = startpos[0];
    pos[1] = startpos[1];
    pos[2] = startpos[2];
}

void BIRD::SetPos(float x, float y)
{
    startpos[0] = x;
    startpos[1] = y;
    pos[0] = startpos[0];
    pos[1] = startpos[1];
}

void BIRD::Draw()
{
    clump->Draw();
}

void BIRD::Move()
{
    int x;
    int y;


    sceVu0FVECTOR add = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot2 = { 0.0f, 0.0f, 0.0f, 0.0f };
    sceVu0FVECTOR lp;
    float dt = PC_DtScale();
    if (PC_DynamicTimestepActive()) {
        add[0] = 20.0f * dt * sinf(rot);
        add[1] = -20.0f * dt * cosf(rot);
    }
    else {
        // Retail steps in whole units.



        x = 20.0f * sinf(rot);
        y = -20.0f * cosf(rot);

        add[0] = x;
        add[1] = y;
    }

    ccTransPosW2P(lp, pos);
    ccTransPosP2W(pos, lp);

    sceVu0AddVector(pos, pos, add);





    clip = 0;
    if (sqrt(lp[0] * lp[0] + lp[1] + lp[1]) > 9600.0) {
        clip = 1;
    }




    rot2[2] = rot;
    clump->SetMatrix_PosRotZYX(pos, rot2);
    rot += step * dt;
    if (step > 0.0f) {
        if (rot >= 3.1415927f) {
            rot -= step * dt;
            step = -0.031415928f;

            pos[0] = startpos[0];
            pos[1] = startpos[1];
            pos[2] = startpos[2];
        }
    }
    else {
        if (rot <= -3.1415927f) {
            rot -= step * dt;
            step = 0.031415928f;

            pos[0] = startpos[0];
            pos[1] = startpos[1];
            pos[2] = startpos[2];
        }
    }
}
