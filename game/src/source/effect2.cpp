// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1326 after 367
#pragma name_counter 1506 after 519
#pragma name_counter 1566 after 570
#pragma name_counter 1665 after 646
#pragma name_counter 1732 after 701
#pragma name_counter 2498 after 1298
#pragma name_counter 2703 after 1462
#pragma name_counter 3197 after 1875
#pragma name_counter 3289 after 1954
#pragma name_counter 3472 after 2071
#pragma name_counter 3524 after 2117
#pragma name_counter 3643 after 2207
#pragma name_counter 3811 after 2348
#pragma name_counter 3928 after 2441
#pragma name_counter 4191 after 2660
#pragma name_counter 4381 after 2835
#pragma name_counter 4522 after 2949
#pragma name_counter 4670 after 3069
#pragma name_counter 4839 after 3226
#pragma name_counter 5107 after 3442
#pragma name_counter 5172 after 3486
#pragma name_counter 5323 after 3588
#pragma name_counter 5409 after 3653
#pragma name_counter 5487 after 3701
#pragma name_counter 5565 after 3751
#pragma name_counter 5600 after 3783
#pragma name_counter 5715 after 3860
#pragma name_counter 5745 after 3882
#pragma name_counter 5857 after 3960
#pragma name_counter 5925 after 4011
#pragma name_counter 5975 after 4054
#pragma name_counter 6169 after 4183
#pragma name_counter 6385 after 4330
#pragma name_counter 6408 after 4350
#pragma name_counter 6519 after 4432
#pragma name_counter 6628 after 4516
#pragma name_counter 6727 after 4582
#pragma name_counter 6758 after 4609
#pragma name_counter 6827 after 4658
#pragma name_counter 6873 after 4700
#pragma name_counter 6924 after 4732
#pragma name_counter 7077 after 4865
#pragma name_counter 7533 after 5018
#pragma name_counter 7559 after 5042
#pragma name_counter 7602 after 5079
#pragma name_counter 7633 after 5109
#pragma name_counter 7852 after 5249
#pragma name_counter 8230 after 5567
#pragma name_counter 900367 after 5680
#pragma name_counter 8343 after 5768
#include "source/effect2.h"

#include "source/particle.h"
#include "source/sndlib.h"
#include "source/vector.h"
#include "source/calc.h"
#include "source/world_man.h"
#include "source/gamectrl.h"
#include "source/player.h"
#include "source/camera.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/skillparam.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/fade.h"
#include "system/system.h"

#include "stdlib.h"
#include "math.h"
#include "cchalt.h"

inline int SkillDamage(ccSkill* sk)
{
    int ID = sk->ID;

    return ccSkillDamage2(sk->creator, sk->target, sk->tPos, sk->tType, sk->acFlag, ID);
}

inline int SkillDamage(ccChar* attacker, ccSkill* sk)
{
    int ID = sk->ID;

    return ccSkillDamage(attacker, sk->tPos, sk->tType, ID);
}

inline ccDrawElement* ConvergenceElementAt(ccConvergenceElement::ELEMENT_T* elements, int index)
{
    return elements[index].elm;
}

inline void SetSpeedRamp(ccAnimateObject* object, float* start, float* end, float frames)
{
    ClearVector(object->m_accel);
    sceVu0SubVector(object->m_accel, end, start);
    sceVu0ScaleVector(object->m_accel, object->m_accel, 1.0f / frames);
    sceVu0CopyVector(object->m_startSpeed, start);
    sceVu0CopyVector(object->m_endSpeed, end);
    sceVu0CopyVector(object->m_speed, start);
    object->m_accelFlag = 1;
}

inline float ElementSpeedX(ccEffectElement* eff)
{
    return eff->m_speed[0];
}

inline void SetElementPos(ccEffectElement* eff, float* pos)
{
    sceVu0CopyVector(eff->m_pos, pos);
}

inline void SetGeneratorPos(ccParticleGenerator* gp, float* p)
{
    sceVu0CopyVector(gp->pos, p);
}

inline void PauseGenerator(ccParticleGenerator* gp)
{
    gp->pauseFlag = 1;
}

inline void EnableGeneratorSync(ccParticleGenerator* gp)
{
    gp->gSyncFlag = 1;
}

inline void DisableGeneratorDist(ccParticleGenerator* gp)
{
    gp->distSW = 0;
}

// Attribute-coloured ring at a random offset
static void ccElementShock(float* _pos, int attr)
{
    sceVu0FVECTOR dirc;
    int ringTex;
    sceVu0FVECTOR pos, offset;
    sceVu0FMATRIX mat;

    ClearVector(dirc);

    switch (attr & 0xFC) {
    case 0x10:
        ringTex = 0xBF;
        break;

    case 0x8:
        ringTex = 0xBE;
        break;

    case 0x40:
        ringTex = 0xC0;
        break;

    case 0x4:
        ringTex = 0xC4;
        break;

    case 0x20:
        ringTex = 0xC1;
        break;

    case 0x80:
        ringTex = 0xC2;
        break;

    default:
        ringTex = -1;
        break;
    }

    if (ringTex != -1) {
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);





        ClearVector(offset);
        offset[0] = 100.0f + ccRandF(300.0f);

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, fabs(ccRandF(3.1415927f)));
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);

        ccTransPosW2P(pos, _pos);
        sceVu0AddVector(pos, _pos, offset);
        ccTransPosP2W(pos, pos);

        effSummonRingElement(pos, dirc, ringTex);
    }
}

ccEffectElementManager* ccEffectElementManager::m_instance;

static ccParticleGeneratorParam effElementGeneratorTbl[13] = {
    { 0, 2, 1, 0, 0, 1, 1, 30, 10.0f, 25, 44, 0, 0, 10.0f, 30.0f, 0.4f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 2, 1, 1, 0, 1, 0, -1, 70.0f, 10, 114, 0, 0, 6.0f, 5.0f, 0.2f, 0.0f, 0.0f, 0, 0, 4352, 80, { -1, -1, -1, -1 } },
    { 0, 2, 1, 0, 0, 1, 0, 30, 200.0f, 50, 158, 0, 32767, 25.0f, 50.0f, 0.3f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 2, 1, 1, 1, 0, 0, -1, 200.0f, 15, 156, 0, 0, 0.0f, 10.0f, 0.0f, 0.5f, 0.0f, 0, 0, 512, 64, { -1, -1, -1, -1 } },
    { 0, 2, 2, 0, 0, 0, 0, -1, 300.0f, 35, 109, 0, 0, 10.0f, 100.0f, 0.3f, 0.0f, 0.0f, 0, 0, 256, 1024, { -1, -1, -1, -1 } },
    { 0, 2, 2, 0, 0, 0, 0, -1, 100.0f, 15, 123, 0, 0, 10.0f, 100.0f, 0.3f, 0.0f, 0.0f, 0, 0, 256, 1024, { -1, -1, -1, -1 } },
    { 0, 0, 2, 1, 0, 0, 0, -1, 50.0f, 20, 31, 0, 0, 3.0f, 60.0f, 0.1f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 1, 0, 0, 0, 0, 0, -1, 500.0f, 90, 91, 0, -16384, 10.0f, 10.0f, 1.0f, 0.5f, 0.5f, 0, 0, 512, 192, { -1, -1, -1, -1 } },
    { 1, 1, 0, 1, 0, 1, 7, -1, 200.0f, 30, 2, 0, 0, 0.0f, 100.0f, 1.0f, 0.5f, 0.0f, 0, 0, 256, 2048, { -1, -1, -1, -1 } },
    { 0, 0, 2, 1, 0, 0, 0, -1, 50.0f, 20, 31, 0, 0, 3.0f, 30.0f, 0.1f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 1, 1, 1, 1, 0, 0, 40, 100.0f, 25, 115, 0, 0, 30.0f, 60.0f, 0.3f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 2, 1, 0, 0, 0, 0, 1, 300.0f, 35, 141, 0, 0, 10.0f, 100.0f, 0.3f, 0.0f, 0.0f, 0, 0, 256, 1024, { -1, -1, -1, -1 } },
    { 0, 0, 2, 1, 0, 0, 0, -1, 50.0f, 20, 31, 0, 0, 3.0f, 60.0f, 0.1f, 0.0f, 0.0f, 0, 0, 256, 256, { -1, -1, -1, -1 } },
};
static ccParticleForceFieldParam effElementFFTbl[22] = {
    { 0, 0, 6, 0, 0.0f, { 1.4f, 15.0f, 30.0f, 1.0f } },  { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, -0.5f, 1.0f } },   { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, -0.5f, 1.0f } },
    { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, 0.4f, 1.0f } },    { 0, 0, 2, 240, 0.0f, { 0.0f, 0.0f, 0.01f, 1.0f } }, { 0, 0, 6, 0, 0.0f, { 2.0f, 2.0f, 5.0f, 1.0f } },
    { 0, 0, 6, 0, 0.0f, { 1.4f, 8.0f, 30.0f, 1.0f } },   { 0, 0, 6, 0, 0.0f, { 3.0f, 1.5f, 10.0f, 1.0f } },   { 0, 0, 6, 0, 0.0f, { 7.5f, 3.0f, 6.0f, 1.0f } },
    { 0, 0, 2, 0, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },    { 0, 0, 6, 0, 0.0f, { 1.4f, 25.0f, 60.0f, 1.0f } },  { 0, 0, 6, 0, 0.0f, { 1.0f, 5.0f, 15.0f, 1.0f } },
    { 1, 3, 1, 0, 0.0f, { 0.2f, 0.0f, 0.0f, 1.0f } },    { 1, 0, 6, 0, 0.0f, { 20.0f, 0.2f, 30.0f, 1.0f } },  { 0, 0, 6, 0, 0.0f, { 8.0f, 1.5f, 15.0f, 1.0f } },
    { 0, 0, 2, 1024, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } }, { 0, 0, 6, 0, 0.0f, { 1.0f, 6.0f, 1.0f, 1.0f } },    { 0, 0, 6, 0, 0.0f, { 4.0f, 0.0f, 15.0f, 1.0f } },
    { 0, 0, 6, 0, 0.0f, { 1.4f, 15.0f, 60.0f, 1.0f } },  { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, -0.6f, 1.0f } },   { 1, 0, 6, 0, 0.0f, { 10.0f, 0.1f, 50.0f, 1.0f } },
    { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, 1.0f, 1.0f } },
};

ccEffectElementManager::ccEffectElementManager()
{
    for (int i = 0; i < 1024; i++) {
        m_effTbl[i] = 0;
    }
}

ccEffectElementManager::~ccEffectElementManager()
{
    ccEffectElement** eff = m_effTbl;

    for (int i = 0; i < 1024; i++) {
        if (*eff) {
            delete *eff;
        }
        eff++;
    }
}

void ccEffectElementManager::Main()
{
    int m;
    ccEffectElement** tbl;
    ccEffectElement* eff;
    m = 256;
    tbl = m_effTbl;





    worldman->SetActiveLayer(3);

    while (m--) {
        eff = tbl[0];
        if (eff) {
            if (eff->m_delFlag) {
                delete eff;
                tbl[0] = 0;
            }
            else {
                eff->Main();
            }
        }





        eff = tbl[1];
        if (eff) {
            if (eff->m_delFlag) {
                delete eff;
                tbl[1] = 0;
            }
            else {
                eff->Main();
            }
        }





        eff = tbl[2];
        if (eff) {
            if (eff->m_delFlag) {
                delete eff;
                tbl[2] = 0;
            }
            else {
                eff->Main();
            }
        }





        eff = tbl[3];
        if (eff) {
            if (eff->m_delFlag) {
                delete eff;
                tbl[3] = 0;
            }
            else {
                eff->Main();
            }
        }





        tbl += 4;
    }

    worldman->SetActiveLayer(0);
}

// From s to e over t frames
void ccAnimateObject::SetFade(float st, float et, float time)
{
    if (time <= 0.0f) {
        m_transparency = et;
    }
    else {

        m_startFade = st;
        m_endFade = et;
        m_fadeSpd = (et - st) / time;
        m_transparency = st;
        m_fadeFlag = 1;
    }
}

// Returns 1 when finished or idle
int ccAnimateObject::AnimateFade()
{
    if (m_fadeFlag) {
        float dt = PC_ActiveDt();

        m_transparency += m_fadeSpd * dt;
        if (m_endFade < m_startFade) {
            if (m_transparency < m_endFade) {
                m_transparency = m_endFade;
                m_fadeFlag = 0;
                return 1;
            }
        }
        else if (m_transparency > m_endFade) {
            m_transparency = m_endFade;
            m_fadeFlag = 0;
            return 1;
        }

        m_fadeSpd += m_fadeAccel * dt;
        return 0;
    }

    return 1;
}

void ccAnimateObject::SetScaleAnm(float ss, float es, float time)
{
    sceVu0FVECTOR vs, ve;

    vs[0] = vs[1] = vs[2] = ss;
    vs[3] = 1.0f;
    ve[0] = ve[1] = ve[2] = es;
    ve[3] = 1.0f;

    SetScaleAnm(vs, ve, time);
}

// From s to e over t frames
void ccAnimateObject::SetScaleAnm(float* ss, float* es, float time)
{
    if (time <= 0.0f) {
        sceVu0CopyVector(m_scale, es);
    }
    else {

        sceVu0CopyVector(m_startScale, ss);
        sceVu0CopyVector(m_endScale, es);

        for (int i = 0; i < 3; i++) {
            m_scaleSpd[i] = (es[i] - ss[i]) / time;
        }

        sceVu0CopyVector(m_scale, ss);
        m_scaleFlag = 1;

        ClearVector(m_scaleAccel);
    }
}

int ccAnimateObject::AnimateScale()
{
    int allEnd = 1;
    sceVu0FVECTOR s;
    float* ss;
    float* es;
    int i;
    if (m_scaleFlag) {
        float dt = PC_ActiveDt();
        sceVu0FVECTOR d;

        ss = m_startScale;
        es = m_endScale;

        sceVu0CopyVector(s, m_scale);
        sceVu0ScaleVector(d, m_scaleSpd, dt);
        sceVu0AddVector(s, s, d);
        for (i = 0; i < 3; i++) {

            if (ss[i] < es[i]) {
                if (s[i] >= es[i]) {
                    s[i] = es[i];
                }
                else {
                    allEnd = 0;
                }
            }
            else if (s[i] <= es[i]) {
                s[i] = es[i];
            }
            else {
                allEnd = 0;
            }
        }

        if (allEnd) {
            m_scaleFlag = 0;
        }

        sceVu0CopyVector(m_scale, s);
        sceVu0ScaleVector(d, m_scaleAccel, dt);
        sceVu0AddVector(m_scaleSpd, m_scaleSpd, d);
        return 0;
    }

    return allEnd;
}

int ccAnimateObject::AnimateSpeed()
{
    int allEnd = 1;
    sceVu0FVECTOR sv;
    sceVu0FVECTOR ev;
    sceVu0FVECTOR v;
    int i;
    if (m_accelFlag) {
        float dt = PC_ActiveDt();
        sceVu0FVECTOR d;

        sceVu0ScaleVector(d, m_accel, dt);
        sceVu0AddVector(m_speed, m_speed, d);
        sceVu0CopyVector(sv, m_startSpeed);
        sceVu0CopyVector(ev, m_endSpeed);
        sceVu0CopyVector(v, m_speed);

        for (i = 0; i < 3; i++) {
            if (sv[i] < ev[i]) {
                if (v[i] >= ev[i]) {
                    v[i] = ev[i];
                }
                else {
                    allEnd = 0;
                }
            }
            else if (v[i] <= ev[i]) {
                v[i] = ev[i];
            }
            else {
                allEnd = 0;
            }
        }


        sceVu0CopyVector(m_speed, v);

        if (allEnd) {
            m_accelFlag = 0;
            return 1;
        }
    }

    return 0;
}

int ccAnimateObject::AnimatePos()
{
    int allEnd = 1;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR posP;
    int i;
    if (m_posFlag) {
        float dt = PC_ActiveDt();
        sceVu0FVECTOR d;

        ccTransPosW2P(spP, m_sp);
        ccTransPosW2P(epP, m_ep);
        ccTransPosW2P(posP, m_pos);
        sceVu0ScaleVector(d, m_speed, dt);
        sceVu0AddVector(posP, posP, d);
        for (i = 0; i < 3; i++) {
            if (spP[i] < epP[i]) {
                if (posP[i] >= epP[i]) {
                    posP[i] = epP[i];
                }
                else {
                    allEnd = 0;
                }
            }
            else if (posP[i] <= epP[i]) {
                posP[i] = epP[i];
            }
            else {
                allEnd = 0;
            }
        }


        ccTransPosP2W(m_pos, posP);

        if (allEnd) {
            m_posFlag = 0;
            return 1;
        }
    }


    AnimateSpeed();

    return 0;
}

// Level 2: spiral around the target; levels 3-4: random drops
ccFallElement::ccFallElement(ccSkill* skillPtr, int atr, int level)
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    int levelCount[4] = { 1, 4, 8, 15 };
    ELEMENT_T* elements;

    m_skillPtr = skillPtr;
    m_attr = atr;
    m_level = level;
    m_target = skillPtr->target;
    m_elmNum = levelCount[level - 1];


    m_elements = new ELEMENT_T[m_elmNum];
    elements = m_elements;


    m_iceShockSEOne = 0;



    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);

    sceVu0CopyVector(m_pos, tpos);


    switch (atr) {
    case 0x10:

        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccFireElement;
            m_elements[i].elm->SetScale(1.5f);
        }

        break;
    case 4:


        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccRockElement;
            m_elements[i].elm->SetScale(1.5f);
        }

        break;
    case 0x80: {


        float st[4] = { 1.0f, 1.0f, 4.0f, 8.0f };
        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccDarkElement;
            m_elements[i].elm->SetScale(st[m_level - 1]);
        }

        break;
    }
    case 8: {

        float st[4] = { 1.0f, 1.0f, 3.0f, 4.0f };
        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccIceElement(abs(ccRand() & 3) + 4);
            m_elements[i].elm->SetScale(4.0f);
        }

        break;
    }
    default:
        ccHalt();
        break;
    }
    switch (level) {
    case 2: {
        sceVu0FVECTOR sp;
        sceVu0FVECTOR spP;
        sceVu0FVECTOR offset;
        sceVu0FVECTOR tpos;
        sceVu0FVECTOR tposP;
        sceVu0FMATRIX mat;
        float rad = 0.0f;
        int i;



        sceVu0CopyVector(tpos, m_skillPtr->tPos);
        ccTransPosW2P(tposP, tpos);

        SPIRAL_RADIUS = 500.0f;
        SPIRAL_HEIGHT = 680.0f;

        m_hitCheck = 1;
        m_velocity = 10.0f;

        for (i = 0; i < m_elmNum; i++) {

            ClearVector(offset);
            offset[0] = SPIRAL_RADIUS;
            offset[2] = SPIRAL_HEIGHT;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, rad);
            sceVu0ApplyMatrix(offset, mat, offset);

            sceVu0AddVector(spP, tposP, offset);
            ccTransPosW2P(sp, spP);

            sceVu0CopyVector(elements[i].elm->m_sp, sp);
            sceVu0CopyVector(elements[i].elm->m_ep, tpos);
            sceVu0CopyVector(elements[i].elm->m_pos, sp);

            rad += 6.2831855f / m_elmNum;
            if (rad >= 3.1415927f) {
                rad -= 6.2831855f;
            }

            elements[i].height = tpos[2] + SPIRAL_HEIGHT;
            elements[i].radius = SPIRAL_RADIUS;
            elements[i].rad = rad;
            elements[i].interval = (i + 1) / 2 * 15;
        }

        break;
    }
    case 3:
    case 4: {
        sceVu0FVECTOR sp;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR spP;
        sceVu0FVECTOR epP;
        sceVu0FVECTOR offset;
        sceVu0FMATRIX mat;

        // Unused
        float drad = 6.2831855f / m_elmNum;
        float rad = 0.0f;
        float tan;
        float targetDirc;
        int i;
        float d;
        m_hitCheck = 1;

        m_velocity = 10.0f;

        for (i = 0; i < m_elmNum; i++) {


            sceVu0CopyVector(sp, m_skillPtr->tPos);
            ccTransPosW2P(spP, sp);


            ClearVector(offset);
            offset[0] = 100.0 + fabs(ccRandF(400.0f));
            offset[2] = 680.0f;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, rad);
            sceVu0ApplyMatrix(offset, mat, offset);

            sceVu0AddVector(spP, offset, spP);
            ccTransPosP2W(sp, spP);



            sceVu0CopyVector(epP, spP);
            epP[2] += 1000.0f;
            if (ccHitCheckLM2(spP, epP, 0x20000000) == -1.0f) {
                d = ccRandF(3.1415927f);
                sceVu0CopyVector(epP, spP);


                epP[2] = tposP[2] + ccRandF(200.0f);
            }
            ccTransPosP2W(ep, epP);

            sceVu0CopyVector(elements[i].elm->m_sp, sp);
            sceVu0CopyVector(elements[i].elm->m_ep, ep);
            sceVu0CopyVector(elements[i].elm->m_pos, sp);


            tan = atan2f(spP[2] - epP[2], ccGetDist(spP, epP));
            targetDirc = ccGetDirc(spP, epP);
            sceVu0UnitMatrix(mat);
            ClearVector(offset);
            offset[0] = m_velocity;
            sceVu0RotMatrixY(mat, mat, tan);
            sceVu0RotMatrixZ(mat, mat, targetDirc);
            sceVu0RotMatrixZ(mat, mat, -1.5707964f);
            sceVu0ApplyMatrix(elements[i].elm->m_speed, mat, offset);


            ClearVector(offset);
            offset[0] = 10.0f;
            sceVu0ApplyMatrix(elements[i].elm->m_accel, mat, offset);


            elements[i].elm->m_dirc[1] = tan;
            elements[i].elm->m_dirc[2] = targetDirc;


            elements[i].interval = i / 2 * 5;



            rad = ccRandF(3.1415927f);

            elements[i].seOn = 0;
        }
        break;
    }
    }
}

#ifdef __MWERKS__
inline
#endif
    ccMoveElement::~ccMoveElement()
{
}

ccFallElement::~ccFallElement()
{
    for (int i = 0; i < m_elmNum; i++) {
        delete m_elements[i].elm;
    }
    delete[] m_elements;
}

inline void ccMoveElement::Main()
{
}

