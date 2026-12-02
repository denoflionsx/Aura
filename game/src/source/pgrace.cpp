#include "libvu0.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/effect.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/vector.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/thread.h"
#include "source/pgrace.h"
#include <iterator>

// pgrider
bool ccCheckPucciguso();
void ccPuccigusoStart(int num);
void ccSetPuccigusoPos(float* p, float* d);

// Flag markers of the race course in each root town.
const char* raceFlagMarker1[3] = { "DMY_marker39", "DMY_marker20", "DMY_marker02" };
const char* raceFlagMarker2[3] = { "DMY_marker57", "DMY_marker12", "DMY_marker39" };
const char* raceFlagMarker3[3] = { "DMY_marker12", "DMY_marker34", "DMY_marker72" };
const char* raceFlagMarker4[3] = { "DMY_marker10", "DMY_marker44", "DMY_marker40" };
const char** raceFlagMarkerTbl[5] = { 0, raceFlagMarker1, raceFlagMarker2, raceFlagMarker3, raceFlagMarker4 };

inline ccDummyPosChunk* GetMarker(const char* name)
{
    return (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF(name, 0);
}

void ccSetRaceFlag(int no)
{
    ccEntryParam ep;
    ccDummyPosChunk* dmy;
    sceVu0FVECTOR rot;

    ccEntryParamClear(&ep);
    dmy = (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF(raceFlagMarkerTbl[game->GetTown()][no], 0);
    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = DEG2RAD(-0x8000);
    sceVu0CopyVector(ep.pos, dmy->pos);
    sceVu0CopyVector(ep.dirc, rot);
    ep.id = 0x2D;
    ep.type = 1;
    ep.area = 0;
    ep.areaNum = game->GetTown();
    ep.floor = game->GetFloor();
    ep.block = game->GetBlock();
    ep.entRoot = -1;
    ep.param[0] = no;
    g_entCtrl->entryObject(&ep);
}

ccRaceFlag* raceFlag[3];

ccChar* ccEntryPgFlag(ccEntry* ent)
{
    ccRaceFlag* flag;

    flag = new ccRaceFlag(ent);
    raceFlag[flag->no] = flag;
    return flag;
}

// Flags 1 and 2 recolor the flag model.
static void SetFlagClut(ccEntry* ent, ccClump* clump, int no)
{
    const char* clutName[3] = { 0, "CLT_xpflag01c1", "CLT_xpflag01c2" };
    ccStream* ccsc;
    const char* cp;
    ccMaterialChunk* mater;
    ccClutChunk* clut;

    if (no) {
        ccsc = ent->ccsc;
        cp = clutName[no];
        if (*cp) {
            mater = (ccMaterialChunk*)ccsc->GetChunkAdrsF("MAT_clut", 0);
            clut = (ccClutChunk*)ccsc->GetChunkAdrsF(cp, 0);
            clump->Duplicate(0x2000);
            clump->ChangeClut(clut, mater);
        }
    }
}

ccRaceFlag::ccRaceFlag(ccEntry* ent)
{
    ccEntryParam* lep;

    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);
    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);
    gimId = lep->id;
    SetBaseParam(ccGetGimmickParam(0x2D));
    no = lep->param[0];
    ccsc = ent->ccsc;
    clump = new ccClump((ccClumpChunk*)GetChunk(ccsc, "CMP_trall"));
    SetFlagClut(ent, clump, no);
    anm = new ccAnm;
    anm->SetLightEnv(LIGHT_ENV_GLOBAL);
    anm->ApplyClump(clump, ccsc);
    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xpflnut0", 0), 0);
    anm->SetFogSw(0);
    deleteCmnd(1);
    actNum = 2;
    unk1E4 = 0;
    passFlag = 0;
    cnt = 0;
    fadeAlpha = 1.0f;
}

unsigned char ccRaceFlag::main()
{
    float rate;

    ccTransPosW2P(posP, pos);
    if (PC_IsFixedTick()) {
        switch (actNum) {
        case 0:
            if (plDist < 200.0f) {
                fadeFlag = 2;
                fadeCnt = 15;
                actNum = 1;
                ccSeOn3D(0xF0, pos);
                passFlag = 1;
                ccPassGusoRaceFlag(no);
                cnt = 0;
                effOpenBox(pos);
            }
            fadeAlpha = 1.0f;
            break;
        case 1:
            if (cnt++ > 15) {
                actNum = 2;
                cnt = 0;
            }
            fadeAlpha -= 1.0f / 15.0f;
            if (fadeAlpha < 0.0f) {
                fadeAlpha = 0.0f;
            }
            break;
        case 2:
            fadeAlpha = 0.0f;
            break;
        }
    }

    if (plDist < 8500.0f && actNum != 2) {
        anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);
        rate = ccGetCameraTransparency(pos, 0.0f, 0.0f, 7000.0f, 600.0f);
        rate *= setTransparency;
        (ccDrawEnv::active)->SetShadowAlpha(rate);
        ccDrawEnv::active->shadowLength = base->height + 2.0f * base->height;
        anm->localtp = rate;
        worldman->SetActiveLayer(5);
        anm->SetMatrix_PosRotZYX(pos, dirc);
        anm->Draw();
        worldman->SetActiveLayer(0);
        (ccDrawEnv::active)->ResetShadowAlpha(0x80);
        effect();
    }
    return 0;
}

