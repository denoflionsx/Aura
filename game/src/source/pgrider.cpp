// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 971 after 128
#pragma name_counter 900128 after 160
#pragma name_counter 1003 after 166
#pragma name_counter 1167 after 285
#pragma name_counter 1451 after 524
#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "stdlib.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/filelib.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/vector.h"

#define PI 3.1415927f

class ccPucciguso : public ccChar {
public:
    /* 0xE0 bit 0 */ unsigned char pauseSW : 1;
    /* 0xE0 bit 1 */ unsigned char inactiveSW : 1;
    /* 0xE0 bit 2 */ unsigned char moveFlag : 1;
    /* 0xE0 bit 3 */ unsigned char stopFlag : 1;
    /* 0xE0 bit 4 */ unsigned char runFlag : 1;
    /* 0xE0 bit 5 */ unsigned char lostHeadFlag : 1;
    /* 0xE2 */ signed short actNum;
    /* 0xE4 */ signed short actNumOld;
    /* 0xE6 */ signed short anmFlag;
    /* 0xE8 */ signed short reactCnt;
    /* 0xEA */ signed short foCnt;
    /* 0xEC */ float speed;
    /* 0xF0 */ float speedRate;
    /* 0xF4 */ float nowSpeed;
    /* 0xF8 */ float cloak;
    /* 0xFC */ int cnt;
    /* 0x100 */ int id;
    /* 0x104 */ int cycle;
    /* 0x110 */ sceVu0FVECTOR posView;
    /* 0x120 */ sceVu0FVECTOR posCam;
    /* 0x130 */ sceVu0FVECTOR posEye;
    /* 0x140 */ sceVu0FVECTOR angle;
    /* 0x150 */ sceVu0FVECTOR movePos;
    /* 0x160 */ sceVu0FVECTOR moveSpeed;
    /* 0x170 */ ccCharHit bodyHit;
    /* 0x1C0 */ ccStream* ccscPG;
    /* 0x1C4 */ ccClump* clumpPG;
    /* 0x1C8 */ ccAnm* anmPG;

    ccPucciguso(int n);
    ~ccPucciguso();
    void Main();
    int ControlMove();
    float PadLeverPower(float p);
    void AnimCtrl();
    void CollisionTest();
    void MapLoopAdjustPos();
    void CameraPosCalc();
    void CameraPosSet();
    void PawSmoke(float d, int mask);
    void DrawPG();

    void SetPos(ccChar* c)
    {
        sceVu0CopyVector(pos, c->pos);
    }

    void SetDirc(ccChar* c)
    {
        sceVu0CopyVector(dirc, c->dirc);
    }
}; /* size 0x1d0 */
#ifdef __MWERKS__
typedef char check_size_ccPucciguso[sizeof(ccPucciguso) == 0x1d0 ? 1 : -1];
#endif

static ccPucciguso* pcgs;
int pgR;
int pgDIN;

ccCharBaseParam pcgsTbl = {
    "\x83v\x83`\x83O\x83\\\x82\xC9\x8F\xE6\x82\xC1\x82\xBD\x83J\x83"
    "C\x83g",
    "cdogbod0",
    0x01000000,
    0,
    1,
    0,
    0,
    120.0f,
    120.0f,
    0,
};

static char* puccigusoCharTbl[9] = {
    "cdogbod0", "cdogbod2", "cdogbod3", "cdogbod4", "cdogbod5", "cdogbod6", "cdogbod7", "cdogbod8", "cdogbod9",
};

static const char puccigusoAnimTbl[7][21] = {
    "ANM_ctu1dgn0", "ANM_ctu1dgn1", "ANM_ctu1dgn0", "ANM_ctu1dgn1", "ANM_ctu1dgn0", "ANM_ctu1dgr0", "ANM_ctu1dgw0",
};

// Digit after "cdg" is set to the dog's color
static char puccigusoAnimTblPG[7][21] = {
    "ANM_cdg0nut0", "ANM_cdg0nut1", "ANM_cdg0nut0", "ANM_cdg0nut1", "ANM_cdg0nut0", "ANM_cdg0run0", "ANM_cdg0wal0",
};