// Elements fall, then shock; damage on four beats
void ccFallElement::Main()
{
    if (!PC_IsFixedTick()) {
        if (m_proccess == 0) {
            ELEMENT_T* el = m_elements;
            for (int n = m_elmNum; n--; el++) {
                if (!el->elm->m_delFlag && el->interval < 0) {
                    el->elm->Draw();
                }
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccDrawElement* drawElm;
    int tblNum = m_elmNum;
    int count = m_count++;
    int attr = m_attr;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR pos;
    int allEnd;
    sceVu0FVECTOR speed;

    // Unused
    float velocity = m_velocity;

    switch (m_proccess) {
    case 0: {
        allEnd = 1;
        while (tblNum--) {
            drawElm = elements->elm;
            if (!drawElm->m_delFlag) {
                if (elements->interval-- <= 0) {
                    if (!elements->seOn) {
                        if (attr == 0x40) {
                            ccSeOn3D(0x29, pos);
                        }
                        else if (attr != 0x8) {
                            ccSeOn3D(0x39, drawElm->m_pos);
                        }

                        elements->seOn = 1;
                    }

                    sceVu0CopyVector(pos, drawElm->m_pos);
                    sceVu0CopyVector(sp, drawElm->m_sp);
                    sceVu0CopyVector(ep, drawElm->m_ep);
                    ccTransPosW2P(spP, sp);
                    ccTransPosW2P(epP, ep);
                    ccTransPosW2P(posP, pos);
                    sceVu0AddVector(posP, posP, drawElm->m_speed);
                    ccTransPosP2W(drawElm->m_pos, posP);
                    sceVu0CopyVector(pos, drawElm->m_pos);
                    sceVu0AddVector(drawElm->m_speed, drawElm->m_speed, drawElm->m_accel);
                    ClearVector(speed);
                    if (ccGetDist3D(speed, drawElm->m_speed) > 200.0f) {
                        sceVu0Normalize(speed, drawElm->m_speed);
                        sceVu0ScaleVector(drawElm->m_speed, speed, 200.0f);
                    }

                    drawElm->Main();
                    if (pos[2] <= ep[2]) {
                        pos[2] = ep[2];
                        drawElm->m_delFlag = 1;
                        Shock(ep);
                    }

                    allEnd = 0;
                }
            }

            elements++;
        }

        {
            int DAMAGE[4] = { 0, 10, 20, 30 };

            if (m_attr != 0x8) {
                if (count == DAMAGE[0] + 5 || count == DAMAGE[1] + 5 || count == DAMAGE[2] + 5 || count == DAMAGE[3] + 5) {
                    if (ccSkillEntryCheck(m_skillPtr)) {
                        ccChar* creator;
                        sceVu0FVECTOR tPos;
                        int tType;
                        int ID;

                        creator = m_skillPtr->GetCreator();
                        sceVu0CopyVector(tPos, m_skillPtr->tPos);
                        tType = m_skillPtr->tType;
                        ID = m_skillPtr->ID;
                        ccSkillDamage2(creator, m_skillPtr->target, tPos, tType, m_skillPtr->acFlag, ID);
                    }
                }
            }
        }

        if (allEnd) {
            m_count = 0;
            m_proccess++;
        }
        break;
    }
    case 1:
        if (m_count++ == 15) {
            m_delFlag = 1;
        }
        break;
    }
}

void ccDrawElement::Main()
{
    if (PC_IsFixedTick() && m_life >= 0) {
        if (m_life-- == 0) {
            m_delFlag = 1;
        }
    }
    Draw();
}

void ccFallElement::Shock(float* pos)
{
    sceVu0FVECTOR r, spd;
    int attr;
    ClearVector(r);
    r[0] = DEG2RAD(-0x4000);
    r[2] = ccRandF(3.1415927f);


    ClearVector(spd);



    switch (m_attr & 0xFC) {
    case 0x10:
        attr = 0;
        break;
    case 0x8:
        attr = 1;
        break;
    case 0x40:
        attr = 2;
        break;
    case 0x20:
        attr = 3;
        break;
    case 0x80:
        attr = 4;
        break;
    case 0x4:
        attr = 5;
        break;
    }
    effExplode3(pos, spd, 2.0f, attr);


    effRadiateSomething2(pos, r, 20.0f, m_attr & 0xFC, 4);




















































    if (checkCameraShakeRange(pos)) {
        cameraShake(2, 2, 3, 2);
    }

    if (m_attr == 0x8) {

        ccSeOn3D(0x41, pos);


        if (!m_iceShockSEOne) {
            ccSeOn3DNote(0x42, pos, 0x30);
            m_iceShockSEOne = 1;
        }
    }
    else {
        effSkillBreakSE(pos, m_attr);
    }
}

// Levels 3-4: bolts from random points above the target
ccThunderFallElement::ccThunderFallElement(ccSkill* skillPtr, int level)
{
    ELEMENT_T* elements;
    int levelCount[4] = { 1, 2, 3, 8 };
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR epP;
    int i;
    m_skillPtr = skillPtr;
    m_level = level;
    m_target = skillPtr->target;
    m_elmNum = levelCount[level - 1];
    m_elements = new ELEMENT_T[m_elmNum];
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);

    elements = m_elements;
    switch (level) {
    case 3:
    case 4:








        sceVu0CopyVector(tpos, skillPtr->tPos);
        ccTransPosW2P(tposP, tpos);


        for (i = 0; i < m_elmNum; i++) {

            elements[i].elm = new ccThunderElement;

            ClearVector(offset);
            offset[0] = ccRandF(300.0f);
            offset[2] = 2000.0f;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(spP, tposP, offset);
            ccTransPosP2W(sp, spP);


            sceVu0CopyVector(epP, spP);
            epP[2] -= 2100.0f;
            ccTransPosP2W(ep, epP);
            if (ccHitCheckLM2(sp, ep, 0x20000000) == -1.0f) {
                sceVu0CopyVector(ep, tpos);
            }
            sceVu0CopyVector(elements[i].elm->m_sp, sp);
            sceVu0CopyVector(elements[i].elm->m_ep, ep);
            sceVu0CopyVector(elements[i].elm->m_pos, sp);
            elements[i].elm->SetScale(2.0f);
            elements[i].interval = i * 5;
            elements[i].status = 0;


            if (i & 1) {
                ccSeOn3DNote(0x29, ep, 0x43);
            }
        }
        break;
    }
}

ccThunderFallElement::~ccThunderFallElement()
{
    for (int i = 0; i < m_elmNum; i++) {
        delete m_elements[i].elm;
    }
    delete[] m_elements;
}

// Bolts fall in turn; damage on four beats; burst at the end
void ccThunderFallElement::Main()
{
    if (!PC_IsFixedTick()) {
        ELEMENT_T* el = m_elements;
        for (int n = m_elmNum; n--; el++) {
            if (!el->elm->m_delFlag && el->interval < -1) {
                el->elm->Draw();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccEffectElement* elm;
    int count = m_count++;


    int allEnd = 1;
    int elmNum = m_elmNum;


    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }

    while (elmNum--) {
        elm = elements->elm;

        if (!elm->m_delFlag) {
            if (elements->interval-- < 0) {
                elm->Main();
                if (elm->m_endFlag && !elements->status) {
                    Shock(elm->m_ep);
                    elements->status++;
                }
            }
            allEnd = 0;
        }


        elements++;
    }


    int DAMAGE[4] = { 0, 10, 20, 30 };


    if (count == DAMAGE[0] + 25 || count == DAMAGE[1] + 25 || count == DAMAGE[2] + 25 || count == DAMAGE[3] + 25) {





        if (ccSkillEntryCheck(m_skillPtr)) {
            ccChar* creator;
            sceVu0FVECTOR tPos;
            int tType;
            int ID;
            creator = m_skillPtr->GetCreator();





            sceVu0CopyVector(tPos, m_skillPtr->tPos);
            tType = m_skillPtr->tType;
            ID = m_skillPtr->ID;



            ccSkillDamage2(creator, m_skillPtr->target, tPos, tType, m_skillPtr->acFlag, ID);




            if (checkCameraShakeRange(tPos)) {
                ccMenu->menuNoiz->SetNoizBs(20);
                cameraShake(2, 2, 20, 2);
            }
        }
    }
    if (allEnd) {
        ccParticleGeneratorParam* gen;
        ccParticleForceFieldParam* ff;
        ccParticleGenerator* gp;
        m_delFlag = 1;

        gen = &effElementGeneratorTbl[2];
        ff = &effElementFFTbl[8];


        gp = new ccParticleGenerator(gen, ff, ff++, 0, 0);
        if (gp) {
            sceVu0CopyVector(gp->pos, m_tPos);
            gp->pTexMod = 0x9C;
            startParticleGenerator(gp);
        }
    }
}

void ccThunderFallElement::Shock(float* pos)
{
    sceVu0FVECTOR spd;
    sceVu0FVECTOR dirc;
    ccEffectElement* eff;
    ClearVector(dirc);
    ClearVector(spd);



    if (m_level == 4) {
















        eff = effExplode3(pos, spd, 1.0f, 2);
        if (eff) {
            eff->SetScaleAnm(0.0f, 4.0f, 15.0f);
            eff->SetFade(1.0f, 0.0f, 30.0f);
        }



        ccSeOn3DNote(0x38, m_tPos, 0x48);
    }
    else {
        effExplode3(pos, spd, 2.0f, 2);
    }









    ccSeOn3DNote(0x29, pos, 0x43);
    effSkillBreakSE(pos, 0x40);
}

// Element type by attribute; levels 3-4 start on random arcs
ccConvergenceElement::ccConvergenceElement(ccSkill* skillPtr, int attr, int level)
{
    int levelCount[4] = { 3, 6, 8, 24 };
    ELEMENT_T* elements;

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    m_elmNum = levelCount[level - 1];
    m_elements = new ELEMENT_T[m_elmNum];
    m_attr = attr;
    elements = m_elements;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);


    m_generateSEOne = 0;
    m_moveSEOne = 0;
    m_shockSEOne = 0;

    switch (attr) {
    case 8:
        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccIceElement(abs(ccRand() & 3) + 4);
        }

        break;
    case 0x10:

        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccFireBallElement;
        }
        break;
    case 0x40:

        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccPlasmaBallElement;
        }
        break;
    case 0x80:

        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccDarkBatElement;
            m_elements[i].elm->SetScale(4.0f);
        }
        break;
    case 0x20:

        for (int i = 0; i < m_elmNum; i++) {
            m_elements[i].elm = new ccBlantchElement;
        }
        break;
    default:

        ccHalt();
        break;
    }












    switch (level) {
    case 3:
    case 4: {
        sceVu0FVECTOR sp;
        sceVu0FVECTOR spP;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR epP;
        sceVu0FVECTOR offset;
        sceVu0FVECTOR tpos;
        sceVu0FVECTOR tposP;
        sceVu0FVECTOR offset2;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR dirc;
        sceVu0FVECTOR v0;
        int i;
        ccDrawElement* elm;
        sceVu0CopyVector(tpos, skillPtr->tPos);
        ccTransPosW2P(tposP, tpos);



        for (i = 0; i < m_elmNum; i++) {

            ClearVector(offset);
            offset[0] = 50.0 + fabs(ccRandF(500.0f));

            sceVu0CopyVector(offset2, offset);
            offset2[0] += 300.0f;
            offset2[2] += 300.0f;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, -1.0 * fabs(ccRandF(3.1415927f)));
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(spP, mat, offset);
            sceVu0AddVector(spP, tposP, spP);
            ccTransPosP2W(sp, spP);

            sceVu0ApplyMatrix(epP, mat, offset2);
            sceVu0AddVector(epP, tposP, epP);
            ccTransPosP2W(ep, epP);

            sceVu0CopyVector(elements[i].elm->m_sp, sp);
            sceVu0CopyVector(elements[i].elm->m_ep, tpos);
            sceVu0CopyVector(elements[i].elm->m_pos, sp);
            elements[i].elm->SetScale(0.7f);
            elements[i].elm->m_transparency = 0.0f;
            elements[i].interval = i / 3 * 5;
            elements[i].time = 0.0f;
            elements[i].status = 0;

            ClearVector(dirc);
            dirc[1] = atan2f(spP[2] - tposP[2], ccGetDist(spP, tposP));
            dirc[2] = ccGetDirc(spP, tposP);
            sceVu0CopyVector(elements[i].elm->m_dirc, dirc);

            elm = elements[i].elm;

            elm->SetFade(0.0f, 1.0f, 30.0f);
            elm->m_fadeAccel = 0.01f;

            elm->SetScaleAnm(0.0f, 2.5f, 30.0f);
            elm->m_scaleAccel[0] = elm->m_scaleAccel[1] = elm->m_scaleAccel[2] = 0.01f;

            ClearVector(elm->m_speed);
            sceVu0SubVector(elm->m_speed, ep, sp);
            sceVu0ScaleVector(elm->m_speed, elm->m_speed, 0.2f);
            sceVu0CopyVector(elm->m_sp, sp);
            sceVu0CopyVector(elm->m_ep, ep);
            elm->m_posFlag = 1;
            sceVu0Normalize(v0, elm->m_speed);
            sceVu0ScaleVector(v0, v0, 5.0f);



            elements[i].life = 15;
        }
        break;
    }
    }
}

ccConvergenceElement::~ccConvergenceElement()
{
    for (int i = 0; i < m_elmNum; i++) {
        delete m_elements[i].elm;
    }
    delete[] m_elements;
}

// Fade in, drift out, home in; level 4 ends in one shock
void ccConvergenceElement::Main()
{
    if (!PC_IsFixedTick()) {
        for (int i = 0; i < m_elmNum; i++) {
            ccDrawElement* e = m_elements[i].elm;
            if (m_level == 3) {
                if (!e->m_delFlag && m_elements[i].interval <= 0) {
                    e->Draw();
                }
            }
            else if (m_level == 4) {
                if (m_proccess == 1 || !e->m_delFlag) {
                    e->Draw();
                }
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccDrawElement* elm;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR posP;
    int allEnd = 1;
    sceVu0FVECTOR dirc;
    int elmNum = m_elmNum;
    int generateSEOne = m_generateSEOne;

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }

    sceVu0CopyVector(tpos, m_tPos);
    ccTransPosW2P(tposP, tpos);
    switch (m_level) {
    case 3: {
        int i;

        for (i = 0; i < elmNum; i++) {
            if (elements[i].elm->m_delFlag) {
                continue;
            }

            if (--elements[i].interval <= 0) {
                if (!generateSEOne) {
                    ccSeOn3D(0x3F, m_tPos);
                    m_generateSEOne = 1;
                }

                elm = elements[i].elm;
                elm->Main();
                sceVu0CopyVector(sp, elm->m_sp);
                sceVu0CopyVector(ep, elm->m_ep);
                sceVu0CopyVector(pos, elm->m_pos);
                ccTransPosW2P(spP, sp);
                ccTransPosW2P(epP, ep);
                ccTransPosW2P(posP, pos);
                switch (elements[i].status) {
                case 0: {
                    int fadeEnd = elm->AnimateFade();
                    int scaleEnd = elm->AnimateScale();

                    if (fadeEnd && scaleEnd) {
                        if (i == 0) {
                            MoveSE(elements[i].elm->m_pos);
                        }

                        elements[i].status++;
                    }
                    break;
                }
                case 1:
                    if (elements[i].life-- < 0 || elm->AnimatePos()) {
                        sceVu0FVECTOR v;

                        elements[i].status++;
                        ClearVector(elm->m_speed);
                        sceVu0SubVector(elm->m_speed, m_tPos, elm->m_pos);
                        sceVu0ScaleVector(elm->m_speed, elm->m_speed, 0.1f);
                        sceVu0CopyVector(elm->m_sp, elm->m_pos);
                        sceVu0CopyVector(elm->m_ep, m_tPos);
                        elm->m_posFlag = 1;
                        sceVu0ScaleVector(v, elm->m_speed, 2.0f);
                        SetSpeedRamp(elm, elm->m_speed, v, 15.0f);
                        elements[i].life = 30;
                    }
                    break;
                case 2:
                    if (elements[i].life-- < 0 || elm->AnimatePos()) {
                        Shock3(pos);
                        if (i == elmNum - 1 && m_attr == 0x40) {
                            ccParticleGeneratorParam* gen;
                            ccParticleForceFieldParam* ff;
                            ccParticleGenerator* gp;

                            gen = &effElementGeneratorTbl[2];
                            ff = &effElementFFTbl[8];

                            // Relies on MWCC argument order: force fields 9, then 8
                            gp = new ccParticleGenerator(gen, ff, ff++, 0, 0);
                            if (gp) {
                                sceVu0CopyVector(gp->pos, m_tPos);
                                gp->pTexMod = 0x9C;
                                startParticleGenerator(gp);
                            }
                        }

                        ShockSE();
                        elm->m_delFlag = 1;
                        if (checkCameraShakeRange(m_tPos)) {
                            ccMenu->menuNoiz->SetNoizBs(20);
                            cameraShake(2, 2, 20, 2);
                        }
                    }
                    break;
                }
            }

            allEnd = 0;
        }

        if (allEnd) {
            m_delFlag = 1;
        }
        break;
    }
    case 4: {
        int allCrash;
        int allClash = 1;

        allCrash = 0; // UNUSED: for DWARF
        switch (m_proccess) {
        case 0: {
            int i;

            for (i = 0; i < elmNum; i++) {
                elm = ConvergenceElementAt(elements, i);
                if (elm->m_delFlag) {
                    continue;
                }

                elm->Main();
                sceVu0CopyVector(sp, elm->m_sp);
                sceVu0CopyVector(ep, elm->m_ep);
                sceVu0CopyVector(pos, elm->m_pos);
                ccTransPosW2P(spP, sp);
                ccTransPosW2P(epP, ep);
                ccTransPosW2P(posP, pos);
                switch (elements[i].status) {
                case 0:
                    if (--elements[i].interval <= 0) {
                        int fadeEnd;
                        int scaleEnd;

                        if (!generateSEOne) {
                            m_generateSEOne = 1;
                            ccSeOn3D(0x3F, elements[i].elm->m_pos);
                        }

                        fadeEnd = elm->AnimateFade();
                        scaleEnd = elm->AnimateScale();
                        if (fadeEnd && scaleEnd) {
                            if (m_attr == 3) {
                                if (!(i & 3)) {
                                    MoveSE(elm->m_pos);
                                }
                            }
                            else {
                                MoveSE(elm->m_pos);
                            }

                            elements[i].status++;
                        }
                    }

                    allClash = 0;
                    break;
                case 1:
                    if (elements[i].life-- < 0 || elm->AnimatePos()) {
                        sceVu0FVECTOR v;

                        elements[i].status++;
                        ClearVector(elm->m_speed);
                        sceVu0SubVector(elm->m_speed, m_tPos, elm->m_pos);
                        sceVu0ScaleVector(elm->m_speed, elm->m_speed, 0.1f);
                        sceVu0CopyVector(elm->m_sp, elm->m_pos);
                        sceVu0CopyVector(elm->m_ep, m_tPos);
                        elm->m_posFlag = 1;
                        sceVu0ScaleVector(v, elm->m_speed, 2.0f);
                        SetSpeedRamp(elm, elm->m_speed, v, 15.0f);
                        elements[i].life = 15;
                    }

                    allClash = 0;
                    break;
                case 2:
                    if (elements[i].life-- < 0 || elm->AnimatePos()) {
                        int ringTex = -1;

                        switch (m_attr & 0xFC) {
                        case 0x40:
                        case 8:
                            ringTex = 0xA1;
                            break;
                        case 0x10:
                            ringTex = 0xA2;
                            break;
                        case 4:
                            ringTex = 0xA7;
                            break;
                        case 0x80:
                            ringTex = 0xA5;
                            break;
                        case 0x20:
                            ringTex = 0xA4;
                            break;
                        }

                        if (ringTex != -1) {
                            ClearVector(dirc);
                            dirc[1] = ccRandF(3.1415927f);
                            dirc[2] = ccRandF(3.1415927f);
                            effSummonRingElement(pos, dirc, ringTex);
                        }

                        ShockSE();
                        elements[i].status++;
                        if (checkCameraShakeRange(m_tPos)) {
                            ccMenu->menuNoiz->SetNoizBs(20);
                            cameraShake(2, 2, 20, 2);
                        }
                    }

                    allClash = 0;
                    break;
                }
            }

            if (allClash) {
                m_proccess++;
            }
            break;
        }
        case 1: {
            ELEMENT_T* elements = m_elements;
            int i;
            sceVu0FVECTOR p;

            for (i = 0; i < elmNum; i++) {
                elements[i].elm->Main();
            }

            if (m_count++ == 30) {
                Shock4(m_tPos);
                sceVu0CopyVector(p, m_tPos);
                ccSeOn3D(0x38, p);
                ccSeOn3D(0x23, p);
                if (m_attr == 8) {
                    ccSeOn3DNote(0x42, p, 0x30);
                }

                if (checkCameraShakeRange(p)) {
                    ccMenu->menuNoiz->SetNoizBs(20);
                    cameraShake(2, 2, 20, 2);
                }

                m_delFlag = 1;
            }
            break;
        }
        }
        break;
    }
    }
}

void ccConvergenceElement::MoveSE(float* pos)
{
    if (!m_moveSEOne) {
        m_moveSEOne = 1;
        switch (m_attr) {
        case 0x80:
            ccSeOn3DNote(0xBB, m_tPos, 0x48);
            break;
        default:

            ccSeOn3D(0x40, pos);
            break;
        }
    }
}

void ccConvergenceElement::ShockSE()
{
    sceVu0FVECTOR pos;

    sceVu0CopyVector(pos, m_tPos);

    switch (m_attr) {
    case 0x8:
        if (m_level == 3) {
            if (!m_shockSEOne) {

                m_shockSEOne = 1;
                ccSeOn3DNote(0x42, pos, 0x30);
                ccSeOn3D(0x23, pos);
                ccSeOn3DNote(0x38, pos, 0x48);
            }
        }
        else {
            ccSeOn3D(0x41, pos);
        }

        break;

    case 0x80:
        ccSeOn3DNote(0xAA, m_tPos, 0x34);
        break;

    default:
        effSkillBreakSE(pos, m_attr);
        break;
    }
}

void ccConvergenceElement::Shock3(float* _pos)
{
    sceVu0FVECTOR r;
    float v;


    ClearVector(r);
    r[0] = DEG2RAD(-0x4000);
    r[2] = ccRandF(3.1415927f);
    v = 45.0f;

    switch (m_attr & 0xFC) {
    case 0x8:
        effRadiateSomething2(_pos, r, v, m_attr & 0xFC, m_level * 5 / 2);
        break;


    case 0x10:
        effSmokeRock(_pos, r, v, 0, 1, 0);
        effRadiateSomething2(_pos, r, v, m_attr, 1);
        break;
    }
}

void ccConvergenceElement::Shock4(float* _pos)
{
    sceVu0FVECTOR r;
    float v;


























































    ClearVector(r);
    r[0] = DEG2RAD(-0x4000);
    r[2] = ccRandF(3.1415927f);
    v = 45.0f;

    switch (m_attr) {
    case 0x10: {
        ccEffectElement* eff;
        sceVu0FVECTOR spd;
        float s;

        ClearVector(spd);
        s = 5.0f;
        eff = effExplode3(_pos, spd, s, 0);
        if (eff) {
            eff->SetScaleAnm(1.0f, s, 15.0f);
        }
        break;
    }
    case 0x8: {
        ccEffectElement* eff;
        sceVu0FVECTOR spd;
        float s;
        ClearVector(spd);
        s = 5.0f;
        eff = effExplode3(_pos, spd, s, 1);
        if (eff) {
            eff->SetScaleAnm(1.0f, s, 15.0f);
        }
        effRadiateSomething(_pos, r, v, m_attr & 0xFC, m_level * 5 / 2);


        break;
    }
    case 0x20: {
        ccEffectElement* eff;
        sceVu0FVECTOR spd;
        float s;
        ClearVector(spd);
        s = 5.0f;
        eff = effExplode3(_pos, spd, s, 3);
        if (eff) {
            eff->SetScaleAnm(1.0f, s, 15.0f);
        }

        break;
    }
    case 0x40: {
        ccEffectElement* eff;
        sceVu0FVECTOR spd;
        float s;
        ClearVector(spd);
        s = 5.0f;
        eff = effExplode3(_pos, spd, s, 2);
        if (eff) {
            eff->SetScaleAnm(1.0f, s, 15.0f);
        }
        ccParticleGeneratorParam* gen;
        ccParticleForceFieldParam* ff;
        ccParticleGenerator* gp;
        gen = &effElementGeneratorTbl[2];
        ff = &effElementFFTbl[8];


        gp = new ccParticleGenerator(gen, ff, ff++, 0, 0);
        if (gp) {
            sceVu0CopyVector(gp->pos, m_tPos);
            gp->pTexMod = 0x9C;
            startParticleGenerator(gp);
        }

        effRadiateSomething(_pos, r, v, m_attr & 0xFC, m_level * 5 / 2);


        break;
    }
    case 0x80: {
        ccEffectElement* eff;
        sceVu0FVECTOR spd;
        float s;
        ClearVector(spd);
        s = 5.0f;
        eff = effExplode3(_pos, spd, s, 4);
        if (eff) {
            eff->SetScaleAnm(1.0f, s, 15.0f);
        }
        effRadiateSomething(_pos, r, v, m_attr & 0xFC, m_level * 5 / 2);
        break;
    }
    }

    if (checkCameraShakeRange(m_tPos)) {
        ccMenu->menuNoiz->SetNoizBs(20);
        cameraShake(2, 2, 20, 2);
    }
}

// Magic circle, energy column, and the attribute's summon
ccSummonsSystemElement::ccSummonsSystemElement(ccSkill* skillPtr, int attr, int level)
{
    int energyTex;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR gp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR rp;
    sceVu0FVECTOR fp;
    sceVu0CopyVector(tpos, skillPtr->tPos);

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_attr = attr & 0xFC;
    m_level = level;
    sceVu0CopyVector(m_pos, tpos);


    switch (m_attr) {
    case 0x10:
        m_effSummon = new ccFireSummonElement(skillPtr, level);
        energyTex = 0x87;

        break;
    case 0x8:

        m_effSummon = new ccWaterSummonsElement(skillPtr, level);
        energyTex = 0x86;
        break;
    case 0x40:

        m_effSummon = new ccThunderSummonsElement(skillPtr, level);
        energyTex = 0x88;
        break;
    case 0x20:

        m_effSummon = new ccTreeSummonsElement(skillPtr, level);
        energyTex = 0x89;
        break;
    case 0x80:

        m_effSummon = new ccDarkSummonsElement(skillPtr, level);
        energyTex = 0x8A;
        break;
    case 0x4:

        m_effSummon = new ccSoilSummonsElement(skillPtr, level);
        energyTex = 0x8C;
        break;
    default:


        m_effSummon = new ccGoblinSummonsElement(skillPtr, level);
        energyTex = 0x8B;
        break;
    }








    sceVu0CopyVector(tpos, skillPtr->tPos);
    tpos[2] += 10.0f;
    m_effCircle = new ccMagicCircleElement(attr);
    sceVu0CopyVector(m_effCircle->m_pos, tpos);
    m_effCircle->m_transparency = 0.0f;
    m_effCircle->SetScale(0.0f);
    m_effCircle->SetScaleRamp(0.33333334f, 5.0f);
    m_effCircle->SetFadeRamp(1.0f, 0.06666667f);
    ccEffectElementManager::GetInstance()->Entry(m_effCircle);





    gp[0] = 3.0f;
    gp[1] = 1.0f;
    gp[2] = m_level * 80;
    gp[3] = 0.0f;


    vp[0] = 10.0f;
    vp[1] = 0.5f;
    vp[2] = 100.0f;
    vp[3] = 1.0f;


    rp[0] = 100.0f;
    rp[1] = 20.0f;
    rp[2] = 500.0f;
    rp[3] = 0.5f;


    fp[0] = 15.0f;
    fp[1] = 30.0f;
    fp[2] = 15.0f;
    fp[3] = 1.0f;

    effEnergyGrow(m_pos, gp, vp, rp, fp, 60, energyTex);

    ccSeOn3DNote(0x38, m_pos, 0x48);
}

ccSummonsSystemElement::~ccSummonsSystemElement()
{
    if (m_effSummon) {
        delete m_effSummon;
    }
}

void ccSummonsSystemElement::Main()
{
    if (!PC_IsFixedTick()) {
        if (m_count >= 30 && !m_effSummon->m_delFlag) {
            m_effSummon->Main();
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ccMagicCircleElement* eff = m_effCircle;
    int fadeEnd;
    int scaleEnd;
    if (eff) {
        fadeEnd = 0;


        switch (eff->m_status[0]) {
        case 1:
            if (m_count++ == 60) {
                eff->FadeOut(0.0f, 30.0f);
                eff->m_status[0]++;
            }
            break;

        case 3:
            fadeEnd = 1;
            break;
        }


        if (eff->m_status[1]) {
            scaleEnd = 1;
        }

        if (fadeEnd) {
            eff->m_delFlag = 1;
            m_effCircle = 0;
            m_proccess++;
        }
    }

    if (m_count >= 30) {
        if (!m_effSummon->m_delFlag) {
            m_effSummon->Main();
        }
        else if (!m_effCircle) {
            m_delFlag = 1;
        }
    }
}

// Starts on the floor below the target, if any
ccDarkUpheavalMngrElement::ccDarkUpheavalMngrElement(ccSkill* skillPtr, int level)
{
    int attr;
    ccEffectElement* elm;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR epP;
    attr = 0; // UNUSED: for DWARF
    elm = 0; // UNUSED: for DWARF
    m_skillPtr = skillPtr;
    m_level = level;
    m_target = skillPtr->target;
    m_attr = skillPtr->param->type & 0xFC;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);




    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);



    sceVu0CopyVector(epP, tposP);
    epP[2] -= 500.0f;
    ccTransPosP2W(ep, epP);
    if (ccHitCheckLM2(tpos, ep, 0x20000000) != -1.0f) {
        sceVu0CopyVector(m_pos, ep);
        sceVu0CopyVector(m_sp, ep);
        sceVu0CopyVector(m_ep, ep);
    }
    else {
        sceVu0CopyVector(m_pos, tpos);
        sceVu0CopyVector(m_sp, tpos);
        sceVu0CopyVector(m_ep, tpos);
    }
}

ccDarkUpheavalMngrElement::~ccDarkUpheavalMngrElement()
{
}

void ccDarkUpheavalMngrElement::Main()
{
    if (!PC_IsFixedTick()) {
        return;
    }

    int count, level, s;
    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }










    count = m_count++;
    level = m_level;






    if (count == 0) {
        ccSeOn3DNote(0xBF, m_pos, 0x48);
    }





    if (count == 0x14 || count == 0x16 || count == 0x18 || count == 0x1A) {
        _Entry(s = (count - 0x14) / 2 + 1);
    }
    if (count == 0x28 || count == 0x2A || count == 0x2C || count == 0x2E) {
        _Entry(s = (count - 0x28) / 2 + 5);
    }
    if (count == 0x3C || count == 0x3E || count == 0x40 || count == 0x42) {
        _Entry(s = (count - 0x3C) / 2 + 9);
    }
    if (level == 4 && (count == 0x50 || count == 0x52 || count == 0x54 || count == 0x56)) {
        _Entry(s = (count - 0x50) / 2 + 13);
    }












    if (count == 0x50 || count == 0x64 || count == 0x78 || (level == 4 && count == 0x8C)) {




        if (ccSkillEntryCheck(m_skillPtr)) {


            SkillDamage(m_skillPtr);
        }




        ccSeOn3DNote(0xAB, m_tPos, 0x38);
    }










    if ((level == 3 && count == 0x7E) || (level == 4 && count == 0x92)) {


        m_delFlag = 1;
    }
}

// Dark hand at slot s (1-16), four per ring
ccEffectElement* ccDarkUpheavalMngrElement::_Entry(int s)
{
    ccEffectElement* elm;
    float d, r;
    sceVu0FVECTOR pp, rr;
    int sc;
    short pillarDegTbl[16] = { 0, -0x8000, 0x4000, -0x4000, 0x6000, -0x2000, 0x2000, -0x6000, -0x4000, 0x4000, 0, -0x8000, 0x2000, -0x6000, 0x6000, -0x2000 };


    sc = 0; // UNUSED: for DWARF

    elm = new ccDarkHandElement;



    elm->m_life = 80;


    if (s < 5) {
        r = 150.0f;
    }
    else if (s < 9) {
        r = 200.0f;
    }
    else if (s < 13) {
        r = 300.0f;
    }
    else {
        r = 400.0f;
    }
    d = DEG2RAD(pillarDegTbl[s - 1]);
    sceVu0CopyVector(pp, m_pos);
    pp[0] += r * cosf(d);
    pp[1] += r * sinf(d);
    sceVu0CopyVector(elm->m_pos, pp);
    sceVu0CopyVector(elm->m_sp, pp);


    ZeroVector(rr);
    rr[2] = DEG2RAD(RAD2DEG(d) + 0x7FFF + 0x4001);
    sceVu0CopyVector(elm->m_dirc, rr);


    elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 1.0 + fabs(ccRandF(1.5f));

    if (ccEffectElementManager::GetInstance()->Entry(elm) == false) {
        delete elm;
        elm = 0;
    }


























    return elm;
}

ccIceUpheavalMngrElement::ccIceUpheavalMngrElement(ccSkill* skillPtr, int level)
{
    m_skillPtr = skillPtr;
    m_attr = skillPtr->param->type & 0xFC;
    m_level = level;
    m_target = skillPtr->target;

    sceVu0CopyVector(m_pos, skillPtr->tPos);
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);

    for (int i = 0; i < 128; i++) {
        m_elements[i].elm = 0;
        m_elements[i].status = 0;
    }

    m_bigIce = 0;

    switch (level) {
    case 3:
        _SetupLevel3();
        break;
    case 4:

        _SetupLevel4();
        break;
    }
}

