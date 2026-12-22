#include "libvu0.h"
#include "source/areabk0.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/gamectrl.h"
#include "source/kyviaCore.h"
#include "source/menu.h"
#include "source/particle.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "math.h"
#include "stdlib.h"
#include "source/common.h"
#include "source/bosseff.h"

bool PC_BossFollows(ccBoss* b); // (mmo-server: a copy of the server's Kyvia; kyviaCore.cpp)
extern ccBoss* PC_KyviaBody;
extern kyviaCore* PC_KyviaCore;
bool PC_KyviaCoreDown(kyviaCore* core, int stop);

static inline void SetCursolOff(short f, ccMenuCtrl* m)
{
    m->cursolOff = f;
}

static inline void SetDammyCam(kyviaCore* c, ccBossCam* cam)
{
    c->DammyBossCam = cam;
}

static inline void SetPause(ccParticleGenerator* gp, int f)
{
    gp->pauseFlag = f;
}

static inline void SetZrotControl(ccBossCam* c, unsigned char f)
{
    c->ZrotControlFlg = f;
}

class ccBossKyvia04 : public ccBoss {
public:
    /* 0x29350 */ unsigned char CinemaFlg;
    /* 0x29351 */ unsigned char CorePointFlg;
    /* 0x29354 */ ccClump* clumpx;
    /* 0x29358 */ ccClump* clumpw;
    /* 0x2935C */ ccAnm* anmw;
    /* 0x29360 */ ccAnm* DiscAnm;
    /* 0x29370 */ sceVu0FVECTOR DiscPos;
    /* 0x29380 */ signed short DiscLV;
    /* 0x29382 */ signed short DiscMaxLV;
    /* 0x29390 */ sceVu0FVECTOR CamPos;
    /* 0x293A0 */ sceVu0FVECTOR dummypos;
    /* 0x293B0 */ sceVu0FVECTOR tesPOS;
    /* 0x293C0 */ sceVu0FVECTOR tesDIRC;
    /* 0x293D0 */ sceVu0FVECTOR SndPOS_L;
    /* 0x293E0 */ sceVu0FVECTOR SndPOS_R;
    /* 0x293F0 */ int AtkPatMode;
    /* 0x29400 */ sceVu0FVECTOR LPos;
    /* 0x29410 */ sceVu0FVECTOR LOffset;
    /* 0x29420 */ sceVu0FVECTOR LPoint[6];
    /* 0x29480 */ sceVu0FVECTOR LChar[3];
    /* 0x294B0 */ sceVu0FVECTOR LBpos[3];
    /* 0x294E0 */ sceVu0FVECTOR LBposSub[3];
    /* 0x29510 */ ccParticleGenerator* gp;
    /* 0x29514 */ ccParticleGenerator* Bgp[3];
    /* 0x29520 */ ccParticleGenerator* Bgp2[3];
    /* 0x2952C */ float Btime;
    /* 0x29530 */ float AddTime;
    /* 0x29534 */ float SubBtime;
    /* 0x29538 */ int ThunderType;
    /* 0x2953C */ int ThunderTime;
    /* 0x29540 */ ThunderData dat;
    /* 0x29580 */ ThunderData Sdat;
    /* 0x295C0 */ signed short T_NUM;
    /* 0x295C4 */ int T_Range;
    /* 0x295C8 */ ccParticleGenerator* ThunderGp;
    /* 0x295CC */ int MaxHP;
    /* 0x295D0 */ int SwitchHp;
    /* 0x295D4 */ int HpProccess;
    /* 0x295D8 */ int DmgAnmFlg;
    /* 0x295E0 */ sceVu0FVECTOR DedDmgVec;
    /* 0x295F0 */ sceVu0FVECTOR DeadSetPos;
    /* 0x29600 */ ccParticleGenerator* DmgGp[4];
    /* 0x29610 */ ccParticleGenerator* DeadGp;
    /* 0x29614 */ int RebirthFlg;
    /* 0x29618 */ int RebirthCount;
    /* 0x2961C */ ccParticleGenerator* RebirthGp[6];
    /* 0x29634 */ float CamRotX;
    /* 0x29638 */ unsigned char EffCameraFlg;
    /* 0x29640 */ sceVu0FVECTOR MoveTransfer;
    /* 0x29650 */ float Z;
    /* 0x29654 */ float Y;
    /* 0x29658 */ float X;
    /* 0x29660 */ sceVu0FMATRIX Atk_mat;
    /* 0x296A0 */ sceVu0FVECTOR Atk_vec;
    /* 0x296B0 */ sceVu0FVECTOR QuakeVector;
    /* 0x296C0 */ int timeMode;
    /* 0x296C4 */ int BeamCount;
    /* 0x296D0 */ sceVu0FVECTOR SPoint;
    /* 0x296E0 */ kyviaCore* SlaveCore;
    /* 0x296F0 */ sceVu0FVECTOR CoreAppearPos[4];
    /* 0x29730 */ int CoreLvCount;
    /* 0x29740 */ sceVu0FVECTOR WallPos[4];
    /* 0x29780 */ sceVu0FVECTOR WallPos2[4];
    /* 0x297C0 */ ccParticleGenerator* WallGp[4];
    /* 0x297D0 */ ccParticleGenerator* WallGp2[4];
    /* 0x297E0 */ ccParticleGenerator* CoreAppGp[4];
    /* 0x297F0 */ ccParticleGenerator* CoreAppGp2[4];
    /* 0x29800 */ int WallGpFlg;
    /* 0x29810 */ ENTRYAFTERIMAGE_T t;
    /* 0x29860 */ unsigned char StFlg;
    /* 0x29864 */ int AFcou;
    /* 0x29868 */ int AFtiming;
    /* 0x2986C */ unsigned int DefaultARGB;
    /* 0x29870 */ unsigned int ExARGB;
    /* 0x29874 */ ccCoord* coord;
    /* 0x29878 */ signed short WaitDiscCount;
    /* 0x2987A */ unsigned char LiveFlg;
    /* 0x2987B */ unsigned char FightFlg;
    /* 0x2987C */ signed short NowPoint;
    /* 0x2987E */ signed short MaxPoint;
    /* 0x29880 */ int StageID;
    /* 0x29884 */ int FadeNum;

    static kyviaCore* CORE_THIS;
    static ccBossKyvia04* KYVIATHIS;

    ccBossKyvia04(int kLv);
    void Move();
    void Action();
    void DeadKyviaVoice();
    void DeadKyviaCam();
    void Think();
    void DeadCheck();
    void InitWallGpStart();
    void KyviaSwitchActionPattern();
    void KyviaExStart();
    void KyviaRebirth();
    void DeadKyviaAction();
    void TogetherCharPos(float* Pos, int ExFlg);
    static void Kyvia_HellE_Damage(ccChar* target);
    int CheckCorePoint();
    ccChar* KyviaRndTarget();
    void SwitchGateON(int n);
    void HellE_Atk();
    int KyviaScene();
    void Skill_Atk();
    void BIGMegidFlame();
    void DeadKyviaRipus();
    void SwitchGateOFF(int n);
    void Slave();
    void Main();
    void SwitchActionPattern();
    void SwitchDeadCheck();
    void CheckDiscMove();
    int CheckDmgSmokeEff();
    static int KyviaMagicDamage(float* pos);
    void SetBPos();
    void HandAtk();
    void LightAtk();
    void MegidFlame();
    ~ccBossKyvia04();
    void ThunderboltAtk();
    void ThunderDmg();
    unsigned char ThunderSound();
    static int KyviaMagicalBallDamage(float* pos, int n);
    void MagicBallAtk();
    int EntrySlave(int sn, int on);
}; /* size 0x29890 */

signed short Skill_KYVIA_VARIOUS[7] = { 0x9C, 0x9D, 0x9E, 0x9F, 0xA0, 0xA1, 0xA2 };

#include "source/kyviaGomora.h"
#include <iterator>

kyviaCore* ccBossKyvia04::CORE_THIS;
ccBossKyvia04* ccBossKyvia04::KYVIATHIS;

static const char* Kyvia04AnmTbl[25] = {
    "ANM_ex04nut0",
    "ANM_ex04dmg0",
    "ANM_ex04dmg0",
    "ANM_ex04nut0",
    "ANM_ex04nut0",
    "ANM_ex04nut0",
    0,
    0,
    0,
    0,
    0,
    0,
    "ANM_ex04nut0",
    0,
    "ANM_ex04atc0",
    0,
    0,
    0,
    0,
    0,
    "ANM_ex04nut0",
    "ANM_ex04nut0",
    "ANM_ex04nut0",
    "ANM_ex04nut0",
    0,
};
static const char* Kyvia04AnmTbl_EX[25] = {
    "ANM_ex04nut1",
    "ANM_ex04dmg0",
    "ANM_ex04dmg0",
    "ANM_ex04atc0",
    "ANM_ex04atc0",
    "ANM_ex04atc0",
    0,
    "ANM_ex04act0",
    0,
    0,
    0,
    0,
    "ANM_ex04nut0",
    0,
    "ANM_ex04atc0",
    0,
    0,
    0,
    0,
    0,
    "ANM_ex04atc0",
    "ANM_ex04atc0",
    "ANM_ex04atc0",
    "ANM_ex04atc0",
    "ANM_ex04dmg0",
};

// The running fight, for the story runner (ccKyvia04LitGlyph)
static ccBossKyvia04* activeKyvia04 = 0;

static void ccThKyvia04Delete(void* bs)
{
    if (activeKyvia04 == bs) {
        activeKyvia04 = 0;
    }
    delete (ccBossKyvia04*)bs;
}

bool ccKyvia04LitGlyph(float* pos)
{
    // A lit floor glyph waits for the player to stand on it (CheckCorePoint), which calls the next core
    ccBossKyvia04* bs = activeKyvia04;
    if (!bs || bs->StFlg != 1 || bs->CorePointFlg || bs->DiscLV < bs->CoreLvCount || bs->CoreLvCount >= std::ssize(bs->CoreAppearPos)) {
        return false;
    }
    sceVu0CopyVector(pos, bs->CoreAppearPos[bs->CoreLvCount]);
    return true;
}

void ccThKyvia04(ccTscb* tscb)
{
    ccBossKyvia04* bs;
    tscb->name = "Kyvia04";

    bs = new ccBossKyvia04(4);
    activeKyvia04 = bs;

    SetDeleteFunc(tscb, ccThKyvia04Delete, bs);

    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);

        bs->Main();
    } while (!bs->CheckExit());

    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

