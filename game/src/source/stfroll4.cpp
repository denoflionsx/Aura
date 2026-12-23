#include <algorithm>
#include <iterator>
#include "libvu0.h"
#include "pc_credits.h"
#include "pc_exec_assets.h"
#include "math.h"
#include <vector>
#include "stdlib.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/effect2.h"
#include "source/particle.h"
#include "source/sndlib.h"
#include "source/srdata4.h"
#include "source/stfroll.h"
#include "source/vector.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/thread.h"

class StfRoll4Spline {
public:
    /* 0x00 */ sceVu0FVECTOR pt[4];
    /* 0x40 */ float t;
    /* 0x44 */ int seg;
    /* 0x48 */ float speed;
    /* 0x4C */ int delay;
    /* 0x50 */ int active;
    /* 0x54 */ int done;
    /* 0x58 */ int killMode;
    /* 0x5C */ int waitCnt;
    /* 0x60 */ ccParticleGenerator* mainGen;
    /* 0x64 */ std::vector<ccParticleGenerator*> subGens;
    /* 0x70 */ sceVu0FVECTOR curPos;

    StfRoll4Spline()
    {
        Reset();
    }

    ~StfRoll4Spline()
    {
        KillGenerators();
    }

    void SetSpeed(float s)
    {
        speed = s;
    }

    void SetWaitCnt(int c)
    {
        waitCnt = c;
    }

    void SetMainGen(ccParticleGenerator* gp)
    {
        mainGen = gp;
        active = 1;
    }

    void SetPoint(int idx, float* pos);
    void AddSubGen(ccParticleGenerator* gp);
    void Reset();
    void Init();
    void KillGenerators();
    void Update();
    void CalcCatmullRom(float* p0, float* p1, float* p2, float* p3);
}; /* size 0x80 */

class StfRoll4Ctrl {
public:
    std::vector<StfRoll4Text> creditList;
    const StfRoll4Text* scroll = stfRoll4Credits;
    const StfRoll4Text* closing = stfRoll4EndMsg;
    std::vector<StfRoll4Spline*> splineList;
    StfRoll4Spline* bookSpline;
    float scrollSpeed;
    int holdTimer;
    int bookDelay;
    int bookReady;
    ccMask* logoMask;
    ccLayer* logoLayer;
    ccLayer* textLayer;
    ccKanji* kanji;
    ccAnm* anm;
    ccCam* cam;
    sceVu0FVECTOR camView;
    sceVu0FVECTOR camPos;
    sceVu0FVECTOR anmPos;
    sceVu0FVECTOR anmRot;
    sceVu0FMATRIX workMat;
    ccParticleGenerator* bgGen[2];
    ccParticleGenerator* reservedGen[10];
    int creditIdx;
    int kanjiNum;
    unsigned char exitFlag;
    int fontHeight;
    int lineSpace;
    unsigned char creditEnd;
    int textPhase;
    int scenePhase;
    float fadeStep;
    float fadeAlpha;
    int sceneTimer;
    int addTimer;
    int addCount;
    int addMax;
    int ringDone;
    int logoDelay;
    int endTimer;

    StfRoll4Ctrl()
    {
        Reset();
    }

    ~StfRoll4Ctrl()
    {
        Release();
    }

    void Reset();
    void Release();
    void Init(int mode);
    void SetSplineRoute(StfRoll4Spline* obj, int type);
    void Main();
    void ParticleAdd();
    void ParticleUpdate();
    void AnmAlphaUpdate();
    void EffectUpdate();
    void AnmUpdate();
    void SceneCheck();
    void ScrollCredits();
    void FadeUpdate();
    void DrawCreditsAndLogo();
    void PhaseCheck();
    void PopCredit();
    void PushCredit(StfRoll4Text line);
};