ccIceUpheavalMngrElement::~ccIceUpheavalMngrElement()
{

    delete m_bigIce;
    for (int i = 0; i < 128; i++) {
        if (m_elements[i].elm) {
            delete m_elements[i].elm;
        }
    }
}

// Bursts the ice into debris and rings
void ccIceUpheavalMngrElement::Delete()
{
    sceVu0FVECTOR d;
    float v = 45.0f;
    ccEffect* eff;
    sceVu0FVECTOR s;
    ClearVector(s);
    for (int i = 0; i < 8; i++) {
        d[1] = 0.7853982f;
        d[2] = ccRandF(3.1415927f);
        s[0] = s[1] = s[2] = fabs(ccRandF(2.0f)) + 1.0;
        eff = effRadiateSomething(m_pos, d, v, 8, 4);
        if (eff) {
            sceVu0CopyVector(eff->scale, s);
        }
    }
    for (int i = 0; i < 24; i++) {
        d[1] = DEG2RAD(-0x4000);
        d[2] = ccRandF(3.1415927f);
        s[0] = s[1] = s[2] = fabs(ccRandF(2.0f)) + 1.0;
        eff = effRadiateSomething2(m_pos, d, v, 8, 4);
        if (eff) {
            sceVu0CopyVector(eff->scale, s);
        }
    }

    for (int i = 0; i < 5; i++) {
        d[1] = 0.7853982f;
        d[2] = ccRandF(3.1415927f);

        effSummonRingElement(m_pos, d, 0xA1);
    }

    m_delFlag = 1;
}

void ccIceUpheavalMngrElement::Main()
{

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }
    switch (m_level) {
    case 3:
        _Level3();
        break;
    case 4:

        _Level4();
        break;
    }
}

void ccIceUpheavalMngrElement::_Level3()
{
    if (!PC_IsFixedTick()) {
        for (int i = 0; i < 128; i++) {
            if (m_elements[i].status) {
                m_elements[i].elm->Main();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccEffectElement* elm;
    int fadeEnd;
    int scaleEnd;
    int allEnd = fadeEnd = 1;
    int i;
    for (i = 0; i < 128; i++) {
        if (elements[i].status) {
            elm = elements[i].elm;
            elm->Main();
            fadeEnd = elm->AnimateFade();
            scaleEnd = elm->AnimateScale();
            if (!fadeEnd || !scaleEnd) {
                allEnd = 0;
            }
        }
    }


    switch (m_proccess) {
    case 0:
        if (m_count++ == 15) {
            m_count = 0;
            m_proccess++;
        }
        break;
    case 1: {


        int GENERATE[4] = { 8, 16, 24, 32 };
        int DAMAGE[2] = { 12, 24 };
        int count = m_count++;

        if (count == GENERATE[0] || count == GENERATE[1] || count == GENERATE[2] || count == GENERATE[3]) {




            if (_Entry(32, 11) == -1) {
                m_proccess++;
                m_count = 0;
            }



            ccSeOn3DNote(0x38, m_tPos, 0x43);


            if (checkCameraShakeRange(m_tPos)) {

                cameraShake(2, 2, 10, 2);
            }


            ccMenu->menuNoiz->SetNoizBs(20);
        }


        if (count == DAMAGE[0] || count == DAMAGE[1]) {


            if (ccSkillEntryCheck(m_skillPtr)) {


                SkillDamage(m_skillPtr);
            }
        }





        break;
    }
    case 2:
        if (allEnd && m_count++ == 30) {


            ccSeOn3DNote(0x42, m_tPos, 0x30);
            ccSeOn3D(0x23, m_tPos);

            if (checkCameraShakeRange(m_tPos)) {

                cameraShake(2, 2, 30, 0);
            }

            if (ccSkillEntryCheck(m_skillPtr)) {


                SkillDamage(m_skillPtr);
            }



            Delete();
        }
        break;
    }
}

void ccIceUpheavalMngrElement::_Level4()
{
    if (!PC_IsFixedTick()) {
        m_bigIce->Main();
        for (int i = 0; i < 128; i++) {
            if (m_elements[i].status) {
                m_elements[i].elm->Main();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ccEffectElement* bigIce = m_bigIce;

    ELEMENT_T* elements = m_elements;
    ccEffectElement* elm;
    int fadeEnd = 1;
    int scaleEnd;
    int allEnd = fadeEnd;
    int count = m_count++;
    int i;

    bigIce->Main();


    for (i = 0; i < 128; i++) {
        if (elements[i].status) {
            elm = elements[i].elm;
            elm->Main();
            fadeEnd = elm->AnimateFade();
            scaleEnd = elm->AnimateScale();
            if (!fadeEnd || !scaleEnd) {
                allEnd = 0;
            }
        }
    }

    switch (m_proccess) {
    case 0:
        if (count == 0) {
            ccSeOn3D(0xE3, m_tPos);
        }
        else if (count == 15) {
            ccParticleGenerator* gp;
            ccParticleGeneratorParam* gen;
            ccParticleForceFieldParam* ff;
            gen = &effElementGeneratorTbl[10];
            ff = &effElementFFTbl[18];
            gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
            sceVu0CopyVector(gp->pos, m_pos);
            gp->pTexMod = 0x73;
            startParticleGenerator(gp);


            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            m_proccess++;
            m_count = 0;
        }

        bigIce->AnimateFade();

        break;
    case 1:

        if (bigIce->AnimateScale()) {
            m_count = 0;
            m_proccess++;
        }
        break;
    case 2:

        if ((count & 7) == 7) {




            if (_Entry(0x80, 0x2B) == -1) {
                m_count = 0;
                m_proccess++;
            }
            if (count == 15 || count == 23 || count == 31) {


                ccSeOn3DNote(0x38, m_tPos, 0x43);

                if (checkCameraShakeRange(m_tPos)) {

                    cameraShake(0, 2, 10, 0);
                }

                if (ccSkillEntryCheck(m_skillPtr)) {


                    SkillDamage(m_skillPtr);
                }
            }
        }





        break;
    case 3:

        if (allEnd && count == 15) {


            ccSeOn3D(0x23, m_tPos);
            ccSeOn3DNote(0x42, m_tPos, 0x30);

            if (checkCameraShakeRange(m_tPos)) {

                cameraShake(2, 2, 10, 0);
            }

            if (ccSkillEntryCheck(m_skillPtr)) {


                SkillDamage(m_skillPtr);
            }



            Delete();
        }
        break;
    }
}

// Claims cnt free slots; returns the last, or -1 if full
int ccIceUpheavalMngrElement::_Entry(int elmMax, int cnt)
{
    int index;
    ELEMENT_T* elements;
    int i;

    index = -1;
    elements = m_elements;

    while (cnt--) {
        index = -1;

        for (i = 0; i < elmMax; i++) {
            if (!elements[i].status) {
                index = i;
                break;
            }
        }

        if (index == -1) {
            return -1;
        }

        elements[index].status = 1;
    }

    return index;
}

void ccIceUpheavalMngrElement::_SetupLevel3()
{
    ccEffectElement* elm;
    ELEMENT_T* elements = m_elements;
    sceVu0FVECTOR ss;
    sceVu0FVECTOR es;
    int i;
    ClearVector(ss);
    ClearVector(es);

    es[0] = es[1] = 1.0f;
    es[2] = 5.0f;
    for (i = 0; i < 32; i++) {
        elm = new ccIceElement(6);


        sceVu0CopyVector(elm->m_pos, m_pos);


        elm->m_dirc[1] = fabs(ccRandF(3.1415927f));
        elm->m_dirc[2] = ccRandF(3.1415927f);

        elm->SetScaleAnm(ss, es, 8.0f);
        elm->SetFade(0.0f, 1.0f, 4.0f);

        elements[i].elm = elm;
        elements[i].status = 0;
    }
}

// Big ice block ringed by shards
void ccIceUpheavalMngrElement::_SetupLevel4()
{
    sceVu0FVECTOR ss;
    sceVu0FVECTOR es;
    float r;
    float yrad;
    float zrad;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR accel;
    ccEffectElement* elm;
    ELEMENT_T* elements;
    int i;
    r = 300.0f;



    ccTransPosW2P(posP, m_pos);

    ClearVector(ss);
    ClearVector(es);
    ClearVector(accel);
    ss[0] = ss[1] = 3.0f;
    ss[2] = 0.01f;
    es[0] = es[1] = 3.0f;
    es[2] = 10.0f;
    accel[2] = 0.05f;


    m_bigIce = new ccIceElement(8);
    sceVu0CopyVector(m_bigIce->m_pos, m_pos);
    m_bigIce->SetScaleAnm(ss, es, 15.0f);
    sceVu0CopyVector(m_bigIce->m_scaleAccel, accel);
    m_bigIce->SetFade(0.0f, 1.0f, 15.0f);


    elements = m_elements;


    ClearVector(ss);
    ClearVector(es);

    es[0] = es[1] = 1.0f;
    for (i = 0; i < 128; i++) {
        elm = new ccIceElement(8);


        yrad = fabs(ccRandF(0.9424779f)) - 1.5707964f;
        zrad = ccRandF(3.1415927f);
        elm->m_dirc[1] = yrad;
        elm->m_dirc[2] = zrad;


        zrad += 1.5707964f;
        if (zrad > 3.1415927f) {
            zrad -= 6.2831855f;
        }
        sceVu0CopyVector(spP, posP);
        spP[0] += r * cosf(zrad);
        spP[1] += r * sinf(zrad);
        ccTransPosP2W(elm->m_pos, spP);


        es[2] = 2.0f;
        elm->SetScaleAnm(ss, es, 8.0f);
        elm->SetFade(0.0f, 1.0f, 4.0f);

        elements[i].elm = elm;
        elements[i].status = 0;
    }
}

ccTreeUpheavalMngrElement::ccTreeUpheavalMngrElement(ccSkill* skillPtr, int level)
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    m_skillPtr = skillPtr;
    m_level = level;
    m_target = skillPtr->target;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);



    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, skillPtr->tPos);

    sceVu0CopyVector(m_pos, tpos);
    sceVu0CopyVector(m_sp, tpos);

    m_bigTree = 0;
    m_gpLeaf = 0;
    m_anmRoots = 0;

    switch (level) {
    case 3:
        _SetupLevel3();
        break;

    case 4:
        _SetupLevel4();
        break;
    }
}

ccTreeUpheavalMngrElement::~ccTreeUpheavalMngrElement()
{
    if (m_gpLeaf) {
        m_gpLeaf->pauseFlag = 0;
        m_gpLeaf->ParticleKill();
    }
    if (m_bigTree) {
        delete m_bigTree;
    }
    if (m_anmRoots) {
        delete m_anmRoots;
    }
}

void ccTreeUpheavalMngrElement::Main()
{

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }
    if (m_level == 3) {
        _Level3();
    }
    else {
        _Level4();
    }
}

void ccTreeUpheavalMngrElement::_Level3()
{
    if (!PC_IsFixedTick()) {
        return;
    }

    // Unused
    int level = m_level;

    int count = m_count++;
    int s;

















    if (count == 0x23 || count == 0x25 || count == 0x27 || count == 0x29) {
        ccEffectElement* elm;
        s = (count - 0x23) / 2 + 1;

        elm = _EntryLevel4(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;
        }
    }
    else if (count == 0x37 || count == 0x39 || count == 0x3B || count == 0x3D) {
        ccEffectElement* elm;
        s = (count - 0x37) / 2 + 5;

        elm = _EntryLevel4(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;
        }
    }
    else if (count == 0x4B || count == 0x4D || count == 0x4F || count == 0x51) {
        ccEffectElement* elm;
        s = (count - 0x4B) / 2 + 9;
        elm = _EntryLevel4(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;
        }
    }








    if (count == 0x31 || count == 0x45 || count == 0x59) {



        if (ccSkillEntryCheck(m_skillPtr)) {


            SkillDamage(m_skillPtr);
        }





        ccSeOn3DNote(0x38, m_tPos, 0x43);

        if (checkCameraShakeRange(m_tPos)) {

            cameraShake(0, 2, 10, 0);
        }
    }


    else if (count == 0x6F) {

        m_delFlag = 1;
    }
}

// Big tree lifts, four tree rings with damage, then shrinks
void ccTreeUpheavalMngrElement::_Level4()
{
    ccAnimateObject* animate = &m_treeAnimate;
    ccClump* bigTree = m_bigTree;
    ccAnm* roots = m_anmRoots;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR scale;
    sceVu0FVECTOR dirc;
    float t;
    int cnt; // Unused
    int LIFTUP = 14;
    int STOP = 17;
    int WAIT = 27;
    sceVu0CopyVector(pos, animate->m_pos);
    sceVu0CopyVector(dirc, animate->m_dirc);
    sceVu0CopyVector(scale, animate->m_scale);
    t = animate->GetTransparency();

    bigTree->SetMatrix_PosRotZYXScale(pos, dirc, scale);
    bigTree->SetTransparency(t);
    bigTree->Draw();

    roots->AnimateForward();
    sceVu0ScaleVector(scale, scale, 0.5f);
    roots->SetMatrix_PosRotZYXScale(pos, dirc, scale);
    roots->localtp = t;
    roots->Draw();
    if (!PC_IsFixedTick()) {
        return;
    }

    PcFixedDtScope pcFixed;
    switch (m_proccess) {
    case 0: {
        sceVu0FVECTOR spP;
        int moveEnd;
        int fadeEnd;
        int scaleEnd;
        cnt = m_count++;


        moveEnd = 0;

        ccTransPosW2P(spP, m_sp);
        sceVu0CopyVector(offset, m_treeOffset);

        if (cnt == 0) {
            offset[2] = -500.0f;
            animate->m_speed[0] = animate->m_speed[1] = animate->m_speed[2] = 45.0f;


            ccSeOn3D(0x38, m_tPos);
            ccSeOn3D(0x43, m_tPos);
        }
        else {
            offset[2] += 25.0f;
            if (offset[2] >= 0.0f) {
                offset[2] = 0.0f;
                moveEnd = 1;
            }
        }


        sceVu0AddVector(spP, spP, offset);
        sceVu0CopyVector(m_treeOffset, offset);
        ccTransPosP2W(animate->m_pos, spP);

        fadeEnd = animate->AnimateFade();
        scaleEnd = animate->AnimateScale();
        if (fadeEnd && scaleEnd && moveEnd) {
            m_gpLeaf->pauseFlag = 0;
            m_count = 0;
            m_proccess++;
        }

        break;
    }
    case 1: {
        // Unused
        int level = m_level;


        int count = m_count++;
        int s;













        if (count == 0x23 || count == 0x25 || count == 0x27 || count == 0x29) {
            s = (count - 0x23) / 2 + 1;
            _EntryLevel4(s);
        }
        else if (count == 0x37 || count == 0x39 || count == 0x3B || count == 0x3D) {
            s = (count - 0x37) / 2 + 5;
            _EntryLevel4(s);
        }
        else if (count == 0x4B || count == 0x4D || count == 0x4F || count == 0x51) {
            s = (count - 0x4B) / 2 + 9;
            _EntryLevel4(s);
        }
        else if (count == 0x5F || count == 0x61 || count == 0x63 || count == 0x65) {
            s = (count - 0x5F) / 2 + 13;
            _EntryLevel4(s);
        }








        if (count == 0x31 || count == 0x45 || count == 0x59 || count == 0x6D) {




            if (ccSkillEntryCheck(m_skillPtr)) {


                SkillDamage(m_skillPtr);
            }





            ccSeOn3DNote(0x38, m_tPos, 0x43);

            if (checkCameraShakeRange(m_tPos)) {

                cameraShake(0, 2, 10, 0);
            }
        }


        if (count == 0x83) {

            animate->SetFade(1.0f, 0.0f, 10.0f);
            animate->SetScaleAnm(5.0f, 0.0f, 10.0f);
            m_proccess++;
        }


        break;
    }
    case 2: {

        int fadeEnd = animate->AnimateFade();
        int scaleEnd = animate->AnimateScale();

        if (fadeEnd && scaleEnd) {
            m_delFlag = 1;
        }
        break;
    }
    }
}

// Tree at slot s (1-16), four per ring
ccEffectElement* ccTreeUpheavalMngrElement::_EntryLevel4(int s)
{
    ccEffectElement* eff;
    float d;
    float r;
    sceVu0FVECTOR pp;
    sceVu0FVECTOR rr;
    short pillarDegTbl[16] = { 0, -0x8000, 0x4000, -0x4000, 0x6000, -0x2000, 0x2000, -0x6000, -0x4000, 0x4000, 0, -0x8000, 0x2000, -0x6000, 0x6000, -0x2000 };




    eff = new ccTreeUpheavalElement(-1);

    if (eff) {

        eff->m_life = 80;


        if (s < 5) {
            r = 450.0f;
        }
        else if (s < 9) {
            r = 500.0f;
        }
        else if (s < 13) {
            r = 600.0f;
        }
        else {
            r = 700.0f;
        }
        d = DEG2RAD(pillarDegTbl[s - 1]);

        ccTransPosW2P(pp, m_sp);
        pp[0] += r * cosf(d);
        pp[1] += r * sinf(d);
        sceVu0CopyVector(eff->m_sp, pp);
        ccTransPosP2W(pp, pp);
        sceVu0CopyVector(eff->m_pos, pp);
        sceVu0CopyVector(eff->m_sp, pp);


        ZeroVector(rr);
        rr[2] = DEG2RAD(RAD2DEG(d) + 0x7FFF + 0x4001);
        sceVu0CopyVector(eff->m_dirc, rr);























        if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
            delete eff;
            eff = 0;
        }
    }

    return eff;
}

void ccTreeUpheavalMngrElement::_SetupLevel3()
{
}

// One big tree with roots and falling leaves
void ccTreeUpheavalMngrElement::_SetupLevel4()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    ccAnimateObject* animate = &m_treeAnimate;
    sceVu0FVECTOR gpos;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    ccParticleGenerator* gp;
    m_bigTree = new ccClump;
    m_bigTree->Init((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_x407_1", 0));
    m_bigTree->SetShadowSw(0);

    animate->SetFade(0.0f, 1.0f, 15.0f);
    animate->SetScaleAnm(0.0f, 5.0f, 15.0f);
    sceVu0CopyVector(animate->m_pos, m_pos);

    ClearVector(m_treeOffset);
    m_anmRoots = new ccAnm;
    m_anmRoots->SetAnm(ccsc, "ANM_x403", 0);






    sceVu0CopyVector(gpos, m_pos);
    gpos[2] += 400.0f;
    gen = &effElementGeneratorTbl[7];
    ff = &effElementFFTbl[15];
    gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
    sceVu0CopyVector(gp->pos, gpos);
    m_gpLeaf = gp;
    startParticleGenerator(gp);
    gp->pauseFlag = 1;
}

ccSoilUpheavalMngrElement::~ccSoilUpheavalMngrElement()
{
}

void ccSoilUpheavalMngrElement::Main()
{
    if (!PC_IsFixedTick()) {
        return;
    }

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }
    if (m_level == 3) {
        _Level3();
    }
    else {
        _Level4();
    }
}

void ccSoilUpheavalMngrElement::_Level3()
{
    // Unused
    int level = m_level;

    int count = m_count++;
    int s;

















    if (count == 0x23 || count == 0x25 || count == 0x27 || count == 0x29) {
        ccEffectElement* elm;
        s = (count - 0x23) / 2 + 1;
        elm = _Entry(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 2.0f;
        }
    }
    else if (count == 0x37 || count == 0x39 || count == 0x3B || count == 0x3D) {
        ccEffectElement* elm;
        s = (count - 0x37) / 2 + 5;

        elm = _Entry(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 2.0f;
        }
    }
    else if (count == 0x4B || count == 0x4D || count == 0x4F || count == 0x51) {
        ccEffectElement* elm;
        s = (count - 0x4B) / 2 + 9;

        elm = _Entry(s);
        if (elm) {
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 2.0f;
        }
    }










    if (count == 0x31 || count == 0x45 || count == 0x59) {




        if (ccSkillEntryCheck(m_skillPtr)) {


            SkillDamage(m_skillPtr);
        }





        ccSeOn3DNote(0x38, m_tPos, 0x43);

        if (checkCameraShakeRange(m_tPos)) {

            cameraShake(0, 2, 10, 0);
        }
    }


    else if (count == 0x6F) {

        m_delFlag = 1;
    }
}

void ccSoilUpheavalMngrElement::_Level4()
{
    // UNUSED: for DWARF
    int level = m_level;

    int count = m_count++;
    int s;













    if (count == 0x23 || count == 0x25 || count == 0x27 || count == 0x29) {
        _Entry(s = (count - 0x23) / 2 + 1);
    }
    else if (count == 0x37 || count == 0x39 || count == 0x3B || count == 0x3D) {
        _Entry(s = (count - 0x37) / 2 + 5);
    }
    else if (count == 0x4B || count == 0x4D || count == 0x4F || count == 0x51) {
        _Entry(s = (count - 0x4B) / 2 + 9);
    }
    else if (count == 0x5F || count == 0x61 || count == 0x63 || count == 0x65) {
        _Entry(s = (count - 0x5F) / 2 + 13);
    }









    if (count == 0x31 || count == 0x45 || count == 0x59 || count == 0x6D) {





        if (ccSkillEntryCheck(m_skillPtr)) {


            SkillDamage(m_skillPtr);
        }





        ccSeOn3DNote(0x38, m_tPos, 0x43);

        if (checkCameraShakeRange(m_tPos)) {

            cameraShake(0, 2, 10, 0);
        }
    }



    else if (count == 0x83) {
        m_delFlag = 1;
    }
}

// Rock pillar at slot s (1-16), four per ring
ccEffectElement* ccSoilUpheavalMngrElement::_Entry(int s)
{
    ccEffectElement* eff;
    float d;
    float r;
    float sc;
    sceVu0FVECTOR pp, rr;
    short pillarDegTbl[16] = { 0, -0x8000, 0x4000, -0x4000, 0x6000, -0x2000, 0x2000, -0x6000, -0x4000, 0x4000, 0, -0x8000, 0x2000, -0x6000, 0x6000, -0x2000 };




    eff = new ccSoilUpheavalElement(-1);

    if (eff) {

        eff->m_life = 80;


        if (s < 5) {
            r = 250.0f;
            sc = 1.0f;
        }
        else if (s < 9) {
            r = 300.0f;
            sc = 2.0f;
        }
        else if (s < 13) {
            r = 400.0f;
            sc = 3.0f;
        }
        else {
            r = 500.0f;
            sc = 3.5f;
        }

        d = DEG2RAD(pillarDegTbl[s - 1]);

        ccTransPosW2P(pp, m_sp);
        pp[0] += r * cosf(d);
        pp[1] += r * sinf(d);
        ccTransPosP2W(pp, pp);
        sceVu0CopyVector(eff->m_pos, pp);
        sceVu0CopyVector(eff->m_sp, pp);


        eff->m_scale[0] = eff->m_scale[1] = eff->m_scale[2] = sc;


        ZeroVector(rr);
        rr[2] = DEG2RAD(RAD2DEG(d) + 0x7FFF + 0x4001);
        sceVu0CopyVector(eff->m_dirc, rr);
























        if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
            delete eff;
            eff = 0;
        }
    }

    return eff;
}

