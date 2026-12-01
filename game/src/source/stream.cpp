#include "source/testhook.h"
#include <algorithm>
#include <iterator>
#include "source/stream.h"
#include "cchalt.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/desktop.h"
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
extern "C" void ps2_log(const char* fmt, ...);

enum {
    StreamPauseRequested = 0x01,
    StreamScenePaused = 0x20,
};

static signed short ccCheckReadBlock();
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

static signed short ccCheckReadBlock()
{
    return 0;
}

void ccStreamLoadPlay::AddStream(STREAMDATA* d)
{
#ifdef PC_PORT
    pcPrefetch = 0;
#endif
    ccStreamLoadTbl entry {};
    entry.name = d->name;
    entry.type = d->type;
    entry.flag = d->flag;
    entry.gzip = d->gzip;
    entry.ofs = d->ofs;
    entry.size = d->size;
    ccsTbl.push_back(entry);
}
#ifdef PC_PORT
void ccStreamLoadPlay::FreePcEntry(int i)
{
    if (ccsTbl[i].pcStreamReader) {
        delete ccsTbl[i].pcStreamReader;
        ccsTbl[i].pcStreamReader = 0;
    }
    if (ccsTbl[i].pcStreamBuf) {
        PC_FreeStreamBuf(ccsTbl[i].pcStreamBuf);
        ccsTbl[i].pcStreamBuf = 0;
    }
}
void ccStreamLoadPlay::StartPcPrefetch()
{
    const int count = static_cast<int>(ccsTbl.size());
    if (!PC_FastStream() || count <= 0) {
        return;
    }
    imoq::Vector<PcStreamPrefetchReq> reqs(count);
    for (int i = 0; i < count; i++) {
        reqs[i].lsn = PcEntryLsn(i);
        reqs[i].size = (unsigned int)ccsTbl[i].size;
        reqs[i].gzip_size = ccsTbl[i].gzip;
        reqs[i].skip = ccsTbl[i].type == -2;
    }
    pcPrefetch = PC_StreamPrefetchStart(reqs.data(), count);
}
// Entry i's first sector on the disc.
unsigned int ccStreamLoadPlay::PcEntryLsn(int i)
{
    // As ReadThread finds it
    return SelectStreamBaseLsn(sd->type) + ((binOfs + 0x7FF) >> 11) + (unsigned int)((ccsTbl[i].ofs + 0x7FF) / 0x800);
}
#endif

void ccStreamLoadPlay::StartThreads()
{
    tsm0 = ccStartThread((void (*)(void*))ccReadThread, pri + 2, 0x800);
    SetName(tsm0, "Read");
    tsm0->param[0] = (spointer)this;
    tsm0->param[1] = 0;
    tsm2 = ccStartThread((void (*)(void*))ccGzipThread, pri + 3, 0x10000);
    SetName(tsm2, "Gzip");
    tsm2->param[0] = (spointer)this;
    tsm1 = ccStartThread((void (*)(void*))ccDecodeThread, pri + 4, 0x1000);
    SetName(tsm1, "Decode");
    tsm1->param[0] = (spointer)this;
    tsm1->param[1] = 0;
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
        canselFlag = 1;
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
    ((ccStreamLoadPlay*)tsm->param[0])->ReadThread(tsm);
}

