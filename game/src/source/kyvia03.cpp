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
#include "source/common.h"
#include "source/bosseff.h"
#include <iterator>

bool PC_BossFollows(ccBoss* b); // (mmo-server: a copy of the server's Kyvia; kyviaCore.cpp)
extern ccBoss* PC_KyviaBody;
extern kyviaCore* PC_KyviaCore;
bool PC_KyviaCoreDown(kyviaCore* core, int stop);

class ccBossKyvia03 : public ccBoss {
public:
    /* 0x29350 */ unsigned char CinemaFlg;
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
    /* 0x293F4 */ int MegidWaitCount;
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
    /* 0x295F0 */ ccParticleGenerator* DmgGp[4];
    /* 0x29600 */ ccParticleGenerator* DeadGp;
    /* 0x29604 */ float CamRotX;
    /* 0x29608 */ unsigned char EffCameraFlg;
    /* 0x29610 */ sceVu0FVECTOR MoveTransfer;
    /* 0x29620 */ float Z;
    /* 0x29624 */ float Y;
    /* 0x29628 */ float X;
    /* 0x29630 */ sceVu0FMATRIX Atk_mat;
    /* 0x29670 */ sceVu0FVECTOR Atk_vec;
    /* 0x29680 */ sceVu0FVECTOR QuakeVector;
    /* 0x29690 */ int timeMode;
    /* 0x29694 */ int BeamCount;
    /* 0x296A0 */ sceVu0FVECTOR SPoint;
    /* 0x296B0 */ kyviaCore* SlaveCore;
    /* 0x296C0 */ ENTRYAFTERIMAGE_T t;
    /* 0x29710 */ unsigned char StFlg;
    /* 0x29714 */ int AFcou;
    /* 0x29718 */ int AFtiming;
    /* 0x2971C */ unsigned int DefaultARGB;
    /* 0x29720 */ unsigned int ExARGB;
    /* 0x29724 */ ccCoord* coord;
    /* 0x29728 */ signed short WaitDiscCount;
    /* 0x2972A */ unsigned char LiveFlg;
    /* 0x2972C */ signed short NowPoint;
    /* 0x2972E */ signed short MaxPoint;
    /* 0x29730 */ unsigned char DiscExFlg;
    /* 0x29734 */ int StageID;

    static kyviaCore* CORE_THIS;
    static ccBossKyvia03* KYVIATHIS;

    ccBossKyvia03(int kLv);
    void Action();
    void Think();
    void DeadKyviaVoice();
    void DeadKyviaCam();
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
    ~ccBossKyvia03();
    void ThunderboltAtk();
    void ThunderDmg();
    unsigned char ThunderSound();
    static int KyviaMagicalBallDamage(float* pos, int n);
    void MagicBallAtk();
    int EntrySlave(int sn, int on);
}; /* size 0x29740 */

kyviaCore* ccBossKyvia03::CORE_THIS;
ccBossKyvia03* ccBossKyvia03::KYVIATHIS;

static const char* Kyvia03AnmTbl[22] = {
    "ANM_ex03nut0", "ANM_ex03dmg0", "ANM_ex03dmg0", "ANM_ex03atc0", "ANM_ex03atc0", "ANM_ex03atc0", 0, 0, 0, 0, 0, 0, "ANM_ex03nut0", 0, "ANM_ex03dea0", 0, 0, 0, 0, 0,
    "ANM_ex03atc0", "ANM_ex03atc0",
};

static void ccThKyvia03Delete(void* bs)
{
    delete (ccBossKyvia03*)bs;
}

