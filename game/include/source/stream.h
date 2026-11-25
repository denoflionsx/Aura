#ifndef STREAM_H
#define STREAM_H

#include "source/strtbl.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "system/ungzip.h"
#ifdef PC_PORT
#include "pc_files.h"
#endif

class ccStream;
class ccStreamLoadPlay;
class ccTscb;

extern ccStreamLoadPlay* strPtr;

int ccGetStreamCode();
void ccThExecuteStream(ccTscb* tsm);
ccStream* ccGetStreamAdrs();

class ccStreamLoadTbl {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ ccStream* adrs;
    /* 0x08 */ signed short type;
    /* 0x0A */ signed short flag;
    /* 0x0C */ unsigned int gzip;
    /* 0x10 */ int ofs;
    /* 0x14 */ int size;
#ifdef PC_PORT
    void* pcStreamBuf;
    ccStreamReader* pcStreamReader;
#endif

    int GetType()
    {
        return type;
    }
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_ccStreamLoadTbl[sizeof(ccStreamLoadTbl) == 0x18 ? 1 : -1];
#endif

class ccStreamLoadOnmTbl {
public:
    /* 0x00 */ int* param;
    /* 0x04 */ STREAMDATA* sd;
    /* 0x08 */ ccRingBufferTh* rb0;
    /* 0x0C */ ccStreamReader* rb1;
    /* 0x10 */ ccUngzip* ungzip;
    /* 0x14 */ ccTscb* ungzipTscb;
    /* 0x18 */ void* buff;
    /* 0x1C */ unsigned char rend;
    /* 0x1D */ unsigned char gend;
    /* 0x20 */ ccStream* ccs;
#ifdef PC_PORT
    void* pcHostBuf;
#endif
}; /* size 0x24 */
#ifndef PC_PORT
typedef char check_size_ccStreamLoadOnmTbl[sizeof(ccStreamLoadOnmTbl) == 0x24 ? 1 : -1];
#endif

class ccStreamLoadPlay {
public:
    /* 0x000 */ ccStreamReader reader;
    /* 0x040 */ ccStreamLoadTbl ccsTbl[16];
    /* 0x1C0 */ signed short ccsNum;
    /* 0x1C2 */ signed short readNum;
    /* 0x1C4 */ signed short sceneNum;
    /* 0x1C6 */ signed short decodeNum;
    /* 0x1C8 */ void* adrs;
    /* 0x1CC */ int blocksize;
    /* 0x1D0 */ signed short blocknum;
    /* 0x1D2 */ signed short hsync;
    /* 0x1D4 */ signed short pri;
    /* 0x1D6 */ unsigned char exitScene;
    /* 0x1D7 */ unsigned char flag;
    /* 0x1D8 */ ccTscb* tsm0;
    /* 0x1DC */ ccTscb* tsm1;
    /* 0x1E0 */ ccStream* ccs0;
    /* 0x1E4 */ ccStreamLoadOnmTbl* onmTbl[4];
    /* 0x1F4 */ int onmNum;
    /* 0x1F8 */ STREAMDATA* sd;
    /* 0x1FC */ STREAMDATA ccsPreRead[4];
    /* 0x24C */ int fd;
    /* 0x250 */ unsigned int binOfs;
    /* 0x254 */ int skip;
    /* 0x258 */ unsigned int frameStart;
    /* 0x25C */ int strcode;
    /* 0x260 */ unsigned char pauseFlag;
    /* 0x261 */ unsigned char canselFlag;
    /* 0x262 */ unsigned char readFlag;
    /* 0x263 */ unsigned char readStop;
    /* 0x264 */ unsigned char testFlag;
    /* 0x265 */ unsigned char stPause;
    /* 0x266 */ signed char gateHackTown;
    /* 0x268 */ unsigned int fileSize[16];
    /* 0x2A8 */ ccTscb* tsm2;
    /* 0x2AC */ ccStreamReader reader2;
    /* 0x2EC */ void* adrs2;
    /* 0x2F0 */ ccUngzip ungzip;
#ifdef PC_PORT
    void* pcPrefetch;
    void StartPcPrefetch();
    unsigned int PcEntryLsn(int i);
    void FreePcEntry(int i);
#endif

    ccStreamLoadPlay();

    ~ccStreamLoadPlay()
    {
        if (tsm0) {
            ccDeleteThread(tsm0);
        }

        if (tsm1) {
            ccDeleteThread(tsm1);
        }

        if (flag) {
            ccFree(adrs);
            ccFree(adrs2);
        }
#ifdef PC_PORT
        for (int i = 0; i < 16; i++) {
            FreePcEntry(i);
        }
        PC_StreamPrefetchDestroy(pcPrefetch);
#endif
    }

    void WaitEnd();
    void ResetPause();
    ccStream* CheckPause();
    void PrtBlock(int, int);
    void ExitScene();
    void ReadThread(ccTscb* tsm);
    void GzipDecodeThread(ccTscb* tsm);
    void DecodeThread(ccTscb* tsm);
    void RequestStrPlay(int param);
    void searchPreLoad();
    void ccLoadStreamOnMem(STREAMDATA* sd, int* param);
    void RequestStrPlayGH(int nowArea, int afterArea);

    int IsAllEnd()
    {
        return readNum == ccsNum && decodeNum == ccsNum ? 1 : 0;
    }

    void AddStream(STREAMDATA* d)
    {
        ccsTbl[ccsNum].adrs = 0;
        ccsTbl[ccsNum].name = d->name;
        ccsTbl[ccsNum].type = d->type;
        ccsTbl[ccsNum].flag = d->flag;
        ccsTbl[ccsNum].gzip = d->gzip;
        ccsTbl[ccsNum].ofs = d->ofs;
        ccsTbl[ccsNum].size = d->size;
        ccsNum++;
        ccsTbl[ccsNum].name = 0;
        ccsTbl[ccsNum].type = 0;
        ccsTbl[ccsNum].flag = 0;
        ccsTbl[ccsNum].gzip = 0;
        ccsTbl[ccsNum].ofs = 0;
        ccsTbl[ccsNum].size = 0;
    }

    static void SetName(ccTscb* t, char* n)
    {
        t->name = n;
    }

    void StartThreads();
}; /* size 0x334 */
#ifndef PC_PORT
typedef char check_size_ccStreamLoadPlay[sizeof(ccStreamLoadPlay) == 0x334 ? 1 : -1];
#endif

void ccRequestLoadStream(int code);
void ccRequestLoadStreamGateHack(int code, int nowArea, int afterArea);
unsigned int ccGetStreamFrame();
signed short ccGetStreamNum();

ccStreamLoadPlay* ccStreamInit(int code);

#endif
