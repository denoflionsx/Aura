#ifndef STREAM_H
#define STREAM_H

#include "imoq/vector.h"
#include "source/strtbl.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "system/ungzip.h"
#ifdef PC_PORT
#include "pc_files.h"
#endif

class ccLayer;
class ccDrawEnv;
class ccStream;
class ccStreamLoadPlay;

extern ccStreamLoadPlay* strPtr;

int ccGetStreamCode();
void ccThExecuteStream(ccTscb* tsm);
ccStream* ccGetStreamAdrs();

class ccStreamLoadTbl {
public:
#ifdef PC_PORT
    void* pcStreamBuf;
    ccStreamReader* pcStreamReader;
#endif
    /* 0x00 */ const char* name = nullptr;
    /* 0x04 */ ccStream* adrs = nullptr;
    /* 0x08 */ signed short type = 0;
    /* 0x0A */ signed short flag = 0;
    /* 0x0C */ unsigned int gzip = 0;
    /* 0x10 */ int ofs = 0;
    /* 0x14 */ int size = 0;

    bool readStarted = false;
};

class ccStreamLoadOnmTbl {
public:
#ifdef PC_PORT
    void* pcHostBuf = nullptr; // (a whole stream read at once: stream.cpp, PC_FastStream)
#endif
    /* 0x00 */ unsigned int bankOffset = 0;
    /* 0x04 */ STREAMDATA* sd = nullptr;
    /* 0x08 */ ccRingBufferTh* rb0 = nullptr;
    /* 0x0C */ ccStreamReader* rb1 = nullptr;
    /* 0x10 */ ccUngzip* ungzip = nullptr;
    /* 0x14 */ ccTscb* ungzipTscb = nullptr;
    /* 0x18 */ void* buff = nullptr;
    /* 0x1C */ unsigned char rend = 0;
    /* 0x1D */ unsigned char gend = 0;
    /* 0x20 */ ccStream* ccs = nullptr;

    ~ccStreamLoadOnmTbl();
}; /* size 0x24 */

class ccStreamLoadPlay {
public:
#ifdef PC_PORT
    void* pcPrefetch = nullptr;
    void StartPcPrefetch();
    unsigned int PcEntryLsn(int i);
    void FreePcEntry(int i);
#endif
    ccStreamReader reader;
    imoq::Vector<ccStreamLoadTbl> ccsTbl;
    unsigned int readNum = 0;
    unsigned int sceneNum = 0;
    unsigned int decodeNum = 0;
    void* adrs = nullptr;
    static constexpr int blocksize = 0x8000;
    static constexpr int pri = 23;
    bool exitScene = false;
    ccTscb* tsm0 = nullptr;
    ccTscb* tsm1 = nullptr;
    imoq::Vector<ccStreamLoadOnmTbl*> onmTbl;
    STREAMDATA* sd = nullptr;
    unsigned int binOfs = 0;
    unsigned int frameStart = 0;
    int strcode = -1;
    bool pauseFlag = false;
    bool canselFlag = false;
    int gateHackTown = -1;
    ccTscb* tsm2 = nullptr;
    ccStreamReader reader2;
    void* adrs2 = nullptr;
    ccUngzip ungzip;

    ~ccStreamLoadPlay()
    {
        if (tsm0) {
            ccDeleteThread(tsm0);
        }

        if (tsm1) {
            ccDeleteThread(tsm1);
        }

        if (tsm2) {
            ccDeleteThread(tsm2);
        }
        ccFree(adrs);
        ccFree(adrs2);
#ifdef PC_PORT
        for (int i = 0; i < static_cast<int>(ccsTbl.size()); i++) {
            FreePcEntry(i);
        }
        PC_StreamPrefetchDestroy(pcPrefetch);
#endif
    }

    void WaitEnd();
    void ResetPause();
    ccStream* CheckPause();
    void ExitScene();
    void ReadThread(ccTscb* tsm);
    void GzipDecodeThread(ccTscb* tsm);
    void DecodeThread(ccTscb* tsm);
    void RequestStrPlay(int param);
    void searchPreLoad();
    void ccLoadStreamOnMem(STREAMDATA* sd);
    void RequestStrPlayGH(int nowArea, int afterArea);

    int IsAllEnd() const
    {
        return readNum == ccsTbl.size() && decodeNum == ccsTbl.size();
    }

    void AddStream(STREAMDATA* d);
    void OpenBuffers();
    void FinishPlayback(ccLayer* layer, ccDrawEnv* drawEnv);

    static void SetName(ccTscb* t, const char* n)
    {
        t->name = n;
    }

    void StartThreads();
};

void ccRequestLoadStream(int code);
void ccRequestLoadStreamGateHack(int code, int nowArea, int afterArea);
unsigned int ccGetStreamFrame();
unsigned int ccGetStreamNum();

ccStreamLoadPlay* ccStreamInit(int code);

#endif
