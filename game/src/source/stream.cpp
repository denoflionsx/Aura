#include <cstdlib>
#include <vector>
#include "source/testhook.h"
#include <algorithm>
#include <iterator>
#include "source/stream.h"
#include "cchalt.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/desktop.h"
#include "source/holiday.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/strdemo.h"
#include "system/cdvd.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/ringbuff.h"
#include "system/syslayer.h"
#include "system/syspcm.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/ungzip.h"
#include "source/effect.h"
#include "source/particle.h"
#include "imoq/text.h"
#include "pc_vk_render.h"
extern "C" void ps2_log(const char* fmt, ...);
extern "C" unsigned imoq_clock_ms(void);

enum {
    StreamPauseRequested = 0x01,
    StreamScenePaused = 0x20,
};

static void ccReadThread(ccTscb* tsm);
static void ccGzipThread(ccTscb* tsm);
static void ccDecodeThread(ccTscb* tsm);
static void ccLoadStreamOnMemReadTh(ccTscb* tsm);
static void ccLoadStreamOnMemGzipTh(ccTscb* tsm);

static inline unsigned int SelectStreamBaseLsn(int streamType)
{
    return ccCd->fpStreamP[streamType].lsn;
}

ccStreamLoadPlay* strPtr;
static int streamEndFlag;

void ccStreamLoadPlay::AddStream(STREAMDATA* d)
{
    ccStreamLoadTbl entry {};
    entry.name = d->name;
    entry.type = d->type;
    entry.flag = d->flag;
    entry.gzip = d->gzip;
    entry.ofs = d->ofs;
    entry.size = d->size;
    ccsTbl.push_back(entry);
}

void ccStreamLoadTbl::Free_Buffer()
{
    delete pcStreamReader;
    pcStreamReader = nullptr;
    PC_FreeStreamBuf(pcStreamBuf);
    pcStreamBuf = nullptr;
}

void ccStreamLoadPlay::StartPcPrefetch()
{
    if (!PC_FastStream() || ccsTbl.empty()) {
        return;
    }
    std::vector<PcStreamPrefetchReq> requests(ccsTbl.size());
    for (usize index = 0; index < ccsTbl.size(); index++) {
        const auto& part = ccsTbl[index];
        requests[index] = {PcEntryLsn(index), static_cast<u32>(part.size), part.gzip, part.type == -2};
    }
    pcPrefetch = PC_StreamPrefetchStart(requests.data(), requests.size());
}

u32 ccStreamLoadPlay::PcEntryLsn(usize index) const
{
    return SelectStreamBaseLsn(sd->type) + ((binOfs + 0x7FF) >> 11) + (ccsTbl[index].ofs + 0x7FF) / 0x800;
}

void ccStreamLoadPlay::StartThreads()
{
    readThread = ccStartThread(ccReadThread, pri + 2, 0x800);
    readThread->name = "Read";
    readThread->SetParam(0, this);
    readDone = false;
    if (!pcPrefetch) {
        gzipThread = ccStartThread(ccGzipThread, pri + 3, 0x10000);
        gzipThread->name = "Gzip";
        gzipThread->SetParam(0, this);
    }
    decodeThread = ccStartThread(ccDecodeThread, pri + 4, 0x1000);
    decodeThread->name = "Decode";
    decodeThread->SetParam(0, this);
    decodeDone = false;
}