ccBossKyvia04::ccBossKyvia04(int kLv)
{
    int n;
    ccDummyPosChunk* dmy;
    kyviaCore* slv;
    int i;
    SetBaseParam(ccGetBossParam(15), &param);

    StFlg = 1;
    timeMode = 1;
    bossCam = 0;
    NowPoint = 1;
    MaxPoint = 1;
    WaitDiscCount = 0;
    LiveFlg = 1;
    AtkPatMode = 1;
    DmgAnmFlg = 0;
    WallGpFlg = 1;
    FightFlg = 0;
    RebirthFlg = 0;
    CorePointFlg = 0;

    DiscLV = 1;
    DiscMaxLV = 4;

    CoreLvCount = 0;

    AFcou = 0;
    AFtiming = 2;
    CinemaFlg = 0;

    actAnmTbl = Kyvia04AnmTbl;

    OffExit();

    OnDraw();

    OnCheatHP();

    ClearVector(dirc);

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 400.0f;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x04");

    clump = 0;

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex04nut0", 0);
    ChangeAction(0, 0, 4);

    dmy = (ccDummyPosChunk*)worldman->eventmap->ccs->GetChunkAdrsF("DMY_marker01", 0);
    sceVu0CopyVector(dummypos, dmy->pos);

    ClearVector(pos);

    DiscAnm = ((EVENTAREAB8*)worldman->eventmap)->discAnm;

    InitBossCamera(250.0f, 700.0f);
    CamRotX = 0.13f;
    bossCam->SetXrot(CamRotX);
    SetZrotControl(bossCam, 1);

    anmw = new ccAnm;
    anmw->SetAnm(ccsc, "ANM_ex0batc0", 0);

    transDist = 0;

    t.color = 0x525221;
    t.colorAlpha = 30.0f;
    t.colorSpd = 0.0f;
    t.maxFrame = 80.0f;
    t.transparency = 0.5f;
    t.transSpd = -0.02f;

    InitAfterImage(anmw, 40);

    InitStageEffect();

    DefaultARGB = 0x30808080;
    ExARGB = 0x70808080;

    bossBlur = &_g_bossEffManager->m_blur;
    bossBlur->Enable();
    bossBlur->SetScale(1.0f);
    bossBlur->SetAbgr(DefaultARGB);

    KYVIATHIS = this;
    PC_KyviaBody = this;

    slaveNum[0] = 1;
    slaveCtrl[0] = new kyviaCore[1];
    slv = (kyviaCore*)slaveCtrl[0];

    SlaveCore = slv;

    CORE_THIS = SlaveCore;
    PC_KyviaCore = SlaveCore;

    for (i = 0; i < 1; i++) {
        SetDammyCam(slv, bossCam);
        slv->CoreInit(kLv);
        slv->SetMaster(this, i);
        slv->kAtkFlg = 0;
        slv++;
    }

    MaxHP = SlaveCore->maxHP;
    SwitchHp = MaxHP / 5;
    HpProccess = 0;

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 10.0f;

    for (n = 0; n < std::ssize(DmgGp); n++) {
        DmgGp[n] = 0;
        WallGp[n] = 0;
        ClearVector(CoreAppearPos[n]);
        ClearVector(WallPos[n]);
        ClearVector(WallPos2[n]);
    }

    // Per-floor core points and gate walls

    CoreAppearPos[0][0] = -576.0f;
    CoreAppearPos[0][1] = -9903.0f;
    CoreAppearPos[0][2] = 910.0f;
    CoreAppearPos[0][3] = 1.0f;

    CoreAppearPos[1][0] = -2975.0f;
    CoreAppearPos[1][1] = -7733.0f;
    CoreAppearPos[1][2] = 910.0f;
    CoreAppearPos[1][3] = 1.0f;

    CoreAppearPos[2][0] = -733.0f;
    CoreAppearPos[2][1] = -4163.0f;
    CoreAppearPos[2][2] = 900.0f;
    CoreAppearPos[2][3] = 1.0f;

    CoreAppearPos[3][0] = 145.0f;
    CoreAppearPos[3][1] = -2176.0f;
    CoreAppearPos[3][2] = 900.0f;
    CoreAppearPos[3][3] = 1.0f;

    WallPos[0][0] = -1633.0f;
    WallPos[0][1] = -9180.0f;
    WallPos[0][2] = 1000.0f;
    WallPos[0][3] = 1.0f;

    WallPos2[0][0] = -1205.0f;
    WallPos2[0][1] = -8812.0f;
    WallPos2[0][2] = 1000.0f;
    WallPos2[0][3] = 1.0f;

    WallPos[1][0] = -3061.0f;
    WallPos[1][1] = -6186.0f;
    WallPos[1][2] = 1000.0f;
    WallPos[1][3] = 1.0f;

    WallPos2[1][0] = -2593.0f;
    WallPos2[1][1] = -6346.0f;
    WallPos2[1][2] = 1000.0f;
    WallPos2[1][3] = 1.0f;

    WallPos[2][0] = -720.0f;
    WallPos[2][1] = -3601.0f;
    WallPos[2][2] = 1000.0f;
    WallPos[2][3] = 1.0f;

    WallPos2[2][0] = 16.0f;
    WallPos2[2][1] = -4126.0f;
    WallPos2[2][2] = 1000.0f;
    WallPos2[2][3] = 1.0f;

    DeadSetPos[0] = 7.0f;
    DeadSetPos[1] = -1545.0f;
    DeadSetPos[2] = 1000.0f;
    DeadSetPos[3] = 1.0f;
}

ccBossKyvia04::~ccBossKyvia04()
{
    if (PC_KyviaBody == this) {
        PC_KyviaBody = 0;
        PC_KyviaCore = 0;
    }
    if (clump) {
        delete clump;
    }

    delete anm;
    delete anmw;

    delete[] (kyviaCore*)slaveCtrl[0];
}

void ccBossKyvia04::Action()
{
    int Note;

    switch (actNum) {
    case 0:
        break;
    case 1:
        switch (actProccess) {
        case 0:
            LockPlayer(0);
            if (CheckDmgSmokeEff() != -1) {
                actProccess = 1;
                DmgAnmFlg = 1;
                QuakeVector[0] = 10.0f;
                QuakeVector[1] = 10.0f;
                QuakeVector[2] = 10.0f;
                bossBlur->SetAbgr(ExARGB);
                ClearVector(LOffset);
                ClearVector(MoveTransfer);
                sceVu0CopyVector(LOffset, pos);
                ClearVector(Atk_vec);
                sceVu0UnitMatrix(Atk_mat);
                LOffset[1] -= 1050.0f;
                LOffset[2] += 1600.0f;
                Atk_vec[1] = -900.0f;
                bossCam->SetMode(5, 0.0f, 0, 0);
                Z = ccRandF(1.0f);
                sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
                sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
                sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
                bossCam->SetFreeCamPosView(Atk_vec, LOffset);
                bossCam->Xrot = 0.0f;
            }
            else {
                actProccess = 50;
            }

            ccSeOn3DNote(0xBF, pos, 0x48);
            break;
        case 1:
            actProccess = 2;
            actCount = 0;
            break;
        case 2:
            if (anmStatus) {
                actProccess = 50;
                bossBlur->SetAbgr(DefaultARGB);
                bossCam->SetMode(6, 0.0f, 0, 0);
                bossCam->Xrot = CamRotX;
            }
            break;
        case 50:
            if (anmStatus) {
                bossCam->Xrot = CamRotX;
                ChangeAction(0, 0, 4);
                DmgAnmFlg = 0;
                UnlockPlayer();
            }
            break;
        }

        if (DmgAnmFlg) {
            bossCam->QuakeCam(QuakeVector);
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 2:
        switch (actProccess) {
        case 0:
            Note = 65;
            Note += ccRand() % 5;
            ccSeOn3DNote(0xBF, pos, Note);
            actProccess++;
            affectPerson = this;
            affectType = 1;
            affectColorCnt = -10;
            affectColorRate = 70;
            affectColor = 0xFF;
            break;
        }

        affectColorCnt = -10;
        if (anmStatus) {
            affectColorFix = 0;
            affectColor = 0;
            affectColorRate = 0;
            ChangeAction(0, 0, 4);
            if (!FightFlg && SlaveCore->kDmgFlg == 4) {
                SlaveCore->kDmgFlg = 0;
            }
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 3:
        HandAtk();
        break;
    case 4:
        LightAtk();
        SpdDown(0.0f, 5.0f);
        break;
    case 5:
        MegidFlame();
        SpdDown(0.0f, 5.0f);
        break;
    case 6:
        ThunderboltAtk();
        break;
    case 20:
        MagicBallAtk();
        break;
    case 21:
        HellE_Atk();
        break;
    case 22:
        BIGMegidFlame();
        break;
    case 23:
        Skill_Atk();
        break;
    case 11:
    case 12:
    case 13:
        break;
    case 24:
        KyviaRebirth();
        break;
    case 14:
        DeadKyviaAction();
        break;
    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBossKyvia04::DeadKyviaVoice()
{
    if (actCount == 30) {
        ccSeOnNote(0xC0, 60);
    }
    if (actCount == 50) {
        ccSeOnNote(0xC0, 48);
    }
    if (actCount == 70) {
        ccSeOnNote(0xBF, 72);
    }
    if (actCount == 90) {
        ccSeOnNote(0xBF, 69);
    }
    if (actCount == 100) {
        ccSeOnNote(0xC0, 69);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 120) {
        ccSeOnNote(0xBF, 69);
        ccSeOnNote(0xF6, 49);
    }
    if (actCount == 140) {
        ccSeOnNote(0xF6, 45);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 190) {
        ccSeOnNote(0xF6, 53);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 210) {
        ccSeOnNote(0xF6, 55);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 250) {
        ccSeOnNote(0xF6, 49);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 290) {
        ccSeOnNote(0xF6, 55);
        ccSeOnNote(0xE2, 63);
    }
    if (actCount == 320) {
        ccSeOnNote(0xF6, 49);
        ccSeOnNote(0xE2, 63);
    }
}

// Two random orbit shots, then a slow rise
void ccBossKyvia04::DeadKyviaCam()
{
    if (actCount == 60) {
        bossBlur->SetAbgr(0x50808080);
        bossBlur->SetScale(1.02f);
        ClearVector(LOffset);
        ClearVector(MoveTransfer);
        sceVu0CopyVector(LOffset, pos);
        ClearVector(Atk_vec);
        sceVu0UnitMatrix(Atk_mat);

        LOffset[1] -= 1050.0f;
        LOffset[2] += 1600.0f;
        Atk_vec[1] = -1200.0f;

        bossCam->SetMode(5, 0.0f, 0, 0);

        Z = fabs(ccRandF(1.0f));
        sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
        sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
        sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
        bossCam->SetFreeCamPosView(Atk_vec, LOffset);
    }

    if (actCount == 150) {
        ClearVector(LOffset);
        ClearVector(MoveTransfer);
        sceVu0CopyVector(LOffset, pos);
        ClearVector(Atk_vec);
        sceVu0UnitMatrix(Atk_mat);

        LOffset[1] -= 500.0f;
        LOffset[2] += 800.0f;
        Atk_vec[1] -= 2800.0f;
        Atk_vec[2] += 1000.0f;

        Z = -fabs(ccRandF(1.0f));
        sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
        sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
        sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
        bossCam->SetFreeCamPosView(Atk_vec, LOffset);
    }

    if (actCount > 160) {
        Atk_vec[2] += 8.0f;
        bossCam->SetFreeCamPosView(Atk_vec, LOffset);
    }
}

// Bursts around the body at fixed frames
void ccBossKyvia04::DeadKyviaRipus()
{
    ccParticleGenerator* gp;
    sceVu0FVECTOR OffSet;
    sceVu0FVECTOR GpPos;

    if (actCount == 30) {
        ClearVector(OffSet);

        OffSet[1] = -700.0f;
        OffSet[2] = 1500.0f;

        sceVu0AddVector(GpPos, OffSet, pos);

        gp = new ccParticleGenerator(&KyviaGenerator[12], &KyviaGeneratorForceField[21], &KyviaGeneratorForceField[20], 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);
    }
    if (actCount == 50) {
        ClearVector(OffSet);

        OffSet[1] = -700.0f;
        OffSet[2] = 1500.0f;

        sceVu0AddVector(GpPos, OffSet, pos);

        gp = new ccParticleGenerator(&KyviaGenerator[13], &KyviaGeneratorForceField[2], 0, 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&KyviaGenerator[14], &KyviaGeneratorForceField[2], 0, 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);
    }

    if (actCount == 170) {
        ClearVector(OffSet);

        OffSet[1] = -700.0f;
        OffSet[2] = 1500.0f;

        sceVu0AddVector(GpPos, OffSet, pos);
        gp = new ccParticleGenerator(&KyviaGenerator[15], &KyviaGeneratorForceField[22], 0, 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&KyviaGenerator[16], &KyviaGeneratorForceField[21], &KyviaGeneratorForceField[20], 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&KyviaGenerator[16], &KyviaGeneratorForceField[20], 0, 0, 0);
        sceVu0CopyVector(gp->pos, GpPos);
        gp->distSW = 0;

        startParticleGenerator(gp);
    }
}

void ccBossKyvia04::Move()
{
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;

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
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
        }
    }
}

void ccBossKyvia04::Main()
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
                if (CinemaFlg) {
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OffCinemaMode();
                    }
                    CinemaFlg = 0;
                }
            }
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

        if (effSW) {
            DrawBossEffect();
        }

        Slave();
        if (PC_IsFixedTick()) {
            condition.hold = 0;
        }
    }
}