// Scatters explosions; level 1 puts one on the target
ccFireSummonElement::ccFireSummonElement(ccSkill* skillPtr, int level)
{
    ccEffectElement* elm;
    sceVu0FVECTOR tpos;
    int levelCount[4] = { 1, 2, 4, 16 };
    sceVu0FVECTOR spP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tposP;
    int i;
    sceVu0FVECTOR dirc;
    sceVu0CopyVector(tpos, skillPtr->tPos);

    m_level = level;
    m_target = skillPtr->target;
    m_skillPtr = skillPtr;
    sceVu0CopyVector(m_pos, tpos);
    m_elmNum = levelCount[level - 1];
    m_elements = new ELEMENT_T[m_elmNum];
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);








    ccTransPosW2P(tposP, tpos);
    tposP[2] += 280.0f;

    for (i = 0; i < m_elmNum; i++) {
        m_elements[i].elm = new ccExplodeElement(0x10);
        elm = m_elements[i].elm;

        if (m_level == 1) {
            sceVu0CopyVector(sp, tpos);
            sceVu0CopyVector(spP, tposP);
        }
        else {
            ClearVector(offset);
            offset[0] = 100.0 + fabs(ccRandF(500.0f));

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, ccRandF(3.1415927f));
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(spP, tposP, offset);
            ccTransPosP2W(sp, spP);
        }

        sceVu0CopyVector(elm->m_pos, sp);
        sceVu0CopyVector(elm->m_sp, sp);

        m_elements[i].interval = i * 5 / 2 + 1;



        ClearVector(dirc);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(sp, dirc, 0xA2);
    }
}

ccFireSummonElement::~ccFireSummonElement()
{
    for (int i = 0; i < m_elmNum; i++) {
        delete m_elements[i].elm;
    }
    if (m_elmNum == 1) {
        delete m_elements;
    }
    else {
        delete[] m_elements;
    }
}

void ccFireSummonElement::Main()
{
    if (!PC_IsFixedTick()) {
        ELEMENT_T* el = m_elements;
        for (int i = 0; i < m_elmNum; el++, i++) {
            if (!el->elm->m_delFlag && el->interval <= 0) {
                el->elm->Main();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    int allEnd = 1;
    int i;
    for (i = 0; i < m_elmNum; i++) {
        if (!elements->elm->m_delFlag) {
            if (--elements->interval <= 0) {
                if (elements->interval == 0) {
                    ccElementShock(elements->elm->m_pos, 0x10);
                    ccSeOn3D(0x23, elements->elm->m_pos);
                    if (checkCameraShakeRange(m_tPos)) {
                        ccMenu->menuNoiz->SetNoizBs(20);
                        cameraShake(2, 2, 20, 2);
                    }


                    if (i == 0 && ccSkillEntryCheck(m_skillPtr)) {
                        SkillDamage(m_skillPtr);
                    }
                }
                elements->elm->Main();
            }
            allEnd = 0;
        }
        elements++;
    }

    if (allEnd) {
        m_delFlag = 1;
    }
}

// Level 3: one ice fall; level 4: scattered bubbles
ccWaterSummonsElement::ccWaterSummonsElement(ccSkill* skillPtr, int level)
{
    int levelCount[4] = { 1, 2, 4, 16 };
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    ccEffectElement* elm;
    ELEMENT_T* elements;
    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);

    m_target = skillPtr->target;
    m_skillPtr = skillPtr;
    m_level = level;
    m_elmNum = levelCount[level - 1];
    m_elements = 0;
    m_iceFall = 0;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);


    sceVu0CopyVector(spP, tposP);
    spP[2] += 280.0f;
    ccTransPosP2W(sp, spP);
    sceVu0CopyVector(m_pos, sp);
    sceVu0CopyVector(m_sp, sp);


    if (level == 3) {
        m_iceFall = new ccFallElement(skillPtr, 8, 4);
        for (int i = 0; i < m_elmNum; i++) {
            sceVu0FVECTOR dirc;

            ClearVector(dirc);
            dirc[1] = ccRandF(3.1415927f);
            dirc[2] = ccRandF(3.1415927f);
            effSummonRingElement(sp, dirc, 0xA1);
        }
    }
    else {
        m_elements = new ELEMENT_T[m_elmNum];
        elements = m_elements;
        for (int i = 0; i < m_elmNum; i++) {
            sceVu0FVECTOR dirc;
            elm = &elements[i].elm;

            ClearVector(offset);
            offset[0] = 100.0f + ccRandF(500.0f);

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, ccRandF(3.1415927f));
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(offset, spP, offset);
            ccTransPosP2W(offset, offset);

            sceVu0CopyVector(elm->m_pos, offset);
            sceVu0CopyVector(elm->m_sp, offset);
            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 10.0f;

            elements[i].interval = i * 5 / 2 + 1;




            ClearVector(dirc);
            dirc[1] = ccRandF(3.1415927f);
            dirc[2] = ccRandF(3.1415927f);
            effSummonRingElement(sp, dirc, 0xA1);
        }
    }
}

ccWaterSummonsElement::~ccWaterSummonsElement()
{
    if (m_elements) {
        delete[] m_elements;
    }
    if (m_iceFall) {
        delete m_iceFall;
    }
}

void ccWaterSummonsElement::Main()
{

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }
    if (m_level == 3) {
        Level3();
    }
    else {
        Level4();
    }
}

void ccWaterSummonsElement::Level3()
{

    m_iceFall->Main();
    if (PC_IsFixedTick() && m_iceFall->m_delFlag) {
        if (ccSkillEntryCheck(m_skillPtr)) {
            SkillDamage(m_skillPtr);
        }
        m_delFlag = 1;
    }
}

void ccWaterSummonsElement::Level4()
{
    if (!PC_IsFixedTick()) {
        ELEMENT_T* el = m_elements;
        for (int i = 0; i < m_elmNum; el++, i++) {
            if (!el->elm.m_delFlag && el->interval <= 0) {
                el->elm.Draw();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ccEffectElement* elm;
    ELEMENT_T* elements = m_elements;
    int allEnd = 1;
    sceVu0FVECTOR r;
    float v;
    int elmNum = m_elmNum;
    int level = m_level; // UNUSED: for DWARF
    int i;
    for (i = 0; i < elmNum; i++) {


        if (!elements->elm.m_delFlag) {
            if (--elements->interval <= 0) {
                if (elements->interval == 0) {


                    ClearVector(r);
                    r[0] = DEG2RAD(-0x4000);
                    r[2] = ccRandF(3.1415927f);
                    v = 45.0f;


                    effRadiateSomething2(elements->elm.m_pos, r, v, 8, 10);



                    effSummonRingElement(elements->elm.m_pos, r, 0xA1);


                    if (!(i & 3)) {
                        ccSeOn3D(0x23, m_tPos);
                        ccSeOn3DNote(0x42, m_tPos, 0x34);
                    }

                    if (i & 1) {
                        ccElementShock(elements->elm.m_pos, 8);
                    }
                    if (i == 0 && ccSkillEntryCheck(m_skillPtr)) {
                        SkillDamage(m_skillPtr);
                    }
                }
                elm = &elements->elm;
                elm->Main();
            }

            allEnd = 0;
        }

        elements++;
    }

    if (allEnd) {
        m_delFlag = 1;
    }
}

ccThunderSummonsElement::ccThunderSummonsElement(ccSkill* skillPtr, int level)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    int levelCount[4] = { 1, 2, 8, 16 };
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR basePosP;
    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);

    sceVu0CopyVector(spP, tposP);
    spP[2] += 280.0f;
    ccTransPosP2W(sp, spP);
    sceVu0CopyVector(m_pos, sp);
    sceVu0CopyVector(m_sp, sp);
    sceVu0CopyVector(m_basePos, sp);
    sceVu0CopyVector(basePosP, spP);

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);


    m_shockSEOne = 0;

    _Init();
}

ccThunderSummonsElement::~ccThunderSummonsElement()
{
}

// Up to num small bolts at random points
void ccThunderSummonsElement::_EntryThunder(int num)
{
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    ccThunderElement* eff;
    float radius;
    int index;
    S_THUNDER_T* smallTbl = m_smallThunderTbl;
    int i;
    int n;
    for (i = 0; i < num; i++) {


        index = -1;
        for (n = 0; n < 16; n++) {
            if (!smallTbl[n].thunder) {
                index = n;
                break;
            }
        }


        if (index == -1) {
            break;
        }
        eff = new ccThunderElement;


        sceVu0CopyVector(ep, m_tPos);
        ccTransPosW2P(epP, ep);
        ccTransPosW2P(spP, m_basePos);
        spP[2] += 2000.0f;

        radius = abs(ccRandF(500.0f));


        ClearVector(offset);
        offset[0] = radius;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(epP, epP, offset);
        ccTransPosP2W(ep, epP);











        sceVu0CopyVector(spP, epP);
        spP[2] += 2000.0f;
        ccTransPosP2W(sp, spP);

        sceVu0CopyVector(eff->m_pos, sp);
        sceVu0CopyVector(eff->m_sp, sp);
        sceVu0CopyVector(eff->m_ep, ep);
        eff->m_anmIndex = 18;

        if (!ccEffectElementManager::GetInstance()->Entry(eff)) {
            delete eff;
            break;
        }


        smallTbl[index].thunder = eff;
        smallTbl[index].status = 0;
    }

    effSkillBreakSE(m_tPos, 0x40);
    ccSeOn3D(0x29, m_tPos);
}

// Aims six main bolts at the target; rings the base
void ccThunderSummonsElement::_Init()
{
    ccThunderElement* eff;
    THUNDER_T* thunder;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR epP;
    sceVu0FMATRIX mat;
    // Unused
    float rot = 0.0f;
    memset(m_smallThunderTbl, 0, sizeof(m_smallThunderTbl));


    thunder = m_thunderTbl;

    for (int i = 0; i < 6; i++) {
        eff = &thunder[i].elm;


        sceVu0CopyVector(ep, m_tPos);
        ccTransPosW2P(epP, ep);
        ccTransPosW2P(spP, m_basePos);
        spP[2] += 2000.0f;

        ClearVector(offset);
        offset[0] = abs(ccRandF(100.0f));
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(spP, spP, offset);
        ccTransPosP2W(sp, spP);

        ClearVector(offset);
        offset[0] = abs(ccRandF(100.0f));
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(epP, epP, offset);
        ccTransPosP2W(ep, epP);

        sceVu0CopyVector(eff->m_pos, sp);
        sceVu0CopyVector(eff->m_sp, sp);
        sceVu0CopyVector(eff->m_ep, ep);

        thunder[i].status = 0;
    }


    int levelCnt[4] = { 1, 2, 8, 16 };

    for (int i = 0; i < levelCnt[m_level - 1]; i++) {
        sceVu0FVECTOR dirc;

        ClearVector(dirc);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(m_basePos, dirc, 0xA3);
    }



    m_thunderTbl[0].elm.m_scale[0] = m_thunderTbl[0].elm.m_scale[1] = m_thunderTbl[0].elm.m_scale[2] = 5.0f;
}

// Level 4 rains small bolts for 60 frames first
void ccThunderSummonsElement::Main()
{
    if (!PC_IsFixedTick()) {
        if (m_level == 3 || (m_level == 4 && m_proccess == 0 && m_count > 60)) {
            THUNDER_T* tbl = m_thunderTbl;
            for (int i = 0; i < 6; tbl++, i++) {
                if (!tbl->elm.m_delFlag) {
                    tbl->elm.Draw();
                }
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    int allEnd = 1;
    int shockOn;

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }

    switch (m_level) {
    case 3: {
        ccThunderElement* thunder;
        THUNDER_T* tbl = m_thunderTbl;
        int i;

        for (i = 0; i < 6; tbl++, i++) {
            thunder = &tbl->elm;
            if (!thunder->m_delFlag) {
                thunder->Main();
                allEnd = 0;
                switch (tbl->status) {
                case 0:
                    if (thunder->m_status[0]) {
                        tbl->status++;
                        if (i == 5) {
                            effThunderShock(thunder->m_ep, 0);
                        }

                        if (checkCameraShakeRange(thunder->m_ep)) {
                            shockOn = m_shockSEOne;
                            if (!shockOn) {
                                m_shockSEOne = 1;
                                ccSeOn3DNote(0x38, m_tPos, 0x48);
                                ccSeOn3D(0x23, m_tPos);
                                effSkillBreakSE(m_tPos, 0x40);
                                ccSeOn3D(0x29, m_tPos);
                            }

                            cameraShake(2, 2, 30, 2);
                        }

                        if (i == 0 && ccSkillEntryCheck(m_skillPtr)) {
                            SkillDamage(m_skillPtr);
                        }

                        allEnd = 0;
                    }
                    break;
                }
            }
        }

        if (allEnd) {
            m_delFlag = 1;
        }
        break;
    }
    case 4: {
        sceVu0FVECTOR basePosP;

        ccTransPosW2P(basePosP, m_basePos);
        switch (m_proccess) {
        case 0: {
            ccThunderElement* thunder;
            THUNDER_T* tbl = m_thunderTbl;
            int count = m_count++;

            if (count < 60) {
                S_THUNDER_T* stbl;
                int i;

                if (!(count & 7)) {
                    _EntryThunder(2);
                }

                stbl = m_smallThunderTbl;
                for (i = 0; i < 6; stbl++, i++) {
                    thunder = stbl->thunder;
                    if (thunder) {
                        if (!stbl->status && thunder->m_status[0]) {
                            sceVu0FVECTOR v;

                            ClearVector(v);
                            effExplode3(thunder->m_ep, v, 2.0f, 2);
                            effSummonRingElement(thunder->m_ep, m_dirc, 0xC3);
                            stbl->status++;
                        }
                        else if (thunder->m_delFlag) {
                            stbl->thunder = 0;
                        }
                    }
                }
            }
            else {
                int i;

                for (i = 0; i < 6; tbl++, i++) {
                    thunder = &tbl->elm;
                    if (!thunder->m_delFlag) {
                        thunder->Main();
                        allEnd = 0;
                        switch (tbl->status) {
                        case 0:
                            if (thunder->m_status[0]) {
                                tbl->status++;
                                if (i == 5) {
                                    effThunderShock(thunder->m_ep, 0);
                                    if (ccSkillEntryCheck(m_skillPtr)) {
                                        SkillDamage(m_skillPtr);
                                    }
                                }

                                if (checkCameraShakeRange(thunder->m_ep)) {
                                    shockOn = m_shockSEOne;
                                    if (!shockOn) {
                                        m_shockSEOne = 1;
                                        ccSeOn3DNote(0x38, m_tPos, 0x48);
                                        ccSeOn3D(0x23, m_tPos);
                                        effSkillBreakSE(m_tPos, 0x40);
                                        ccSeOn3D(0x29, m_tPos);
                                    }

                                    cameraShake(2, 2, 30, 2);
                                }

                                allEnd = 0;
                            }
                            break;
                        }
                    }
                }

                if (allEnd) {
                    m_delFlag = 1;
                }
            }
            break;
        }
        }
        break;
    }
    }
}

// Level 3: 32 bats; level 4: four dark balls
ccDarkSummonsElement::ccDarkSummonsElement(ccSkill* skillPtr, int level)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR posP;

    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);

    sceVu0CopyVector(posP, tposP);
    posP[2] += 580.0f;
    ccTransPosP2W(pos, posP);

    sceVu0CopyVector(m_pos, pos);
    sceVu0CopyVector(m_sp, pos);
    sceVu0CopyVector(m_ep, tpos);

    m_darkBall = new ccDarkBallElement;
    m_darkBall->SetScale(50.0f);
    sceVu0CopyVector(m_darkBall->m_pos, pos);

    m_ballTbl = 0;
    m_elements = 0;

    switch (level) {
    case 3: {
        ELEMENT_T* elements;

        m_elements = new ELEMENT_T[32];
        elements = m_elements;
        for (int i = 0; i < 32; i++) {
            elements[i].elm.SetScale(2.0f);
            elements[i].status = 0;
        }

        break;
    }
    case 4: {
        BALL_T* ball;

        m_ballTbl = new BALL_T[4];
        ball = m_ballTbl;
        for (int i = 0; i < 4; i++) {
            ball[i].elm.Init(m_pos, 8);
            if (ball[i].elm.m_gpBall) {
                ball[i].elm.m_gpBall->pauseFlag = 1;
            }
            ball[i].status = 0;
            ball[i].splineTime = 0.0f;
            ball[i].addTime = 0.04f + ccRandF(0.01f);
            ball[i].timeMode = 0;

            sceVu0CopyVector(ball->spP, posP);
            sceVu0CopyVector(ball->epP, posP);
        }
        break;
    }
    }

    int ringNum = 16;
    sceVu0FVECTOR dirc;
    for (int i = 0; i < ringNum; i++) {
        ClearVector(dirc);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(m_pos, dirc, 0xA5);
    }


    m_batGenerateSE = 0;
    m_batShockSE = 0;
    m_smokeGenerateSEOne = 0;
}

ccDarkSummonsElement::~ccDarkSummonsElement()
{
    delete m_darkBall;
    if (m_ballTbl) {
        delete[] m_ballTbl;
    }
    if (m_elements) {
        delete[] m_elements;
    }
}

// timeMode 0: around the target; else random near m_pos
void ccDarkSummonsElement::CalcSplinePoint(BALL_T* ball)
{

    ccTransPosP2W(ball->cpP, ball->cpP);
    ccTransPosW2P(ball->spP, ball->cpP);



    float radTbl[3] = { 0.0f, 2.0943952f, -2.0943952f };
    int index;
    float r, o;
    index = abs(ccRand()) % 3;

    switch (ball->timeMode) {



    case 0:
        ccTransPosW2P(ball->cpP, m_tPos);

        ball->cpP[0] += 300.0f * cosf(radTbl[index]);
        ball->cpP[1] += 300.0f * sinf(radTbl[index]);

        break;





    default:
        ccTransPosW2P(ball->cpP, m_pos);

        r = ccRandF(200.0f);
        o = 300.0f;
        if (r < 0.0f) {
            o *= -1.0f;
        }
        ball->cpP[0] += r + o;

        r = ccRandF(200.0f);
        o = 300.0f;
        if (r < 0.0f) {
            o *= -1.0f;
        }
        ball->cpP[1] += r + o;

        ball->cpP[2] += ccRandF(200.0f);
        ball->cpP[3] = 1.0f;
        break;
    }
}