float ccRaceFlag::GetAlpha()
{
    return fadeAlpha;
}

void ccRaceFlag::effect()
{
}

// Positions by server: the ride's start, the goal, the goal camera and the
// player's place after the race.
sceVu0FVECTOR raceStartPos[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f },          { -1053.387f, -6024.298f, 0.0f, 1.0f }, { -2902.544f, -3602.701f, 1.0f, 1.0f },
    { 0.0f, -6612.764f, -400.0f, 1.0f }, { 1000.0f, -3363.56f, 0.0f, 1.0f },
};
short raceStartDirc[5] = { 0x0, 0x4000, 0x4000, -0x8000, -0x5C00 };
sceVu0FVECTOR raceGoalPos[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f },         { -1586.93f, -5505.16f, 0.0f, 1.0f }, { -3486.2f, -3325.04f, 2.0f, 1.0f }, { -25.91f, -7438.29f, -337.99f, 1.0f },
    { 702.72f, -2614.17f, 1.0f, 1.0f },
};
sceVu0FVECTOR raceGoalDirc[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.72f, 0.0f }, { 0.0f, 0.0f, 1.5f, 0.0f }, { 0.0f, 0.0f, 1.5f, 0.0f }, { 0.0f, 0.0f, 1.65f, 0.0f },
};
sceVu0FVECTOR raceGoalCamPos[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f },          { -832.81f, -5619.31f, 124.21f, 1.0f }, { -2745.63f, -3667.81f, 206.7f, 1.0f }, { 307.17f, -6652.03f, -54.47f, 1.0f },
    { 941.0f, -3552.84f, 263.0f, 1.0f },
};
sceVu0FVECTOR raceGoalCamView[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f },
    { -1331.98f, -5639.66f, 144.52f, 1.0f },
    { -3226.85f, -3545.01f, 148.03f, 1.0f },
    { 141.76f, -7121.28f, -103.86f, 1.0f },
    { 899.29f, -3057.95f, 205.17f, 1.0f },
};
// Heights of the countdown and result models in front of the camera.
float raceCountHeight[5] = { 0.0f, 250.0f, 250.0f, -200.0f, 250.0f };
float raceResultHeight[5] = { 0.0f, 150.0f, 150.0f, -100.0f, 200.0f };
sceVu0FVECTOR raceEndPos[5] = {
    { 0.0f, 0.0f, 0.0f, 1.0f },         { -1883.66f, -5645.44f, 0.0f, 1.0f }, { -3510.78f, -3525.42f, 2.0f, 1.0f }, { -73.68f, -7601.63f, -338.0f, 1.0f },
    { 924.32f, -2549.96f, 1.0f, 1.0f },
};
// Result models by placing.
const char* raceCupAnmName[4] = { "", "ANM_xp_cup1_a", "ANM_xp_cup2_a", "ANM_xp_cup3_a" };
const char* raceRankAnmName[4] = { "", "ANM_xp_1st_a", "ANM_xp_2nd_a", "ANM_xp_3rd_a" };

static void GetCameraFront(float* pos, float* rot, float dist, float z);

static inline void SetPlayerPos(float* p)
{
    sceVu0CopyVector(plw.pw->pos, p);
}

static inline void SetPlayerDirc(float* d)
{
    sceVu0CopyVector(plw.pw->dirc, d);
}

