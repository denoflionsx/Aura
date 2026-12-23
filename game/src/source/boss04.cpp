#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/effect2.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/areab0.h"
#include "source/bosseff.h"

#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
extern "C" void ps2_log(const char* fmt, ...);

static const float sPi = 3.1415927f;

class PRED_TEXT {
public:
    /* 0x000 */ ccLayer* layer;
    /* 0x010 */ ccAnm anmText;
    /* 0x120 */ sceVu0FVECTOR pos;
    /* 0x130 */ sceVu0FVECTOR dirc;

    PRED_TEXT()
    {
        layer = new ccLayer;
        layer->Init(0xFE, sysLayer.view);
        layer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
        ZERO_VECTOR(pos);
        ZERO_VECTOR(dirc);
    }

    ~PRED_TEXT()
    {
        delete layer;
    }

    void Set(int id);

    // Nonzero once the text animation ends
    int Draw()
    {
        int aws;

        cameraGetRot(dirc, camID);
        aws = anmText.AnimateForward();
        ccLayer::active = layer;
        anmText.Draw();
        worldman->SetActiveLayer(0);
        return aws;
    }
    void Redraw()
    {
        ccLayer::active = layer;
        anmText.Draw();
        worldman->SetActiveLayer(0);
    }
}; /* size 0x140 */

class PREDICTION_T {
public:
    /* 0x00 */ sceVu0FVECTOR camPos;
    /* 0x10 */ sceVu0FVECTOR camView;
    /* 0x20 */ char quakeSW;
    /* 0x24 */ float quakeOffset;
    /* 0x28 */ float transparency;
    /* 0x2C */ int actCount;
    /* 0x30 */ ccLayer* revLayer;

    PREDICTION_T()
    {
        Init();
    }

    void Init()
    {
        ZERO_VECTOR(camPos);
        ZERO_VECTOR(camView);
        quakeSW = 0;
        quakeOffset = 0.0f;
        transparency = 1.0f;
        actCount = 0;
        revLayer = 0;
    }
}; /* size 0x40 */

// Mirrors the frame buffer

// mmo-server (milestone 7f): a copy of the Fidchell the server runs (boss.cpp PC_BossFollows)
// makes no decisions: the server's actions come through ChangeAction, its place through
// net_enemies.cpp, and what it chose through PC_Boss04Hint (kBossHint: its prediction, its
// skill attack's or magic's spell, whether it is a target). It casts nothing itself (the
// server's spells come as kBossSkill) and plays no drain (kBossDrain).
bool PC_BossFollows(ccBoss* b);

class ccBoss04 : public ccBoss {
public:
    /* 0x29350 */ ccClump* clumpx;
    /* 0x29354 */ ccClump* clumpw;
    /* 0x29360 */ PRED_TEXT m_predTxt;
    /* 0x294A0 */ ccAnm* anmw;
    /* 0x294A4 */ ccIBossEff* m_effMagic;
    /* 0x294A8 */ ccIBossEff* m_effDead;
    /* 0x294AC */ ccBufferReverce* m_br;
    /* 0x294B0 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x29500 */ ccEffect* m_effStart;
    /* 0x29504 */ int actSubProccess;
    /* 0x29508 */ int actSubCount;
    /* 0x2950C */ int m_stageEffId;
    /* 0x29510 */ int m_predId;
    /* 0x29514 */ int m_reservePred;
    /* 0x29518 */ float m_rotZ;
    /* 0x2951C */ float m_transparency;
    /* 0x29520 */ int m_skillID;
    /* 0x29530 */ PREDICTION_T m_predInfo;
    /* 0x29570 */ int m_patMode;

    ccBoss04();
    void Think();
    int ExecPatternIndex(int* patTbl, int index);
    void Affect();
    ~ccBoss04();
    void OnThinkNeutral();
    void OnThinkDmg();
    void OnThinkWave();
    void OnThinkDrain();
    void OnThinkPrediction();
    void OnThinkDrainAtk();
    void CalcAroundPos(float* cp, float* center, float dirc, float x, float z);
    void OnThinkExecPrediction();
    void PcCutAction(int next);
    int OnMeteoSworm();
    int OnIceBreak();
    int OnThunderStorm();
    int OnGroundQuake();
    void OnMagicCamera(ccChar* tp);
    void OnMagicCamera(float* vp, float* d, float* offset, short cameraID);
    void OffMagicCamera(int resetMode);
    void OnThinkBackDash();
    void OnThinkJump();
    void OnThinkWander();
    void OnThinkChase();
    void OnThinkEscape();
    void OnThinkTransfer();
    void OnThinkEpitaph();
    void OnThinkEpitaphWave();
    void OnThinkDashCenter();
    void OnThinkDead();
    void OnThinkSkill();
    void OnThinkMagic();
    void ChangePatternTbl(int* tbl, int mode);
    void RedrawThinkEff()
    {
        if (actNum == 3 && actProccess == 3) {
            m_predTxt.Redraw();
        }
        else if (PcThinkDrawn()) {
            // the ice break's inverted screen
            ccLayer::active = m_predInfo.revLayer;
            m_br->MakePacket();
        }
    }
}; /* size 0x29580 */

static inline void HideCommandTarget(ccBoss* bs)
{
    bs->EraseCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 1;
    }
}

static inline void ShowCommandTarget(ccBoss* bs)
{
    bs->EntryCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 0;
    }
}

static int boss04NormalActTbl[42] = {
    2, 60, 4, 1, 2, 90, 17, 3, 10, 0, 2, 60, 1, 6, 1000, 3, 14, 3, 10, 0, 2, 60, 4, 2, 60, 1, 3, 15, 2, 30, 6, 1000, 2, 90, 4, 2, 90, 1, 2, 120, 17, -1,
};

static int boss04SuperActTbl[45] = {
    2, 60, 16, 3, 17, 2, 30, 10, 0, 2, 90, 6, 1500, 4, 2, 60, 1, 2, 60, 14, 3, 10, 0, 2, 60, 4, 2, 60, 1, 3, 15, 2, 30, 6, 1000, 2, 90, 4, 2, 90, 1, 2, 120, 17, -1,
};