ccParticleGeneratorParam stfRoll4GenParam[11] = {
    { 0, 0, 5, 1, 1, 1, 0, 150, 1.0f, 90, 190, 0, 16384, 0.0f, 5.0f, 0.1f, 0.1f, 0.0f, -32768, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 0, 5, 1, 1, 1, 0, 155, 1.0f, 30, 195, 0, 16384, 0.0f, 10.0f, 0.1f, 0.5f, 0.0f, -32768, 0, 256, 256, { -1, -1, -1, -1 } },
    { 0, 1, 0, 1, 1, 0, 0, -1, 300.0f, 180, 104, 0, 12288, 1.5f, 2.0f, 0.6f, 0.0f, 0.2f, 0, 0, 256, 16, { -1, -1, -1, -1 } },
    { 0, 1, 0, 1, 1, 0, 0, -1, 300.0f, 180, 108, 0, 12288, 1.5f, 2.0f, 0.6f, 0.0f, 0.2f, 0, 0, 256, 16, { -1, -1, -1, -1 } },
    { 0, 2, 0, 1, 0, 0, 0, 215, 10.0f, 130, 109, 0, 12288, 1.0f, 2.0f, 0.6f, 0.0f, 0.0f, 0, 0, 256, 16, { -1, -1, -1, -1 } },
    { 0, 2, 0, 1, 0, 0, 0, 215, 10.0f, 160, 112, 0, 12288, 1.0f, 5.0f, 0.6f, 0.0f, 0.0f, 0, 0, 256, 16, { -1, -1, -1, -1 } },
    { 0, 2, 0, 1, 1, 1, 6, -1, 10.0f, 20, 101, 0, 12288, 0.02f, 10.0f, 0.6f, 0.0f, 0.0f, 0, 0, 160, 16, { -1, -1, -1, -1 } },
    { 0, 0, 5, 1, 1, 1, 0, -1, 1.0f, 30, 190, 0, 16384, 0.0f, 2.0f, 0.1f, 0.1f, 0.0f, -32768, 0, 144, 144, { -1, -1, -1, -1 } },
    { 0, 2, 2, 1, 1, 1, 0, 100, 90.0f, 60, 103, 0, 0, 0.5f, 30.0f, 0.1f, 0.1f, 0.0f, 0, 0, 144, 144, { -1, -1, -1, -1 } },
    { 0, 2, 2, 1, 1, 1, 6, 100, 40.0f, 180, 125, 0, 0, 0.2f, 20.0f, 0.1f, 0.1f, 0.0f, 0, 0, 144, 16, { -1, -1, -1, -1 } },
    { 0, 2, 1, 1, 0, 1, 0, -1, 20.0f, 120, 101, 0, 0, 0.2f, 20.0f, 0.1f, 0.1f, 0.0f, 0, 0, 144, 16, { -1, -1, -1, -1 } },
};

ccParticleForceFieldParam stfRoll4FfParam[11] = {
    { 0, 0, 6, 0, 0.0f, { 1.0f, 1.8f, 180.0f, 1.0f } }, { 0, 0, 13, 0, 0.0f, { 1.0f, 0.0f, 0.0f, 1.0f } },  { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, 0.5f, 1.0f } },
    { 0, 0, 6, 0, 0.0f, { 3.0f, 0.1f, 120.0f, 1.0f } }, { 0, 0, 6, 0, 0.0f, { 0.5f, 1.0f, 180.0f, 1.0f } }, { 0, 0, 3, 0, 0.0f, { 0.01f, 0.0f, 0.01f, 1.0f } },
    { 0, 0, 6, 0, 0.0f, { 5.0f, 7.5f, 120.0f, 1.0f } }, { 0, 0, 6, 0, 0.0f, { 0.1f, 0.1f, 180.0f, 1.0f } }, { 0, 0, 2, 512, 0.0f, { 0.01f, 0.0f, 0.08f, 1.0f } },
    { 0, 0, 6, 0, 0.0f, { 0.5f, 0.1f, 120.0f, 1.0f } }, { 0, 0, 1, 0, 0.0f, { 0.0f, 0.0f, -0.01f, 1.0f } },
};

void ccThStaffRoll4Delete(void* data)
{
    delete (StfRoll4Ctrl*)data;
}

bool PC_SkipCredits(); // stfroll.cpp