void ccBossKyvia04::Think()
{
    if (WallGpFlg) {
        InitWallGpStart();
    }

    AFcou++;
    if (AFcou > AFtiming) {
        AFcou = 0;
    }

    CheckDiscMove();

    DeadCheck();

    switch (actNum) {
    case 0:
        if (!checkPartyAnnihilation() && !compulsionGameOver) {
            if (FightFlg) {
                KyviaSwitchActionPattern();
            }
            else {
                SwitchActionPattern();
            }
        }
        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 20:
    case 21:
    case 22:
    case 23:
    case 11:
    case 12:
    case 13:
    case 24:
    case 14:
        break;

    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBossKyvia04::InitWallGpStart()
{
    sceVu0FVECTOR Setpos;
    sceVu0FVECTOR Offset;
    int Num;
    Num = 0;

    Offset[2] = 30.0f;

    for (; Num < 3; Num++) {
        ClearVector(Offset);
        sceVu0AddVector(Setpos, CoreAppearPos[Num], Offset);

        CoreAppGp[Num] = new ccParticleGenerator(&KyviaGenerator[10], &KyviaGeneratorForceField[16], 0, 0, 0);
        sceVu0CopyVector(CoreAppGp[Num]->pos, Setpos);
        CoreAppGp[Num]->SetDistSW(0);

        startParticleGenerator(CoreAppGp[Num]);

        CoreAppGp2[Num] = new ccParticleGenerator(&KyviaGenerator[9], &KyviaGeneratorForceField[15], &KyviaGeneratorForceField[17], 0, 0);
        sceVu0CopyVector(CoreAppGp2[Num]->pos, Setpos);
        CoreAppGp2[Num]->SetDistSW(0);

        startParticleGenerator(CoreAppGp2[Num]);

        WallGp[Num] = 0;
        WallGp2[Num] = 0;
        Offset[2] = -50.0f;

        sceVu0AddVector(Setpos, WallPos[Num], Offset);
        WallGp[Num] = new ccParticleGenerator(&KyviaGenerator[11], &KyviaGeneratorForceField[18], &KyviaGeneratorForceField[6], 0, 0);
        sceVu0CopyVector(WallGp[Num]->pos, WallPos[Num]);
        sceVu0CopyVector(WallGp[Num]->pos2, WallPos2[Num]);
        WallGp[Num]->SetDistSW(0);

        startParticleGenerator(WallGp[Num]);

        Offset[2] += 50.0f;
        sceVu0AddVector(Setpos, WallPos[Num], Offset);
        WallGp2[Num] = new ccParticleGenerator(&KyviaGenerator[18], &KyviaGeneratorForceField[18], &KyviaGeneratorForceField[6], 0, 0);
        WallGp2[Num]->SetDistSW(0);
        sceVu0CopyVector(WallGp2[Num]->pos, Setpos);
        sceVu0AddVector(Setpos, WallPos2[Num], Offset);
        sceVu0CopyVector(WallGp2[Num]->pos2, Setpos);

        startParticleGenerator(WallGp2[Num]);
    }

    Num = 3;

    ClearVector(Offset);
    sceVu0AddVector(Setpos, CoreAppearPos[3], Offset);

    CoreAppGp[Num] = new ccParticleGenerator(&KyviaGenerator[23], &KyviaGeneratorForceField[16], 0, 0, 0);
    sceVu0CopyVector(CoreAppGp[Num]->pos, Setpos);
    CoreAppGp[Num]->SetDistSW(0);

    startParticleGenerator(CoreAppGp[Num]);

    CoreAppGp2[Num] = new ccParticleGenerator(&KyviaGenerator[24], &KyviaGeneratorForceField[20], &KyviaGeneratorForceField[7], &KyviaGeneratorForceField[17], 0);
    sceVu0CopyVector(CoreAppGp2[Num]->pos, Setpos);
    CoreAppGp2[Num]->SetDistSW(0);

    startParticleGenerator(CoreAppGp2[Num]);

    sceVu0AddVector(Setpos, CoreAppearPos[3], Offset);
    WallGp[Num] = new ccParticleGenerator(&KyviaGenerator[25], &MissileSmokeForceField[17], 0, 0, 0);
    sceVu0CopyVector(WallGp[Num]->pos, Setpos);

    WallGp[Num]->SetDistSW(0);

    startParticleGenerator(WallGp[Num]);

    Offset[2] = 100.0f;
    sceVu0AddVector(Setpos, CoreAppearPos[3], Offset);
    WallGp2[Num] = new ccParticleGenerator(&KyviaGenerator[26], &KyviaGeneratorForceField[20], &KyviaGeneratorForceField[7], &KyviaGeneratorForceField[9], 0);
    WallGp2[Num]->SetDistSW(0);
    sceVu0CopyVector(WallGp2[Num]->pos, Setpos);
    sceVu0AddVector(Setpos, WallPos2[Num], Offset);
    sceVu0CopyVector(WallGp2[Num]->pos2, Setpos);

    startParticleGenerator(WallGp2[Num]);

    for (Num = 1; Num < 4; Num++) {
        if (WallGp[Num]) {
            WallGp[Num]->pauseFlag = 1;
        }
        if (WallGp2[Num]) {
            WallGp2[Num]->pauseFlag = 1;
        }
        SetPause(CoreAppGp[Num], 1);
        SetPause(CoreAppGp2[Num], 1);
    }

    WallGpFlg = 0;
}

void ccBossKyvia04::DeadCheck()
{
    if (FightFlg && LiveFlg) {
        if (!RebirthFlg) {
            if (SlaveCore->GetDeadCount() == 4 && SlaveCore->DeadFlg) {
                if (actNum != 24) {
                    ChangeAction(24, 0, 4);
                }
            }
        }
        // (a server's boss: dead when the server says so, its action 14. Until its new core comes
        // after the rebirth, the one here is the old one, still at 0 HP)
        else if (PC_BossFollows(this) ? actNum == 14 : SlaveCore->HP == 0) {
            if (!checkPartyAnnihilation() && !compulsionGameOver) {
                ccClearSpcCondition();
                ChangeAction(14, 2, 4);
                LiveFlg = 0;
            }
        }
    }
}

// Final form: core flags first, then cycles five attacks
void ccBossKyvia04::KyviaSwitchActionPattern()
{
    signed short KyviaAct;

    KyviaAct = SlaveCore->kAtkFlg;

    if (KyviaAct == 2) {
        CheckDmgSmokeEff();
    }
    else if (KyviaAct == 1) {
        if (!RebirthFlg) {
            ChangeAction(1, 0, 4);
            SlaveCore->SetAtkFlag(3);
        }
        else {
            ChangeAction(1, 0, 4);
            SlaveCore->SetAtkFlag(3);
        }
    }
    else if (KyviaAct == 3) {
        SlaveCore->SetAtkFlag(2);
    }
    else if (SlaveCore->kDmgFlg == 4) {
        if (actNum != 2 && actNum != 1) {
            ChangeAction(2, 0, 4);
        }
        SlaveCore->kDmgFlg = 0;
        SlaveCore->ChangeAction(0, 0, 4);
    }

    if (KyviaAct == 2) {
        // The last attack waits for the menu with the player held
        if (DiscLV == DiscMaxLV && AtkPatMode == 5) {
            LockPlayer(0);
            if (ccMenu->CheckMenuType() != -1) {
                return;
            }
        }

        CinemaFlg = 1;
        switch (AtkPatMode) {
        case 1:
            AtkPatMode++;
            if (!RebirthFlg) {
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x32);
                }
                ChangeAction(6, 0, 4);
                ThunderType = 0;
            }
            else {
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x2B);
                }
                ChangeAction(20, 0, 4);
            }
            break;
        case 2:
            AtkPatMode++;
            if (!RebirthFlg) {
                AtkPatMode = 1;
            }
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(0x3F);
            }
            ChangeAction(23, 0, 4);
            break;
        case 3:
            AtkPatMode++;
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(0x34);
            }
            ChangeAction(4, 0, 4);
            break;
        case 4:
            AtkPatMode++;
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(0x3E);
            }
            ChangeAction(21, 0, 4);
            break;
        case 5:
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(0x37);
            }
            ChangeAction(22, 0, 4);
            AtkPatMode = 1;
            break;
        }
        SlaveCore->kAtkFlg = 0;
    }
}

// Final-form start, also used after the rebirth
void ccBossKyvia04::KyviaExStart()
{
    if (!RebirthFlg) {
        FightFlg = 1;
        SlaveCore->SetCoreBaseParam(5, -1);
        EntrySlave(0, 1);
        SlaveCore->kAtkFlg = 0;
        SlaveCore->kDmgFlg = 0;
        MaxHP = SlaveCore->maxHP;
        SwitchHp = MaxHP / 5;
        actAnmTbl = Kyvia04AnmTbl_EX;
    }
    else {
        SlaveCore->SetCoreBaseParam(5, -1);
        EntrySlave(0, 1);
        MaxHP = SlaveCore->maxHP;
        SwitchHp = MaxHP / 5;
        ChangeAction(0, 0, 4);
    }
}

void ccBossKyvia04::SwitchActionPattern()
{
    SwitchDeadCheck();

    if (SlaveCore->kAtkFlg == 2) {
        if (!SlaveCore->CoreState) {
            CinemaFlg = 1;

            switch (AtkPatMode) {
            case 1:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x2C);
                    }
                    ChangeAction(3, 0, 4);
                    break;

                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x2C);
                    }
                    ChangeAction(3, 0, 4);
                    break;

                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x2A);
                    }
                    ChangeAction(20, 0, 4);
                    break;

                case 4:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x2A);
                    }
                    ChangeAction(20, 0, 4);
                    break;
                }

                AtkPatMode++;
                break;
            case 2:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x32);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 0;
                    break;

                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x32);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 1;
                    break;

                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x32);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 2;
                    break;
                case 4:
                    break;
                }

                AtkPatMode++;
                break;
            case 3:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x32);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 0;
                    break;

                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x2A);
                    }
                    ChangeAction(20, 0, 4);
                    break;

                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x3E);
                    }
                    ChangeAction(21, 0, 4);
                    break;
                case 4:
                    break;
                }

                AtkPatMode = 1;

                break;
            case 4:
                ChangeAction(20, 0, 4);
                AtkPatMode = 2;
                break;
            }
            SlaveCore->kAtkFlg = 0;
        }
    }
}

void ccBossKyvia04::SwitchDeadCheck()
{
    if (SlaveCore->kAtkFlg == 2) {
        CheckDmgSmokeEff();
    }
    else if (SlaveCore->kAtkFlg == 1) {
        ChangeAction(1, 0, 4);
        SlaveCore->SetAtkFlag(3);
    }
    else if (SlaveCore->kAtkFlg == 3) {
        SlaveCore->SetAtkFlag(2);
    }
    else if (SlaveCore->kDmgFlg == 4) {
        if (actNum != 2 && actNum != 1) {
            ChangeAction(2, 0, 4);
        }
        SlaveCore->kDmgFlg = 0;
    }
}

// Next core at each core point; final form after the last
void ccBossKyvia04::CheckDiscMove()
{
    int flg;

    ((ccChar*)plw.pw)->GetPos(DiscPos);
    if (StFlg == 1) {
        if (!PC_BossFollows(this)) // (whoever reaches the point: the server's hint 12, PC_Kyvia04Hint)
            if (CheckCorePoint()) {
                CorePointFlg = 1;
            }
        if (CorePointFlg) {
            WaitDiscCount++;
            if (WaitDiscCount == 1) {
                ChangeAction(0, 0, 4);
                scFadeDef->EntryFlash3(10, 5, 10, 0x80FFFFFF);
                LockPlayer(0);
                if (DiscLV > CoreLvCount) {
                    CoreAppGp[CoreLvCount]->ParticleKill();
                    CoreAppGp2[CoreLvCount]->ParticleKill();
                    CoreAppGp[CoreLvCount] = 0;
                    CoreAppGp2[CoreLvCount] = 0;
                }
            }

            if (WaitDiscCount == 20) {
                TogetherCharPos(CoreAppearPos[DiscLV - 1], 0);
            }

            if (DiscMaxLV > CoreLvCount + 1) {
                if (WaitDiscCount == 30) {
                    StFlg = 0;
                    CorePointFlg = 0;
                    WaitDiscCount = 0;
                    if (!PC_BossFollows(this)) // (the server's core: PC_KyviaLeaf 1, PC_Kyvia04Enter)
                        EntrySlave(0, 1);
                    MaxHP = SlaveCore->maxHP;
                    SwitchHp = MaxHP / 5;
                    UnlockPlayer();
                    SwitchGateOFF(DiscLV);
                }
            }
            else {
                flg = KyviaScene();
                if (flg) {
                    StFlg = 0;
                    CorePointFlg = 0;
                    WaitDiscCount = 0;
                    if (!PC_BossFollows(this)) // (with the server's core: PC_Kyvia04Enter)
                        KyviaExStart();
                    UnlockPlayer();
                }
            }
        }
    }
    else if (PC_KyviaCoreDown(SlaveCore, DiscLV) && DiscLV < DiscMaxLV) {
        WaitDiscCount++;
        switch (WaitDiscCount) {
        case 1:
            SwitchGateON(DiscLV);
            StFlg = 1;
            DiscLV++;
            WaitDiscCount = 0;
            AtkPatMode = 1;
            break;
        }
    }
}