static int boss04EpitaphActTbl[31] = {
    2, 60, 6, 1000, 3, 18, 2, 90, 4, 1, 3, 3, 10, 0, 2, 90, 17, 3, 18, 2, 90, 1, 3, 17, 3, 11, 151, 2, 60, 3, -1,
};

// A reserved prediction takes priority
inline void ccBoss04::ChangePatternTbl(int* tbl, int mode)
{
    int* t;

    t = tbl;
    SetPatternTbl(t);
    m_patMode = mode;
    if (!CheckEpitaph() && m_reservePred) {
        ExecPattern(15, 0, 0, 0);
    }
    else {
        m_reservePred = 0;
        patIndex = ExecPatternIndex(t, 0);
    }
}

// Shows text id before the camera and plays its voice
inline void PRED_TEXT::Set(int id)
{
    const char* anmName[4] = { "ANM_ex41txt1", "ANM_ex41txt2", "ANM_ex41txt4", "ANM_ex41txt3" };
    float cpos[4];
    float crot[4];
    float ofs[4];
    float mat[4][4];
    float r;

    anmText.SetAnm(ccStream::GetCCSAdrs("x41"), anmName[id], 0);
    anmText.SetRenderState(CCRS_ZENABLE, 0);
    cameraGetPos(cpos, camID);
    cpos[3] = 1.0f;
    cameraGetRot(crot, camID);
    crot[3] = 1.0f;
    ccTransPosW2P(cpos, cpos);
    ccTransPosW2P(crot, crot);
    r = ccGetDirc(cpos, crot);
    ZERO_VECTOR(ofs);
    sceVu0CopyVector(pos, cpos);
    ofs[0] = 1000.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, r);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(ofs, mat, ofs);
    sceVu0AddVector(pos, pos, ofs);
    ccTransPosP2W(pos, pos);
    int voice[4] = { 0, 1, 3, 2 };
    ccEvVoiceRequest(-40, voice[id]);
}

static const char* boss0xAnmTbl[26] = {
    "ANM_ex41nut", 0, 0, 0, "ANM_ex41act2", 0, 0, 0, 0, 0, 0, 0, "ANM_ex4xnut", "ANM_ex4xact1", "ANM_ex4xdea0", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static void ccThBoss04Delete(void* bs)
{
    delete (ccBoss04*)bs;
}

void ccThBoss04(ccTscb* tscb)
{
    ccBoss04* bs;
    tscb->name = "BOSS04";

    bs = new ccBoss04;

    SetDeleteFunc(tscb, ccThBoss04Delete, bs);

    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);
        font->SetType(0);

        bs->Main();
    } while (!bs->CheckExit());

    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

ccBoss04::ccBoss04()
{
    SetBaseParam(ccGetBossParam(3), &param);

    actAnmTbl = boss0xAnmTbl;

    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();

    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;
    pos[2] += 10.0f;

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x41");

    clump = 0;

    clumpx = 0;

    clumpw = 0;

    anm = new ccAnm;

    ChangeAction(0, 0, 4);

    anmw = new ccAnm;

    m_effMagic = 0;
    actSubCount = 0;
    actSubProccess = 0;
    m_predInfo.Init();
    m_stageEffId = -1;
    m_effDead = 0;
    m_effMagic = 0;
    m_skillID = 0;
    m_effStart = 0;
    m_reservePred = 0;

    ccEntryCmnd(this);

    InitBossEffect(32);
    InitCenterPos();
    InitStageEffect();

    InitBossCamera(250.0f, 1500.0f);
    bossCam->SetMaxRenge(600.0f);

    InitAfterImage(anm, 32);
    {
        ENTRYAFTERIMAGE_T* t = &m_eai;
        t->maxFrame = 20.0f;
        t->color = -1;
        t->colorAlpha = 100.0f;
        t->colorSpd = 0.0f;
        t->transparency = 1.0f;
        t->transSpd = -0.05f;
    }

    bossBlur->Enable();
    bossBlur->SetFunc(ccBoss03BlurParamCB);

    ChangePatternTbl(boss04NormalActTbl, 0);
}

ccBoss04::~ccBoss04()
{
    delete anm;
    delete anmw;
}

void ccBoss04::Affect()
{
    if (affectType != 21) {
        if (actForbid == 2) {
            return;
        }
        if (lockPlayer) {
            return;
        }
    }

    ccBoss::Affect();

    switch (affectType) {
    case 21:
        HP = 5000;
        maxHP = 5000;

        break;

    case 1:
    case 3:
        if (!m_patMode) {
            if (GetPP() >= GetMaxPP() >> 1) {
                ChangePatternTbl(boss04SuperActTbl, 1);
            }
        }
        break;
    }
}

void ccBoss04::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;

    case 7:
        OnThinkDashCenter();
        break;

    case 1:
        OnThinkDmg();
        break;

    case 2:
        OnThinkDmg();
        break;

    case 5:
        OnThinkExecPrediction();
        break;

    case 4:
        OnThinkWave();
        break;

    case 3:
        OnThinkPrediction();
        break;

    case 6:
        if (PC_BossFollows(this)) {
            break; // (its drain's scene and the drain come from the server: kBossDrain, affect 13)
        }
        OnThinkDrainAtk();
        break;

    case 11:
        OnThinkDrain();
        break;

    case 12:
        OnThinkEpitaph();
        break;

    case 13:
        OnThinkEpitaphWave();
        break;

    case 14:
        OnThinkDead();
        break;

    case 20:
        OnThinkWander();
        break;

    case 21:
        OnThinkTransfer();
        break;

    case 22:
        OnThinkBackDash();
        break;

    case 23:
        OnThinkJump();
        break;

    case 16:
        OnThinkEscape();

        break;

    case 18:
        OnThinkChase();
        break;

    case 24:
        OnThinkSkill();
        break;

    case 25:
        OnThinkMagic();
        break;

    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