unsigned short puccigusoAngleTbl[5] = { 0x0000, 0x6000, 0xA000, 0x7000, 0x9000 };

static void ccThPuccigusoDelete(void*);
static void ccPuccigusoExit();
static void ccPuccigusoCheckNote(ccAnmNote* note);

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

inline float* ccGetWorldPos(ccCoord* c)
{
    return c->lwMatrix[3];
}


inline void SetNoteProcess(ccAnm* a, void (*func)(ccAnmNote*))
{
    a->funcNoteProcess = func;
}

inline int FadeScreen(int t, int c0, int c1)
{
    return scFadeDef->EntryFade(t, c0, c1, 0.0f, 0.0f, 512.0f, 384.0f);
}

static inline void FadeScreen(int& fd, int t, int c0, int c1)
{
    float x;
    float y;

    y = x = 0.0f;
#pragma stale_hascall(1, 1)
    fd = scFadeDef->EntryFade(t, c0, c1, x, y, 512.0f, 384.0f);
}

// moveSpeed eases toward movePos by k a game frame; movePos becomes this frame's step.
static inline void PcEaseMove(float* movePos, float* moveSpeed, float k)
{
    float dt = PC_DtScale();

    k = PC_DampFactor(k, dt);
    moveSpeed[0] += k * (movePos[0] - moveSpeed[0]);
    moveSpeed[1] += k * (movePos[1] - moveSpeed[1]);
    movePos[0] = moveSpeed[0] * dt;
    movePos[1] = moveSpeed[1] * dt;
}

static void ccThPucciguso(ccTscb* tsm)
{
    int num;
    int cnt;
    tsm->name = "PUCCIGUSO";
    SetDeleteFunc(tsm, ccThPuccigusoDelete, 0);
    num = tsm->GetParamValue(0);


    pcgs = new ccPucciguso(num);



    cnt = 30;
    while (cnt > 0) {
        pcgs->Main();
        tsm->Breath(1);
        cnt -= PC_IsFixedTick();
    }

    while (1) {

        pcgs->Main();
        tsm->Breath(1);





        if (ccSys->pad[0].push & saveData->assignPADcancel) {

            if (pgRideFlag) {
                break;
            }
        }
    }
    ccPuccigusoExit();




    ccDeleteThread(tsm);
}

static void ccThPuccigusoDelete(void*)
{
    if (pgRideFlag) {
        ccPuccigusoExit();
    }
}

void ccPuccigusoStart(int num)
{
    ccTscb* fTscb;
    ccSpcChar* sp;
    int i;
    int fd;
    ccFileList pcgsFileList;

    if (game->area == 1) {


        if (!pgR) {



            ccMenu->forbid = 1;
            SetPanelStatus(ccMenu, 3);


            pgRideFlag = 1;
            pgR = 1;
            pgDIN = 0;


            camTypeLock = 1;





            ccPgBgmInit();


            fd = FadeScreen(10, 0, 0x80000000);
            while (scFadeDef->CheckFade(fd)) {
                ccBreathThread(1);
            }


            ccSpcSleep();


            for (i = 0; i < 5; i++) {


                sp = static_cast<ccSpcChar*>(ccSpcGetCharPtr(i));
                if (sp) {


                    if (sp->partyFlag == 1) {


                        sp->bodyHit.HitDisable();


                        sp->ClearConditionEffect();
                    }
                }
            }



            pcgsFileList.category = 11;
            pcgsFileList.name = puccigusoCharTbl[num];
            ccLoadFLAddOne(&pcgsFileList);


            fTscb = ccStartThread(ccThPucciguso, 0x31, 0x800);
            fTscb->param[0] = num;


            scFadeDef->ContinueFade(fd, 15, 0);
            while (scFadeDef->CheckFade(fd)) {
                ccBreathThread(1);
            }
            scFadeDef->DeleteFade(fd);


            camTypeLock = 0;

            ccBgmPlay(0);
        }
    }
}