static inline void BezierPoint(float* out, float* p0, float* p1, float* p2, float* p3, float t)
{
    float b[4];
    float mat[4][4];
    float it = 1.0f - t;
    float it2 = it * it;
    float t2 = t * t;

    b[0] = it2 * it;
    b[1] = 3.0f * it2 * t;
    b[2] = 3.0f * it * t2;
    b[3] = t * t2;
    sceVu0CopyVector(mat[0], p0);
    sceVu0CopyVector(mat[1], p1);
    sceVu0CopyVector(mat[2], p2);
    sceVu0CopyVector(mat[3], p3);
    sceVu0ApplyMatrix(out, mat, b);
    out[3] = 1.0f;
}

// BezierPoint on world points, via W2P and P2W
static inline void BezierPointW(float* out, float* p0, float* p1, float* p2, float* p3, float t)
{
    float b[4];
    float mat[4][4];
    float it = 1.0f - t;
    float it2 = it * it;
    float t2 = t * t;

    b[0] = it2 * it;
    b[1] = 3.0f * it2 * t;
    b[2] = 3.0f * it * t2;
    b[3] = t * t2;
    ccTransPosW2P(mat[0], p0);
    ccTransPosW2P(mat[1], p1);
    ccTransPosW2P(mat[2], p2);
    ccTransPosW2P(mat[3], p3);
    sceVu0ApplyMatrix(out, mat, b);
    ccTransPosP2W(out, out);
    out[3] = 1.0f;
}

// Level 3: bats fly in; level 4: dark balls swing, then explode
void ccDarkSummonsElement::Main()
{
    if (!PC_IsFixedTick()) {
        if (m_level == 3) {
            ELEMENT_T* el = m_elements;
            for (int i = 0; i < 32; el++, i++) {
                if (el->status == 1) {
                    el->elm.Draw();
                }
            }
        }
        if (m_darkBall) {
            m_darkBall->Draw();
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccEffectElement* elm;
    int allEnd = 1;
    sceVu0FVECTOR npos;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR nposP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR dirc;
    int i;

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }

    switch (m_level) {
    case 3: {
        for (i = 0; i < 32; elements++, i++) {
            elm = &elements->elm;
            if (elements->status == 1) {
                elm->Main();
                BezierPoint(nposP, elements->spP, elements->cpP[0], elements->cpP[1], elements->epP, elements->splineTime);
                ccTransPosP2W(npos, nposP);
                ccTransPosW2P(posP, elm->m_pos);
                sceVu0CopyVector(epP, elements->epP);
                if (elements->splineTime >= 1.0f) {
                    elements->status = 2;
                    effSummonRingElement(elm->m_pos, elm->m_dirc, 0xC2);
                    if (!m_batShockSE) {
                        ccSeOn3DNote(0xBB, m_tPos, 0x48);
                        m_batShockSE = 1;
                        m_proccess = m_count;
                    }

                    if (!(i & 3)) {
                        ccSeOn3DNote(0xAA, m_tPos, 0x34);
                    }
                }

                elements->splineTime += 0.03f;
                ClearVector(dirc);
                dirc[1] = atan2f(posP[2] - nposP[2], ccGetDist(posP, nposP));
                dirc[2] = ccGetDirc(posP, nposP);
                sceVu0CopyVector(elm->m_dirc, dirc);
                sceVu0CopyVector(elm->m_pos, npos);
                allEnd = 0;
            }
        }

        m_darkBall->Main();
        if (m_count >= 60) {
            if (allEnd) {
                m_delFlag = 1;
                if (ccSkillEntryCheck(m_skillPtr)) {
                    SkillDamage(m_skillPtr);
                }
            }
        }
        else if (!(m_count & 0x20)) {
            EntryBat();
        }

        if (m_batShockSE) {
            if (m_count - m_proccess == 60) {
                m_batShockSE = 0;
            }
        }

        m_count++;
        break;
    }
    case 4: {
        BALL_T* tbl = m_ballTbl;
        float Btime;
        ccLightBallElement* elm;
        int deleteNum;
        int count = m_count++;
        sceVu0FVECTOR nposP;

        deleteNum = 0; // UNUSED: for DWARF
        if (count < 150 && !(count & 0xF)) {
            EntryBall(1);
        }
        else if (count >= 150) {
            int bAllEnd = 1;

            for (int i = 0; i < 4; i++) {
                if (tbl[i].status) {
                    bAllEnd = 0;
                    break;
                }
            }

            if (bAllEnd) {
                m_delFlag = 1;
                if (ccSkillEntryCheck(m_skillPtr)) {
                    SkillDamage(m_skillPtr);
                }
            }
        }

        for (int i = 0; i < 4; tbl++, i++) {
            elm = &tbl->elm;
            Btime = tbl->splineTime;
            if (!elm->m_delFlag && tbl->status) {
                BezierPoint(nposP, tbl->spP, tbl->cpP, tbl->cpP, tbl->cpP, Btime);
                ccTransPosP2W(elm->m_pos, nposP);
                if (tbl->timeMode > 3) {
                    ccEffectElement* eff;
                    sceVu0FVECTOR spd;

                    ClearVector(spd);
                    eff = effExplode3(elm->m_ep, spd, 1.0f, 4);
                    if (eff) {
                        eff->SetScaleAnm(1.0f, 3.0f, 15.0f);
                    }

                    if (checkCameraShakeRange(m_tPos)) {
                        ccMenu->menuNoiz->SetNoizBs(20);
                        cameraShake(2, 2, 20, 2);
                    }
                    ccSeOn3D(0x39, m_tPos);
                    ccSeOn3DNote(0x23, m_tPos, 0x37);
                    if (elm->m_gpBall) {
                        elm->m_gpBall->pauseFlag = 1;
                    }

                    tbl->status = 0;
                }

                Btime += tbl->addTime;
                if (Btime >= 1.0f) {
                    tbl->timeMode++;
                    Btime = 0.0f;
                    CalcSplinePoint(tbl);
                    if (tbl->timeMode == 3) {
                        tbl->addTime *= 2.0f;
                        sceVu0CopyVector(tbl->cpP, tbl->epP);
                    }
                }

                tbl->splineTime = Btime;
            }
        }

        m_darkBall->Main();
        break;
    }
    }
}

void ccDarkSummonsElement::EntryBall(int num)
{
    int index;
    BALL_T* ball = m_ballTbl;
    int create = 0;
    int n;
    int i;
    ccEffectElement* elm;
    float dist;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    float r;
    for (n = 0; n < num; n++) {
        index = -1;
        for (i = 0; i < 4; i++) {
            if (!ball[i].status) {
                index = i;
                break;
            }
        }

        if (index == -1) {
            break;
        }





        elm = &ball[index].elm;

        ccTransPosW2P(posP, m_pos);

        ClearVector(dirc);
        dirc[1] = -1.5707964f;
        dirc[2] = ccRandF(3.1415927f);

        dist = abs(ccRandF(500.0f));



        sceVu0CopyVector(elm->m_pos, m_pos);
        sceVu0CopyVector(elm->m_sp, m_pos);
        ccTransPosW2P(ball[index].spP, m_pos);
        sceVu0CopyVector(ball[index].cpP, ball[index].spP);



        r = fabs(ccRandF(300.0f));
        sceVu0CopyVector(tpos, m_ep);
        ccTransPosW2P(tposP, tpos);
        tposP[0] += r * cosf(dirc[2]);
        tposP[1] += r * sinf(dirc[2]);

        ccTransPosP2W(elm->m_ep, tposP);
        sceVu0CopyVector(ball[index].epP, tposP);

        ball[index].status = 1;
        ball[index].splineTime = 0.0f;

        if (ball[index].elm.m_gpBall) {
            ball[index].elm.m_gpBall->pauseFlag = 0;
        }
        ball[index].timeMode = 0;
        ball[index].splineTime = 0.0f;

        CalcSplinePoint(&ball[index]);


        if (!m_smokeGenerateSEOne) {
            m_smokeGenerateSEOne = 1;
            ccSeOn3DNote(0xAE, m_tPos, 0x24);
        }


        create++;
    }
}

void ccDarkSummonsElement::EntryBat()
{
    int index = -1;
    ELEMENT_T* elements = m_elements;
    int i;
    ccEffectElement* elm;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    float dist;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    for (i = 0; i < 32; i++) {
        if (!elements[i].status) {
            index = i;
            break;
        }
    }

    if (index != -1) {







        elm = &elements[index].elm;

        ccTransPosW2P(posP, m_pos);

        ClearVector(dirc);
        dirc[1] = abs(ccRandF(3.1415927f));
        dirc[2] = ccRandF(3.1415927f);

        dist = 500.0f + abs(ccRandF(500.0f));


















        ClearVector(offset);
        offset[0] = dist;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrix(mat, mat, dirc);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(elements[index].cpP[0], posP, offset);


        ClearVector(offset);
        offset[0] = dist;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, dirc[2]);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(elements[index].cpP[1], posP, offset);







        sceVu0CopyVector(tpos, m_ep);
        ccTransPosW2P(tposP, tpos);
        sceVu0CopyVector(elm->m_pos, m_pos);
        sceVu0CopyVector(elm->m_sp, m_pos);
        sceVu0CopyVector(elm->m_ep, tpos);
        elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;
        sceVu0CopyVector(elements[index].spP, posP);
        sceVu0CopyVector(elements[index].epP, tposP);

        elements[index].status = 1;
        elements[index].splineTime = 0.0f;


        if (!m_batGenerateSE) {
            m_batGenerateSE = 1;
            ccSeOn3D(0x3F, m_tPos);
        }
    }
    else {
        m_batGenerateSE = 0;
        m_batShockSE = 0;
    }
}

// Scatters rocks far above the target; they fall in pairs
ccSoilSummonsElement::ccSoilSummonsElement(ccSkill* skillPtr, int level)
{
    ELEMENT_T* elements;
    ccEffectElement* elm;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR basePosP;
    sceVu0FVECTOR basePos;
    sceVu0FVECTOR dirc;
    int levelCount[4] = { 0, 0, 16, 32 };
    int i;
    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);



    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);
    sceVu0CopyVector(basePosP, tposP);

    basePosP[2] += 180.0f;
    ccTransPosP2W(basePos, basePosP);

    sceVu0CopyVector(m_pos, basePos);
    sceVu0CopyVector(m_sp, basePos);

    m_elements = 0;

    m_elmNum = levelCount[level - 1];
    m_elements = new ELEMENT_T[m_elmNum];
    elements = m_elements;
    for (i = 0; i < m_elmNum; i++) {
        ClearVector(offset);
        offset[0] = 1000.0 + fabs(ccRandF(500.0f));
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, -1.0 * fabs(ccRandF(3.1415927f)));
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(spP, basePosP, offset);
        ccTransPosP2W(sp, spP);

        elm = &elements[i].elm;
        sceVu0CopyVector(elm->m_pos, sp);
        sceVu0CopyVector(elm->m_sp, sp);
        sceVu0CopyVector(elm->m_ep, basePos);
        elm->SetFade(0.0f, 1.0f, 15.0f);

        elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;
        elm->m_speed[0] = elm->m_speed[1] = elm->m_speed[2] = 50.0f;
        elements[i].status = 0;
        elements[i].interval = (i / 2) * 5;

        ClearVector(dirc);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(basePos, dirc, 0xA7);
    }
}

ccSoilSummonsElement::~ccSoilSummonsElement()
{
    delete[] m_elements;
}

// Rocks wait, accelerate to the end point, then shatter
void ccSoilSummonsElement::Main()
{
    if (!PC_IsFixedTick()) {
        for (int i = 0; i < m_elmNum; i++) {
            ccDrawElement* e = &m_elements[i].elm;
            if (!e->m_delFlag && m_elements[i].status == 1) {
                e->Draw();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    ELEMENT_T* elements = m_elements;
    ccDrawElement* elm;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR epP;
    sceVu0FMATRIX mat;
    // fadeEnd and scaleEnd are unused
    int fadeEnd = 1;
    int scaleEnd;
    int allEnd = scaleEnd = 1;
    int i;
    float speed;
    float radY;
    float radZ;
    sceVu0FVECTOR spd;
    sceVu0FVECTOR pos;
    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }
    for (i = 0; i < m_elmNum; i++) {
        elm = &elements[i].elm;
        if (!elm->m_delFlag) {
            switch (elements[i].status) {













            case 0:

                if (elements[i].interval-- <= 0) {
                    elements[i].status++;
                }
                break;
            case 1:






                ccTransPosW2P(posP, elm->m_pos);
                ccTransPosW2P(epP, elm->m_ep);

                radY = atan2f(posP[2] - epP[2], ccGetDist(posP, epP));
                radZ = ccGetDirc(posP, epP);
                speed = ElementSpeedX(elm);

                ClearVector(offset);
                offset[0] = speed;
                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixY(mat, mat, radY);
                sceVu0RotMatrixZ(mat, mat, radZ);
                sceVu0RotMatrixZ(mat, mat, -1.5707964f);
                sceVu0ApplyMatrix(offset, mat, offset);
                sceVu0AddVector(posP, posP, offset);
                ccTransPosP2W(elm->m_pos, posP);

                elm->m_dirc[1] = radY;
                elm->m_dirc[2] = radZ;

                if (ccGetDist3D(posP, epP) <= 10.0f + speed) {
                    effSummonRingElement(elm->m_pos, elm->m_dirc, 0xC4);
                    if (m_level == 4) {

                        ClearVector(spd);
                        sceVu0CopyVector(pos, elm->m_pos);
                        pos[0] += ccRandF(100.0f);
                        pos[1] += ccRandF(100.0f);
                        pos[2] += ccRandF(100.0f);
                        effExplode3(pos, spd, 1.0f, 5);
                    }
                    if (checkCameraShakeRange(m_tPos)) {
                        ccMenu->menuNoiz->SetNoizBs(20);
                        cameraShake(2, 2, 20, 2);
                    }
                    effRadiateSomething(elm->m_pos, elm->m_dirc, 45.0f, 4, 4);


                    if (i == 0 && ccSkillEntryCheck(m_skillPtr)) {
                        SkillDamage(m_skillPtr);
                    }


                    ccSeOn3D(0x41, elm->m_pos);

                    elm->m_delFlag = 1;
                }


                speed += 1.0f;
                if (!(speed < 100.0f)) {
                    speed = 100.0f;
                }
                elm->m_speed[0] = elm->m_speed[1] = elm->m_speed[2] = speed;

                elm->AnimateFade();
                elm->Main();
                break;
            }
            allEnd = 0;
        }
    }

    if (allEnd) {
        m_delFlag = 1;
    }
}

// Drops pos to the ground; returns -1 if none
static inline float GroundPos(float* out, float* pos, float h)
{
    float sp[4];
    float ep[4];
    float t;

    ccTransPosW2P(sp, pos);
    ep[2] = sp[2] + h;
    t = ccHitCheckLM2(sp, ep, 0x20000000);
    if (t != -1.0f) {
        ccTransPosP2W(out, ep);
    }

    return t;
}

// Tree on the ground at the target; level 4 adds 32 needles
ccTreeSummonsElement::ccTreeSummonsElement(ccSkill* skillPtr, int level)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR dirc;





    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);

    if (GroundPos(m_pos, tpos, 1000.0f) == -1.0f) {
        sceVu0CopyVector(m_pos, tpos);
    }
    sceVu0CopyVector(m_sp, m_pos);

    m_anmRoots = new ccAnm;
    m_anmRoots->SetAnm(ccsc, "ANM_x403", 0);

    m_cmpTree = new ccClump(ccsc, "CMP_x401b_1");

    SetFade(0.0f, 1.0f, 15.0f);
    SetScaleAnm(0.0f, 3.0f, 15.0f);

    int ringNum[4] = { 0, 0, 8, 16 };
    int i;
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    sceVu0FVECTOR gpos;
    for (i = 0; i < ringNum[level - 1]; i++) {
        ClearVector(dirc);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(m_pos, dirc, 0xA4);
    }






    sceVu0CopyVector(gpos, m_pos);
    gpos[2] += 400.0f;
    gen = &effElementGeneratorTbl[7];
    ff = &effElementFFTbl[15];
    gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
    sceVu0CopyVector(gp->pos, gpos);
    m_gpLeaf = gp;
    startParticleGenerator(gp);

    m_needleTbl = 0;
    if (m_level == 4) {
        NEEDLE_T* needle;
        sceVu0FVECTOR spP;
        sceVu0FVECTOR epP;
        sceVu0FVECTOR sp;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR offset;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR cpP;
        ccEffectElement* elm;
        int i;
        sceVu0CopyVector(spP, tposP);
        spP[2] += 500.0f;
        ccTransPosP2W(sp, spP);


        sceVu0CopyVector(epP, tposP);

        epP[2] += 90.0f;
        ccTransPosP2W(ep, epP);


        m_needleTbl = new NEEDLE_T[32];
        needle = m_needleTbl;
        for (i = 0; i < 32; i++) {
            elm = &needle[i].elm;


            ClearVector(offset);
            offset[2] = 500.0 + fabs(ccRandF(500.0f));
            sceVu0AddVector(cpP, spP, offset);
            ccTransPosP2W(needle[i].cp[0], cpP);

            elm->m_dirc[1] = atan2f(spP[2] - cpP[2], ccGetDist(spP, cpP));
            elm->m_dirc[2] = ccGetDirc(spP, cpP);

            ClearVector(offset);
            offset[0] = 1000.0 * (1.0 - fabs(ccRandF(0.5f)));
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(cpP, spP, offset);
            ccTransPosP2W(needle[i].cp[1], cpP);

            needle[i].status = 0;
            needle[i].splineTime = 0.0f;
            needle[i].interval = ccRand() % 15 + 15;

            sceVu0CopyVector(elm->m_pos, sp);
            sceVu0CopyVector(elm->m_sp, sp);
            sceVu0CopyVector(elm->m_ep, ep);
            elm->SetFade(0.0f, 1.0f, 15.0f);
            elm->SetScaleAnm(0.0f, 1.0f, 15.0f);
        }
    }


    ROOTS_T* roots = m_rootsTbl;
    float rot = 0.0f; // Retail bug: roots never advances; only entry 0 is set
    for (int i = 0; i < 8; i++) {
        sceVu0CopyVector(roots->pos, m_pos);

        roots->pos[0] += 100.0f * cosf(rot);
        roots->pos[1] += 100.0f * sinf(rot);

        rot += 0.7853982f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }
}

ccTreeSummonsElement::~ccTreeSummonsElement()
{
    if (m_needleTbl) {
        delete[] m_needleTbl;
    }
    delete m_cmpTree;
    delete m_anmRoots;
    m_gpLeaf->pauseFlag = 0;
    m_gpLeaf->ParticleKill();
}

// FAKEMATCH: AnimateFade copy
static inline int StepFade(ccAnimateObject* o)
{
    int end = 1;

    if (o->m_fadeFlag) {
        o->m_transparency += o->m_fadeSpd;
        if (o->m_endFade < o->m_startFade) {
            if (o->m_transparency < o->m_endFade) {
                o->m_transparency = o->m_endFade;
                o->m_fadeFlag = 0;
                return end;
            }
        }
        else if (o->m_transparency > o->m_endFade) {
            o->m_transparency = o->m_endFade;
            o->m_fadeFlag = 0;
            return end;
        }

        o->m_fadeSpd += o->m_fadeAccel;
        end = 0;
    }

    return end;
}

// Tree grows; level 4 then fires its needles at the target
// AnimateForward by the rendered frame's delta, inside a tick's PcFixedDtScope too: for animations that are also
// stepped on the frames between ticks.
static inline int PcAnimateRender(ccAnm* anm)
{
    PcRenderDtScope pcRenderDt;
    return anm->AnimateForward();
}

void ccTreeSummonsElement::Main()
{
    ccClump* tree = m_cmpTree;
    ccAnm* roots = m_anmRoots;
    float transparency = m_transparency;
    ROOTS_T* rootsTbl = m_rootsTbl;
    sceVu0FVECTOR scale;
    int i;

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    }

    sceVu0ScaleVector(scale, m_scale, 0.5f);
    for (i = 0; i < 8; rootsTbl++, i++) {
        roots->SetMatrix_PosRotZYXScale(rootsTbl->pos, m_dirc, scale);
        roots->localtp = m_transparency;
        roots->Draw();
    }

    if (!PC_IsFixedTick()) {
        tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
        tree->SetTransparency(transparency);
        tree->Draw();
        if (m_proccess == 1) {
            roots->AnimateForward();
        }
        roots->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
        roots->localtp = transparency;
        roots->Draw();
        if (m_level == 4 && m_proccess == 1) {
            for (i = 0; i < 32; i++) {
                m_needleTbl[i].elm.Draw();
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    switch (m_level) {
    case 3:
        switch (m_proccess) {
        case 0: {
            int fadeEnd = AnimateFade();
            int scaleEnd = AnimateScale();

            tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            tree->SetTransparency(transparency);
            tree->Draw();
            roots->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            roots->localtp = transparency;
            roots->Draw();
            if (fadeEnd && scaleEnd) {
                SetFade(1.0f, 0.0f, 15.0f);
                m_gpLeaf->pauseFlag = 0;
                m_proccess++;
            }
            break;
        }
        case 1: {
            int fadeEnd;

            tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            tree->SetTransparency(transparency);
            tree->Draw();
            PcAnimateRender(roots);
            roots->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            roots->localtp = transparency;
            roots->Draw();
            if (m_count >= 120) {
                if (m_count == 120) {
                    m_gpLeaf->pauseFlag = 1;
                    if (ccSkillEntryCheck(m_skillPtr)) {
                        SkillDamage(m_skillPtr);
                    }
                }

                fadeEnd = StepFade(this);
                if (fadeEnd) {
                    m_delFlag = 1;
                }
            }

            if (!(m_count & 0xF)) {
                ccSeOn3D(0x38, m_tPos);
                if (checkCameraShakeRange(m_tPos)) {
                    ccMenu->menuNoiz->SetNoizBs(20);
                    cameraShake(2, 2, 20, 2);
                }
            }

            m_count++;
            break;
        }
        }
        break;
    case 4:
        if (!(++m_count & 0xF)) {
            ccSeOn3D(0x38, m_tPos);
            if (checkCameraShakeRange(m_tPos)) {
                ccMenu->menuNoiz->SetNoizBs(20);
                cameraShake(2, 2, 20, 2);
            }
        }

        switch (m_proccess) {
        case 0: {
            int fadeEnd = AnimateFade();
            int scaleEnd = AnimateScale();

            tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            tree->SetTransparency(transparency);
            tree->Draw();
            roots->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            roots->localtp = transparency;
            roots->Draw();
            if (fadeEnd && scaleEnd) {
                m_gpLeaf->pauseFlag = 0;
                m_proccess++;
            }
            break;
        }
        case 1: {
            int allEnd = 1;
            NEEDLE_T* needle = m_needleTbl;
            ccEffectElement* elm;
            int i;

            tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            tree->SetTransparency(transparency);
            tree->Draw();
            PcAnimateRender(roots);
            roots->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
            roots->localtp = transparency;
            roots->Draw();
            for (i = 0; i < 32; i++) {
                elm = &needle[i].elm;
                elm->Main();
                switch (needle[i].status) {
                case 0:
                    if (needle[i].interval-- < 0) {
                        needle[i].status++;
                    }

                    allEnd = 0;
                    break;
                case 1: {
                    int fadeEnd = elm->AnimateFade();
                    int scaleEnd = elm->AnimateScale();

                    if (fadeEnd && scaleEnd) {
                        needle[i].status++;
                    }

                    allEnd = 0;
                    break;
                }
                case 2: {
                    sceVu0FVECTOR posP;
                    sceVu0FVECTOR np;
                    sceVu0FVECTOR npP;
                    float radY;
                    float radZ;
                    sceVu0FVECTOR dirc;

                    BezierPointW(np, elm->m_sp, needle[i].cp[0], needle[i].cp[1], elm->m_ep, needle[i].splineTime);
                    ccTransPosW2P(posP, elm->m_pos);
                    ccTransPosW2P(npP, np);
                    radY = atan2f(posP[2] - npP[2], ccGetDist(posP, npP));
                    radZ = ccGetDirc(posP, npP);
                    elm->m_dirc[1] = radY;
                    elm->m_dirc[2] = radZ;
                    sceVu0CopyVector(elm->m_pos, np);
                    needle[i].splineTime += 0.03f;
                    if (needle[i].splineTime > 1.0f) {
                        needle[i].status++;
                        needle[i].interval = 0;
                        elm->SetFade(1.0f, 0.0f, 15.0f);
                        ClearVector(dirc);
                        dirc[1] = ccRandF(3.1415927f);
                        dirc[2] = ccRandF(3.1415927f);
                        effSummonRingElement(elm->m_pos, dirc, 0xC4);
                        effSkillBreakSE(elm->m_pos, 32);
                        if (i == 0) {
                            if (ccSkillEntryCheck(m_skillPtr)) {
                                SkillDamage(m_skillPtr);
                            }
                        }
                    }

                    allEnd = 0;
                    break;
                }
                case 3:
                    if (needle[i].interval++ > 15) {
                        if (elm->AnimateFade()) {
                            needle[i].status++;
                        }
                    }

                    allEnd = 0;
                    break;
                }
            }

            if (allEnd) {
                m_delFlag = 1;
            }
            break;
        }
        }
        break;
    }
}

// Level 3: eight falling stars; level 4: eight star trails
ccGoblinSummonsElement::ccGoblinSummonsElement(ccSkill* skillPtr, int level)
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR basePos;
    sceVu0FVECTOR basePosP;
    int levelCount[4] = { 0, 0, 8, 16 };
    sceVu0FVECTOR dirc;




    sceVu0CopyVector(tpos, skillPtr->tPos);
    ccTransPosW2P(tposP, tpos);


    sceVu0CopyVector(basePosP, tposP);
    basePosP[2] += 180.0f;
    ccTransPosP2W(basePos, basePosP);
    sceVu0CopyVector(m_genPosP, tposP);
    m_genPosP[2] += 680.0f;
    ccTransPosP2W(m_genPos, m_genPosP);

    sceVu0CopyVector(m_pos, basePos);
    sceVu0CopyVector(m_sp, basePos);
    sceVu0CopyVector(m_ep, tpos);

    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    m_level = level;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);


    for (int i = 0; i < levelCount[m_level - 1]; i++) {
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        effSummonRingElement(m_pos, dirc, 0xA6);
    }


    m_starTbl = 0;
    m_elements = 0;




    switch (level) {
    case 3: {
        sceVu0FVECTOR offset;
        sceVu0FVECTOR sp;
        sceVu0FVECTOR spP;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR epP;
        sceVu0FMATRIX mat;
        ccStarElement* elm;
        STAR_T* star;
        m_starTbl = new STAR_T[8];
        star = m_starTbl;
        for (int i = 0; i < 8; i++) {



            sceVu0CopyVector(sp, m_tPos);
            ccTransPosW2P(spP, sp);


            ClearVector(offset);
            offset[0] = 100.0 + fabs(ccRandF(400.0f));
            offset[2] = 680.0f;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);

            sceVu0AddVector(spP, offset, spP);
            ccTransPosP2W(sp, spP);



            sceVu0CopyVector(epP, spP);
            epP[2] += 1000.0f;
            if (ccHitCheckLM2(spP, epP, 0x20000000) == -1.0f) {
                float d = ccRandF(3.1415927f);
                sceVu0CopyVector(epP, spP);


                epP[2] = tposP[2] + ccRandF(200.0f);
            }
            ccTransPosP2W(ep, epP);
            elm = &star->elm;
            sceVu0CopyVector(elm->m_sp, sp);
            sceVu0CopyVector(elm->m_ep, ep);
            sceVu0CopyVector(elm->m_pos, sp);


            PauseGenerator(elm->m_gpTail);


            elm->m_scale[0] = elm->m_scale[1] = elm->m_scale[2] = 3.0f;


            elm->SetFade(0.0f, 1.0f, 5.0f);


            elm->m_speed[2] = -10.0f;


            elm->m_accel[2] = -10.0f;


            star->interval = i * 5;


            star->status = 0;

            star++;
        }

        break;
    }
    case 4: {
        ELEMENT_T* elements;
        ccParticleGeneratorParam* gen;
        ccParticleForceFieldParam* ff;
        ccParticleGenerator* gp;




        m_elements = new ELEMENT_T[8];
        elements = m_elements;

        gen = &effElementGeneratorTbl[9];
        ff = &effElementFFTbl[17];
        for (int i = 0; i < 8; i++) {
            gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
            gp->SyncPos(elements[i].pos);
            gp->pTexMod = 0x6D;
            startParticleGenerator(gp);
            gp->pauseFlag = 1;

            sceVu0CopyVector(elements[i].pos, m_genPos);
            elements[i].status = 0;
            elements[i].gp = gp;
        }
        break;
    }
    }
}

