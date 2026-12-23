#include "source/boss.h"

#include "libvu0.h"
#include "math.h"
#include "string.h"
#include <iterator>
#include <cstdlib>
extern "C" void ps2_log(const char* fmt, ...); // (IMOQ_LOG_BOSS)
// The server chooses actions for remote bosses.
bool PC_BossFollows(ccBoss* b);
bool PC_BossNetChange();
void PC_BossOwnChange(int on); // net_enemies.cpp: a copy's own change of action goes through
bool PC_KyviaPartBlocks(ccBoss* b, short n); // kyviaCore.cpp (Kyvia's core and minions)
#include "source/eventarea.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "pc_hud.h"
#include "source/event.h"
#include "source/filelib.h"
#include "source/gamectrl.h"
#include "source/lattice.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "source/spcchar.h"
#include "source/ccSaveData.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/BossSkilltbl.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "source/boss02.h"
#include "source/bosseff.h"

#include "source/skillparam.h"

namespace {

struct BossSkillDamageScratch {
    float dist;
    sceVu0FVECTOR pos0;
    sceVu0FVECTOR pos1;
};

} // namespace

static void bossAffectFunc(ccChar* ch);

static const float sAreaSize = 3000.0f;

// Bosses by ID: archive and battle thread. IDs 8-11 are unused.
struct BossDef {
    ccFileList file;
    void (*thread)(ccTscb*);
};

static BossDef bossDefs[] = {
    { { 14, "X11.CCS" }, ccThBoss01 },
    { { 14, "X21.CCS" }, ccThBoss02 },
    { { 14, "X31.CCS" }, ccThBoss03 },
    { { 14, "X41.CCS" }, ccThBoss04 },
    { { 14, "X51.CCS" }, ccThBoss05 },
    { { 14, "X61.CCS" }, ccThBoss06 },
    { { 14, "X71.CCS" }, ccThBoss07 },
    { { 14, "X81.CCS" }, ccThBoss08 },
    { { 0, "NULL" }, 0 },
    { { 0, "NULL" }, 0 },
    { { 0, "NULL" }, 0 },
    { { 0, "NULL" }, 0 },
    { { 14, "X01.CCS" }, ccThKyvia01 },
    { { 14, "X02.CCS" }, ccThKyvia02 },
    { { 14, "X03.CCS" }, ccThKyvia03 },
    { { 14, "X04.CCS" }, ccThKyvia04 },
};
static ccFileList bossEffect = { 14, "XEFFECT.CCS" };

static BossDef* FindBoss(int bn)
{
    return bn >= 0 && bn < std::ssize(bossDefs) && bossDefs[bn].thread ? &bossDefs[bn] : 0;
}

void ccSetFileListBoss(int bn)
{
    if (BossDef* def = FindBoss(bn)) {
        ccAddFileListOne(&def->file);
    }
    ccAddFileListOne(&bossEffect);
}

ccTscb* ccBossEntryStart(int bn)
{
    BossDef* def = FindBoss(bn);
    if (!def) {
        return 0;
    }

    ccStartThread(ccThBossEffect, 0x42, 0x800);

    ccTscb* tscb = ccStartThread(def->thread, 0x42, 0x1000);
    tscb->param[0] = 0;
    return tscb;
}

ccBossAfterImageManager::ccBossAfterImageManager()
{
    int i;
    bInitialized = 0;
    blendType = 0;
    m_setPreDrawCB = 0;
    for (i = 0; i < std::ssize(afterImgs); i++) {
        afterImgs[i].SetManager(this);
    }
}

ccBossAfterImageManager::~ccBossAfterImageManager()
{
    Release();
}

ccBossAfterImageEx* ccBossAfterImageManager::EntryAfterImageAnm(ccAnm* a, ENTRYAFTERIMAGE_T* eai, float* p, float* d)
{
    int m;
    int newImage;
    ccBossAfterImageEx* img;
    int i;
    m = maxAfterImgs;
    newImage = -1;

    img = afterImgs;
    for (i = 0; i < m; i++) {
        if (!img->m_bDrawing) {
            newImage = i;
            break;
        }
        img++;
    }
    if (newImage == -1) {
        return 0;
    }

    if (eai) {
        img->Init(a, p, d, eai, 0);
    }
    else {
        ENTRYAFTERIMAGE_T t;
        t.maxFrame = 40.0f;
        t.color = 0x505000;
        t.colorAlpha = 100.0f;
        t.colorSpd = 0.0f;
        t.transparency = 1.0f;
        t.transSpd = -0.0125f;

        img->Init(a, p, d, &t, 0);
    }

    return img;
}

void ccBossAfterImageManager::Release()
{
    maxAfterImgs = 0;
    bInitialized = 0;
}

ccBossAfterImageEx::ccBossAfterImageEx()
{
    m_bDrawing = 0;
    m_mngr = 0;
    ClearVector(m_pos);
    ClearVector(m_dirc);
    memset(&m_eai, 0, sizeof(ENTRYAFTERIMAGE_T));
}

ccBossAfterImageEx::~ccBossAfterImageEx()
{
    Release();
}

void ccBossAfterImageEx::Init(ccAnm* l_anm, float* p, float* d, ENTRYAFTERIMAGE_T* eai, unsigned int sw)
{
    int anmEnd;
    ccAnm* anm;
    anm = &m_anm;

    Release();

    m_bDrawing = 1;

    anm->SetAnm(l_anm->anmChunk, 0);
    if (l_anm->frameNow == 0) {
        anm->AnimateForward();
    }
    else {
        anmEnd = anm->_AnimateFrame((l_anm->frameNow << 8) + l_anm->frameCnt);
        if (anmEnd) {
            anm->SetAnm(l_anm->anmChunk, 0);

            anm->_AnimateFrame((l_anm->anmChunk->frameMax - 1) << 8);
        }
    }

    if (m_mngr->blendType != -1) {
        anm->SetBlendType(m_mngr->blendType);
    }
    m_preDrawCB = m_mngr->m_setPreDrawCB;

    m_eai = *eai;
    sceVu0CopyVector(m_pos, p);
    sceVu0CopyVector(m_dirc, d);

    sceVu0CopyVector(m_scale, m_eai.ss);
    if (eai->scaleTime <= 0.0f) {
        m_scale[0] = m_scale[1] = m_scale[2] = 1.0f;
    }

    SetMatrix_PosRotZYXScale(p, d, m_scale);
}