// Final-form intro; returns 1 when done
int ccBossKyvia04::KyviaScene()
{
    sceVu0FVECTOR cView;
    sceVu0FVECTOR cPos;
    sceVu0FVECTOR OffSetPos;
    sceVu0FVECTOR dummypos;

    if (WaitDiscCount % 40 == 0) {
        ccSeOn(0xE8);
        ccSeOn(0xE8);
    }
    if (WaitDiscCount == 10) {
        SwitchGateOFF(DiscLV);
    }

    if (WaitDiscCount == 30) {
        ClearVector(OffSetPos);
        ClearVector(dummypos);
        ClearVector(cView);
        ClearVector(cPos);
        OffSetPos[1] = -700.0f;
        OffSetPos[2] = 1100.0f;

        sceVu0AddVector(dummypos, dummypos, OffSetPos);
        dummypos[3] = 1.0f;

        sceVu0CopyVector(cView, dummypos);

        ClearVector(OffSetPos);
        OffSetPos[1] = -2000.0f;
        OffSetPos[2] = 100.0f;
        sceVu0AddVector(cPos, cView, OffSetPos);
        bossBlur->SetScale(1.02f);
        bossBlur->SetAbgr(ExARGB);

        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cPos, cView);
        ccSeOnNote(0xBF, 60);
    }

    if (WaitDiscCount >= 40) {
        ClearVector(OffSetPos);

        ClearVector(cPos);

        sceVu0CopyVector(cPos, bossCam->CamPos);
        if (WaitDiscCount < 155) {
            OffSetPos[1] = 5.0f;
        }
        else {
            OffSetPos[1] = 3.0f;
        }
        sceVu0AddVector(cPos, cPos, OffSetPos);
        if (bossCam->ResetFlg == 5) {
            sceVu0CopyVector(bossCam->CamPos, cPos);
        }
    }
    if (WaitDiscCount == 155) {
        ccParticleGenerator* gp;
        ClearVector(OffSetPos);
        ClearVector(dummypos);
        ClearVector(cView);
        ClearVector(cPos);
        OffSetPos[1] = -700.0f;
        OffSetPos[2] = 1100.0f;

        sceVu0AddVector(dummypos, dummypos, OffSetPos);
        dummypos[3] = 1.0f;

        gp = new ccParticleGenerator(&KyviaGenerator[27], &KyviaGeneratorForceField[7], &KyviaGeneratorForceField[25], 0, 0);
        sceVu0CopyVector(gp->pos, dummypos);
        gp->distSW = 0;

        startParticleGenerator(gp);
        ccSeOnNote(0x3F, 48);
        ccSeOnNote(0x3F, 48);

        anm->SetAnm(ccsc, "ANM_ex04act0", 0);
    }

    if (WaitDiscCount == 280) {
        bossBlur->SetAbgr(DefaultARGB);
        bossCam->SetMode(6, 0.0f, 0, 0);

        return 1;
    }

    return 0;
}

// Action 24, the final form rises again after the fifth core death
void ccBossKyvia04::KyviaRebirth()
{
    sceVu0FVECTOR gpPos;
    sceVu0FVECTOR cView;
    sceVu0FVECTOR cPos;
    sceVu0FMATRIX Mat;
    ccParticleGenerator* gp;
    ccBossParamData* bp;

    switch (actProccess) {
    case 0:
        LockPlayer(0);
        EraseCmndTarget();
        actProccess++;
        RebirthCount = 0;
        break;
    case 2:
        actProccess++;
        scFadeDef->EntryFlash3(5, 5, 5, 0x80FFFFFF);
        bossBlur->SetScale(1.02f);
        bossBlur->SetAbgr(0x30808080);
        sceVu0CopyVector(gpPos, pos);
        gpPos[1] -= 700.0f;
        gpPos[2] += 1650.0f;
        anm->frameSpd = 0x80;

        gp = new ccParticleGenerator(&KyviaGenerator[28], &KyviaGeneratorForceField[6], &KyviaGeneratorForceField[26], 0, 0);
        sceVu0CopyVector(gp->pos, gpPos);
        gp->SetDistSW(0);
        startParticleGenerator(gp);
        gp = new ccParticleGenerator(&KyviaGenerator[29], &KyviaGeneratorForceField[6], &KyviaGeneratorForceField[26], 0, 0);
        sceVu0CopyVector(gp->pos, gpPos);
        gp->SetDistSW(0);
        startParticleGenerator(gp);

        bossCam->SetMode(5, 0.0f, 0, 0);
        ClearVector(cPos);
        ClearVector(cView);
        sceVu0UnitMatrix(Mat);
        cView[1] = -700.0f;
        cView[2] = 1200.0f;
        cPos[1] = -4000.0f;
        cPos[2] = 1400.0f;
        bossCam->SetFreeCamPosView(cPos, cView);
        break;
    case 30:
        if (anm->frameNow < 68) {
            if (RebirthCount % 8 == 0) {
                ccSeOnNote(0xBF, ccRand() % 10 + 0x41);
            }
        }
        if (anmStatus) {
            bossCam->SetMode(6, 0.0f, 0, 0);
            actProccess++;
            if (!PC_BossFollows(this)) // (the server's scene comes as kBossDrain)
                ccMenu->RequestStreamMenu(0x55, 0);
            bossBlur->SetScale(1.0f);
            bossBlur->SetAbgr(DefaultARGB);
            anm->frameSpd = 0x100;
        }
        break;
    case 35:
        bp = ccGetBossParam(15);
        bp->maxHP = 9999;
        if (!PC_BossFollows(this)) // (with the server's core: PC_Kyvia04Enter)
            KyviaExStart();
        SetBaseParam(bp, &param);
        actProccess++;
        break;
    case 36:
        EntryCmndTarget();
        UnlockPlayer();
        ChangeAction(0, 0, 4);
        RebirthFlg = 1;
        break;
    default:
        actProccess++;
        if (RebirthCount % 8 == 0) {
            ccSeOn3DNote(0xBF, pos, ccRand() % 10 + 0x41);
        }
        break;
    }
    RebirthCount++;
}

// The death sequence, moved out of Action; only after the rebirth
void ccBossKyvia04::DeadKyviaAction()
{
    float dmyX;
    int HPcount;

    if (RebirthFlg) {
        switch (actProccess) {
        case 0:
            LockPlayer(0);
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(0x47);
            }
            ccMenu->dummyTarget = this;
            SetCursolOff(1, ccMenu);
            HP = SlaveCore->HP;
            DeadGp = 0;
            actProccess++;
            actCount = 0;
            ccSeOn3DNote(0xC0, pos, 48);
            scFadeDef->EntryFlash3(5, 5, 5, 0x80FFFFFF);
            bossBlur->SetAbgr(0x70808080);
            bossBlur->SetScale(1.02f);
            ccSqFade(0, 0, 30, 3);
            QuakeVector[0] = 20.0f;
            QuakeVector[1] = 10.0f;
            QuakeVector[2] = 20.0f;
            break;
        case 1:
            actCount++;
            if (actCount == 60) {
                if (DmgGp[0]) {
                    DmgGp[0]->ParticleKill();
                }

                if (DmgGp[1]) {
                    DmgGp[1]->ParticleKill();
                }

                if (DmgGp[2]) {
                    DmgGp[2]->ParticleKill();
                }

                if (DmgGp[3]) {
                    DmgGp[3]->ParticleKill();
                }
            }

            if (actCount == 11) {
                TogetherCharPos(DeadSetPos, 1);
            }

            if (actCount < 11) {
                DedDmgVec[0] += 5.0f;
            }

            if (actCount >= 135) {
                DedDmgVec[0] += 1.0f;
                DedDmgVec[1] -= 0.5f;
            }

            if (1.0f < 100.0f * bossCam->GetXrot()) {
                dmyX = bossCam->Xrot / 20.0f;
                dmyX = bossCam->Xrot - dmyX;
                bossCam->Xrot = dmyX;
            }

            DeadKyviaVoice();
            DeadKyviaCam();
            DeadKyviaRipus();
            DedDmgVec[2] -= 1.0f;
            DedDmgVec[1] += 4.0f;
            bossCam->QuakeCam(QuakeVector);
            if (SlaveCore->GetHP() >= maxHP) {
                SlaveCore->HP = maxHP;
                actProccess++;
                actCount = 0;
            }
            else {
                HPcount = SlaveCore->HP + 20;
                SlaveCore->HP = HPcount;
            }

            HP = SlaveCore->HP;
            break;
        case 2:
            if (DeadGp) {
                DeadGp->ParticleKill();
            }

            DeadGp = 0;
            actProccess++;
            break;
        case 3:
            OnExit();
            UnlockPlayer();
            ccMenu->dummyTarget = 0;
            ccMenu->cursolOff = 0;
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            break;
        }
    }
}

// New smoke generator per SwitchHp of HP lost
int ccBossKyvia04::CheckDmgSmokeEff()
{
    int dmyProccess;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR DmgOffset;
    sceVu0FVECTOR dmy;
    dmyProccess = HpProccess + 1;

    if (DiscLV != DiscMaxLV) {
        return -1;
    }
    if (!RebirthFlg) {
        return -1;
    }

    if (MaxHP - SwitchHp * dmyProccess >= SlaveCore->GetHP()) {
        if (DmgGp[HpProccess]) {
            return -1;
        }
    }
    else {
        return -1;
    }

    ClearVector(DmgOffset);
    ClearVector(dmy);
    sceVu0UnitMatrix(mat);

    dmy[1] = -1100.0f;
    DmgOffset[1] = -fabs(ccRandF(300.0f));
    sceVu0RotMatrixZ(mat, mat, fabs(ccRandF(3.1415927f)));
    sceVu0ApplyMatrix(DmgOffset, mat, DmgOffset);
    DmgOffset[2] += 1200.0f;
    sceVu0AddVector(DmgOffset, DmgOffset, pos);
    sceVu0AddVector(DmgOffset, DmgOffset, dmy);
    DmgGp[HpProccess] = new ccParticleGenerator(KyviaDmgGenerator, &KyviaDmgGeneratorForceField[4], &KyviaDmgGeneratorForceField[1], 0, 0);
    sceVu0CopyVector(DmgGp[HpProccess]->pos, DmgOffset);

    startParticleGenerator(DmgGp[HpProccess]);

    HpProccess++;

    return HpProccess;
}

// Falls back to the first living party member
ccChar* ccBossKyvia04::KyviaRndTarget()
{
    ccChar* target;
    int Retake;
    int num;
    int CharFlg;
    ccChar* pc;
    int n;
    Retake = 0;
    num = 0;

    pc = cmndPcRoot;
    while (pc) {
        num++;
        pc = pc->GetCmndLink();
    }

retake:
    CharFlg = abs(ccRand() % 15);
    target = SelectTarget(CharFlg, 999999.0f);

    if (Retake > 0 && !target) {
        Retake--;
        ccInitRand();
        goto retake;
    }

    if ((Retake <= 0 && !target) || !target->HP) {
        pc = cmndPcRoot;
        for (n = 0; n < num; n++) {
            if (pc->HP > 0) {
                target = pc;
                break;
            }
            pc = pc->GetCmndLink();
        }
    }
    return target;
}

int ccBossKyvia04::CheckCorePoint()
{
    if (DiscLV >= CoreLvCount) {
        if (250.0f > ccGetDist(DiscPos, CoreAppearPos[CoreLvCount])) {
            return 1;
        }
    }
    return 0;
}

void ccBossKyvia04::SwitchGateON(int gateNum)
{
    switch (gateNum) {
    case 1:
        ((EVENTAREAB8*)worldman->eventmap)->HitDisable(0);
        WallGp[0]->pauseFlag = 1;
        SetPause(WallGp2[0], 1);
        SetPause(WallGp[1], 0);
        SetPause(WallGp2[1], 0);
        SetPause(CoreAppGp[1], 0);
        SetPause(CoreAppGp2[1], 0);
        break;
    case 2:

        ((EVENTAREAB8*)worldman->eventmap)->HitDisable(1);
        WallGp[1]->pauseFlag = 1;
        SetPause(WallGp2[1], 1);
        SetPause(WallGp[2], 0);
        SetPause(WallGp2[2], 0);
        SetPause(CoreAppGp[2], 0);
        SetPause(CoreAppGp2[2], 0);
        break;
    case 3:

        ((EVENTAREAB8*)worldman->eventmap)->HitDisable(2);
        WallGp[2]->pauseFlag = 1;
        SetPause(WallGp2[2], 1);

        SetPause(WallGp[3], 0);
        if (WallGp2[3]) {
            WallGp2[3]->pauseFlag = 0;
        }
        CoreAppGp[3]->pauseFlag = 0;
        SetPause(CoreAppGp2[3], 0);
        break;
    }
}