void ccStreamLoadPlay::ReadThread(ccTscb* tsm)
{
    int rest;
    unsigned int sect;
    unsigned int lsn;
    ccStreamReader* rp = &reader;
    char* radrs;
    unsigned int rsize;

    while (readNum < ccsTbl.size()) {
        tsm->mask = tsm->mask & ~4U;

        if (ccsTbl[readNum].flag & StreamPauseRequested) {
            ccsTbl[readNum].flag |= StreamScenePaused;
            while (ccsTbl[readNum].flag & StreamScenePaused) {
                tsm->Breath(1);
            }
        }

        tsm->mask |= 4;

        if (ccsTbl[readNum].type == -2) {
            readNum++;
            continue;
        }
#ifdef PC_PORT
        if (pcPrefetch) {
            readNum++;
            continue;
        }
#endif

        lsn = SelectStreamBaseLsn(sd->type) + ((binOfs + 0x7FF) >> 11);

        lsn += (ccsTbl[readNum].ofs + 0x7FF) / 0x800;

        ccCd->StStart(lsn);

        if (ccsTbl[readNum].gzip) {
            rp = &reader2;
        }
        else {
            rp = &reader;
        }

        rest = ccsTbl[readNum].size;
        ccsTbl[readNum].readStarted = true;
        while (rest) {
            if (rp->CheckCancelWriteBlock()) {
                break;
            }

            rsize = rp->CheckWriteBlock(&radrs);
            if (rsize) {
                if (blocksize != rsize) {
                    ccHalt();
                }

                rsize = std::min(rsize, static_cast<unsigned int>(rest));

                sect = (rsize + 0x7FF) >> 11;
                ccCd->ReadSt(sect, radrs);
                rp->SetWriteBlock(rsize);

                rest -= rsize;
            }
        }
        rp->EndWriteBlock();

        readNum++;
        sceCdStStop();
    }
    sceCdStStop();

    tsm->mask = tsm->mask & ~4U;
    if (rp) {
        rp->EndWriteBlock();
    }

    tsm->param[1] = 1;
    while (1) {
        tsm->Breath(1);
    }
}

static void ccGzipThread(ccTscb* tsm)
{
    ((ccStreamLoadPlay*)tsm->param[0])->GzipDecodeThread(tsm);
}

void ccStreamLoadPlay::GzipDecodeThread(ccTscb* tsm)
{
#ifdef PC_PORT
    if (pcPrefetch) {
        ccDeleteThread(tsm);
        tsm->Breath(1);
        return;
    }
#endif
    ungzip.SetBuffer(&reader2, &reader);
    for (const auto& part : ccsTbl) {
        if (part.type != -2 && part.gzip) {
            while (!part.readStarted) {
                tsm->Breath(1);
            }
            ungzip.Decode(part.size);
        }
    }

    tsm2 = nullptr;
    ccDeleteThread(tsm);
}

static void ccDecodeThread(ccTscb* tsm)
{
    ((ccStreamLoadPlay*)tsm->param[0])->DecodeThread(tsm);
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
#ifdef PC_PORT
            ccStreamReader* sr = &reader;
            if (pcPrefetch) {
                // The read and gzip threads stand down for the prefetcher: an entry it failed is read here.
                unsigned int pcSz = 0;
                void* pcBuf = PC_StreamPrefetchTake(pcPrefetch, decodeNum, &pcSz);
                if (!pcBuf || !pcSz) {
                    PC_FreeStreamBuf(pcBuf);
                    pcBuf = PC_ReadStreamAlloc(PcEntryLsn(decodeNum), (unsigned int)ccsTbl[decodeNum].size, ccsTbl[decodeNum].gzip, &pcSz);
                }
                if (!pcBuf || !pcSz) {
                    ps2_log("[stream] entry %u (%s) of bank %d didn't read: lsn %u, size %d, gzip %u, bank offset %u", decodeNum, ccsTbl[decodeNum].name ? ccsTbl[decodeNum].name : "?", sd->type, PcEntryLsn(decodeNum), ccsTbl[decodeNum].size, ccsTbl[decodeNum].gzip, binOfs);
                    ccHalt(); // (the disc read failed twice: as the PS2 on a read error)
                }
                sr = new ccStreamReader;
                sr->OpenDataSize(pcBuf, pcSz);
                ccsTbl[decodeNum].pcStreamBuf = pcBuf;
                ccsTbl[decodeNum].pcStreamReader = sr;
            }
            ccsTbl[decodeNum].adrs = new ccStream(sr);
#else

            ccsTbl[decodeNum].adrs = new ccStream(&reader);
#endif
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
        ccsTbl[decodeNum].adrs->InitScene(&sysLayer, 0);
        ccsTbl[decodeNum].adrs->PlayScene(pri + 1, 0, sceneFlag);

        ccSetStreamDemoThread(ccsTbl[decodeNum].adrs);
        sceneNum = decodeNum;
        exitScene = 0;

        ccDrawEnv::active = ccsTbl[decodeNum].adrs->drawEnv;

        frameStart = 1;

        pauseFlag = 0;
        canselFlag = 0;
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

            if ((ccsTbl[decodeNum].type == -2 && pauseFlag) || canselFlag) {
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
#ifdef PC_PORT
                FreePcEntry(i);
#endif
                ccsTbl[i].type = -3;
            }
            else if (ccsTbl[i].type > 0) {
                ccsTbl[i].type = ccsTbl[i].type - 1;
            }
        }

        canselFlag = 0;
        decodeNum++;
    }
    tsm->Breath(1);

    tsm->param[1] = 1;
    while (1) {
        tsm->Breath(1);
    }
}