void ccBossAfterImageEx::Release()
{
    m_bDrawing = 0;
    ClearVector(m_pos);
    ClearVector(m_dirc);
    memset(&m_eai, 0, sizeof(ENTRYAFTERIMAGE_T));
}

inline ccDrawEnv* EnvOf()
{
    return ccDrawEnv::active;
}

inline void SetShadowPacket(ccShadowPacket* p)
{
    EnvOf()->shadowPacket = p;
}

int ccBossAfterImageEx::Draw()
{
    ENTRYAFTERIMAGE_T* eai;
    unsigned int color;
    float maxFrame;
    float colorAlpha;
    float colorSpd;
    float transparency;
    float transSpd;
    float scaleTime;
    sceVu0FVECTOR ss;
    sceVu0FVECTOR es;
    sceVu0FVECTOR s;
    sceVu0FVECTOR sv;
    int i;
    ccBossAfterImageManager* mngr;
    ccAnm* anm;
    if (!m_bDrawing) {
        return 0;
    }
    eai = &m_eai;
    color = eai->color;
    maxFrame = eai->maxFrame;
    colorAlpha = eai->colorAlpha;
    colorSpd = eai->colorSpd;
    transparency = eai->transparency;
    transSpd = eai->transSpd;
    scaleTime = eai->scaleTime;

    sceVu0CopyVector(ss, eai->ss);
    sceVu0CopyVector(es, eai->es);
    float dt = PC_DtScale();
    maxFrame -= dt;
    if (maxFrame <= 0.0f) {
        maxFrame = 0.0f;
    }

    if (colorSpd != 0.0f) {
        colorAlpha += colorSpd * dt;
        if (colorAlpha < 0.0f) {
            colorAlpha = 0.0f;
        }
        if (colorAlpha > 100.0f) {
            colorAlpha = 100.0f;
        }
    }

    transparency += transSpd * dt;
    if (transparency <= 0.0f) {
        transparency = 0.0f;
        m_bDrawing = 0;
    }
    if (transparency >= 1.0f) {
        transparency = 1.0f;
        m_bDrawing = 0;
    }

    if (scaleTime > 0.0f) {
        sceVu0SubVector(sv, es, ss);
        sceVu0ScaleVector(sv, sv, dt / scaleTime);
        sceVu0CopyVector(s, m_scale);

        sceVu0AddVector(s, s, sv);

        for (i = 0; i < 3; i++) {
            if (fabs(s[i]) > fabs(es[i])) {
                s[i] = es[i];
            }
        }
        sceVu0CopyVector(m_scale, s);
    }

    if (color != 0xFFFFFFFFu) {
        ccDrawEnv::active->SetFogBlend(colorAlpha, color);
    }
    mngr = m_mngr;

    SetShadowPacket(worldman->shadow);
    ccDrawEnv::active->shadowLength = mngr->m_shadowLength;

    ccDrawEnv::active->shadowAlpha = 0;

    anm = &m_anm;

    anm->localtp = transparency;
    anm->SetMatrix_PosRotZYXScale(m_pos, m_dirc, m_scale);
    if (m_preDrawCB) {
        m_preDrawCB(anm);
    }
    anm->Draw();

    if (color != 0xFFFFFFFFu) {
        ccDrawEnv::active->ResetFogBlend();
    }
    eai->maxFrame = maxFrame;
    eai->colorAlpha = colorAlpha;
    eai->transparency = transparency;

    return 1;
}

ccBoss::ccBoss()
{
    ClearVector(targetPos);
    pcThinkParts = 0;
    pcThinkPartsCf = 0;
    pcThinkPartsTick = pcThinkDrawTick = 0xFFFFFFFFu;
    moveSpd = 0.0f;
    moveVector[0] = 0.0f;
    moveVector[1] = 0.0f;
    moveVector[2] = 0.0f;
    moveVector[3] = 0.0f;

    actNum = 0;
    actProccess = 0;
    actCount = 0;
    actForbid = 0;

    anmStatus = 0;

    stopCount = 0;
    stop = 0;

    lockPlayer = 0;

    OnExit();
    OffDraw();
    OffBodyHit();
    OffCheatHP();
    stageSW = 0;
    effSW = 0;
    bossCamSW = 0;

    master = 0;
    for (int i = 0; i < std::ssize(slaveNum); i++) {
        slaveNum[i] = 0;
        slaveCtrl[i] = 0;
    }

    affectFunc = bossAffectFunc;

    m_bUseAfterImage = 0;

    useBossEffect = 0;
    ccscEff = ccStream::GetCCSAdrs("xeffect");

    bossCam = 0;

    stageLayer = 0;
    scStageFade = 0;
    useStageEff = 0;
    bStageEffFlag = 0;

    bossBlur = &_g_bossEffManager->m_blur;

    SetStopTime(0);

    epitaph = 0;

    waitPatNum = -2;

    SetPatternTbl(0);
    patIndex = 0;
    patNum = 13;

    menuForbid = 0;

    sceVu0CopyVector(dashPos, pos);
    sceVu0CopyVector(dashPrevPos, pos);

    m_bEraseTarget = 0;
    m_bBodyHitOnErase = 0;

    ClearVector(actPos);
    ClearVector(actDirc);

    bReserveForbidMenu = 0;
    bReserveForbidChatExcept = 0;
}

ccBoss::~ccBoss()
{
    if (useStageEff) {
        delete stageLayer;
        delete scStageFade;
    }

    if (bossCam) {
        delete bossCam;
        bossCam = 0;
        ccIBossEff::cmn_bossCam = 0;
    }

    UnlockPlayer();

    ReleaseAfterImage();
}