void ccStreamLoadPlay::WaitEnd()
{
    static const signed short spdTbl[4] = { 0x100, 0x200, 0x300, 0x400 };

    while (!IsAllEnd()) {
        if (game->status == 7) {
            if ((ccSys->pad[0].push & SCE_PADRright) && frameStart == 1) {
                goto cancel;
            }

            static signed short spdNum = 0;
            if (ccSys->pad[0].push & SCE_PADRup) {
                if ((unsigned int)++spdNum >= std::size(spdTbl)) {
                    spdNum = 0;
                }
                if (readNum < ccsTbl.size() && ccsTbl[readNum].adrs) {
                    ccsTbl[readNum].adrs->frameSpd = spdTbl[spdNum];
                }
            }
        }

        else if (game->status == 2 && DESKTOP_FLG == 1) {
            if ((ccSys->pad[0].push & saveData->assignPADcancel) && frameStart == 1) {
                goto cancel;
            }
        }

        else if (CheckPause()) {
            while (readNum < ccsTbl.size() && (ccsTbl[readNum].flag & StreamScenePaused)) {
                ccBreathThread(1);
            }
            goto cancel;
        }
        else {
            if (decodeNum < ccsTbl.size() && !(ccsTbl[decodeNum].flag & 0x80) && frameStart == 1) {
                // Test boots skip every skippable stream
                if (ccTestSkipStreams() || ((~ccsTbl[decodeNum].flag & 0x40) && (ccSys->pad[0].push & saveData->assignPADcancel))
                    || ((ccsTbl[decodeNum].flag & 0x40) && (ccSys->pad[0].push & SCE_PADstart))) {
                    goto cancel;
                }
            }
        }
        goto next;
    cancel:
        cancelFlag = true;
        if (decodeNum == readNum) {
            ResetPause();
        }
        ExitScene();

        eventMsg = -1;

        strEffectStopFlag = 1;

    next:
        ccBreathThread(1);
    }
}

void ccStreamLoadPlay::ResetPause()
{
    if (readNum < ccsTbl.size()) {
        ccsTbl[readNum].flag &= ~StreamScenePaused;
    }
}

ccStream* ccStreamLoadPlay::CheckPause()
{
    if (readNum < ccsTbl.size() && (ccsTbl[readNum].flag & StreamScenePaused)) {
        if (readNum == sceneNum) {
            return ccsTbl[sceneNum].adrs;
        }
    }
    return nullptr;
}

void ccStreamLoadPlay::ExitScene()
{
    exitScene = 1;
}

static void ccReadThread(ccTscb* tsm)
{
    tsm->GetPointer<ccStreamLoadPlay>(0)->ReadThread(tsm);
}

void ccStreamLoadPlay::ReadThread(ccTscb* tsm)
{
    while (readNum < ccsTbl.size()) {
        tsm->mask = tsm->mask & ~4U;

        if (ccsTbl[readNum].flag & StreamPauseRequested) {
            ccsTbl[readNum].flag |= StreamScenePaused;
            while (ccsTbl[readNum].flag & StreamScenePaused) {
                tsm->Breath(1);
            }
        }

        tsm->mask |= 4;

        auto& part = ccsTbl[readNum];
        if (part.type == -2 || pcPrefetch) {
            readNum++;
            continue;
        }
        ccCd->StStart(PcEntryLsn(readNum));
        part.readStarted = true;
        ccCd->Read_Blocks(part.gzip ? reader2 : reader, part.size);

        readNum++;
        sceCdStStop();
    }
    sceCdStStop();

    tsm->mask = tsm->mask & ~4U;

    readDone = true;
    while (1) {
        tsm->Breath(1);
    }
}

static void ccGzipThread(ccTscb* tsm)
{
    tsm->GetPointer<ccStreamLoadPlay>(0)->GzipDecodeThread(tsm);
}

void ccStreamLoadPlay::GzipDecodeThread(ccTscb* tsm)
{
    for (const auto& part : ccsTbl) {
        if (part.type != -2 && part.gzip) {
            while (!part.readStarted) {
                tsm->Breath(1);
            }
            ungzip.Decode();
        }
    }

    gzipThread = nullptr;
    ccDeleteThread(tsm);
}

static void ccDecodeThread(ccTscb* tsm)
{
    tsm->GetPointer<ccStreamLoadPlay>(0)->DecodeThread(tsm);
}