void ccThStaffRoll4(void* data)
{
    ccTscb* tscb = (ccTscb*)data;
    tscb->name = "STFROLL_VOL4";
    StfRoll4Ctrl* ctrl = new StfRoll4Ctrl;
    tscb->func = ccThStaffRoll4Delete;
    tscb->tmng = ctrl;
    tscb->SetParam(1, ctrl);
    ctrl->Init(0);
    do {
        tscb->Breath(1);
        ctrl->Main();
    } while (ctrl->exitFlag == 0 && !PC_SkipCredits());
    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

extern "C" void ccStartStaffRoll4()
{
    ccTscb* tscb = ccStartThread(ccThStaffRoll4, 0x42, 0x1000);
    tscb->param[0] = 0;
    while (tscb->param[0] == 0) {
        ccBreathThread(1);
    }
}

void StfRoll4Ctrl::Reset()
{
    creditList.clear();
    splineList.clear();
    scrollSpeed = 0.0f;
    holdTimer = 0;
    textLayer = nullptr;
    kanji = nullptr;
    creditIdx = 0;
    exitFlag = 0;
    lineSpace = 0;
    fontHeight = 0;
    creditEnd = 0;
    textPhase = 0;
    scenePhase = 0;
    fadeStep = 0.0f;
    fadeAlpha = 0.0f;
    anm = nullptr;
    cam = nullptr;
    ringDone = 0;
    logoMask = nullptr;
    logoLayer = nullptr;
    addTimer = 0;
    addCount = 0;
    addMax = 0;
    bookSpline = nullptr;
    logoDelay = 0;
    bookDelay = 0;
    endTimer = 0;
    for (auto*& gen : bgGen) {
        gen = nullptr;
    }
    for (auto*& gen : reservedGen) {
        gen = nullptr;
    }
    ClearVector(anmPos);
    ClearVector(anmRot);
    sceVu0UnitMatrix(workMat);
    ClearVector(camView);
    ClearVector(camPos);
}

void StfRoll4Ctrl::Release()
{
    delete logoMask;
    delete logoLayer;
    delete textLayer;
    delete[] kanji;
    delete[] anm;
    delete cam;
    for (StfRoll4Spline* sp : splineList) {
        delete sp;
    }
    Reset();
}

void StfRoll4Ctrl::Init(int mode)
{
    int i;

    switch (mode) {
    case 0:
        if (auto* credits = PC_Executable_Assets().Credits) {
            if (auto* roll = credits->Roll(false)) {
                scroll = roll;
            }
            if (auto* end = credits->Roll(true)) {
                closing = end;
            }
        }
        kanjiNum = 17;
        scrollSpeed = -0.55f;
        holdTimer = 0;
        textLayer = 0;
        lineSpace = 5;
        fontHeight = 20;
        textPhase = 0;
        scenePhase = 0;
        creditIdx = 0;
        creditEnd = 0;
        fadeStep = 0.025f;
        fadeAlpha = 0.0f;
        holdTimer = 240;

        textLayer = new ccLayer(0x81, sysLayer.view);
        kanji = new ccKanji[kanjiNum];
        anm = new ccAnm[2];
        anm[0].SetAnm(ccStream::GetCCSAdrs("ending"), "ANM_ring_anm_2", 0);
        anm[0].AnimateForward();
        anm[0].frameSpd = 25;
        anm[1].SetAnm(ccStream::GetCCSAdrs("ending"), "ANM_book_anm2", 0);
        anm[1].AnimateForward();
        anmPos[2] = 75.0f;
        anmPos[1] = -50.0f;
        for (i = 0; i < kanjiNum; i++) {
            if (i != 0) {
                creditIdx++;
            }
            SetKanjiType(&kanji[i], 4);
            kanji[i].SetDrawLayer(textLayer);
            kanji[i].SetColor(7);
            if (!creditEnd) {
                PushCredit(scroll[creditIdx]);
            }
        }
        changeCamera(3);
        camPos[1] = -350.0f;
        cameraSetPos(camPos, 3);
        cameraSetView(camView, 3);
        logoLayer = new ccLayer(100, 0);
        logoLayer->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);
        logoMask = new ccMask(1, 0);
        logoMask->SetDrawLayer(&sysLayer);
        logoMask->SetTex("ending", "TEX_hackrogo", 1);
        break;

    case 1:
        ccBgmPlay(2);
        textPhase = 1;
        scenePhase = 1;
        sceneTimer = 0;
        fadeStep = 0.025f;
        fadeAlpha = 0.0f;
        holdTimer = 240;
        endTimer = 480;
        addMax = 1;
        addCount = 1;
        logoMask->SetTex("ending", "TEX_hackrogo_2", 1);
        break;

    case 2:
        textPhase = 2;
        creditIdx = 0;
        creditEnd = 0;
        fadeStep = 0.025f;
        fadeAlpha = 0.0f;
        holdTimer = 240;
        creditList.clear();
        PushCredit(closing[0]);
        break;

    case 3:
        textPhase = 3;
        addTimer = 300;
        break;
    }
}

