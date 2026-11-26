// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1010 after 24
#pragma name_counter 1105 after 117
#pragma name_counter 1190 after 153
#pragma name_counter 1412 after 358
#pragma name_counter 1880 after 745
#include "source/ccSaveData.h"
#include "source/sndlib.h"

#include "system/cdvd.h"
#include "system/syslayer.h"
#include "system/sysmem.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"

#include "eekernel.h"
#include "eetypes.h"
#include "libcdvd.h"
#include "libdma.h"
#include "libgifpk.h"
#include "libgraph.h"
#include "libipu.h"
#include "libmpeg.h"
#include "libsdr.h"
#include "sifdev.h"
#include "sifrpc.h"
#include "string.h"
#include "eeregs.h"
#ifdef PC_PORT
#include "portability.h"
#endif

#ifdef PC_PORT
extern "C" int PC_MovieStart(const char* name, int with_audio); // port/ps2/movie.cpp
extern "C" int PC_MovieDone(void);
extern "C" int PC_MovieFrames(void);
extern "C" void PC_MovieStop(void);
extern "C" void PC_MovieEnd(void);
#endif

#define DmaAddr(a) ((upointer)(a) & 0x0FFFFFFF)
#ifdef PC_PORT
// No data cache to bypass: the uncached segment is the memory itself.
#define UncAddr(a) ((upointer)(a))
#else
#define UncAddr(a) ((upointer)(a) | 0x20000000)
#endif

#define READ_BUF_SIZE (0x800 * 160)
#define VIBUF_ELM_SIZE 0x800
#define AU_HDR_SIZE (sizeof(SpuStreamHeader) + sizeof(SpuStreamBody))
#define ZERO_BUFF_SIZE 0x800

class ReadBuf {
public:
    /* 0x00000 */ unsigned char data[327680];
    /* 0x50000 */ int put;
    /* 0x50004 */ int count;
    /* 0x50008 */ int size;
}; /* size 0x5000c */
#ifndef PC_PORT
typedef char check_size_ReadBuf[sizeof(ReadBuf) == 0x5000c ? 1 : -1];
#endif

class TimeStamp {
public:
    /* 0x00 */ slong pts;
    /* 0x08 */ slong dts;
    /* 0x10 */ int pos;
    /* 0x14 */ int len;
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_TimeStamp[sizeof(TimeStamp) == 0x18 ? 1 : -1];
#endif

class ViBuf {
public:
    /* 0x00 */ u_long128* data;
    /* 0x04 */ u_long128* tag;
    /* 0x08 */ int n;
    /* 0x0C */ int dmaStart;
    /* 0x10 */ int dmaN;
    /* 0x14 */ int readBytes;
    /* 0x18 */ int buffSize;
    /* 0x1C */ sceIpuDmaEnv env;
    /* 0x40 */ int sema;
    /* 0x44 */ int isActive;
    /* 0x48 */ slong totalBytes;
    /* 0x50 */ TimeStamp* ts;
    /* 0x54 */ int n_ts;
    /* 0x58 */ int count_ts;
    /* 0x5C */ int wt_ts;
}; /* size 0x60 */
#ifndef PC_PORT
typedef char check_size_ViBuf[sizeof(ViBuf) == 0x60 ? 1 : -1];
#endif

class VideoDec {
public:
    /* 0x00 */ sceMpeg mpeg;
    /* 0x48 */ ViBuf vibuf;
    /* 0xA8 */ unsigned int state;
    /* 0xAC */ int sema;
    /* 0xB0 */ int hid_endimage;
    /* 0xB4 */ int hid_vblank;
}; /* size 0xb8 */
#ifndef PC_PORT
typedef char check_size_VideoDec[sizeof(VideoDec) == 0xb8 ? 1 : -1];
#endif

class SpuStreamHeader {
public:
    /* 0x00 */ char id[4];
    /* 0x04 */ int size;
    /* 0x08 */ int type;
    /* 0x0C */ int rate;
    /* 0x10 */ int ch;
    /* 0x14 */ int interSize;
    /* 0x18 */ int loopStart;
    /* 0x1C */ int loopEnd;
}; /* size 0x20 */

class SpuStreamBody {
public:
    /* 0x00 */ char id[4];
    /* 0x04 */ int size;
}; /* size 0x8 */

class AudioDec {
public:
    /* 0x00 */ int state;
    /* 0x04 */ SpuStreamHeader sshd;
    /* 0x24 */ SpuStreamBody ssbd;
    /* 0x2C */ int hdrCount;
    /* 0x30 */ unsigned char* data;
    /* 0x34 */ int put;
    /* 0x38 */ int count;
    /* 0x3C */ int size;
    /* 0x40 */ int totalBytes;
    /* 0x44 */ spointer iopBuff;
    /* 0x48 */ int iopBuffSize;
    /* 0x4C */ int iopLastPos;
    /* 0x50 */ int iopPausePos;
    /* 0x54 */ int totalBytesSent;
    /* 0x58 */ spointer iopZero;
}; /* size 0x5c */
#ifndef PC_PORT
typedef char check_size_AudioDec[sizeof(AudioDec) == 0x5c ? 1 : -1];
#endif

class StrFile {
public:
    /* 0x00 */ int isOnCD;
    /* 0x04 */ int size;
    /* 0x08 */ sceCdlFILE fp;
    /* 0x2C */ unsigned char* iopBuf;
    /* 0x30 */ int fd;
}; /* size 0x34 */
#ifndef PC_PORT
typedef char check_size_StrFile[sizeof(StrFile) == 0x34 ? 1 : -1];
#endif

class VoData {
public:
    /* 0x0 */ unsigned char v[1382400];
}; /* size 0x151800 */

class VoTag {
public:
    /* 0x00 */ int status;
    /* 0x04 */ int dummy[15];
    /* 0x40 */ unsigned int v[2][0x8080];
}; /* size 0x40440 */
#ifndef PC_PORT
typedef char check_size_VoTag[sizeof(VoTag) == 0x40440 ? 1 : -1];
#endif

class VoBuf {
public:
    /* 0x00 */ VoData* data;
    /* 0x04 */ VoTag* tag;
    /* 0x08 */ int write;
    /* 0x0C */ volatile int count; // Shared with interrupt handlers
    /* 0x10 */ int size;
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_VoBuf[sizeof(VoBuf) == 0x14 ? 1 : -1];
#endif

int videoDecCreate(VideoDec* vd, unsigned char* mpegWork, int mpegWorkSize, u_long128* data, u_long128* tag, int tagSize, TimeStamp* pts, int n_pts);
int videoDecSetStream(VideoDec* vd, int strType, int ch, int (*cb)(sceMpeg*, sceMpegCbData*, void*), void* data);
void videoDecBeginPut(VideoDec* vd, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1);
void videoDecEndPut(VideoDec* vd, int size);
void videoDecReset(VideoDec* vd);
int videoDecDelete(VideoDec* vd);
void videoDecAbort(VideoDec* vd);
unsigned int videoDecGetState(VideoDec* vd);
int videoDecPutTs(VideoDec* vd, slong pts_val, slong dts_val, unsigned char* start, int len);
int videoDecFlush(VideoDec* vd);
int videoDecIsFlushed(VideoDec* vd);
void videoDecMain(VideoDec* vd);
int audioDecCreate(AudioDec* ad, unsigned char* buff, int buffSize, int iopBuffSize);
int audioDecDelete(AudioDec* ad);
void audioDecPause(AudioDec* ad);
void audioDecResume(AudioDec* ad);
void audioDecStart(AudioDec* ad);
void audioDecReset(AudioDec* ad);
void audioDecBeginPut(AudioDec* ad, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1);
void audioDecEndPut(AudioDec* ad, int size);
int audioDecIsPreset(AudioDec* ad);
int audioDecSendToIOP(AudioDec* ad);
void readBufCreate(ReadBuf* b);
void readBufDelete(ReadBuf*);
int readBufBeginPut(ReadBuf* b, unsigned char** ptr);
int readBufEndPut(ReadBuf* b, int size);
int readBufBeginGet(ReadBuf* b, unsigned char** ptr);
int readBufEndGet(ReadBuf* b, int size);
int strFileOpen(StrFile* file, char* filename);
int strFileClose(StrFile* file);
int strFileRead(StrFile* file, void* buff, int size);
int viBufReset(ViBuf* f);
void viBufBeginPut(ViBuf* f, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1);
int viBufAddDMA(ViBuf* f);
int viBufDelete(ViBuf* f);
int viBufStopDMA(ViBuf* f);
int viBufRestartDMA(ViBuf* f);
int viBufModifyPts(ViBuf* f, TimeStamp* new_ts);
int viBufGetTs(ViBuf* f, TimeStamp* ts);
void switchThread();
void proceedAudio();
void voBufCreate(VoBuf* f, int size);
void voBufDelete(VoBuf* f);
int voBufIsFull(VoBuf* f);
void setImageTag(unsigned int* tags, void* image, int index, int image_w, int image_h);
int vblankHandler();
int handler_endimage(int);
void startDisplay(int waitEven);
void endDisplay();
int videoCallback(sceMpeg*, sceMpegCbDataStr* str, void* data);
int pcmCallback(sceMpeg*, sceMpegCbDataStr* str, void* data);
static int defMain(void*);
static int readMpeg(VideoDec* vd, ReadBuf* rb, StrFile* file);
static int isAudioOK();
static void WakeThread(ccTscb*);
static void initAll(char* bsfilename);
static void termAll();
#ifdef PC_PORT
// A copy of n bytes, none when n is 0 (memcpy's pointers must be valid even then; the ring's
// unused halves are null).
static inline void pc_copy_some(void* d, const void* s, int n)
{
    if (n) {
        memcpy(d, s, n);
    }
}
#define COPY_SOME(d, s, n) pc_copy_some((d), (s), (n))
#else
#define COPY_SOME(d, s, n) memcpy((d), (s), (n))
#endif

static int copy2area(unsigned char* pd0, int d0, unsigned char* pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1);
int decBs0(VideoDec* vd);
int mpegError(sceMpeg*, sceMpegCbDataError*, void*);
int mpegNodata(sceMpeg*, sceMpegCbData*, void*);
int mpegStopDMA(sceMpeg*, sceMpegCbData*, void*);
int mpegRestartDMA(sceMpeg*, sceMpegCbData*, void*);
int mpegTS(sceMpeg*, sceMpegCbDataTimeStamp*, void*);
static int cpy2area(unsigned char* pd0, int d0, unsigned char* pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1);
static void iopGetArea(int* pd0, int* d0, int* pd1, int* d1, AudioDec* ad, int pos);
static int sendToIOP2area(int pd0, int d0, int pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1);
static int sendToIOP(int dst, unsigned char* src, int size);
static void changeInputVolume(unsigned int val);

extern "C" void* _gp;

ReadBuf* readBuf;
VideoDec* videoDec;
AudioDec* audioDec;
static unsigned char* mpegWork;
static unsigned int mpegWorkSize;
static u_long128* viBufData;
static u_long128* viBufTag;
VoBuf* voBuf;
static TimeStamp* timeStamp;
static unsigned char* audioBuff;
static char* defMainStack;
static char* videoDecStack;
ccTscb* wakeTesb;

StrFile infile;

int isWithAudio = 1;
// Unused; retail's link dropped it
char* DEC_VERSION;
int videoDecTh;
int defMainTh;
static signed char thEndFlag;
static signed char retFlag;

static inline void WaitVblankMode(ccSystem* s)
{
    if (s->changeScreen_hf >= 0) {
        ccBreathThread(1);
    }

    s->vblankMode = 1;
}

#ifdef PC_PORT
extern "C" void PC_InterruptPoll(void); // port/ps2/kernel.cpp: posted interrupts delivered
extern "C" int PC_MpegDecoderAvailable(void);
extern "C" void* PC_Scratchpad(void); // the port's scratchpad
#endif

int ccDecodeMpeg(char* name, unsigned int flag)
{
    unsigned char argp[16];

#ifdef PC_PORT
    // The port's player (port/ps2/movie.cpp: the overlay's replacement or the disc's PSS, decoded
    // and presented on the host): this thread waits for it, and stops it when the player skips,
    // as the reader thread below does for the PS2's player.
    if (PC_MovieStart(name, flag & 1)) {
        retFlag = 0;
        while (!PC_MovieDone()) {
            if (ccSys->pad[0].push && PC_MovieFrames() > 10 && (ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel | 0x800))) {
                PC_MovieStop();
                retFlag = -1;
            }
            ccBreathThread(1);
        }
        PC_MovieEnd();
        return retFlag;
    }
    // Without the port's IPU/MPEG decoder the video buffer never drains: report the movie as played.
    if (!PC_MpegDecoderAvailable()) {
        return 0;
    }
#endif
    ((unsigned char*)argp)[0] = 16;
    sceDevctl("cdrom0:", 0x4382, (void*)argp, 1, 0, 0);