void ccThKyvia03(ccTscb* tscb)
{
    ccBossKyvia03* bs;
    tscb->name = "Kyvia03";

    bs = new ccBossKyvia03(3);

    SetDeleteFunc(tscb, ccThKyvia03Delete, bs);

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

ccBossKyvia03::ccBossKyvia03(int kLv)
{
    ccDummyPosChunk* dmy;
    kyviaCore* slv;
    int i;
    int n;
    SetBaseParam(ccGetBossParam(13), &param);

    StFlg = 1;
    timeMode = 1;
    bossCam = 0;
    NowPoint = 1;
    MaxPoint = 1;
    WaitDiscCount = 0;
    LiveFlg = 1;
    AtkPatMode = 1;
    DmgAnmFlg = 0;
    MegidWaitCount = 0;

    DiscLV = 1;
    DiscMaxLV = 3;

    DiscExFlg = 1;

    CinemaFlg = 0;
    AFcou = 0;
    AFtiming = 2;

    actAnmTbl = Kyvia03AnmTbl;

    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();

    ClearVector(dirc);

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 400.0f;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x03");

    clump = 0;

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex03nut0", 0);
    ChangeAction(0, 0, 4);

    dmy = (ccDummyPosChunk*)worldman->eventmap->ccs->GetChunkAdrsF("DMY_marker01", 0);
    sceVu0CopyVector(dummypos, dmy->pos);

    sceVu0CopyVector(pos, dummypos);

    DiscAnm = ((EVENTAREAB8*)worldman->eventmap)->discAnm;
    coord = (ccCoord*)DiscAnm->GetSubstAdrsF("OBJ_dummy4_4", 0);

    InitBossCamera(450.0f, 1050.0f);
    CamRotX = 0.25f;
    bossCam->SetXrot(CamRotX);
    bossCam->SetRotXLimit(0.6f);

    bossCam->SetZrotControlFlag(1);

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
        slv->SetDammyBossCam(bossCam);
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
    }
}

ccBossKyvia03::~ccBossKyvia03()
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

void ccBossKyvia03::Action()
{
    float dmyX;
    int Note;
    int unlockFlg;
    dmyX = 0.0f;
    unlockFlg = 1;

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

                LOffset[1] -= 650.0f;
                LOffset[2] += 1100.0f;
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
                if (unlockFlg) {
                    UnlockPlayer();
                }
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
            if (SlaveCore->kDmgFlg == 4) {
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
    case 11:
    case 12:
    case 13:
        break;
    case 14:

        switch (actProccess) {
        case 0:
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(-1);
            }
            LockPlayer(0);
            actProccess++;
            sceVu0CopyVector(DedDmgVec, pos);
            DedDmgVec[2] += 1250.0f;
            DedDmgVec[1] -= 720.0f;
            DedDmgVec[0] = 0.0f;
            DeadGp = new ccParticleGenerator(&KyviaDmgGenerator[1], &KyviaDmgGeneratorForceField[2], &KyviaDmgGeneratorForceField[3], 0, 0);
            DeadGp->SyncPos(DedDmgVec);
            DeadGp->SetDistSW(0);

            startParticleGenerator(DeadGp);

            actCount = 0;

            ccSeOn3DNote(0xC0, pos, 48);

            ccSqFade(0, 0, 30, 3);
            break;
        case 1:
            if (actCount++ == 60) {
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
            if (actCount < 11) {
                DedDmgVec[0] += 5.0f;
            }

            if (actCount >= 135) {
                DedDmgVec[0] += 1.0f;
                DedDmgVec[1] -= 0.5f;
                DedDmgVec[2] -= 0.55f;
            }

            if (1.0f < 100.0f * bossCam->GetXrot()) {
                dmyX = bossCam->Xrot / 20.0f;
                dmyX = bossCam->Xrot - dmyX;
                bossCam->Xrot = dmyX;
            }

            DeadKyviaVoice();

            DeadKyviaCam();

            DedDmgVec[2] -= 1.0f;
            DedDmgVec[1] += 3.0f;

            bossCam->QuakeCam(QuakeVector);

            if (anmStatus) {
                actProccess++;
                actCount = 0;
            }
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
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            break;
        }

        break;
    default:

        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBossKyvia03::DeadKyviaVoice()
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
    }
    if (actCount == 120) {
        ccSeOnNote(0xBF, 69);
    }
    if (actCount == 130) {
        ccSeOnNote(0xC0, 58);
    }
    if (actCount == 150) {
        ccSeOnNote(0xC0, 48);
    }
    if (actCount == 170) {
        ccSeOnNote(0xBF, 72);
    }
    if (actCount == 190) {
        ccSeOnNote(0xBF, 69);
    }
    if (actCount == 200) {
        ccSeOnNote(0xC0, 65);
    }
    if (actCount == 220) {
        ccSeOnNote(0xBF, 72);
    }
    if (actCount == 230) {
        ccSeOnNote(0xC0, 61);
    }
    if (actCount == 250) {
        ccSeOnNote(0xC0, 48);
    }
    if (actCount == 270) {
        ccSeOnNote(0xBF, 72);
    }
    if (actCount == 290) {
        ccSeOnNote(0xBF, 69);
    }
    if (actCount == 300) {
        ccSeOnNote(0xC0, 72);
    }
    if (actCount == 320) {
        ccSeOnNote(0xBF, 69);
    }
    if (actCount == 330) {
        ccSeOnNote(0xC0, 72);
    }
}