void StfRoll4Ctrl::SetSplineRoute(StfRoll4Spline* obj, int type)
{
    sceVu0FVECTOR pos;
    ClearVector(pos);
    float tbl0[6] = { 50.0f, 80.0f, 90.0f, 70.0f, 60.0f, 60.0f };
    float tbl1[6] = { 60.0f, 80.0f, 90.0f, 45.0f, 100.0f, 50.0f };
    float tbl2[6] = { 30.0f, 60.0f, 50.0f, 45.0f, 20.0f, 50.0f };
    int i;

    switch (type) {
    case 0:
        for (i = 0; i < 4; i++) {
            ClearVector(pos);
            if (i != 3) {
                pos[0] = ccRandF(tbl0[abs(ccRand() % 6)]);
                pos[1] = ccRandF(tbl1[abs(ccRand() % 6)]);
            }
            pos[2] = 130 - i * 90;
            obj->SetPoint(i, pos);
            if (i == 0) {
                obj->SetPoint(-1, pos);
            }
        }
        break;

    case 1:
        for (i = 0; i < 4; i++) {
            ClearVector(pos);
            if (i != 3 && i != 0) {
                pos[0] = ccRandF(tbl0[abs(ccRand() % 6)]);
                pos[1] = ccRandF(tbl2[abs(ccRand() % 6)]);
            }
            pos[2] = i * 90 - 60;
            obj->SetPoint(i, pos);
            if (i == 0) {
                obj->SetPoint(-1, pos);
            }
        }
        break;

    case 2:
        pos[0] = ccRandF(tbl0[abs(ccRand() % 6)]);
        pos[1] = ccRandF(tbl1[abs(ccRand() % 6)]);
        pos[2] = 200.0f;
        obj->SetPoint(0, pos);
        obj->SetPoint(-1, pos);

        pos[0] = ccRandF(tbl0[abs(ccRand() % 6)]);
        pos[1] = ccRandF(tbl1[abs(ccRand() % 6)]);
        pos[2] = 120.0f;
        obj->SetPoint(1, pos);

        pos[0] = ccRandF(tbl0[abs(ccRand() % 6)]);
        pos[1] = ccRandF(tbl1[abs(ccRand() % 6)]);
        pos[2] = 60.0f;
        obj->SetPoint(2, pos);

        ClearVector(pos);
        pos[2] = -15.0f;
        pos[1] = -60.0f;
        obj->SetPoint(3, pos);
        break;

    case 3:
        ClearVector(pos);
        obj->SetPoint(0, anmPos);
        obj->SetPoint(-1, anmPos);

        ClearVector(pos);
        pos[2] = -40.0f;
        sceVu0AddVector(pos, pos, anmPos);
        obj->SetPoint(1, pos);

        ClearVector(pos);
        pos[2] = -45.0f;
        obj->SetPoint(2, pos);

        ClearVector(pos);
        pos[2] = 420.0f;
        obj->SetPoint(3, pos);
        break;
    }
}

void StfRoll4Ctrl::Main()
{
    ScrollCredits();
    FadeUpdate();
    DrawCreditsAndLogo();
    PhaseCheck();
    AnmAlphaUpdate();
    AnmUpdate();
    EffectUpdate();
    SceneCheck();
    ParticleAdd();
    ParticleUpdate();
}

void StfRoll4Ctrl::ParticleAdd()
{
    switch (textPhase) {
    case 1:
    case 2:
        break;

    case 3:
        if (scenePhase == 1 && addMax > addCount && PC_IsFixedTick()) {
            addTimer++;
            if (addTimer >= 250) {
                StfRoll4Spline* sp = new StfRoll4Spline;
                sp->Init();
                SetSplineRoute(sp, 0);
                ccParticleGenerator* gp = new ccParticleGenerator(&stfRoll4GenParam[6], 0, 0, 0, 0);
                gp->SyncPos(sp->curPos);
                startParticleGenerator(gp);
                sp->SetMainGen(gp);
                sp->killMode = 1;
                splineList.push_back(sp);
                addTimer = 0;
                addCount++;
            }
        }
        break;
    }
}

void StfRoll4Ctrl::ParticleUpdate()
{
    unsigned int writeIdx = 0;
    for (unsigned int i = 0; i < splineList.size(); ++i) {
        StfRoll4Spline* sp = splineList[i];
        sp->Update();
        if (sp->done == 1) {
            delete sp;
        }
        else {
            splineList[writeIdx++] = sp;
        }
    }
    splineList.resize(writeIdx);
}