int ccBoss04::ExecPatternIndex(int* patTbl, int index)
{
    int _index;
    int pattern;
    int af;
    ccChar* target;
    int id;
    _index = index;
    pattern = patTbl[index++]; // Read only by the restart below
    af = 1;

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    if (pattern == -1) {
        pattern = patTbl[0];
        index = af;
    }

    patNum = pattern;

    switch (pattern) {
    case 14:

        m_reservePred = 1;

        ChangeAction(3, 3, 4);

        break;
    case 15:

        ChangeAction(5, 3, 4);

        m_reservePred = 0;

        break;
    case 9:
    case 11:
    case 10:

        if (pattern == 9 || pattern == 10) {
            int target = patTbl[index++];
            if (target < 0) {
                ccRand();
                ccChar* ch;
                ccChar* chTbl[3];
                int chNum;
                int i;
                chNum = 0;

                for (i = 0; i < 3; i++) {
                    ch = ccPartyManager.GetMemberChar(i);
                    if (ccCheckTarget(ch) && ch->condition.dead) {
                        chTbl[chNum++] = ch;
                    }
                }

                if (chNum == 0) {
                    ExecPattern(2, -1, 0, 0);
                    break;
                }

                targetChar = chTbl[abs(ccRand() % chNum)];
            }
            else {
                targetChar = SelectTarget(target, 999999.0f);
            }
        }

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetChar = SelectTarget(3, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, 30, 0, 0);
                return _index;
            }
        }
        CalcTargetInfo();

        if (pattern == 10) {
            ccRand(); // Keep the unused sound choice in the RNG sequence.
        ChangeAction(24, 3, 4);
        }
        else {
            id = patTbl[index++];
            if (pattern == 9) {
                target = targetChar;
            }
            else {
                target = this;
            }

            ccItemSkillRequest(this, target, id, 1);

            ExecPattern(2, -2, 0, 0);
        }
        break;
    case 1:

        if (CheckEpitaph()) {
            ChangeAction(13, 3, 4);
        }
        else {
            ChangeAction(4, 3, 4);
        }
        break;
    case 16:

        ChangeAction(6, 3, 4);
        break;
    case 17:

        ChangeAction(22, 3, 4);
        break;
    case 18:

        ChangeAction(25, 3, 4);
        break;
    default:

        index = ccBoss::ExecPatternIndex(patTbl, _index);
        break;
    }

    return index;
}

void ccBoss04::OnThinkNeutral()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    ccSetDirc(&dirc[2], targetDirc, 0x100);

    if (m_stopTime > 0) {
        if (m_stopCounter++ <= m_stopTime) {
            return;
        }
        m_stopTime = 0;
    }
    else if (m_stopTime == -1) {
        return;
    }
    else if (m_stopTime == -2) {
        if (skillID) {
            return;
        }
        m_stopTime = 0;
    }

    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {
        CalcTargetInfo();

        ChangeNextPattern();
    }
}

void ccBoss04::OnThinkDmg()
{
    if (CheckEpitaph()) {
        ChangeAction(12, 1, 4);
    }
    else {
        ChangeAction(0, 1, 4);
    }
    SpdDown(0.0f, 5.0f);
}

void ccBoss04::OnThinkWave()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:

        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
        anmw->frameSpd = 0x200;

        actProccess++;

        break;
    case 1:

        if (anm->frameNow == 25) {
            ccSeOn3D(0xDF, pos);
        }
        else if (anm->frameNow == 42) {
            ccSeOn3D(0xE0, pos);
        }

        if (anm->frameNow < 44) {
            break;
        }
        if (anm->frameNow == 45) {
            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            scFadeDef->EntryFlash(15, 0x80E0FFFF);
        }

        else if (anm->frameNow == 59) {
            ccBossSkillDamage(this, pos, 13);
        }

        if (checkCameraShakeRange(pos)) {
            v[0] = 15.0f;
            v[1] = 15.0f;
            v[2] = 15.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }

        aws = anmw->AnimateForward();
        anmw->SetMatrix_PosRotZYX(pos, dirc);
        DrawParts(anmw, 0);
        PcKeepThinkParts(anmw, 0);
        if (anmStatus && aws) {
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss04::OnThinkDrain()
{
    cheatHP = 0;

    ChangePatternTbl(boss04EpitaphActTbl, 2);

    ChangeAction(12, 3, 4);
    moveSpd = 0.0f;
}

// Camera 1500 units from p along d
inline void PredictionCamPos(float* cp, float* p, float d)
{
    float op[4];
    float mat[4][4];
    float tp[4];

    ZERO_VECTOR(op);
    op[0] = 1500.0f;
    op[2] = 50.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, d);
    sceVu0ApplyMatrix(op, mat, op);
    ccTransPosW2P(tp, p);
    sceVu0AddVector(cp, tp, op);
    ccTransPosP2W(cp, cp);
}