static void ccPuccigusoExit()
{
    ccSpcChar* sp;
    int i;
    float angle;
    sceVu0FVECTOR p;
    sceVu0FVECTOR d;
    sceVu0FVECTOR t;
    int fd;
    ccFileList pcgsFileList;
    if (pgDIN == 0) {


        if (game->area != 1) {
            ccPgBgmEnd(1);
        }
        else {

            camTypeLock = 1;


            ccDeleteCmnd(pcgs);


            pcgs->bodyHit.HitDisable();


            FadeScreen(fd, 10, 0, 0x80000000);
            while (scFadeDef->CheckFade(fd)) {
                pcgs->Main();
                ccBreathThread(1);
            }


            sceVu0CopyVector(p, plw.pw->pos);
            sceVu0CopyVector(d, plw.pw->dirc);


            for (i = 0; i < 5; i++) {


                sp = static_cast<ccSpcChar*>(ccSpcGetCharPtr(i));
                if (sp) {


                    if (sp->partyFlag == 1) {


                        if (sp->condition.dead == 0) {
                            sp->bodyHit.HitEnable();
                        }


                        if (sp->base->id) {


                            sceVu0CopyVector(sp->dirc, d);


                            *(u_long128*)t = 0;
                            angle = DEG2RAD(RAD2DEG(d[2]) + puccigusoAngleTbl[i]);
                            t[0] += 150.0f * sinf(angle);
                            t[1] -= 150.0f * cosf(angle);
                            sceVu0AddVector(t, t, p);
                            sceVu0CopyVector(sp->pos, t);
                        }
                    }
                }
            }


            ccSpcWakeup();


            SetPanelStatus(ccMenu, 1);


            scFadeDef->ContinueFade(fd, 15, 0);
            while (scFadeDef->CheckFade(fd)) {
                ccBreathThread(1);
            }
            scFadeDef->DeleteFade(fd);


            ccMenu->forbid = 0;

            ccPgBgmEnd(0);
        }
    }
    else {
        ccPgBgmEnd(1);
    }

    i = pcgs->id;

    delete pcgs;
    pcgs = 0;



    pcgsFileList.category = 11;
    pcgsFileList.name = puccigusoCharTbl[i];
    ccFileListDeleteOne(&pcgsFileList);


    pgRideFlag = 0;
    pgR = 0;


    camTypeLock = 0;
}

ccPucciguso::ccPucciguso(int n)
{
    int aid;
    int i;

    pauseSW = 0;
    inactiveSW = 0;
    moveFlag = 0;
    stopFlag = 1;
    runFlag = 0;
    lostHeadFlag = 0;

    actNum = 2;
    actNumOld = -1;
    anmFlag = 0;


    reactCnt = 440;

    foCnt = 0;

    id = n;
    base = &pcgsTbl;
    speed = 60.0f;
    nowSpeed = 0.0f;
    cloak = 1.0f;
    cnt = 0;
    cycle = rand() >> 3;


    aid = id > 0 ? id + 1 : id;
    for (i = 0; i < 7; i++) {
        puccigusoAnimTblPG[i][7] = aid + '0';
    }


    sceVu0CopyVector(posP, FZeroPosition);
    SetPos(plw.pw);
    SetDirc(plw.pw);
    ZERO_VECTOR(angle);
    ZERO_VECTOR(movePos);
    ZERO_VECTOR(moveSpeed);


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 100.0f;
    bodyHit.height = 100.0f;
    bodyHit.type = 0x1000000;
    bodyHit.mask2 = 0x40000001;
    bodyHit.SetHitSW(1);


    ccsc = ccStream::GetCCSAdrs("ctu1body");
    ccscPG = ccStream::GetCCSAdrs(puccigusoCharTbl[id]);




    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));
    clumpPG = new ccClump((ccClumpChunk*)ccscPG->GetChunkAdrsF("CMP_trall", 0));


    anm = new ccAnm;
    anmPG = new ccAnm;




    anm->ApplyClump(clump, ccsc);
    anmPG->ApplyClump(clumpPG, ccscPG);


    actNum = 2;
    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(puccigusoAnimTbl[actNum], 0), 0);
    anmPG->SetAnm((ccAnmChunk*)ccscPG->GetChunkAdrsF(puccigusoAnimTblPG[actNum], 0), 0);


    SetNoteProcess(anmPG, ccPuccigusoCheckNote);
}