// Two random orbit shots, then a slow rise
void ccBossKyvia03::DeadKyviaCam()
{
    if (actCount == 60) {
        bossBlur->SetAbgr(0x50808080);
        bossBlur->SetScale(1.02f);
        ClearVector(LOffset);
        ClearVector(MoveTransfer);
        sceVu0CopyVector(LOffset, pos);
        ClearVector(Atk_vec);
        sceVu0UnitMatrix(Atk_mat);

        LOffset[1] -= 650.0f;
        LOffset[2] += 1000.0f;
        Atk_vec[1] = -900.0f;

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

        LOffset[1] -= 100.0f;
        LOffset[2] += 500.0f;
        Atk_vec[1] -= 2800.0f;
        Atk_vec[2] += 1000.0f;

        Z = -fabs(ccRandF(1.0f));
        sceVu0RotMatrixZ(Atk_mat, Atk_mat, Z);
        sceVu0ApplyMatrix(Atk_vec, Atk_mat, Atk_vec);
        sceVu0AddVector(Atk_vec, LOffset, Atk_vec);
        bossCam->SetFreeCamPosView(Atk_vec, LOffset);
    }

    if (actCount > 160) {
        Atk_vec[2] += 4.0f;
        bossCam->SetFreeCamPosView(Atk_vec, LOffset);
    }
}

void ccBossKyvia03::Main()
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
    }
}

void ccBossKyvia03::Think()
{
    AFcou++;
    if (AFcou > AFtiming) {
        AFcou = 0;
    }

    CheckDiscMove();

    switch (actNum) {
    case 0:
        SwitchActionPattern();

        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 20:
    case 21:
    case 11:
    case 12:
    case 13:
    case 14:
        break;

    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

// Last stage: passes step 3 only below 70% HP
void ccBossKyvia03::SwitchActionPattern()
{
    SwitchDeadCheck();

    if (SlaveCore->GetAtkFlag() == 2) {
        // The last stage holds the player before the final attack
        if (DiscLV == DiscMaxLV && AtkPatMode == 3) {
            if (MegidWaitCount++ == 30) {
                LockPlayer(0);
            }
            if (ccMenu->CheckMenuType() != -1) {
                return;
            }
        }

        if (!SlaveCore->CoreState) {
            CinemaFlg = 1;
            switch (AtkPatMode) {
            case 1:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x24);
                    }
                    ChangeAction(3, 0, 4);
                    break;
                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x24);
                    }
                    ChangeAction(3, 0, 4);
                    break;
                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x30);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 1;
                    break;
                }
                AtkPatMode++;
                break;
            case 2:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x24);
                    }
                    ChangeAction(3, 0, 4);
                    break;
                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x30);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 1;
                    break;
                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x25);
                    }
                    ChangeAction(4, 0, 4);
                    break;
                }
                AtkPatMode++;
                break;
            case 3:
                switch (DiscLV) {
                case 1:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x30);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 1;
                    break;
                case 2:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x30);
                    }
                    ChangeAction(6, 0, 4);
                    ThunderType = 2;
                    break;
                case 3:
                    if (_g_bossEffManager) {
                        _g_bossEffManager->OnCinemaMode(0x35);
                    }
                    ChangeAction(5, 0, 4);
                    MegidWaitCount = 0;
                    break;
                }
                if (DiscLV == 3 && SlaveCore->GetHP() < 0.7 * MaxHP) {
                    AtkPatMode++;
                }
                else {
                    AtkPatMode = 1;
                }
                break;
            case 4:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x29);
                }
                ChangeAction(20, 0, 4);
                AtkPatMode = 2;
                break;
            }
            SlaveCore->kAtkFlg = 0;
        }
    }
}

void ccBossKyvia03::SwitchDeadCheck()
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

    if (!LiveFlg) {
        if (!checkPartyAnnihilation() && !compulsionGameOver) {
            ccClearSpcCondition();

            ChangeAction(14, 2, 4);
        }
    }
}