void StfRoll4Ctrl::AnmAlphaUpdate()
{
    switch (scenePhase) {
    case 1:
        if (ringDone != 0 && sceneTimer > 0) {
            float tp = anm[0].localtp;
            tp -= 0.01f * PC_DtScale();
            anm[0].localtp = tp;
        }
        break;

    case 2:
        break;

    case 3:
        if (sceneTimer == 0) {
            anm[1].localtp = 0.0f;
        }
        if (sceneTimer > 0) {
            float tp = anm[1].localtp;
            tp += 0.002f * PC_DtScale();
            anm[1].localtp = tp;
        }
        break;

    case 4:
        break;
    }
}

void StfRoll4Ctrl::EffectUpdate()
{
    sceVu0FVECTOR pos;
    ClearVector(pos);
    ccParticleGenerator* gp = 0;

    if (!PC_IsFixedTick()) {
        return;
    }

    switch (scenePhase) {
    case 1:
        if (ringDone == 0) {
            switch (sceneTimer) {
            case 1:
                pos[2] = -200.0f;
                bgGen[0] = new ccParticleGenerator(&stfRoll4GenParam[2], 0, 0, 0, 0);
                sceVu0CopyVector(bgGen[0]->pos, pos);
                startParticleGenerator(bgGen[0]);
                bgGen[1] = new ccParticleGenerator(&stfRoll4GenParam[3], 0, 0, 0, 0);
                sceVu0CopyVector(bgGen[1]->pos, pos);
                startParticleGenerator(bgGen[1]);
                break;
            }
            if (sceneTimer < 31) {
                sceneTimer++;
            }
        }
        else {
            if (sceneTimer < 31) {
                sceneTimer++;
            }
            switch (sceneTimer) {
            case 1: {
                StfRoll4Spline* sp = new StfRoll4Spline;
                sp->Init();
                sp->SetSpeed(0.002f);
                SetSplineRoute(sp, 1);

                gp = new ccParticleGenerator(&stfRoll4GenParam[7], &stfRoll4FfParam[4], &stfRoll4FfParam[5], 0, 0);
                gp->SyncPos(sp->curPos);
                startParticleGenerator(gp);
                sp->SetMainGen(gp);

                gp = new ccParticleGenerator(&stfRoll4GenParam[6], &stfRoll4FfParam[6], 0, 0, 0);
                gp->SyncPos(sp->curPos);
                startParticleGenerator(gp);
                sp->AddSubGen(gp);
                sp->SetWaitCnt(-60);
                splineList.push_back(sp);

                pos[2] = -60.0f;
                gp = new ccParticleGenerator(&stfRoll4GenParam[4], &stfRoll4FfParam[3], 0, 0, 0);
                gp->SyncPos(sp->curPos);
                startParticleGenerator(gp);

                pos[2] -= 10.0f;
                gp = new ccParticleGenerator(&stfRoll4GenParam[5], &stfRoll4FfParam[3], 0, 0, 0);
                gp->SyncPos(sp->curPos);
                startParticleGenerator(gp);
            } break;
            }
        }
        break;

    case 2:
        break;

    case 3:
        switch (sceneTimer) {
        case 0:
            gp = new ccParticleGenerator(&stfRoll4GenParam[8], &stfRoll4FfParam[8], 0, 0, 0);
            sceVu0CopyVector(gp->pos, anmPos);
            startParticleGenerator(gp);

            pos[1] = -20.0f;
            gp = new ccParticleGenerator(&stfRoll4GenParam[9], &stfRoll4FfParam[9], 0, 0, 0);
            sceVu0AddVector(pos, pos, anmPos);
            sceVu0CopyVector(gp->pos, pos);
            startParticleGenerator(gp);
            break;

        case 2: {
            StfRoll4Spline* sp = new StfRoll4Spline;
            sp->Init();
            sp->SetSpeed(0.005f);
            sp->SetWaitCnt(-60);
            SetSplineRoute(sp, 2);

            gp = new ccParticleGenerator(&stfRoll4GenParam[7], &stfRoll4FfParam[4], &stfRoll4FfParam[5], 0, 0);
            gp->SyncPos(sp->curPos);
            startParticleGenerator(gp);
            sp->SetMainGen(gp);

            gp = new ccParticleGenerator(&stfRoll4GenParam[6], &stfRoll4FfParam[6], 0, 0, 0);
            gp->SyncPos(sp->curPos);
            startParticleGenerator(gp);
            sp->AddSubGen(gp);
            splineList.push_back(sp);
        } break;
        }
        if (sceneTimer < 31) {
            sceneTimer++;
        }
        break;

    case 4:
        if (sceneTimer < 31) {
            sceneTimer++;
        }
        switch (sceneTimer) {
        case 1:
            bookSpline = new StfRoll4Spline;
            bookSpline->Init();
            bookSpline->SetSpeed(0.004f);
            SetSplineRoute(bookSpline, 3);

            gp = new ccParticleGenerator(&stfRoll4GenParam[10], &stfRoll4FfParam[0], &stfRoll4FfParam[10], 0, 0);
            gp->SyncPos(bookSpline->curPos);
            startParticleGenerator(gp);
            bookSpline->SetMainGen(gp);
            splineList.push_back(bookSpline);
            break;
        }
        break;
    }
}