ccPucciguso::~ccPucciguso()
{

    bodyHit.~ccCharHit();
    delete anm;
    delete clump;


    delete anmPG;
    delete clumpPG;
}

void ccPucciguso::Main()
{
    float dd;
    sceVu0FVECTOR ap;
    sceVu0FVECTOR bp;
    sceVu0FVECTOR hp1;
    sceVu0FVECTOR hp2;
    pauseSW = plw.pauseSW;


    ZERO_VECTOR(movePos);









    ControlMove();































    sceVu0CopyVector(hp1, movePos);
    hp1[0] += pos[0];
    hp1[1] += pos[1];
    hp1[2] += pos[2];
    hp1[3] = 1.0f;
    hp1[2] = ccLandHitCheck(hp1, 0x20000001);


    sceVu0CopyVector(bodyHit.pos, hp1);
    bodyHit.radius = nowSpeed * PC_DtScale() + 100.0f;
    if (bodyHit.CollisionDetection()) {


        sceVu0AddVector(hp1, movePos, bodyHit.offset);
        hp1[0] += pos[0];
        hp1[1] += pos[1];
        hp1[2] += pos[2];
        hp1[3] = 1.0f;
        hp1[2] = ccLandHitCheck(hp1, 0x20000001);


        sceVu0CopyVector(bodyHit.pos, hp1);


        if (bodyHit.CollisionDetection()) {


            sceVu0AddVector(hp2, hp1, bodyHit.offset);
            hp2[2] = ccLandHitCheck(hp2, 0x20000001);
            hp2[3] = 1.0f;


            sceVu0AddVector(hp1, hp1, hp2);
            sceVu0ScaleVector(hp1, hp1, 0.5f);
            hp1[3] = 1.0f;
            hp1[2] = ccLandHitCheck(hp1, 0x20000001);
        }


        sceVu0CopyVector(ap, pos);
        sceVu0CopyVector(bp, hp1);
        ap[2] += bodyHit.height;
        bp[2] += bodyHit.height;
        dd = ccHitCheckLM2(ap, bp, 0x40000001);


        if (dd != -1.0f) {

            dd -= bodyHit.radius;
            if (dd > 0.0f) {
                dd *= 0.5f;
            }
            sceVu0SubVector(ap, hp1, pos);
            ap[2] = 0.0f;
            sceVu0Normalize(ap, ap);
            sceVu0ScaleVector(movePos, ap, dd);
        }
        else {
            sceVu0SubVector(movePos, hp1, pos);
        }
    }
    else {

        sceVu0CopyVector(ap, pos);
        sceVu0CopyVector(bp, hp1);
        ap[2] += bodyHit.height;
        bp[2] += bodyHit.height;
        dd = ccHitCheckLM2(ap, bp, 0x40000001);


        if (dd != -1.0f) {





            ZERO_VECTOR(movePos);
        }
    }



    pos[0] += movePos[0];
    pos[1] += movePos[1];


    CollisionTest();
    hitAttribute = checkHitResultAttlibute();


    MapLoopAdjustPos();


    anm->SetMatrix_PosRotZYX(pos, dirc);
    anmPG->SetMatrix_PosRotZYX(pos, dirc);


    sceVu0CopyVector(plw.pw->pos, pos);
    sceVu0CopyVector(plw.pw->dirc, dirc);
    plw.pauseSW = pauseSW;


    CameraPosCalc();


    CameraPosSet();


    AnimCtrl();

    sceVu0CopyVector(plw.camPos, activeCamPtr->pos);


    if (lostHeadFlag) {
        SetTransparencyOf(this, 0.0f);
    }
    else {
        SetTransparencyOf(this, cloak);
    }


    Draw();
    DrawPG();
    if (PC_IsFixedTick()) {
        cycle++;
    }
}
int ccPucciguso::ControlMove()
{
    sceVu0FVECTOR tp;
    float rr, ff, sp, dd, pow, pow2;
    signed short xx, yy, jd, cd, deg;
    xx = yy = 0;



    dd = PI;
    deg = RAD2DEG(dd + dirc[2]) - 0x8000;


    pow = PadLeverPower(ccSys->pad[0].powL);
    pow2 = ccSys->pad[0].powR;


    if (pauseSW == 1) {
        pow = 0.0f;
    }
    nowSpeed = 0.0f;

    if (pow) {
        speedRate = pow / 255.0f;

        moveFlag = 1;


        if (pow > 240.0f) {
            runFlag = 1;
        }
        else {
            runFlag = 0;
        }

        rr = ccSys->pad[0].dircL;


        if (activeCamPtr->resetFlag) {
            cd = abs(RAD2DEG(activeCamPtr->resetDirc) - RAD2DEG(rr));
            if (cd < 0x800) {
                rr = PI;
            }
            else {
                activeCamPtr->resetFlag = 0;
            }
        }

        jd = RAD2DEG(PI + rr);
        cameraGetRot(tp, camID);
        pow2 = RAD2DEG(PI + tp[2]) - 0x8000;
        cd = pow2;
        deg = cd - jd;

        ff = DEG2RAD(deg);


        if (!runFlag) {
            speedRate = pow / 140.0f;
            if (speedRate > 1.3f) {
                speedRate = 1.3f;
            }
            sp = 6.2f * speedRate;
        }
        else {
            sp = speed * speedRate;
        }








        nowSpeed = sp;


        movePos[0] = sp * sinf(ff);
        movePos[1] = -sp * cosf(ff);
        PcEaseMove(movePos, moveSpeed, 0.08f);
    }
    else {
        moveFlag = 0;


        movePos[0] = 0.0f;
        movePos[1] = 0.0f;
        PcEaseMove(movePos, moveSpeed, 0.125f);
        moveSpeed[2] = 0.0f;
        if ((cycle & 3) == 0 && PC_IsFixedTick()) {
            if (sqrtf(sceVu0InnerProduct(moveSpeed, moveSpeed)) > 10.0f) {
                PawSmoke(DEG2RAD(RAD2DEG(atan2(moveSpeed[1], moveSpeed[0])) + 0x4000), 15);
            }
        }
    }



    if (checkCameraType() != 1) {
        if (pow) {
            dirc[2] = DEG2RAD(deg);
        }
    }

    return 1;
}