// IMOQ_LOG_BOSS=1 (docs/mmo-server.md, 7f): each change of action or step, with the
// ticks since the fight began, for the server's port to keep to the game's timings.
void ccBoss::PcLogBoss()
{
    static int logBoss = -1;
    if (logBoss < 0) {
        const char* e = getenv("IMOQ_LOG_BOSS");
        logBoss = e && *e && *e != '0' ? 1 : 0;
    }
    if (logBoss) {
        // (per boss: a fight's parts and helpers run their own threads, in turn)
        struct Log {
            ccBoss* who;
            int tick, lastAct, lastProc, lastPat;
        };
        static Log logs[8];
        Log* l = 0;
        for (Log& x : logs) {
            if (x.who == this) {
                l = &x;
            }
        }
        if (!l) {
            static int next;
            l = &logs[next++ % 8];
            *l = { this, 0, -1, -1, -1 };
        }
        l->tick++;
        if (actNum != l->lastAct || actProccess != l->lastProc || patNum != l->lastPat) {
            ps2_log("[boss] %p tick %d act %d step %d pattern %d (index %d) hp %d/%d pp %d frame %d target %s lock %d at %.0f,%.0f, Kite at %.0f,%.0f", (void*)this, l->tick, actNum, actProccess, patNum,
                patIndex, HP, maxHP, GetPP(), anm ? (int)anm->frameNow : -1, targetChar && targetChar->base && targetChar->base->name ? targetChar->base->name : "-",
                lockPlayer, pos[0], pos[1], plw.pw ? plw.pw->pos[0] : 0.0f, plw.pw ? plw.pw->pos[1] : 0.0f);
            l->lastAct = actNum;
            l->lastProc = actProccess;
            l->lastPat = patNum;
        }
    }
}

void ccBoss::Main()
{
    ccChar* ch;
    int i;
    if (!exit) {
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            CalcReal(0);

            CalcTargetInfo();

            ccTransPosW2P(centerPosP, centerPos);
            centerDist = ccGetDist(posP, centerPosP);
            centerDirc = ccGetDirc(posP, centerPosP);

            if (stop) {
                stopCount++;
                if (stopCount > 60) {
                    stopCount = 0;
                    stop = 0;
                }
                moveSpd = 0.0f;
            }
            else {
                stopCount = 0;
            }

            Think();

            Action();
            PcLogBoss();

            if (lockPlayer) {
                for (i = 0; i < 3; i++) {
                    ch = ccPartyManager.GetMemberChar(i);
                    if (ccCheckTarget(ch)) {
                        ch->EntryAffect(this, 5, 0x7FFF, 0, 0);
                    }
                }

                if ((bReserveForbidMenu == 1 ? 1 : 0) && !ccMenu->forbid && ccMenu->CheckMenuType() == -1) {
                    ccMenu->SetMenuForbid(1);
                    if (bReserveForbidChatExcept) {
                        ccMenu->forbidChatExcept = 1;
                    }
                    bReserveForbidMenu = 0;
                    bReserveForbidChatExcept = 0;
                }
            }

            else if ((bReserveForbidMenu == -1 ? 1 : 0) && ccMenu->CheckMenuType() == -1) {
                ccMenu->forbid = 0;
                ccMenu->forbidChatExcept = 0;
                bReserveForbidMenu = 0;
                bReserveForbidChatExcept = 0;
            }
        }
        else {
            PcRedrawThink();
        }

        Move();

        if (bossCam && bossCamSW) {
            bossCam->CamMain();
        }

        if (stageSW) {
            DrawStageEffect();
        }
        if (drawSW) {
            PreDrawAnm();
            Draw();

            DrawAfterImages();
        }

        Slave();
        if (PC_IsFixedTick()) {
            condition.hold = 0;
        }
    }
}

void ccBoss::Move()
{
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;
    if (PC_BossFollows(this)) { // (where it is comes from the server: net_enemies.cpp follow_boss)
        moveSpd = 0.0f;
        ClearVector(moveVector);
    }

    ccTransPosW2P(posP, pos);

    if (moveSpd != 0.0f) {
        spd = moveSpd * dt;
        posP[0] += spd * sinf(moveDirc);
        posP[1] -= spd * cosf(moveDirc);
    }

    sceVu0ScaleVector(mv, moveVector, dt);
    sceVu0AddVector(posP, posP, mv);
    ccTransPosP2W(pos, posP);

    bodyHit.SetHitSW(bodyHitSW);
    if (bodyHitSW) {
        sceVu0CopyVector(bodyHit.pos, pos);
        if (bodyHit.CollisionDetection()) {
            bodyHit.offset[2] = 0.0f;
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
        }
    }
}

void ccBoss::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    if (affectType != 21) {
        if (actForbid == 2) {
            return;
        }
        if (lockPlayer) {
            return;
        }
    }
    hp = HP;
    mhp = GetMaxHP();
    p0 = GetAffectParam(0);

    switch (affectType) {
    case 1:
    case 3:

        if (!checkPartyAnnihilation() && !compulsionGameOver) {
            ccEntryFlyFontNew(2, p0, pos, this, 1.0f, 1.0f);

            if (p0 >= 0) {
                ccHitMarkDisp(this, GetAffectPerson());

                if (cheatHP) {
                    hp -= p0 / 10;
                    if (hp < mhp / 2) {
                        hp = mhp / 2;
                    }
                }
                else {
                    hp -= p0;
                }
                if (hp <= 0) {
                    hp = 0;

                    ccClearSpcCondition();

                    ClearCondition();

                    ChangeAction(14, 2, 4);
                }
                else if (affectType == 1) {
                    ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 4);
                }

                HP = hp;
            }
        }
        break;
    case 7:
    case 9:

        ccEntryFlyFontNew(20, p0, pos, this, 1.0f, 1.0f);

        hp += p0;
        if (hp > mhp) {
            hp = mhp;
        }

        HP = hp;
        break;
    case 13:

        ChangeAction(11, 2, 4);

        affectType = 0;

        break;
    case 21:

        HP = mhp / 10;
        maxHP = mhp / 10;
        ((ccBossParam*)personality)->SetPP(-1);
        ((ccBossParam*)personality)->PPcount = 0;

        break;
    case 5:

        stop = 1;
        break;
    case 6:

        stop = 0;
        break;
    case 2:
    case 4:
    case 8:
    case 10:
    case 20:
    case 0:
        break;
    }
}