void ccStreamLoadPlay::DecodeThread(ccTscb* tsm)
{
    unsigned int i;
    int onmem;
    unsigned int sceneFlag;
    char name[32];
    ccStream* ccsadrs;
    tsm->mask |= 0x10;

    onmem = 0;

    sceneFlag = 0;

    ccInitStreamDemoThread();

    while (decodeNum < ccsTbl.size()) {
        if (ccsTbl[decodeNum].type != -2) {
            ccStreamReader* sr = &reader;
            if (pcPrefetch) {
                auto& part = ccsTbl[decodeNum];
                u32 size = 0;
                auto* buffer = PC_StreamPrefetchTake(pcPrefetch, decodeNum, &size);
                if (!buffer || !size) {
                    PC_FreeStreamBuf(buffer);
                    buffer = PC_ReadStreamAlloc(PcEntryLsn(decodeNum), part.size, part.gzip, &size);
                }
                if (!buffer || !size) {
                    ps2_log("[stream] failed to read entry %u (%s), bank %d, sector %u, size %d", decodeNum, part.name ? part.name : "?", sd->type, PcEntryLsn(decodeNum), part.size);
                    ccHalt();
                }
                sr = new ccStreamReader;
                sr->OpenDataSize(buffer, size);
                part.pcStreamBuf = buffer;
                part.pcStreamReader = sr;
            }
            ccsTbl[decodeNum].adrs = new ccStream(sr);
            tsm->mask |= 4;
            ccsTbl[decodeNum].adrs->DecodeSetup();
            tsm->mask = tsm->mask & ~4U;

            if (onmem) {
                while (!exitScene && !(ccsTbl[sceneNum].adrs->state & 0x20)) {
                    tsm->Breath(1);
                }
            }
            onmem = 0;
        }
        else {
            strcpy((char*)name, ccsTbl[decodeNum].name);

            ccsTbl[decodeNum].adrs = ccStream::GetCCSAdrs(name);
            onmem = 1;

            if (gateHackTown != -1) {
                delete onmTbl[gateHackTown];
                onmTbl[gateHackTown] = 0;
            }
        }

        if (exitScene) {
            frameStart = 0;

            ccEndStreamDemoThread();
            ccsTbl[sceneNum].adrs->EndScene();
        }
        else if (sceneFlag & 4) {
            frameStart = 0;

            ccEndStreamDemoThread();
            ccsTbl[sceneNum].adrs->EndScene();
            while (!(ccsTbl[sceneNum].adrs->state & 0x20)) {
                tsm->Breath(1);
            }
        }

        sceneFlag = ccsTbl[decodeNum].type == 0 || decodeNum + 1 >= ccsTbl.size() ? 0 : 4;
        PC_SceneHat(ccsTbl[decodeNum].adrs);
        if (!decodeNum) {
            PC_VkWaitForSurfaces();
        }
        ccsTbl[decodeNum].adrs->InitScene(&sysLayer, 0);
        ccsTbl[decodeNum].adrs->PlayScene(pri + 1, sceneFlag);

        ccSetStreamDemoThread(ccsTbl[decodeNum].adrs);
        sceneNum = decodeNum;
        exitScene = 0;

        ccDrawEnv::active = ccsTbl[decodeNum].adrs->drawEnv;

        frameStart = 1;

        pauseFlag = 0;
        cancelFlag = false;
        ccsadrs = ccsTbl[decodeNum].adrs;
        while (!(ccsadrs->state & 0x20)) {
            if (sceneFlag & 4) {
                if (ccsadrs->state & 0x10) {
                    if (ccsadrs->reader) {
                        ccsadrs->reader->EndReadBlock();
                    }
                    goto clean;
                }
            }

            if ((ccsTbl[decodeNum].type == -2 && pauseFlag) || cancelFlag) {
                ccsadrs->EndScene();

                while (!(ccsadrs->state & 0x20)) {
                    tsm->Breath(1);
                }
                if (ccsadrs->reader) {
                    ccsadrs->reader->CancelReadBlock();
                }
                break;
            }
            tsm->Breath(1);
        }

        frameStart = 0;
        if (ccsadrs->reader) {
            ccsadrs->reader->EndReadBlock();
        }

        ccEndStreamDemoThread();
    clean:

        for (i = 0; i <= decodeNum; i++) {
            if (!ccsTbl[i].type) {
                delete ccsTbl[i].adrs;
                ccsTbl[i].adrs = 0;
                ccsTbl[i].Free_Buffer();
                ccsTbl[i].type = -3;
            }
            else if (ccsTbl[i].type > 0) {
                ccsTbl[i].type = ccsTbl[i].type - 1;
            }
        }

        cancelFlag = false;
        decodeNum++;
    }
    tsm->Breath(1);

    decodeDone = true;
    while (1) {
        tsm->Breath(1);
    }
}