void ccBossKyvia04::SwitchGateOFF(int gateNum)
{
    switch (gateNum) {
    case 2:
        ((EVENTAREAB8*)worldman->eventmap)->HitEnable(0);
        WallGp[0]->pauseFlag = 0;
        SetPause(WallGp2[0], 0);

        break;

    case 3:
        ((EVENTAREAB8*)worldman->eventmap)->HitEnable(1);
        WallGp[1]->pauseFlag = 0;
        SetPause(WallGp2[1], 0);

        WallGp[0]->ParticleKill();
        WallGp2[0]->ParticleKill();
        break;

    case 4:
        ((EVENTAREAB8*)worldman->eventmap)->HitEnable(2);
        WallGp[2]->pauseFlag = 0;
        SetPause(WallGp2[2], 0);

        WallGp[1]->ParticleKill();
        WallGp2[1]->ParticleKill();

        WallGp[3]->ParticleKill();
        if (WallGp2[3]) {
            WallGp2[3]->ParticleKill();
        }
        break;
    }
}

// Moves each party member to a random point around Pos
void ccBossKyvia04::TogetherCharPos(float* Pos, int ExFlg)
{
    ccChar* ch;
    sceVu0FVECTOR Offset;
    sceVu0FVECTOR TogetPos;
    sceVu0FVECTOR TempPos;
    sceVu0FMATRIX Mat;
    float rot;
    int i;
    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);
        if (ccCheckTarget(ch)) {
            ClearVector(Offset);
            sceVu0UnitMatrix(Mat);
            rot = ccRandF(3.1415927f);
            if (ExFlg == 0) {
                Offset[1] = -150.0f;
            }
            else if (ExFlg == 1) {
                Offset[1] = 15.0f;
            }
            else if (ExFlg == 2) {
                Offset[1] = 15.0f;
            }

            sceVu0CopyVector(TempPos, ch->pos);

            Pos[2] = TempPos[2];

            sceVu0RotMatrixZ(Mat, Mat, rot);
            sceVu0ApplyMatrix(Offset, Mat, Offset);
            sceVu0AddVector(TogetPos, Offset, Pos);

            sceVu0CopyVector(ch->pos, TogetPos);
        }
    }
}

int ccBossKyvia04::KyviaMagicDamage(float* pos)
{
    ccChar* ch;
    int i;
    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);
        if (ccCheckTarget(ch)) {
            if (ch->HP > 0) {
                // The core supplies the attack even when the disc casts it.
                ccBossSkillDamage(CORE_THIS, ch, 0x26);
            }
        }
    }

    return 1;
}

// Magical ball callback; n: 0/1 hit, 2 end
int ccBossKyvia04::KyviaMagicalBallDamage(float* pos, int atkFlg)
{
    if (atkFlg == 0) {
        ccBossSkillDamage(CORE_THIS, pos, 0x4A);
    }

    else if (atkFlg == 1) {
        ccBossSkillDamage(CORE_THIS, pos, 0x4B);
    }
    else if (atkFlg == 2) {
        KYVIATHIS->actProccess++;

        CORE_THIS->SetCoreState(7);
        KYVIATHIS->bossCam->SetMode(4, 0.0f, 0, 0);
        return 1;
    }

    return 0;
}

static inline int HellDamageOf(ccChar* ch, ccChar* target)
{
    int damage = ch->HP;

    if (ch == target) {
        damage = damage * 0.8;
    }
    else {
        damage = damage * 0.4;
    }

    if (damage <= 400) {
        damage = 400;
    }

    return damage;
}

void ccBossKyvia04::Kyvia_HellE_Damage(ccChar* target)
{
    ccChar* ch;
    int Damage;
    int i;

    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);
        if (ccCheckTarget(ch) && ch->HP > 0) {
            Damage = HellDamageOf(ch, target);
            ch->EntryAffect(KYVIATHIS, 1, Damage, 0, 0);
        }
    }

    KYVIATHIS->actProccess = 5;
}

// Scatters the six beam points around the disc
void ccBossKyvia04::SetBPos()
{
    sceVu0CopyVector(LPoint[0], DiscPos);
    sceVu0CopyVector(LPoint[1], DiscPos);
    sceVu0CopyVector(LPoint[2], DiscPos);
    sceVu0CopyVector(LPoint[3], DiscPos);
    sceVu0CopyVector(LPoint[4], DiscPos);
    sceVu0CopyVector(LPoint[5], DiscPos);

    LPoint[0][0] += ccRandF(700.0f);
    LPoint[1][0] += ccRandF(650.0f);
    LPoint[2][0] += ccRandF(520.0f);

    LPoint[3][0] += ccRandF(500.0f);
    LPoint[4][0] += ccRandF(750.0f);
    LPoint[5][0] += ccRandF(650.0f);

    LPoint[0][1] += ccRandF(400.0f);
    LPoint[1][1] += ccRandF(450.0f);
    LPoint[2][1] += ccRandF(590.0f);

    LPoint[3][1] += ccRandF(300.0f);
    LPoint[4][1] += ccRandF(550.0f);
    LPoint[5][1] += ccRandF(400.0f);

    LPoint[0][2] += 300.0f + ccRandF(340.0f);
    LPoint[1][2] += 300.0f + ccRandF(350.0f);
    LPoint[2][2] += 300.0f + ccRandF(390.0f);

    LPoint[3][2] += 100.0 + fabs(ccRandF(300.0f));
    LPoint[4][2] += 100.0 + fabs(ccRandF(550.0f));
    LPoint[5][2] += 100.0 + fabs(ccRandF(400.0f));
}