int ccBoss::ExecPatternIndex(int* patTbl, int index)
{
    int _index;
    int pattern;
    _index = index;
    pattern = patTbl[index++];

    moveSpd = 0.0f;
    ClearVector(moveVector);

    if (pattern == -1) {
        pattern = patTbl[0];
        index = 1;
    }

    patNum = pattern;

    switch (pattern) {
    case 2: {
        int st;

        st = patTbl[index++];
        if (st == -1 && checkPartyAnnihilation() == 0) {
            st = 30;
        }

        SetStopTime(st);

        if (!CheckEpitaph()) {
            ChangeAction(0, 3, 4);
        }
        else {
            ChangeAction(12, 3, 4);
        }

        break;
    }
    case 4:

        ChangeAction(18, 3, 4);

        break;
    case 3:

        ChangeAction(16, 3, 4);
        break;
    case 7:

        ChangeAction(8, 3, 4);
        break;
    case 5:

        ChangeAction(17, 3, 4);
        break;
    case 6: {
        sceVu0FVECTOR tp;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR offset;

        ClearVector(offset);
        offset[0] = patTbl[index++];
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, centerDirc);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(tp, offset, posP);
        ccTransPosP2W(tp, tp);
        sceVu0CopyVector(dashPos, tp);
        sceVu0CopyVector(dashPrevPos, pos);
        ChangeAction(7, 3, 1);

        break;
    }
    case 8:

        if (!CheckEpitaph()) {
            ChangeAction(0, 3, 4);
        }
        else {
            ChangeAction(12, 3, 4);
        }

        break;
    case 9:
    case 11: {
        int ttype;
        int id;
        ccChar* target;
        ttype = patTbl[index++];
        id = patTbl[index++];

        if (pattern == 9) {
            targetChar = SelectTarget(ttype, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, 30, 0, 0);
                return _index;
            }
            CalcTargetInfo();
        }

        if (pattern == 9) {
            target = targetChar;
        }
        else {
            target = this;
        }

        ccItemSkillRequest(this, target, id, 0);

        ExecPattern(2, 30, 0, 0);

        break;
    }
    case 12: {
        int id;
        ccChar* ch;
        ccChar* lastChar;
        id = patTbl[index++];

        lastChar = 0;

        for (int i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ccCheckTarget(ch) && !ch->condition.dead) {
                lastChar = ch;
            }
        }

        for (int i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ch != lastChar && ccCheckTarget(ch) && !ch->condition.dead) {
                ccItemSkillRequest(this, ch, id, 0);
            }
        }

        if (ccCheckTarget(lastChar) && !lastChar->condition.dead) {
            ccItemSkillRequest(this, lastChar, id, 1);
        }

        ExecPattern(2, -2, 0, 0);

        break;
    }
    default:

        if (!CheckEpitaph()) {
            ChangeAction(0, 1, 4);
        }
        else {
            ChangeAction(12, 3, 4);
        }
        break;
    }

    return index;
}

void ccBoss::ExecPattern(int pat, int p0, int p1, int p2)
{
    if (PC_BossFollows(this)) {
        return;
    }
    int patTbl[5] = { pat, p0, p1, p2, -1 };

    ExecPatternIndex(patTbl, 0);
}

void ccBoss::ChangeNextPattern()
{
    if (PC_BossFollows(this)) {
        // The server chooses what comes next, but this action is over: to the neutral one, as below, until
        // its word comes. Left in its last step, an action ran that step again each frame (Skeith's ice
        // break read the effect it had just let go of: a crash; Fidchell's switched the stage's layer).
        moveSpd = 0.0f;
        ClearVector(moveVector);
        PC_BossOwnChange(1);
        ChangeAction(CheckEpitaph() ? 12 : 0, 3, 4);
        PC_BossOwnChange(0);
        return;
    }
    int* tbl = patTbl;

    int action = tbl[patIndex];
    if (action == -1) {
        patIndex = 0;
    }

    moveSpd = 0.0f;
    ClearVector(moveVector);

    if (!CheckEpitaph()) {
        ChangeAction(0, 1, 4);
    }
    else {
        ChangeAction(12, 3, 4);
    }

    patIndex = ExecPatternIndex(tbl, patIndex);
}

void ccBoss::ChangeAction(short n, short forbid, int af)
{
    int chg = 0;
    if (PC_BossFollows(this) && !PC_BossNetChange()) {
        return;
    }
    if (PC_KyviaPartBlocks(this, n)) {
        return;
    }

    switch (forbid) {
    case 0:
        if (!actForbid) {
            chg = 1;
        }
        break;
    case 1:
        actForbid = 0;
        chg = 1;
        break;
    case 2:
        actForbid = forbid;
        chg = 1;
        break;
    case 3:
        actForbid = forbid;
        chg = 1;
        break;
    }

    if (chg) {
        actNum = n;
        actProccess = 0;
        actCount = 0;
        if (af && actAnmTbl[actNum]) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[actNum], 0), 0);
            if (!epitaph && actNum == 12) {
                epitaph = 1;
            }
        }
    }
}

void ccBoss::PreDrawAnm()
{
    anmStatus = anm->AnimateForward();
    anm->SetMatrix_PosRotZYX(pos, dirc);
}