ccGusoRace::ccGusoRace()
{
    course = -1;
    server = game->server;
    countCnt = 0;
    countNum = 4;
    step = 0;
    goalStep = 0;
    cnt = 0;
    dispTime.hour = 0;
    dispTime.min = 0;
    dispTime.sec = 0;
    dispTime.frac = 0;
    startFlag = 0;
    finishFlag = 0;
    overFlag = 0;
    retryFlag = 0;
    endFlag = 0;
    time = 0;
    sceneStep = 0;
    splitTime[0] = splitTime[1] = splitTime[2] = 0;
    flagNum = 0;
    flagOrder[0] = flagOrder[1] = flagOrder[2] = -1;
    rank = 0;
    flag[0] = raceFlag[0];
    flag[1] = raceFlag[1];
    flag[2] = raceFlag[2];

    modelLayer = new ccLayer(200, sysLayer.view);
    modelLayer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
    hudLayer = new ccLayer(100, sysLayer.view);
    hudLayer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);

    countCcs = ccStream::GetCCSAdrs("xp_text");
    countAnm = new ccAnm;
    countAnm->SetAnm((ccAnmChunk*)countCcs->GetChunkAdrsF("ANM_xp_count_a", 0), 0);
    countAnm->SetFogSw(0);
    chnutCcs = ccStream::GetCCSAdrs("xp_cup");
    chnutAnm = new ccAnm;
    chnutAnm->SetAnm((ccAnmChunk*)chnutCcs->GetChunkAdrsF("ANM_xpchnut0", 0), 0);
    chnutAnm->SetFogSw(0);
    cupAnm = 0;
    rankAnm = 0;
    outAnm = 0;
    overAnm = 0;

    textCcs = ccStream::GetCCSAdrs("xp_text");
    timeMask = new ccMask(8, 0);
    timeMask->SetDrawLayer(hudLayer);
    timeMask->SetTex("xp_text", "TEX_xp_tim_1", 1);
    flagMask[0] = new ccMask(1, 0);
    flagMask[0]->SetDrawLayer(hudLayer);
    flagMask[0]->SetTex("xp_text", "TEX_xpflag02", 1);
    flagMask[1] = new ccMask(1, 0);
    flagMask[1]->SetDrawLayer(hudLayer);
    flagMask[1]->SetTex("xp_text", "TEX_xpflag03", 1);
    flagMask[2] = new ccMask(1, 0);
    flagMask[2]->SetDrawLayer(hudLayer);
    flagMask[2]->SetTex("xp_text", "TEX_xpflag04", 1);
    timeMask2[0] = new ccMask(8, 0);
    timeMask2[0]->SetDrawLayer(hudLayer);
    timeMask2[0]->SetTex("xp_text", "TEX_xp_tim_1", 1);
    timeMask2[1] = new ccMask(8, 0);
    timeMask2[1]->SetDrawLayer(hudLayer);
    timeMask2[1]->SetTex("xp_text", "TEX_xp_tim_1", 1);
    timeMask2[2] = new ccMask(8, 0);
    timeMask2[2]->SetDrawLayer(hudLayer);
    timeMask2[2]->SetTex("xp_text", "TEX_xp_tim_1", 1);
    unkA8 = 0;
    lastCourse = 0;
}

ccGusoRace::~ccGusoRace()
{
    delete modelLayer;
    delete hudLayer;
    delete countAnm;
    delete chnutAnm;
    delete timeMask;
    delete flagMask[0];
    delete flagMask[1];
    delete flagMask[2];
    delete timeMask2[0];
    delete timeMask2[1];
    delete timeMask2[2];
    if (cupAnm) {
        delete cupAnm;
    }

    if (rankAnm) {
        delete rankAnm;
    }

    // Retail tests outAnm and overAnm but deletes cupAnm and rankAnm again.
    if (outAnm) {
        delete cupAnm;
    }

    if (overAnm) {
        delete rankAnm;
    }
}

// Ride tuning by course, and by server for course 0.
ccGusoRaceTune raceCourseTune[9] = {
    { 55.0f, 0.6f, 0.06f, 0.09f }, { 62.0f, 0.3f, 0.05f, 0.05f }, { 50.0f, 1.0f, 0.1f, 0.125f }, { 60.0f, 0.2f, 0.04f, 0.08f }, { 50.0f, 1.0f, 0.1f, 0.125f },
    { 62.0f, 1.0f, 0.08f, 0.08f }, { 70.0f, 0.2f, 0.04f, 0.03f }, { 60.0f, 1.0f, 0.04f, 0.08f }, { 53.0f, 1.0f, 0.08f, 0.1f },
};
ccGusoRaceTune raceServerTune[5] = {
    { 0.0f, 0.0f, 0.0f, 0.0f }, { 55.0f, 0.6f, 0.06f, 0.09f }, { 52.0f, 0.4f, 0.06f, 0.09f }, { 65.0f, 0.8f, 0.05f, 0.05f }, { 56.0f, 0.6f, 0.05f, 0.08f },
};