void ccRequestLoadStream(int code)
{
    ccStreamLoadPlay* slp;

    sysPcmSound.Open(saveData->voice);

    strPtr = 0;

    slp = ccStreamInit(code);

    ccSndStreamCtrl(code, slp->sd, 0);

    // IMOQ_LOG_BOSS (docs/mmo-server.md, gap 6): how long a scene plays, for the server's waits
    // on a scene a player's game plays (the game itself waits no ticks: this call blocks)
    unsigned started = imoq_clock_ms();
    slp->RequestStrPlay(0);
    if (getenv("IMOQ_LOG_BOSS")) {
        ps2_log("[stream] %d played %u ms%s", code, imoq_clock_ms() - started, ccTestSkipStreams() ? " (skipped)" : "");
    }

    ccSndStreamCtrl(code, slp->sd, 1);
    ccSnd->strSeEnd();

    sysPcmSound.Close();

    ccBreathThread(1);

    delete slp;

    strPtr = 0;
}

ccStreamLoadPlay* ccStreamInit(int code)
{
    STREAMDATA* sdata;

    ccCd->cdMode.spindlctrl = 0;

    sdata = ccGetStreamData(code, saveData->voice);
    if (!sdata) {
        fprintf(stderr, "Unknown cutscene stream %d\n", code);
        abort();
    }

    ccSnd->strSeInit(code);

    strPtr = new ccStreamLoadPlay;
    strPtr->sd = sdata;

    streamEndFlag = 1;

    ccCd->StInit();

    return strPtr;
}

void ccStreamLoadPlay::OpenBuffers()
{
    adrs = ccMemalignB(0x80, 0x20000);
    adrs2 = ccMemalignB(0x80, 0x20000);
    reader.OpenBuffer(adrs, 0x8000, 4);
    reader2.OpenBuffer(adrs2, 0x8000, 4);
}

void ccStreamLoadPlay::FinishPlayback(ccLayer* layer, ccDrawEnv* drawEnv)
{
    while (!decodeDone) {
        ccBreathThread(1);
    }
    ccLayer::active = layer;
    ccDrawEnv::active = ccDrawEnv::Alive(drawEnv);
    PC_SceneHat(nullptr);
    for (auto& part : ccsTbl) {
        if (part.type == -1) {
            delete part.adrs;
            part.adrs = 0;
            part.Free_Buffer();
        }
    }
    for (auto* preload : onmTbl) {
        delete preload;
    }
    onmTbl.clear();
    do {
        ccBreathThread(1);
    } while (!readDone);
}

void ccStreamLoadPlay::RequestStrPlay(int param)
{
    STREAMDATA* strtbl;
    ccTscb* effTscb1;
    ccTscb* effTscb2;
    ccLayer* saveLayer;
    ccDrawEnv* saveDrawEnv;

    OpenBuffers();
    searchPreLoad();
    strtbl = sd;
    strtbl++;
    while (strtbl->name) {
        if (strtbl->flag == 2) {
            strtbl += param;
            AddStream(strtbl);
            strtbl++;
            while (strtbl->flag == 4) {
                strtbl++;
            }
        }
        else if (strtbl->flag != 0x10) {
            AddStream(strtbl);
            strtbl++;
        }
        else {
            strtbl++;
        }
    }

    strEffLayer = new ccLayer(20, sysLayer.view);
    effTscb1 = ccStartThread(ccThEffectStr, 0x50, 0x1000);
    effTscb2 = ccStartThread(ccThParticle, 0x62, 0x800);
    effTscb2->param[0] = 1;
    saveLayer = ccLayer::active;
    saveDrawEnv = ccDrawEnv::active;
    StartPcPrefetch();
    StartThreads();
    WaitEnd();
    if (effTscb1) {
        ccDeleteThread(effTscb1);
    }

    if (effTscb2) {
        ccDeleteThread(effTscb2);
    }

    FinishPlayback(saveLayer, saveDrawEnv);
    if (strEffLayer) {
        delete strEffLayer;
        strEffLayer = 0;
    }

    streamEndFlag = 0;
}

void ccStreamLoadPlay::searchPreLoad()
{
    STREAMDATA* data;

    binOfs = sd->ofs;

    for (data = sd + 1; data->name; data++) {
        if (data->type == -2) {
            ccLoadStreamOnMem(data);
        }
    }

    for (data = sd + 1; data->name; data++) {
        if (data->flag == 0x10) {
            ccLoadStreamOnMem(data);
        }
    }
}