void ccBoss::Draw()
{
    float rate;
    int near;
    float limit;
    sceVu0FVECTOR amb;
    sceVu0FVECTOR ambs;

    worldman->SetActiveLayer(5);
    if (condition.dead != 0) {
        if (condition.dead == 4) {
            ccDrawEnv::active->SetFogBlend(60.0f, 0xC0C060);
        }
        else if (condition.dead == 5) {
            if (!affectColorFix) {
                affectColorRate = 0;
                affectColor = 0;
            }
        }
        else if (condition.dead != 5) {
            if (condition.dead != 1 || !m_bEraseTarget) {
                ccDrawEnv::active->SetFogBlend(60.0f, 0);
            }
        }
    }
    else if (affectColorFix) {
        ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
    }
    else if (affectColorRate) {
        if (PC_IsFixedTick()) {
            affectColorRate += affectColorCnt;
            if (affectColorRate <= 0) {
                affectColorRate = 0;
                affectColor = 0;
            }
        }
        ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
    }
    else {
        conditionColor = 0;

        if (conditionNum != -1 && !eventMng->status && !imoq_hud_hidden(PC_HUD_CONDITION_GLOW)) { // (hud.hide("condition_glow"): common.cpp)
            switch (conditionNum) {
            case 0:

                conditionColor = 0x7000E0;
                break;
            case 1:

                conditionColor = 0xE0E0;
                break;
            case 3:

                conditionColor = 0xB070E0;
                break;
            case 4:

                conditionColor = 0xE0;
                break;
            case 5:

                conditionColor = 0xE0E0;
                break;
            case 6:

                conditionColor = 0x100010;
                break;
            }
        }

        if (conditionColor) {
            if (PC_IsFixedTick()) {
                conditionColorRate += conditionColorCnt;
                if (conditionColorRate >= 60) {
                    conditionColorRate = 60;
                    conditionColorCnt = -2;
                }
                else if (conditionColorRate <= 0) {
                    conditionColorRate = 0;
                    conditionColorCnt = 12;
                }
            }
            ccDrawEnv::active->SetFogBlend(conditionColorRate, conditionColor);
        }
    }

    near = 0;
    if (transDist && checkCameraType() != 1) {
        if (game->GetArea() == 0) {
            rate = ccGetCameraTransparency(pos, base->width, base->height, 4000.0f, 400.0f, near);
        }
        else {
            rate = ccGetCameraTransparency(pos, base->width, base->height, 7000.0f, 600.0f, near);
        }
        transparency = setTransparency * rate;
        if (near) {
            (ccDrawEnv::active)->SetShadowAlpha(setTransparency);
        }
        else {
            (ccDrawEnv::active)->SetShadowAlpha(transparency);
        }
    }
    else {
        transparency = setTransparency;
        (ccDrawEnv::active)->SetShadowAlpha(setTransparency);
    }
    anm->localtp = transparency;

    if (!(transparency < 0.05f) || near) {
        limit = base->height + 2.0f * base->height;
        ccDrawEnv::active->shadowLength = limit;

        if (hitAttribute & 0x40000) {
            ccDrawEnv::active->GetAmbient(amb);
            ambs[0] = amb[0];
            ambs[1] = amb[1];
            ambs[2] = amb[2];
            ccDrawEnv::active->SetAmbient(ambs);
            worldman->SleepDistantLight();

            anm->Draw();

            worldman->AwakeDistantLight();
            ccDrawEnv::active->SetAmbient(amb);
        }
        else {
            anm->Draw();
        }
    }

    (ccDrawEnv::active)->ResetShadowAlpha(0x80);

    ccDrawEnv::active->ResetFogBlend();
    worldman->SetActiveLayer(0);
}

void ccBoss::PcRedrawThink()
{
    RedrawThinkEff();
    if (pcThinkParts && pcThinkPartsTick == PC_FixedTickCount()) {
        DrawParts(pcThinkParts, pcThinkPartsCf);
    }
}

void ccBoss::DrawParts(ccAnm* pa, int cf)
{
    worldman->SetActiveLayer(1);

    if (cf) {
        if (affectColor) {
            ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
        }
        else if (conditionColor) {
            ccDrawEnv::active->SetFogBlend(conditionColorRate, conditionColor);
        }
    }
    pa->Draw();
    ccDrawEnv::active->ResetFogBlend();
    worldman->SetActiveLayer(0);
}

void ccBoss::DrawPartsClump(ccClump* pa)
{
    worldman->SetActiveLayer(1);
    pa->Draw();
    worldman->SetActiveLayer(0);
}

void ccBoss::SpdUp(float ms, float rate)
{
    if (moveSpd < ms) {
        moveSpd += rate;
        if (!(moveSpd < ms)) {
            moveSpd = ms;
        }
    }
}

void ccBoss::SpdDown(float ms, float rate)
{
    if (!(moveSpd <= ms)) {
        moveSpd -= rate;
        if (moveSpd <= ms) {
            moveSpd = ms;
        }
    }
}

static inline void InitAfterImageManager(ccBossAfterImageManager* mngr, ccChar* owner)
{
    mngr->Release();
    mngr->maxAfterImgs = 256;
    mngr->bInitialized = 1;
    mngr->m_shadowLength = owner->base->height + 2.0f * owner->base->height;
    ClearVector(mngr->m_shadowVector);
    mngr->m_setPreDrawCB = 0;
}

void ccBoss::InitAfterImage(ccAnm* anm, int n)
{
    ReleaseAfterImage();

    InitAfterImageManager(&m_aiMngr, this);

    m_bUseAfterImage = 1;
    drawAfterImageSW = 1;
    SetBlendTypeAfterImage(1);
}

void ccBoss::ReleaseAfterImage()
{
    if (m_bUseAfterImage) {
        m_aiMngr.Release();
        m_bUseAfterImage = 0;
        drawAfterImageSW = 0;
    }
}

ccBossAfterImageEx* ccBoss::EntryAfterImage(ENTRYAFTERIMAGE_T* eai)
{
    if (m_bUseAfterImage == 1) {
        return m_aiMngr.EntryAfterImageAnm(anm, eai, pos, dirc);
    }
    return 0;
}

void ccBoss::DrawAfterImages()
{
    if (m_bUseAfterImage && drawAfterImageSW) {
        worldman->SetActiveLayer(3);
        m_aiMngr.Draw();
        worldman->SetActiveLayer(0);
    }
}

void ccBoss::SetPreDrawCBAfterImage(ccPreDrawCB cb)
{
    m_aiMngr.m_setPreDrawCB = cb;
}

void ccBoss::SetBlendTypeAfterImage(unsigned char t)
{
    m_aiMngr.blendType = t;
}

ccBossAfterImageEx* ccBoss::EntryAfterImageAnm(ccAnm* a, float* p, float* d, ENTRYAFTERIMAGE_T* eai)
{
    if (m_bUseAfterImage == 1) {
        return m_aiMngr.EntryAfterImageAnm(a, eai, p, d);
    }
    return 0;
}

int ccBoss::IsValidArea(float* _posP)
{
    float mx;
    float my;
    float x;
    float y;
    sceVu0FVECTOR _pos;
    ccTransPosP2W(_pos, _posP);

    mx = sAreaSize + centerPos[0] - 500.0f;
    my = sAreaSize + centerPos[1] - 500.0f;

    x = fabs(_pos[0]);
    y = fabs(_pos[1]);

    if (x < mx && y < my) {
        return 1;
    }
    return 0;
}

void ccBoss::EraseCmndTarget()
{
    if (!condition.dead && ccCheckTarget(this)) {
        condition.dead = 1;

        m_bBodyHitOnErase = bodyHitSW;
        OffBodyHit();
        m_bEraseTarget = 1;
    }
}

void ccBoss::EntryCmndTarget()
{
    if (!CheckExit() && ccCheckTarget(this)) {
        condition.dead = 0;
        if (m_bBodyHitOnErase) {
            OnBodyHit();
            m_bBodyHitOnErase = 0;
        }
        m_bEraseTarget = 0;
    }
}