float ccPucciguso::PadLeverPower(float p)
{
    signed short jd;
    signed short cd;

    // The dead zone and response curve use the integer stick magnitude.
    jd = p;

    if (jd < 0x40) {
        cd = 0;
    }
    else if (jd < 0x80) {
        cd = (jd - 0x40) * 3 / 2 + 0x20;
    }
    else if (jd >= 0x80) {
        cd = (int)jd;
    }

    return cd;
}

void ccPucciguso::AnimCtrl()
{



    if (actNum < 4) {
        if (PC_IsFixedTick() && ++reactCnt > 450) {
            reactCnt = 0;

            switch (actNum) {
            case 0:
                actNum = 1;
                break;

            case 2:
                actNum = 3;
                break;
            }
        }
    }
    else {
        reactCnt = 0;
    }


    if (anmFlag) {
        switch (actNum) {

        case 1:
            actNum = 2;
            break;

        case 3:
            actNum = 4;
            break;
        }
    }



    if (stopFlag == 1 && moveFlag == 1) {
        stopFlag = 0;
        actNum = 6;
    }
    else if (stopFlag == 0 && moveFlag == 0) {
        stopFlag = 1;
        if (actNum == 6 || actNum == 5) {
            actNum = 2;
        }
    }


    if (!stopFlag && moveFlag == 1) {
        if (runFlag == 1 && actNum == 6) {
            actNum = 5;
        }
        else if (runFlag == 0 && actNum == 5) {
            actNum = 6;
        }
    }


    if (actNumOld != actNum) {
        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(puccigusoAnimTbl[actNum], 0), 0);
        anmPG->SetAnm((ccAnmChunk*)ccscPG->GetChunkAdrsF(puccigusoAnimTblPG[actNum], 0), 0);
    }


    if (actNum == 6) {
        anm->frameSpd = 2.0f * (256.0f * speedRate);
        anmPG->frameSpd = 2.0f * (256.0f * speedRate);
    }
    else if (actNum == 5) {
        anm->frameSpd = 256.0f * speedRate;
        anmPG->frameSpd = 256.0f * speedRate;
    }
    else {
        anm->frameSpd = 0x100;
        anmPG->frameSpd = 0x100;
    }


    anmFlag = anm->AnimateForward();
    anmFlag = anmPG->AnimateForward();


    anmPG->NoteProcess();


    actNumOld = actNum;
}