// Core down: disc to the next stage, then a new core
void ccBossKyvia03::CheckDiscMove()
{
    int flg;

    sceVu0CopyVector(DiscPos, ((EVENTAREAB8*)worldman->eventmap)->discPrevPos);

    if (StFlg == 1) {
        flg = ((EVENTAREAB8*)worldman->eventmap)->IsMove();
        if (!flg) {
            if (WaitDiscCount == 0) {
                bossBlur->Enable();
                bossBlur->SetScale(1.05f);
                bossBlur->SetAbgr(ExARGB);

                QuakeVector[0] = 20.0f;
                QuakeVector[1] = 20.0f;
                QuakeVector[2] = 20.0f;
                ccSeOn3DNote(0x38, DiscPos, 60);

                bossCam->SetMode(6, 0.0f, 0, 0);
                bossCam->SetInitLockFlag(1);
                DiscExFlg = 1;
            }
            WaitDiscCount++;
            if (WaitDiscCount < 21) {
                if (bossCam) {
                    bossCam->QuakeCam(QuakeVector);
                }
                bossBlur->SetScale(1.03f);
            }

            if (WaitDiscCount == 21) {
                bossBlur->SetAbgr(DefaultARGB);
            }

            if (WaitDiscCount == 35) {
                bossBlur->SetScale(1.01f);
            }

            if (WaitDiscCount == 50) {
                StFlg = 0;
                WaitDiscCount = 0;
                if (!PC_BossFollows(this)) // (the server's core: PC_KyviaLeaf 1)
                    EntrySlave(0, 1);

                bossBlur->SetScale(1.0f);

                MaxHP = SlaveCore->maxHP;
                SwitchHp = MaxHP / 5;
            }
        }
        else {
            sceVu0FMATRIX offMat;
            sceVu0FVECTOR offSet;
            sceVu0FVECTOR offSet2;
            sceVu0FVECTOR offPos;
            float rotZZ;
            if (DiscExFlg) {
                bossCam->SetMode(5, 0.0f, 0, 0);
                DiscExFlg = 0;
            }

            sceVu0CopyVector(offPos, DiscPos);

            ClearVector(offSet);
            ClearVector(offSet2);
            sceVu0UnitMatrix(offMat);

            offSet[1] = 1500.0f;
            offSet[2] = 500.0f;
            offSet2[2] = 150.0f;

            rotZZ = ccGetDirc(offPos, pos);

            sceVu0RotMatrixZ(offMat, offMat, rotZZ);
            sceVu0ApplyMatrix(offSet, offMat, offSet);
            sceVu0AddVector(offSet, offSet, offPos);
            sceVu0AddVector(offSet2, offSet2, offPos);

            bossCam->SetFreeCamPosView(offSet, offSet2);

            if (actNum == 0) {
                unsigned int nowFrame;
                nowFrame = anm->GetAnmFrameNow();
                if (nowFrame == 20 || nowFrame == 60) {
                    ccSeOn3D(0xE8, DiscPos);
                }
            }
        }
    }

    // (a server's boss: its next core can come after the disc has stopped here. Until it does, the
    // last core's death isn't this stop's: PC_KyviaCoreDown)
    else if (PC_KyviaCoreDown(SlaveCore, DiscLV)) {
        if (DiscLV < DiscMaxLV) {
            WaitDiscCount++;
            switch (WaitDiscCount) {
            case 1:

                QuakeVector[0] = 20.0f;
                QuakeVector[1] = 20.0f;
                QuakeVector[2] = 20.0f;

                bossBlur->SetAbgr(ExARGB);
                LockPlayer(0);
                break;
            case 20: {
                sceVu0FMATRIX offMat;
                sceVu0FVECTOR offSet;
                sceVu0FVECTOR offSet2;
                sceVu0FVECTOR offPos;
                float rotZZ;
                if (DiscExFlg) {
                    bossCam->SetMode(5, 0.0f, 0, 0);
                    DiscExFlg = 0;
                }

                sceVu0CopyVector(offPos, DiscPos);

                ClearVector(offSet);
                ClearVector(offSet2);
                sceVu0UnitMatrix(offMat);

                offSet[1] = 1500.0f;
                offSet[2] = 500.0f;
                offSet2[2] = 150.0f;

                rotZZ = ccGetDirc(offPos, pos);

                sceVu0RotMatrixZ(offMat, offMat, rotZZ);
                sceVu0ApplyMatrix(offSet, offMat, offSet);
                sceVu0AddVector(offSet, offSet, offPos);
                sceVu0AddVector(offSet2, offSet2, offPos);

                bossCam->SetFreeCamPosView(offSet, offSet2);
                break;
            }
            case 40:

                bossBlur->SetAbgr(0x50808080);
                break;
            case 60:
                UnlockPlayer();
                StFlg = 1;
                DiscLV++;
                WaitDiscCount = 0;
                ((EVENTAREAB8*)worldman->eventmap)->Move();
                bossBlur->SetAbgr(DefaultARGB);
                ccSeOn3DNote(0x38, DiscPos, 60);

                AtkPatMode = 1;

                break;
            default:
                if (WaitDiscCount > 40) {
                    if (bossCam) {
                        bossCam->QuakeCam(QuakeVector);
                    }
                    if (WaitDiscCount % 6 == 0) {
                        ccSeOn3DNote(0x38, DiscPos, 60);
                    }
                }
                break;
            }
        }

        else if (LiveFlg) {
            LiveFlg = 0;
        }
    }
}