inline ccChar* PcRoot()
{
    return cmndPcRoot;
}

ccChar* ccBoss::SelectTarget(int targetType, float radius)
{
    int pcnum;
    ccChar* pc;

    pc = PcRoot();
    pcnum = 0;
    while (pc) {
        pcnum++;
        pc = pc->GetCmndLink();
    }

    if (pcnum == 1) {
        ccCondition* tcon = &PcRoot()->condition;
        if (tcon->dead) {
            targetDirc = dirc[2];
            moveDirc = dirc[2];
            return 0;
        }
    }

    if (targetType == 0) {
        return ccSearchNearPerson(this, 3, 0, radius);
    }

    if (targetType == 1) {
        ccChar* pc;
        ccChar* ret;
        float dist0;
        float dist1;
        dist0 = 1.17549435e-38f;

        ret = 0;
        pc = PcRoot();
        while (pc) {
            ccCondition* cd = &pc->condition;
            if (!cd->dead) {
                sceVu0FVECTOR tposP;
                sceVu0CopyVector(tposP, pc->posP);
                dist1 = ccGetDist(posP, tposP);
                if (dist0 < dist1) {
                    dist0 = dist1;
                    ret = pc;
                }
            }
            pc = pc->GetCmndLink();
        }
        return ret;
    }
    else {
        ccChar* tt;
        ccChar* minChar;
        ccChar* maxChar;
        signed short minV;
        signed short maxV;
        ccBattleAbility* tba;
        ccCondition* cd;
        int i;
        tt = PcRoot();
        minV = 0x7FFF;
        maxV = -0x8000;

        minChar = maxChar = 0;

        for (i = 0; i < pcnum; i++) {
            if (tt->GetHP() <= 0) {
                tt = tt->GetCmndLink();
                continue;
            }

            tba = &((ccSpcParam*)tt->personality)->real.battleAbility;
            cd = tt->GetCondition();

            switch (targetType) {
            case 2:
                if (maxV < tt->HP) {
                    maxV = tt->HP;
                    maxChar = tt;
                }
                break;

            case 3:
                if (minV > tt->HP) {
                    minV = tt->HP;
                    minChar = tt;
                }
                break;

            case 4:
                if (maxV < tba->pAtk) {
                    maxV = tba->pAtk;
                    maxChar = tt;
                }
                break;

            case 5:
                if (minV > tba->pAtk) {
                    minV = tba->pAtk;
                    minChar = tt;
                }
                break;

            case 6:
                if (maxV < tba->pDef) {
                    maxV = tba->pDef;
                    maxChar = tt;
                }
                break;

            case 7:
                if (minV > tba->pDef) {
                    minV = tba->pDef;
                    minChar = tt;
                }
                break;

            case 8:
                if (maxV < tba->mAtk) {
                    maxV = tba->mAtk;
                    maxChar = tt;
                }
                break;

            case 9:
                if (minV > tba->mAtk) {
                    minV = tba->mAtk;
                    minChar = tt;
                }
                break;

            case 10:
                if (maxV < tba->mDef) {
                    maxV = tba->mDef;
                    maxChar = tt;
                }
                break;

            case 11:
                if (minV > tba->mDef) {
                    minV = tba->mDef;
                    minChar = tt;
                }
                break;

            case 12:
                if (!cd->curse && !cd->sleep && !cd->confusion && !cd->charm && !cd->poison && !cd->paralysis && !cd->speed && !(cd->speed && cd->speedValue < 1.0f)) {
                    minChar = tt;
                }

                break;

            case 13: {
                signed short sn;
                sn = 0;

                if (cd->curse) {
                    sn++;
                }
                if (cd->sleep) {
                    sn++;
                }
                if (cd->confusion) {
                    sn++;
                }
                if (cd->charm) {
                    sn++;
                }

                if (cd->poison) {
                    sn++;
                }
                if (cd->paralysis) {
                    sn++;
                }
                if (cd->speed && cd->speedValue < 1.0f) {
                    sn++;
                }

                if (sn > maxV) {
                    maxV = sn;
                    maxChar = tt;
                }

                break;
            }
            case 14: {
                signed short sn;
                sn = 0;

                if (cd->curse) {
                    sn++;
                }
                if (cd->sleep) {
                    sn++;
                }
                if (cd->confusion) {
                    sn++;
                }
                if (cd->charm) {
                    sn++;
                }

                if (cd->poison) {
                    sn++;
                }
                if (cd->paralysis) {
                    sn++;
                }
                if (cd->speed && cd->speedValue < 1.0f) {
                    sn++;
                }

                if (sn > minV) {
                    minV = sn;
                    minChar = tt;
                }
                break;
            }
            }

            tt = tt->GetCmndLink();
        }
        ccChar* ret;
        ret = 0;

        if (minChar) {
            ret = minChar;
        }
        else if (maxChar) {
            ret = maxChar;
        }

        if (ret && radius != 0.0f) {
            sceVu0FVECTOR tposP;
            sceVu0FVECTOR p;
            sceVu0CopyVector(tposP, ret->posP);
            ccTransPosW2P(p, pos);
            if (!(ccGetDist(p, tposP) <= radius)) {
                ret = 0;
            }
        }
        return ret;
    }
}

void ccBoss::InitBossEffect(int n)
{
}

void ccBoss::DrawBossEffect()
{
}

void ccBoss::InitBossCamera(float height, float depth)
{
    sceVu0FVECTOR v;

    ClearVector(v);

    v[2] = height;
    v[1] = depth;

    if (bossCam) {
        delete bossCam;
    }
    bossCam = new ccBossCam(v, &pos);
    bossCamSW = 1;
    if (bossCam) {
        changeCamera(2);
    }

    ccIBossEff::cmn_bossCam = bossCam;
}

void ccBoss::InitCenterPos()
{
    ccDummyPosChunk* dmy;
    dmy = (ccDummyPosChunk*)worldman->eventmap->ccs->GetChunkAdrsF("DMY_center01", 0);
    sceVu0CopyVector(centerPos, dmy->pos);
    centerPos[3] = 1.0f;
    ccTransPosW2P(centerPosP, centerPos);
}