void ccBoss04::OnThinkPrediction()
{
    int cnt;
    cnt = actCount++;

    switch (actProccess) {
    case 0:
        if (cnt == 0) {
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            int skillId;
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                break;
            }
            CalcTargetInfo();

            LockPlayer(0);

            HideCommandTarget(this);

            sceVu0CopyVector(vp, pos);
            vp[2] = 300.0f;
            PredictionCamPos(cp, pos, targetDirc);
            changeCamera(3);
            cameraSetPos(cp, camID);
            cameraSetView(vp, camID);
            if (!PC_BossFollows(this)) // (the server's: PC_Boss04Hint)
            m_predId = ccSys->count % 4;
            switch (m_predId) {
            case 0:
                skillId = 0x40;
                break;
            case 1:
                skillId = 0x41;
                break;
            case 2:
                skillId = 0x43;
                break;
            case 3:
                skillId = 0x42;
                break;
            }
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(skillId);
            }
        }
        else if (cnt >= 45) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 30000);

            actCount = 0;
            actProccess++;
        }

        break;
    case 1:

        if (cnt >= 15) {
            ccEvVoiceStop();
            actProccess++;
        }

        break;
    case 2:

        m_predTxt.Set(m_predId);

        actProccess++;

        break;
    case 3: {
        int anmEnd;

        anmEnd = m_predTxt.Draw();

        if (anmEnd) {
            ccChar* ch = SelectTarget(0, 999999.0f);
            if (ccCheckTarget(ch) && !ch->condition.dead) {
                sceVu0FVECTOR vp;
                sceVu0FVECTOR d;
                sceVu0FVECTOR offset;
                targetChar = ch;
                CalcTargetInfo();

                sceVu0CopyVector(vp, ch->pos);
                ZERO_VECTOR(d);
                ZERO_VECTOR(offset);
                d[2] = targetDirc;
                offset[0] = 1500.0f;
                offset[2] = 100.0f;
                vp[2] += 200.0f;
                OnMagicCamera(vp, d, offset, 3);
            }

            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 4:

        if (cnt == 0) {
            ccChar* ch;

            int idTbl[4] = { 0xAB, 0xAA, 0xAD, 0xA9 };
            int i;
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    if (!PC_BossFollows(this)) // (the server's spells come as kBossSkill)
                    ccItemSkillCompel(this, ch, idTbl[m_predId], 0);
                }
            }
        }
        else if (cnt == 60) {
            actCount = 0;
            actProccess++;
        }

        break;
    case 5:

        EndStageEffect(m_stageEffId, 0x64000000, 15);
        actProccess++;
        actCount = 0;
        break;
    case 6:

        if (actCount++ == 15) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            UnlockPlayer();

            ShowCommandTarget(this);

            changeCamera(2);

            OffMagicCamera(0);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss04::OnThinkDrainAtk()
{
    int pn;
    int cnt;
    cnt = actCount++;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);
        HideCommandTarget(this);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(-1);
        }

        actProccess++;
        actCount = 0;
        break;
    case 1:
        if (cnt == 45) {
            pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            ccMenu->RequestStreamMenu(68, 1 << pn);
            actProccess++;
        }
        break;
    case 2:

        if (ccMenu->CheckMenuType() == -1) {
            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            UnlockPlayer();
            ShowCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeNextPattern();
        }
        break;
    }
}

inline void ccBoss04::CalcAroundPos(float* cp, float* center, float dirc, float x, float z)
{
    sceVu0FVECTOR op;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tp;

    ZERO_VECTOR(op);
    op[0] = x;
    op[2] = z;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, dirc);
    sceVu0ApplyMatrix(op, mat, op);
    ccTransPosW2P(tp, center);
    sceVu0AddVector(cp, tp, op);
    ccTransPosP2W(cp, cp);
}

void ccBoss04::OnThinkExecPrediction()
{
    int count;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR cp;
    int cnt;
    int bEnd;
    int skillId = 0;
    count = actCount++;
    float t;

    switch (actProccess) {
    case 0:
        if (count == 0) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                break;
            }
            CalcTargetInfo();

            HideCommandTarget(this);
            LockPlayer(1);
            switch (m_predId) {
            case 0:
                skillId = 0xE;
                break;
            case 1:
                skillId = 0xF;
                break;
            case 2:
                skillId = 0x11;
                break;
            case 3:
                skillId = 0x10;
                break;
            }
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(skillId);
            }

            sceVu0CopyVector(vp, pos);
            vp[2] += 300.0f;
            t = centerDirc;
            CalcAroundPos(cp, pos, t, 1800.0f, 50.0f);
            if (m_predId != 3) {
                changeCamera(3);
                cameraSetPos(cp, camID);
                cameraSetView(vp, camID);
            }
            else {
                bossCam->SetMode(5, 0.0f, 0, 0);
                bossCam->SetFreeCamPosView(cp, vp);
            }
            dirc[2] = centerDirc;
        }
        else if (count == 30) {
            anm->SetAnm(ccsc, "ANM_ex41act1", 0);

            actSubCount = 0;
            actCount = 0;
            actProccess++;
        }
        break;
    case 1:

        if (anmStatus) {
            sceVu0FVECTOR vp2;
            sceVu0FVECTOR cp2;

            dirc[2] = targetDirc;
            actProccess++;
            if (getenv("IMOQ_LOG_BOSS")) {
                ps2_log("[boss] %p prediction %d", (void*)this, m_predId); // (gap 6: step 2's length is the kind's)
            }

            if (m_predId != 1) {
                ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
                m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 0x7FFF);
            }

            actSubProccess = 0;
            actSubCount = 0;

            m_predInfo.Init();
            m_predInfo.transparency = 1.0f;

            sceVu0CopyVector(vp2, targetChar->pos);
            vp2[2] += 200.0f;
            t = targetDirc;
            CalcAroundPos(cp2, targetPos, t, 2000.0f, 50.0f);
            if (m_predId != 3) {
                changeCamera(3);
                cameraSetPos(cp2, camID);
                cameraSetView(vp2, camID);
            }
            else {
                bossCam->SetMode(5, 0.0f, 0, 0);
                bossCam->SetFreeCamPosView(cp2, vp2);
            }
        }
        else {
            cnt = actSubCount++;

            switch (cnt) {
            case 0:
                ccSeOn(0xE9);
                break;
            case 45:
                ccSeOn(0xC4);
                break;
            case 70:
                ccSeOnNote(0xC4, 0x41);
                break;
            }
        }
        break;
    case 2:

        bEnd = 0;

        switch (m_predId) {
        case 0:
            bEnd = OnMeteoSworm();
            break;
        case 1:

            bEnd = OnIceBreak();
            break;
        case 2:

            bEnd = OnThunderStorm();
            break;
        case 3:

            bEnd = OnGroundQuake();
            break;
        }

        if (bEnd) {
            actProccess++;
            if (m_predId != 1 && m_stageEffId >= 0) {
                EndStageEffect(m_stageEffId, 0x64000000, 15);
            }
            m_stageEffId = -1;
        }

        break;
    case 3:

        t = m_predInfo.transparency;
        t += 0.06666667f;
        if (t >= 1.0f) {
            t = 1.0f;
            if (m_predId != 3) {
                changeCamera(2);
            }
            else {
                bossCam->SetMode(6, 0.0f, 0, 0);
            }

            if (m_predId != 1) {
                ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            }
            UnlockPlayer();
            ShowCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeNextPattern();
        }
        setTransparency = transparency = t;
        m_predInfo.transparency = t;
        break;
    }
}