void StfRoll4Ctrl::AnmUpdate()
{
    int phase = scenePhase;
    float dt = PC_DtScale();

    switch (phase) {
    case 1:
        if (ringDone == 0) {
            if (fabs(anmPos[1]) < 180.0) {
                anmPos[1] -= 0.05f * dt;
            }
            anmPos[2] -= 0.013f * dt;
            anmRot[0] += 0.002f * dt;
            if (anmRot[0] < -3.1415927f) {
                anmRot[0] += 6.2831855f;
            }
            if (anmRot[0] > 3.1415927f) {
                anmRot[0] -= 6.2831855f;
            }
            if (anm[0].frameNow == 720) {
                anm[0].frameSpd = 144;
            }
            anmRot[2] = anmRot[0];
            anm[0].SetMatrix_PosRotXYZ(anmPos, anmRot);
            ringDone = anm[0].AnimateForward();
            if (ringDone != 0) {
                sceneTimer = 0;
            }
        }
        else {
            anmRot[0] += 0.002f * dt;
            anmRot[2] = anmRot[0];
            anm[0].SetMatrix_PosRotXYZ(anmPos, anmRot);
        }
        anm[0].Draw();
        break;

    case 2:
        break;

    case 3:
        if (anm[1].localtp >= 0.8f) {
            anmRot[0] -= 0.009f * dt;
        }
        if (bookDelay == 300) {
            if (anm[1].frameNow < 341) {
                anm[1].AnimateForward();
            }
        }
        else if (PC_IsFixedTick()) {
            bookDelay++;
        }
        if (anmRot[0] < 0.0f) {
            anmRot[0] = 0.0f;
        }
        anm[1].SetMatrix_PosRotZYX(anmPos, anmRot);
        anm[1].Draw();
        break;

    case 4:
        anm[1].SetMatrix_PosRotZYX(anmPos, anmRot);
        bookReady = 1;
        anm[1].Draw();
        break;

    case 5:
        anmRot[1] -= 0.019f * dt;
        anmRot[0] += 0.009f * dt;
        if (anmRot[0] > 1.5707964f) {
            anmRot[0] = 1.5707964f;
        }
        if (anmRot[1] < -3.1415927f) {
            anmRot[1] += 6.2831855f;
        }
        if (anmRot[1] > 3.1415927f) {
            anmRot[1] -= 6.2831855f;
        }
        anm[1].SetMatrix_PosRotZYX(bookSpline->curPos, anmRot);
        anm[1].AnimateForward();
        anm[1].Draw();
        break;
    }
}