void ccBossKyvia04::HandAtk()
{
    int view;
    sceVu0FVECTOR tmpPOS;
    sceVu0FMATRIX mat;
    ccChar* ch;
    int i;

    switch (actProccess) {
    case 0:
        if (!FightFlg) {
            if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                actProccess++;
                bossBlur->Enable();
                bossBlur->SetAbgr(DefaultARGB);
                LockPlayer(0);
            }
        }
        else {
            actProccess++;
            bossBlur->Enable();
            bossBlur->SetAbgr(DefaultARGB);
            LockPlayer(0);
        }
        break;
    case 1:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                actProccess++;
            }
        }
        else {
            actProccess++;
        }
        break;
    case 2:
        switch (DiscLV) {
        case 1:
            bossCam->SetMode(3, 1800.0f + ccGetDist(pos, DiscPos), 0, 0);
            break;
        case 2:
            bossCam->SetMode(3, 1800.0f + ccGetDist(pos, DiscPos), 0, 0);
            break;
        case 3:
            bossCam->SetMode(3, 1800.0f + ccGetDist(pos, DiscPos), 0, 0);
            break;
        }

        actProccess++;
        break;
    case 3:
        if (bossCam) {
            if (!bossCam->ResetFlg) {
                actProccess++;
            }
        }
        else {
            actProccess++;
        }
        break;
    case 4:
        sceVu0UnitMatrix(mat);
        ClearVector(tmpPOS);
        cameraGetPos(tesPOS, camID);
        cameraGetRot(tesDIRC, camID);
        tmpPOS[0] = 0.0f;
        tmpPOS[1] = -2900.0f;
        tmpPOS[2] = -300.0f;
        sceVu0RotMatrixZ(mat, mat, tesDIRC[2]);
        sceVu0ApplyMatrix(tmpPOS, mat, tmpPOS);
        tesDIRC[0] = 0.0f;
        tesDIRC[1] = 0.0f;
        tesDIRC[2] -= 3.1415927f;
        if (tesDIRC[2] > 3.1415927f) {
            tesDIRC[2] -= 6.2831855f;
        }

        if (tesDIRC[2] < -3.1415927f) {
            tesDIRC[2] += 6.2831855f;
        }

        sceVu0AddVector(tesPOS, tesPOS, tmpPOS);
        anmw->SetMatrix_PosRotZYX(tesPOS, tesDIRC);
        actProccess++;
        ClearVector(SndPOS_L);
        ClearVector(SndPOS_R);
        SndPOS_L[0] = -500.0f;
        SndPOS_R[0] = 500.0f;
        sceVu0ApplyMatrix(SndPOS_L, mat, SndPOS_L);
        sceVu0ApplyMatrix(SndPOS_R, mat, SndPOS_R);
        sceVu0AddVector(SndPOS_L, tesPOS, SndPOS_L);
        sceVu0AddVector(SndPOS_R, tesPOS, SndPOS_R);
        ccSeOnNote(0x28, 60);
        break;
    case 5:
        if (AFcou == AFtiming) {
            EntryAfterImageAnm(anmw, tesPOS, tesDIRC, &t);
        }

        if (DiscLV != DiscMaxLV) {
            QuakeVector[0] = 30.0f;
            QuakeVector[1] = 40.0f;
            QuakeVector[2] = 60.0f;
        }
        else {
            QuakeVector[0] = 20.0f;
            QuakeVector[1] = 30.0f;
            QuakeVector[2] = 40.0f;
        }

        if (anmw->frameNow == 20) {
            ccSeOn3DNote(0xCE, SndPOS_R, 0x44);
        }

        if (anmw->frameNow == 12) {
            ccSeOn3DNote(0xCE, SndPOS_L, 0x44);
        }

        view = anmw->AnimateForward();
        DrawParts(anmw, 0);
        if (anmw->frameNow == 48) {
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && ch->HP > 0) {
                    ccBossSkillDamage(CORE_THIS, ch, 0x2C);
                }
            }

            ccSeOn3DNote(0x38, DiscPos, 0x48);
        }

        if (bossCam) {
            bossCam->QuakeCam(QuakeVector);
        }

        if (view) {
            if (bossCam) {
                bossCam->SetMode(4, 0.0f, 0, 0);
            }

            SlaveCore->SetCoreState(7);
            anmw->SetAnm(ccsc, "ANM_ex0batc0", 0);
            actProccess++;
        }
        break;
    case 6:
        if (bossCam) {
            if (!bossCam->ResetFlg) {
                actProccess++;
                bossBlur->SetAbgr(DefaultARGB);
            }
        }
        else {
            actProccess++;
        }
        break;
    case 7:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia04::LightAtk()
{
    sceVu0FVECTOR vec;
    sceVu0FVECTOR TogetPos;
    ccChar* ch;
    int charNum;
    int Rnd;
    int i;

    switch (actProccess) {
    case 0:
        if (!FightFlg) {
            if (!SlaveCore->CoreState) {
                ClearVector(LOffset);
                ClearVector(MoveTransfer);
                sceVu0CopyVector(LOffset, pos);
                LOffset[1] -= 550.0f;
                LOffset[2] += 1350.0f;
                if (SlaveCore->GetActNum()) {
                    SlaveCore->SetCoreState(8);
                    actProccess++;
                    bossCam->SetMode(5, 0.0f, 0, 0);
                    ClearVector(Atk_vec);
                    sceVu0UnitMatrix(Atk_mat);
                    Atk_vec[1] = -550.0f;
                    Z = ccRandF(0.5f);
                    sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
                    sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
                    sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
                    bossCam->SetFreeCamPosView(Atk_vec, LOffset);
                    LockPlayer(0);
                }

                bossBlur->Enable();
                bossBlur->SetAbgr(ExARGB);
            }
        }
        else {
            ClearVector(LOffset);
            ClearVector(MoveTransfer);
            sceVu0CopyVector(LOffset, pos);
            LOffset[1] -= 800.0f;
            LOffset[2] += 1650.0f;
            actProccess++;
            bossCam->SetMode(5, 0.0f, 0, 0);
            ClearVector(Atk_vec);
            sceVu0UnitMatrix(Atk_mat);
            Atk_vec[1] = -550.0f;
            Z = ccRandF(0.2f);
            sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
            sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
            sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
            bossCam->SetFreeCamPosView(Atk_vec, LOffset);
            bossBlur->Enable();
            bossBlur->SetAbgr(ExARGB);
            ClearVector(TogetPos);
            TogetPos[0] = 17.0f;
            TogetPos[1] = -1598.0f;
            TogetPos[2] = 1000.0f;
            TogetherCharPos(TogetPos, 2);
            LockPlayer(0);
        }
        break;
    case 1:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                actProccess++;
                ClearVector(Atk_vec);
                Atk_vec[1] = -350.0f;
                QuakeVector[0] = 10.0f;
                QuakeVector[1] = 10.0f;
                QuakeVector[2] = 10.0f;
            }
        }
        else {
            actProccess++;
            ClearVector(Atk_vec);
            Atk_vec[1] = -350.0f;
            QuakeVector[0] = 10.0f;
            QuakeVector[1] = 10.0f;
            QuakeVector[2] = 30.0f;
        }
        break;
    case 2:
        actProccess++;
        gp = new ccParticleGenerator(&KyviaGenerator[0], &KyviaGeneratorForceField[0], 0, 0, 0);
        sceVu0CopyVector(gp->pos, LOffset);
        gp->distSW = 0;
        startParticleGenerator(gp);
        charNum = 0;
        for (i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ccCheckTarget(ch) && ch->HP > 0) {
                sceVu0CopyVector(LChar[charNum], ch->pos);
                charNum++;
            }
        }

        SetBPos();
        switch (3 - charNum) {
        case 1:
            Rnd = ccRand() % 2;
            if (Rnd) {
                sceVu0CopyVector(LChar[2], LChar[0]);
            }
            else {
                sceVu0CopyVector(LChar[2], LChar[1]);
            }
            break;
        case 2:
            sceVu0CopyVector(LChar[1], LChar[0]);
            sceVu0CopyVector(LChar[2], LChar[0]);
            break;
        }

        AddTime = 0.04f;
        SubBtime = 1.5 * -AddTime;
        Btime = 0.0f;
        ccSeOn3DNote(0xBF, pos, 0x3C);
        break;
    case 3: {
        float xrot = 0.35f;
        sceVu0FVECTOR TogetPos;
        ccParticleGenerator* gp;

        bossCam->QuakeCam(QuakeVector);
        if (actCount++ == 40) {
            actCount = 0;
            actProccess++;
            sceVu0RotMatrixX(Atk_mat, Atk_mat, xrot);
            ClearVector(TogetPos);
            TogetPos[0] = 17.0f;
            TogetPos[1] = -1598.0f;
            TogetPos[2] = 1000.0f;
            gp = new ccParticleGenerator(&KyviaGenerator[19], &KyviaGeneratorForceField[25], 0, 0, 0);
            sceVu0CopyVector(gp->pos, TogetPos);
            gp->distSW = 0;
            startParticleGenerator(gp);
        }
        break;
    }
    case 4: {
        float Len;
        int ff = 2000;
        int Zmove = 450;
        sceVu0FVECTOR dmyview;
        ccParticleGenerator* gp;

        Len = ff - fabs(MoveTransfer[1]);
        if (Len > 8.0f) {
            MoveTransfer[1] += -1.0f * (Len / 4.0f);
        }

        sceVu0CopyVector(dmyview, LOffset);
        dmyview[2] -= Zmove;
        sceVu0ApplyMatrix(vec, Atk_mat, MoveTransfer);
        sceVu0AddVector(vec, vec, Atk_vec);
        sceVu0AddVector(vec, LOffset, vec);
        bossCam->SetFreeCamPosView(vec, dmyview);
        if (actCount++ == 30) {
            actProccess++;
            gp = new ccParticleGenerator(&KyviaGenerator[7], &KyviaGeneratorForceField[10], &KyviaGeneratorForceField[11], 0, 0);
            sceVu0CopyVector(gp->pos, LOffset);
            gp->distSW = 0;
            startParticleGenerator(gp);
            ccSeOn3DNote(0xC0, pos, 0x3C);
            ccSeOn3DNote(0x3D, pos, 0x30);
            for (i = 0; i < std::ssize(Bgp); i++) {
                Bgp[i] = 0;
                Bgp2[i] = 0;
                sceVu0CopyVector(LBpos[i], LOffset);
                sceVu0CopyVector(LBposSub[i], LOffset);
                Bgp[i] = new ccParticleGenerator(&KyviaGenerator[5], &KyviaGeneratorForceField[1], 0, 0, 0);
                Bgp[i]->SyncPos(LBpos[i]);
                Bgp[i]->SetDistSW(0);
                startParticleGenerator(Bgp[i]);
                Bgp2[i] = new ccParticleGenerator(&KyviaGenerator[5], &KyviaGeneratorForceField[8], 0, 0, 0);
                Bgp2[i]->SyncPos(LBposSub[i]);
                Bgp2[i]->SetDistSW(0);
                startParticleGenerator(Bgp2[i]);
                actCount = 0;
            }
        }
        break;
    }
    case 5:
        if (actCount++ < 10) {
            bossCam->QuakeCam(QuakeVector);
        }

        if (Btime > 1.0f) {
            timeMode++;
            if (timeMode == 3) {
                AddTime = 2.0f * AddTime;
            }

            Btime = 0.0f;
            SubBtime = 1.5 * -AddTime;
        }

        switch (timeMode) {
        case 1:
            Spline(LBpos[0], LOffset, LOffset, LPoint[0], LPoint[3], Btime, &Btime);
            Spline(LBpos[1], LOffset, LOffset, LPoint[1], LPoint[4], Btime, &Btime);
            Spline(LBpos[2], LOffset, LOffset, LPoint[2], LPoint[5], Btime, &Btime);
            if (SubBtime > 0.0f) {
                Spline(LBposSub[0], LOffset, LOffset, LPoint[0], LPoint[3], SubBtime, &Btime);
                Spline(LBposSub[1], LOffset, LOffset, LPoint[1], LPoint[4], SubBtime, &Btime);
                Spline(LBposSub[2], LOffset, LOffset, LPoint[2], LPoint[5], SubBtime, &Btime);
            }
            break;
        case 2:
            Spline(LBpos[0], LOffset, LPoint[0], LPoint[3], LChar[0], Btime, &Btime);
            Spline(LBpos[1], LOffset, LPoint[1], LPoint[4], LChar[1], Btime, &Btime);
            Spline(LBpos[2], LOffset, LPoint[2], LPoint[5], LChar[2], Btime, &Btime);
            if (SubBtime > 0.0f) {
                Spline(LBposSub[0], LOffset, LPoint[0], LPoint[3], LChar[0], SubBtime, &Btime);
                Spline(LBposSub[1], LOffset, LPoint[1], LPoint[4], LChar[1], SubBtime, &Btime);
                Spline(LBposSub[2], LOffset, LPoint[2], LPoint[5], LChar[2], SubBtime, &Btime);
            }
            break;
        case 3:
            Spline(LBpos[0], LPoint[0], LPoint[3], LChar[0], LChar[0], Btime, &Btime);
            Spline(LBpos[1], LPoint[1], LPoint[4], LChar[1], LChar[1], Btime, &Btime);
            Spline(LBpos[2], LPoint[2], LPoint[5], LChar[2], LChar[2], Btime, &Btime);
            if (SubBtime > 0.0f) {
                Spline(LBposSub[0], LPoint[0], LPoint[3], LChar[0], LChar[0], SubBtime, &Btime);
                Spline(LBposSub[1], LPoint[1], LPoint[4], LChar[1], LChar[1], SubBtime, &Btime);
                Spline(LBposSub[2], LPoint[2], LPoint[5], LChar[2], LChar[2], SubBtime, &Btime);
            }
            break;
        case 4:
            timeMode = 1;
            for (i = 0; i < std::ssize(Bgp); i++) {
                if (Bgp[i]) {
                    Bgp[i]->ParticleKill();
                }

                if (Bgp2[i]) {
                    Bgp2[i]->ParticleKill();
                }

                ch = ccPartyManager.memberChar[i];
                if (ccCheckTarget(ch) && ch->HP > 0) {
                    gp = new ccParticleGenerator(&KyviaGenerator[3], &KyviaGeneratorForceField[12], &KyviaGeneratorForceField[4], 0, 0);
                    sceVu0CopyVector(gp->pos, LBpos[i]);
                    startParticleGenerator(gp);
                }
            }

            actProccess++;
            break;
        }

        Btime += AddTime;
        SubBtime += AddTime;
        break;
    case 6:
        for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
            ch = ccPartyManager.memberChar[i];
            if (ccCheckTarget(ch) && ch->HP > 0) {
                ccBossSkillDamage(SlaveCore, ch, 0x34);
            }
        }

        actProccess++;
        actCount = 0;
        ccSeOn3DNote(0x23, pos, 0x3C);
        ccSeOn3DNote(0x38, pos, 0x3C);
        QuakeVector[0] = 10.0f;
        QuakeVector[1] = 10.0f;
        QuakeVector[2] = 100.0f;
        break;
    case 7:
        bossCam->QuakeCam(QuakeVector);
        if (actCount++ == 30) {
            actProccess++;
        }
        break;
    case 8:
        bossCam->SetMode(6, 0.0f, 0, 0);
        bossBlur->SetAbgr(DefaultARGB);
        if (!FightFlg) {
            SlaveCore->SetCoreState(7);
        }

        actProccess++;
        break;
    case 9:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia04::MegidFlame()
{
    sceVu0FVECTOR vec;

    switch (actProccess) {
    case 0:
        if (!FightFlg) {
            if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                actProccess++;
                LockPlayer(0);
            }
        }
        else {
            actProccess++;
            LockPlayer(0);
        }
        break;
    case 1:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                actProccess++;
                if (bossCam) {
                    bossCam->SetMode(3, 2500.0f, 0, 0);
                }

                bossBlur->Enable();
                bossBlur->SetAbgr(ExARGB);
            }
        }
        else {
            actProccess++;
            if (bossCam) {
                bossCam->SetMode(3, 2500.0f, 0, 0);
            }

            bossBlur->Enable();
            bossBlur->SetAbgr(ExARGB);
        }
        break;
    case 2:
        if (bossCam) {
            if (!bossCam->ResetFlg) {
                actProccess++;
            }
        }
        else {
            actProccess++;
        }
        break;
    case 3:
        if (ccMenu->CheckMenuType() == -1 && !checkPartyAnnihilation() && !compulsionGameOver) {
            ccMenu->RequestStreamMenu(0x6E, 0);
            if (bossCam) {
                bossCam->SetMode(5, 0.0f, 0, 0);
                sceVu0CopyVector(LOffset, pos);
                LOffset[1] -= 550.0f;
                LOffset[2] += 1100.0f;
                ClearVector(Atk_vec);
                sceVu0UnitMatrix(Atk_mat);
                Atk_vec[1] = -2800.0f;
                sceVu0RotMatrixZ(Atk_mat, Atk_mat, ccRandF(0.4f));
                sceVu0RotMatrixX(Atk_mat, Atk_mat, 0.2f);
                sceVu0ApplyMatrix(vec, Atk_mat, Atk_vec);
                sceVu0AddVector(vec, vec, LOffset);
                vec[3] = 1.0f;
                bossCam->SetFreeCamPosView(vec, LOffset);
            }

            actProccess++;
        }
        break;
    case 4:
        actProccess++;
        sceVu0CopyVector(SPoint, DiscPos);
        SPoint[1] += 500.0f;
        SPoint[2] += 2500.0f;
        break;
    case 5:
        actProccess++;
        ccBossEffMeteoriteMissileCreate(&DiscPos, 500.0f, 7, 0, KyviaMagicDamage, bossCam);
        ccSeOn3DNote(0x39, DiscPos, 70);
        actCount = 0;
        break;
    case 6:
        if (actCount == 5) {
            ccSeOn3DNote(0x39, DiscPos, 60);
        }

        if (actCount == 20) {
            ccSeOn3DNote(0x28, DiscPos, 60);
            ccSeOn3DNote(0x38, DiscPos, 50);
        }

        if (actCount == 40) {
            ccSeOn3DNote(0x28, DiscPos, 60);
        }

        if (actCount == 60) {
            ccSeOn3DNote(0x28, DiscPos, 60);
        }

        if (actCount++ == 100) {
            actProccess++;
            bossCam->SetMode(6, 0.0f, 0, 0);
        }
        break;
    case 7:
        if (!FightFlg) {
            SlaveCore->SetCoreState(7);
        }

        if (bossCam) {
            bossCam->SetMode(4, 0.0f, 0, 0);
        }
        actProccess++;
        break;
    case 8:
        if (bossCam) {
            if (!bossCam->ResetFlg) {
                actProccess++;
                bossBlur->SetAbgr(DefaultARGB);
            }
        }
        else {
            actProccess++;
        }
        break;
    case 9:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia04::MagicBallAtk()
{
    ccParticleGenerator* gp;
    sceVu0FVECTOR View;
    sceVu0FVECTOR dmyPos;
    float rot;
    sceVu0FMATRIX Mat;

    switch (actProccess) {
    case 0:
        if (!actCount) {
            gp = new ccParticleGenerator(&KyviaGenerator[8], &KyviaGeneratorForceField[13], 0, 0, 0);
            sceVu0CopyVector(gp->pos, DiscPos);
            startParticleGenerator(gp);
        }

        if (actCount == 20) {
            actProccess++;
            actCount = 0;
            FadeNum = scFadeDef->EntryFlash3(10, 5, 10, 0x80FFFFFF);
            LockPlayer(0);
        }

        actCount++;
        break;
    case 1:
        if (actCount == 11) {
            TogetherCharPos(CoreAppearPos[DiscLV - 1], 0);
        }

        if (actCount == 35) {
            actProccess++;
            actCount = 0;
            gp = new ccParticleGenerator(&KyviaGenerator[8], &KyviaGeneratorForceField[14], 0, 0, 0);
            sceVu0CopyVector(gp->pos, DiscPos);
            startParticleGenerator(gp);
        }

        actCount++;
        break;
    case 2:
        if (!CheckFadeOf(FadeNum)) {
            actProccess = 5;
        }
        break;
    case 5:
        if (!FightFlg) {
            if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                actProccess++;
            }
        }
        else {
            actProccess++;
        }
        break;
    case 6:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                actProccess++;
                if (bossCam) {
                    bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                }

                bossBlur->SetAbgr(0x60808080);
                ccSeOnNote(0xBF, 60);
            }
        }
        else {
            actProccess++;
            bossCam->SetMode(5, 0.0f, 0, 0);
            bossBlur->SetAbgr(0x60808080);
            sceVu0UnitMatrix(Mat);
            ClearVector(View);
            dmyPos[2] = 800.0f;
            dmyPos[1] = -4500.0f;
            rot = ccRandF(0.15f);
            sceVu0CopyVector(View, SlaveCore->pos);
            sceVu0RotMatrixZ(Mat, Mat, rot);
            sceVu0ApplyMatrix(dmyPos, Mat, dmyPos);
            sceVu0AddVector(dmyPos, dmyPos, View);
            ccSeOnNote(0xBF, 60);
            bossCam->SetFreeCamPosView(dmyPos, View);
        }
        break;
    case 7:
        if (!FightFlg) {
            if (!bossCam->ResetFlg) {
                actProccess++;
                ccBossEffMagicalBallCreate(40.0f, DiscPos, bossBlur, KyviaMagicalBallDamage);
            }
        }
        else {
            actProccess++;
            ccBossEffMagicalBallCreate(40.0f, DiscPos, bossBlur, KyviaMagicalBallDamage);
            QuakeVector[0] = 10.0f;
            QuakeVector[1] = 10.0f;
            QuakeVector[2] = 10.0f;
        }
        break;
    case 8:
        actCount++;
        if (FightFlg && actCount > 35) {
            bossCam->QuakeCam(QuakeVector);
        }
        break;
    case 9:
        if (!FightFlg) {
            if (!bossCam->ResetFlg) {
                actProccess++;
                bossBlur->SetAbgr(DefaultARGB);
            }
        }
        else {
            actProccess++;
            bossBlur->SetAbgr(DefaultARGB);
        }
        break;
    case 10:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            bossCam->SetMode(6, 0.0f, 0, 0);
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia04::ThunderboltAtk()
{
    switch (actProccess) {
    case 0:
        if (!FightFlg) {
            if (SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                StageID = BeginStageEffect(0x64000000, 15, 15, 0x7E15);
                actProccess++;
                LockPlayer(0);
            }
        }
        else {
            StageID = BeginStageEffect(0x64000000, 15, 15, 0x7E15);
            actProccess++;
            LockPlayer(0);
        }

        QuakeVector[0] = 30.0f;
        QuakeVector[1] = 30.0f;
        QuakeVector[2] = 20.0f;
        Sdat.RndPoint[0] = 10.0f;
        Sdat.RndPoint[1] = 10.0f;
        Sdat.RndPoint[2] = 10.0f;
        Sdat.RndPoint[3] = 0.5f;
        Sdat.DefaultAngle = 0.5f;
        Sdat.RandAngle = 0.9f;
        Sdat.DefaultScale = 2;
        Sdat.RandScale = 3;
        Sdat.Mode = 1;
        Sdat.EFF_SW = 0;
        switch (ThunderType) {
        case 0:
            ThunderTime = 90;
            dat.RndPoint[0] = 0.0f;
            dat.RndPoint[1] = 0.0f;
            dat.RndPoint[2] = 50.0f;
            dat.RndPoint[3] = 0.8f;
            dat.DefaultAngle = 0.0f;
            dat.RandAngle = 3.1415927f;
            dat.DefaultScale = 1;
            dat.RandScale = 4;
            dat.Mode = 1;
            dat.EFF_SW = 0;
            T_NUM = 4;
            T_Range = 500;
            break;
        case 1:
            ThunderTime = 90;
            dat.RndPoint[0] = 100.0f;
            dat.RndPoint[1] = 100.0f;
            dat.RndPoint[2] = 50.0f;
            dat.RndPoint[3] = 0.2f;
            dat.DefaultAngle = 0.0f;
            dat.RandAngle = 3.1415927f;
            dat.DefaultScale = 2;
            dat.RandScale = 5;
            dat.Mode = 1;
            dat.EFF_SW = 1;
            T_NUM = 10;
            T_Range = 400;
            break;
        case 2:
            ThunderTime = 120;
            dat.RndPoint[0] = 50.0f;
            dat.RndPoint[1] = 50.0f;
            dat.RndPoint[2] = 50.0f;
            dat.RndPoint[3] = 1.0f;
            dat.DefaultAngle = 0.0f;
            dat.RandAngle = 3.1415927f;
            dat.DefaultScale = 3;
            dat.RandScale = 10;
            dat.Mode = 1;
            dat.EFF_SW = 1;
            T_NUM = 15;
            T_Range = 350;
            break;
        }
        break;
    case 1:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                sceVu0FVECTOR Lpos;
                sceVu0FVECTOR Lrot;
                sceVu0FMATRIX mat;

                sceVu0UnitMatrix(mat);
                ClearVector(Lpos);
                ClearVector(Lrot);
                if (ThunderType == 2) {
                    actProccess = 50;
                    bossCam->SetMode(5, 0.0f, 0, 0);
                    Lpos[1] = 3500.0f;
                    cameraGetRot(Lrot, camID);
                    sceVu0RotMatrixX(mat, mat, 0.6f);
                    sceVu0RotMatrixZ(mat, mat, Lrot[2]);
                    sceVu0ApplyMatrix(Lpos, mat, Lpos);
                    sceVu0AddVector(Lpos, DiscPos, Lpos);
                    bossCam->SetFreeCamPosView(Lpos, DiscPos);
                    actCount = 0;
                }
                else {
                    actProccess = 2;
                    switch (DiscLV) {
                    case 1:
                        bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 1800.0f, 0, 0);
                        break;
                    case 2:
                        bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                        break;
                    case 3:
                        bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                        break;
                    }
                }
            }
        }
        else {
            sceVu0FVECTOR Lpos;
            sceVu0FVECTOR Lrot;
            sceVu0FMATRIX mat;

            sceVu0UnitMatrix(mat);
            ClearVector(Lpos);
            ClearVector(Lrot);
            if (ThunderType == 2) {
                actProccess = 50;
                bossCam->SetMode(5, 0.0f, 0, 0);
                Lpos[1] = 3500.0f;
                cameraGetRot(Lrot, camID);
                sceVu0RotMatrixX(mat, mat, 0.6f);
                sceVu0RotMatrixZ(mat, mat, Lrot[2]);
                sceVu0ApplyMatrix(Lpos, mat, Lpos);
                sceVu0AddVector(Lpos, DiscPos, Lpos);
                bossCam->SetFreeCamPosView(Lpos, DiscPos);
                actCount = 0;
            }
            else {
                actProccess = 2;
                switch (DiscLV) {
                case 1:
                    bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                    break;
                case 2:
                    bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                    break;
                case 4:
                    bossCam->SetMode(3, ccGetDist(pos, DiscPos) + 2000.0f, 0, 0);
                    break;
                }
            }
        }
        break;
    case 50: {
        sceVu0FVECTOR Ltemp;
        sceVu0FVECTOR Ltview;
        sceVu0FVECTOR Lpos;
        sceVu0FVECTOR Lrot;
        sceVu0FVECTOR dmy;
        sceVu0FMATRIX mat;

        cameraGetPos(Ltemp, camID);
        cameraGetView(Ltview, camID);
        sceVu0UnitMatrix(mat);
        ClearVector(Lpos);
        ClearVector(Lrot);
        ClearVector(dmy);
        cameraGetRot(Lrot, camID);
        Lpos[1] = -8.0f;
        Lpos[2] = -4.0f;
        Ltview[2] += 5.0f;
        sceVu0RotMatrixZ(mat, mat, Lrot[2]);
        sceVu0ApplyMatrix(Lpos, mat, Lpos);
        sceVu0AddVector(Ltemp, Ltemp, Lpos);
        bossCam->SetFreeCamPosView(Ltemp, Ltview);
        if (ThunderSound()) {
            ccBossEffThunderbolt* bolt;
            sceVu0FVECTOR boltvec;
            int bossNo;

            actProccess = 3;
            actCount = 0;
            ClearVector(boltvec);
            boltvec[2] = 500.0f;
            bossNo = ccBossEffThunderboltCreate(DiscPos, ThunderTime, T_Range, T_NUM, &dat);
            bolt = (ccBossEffThunderbolt*)ccGetBossEffAdrs(bossNo);
            sceVu0CopyVector(bolt->DefaultData.OffSet, boltvec);
        }
        break;
    }
    case 2: {
        ccBossEffThunderbolt* bolt;
        sceVu0FVECTOR boltvec;
        sceVu0FVECTOR boltpos;
        int bossNo;
        ccChar* ch;
        int i;
        ccParticleGenerator* Gp;

        ClearVector(boltvec);
        boltvec[2] = 500.0f;
        if (ThunderSound() && !bossCam->ResetFlg) {
            ccSeOn(0x29);
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && ch->HP > 0) {
                    ch->GetPos(boltpos);
                    ccBossEffThunderboltCreate(boltpos, ThunderTime, 50, 3, &Sdat);
                    if (ThunderType == 0) {
                        MissileSmokeGenerator[17].gLife = ThunderTime;
                        MissileSmokeGenerator[17].gRadius = 50.0f;
                        MissileSmokeGenerator[17].pGenRate = 20.0f;
                        Gp = new ccParticleGenerator(&MissileSmokeGenerator[17], &MissileSmokeForceField[9], 0, 0, 0);
                        sceVu0CopyVector(Gp->pos, boltpos);
                        if (Gp) {
                            Gp->distSW = 0;
                        }

                        startParticleGenerator(Gp);
                    }
                }
            }

            if (ThunderType == 1) {
                bossNo = ccBossEffThunderboltCreate(DiscPos, ThunderTime, T_Range, T_NUM, &dat);
                bolt = (ccBossEffThunderbolt*)ccGetBossEffAdrs(bossNo);
                sceVu0CopyVector(bolt->DefaultData.OffSet, boltvec);
            }

            actProccess = 3;
        }
        break;
    }
    case 3:
        if (ThunderType == 2) {
            if (actCount < 5) {
                QuakeVector[0] = 30.0f;
                QuakeVector[1] = 30.0f;
                QuakeVector[2] = 400.0f;
            }

            if (actCount == 10) {
                QuakeVector[0] = 10.0f;
                QuakeVector[1] = 10.0f;
                QuakeVector[2] = 200.0f;
            }

            if (actCount == 20) {
                QuakeVector[0] = 10.0f;
                QuakeVector[1] = 10.0f;
                QuakeVector[2] = 100.0f;
            }
        }

        if (actCount == 30) {
            QuakeVector[0] = 10.0f;
            QuakeVector[1] = 10.0f;
            QuakeVector[2] = 20.0f;
        }

        if (actCount == ThunderTime / 2) {
            QuakeVector[0] = 30.0f;
            QuakeVector[1] = 30.0f;
            QuakeVector[2] = 40.0f;
        }

        ThunderDmg();
        if (actCount && actCount % 5 == 0) {
            ccSeOnNote(0x46, ccRand() % 20 + 0x46);
            ccSeOn(0x5E);
        }
        bossCam->QuakeCam(QuakeVector);
        if (actCount++ == ThunderTime) {
            actProccess = 4;
            actCount = 0;
        }
        break;
    case 4:
        if (actCount++ == 30) {
            actProccess = 7;
            actCount = 0;
        }
        break;
    case 7:
        if (!FightFlg) {
            SlaveCore->SetCoreState(7);
        }

        if (ThunderType == 2) {
            if (bossCam) {
                bossCam->SetMode(6, 0.0f, 0, 0);
            }
        }
        else {
            if (bossCam) {
                bossCam->SetMode(4, 0.0f, 0, 0);
            }
        }

        actProccess++;
        EndStageEffect(StageID, 0x64000000, 35);
        break;
    case 8:
        if (bossCam) {
            if (!bossCam->ResetFlg) {
                actProccess++;
            }
        }
        else {
            actProccess++;
        }
        break;
    case 9:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