void ccPucciguso::CollisionTest()
{


    posP[2] = pos[2] = ccLandHitCheck(pos, 0x20000001);

    if (!dneFlag && hitResultNum) {
        if (hitResultNearest.face.attlibute & 0x80000) {

            pgR = 0;
            pgDIN = 1;


            worldman->Enter(pos);
        }
    }
}

void ccPucciguso::MapLoopAdjustPos()
{



    worldman->AddCenter(movePos[0], movePos[1]);


    if (ccTransPosW2M(pos, pos)) {
        CollisionTest();
    }
}

void ccPucciguso::CameraPosCalc()
{
    float CamOffset;



    CamOffset = posView[2]; // Unused
    sceVu0CopyVector(posView, pos);
    posView[2] += 190.0f;
    posView[3] = 1.0f;








    sceVu0CopyVector(posEye, pos);
    posEye[2] += 250.0f;
    posEye[3] = 1.0f;



    angle[2] = dirc[2];
}

void ccPucciguso::CameraPosSet()
{


    switch (activeCamPtr->type) {

    case 1:
        cameraSetEyeLevel(posEye, angle);






        if (checkCameraID() == 1) {
            lostHeadFlag = 1;
            dirc[2] = angle[2];
        }
        else {
            lostHeadFlag = 0;
        }


        break;

    case 2:
        cameraSetManual(posView);
        lostHeadFlag = 0;
        break;

    case 3:
    default:
        cameraSetManual(posView);
        lostHeadFlag = 0;
        break;
    }

    cameraSet();
}

void ccPucciguso::PawSmoke(float d, int mask)
{
    int c, li, ha;
    float sc;
    ccObj* op;
    sceVu0FVECTOR p;
    sceVu0FVECTOR s;
    sceVu0FVECTOR hp;
    sceVu0FMATRIX m;

    sceVu0UnitMatrix(m);
    sceVu0RotMatrixZ(m, m, d);


    if (mask & 1) {
        op = (ccObj*)clumpPG->GetObjAdrsF("OBJ_t0 fl leg2", 0, 0);
        op->UpdateLWMatrix();
        sceVu0CopyVector(p, ccGetWorldPos(op));
        p[3] = 1.0f;
        ZERO_VECTOR(s);
        s[1] = 0.1f * (0.075f * (-1.0f * speed) * (10 - rand() % 5));
        sceVu0ApplyMatrix(s, m, s);
        sc = 3.0f;
        li = 35;
    }


    if (mask & 2) {
        op = (ccObj*)clumpPG->GetObjAdrsF("OBJ_t0 fr leg2", 0, 0);
        op->UpdateLWMatrix();
        sceVu0CopyVector(p, ccGetWorldPos(op));
        p[3] = 1.0f;
        ZERO_VECTOR(s);
        s[1] = 0.1f * (0.075f * (-1.0f * speed) * (10 - rand() % 5));
        sceVu0ApplyMatrix(s, m, s);
        sc = 3.0f;
        li = 35;
    }


    if (mask & 4) {
        op = (ccObj*)clumpPG->GetObjAdrsF("OBJ_t0 rl leg2", 0, 0);
        op->UpdateLWMatrix();
        sceVu0CopyVector(p, ccGetWorldPos(op));
        p[3] = 1.0f;
        ZERO_VECTOR(s);
        s[1] = 0.1f * (0.075f * (-1.0f * speed) * (10 - rand() % 5));
        sceVu0ApplyMatrix(s, m, s);
        sc = 3.0f;
        li = 37;
    }


    if (mask & 8) {
        op = (ccObj*)clumpPG->GetObjAdrsF("OBJ_t0 rr leg2", 0, 0);
        op->UpdateLWMatrix();
        sceVu0CopyVector(p, ccGetWorldPos(op));
        p[3] = 1.0f;
        ZERO_VECTOR(s);
        s[1] = 0.1f * (0.075f * (-1.0f * speed) * (10 - rand() % 5));
        sceVu0ApplyMatrix(s, m, s);
        sc = 3.0f;
        li = 37;
    }


    sceVu0CopyVector(hp, p);
    ccLandHitCheck(hp, 0x20000000);
    ha = checkHitResultAttlibute() & 0xF0F0F0;


    switch (ha) {
    case 0x606060:
    case 0x505050:
    case 0x404040:
    case 0xE0E0E0:
    case 0xD0D0D0:
    case 0xC0C0C0:
    case 0x90B0C0:
    case 0x7090A0:
    case 0x507080:
    case 0x405060:
    case 0x304050:

        c = 4;
        break;
    case 0x8080F0:
    case 0x70C0E0:
    case 0x60B0D0:
    case 0xC0D000:
    case 0xB0C000:

        return;
    default:

        c = 0x85;
        break;
    }

    effSmoke(p, s, sc, li, c, 0x200, 0x20);
}