void ccBoss04::PcCutAction(int)
{
    if ((actNum != 3 && actNum != 5) || (!actProccess && !actCount)) {
        return;
    }
    bool dark = false; // the stage's layer switched and its light changed
    if (actNum == 3) {
        dark = actProccess >= 1;
    }
    else if (actProccess == 2) {
        const bool ice = m_predId == 1;
        dark = !ice || (actSubProccess >= 1 && actSubProccess <= 3);
        if (ice && actSubProccess == 4) {
            delete m_br;
            delete m_predInfo.revLayer;
            m_br = 0;
            m_predInfo.revLayer = 0;
        }
        OnDraw();
    }
    else if (actProccess == 3) {
        dark = m_predId != 1;
    }
    if (dark) {
        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        if (m_stageEffId >= 0) {
            EndStageEffect(m_stageEffId, 0x64000000, 15);
        }
    }
    m_stageEffId = -1;
    setTransparency = transparency = m_predInfo.transparency = 1.0f;
    OffMagicCamera(actNum == 5 && m_predId == 3);
    ShowCommandTarget(this);
    if (_g_bossEffManager) {
        _g_bossEffManager->OffCinemaMode();
    }
}

int ccBoss04::OnMeteoSworm()
{
    int effId;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;

    if (actSubProccess) {
        cameraSetView(m_predInfo.camView, 3);
    }
    switch (actSubProccess) {
    case 0:
        if (actSubCount++ == 0) {
            effId = ccBossEffMagicSquareCreate(pos, 2);

            OffDraw();
        }

        if (actSubCount >= 30) {
            CalcEffectCameraPos(targetPos, -1000.0f, sp);

            sceVu0CopyVector(ep, targetPos);
            sp[2] = 3000.0f;

            OnMagicCamera((ccChar*)0);

            cameraGetPos(cp, camID);
            cp[2] += 100.0f;
            cameraGetView(vp, camID);
            vp[2] += 200.0f;
            cameraSetPos(cp, camID);
            cameraSetView(vp, camID);

            effId = ccBossEffMeteoSwormCreate(sp, ep, 50, 500.0f, 50.0f, &m_predInfo.camView);
            m_effMagic = ccGetBossEffAdrs(effId);
            actSubProccess++;
        }
        break;

    case 1:
        if (!m_effMagic->m_bEnabled) {
            ccBossSkillDamage(this, pos, 14);

            OffMagicCamera(0);
            OnDraw();

            return 1;
        }
        break;
    }

    return 0;
}

int ccBoss04::OnIceBreak()
{
    switch (actSubProccess) {
    case 0:

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar)) {
                ChangeNextPattern();
                return 1;
            }
            CalcTargetInfo();
        }

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 0x7FFF);

        ccBossEffMagicSquareCreate(pos, 0);

        ccSeOn3D(0xE1, pos);

        actSubProccess++;

        break;
    case 1:

        if (actSubCount++ == 30) {
            sceVu0FVECTOR d;
            sceVu0FVECTOR tpos;
            float v;
            float genR;
            float outR;
            int num;
            int life;
            int id;
            int i;
            ccChar* ch;
            sceVu0CopyVector(tpos, targetPos);
            tpos[2] = 1000.0f;
            ZERO_VECTOR(d);
            d[0] = 1.5707964f;
            d[3] = 1.0f;
            v = 10.0f;
            genR = 200.0f;
            outR = 200.0f;
            num = 8;
            life = 100;

            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    sceVu0CopyVector(tpos, ch->pos);
                    tpos[2] = 1000.0f;
                    id = ccBossEffForceGeneratorCreate(tpos, d, v, genR, outR, num, life, 8);
                    m_effMagic = ccGetBossEffAdrs(id);

                    ccSeOn3D(0xE2, pos);
                }
            }

            actSubProccess++;
        }

        break;
    case 2:

        if (actSubCount++ == 130) {
            ccSeOn3D(0xE3, pos);
        }

        if (!m_effMagic->m_bEnabled) {
            sceVu0FVECTOR tdirc;
            sceVu0FVECTOR param;
            sceVu0FVECTOR tpos;
            int id;

            sceVu0CopyVector(tpos, targetPos);
            ZERO_VECTOR(tdirc);
            tdirc[2] = targetDirc;

            param[0] = 0.0f;
            param[1] = 0.33333334f;
            param[2] = 10.0f;

            id = ccBossEffAutoSamonRingCreate(tpos, tdirc, param, 35);
            m_effMagic = ccGetBossEffAdrs(id);

            actSubCount = 0;
            actSubProccess++;
        }

        break;
    case 3:

        if (!m_effMagic->m_bEnabled) {
            int id;
            ccChar* ch;
            int allDead;
            int i;
            allDead = 1;

            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch)) {
                    sceVu0FVECTOR tpos;
                    sceVu0CopyVector(tpos, ch->pos);
                    id = ccBossEffIceBreakCreate(tpos, 2.0f);

                    m_effMagic = ccGetBossEffAdrs(id);

                    allDead = 0;
                }
            }

            if (allDead) {
                id = ccBossEffIceBreakCreate(targetPos, 2.0f);

                m_effMagic = ccGetBossEffAdrs(id);
            }

            ccLayer* revLayer = new ccLayer(1, sysLayer.view);
            revLayer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
            m_predInfo.revLayer = revLayer;

            m_br = new ccBufferReverce;

            OffDraw();

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            EndStageEffect(m_stageEffId, 0x64000000, 15);

            ccSeOn(0xE4);

            actSubProccess++;
        }

        break;
    case 4:

        actSubCount++;

        if (!m_effMagic->m_bEnabled) {
            OnDraw();

            ShowCommandTarget(this);
            UnlockPlayer();

            m_effMagic = 0;

            ccBossSkillDamage(this, targetPos, 2);

            delete m_br;
            delete m_predInfo.revLayer;

            ccSeOn3DNote(0x42, targetPos, 0x34);
            ccSeOn3D(0x41, targetPos);
            ccSeOn3D(0x38, targetPos);

            return 1;
        }
        else {
            ccLayer::active = m_predInfo.revLayer;
            m_br->MakePacket();
            PcMarkThinkDraw();
        }
        break;
    }

    return 0;
}