ccGoblinSummonsElement::~ccGoblinSummonsElement()
{
    if (m_starTbl) {
        delete[] m_starTbl;
    }
    if (m_elements) {
        for (int i = 0; i < 8; i++) {
            m_elements[i].gp->pauseFlag = 0;
            m_elements[i].gp->ParticleKill();
        }
        delete[] m_elements;
    }
}

// Level 3: stars drop; level 4: star trails curve in, explode
void ccGoblinSummonsElement::Main()
{
    if (!PC_IsFixedTick()) {
        if (m_level == 3) {
            STAR_T* st = m_starTbl;
            for (int i = 0; i < 8; st++, i++) {
                if (!st->elm.m_delFlag && st->status == 1) {
                    st->elm.Draw();
                }
            }
        }
        else if (m_level == 4) {
            ELEMENT_T* el = m_elements;
            for (int i = 0; i < 8; el++, i++) {
                if (el->status) {
                    el->star.Draw();
                }
            }
        }
        return;
    }

    PcFixedDtScope pcFixed;
    int allEnd = 1;
    ccStarElement* elm;
    STAR_T* star;
    int i;
    sceVu0FVECTOR v;
    ELEMENT_T* elements;
    sceVu0FVECTOR np;
    sceVu0FVECTOR npP;
    sceVu0FVECTOR posP;
    float splineTime;
    ccSkill* skillPtr;
    sceVu0FVECTOR genPosP;

    switch (m_level) {
    case 3:
        star = m_starTbl;
        for (i = 0; i < 8; star++, i++) {
            if (star->elm.m_delFlag) {
                continue;
            }

            switch (star->status) {
            case 0:
                if (star->interval-- < 0) {
                    star->status++;
                    ccSeOn3D(0x4B, star->elm.m_pos);
                }
                break;
            case 1:
                elm = &star->elm;
                elm->Main();
                elm->AnimateFade();
                sceVu0AddVector(elm->m_pos, elm->m_pos, elm->m_speed);
                sceVu0AddVector(elm->m_speed, elm->m_speed, elm->ccEffectElement::m_accel);
                if (elm->m_speed[2] < -200.0f) {
                    elm->m_speed[2] = -200.0f;
                }

                if (elm->m_pos[2] <= elm->m_ep[2]) {
                    elm->m_delFlag = 1;
                    elm->m_gpTail->pauseFlag = 1;
                    ClearVector(v);
                    effExplode3(elm->m_ep, v, 1.5f, -1);
                    effSkillBreakSE(m_pos, 16);
                    v[0] = DEG2RAD(-0x4000);
                    v[2] = ccRandF(3.1415927f);
                    effRadiateSomething2(elm->m_ep, v, 45.0f, -1, 16);
                    star->status++;
                }
                break;
            }

            allEnd = 0;
        }

        if (allEnd) {
            if (ccSkillEntryCheck(m_skillPtr)) {
                SkillDamage(m_skillPtr);
            }

            m_delFlag = 1;
        }
        break;
    case 4: {
        int i;
        sceVu0FVECTOR spd;
        sceVu0FVECTOR dirc;
        short tex;
        ccEffectElement* eff;

        elements = m_elements;
        skillPtr = m_skillPtr;
        sceVu0CopyVector(genPosP, m_genPosP);
        for (i = 0; i < 8; elements++, i++) {
            if (!elements->status) {
                continue;
            }

            BezierPointW(npP, genPosP, elements->cpP[0], elements->cpP[1], elements->epP, elements->splineTime);
            ccTransPosW2P(posP, elements->pos);
            ccTransPosP2W(np, npP);
            splineTime = elements->splineTime;
            splineTime += elements->splineSpd;
            if (splineTime >= 1.0f) {
                tex = abs(ccSys->count & 7);
                ClearVector(spd);
                ClearVector(dirc);
                elements->status = 0;
                if (i & 1) {
                    eff = effExplode3(elements->ep, spd, 2.0f, -1);
                    if (eff) {
                        eff->SetScaleAnm(1.0f, 3.0f, 15.0f);
                    }
                }

                if (checkCameraShakeRange(m_tPos)) {
                    ccMenu->menuNoiz->SetNoizBs(20);
                    cameraShake(2, 2, 20, 2);
                }

                dirc[0] = DEG2RAD(-0x4000);
                effSkillBreakSE(skillPtr->tPos, 16);
            }

            elements->splineTime = splineTime;
            sceVu0CopyVector(elements->pos, np);
            sceVu0CopyVector(elements->star.m_pos, np);
            elements->star.Main();
            allEnd = 0;
        }

        if (m_count++ < 60) {
            if (m_count & 0x1F) {
                _EntryElement(3);
            }
        }
        else if (allEnd) {
            if (ccSkillEntryCheck(m_skillPtr)) {
                SkillDamage(m_skillPtr);
            }

            m_delFlag = 1;
        }
        break;
    }
    }
}

// Releases up to n star trails
void ccGoblinSummonsElement::_EntryElement(int n)
{
    int index;
    ELEMENT_T* elm = m_elements;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR gposP;
    sceVu0FVECTOR cpP;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR epP;
    int i;
    ccStarElement* star;
    ccTransPosW2P(tposP, m_ep);


    sceVu0CopyVector(gposP, m_genPosP);

    while (n--) {
        index = -1;

        for (i = 0; i < 8; i++) {
            if (!elm[i].status) {
                index = i;
                break;
            }
        }

        if (index == -1) {
            break;
        }
        ClearVector(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = 100.0 + fabs(ccRandF(1000.0f));

        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(cpP, gposP, offset);
        sceVu0CopyVector(elm->cpP[0], cpP);
        sceVu0CopyVector(elm->cpP[1], cpP);
        ccTransPosP2W(elm->cp[0], cpP);
        ccTransPosP2W(elm->cp[1], cpP);

        ClearVector(offset);
        offset[0] = fabs(ccRandF(500.0f));
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(epP, tposP, offset);

        elm = &m_elements[index];
        ccTransPosP2W(elm->ep, epP);
        sceVu0CopyVector(elm->epP, epP);
        elm->status = 1;
        elm->gp->pauseFlag = 0;
        elm->splineTime = 0.0f;
        elm->splineSpd = 0.02f + fabs(ccRandF(0.02f));
        sceVu0CopyVector(elm->pos, m_genPos);


        star = &elm->star;
        sceVu0CopyVector(star->m_sp, elm->pos);
        sceVu0CopyVector(star->m_ep, elm->ep);
        sceVu0CopyVector(star->m_pos, elm->pos);
        star->m_scale[0] = star->m_scale[1] = star->m_scale[2] = 3.0f;
        star->m_gpTail->pauseFlag = 1;
    }
}

// Water (0x8) keeps the base palette
ccMagicCircleElement::ccMagicCircleElement(int attr)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* cltTbl[7] = { "CLT_x031c1", "CLT_x031c2", "CLT_x031c3", "CLT_x031c4", "CLT_x031c5", "CLT_x031c6", "CLT_x031" };
    ccClutChunk* clt;
    char* name;
    ccClutChunk* cltOld;









    m_attr = attr & 0xFC;

    m_cmpCircle = new ccClump(ccsc, "CMP_x031");

    switch (m_attr) {
    case 0x10:
        name = cltTbl[0];
        break;
    case 0x40:
        name = cltTbl[1];
        break;
    case 0x20:
        name = cltTbl[2];
        break;
    case 0x80:
        name = cltTbl[3];
        break;
    case 0x4:
        name = cltTbl[5];
        break;
    default:
        if (m_attr == 0x8) {
            name = 0;
        }
        else {
            name = cltTbl[4];
        }
        break;
    }
    if (name) {

        clt = (ccClutChunk*)ccsc->GetChunkAdrsF(name, 0);
        cltOld = (ccClutChunk*)ccsc->GetChunkAdrsF(cltTbl[6], 0);





        m_cmpCircle->Duplicate(0x2000);
        m_cmpCircle->ChangeClut(clt, cltOld);
    }


    m_cmpCircle->SetFogSw(0);

    m_fadeSpd = 0.0f;
    m_fadeLimit = 1.0f;
    m_scaleSpd = 0.0f;
    m_scaleLimit = 1.0f;
}

ccMagicCircleElement::~ccMagicCircleElement()
{
    delete m_cmpCircle;
}

// m_status[0] counts finished fades, [1] finished scales
void ccMagicCircleElement::Draw()
{
    ccClump* cmp = m_cmpCircle;

    cmp->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    cmp->SetTransparency(m_transparency);
    cmp->Draw();
    float dt = PC_ActiveDt();
    if (m_scaleSpd != 0.0f) {
        float s = m_scale[0];
        s += m_scaleSpd * dt;

        if (m_scaleSpd > 0.0f) {
            if (s >= m_scaleLimit) {
                s = m_scaleLimit;
                m_scaleSpd = 0.0f;
                m_status[1]++;
            }
        }
        else if (s <= m_scaleLimit) {
            s = m_scaleLimit;
            m_scaleSpd = 0.0f;
            m_status[1]++;
        }


        m_scale[0] = m_scale[1] = m_scale[2] = s;
    }


    if (m_fadeSpd != 0.0f) {
        float t = GetTransparency();

        t += m_fadeSpd * dt;
        if (m_fadeSpd > 0.0f) {
            if (t >= m_fadeLimit) {
                t = m_fadeLimit;
                m_fadeSpd = 0.0f;
                m_status[0]++;
            }
        }
        else if (t <= m_fadeLimit) {
            t = m_fadeLimit;
            m_fadeSpd = 0.0f;
            m_status[0]++;
        }


        m_transparency = t;
    }
}

ccLightBallElement::~ccLightBallElement()
{
    if (m_gpBall) {
        m_gpBall->pauseFlag = 0;
        m_gpBall->ParticleKill();
    }
}

inline void ccLightBallElement::Draw()
{
}

void ccLightBallElement::Init(float* pos, short attr)
{
    short tex;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    sceVu0CopyVector(m_pos, pos);
    sceVu0CopyVector(m_sp, pos);


    if (attr >= 8) {
        tex = 0x1F;
    }
    else {
        if (attr < 0) {
            attr = 0;
        }
        tex = attr + 0x6D;
    }







    gen = &effElementGeneratorTbl[12];

    ff = &effElementFFTbl[14];
    m_gpBall = new ccParticleGenerator(gen, ff, 0, 0, 0);
    m_gpBall->SyncPos(m_pos);
    DisableGeneratorDist(m_gpBall);
    m_gpBall->pTexMod = tex;
    startParticleGenerator(m_gpBall);
}

// Fades in over six frames
ccDarkHandElement::ccDarkHandElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    SetFade(0.0f, 1.0f, 6.0f);

    m_hand = new ccAnm;
    m_hand->SetAnm(ccsc, "ANM_x605", 0);

    ZERO_VECTOR(m_offset);
}

ccDarkHandElement::~ccDarkHandElement()
{
    delete m_hand;
}

void ccDarkHandElement::Draw()
{
    int cnt;
    sceVu0FVECTOR offset;
    int LIFTUP = 14;
    int STOP = 17;
    int WAIT = 60;
    sceVu0FVECTOR spP;
    ccAnm* hand;

    hand = m_hand;
    if (!PC_IsFixedTick()) {
        hand->AnimateForward();
        hand->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
        hand->localtp = m_transparency;
        hand->Draw();
        return;
    }

    PcFixedDtScope pcFixed;
    cnt = m_count++;
    ccTransPosW2P(spP, m_sp);
    sceVu0CopyVector(offset, m_offset);

    if (cnt == 0) {
        offset[2] = -500.0f;
        m_speed[0] = m_speed[1] = m_speed[2] = 45.0f;
    }
    else if (cnt < LIFTUP) {
        m_speed[0] = m_speed[1] = m_speed[2] = m_speed[0] - 1.1f;
        offset[2] += m_speed[0];
    }
    else if (cnt < STOP) {
        m_speed[0] = m_speed[1] = m_speed[2] = ElementSpeedX(this) * -0.5f;
        offset[2] += m_speed[0];
    }
    else if (cnt < WAIT) {
        if (cnt == STOP) {
            ccSeOn3D(0x38, m_pos);
        }
        m_speed[0] = m_speed[1] = m_speed[2] = -10.0f;
    }
    else {
        offset[2] += m_speed[0];
    }

    PcAnimateRender(hand);
    hand->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    hand->localtp = m_transparency;
    hand->Draw();

    sceVu0CopyVector(m_offset, offset);
    sceVu0AddVector(spP, spP, offset);
    ccTransPosP2W(m_pos, spP);


    switch (m_proccess) {
    case 0:
        if (cnt < LIFTUP) {
            AnimateFade();
        }
        else {
            SetFade(1.0f, 0.0f, 10.0f);
            m_proccess++;
        }
        break;
    case 1:

        if (cnt > WAIT) {
            if (AnimateFade()) {
                m_delFlag = 1;
            }
        }
        break;
    }
}

ccDarkBallElement::ccDarkBallElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    m_effDark = new ccEff((ccEffChunk*)ccsc->GetChunkAdrsF("EFF_x000", 0), 1);
    m_effDark->SetPrim(m_effDark->GetPrim() & ~0x20);
    m_effDark->SetBlendType(2);
    m_effDark->tex.clutChunk = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_x000c7", 0);





    gen = &effElementGeneratorTbl[4];
    ff = &effElementFFTbl[11];
    m_gpConv = new ccParticleGenerator(gen, ff, ++ff, 0, 0);
    SetGeneratorPos(m_gpConv, m_pos);
    m_gpConv->distSW = 0;
    EnableGeneratorSync(m_gpConv);
    m_gpConv->SyncPos(m_pos);
    startParticleGenerator(m_gpConv);
    m_gpConv->pauseFlag = 1;


    int texTbl[3] = { 123, 120, 119 };

    gen = &effElementGeneratorTbl[5];












    m_gpStar = new ccParticleGenerator(gen, 0, 0, 0, 0);
    SetGeneratorPos(m_gpStar, m_pos);
    m_gpStar->distSW = 0;
    m_gpStar->pTexMod = texTbl[0];
    EnableGeneratorSync(m_gpStar);
    m_gpStar->SyncPos(m_pos);
    startParticleGenerator(m_gpStar);
    m_gpStar->pauseFlag = 1;
}

ccDarkBallElement::~ccDarkBallElement()
{
    delete m_effDark;
    m_gpConv->pauseFlag = 0;
    m_gpConv->ParticleKill();






    m_gpStar->pauseFlag = 0;
    m_gpStar->ParticleKill();
}

void ccDarkBallElement::Draw()
{
    ccEff* eff = m_effDark;

    eff->scaleX = eff->scaleY = m_scale[0];
    eff->Draw(m_pos, 0);
    if (PC_IsFixedTick() && m_proccess++ == 0) {
        m_gpStar->pauseFlag = 0;
    }
}

ccFireElement::ccFireElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");


    m_anmFire = new ccAnm;
    m_anmFire->SetAnm(ccsc, "ANM_x300", 0);
    m_anmFire->SetFogSw(0);

    m_cmpKasa = new ccClump(ccsc, "CMP_x100");
    m_cmpKasa->SetFogSw(0);

    m_kasaRot = 0.0f;

    m_syncSW = 1;

    m_count = 0;
}

ccFireElement::~ccFireElement()
{








    delete m_anmFire;
    delete m_cmpKasa;
}

void ccFireElement::Draw()
{
    ccAnm* fire = m_anmFire;
    ccClump* kasa = m_cmpKasa;
    int anmEnd;
    sceVu0FMATRIX mat;

    sceVu0UnitMatrix(mat);

    mat[0][0] = m_scale[0];
    mat[1][1] = m_scale[1];
    mat[2][2] = m_scale[2];

    sceVu0RotMatrixY(mat, mat, m_kasaRot);
    sceVu0RotMatrixZ(mat, mat, 1.5707964f);
    sceVu0RotMatrixX(mat, mat, m_dirc[0]);
    sceVu0RotMatrixY(mat, mat, m_dirc[1]);
    sceVu0RotMatrixZ(mat, mat, m_dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0TransMatrix(mat, mat, m_pos);
    anmEnd = PcAnimateRender(fire);
    SetFrameMatrix(fire, mat);
    fire->localtp = m_transparency;
    fire->Draw();
    if (anmEnd) {
        fire->SetAnm(fire->anmChunk, 0);
    }

    SetFrameMatrix(kasa, mat);
    kasa->SetTransparency(m_transparency);
    kasa->Draw();
    m_kasaRot += 0.10471976f * PC_DtScale();
    if (m_kasaRot > 3.1415927f) {
        m_kasaRot -= 6.2831855f;
    }
}

ccNeedleElement::ccNeedleElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* nameTbl[4] = { "CMP_x406a", "CMP_x406b", "CMP_x406c", "CMP_x406e" };

    m_needle = new ccClump;
    m_needle->Init((ccClumpChunk*)ccsc->GetChunkAdrsF(nameTbl[abs(ccRand() & 3)], 0));
}

ccNeedleElement::~ccNeedleElement()
{
    delete m_needle;
}

void ccNeedleElement::Draw()
{
    ccClump* needle;
    needle = m_needle;

    needle->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    needle->SetTransparency(m_transparency);
    needle->Draw();
}

ccStarElement::ccStarElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    m_star.Init((ccEffChunk*)ccsc->GetChunkAdrsF("EFF_x018", 0), 1);
    m_star.SetPrim(m_star.GetPrim() & ~0x20);




    gen = &effElementGeneratorTbl[8];
    ff = &effElementFFTbl[16];

    m_gpTail = new ccParticleGenerator(gen, ff, 0, 0, 0);
    SetGeneratorPos(m_gpTail, m_pos);
    m_gpTail->SyncPos(m_pos);
    startParticleGenerator(m_gpTail);


    m_gpTail->pauseFlag = 1;
}

ccStarElement::~ccStarElement()
{
    if (ccCheckParticleGenerator(m_gpTail)) {
        m_gpTail->pauseFlag = 0;
        m_gpTail->ParticleKill();
    }
}

// Spins 12 degrees per frame
void ccStarElement::Draw()
{
    ccEff* eff = &m_star;
    float rot;
    eff->scaleX = eff->scaleY = m_scale[0];
    eff->transparency = m_transparency;
    eff->rotate = m_dirc[1];
    eff->Draw(m_pos, 0);

    rot = m_dirc[1];
    rot += 0.20943952f * PC_DtScale();
    if (rot > 3.1415927f) {
        rot -= 6.2831855f;
    }
    m_dirc[1] = rot;
}

ccRockElement::ccRockElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* nameTbl[4] = { "CMP_x102a", "CMP_x102b", "CMP_x102c", "CMP_x102d" };

    m_cmpRock = new ccClump(ccsc, nameTbl[ccRand() & 3]);
}

ccRockElement::~ccRockElement()
{
    delete m_cmpRock;
}

void ccRockElement::Draw()
{
    ccClump* cmp = m_cmpRock;

    cmp->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    cmp->SetTransparency(m_transparency);
    cmp->Draw();
}

ccDarkElement::ccDarkElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    m_cmpDark = new ccClump(ccsc, "CMP_x604");

    for (int i = 0; i < 3; i++) {
        m_dirc[i] = ccRandF(3.1415927f);
    }
}

ccDarkElement::~ccDarkElement()
{
    delete m_cmpDark;
}

void ccDarkElement::Draw()
{
    ccClump* cmp = m_cmpDark;

    cmp->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    cmp->SetTransparency(m_transparency);
    cmp->Draw();


    for (int i = 1; i < 3; i++) {
        m_dirc[i] += 0.20943952f * PC_DtScale();
        if (m_dirc[i] > 3.1415927f) {
            m_dirc[i] -= 6.2831855f;
        }
    }
}

ccThunderElement::ccThunderElement()
{
    ccStream* ccscPtcl = ccStream::GetCCSAdrs("particle");

    // Unused
    CONNECTION_T* co = m_connection;












    m_bow = new ccClump(ccscPtcl, "CMP_x012");
    m_bow->SetFogSw(0);

    m_anmIndex = 0;
    m_bShock = 0;
}

ccThunderElement::~ccThunderElement()
{



    delete m_bow;
}