// Long flash, then the blast hits the party leader
void ccBossKyvia04::BIGMegidFlame()
{
    unsigned int abgr;
    sceVu0FVECTOR megidView;
    sceVu0FVECTOR megidPos;
    sceVu0FMATRIX megidMat;
    sceVu0FVECTOR TogetPos;
    sceVu0FVECTOR GpPos;
    ccParticleGenerator* gp;
    switch (actProccess) {
    case 10:
        LockPlayer(0);
        actProccess++;
        break;
    case 30:
        if (!checkPartyAnnihilation() && !compulsionGameOver && ccMenu->CheckMenuType() == -1) {
            if (!PC_BossFollows(this)) // (the server's scene comes as kBossDrain)
                ccMenu->RequestStreamMenu(0x6F, 0);
            actProccess++;
        }
        break;
    case 31:

        if (ccMenu->CheckMenuType() == -1) {
            actProccess++;

            scFadeDef->EntryFlash(50, 0x80FFFFFF);

            bossCam->SetMode(5, 0.0f, 0, 0);

            ClearVector(megidPos);
            ClearVector(megidView);
            sceVu0UnitMatrix(megidMat);

            megidView[1] = -700.0f;
            megidView[2] = 1200.0f;

            megidPos[1] = -4000.0f;
            megidPos[2] = 1400.0f;

            bossCam->SetFreeCamPosView(megidPos, megidView);

            bossBlur->SetAbgr(0x70808080);
            bossBlur->SetScale(1.02f);

            LockPlayer(0);

            if (FightFlg) {
                ClearVector(TogetPos);

                TogetPos[0] = 0.0f;
                TogetPos[1] = -1700.0f;
                TogetPos[2] = 1000.0f;
                TogetherCharPos(TogetPos, 0);
            }
            ccSeOnNote(0x23, 60);
            ccSeOnNote(0x38, 60);
        }
        break;
    case 32:

        actCount++;

        if (actCount == 90) {
            actProccess++;
        }
        if (actCount == 10) {
            ClearVector(GpPos);

            GpPos[1] = -700.0f;
            GpPos[2] = 1200.0f;

            gp = new ccParticleGenerator(&KyviaGenerator[20], &KyviaGeneratorForceField[22], 0, 0, 0);
            sceVu0CopyVector(gp->pos, GpPos);
            gp->distSW = 0;
            startParticleGenerator(gp);

            GpPos[1] = -400.0f;
            GpPos[2] = 1800.0f;

            gp = new ccParticleGenerator(&KyviaGenerator[21], &KyviaGeneratorForceField[22], &KyviaGeneratorForceField[26], &KyviaGeneratorForceField[27], 0);
            sceVu0CopyVector(gp->pos, GpPos);
            gp->distSW = 0;
            startParticleGenerator(gp);

            gp = new ccParticleGenerator(&KyviaGenerator[22], &KyviaGeneratorForceField[22], &KyviaGeneratorForceField[26], &KyviaGeneratorForceField[27], 0);
            sceVu0CopyVector(gp->pos, GpPos);
            gp->distSW = 0;
            startParticleGenerator(gp);

            ccBossSkillDamage(SlaveCore, ccPartyManager.GetMemberChar(0), 0x37);
        }

        break;
    case 33:

        abgr = bossBlur->GetAbgr();

        if (abgr <= DefaultARGB && anmStatus) {
            bossBlur->SetScale(1.0f);
            bossBlur->SetAbgr(DefaultARGB);
            ChangeAction(0, 1, 4);
            UnlockPlayer();
            bossCam->SetMode(6, 0.0f, 0, 0);

            if (FightFlg) {
                SlaveCore->EndFadeEX();
            }
            actProccess++;
        }

        else if (DefaultARGB < abgr) {
            abgr -= 0x1000000;
            bossBlur->SetAbgr(abgr);
        }
        break;
    default:
        actProccess++;
        break;
    }
}