int ccBoss04::OnThunderStorm()
{
    int id;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0CopyVector(tpos, targetPos);
    sceVu0FVECTOR offset;
    switch (actSubProccess) {
    case 0:
        if (actSubCount++ == 0) {
            ccBossEffMagicSquareCreate(pos, 1);
        }
        else if (actSubCount == 30) {
            tpos[2] = 1000.0f;
            id = ccBossEffThunderStormCreate(targetPos, 200.0f, 16);

            m_effMagic = ccGetBossEffAdrs(id);
            actSubProccess++;
            actSubCount = 0;

            OffDraw();

            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            sceVu0CopyVector(vp, targetPos);
            sceVu0CopyVector(d, dirc);
            ZERO_VECTOR(offset);
            offset[0] = 1500.0f;
            offset[2] = 100.0f;
            vp[2] += 200.0f;
        }

        break;

    case 1:
        if (!m_effMagic->m_bEnabled) {
            ccBossSkillDamage(this, pos, 17);

            OnDraw();

            OffMagicCamera(0);

            return 1;
        }
        break;
    }

    return 0;
}

int ccBoss04::OnGroundQuake()
{
    int id;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR v;
    sceVu0CopyVector(tpos, targetPos);

    switch (actSubProccess) {
    case 0:

        id = ccBossEffRockTowerCreate(tpos, 128);
        m_effMagic = ccGetBossEffAdrs(id);

        OffDraw();

        sceVu0CopyVector(vp, targetPos);
        ZERO_VECTOR(d);
        d[2] = targetDirc;
        ZERO_VECTOR(offset);
        offset[0] = 1000.0f;
        offset[2] = 100.0f;

        vp[2] += 200.0f; // Overwritten by the next line
        vp[2] = 0.0f;
        CalcAroundPos(cp, targetPos, centerDirc, 1000.0f, 500.0f);
        bossCam->SetFreeCamPosView(cp, vp);

        actSubProccess++;
        actSubCount = 0;

        break;
    case 1:

        ZERO_VECTOR(v);
        v[0] = v[1] = 35.0f;
        bossCam->QuakeCam(v);

        if (!m_effMagic->m_bEnabled) {
            OnDraw();

            ccBossSkillDamage(this, pos, 16);

            return 1;
        }
        break;
    }

    return 0;
}

void ccBoss04::OnMagicCamera(ccChar* tp)
{
    sceVu0FVECTOR cpos;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR vp;

    if (!tp) {
        tp = targetChar;
    }

    changeCamera(3);

    if (tp == targetChar || !ccCheckTarget(tp)) {
        sceVu0CopyVector(tpos, targetPos);
    }
    else {
        sceVu0CopyVector(tpos, tp->pos);
    }

    sceVu0CopyVector(vp, tpos);
    vp[2] += 200.0f;
    CalcEffectCameraPos(tpos, 1500.0f, cpos);
    cameraSetPos(cpos, 3);
    cameraSetView(vp, 3);

    m_predInfo.Init();
    sceVu0CopyVector(m_predInfo.camPos, cpos);
    sceVu0CopyVector(m_predInfo.camView, tpos);
}

void ccBoss04::OnMagicCamera(float* vp, float* d, float* offset, short cameraID)
{
    sceVu0FMATRIX mat;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR op;
    sceVu0FVECTOR vpP;
    sceVu0FVECTOR cpP;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixX(mat, mat, d[0]);
    sceVu0RotMatrixY(mat, mat, d[1]);
    sceVu0RotMatrixZ(mat, mat, d[2]);
    sceVu0ApplyMatrix(op, mat, offset);

    ccTransPosW2P(vpP, vp);
    sceVu0AddVector(cpP, op, vpP);
    ccTransPosP2W(cp, cpP);

    if (cameraID == 2) {
        if (bossCam) {
            bossCam->SetMode(5, 0.0f, 0, 0);
            bossCam->SetFreeCamPosView(cp, vp);
            cameraSetPos(cp, 3);
        }
    }
    else {
        changeCamera(cameraID);
        cameraSetPos(cp, cameraID);
        cameraSetView(vp, cameraID);
    }
}

void ccBoss04::OffMagicCamera(int resetMode)
{
    if (resetMode) {
        if (bossCam) {
            bossCam->SetMode(6, 0.0f, 0, 0);
        }
    }
    else {
        changeCamera(2);
    }
}

void ccBoss04::OnThinkBackDash()
{
    if (actCount++ == 0) {
        HideCommandTarget(this);
        SpdUp(150.0f, 150.0f);

        if (!IsValidArea(posP)) {
            sceVu0FVECTOR cr;
            cameraGetRot(cr, camID);
            moveDirc = 3.1415927f + cr[2];
            if (moveDirc < -3.1415927f) {
                moveDirc += 6.2831855f;
            }
            else if (moveDirc > 3.1415927f) {
                moveDirc -= 6.2831855f;
            }
        }
    }
    else {
        if (!IsValidArea(posP)) {
            moveDirc = centerDirc;
        }

        if (actCount % 10 == 0) {
            sceVu0FVECTOR cr;
            sceVu0FVECTOR v;

            cameraGetRot(cr, camID);

            if (actProccess) {
                moveDirc = 1.0471976f + cr[2];
            }
            else {
                moveDirc = cr[2] - 1.0471976f;
            }
            actProccess ^= 1;

            if (moveDirc < -3.1415927f) {
                moveDirc += 6.2831855f;
            }
            else if (moveDirc > 3.1415927f) {
                moveDirc -= 6.2831855f;
            }

            ClearVector(v);
            v[0] = 3.0f * cosf(moveDirc);
            v[1] = 3.0f * sinf(moveDirc);
            effSmoke(pos, v, 8.0f, 60, 0x72, 0x200, 0x20);
        }

        if (actCount > 30) {
            ShowCommandTarget(this);
            moveSpd = 0.0f;
            ClearVector(moveVector);

            ChangeNextPattern();
        }
    }
}