void ccPucciguso::DrawPG()
{
    float rate;
    signed short conCol;
    int near;
    float limit;
    sceVu0FVECTOR amb, ambs;
    conCol = 0; // UNUSED: for DWARF

    worldman->SetActiveLayer(5);


    if (affectColorRate) {
        affectColorRate += affectColorCnt;
        if (affectColorRate <= 0) {
            affectColorRate = 0;
            affectColor = 0;
        }
        ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
    }



    near = 0;
    if (activeCamPtr->type == 1) {
        setTransparency = 1.0f;
        transparency = 1.0f;
    }
#pragma stale_hascall(0, 0, 0, 1)
    if (transDist != 0) {
        if (game->GetArea() == 0) {
            rate = ccGetCameraTransparency(pos, base->width, base->height, 4000.0f, 400.0f, near);
        }
        else {
            rate = ccGetCameraTransparency(pos, base->width, base->height, 7000.0f, 600.0f, near);
        }

        if (activeCamPtr->type == 1) {
            rate = 1.0f;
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

    anmPG->localtp = transparency;

    if (transparency >= 0.05f || near) {

        limit = base->height + 2.0f * base->height;
        ccDrawEnv::active->shadowLength = limit;


        if (hitAttribute & 0x40000) {

            ccDrawEnv::active->GetAmbient(amb);
            ambs[0] = amb[0] / 2.0f;
            ambs[1] = amb[1] / 2.0f;
            ambs[2] = amb[2] / 2.0f;
            ccDrawEnv::active->SetAmbient(ambs);
            worldman->SleepDistantLight();
            anmPG->Draw();
            worldman->AwakeDistantLight();
            ccDrawEnv::active->SetAmbient(amb);
        }
        else {
            anmPG->Draw();
        }
    }

    (ccDrawEnv::active)->ResetShadowAlpha(0x80);

    ccDrawEnv::active->ResetFogBlend();
    worldman->SetActiveLayer(0);
}

inline void ccPuccigusoNote(ccPucciguso* pg, ccAnmNote* note)
{
    switch (note->event) {
    case 0x8001:
    case 0x8002:
    case 0x8003:
    case 0x8004:
    case 0x8005:
        break;
    case 1:
    case 2:
        ccSeSetParamInu(note->param, pg);
        if (pg->actNum == 5) {
            pg->PawSmoke(pg->dirc[2], 15);
        }

        if (pg->actNum == 3 && note->param == 0) {
            pg->PawSmoke(pg->dirc[2], 3);
        }
        break;
    case 3:
        break;
    }
}

static void ccPuccigusoCheckNote(ccAnmNote* note)
{

    ccPuccigusoNote(pcgs, note);
}