// Hell's Gate: at the core point; on a target in final form
void ccBossKyvia04::HellE_Atk()
{
    switch (actProccess) {
    case 0:
        if (!FightFlg) {
            if (SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                actProccess++;
                LockPlayer(0);
            }
        }
        else {
            actProccess++;
            LockPlayer(0);
        }
        break;

    case 1:
        if (!FightFlg) {
            if (SlaveCore->CoreState == 6) {
                HeDataSet hdata;

                hdata.blur = bossBlur;
                hdata.bossCam = bossCam;
                hdata.cbFunc = Kyvia_HellE_Damage;
                hdata.target = KyviaRndTarget();
                hdata.KyviaLV = DiscLV - 1;
                HellSpecialExpressCreate(CoreAppearPos[DiscLV - 1], &hdata);

                TogetherCharPos(CoreAppearPos[DiscLV - 1], 1);

                actProccess++;
            }
        }
        else {
            sceVu0FVECTOR testpos;
            HeDataSet hdata;

            hdata.blur = bossBlur;
            hdata.bossCam = bossCam;
            hdata.cbFunc = Kyvia_HellE_Damage;
            hdata.target = KyviaRndTarget();
            sceVu0CopyVector(testpos, CoreAppearPos[DiscLV - 1]);
            hdata.KyviaLV = DiscLV - 1;
            HellSpecialExpressCreate(testpos, &hdata);

            TogetherCharPos(testpos, 0);
            actProccess++;
        }

        break;

    case 5:
        if (actCount++ == 60) {
            if (!FightFlg) {
                SlaveCore->SetCoreState(7);
            }
            actProccess++;
        }

        break;

    case 6:
        if (!FightFlg) {
            if (SlaveCore->FadeCheck()) {
                ChangeAction(0, 1, 4);
                UnlockPlayer();
            }
        }
        else {
            SlaveCore->EndFadeEX();
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

static inline int KyviaRndSkill()
{
    int num = 7;

    return Skill_KYVIA_VARIOUS[abs(ccRand() % num)];
}

// Five random spells at random targets
void ccBossKyvia04::Skill_Atk()
{
    sceVu0FVECTOR OffSetPos;
    sceVu0FVECTOR dummypos;
    ccParticleGenerator* gp;
    sceVu0FVECTOR View;
    sceVu0FVECTOR dmyPos;
    float rot;
    sceVu0FMATRIX Mat;
    switch (actProccess) {
    case 0:

        actProccess++;

        ClearVector(OffSetPos);
        ClearVector(dummypos);

        OffSetPos[1] = -900.0f;
        OffSetPos[2] = 1500.0f;

        sceVu0AddVector(dummypos, dummypos, OffSetPos);
        dummypos[3] = 1.0f;

        gp = new ccParticleGenerator(&MissileSmokeGenerator[29], &MissileSmokeForceField[10], &MissileSmokeForceField[21], 0, 0);
        sceVu0CopyVector(gp->pos, dummypos);
        gp->distSW = 0;
        startParticleGenerator(gp);

        LockPlayer(0);

        bossCam->SetMode(5, 0.0f, 0, 0);

        sceVu0UnitMatrix(Mat);
        ClearVector(View);
        dmyPos[2] = 800.0f;
        dmyPos[1] = -4500.0f;
        rot = ccRandF(0.15f);

        sceVu0CopyVector(View, SlaveCore->pos);

        sceVu0RotMatrixZ(Mat, Mat, rot);
        sceVu0ApplyMatrix(dmyPos, Mat, dmyPos);
        sceVu0AddVector(dmyPos, dmyPos, View);

        bossCam->SetFreeCamPosView(dmyPos, View);

        break;
    case 1:

        actCount++;

        if (actCount == 3) {
            targetChar = KyviaRndTarget();
            ccItemSkillRequest(SlaveCore, targetChar, KyviaRndSkill(), 0);
        }
        if (actCount == 10) {
            targetChar = KyviaRndTarget();
            ccItemSkillRequest(SlaveCore, targetChar, KyviaRndSkill(), 0);
        }
        if (actCount == 20) {
            targetChar = KyviaRndTarget();
            ccItemSkillRequest(SlaveCore, targetChar, KyviaRndSkill(), 0);
        }
        if (actCount == 40) {
            targetChar = KyviaRndTarget();
            ccItemSkillRequest(SlaveCore, targetChar, KyviaRndSkill(), 0);
        }
        if (actCount == 50) {
            targetChar = KyviaRndTarget();
            ccItemSkillRequest(SlaveCore, targetChar, KyviaRndSkill(), 0);
        }
        if (anmStatus) {
            actProccess++;
        }
        break;
    case 2:

        bossCam->SetMode(6, 0.0f, 0, 0);
        UnlockPlayer();

        ChangeAction(0, 0, 4);

        SlaveCore->EndFadeEX();
        break;
    }
}

// Per-type strike schedule; the last lands at ThunderTime
void ccBossKyvia04::ThunderDmg()
{
    switch (ThunderType) {
    case 0:
        if (actCount == 10) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 25) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 30) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 50) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 78) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    case 1:
        if (actCount == 5) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 20) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 40) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 55) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 80) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    case 2:
        if (actCount == 25) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 50) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4D);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 75) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 80) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 90) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x4E);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    }
}

// Returns 1 when the sequence ends
unsigned char ccBossKyvia04::ThunderSound()
{
    actCount++;

    if (actCount == 10) {
        scFadeDef->EntryFlash(10, 0x50FFFFFF);
        ccSeOn(0x29);
    }
    if (actCount == 25) {
        scFadeDef->EntryFlash(2, 0x60FFFFFF);
    }
    if (actCount == 30) {
        scFadeDef->EntryFlash(10, 0x30FFFFFF);
    }
    if (actCount == 50) {
        scFadeDef->EntryFlash(6, 0x50FFFFFF);
        ccSeOn(0x29);
    }
    if (actCount == 80) {
        scFadeDef->EntryFlash(5, 0x60FFFFFF);
        actCount = 0;
        return 1;
    }

    return 0;
}

void ccBossKyvia04::Slave()
{
    int i;

    for (i = 0; i < 1; i++) {
        if (slaveNum[i]) {
            kyviaCore* slv = static_cast<kyviaCore*>(slaveCtrl[i]);
            for (int sn = 0; sn < slaveNum[i]; sn++) {
                slv->Main();
                slv++;
            }
        }
    }
}

int ccBossKyvia04::EntrySlave(int sn, int on)
{
    int ret;
    kyviaCore* slv;
    int i;
    ret = -1;

    slv = (kyviaCore*)slaveCtrl[sn];
    for (i = 0; i < slaveNum[sn]; i++) {
        if (slv->CheckExit()) {
            slv->OffExit();
            slv->Order(on);

            if (FightFlg) {
                slv->KyviaExModeOn();
                slv->SetEnterPos(CoreAppearPos[CoreLvCount]);
            }
            else {
                slv->SetEnterPos(CoreAppearPos[CoreLvCount]);
            }

            CoreLvCount++;
            ret = slv->CheckSlaveID();

            break;
        }
        slv++;
    }

    return ret;
}

static ccBossKyvia04* pc_kyvia04(ccTscb* t)
{
    ccBossKyvia04* k = ccBossKyvia04::KYVIATHIS;
    if (!k || !PC_KyviaBody || PC_KyviaBody != (ccBoss*)k || (t && t->GetPointer<ccBoss>(1) != PC_KyviaBody)) {
        return 0;
    }
    return k;
}

// What the server's Kyvia 4 decided (boss.rs `hint`): 11 its thunderbolt's strength, 12 a player
// has reached its core's next point.
void PC_Kyvia04Hint(ccTscb* t, int kind, int a)
{
    ccBossKyvia04* k = t ? pc_kyvia04(t) : 0;
    if (!k) {
        return;
    }
    if (kind == 11) {
        k->ThunderType = a;
    }
    else if (kind == 12 && a == k->CoreLvCount) {
        k->CorePointFlg = 1;
    }
}

// The server's core comes (PC_KyviaLeaf 1): its body's EntrySlave, after its last form's start
// (KyviaExStart, which the copy leaves to this: the server's core can come before the copy's
// scene ends) from the fourth point on; risen again, table 0xF's 9999 HP (KyviaRebirth).
bool PC_Kyvia04Enter()
{
    ccBossKyvia04* k = pc_kyvia04(0);
    if (!k) {
        return false;
    }
    if (k->CoreLvCount >= 3) {
        if (k->CoreLvCount >= 4) {
            ccGetBossParam(15)->maxHP = 9999;
        }
        k->FightFlg = 1;
        k->SlaveCore->SetCoreBaseParam(5, -1);
        k->SlaveCore->kAtkFlg = 0;
        k->SlaveCore->kDmgFlg = 0;
        k->actAnmTbl = Kyvia04AnmTbl_EX;
    }
    k->EntrySlave(0, 1);
    k->MaxHP = k->SlaveCore->maxHP;
    k->SwitchHp = k->MaxHP / 5;
    return true;
}

#include "pc_text.h"
#include "source/kyvia04_registry.inc"