void ccBoss04::OnThinkJump()
{
}

void ccBoss04::OnThinkWander()
{
    ChangeNextPattern();
}

void ccBoss04::OnThinkChase()
{
    int cnt;

    switch (actProccess) {
    case 0:
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ChangeNextPattern();
                return;
            }
        }
        CalcTargetInfo();

        HideCommandTarget(this);

        ccSeOnNote(0x39, 0x37);

        moveDirc = targetDirc;
        moveSpd = 100.0f;

        actProccess++;

        break;

    case 1:
        cnt = actCount++;

        if (targetDist < 200.0f || cnt > 150) {
            ShowCommandTarget(this);
            ChangeNextPattern();
            return;
        }

        if (!IsValidArea(posP)) {
            ShowCommandTarget(this);
            ExecPattern(6, 500, 0, 0);
            return;
        }

        if ((cnt & 3) == 0) {
            EntryAfterImage(&m_eai);
            if (cnt == 0) {
                ccSeOn(0xE5);
            }
        }
        break;
    }

    dirc[2] = moveDirc;
}

void ccBoss04::OnThinkEscape()
{
    float d;
    switch (actProccess) {
    case 0:

        d = sPi + targetDirc;

        if (d > sPi) {
            d -= 2.0f * sPi;
        }
        else if (d < -sPi) {
            d += 2.0f * sPi;
        }

        if (IsValidArea(posP) && centerDist < 1500.0f) {
            d = centerDirc;
        }

        moveSpd = 100.0f;

        actProccess++;

        break;
    case 1:

        if (actCount++ >= 150 || targetDist > 1500.0f) {
            ChangeNextPattern();
            return;
        }

        if (actCount > 60) {
            moveSpd = 50.0f;
        }

        if (actCount >= 30) {
            if (!IsValidArea(posP)) {
                ExecPattern(6, 1500, 0, 0);
                return;
            }
        }

        if (stop || condition.hold) {
            moveSpd = 0.0f;
        }
        break;
    }

    ccSetDirc(&dirc[2], moveDirc, 0x100);
}

void ccBoss04::OnThinkTransfer()
{
    float t;

    switch (actProccess) {
    case 0:
        LockPlayer(0);
        HideCommandTarget(this);
        m_transparency = 1.0f;
        m_rotZ = 0.0f;
        actProccess++;
        break;
    case 1: {
        float rotZ;

        t = m_transparency - 0.016666668f;
        if (t < 0.0f) {
            t = 0.0f;
            actProccess++;
        }

        m_transparency = t;
        rotZ = m_rotZ;
        rotZ += 0.62831855f;
        if (rotZ < -3.1415927f) {
            rotZ += 6.2831855f;
        }

        if (rotZ > 3.1415927f) {
            rotZ -= 6.2831855f;
        }

        m_rotZ = rotZ;
        moveVector[1] = 16.666666f;
        if (actCount++ == 10) {
            ENTRYAFTERIMAGE_T t;

            t.color = -1;
            t.transSpd = (m_transparency - 1.0f) / 15.0f;
            t.colorAlpha = 0.0f;
            t.colorSpd = 0.0f;
            t.transparency = m_transparency;
            actCount = 0;
        }
        break;
    }
    case 2: {
        sceVu0FVECTOR offset;
        sceVu0FMATRIX mat;

        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        sceVu0AddVector(posP, centerPosP, offset);
        posP[2] = 1000.0f;
        ccTransPosP2W(pos, posP);
        actProccess++;
        break;
    }
    case 3: {
        float v;
        float genR;
        float outR;
        int num;
        int life;
        int type;
        sceVu0FVECTOR d;

        ZERO_VECTOR(d);
        d[0] = 1.5707964f;
        d[3] = -1.0f;
        v = 16.666666f;
        genR = outR = 1000.0f;
        num = 16;
        life = 120;
        type = 5;
        ccBossEffForceGeneratorCreate(pos, d, v, genR, outR, num, life, type);
        actCount = 0;
        actProccess++;
        break;
    }
    case 4: {
        float rot;
        sceVu0FVECTOR p;

        t = m_transparency;
        t += 0.016666668f;
        if (t > 1.0f) {
            t = 1.0f;
        }

        m_transparency = t;
        rot = m_rotZ;
        rot += 0.62831855f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }

        if (rot < 3.1415927f) {
            rot += 6.2831855f;
        }

        m_rotZ = rot;
        moveVector[2] = -16.666666f;
        sceVu0CopyVector(p, posP);
        sceVu0AddVector(p, p, moveVector);
        if (p[2] < 0.0f) {
            ClearVector(moveVector);
            posP[2] = 0.0f;
            actProccess++;
        }

        if (actCount++ == 10) {
            ENTRYAFTERIMAGE_T t;

            t.color = -1;
            t.transSpd = (m_transparency - 1.0f) / 15.0f;
            t.colorAlpha = 0.0f;
            t.colorSpd = 0.0f;
            t.transparency = m_transparency;
            actCount = 0;
        }
        break;
    }
    case 5:
        ccTransPosP2W(pos, posP);
        m_transparency = 1.0f;
        UnlockPlayer();
        ShowCommandTarget(this);
        ChangeAction(0, 3, 4);
        break;
    }

    setTransparency = transparency = m_transparency;
    dirc[2] = m_rotZ;
}

void ccBoss04::OnThinkEpitaph()
{
    actCount++;

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    ccSetDirc(&dirc[2], targetDirc, 0x100);

    if (m_stopTime > 0) {
        if (m_stopCounter++ <= m_stopTime) {
            return;
        }
        m_stopTime = 0;
    }
    else if (m_stopTime == -1) {
        return;
    }
    else if (m_stopTime == -2) {
        if (skillID) {
            return;
        }
        m_stopTime = 0;
    }

    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {
        CalcTargetInfo();

        ChangeNextPattern();
    }
}