void ccRequestLoadStream(int code)
{
    ccStreamLoadPlay* slp;

    ccPcmSound::active->Open(saveData->voice);

    strPtr = 0;

    slp = ccStreamInit(code);

    ccSndStreamCtrl(code, slp->sd, 0);

    slp->RequestStrPlay(0);

    ccSndStreamCtrl(code, slp->sd, 1);
    ccSnd->strSeEnd();

    ccPcmSound::active->Close();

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
    reader.SetStreamBuffer(adrs, 0x8000, 4, ccCheckReadBlock, 0);
    reader2.SetStreamBuffer(adrs2, 0x8000, 4, ccCheckReadBlock, 0);
}

void ccStreamLoadPlay::FinishPlayback(ccLayer* layer, ccDrawEnv* drawEnv)
{
    while (!tsm1->param[1]) {
        ccBreathThread(1);
    }
    ccLayer::active = layer;
    ccDrawEnv::active = drawEnv;
    for (int i = 0; i < std::ssize(ccsTbl); i++) {
        auto& part = ccsTbl[i];
        if (part.type == -1) {
            delete part.adrs;
            part.adrs = 0;
#ifdef PC_PORT
            FreePcEntry(i);
#endif
        }
    }
    for (auto* preload : onmTbl) {
        delete preload;
    }
    onmTbl.clear();
    do {
        ccBreathThread(1);
    } while (!tsm0->param[1] || !tsm1->param[1]);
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
#ifdef PC_PORT
    StartPcPrefetch();
#endif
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

static inline unsigned int MinU(unsigned int a, unsigned int b)
{
    return a < b ? a : b;
}

static void ccLoadStreamOnMemReadTh(ccTscb* tsm)
{
    ccStreamLoadOnmTbl* onm;
    STREAMDATA* sdata;
    ccRingBufferTh* rp;
    unsigned int sect;
    unsigned int lsn;
    unsigned int rest;
    unsigned int blocksize;
    char* radrs;
    unsigned int rsize;
    onm = (ccStreamLoadOnmTbl*)tsm->GetParamValue(0);
    sdata = onm->sd;
    rp = sdata->gzip ? onm->rb0 : onm->rb1;

    tsm->mask |= 4;
    tsm->name = "StreamRead";

    blocksize = rp->GetBlockSize();

    lsn = SelectStreamBaseLsn(strPtr->sd->type) + (onm->bankOffset + 0x7FF) / 0x800;

    lsn += (sdata->ofs + 0x7FF) / 0x800;

    ccCd->StStart(lsn);

    rest = sdata->size;
    while (rest) {
        rsize = rp->CheckWriteBlock(&radrs);
        if (rsize) {
            if (blocksize != rsize) {
                ccHalt();
            }

            rsize = MinU(rsize, rest);

            sect = (rsize + 0x7FF) >> 11;
            ccCd->ReadSt(sect, radrs);

            rp->SetWriteBlock(rsize);

            rest -= rsize;
        }
    }
    rp->EndWriteBlock();

    sceCdStStop();

    onm->rend = 1;
    while (1) {
        tsm->Breath(1);
    }
}

static void ccLoadStreamOnMemGzipTh(ccTscb* tsm)
{
    ccStreamLoadOnmTbl* onm = (ccStreamLoadOnmTbl*)tsm->GetParamValue(0);

    tsm->mask |= 4;
    tsm->name = "StreamGzip";

    onm->ungzip->Decode(0);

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
#ifdef PC_PORT
    if (pcHostBuf) {
        PC_FreeStreamBuf(pcHostBuf);
        pcHostBuf = 0;
    }
#endif
    delete ccs;
    delete rb0;
    delete rb1;
    delete ungzip;
    if (buff) {
        ccFree(buff);
    }
}

void ccStreamLoadPlay::ccLoadStreamOnMem(STREAMDATA* sd)
{
    ccTscb* tsm1;
    ccTscb* tsm2;
    constexpr unsigned int buffsize = 0x8000;
    constexpr unsigned int buffnum = 4;
    unsigned int blnum = (static_cast<unsigned int>(sd->size) + 0x7FFF) >> 15;
    unsigned int bsize = blnum << 15;

    ccStreamLoadOnmTbl* onm = new ccStreamLoadOnmTbl;
    onm->bankOffset = binOfs;
    onm->sd = sd;
#ifdef PC_PORT
    if (PC_FastStream()) {
        // As ccLoadStreamOnMemReadTh reads it, whole, at once
        unsigned int lsn = SelectStreamBaseLsn(strPtr->sd->type) + (onm->bankOffset + 0x7FF) / 0x800;
        lsn += (unsigned int)((sd->ofs + 0x7FF) / 0x800);
        unsigned int pcSz = 0;
        void* pcBuf = PC_ReadStreamAlloc(lsn, (unsigned int)sd->size, sd->gzip, &pcSz);
        if (pcBuf && pcSz > 0) {
            onm->pcHostBuf = pcBuf;
            onm->rb1 = new ccStreamReader;
            onm->rb1->OpenDataSize(pcBuf, pcSz);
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
        if (pcBuf) {
            PC_FreeStreamBuf(pcBuf);
        }
    }
#endif
    onmTbl.push_back(onm);

    if (sd->gzip) {
        if (sd->type == -2) {
            blnum = (sd->gzip + 0x7FFF) >> 15;
            bsize = blnum << 15;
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

        onm->ungzip = new ccUngzip;
        onm->ungzip->SetBuffer(onm->rb0, onm->rb1);
        tsm1 = ccStartThread(ccLoadStreamOnMemGzipTh, 0x11, 0x10000);
        tsm1->param[0] = (spointer)onm;
        onm->ungzipTscb = tsm1;
    }
    else {
        onm->buff = ccMemalignB(0x80, bsize);
        onm->rb1 = new ccStreamReader;
        onm->rb1->OpenBufferData(onm->buff, bsize, 0x8000U);
    }

    tsm2 = ccStartThread(ccLoadStreamOnMemReadTh, 0x10, 0x1000);
    tsm2->param[0] = (spointer)onm;

    ccBreathThread(1);

    onm->ccs = new ccStream(onm->rb1);
    onm->ccs->DecodeSetup();

    while (!onm->rend) {
        ccBreathThread(1);
    }

    ccDeleteThread(tsm2);

    if (sd->type != -2) {
        ccFree(onm->buff);
        delete onm->rb1;
        onm->buff = 0;
        onm->rb1 = 0;
#ifdef PC_PORT
        onm->ccs->reader = 0;
        onm->ccs->readBuff = 0;
#endif

        if (sd->gzip) {
            while (!onm->gend) {
                ccBreathThread(1);
            }
            ccDeleteThread(onm->ungzipTscb);
            delete onm->ungzip;
            delete onm->rb0;
            onm->ungzipTscb = 0;
            onm->ungzip = 0;
            onm->rb0 = 0;
        }
    }
}

void ccRequestLoadStreamGateHack(int code, int nowArea, int afterArea)
{
    ccPcmSound::active->Open(saveData->voice);
    ccStreamInit(code);

    ccSndStreamCtrl(code, strPtr->sd, 0);

    strPtr->RequestStrPlayGH(nowArea, afterArea);

    ccSndStreamCtrl(code, strPtr->sd, 1);
    ccSnd->strSeEnd();

    ccPcmSound::active->Close();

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
#ifdef PC_PORT
    StartPcPrefetch();
#endif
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
