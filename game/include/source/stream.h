#ifndef STREAM_H
#define STREAM_H

#include <vector>
#include "source/strtbl.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "system/ungzip.h"
#include "pc_files.h"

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
    u8* pcStreamBuf = nullptr;
    ccStreamReader* pcStreamReader = nullptr;
    const char* name = nullptr;
    ccStream* adrs = nullptr;
    signed short type = 0;
    signed short flag = 0;
    unsigned int gzip = 0;
    int ofs = 0;
    int size = 0;

    bool readStarted = false;

    void Free_Buffer();
};

class ccStreamLoadOnmTbl {
public:
    u8* pcHostBuf = nullptr;
    unsigned int bankOffset = 0;
    STREAMDATA* sd = nullptr;
    ccRingBufferTh* rb0 = nullptr;
    ccStreamReader* rb1 = nullptr;
    ccUngzip* ungzip = nullptr;
    ccTscb* ungzipTscb = nullptr;
    void* buff = nullptr;
    unsigned char rend = 0;
    unsigned char gend = 0;
    ccStream* ccs = nullptr;

    ~ccStreamLoadOnmTbl();
};

class ccStreamLoadPlay {
public:
    PcStreamPrefetch* pcPrefetch = nullptr;
    void StartPcPrefetch();
    u32 PcEntryLsn(usize index) const;
    ccStreamReader reader;
    std::vector<ccStreamLoadTbl> ccsTbl;
    unsigned int readNum = 0;
    unsigned int sceneNum = 0;
    unsigned int decodeNum = 0;
    void* adrs = nullptr;
    static constexpr int pri = 23;
    bool exitScene = false;
    bool readDone = false;
    bool decodeDone = false;
    ccTscb* readThread = nullptr;
    ccTscb* decodeThread = nullptr;
    std::vector<ccStreamLoadOnmTbl*> onmTbl;
    STREAMDATA* sd = nullptr;
    unsigned int binOfs = 0;
    unsigned int frameStart = 0;
    int strcode = -1;
    bool pauseFlag = false;
    bool cancelFlag = false;
    int gateHackTown = -1;
    ccTscb* gzipThread = nullptr;
    ccStreamReader reader2;
    void* adrs2 = nullptr;
    ccUngzip ungzip{reader2, reader};

    ~ccStreamLoadPlay()
    {
        if (readThread) {
            ccDeleteThread(readThread);
        }

        if (decodeThread) {
            ccDeleteThread(decodeThread);
        }

        if (gzipThread) {
            ccDeleteThread(gzipThread);
        }
        ccFree(adrs);
        ccFree(adrs2);
        for (auto& part : ccsTbl) {
            part.Free_Buffer();
        }
        PC_StreamPrefetchDestroy(pcPrefetch);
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

    bool IsAllEnd() const
    {
        return readNum == ccsTbl.size() && decodeNum == ccsTbl.size();
    }

    void AddStream(STREAMDATA* d);
    void OpenBuffers();
    void FinishPlayback(ccLayer* layer, ccDrawEnv* drawEnv);

    void StartThreads();
};

void ccRequestLoadStream(int code);
void ccRequestLoadStreamGateHack(int code, int nowArea, int afterArea);
unsigned int ccGetStreamFrame();
unsigned int ccGetStreamNum();

ccStreamLoadPlay* ccStreamInit(int code);

#endif