void ccBoss::LockPlayer(int chatExcept)
{
    menuForbid = ccMenu->forbid;

    lockPlayer = 1;

    bReserveForbidMenu = 1;
    bReserveForbidChatExcept = chatExcept;
}

void ccBoss::UnlockPlayer()
{
    lockPlayer = 0;

    bReserveForbidMenu = -1;
}

int ccBoss::BeginStageEffect(int rgba, int t0, int t1, int t2)
{
    if (useStageEff) {
        bStageEffFlag = 1;
        return scStageFade->EntryFlash3(t0, t1, t2, rgba);
    }
    return -1;
}

int ccBoss::CheckStageEffect(int id)
{
    if (id < 0 || id >= 4) {
        return 0;
    }
    return scStageFade->CheckFade(id);
}

void ccBoss::EndStageEffect(int& id, int rgba, int t)
{
    if (useStageEff) {
        if (CheckStageEffect(id)) {
            scStageFade->DeleteFade(id);
            if (t > 0) {
                bStageEffFlag = 0;
                scStageFade->EntryFlash(t, rgba);
            }
            id = -1;
        }
    }
}

void ccBoss::InitStageEffect()
{
    stageLayer = new ccLayer;
    scStageFade = new ccScFade;

    stageLayer->Init(2, sysLayer.view);
    stageLayer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
    scStageFade->Init();
    scStageFade->SetDrawLayer(stageLayer);
    useStageEff = 1;
    bStageEffFlag = 0;
    stageSW = 1;
}

void ccBoss::DrawStageEffect()
{
    if (useStageEff) {
        scStageFade->SendPacket();
    }
}

void ccBoss::CalcTargetInfo()
{
    if (ccCheckTarget(targetChar)) {
        sceVu0CopyVector(targetPosP, targetChar->posP);
        sceVu0CopyVector(targetPos, targetChar->pos);
        targetDirc = ccGetDirc(posP, targetPosP);
        targetDist = ccGetDist(posP, targetPosP);
    }
}

static void Apply_Offset(float* position, float* projected, float direction, float distance, float height)
{
    sceVu0FVECTOR offset = { distance, 0.0f, height, 1.0f };
    sceVu0FMATRIX matrix;
    sceVu0UnitMatrix(matrix);
    sceVu0RotMatrixZ(matrix, matrix, -1.5707964f);
    sceVu0RotMatrixZ(matrix, matrix, direction);
    sceVu0ApplyMatrix(offset, matrix, offset);
    sceVu0AddVector(position, projected, offset);
    ccTransPosP2W(position, position);
}

void ccBoss::Get_Offset_Position(float* position, float* target, float direction, float distance, float height)
{
    sceVu0FVECTOR projected;
    ccTransPosW2P(projected, target);
    Apply_Offset(position, projected, direction, distance, height);
}

void ccBoss::CalcEffectCameraPos(float* target, float distance, float* position)
{
    sceVu0FVECTOR projected;
    ccTransPosW2P(projected, target);
    Apply_Offset(position, projected, ccGetDirc(projected, centerPosP), distance, 0.0f);
}

void ccBoss::OffBossCamera()
{
    sceVu0FVECTOR cp;
    sceVu0FVECTOR cv;
    sceVu0FVECTOR cr;
    if (bossCamSW) {
        if (bossCam) {
            cameraGetPos(cp, 2);
            cameraGetView(cv, 2);
            cameraGetRot(cr, 2);

            cameraSetPos(cp, 1);
            cameraSetView(cv, 1);
            cameraSetRot(cr, 1);
        }
        changeCamera(1);
    }

    bossCamSW = 0;
}

