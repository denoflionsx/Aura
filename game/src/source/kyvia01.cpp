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
#include "source/common.h"
#include "source/bosseff.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "libvu0.h"
#include "math.h"
#include <iterator>

bool PC_BossFollows(ccBoss* b); // (mmo-server: a copy of the server's Kyvia; kyviaCore.cpp)
extern ccBoss* PC_KyviaBody;
extern kyviaCore* PC_KyviaCore;

class ccBossKyvia01 : public ccBoss {
public:
    /* 0x29350 */ ccClump* clumpx;
    /* 0x29354 */ ccClump* clumpw;
    /* 0x29358 */ ccAnm* anmw;
    /* 0x2935C */ ccAnm* DiscAnm;
    /* 0x29360 */ sceVu0FVECTOR DiscPos;
    /* 0x29370 */ signed short DiscLV;
    /* 0x29372 */ signed short DiscMaxLV;
    /* 0x29380 */ sceVu0FVECTOR CamPos;
    /* 0x29390 */ sceVu0FVECTOR dummypos;
    /* 0x293A0 */ sceVu0FVECTOR tesPOS;
    /* 0x293B0 */ sceVu0FVECTOR tesDIRC;
    /* 0x293C0 */ sceVu0FVECTOR SndPOS_L;
    /* 0x293D0 */ sceVu0FVECTOR SndPOS_R;
    /* 0x293E0 */ int AtkPatMode;
    /* 0x293F0 */ sceVu0FVECTOR LPos;
    /* 0x29400 */ sceVu0FVECTOR LOffset;
    /* 0x29410 */ sceVu0FVECTOR LPoint[6];
    /* 0x29470 */ sceVu0FVECTOR LChar[3];
    /* 0x294A0 */ sceVu0FVECTOR LBpos[3];
    /* 0x294D0 */ sceVu0FVECTOR LBposSub[3];
    /* 0x29500 */ ccParticleGenerator* gp;
    /* 0x29504 */ ccParticleGenerator* Bgp[3];
    /* 0x29510 */ ccParticleGenerator* Bgp2[3];
    /* 0x2951C */ float Btime;
    /* 0x29520 */ float AddTime;
    /* 0x29524 */ float SubBtime;
    /* 0x29528 */ int MaxHP;
    /* 0x2952C */ int SwitchHp;
    /* 0x29530 */ int HpProccess;
    /* 0x29534 */ int DmgAnmFlg;
    /* 0x29540 */ sceVu0FVECTOR DedDmgVec;
    /* 0x29550 */ ccParticleGenerator* DmgGp[4];
    /* 0x29560 */ ccParticleGenerator* DeadGp;
    /* 0x29564 */ float CamRotX;
    /* 0x29568 */ unsigned char EffCameraFlg;
    /* 0x29570 */ sceVu0FVECTOR MoveTransfer;
    /* 0x29580 */ float Z;
    /* 0x29584 */ float Y;
    /* 0x29588 */ float X;
    /* 0x29590 */ sceVu0FMATRIX Atk_mat;
    /* 0x295D0 */ sceVu0FVECTOR Atk_vec;
    /* 0x295E0 */ sceVu0FVECTOR QuakeVector;
    /* 0x295F0 */ int timeMode;
    /* 0x295F4 */ int BeamCount;
    /* 0x295F8 */ unsigned char CinemaFlg;
    /* 0x29600 */ sceVu0FVECTOR SPoint;
    /* 0x29610 */ kyviaCore* SlaveCore;
    /* 0x29620 */ ENTRYAFTERIMAGE_T t;
    /* 0x29670 */ unsigned char StFlg;
    /* 0x29674 */ int AFcou;
    /* 0x29678 */ int AFtiming;
    /* 0x2967C */ unsigned int DefaultARGB;
    /* 0x29680 */ unsigned int ExARGB;
    /* 0x29684 */ ccCoord* coord;
    /* 0x29688 */ signed short WaitDiscCount;
    /* 0x2968A */ unsigned char LiveFlg;
    /* 0x2968C */ signed short NowPoint;
    /* 0x2968E */ signed short MaxPoint;
    /* 0x29690 */ unsigned char DiscExFlg;

    static kyviaCore* CORE_THIS;

    ccBossKyvia01(int kLv);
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
    ~ccBossKyvia01();
    int EntrySlave(int sn, int on);
}; /* size 0x296a0 */

kyviaCore* ccBossKyvia01::CORE_THIS;

static const char* Kyvia01AnmTbl[15] = {
    "ANM_ex01nut0", "ANM_ex01dmg0", "ANM_ex01dmg0", "ANM_ex01atc0", "ANM_ex01atc0", "ANM_ex01atc0", 0, 0, 0, 0, 0, 0, "ANM_ex01nut0", 0, "ANM_ex01dea0",
};