static void ccLoadStreamOnMemReadTh(ccTscb* tsm)
{
    auto* onm = tsm->GetPointer<ccStreamLoadOnmTbl>(0);
    tsm->mask |= 4;
    tsm->name = "StreamRead";

    ccCd->StStart(onm->Sector);
    ccCd->Read_Blocks(onm->Unpacked ? *onm->rb0 : *onm->rb1, onm->Size);
    sceCdStStop();

    onm->rend = 1;
    while (1) {
        tsm->Breath(1);
    }
}

static void ccLoadStreamOnMemGzipTh(ccTscb* tsm)
{
    ccStreamLoadOnmTbl* onm = tsm->GetPointer<ccStreamLoadOnmTbl>(0);

    tsm->mask |= 4;
    tsm->name = "StreamGzip";

    onm->ungzip->Decode();

    onm->gend = 1;

    while (1) {
        tsm->Breath(1);
    }
}

ccStreamLoadOnmTbl::~ccStreamLoadOnmTbl()
{
    if (ungzipTscb) {
        ccDeleteThread(ungzipTscb);
    }
    delete ccs;
    delete rb0;
    delete rb1;
    delete ungzip;
    PC_FreeStreamBuf(pcHostBuf);
    if (buff) {
        ccFree(buff);
    }
}

void ccStreamLoadPlay::ccLoadStreamOnMem(STREAMDATA* sd)
{
    constexpr unsigned int buffsize = 0x8000;
    constexpr unsigned int buffnum = 4;
    auto* onm = new ccStreamLoadOnmTbl;
    // Both voice banks use the same named setup files.
    int unpacked = 0;
    if (sd->name && PC_DataOverride("STREAM/setup", sd->name, &onm->Sector, &onm->Size, &unpacked)) {
        onm->Unpacked = unpacked;
    }
    else {
        onm->Sector = SelectStreamBaseLsn(this->sd->type) + ((binOfs + 0x7FF) >> 11) + (sd->ofs + 0x7FF) / 0x800;
        onm->Size = sd->size;
        onm->Unpacked = sd->gzip;
    }
    if (PC_FastStream()) {
        unsigned int stream_size = 0;
        auto* buffer = PC_ReadStreamAlloc(onm->Sector, onm->Size, onm->Unpacked, &stream_size);
        if (buffer && stream_size > 0) {
            onm->pcHostBuf = buffer;
            onm->rb1 = new ccStreamReader;
            onm->rb1->OpenDataSize(buffer, stream_size);
            onm->ccs = new ccStream(onm->rb1);
            onm->ccs->DecodeSetup();
            onm->rend = 1;
            onm->gend = 1;
            if (sd->type != -2) {
                delete onm->rb1;
                onm->rb1 = 0;
                onm->ccs->reader = 0;
                onm->ccs->readBuff = 0;
                PC_FreeStreamBuf(onm->pcHostBuf);
                onm->pcHostBuf = 0;
            }
            onmTbl.push_back(onm);
            return;
        }
        PC_FreeStreamBuf(buffer);
    }
    onmTbl.push_back(onm);

    const u32 bsize = ((onm->Unpacked ? onm->Unpacked : onm->Size) + buffsize - 1) & ~(buffsize - 1);
    if (onm->Unpacked) {
        if (sd->type == -2) {
            onm->buff = ccMemalignB(0x80, bsize);
            onm->rb0 = new ccRingBufferTh;
            onm->rb1 = new ccStreamReader;
            onm->rb0->OpenBuffer(buffsize, buffnum);
            onm->rb1->OpenBufferData(onm->buff, bsize, 0x8000U);
        }
        else {
            onm->buff = ccMemalignB(0x80, 0x20000);
            onm->rb0 = new ccRingBufferTh;
            onm->rb1 = new ccStreamReader;
            onm->rb0->OpenBuffer(onm->buff, buffsize, buffnum);
            onm->rb1->OpenBuffer(buffsize, buffnum);
        }

        onm->ungzip = new ccUngzip(*onm->rb0, *onm->rb1);
        auto* gzip = ccStartThread(ccLoadStreamOnMemGzipTh, 0x11, 0x10000);
        gzip->SetParam(0, onm);
        onm->ungzipTscb = gzip;
    }
    else {
        onm->buff = ccMemalignB(0x80, bsize);
        onm->rb1 = new ccStreamReader;
        onm->rb1->OpenBufferData(onm->buff, bsize, 0x8000U);
    }

    auto* loader = ccStartThread(ccLoadStreamOnMemReadTh, 0x10, 0x1000);
    loader->SetParam(0, onm);

    ccBreathThread(1);

    onm->ccs = new ccStream(onm->rb1);
    onm->ccs->DecodeSetup();

    if (sd->type != -2) {
        onm->rb1->CancelReadBlock();
    }
    while (!onm->rend || (onm->Unpacked && !onm->gend)) {
        ccBreathThread(1);
    }
    ccDeleteThread(loader);
    if (onm->Unpacked) {
        ccDeleteThread(onm->ungzipTscb);
        delete onm->ungzip;
        delete onm->rb0;
        onm->ungzipTscb = nullptr;
        onm->ungzip = nullptr;
        onm->rb0 = nullptr;
    }
    if (sd->type != -2) {
        delete onm->rb1;
        ccFree(onm->buff);
        onm->buff = nullptr;
        onm->rb1 = nullptr;
        onm->ccs->reader = nullptr;
        onm->ccs->readBuff = nullptr;
    }
}