void ccBoss04::OnThinkEpitaphWave()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:

        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
        anmw->frameSpd = 0x200;
        actProccess++;

        break;
    case 1:

        if (anm->frameNow == 25) {
            ccSeOn3D(0xDF, pos);
        }
        else if (anm->frameNow == 35) {
            ccSeOn3D(0xE0, pos);
        }

        if (anm->frameNow < 40) {
            break;
        }
        if (anm->frameNow == 40) {
            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            scFadeDef->EntryFlash(15, 0x80E0FFFF);
        }

        else if (anm->frameNow == 55) {
            ccBossSkillDamage(this, pos, 13);
        }

        if (checkCameraShakeRange(pos)) {
            v[0] = 15.0f;
            v[1] = 15.0f;
            v[2] = 15.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }

        aws = anmw->AnimateForward();
        anmw->SetMatrix_PosRotZYX(pos, dirc);
        DrawParts(anmw, 0);
        PcKeepThinkParts(anmw, 0);
        if (anmStatus && aws) {
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss04::OnThinkDashCenter()
{
    sceVu0FVECTOR tpP;
    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:
        HideCommandTarget(this);

        actProccess++;

        ccSeOn3D(0xE5, pos);

        break;
    case 1:

        if ((actCount & 3) == 3) {
            EntryAfterImage(&m_eai);
            if (actCount == 3) {
                ccSeOn3DNote(0x39, pos, 0x37);
                ccSeOn3D(0xE5, pos);
            }
        }

        if (actCount > 120) {
            actProccess++;
            break;
        }

        sceVu0CopyVector(tpP, dashPos);
        ccTransPosW2P(tpP, tpP);
        moveDirc = ccGetDirc(posP, tpP);

        if (ccGetDist(posP, tpP) < 200.0f) {
            actProccess++;
        }
        dirc[2] = moveDirc;

        actCount++;

        break;
    case 2:

        ShowCommandTarget(this);
        ChangeNextPattern();
        break;
    }
}

void ccBoss04::OnThinkDead()
{
    switch (actProccess) {
    case 0:

        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);

        ccDeleteCmnd(this);
        m_effDead = BeginDeadEffect(2000.0f, 2000.0f);

        actProccess++;

        break;
    case 1:

        if (m_effDead && !m_effDead->m_bEnabled) {
            m_effDead = 0;
        }
        if (anmStatus && !m_effDead) {
            OnExit();
        }
        break;
    }
}

void ccBoss04::OnThinkSkill()
{
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    float height;
    ccSetDirc(&dirc[2], targetDirc, 0x100);

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar)) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        height = 200.0f;

        sceVu0CopyVector(vp, targetPos);
        vp[2] = height;
        ClearVector(d);
        d[2] = targetDirc;

        ClearVector(offset);
        offset[0] = 1000.0f;

        OnMagicCamera(vp, d, offset, 3);
        {
            int s[3] = { 0x9D, 0x9E, 0xA0 };

            if (!PC_BossFollows(this)) // (the server's: PC_Boss04Hint)
            m_skillID = s[abs(ccRand() % 3)];
        }
        m_effStart = effSkillStart(this, m_skillID, 0, 0);

        HideCommandTarget(this);
        LockPlayer(1);
        ccBossCinemaSkill(m_skillID);

        actProccess++;

        break;
    case 1:

        if (m_effStart && m_effStart->endFlag) {
            m_effStart = 0;
        }
        if (actCount++ >= 30 && !m_effStart) {
            ShowCommandTarget(this);

            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillCompel(this, targetChar, m_skillID, 0);
            HideCommandTarget(this);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2:

        if (actCount++ == 50) {
            actCount = 0;
            actProccess++;
        }

        break;
    case 3:

        if (actCount++ == 15) {
            UnlockPlayer();
            ShowCommandTarget(this);

            changeCamera(2);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss04::OnThinkMagic()
{
    int cnt;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    float height;
    cnt = actCount++;

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 3000);

        LockPlayer(1);
        HideCommandTarget(this);

        height = 200.0f;

        sceVu0CopyVector(vp, targetPos);
        vp[2] = height;
        ClearVector(d);
        d[2] = targetDirc;

        ClearVector(offset);
        offset[0] = 1000.0f;

        OnMagicCamera(vp, d, offset, 3);
        {
            int tbl[4] = { 0xE3, 0xDB, 0xCB, 0x103 };
            if (!PC_BossFollows(this)) // (the server's: PC_Boss04Hint)
            m_skillID = tbl[ccSys->count % 4];
        }
        ccBossCinemaSkill(m_skillID);

        actProccess++;

        break;
    case 1:

        if (cnt == 60) {
            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillRequest(this, targetChar, m_skillID, 1);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2: {
        int wt = 0;

        switch (m_skillID) {
        case 0xE3:
            wt = 60;
            break;
        case 0xDB:
        case 0xCB:
            wt = 150;
            break;
        case 0x103:
            wt = 90;
            break;
        }
        if (cnt == wt) {
            EndStageEffect(m_stageEffId, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }
        break;
    }
    case 3:
        if (cnt == 15) {
            ShowCommandTarget(this);
            UnlockPlayer();
            changeCamera(2);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            ChangeNextPattern();
        }
        break;
    }
}

#include <string.h>
// What the server's Fidchell chose (boss.rs `hint`): 4 its skill attack's or magic's spell,
// 6 whether it is a target, 7 its prediction. Told before the action that shows it.
void PC_Boss04Hint(ccTscb* t, int kind, int a)
{
    if (!t || !t->name || strcmp(t->name, "BOSS04") != 0 || t->param[0] || !t->param[1]) {
        return;
    }
    ccBoss04* bs = t->GetPointer<ccBoss04>(1);
    switch (kind) {
    case 4:
        bs->m_skillID = a;
        break;
    case 6:
        if (a) {
            ShowCommandTarget(bs);
        }
        else {
            HideCommandTarget(bs);
        }
        break;
    case 7:
        bs->m_predId = a & 3;
        break;
    }
}

#include "pc_text.h"
#include "source/boss04_registry.inc"