static void ccThKyvia01Delete(void* bs)
{
    delete (ccBossKyvia01*)bs;
}

void ccThKyvia01(ccTscb* tscb)
{
    ccBossKyvia01* bs;
    tscb->name = "Kyvia01";

    bs = new ccBossKyvia01(1);

    SetDeleteFunc(tscb, ccThKyvia01Delete, bs);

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

ccBossKyvia01::ccBossKyvia01(int kLv)
{
    ccDummyPosChunk* dmy;
    kyviaCore* slv;
    int i;
    int n;
    SetBaseParam(ccGetBossParam(12), &param);

    StFlg = 1;
    timeMode = 1;
    bossCam = 0;
    NowPoint = 1;
    MaxPoint = 1;
    WaitDiscCount = 0;
    LiveFlg = 1;
    AtkPatMode = 1;
    DmgAnmFlg = 0;

    DiscLV = 1;
    DiscMaxLV = 1;

    DiscExFlg = 1;

    AFcou = 0;
    AFtiming = 2;
    CinemaFlg = 0;

    actAnmTbl = Kyvia01AnmTbl;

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

    ccsc = ccStream::GetCCSAdrs("x01");

    clump = 0;

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex01nut0", 0);
    ChangeAction(0, 0, 4);

    dmy = (ccDummyPosChunk*)worldman->eventmap->ccs->GetChunkAdrsF("DMY_marker01", 0);
    sceVu0CopyVector(dummypos, dmy->pos);

    sceVu0CopyVector(pos, dummypos);

    DiscAnm = ((EVENTAREAB8*)worldman->eventmap)->discAnm;
    coord = (ccCoord*)DiscAnm->GetSubstAdrsF("OBJ_dummy2_4", 0);

    InitBossCamera(450.0f, 1050.0f);
    CamRotX = 0.26f;
    bossCam->SetXrot(CamRotX);
    bossCam->SetRotXLimit(0.6f);
    bossCam->SetZrotControlFlag(1);

    anmw = new ccAnm;
    anmw->SetAnm(ccsc, "ANM_ex0batc0", 0);

    t.color = 0x525221;
    t.colorAlpha = 30.0f;
    t.colorSpd = 0.0f;
    t.maxFrame = 80.0f;
    t.transparency = 0.5f;
    t.transSpd = -0.02f;

    InitAfterImage(anmw, 40);

    InitStageEffect();

    DefaultARGB = 0x30808080;
    ExARGB = 0x60808080;

    bossBlur = &_g_bossEffManager->m_blur;
    bossBlur->Enable();
    bossBlur->SetScale(1.0f);
    bossBlur->SetAbgr(DefaultARGB);

    slaveNum[0] = 1;
    slaveCtrl[0] = new kyviaCore[1];
    slv = (kyviaCore*)slaveCtrl[0];

    SlaveCore = slv;

    CORE_THIS = SlaveCore;
    PC_KyviaBody = this;
    PC_KyviaCore = SlaveCore;

    for (i = 0; i < 1; i++) {
        slv->SetDammyBossCam(bossCam);
        slv->CoreInit(kLv);
        slv->SetMaster(this, i);
        slv->kAtkFlg = 0;
        slv++;
    }

    MaxHP = SlaveCore->maxHP;
    SwitchHp = MaxHP / 4;
    HpProccess = 0;

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 10.0f;

    for (n = 0; n < std::ssize(DmgGp); n++) {
        DmgGp[n] = 0;
    }
}

ccBossKyvia01::~ccBossKyvia01()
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

void ccBossKyvia01::Action()
{
    float dmyX;
    int Note;
    dmyX = 0.0f;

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

                LOffset[1] -= 350.0f;
                LOffset[2] += 650.0f;
                Atk_vec[1] = -800.0f;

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
            DedDmgVec[2] += 750.0f;
            DedDmgVec[1] -= 290.0f;
            DedDmgVec[0] = 10.0f;
            DeadGp = new ccParticleGenerator(&KyviaDmgGenerator[1], &KyviaDmgGeneratorForceField[2], &KyviaDmgGeneratorForceField[3], 0, 0);
            DeadGp->SyncPos(DedDmgVec);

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
            if (actCount >= 135) {
                DedDmgVec[0] += 1.0f;
                DedDmgVec[2] -= 0.15f;
            }

            if (1.0f < 100.0f * bossCam->GetXrot()) {
                dmyX = bossCam->Xrot / 20.0f;
                dmyX = bossCam->Xrot - dmyX;
                bossCam->Xrot = dmyX;
            }

            DeadKyviaVoice();

            DeadKyviaCam();

            DedDmgVec[2] -= 1.0f;
            DedDmgVec[1] += 2.0f;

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

void ccBossKyvia01::DeadKyviaVoice()
{
    if (actCount == 30) {
        ccSeOn3DNote(0xC0, pos, 60);
    }
    if (actCount == 50) {
        ccSeOn3DNote(0xC0, pos, 48);
    }
    if (actCount == 70) {
        ccSeOn3DNote(0xBF, pos, 72);
    }
    if (actCount == 90) {
        ccSeOn3DNote(0xBF, pos, 69);
    }
    if (actCount == 100) {
        ccSeOn3DNote(0xC0, pos, 69);
    }
    if (actCount == 120) {
        ccSeOn3DNote(0xBF, pos, 69);
    }
    if (actCount == 130) {
        ccSeOn3DNote(0xC0, pos, 58);
    }
    if (actCount == 150) {
        ccSeOn3DNote(0xC0, pos, 48);
    }
    if (actCount == 170) {
        ccSeOn3DNote(0xBF, pos, 72);
    }
    if (actCount == 190) {
        ccSeOn3DNote(0xBF, pos, 69);
    }
    if (actCount == 200) {
        ccSeOn3DNote(0xC0, pos, 65);
    }
    if (actCount == 220) {
        ccSeOn3DNote(0xBF, pos, 72);
    }
    if (actCount == 230) {
        ccSeOn3DNote(0xC0, pos, 61);
    }
    if (actCount == 250) {
        ccSeOn3DNote(0xC0, pos, 48);
    }
    if (actCount == 270) {
        ccSeOn3DNote(0xBF, pos, 72);
    }
    if (actCount == 290) {
        ccSeOn3DNote(0xBF, pos, 69);
    }
    if (actCount == 300) {
        ccSeOn3DNote(0xC0, pos, 72);
    }
    if (actCount == 320) {
        ccSeOn3DNote(0xBF, pos, 69);
    }
    if (actCount == 330) {
        ccSeOn3DNote(0xC0, pos, 72);
    }
}

// Two random orbit shots, then a slow rise
void ccBossKyvia01::DeadKyviaCam()
{
    if (actCount == 70) {
        bossBlur->SetAbgr(ExARGB);
        ClearVector(LOffset);
        ClearVector(MoveTransfer);
        sceVu0CopyVector(LOffset, pos);
        ClearVector(Atk_vec);
        sceVu0UnitMatrix(Atk_mat);

        LOffset[1] -= 350.0f;
        LOffset[2] += 550.0f;
        Atk_vec[1] = -800.0f;

        bossCam->SetMode(5, 0.0f, 0, 0);

        Z = -fabs(ccRandF(1.0f));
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
        LOffset[2] += 150.0f;
        Atk_vec[1] -= 1500.0f;
        Atk_vec[2] += 200.0f;

        Z = fabs(ccRandF(0.5f)) + 0.2;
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

void ccBossKyvia01::Main()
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

            Move();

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

void ccBossKyvia01::Think()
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

// Cycles three attacks when the core asks
void ccBossKyvia01::SwitchActionPattern()
{
    SwitchDeadCheck();

    if (SlaveCore->kAtkFlg == 2) {
        if (!SlaveCore->CoreState) {
            CinemaFlg = 1;
            switch (AtkPatMode) {
            case 1:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x21);
                }
                ChangeAction(3, 0, 4);
                AtkPatMode++;
                break;
            case 2:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x20);
                }
                ChangeAction(4, 0, 4);
                AtkPatMode++;
                break;
            case 3:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(0x22);
                }
                ChangeAction(5, 0, 4);
                AtkPatMode = 1;
                break;
            }
            SlaveCore->kAtkFlg = 0;
        }
    }
}