void StfRoll4Ctrl::SceneCheck()
{
    auto allSplinesDone = [&]() {
        for (const StfRoll4Spline* sp : splineList) {
            if (sp->done != 1) {
                return false;
            }
        }
        return true;
    };

    switch (scenePhase) {
    case 1:
        if (sceneTimer != 0 && ringDone != 0 && addCount == addMax) {
            if (!allSplinesDone()) {
                return;
            }
            scenePhase = 2;
            sceneTimer = 0;
            for (StfRoll4Spline* sp : splineList) {
                if (sp->done == 1) {
                    delete sp;
                }
            }
            splineList.clear();
        }
        break;

    case 2:
        if (!allSplinesDone()) {
            return;
        }
        for (auto* gen : bgGen) {
            if (ccCheckParticleGenerator(gen)) {
                gen->ParticleKill();
            }
        }
        anmPos[1] = 0.0f;
        scenePhase = 3;
        sceneTimer = 0;
        ClearVector(anmRot);
        anmRot[0] = 1.0f;
        break;

    case 3:
        if (!allSplinesDone()) {
            return;
        }
        if (anm[1].frameNow >= 339 && anm[1].localtp > 1.0f) {
            scenePhase = 4;
            sceneTimer = 0;
            ClearVector(anmRot);
        }
        break;

    case 4:
        // EffectUpdate makes the book's spline on phase 4's first tick; at the render rate a
        // frame without a tick could reach phase 5, which follows bookSpline, before it existed
        if (bookReady != 0 && bookSpline) {
            scenePhase = 5;
            sceneTimer = 0;
            ClearVector(anmRot);
        }
        break;

    case 5:
        if (!allSplinesDone()) {
            return;
        }
        if ((PC_IsFixedTick() ? endTimer-- : endTimer) <= 0) {
            ccBgmStop();
            exitFlag = 1;
        }
        break;
    }
}

void StfRoll4Ctrl::ScrollCredits()
{
    if (textPhase == 1) {
        for (auto& line : creditList) {
            line.y += scrollSpeed * PC_DtScale();
            if (line.str == nullptr) {
                break;
            }
        }
    }
}

void StfRoll4Ctrl::FadeUpdate()
{
    switch (textPhase) {
    case 0:
        if (fadeAlpha <= 1.0f) {
            fadeAlpha += fadeStep * PC_DtScale();
        }
        fadeAlpha = std::clamp(fadeAlpha, 0.0f, 1.0f);
        break;

    case 2:
        if (!creditList.empty() && logoDelay == 0) {
            if (fadeAlpha <= 1.0f) {
                fadeAlpha += fadeStep * PC_DtScale();
            }
            fadeAlpha = std::clamp(fadeAlpha, 0.0f, 1.0f);
        }
        break;

    case 1:
    case 3:
        break;
    }
}

void StfRoll4Ctrl::DrawCreditsAndLogo()
{
    int i = 0;

    switch (textPhase) {
    case 1:
        for (auto& line : creditList) {
            if (line.str == nullptr) {
                break;
            }
            kanji[i].SetPos(line.x, line.y);
            kanji[i].Disp(line.str, -1, 1.0f, 1.0f);
            i++;
        }
        break;

    case 0:
    case 2:
        if (logoDelay == 0) {
            logoMask->transp = fadeAlpha;
            logoMask->SetTexPos(0, 0, 1);
            logoMask->SetDrawSize(512.0f, 384.0f);
            logoMask->SetTexelSize(512, 512);
            logoMask->SetPos(0.0f, 0.0f);
            logoMask->MakePacket(0, 1);
            logoMask->SendPacket();
        }
        else if (PC_IsFixedTick()) {
            logoDelay--;
        }
        break;

    case 3:
        break;
    }
}

void StfRoll4Ctrl::PhaseCheck()
{
    if (creditList.empty()) {
        return;
    }

    switch (textPhase) {
    case 0:
        if (fadeAlpha >= 1.0f && PC_IsFixedTick()) {
            holdTimer--;
        }
        if (fadeAlpha >= 1.0f && holdTimer == 0) {
            fadeStep *= -1.0f;
        }
        else if (holdTimer == 0 && fadeAlpha <= 0.0f) {
            Init(1);
        }
        break;

    case 1:
        for (unsigned int i = 0; i < creditList.size(); ++i) {
            const auto& entry = creditList[i];
            if (entry.str == nullptr) {
                if (entry.y < 0.0f) {
                    Init(2);
                    break;
                }
            }
            else if (!creditEnd && entry.y < -fontHeight) {
                creditIdx++;
                PopCredit();
                PushCredit(scroll[creditIdx]);
            }
        }
        break;

    case 2:
        if (fadeAlpha >= 1.0f && PC_IsFixedTick()) {
            holdTimer--;
        }
        if (fadeAlpha >= 1.0f && holdTimer == 0) {
            fadeStep *= -1.0f;
        }
        else if (holdTimer == 0 && fadeAlpha <= 0.0f) {
            fadeStep *= -1.0f;
            creditIdx++;
            fadeAlpha = 0.0f;
            holdTimer = 240;
            logoDelay = 180;
            PopCredit();
            PushCredit(closing[creditIdx]);
            logoMask->SetTex("ending", "TEX_hack_url", 1);
            if (creditEnd != 0) {
                Init(3);
            }
        }
        break;

    case 3:
        break;
    }
}