void ccGusoRace::StartRace()
{
    sceVu0FVECTOR camPos;
    sceVu0FVECTOR camView;
    sceVu0FVECTOR rot;
    int i;

    ccPgBgmInit();
    fade = ccMenu->menuFade;
    fadeNo = fade->EntryFade(30, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
    do {
        ccBreathThread(1);
    } while (fade->CheckFade(fadeNo));

    SetPlayerPos(raceStartPos[server]);
    ZERO_VECTOR(rot);
    rot[2] = DEG2RAD(raceStartDirc[server]);
    SetPlayerDirc(rot);
    plw.pauseSW = 1;
    ccPuccigusoStart(course);
    OpeningDemo();

    changeCamera(1);
    cameraSoftReset();
    ccBreathThread(1);
    cameraGetPos(camPos, camID);
    cameraGetView(camView, camID);
    changeCamera(3);
    cameraSetPos(camPos, camID);
    cameraSetView(camView, camID);
    SetMapStatus(3, ccMenu);

    for (i = 0; i < std::ssize(flag); i++) {
        flag[i]->fadeFlag = 1;
        flag[i]->fadeCnt = 5;
        flag[i]->actNum = 0;
        flag[i]->passFlag = 0;
    }

    if (course) {
        SetTune(&raceCourseTune[course]);
    }
    else {
        SetTune(&raceServerTune[server]);
    }
    lastCourse = course;

    fade->ContinueFade(fadeNo, 30, 0);
    do {
        ccBreathThread(1);
    } while (fade->CheckFade(fadeNo));
    fade->DeleteFade(fadeNo);
}

// Opening demo cameras by course, and by server for course 0.
sceVu0FVECTOR raceCourseCamView[9] = {
    { 3366.51f, -4182.74f, 189.49f, 1.0f }, { 3383.06f, 128.09f, 127.48f, 0.0f },   { -2917.88f, -938.3f, 99.1f, 0.0f },
    { 304.38f, 5293.4f, 188.77f, 0.0f },    { -3442.39f, 5871.11f, 111.41f, 0.0f }, { 6443.66f, 1422.66f, -51.47f, 0.0f },
    { -4000.0f, 9240.18f, -300.0f, 0.0f },  { 604.96f, 1325.52f, 119.2f, 0.0f },    { -403.51f, 4535.63f, 195.88f, 0.0f },
};
sceVu0FVECTOR raceCourseCamPos[9] = {
    { 3606.64f, -4607.38f, 300.0f, 1.0f },  { 3453.77f, -56.94f, 304.87f, 0.0f },   { -2574.47f, -1280.2f, 222.34f, 0.0f },
    { 154.21f, 4826.39f, 285.47f, 0.0f },   { -3029.94f, 5634.53f, 266.07f, 0.0f }, { 6514.97f, 1895.91f, 93.25f, 0.0f },
    { -3594.58f, 8938.5f, -154.29f, 0.0f }, { 563.41f, 1814.56f, 214.63f, 0.0f },   { 50.98f, 4379.08f, 333.44f, 0.0f },
};
sceVu0FVECTOR raceServerCamView[5] = {
    { 0.0f, 0.0f, 0.0f, 0.0f },           { 3257.13f, -3907.46f, 113.0f, 1.0f }, { 2955.76f, -3326.79f, 191.28f, 1.0f },
    { 194.3f, -1530.06f, 141.72f, 1.0f }, { -45.75f, -1984.0f, 191.26f, 1.0f },
};
sceVu0FVECTOR raceServerCamPos[5] = {
    { 0.0f, 0.0f, 0.0f, 0.0f },           { 3517.09f, -4296.35f, 289.57f, 1.0f }, { 2473.25f, -3444.17f, 249.63f, 1.0f },
    { 563.1f, -1840.98f, 273.27f, 1.0f }, { 318.84f, -2031.59f, 318.74f, 1.0f },
};

// The Grunty (pgbreed) and the race menu advance scenes 2 to 4.
void ccGusoRace::OpeningDemo()
{
    do {
        switch (sceneStep) {
        case 0:
            changeCamera(3);
            if (course) {
                cameraSetPos(raceCourseCamPos[course], camID);
                cameraSetView(raceCourseCamView[course], camID);
            }
            else {
                cameraSetPos(raceServerCamPos[server], camID);
                cameraSetView(raceServerCamView[server], camID);
            }
            sceneStep++;
            fade->ContinueFade(fadeNo, 30, 0);
            ccBgmPlay(3);
            break;
        case 1:
            do {
                ccBreathThread(1);
            } while (fade->CheckFade(fadeNo));
            fade->DeleteFade(fadeNo);
            sceneStep++;
            cnt = 0;
            break;
        case 5:
            if (!PC_IsFixedTick()) {
                break;
            }
            if (cnt == 30) {
                fade = ccMenu->menuFade;
                fadeNo = fade->EntryFade(30, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
            }
            if (cnt > 60) {
                cnt = 0;
                sceneStep++;
            }
            else {
                cnt++;
            }
            break;
        case 2:
        case 3:
        case 4:
        case 6:
            break;
        }
        ccBreathThread(1);
    } while (sceneStep != 6);
    ccBgmStop();
}

void ccGusoRace::CountDown()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;

    if (countNum == 0) {
        step++;
        startFlag = 1;
        plw.pauseSW = 0;
        changeCamera(1);
        SetMapStatus(1, ccMenu);
        ccBgmPlay(0);
    }

    if (!startFlag && PC_IsFixedTick()) {
        countCnt++;
        if (countCnt > 29) {
            countNum--;
            countCnt = 0;
            switch (countNum) {
            case 3:
                ccSeOn(0xEC);
                break;
            case 2:
                ccSeOn(0xED);
                break;
            case 1:
                ccSeOn(0xEE);
                break;
            case 0:
                ccSeOn(0xEF);
                break;
            }
        }
    }

    GetCameraFront(pos, rot, -800.0f, raceCountHeight[server]);
    ccLayer::active = modelLayer;
    countAnm->AnimateForward();
    countAnm->SetMatrix_PosRotZYX(pos, rot);
    countAnm->Draw();
    worldman->SetActiveLayer(0);
}

void ccGusoRace::Main()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    sceVu0FVECTOR dirc;
    ccDummyPosChunk* dmy;
    int i;

    StartRace();
    do {
        ccBreathThread(1);
        switch (step) {
        case 0:
            CountDown();
            break;
        case 1:
            if (countNum < 30) {
                if (PC_IsFixedTick()) {
                    countNum++;
                }
                GetCameraFront(pos, rot, -800.0f, raceCountHeight[server]);
                ccLayer::active = modelLayer;
                countAnm->AnimateForward();
                countAnm->SetMatrix_PosRotZYX(pos, rot);
                countAnm->Draw();
                worldman->SetActiveLayer(0);
            }
            if (finishFlag == 1) {
                step++;
            }
            break;
        case 2:
            if (flagNum == 3) {
                Goal();
            }
            else {
                TimeOver();
            }
            break;
        case 3:
            break;
        }
        DrawTime();
        Retry();
    } while (!overFlag);

    fade = ccMenu->menuFade;
    fadeNo = fade->EntryFade(30, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
    do {
        ccBreathThread(1);
    } while (fade->CheckFade(fadeNo));
    ccBgmStop();
    endFlag = 1;
    sceneStep = 7;
    changeCamera(1);
    SetPanelStatus(1, ccMenu);
    SetMapStatus(1, ccMenu);
    ccSnd->pgBgmFlag = 0;
    ccSqPlayFade(1, 0x100, 30);

    for (i = 0; i < std::ssize(flag); i++) {
        flag[i]->fadeFlag = 2;
        flag[i]->fadeCnt = 15;
        flag[i]->passFlag = 0;
        flag[i]->cnt = 0;
        flag[i]->actNum = 1;
    }

    SetPlayerPos(raceEndPos[server]);
    dmy = (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant6", 0);
    sceVu0CopyVector(dirc, plw.pw->dirc);
    dirc[2] = ccGetDirc(raceEndPos[server], dmy->pos);
    SetPlayerDirc(dirc);
    ccBreathThread(1);
    cameraSoftReset();

    fade->ContinueFade(fadeNo, 30, 0);
    do {
        ccBreathThread(1);
    } while (fade->CheckFade(fadeNo));
    fade->DeleteFade(fadeNo);
}

// All three flags passed.
void ccGusoRace::Goal()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;

    switch (goalStep) {
    case 0:
        plw.pauseSW = 1;
        if (PC_IsFixedTick() && cnt++ > 30) {
            goalStep++;
            cnt = 0;
        }
        break;
    case 1:
        fade = ccMenu->menuFade;
        fadeNo = fade->EntryFade(30, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
        do {
            ccBreathThread(1);
        } while (fade->CheckFade(fadeNo));

        ccSetPuccigusoPos(raceGoalPos[server], raceGoalDirc[server]);
        SetPlayerPos(raceGoalPos[server]);
        SetPlayerDirc(raceGoalDirc[server]);
        changeCamera(3);
        cameraSetPos(raceGoalCamPos[server], camID);
        cameraSetView(raceGoalCamView[server], camID);
        stopRate = 1.0f;
        SetResult();
        ccBgmStop();
        SetMapStatus(3, ccMenu);

        fade->ContinueFade(fadeNo, 30, 0);
        do {
            ccBreathThread(1);
        } while (fade->CheckFade(fadeNo));
        fade->DeleteFade(fadeNo);

        if (rank) {
            if (rank == 4) {
                goalStep = 4;
                ccBgmPlay(6);
            }
            else {
                goalStep = 2;
                ccBgmPlay(4);
            }
        }
        else {
            goalStep = 3;
            ccBgmPlay(6);
        }
        break;
    case 2:
        GetCameraFront(pos, rot, -500.0f, raceResultHeight[server]);
        ccLayer::active = modelLayer;
        cupAnm->AnimateForward();
        cupAnm->SetMatrix_PosRotZYX(pos, rot);
        cupAnm->Draw();
        rankAnm->AnimateForward();
        rankAnm->SetMatrix_PosRotZYX(pos, rot);
        rankAnm->Draw();
        chnutAnm->AnimateForward();
        chnutAnm->SetMatrix_PosRotZYX(pos, rot);
        chnutAnm->Draw();
        worldman->SetActiveLayer(0);
        if (PC_IsFixedTick() && cnt++ > 190) {
            goalStep = 6;
            cnt = 0;
            finishFlag = 2;
            ccBgmStop();
        }
        break;
    case 3:
        GetCameraFront(pos, rot, -500.0f, raceResultHeight[server]);
        ccLayer::active = modelLayer;
        outAnm->AnimateForward();
        outAnm->SetMatrix_PosRotZYX(pos, rot);
        outAnm->Draw();
        worldman->SetActiveLayer(0);
        if (PC_IsFixedTick() && cnt++ > 180) {
            step++;
            goalStep = 5;
            finishFlag = 2;
        }
        break;
    case 4:
        GetCameraFront(pos, rot, -500.0f, raceResultHeight[server]);
        ccLayer::active = modelLayer;
        outAnm->AnimateForward();
        outAnm->SetMatrix_PosRotZYX(pos, rot);
        outAnm->Draw();
        worldman->SetActiveLayer(0);
        if (PC_IsFixedTick() && cnt++ > 180) {
            step++;
            goalStep = 5;
            finishFlag = 2;
        }
        break;
    case 6:
        if (PC_IsFixedTick() && cnt++ > 10) {
            ccBgmPlay(5);
            step = 5;
        }
        break;
    }
}

// Places the race time and loads the result models: cup and placing for the
// top three, else ANM_xp_out_a.
void ccGusoRace::SetResult()
{
    rank = saveData->SetGusoRaceRecord(server, time, course + 145);
    if (rank) {
        if (rank < 4) {
            const int rankIdx = static_cast<unsigned char>(rank);
            cupCcs = ccStream::GetCCSAdrs("xp_cup");
            if (!cupAnm) {
                cupAnm = new ccAnm;
            }
            cupAnm->SetAnm((ccAnmChunk*)cupCcs->GetChunkAdrsF(raceCupAnmName[rankIdx], 0), 0);
            cupAnm->SetFogSw(0);
            rankCcs = ccStream::GetCCSAdrs("xp_cup");
            if (!rankAnm) {
                rankAnm = new ccAnm;
            }
            rankAnm->SetAnm((ccAnmChunk*)rankCcs->GetChunkAdrsF(raceRankAnmName[rankIdx], 0), 0);
            rankAnm->SetFogSw(0);
        }
        else {
            if (!outAnm) {
                outAnm = new ccAnm;
            }
            outAnm->SetAnm((ccAnmChunk*)textCcs->GetChunkAdrsF("ANM_xp_out_a", 0), 0);
            outAnm->SetFogSw(0);
        }
    }
    else {
        if (!outAnm) {
            outAnm = new ccAnm;
        }
        outAnm->SetAnm((ccAnmChunk*)textCcs->GetChunkAdrsF("ANM_xp_out_a", 0), 0);
        outAnm->SetFogSw(0);
    }
}

// The race stopped before every flag was passed.
void ccGusoRace::TimeOver()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;

    switch (goalStep) {
    case 0:
        plw.pauseSW = 1;
        if (PC_IsFixedTick() && cnt++ > 30) {
            goalStep++;
            cnt = 0;
        }
        break;
    case 1:
        fade = ccMenu->menuFade;
        fadeNo = fade->EntryFade(30, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, 448.0f);
        do {
            ccBreathThread(1);
        } while (fade->CheckFade(fadeNo));

        ccSetPuccigusoPos(raceGoalPos[server], raceGoalDirc[server]);
        changeCamera(3);
        cameraSetPos(raceGoalCamPos[server], camID);
        cameraSetView(raceGoalCamView[server], camID);
        stopRate = 1.0f;
        SetMapStatus(3, ccMenu);
        ccBgmStop();

        fade->ContinueFade(fadeNo, 30, 0);
        do {
            ccBreathThread(1);
        } while (fade->CheckFade(fadeNo));
        fade->DeleteFade(fadeNo);

        if (time < 18000) {
            goalStep = 3;
            finishFlag = 2;
        }
        else {
            if (!overAnm) {
                overAnm = new ccAnm;
            }
            overAnm->SetAnm((ccAnmChunk*)textCcs->GetChunkAdrsF("ANM_xp_over_a", 0), 0);
            overAnm->SetFogSw(0);
            goalStep++;
        }
        break;
    case 2:
        GetCameraFront(pos, rot, -500.0f, raceResultHeight[server]);
        ccLayer::active = modelLayer;
        overAnm->AnimateForward();
        overAnm->SetMatrix_PosRotZYX(pos, rot);
        overAnm->Draw();
        worldman->SetActiveLayer(0);
        if (PC_IsFixedTick() && cnt++ > 180) {
            step++;
            goalStep = 3;
            finishFlag = 2;
        }
        break;
    case 3:
        break;
    }
}

class ccGusoRaceDigitPos {
public:
    /* 0x0 */ int x;
    /* 0x4 */ int y;
}; /* size 0x8 */

// Screen position of each race time sprite: two digits, a colon, two digits,
// a colon, two digits.
ccGusoRaceDigitPos timeDigitPos[8] = {
    { 0x00, 0 }, { 0x10, 0 }, { 0x20, 0 }, { 0x30, 0 }, { 0x40, 0 }, { 0x50, 0 }, { 0x60, 0 }, { 0x70, 0 },
};

// Counts the race time and draws it, with each passed flag's icon and split.
void ccGusoRace::DrawTime()
{
    int num[8];
    int i;
    int j;
    ccGusoRaceTime t;

    if (startFlag && PC_IsFixedTick()) {
        dispTime = ConvTime(time);
        if (flagNum < 3 && flagOrder[static_cast<unsigned char>(flagNum)] != -1) {
            splitTime[static_cast<unsigned char>(flagNum)] = time;
            flagNum++;
        }
        if (flagNum == 3) {
            startFlag = 0;
            finishFlag = 1;
        }
        if (startFlag) {
#ifdef PC_PORT
            time += PC_FixedTicks(); // (below 30 fps a frame can carry more than one tick)
#else
            time++;
#endif
        }
        if (time > 18000) {
            startFlag = 0;
            finishFlag = 1;
            time = 18000;
        }
    }

    num[2] = num[5] = 10;
    num[0] = dispTime.min / 10;
    num[1] = (dispTime.min - num[0] * 10) % 10;
    num[3] = dispTime.sec / 10;
    num[4] = (dispTime.sec - num[3] * 10) % 10;
    num[6] = dispTime.frac / 10;
    num[7] = (dispTime.frac - num[6] * 10) % 10;
    timeMask->SetTexPos(0, 0, 8);
    timeMask->SetDrawSize(16.0f, 32.0f);
    timeMask->SetTexelSize(32, 64);
    for (i = 0; i < std::ssize(timeDigitPos); i++) {
        timeMask->SetDrawPos(timeDigitPos[i].x, timeDigitPos[i].y + 20);
        timeMask->MakePacket(num[i], 1);
    }
    timeMask->SendPacketS();

    if (flagNum) {
        for (i = 0; i < flagNum; i++) {
            auto* fm = flagMask[static_cast<unsigned char>(flagOrder[i])];
            fm->SetTexPos(0, 0, 1);
            fm->SetDrawSize(24.0f, 24.0f);
            fm->SetTexelSize(64, 64);
            fm->SetDrawPos(0, i * 24 + 60);
            fm->MakePacket(0, 1);
            fm->SendPacketS();

            t = ConvTime(splitTime[i]);
            num[0] = t.min / 10;
            num[1] = t.min % 10;
            num[3] = t.sec / 10;
            num[4] = (t.sec - num[3] * 10) % 10;
            num[6] = t.frac / 10;
            num[7] = (t.frac - num[6] * 10) % 10;
            timeMask2[i]->SetTexPos(0, 0, 8);
            timeMask2[i]->SetDrawSize(12.0f, 24.0f);
            timeMask2[i]->SetTexelSize(32, 64);
            for (j = 0; j < std::ssize(num); j++) {
                timeMask2[i]->SetDrawPos(j * 12 + 34, i * 24 + 64);
                timeMask2[i]->MakePacket(num[j], 1);
            }
            timeMask2[i]->SendPacketS();
        }
    }
}

ccGusoRaceTime ccGusoRace::ConvTime(short t)
{
    ccGusoRaceTime tm;

    tm.hour = t / 108000;
    t -= tm.hour * 108000;
    tm.min = t / 1800;
    t -= tm.min * 1800;
    tm.sec = t / 30;
    t -= tm.sec * 30;
    tm.frac = t * 100 / 30;
    return tm;
}

void ccGusoRace::Retry()
{
    sceVu0FVECTOR rot;

    if (retryFlag) {
        server = game->server;
        countCnt = 0;
        countNum = 4;
        step = 0;
        goalStep = 0;
        cnt = 0;
        dispTime.hour = 0;
        dispTime.min = 0;
        dispTime.sec = 0;
        dispTime.frac = 0;
        startFlag = 0;
        finishFlag = 0;
        overFlag = 0;
        retryFlag = 0;
        time = 0;
        splitTime[0] = splitTime[1] = splitTime[2] = 0;
        flagNum = 0;
        flagOrder[0] = flagOrder[1] = flagOrder[2] = -1;
        rank = 0;
        sceneStep = 0;
        countAnm->SetAnm((ccAnmChunk*)countCcs->GetChunkAdrsF("ANM_xp_count_a", 0), 0);
        chnutAnm->SetAnm((ccAnmChunk*)chnutCcs->GetChunkAdrsF("ANM_xpchnut0", 0), 0);
        if (ccCheckPucciguso()) {
            ZERO_VECTOR(rot);
            rot[2] = DEG2RAD(raceStartDirc[server]);
            ccSetPuccigusoPos(raceStartPos[server], rot);
        }
        StartRace();
    }
}

static ccTscb* gusoRaceThread;
ccGusoRace* gusoRace;

void ccThGusoRace(ccTscb* tsm)
{
    tsm->name = "PG_RACE";
    tsm->param[2] = 0;

    gusoRace = new ccGusoRace;
    gusoRace->course = tsm->param[0];
    gusoRace->Main();
    do {
        tsm->Breath(1);
    } while (ccCheckPucciguso());

    ccMenu->forbid = 0;
    delete gusoRace;
    gusoRaceThread = 0;
    gusoRace = 0;
    ccDeleteThread(tsm);
}

void ccPassGusoRaceFlag(int no)
{
    if (gusoRace) {
        gusoRace->flagOrder[static_cast<unsigned char>(gusoRace->flagNum)] = no;
    }
}

unsigned char ccCheckGusoRaceEnd()
{
    if (gusoRace) {
        return gusoRace->endFlag;
    }
    return 0;
}

unsigned char ccCheckGusoRace()
{
    if (game->area) {
        return 0;
    }
    if (gusoRace) {
        return 1;
    }
    return 0;
}

void ccInitGusoRace()
{
    int i;

    gusoRaceThread = 0;
    gusoRace = 0;
    for (i = 0; i < std::ssize(raceFlag); i++) {
        raceFlag[i] = 0;
    }
}

void ccStartGusoRace(int course)
{
    if (game->area == 0 && gusoRaceThread == 0) {
        gusoRaceThread = ccStartThread(ccThGusoRace, 0x3F, 0x1000);
        gusoRaceThread->param[0] = course;
    }
}

// A position dist ahead of the camera, level with it, at height z (0 keeps the
// camera's), and a rotation facing back at the camera.
static void GetCameraFront(float* pos, float* rot, float dist, float z)
{
    sceVu0FVECTOR v;
    sceVu0FMATRIX m;
    sceVu0FVECTOR camRot;
    sceVu0FVECTOR camPos;
    unsigned short ang;

    cameraGetRot(camRot, camID);
    camRot[1] = 0.0f;
    camRot[3] = 1.0f;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrix(m, m, camRot);
    ZERO_VECTOR(v);
    v[0] = 0.0f;
    v[1] = dist;
    v[2] = 0.0f;
    cameraGetPos(camPos, camID);
    sceVu0ApplyMatrix(v, m, v);
    camPos[0] += v[0];
    camPos[1] += v[1];
    if (z != 0.0f) {
        camPos[2] = z;
    }
    else {
        camPos[2] += v[2];
    }
    camPos[3] = 1.0f;
    sceVu0CopyVector(pos, camPos);
    ang = RAD2DEG(camRot[2]);
    ang += 0x8000;
    rot[0] = 0.0f;
    rot[1] = camRot[1];
    rot[2] = DEG2RAD(ang);
    rot[3] = 1.0f;
}

ccGusoRaceRecord gusoRaceRecord[4][3] = {
    { { "Balmung", 0x258, 0x92 }, { "Gardenia", 0x272, 0x92 }, { "Cima", 0x286, 0x93 } },
    { { "Balmung", 0x22F, 0x94 }, { "Moonstone", 0x241, 0x95 }, { "Edajima", 0x259, 0x91 } },
    { { "Balmung", 0x1F4, 0x91 }, { "Nuke Usagimaru", 0x216, 0x96 }, { "Hayate", 0x21D, 0x97 } },
    { { "Balmung", 0xF8, 0x98 }, { "Crim", 0x102, 0x98 }, { "Culhwch", 0x10E, 0x99 } },
};
ccGusoRaceRival gusoRaceRival[4][3] = {
    { { 0x92, { 3, 1, 1 } }, { 0x93, { 1, 3, 3 } }, { 0x91, { 2, 2, 2 } } },
    { { 0x94, { 3, 0, 0 } }, { 0x95, { 1, 3, 3 } }, { 0x91, { 2, 1, 2 } } },
    { { 0x96, { 1, 3, 3 } }, { 0x97, { 3, 0, 0 } }, { 0x91, { 2, 2, 1 } } },
    { { 0x98, { 3, 2, 0 } }, { 0x99, { 1, 3, 3 } }, { 0x91, { 2, 1, 3 } } },
};

ccGusoRaceRecord* ccGetGusoRaceRecord(int course)
{
    return gusoRaceRecord[course - 1];
}

ccGusoRaceRival* ccGetGusoRaceRival(int course)
{
    return gusoRaceRival[course - 1];
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/pgrace_registry.inc" // (the asset tools' text and tables)
#endif
