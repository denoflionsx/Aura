
#include "pc_memory.h"
#include "system/libcc3d.h"
#include "system/sysdl.h"
#include "pc_exec_assets.h"
#include "pc_render.h"
#include "pc_vk_render.h"
#include <cstring>

#include "system/sysmem.cpp"
#include "system/sysdebug.cpp"
#include "system/syshelper.cpp"
#include "system/syspad.cpp"
#include "system/sysframe.cpp"
#include "system/sysdl.cpp"
#include "system/sysblt.cpp"
#include "system/sysview.cpp"
#include "system/sysdrawenv.cpp"
#include "system/sysaxis.cpp"
#include "system/syslayer.cpp"
#include "system/syspcm.cpp"

#include "cchalt.h"
#include "eekernel.h"
#include "eeregs.h"
#include "libsdr.h"
#include "libvu0.h"
#include "sifrpc.h"
#include "system/font.h"
#include "system/shadow.h"
#include "system/sysblt.h"
#include "system/syshelper.h"
#include "system/syspcm.h"
#include "system/system.h"
#include "system/sysframe.h"
#include "system/sysview.h"

#include "system/vucode.h"

static void ccRefrashDL();
void PC_Capture_Lights();

sceVu0FVECTOR col255to1Vector = { 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f };
sceVu0FVECTOR FZeroVector = { 0.0f, 0.0f, 0.0f, 0.0f };
sceVu0FVECTOR FZeroPosition = { 0.0f, 0.0f, 0.0f, 1.0f };
ccChunkIndex nullTexIndex = { .name = "NULL", .ccstag = 0x300 };
ccChunkIndex nullClutIndex = { .name = "NULL", .ccstag = 0x400 };
const ulong alphaBlendTbl[9] = {
    0x44, 0x48, 0x42, 0x09, 0x09, 0x8000000064, 0x8000000068, 0x8000000062, 0x8000000064,
};

ccSystem* ccSys;
static bool sDmaActive;
unsigned int tick;


inline int ccGetFramePageNum(unsigned char psm, unsigned short w, int h)
{
    short bw;
    short bh;

    bw = (w + 63) / 64;
    switch (psm) {
    default:
        bh = (h + 31) / 32;
        break;
    case PSMCT16:
    case PSMCT16S:
    case PSMZ16:
    case PSMZ16S:
        bh = (h + 63) / 64;
        break;
    }

    return bw * bh;
}

inline void ccPadActTimer(ccPad* pad)
{
    int time;

    while (pad->actCtrlNum > 0 && pad->actCtrl[pad->actCtrlNum].time == 0) {
        pad->actCtrlNum--;
    }

    if (pad->actCtrlNum > 0) {
        time = pad->actCtrl[pad->actCtrlNum].time;
        time -= PC_VBlankTicks();
        if (time < 0) {
            time = 0;
        }

        pad->actCtrl[pad->actCtrlNum].time = time;
    }
}

static inline void ReadPadAll()
{
    ccPadActTimer(&ccSys->pad[0]);
    ccPadActTimer(&ccSys->pad[1]);
    ccSys->pad[0].Read();
    ccSys->pad[1].Read();
}

inline void ccFlipLayerAll()
{
    ccLayer* l;

    for (l = ccLayer::root; l; l = l->next) {
        l->sort.root = 0;
        if (!l->flipFlag) {
            l->page = (l->page + 1) & 1;
        }
    }
}

inline void ccResetViewFrameAll()
{
    ccView* v;

    for (v = ccView::root; v; v = v->next) {
        v->SetFrame(v->x, v->y, v->w, v->h, v->cx, v->cy, v->ax, v->ay);
    }
}

extern "C" unsigned long long PC_DisplayAspectGen(void);
void PC_RefreshLayerScreens(void); // port/game/ws_boards.cpp
void PC_HeapDmaCallback(void* tag, void* packet); // port/game/heap_debug.cpp

static int DmacVIF1(int)
{
    if (*D_STAT & 0xE000) {
        return 0;
    }

    unsigned int tag_id = *D1_CHCR >> 28;
    if (tag_id != 0x7 && tag_id != 0) {
        return 0;
    }

    auto* last = reinterpret_cast<sceDmaTag*>(static_cast<upointer>(*D1_MADR) - sizeof(sceDmaTag));
    if (!last->next) {
        ccSys->vif1Pcount = *T0_COUNT;
        if (PC_VkActive()) {
            PC_VkEndFrame();
        }
        iDisableDmac(1);
        sDmaActive = false;
        return 0;
    }

    auto* tag = reinterpret_cast<ccDmaFuncTag*>(last);
    if (tag->Callback) {
        PC_HeapDmaCallback(tag, tag->Data);
        tag->Callback(tag->Data);
    }

    *D1_QWC = 0;
    *D1_MADR = 0;
    *D1_TADR = PC_Guest_Address(tag->dmaTag2.next);
    iFlushCache(0);
    *D1_CHCR = 0x145;
    return 0;
}