void StfRoll4Ctrl::PopCredit()
{
    if (creditList.size() != 0 && creditEnd == 0) {
        creditList.erase(creditList.begin());
    }
}

void StfRoll4Ctrl::PushCredit(StfRoll4Text line)
{
    creditEnd = line.str == nullptr;
    line.y = creditList.empty() ? 400.0f : creditList.back().y + fontHeight + lineSpace;
    creditList.push_back(line);
}

void StfRoll4Spline::SetPoint(int idx, float* pos)
{
    if (idx == -1) {
        sceVu0CopyVector(curPos, pos);
    }
    else {
        sceVu0CopyVector(pt[idx], pos);
    }
}

void StfRoll4Spline::AddSubGen(ccParticleGenerator* gp)
{
    subGens.push_back(gp);
}

void StfRoll4Spline::Reset()
{
    subGens.clear();
    ClearVector(pt[0]);
    ClearVector(pt[1]);
    ClearVector(pt[2]);
    ClearVector(pt[3]);
    ClearVector(curPos);
    speed = 0.0f;
    t = 0.0f;
    seg = 0;
    delay = 0;
    active = 0;
    done = 0;
    waitCnt = 0;
    killMode = 0;
}

void StfRoll4Spline::Init()
{
    speed = fabs(ccRandF(0.0045f));
    if (speed <= 0.003f) {
        speed = 0.003f;
    }
    delay = 0;
    mainGen = 0;
    active = 0;
    killMode = 0;
}

void StfRoll4Spline::KillGenerators()
{
    auto stopGen = [this](ccParticleGenerator* gp) {
        if (!ccCheckParticleGenerator(gp)) {
            return;
        }
        if (killMode == 0) {
            gp->ParticleKill();
        }
        else if (killMode == 1) {
            gp->ParticleDelete();
        }
    };

    stopGen(mainGen);
    for (ccParticleGenerator* gp : subGens) {
        stopGen(gp);
    }
    subGens.clear();
}

void StfRoll4Spline::Update()
{
    if (delay != 0) {
        if (PC_IsFixedTick()) {
            delay--;
        }
        return;
    }
    if (seg != 4 && t > 1.0f) {
        t = 0.0f;
        seg++;
    }
    switch (seg) {
    case 0:
        CalcCatmullRom(pt[0], pt[0], pt[1], pt[2]);
        break;
    case 1:
        CalcCatmullRom(pt[0], pt[1], pt[2], pt[3]);
        break;
    case 2:
        CalcCatmullRom(pt[1], pt[2], pt[3], pt[3]);
        break;
    case 3:
        if (active == 1 && ccCheckParticleGenerator(mainGen) && killMode == 0) {
            mainGen->ParticleKill();
        }
        for (ccParticleGenerator* gp : subGens) {
            if (ccCheckParticleGenerator(gp)) {
                if (killMode == 0) {
                    gp->ParticleKill();
                }
                else if (killMode == 1) {
                    gp->ParticleDelete();
                }
            }
        }
        seg = 4;
        break;
    case 4:
        if ((PC_IsFixedTick() ? waitCnt++ : waitCnt) >= 90) {
            done = 1;
        }
        break;
    }
    t += speed * PC_DtScale();
}

void StfRoll4Spline::CalcCatmullRom(float* p0, float* p1, float* p2, float* p3)
{
    sceVu0FVECTOR vec;
    sceVu0FMATRIX mat;
    float t2 = t * t;
    float t3 = t2 * t;

    sceVu0UnitMatrix(mat);
    vec[0] = -0.5f * t3 + t2 - 0.5f * t;
    vec[1] = 1.5f * t3 + -2.5f * t2 + 1.0f;
    vec[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
    vec[3] = 0.5f * t3 - 0.5f * t2;
    sceVu0CopyVector(mat[0], p0);
    sceVu0CopyVector(mat[1], p1);
    sceVu0CopyVector(mat[2], p2);
    sceVu0CopyVector(mat[3], p3);
    sceVu0ApplyMatrix(curPos, mat, vec);
    curPos[3] = 1.0f;
}