void ccRequestLoadStreamGateHack(int code, int nowArea, int afterArea)
{
    sysPcmSound.Open(saveData->voice);
    ccStreamInit(code);

    ccSndStreamCtrl(code, strPtr->sd, 0);

    strPtr->RequestStrPlayGH(nowArea, afterArea);

    ccSndStreamCtrl(code, strPtr->sd, 1);
    ccSnd->strSeEnd();

    sysPcmSound.Close();

    delete strPtr;

    strPtr = 0;
}

void ccStreamLoadPlay::RequestStrPlayGH(int nowArea, int afterArea)
{
    STREAMDATA* strtbl;
    ccTscb* tsm01;
    ccLayer* saveLayer;
    ccDrawEnv* saveDrawEnv;

    OpenBuffers();

    STREAMDATA* nowtown = ccGetGateHackTown(nowArea, saveData->crisis);
    STREAMDATA* afterEventArea = ccGetGateHackDestination(afterArea);
    AddStream(nowtown + 1);

    tsm01 = ccCheckThreadMoving(GetThreadId());
    tsm01->mask |= 0x10;
    binOfs = sd->ofs;
    ccLoadStreamOnMem(str7000TblPre);
    gateHackTown = onmTbl.size();
    ccLoadStreamOnMem(nowtown);
    ccLoadStreamOnMem(afterEventArea);

    searchPreLoad();
    tsm01->mask = tsm01->mask & ~0x10U;
    strtbl = sd;
    strtbl++;
    for (; strtbl->name; strtbl++) {
        AddStream(strtbl);
    }

    afterEventArea++;
    AddStream(afterEventArea);
    saveLayer = ccLayer::active;
    saveDrawEnv = ccDrawEnv::active;
    StartPcPrefetch();
    StartThreads();
    WaitEnd();
    FinishPlayback(saveLayer, saveDrawEnv);
    sceCdStStop();

    streamEndFlag = 0;
}

unsigned int ccGetStreamFrame()
{
    if (strPtr && strPtr->frameStart && strPtr->decodeNum < strPtr->ccsTbl.size() && strPtr->ccsTbl[strPtr->decodeNum].adrs) {
        return strPtr->ccsTbl[strPtr->decodeNum].adrs->frameNow;
    }
    return 0;
}

unsigned int ccGetStreamNum()
{
    return strPtr ? strPtr->sceneNum : 0;
}

ccStream* ccGetStreamAdrs()
{
    if (strPtr && streamEndFlag && strPtr->decodeNum < strPtr->ccsTbl.size() && strPtr->ccsTbl[strPtr->decodeNum].adrs) {
        return strPtr->ccsTbl[strPtr->decodeNum].adrs;
    }
    return nullptr;
}

int ccGetStreamCode()
{
    if (strPtr) {
        return strPtr->strcode;
    }

    return -1;
}
