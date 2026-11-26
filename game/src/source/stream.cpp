// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1047 after 48
#pragma name_counter 1078 after 54
#pragma name_counter 900048 after 55
#pragma name_counter 1079 after 64
#pragma name_counter 1578 after 479
#pragma name_counter 1595 after 494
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
static void ccLoadStreamOnMemDelete(ccStreamLoadOnmTbl* onm);

ccStreamLoadPlay* strPtr;
static int streamEndFlag;

static signed short ccCheckReadBlock()
{
    return 0;
}

ccStreamLoadPlay::ccStreamLoadPlay()
{
    decodeNum = 0;
    sceneNum = 0;
    readNum = 0;
    ccsNum = 0;
    blocksize = 0x8000;
    blocknum = 4;
    hsync = 200;

    adrs = 0;
    adrs2 = 0;
    pri = 23;
    exitScene = 0;
    tsm0 = 0;
    tsm1 = 0;
    tsm2 = 0;
    onmNum = 0;
    pauseFlag = 0;
    canselFlag = 0;
    readFlag = 0;
    readStop = 0;
    testFlag = 0;
    stPause = 0;
    gateHackTown = -1;
    frameStart = 0;

    for (int i = 0; i < 16; i++) {
        ccsTbl[i].adrs = 0;
#ifdef PC_PORT
        ccsTbl[i].pcStreamBuf = 0;
        ccsTbl[i].pcStreamReader = 0;
#endif
    }
    for (int i = 0; i < 4; i++) {
        ccsTbl[i].adrs = 0;
    }
    for (int i = 0; i < 16; i++) {
        fileSize[i] = 0;
    }
#ifdef PC_PORT
    pcPrefetch = 0;
#endif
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
    if (!PC_FastStream() || ccsNum <= 0) {
        return;
    }
    PcStreamPrefetchReq reqs[16];
    for (int i = 0; i < ccsNum; i++) {
        reqs[i].lsn = PcEntryLsn(i);
        reqs[i].size = (unsigned int)ccsTbl[i].size;
        reqs[i].gzip_size = ccsTbl[i].gzip;
        reqs[i].skip = ccsTbl[i].type == -2;
    }
    pcPrefetch = PC_StreamPrefetchStart(reqs, ccsNum);
}
// Entry i's first sector on the disc.
unsigned int ccStreamLoadPlay::PcEntryLsn(int i)
{
    const sceCdlFILE& fp = (!saveData->parodyFlag && !saveData->voice) ? ccCd->fpStream[sd->type] : ccCd->fpStreamP[sd->type];
    return fp.lsn + ((binOfs + 0x7FF) >> 11) + (unsigned int)((ccsTbl[i].ofs + 0x7FF) / 0x800);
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
                if ((unsigned int)++spdNum >= 4) {
                    spdNum = 0;
                }
                ccsTbl[readNum].adrs->frameSpd = spdTbl[spdNum];
            }
        }


        else if (game->status == 2 && DESKTOP_FLG == 1) {
            if ((ccSys->pad[0].push & saveData->assignPADcancel) && frameStart == 1) {
                goto cancel;
            }
        }


        else if (CheckPause()) {
            while (ccsTbl[readNum].flag & StreamScenePaused) {
                ccBreathThread(1);
            }
            goto cancel;
        }
        else {
            if (!(ccsTbl[decodeNum].flag & 0x80) && frameStart == 1) {


                if (((~ccsTbl[decodeNum].flag & 0x40) && (ccSys->pad[0].push & saveData->assignPADcancel))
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
        PrtBlock(5, 6);
        ccBreathThread(1);
    }
}

void ccStreamLoadPlay::ResetPause()
{
    ccsTbl[readNum].flag &= ~StreamScenePaused;
}

ccStream* ccStreamLoadPlay::CheckPause()
{
    if (ccsTbl[readNum].flag & StreamScenePaused) {
        if (readNum == sceneNum) {
            return ccsTbl[sceneNum].adrs;
        }
    }
    return 0;
}

void ccStreamLoadPlay::PrtBlock(int, int)
{
}

void ccStreamLoadPlay::ExitScene()
{
    if (ccsTbl[sceneNum].type == -2) {
        exitScene = 1;
    }
    exitScene = 1;
}

static void ccReadThread(ccTscb* tsm)
{
    ((ccStreamLoadPlay*)tsm->param[0])->ReadThread(tsm);
}

void ccStreamLoadPlay::ReadThread(ccTscb* tsm)
{
    int loopNum;
    int rest;
    char* readBuff;
    int filesize;
    unsigned int sect;
    unsigned int lsn;
    ccStreamReader* rp = 0;
    char* radrs;
    unsigned int rsize;

    loopNum = filesize = 0; // UNUSED: for DWARF
    readBuff = 0; // UNUSED: for DWARF






    while (readNum < ccsNum) {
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
























































        if (!saveData->parodyFlag) {
            if (!saveData->voice) {

                lsn = ccCd->fpStream[sd->type].lsn + ((binOfs + 0x7FF) >> 11);
            }
            else {
                lsn = ccCd->fpStreamP[sd->type].lsn + ((binOfs + 0x7FF) >> 11);
            }
        }
        else {

            lsn = ccCd->fpStreamP[sd->type].lsn + ((binOfs + 0x7FF) >> 11);
        }



        lsn += (ccsTbl[readNum].ofs + 0x7FF) / 0x800;





        ccCd->StStart(lsn);

        if (ccsTbl[readNum].gzip) {

            rp = &reader2;
        }
        else {
            rp = &reader;
        }

        rest = ccsTbl[readNum].size;
        fileSize[readNum] = rest;
        while (rest) {



            if (rp->CheckCancelWriteBlock()) {
                break;
            }


            rsize = rp->CheckWriteBlock(&radrs);
            if (rsize) {

                if (blocksize != rsize) {

                    ccHalt();
                }


                rsize = rsize < rest ? rsize : rest;

                sect = (rsize + 0x7FF) >> 11;
                if (!testFlag) {
                    ccCd->Read2(lsn, sect, radrs);
                }
                else {
                    ccCd->ReadSt(sect, radrs);
                }


                rp->SetWriteBlock(rsize);

                rest -= rsize;
            }
        }
        rp->EndWriteBlock();


        readNum++;
        if (testFlag) {
            sceCdStStop();
        }
    }
    if (testFlag) {
        sceCdStStop();
    }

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
    int rnum;
    int rest;
#ifdef PC_PORT
    if (pcPrefetch) {
        ccDeleteThread(tsm);
        tsm->Breath(1);
        return;
    }
#endif
    rnum = 0;


    ungzip.SetBuffer(&reader2, &reader);
    while (rnum < ccsNum) {

        if (ccsTbl[rnum].type == -2) {
            rnum++;
            continue;
        }


        if (!ccsTbl[rnum].gzip) {
            rnum++;
            continue;
        }

        while (!fileSize[rnum]) {

            tsm->Breath(1);
        }

        rest = fileSize[rnum];
        ungzip.Decode(rest);



















































        rnum++;
    }


    ccDeleteThread(tsm);
    tsm->Breath(1);
}

static void ccDecodeThread(ccTscb* tsm)
{
    ((ccStreamLoadPlay*)tsm->param[0])->DecodeThread(tsm);
}

void ccStreamLoadPlay::DecodeThread(ccTscb* tsm)
{
    int i;
    int onmem;
    ccTscb* t;
    unsigned int sceneFlag;
    char name[32];
    ccStream* ccsadrs;
    t = 0; // UNUSED: for DWARF
    tsm->mask |= 0x10;

    onmem = 0;

    sceneFlag = 0;



    ccInitStreamDemoThread();

    while (decodeNum < ccsNum) {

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
                ccLoadStreamOnMemDelete(onmTbl[gateHackTown]);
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



        sceneFlag = !ccsTbl[decodeNum].type || decodeNum + 1 >= ccsNum ? 0 : 4;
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
            if (!ccsTbl[i].GetType()) {

                delete ccsTbl[i].adrs;
                ccsTbl[i].adrs = 0;
#ifdef PC_PORT
                FreePcEntry(i);
#endif
                ccsTbl[i].type = -3;
            }
            else if (ccsTbl[i].GetType() > 0) {
                ccsTbl[i].type = ccsTbl[i].GetType() - 1;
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





    ccPcmSound::active->Open();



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

    if (!saveData->parodyFlag) {
        if (!saveData->voice) {
            sdata = streamTbl[code];
        }
        else {
            sdata = streamTblE[code];
        }
    }








    ccSnd->strSeInit(code);













    strPtr = new ccStreamLoadPlay;
    strPtr->sd = sdata;

    streamEndFlag = 1;


    strPtr->testFlag = 1;












    ccCd->StInit();


    return strPtr;
}

void ccStreamLoadPlay::RequestStrPlay(int param)
{
    int i;
    STREAMDATA* strtbl;
    ccTscb* effTscb1;
    ccTscb* effTscb2;
    ccLayer* saveLayer;
    ccDrawEnv* saveDrawEnv;

    skip = param;
    flag = 1;
    adrs = ccMemalignB(0x80, 0x20000);
    adrs2 = ccMemalignB(0x80, 0x20000);
    reader.SetStreamBuffer(adrs, 0x8000, 4, ccCheckReadBlock, 0);
    reader2.SetStreamBuffer(adrs2, 0x8000, 4, ccCheckReadBlock, 0);
    searchPreLoad();
    strtbl = sd + 1;
    while (strtbl->name) {
        if (strtbl->flag == 2) {
            strtbl += skip;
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

    while (!tsm1->param[1]) {
        ccBreathThread(1);
    }

    ccLayer::active = saveLayer;
    ccDrawEnv::active = saveDrawEnv;
    for (i = 0; i < ccsNum; i++) {
        if (ccsTbl[i].type == -1) {
            delete ccsTbl[i].adrs;
            ccsTbl[i].adrs = 0;
#ifdef PC_PORT
            FreePcEntry(i);
#endif
        }
    }

    for (i = 0; i < onmNum; i++) {
        if (onmTbl[i]) {
            ccLoadStreamOnMemDelete(onmTbl[i]);
            delete onmTbl[i];
            onmTbl[i] = 0;
        }
    }

    do {
        ccBreathThread(1);
    } while (!tsm0->param[1] || !tsm1->param[1]);
    if (strEffLayer) {
        delete strEffLayer;
        strEffLayer = 0;
    }

    streamEndFlag = 0;
}

void ccStreamLoadPlay::searchPreLoad()
{
    int* param;
    STREAMDATA* data;






    binOfs = sd->ofs;
    param = (int*)&binOfs;



    for (data = sd + 1; data->name; data++) {
        if (data->type == -2) {
            ccLoadStreamOnMem(data, param);
        }
    }


    for (data = sd + 1; data->name; data++) {
        if (data->flag == 0x10) {
            ccLoadStreamOnMem(data, param);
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
    int* param;
    ccRingBufferTh* rp;
    unsigned int sect;
    unsigned int lsn;
    unsigned int rest;
    unsigned int blocksize;
    char* radrs;
    unsigned int rsize;
    onm = (ccStreamLoadOnmTbl*)tsm->GetParamValue(0);
    sdata = onm->sd;
    param = onm->param;
    rp = sdata->gzip ? onm->rb0 : onm->rb1;

    tsm->mask |= 4;
    tsm->name = "StreamRead";



























    blocksize = rp->GetBlockSize();

    if (!saveData->parodyFlag) {
        if (!saveData->voice) {

            lsn = ccCd->fpStream[strPtr->sd->type].lsn + (*param + 0x7FF) / 0x800;
        }
        else {
            lsn = ccCd->fpStreamP[strPtr->sd->type].lsn + (*param + 0x7FF) / 0x800;
        }
    }
    else {

        lsn = ccCd->fpStreamP[strPtr->sd->type].lsn + (*param + 0x7FF) / 0x800;
    }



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

static void ccLoadStreamOnMemDelete(ccStreamLoadOnmTbl* onm)
{
    if (onm) {
        if (onm->ccs) {
            delete onm->ccs;
        }
        if (onm->rb0) {
            delete onm->rb0;
        }
        if (onm->rb1) {
            delete onm->rb1;
        }
        if (onm->ungzip) {
            delete onm->ungzip;
        }
        if (onm->ungzipTscb) {
            ccDeleteThread(onm->ungzipTscb);
        }
        if (onm->buff) {
            ccFree(onm->buff);
        }
#ifdef PC_PORT
        if (onm->pcHostBuf) {
            PC_FreeStreamBuf(onm->pcHostBuf);
            onm->pcHostBuf = 0;
        }
#endif
        onm->rb0 = 0;
#ifdef PC_PORT
        onm->rb1 = 0;
        onm->ccs = 0;
#else
        onm->rb0 = 0;
#endif
        onm->ungzip = 0;
        onm->ungzipTscb = 0;
        onm->rend = 0;
        onm->gend = 0;
    }
}

void ccStreamLoadPlay::ccLoadStreamOnMem(STREAMDATA* sd, int* param)
{
    ccTscb* tsm1;
    ccTscb* tsm2;
    unsigned int buffsize;
    unsigned int buffnum;
    unsigned int blnum;
    unsigned int bsize;
    ccStreamLoadOnmTbl* onm;
    buffsize = 0x8000;
    buffnum = 4;
    if (onmNum > 4) {

        ccHalt();
    }






    blnum = ((unsigned int)sd->size + 0x7FFF) >> 15;
    bsize = blnum << 15;











    onm = new ccStreamLoadOnmTbl;
    onm->param = param;
    onm->sd = sd;
    onm->rend = 0;
    onm->rb0 = 0;
    onm->rb1 = 0;
    onm->ungzip = 0;
    onm->ungzipTscb = 0;
    onm->ccs = 0;
#ifdef PC_PORT
    onm->pcHostBuf = 0;
    onm->buff = 0;
#endif


    onmTbl[onmNum++] = onm;
#ifdef PC_PORT
    if (PC_FastStream()) {
        unsigned int lsn;
        if (!saveData->parodyFlag && !saveData->voice) {
            lsn = ccCd->fpStream[strPtr->sd->type].lsn + (*param + 0x7FF) / 0x800;
        }
        else {
            lsn = ccCd->fpStreamP[strPtr->sd->type].lsn + (*param + 0x7FF) / 0x800;
        }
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
            return;
        }
        if (pcBuf) {
            PC_FreeStreamBuf(pcBuf);
        }
    }
#endif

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
    STREAMDATA* sdata;



    ccPcmSound::active->Open();

    strPtr = 0;

    if (!saveData->voice) {
        sdata = streamTbl[code];
    }
    else {
        sdata = streamTblE[code];
    }

    ccSnd->strSeInit(code);

    strPtr = new ccStreamLoadPlay;
    strPtr->sd = sdata;

    streamEndFlag = 1;


    strPtr->testFlag = 1;












    ccCd->StInit();

    ccSndStreamCtrl(code, sdata, 0);

    strPtr->RequestStrPlayGH(nowArea, afterArea);


    ccSndStreamCtrl(code, sdata, 1);
    ccSnd->strSeEnd();

    ccPcmSound::active->Close();

    delete strPtr;

    strPtr = 0;
}

static inline STREAMDATA* GetAfterArea(int area, ccGateHackOut*& outTbl, int& offset)
{
    STREAMDATA* tbl;

    if (!saveData->voice) {
        tbl = str7000TblAfter;
    }
    else {
        tbl = str7000TblAfterE;
    }

    outTbl = str7000Out;
    while (1) {
        if (outTbl->areaNum < 0) {
            offset = 0;
            break;
        }

        if (outTbl->areaNum == area) {
            offset = outTbl->tblNum * 2;
            break;
        }

        outTbl++;
    }

    tbl += offset;
    return tbl;
}

void ccStreamLoadPlay::RequestStrPlayGH(int nowArea, int afterArea)
{
    int i;
    STREAMDATA* strtbl;
    STREAMDATA* nowtown;
    STREAMDATA* afterEventArea;
    STREAMDATA* data;
    int offset;
    ccGateHackOut* outTbl;
    ccTscb* tsm01;
    ccLayer* saveLayer;
    ccDrawEnv* saveDrawEnv;

    flag = 1;
    adrs = ccMemalignB(0x80, 0x20000);
    adrs2 = ccMemalignB(0x80, 0x20000);
    reader.SetStreamBuffer(adrs, 0x8000, 4, ccCheckReadBlock, 0);
    reader2.SetStreamBuffer(adrs2, 0x8000, 4, ccCheckReadBlock, 0);
    if (nowArea < 0) {
        nowArea = 0;
    }

    if (!saveData->voice) {
        nowtown = str7000TblPre;
    }
    else {
        nowtown = str7000TblPreE;
    }

    ccsPreRead[0] = *nowtown;
    if (!saveData->crisis) {
        if (!saveData->voice) {
            nowtown = &str7000TblTown[nowArea * 2];
        }
        else {
            nowtown = &str7000TblTownE[nowArea * 2];
        }
    }
    else {
        if (!saveData->voice) {
            nowtown = &str7000TblTownC[nowArea * 2];
        }
        else {
            nowtown = &str7000TblTownCE[nowArea * 2];
        }
    }

    ccsPreRead[1] = *nowtown;
    strPtr->gateHackTown = 1;
    AddStream(nowtown + 1);
    afterEventArea = GetAfterArea(afterArea, outTbl, offset);
    ccsPreRead[2] = *afterEventArea;
    ccsPreRead[3].name = 0;
    tsm01 = ccCheckThreadMoving(GetThreadId());
    tsm01->mask |= 0x10;
    data = ccsPreRead;
    binOfs = sd->ofs;
    while (data->name) {
        ccLoadStreamOnMem(data, (int*)&binOfs);
        data++;
    }

    searchPreLoad();
    tsm01->mask = tsm01->mask & ~0x10U;
    strtbl = sd + 1;
    for (; strtbl->name; strtbl++) {
        AddStream(strtbl);
    }

    AddStream(afterEventArea + 1);
    saveLayer = ccLayer::active;
    saveDrawEnv = ccDrawEnv::active;
#ifdef PC_PORT
    StartPcPrefetch();
#endif
    StartThreads();
    WaitEnd();
    while (!tsm1->param[1]) {
        ccBreathThread(1);
    }

    ccLayer::active = saveLayer;
    ccDrawEnv::active = saveDrawEnv;
    for (i = 0; i < ccsNum; i++) {
        if (ccsTbl[i].type == -1) {
            delete ccsTbl[i].adrs;
            ccsTbl[i].adrs = 0;
#ifdef PC_PORT
            FreePcEntry(i);
#endif
        }
    }

    for (i = 0; i < onmNum; i++) {
        if (onmTbl[i]) {
            ccLoadStreamOnMemDelete(onmTbl[i]);
            delete onmTbl[i];
            onmTbl[i] = 0;
        }
    }

    do {
        ccBreathThread(1);
    } while (!tsm0->param[1] || !tsm1->param[1]);
    if (testFlag) {
        sceCdStStop();
    }

    streamEndFlag = 0;
}

unsigned int ccGetStreamFrame()
{
    if (strPtr) {
        if (strPtr->frameStart) {
            return strPtr->ccsTbl[strPtr->decodeNum].adrs->frameNow;
        }
        return 0;
    }
    return 0;
}

signed short ccGetStreamNum()
{
    if (strPtr) {
        return strPtr->sceneNum;
    }

    return 0;
}

ccStream* ccGetStreamAdrs()
{
    if (strPtr && streamEndFlag && strPtr->ccsTbl[strPtr->decodeNum].adrs) {

        return strPtr->ccsTbl[strPtr->decodeNum].adrs;
    }
    return 0;
}

int ccGetStreamCode()
{
    if (strPtr) {
        return strPtr->strcode;
    }

    return -1;
}