static int VSyncCallBack(int)
{
    ccSys->frameRateCnt++;
    tick++;
    return 0;
}

void InitCCSys()
{
    sceGsResetPath();
    sceDmaReset(1);

    sceSifInitRpc(0);
    sceSifInitIopHeap();
    sceSdRemoteInit();

    constexpr int pixels = 256 * 256;
    auto* data = static_cast<u_long128*>(ccMalloc(pixels * sizeof(u32)));
    std::memset(data, 0, pixels * sizeof(u32));
    for (int offset = 0; offset < 0x100000; offset += pixels) {
        sceGsLoadImage image;
        sceGsSetDefLoadImage(&image, offset / 64, 4, 0, 0, 0, 256, 256);
        FlushCache(0);
        sceGsExecLoadImage(&image, data);
        sceGsSyncPath(0, 0);
    }
    ccFree(data);

    AddDmacHandler(1, DmacVIF1, 0);

    ccSys = new ccSystem;
    ccSys->Init();

    *T0_MODE = 0x83;
    *T0_COUNT = 0;
    ccSys->vif1Pcount = 0;
    ccSys->cpuPcount = 0;
    auto* dma0 = sceDmaGetChan(0);
    dma0->chcr.TTE = 1;
    sceDmaSend(dma0, PC_Executable_Assets().VU0);

    // Native pointers and GPU mesh records need more space in crowded scenes.
    ccSys->sysPacket = new ccDrawPacket(9 * 1024 * 1024);

    sysLayer.Init(0, 0);
    ccLayer::active = &sysLayer;
    ccSys->debugLayer.Init(0x7FFE, 0);

    ccSys->stillLayer.Init(0x7FFF, ccSys->debugLayer.view);
    ccRefrashDL();

    ccDLSort::Reset();

    fontInit();

    cc3d = new ccDrawEnv;
    ccDrawEnv::active = cc3d;
}

short interMode;

void ccSystem::Ctrl()
{
    int changeScreen;

    font = fontSys;
    font->SetType(0);

    pad[0].directSave = pad[0].direct;
    pad[1].directSave = pad[1].direct;
    do {
        ccShadowPacket::SetShadowPacketAll();

        if (stillFlag != 1) {
            cpuPcount = *T0_COUNT;
        }

        do {
            if (sceGsSyncPath(0, 0)) {
                sceGsResetPath();
                sDmaActive = false;
            }
        } while (sDmaActive);
        Collect_Retired_Textures();

        if (!vblankMode) {
            if (PC_DynamicTimestepWanted()) {
                sceGsSyncV(0);
            }
            else {
                do {
                    sceGsSyncV(0);
                } while (frameRate > frameRateCnt);
            }
        }

        *T0_COUNT = 0;
        PC_TimestepAdvance(frameRate);
        if (PC_IsFixedTick()) {
            frameRateCnt = 0;

            count++;
        }
        changeScreen = changeScreen_hf;

        if (!vblankMode) {
            if (changeScreen >= 0) {
                SetScreenModeMain();
            }
            else {
                FlushCache(0);
                SwapDoubleBuffer(page ^ 1);
            }
        }

        fontSend(&stillLayer);
        {
            static unsigned long long s_lastAspectGen = 0;
            unsigned long long curGen = PC_DisplayAspectGen();
            if (curGen != s_lastAspectGen) {
                s_lastAspectGen = curGen;
                PC_RefreshLayerScreens();
            }
        }
        ccLayer::AddAll(rootTagDMA1);

        if (changeScreen < 0) {
            PC_RenderFrame(); // (the records the lists hold are the next frame's: interpolated frames)
            if (PC_VkActive()) {
                PC_VkSetFrameBuffers((unsigned int)fbuffAdrs[0], (unsigned int)fbuffAdrs[1], page);
                if (ccDrawEnv::active == cc3d && PC_VkLighting(0)) {
                    PC_Capture_Lights();
                }
                PC_VkBeginFrame(screenW, screenH, bgColor);
            }
            SendDMA();
            iEnableDmac(1);
        }
        else {
            PC_VkDiscardSurfaces();
        }

        ReadPadAll();

        ccRefrashDL();

        ccDLSort::Reset();
    } while (stillFlag == 1);

    font = fontDef;
}

static void ccRefrashDL()
{
    ccSys->RefrashDMA();

    ccFlipLayerAll();

    ccDrawPacket::UnifyFreeWorkAll();
}

