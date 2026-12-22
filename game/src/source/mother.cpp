#include "pc_room.h"
#include "pc_language.h"
#include "source/itemtbl.h"
#include "source/savext.h"
#include <iterator>
#include "source/constants.h"
#include "source/namemsg.h"
#include "source/calc.h"
#include "source/dtmenu.h"
#include "source/effect.h"
#include "source/particle.h"
#include "source/demo.h"


// Current active volume (1 = Infection, 2 = Mutation, 3 = Outbreak, 4 = Quarantine)
int volumeNum = 1;

#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/desktop.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/evmng.h"
#include "source/filelib.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/pgbreed.h"
#include "source/sdmng.h"
#include "source/testhook.h"
#include "system/sysmem.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/sndSYS.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include "source/stream.h"
#include "source/toppage.h"
#include "source/wavetbl.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

unsigned char ResetOpFlg;
ccGame* game;
static bool sWorldLoaded;

extern "C" void PC_OverlayLoaded(bool world);
const imoq::TestWorldHooks* PC_TestWorldHooks();
void PC_RefreshLayerScreens();
void PC_LeaveWorld();
void PC_InfectionOverlay(GameOverlay overlay); // port/game/infection_ap.cpp
bool PC_InfectionSave(); // ... a save that plays Archipelago-Infection

static void ccThMotherDelete(void* data);
static void ccSetupDemo();
static void ccSetupDesktop();
static void ccSetupToppage();
static void ccSetupNewGame();
void PC_CardSaveInPlay(); // port/game/net_saves.cpp: back at the title, a server's character is put away
static void ccSetupGameCtrl();
static void ccSetFileListDemo();
static void ccSetFileListDesktop();
static void ccSetFileListToppage();

static inline void SetEnableReset(int f, ccGame* g)
{
    g->enableReset = f;
}

static inline void SetGameStart(unsigned char f, ccSound* s)
{
    s->gameStart = f;
}

static inline void FlipOn(ccGame* g)
{
    fontOnFlip();
    g->layer->OnFlipExcept();
}

static inline void WakeFlipOn(ccGame* g)
{
    ccWakeAllThread();
    ccBreathThread(1);
    FlipOn(g);
}

static inline void FlipOff(ccGame* g)
{
    fontOffFlip();
    g->layer->OffFlipExcept();
    DecFlip(&ccSys->stillLayer);
    ccSleepNoSleepThread(1, 1);
}

static inline void ClearBattle(ccGame* g)
{
    g->inBattle = 0;
    g->inBattleCnt = 0;
}

static inline int PopRequest(ccGame* g)
{
    int req;

    req = g->request[0];
    g->request[0] = g->request[1];
    g->request[1] = g->request[2];
    g->request[2] = g->request[3];
    g->request[3] = 0;
    return req;
}

inline ccGame::ccGame()
{
    layer = new ccLayer(0xFE, 0);
    fade = new ccScFade;
    fade->SetDrawLayer(layer);
    Init();
}

inline ccGame::~ccGame()
{
    delete fade;
    delete layer;
}

void ccGame::Init()
{
    status = imoq::kGameStatusBoot;
    for (int& req : request) {
        req = 0;
    }

    setupMode = 0;

    for (int& cnt : gameCnt) {
        cnt = 0;
    }
    gameCntTotal = 0;
    gameCntStop = 0;

    areaLevel = 0;
    pauseFlag = 0;

    enableReset = 0;

    InitScene();
}

void ccGame::ChangeRequest(int num, int sf)
{
    for (int& req : request) {
        if (req == 0) {
            req = num;
            break;
        }
    }

    if (num != 6) {
        InitScene();
    }

    ccSnd->gameInterrupt();

    gameCnt[0] = 0;
    if (CheckSceneReplace()) {
        gameCnt[1] = 0;
    }
    if (areaPrev == 0 || areaPrev == -1) {
        gameCnt[2] = 0;
    }

    ccDisableThEvent();

    if (sf == 7) {
        FlipOff(this);
    }
}