void ccBossKyvia01::SwitchDeadCheck()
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
void ccBossKyvia01::CheckDiscMove()
{
    int flg;
    sceVu0FMATRIX offMat;
    sceVu0FVECTOR offSet;
    sceVu0FVECTOR offSet2;
    sceVu0FVECTOR offPos;
    float rotZZ;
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
                ccSeOn3DNote(0x38, pos, 60);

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
            }
        }
        else {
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
                    ccSeOn3D(0xE8, pos);
                }
            }
        }
    }

    else if (SlaveCore->DeadFlg) {
        if (DiscLV < DiscMaxLV) {
            WaitDiscCount++;
            switch (WaitDiscCount) {
            case 1:

                QuakeVector[0] = 20.0f;
                QuakeVector[1] = 20.0f;
                QuakeVector[2] = 20.0f;
                ccSeOn3DNote(0x38, pos, 60);
                break;
            case 41:

                bossBlur->Enable();
                break;
            case 60:
                StFlg = 1;
                DiscLV++;
                WaitDiscCount = 0;
                ((EVENTAREAB8*)worldman->eventmap)->Move();
                bossBlur->Disable();
                break;
            default:
                if (WaitDiscCount > 40 && bossCam) {
                    bossCam->QuakeCam(QuakeVector);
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
int ccBossKyvia01::CheckDmgSmokeEff()
{
    int dmyProccess;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR DmgOffset;
    dmyProccess = HpProccess + 1;

    if (MaxHP - SwitchHp * dmyProccess >= SlaveCore->GetHP()) {
        if (DmgGp[HpProccess]) {
            return -1;
        }
    }
    else {
        return -1;
    }

    ClearVector(DmgOffset);
    sceVu0UnitMatrix(mat);

    DmgOffset[1] = -fabs(ccRandF(300.0f));
    sceVu0RotMatrixZ(mat, mat, fabs(ccRandF(3.1415927f)));
    sceVu0ApplyMatrix(DmgOffset, mat, DmgOffset);
    DmgOffset[2] += 500.0f;
    sceVu0AddVector(DmgOffset, DmgOffset, pos);
    DmgGp[HpProccess] = new ccParticleGenerator(KyviaDmgGenerator, &KyviaDmgGeneratorForceField[0], &KyviaDmgGeneratorForceField[1], 0, 0);
    sceVu0CopyVector(DmgGp[HpProccess]->pos, DmgOffset);

    startParticleGenerator(DmgGp[HpProccess]);

    HpProccess++;

    return HpProccess;
}

int ccBossKyvia01::KyviaMagicDamage(float* pos)
{
    ccChar* ch;
    int i;
    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);

        if (ccCheckTarget(ch)) {
            if (ch->HP > 0) {
                ccBossSkillDamage(CORE_THIS, ch, 0x22);
            }
        }
    }

    return 1;
}

// Scatters the six beam points around the disc
void ccBossKyvia01::SetBPos()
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

// Hit lands on frame 48
void ccBossKyvia01::HandAtk()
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
        if (bossCam) {
            bossCam->SetMode(3, 3100.0f, 0, 0);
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

        QuakeVector[0] = 20.0f;
        QuakeVector[1] = 30.0f;
        QuakeVector[2] = 40.0f;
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
                    ccBossSkillDamage(CORE_THIS, ch, 0x21);
                }
            }

            ccSeOn3DNote(0x38, DiscPos, 0x48);
            ccSeOn3D(0x28, DiscPos);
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

void ccBossKyvia01::LightAtk()
{
    sceVu0FVECTOR vec;
    ccChar* ch;
    int charNum;
    int Rnd;
    int i;
    float Len;
    ccParticleGenerator* gp;

    switch (actProccess) {
    case 0:
        if (!SlaveCore->CoreState) {
            ClearVector(LOffset);
            ClearVector(MoveTransfer);
            sceVu0CopyVector(LOffset, pos);
            LOffset[1] -= 350.0f;
            LOffset[2] += 650.0f;
            if (SlaveCore->GetActNum()) {
                SlaveCore->SetCoreState(8);
                actProccess++;
                bossCam->SetMode(5, 0.0f, 0, 0);
                ClearVector(Atk_vec);
                sceVu0UnitMatrix(Atk_mat);
                Atk_vec[1] = -350.0f;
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
            sceVu0RotMatrixX(Atk_mat, Atk_mat, 0.15f);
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
        bossCam->SetFreeCamPosView(vec, LOffset);
        if (actCount++ == 30) {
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
                ccBossSkillDamage(CORE_THIS, ch, 0x20);
            }
        }

        actProccess++;
        actCount = 0;
        ccSeOn3DNote(0x23, pos, 0x3C);
        ccSeOn3DNote(0x38, pos, 0x3C);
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

void ccBossKyvia01::MegidFlame()
{
    sceVu0FVECTOR vec;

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
                ccMenu->RequestStreamMenu(0x30, 0);
            if (bossCam) {
                bossCam->SetMode(5, 0.0f, 0, 0);
                sceVu0CopyVector(LOffset, pos);
                LOffset[1] -= 350.0f;
                LOffset[2] += 650.0f;
                ClearVector(Atk_vec);
                sceVu0UnitMatrix(Atk_mat);
                Atk_vec[1] = -2600.0f;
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

void ccBossKyvia01::Slave()
{
    for (int i = 0; i < 1; i++) {
        if (slaveNum[i]) {
            kyviaCore* slv = static_cast<kyviaCore*>(slaveCtrl[i]);
            for (int sn = 0; sn < slaveNum[i]; sn++) {
                slv->Main();
                slv++;
            }
        }
    }
}

int ccBossKyvia01::EntrySlave(int sn, int on)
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

#include "pc_text.h"
#include "source/kyvia01_registry.inc"