static inline void ResetSpad()
{
    ccSys->spadAdrs = ccSys->spadWork = PC_Scratchpad();
    ccSys->spadSw = 1;
}

static inline void InitPadAll()
{
    ccSys->pad[0].Init(0, 0);
    ccSys->pad[1].Init(1, 0);
    padDeviceFlag = 0;
}

void ccSystem::Init()
{
    ResetSpad();

    count = 0;
    page = 0;

    vblankMode = 0;

    changeScreen_w = 0;
    changeScreen_h = 0;
    changeScreen_hf = -1;

    stillFlag = 0;
    pMeterSW = 1;
    memStatusSW = 0;

    harfMode = 0;
    screenW = 0;
    screenH = 0;
    zbuffSw = 1;
    sbuffSw = 0;
    fbuffType = PSMCT32;
    zbuffType = PSMZ32;
    sbuffType = PSMZ32;
    bgColor = 0;
    noendThreadCnt = 0;
    gsDisplayDxOffs = 0;
    gsDisplayDyOffs = 0;
    gsDisplayDx = 0;
    gsDisplayDy = 0;

    SetScreenMode(512, 448, 0);

    SetScreenModeMain();

    SetFrameRate(1);

    dataFileDir = "cdrom0:\\DATA\\";

    InitPadAll();
}

void ccSystem::RefrashDMA()
{
    sceDmaTag* dp;

    dp = rootTagBuff[PC_RenderFrameCount() & 1];
    sendTagDMA1 = dp;
    *(u_long128*)dp = 0;
    dp->id = 0x30;
    auto& display_list = PC_Executable_Assets().DisplayList;
    dp->next = reinterpret_cast<sceDmaTag*>(display_list);
    dp->qwc = sizeof(display_list) / 16;
    dp++;

    rootTagDMA1 = dp;
    *(u_long128*)dp = 0;
    dp->id = 0x20;
    dp->next = dp + 1;
    dp++;

    *(u_long128*)dp = 0;
    dp->id = 0x70;
    dp++;
    *(u_long128*)dp = 0;
    dp->id = 0x70;
}

void ccSystem::SendDMA()
{
    sendTagDMAOld = sendTagDMA1;

    *D1_QWC = 0;
    *D1_MADR = 0;
    *D1_TADR = PC_Guest_Address(sendTagDMA1);

    *D_STAT = 2;
    FlushCache(0);

    sDmaActive = true;
    DIntr();
    *D_ENABLEW = *D_ENABLER | 0x10000;
    *D1_CHCR = 0x145;

    *D_ENABLEW = *D_ENABLER & ~0x10000;
    EIntr();
}

void ccSystem::SetDisplayOffset(int x, int y)
{
    gsDisplayDxOffs = x;
    gsDisplayDyOffs = y;
    x += gsDisplayDx;
    if (x < 0) {
        x = 0;
    }
    if (x > 0xFFF) {
        x = 0xFFF;
    }

    y += gsDisplayDy;
    if (y < 0) {
        y = 0;
    }
    if (y > 0x7FE) {
        y = 0x7FE;
    }

    db.disp[0].display.DX = x;
    db.disp[1].display.DX = x;
    db.disp[0].display.DY = y;
    db.disp[1].display.DY = y;
    if (!harfMode) {
        fsaaInfo[0].display1.DX = x;
        fsaaInfo[1].display1.DX = x;
        fsaaInfo[0].display1.DY = y + 1;
        fsaaInfo[1].display1.DY = y + 1;
    }
}

void ccSystem::SwapDoubleBuffer(int l_page)
{
    if (!harfMode) {
        *GS_DISPFB1 = *(ulong*)&db.disp[l_page].dispfb;
        *GS_DISPLAY1 = *(ulong*)&fsaaInfo[l_page].display1;
    }

    field = ((*GS_CSR >> 13) & 1) != 0;
    if (harfMode) {
        sceGsSetHalfOffset(l_page ? &db.draw1 : &db.draw0, 0x800, 0x800, field ^ 1);
    }
    sceGsSwapDBuff(&db, l_page);

    page = l_page;
}

void ccSystem::SetFrameRate(int frame)
{
    frameRate = frame;
    frameRateCnt = 0;
}

int ccSystem::GetFrameRate()
{
    return frameRate;
}

void ccSystem::SetScreenMode(unsigned short w, unsigned short h, unsigned int hf)
{
    changeScreen_w = w;
    changeScreen_h = h;
    changeScreen_hf = hf;

    vblankMode = 0;
}