void ccGame::InitScene()
{
    area = -1;
    areaPrev = -1;
    server = -1;
    town = -1;
    field = -1;
    dungeon = -1;
    floor = -1;
    block = -1;
    serverPrev = -1;
    townPrev = -1;
    fieldPrev = -1;
    dungeonPrev = -1;
    floorPrev = -1;
    blockPrev = -1;

    inBattle = 0;
    inBattleCnt = 0;
    inBattleDist = 2200.0f;
}

void ccGame::ChangeScene(int a, int t, int fd, int d, int f, int b)
{
    townPrev = town;
    if (t >= -1) {
        town = t;
        saveData->lastTown = t;
    }

    serverPrev = server;
    server = town;

    fieldPrev = field;
    if (fd >= -1) {
        field = fd;
    }

    dungeonPrev = dungeon;
    if (d >= -1) {
        dungeon = d;
    }

    floorPrev = floor;
    if (f >= -1) {
        floor = f;
    }

    blockPrev = block;
    if (b >= -1) {
        block = b;
    }

    areaPrev = area;
    if (a >= -1) {
        area = a;
    }

    inBattle = 0;
    inBattleCnt = 0;
    inBattleDist = 2200.0f;

    PC_RoomTime("request", area, block);
    ChangeRequest(6, 7);
}

void ccGame::ChangeArea(int a, int n)
{
    switch (a) {
    case 0:
        ChangeScene(0, n, -1, -1, -1, -1);
        break;
    case 1:
        ChangeScene(1, -2, n, -1, -1, -1);
        break;
    case 2:
        ChangeScene(2, -2, -2, n, 0, 0);
        break;
    default:
        ChangeScene(0, 0, -1, -1, -1, -1);
        break;
    }
}