// New smoke generator per SwitchHp of HP lost
int ccBossKyvia03::CheckDmgSmokeEff()
{
    int dmyProccess;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR DmgOffset;
    sceVu0FVECTOR dmy;
    dmyProccess = HpProccess + 1;

    if (DiscLV != DiscMaxLV) {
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

    dmy[1] = -300.0f;
    DmgOffset[1] = -fabs(ccRandF(300.0f));
    sceVu0RotMatrixZ(mat, mat, fabs(ccRandF(3.1415927f)));
    sceVu0ApplyMatrix(DmgOffset, mat, DmgOffset);
    DmgOffset[2] += 1000.0f;
    sceVu0AddVector(DmgOffset, DmgOffset, pos);
    sceVu0AddVector(DmgOffset, DmgOffset, dmy);
    DmgGp[HpProccess] = new ccParticleGenerator(KyviaDmgGenerator, &KyviaDmgGeneratorForceField[0], &KyviaDmgGeneratorForceField[1], 0, 0);
    sceVu0CopyVector(DmgGp[HpProccess]->pos, DmgOffset);

    startParticleGenerator(DmgGp[HpProccess]);

    HpProccess++;

    return HpProccess;
}

int ccBossKyvia03::KyviaMagicDamage(float* pos)
{
    ccChar* ch;
    int i;
    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);
        if (ccCheckTarget(ch)) {
            if (ch->HP > 0) {
                ccBossSkillDamage(CORE_THIS, ch, 0x26);
            }
        }
    }

    return 1;
}

// Magical ball callback; n: 0/1 hit, 2 end, 3 shake
int ccBossKyvia03::KyviaMagicalBallDamage(float* pos, int atkFlg)
{
    if (atkFlg == 0) {
        ccBossSkillDamage(CORE_THIS, pos, 0x48);
    }

    else if (atkFlg == 1) {
        ccBossSkillDamage(CORE_THIS, pos, 0x49);
    }
    else if (atkFlg == 2) {
        KYVIATHIS->actProccess++;
        CORE_THIS->SetCoreState(7);
        KYVIATHIS->bossCam->SetMode(4, 0.0f, 0, 0);
        return 1;
    }
    else if (atkFlg == 3) {
        KYVIATHIS->QuakeVector[0] = 30.0f;
        KYVIATHIS->QuakeVector[1] = 30.0f;
        KYVIATHIS->QuakeVector[2] = 30.0f;
    }

    return 0;
}

// Scatters the six beam points around the disc
void ccBossKyvia03::SetBPos()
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