    ccSys->zbuffSw = 0;

    ccSys->SetScreenMode(640, 448, 2);
    WaitVblankMode(ccSys);


    sceGsSyncVCallback((int (*)(int))vblankHandler);


    isWithAudio = flag & 1;


    if (ccSys->spadSw) {
        ccSys->spadAdrs = ccSys->spadWork = (upointer)ccMalloc(0x4000);
        ccSys->spadSw = 0;
    }




    initAll(name);

    retFlag = 0;
    thEndFlag = 0;
    while (!thEndFlag) {
        ccBreathThread(1);
    }




    termAll();




    ccBreathThread(1);
    if (ccSys->spadSw != 1) {
        ccFree((void*)ccSys->spadWork);
#ifdef PC_PORT
        ccSys->spadAdrs = ccSys->spadWork = (upointer)PC_Scratchpad(); // (the scratchpad again: retail's address is the PS2's)
#else
        ccSys->spadAdrs = ccSys->spadWork = 0x70000000;
#endif
        ccSys->spadSw = 1;
    }




    ccSys->zbuffSw = 1;
    ccSys->SetScreenMode(512, 448, 0);
    return retFlag;
}

static int defMain(void*)
{
    readMpeg(videoDec, readBuf, &infile);
    SleepThread();
    return 0;
}

static int readMpeg(VideoDec* vd, ReadBuf* rb, StrFile* file)
{
    unsigned int ctrlmask = 0x6000;
    unsigned char* put_ptr;
    unsigned char* get_ptr;
    int putsize;
    int getsize;
    int readrest = file->size;
    int writerest = file->size;
    int count;
    int proceed;
    int isStarted = 0;
    unsigned int button_old = 0;
    unsigned int pushed = 0;
    int isPaused = 0;








    while (writerest > 4 && videoDecGetState(vd) != 3) {






        if (ccSys->pad[0].push && vd->mpeg.frameCount > 10) {










































            if (ccSys->pad[0].push & (saveData->assignPADok | saveData->assignPADcancel | SCE_PADstart)) {






                videoDecAbort(videoDec);
                retFlag = -1;
            }
        }








        putsize = readBufBeginPut(rb, &put_ptr);



        if (readrest > 0 && putsize >= 0x10000) {


            count = strFileRead(file, put_ptr, 0x10000);


            readBufEndPut(rb, count);


            readrest -= count;
        }


        switchThread();






        getsize = readBufBeginGet(rb, &get_ptr);
        if (getsize > 0) {



            proceed = sceMpegDemuxPssRing(&vd->mpeg, get_ptr, getsize, rb->data, rb->size);



            readBufEndGet(rb, proceed);


            writerest -= proceed;
        }





        proceedAudio();





        if (!isStarted && voBufIsFull(voBuf) && isAudioOK()) {


            startDisplay(1);
            if (isWithAudio) {
                audioDecStart(audioDec);
            }
            isStarted = 1;
        }
    }





    while (!videoDecFlush(vd)) {
        switchThread();
    }





    while (!videoDecIsFlushed(vd) && videoDecGetState(vd) != 3) {


        switchThread();
    }




    endDisplay();
    if (isWithAudio) {
        audioDecReset(audioDec);
    }




    thEndFlag = 1;
    return 1;
}

void switchThread()
{
    RotateThreadReadyQueue(20);
}

static int isAudioOK()
{
    return isWithAudio ? audioDecIsPreset(audioDec) : 1;
}

static void WakeThread(ccTscb*)
{
    for (;;) {
        if (defMainTh) {
            ResumeThread(defMainTh);
        }
        if (videoDecTh) {
            ResumeThread(videoDecTh);
        }
        ccBreathThread(1);
    }
}

static void initAll(char* bsfilename)
{
    struct ThreadParam th_param;

    *D_CTRL = *D_CTRL | 3;
    *D_STAT = 4;







    readBuf = (ReadBuf*)ccMemalign(0x80, sizeof(ReadBuf));
    readBufCreate(readBuf);







    sceMpegInit();





    mpegWorkSize = 0x2FA4D0;
    mpegWork = (unsigned char*)ccMemalign(0x80, mpegWorkSize);
    timeStamp = (TimeStamp*)ccMemalign(0x80, 0x200 * sizeof(TimeStamp));
    viBufData = (u_long128*)ccMemalign(0x80, 0x100 * VIBUF_ELM_SIZE);
    viBufTag = (u_long128*)ccMemalign(0x80, (0x100 + 1) * 16);
    videoDec = (VideoDec*)ccMemalign(0x80, sizeof(VideoDec));
    videoDecCreate(videoDec, mpegWork, mpegWorkSize, viBufData, viBufTag, 0x100, timeStamp, 0x200);











    audioBuff = (unsigned char*)ccMemalign(0x80, 0xC000);
    audioDec = (AudioDec*)ccMemalign(0x80, sizeof(AudioDec));


    audioDecCreate(audioDec, audioBuff, 0xC000, 0x6000);








    videoDecSetStream(videoDec, 0, 0, (int (*)(sceMpeg*, sceMpegCbData*, void*))videoCallback, readBuf);

    if (isWithAudio) {
        videoDecSetStream(videoDec, 2, 0, (int (*)(sceMpeg*, sceMpegCbData*, void*))pcmCallback, readBuf);
    }









    voBuf = (VoBuf*)ccMemalign(0x80, sizeof(VoBuf));
    voBufCreate(voBuf, 2);









    wakeTesb = ccStartThread(WakeThread, 3, 0x800);
    wakeTesb->name = "MPEG WAKE";

    defMainStack = (char*)ccMalloc(0x4000);
#ifdef PC_PORT
    th_param.entry = (void*)defMain; // the SDK's ThreadParam::entry is a void*
#else
    th_param.entry = (void (*)(void*))defMain;
#endif
    th_param.stack = defMainStack;
    th_param.stackSize = 0x4000;
    th_param.initPriority = 20;
    th_param.gpReg = &_gp;
    th_param.option = 0;
    defMainTh = CreateThread(&th_param);










    videoDecStack = (char*)ccMalloc(0x4000);
#ifdef PC_PORT
    th_param.entry = (void*)videoDecMain; // the SDK's ThreadParam::entry is a void*
#else
    th_param.entry = (void (*)(void*))videoDecMain;
#endif
    th_param.stack = videoDecStack;
    th_param.stackSize = 0x4000;
    th_param.initPriority = 20;
    th_param.gpReg = &_gp;
    th_param.option = 0;
    videoDecTh = CreateThread(&th_param);
    while (!strFileOpen(&infile, bsfilename)) {
    }














    videoDec->hid_endimage = AddDmacHandler(2, handler_endimage, 0);
    EnableDmac(2);




    StartThread(defMainTh, 0);
    StartThread(videoDecTh, videoDec);
}

static void termAll()
{
    voBufDelete(voBuf);
    ccFree(voBuf);

    readBufDelete(readBuf);
    ccFree(readBuf);



    TerminateThread(videoDecTh);
    DeleteThread(videoDecTh);
    ccFree(videoDecStack);





    TerminateThread(defMainTh);
    DeleteThread(defMainTh);
    ccFree(defMainStack);

    ccDeleteThread(wakeTesb);





    DisableDmac(2);
    RemoveDmacHandler(2, videoDec->hid_endimage);




    audioDecDelete(audioDec);
    ccFree(audioBuff);

    videoDecDelete(videoDec);
    ccFree(audioDec);
    ccFree(videoDec);
    ccFree(viBufTag);
    ccFree(viBufData);
    ccFree(timeStamp);
    ccFree(mpegWork);

    strFileClose(&infile);
}

void proceedAudio()
{
    audioDecSendToIOP(audioDec);
}

void voBufCreate(VoBuf* f, int size)
{
    int i;
    f->data = (VoData*)UncAddr(DmaAddr(ccMemalign(0x80, size * sizeof(VoData))));
    f->tag = (VoTag*)ccMemalign(0x80, size * sizeof(VoTag));
    f->size = size;
    f->count = 0;
    f->write = 0;
    for (i = 0; i < size; i++) {
        f->tag[i].status = 0;
    }
}

void voBufDelete(VoBuf* f)
{
    ccFree(f->tag);
    ccFree((void*)DmaAddr(f->data));
}

int voBufIsFull(VoBuf* f)
{
    return f->count == f->size;
}

// From SDK sample videoout.c
static inline int voBufIsEmpty(VoBuf* f)
{
    return f->count == 0;
}

static inline VoTag* voBufGetTag(VoBuf* f)
{
    return voBufIsEmpty(f) ? 0 : f->tag + (f->write - f->count + f->size) % f->size;
}

int isCountVblank;
int vblankCount;
int isFrameEnd;
int oddeven;
int handler_error;

void setImageTag(unsigned int* tags, void* image, int index, int image_w, int image_h)
{
    unsigned int dbp;
    unsigned int dbw;
    unsigned int dpsm;
    unsigned int dir;
    unsigned int dsax;
    unsigned int dsay;
    unsigned int rrw;
    unsigned int rrh;
    unsigned int xdir;
    int mbx = image_w >> 4;
    int mby = image_h >> 4;
    int i;
    int j;
    sceGifPacket packet;

    ulong giftag[2] = { 0x1000000000000000, 0xE };
    ulong giftag_eop[2] = { 0x1000000000008000, 0xE };
    ulong* tag;
    int spos[4];
    sceGifPkInit(&packet, (u_long128*)UncAddr(DmaAddr(tags)));
    sceGifPkReset(&packet);

    dbp = ccSys->buffEndAdrs;

    if (index == 0) {
        dbw = 12;
        dpsm = 0;
        dir = 0;
        dsax = 0;
        dsay = 0;
        rrw = 16;
        rrh = 16;
        xdir = 0;






        sceGifPkCnt(&packet, 0, 0, 0);



        sceGifPkOpenGifTag(&packet, *(u_long128*)giftag);
        sceGifPkAddGsAD(&packet, 0x50, (ulong)0 | ((ulong)0 << 16) | ((ulong)0 << 24) | ((ulong)dbp << 32) | ((ulong)dbw << 48) | ((ulong)dpsm << 56));
        sceGifPkAddGsAD(&packet, 0x52, (ulong)rrw | ((ulong)rrh << 32));
        sceGifPkCloseGifTag(&packet);






        for (i = 0; i < mbx; i++) {
            for (j = 0; j < mby; j++) {

                sceGifPkCnt(&packet, 0, 0, 0);



                sceGifPkOpenGifTag(&packet, *(u_long128*)giftag);
                sceGifPkAddGsAD(&packet, 0x51, (ulong)0 | ((ulong)0 << 16) | ((ulong)(16 * i + dsax) << 32) | ((ulong)(16 * j + dsay) << 48) | ((ulong)0 << 59));
                sceGifPkAddGsAD(&packet, 0x53, (ulong)xdir);
                sceGifPkCloseGifTag(&packet);




                tag = (ulong*)sceGifPkReserve(&packet, 4);
                tag[0] = 0x40 | ((ulong)0x8000000 << 32);
                tag[1] = 0;


                sceGifPkRef(&packet, (u_long128*)DmaAddr(image), 0x40, 0, 0, 0);

                image = (char*)image + 0x400;
            }
        }
    }



    rrw = image_w << 4;
    rrh = image_h << 4;


    sceGifPkEnd(&packet, 0, 0, 0);



    ccLayer::active->view->GetScreenClip(spos);

    sceGifPkOpenGifTag(&packet, *(u_long128*)giftag_eop);
    sceGifPkAddGsAD(&packet, 0x3F, 0);
    sceGifPkAddGsAD(&packet, 0x14, 0x60);
    sceGifPkAddGsAD(&packet, 0x06, (ulong)dbp | (((ulong)0xA803 << 16) | ((ulong)0xA << 32)));





    sceGifPkAddGsAD(&packet, 0x47, 0x30000);
    sceGifPkAddGsAD(&packet, 0x4E, (ulong)1 << 32);


    sceGifPkAddGsAD(&packet, 0x01, 0x80808080);
    sceGifPkAddGsAD(&packet, 0x00, 0x116);
    sceGifPkAddGsAD(&packet, 0x03, 0x80008);
    sceGifPkAddGsAD(&packet, 0x05, spos[0] | ((ulong)spos[1] << 16));
    sceGifPkAddGsAD(&packet, 0x03, (slong)(int)(rrw + 8) | ((slong)(int)(rrh + 8) << 16));
    sceGifPkAddGsAD(&packet, 0x05, spos[2] | ((ulong)spos[3] << 16));
    sceGifPkCloseGifTag(&packet);



    sceGifPkTerminate(&packet);
}

int vblankHandler()
{
    sceDmaChan* dmaGif_loadimage;
    VoTag* tag;
    ccSys->frameRateCnt++;

    dmaGif_loadimage = sceDmaGetChan(2);
    oddeven = (int)((*GS_CSR >> 13) & 1);

    if (isCountVblank) {

        vblankCount++;

        handler_error = sceGsSyncPath(1, 0);
        if (!handler_error) {
            tag = voBufGetTag(voBuf);
            if (!tag) {
                ExitHandler();
                return 0;
            }

            if (oddeven == 0 && tag->status == 2) {

                ccSys->SwapDoubleBuffer(0);
                sceGsSyncPath(0, 0);
                sceDmaSend(dmaGif_loadimage, tag->v[0]);
                tag->status = 1;
            }

            else if (oddeven == 1 && tag->status == 1) {

                ccSys->SwapDoubleBuffer(1);
                sceGsSyncPath(0, 0);
                sceDmaSend(dmaGif_loadimage, tag->v[1]);
                tag->status = 0;
                isFrameEnd = 1;
            }
            else {
                goto end;
            }
            if (defMainTh) {
                iSuspendThread(defMainTh);
            }
            if (videoDecTh) {
                iSuspendThread(videoDecTh);
            }
            return 1;
        }
    }
end:
    ExitHandler();
    return 0;
}

int handler_endimage(int)
{
    if (isFrameEnd) {
        if (voBuf->count > 0) {
            voBuf->count--;
        }
        isFrameEnd = 0;
    }
    ExitHandler();
    return 0;
}

void startDisplay(int waitEven)
{
    while (sceGsSyncV(0) == waitEven) {
    }

    isCountVblank = 1;
    vblankCount = 0;
}

void endDisplay()
{
    isCountVblank = 0;
}

#define CB_MIN(a, b) ((a) > (b) ? (b) : (a))
int videoCallback(sceMpeg* mp, sceMpegCbDataStr* str, void* data)
{
    ReadBuf* rb = (ReadBuf*)data;
    unsigned char* ps0 = str->data;
    unsigned char* ps1 = rb->data;
    int s0 = CB_MIN(rb->data + rb->size - str->data, str->len);
    int s1 = str->len - s0;
    unsigned char* pd0;
    unsigned char* pd1;
    unsigned char* pd0Unc;
    unsigned char* pd1Unc;

    int d0, d1;
    int len;
    videoDecBeginPut(videoDec, &pd0, &d0, &pd1, &d1);
    pd0Unc = (unsigned char*)UncAddr(DmaAddr(pd0));
    pd1Unc = (unsigned char*)UncAddr(DmaAddr(pd1));

    len = copy2area(pd0Unc, d0, pd1Unc, d1, ps0, s0, ps1, s1);


    if (len > 0) {
        if (!videoDecPutTs(videoDec, str->pts, str->dts, pd0, len)) {
        }
    }


    videoDecEndPut(videoDec, len);





    return (len > 0) ? 1 : 0;
}

int pcmCallback(sceMpeg* mp, sceMpegCbDataStr* str, void* data)
{
    ReadBuf* rb = (ReadBuf*)data;
    unsigned char* ps0 = str->data;
    unsigned char* ps1 = rb->data;
    int s0;
    int s1;
    unsigned char* pd0;
    unsigned char* pd1;

    int d0, d1;
    int len;
    int ret;


    ps0 = str->data + 4;
    if (ps0 >= rb->data + rb->size) {
        ps0 -= rb->size;
    }
    len = str->len - 4;
    ps1 = rb->data;

    s0 = CB_MIN(rb->data + rb->size - ps0, len);
    s1 = len - s0;

    audioDecBeginPut(audioDec, &pd0, &d0, &pd1, &d1);
    ret = copy2area(pd0, d0, pd1, d1, ps0, s0, ps1, s1);

    audioDecEndPut(audioDec, ret);





    return (ret > 0) ? 1 : 0;
}

static int copy2area(unsigned char* pd0, int d0, unsigned char* pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1)
{
    if (d0 + d1 < s0 + s1) {
        return 0;
    }

    if (s0 >= d0) {
        COPY_SOME(pd0, ps0, d0);
        COPY_SOME(pd1, ps0 + d0, s0 - d0);
        COPY_SOME(pd1 + s0 - d0, ps1, s1);
    }
    else if (s1 >= d0 - s0) {
        COPY_SOME(pd0, ps0, s0);
        COPY_SOME(pd0 + s0, ps1, d0 - s0);
        COPY_SOME(pd1, ps1 + d0 - s0, s1 - (d0 - s0));
    }
    else {
        COPY_SOME(pd0, ps0, s0);
        COPY_SOME(pd0 + s0, ps1, s1);
    }

    return s0 + s1;
}

void readBufCreate(ReadBuf* b)
{
    b->put = b->count = 0;
    b->size = READ_BUF_SIZE;
}

void readBufDelete(ReadBuf*)
{
}

int readBufBeginPut(ReadBuf* b, unsigned char** ptr)
{
    int size;

    size = b->size - b->count;
    if (size) {
        *ptr = b->data + b->put;
    }
    return size;
}

int readBufEndPut(ReadBuf* b, int size)
{
    int size_ok = (size < b->size - b->count) ? size : b->size - b->count;

    b->put = (b->put + size_ok) % b->size;
    b->count += size_ok;

    return size_ok;
}

int readBufBeginGet(ReadBuf* b, unsigned char** ptr)
{
    if (b->count) {
        *ptr = b->data + (b->put - b->count + b->size) % b->size;
    }
    return b->count;
}

int readBufEndGet(ReadBuf* b, int size)
{
    int size_ok = (size < b->count) ? size : b->count;

    b->count -= size_ok;

    return size_ok;
}

int isStrFileInit;

int strFileOpen(StrFile* file, char* filename)
{
    int ret;
    char fn[256];
    char fn2[128];
    sceCdRMode mode;



    file->isOnCD = 1;
    strcpy(fn2, filename);
    strupr(fn2);
    strcpy(fn, "\\PSS\\");
    strcat(fn, fn2);
    strcat(fn, ";1");








    if (file->isOnCD) {
        if (!isStrFileInit) {
            while (sceCdDiskReady(0) != 2) {
            }
            isStrFileInit = 1;
        }

        file->iopBuf = (unsigned char*)sceSifAllocIopHeap(0x800 * 80 + 16);
        sceCdStInit(80, 5, ((upointer)file->iopBuf + 15) & ~15);
        while (!(ret = sceCdSearchFile(&file->fp, fn))) {
        }

        file->size = file->fp.size;

        mode.trycount = 0;
        mode.spindlctrl = 0;
        mode.datapattern = 0;
        while (!(ret = sceCdStStart(file->fp.lsn, &mode))) {
        }
    }
    else {
        file->fd = sceOpen(fn, SCE_RDONLY);
        if (file->fd < 0) {

            return 0;
        }
        file->size = sceLseek(file->fd, 0, SCE_SEEK_END);
        if (file->size < 0) {

            sceClose(file->fd);
            return 0;
        }

        ret = sceLseek(file->fd, 0, SCE_SEEK_SET);
        if (ret < 0) {

            sceClose(file->fd);
            return 0;
        }
    }

    return 1;
}

int strFileClose(StrFile* file)
{
    if (file->isOnCD) {
        sceCdStStop();
        sceSifFreeIopHeap(file->iopBuf);
    }
    else {
        sceClose(file->fd);
    }

    return 1;
}

int strFileRead(StrFile* file, void* buff, int size)
{
    int count;
    sceCdRMode mode;
    if (file->isOnCD) {


        mode.trycount = 0;
        mode.spindlctrl = 0;
        mode.datapattern = 0;

        ccCdStRead(size >> 11, buff, 0, file->fp.lsn, mode);
        count = size & ~0x7FF;
    }
    else {


        count = sceRead(file->fd, buff, size);
    }

    return count;
}

// Writes with all DMA channels paused
static inline void setD3_CHCR(unsigned int val)
{
    DIntr();
    *D_ENABLEW = *D_ENABLER | 0x10000;
    *D3_CHCR = val;
    *D_ENABLEW = *D_ENABLER & ~0x10000;
    EIntr();
}

static inline void setD4_CHCR(unsigned int val)
{
    DIntr();
    *D_ENABLEW = *D_ENABLER | 0x10000;
    *D4_CHCR = val;
    *D_ENABLEW = *D_ENABLER & ~0x10000;
    EIntr();
}

#define VB_IsInRegion(i, start, len, n) ((0 <= (((i) + (n) - (start)) % (n))) && ((((i) + (n) - (start)) % (n)) < (len)))
#define VB_MIN(a, b) ((a) > (b) ? (b) : (a))
#define VB_MAX(a, b) ((a) < (b) ? (b) : (a))
// From SDK 2.4.2 sample mpgst_cd/vibuf.c
#define VB_TAG_ADDR(i) ((upointer)DmaAddr(f->tag + i))
#define VB_DATA_ADDR(i) ((upointer)f->data + VIBUF_ELM_SIZE * (i))
#define VB_WRAP_ADDR(addr) ((upointer)(f->data) + (((upointer)(addr) - (upointer)(f->data)) % (VIBUF_ELM_SIZE * f->n)))
#define VB_FS(f) ((f->dmaStart + f->dmaN) * VIBUF_ELM_SIZE)
#define VB_FN(f) ((f->n - 2 - f->dmaN) * VIBUF_ELM_SIZE)

union VbQword {
    u_long128 q;
    ulong l[2];
    unsigned int i[4];
};

inline int IsPtsInRegion(int tgt, int pos, int len, int size)
{
    int tgt1 = (tgt + size - pos) % size;

    return tgt1 < len;
}

inline int getFIFOindex(ViBuf* f, void* addr)
{
    if (addr == (void*)DmaAddr(f->tag + (f->n + 1))) {
        return 0;
    }
    else {
        return ((upointer)addr - (upointer)f->data) / VIBUF_ELM_SIZE;
    }
}

inline void scTag2(VbQword* q, void* addr, unsigned int id, unsigned int qwc)
{
    q->l[0] = (ulong)(upointer)addr << 32 | (ulong)id << 28 | (ulong)qwc << 0;
}

int viBufReset(ViBuf* f)
{
    int i;

    f->dmaStart = 0;
    f->dmaN = 0;
    f->readBytes = 0;
    f->isActive = 1;

    f->count_ts = 0;
    f->wt_ts = 0;
    for (i = 0; i < f->n_ts; i++) {
        f->ts[i].pts = -1;
        f->ts[i].dts = -1;
        f->ts[i].pos = 0;
        f->ts[i].len = 0;
    }





    for (i = 0; i < f->n; i++) {
        scTag2((VbQword*)(f->tag + i), (void*)DmaAddr((char*)f->data + VIBUF_ELM_SIZE * i), 3, VIBUF_ELM_SIZE / 16);
    }
    scTag2((VbQword*)(f->tag + i), (void*)DmaAddr(f->tag), 2, 0);






    *D4_QWC = 0;
    *D4_MADR = (unsigned int)DmaAddr(f->data);
    *D4_TADR = (unsigned int)DmaAddr(f->tag);
    setD4_CHCR((0 << 8) | (1 << 2) | 1);

    return 1;
}

void viBufBeginPut(ViBuf* f, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1)
{
    int es;
    int en;
    int fs;
    int fn;

    WaitSema(f->sema);

    fs = VB_FS(f);
    fn = VB_FN(f);

    es = (fs + f->readBytes) % f->buffSize;
    en = fn - f->readBytes;

    if (f->buffSize - es >= en) {
        *ptr0 = (unsigned char*)f->data + es;
        *len0 = en;
        *ptr1 = 0;
        *len1 = 0;
    }
    else {
        *ptr0 = (unsigned char*)f->data + es;
        *len0 = f->buffSize - es;
        *ptr1 = (unsigned char*)f->data;
        *len1 = en - (f->buffSize - es);
    }

    SignalSema(f->sema);
}

int viBufAddDMA(ViBuf* f)
{
    int i;
    int index;
    int id;
    int last;
    unsigned int d4chcr;
    int isNewData = 0;
    int consume;

    int read_start, read_n;
    WaitSema(f->sema);

    if (!f->isActive) {

        return 0;
    }










    setD4_CHCR((0 << 28) | (0 << 8) | (1 << 2) | 1);
    d4chcr = *D4_CHCR;
#ifdef PC_PORT
    index = getFIFOindex(f, (void*)(upointer)(unsigned int)*D4_MADR);
#else
    index = getFIFOindex(f, (void*)*D4_MADR);
#endif
    consume = (index + f->n - f->dmaStart) % f->n;
    f->dmaStart = (f->dmaStart + consume) % f->n;
    f->dmaN -= consume;





    read_start = (f->dmaStart + f->dmaN) % f->n;
    read_n = f->readBytes / VIBUF_ELM_SIZE;
    f->readBytes %= VIBUF_ELM_SIZE;





    if (read_n > 0) {
        last = (f->dmaStart + f->dmaN - 1 + f->n) % f->n;
        scTag2((VbQword*)(f->tag + last), (char*)f->data + VIBUF_ELM_SIZE * last, 3, VIBUF_ELM_SIZE / 16);





        isNewData = 1;
    }

    index = read_start;
    for (i = 0; i < read_n; i++) {
        id = (i == read_n - 1) ? 0 : 3;
        scTag2((VbQword*)(f->tag + index), (char*)f->data + VIBUF_ELM_SIZE * index, id, VIBUF_ELM_SIZE / 16);





        index = (index + 1) % f->n;
    }

    f->dmaN += read_n;





    if (f->dmaN) {
        if (isNewData) {

            d4chcr = (d4chcr & 0x0fffffff) | (3 << 28);
        }
        setD4_CHCR(d4chcr | 0x100);
    }

    SignalSema(f->sema);

    return 1;
}

int viBufStopDMA(ViBuf* f)
{
    WaitSema(f->sema);

    f->isActive = 0;

    setD4_CHCR(5);

    f->env.d4madr = *D4_MADR;
    f->env.d4tadr = *D4_TADR;
    f->env.d4qwc = *D4_QWC;
    f->env.d4chcr = *D4_CHCR;
    while (*IPU_CTRL & 0xF0) {
    }


    setD3_CHCR(0);
    f->env.d3madr = *D3_MADR;
    f->env.d3qwc = *D3_QWC;
    f->env.d3chcr = *D3_CHCR;

    f->env.ipubp = *IPU_BP;
    f->env.ipuctrl = *IPU_CTRL;

    SignalSema(f->sema);

    return 1;
}

int viBufRestartDMA(ViBuf* f)
{
    int bp = f->env.ipubp & 0x7f;
    int fp = (f->env.ipubp >> 16) & 0x3;
    int ifc = (f->env.ipubp >> 8) & 0xf;
    upointer d4madr_next = f->env.d4madr - ((fp + ifc) << 4);
    unsigned int d4qwc_next = f->env.d4qwc + (fp + ifc);
    unsigned int d4tadr_next = f->env.d4tadr;
    d4tadr_next = f->env.d4tadr;
    unsigned int d4chcr_next = f->env.d4chcr | 0x100;
    int index;
    int index_next;
    int id;

    WaitSema(f->sema);




    if (d4madr_next < (upointer)f->data) {
        d4qwc_next = (VB_DATA_ADDR(0) - d4madr_next) >> 4;
        d4madr_next += (unsigned int)(f->n * VIBUF_ELM_SIZE);
        d4tadr_next = VB_TAG_ADDR(0);
        id = (f->env.d4madr == VB_DATA_ADDR(0) || f->env.d4madr == VB_DATA_ADDR(f->n)) ? 0 : 3;



        d4chcr_next = (f->env.d4chcr & 0x0fffffff) | (id << 28) | 0x100;


        if (!VB_IsInRegion(0, f->dmaStart, f->dmaN, f->n)) {
            f->dmaStart = f->n - 1;
            f->dmaN++;
        }
    }
    else if ((index = getFIFOindex(f, (void*)f->env.d4madr)) != (index_next = getFIFOindex(f, (void*)d4madr_next))) {

        d4tadr_next = VB_TAG_ADDR(index);
        d4qwc_next = (VB_DATA_ADDR(index) - d4madr_next) >> 4;
        id = (VB_WRAP_ADDR(f->env.d4madr) == VB_DATA_ADDR((f->dmaStart + f->dmaN) % f->n)) ? 0 : 3;



        d4chcr_next = (f->env.d4chcr & 0x0fffffff) | (id << 28) | 0x100;


        if (!VB_IsInRegion(index_next, f->dmaStart, f->dmaN, f->n)) {
            f->dmaStart = index_next;
            f->dmaN++;
        }
    }


    if (f->env.d3madr && f->env.d3qwc) {
        *D3_MADR = f->env.d3madr;
        *D3_QWC = f->env.d3qwc;
        setD3_CHCR(f->env.d3chcr | 0x100);
    }

    if (f->dmaN) {
        while ((int)*IPU_CTRL < 0) {
        }

        *IPU_CMD = bp;
        while ((int)*IPU_CTRL < 0) {
        }
    }


    *D4_MADR = d4madr_next;
    *D4_TADR = d4tadr_next;
    *D4_QWC = d4qwc_next;
    if (f->dmaN) {
        setD4_CHCR(d4chcr_next);
    }

    *IPU_CTRL = f->env.ipuctrl;

    f->isActive = 1;

    SignalSema(f->sema);

    return 1;
}

int viBufDelete(ViBuf* f)
{
    setD4_CHCR(5);
    *D4_QWC = 0;
    *D4_MADR = 0;
    *D4_TADR = 0;
    DeleteSema(f->sema);
    return 1;
}

int viBufModifyPts(ViBuf* f, TimeStamp* new_ts)
{
    TimeStamp* ts;
    int rd = (f->wt_ts - f->count_ts + f->n_ts) % f->n_ts;
    int datasize = VIBUF_ELM_SIZE * f->n;
    int loop = 1;

    if (f->count_ts > 0) {
        while (loop) {
            ts = f->ts + rd;

            if (ts->len == 0 || new_ts->len == 0) {
                break;
            }

            if (IsPtsInRegion(ts->pos, new_ts->pos, new_ts->len, datasize)) {
                int len = VB_MIN(new_ts->pos + new_ts->len - ts->pos, ts->len);

                ts->pos = (ts->pos + len) % datasize;
                ts->len -= len;

                if (ts->len == 0) {
                    if (ts->pts >= 0) {

                        ts->pts = -1;
                        ts->dts = -1;
                        ts->pos = 0;
                        ts->len = 0;
                    }
                    f->count_ts = VB_MAX(f->count_ts - 1, 0);
                }
            }
            else {
                loop = 0;
            }

            rd = (rd + 1) % f->n_ts;
        }
    }

    return 0;
}

int viBufGetTs(ViBuf* f, TimeStamp* ts)
{
    unsigned int d4madr = *D4_MADR;
    unsigned int ipubp = *IPU_BP;
    int bp = f->env.ipubp & 0x7f;
    int fp = (ipubp >> 16) & 0x3;
    int ifc = (ipubp >> 8) & 0xf;
    unsigned int d4madr_next = d4madr - ((fp + ifc) << 4);
    unsigned int stop;
    int datasize = VIBUF_ELM_SIZE * f->n;
    int isEnd = 0;
    int tscount;
    int wt;
    int i;

    WaitSema(f->sema);

    ts->pts = -1;
    ts->dts = -1;

    stop = (d4madr_next + (bp >> 3) + datasize - (upointer)f->data) % datasize;

    tscount = f->count_ts;
    wt = f->wt_ts;

    for (i = 0; i < tscount && !isEnd; i++) {

        int rd = (wt - tscount + f->n_ts + i) % f->n_ts;

        if (IsPtsInRegion(stop, f->ts[rd].pos, f->ts[rd].len, datasize)) {


            ts->pts = f->ts[rd].pts;
            ts->dts = f->ts[rd].dts;
            f->ts[rd].pts = -1;
            f->ts[rd].dts = -1;

            isEnd = 1;
            f->count_ts -= VB_MIN(1, f->count_ts);
        }
    }

    SignalSema(f->sema);

    return 1;
}

int viBufCreate(ViBuf* f, u_long128* data, u_long128* tag, int size, TimeStamp* ts, int n_ts)
{
    struct SemaParam param;

    f->data = data;
    f->tag = (u_long128*)UncAddr(DmaAddr(tag));
    f->n = size;
    f->buffSize = size * VIBUF_ELM_SIZE;
    f->ts = ts;
    f->n_ts = n_ts;
    param.initCount = 1;
    param.maxCount = 1;
    f->sema = CreateSema(&param);
    viBufReset(f);
    f->totalBytes = 0;
    return 1;
}

void viBufEndPut(ViBuf* f, int size)
{
    WaitSema(f->sema);
    f->readBytes += size;
    f->totalBytes += size;
    SignalSema(f->sema);
}

int viBufPutTs(ViBuf* f, TimeStamp* ts)
{
    int ret;

    ret = 0;
    WaitSema(f->sema);
    if (f->count_ts < f->n_ts) {
        viBufModifyPts(f, ts);
        if (ts->pts >= 0 || ts->dts >= 0) {
            f->ts[f->wt_ts].pts = ts->pts;
            f->ts[f->wt_ts].dts = ts->dts;
            f->ts[f->wt_ts].pos = ts->pos;
            f->ts[f->wt_ts].len = ts->len;
            f->count_ts++;
            f->wt_ts = (f->wt_ts + 1) % f->n_ts;
        }

        ret = 1;
    }

    SignalSema(f->sema);
    return ret;
}

void viBufFlush(ViBuf* f)
{
    WaitSema(f->sema);
    f->readBytes = (f->readBytes + VIBUF_ELM_SIZE - 1) / VIBUF_ELM_SIZE * VIBUF_ELM_SIZE;
    SignalSema(f->sema);
}

int viBufCount(ViBuf* f)
{
    int ret;

    WaitSema(f->sema);
    ret = f->dmaN * VIBUF_ELM_SIZE + f->readBytes;
    SignalSema(f->sema);
    return ret;
}

int videoDecCreate(VideoDec* vd, unsigned char* mpegWork, int mpegWorkSize, u_long128* data, u_long128* tag, int tagSize, TimeStamp* pts, int n_pts)
{

    sceMpegCreate(&vd->mpeg, mpegWork, mpegWorkSize);


    sceMpegAddCallback(&vd->mpeg, sceMpegCbError, (sceMpegCallback)mpegError, 0);
    sceMpegAddCallback(&vd->mpeg, sceMpegCbNodata, mpegNodata, 0);
    sceMpegAddCallback(&vd->mpeg, sceMpegCbStopDMA, mpegStopDMA, 0);
    sceMpegAddCallback(&vd->mpeg, sceMpegCbRestartDMA, mpegRestartDMA, 0);
    sceMpegAddCallback(&vd->mpeg, sceMpegCbTimeStamp, (sceMpegCallback)mpegTS, 0);


    videoDecReset(vd);


    viBufCreate(&vd->vibuf, data, tag, tagSize, pts, n_pts);

    return 1;
}

int videoDecSetStream(VideoDec* vd, int strType, int ch, int (*cb)(sceMpeg*, sceMpegCbData*, void*), void* data)
{
    sceMpegAddStrCallback(&vd->mpeg, (sceMpegStrType)strType, ch, cb, data);
    return 1;
}

void videoDecBeginPut(VideoDec* vd, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1)
{
    viBufBeginPut(&vd->vibuf, ptr0, len0, ptr1, len1);
}

void videoDecEndPut(VideoDec* vd, int size)
{
    viBufEndPut(&vd->vibuf, size);
}

void videoDecReset(VideoDec* vd)
{
    vd->state = 0;
}

int videoDecDelete(VideoDec* vd)
{
    viBufDelete(&vd->vibuf);
    sceMpegDelete(&vd->mpeg);

    return 1;
}

void videoDecAbort(VideoDec* vd)
{
    vd->state = 1;
}

unsigned int videoDecGetState(VideoDec* vd)
{
    return vd->state;
}

int videoDecPutTs(VideoDec* vd, slong pts_val, slong dts_val, unsigned char* start, int len)
{

    TimeStamp ts;

    ts.pts = pts_val;
    ts.dts = dts_val;
    ts.pos = start - (unsigned char*)vd->vibuf.data;
    ts.len = len;
    return viBufPutTs(&videoDec->vibuf, &ts);
}

int videoDecFlush(VideoDec* vd)
{
    unsigned char* pd0;
    unsigned char* pd1;
    unsigned char* pd0Unc;
    unsigned char* pd1Unc;
    unsigned char seq_end_code[4] = { 0x00, 0x00, 0x01, 0xB7 };
    int d0;
    int d1;
    int len;
    viBufBeginPut(&vd->vibuf, &pd0, &d0, &pd1, &d1);

    if (d0 + d1 < 4) {
        return 0;
    }

    pd0Unc = (unsigned char*)UncAddr(DmaAddr(pd0));
    pd1Unc = (unsigned char*)UncAddr(DmaAddr(pd1));

    len = cpy2area(pd0Unc, d0, pd1Unc, d1, seq_end_code, 4, 0, 0);

    videoDecEndPut(videoDec, len);

    viBufFlush(&vd->vibuf);

    if (vd->state == 0) {
        vd->state = 2;
    }

    return 1;
}

int videoDecIsFlushed(VideoDec* vd)
{
    return (unsigned char)(viBufCount(&vd->vibuf) == 0 && sceMpegIsRefBuffEmpty(&vd->mpeg));
}

inline void voBufReset(VoBuf* f)
{
    f->count = 0;
    f->write = 0;
}

void videoDecMain(VideoDec* vd)
{
    viBufReset(&vd->vibuf);

    voBufReset(voBuf);

    decBs0(vd);
    while (voBuf->count) {
#ifdef PC_PORT
        // Waits for the image DMA's interrupt to count the last pictures down: on PC, handlers run
        // on the game's thread at delivery points, so the wait is one.
        PC_InterruptPoll();
#endif
    }

    vd->state = 3;
}

static inline VoData* voBufGetData(VoBuf* f)
{
    return voBufIsFull(f) ? 0 : f->data + f->write;
}

static inline void voBufIncCount(VoBuf* f)
{
    DIntr();
    f->tag[f->write].status = 2;
    f->count++;
    f->write = (f->write + 1) % f->size;
    EIntr();
}

int decBs0(VideoDec* vd)
{
    VoData* voData;
    sceIpuRGB32* rgb32;
    int ret;
    int status;
    sceMpeg* mp;
    int i;
    int image_w;
    int image_h;
    status = 1;






    while (!sceMpegIsEnd(&vd->mpeg)) {

        if (vd->state == 1) {
            status = -1;

            break;
        }

        while (!(voData = voBufGetData(voBuf))) {





            switchThread();
        }

        rgb32 = (sceIpuRGB32*)voData;




        ret = sceMpegGetPicture(&vd->mpeg, rgb32, 0x546);
        mp = &vd->mpeg;




        if (mp->frameCount == 0) {



            image_w = mp->width;
            image_h = mp->height;

            for (i = 0; i < voBuf->size; i++) {


                setImageTag(voBuf->tag[i].v[0], voBuf->data + i, 0, image_w, image_h);


                setImageTag(voBuf->tag[i].v[1], voBuf->data + i, 1, image_w, image_h);
            }
        }





        voBufIncCount(voBuf);

        switchThread();
    }

    sceMpegReset(&vd->mpeg);

    return status;
}

int mpegError(sceMpeg*, sceMpegCbDataError*, void*)
{
    return 1;
}

int mpegNodata(sceMpeg*, sceMpegCbData*, void*)
{
    switchThread();
    viBufAddDMA(&videoDec->vibuf);
    return 1;
}

int mpegStopDMA(sceMpeg*, sceMpegCbData*, void*)
{

    viBufStopDMA(&videoDec->vibuf);
    return 1;
}

int mpegRestartDMA(sceMpeg*, sceMpegCbData*, void*)
{

    viBufRestartDMA(&videoDec->vibuf);
    return 1;
}

int mpegTS(sceMpeg*, sceMpegCbDataTimeStamp* cbts, void*)
{
    TimeStamp ts;

    viBufGetTs(&videoDec->vibuf, &ts);
    cbts->pts = ts.pts;
    cbts->dts = ts.dts;
    return 1;
}

static int cpy2area(unsigned char* pd0, int d0, unsigned char* pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1)
{
    if (d0 + d1 < s0 + s1) {
        return 0;
    }

    if (s0 >= d0) {
        COPY_SOME(pd0, ps0, d0);
        COPY_SOME(pd1, ps0 + d0, s0 - d0);
        COPY_SOME(pd1 + s0 - d0, ps1, s1);
    }
    else if (s1 >= d0 - s0) {
        COPY_SOME(pd0, ps0, s0);
        COPY_SOME(pd0 + s0, ps1, d0 - s0);
        COPY_SOME(pd1, ps1 + d0 - s0, s1 - (d0 - s0));
    }
    else {
        COPY_SOME(pd0, ps0, s0);
        COPY_SOME(pd0 + s0, ps1, s1);
    }

    return s0 + s1;
}

static char _0_buf[ZERO_BUFF_SIZE] __attribute__((aligned(64)));

int audioDecCreate(AudioDec* ad, unsigned char* buff, int buffSize, int iopBuffSize)
{
    ad->state = 0;
    ad->hdrCount = 0;
    ad->data = buff;
    ad->put = 0;
    ad->count = 0;
    ad->size = buffSize;
    ad->totalBytes = 0;
    ad->totalBytesSent = 0;

    ad->iopBuffSize = iopBuffSize;
    ad->iopLastPos = 0;
    ad->iopPausePos = 0;





    ad->iopBuff = (spointer)sceSifAllocIopHeap(iopBuffSize);
    if (ad->iopBuff < 0) {

        return 0;
    }







    ad->iopZero = (spointer)sceSifAllocIopHeap(ZERO_BUFF_SIZE);
    if (ad->iopZero < 0) {

        return 0;
    }




    memset(_0_buf, 0, ZERO_BUFF_SIZE);
    sendToIOP(ad->iopZero, (unsigned char*)_0_buf, ZERO_BUFF_SIZE);









    return 1;
}

int audioDecDelete(AudioDec* ad)
{
    sceSifFreeIopHeap((void*)ad->iopBuff);
    sceSifFreeIopHeap((void*)ad->iopZero);









    return 1;
}

void audioDecPause(AudioDec* ad)
{
    ad->state = 3;
    changeInputVolume(0);
    ad->iopPausePos = (sceSdRemote(1, 0x80E0, 0, 2, 0, 0) & 0x00FFFFFF) - ad->iopBuff;
    sceSdRemote(1, 0x80D0, 0, 0, ad->iopZero, 0x4000, ZERO_BUFF_SIZE);
}

void audioDecResume(AudioDec* ad)
{
    changeInputVolume(0x7FFF);
    sceSdRemote(1, 0x80E0, 0, 0x13, ad->iopBuff, (ad->iopBuffSize / 1024) * 1024, ad->iopBuff + ad->iopPausePos);
    ad->state = 2;
}

void audioDecStart(AudioDec* ad)
{

    audioDecResume(ad);
}

void audioDecReset(AudioDec* ad)
{




    audioDecPause(ad);

    ad->state = 0;
    ad->hdrCount = 0;
    ad->put = 0;
    ad->count = 0;
    ad->totalBytes = 0;
    ad->totalBytesSent = 0;
    ad->iopLastPos = 0;
    ad->iopPausePos = 0;
}

void audioDecBeginPut(AudioDec* ad, unsigned char** ptr0, int* len0, unsigned char** ptr1, int* len1)
{
    int len;

    if (ad->state == 0) {
        *ptr0 = (unsigned char*)&ad->sshd + ad->hdrCount;
        *len0 = AU_HDR_SIZE - ad->hdrCount;
        *ptr1 = ad->data;
        *len1 = ad->size;

        return;
    }





    len = ad->size - ad->count;

    if (ad->size - ad->put >= len) {
        *ptr0 = ad->data + ad->put;
        *len0 = len;
        *ptr1 = 0;
        *len1 = 0;
    }
    else {
        *ptr0 = ad->data + ad->put;
        *len0 = ad->size - ad->put;
        *ptr1 = ad->data;
        *len1 = len - (ad->size - ad->put);
    }
}

void audioDecEndPut(AudioDec* ad, int size)
{
    if (ad->state == 0) {
        int hdr_add = ((unsigned int)(AU_HDR_SIZE - ad->hdrCount) < (unsigned int)size) ? AU_HDR_SIZE - ad->hdrCount : size;
        ad->hdrCount += hdr_add;

        if ((unsigned int)ad->hdrCount >= AU_HDR_SIZE) {
            ad->state = 1;
        }
































        size -= hdr_add;
    }
    ad->put = (ad->put + size) % ad->size;
    ad->count += size;
    ad->totalBytes += size;
}

int audioDecIsPreset(AudioDec* ad)
{
    return ad->totalBytesSent >= ad->iopBuffSize;
}

int audioDecSendToIOP(AudioDec* ad)
{
    int pd0;
    int pd1;
    int d0;
    int d1;
    unsigned char* ps0;
    unsigned char* ps1;
    int s0;
    int s1;
    int count_sent;
    int countAdj;
    int pos;
    count_sent = 0;



    switch (ad->state) {
    case 0:
        return 0;
    case 1:


        pd0 = ad->iopBuff + ad->totalBytesSent % ad->iopBuffSize;
        d0 = ad->iopBuffSize - ad->totalBytesSent;
        pd1 = 0;
        d1 = 0;
        break;
    case 2:

        pos = (sceSdRemote(1, 0x8100, 0) & 0x00FFFFFF) - ad->iopBuff;

        iopGetArea(&pd0, &d0, &pd1, &d1, ad, pos);
        break;
    case 3:

        return 0;
    }


    ps0 = ad->data + (ad->size + (ad->put - ad->count)) % ad->size;
    ps1 = ad->data;


    countAdj = (ad->count / 1024) * 1024;

    s0 = (countAdj < ad->data + ad->size - ps0) ? countAdj : ad->data + ad->size - ps0;
    s1 = countAdj - s0;

    if (d0 + d1 >= 1024 && s0 + s1 >= 1024) {
        count_sent = sendToIOP2area(pd0, d0, pd1, d1, ps0, s0, ps1, s1);
    }

    ad->count -= count_sent;

    ad->totalBytesSent += count_sent;
    ad->iopLastPos = (ad->iopLastPos + count_sent) % ad->iopBuffSize;

    return count_sent;
}

static void iopGetArea(int* pd0, int* d0, int* pd1, int* d1, AudioDec* ad, int pos)
{
    int len;

    len = (pos + ad->iopBuffSize - ad->iopLastPos - 1024) % ad->iopBuffSize;



    len = (len / 1024) * 1024;

    if (ad->iopBuffSize - ad->iopLastPos >= len) {
        *pd0 = ad->iopBuff + ad->iopLastPos;
        *d0 = len;
        *pd1 = 0;
        *d1 = 0;
    }
    else {
        *pd0 = ad->iopBuff + ad->iopLastPos;
        *d0 = ad->iopBuffSize - ad->iopLastPos;
        *pd1 = ad->iopBuff;
        *d1 = len - (ad->iopBuffSize - ad->iopLastPos);
    }
}

static int sendToIOP2area(int pd0, int d0, int pd1, int d1, unsigned char* ps0, int s0, unsigned char* ps1, int s1)
{
    int diff;
    if (d0 + d1 < s0 + s1) {
        diff = (s0 + s1) - (d0 + d1);
        if (diff >= s1) {
            s0 -= diff - s1;
            s1 = 0;
        }
        else {
            s1 -= diff;
        }
    }




    if (s0 >= d0) {
        sendToIOP(pd0, ps0, d0);
        sendToIOP(pd1, ps0 + d0, s0 - d0);
        sendToIOP(pd1 + s0 - d0, ps1, s1);
    }
    else if (s1 >= d0 - s0) {
        sendToIOP(pd0, ps0, s0);
        sendToIOP(pd0 + s0, ps1, d0 - s0);
        sendToIOP(pd1, ps1 + d0 - s0, s1 - (d0 - s0));
    }
    else {
        sendToIOP(pd0, ps0, s0);
        sendToIOP(pd0 + s0, ps1, s1);
    }

    return s0 + s1;
}

static int sendToIOP(int dst, unsigned char* src, int size)
{
    sceSifDmaData transData;
    int did;

    if (size <= 0) {
        return 0;
    }

    transData.data = (upointer)src;
    transData.addr = (unsigned int)dst;
    transData.size = size;
    transData.mode = 0;
    FlushCache(0);

    did = sceSifSetDma(&transData, 1);
    while (sceSifDmaStat(did) >= 0) {
    }

    return size;
}

static void changeInputVolume(unsigned int val)
{




    ccSetInputVol(val);
}

typedef union {
    u_long128 q;
    ulong l[2];
    unsigned int i[4];
    unsigned short s[8];
    unsigned char c[16];
} QWORD;

// FAKEMATCH
static void DroppedQword(QWORD* w)
{
    w->i[0] = 0;
}