ccIBossEff* ccBoss::BeginDeadEffect(float dist, float height)
{
    sceVu0FVECTOR offset;
    sceVu0FVECTOR cp;
    sceVu0FMATRIX mat;
    ClearVector(offset);
    sceVu0UnitMatrix(mat);

    offset[0] = dist;
    offset[2] = height;

    sceVu0RotMatrixZ(mat, mat, dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(offset, mat, offset);

    sceVu0AddVector(cp, posP, offset);
    ccTransPosP2W(cp, cp);

    OffBossCamera();

    changeCamera(3);
    cameraSetPos(cp, 3);
    cameraSetView(pos, camID);

    LockPlayer(0);

    signed short bossID = base->id;
    if (bossID < 7 || bossID > 9) {
        ccSqFade(0, 0, 30, 3);
    }

    return ccGetBossEffAdrs(ccBossEffDeadCreate(pos, pos, 0));
}

static void bossAffectFunc(ccChar* ch)
{
    ccBoss* bs;
    bs = (ccBoss*)ch;
    bs->Affect();
}

ccSkillParam* ccGetBossSkillParam(int skillID)
{
    return &BossSkillTbl[skillID];
}

inline float DistXY(float* v, ccCharBaseParam* b)
{
    return sqrtf(sceVu0InnerProduct(v, v)) - b->width;
}

static int _ccBossSkillDamage(ccBoss* attacker, ccChar* target, ccSkillParam* skillParam)
{
    BossSkillDamageScratch* s;
    ccChar* cmnd;
    int rType;
    int result;
    int halfDmgFlag;
    float range;
    signed short damage;
    s = static_cast<BossSkillDamageScratch*>(ccSpadAlloc(sizeof(BossSkillDamageScratch)));

    result = 0;

    if (!ccCheckTarget(attacker) || attacker->condition.dead) {
        ccSpadFree(s);
        return 0;
    }

    rType = skillParam->type;
    halfDmgFlag = rType & 0x8000;

    range = skillParam->targetRange;

    if (range >= 0.0f && (!ccCheckTarget(target) || target->condition.dead)) {
        ccSpadFree(s);
        return 0;
    }

    if (range > 0.0f) {
        int i;

        sceVu0CopyVector(s->pos0, target->posP);

        for (i = 0; i < 3; i++) {
            cmnd = ccPartyManager.GetMemberChar(i);

            if (!ccCheckTarget(cmnd)) {
                continue;
            }

            if (cmnd->condition.dead) {
                continue;
            }

            sceVu0CopyVector(s->pos1, cmnd->posP);
            sceVu0SubVector(s->pos1, s->pos1, s->pos0);
            s->pos1[2] = 0.0f;
            s->pos1[3] = 1.0f;

            s->dist = DistXY(s->pos1, cmnd->base);

            if (s->dist <= range) {
                damage = attacker->CalcBattleDamage(cmnd, skillParam, 1.0f, -1);

                if (halfDmgFlag && target != cmnd) {
                    damage *= 0.5f;
                }

                cmnd->EntryAffect(attacker, 1, damage, 0, 0);

                result++;
            }
        }
    }
    else if (range < 0.0f) {
        int i;
        for (i = 0; i < 3; i++) {
            cmnd = ccPartyManager.GetMemberChar(i);

            if (ccCheckTarget(cmnd) && !cmnd->condition.dead) {
                damage = attacker->CalcBattleDamage(cmnd, skillParam, 1.0f, -1);

                cmnd->EntryAffect(attacker, 1, damage, 0, 0);

                result++;
            }
        }
    }
    else {
        target->EntryAffect(attacker, 1, attacker->CalcBattleDamage(target, skillParam, 1.0f, -1), 0, 0);

        result = 1;
    }

    ccSpadFree(s);

    return result;
}

static int _ccBossSkillDamage(ccBoss* attacker, float* tPos, ccSkillParam* skillParam)
{
    BossSkillDamageScratch* s;
    ccChar* cmnd;
    int rType;
    int result;
    int halfDmgFlag;
    float range;
    signed short damage;
    s = static_cast<BossSkillDamageScratch*>(ccSpadAlloc(sizeof(BossSkillDamageScratch)));

    result = 0;

    if (!ccCheckTarget(attacker)) {
        ccSpadFree(s);
        return 0;
    }

    halfDmgFlag = skillParam->type & 0x8000;
    rType = skillParam->type & 0x2000;
    range = skillParam->targetRange;

    if (rType) {
        sceVu0CopyVector(s->pos0, attacker->posP);
    }
    else {
        ccTransPosW2P(s->pos0, tPos);
    }

    if (range > 0.0f) {
        int i;
        for (i = 0; i < 3; i++) {
            cmnd = ccPartyManager.GetMemberChar(i);

            if (!ccCheckTarget(cmnd)) {
                continue;
            }

            if (cmnd->condition.dead) {
                continue;
            }

            sceVu0CopyVector(s->pos1, cmnd->posP);
            sceVu0SubVector(s->pos1, s->pos1, s->pos0);
            s->pos1[2] = 0.0f;
            s->pos1[3] = 1.0f;

            s->dist = DistXY(s->pos1, cmnd->base);

            if (s->dist <= range) {
                damage = attacker->CalcBattleDamage(cmnd, skillParam, 1.0f, -1);

                if (halfDmgFlag) {
                    damage *= 0.5f;
                }

                cmnd->EntryAffect(attacker, 1, damage, 0, 0);

                result++;
            }
        }
    }
    else if (range < 0.0f) {
        int i;
        for (i = 0; i < 3; i++) {
            cmnd = ccPartyManager.GetMemberChar(i);

            if (ccCheckTarget(cmnd) && !cmnd->condition.dead) {
                damage = attacker->CalcBattleDamage(cmnd, skillParam, 1.0f, -1);

                cmnd->EntryAffect(attacker, 1, damage, 0, 0);

                result++;
            }
        }
    }
    else {
        result = 0;
    }

    ccSpadFree(s);

    return result;
}

int ccBossSkillDamage(ccBoss* attacker, float* tPos, ccSkillParam* skillParam)
{
    int result;

    int bEraseCmnd;

    bEraseCmnd = attacker->IsEraseTarget();
    attacker->EntryCmndTarget();

    result = _ccBossSkillDamage(attacker, tPos, skillParam);

    if (bEraseCmnd) {
        attacker->EraseCmndTarget();
    }

    return result;
}

static inline int ccBossSkillDamage(ccBoss* attacker, ccChar* target, ccSkillParam* skillParam)
{
    int result;
    int bEraseCmnd;

    bEraseCmnd = attacker->IsEraseTarget();
    attacker->EntryCmndTarget();
    result = _ccBossSkillDamage(attacker, target, skillParam);
    if (bEraseCmnd) {
        attacker->EraseCmndTarget();
    }

    return result;
}

int ccBossSkillDamage(ccBoss* attacker, ccChar* target, int skillID)
{
    return ccBossSkillDamage(attacker, target, ccGetBossSkillParam(skillID));
}

int ccBossSkillDamage(ccBoss* attacker, float* tPos, int skillID)
{
    return ccBossSkillDamage(attacker, tPos, ccGetBossSkillParam(skillID));
}

extern "C" void ps2_log(const char* fmt, ...);

// Online (net_enemies.cpp): this copy plays an attack with its bars up, of a boss whose attacks end by
// themselves (Gorre to Corbenik; Skeith, Fidchell and Magus have their PcCutAction, Innis's and Kyvia's go
// on over their actions).
int PC_BossInAttackScene(ccBoss* b)
{
    constexpr int kGorre = 4, kKyvia = 12;
    if (!eventMng || eventMng->bossEntry < kGorre || eventMng->bossEntry >= kKyvia || b->condition.dead || !_g_bossEffManager || !_g_bossEffManager->m_cinema) {
        return 0;
    }
    const int mode = _g_bossEffManager->m_cinema->GetCineMode();
    return mode >= 1 && mode <= 3;
}

// Online (port/game/net_enemies.cpp): the server's boss is about to stand still (or die) here while the
// attack this copy plays still has its bars and name up: they, and the target mark they hid, are put back
// as its own last step would have. Kyvia's are left alone (its disc's attacks go on over its actions).
void PC_BossBarsOff(ccBoss* b, int next)
{
    constexpr int kKyvia = 12; // to 15
    if ((next != 0 && next != 12 && next != 14) || !_g_bossEffManager || !_g_bossEffManager->m_cinema || (eventMng && eventMng->bossEntry >= kKyvia)) {
        return;
    }
    const int mode = _g_bossEffManager->m_cinema->GetCineMode();
    if (mode < 1 || mode > 3) {
        return;
    }
    ps2_log("[combat] the boss's attack %d ended at the server's action %d: its bars put away", b->actNum, next);
    _g_bossEffManager->OffCinemaMode();
    if (next != 14) {
        b->EntryCmndTarget();
        if (ccMenu) {
            ccMenu->cursolOff = 0;
        }
    }
}

#include "pc_text.h"
#include "source/boss_registry.inc"