void ccBossKyvia03::HandAtk()
{
    int view;
    sceVu0FVECTOR tmpPOS;
    sceVu0FMATRIX mat;
    ccChar* ch;
    int i;

    switch (actProccess) {
    case 0:
        if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
            SlaveCore->SetCoreState(8);
            actProccess++;
            bossBlur->Enable();
            bossBlur->SetAbgr(DefaultARGB);
            LockPlayer(0);
        }
        break;
    case 1:
        if (SlaveCore->CoreState == 6) {
            actProccess++;
        }
        break;
    case 2:
        switch (DiscLV) {
        case 1:
            bossCam->SetMode(3, 6000.0f, 0, 0);
            break;
        case 2:
            bossCam->SetMode(3, 3000.0f, 0, 0);
            break;
        case 3:
            bossCam->SetMode(3, 4500.0f, 0, 0);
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
        tmpPOS[0] = -110.0f;
        tmpPOS[1] = -2200.0f;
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
        ccSeOn3DNote(0x28, pos, 60);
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
                    ccBossSkillDamage(CORE_THIS, ch, 0x4C);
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
        if (anmStatus && SlaveCore->FadeCheck()) {
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia03::LightAtk()
{
    sceVu0FVECTOR vec;
    ccChar* ch;
    int charNum;
    int Rnd;
    int i;
    float Len;
    sceVu0FVECTOR add;
    ccParticleGenerator* gp;

    switch (actProccess) {
    case 0:
        if (!SlaveCore->CoreState) {
            ClearVector(LOffset);
            ClearVector(MoveTransfer);
            sceVu0CopyVector(LOffset, pos);
            LOffset[1] -= 550.0f;
            LOffset[2] += 1300.0f;
            if (SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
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
                LockPlayer(0);
            }

            bossBlur->Enable();
            bossBlur->SetAbgr(ExARGB);
        }
        break;
    case 1:
        if (SlaveCore->CoreState == 6) {
            actProccess++;
            ClearVector(Atk_vec);
            Atk_vec[1] = -350.0f;
            QuakeVector[0] = 10.0f;
            QuakeVector[1] = 10.0f;
            QuakeVector[2] = 10.0f;
        }
        break;
    case 2:
        actProccess++;
        this->gp = new ccParticleGenerator(&KyviaGenerator[0], &KyviaGeneratorForceField[0], 0, 0, 0);
        sceVu0CopyVector(this->gp->pos, LOffset);
        startParticleGenerator(this->gp);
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
    case 3:
        bossCam->QuakeCam(QuakeVector);
        if (actCount++ == 40) {
            actCount = 0;
            actProccess++;
            sceVu0RotMatrixX(Atk_mat, Atk_mat, 0.35f);
        }
        break;
    case 4:
        Len = 2500.0 - fabs(MoveTransfer[1]);
        if (Len > 8.0f) {
            MoveTransfer[1] += -1.0f * (Len / 4.0f);
        }

        sceVu0ApplyMatrix(vec, Atk_mat, MoveTransfer);
        sceVu0AddVector(vec, vec, Atk_vec);
        sceVu0AddVector(vec, LOffset, vec);
        LOffset[2] -= 8.0f;
        Atk_vec[2] += 12.0f;
        bossCam->SetFreeCamPosView(vec, LOffset);
        if (actCount == 30) {
            ClearVector(add);
            add[2] = 180.0f;
            sceVu0AddVector(LOffset, LOffset, add);
            actProccess++;
            gp = new ccParticleGenerator(&KyviaGenerator[7], &KyviaGeneratorForceField[10], &KyviaGeneratorForceField[11], 0, 0);
            sceVu0CopyVector(gp->pos, LOffset);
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
                startParticleGenerator(Bgp[i]);
                Bgp2[i] = new ccParticleGenerator(&KyviaGenerator[5], &KyviaGeneratorForceField[8], 0, 0, 0);
                Bgp2[i]->SyncPos(LBposSub[i]);
                startParticleGenerator(Bgp2[i]);
                actCount = 0;
            }
        }

        actCount++;
        break;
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

                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && ch->HP > 0) {
                    this->gp = new ccParticleGenerator(&KyviaGenerator[3], &KyviaGeneratorForceField[12], &KyviaGeneratorForceField[4], 0, 0);
                    sceVu0CopyVector(this->gp->pos, LBpos[i]);
                    startParticleGenerator(this->gp);
                }
            }

            actProccess++;
            break;
        }

        Btime += AddTime;
        SubBtime += AddTime;
        break;
    case 6:
        for (i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ccCheckTarget(ch) && ch->HP > 0) {
                ccBossSkillDamage(CORE_THIS, ch, 0x25);
            }
        }

        actProccess++;
        actCount = 0;
        ccSeOn3DNote(0x23, pos, 0x3C);
        ccSeOn3DNote(0x38, pos, 0x3C);
        QuakeVector[0] = 20.0f;
        QuakeVector[1] = 30.0f;
        QuakeVector[2] = 45.0f;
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
        SlaveCore->SetCoreState(7);
        actProccess++;
        break;
    case 9:
        if (SlaveCore->FadeCheck()) {
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia03::MegidFlame()
{
    sceVu0FVECTOR vec;

    switch (actProccess) {
    case 0:
        LockPlayer(0);
        if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
            SlaveCore->SetCoreState(8);
            actProccess++;
        }
        break;
    case 1:
        if (SlaveCore->CoreState == 6) {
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
            if (!PC_BossFollows(this)) // (the server's scene comes as kBossDrain)
                ccMenu->RequestStreamMenu(0x6C, 0);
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
        SlaveCore->SetCoreState(7);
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
        if (SlaveCore->FadeCheck()) {
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia03::MagicBallAtk()
{
    switch (actProccess) {
    case 0:
        if (!SlaveCore->CoreState && SlaveCore->GetActNum()) {
            SlaveCore->SetCoreState(8);
            actProccess++;
            LockPlayer(0);
        }
        break;
    case 1:
        if (SlaveCore->CoreState == 6) {
            actProccess++;
            if (bossCam) {
                bossCam->SetMode(3, 5500.0f, 0, 0);
            }

            bossBlur->SetAbgr(0x60808080);
            ccSeOnNote(0xBF, 60);
        }
        break;
    case 2:
        if (!bossCam->ResetFlg) {
            actProccess++;
            ccBossEffMagicalBallCreate(40.0f, DiscPos, bossBlur, KyviaMagicalBallDamage);
            ClearVector(QuakeVector);
        }
        break;
    case 3:
        bossCam->QuakeCam(QuakeVector);
        break;
    case 4:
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
    case 5:
        if (SlaveCore->FadeCheck()) {
            ChangeAction(0, 1, 4);
            UnlockPlayer();
        }
        break;
    }
}

void ccBossKyvia03::ThunderboltAtk()
{
    switch (actProccess) {
    case 0:
        if (SlaveCore->GetActNum()) {
            LockPlayer(0);
            SlaveCore->SetCoreState(8);
            StageID = BeginStageEffect(0x64000000, 15, 15, 0x7E15);
            actProccess++;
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
                    bossCam->SetMode(3, 6000.0f, 0, 0);
                    break;
                case 2:
                    bossCam->SetMode(3, 2500.0f, 0, 0);
                    break;
                case 3:
                    bossCam->SetMode(3, 4500.0f, 0, 0);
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
                    sceVu0CopyVector(boltpos, ch->pos);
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
        SlaveCore->SetCoreState(7);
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
        if (SlaveCore->FadeCheck()) {
            UnlockPlayer();
            ChangeAction(0, 1, 4);
        }
        break;
    }
}

// Per-type strike schedule; the last lands at ThunderTime
void ccBossKyvia03::ThunderDmg()
{
    switch (ThunderType) {
    case 0:
        if (actCount == 10) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 25) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 30) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 50) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 78) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    case 1:
        if (actCount == 5) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 20) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 40) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 55) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 80) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    case 2:
        if (actCount == 25) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 50) {
            scFadeDef->EntryFlash(10, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x2F);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 75) {
            scFadeDef->EntryFlash(15, 0x30FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == 80) {
            scFadeDef->EntryFlash(10, 0x50FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
            ccSeOn(0x29);
        }
        if (actCount == 90) {
            scFadeDef->EntryFlash(5, 0x60FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOn(0x44);
            ccSeOnNote(0x27, 0x41);
        }
        if (actCount == ThunderTime) {
            scFadeDef->EntryFlash(10, 0x08FFFFFF);
            ccBossSkillDamage(CORE_THIS, pos, 0x30);
            ccSeOn(0x44);
            ccSeOnNote(0x23, 0x2D);
            ccSeOn(0x29);
            ccSeOnNote(0x38, 0x3C);
        }
        break;
    }
}

// Returns 1 when the sequence ends
unsigned char ccBossKyvia03::ThunderSound()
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

void ccBossKyvia03::Slave()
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

int ccBossKyvia03::EntrySlave(int sn, int on)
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
            slv->SetEnterPos(DiscPos);
            ret = slv->CheckSlaveID();
            break;
        }
        slv++;
    }

    return ret;
}

// What the server's Kyvia 3 decided (boss.rs `hint`): 11 its thunderbolt's strength.
void PC_Kyvia03Hint(ccTscb* t, int kind, int a)
{
    if (kind == 11 && t && PC_KyviaBody && t->GetPointer<ccBoss>(1) == PC_KyviaBody && PC_KyviaBody == (ccBoss*)ccBossKyvia03::KYVIATHIS) {
        ccBossKyvia03::KYVIATHIS->ThunderType = a;
    }
}

#include "pc_text.h"
#include "source/kyvia03_registry.inc"