// Jitters 18 joints; draws anmIndex bow segments
void ccThunderElement::Draw()
{
    CONNECTION_T* co;
    CONNECTION_T* nco;
    ccClump* bow;
    int i;
    sceVu0FVECTOR pv;
    float rotz;
    sceVu0FMATRIX mat;
    float dist;
    float dist3D;
    float dircZ;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR posP;
    float tan;
    int anmIndex;
    float transparency;
    nco = (co = m_connection) + 1;
    bow = m_bow;









    anmIndex = m_anmIndex;



    transparency = m_transparency;



    sceVu0CopyVector(co->pos, m_sp);
    ccTransPosW2P(co->posP, co->pos);
    sceVu0CopyVector(co[19].pos, m_ep);
    ccTransPosW2P(co[19].posP, co[19].pos);
    ccTransPosW2P(spP, m_sp);
    ccTransPosW2P(epP, m_ep);


    co = nco;
    for (i = 0; i < 18; i++) {

        pv[0] = ccRandF(100.0f);
        pv[1] = 0.0f;
        pv[2] = 100.0f * -i - 100.0f;
        pv[3] = 1.0f;


        rotz = ccRandF(3.1415927f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, rotz);
        sceVu0ApplyMatrix(pv, mat, pv);


        sceVu0AddVector(co->posP, pv, spP);
        ccTransPosP2W(co->pos, co->posP);

        co++;
    }



    co = nco - 1;
    for (int i = 0; i < anmIndex; i++) {






        sceVu0CopyVector(posP, co->posP);
        sceVu0CopyVector(tposP, nco->posP);


        dircZ = ccGetDirc(posP, tposP);
        dist = ccGetDist(posP, tposP);
        dist3D = ccGetDist3D(posP, tposP);
        tan = atan2f(co->pos[2] - nco->pos[2], dist);



        sceVu0UnitMatrix(mat);

        mat[0][0] = 3.0f;
        mat[1][1] = 0.0011111111f * dist3D;
        mat[2][2] = 3.0f;

        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, dircZ);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0TransMatrix(mat, mat, co->pos);



        SetFrameMatrix(bow, mat);
        bow->SetTransparency(transparency);
        bow->Draw();















        co++;
        nco++;
    }

    if (!PC_IsFixedTick()) {
        return;
    }


    if (anmIndex != 19) {
        anmIndex++;
        if (anmIndex == 19) {
            m_bShock = 1;
        }
    }

    if (m_bShock == 1) {
        m_endFlag = 1;
        m_status[0] = 1;
        m_bShock = 2;
    }

    if (m_bShock == 2) {
        float t = m_transparency;
        t -= 0.06666667f;
        if (t < 0.0f) {
            t = 0.0f;
            m_delFlag = 1;
        }
        m_transparency = t;
    }

    m_anmIndex = anmIndex;
}

ccIceElement::ccIceElement(int type)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* nameTbl[9] = { "CMP_x201a", "CMP_x201b", "CMP_x201c", "CMP_x201d", "CMP_x202a", "CMP_x202b", "CMP_x202c", "CMP_x202d", "CMP_x203a" };





    if (type < 0 || type > 8) {
        type = abs(ccRand()) % 8;
    }
    m_cmpIce = new ccClump(ccsc, nameTbl[type]);
}

ccIceElement::~ccIceElement()
{
    delete m_cmpIce;
}

void ccIceElement::Draw()
{
    sceVu0FMATRIX mat;

    sceVu0UnitMatrix(mat);
    mat[0][0] = m_scale[0];
    mat[1][1] = m_scale[1];
    mat[2][2] = m_scale[2];
    sceVu0RotMatrixX(mat, mat, m_dirc[0]);
    sceVu0RotMatrixY(mat, mat, m_dirc[1]);
    sceVu0RotMatrixZ(mat, mat, m_dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0CopyVector(mat[3], m_pos);

    SetFrameMatrix(m_cmpIce, mat);
    m_cmpIce->SetTransparency(m_transparency);
    m_cmpIce->Draw();
}

class ccAutoRingElement : public ccDrawElement {
public:
    /* 0x190 */ ccRingElement* m_ring;
    /* 0x194 */ float m_scaleSpd;

    ~ccAutoRingElement();
    void Draw();
}; /* size 0x1A0 */

// FAKEMATCH
ccAutoRingElement::~ccAutoRingElement()
{
}

// FAKEMATCH
void ccAutoRingElement::Draw()
{
    if (m_ring) {
        m_ring->Scale[0] += m_scaleSpd * PC_DtScale();
    }
}

ccRingElement::~ccRingElement()
{
    delete EffCmp;
}

// Mode is a ring texture id
void ccRingElement::SetModel(int Mode)
{
    switch (Mode) {
    case 0x20:
    case 0xA1:


        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030";
        break;
    case 0xA2:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c1";
        break;
    case 0xA3:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c2";
        break;
    case 0xA4:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c3";
        break;
    case 0xA5:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c4";
        break;
    case 0xA6:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c5";
        break;
    case 0xA7:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c6";
        break;
    case 0x21:
    case 0xA8:

        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031";
        break;
    case 0xA9:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c1";
        break;
    case 0xAA:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c2";
        break;
    case 0xAB:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c3";
        break;
    case 0xAC:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c4";
        break;
    case 0xAD:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c5";
        break;
    case 0xAE:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c6";
        break;
    case 0x22:


        CMPSTR = "CMP_x032";
        break;
    case 0x23:
    case 0xAF:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033";
        break;
    case 0xB0:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c1";
        break;
    case 0xB1:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c2";
        break;
    case 0xB2:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c3";
        break;
    case 0xB3:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c4";
        break;
    case 0xB4:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c5";
        break;
    case 0xB5:

        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c6";
        break;
    case 0x2A:
    case 0xBE:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037";
        break;
    case 0xBF:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c1";
        break;
    case 0xC0:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c2";
        break;
    case 0xC1:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c3";
        break;
    case 0xC2:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c4";
        break;
    case 0xC3:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c5";
        break;
    case 0xC4:

        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c6";
        break;
    case 0x2B:
    case 0xC5:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003";
        break;
    case 0xC6:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c1";
        break;
    case 0xC7:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c2";

        break;
    case 0xC8:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c3";

        break;
    case 0xC9:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c4";

        break;
    case 0xCA:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c5";

        break;
    case 0xCB:

        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c6";
        break;
    }
}

ccRingElement::ccRingElement(float* VP, float* VR, float* VS, int Mode)
{
    int ClutFlg;
    ccClutChunk* tempChunk;
    ccClutChunk* old;
    ClutFlg = 0; // UNUSED: for DWARF
    EnyFlg = 0;
    Flg = 0;

    Transparency = 1.0f;
    Tpoint = 0.05f;

    CLUTSTR = 0;


    SetModel(Mode);



    Effccsc = ccStream::GetCCSAdrs("particle");
    EffCmp = new ccClump(Effccsc, CMPSTR);
    EffCmp->SetFogSw(0);


    if (CLUTSTR) {

        EffCmp->Duplicate(0x2000);



        tempChunk = (ccClutChunk*)Effccsc->GetChunkAdrsF(CLUTSTR, 0);

        old = (ccClutChunk*)Effccsc->GetChunkAdrsF(CLUT, 0);
        EffCmp->ChangeClut(tempChunk, old);
    }

    sceVu0CopyVector(Pos, VP);
    sceVu0CopyVector(Rot, VR);
    sceVu0CopyVector(Scale, VS);


    Spoint[0] = Spoint[1] = Spoint[2] = Spoint[3] = 0.5f;
}

// Grows by Spoint, fades by Tpoint per frame
void ccRingElement::Draw()
{
    float t;
    if (!EnyFlg) {

        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
    }
    else {
        float dt = PC_DtScale();
        sceVu0FVECTOR ds;

        t = Transparency;
        sceVu0ScaleVector(ds, Spoint, dt);
        sceVu0AddVector(Scale, Scale, ds);
        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
        EffCmp->SetTransparency(t);
        t -= Tpoint * dt;
        if (t < 0.0f) {
            m_delFlag = 1;
        }
        Transparency = t;
    }



    EffCmp->Draw();
}

ccFireBallElement::ccFireBallElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    m_anmBall = new ccAnm;
    m_anmBall->SetAnm(ccsc, "ANM_x300", 0);
    m_anmBall->SetFogSw(0);
}

ccFireBallElement::~ccFireBallElement()
{









    delete m_anmBall;
}

void ccFireBallElement::Draw()
{
    ccAnm* anm = m_anmBall;
    int anmEnd;

    anmEnd = PcAnimateRender(anm);
    anm->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    anm->localtp = m_transparency;
    anm->Draw();
    if (anmEnd) {
        anm->SetAnm(anm->anmChunk, 0);
    }
    return;
}

ccPlasmaBallElement::ccPlasmaBallElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    m_anmBall = new ccAnm;
    m_anmBall->SetAnm(ccsc, "ANM_x502", 0);
    m_anmBall->SetFogSw(0);
}

ccPlasmaBallElement::~ccPlasmaBallElement()
{
    delete m_anmBall;
}

void ccPlasmaBallElement::Draw()
{
    ccAnm* anm = m_anmBall;

    PcAnimateRender(anm);
    anm->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    anm->localtp = m_transparency;
    anm->Draw();
}

ccSoilUpheavalElement::ccSoilUpheavalElement(int type)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* nameTbl[4] = { "CMP_x101a", "CMP_x101b", "CMP_x101c", "CMP_x101d" };

    m_attr = 4;

    if (type < 0 || type > 3) {
        type = abs(ccRand() & 3);
    }
    m_rock.Init((ccClumpChunk*)ccsc->GetChunkAdrsF(nameTbl[type], 0));

    SetFade(0.0f, 1.0f, 8.0f);
}

// Rock breakout (fragments, dust, flash) and the summoning ring
static inline void SoilBurst(ccSoilUpheavalElement* e)
{
    float r[4];

    ClearVector(r);
    r[0] = DEG2RAD(-0x4000);
    r[2] = ccRandF(3.1415927f);
    effUpheavalFragment(e->m_pos, r, 40.0f, 2, 0);
    effRadiateSomething2(e->m_pos, r, 45.0f, e->m_attr, 4);
    ClearVector(r);
    r[0] = DEG2RAD(-0x4000);
    effUpheavalFlash(e->m_pos, r, 40.0f, 6, 0);
    effSummonRingElement(e->m_sp, e->m_dirc, 0xCA);
}

void ccSoilUpheavalElement::Draw()
{
    ccClump* rock = &m_rock;
    int LIFTUP = 14;
    int STOP = 17;
    int WAIT = 27;
    int cnt;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR speed;
    sceVu0FVECTOR spP;

    rock->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    rock->SetTransparency(m_transparency);
    rock->Draw();
    if (!PC_IsFixedTick()) {
        return;
    }

    PcFixedDtScope pcFixed;
    cnt = m_count++;
    sceVu0CopyVector(offset, m_offset);
    sceVu0CopyVector(speed, m_speed);


    if (cnt == 0) {
        offset[2] = -1170.0f;
        speed[0] = 100.0f;
    }
    else if (cnt < LIFTUP) {
        speed[0] += -1.1f;
        offset[2] += speed[0];
    }
    else if (cnt < STOP) {
        speed[0] = -0.5f * speed[0];
        offset[2] += speed[0];
    }
    else if (cnt < WAIT) {
        speed[0] = -10.0f;
    }
    else {
        offset[2] += speed[0];
    }

    sceVu0CopyVector(m_offset, offset);
    sceVu0CopyVector(m_speed, speed);

    ccTransPosW2P(spP, m_sp);
    sceVu0AddVector(spP, spP, offset);
    ccTransPosP2W(m_pos, spP);


    switch (m_proccess) {
    case 0:
        if (cnt < LIFTUP) {
            AnimateFade();
        }
        else {
            SoilBurst(this);
            SetFade(1.0f, 0.0f, 10.0f);
            m_proccess++;
        }
        break;
    case 1:

        if (cnt > WAIT) {
            if (AnimateFade()) {
                m_delFlag = 1;
            }
        }
        break;
    }
}

ccTreeUpheavalElement::ccTreeUpheavalElement(int type)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* nameTbl[4] = { "CMP_x401a_1", "CMP_x401b_1", "CMP_x401c_1", "CMP_x401d_1" };

    m_attr = 0x20;

    if (type < 0 || type > 3) {
        type = abs(ccRand() & 3);
    }
    m_tree.Init((ccClumpChunk*)ccsc->GetChunkAdrsF(nameTbl[type], 0));

    SetFade(0.0f, 1.0f, 8.0f);
    m_scale[0] = m_scale[1] = m_scale[2] = 2.0f;
}

ccTreeUpheavalElement::~ccTreeUpheavalElement()
{
}

void ccTreeUpheavalElement::Draw()
{
    int LIFTUP = 14;
    int STOP = 17;
    int WAIT = 27;
    int cnt;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR speed;
    sceVu0FVECTOR spP;
    ccClump* tree;
    sceVu0FVECTOR r;

    tree = &m_tree;

    tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    tree->SetTransparency(m_transparency);
    tree->Draw();
    if (!PC_IsFixedTick()) {
        return;
    }

    PcFixedDtScope pcFixed;
    cnt = m_count++;
    sceVu0CopyVector(offset, m_offset);
    sceVu0CopyVector(speed, m_speed);


    if (cnt == 0) {
        offset[2] = -1170.0f;
        speed[0] = 100.0f;
    }
    else if (cnt < LIFTUP) {
        speed[0] += -1.1f;
        offset[2] += speed[0];
    }
    else if (cnt < STOP) {
        speed[0] = -0.5f * speed[0];
        offset[2] += speed[0];
    }
    else if (cnt < WAIT) {
        speed[0] = -10.0f;
    }
    else {
        offset[2] += speed[0];
    }

    sceVu0CopyVector(m_offset, offset);
    sceVu0CopyVector(m_speed, speed);

    ccTransPosW2P(spP, m_sp);
    sceVu0AddVector(spP, spP, offset);
    ccTransPosP2W(m_pos, spP);


    switch (m_proccess) {
    case 0:
        if (cnt < LIFTUP) {
            AnimateFade();
        }
        else {

            effUpheavalFragment(m_pos, r, 40.0f, 2, 2);
            effRadiateSomething2(m_pos, r, 45.0f, m_attr, 4);


            ClearVector(r);
            r[0] = DEG2RAD(-0x4000);
            effUpheavalFlash(m_pos, r, 40.0f, 6, 2);

            SetFade(1.0f, 0.0f, 10.0f);
            m_proccess++;
        }
        break;
    case 1:

        if (cnt > WAIT) {
            if (AnimateFade()) {
                m_delFlag = 1;
            }
        }
        break;
    }
}

ccBlantchElement::ccBlantchElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    char* name[4] = { "CMP_x406a", "CMP_x406b", "CMP_x406c", "CMP_x406e" };

    m_cmpTree = new ccClump(ccsc, name[abs(ccRand() & 3)]);
}

ccBlantchElement::~ccBlantchElement()
{
    delete m_cmpTree;
}

void ccBlantchElement::Draw()
{
    ccClump* tree = m_cmpTree;

    tree->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    tree->SetTransparency(m_transparency);
    tree->Draw();
}

ccDarkBatElement::ccDarkBatElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    m_anmBat = new ccAnm;
    m_anmBat->SetAnm(ccsc, "ANM_x603", 0);
}

ccDarkBatElement::~ccDarkBatElement()
{
    delete m_anmBat;
}

void ccDarkBatElement::Draw()
{
    ccAnm* anm = m_anmBat;
    int anmEnd;

    anmEnd = PcAnimateRender(anm);
    anm->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    anm->localtp = m_transparency;
    anm->Draw();
    if (anmEnd) {
        anm->SetAnm(anm->anmChunk, 0);
    }
}

// Recolours the four parts by attribute
ccExplodeElement::ccExplodeElement(int attr)
{







    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    ccClutChunk* clut;
    ccObj* obj;
    char* nameTbl[4] = { "OBJ_x048", "OBJ_x049", "OBJ_x050", "OBJ_x051" };






    char* cltTbl[4] = { "CLT_x048", "CLT_x049", "CLT_x050", "CLT_x051" };
    char* c;
    char buff[32];
    int i;





    m_attr = attr;
    m_anm = new ccAnm;
    m_anm->SetAnm(ccsc, "ANM_x305", 0);

    m_scale[0] = m_scale[1] = m_scale[2] = 2.0f;

    switch (attr) {
    case 0x10:
        c = "";
        break;
    case 0x8:
        c = "c1";
        break;
    case 0x40:
        c = "c2";
        break;
    case 0x20:
        c = "c3";
        break;
    case 0x80:
        c = "c4";
        break;
    case 0x4:
        c = "c5";
        break;
    }




    for (i = 0; i < 4; i++) {
        obj = (ccObj*)GetSubst(m_anm, nameTbl[i]);

        strcpy(buff, cltTbl[i]);
        strcat(buff, c);

        clut = (ccClutChunk*)ccsc->GetChunkAdrsF(buff, 0);



        obj->Duplicate(0x2000);

        if (obj->model) {
            obj->model->ChangeClut(clut, static_cast<ccClutChunk*>(0));
        }
        obj->fogSW = 0;
    }
}

ccExplodeElement::~ccExplodeElement()
{
    delete m_anm;
}

void ccExplodeElement::Draw()
{
    ccAnm* anm = m_anm;
    PcRenderDtScope pcRenderDt;
    sceVu0FVECTOR dv;


    int anmEnd = anm->AnimateForward();
    anm->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    anm->localtp = m_transparency;
    anm->Draw();

    AnimateFade();
    AnimateScale();

    ccTransPosW2P(m_pos, m_pos);
    sceVu0ScaleVector(dv, m_speed, PC_DtScale());
    sceVu0AddVector(m_pos, m_pos, dv);
    ccTransPosP2W(m_pos, m_pos);

    if (anmEnd) {
        m_delFlag = 1;
    }
}

// gp/vp/rp/fp: generation, motion, radius, fade parameters
ccEnergyGrowElement::ccEnergyGrowElement(float* gp, float* vp, float* rp, float* fp, int type)
{
    int n;
    ENERGY_T* tbl;
    ccStream* ccscPtcl;
    ccEffChunk* eff;
    ccClutChunk* clt;
    char* cltStr;
    n = gp[2];
    tbl = new ENERGY_T[n];
    memset(tbl, 0, n * sizeof(ENERGY_T));

    m_tblNum = n;
    m_energyTbl = tbl;

    m_genV = gp[0];
    m_genA = gp[1];
    m_genRnd = gp[3];

    m_movV = vp[0];
    m_movA = vp[1];
    m_movMax = vp[2];
    m_movRnd = vp[3];

    m_radius = rp[0];
    m_radV = rp[1];
    m_radMax = rp[2];
    m_radRnd = rp[3];

    m_fadeIn = fp[0];
    m_noFade = fp[1];
    m_fadeOut = fp[2];
    m_fadeRnd = fp[3];

    ccscPtcl = ccStream::GetCCSAdrs("particle");
    eff = (ccEffChunk*)ccscPtcl->GetChunkAdrsF("EFF_x005", 0);

    cltStr = 0;

    if (type >= 0x86 && type <= 0x8C) {
        char* c[7] = { "CLT_x005", "CLT_x005c1", "CLT_x005c2", "CLT_x005c3", "CLT_x005c4", "CLT_x005c5", "CLT_x005c6" };









        cltStr = c[(unsigned int)(type - 0x86)];
    }
    if (cltStr) {
        clt = (ccClutChunk*)ccscPtcl->GetChunkAdrsF(cltStr, 0);
    }
    m_energy.Init(eff, 1);
    m_energy.tex.clutChunk = clt;
    m_energy.SetPrim(m_energy.GetPrim() & ~0x20);
    m_energy.scaleX = m_energy.scaleY = 5.0f;
}

ccEnergyGrowElement::~ccEnergyGrowElement()
{
    delete[] m_energyTbl;
}

// Particles fade in, hold, then fade out while rising
void ccEnergyGrowElement::Draw()
{
    ENERGY_T* tbl;
    ccEff* eff = &m_energy;
    int tblNum = m_tblNum;
    float t;
    float v;
    int allend = 1;
    float movA = m_movA;
    float movMax = m_movMax;
    float movV = m_movV;

    float dt = PC_DtScale();

    tbl = m_energyTbl;


    while (tblNum--) {
        if (tbl->status) {
            allend = 0;
            eff->transparency = tbl->transparency;
            eff->Draw(tbl->pos, tbl->anmIndex);


            v = tbl->velocity;
            tbl->pos[2] += v * dt;
            v += movA * dt;
            if (movV < movMax && v > movMax) {
                v = movMax;
            }
            tbl->velocity = v;

            switch (tbl->status) {
            case 1:
                t = tbl->transparency;
                t += (1.0f / tbl->fadeIn) * dt;
                if (t > 1.0f) {
                    t = 1.0f;
                    tbl->status++;
                }
                tbl->transparency = t;

                break;

            case 2:
                t = tbl->noFade;
                t -= dt;
                if (t < 0.0f) {
                    t = 0.0f;
                    tbl->status++;
                }
                tbl->noFade = t;

                break;

            case 3:
                t = tbl->transparency;
                t -= (1.0f / tbl->fadeOut) * dt;
                if (t < 0.0f) {
                    t = 0.0f;
                    tbl->status = 0;
                }
                tbl->transparency = t;
                break;
            }
        }
        tbl++;
    }

    if (!PC_IsFixedTick()) {
        return;
    }

    if (m_life) {
        _Entry(m_genV);
    }
    if (m_genA) {
        m_genV += m_genA;
    }
    if (m_genRnd) {
        m_genV = m_genV * ccRandF(1.0f, m_genRnd);
    }
    if (m_genV < 0) {
        m_genV = -m_genV;
    }

    if (m_radius < m_radMax) {
        m_radius += m_radV;
    }
    if (m_life > 0) {
        m_life--;
    }
    else if (m_life == 0 && allend) {
        m_delFlag = 1;
    }
}

// Starts n idle particles on the generation ring
void ccEnergyGrowElement::_Entry(int n)
{
    int i;
    int k;
    int index = 0;
    int tblNum = m_tblNum;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    float radius = m_radius;
    float velocity = m_movV;
    float movRnd = m_movRnd;
    ENERGY_T* tbl = m_energyTbl;
    float radRnd = m_radRnd;
    float rnd;
    int fadeIn = m_fadeIn;
    int fadeOut = m_fadeOut;
    int noFade = m_noFade;
    float fadeRnd = m_fadeRnd;

    sceVu0CopyVector(pos, m_pos);

    for (i = 0; i < n; i++) {
        for (k = index; k < tblNum; k++) {
            if (!tbl->status) {
                rnd = radRnd + fabs(ccRandF(1.0f - radRnd));

                ClearVector(offset);
                offset[0] = radius * rnd;
                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
                sceVu0ApplyMatrix(offset, mat, offset);

                sceVu0AddVector(tbl->pos, pos, offset);


                rnd = 1.0f;
                if (movRnd) {
                    if (movRnd == 1.0f) {
                        rnd = fabs(ccRandF(1.0f));
                    }
                    else {
                        rnd = movRnd + fabs(ccRandF(1.0f - movRnd));
                    }
                }
                tbl->velocity = velocity * rnd;


                rnd = 1.0f;
                if (fadeRnd) {
                    if (fadeRnd == 1.0f) {
                        rnd = fabs(ccRandF(1.0f));
                    }
                    else {
                        rnd = fadeRnd + fabs(ccRandF(1.0f - fadeRnd));
                    }
                }
                tbl->fadeIn = fadeIn * rnd;
                tbl->noFade = noFade * rnd;
                tbl->fadeOut = fadeOut * rnd;


                tbl->status = 1;
                tbl->transparency = 1.0f;

                index++;
                tbl++;

                break;
            }
            index++;
            tbl++;
        }
    }
}

inline void ccEnergyGrowElement::Main()
{
    Draw();
}

ccBubbleElement::ccBubbleElement()
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    m_bubble = new ccEff(ccsc, "EFF_x006", 1);
    m_bubble->SetPrim(m_bubble->GetPrim() & ~0x20);

    m_pat = 0;

    SetFade(0.0f, 1.0f, 8.0f);
    SetScaleAnm(0.0f, 10.0f, 8.0f);
}

ccBubbleElement::~ccBubbleElement()
{
    delete m_bubble;
}

void ccBubbleElement::Draw()
{
    ccEff* eff = m_bubble;
    PcRenderDtScope pcRenderDt;
    int fadeEnd;
    int scaleEnd;
    eff->transparency = m_transparency;
    eff->scaleX = m_scale[0];
    eff->scaleY = m_scale[1];
    eff->Draw(m_pos, m_pat);
    if (PC_IsFixedTick()) {
        m_pat++;
        if (m_pat >= eff->GetPatNum()) {
            m_pat = 0;
        }
    }




    fadeEnd = AnimateFade();
    scaleEnd = AnimateScale();

    switch (m_proccess) {
    case 0:
        if (fadeEnd && scaleEnd) {
            SetFade(1.0f, 0.0f, 8.0f);
            SetScaleAnm(m_scale[0], 0.0f, 8.0f);
            m_proccess++;
        }
        break;
    case 1:

        if (fadeEnd && scaleEnd) {
            m_delFlag = 1;
        }
        break;
    }
}