// Halts if pages are allocated or VRAM overflows
inline void SetFreeTop(ccFrameBuffer* fb, int adrs)
{
    int end;

    if (fb->page.size) {
        ccHalt();
    }

    end = fb->free.adrs + fb->free.size;
    if (end < adrs) {
        ccHalt();
    }

    fb->free.size = end - adrs;
    fb->free.adrs = adrs;
    fb->page.adrs = adrs;
}

void ccSystem::SetScreenModeMain()
{
    int hf;
    unsigned short fh;
    int adrs;
    unsigned int* clearBuff;
    int i;
    int tailAdrs;
    sceGsLoadImage gs_limage;
    hf = changeScreen_hf;

    if (changeScreen_h <= 256) {
        hf = 0;
    }

    harfMode = hf;
    screenW = changeScreen_w;
    screenH = changeScreen_h;
    fh = changeScreen_h <= 256 ? 256 : 512;
    displayH = fh;
    if (hf) {
        screenH >>= 1;
        fh >>= 1;
    }

    screenAspect = 4.0f / 3.0f * screenH / screenW;
    ccFBTex buffer;

    buffer.size = ccGetFramePageNum(fbuffType, screenW, screenH) * 32;
    fbuffAdrs[0] = 0;
    fbuffAdrs[1] = adrs = buffer.size;
    adrs = ccGetFramePageNum(fbuffType, screenW, fh);
    buffer.adrs = adrs * 64;

    buffer.size = zbuffSw ? ccGetFramePageNum(fbuffType, screenW, fh) * 32 : 0;
    zbuffAdrs = buffer.adrs;
    buffer.adrs += buffer.size;

    buffer.size = sbuffSw ? ccGetFramePageNum(sbuffType, screenW, fh) * 32 : 0;
    sbuffAdrs = buffer.adrs;
    buffer.adrs += buffer.size;

    buffEndAdrs = buffer.adrs;
    SetFreeTop(&frameBuffer, buffer.adrs);

    if (changeScreen_h <= 256) {
        sceGsResetGraph(0, interMode = 0, 2, 1);
    }
    else if (!hf) {
        sceGsResetGraph(0, interMode = 1, 2, 0);
    }
    else {
        sceGsResetGraph(0, interMode = 1, 2, 1);
    }

    sceGsSetDefDBuff(&db, fbuffType, screenW, screenH, zbuffSw == 0 ? 0 : 3, zbuffType, 1);

    if (!hf) {
        db.disp[0].dispfb.FBP = fbuffAdrs[1] >> 5;
        db.draw1.frame1.FBP = fbuffAdrs[1] >> 5;
        db.draw0.zbuf1.ZBP = db.draw1.zbuf1.ZBP = zbuffAdrs >> 5;
    }

    zbuf_1 = (ulong)(zbuffAdrs >> 5) | ((ulong)fbuffType << 24);

    db.disp[0].pmode.ALP = 0;
    db.disp[1].pmode.ALP = 0;
    FlushCache(0);
    SwapDoubleBuffer(page);
    sceGsSyncPath(0, 0);

    FlushCache(0);
    SwapDoubleBuffer(page ^ 1);
    sceGsSyncPath(0, 0);

    clearBuff = (unsigned int*)ccMalloc(0x2000);

    for (i = 0; i < 0x800; i++) {
        clearBuff[i] = 0;
    }

    tailAdrs = zbuffAdrs * 64;

    int b;
    int a = 0;
    if (0 < tailAdrs) {
        b = 0;
        do {
            sceGsSetDefLoadImage(&gs_limage, b, 1, 0, 0, 0, 64, 32);
            FlushCache(0);
            sceGsExecLoadImage(&gs_limage, (u_long128*)clearBuff);
            sceGsSyncPath(0, 0);
            a += 0x800;
            b += 32;
        } while (a < tailAdrs);
    }

    ccFree(clearBuff);

    if (!hf) {
        db.disp[0].pmode.EN1 = 1;
        db.disp[1].pmode.EN1 = 1;
        db.disp[0].pmode.ALP = 0x7F;
        db.disp[1].pmode.ALP = 0x7F;
        *(ulong*)&fsaaInfo[0].display1 = *(ulong*)&db.disp[0].display;
        *(ulong*)&fsaaInfo[1].display1 = *(ulong*)&db.disp[1].display;
        fsaaInfo[0].display1.DY = fsaaInfo[0].display1.DY + 1;
        fsaaInfo[1].display1.DY = fsaaInfo[1].display1.DY + 1;
    }

    gsDisplayDx = db.disp[0].display.DX;
    gsDisplayDy = db.disp[0].display.DY;

    SetDisplayOffset(gsDisplayDxOffs, gsDisplayDyOffs);

    sceGsSyncVCallback(VSyncCallBack);

    ccResetViewFrameAll();

    changeScreen_hf = -1;
}