static inline void FadeScreen(int& fn, int t, int c0, int c1)
{
    fn = game->fade->EntryFade(t, c0, c1, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
}

int ccGame::CheckSceneReplace()
{
    if (CompArea() == 0) {
        return 1;
    }
    if (CompTown() == 0) {
        return 1;
    }
    if (CompField() == 0) {
        return 1;
    }
    if (CompDungeon() == 0) {
        return 1;
    }
    return 0;
}

int ccGame::CompArea()
{
    int ret = 0;
    if (area == areaPrev) {
        ret = 1;
    }
    return ret;
}

int ccGame::CompTown()
{
    int ret = 0;
    if (town == townPrev) {
        ret = 1;
    }
    return ret;
}

int ccGame::CompField()
{
    int ret = 0;
    if (field == fieldPrev) {
        ret = 1;
    }
    return ret;
}

int ccGame::CompDungeon()
{
    int ret = 0;
    if (dungeon == dungeonPrev) {
        ret = 1;
    }
    return ret;
}

void ccGame::SetInBattle(int n)
{
    if (inBattleCnt <= 0) {
        if (inBattle != n) {
            inBattleCnt = 60;
            if (inBattle == 1 && n == 0) {
                n = 2;
            }
            inBattle = n;
        }
    }
    else if (PC_IsFixedTick()) {
        inBattleCnt--;
    }
}

int ccGetVolumeFromClearFlag(int clearFlag)
{
    int vol = clearFlag + 1;
    if (vol < kMinVolume) {
        return kMinVolume;
    }
    if (vol > kMaxVolume) {
        return kMaxVolume;
    }
    return vol;
}

// A cleared Vol. 1-3 save that hasn't gone on: the next volume's first event isn't complete (LoadGame
// completes it). The game stays in the cleared volume, as each volume's own disc did after its credits.
bool ccSaveBetweenVolumes(const ccSaveData* save)
{
    const int clears = save->clearFlag;
    return clears >= kMinVolume && clears < kMaxVolume && !save->parodyFlag && !(save->eventFlag[clears * imoq::kEventBankStride] & imoq::kEventCompleteBit);
}

int ccGetVolumeFromSave(const ccSaveData* save)
{
    return ccSaveBetweenVolumes(save) ? save->clearFlag : ccGetVolumeFromClearFlag(save->clearFlag);
}

void ccSyncVolumeFromSave()
{
    if (saveData) {
        volumeNum = PC_InfectionSave() ? kMinVolume : ccGetVolumeFromSave(saveData);
    }
}

void ccResetPlayTime()
{
    if (game) {
        game->gameCnt[0] = 0;
        game->gameCnt[1] = 0;
        game->gameCnt[2] = 0;
        game->gameCntTotal = 0;

        saveData->playTime = 0;
    }
}

static inline void AddCnt(int v, ccGame* g, int i)
{
    g->gameCnt[i] += v;
    if (g->gameCnt[i] > imoq::kMaxPlayTimeFrames) {
        g->gameCnt[i] = imoq::kMaxPlayTimeFrames;
    }
}

static inline void AddTotal(int v, ccGame* g)
{
    g->gameCntTotal += v;
    if (g->gameCntTotal > imoq::kMaxPlayTimeFrames) {
        g->gameCntTotal = imoq::kMaxPlayTimeFrames;
    }
}

void ccAddPlayTime()
{
    if (game && !game->gameCntStop) {
        int vticks = PC_VBlankTicks();
        if (vticks <= 0) {
            return;
        }
        for (int i = 0; i < static_cast<int>(std::size(game->gameCnt)); i++) {
            AddCnt(vticks, game, i);
        }
        AddTotal(vticks, game);

        saveData->playTime += vticks;
        if (saveData->playTime > imoq::kMaxPlayTimeFrames) {
            saveData->playTime = imoq::kMaxPlayTimeFrames;
        }
    }
}

static void ccThMotherDelete(void* data)
{
    delete game;

    delete saveData;
    delete saveSys;

    delete eventMng;
}

// In character cells
static inline int PadConnected(ccPad* p)
{
    return p->status == 0 ? 0 : 1;
}

int PC_QuickStart(); // port/game/quickstart.cpp
int PC_QuickSignInFirst();
void PC_QuickEnterWorld();
void ccThMother(void* data)
{
    ccTscb* tsm;
    ccTscb* evTscb;
    int fn;
    ccFont* fb;
    tsm = (ccTscb*)data;
    tsm->name = "MOTHER";
    tsm->mask |= 3;
    SetDeleteFunc(tsm, ccThMotherDelete, 0);

    ccSetFileListCmn();
    ccLoadResourceFL();

    fontSetup();

    ccStartThread(ccSoundMain, 0x70, 0x1000);
    tsm->Breath(1);

    ccSndSysWait();

    ccSetFileListGcmn();
    ccLoadResourceFL();

    game = new ccGame;

    saveSys = new ccSaveSys;
    saveData = new ccSaveData;

    eventMng = new ccEvent;
    evTscb = ccStartThread(ccThEvent, 0x20, 0x1000);
    tsm->Breath(1);
restart:

    ccAllSoundOff();

    SetStatus(0, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    cc3d->Reset();
    tsm->Breath(2);

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccSys->SetFrameRate(1);

    ccSetFileListGcmn();
    ccFileExistCheck(0);

    volumeNum = kMinVolume;
    game->Init();
    saveData->Init(1);
    PC_CardSaveInPlay();
    eventMng->Init();

    ccStartEvent(volumeNum, 0);
    if (PC_QuickStart()) { // --quick-start: a save straight into The World
        if (PC_QuickSignInFirst()) {
            game->ChangeRequest(3, 7); // (by the desktop: The World's sign-in first, port/game/quickstart.cpp)
        }
        else {
            PC_QuickEnterWorld();
        }
    }
    else
        game->ChangeRequest(2, 7);
    while (1) {
        const int req = PopRequest(game);
        if (req) {
            ccTestOnScene(req);
        }
        switch (req) {
        case 1:
            goto restart;
        case 2:

            ccSetupDemo();

            break;
        case 3:

            ccSetupDesktop();

            break;
        case 4:

            ccSetupToppage();

            break;
        case 5:

            ccSetupNewGame();
            break;
        case 6:

            ccSetupGameCtrl();

            break;
        case 0x1000:

            FlipOn(game);
            ccDeleteAllThread();

            break;
        default:

            if (eventMng->enablePhase >= 4) {
                if (!game->pauseFlag) {
#ifdef IMOQ_HEADLESS
                    // Headless (a server, a scripted run): no pad is ever plugged in, so no pause for it.
                    if (0) {
#else
                    if (PadConnected(&ccSys->pad[0]) == 0) {
#endif
                        FlipOff(game);
                        evTscb->mask &= ~2;
                        ccSleepThread(evTscb);
                        fn = game->fade->EntryFade(1, 0, 0x58000000, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
                        while (1) {
                            game->fade->SendPacket();
                            fb = font;
                            font = fontSys;
                            font->SetType(1);
                            font->SetAlpha(0x80);
                            font->SetLocate(16.0f, 10.0f);
                            font->SetColor(20);
                            font->MakePacketStr((char*)PC_Tr("P A U S E"), 0);
                            font->SetType(0);
                            if (PadConnected(&ccSys->pad[0])) {
                                font->SetLocate(18.0f, 16.0f);
                                font->MakePacketStr((char*)PC_Tr("START button: Return to game"), 0);
                                font->SetColor(7);
                                if (ccSys->pad[0].push & SCE_PADstart) {
                                    break;
                                }
                            }
                            font = fb;
                            tsm->Breath(1);
                        }
                        game->fade->DeleteFade(fn);
                        WakeFlipOn(game);
                        ccWakeThread(evTscb);
                        evTscb->mask |= 2;
                    }
                }
            }
            break;
        }

        ccTestOnFrame();
        tsm->Breath(1);
    }
}

void ccLoadOverlay(GameOverlay overlay)
{
    bool world = overlay == GameOverlay::World;
    PC_OverlayLoaded(world);
    PC_RefreshLayerScreens();
    if (overlay == GameOverlay::Title || overlay == GameOverlay::Desktop) {
        PC_LeaveWorld();
    }

    ccTestWorld = nullptr;
    if (sWorldLoaded) {
        usize before = ccHeap::useSize;
        ccReleaseGcmnHeap();
        ccTestHook.overlayReleases = ccTestHook.overlayReleases + 1;
        ccTestHook.overlayFreed = static_cast<int>(before - ccHeap::useSize);
    }

    // Keep the original one-frame handoff between overlays.
    ccBreathThread(1);
    sWorldLoaded = world;
    PC_InfectionOverlay(overlay);
    if (world) {
        ccTestWorld = PC_TestWorldHooks();
    }
}

static void ccSetupDemo()
{
    ccAllSoundOff();

    game->enableReset = 0;

    SetStatus(1, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    cc3d->Reset();
    ccBreathThread(2);

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccSys->SetFrameRate(1);

    ccSndSQLoad(7);
    ccLoadOverlay(GameOverlay::Demo);

    saveData->NewGame(1);

    ccSetFileListDemo();
    ccLoadResourceFL();

    ccStartThread(ccThDemo, 0x21, 0x1000);
    ccStartThread(ccThDtMenu, 0x21, 0x1000);

    ccSndBgmCtrl();
}

static void ccSetupDesktop()
{
    game->enableReset = 0;

    SetStatus(2, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    cc3d->Reset();
    ccBreathThread(2);

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccStartThEvent();

    ccEnableThEvent(0);
    if (game->request[0]) {
        return;
    }

    ccLoadOverlay(GameOverlay::Desktop);

    ccSetFileListDesktop();

    ccFileExistCheck(0);

    ccAllSoundOff();

    ccEnableThEvent(2);
    if (game->request[0]) {
        return;
    }

    ccSndChangeData(&Wave[static_cast<unsigned char>(saveData->dtBgm)], -1);

    ccLoadResourceFL();

    ccSys->SetFrameRate(1);

    SetEnableReset(1, game);

    ccStartThread(ccThDtMenu, 0x21, 0x1000);
    ccStartThread(ccThDesktop, 0x21, 0x4000);

    ccEnableThEvent(4);
    if (game->request[0]) {
        return;
    }

    scFadeDef->Init();

    SetGameStart(1, ccSnd);
    ccSndBgmCtrl();
}

static void ccSetupToppage()
{
    game->enableReset = 0;

    SetStatus(3, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    cc3d->Reset();
    ccBreathThread(2);

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccStartThEvent();

    ccEnableThEvent(0);
    if (game->request[0]) {
        return;
    }

    ccLoadOverlay(GameOverlay::Title);

    ccSetFileListToppage();

    ccFileExistCheck(0);
    PC_RoomTime("file list");

    ccEnableThEvent(2);
    if (game->request[0]) {
        return;
    }

    ccAllSoundOff();

    ccSndSQLoad(0);

    ccLoadResourceFL();

    ccSys->SetFrameRate(1);

    SetEnableReset(1, game);

    ccStartThread(ccThDtMenu, 0x21, 0x1000);
    ccStartThread(ccThToppage, 0x21, 0x800);

    ccEnableThEvent(4);
    if (game->request[0]) {
        return;
    }

    scFadeDef->Init();

    SetGameStart(1, ccSnd);
    ccSndBgmCtrl();
}

static void ccSetupNewGame()
{
    ccAllSoundOff();

    SetStatus(4, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    cc3d->Reset();

    ccBreathThread(2);

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccLoadOverlay(GameOverlay::World);
    ccSetKeyItemCatalogSize(ccGetItemCount(15));

    ccSys->SetFrameRate(2);

    saveData->InitSpcParam();
    if (saveData->newGameFlag != 1) {
        saveData->newGameFlag = 1;
    }
    saveData->SetSpcBaseMsg();

    worldman->Init();

    ccSpcManager.Initialise();

    ccPartyManager.InitParty();

    cameraInit(0);
}

void PC_SceneTeardown(); // port/game/body.cpp: a mid-game change of Kite's body: the scene is entered afresh
void PC_SceneSetup(); // ... and the new body takes effect
void PC_NetSceneHold(); // port/game/net_presence.cpp: online, a dedicated server's instance comes first
void PC_NetSceneStart(); // ... and where this scene is, told before it loads
extern "C" int imoq_room_changes(); // port/host/config_file.cpp: Aura Settings' Room changes

// The scene change's fades, out and in, in ticks: the game's 10, or with Aura Settings' Room changes
// (issue #14) shorter for a walk from room to room in a dungeon, through a door or down or up the
// stairs (a floor's rooms are all loaded, and a new floor reads a file or two: the fades only hide
// the room being set up). Entering and leaving the dungeon, and every other change, keep the game's.
static int RoomFadeTicks()
{
    if (game->area == 2 && game->areaPrev == 2 && game->dungeonPrev == game->dungeon && (game->floorPrev != game->floor || game->blockPrev != game->block)) {
        switch (imoq_room_changes()) {
        case 1:
            return 3;
        case 2:
            return 1;
        }
    }
    return 10;
}

void PC_TestStream(); // port/game/debug_tools.cpp

static void ccSetupGameCtrl()
{
    ccTscb* tscb = nullptr;
    int fn, area;
    EVENTAREA_INFO* info;

    PC_SceneTeardown();
    if (game->CheckSceneReplace()) {
        ccSoundFadeOut();
    }

    game->enableReset = 0;

    ccStoreSpcCondition();

    PC_RoomTime("setup");
    const int fadeTicks = RoomFadeTicks();
    FadeScreen(fn, fadeTicks, 0, 0x80000000);
    while (game->fade->CheckFade(fn)) {
        game->fade->SendPacket();
        ccBreathThread(1);
    }
    PC_RoomTime("faded out", fadeTicks);

    if (game->CheckSceneReplace()) {
        ccAllSoundOff();
    }
    else {
        ccEvVoiceStop();
    }

    SetStatus(5, game);
    FlipOn(game);
    ccDeleteAllThread();
    ccSys->SetClearColor(0);
    PC_RoomTime("threads deleted");

    game->fade->SendPacket();
    ccBreathThread(1);
    game->fade->SendPacket();
    ccBreathThread(1);
    PC_RoomTime("two frames waited");
    ClearBattle(game);
    PC_SceneSetup();
    PC_NetSceneStart();

    font = fontDef;
    font->SetAlpha(0x80);

    scFadeDef->Init();

    ccInitRand();

    ccStartThEvent();

    worldman->SetEventData();
    PC_RoomTime("battle cleared, event data");

    ccEnableThEvent(0);
    PC_RoomTime("event thread: phase 0");
    PC_TestStream();
    if (game->request[0]) {
        return;
    }

    area = game->area;
    switch (area) {
    case 0:
        if (game->CheckSceneReplace()) {
            if (game->areaPrev) {
                saveData->SetSpcItemTown();
            }

            saveData->SetTradeItemTown();
        }
        ccSetFileListTown();
        break;
    case 1:
        if (game->CheckSceneReplace() && !game->areaPrev) {
            saveData->SetTradeItemTown();
        }

        fieldSel();
        ccSetFileListField();
        break;
    case 2:
        if (game->CheckSceneReplace() && !game->areaPrev) {
            saveData->SetTradeItemTown();
        }

        dungeonSel();
        ccSetFileListDungeon();
        break;
    }

    PC_RoomTime("file lists");
    ccFileExistCheck(0);
    PC_RoomTime("files checked");

    ccEnableThEvent(2);
    PC_RoomTime("event thread: phase 2");
    if (game->request[0]) {
        return;
    }

    switch (area) {
    case 0:

        if (game->CheckSceneReplace()) {
            ccSndSQLoad(2);
        }
        break;
    case 1:

        if (game->CheckSceneReplace()) {
            info = worldman->GetEventAreaInfo(game->GetField());

            if (game->field && info->model == 1) {
                ccSndSQLoad(5);
            }
            else {
                ccSndSQLoad(3);
            }
        }

        break;
    case 2:

        if (game->CheckSceneReplace()) {
            ccSndSQLoad(4);
        }
        else if (worldman->specialRoom >= 0) {
            ccSndSQLoad(5);
        }
        break;
    }

    if (game->setupMode) {
        tscb = ccStartThread(ccThExecuteStream, 0x41, 0x1000);
        tscb->param[0] = 0x71;
        ccBreathThread(1);
        // (skipped at once, a test boot's, the stream can be over before this looks: as ccEventStream)
        while (!strPtr && tscb->param[0] != -1) {
            ccBreathThread(1);
        }
        while (1) {
            if (!strPtr) {
                break;
            }
            if (strPtr->CheckPause()) {
                break;
            }
            ccBreathThread(1);
        }
    }

    PC_RoomTime("sound");
    ccLoadResourceFL();
    PC_RoomTime("files loaded");

    if (game->setupMode) {
        if (strPtr) {
            strPtr->ResetPause();
            while (tscb->param[0] != -1) {
                ccBreathThread(1);
            }
            ccDeleteThread(tscb);
        }
        else {
            ccDeleteThread(tscb); // (the stream was over already)
        }
    }

    PC_NetSceneHold();
    SetEnableReset(1, game);

    initHitCheck();

    ccStartThread(ccThGameCtrl, 0x21, 0x800);
    ccStartThread(ccThMenu, 0x22, 0x2000);
    ccBreathThread(1);

    ccStartThread(ccThEntryCtrl, 0x40, 0x1000);

    ccStartThread(ccThFieldDisp, 0x60, 0x1000);

    ccStartThread(ccThCamera, 0x28, 0x800);
    ccStartThread(ccThSpc, 0x30, 0x800);

    if (area) {
        ccStartThread(ccThSkill, 0x52, 0x1000);
    }
    ccStartThread(ccThEffect, 0x50, 0x1000);

    ccStartThread(ccThParticle, 0x62, 0x800)->param[0] = 0;

    PC_RoomTime("threads");
    worldman->GO(area);
    PC_RoomTime("world built");
    ccGetStartPositions(1, 2, 3);

    rebootSpcManager();

    ccEnableThEvent(4);
    if (game->request[0]) {
        return;
    }
    PC_RoomTime("events");

    SetGameStart(1, ccSnd);

    game->fade->ContinueFade(fn, fadeTicks, 0);
    while (game->fade->CheckFade(fn)) {
        game->fade->SendPacket();
        ccBreathThread(1);
    }
    game->fade->DeleteFade(fn);
    PC_RoomTime("faded in");
    PC_RoomHoldEnd(); // (port: the old room's picture held through a seamless door change)

    game->setupMode = 0;
    scFadeDef->Init();
    ccSndBgmCtrl();
}

void ccThExecuteStream(ccTscb* tscb)
{
    tscb->name = "EXECUTE STREAM";
    if (tscb->param[0] == 0x71) {
        ccRequestLoadStreamGateHack(tscb->param[0], game->town, game->GetField());
    }
    else {
        ccRequestLoadStream(tscb->param[0]);
    }
    tscb->param[0] = -1;
    while (1) {
        tscb->Breath(1);
    }
}

static ccFileList cmnFileList[7] = {
    { 0, "XASC00.CCS" }, { 0, "XNOTE.CCS" }, { 0, "XDL_LOAD.CCS" }, { 0, "XDL_TIT.CCS" }, { 0, "XALLOW0.CCS" }, { 1, "XWINDOW.CCS" }, { -1, 0 },
};
static ccFileList gcmnFileList[32] = {
    { 1, "XWIN_BG.CCS" }, { 5, "XWIN_VIR.CCS" }, { 5, "XWIN_F00.CCS" }, { 9, "CTU1BODY.CCS" },
    { 6, "DRAIN.CCS" },   { 6, "PARTICLE.CCS" }, { 6, "X104.CCS" },     { 6, "X204.CCS" },
    { 6, "X304.CCS" },    { 6, "X404.CCS" },     { 6, "X504.CCS" },     { 6, "X604.CCS" },
    { 6, "X704.CCS" },    { 6, "X703.CCS" },     { 6, "X705.CCS" },     { 6, "X706.CCS" },
    { 8, "ctu0ski2" },    { 8, "ctu0ski3" },     { 8, "ctu0ski4" },     { 8, "cbu0ski2" },
    { 8, "cbu0ski3" },    { 8, "cbu0ski4" },     { 8, "cha0ski2" },     { 8, "cha0ski3" },
    { 8, "cha0ski4" },    { 8, "cla0ski2" },     { 8, "cla0ski3" },     { 8, "cla0ski4" },
    { 8, "chb0ski2" },    { 8, "chb0ski3" },     { 8, "chb0ski4" },     { -1, 0 },
};
ccFileList strcmnFileList = { 1, "STR8000E.CCS" };
ccFileList datadrainFileList = { 1, "STR8001E.CCS" };
ccFileList happyakuyujunFileList = { 1, "STR8800E.CCS" };

void ccSetFileListCmn()
{
    ccInitFileList();
    ccAddFileList(cmnFileList);
}

void ccSetFileListGcmn()
{
    ccSetFileListCmn();
    ccAddFileList(gcmnFileList);

    ccAddFileListOne(&strcmnFileList);
}

void ccSetFileListTown()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(0);
    ccAddRequestFileListEntry();
    ccAddRequestFileListSpc();
    ccAddRequestFileListInu();
    worldman->RequestCCS(0);
    ccAddFileListOne(&happyakuyujunFileList);
}

void ccSetFileListTownDel()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(1);
    ccAddRequestFileListEntry();

    worldman->RequestCCS(0);
    ccAddFileListOne(&happyakuyujunFileList);
}

void ccSetFileListField()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(0);
    ccAddRequestFileListEntry();
    ccAddRequestFileListSpc();
    worldman->RequestCCS(1);
    ccAddFileListOne(&datadrainFileList);
}

void ccSetFileListFieldDel()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(1);
    ccAddRequestFileListEntry();

    worldman->RequestCCS(1);
    ccAddFileListOne(&datadrainFileList);
}

void ccSetFileListDungeon()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(0);
    ccAddRequestFileListEntry();
    ccAddRequestFileListSpc();
    worldman->RequestCCS(2);
    ccAddFileListOne(&datadrainFileList);
}

void ccSetFileListDungeonDel()
{
    ccSetFileListGcmn();

    ccRegisterEventMng(1);
    ccAddRequestFileListEntry();

    worldman->RequestCCS(2);
    ccAddFileListOne(&datadrainFileList);
}

static void ccSetFileListDemo()
{
    ccSetFileListGcmn();
    ccAddRequestFileListDemo();
}

static void ccSetFileListDesktop()
{
    ccSetFileListGcmn();
    ccAddRequestFileListDesktop();
    ccAddFileListOne(&strcmnFileList);
    ccAddFileListOne(&datadrainFileList);
    ccAddFileListOne(&happyakuyujunFileList);
}

static void ccSetFileListToppage()
{
    ccSetFileListGcmn();
    ccAddRequestFileListToppage();
}

#include "pc_text.h"
#include "source/mother_registry.inc"