ccEffectElement* ccFallElementGenerate(ccSkill* skillPtr, int atr, int level)
{
    ccEffectElement* eff;




    if (((unsigned int)atr & 0xFC) == 0x40) {
        eff = new ccThunderFallElement(skillPtr, level);
    }
    else {
        eff = new ccFallElement(skillPtr, atr & 0xFC, level);
    }

    if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
        delete eff;
        eff = 0;
    }

    return eff;
}

class ccTornadeObjectCtrlElement : public ccEffectElement {
public:
    /* 0x190 */ ccEffectElement* m_element;
    /* 0x194 */ signed short m_rotSpeed[4];
    /* 0x19C */ float m_radius;

    ~ccTornadeObjectCtrlElement();
    void Main();
}; /* size 0x1A0 */

// FAKEMATCH
ccTornadeObjectCtrlElement::~ccTornadeObjectCtrlElement()
{
}

// FAKEMATCH
void ccTornadeObjectCtrlElement::Main()
{
    if (PC_IsFixedTick() && m_element) {
        m_element->m_count += m_rotSpeed[0];
    }
}

// Three offsets, 120 degrees apart
ccTornadeElement::ccTornadeElement(ccSkill* skillPtr, int level)
{
    m_level = level;
    m_skillPtr = skillPtr;
    m_target = skillPtr->target;
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    m_skillType = m_skillPtr->param->type;

    float r = 0.0f;
    float radius = 300.0f;
    m_index = 0;
    for (int i = 0; i < 3; i++) {
        ClearVector(m_offsets[i]);
        m_offsets[i][0] = radius * cosf(r);
        m_offsets[i][1] = radius * sinf(r);

        r += 2.0943952f;
        if (r > 3.1415927f) {
            r -= 6.2831855f;
        }
    }

    ClearVector(m_offsets[3]);
}

void ccTornadeElement::Main()
{
    if (!PC_IsFixedTick()) {
        return;
    }

    if (ccSkillEntryCheck(m_skillPtr)) {
        sceVu0CopyVector(m_tPos, m_skillPtr->tPos);

        if (!ccCheckTarget(m_skillPtr->creator)) {
            m_delFlag = 1;
            return;
        }
    }

    if (m_level == 3) {
        _Level3();
    }
    else {
        _Level4();
    }
}

inline void ccTornadeElement::EntryRings(int index, ccSkillParam* param, int level)
{
    effSkillTornadeRingsPos(m_tPos, m_offsets[index], param->type & 0xFC, level);
}

inline void ccTornadeElement::EntrySmoke(int index, ccSkillParam* param, int level)
{
    effSkillTornadeSmoke(m_tPos, m_offsets[index], param->type & 0xFC, level);
}

// Three smoke columns, rings, then nine strikes
void ccTornadeElement::_Level3()
{



    int START_1[4] = { 20, 25, 30, 35 };
    int START_2[4] = { 30, 35, 40, 45 };
    int BLUR = START_2[0] + 10;

    int TC1 = START_2[1] + 5;
    int TC2 = TC1 + 5;
    int TC3 = TC2 + 5;
    int TC4 = TC3 + 5;
    int TC5 = TC4 + 5;
    int TC6 = TC5 + 5;
    int TC7 = TC6 + 5;
    int TC8 = TC7 + 5;
    int TC9 = TC8 + 5;



    int count = m_count++;
    sceVu0FVECTOR tPos;
    sceVu0FVECTOR tPosP;
    int index = -1;
    ccChar* creator = 0;
    ccChar* target = 0;

    if (ccSkillEntryCheck(m_skillPtr)) {
        creator = m_skillPtr->creator;
        target = m_skillPtr->target;
    }



    sceVu0CopyVector(tPos, m_tPos);
    ccTransPosW2P(tPosP, tPos);

    if (count == START_1[0]) {
        index = 0;
    }
    else if (count == START_1[1]) {
        index = 1;
    }
    else if (count == START_1[2]) {
        index = 2;
    }
    if (index >= 0) {
        sceVu0FVECTOR p;

        effSkillTornadeSmoke(m_tPos, m_offsets[index], m_skillType & 0xFC, m_level);


        sceVu0AddVector(p, tPos, m_offsets[m_index]);
        effSummonRingElement(p, m_dirc, 0xC3);
    }




    index = -1;

    if (count == START_2[0]) {
        index = 0;
    }
    else if (count == START_2[1]) {
        index = 1;
    }
    else if (count == START_2[2]) {
        index = 2;
    }
    if (index >= 0) {

        int sndcode[4] = { 0x3A, 0x3B, 0x3C, 0x3D };
        sceVu0FVECTOR p;


        ccTransPosW2P(p, m_tPos);
        sceVu0AddVector(p, p, m_offsets[m_index]);
        ccTransPosP2W(p, p);


        ccSeOn3D(sndcode[m_level - 1], p);



        EntryRings(m_index++, m_skillPtr->param, 2);
    }









    if (count == TC1 || count == TC2 || count == TC3 || count == TC4 || count == TC5 || count == TC6 || count == TC7 || count == TC8 || count == TC9) {




        if (ccSkillEntryCheck(m_skillPtr)) {

            if (target && ccCheckTarget(target)) {

                ccSkillDamage(creator, target, m_skillPtr);
            }
            else {
                SkillDamage(creator, m_skillPtr);
            }
        }
    }

    else if (count > TC9) {
        m_delFlag = 1;
    }

    if (count == BLUR) {
        if (checkCameraShakeRange(m_tPos)) {
            ccMenu->menuNoiz->SetNoizBs(20);
            cameraShake(2, 2, 20, 2);
        }
    }
}

// _Level3 with four columns; only the last spawns smoke
void ccTornadeElement::_Level4()
{



    int START_1[4] = { 20, 25, 30, 35 };
    int START_2[4] = { 30, 35, 40, 45 };
    int BLUR = START_2[0] + 10;

    int TC1 = START_2[3] + 5;
    int TC2 = TC1 + 5;
    int TC3 = TC2 + 5;
    int TC4 = TC3 + 5;
    int TC5 = TC4 + 5;
    int TC6 = TC5 + 5;
    int TC7 = TC6 + 5;
    int TC8 = TC7 + 5;
    int TC9 = TC8 + 5;



    int count = m_count++;
    sceVu0FVECTOR tPos;
    sceVu0FVECTOR tPosP;
    int index = -1;
    ccChar* target = 0;
    ccChar* creator = 0;

    if (ccSkillEntryCheck(m_skillPtr)) {
        target = m_skillPtr->GetTarget();
        creator = m_skillPtr->GetCreator();
    }



    sceVu0CopyVector(tPos, m_tPos);
    ccTransPosW2P(tPosP, tPos);

    if (count == START_1[0]) {
        index = 0;
    }
    else if (count == START_1[1]) {
        index = 1;
    }
    else if (count == START_1[2]) {
        index = 2;
    }
    else if (count == START_1[3]) {
        index = 3;
    }
    if (index == 3) {
        sceVu0FVECTOR p;

        EntrySmoke(index, m_skillPtr->param, 3);


        sceVu0AddVector(p, tPos, m_offsets[m_index]);
        effSummonRingElement(p, m_dirc, 0xC3);
    }




    index = -1;

    if (count == START_2[0]) {
        index = 0;
    }
    else if (count == START_2[1]) {
        index = 1;
    }
    else if (count == START_2[2]) {
        index = 2;
    }
    else if (count == START_2[3]) {
        index = 3;
    }
    if (index >= 0) {

        int level = 2;
        int sndcode[4] = { 0x3A, 0x3B, 0x3C, 0x3D };
        sceVu0FVECTOR p;

        if (index == 3) {
            level = 4;
        }

        ccTransPosW2P(p, m_tPos);
        sceVu0AddVector(p, p, m_offsets[m_index]);
        ccTransPosP2W(p, p);


        ccSeOn3D(sndcode[level - 1], p);



        EntryRings(m_index++, m_skillPtr->param, level);
    }

    if (count == TC1 || count == TC2 || count == TC3 || count == TC4 || count == TC5 || count == TC6 || count == TC7 || count == TC8 || count == TC9) {




        if (ccSkillEntryCheck(m_skillPtr)) {

            if (target && ccCheckTarget(target)) {

                ccSkillDamage(creator, target, m_skillPtr);
            }
            else {
                SkillDamage(creator, m_skillPtr);
            }
        }
    }

    else if (count > TC9) {
        m_delFlag = 1;
    }

    if (count == BLUR) {
        if (checkCameraShakeRange(m_tPos)) {


            ccMenu->menuNoiz->SetNoizBs(20);


            cameraShake(0, 2, 20, 2);
        }
    }
}

ccEffectElement* ccConvergenceElementGenerate(ccSkill* skillPtr, int attr, int level)
{




    ccEffectElement* eff = new ccConvergenceElement(skillPtr, attr & 0xFC, level);
    ccEffectElementManager::GetInstance()->Entry(eff);

    return eff;
}

void effSummonRingElement(float* pos, float* dirc, int type)
{
    sceVu0FVECTOR s;
    ccRingElement* eff;

    s[0] = s[1] = s[2] = 1.0f;
    s[3] = 1.0f;

    eff = new ccRingElement(pos, dirc, s, type);
    eff->EnyFlg = 1;
    ccEffectElementManager::GetInstance()->Entry(eff);
}

ccEffectElement* effEnergyGrow(float* pos, float* gp, float* vp, float* rp, float* fp, int life, int type)
{
    ccEnergyGrowElement* eff;

    eff = new ccEnergyGrowElement(gp, vp, rp, fp, type);
    SetElementPos(eff, pos);
    eff->m_life = life;

    ccEffectElementManager::GetInstance()->Entry(eff);

    return eff;
}

ccEffectElement* effExplode3(float* pos, float* spd, float scale, int attr)
{
    ccEffectElement* eff;

    int attrTbl[6] = { 0x10, 0x8, 0x40, 0x20, 0x80, 0x4 };










    if (attr < 0 || attr > 5) {
        attr = abs(ccRand() % 6);
    }
    eff = new ccExplodeElement(attrTbl[attr] & 0xFC);
    sceVu0CopyVector(eff->m_pos, pos);
    sceVu0CopyVector(eff->m_speed, spd);
    eff->m_scale[0] = eff->m_scale[1] = eff->m_scale[2] = scale;

    if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
        delete eff;
        eff = 0;
    }

    return eff;
}

void effThunderShock(float* pos, int type)
{
    sceVu0FVECTOR spd;
    sceVu0FVECTOR dirc;
    int ringTex;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    ccParticleGenerator* gp;
    ccEffectElement* eff;
    ringTex = 0; // UNUSED: for DWARF
    if (type < 0 || type > 2) {
        type = 0;
    }





    ClearVector(dirc);
    ClearVector(spd);

    effSummonRingElement(pos, dirc, 200);

    gen = &effElementGeneratorTbl[2];
    ff = &effElementFFTbl[8];


    gp = new ccParticleGenerator(gen, ff, ff++, 0, 0);
    sceVu0CopyVector(gp->pos, pos);
    gp->pTexMod = 0xB;
    startParticleGenerator(gp);


    eff = effExplode3(pos, spd, 1.0f, 2);
    if (eff) {
        eff->SetScaleAnm(1.0f, 5.0f, 15.0f);
    }
}

ccEffectElement* ccSummonsElementGenerate(ccSkill* skillPtr, int attr, int level)
{
    ccSummonsSystemElement* eff = new ccSummonsSystemElement(skillPtr, attr, level);
    sceVu0FVECTOR pos;
    ccEffectElementManager::GetInstance()->Entry(eff);


    sceVu0CopyVector(pos, skillPtr->tPos);

















    return eff;
}

inline ccSoilUpheavalMngrElement::ccSoilUpheavalMngrElement(ccSkill* skillPtr, int level)
{
    m_skillPtr = skillPtr;
    m_level = level;
    m_target = skillPtr->target;
    sceVu0CopyVector(m_pos, skillPtr->tPos);
    sceVu0CopyVector(m_sp, skillPtr->tPos);
    sceVu0CopyVector(m_tPos, m_skillPtr->tPos);
    if (level == 4) {
        ccStream::GetCCSAdrs("particle");
    }
}

ccEffectElement* ccUpheavalElementGenerate(ccSkill* skillPtr, int level)
{
    ccEffectElement* eff = 0;

    switch (skillPtr->param->type & 0xFC) {
    case 0x8:
        eff = new ccIceUpheavalMngrElement(skillPtr, level);
        break;

    case 0x20:
        eff = new ccTreeUpheavalMngrElement(skillPtr, level);
        break;

    case 0x4:
        eff = new ccSoilUpheavalMngrElement(skillPtr, level);
        break;

    case 0x80:
        eff = new ccDarkUpheavalMngrElement(skillPtr, level);
        break;
    }

    if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
        delete eff;
        eff = 0;
    }

    return eff;
}

ccEffectElement* ccSkillTornadeElementsGenerate(ccSkill* skillPtr, int level)
{


    ccEffectElement* eff = new ccTornadeElement(skillPtr, level);

    if (ccEffectElementManager::GetInstance()->Entry(eff) == false) {
        delete eff;
        eff = 0;
    }

    return eff;
}

ccThunderBoltElement::~ccThunderBoltElement()
{

    delete EffCmp;
    delete[] m_thunderTbl;
}

ccThunderBoltElement::ccThunderBoltElement(float* vec, int SetTime, float Ran, int num, ccEffThunderData* dat)
{
    char* CLUT;
    char* CLUTSTR;
    char* CmpStr;
    char* PlaStr;
    ccClutChunk* tempChunk;
    ccClutChunk* old;
    Num = num;
    Time = SetTime;
    BottomRange = Ran;
    EndFlg = 0;
    m_thunderTbl = new THUNDER_T[Num + 1];


    if (dat) {
        DefaultScale = dat->DefaultScale;
        RandScale = dat->RandScale;


        DefaultAngle = dat->DefaultAngle;
        RandAngle = dat->RandAngle;

        Thunder_Mode = dat->Mode;
        flg = dat->EFF_SW;
        flg2 = dat->EFF_SW;

        sceVu0CopyVector(RndPoint, dat->RndPoint);
    }
    else {



        flg = 1;
        flg2 = 1;

        DefaultScale = 1;
        RandScale = 10;


        DefaultAngle = 0.0f;
        RandAngle = 3.1415927f;

        Thunder_Mode = 1;


        RndPoint[0] = 100.0f;
        RndPoint[1] = 100.0f;
        RndPoint[2] = 100.0f;
        RndPoint[3] = 1.0f;


        DefaultData.DefaultScale = DefaultScale;
        DefaultData.RandScale = RandScale;
        DefaultData.DefaultAngle = DefaultAngle;
        DefaultData.RandAngle = RandAngle;
        DefaultData.Mode = Thunder_Mode;
        DefaultData.EFF_SW = flg;
        ClearVector(DefaultData.OffSet);
        sceVu0CopyVector(DefaultData.RndPoint, RndPoint);
    }


    sceVu0CopyVector(CenterPos, vec);



    CLUT = "CLT_x012";


    switch (Thunder_Mode) {
    case 0:
        CLUTSTR = CLUT;
        break;
    case 1:

        CLUTSTR = "CLT_x012c1";
        break;
    default:

        CLUTSTR = CLUT;
        break;
    }


    CmpStr = "CMP_x012";



    PlaStr = "particle";
    Effccsc = ccStream::GetCCSAdrs(PlaStr);
    EffCmp = new ccClump(Effccsc, CmpStr);
    EffCmp->SetFogSw(0);



    EffCmp->Duplicate(0x2000);


    tempChunk = (ccClutChunk*)Effccsc->GetChunkAdrsF(CLUTSTR, 0);
    old = (ccClutChunk*)Effccsc->GetChunkAdrsF(CLUT, 0);
    EffCmp->ChangeClut(tempChunk, old);



    SetBreakPoint();


    UnitPoint();



    hoge = 0;
}

void ccThunderBoltElement::UnitPoint()
{
    THUNDER_T* tbl = m_thunderTbl;
    int i;
    float B;
    sceVu0FMATRIX mat;

    B = BottomRange / 10;


    for (i = 0; i < Num; i++) {
        sceVu0UnitMatrix(mat);
        ClearVector(tbl->spot);

        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));

        tbl->spot[1] = BottomRange - ccRandF(B);

        sceVu0ApplyMatrix(tbl->spot, mat, tbl->spot);
        sceVu0AddVector(tbl->spot, CenterPos, tbl->spot);

        tbl++;
    }
}

void ccThunderBoltElement::SetBreakPoint()
{
    int i;
    THUNDER_T* tbl;
    tbl = m_thunderTbl;

    for (i = 0; i < Num; i++) {
        tbl[i].breakPoint = abs(ccRand() & 7) + 5;
    }
}

// Bolts are chains of randomly bent segments
void ccThunderBoltElement::Draw()
{
    int tempBre;
    int i;
    THUNDER_T* tbl;
    ccClump* thunder;
    sceVu0FVECTOR tempSpot;
    sceVu0FVECTOR tempSpotNew;
    sceVu0FVECTOR NewPos;
    float ModelRange;
    float range;
    float XRot;
    float Rot;
    sceVu0FMATRIX Mat;
    sceVu0FMATRIX ModelMat;
    sceVu0FMATRIX TestMat;
    float scale;
    int breakPointNum;
    int num;
    tbl = m_thunderTbl;
    thunder = EffCmp;





    num = Num;



    if (flg) {
        ccParticleGenerator* gp;

        MissileSmokeGenerator[8].gLife = Time;
        if (350.0f > BottomRange + 100.0f) {
            MissileSmokeGenerator[8].gRadius = 350.0f;
        }
        else {
            MissileSmokeGenerator[8].gRadius = BottomRange + 100.0f;
        }
        gp = new ccParticleGenerator(&MissileSmokeGenerator[8], &MissileSmokeForceField[9], 0, 0, 0);

        sceVu0AddVector(CenterPos, CenterPos, DefaultData.OffSet);
        sceVu0CopyVector(gp->pos, CenterPos);
        if (gp) {
            gp->distSW = 0;
        }
        startParticleGenerator(gp);
        flg = 0;
    }


    ModelRange = 200.0f;
    range = 0.0011111111f * ModelRange;






    for (i = 0; i < num; i++) {

        ClearVector(tempSpotNew);

        scale = DefaultScale + fabs(ccRandF(RandScale));


        sceVu0CopyVector(tempSpotNew, tbl->spot);

















































        breakPointNum = tbl->breakPoint;
        for (tempBre = 0; tempBre < breakPointNum; tempBre++) {


            sceVu0UnitMatrix(Mat);
            sceVu0CopyMatrix(TestMat, Mat);

            ClearVector(NewPos);


            Mat[0][0] = scale;
            Mat[1][1] = range;
            Mat[2][2] = scale;


            NewPos[1] = ModelRange;
            Rot = ccRandF(3.1415927f);
            XRot = DefaultAngle + fabs(ccRandF(RandAngle));
            sceVu0RotMatrixX(Mat, Mat, XRot);
            sceVu0RotMatrixZ(Mat, Mat, Rot);



            sceVu0RotMatrixX(TestMat, TestMat, XRot);
            sceVu0RotMatrixZ(TestMat, TestMat, Rot);

            sceVu0CopyVector(tempSpot, tempSpotNew);

            sceVu0TransMatrix(ModelMat, Mat, tempSpot);
            sceVu0ApplyMatrix(tempSpotNew, TestMat, NewPos);


            sceVu0AddVector(tempSpotNew, tempSpotNew, tempSpot);

            SetFrameMatrix(thunder, ModelMat);
            thunder->Draw();
        }

        tbl++;
    }

    if (PC_IsFixedTick() && hoge++ == Time) {
        m_delFlag = 1;
        EndFlg = 1;

        if (flg2) {
            ccParticleGenerator* gp2;

            gp2 = new ccParticleGenerator(&BurstSmokeGenerator[10], &BurstSmokeForceField[15], 0, 0, 0);
            if (gp2) {
                gp2->distSW = 0;
            }
            sceVu0CopyVector(gp2->pos, CenterPos);

            startParticleGenerator(gp2);
        }
    }
}

ccResistantShieldElement::~ccResistantShieldElement()
{
    delete m_anmShield;
}

void ccResistantShieldElement::Main()
{
    int anmEnd;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;

    if (!ccCheckTarget(m_targetChar) || (m_targetChar->condition.dead != 0 && m_targetChar->condition.dead != 1)) {


        m_delFlag = 1;
    }
    else {



        sceVu0CopyVector(posP, m_targetChar->posP);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrix(mat, mat, m_dirc);
        sceVu0ApplyMatrix(offset, mat, m_offset);
        sceVu0AddVector(posP, posP, offset);
        ccTransPosP2W(m_pos, posP);

        anmEnd = m_anmShield->AnimateForward();
        m_anmShield->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
        m_anmShield->Draw();

        if (anmEnd) {
            m_delFlag = 1;
        }
    }
}

ccEffectElement* effResistantShield(ccChar* ch, int type, int size)
{

    ccEffectElement* eff = 0;
    int charType = ch->GetType();
    sceVu0FVECTOR scale;

    ClearVector(scale);


    if (charType & 0x60) {
        float s = 0.0f;

        if (size < 0) {
            size = ccCheckObjectSize(ch);
        }

        switch (size) {
        case 4:
            s = 2.0f;
            break;
        case 3:
            s = 4.0f;
            break;
        case 1:
            s = 7.0f;
            break;
        }

        scale[0] = scale[1] = scale[2] = 0.5f * s;


        eff = effResistantShield(ch, type, scale);
    }

    else if (charType & 0x80) {
        float s = 0.0f;

        switch (size) {
        case 4:
            s = 2.0f;
            break;
        case 3:
            s = 4.0f;
            break;
        case 1:
            s = 7.0f;
            break;
        }

        if (s > 0.0f) {
            scale[0] = scale[1] = scale[2] = s;
        }
        else {

            scale[0] = ch->base->width;
            scale[1] = ch->base->width;
            scale[2] = 0.5f * ch->base->height;
            scale[3] = 1.0f;

            sceVu0ScaleVector(scale, scale, 0.01f);
        }


        eff = effResistantShield(ch, type, scale);
    }

    return eff;
}

inline ccResistantShieldElement::ccResistantShieldElement(ccChar* ch, int type)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");

    if (type < 0) {
        type = 0;
    }
    else if (type > 1) {
        type = 1;
    }

    m_anmShield = new ccAnm;
    if (type == 0) {
        m_anmShield->SetAnm(ccsc, "ANM_x070", 0);
    }
    else {
        m_anmShield->SetAnm(ccsc, "ANM_x069", 0);
    }

    m_targetChar = ch;
}

ccEffectElement* effResistantShield(ccChar* ch, int type, float* scale)
{
    ccEffectElement* eff;
    ccChar* tch;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR dirc;
    if (!ccCheckTarget(ch) || (ch->condition.dead != 0 && ch->condition.dead != 1)) {


        return 0;
    }

    tch = ch->GetAffectPerson();
    if (ccCheckTarget(tch) && tch->condition.dead != 0 && tch->condition.dead != 1) {


        return 0;
    }


    eff = new ccResistantShieldElement(ch, type);
    if (eff && ccEffectElementManager::GetInstance()->Entry(eff)) {



        ClearVector(offset);
        offset[1] -= 0.5f * ch->base->width;
        offset[2] = 0.5f * ch->base->height;
        sceVu0CopyVector(eff->m_offset, offset);

        sceVu0CopyVector(eff->m_scale, scale);


        sceVu0CopyVector(pos, ch->pos);
        sceVu0CopyVector(posP, ch->posP);
        sceVu0CopyVector(tposP, ch->affectPerson->posP);


        ClearVector(dirc);
        dirc[2] = ccGetDirc(posP, tposP);

        sceVu0CopyVector(eff->m_dirc, dirc);


        ccSeOn3D(0x63, pos);
    }
    else if (eff) {
        delete eff;
        eff = 0;
    }

    return eff;
}

// FAKEMATCH: locals of dropped code; retail keeps their array types
static void DroppedArrays()
{
    short a0[4];

    SyncDCache(a0, a0);
}
