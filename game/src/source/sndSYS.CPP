// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 996 after 22
#pragma name_counter 1398 after 150
#pragma name_counter 1449 after 199
#pragma name_counter 1778 after 480
#pragma name_counter 1943 after 603
#pragma name_counter 2030 after 659
#pragma name_counter 2243 after 850
#include "eekernel.h"
#include "libsdr.h"
#include "modmsin.h"
#include "sifrpc.h"
#include "string.h"
#include "source/namemsg.h"
#include "source/ccSaveData.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/sndSYS.h"
#include "source/stream.h"
#include "source/wavetbl.h"
#include "source/world_man.h"
#include "source/party.h"
#include "source/camera.h"
#include "source/player.h"
#include "source/snddtbl.h"
#include "source/sndtbl.h"
#include "system/cdvd.h"
#include "system/thread.h"

typedef struct {
    unsigned char ch[16];
} sceHSynChStat;

// A sceCslMidiStream plus a flag word
typedef struct {
    unsigned int buffsize;
    unsigned int validsize;
    unsigned char data[0xF4];
    int flag;
} MSIN_BUFF;

class SND_STATUS {
public:
    /* 0x00 */ sceHSynChStat cSt[3];
    /* 0x30 */ unsigned char voice_state[2][24];
}; /* size 0x60 */

class CCSND_ADD {
public:
    /* 0x0 */ unsigned int hdAddr;
    /* 0x4 */ unsigned int spuAddr;
}; /* size 0x8 */

// Loaded bank for sndbase
class CCSND_BANK {
public:
    /* 0x00 */ unsigned int hdAddr;
    /* 0x04 */ unsigned int bdAddr;
    /* 0x08 */ unsigned int bdSize;
    /* 0x0C */ unsigned int bdOfs;
    /* 0x10 */ unsigned int spuAddr;
    /* 0x14 */ char bdName[44];
}; /* size 0x40 */

// Bank-load request for sndbase
class CCSND_LOAD {
public:
    /* 0x00 */ unsigned int iopAddr;
    /* 0x04 */ unsigned int ofs;
    /* 0x08 */ unsigned int hdSize;
    /* 0x0C */ unsigned int bdSize;
    /* 0x10 */ unsigned int sqSize;
    /* 0x14 */ unsigned int spuAddr;
    /* 0x18 */ char fileName[40];
}; /* size 0x40 */

extern int pgRideFlag;

static int seNum;
static int sifDmaFalse;
static int sifRpcFalse;
static int cmdBuff[16];
// Sent to sndbase over SIF, like the other 64-aligned buffers
CCSND_ADD sndAddr __attribute__((aligned(64)));
ccSound* ccSnd;
static sceCslCtx msinCtx;
static sceCslBuffGrp msinBfGrp[2];
static sceCslBuffCtx msinBfCtx[1];
sceCslCtx* msinCtxPtr;
static char msinBf[0x100] __attribute__((aligned(64)));
static unsigned int sbuff[16] __attribute__((aligned(64)));
static unsigned int sbuff2[16] __attribute__((aligned(64)));
static unsigned int sbuff3[16] __attribute__((aligned(64)));
static unsigned int sbuff4[16] __attribute__((aligned(64)));
static CCSND_BANK gBank __attribute__((aligned(64)));
static SND_STATUS mStatus __attribute__((aligned(64)));
static CCSND_LOAD dataLoad __attribute__((aligned(64)));
int sqStatus[3];
SND_STATUS sSt __attribute__((aligned(16)));
static int wait;
static sceSifDmaData transData;
static sceSifClientData gCd;
static sceSifClientData gCd2;
static sceSifClientData gCd3;
static sceSifClientData gCd4;
unsigned short hdSynPortVol[4];
unsigned short hdSynPortVolR[4];
int sqStFlag;
int voiceStFlag;
static int loopid;
static int loopFlag;

static void main_loop(spointer iopMSINBuffAddr);
static int ccTransToIOP(void* iopAddr, void* eeAddr, int size);
static int rpcInit();
static int rpcInit2();
static int rpcInit3();
static void spuInit();
static int ccSetCSL();
static void sqStatusGet();
void ccSoundRpc(void* data);

void ccLoad_SndModules()
{
    sceSifInitRpc(0);










    ccLoadModule("modmidi.irx", 0, 0);



    ccLoadModule("modhsyn.irx", 0, 0);











    ccLoadModule("sndbase.irx", 0, 0);
    ccLoadModule("sewords.irx", 0, 0);
}

ccSound::ccSound()
{
    int i;

    mainVol = 0x100;
    bgmVol = 0x100;
    seVol = 0x100;
    outputMode = 1;
    standby = 0;
    gameStart = 0;

    for (i = 0; i < 8; i++) {
        sdRemote[i] = 0;
        sdData[i] = 0;
    }

    fade[0].fadeSw = fade[1].fadeSw = fade[2].fadeSw = 0;

    sqNum = 0;
    iopSQAddrOld = -1;
    loadFlag = 0;

    for (i = 0; i < 8; i++) {
        loopID[i] = -1;
    }
    sndDebugFlag = 0;
    fieldNum = 0;
    fieldType = 0;
    battleField = 0;
    bgmChangeFlag = 0;
    bgmStopFlag = 0;

    changeBgmVol = 0;
    changeSeVol = 0;


    strtbl = 0;

    rpcCmd = 0;
    rpcCmd3 = 0;
    waterFlag = 0;
    tobjFlag = 0;
    playtype = 0;
    stageParam = 0;
    for (i = 0; i < 4; i++) {
        selWordsBuf[i].charType = -1;
        selWordsBuf[i].skillID = -1;
    }
    skillVoiceNum = 0;
    soundOffFlag = 0;
    bgmWavFlag = 0;
    evVoiceFlag = 0;

    sqReadyFlag = 0;
    gateHackFlag = 0;
    moviePlayerFlag = 0;
    staffRollFlag = 0;
    voiceCmdBuf[0] = voiceCmdBuf[1] = -1;
}

static inline void SetOutputMode(ccSound* s, int m)
{
    s->outputMode = m;
}

void ccSoundMain(void* data)
{
    ccTscb* tsm;
    int iopMSINBuffAddr;
    ccSound* snd;


    tsm = (ccTscb*)data;
    tsm->name = "SOUND";
    tsm->mask |= 3;

    snd = new ccSound;
    ccSnd = snd;











    iopMSINBuffAddr = ccSndCmd(0x8010, 0x4000);










    SetOutputMode(ccSnd, 1);
    ccSndCmd(0x100, 1);









    sewordCmd(0x130, 2);
    sewordCmd(0x140, 1);


    ccSndCommSeLoad();


    snd->standby = 1;

    ccStartThread(ccSoundRpc, 0x71, 0x1000);




    wait = 0;
    seNum = 0;
    sifDmaFalse = 0;
    loopid = -1;
    loopFlag = 0;
    while (1) {

        tsm->Breath(1);


        main_loop(iopMSINBuffAddr);
        if (ccSnd->gameStart && PC_IsFixedTick()) {
            switch (ccSnd->stageParam) {
            case 1:
                waterTest();
                break;
            case 2:
                bgmChurch();
                break;
            case 3:
                bgmBreed();
                break;
            }
        }
    }
}

static void main_loop(spointer iopMSINBuffAddr)
{





    if (((MSIN_BUFF*)msinBf)->validsize) {

        ccTransToIOP((void*)iopMSINBuffAddr, msinBf, 0x100);



        ((MSIN_BUFF*)msinBf)->validsize = 0;
        seNum++;
        seNum = seNum & 0xFF;
    }
}

void ccSound::gameInterrupt()
{
    if (ccSnd->stageParam == 2) {

        if (game->CheckSceneReplace()) {
            gameStart = 0;
        }
    }
    else {
        gameStart = 0;
    }
}

void ccSound::ccFade()
{

    if (fade[0].fadeSw) {
        if (fade[0].time == 0) {

            hdSynPortVol[1] = fade[0].endVol;
            ccPortVolSet(1, hdSynPortVol[1]);
            if ((fade[0].fadeSw & 2) && fade[0].rate >= 0) {
                ccSqStop(0);
            }
            fade[0].fadeSw = 0;
        }
        else {
            fade[0].volume -= fade[0].rate;
            if (fade[0].volume < 0) {
                fade[0].volume = 0;
            }
            if (fade[0].volume > 0x10000) {
                fade[0].volume = 0x10000;
            }
            hdSynPortVol[1] = fade[0].volume >> 8;
            if (fade[0].time & 1) {

                ccPortVolSet(1, hdSynPortVol[1]);
            }
            fade[0].time--;
        }
    }
    if (sqNum >= 2) {


        if (fade[1].fadeSw) {
            if (fade[1].time == 0) {

                hdSynPortVol[2] = fade[1].endVol;
                ccPortVolSet(2, hdSynPortVol[2]);
                if ((fade[1].fadeSw & 2) && fade[1].rate >= 0) {
                    ccSqStop(1);
                }
                fade[1].fadeSw = 0;
            }
            else {
                fade[1].volume -= fade[1].rate;
                if (fade[1].volume < 0) {
                    fade[1].volume = 0;
                }
                if (fade[1].volume > 0x10000) {
                    fade[1].volume = 0x10000;
                }
                hdSynPortVol[2] = fade[1].volume >> 8;
                if (!(fade[1].time & 1)) {

                    ccPortVolSet(2, hdSynPortVol[2]);
                }
                fade[1].time--;
            }
        }
    }
}

void ccSound::ccSceneFade()
{

    if (fade[0].fadeSw) {
        if (fade[0].time == 0) {

            hdSynPortVol[1] = fade[0].endVol;
            ccPortVolSet(1, hdSynPortVol[1]);
            if ((fade[0].fadeSw & 2) && fade[0].rate > 0) {
                ccSqStop(0);
            }
            fade[0].fadeSw = 0;
        }
        else {
            fade[0].volume -= fade[0].rate;
            if (fade[0].volume < 0) {
                fade[0].volume = 0;
            }
            if (fade[0].volume > 0x10000) {
                fade[0].volume = 0x10000;
            }
            hdSynPortVol[1] = fade[0].volume >> 8;


            ccPortVolSet(1, hdSynPortVol[1]);

            fade[0].time--;
        }
    }
    if (sqNum >= 2) {


        if (fade[1].fadeSw) {
            if (fade[1].time == 0) {

                hdSynPortVol[2] = fade[1].endVol;
                ccPortVolSet(2, hdSynPortVol[2]);
                if ((fade[1].fadeSw & 2) && fade[1].rate > 0) {
                    ccSqStop(1);
                }
                fade[1].fadeSw = 0;
            }
            else {
                fade[1].volume -= fade[1].rate;
                if (fade[1].volume < 0) {
                    fade[1].volume = 0;
                }
                if (fade[1].volume > 0x10000) {
                    fade[1].volume = 0x10000;
                }
                hdSynPortVol[2] = fade[1].volume >> 8;


                ccPortVolSet(2, hdSynPortVol[2]);

                fade[1].time--;
            }
        }
        if (sqNum >= 3) {

            if (fade[2].fadeSw) {
                if (fade[2].time == 0) {

                    hdSynPortVol[3] = fade[2].endVol;
                    ccPortVolSet(3, hdSynPortVol[3]);
                    if ((fade[2].fadeSw & 2) && fade[2].rate > 0) {
                        ccSqStop(2);
                    }
                    fade[2].fadeSw = 0;
                }
                else {
                    fade[2].volume -= fade[2].rate;
                    if (fade[2].volume < 0) {
                        fade[2].volume = 0;
                    }
                    if (fade[2].volume > 0x10000) {
                        fade[2].volume = 0x10000;
                    }
                    hdSynPortVol[3] = fade[2].volume >> 8;


                    ccPortVolSet(3, hdSynPortVol[3]);

                    fade[2].time--;
                }
            }
        }
    }
}

void ccSound::sdCommand()
{
    int command;
    sceSdEffectAttr r_attr;
    int i;
    int num;
    unsigned short mvolL;
    unsigned short mvolR;
    for (num = 0; num < 8; num++) {
        command = sdRemote[num];
        switch (command) {
        case 1:


            sceSdRemote(1, 0x8010, 0x981, sdData[num]);
            sceSdRemote(1, 0x8010, 0xA81, sdData[num]);



            if (sdData[num] == 0) {


                mvolL = sceSdRemote(1, 0x8020, 0x1181);
                if (mvolL) {

                    sceSdRemote(1, 0x8010, 0x981, 0);
                }
                mvolR = sceSdRemote(1, 0x8020, 0x1281);
                if (mvolR) {

                    sceSdRemote(1, 0x8010, 0xA81, 0);
                }
            }

            break;
        case 2:
            sceSdRemote(1, 0x8010, 0xF80, sdData[num]);
            sceSdRemote(1, 0x8010, 0x1080, sdData[num]);
            break;
        case 3:
            ccSndCmd(0x100, sdData[num]);
            break;
        case 4:
            r_attr.depth_L = 0;
            r_attr.depth_R = 0;
            r_attr.delay = 0;
            r_attr.mode = 0x100;

            sceSdRemote(1, 0x8130, 0, &r_attr);
            sceSdRemote(1, 0x8130, 1, &r_attr);

            for (i = 0; i < 2; i++) {
                sceSdRemote(1, 0x8010, i | 0xB80, 0);
                sceSdRemote(1, 0x8010, i | 0xC80, 0);
            }

            sceSdRemote(1, 0x8070, 2, 0);
            sceSdRemote(1, 0x8070, 3, 0);
            break;
        case 5:
            r_attr.depth_L = 0x7FFF;
            r_attr.depth_R = 0x7FFF;
            r_attr.delay = 0x7F;
            r_attr.mode = 0x105;

            sceSdRemote(1, 0x8130, 0, &r_attr);
            sceSdRemote(1, 0x8130, 1, &r_attr);

            for (i = 0; i < 2; i++) {
                sceSdRemote(1, 0x8010, i | 0xB80, 0x3FFF);
                sceSdRemote(1, 0x8010, i | 0xC80, 0x3FFF);
            }

            sceSdRemote(1, 0x8070, 2, 1);
            sceSdRemote(1, 0x8070, 3, 1);
            break;
        }
        sdRemote[num] = 0;
        sdData[num] = 0;
    }
}

int ccSndCmd(int command, spointer data)
{
    int rsize;
    unsigned int mode;
    int sifCheck;
    rsize = 0;



    if (ccSnd->loadFlag) {
        return -1;
    }
    if (ccSnd->rpcCmd == 1) {



        return -1;
    }




    ccSnd->rpcCmd = 1;

    if (command == 0x40 || command == 0x41 || command == 0x8090 || command == 0x80C0 || command == 0xB0 || command == 0xB1 || command == 0xB2 || command == 0xB3
        || command == 0x110 || command == 0x111) {









        mode = 1;
    }
    else {
        mode = 0;
    }
    if (command & 0x8000) {
        rsize = 0x40;
    }

    if (command == 0x80C0) {
        rsize = 0x60;
    }


    if (command & 0x1000) {
        sceSifCallRpc(&gCd, command, mode, (void*)data, 0x40, sbuff, rsize, 0, 0);
    }
    else {
        sbuff[0] = data;
        sceSifCallRpc(&gCd, command, mode, sbuff, 0x10, sbuff, rsize, 0, 0);
    }



    if (mode == 1) {
        wait = 0;
        while (1) {
            sifCheck = sceSifCheckStatRpc(&gCd.rpcd);
            if (!sifCheck) {
                break;
            }
            wait++;




            wait = wait & 0xFFFF;
        }
    }

    ccSnd->rpcCmd = 0;

    return sbuff[0];
}

static int ccTransToIOP(void* iopAddr, void* eeAddr, int size)
{
    unsigned int did;
    int sifDma;
    int wait;

    transData.data = (upointer)eeAddr;
    transData.addr = (upointer)iopAddr;
    transData.size = size;
    transData.mode = 0;


    FlushCache(0);

    did = sceSifSetDma(&transData, 1);



    wait = 0;
    while (1) {
        sifDma = sceSifDmaStat(did);
        if (sifDma < 0) {
            break;
        }
        wait++;
        if (wait > 10000) {







            sifDmaFalse = 1;
            break;
        }
    }


    if (did == 0) {
        return -1;
    }
    return 0;
}

void ccSndInit()
{
    int i;


    rpcInit();
    rpcInit2();
    rpcInit3();


    spuInit();


    for (i = 0; i < 4; i++) {
        hdSynPortVol[i] = 0x100;
        hdSynPortVolR[i] = 0x100;
    }
}

static int rpcInit()
{
    int i;




    sceSifInitRpc(0);
    do {


        if (sceSifBindRpc(&gCd, 0x12346, 0) < 0) {

            while (1) {
            }
        }

        i = 10000;
        while (i--) {
        }
    } while (gCd.serve == 0);


    return 1;
}

static int rpcInit3()
{
    int i;


    sceSifInitRpc(0);
    do {


        if (sceSifBindRpc(&gCd3, 0x12348, 0) < 0) {

            while (1) {
            }
        }

        i = 10000;
        while (i--) {
        }
    } while (gCd3.serve == 0);




    do {

        if (sceSifBindRpc(&gCd4, 0x12349, 0) < 0) {

            while (1) {
            }
        }

        i = 10000;
        while (i--) {
        }
    } while (gCd4.serve == 0);



    return 1;
}

static void spuInit()
{
    int i;
    sceSdEffectAttr r_attr;


    sceSdRemoteInit();

    sceSdRemote(1, 0x8000, 0);





    for (i = 0; i < 2; i++) {





        sceSdRemote(1, 0x8050, i | 0x1D00, 0x1FFFFF - (i << 17));



        r_attr.depth_L = 0x7FFF;
        r_attr.depth_R = 0x7FFF;
        r_attr.delay = 0x7F;
        r_attr.mode = 0x105;

        sceSdRemote(1, 0x8130, i, &r_attr);






        sceSdRemote(1, 0x8010, i | 0xB80, 0x3FFF);
        sceSdRemote(1, 0x8010, i | 0xC80, 0x3FFF);


        sceSdRemote(1, 0x8010, i | 0x980, 0x3FFF);
        sceSdRemote(1, 0x8010, i | 0xA80, 0x3FFF);
    }

    sceSdRemote(1, 0x8010, 0x800, 0xFC0);


    sceSdRemote(1, 0x8010, 0x801, 0xFCC);





    sceSdRemote(1, 0x8070, 2, 1);
    sceSdRemote(1, 0x8070, 3, 1);
}

static inline void SetLoadFlag(unsigned char f, ccSound* s)
{
    s->loadFlag = f;
}

int ccSndCommSeLoad()
{
    spointer seHDaddrTop;
    unsigned int* data;


    sceSifInitIopHeap();

    data = commseTbl;

    seHDaddrTop = (spointer)sceSifAllocIopHeap(commseTbl[CommonSeHeaderSize]);
    if (seHDaddrTop < 0) {

        return -1;
    }






    strcpy(dataLoad.fileName, "\\DATA\\SNDDATA.BIN;1");

    dataLoad.iopAddr = seHDaddrTop;
    dataLoad.ofs = data[CommonSeOffset];
    dataLoad.hdSize = data[CommonSeHeaderSize];
    dataLoad.bdSize = data[CommonSeBodySize];
    dataLoad.spuAddr = 0x5010;




    ccSndCmd(0x9210, (spointer)&dataLoad);

    SetLoadFlag(1, ccSnd);
    while (1) {

        if (sbuff[0] == dataLoad.bdSize) {
            break;
        }


        ccBreathThread(1);
    }
    ccSnd->loadFlag = 0;

    ccSetCSL();


    gBank.hdAddr = dataLoad.iopAddr;
    gBank.spuAddr = 0x5010;
    sndAddr.hdAddr = gBank.hdAddr;
    sndAddr.spuAddr = gBank.spuAddr;
    ccSndCmd(0x9050, (spointer)&sndAddr);
    ccSndCmd(0xA0, 0x1040);
    ccSndCmd(0xB0, 0x100);

    return 0;
}

int ccSndSQLoad(int param)
{
    spointer sqHDaddrTop;
    unsigned int heapSize;
    int i;
    SQTBL* sq;
    SQ_LOAD* sqData;
    char* playType;





    ccSnd->initBeforeLoad();
    do {

        ccBreathThread(1);
    } while (ccSnd->soundOffFlag);





    ccSndCmd3(0x200, param);

    ccSnd->stageParam = 0;
    switch (param) {
    case 3:

        if (checkPartyMenberNum(8) != -1) {
            sqData = sqDataField[11];
            playType = playTypeTbl[11];
        }
        else {
            sqData = sqDataField[worldman->GetFieldType()];
            if (!sqData) {
                break;
            }
            sqData += worldman->GetBG();
            playType = playTypeTbl[worldman->GetFieldType()];
            playType += worldman->GetBG();
        }
        ccSnd->battleField = 1;
        ccSnd->playtype = *playType;
        break;
    case 4:











        sqData = &sqDataDungeon[worldman->GetDungeonType()];
        playType = &dungeonPlayType[worldman->GetDungeonType()];

        ccSnd->battleField = 1;
        ccSnd->playtype = *playType;
        break;
    case 2:
        if (!saveData->crisis) {
            sqData = &sqDataTown[worldman->GetTownType()];
        }
        else {
            sqData = &sqDataTown[worldman->GetTownType() + 5];
        }
        ccSnd->battleField = 0;
        ccSnd->playtype = 0;
        if (worldman->GetTownType() == 0) {
            ccSnd->stageParam = 1;
        }
        else if (worldman->GetTownType() > 0) {
            ccSnd->stageParam = 3;
            for (i = 0; i < 4; i++) {
                ccSnd->free[i] = 0;
            }
        }
        break;
    case 1:
        sqData = sqDataDesktop;
        ccSnd->battleField = 0;
        ccSnd->playtype = 0;
        break;
    case 5:
        sqData = &sqDataEvent[game->field];
        playType = &eventPlayType[game->field];
        if (*playType == 4) {
            ccSnd->battleField = 1;
            ccSnd->playtype = 0;
        }
        else {
            ccSnd->playtype = *playType;
            ccSnd->battleField = 0;
        }
        if (game->field == 0xF) {
            ccSnd->stageParam = 2;
            for (i = 0; i < 4; i++) {
                ccSnd->free[i] = 0;
            }
        }
        if (game->field == 0x30) {
            ccSnd->playtype = 0;
        }

        else if (game->areaPrev == 2) {
            ccSnd->playtype = 1;
        }
        break;
    case 0:
        sqData = sqDataToppage;
        ccSnd->battleField = 0;
        ccSnd->playtype = 0;
        break;
    case 6:
        sqData = &sqDataStream[ccGetStreamCode()];
        ccSnd->battleField = 0;
        ccSnd->playtype = 0;
        break;
    case 7:
        sqData = sqDataTitle;
        ccSnd->battleField = 0;
        ccSnd->playtype = 0;
        break;
    default:
        return -1;
    }

    ccSndCmd3(0x300, ccSnd->playtype);

    if (!sqData) {

        for (i = 0; i < 60; i++) {





            ccSnd->sqNum = 0;
            ccBreathThread(1);
        }
        ccPortVolSet(0, hdSynPortVol[0]);
        ccSnd->initAfterLoad();
        return -1;
    }
    if (sqData->ofs == -1) {

        for (i = 0; i < 60; i++) {





            ccSnd->sqNum = 0;
            ccBreathThread(1);
        }
        ccPortVolSet(0, hdSynPortVol[0]);
        ccSnd->initAfterLoad();
        return -1;
    }



    heapSize = sqData->hdSize + sqData->sqSize1 + sqData->sqSize2 + sqData->sqSize3;


    ccSnd->fade[1].fadeSw = 0;
    ccSnd->fade[0].fadeSw = 0;



    if (ccSnd->iopSQAddrOld) {

        sceSifFreeIopHeap((void*)ccSnd->iopSQAddrOld);
    }


    sqHDaddrTop = (spointer)sceSifAllocIopHeap(heapSize);
    if (sqHDaddrTop < 0) {

        return -1;
    }






    strcpy(dataLoad.fileName, "\\DATA\\SNDDATA.BIN;1");


    dataLoad.iopAddr = sqHDaddrTop;
    dataLoad.ofs = sqData->ofs;
    dataLoad.hdSize = sqData->hdSize;
    dataLoad.sqSize = sqData->sqSize1 + sqData->sqSize2 + sqData->sqSize3;
    dataLoad.bdSize = sqData->bdSize;
    dataLoad.spuAddr = commseTbl[CommonSeBodySize] + 0x5020;





    ccSndCmd(0x9310, (spointer)&dataLoad);







    SetLoadFlag(1, ccSnd);
    while (1) {
        if (sbuff[0] == dataLoad.bdSize) {
            break;
        }



        ccBreathThread(1);
    }
    ccSnd->loadFlag = 0;





    sndAddr.hdAddr = sqHDaddrTop;
    sndAddr.spuAddr = dataLoad.spuAddr;

    ccSndCmd(0x9051, (spointer)&sndAddr);
    ccSndCmd(0xA1, 0x2010);

    ccSndCmd(0x40, sqHDaddrTop + dataLoad.hdSize);
    ccSnd->sqNum = 1;
    if (sqData->sqSize2) {

        ccSndCmd(0x9052, (spointer)&sndAddr);
        ccSndCmd(0xA2, 0x2010);

        ccSndCmd(0x41, sqData->sqSize1 + (sqHDaddrTop + dataLoad.hdSize));
        ccSnd->sqNum = 2;
    }
    if (sqData->sqSize3) {

        ccSndCmd(0x9053, (spointer)&sndAddr);
        ccSndCmd(0xA3, 0x2010);

        ccSndCmd(0x42, sqData->sqSize2 + (sqData->sqSize1 + (sqHDaddrTop + dataLoad.hdSize)));

        ccSnd->sqNum = 3;
    }


    switch (param) {
    case 3:

        if (checkPartyMenberNum(8) != -1) {
            sq = sqVolTblField[11];
        }
        else {
            sq = sqVolTblField[worldman->GetFieldType()];
            sq += worldman->GetBG() * 3;
        }


        break;
    case 2:
        if (!saveData->crisis) {
            sq = sqVolTblTown[worldman->GetTownType()];
        }
        else {
            sq = sqVolTblTown[worldman->GetTownType() + 5];
        }


        break;
    case 4:









        sq = sqVolTblDungeon[worldman->GetDungeonType()];



        break;
    case 1:
        sq = sqVolTblDesktop[0];
        break;
    case 0:
        sq = sqVolTblToppage[0];
        break;
    case 5:
        sq = sqVolTblEvent[game->field];
        break;
    case 6:
        sq = sqVolTblStream[ccGetStreamCode()];
        break;
    case 7:
        sq = sqVolTblTitle[0];
        break;
    }
    for (i = 0; i < 3; i++, sq++) {
        ccSnd->sqtbl[i].midiPort = sq->midiPort;
        ccSnd->sqtbl[i].hdPort = sq->hdPort;
        ccSnd->sqtbl[i].vol = sq->vol;
    }
    for (i = 1; i < 4; i++) {
        if (i == 2 && param == 3) {

            hdSynPortVol[i] = 0;
            continue;
        }
        hdSynPortVol[i] = ccSnd->sqtbl[i - 1].vol;
    }
    ccPortVolSet(0, hdSynPortVol[0]);
    ccPortVolSet(1, hdSynPortVol[1]);
    ccPortVolSet(2, hdSynPortVol[2]);
    ccPortVolSet(3, hdSynPortVol[3]);

    for (i = 0; i < 3; i++) {
        sqStatus[i] = -1;
    }

    ccSnd->iopSQAddrOld = sqHDaddrTop;
    ccSnd->initAfterLoad();
    ccSnd->bgmChangeFlag = 0;

    ccSnd->bgmStopFlag = 0;












































    ccSnd->sqLoadParam = param;

    return 0;
}

static int ccSetCSL()
{


    msinCtx.extmod = 0;

    msinCtx.callBack = 0;
    msinCtx.conf = 0;

    msinCtx.buffGrpNum = 2;
    msinCtx.buffGrp = msinBfGrp;


    msinBfGrp[0].buffNum = 0;
    msinBfGrp[0].buffCtx = 0;
    msinBfGrp[1].buffNum = 1;
    msinBfGrp[1].buffCtx = msinBfCtx;


    msinBfCtx[0].sema = 0;
    msinBfCtx[0].buff = msinBf;

    ((MSIN_BUFF*)msinBf)->buffsize = 0xF4;
    ((MSIN_BUFF*)msinBf)->validsize = 0;

    ((MSIN_BUFF*)msinBf)->flag = 1;


    if (sceMSIn_Init(&msinCtx)) {
        return 1;
    }

    msinCtxPtr = &msinCtx;


    sceMSIn_PutMsg(&msinCtx, 0, 0xC0);

    return 0;
}

void ccSndSysWait()
{
    while (!ccSnd->standby) {





        ccBreathThread(1);
    }
}

static int cmdOld;
static int sifFlag;
static int cmdNum;

void ccSoundRpc(void* data)
{
    int i;
    ccTscb* tsm;

    tsm = (ccTscb*)data;
    tsm->name = "SND_RPC";
    tsm->mask |= 3 | CC_TH_FIXED;
    sqStFlag = 0;
    voiceStFlag = 0;


    while (!ccSnd->standby) {
        tsm->Breath(1);
    }
    cmdOld = -1;
    sifFlag = 0;
    sifRpcFalse = 0;
    sceSifInitRpc(0);

    cmdNum = 0;
    while (1) {
        tsm->Breath(1);

        for (i = 0; i < 16; i++) {
            cmdBuff[i] = -1;
        }
        cmdNum = 0;

        if (sqStFlag) {
            sqStatusGet();
        }

        if (voiceStFlag) {
            ccSndGetStatus();
        }

        if (!ccSnd->bgmStopFlag && ccSnd->gameStart) {
            ccSnd->bgmChange();
            ccSnd->ccFade();
        }

        if (!ccSnd->gameStart) {

            ccSnd->ccSceneFade();
        }


        if (ccSnd->gateHackFlag) {
            ccSndGateHackCtrl();
        }



        if (ccSnd->gameStart) {
            if (game->area == 1 || game->area == 2) {
                skillVoicePlay();
            }
        }

        if (ccSnd->bgmWavFlag) {
            wavPlay();
        }

        evVoicePlay();


        ccSndChangeOption();


        ccSnd->sdCommand();


        if (ccSnd->soundOffFlag) {
            ccSndCmd(0x140, 0);
            ccSnd->soundOffFlag = 0;
        }
    }
}

static void sqStatusGet()
{
    int i;
    int sqPortStatus;




    sqPortStatus = ccSndCmd3(0x8090, 0);

    for (i = 0; i < 3; i++) {
        if (sqStatus[i] == 2) {

            sqStatus[i] = 2;
        }
        else if (sqStatus[i] != 1) {





            if (!(sqPortStatus & (1 << i)) && sqStatus[i] == 3) {

                sqStatus[i] = 0;
            }
        }
        else {
            sqStatus[i] = 3;
        }
    }
}

void ccSound::initBeforeLoad()
{
    fade[0].fadeSw = fade[1].fadeSw = 0;
    bgmStopFlag = 1;



    ccSnd->fade[0].fadeSw = 0;
    ccSnd->fade[1].fadeSw = 0;
    ccSnd->soundOffFlag = 1;


    tobjFlag = 0;
    sqReadyFlag = 0;
}

void ccSound::initAfterLoad()
{
    int i;

    for (i = 0; i < 8; i++) {
        loopID[i] = -1;
    }
}

static int rpcInit2()
{
    int i;



    sceSifInitRpc(0);
    do {


        if (sceSifBindRpc(&gCd2, 0x12347, 0) < 0) {

            while (1) {
            }
        }

        i = 10000;
        while (i--) {
        }
    } while (gCd2.serve == 0);


    return 1;
}

int ccSndCmd3(int command, spointer data)
{
    int rsize;
    int mode;
    int sifCheck;
    int test;
    int waitCnt;
    mode = 0; // UNUSED: for DWARF
    rsize = 0;



    waitCnt = 0;

    if (ccSnd->loadFlag) {
        return -1;
    }
    if (ccSnd->rpcCmd3 == 1) {
        return -1;
    }
    if (sifFlag < 0) {




        sifFlag = 0;
        return -1;
    }
    ccSnd->rpcCmd3 = 1;


    if (command & 0x8000) {
        rsize = 0x40;
    }

    if (command == 0x80C0) {
        rsize = 0x60;
    }







    if (command & 0x1000) {
        sceSifCallRpc(&gCd2, command, 1, (void*)data, 0x40, sbuff2, rsize, 0, 0);
    }
    else {
        sbuff2[0] = data;
        test = sceSifCallRpc(&gCd2, command, 1, sbuff2, 0x10, sbuff2, rsize, 0, 0);
    }


    cmdBuff[cmdNum] = command;
    cmdNum++;
    if (cmdNum > 15) {
        cmdNum = 0;
    }


    if (test < 0) {





        sifRpcFalse = 1;
        return -1;
    }

    while (1) {
        sifFlag = -1;
        sifCheck = sceSifCheckStatRpc(&gCd2.rpcd);
        if (sifCheck == 0) {







            sifFlag = 0;
            break;
        }
        waitCnt++;
    }

    ccSnd->rpcCmd3 = 0;
    cmdOld = command;
    return sbuff2[0];
}

void ccSound::bgmChange()
{
    if (sqReadyFlag) {
        if (battleField) {
            if (sqNum >= 2) {
                if (pgRideFlag != 1) {

                    if (bgmChangeFlag == 0) {
                        if (game->inBattle) {

                            ccSndCmd3(0x130, 0);
                            bgmChangeFlag = 1;

                            sqStatus[1] = 1;
                            if (playtype != 2) {
                                ccSqFade(0, 0, 30, 3);
                            }
                            ccSqFade(1, 0x100, 30, 1);
                            return;
                        }
                    }
                    if (bgmChangeFlag == 1) {
                        if (!game->inBattle) {

                            ccSndCmd3(0x130, 0);
                            bgmChangeFlag = 0;

                            sqStatus[0] = 1;

                            ccSqFade(1, 0, 30, 3);
                            if (playtype != 2) {
                                ccSqFade(0, 0x100, 30, 1);
                            }
                        }
                    }
                }
            }
        }
    }
}

void ccSndChangeData(WaveData* wave, int oldNum)
{
    SQ_LOAD* sqData;
    spointer sqHDaddrTop;
    unsigned int heapSize;
    int i;
    SQTBL* sq;


    switch (oldNum) {
    case -1:

        ccSnd->initBeforeLoad();
        while (1) {
            ccBreathThread(1);
            if (!ccSnd->soundOffFlag) {
                break;
            }
        }
        break;
    case 7:
    case 0x1B:
    case 0x2F:
        ccSqFade(1, 0, 10, 3);
        ccBreathThread(10);

        ccPortVolSet(2, 0);
        ccSqStop(1);
        break;
    default:
        ccSqFade(0, 0, 10, 3);
        ccBreathThread(10);

        ccPortVolSet(1, 0);
        ccSqStop(0);
        break;
    }



    ccSnd->sdRemote[3] = 4;
    ccSnd->sdData[3] = 0;

    switch (wave->category) {
    case 3:
        sqData = sqDataField[wave->fieldType];
        sqData += wave->bgNum;
        break;
    case 4:
        sqData = &sqDataDungeon[wave->bgNum];
        break;
    case 2:
        sqData = &sqDataTown[wave->bgNum];
        break;
    case 6:
        sqData = &sqDataStream[wave->bgNum];
        break;
    case 1:
        sqData = &sqDataDesktop[wave->bgNum];
        break;
    case 7:
        sqData = &sqDataTitle[wave->bgNum];
        break;
    case 5:
        sqData = &sqDataEvent[wave->bgNum];
        break;
    default:
        return;
    }

    heapSize = sqData->hdSize + sqData->sqSize1 + sqData->sqSize2 + sqData->sqSize3;

    if (ccSnd->iopSQAddrOld) {

        sceSifFreeIopHeap((void*)ccSnd->iopSQAddrOld);
    }


    sqHDaddrTop = (spointer)sceSifAllocIopHeap(heapSize);
    if (sqHDaddrTop < 0) {
        return;
    }





    strcpy(dataLoad.fileName, "\\DATA\\SNDDATA.BIN;1");


    dataLoad.iopAddr = sqHDaddrTop;
    dataLoad.ofs = sqData->ofs;
    dataLoad.hdSize = sqData->hdSize;
    dataLoad.sqSize = sqData->sqSize1 + sqData->sqSize2 + sqData->sqSize3;
    dataLoad.bdSize = sqData->bdSize;
    dataLoad.spuAddr = commseTbl[CommonSeBodySize] + 0x5020;





    ccSndCmd(0x9310, (spointer)&dataLoad);



    SetLoadFlag(1, ccSnd);
    while (1) {
        if (sbuff[0] == dataLoad.bdSize) {
            break;
        }
        ccBreathThread(1);
    }

    ccSnd->sdRemote[4] = 5;
    ccSnd->sdData[4] = 0;

    ccSnd->loadFlag = 0;


    ccBreathThread(1);
    ccSndCmd(0x140, 0);


    sndAddr.hdAddr = sqHDaddrTop;
    sndAddr.spuAddr = dataLoad.spuAddr;

    ccSndCmd(0x9051, (spointer)&sndAddr);
    ccSndCmd(0xA1, 0x2010);

    ccSndCmd(0x40, sqHDaddrTop + dataLoad.hdSize);
    ccSnd->sqNum = 1;
    if (sqData->sqSize2) {

        ccSndCmd(0x9052, (spointer)&sndAddr);
        ccSndCmd(0xA2, 0x2010);

        ccSndCmd(0x41, sqData->sqSize1 + (sqHDaddrTop + dataLoad.hdSize));
        ccSnd->sqNum = 2;
    }
    if (sqData->sqSize3) {

        ccSndCmd(0x9053, (spointer)&sndAddr);
        ccSndCmd(0xA3, 0x2010);

        ccSndCmd(0x42, sqData->sqSize2 + (sqData->sqSize1 + (sqHDaddrTop + dataLoad.hdSize)));

        ccSnd->sqNum = 3;
    }

    ccBreathThread(1);

    ccPortVolSet(0, hdSynPortVol[0]);
    switch (wave->category) {
    case 3:
        sq = sqVolTblField[wave->fieldType];
        sq += wave->bgNum * 3;
        break;
    case 2:
        sq = sqVolTblTown[wave->bgNum];
        break;
    case 4:
        sq = sqVolTblDungeon[wave->bgNum];
        break;
    case 1:
        sq = sqVolTblDesktop[wave->bgNum];
        break;
    case 0:
        sq = sqVolTblToppage[0];
        break;
    case 5:
        sq = sqVolTblEvent[wave->bgNum];
        break;
    case 6:
        sq = sqVolTblStream[wave->bgNum];
        break;
    case 7:
        sq = sqVolTblTitle[0];
        break;
    }
    for (i = 0; i < 3; i++, sq++) {
        ccSnd->sqtbl[i].midiPort = sq->midiPort;
        ccSnd->sqtbl[i].hdPort = sq->hdPort;
        ccSnd->sqtbl[i].vol = sq->vol;
    }
    for (i = 1; i < 4; i++) {
        hdSynPortVol[i] = ccSnd->sqtbl[i - 1].vol;
    }
    ccBreathThread(1);

    ccPortVolSet(1, hdSynPortVol[1]);
    ccPortVolSet(2, hdSynPortVol[2]);
    ccPortVolSet(3, hdSynPortVol[3]);

    for (i = 0; i < 3; i++) {
        sqStatus[i] = -1;
    }

    ccSnd->iopSQAddrOld = sqHDaddrTop;
    ccSnd->initAfterLoad();
    ccSnd->bgmChangeFlag = 0;

    ccSnd->bgmStopFlag = 0;




    ccSnd->sqLoadParam = 1;


    if (oldNum != -1) {



        switch (wave->NO) {
        case 7:
        case 0x1B:
        case 0x2F:
            ccSqPlay(1);
            break;
        default:
            ccSqPlay(0);
            break;
        }
    }
}

unsigned char rpc3called;

int sewordCmd(int command, spointer data)
{
    int rsize;


    rsize = 0x40;








    if (rpc3called) {
        return sbuff3[0];
    }



    if ((command & 0xFFF0) == 0x8020 || (command & 0xFFF0) == 0x80E0 || (command & 0xFFF0) == 0x80F0) {


        rpc3called = 1;
        sceSifCallRpc(&gCd3, command, 0, (void*)data, 0x40, sbuff3, rsize, 0, 0);
    }
    else {
        sbuff3[0] = data;
        rpc3called = 1;
        sceSifCallRpc(&gCd3, command, 0, sbuff3, 0x10, sbuff3, rsize, 0, 0);
    }

    rpc3called = 0;

    return sbuff3[0];
}

unsigned char rpc4called;

int sewordCmd2(int command, void* dataAdrs, int dataSize)
{
    int sifCheck;
    int waitCnt;














    waitCnt = 0; // UNUSED: for DWARF
    if (rpc4called) {
        return sbuff4[0];
    }


    rpc4called = 1;
    sceSifCallRpc(&gCd4, command, 1, dataAdrs, dataSize, sbuff4, 0, 0, 0);
    do {
        sifCheck = sceSifCheckStatRpc(&gCd4.rpcd);
    } while (sifCheck != 0);






    rpc4called = 0;
    return sbuff4[0];
}

int sewordCmd2a(int command, spointer data)
{


    sbuff4[0] = data;






    if (rpc4called) {
        return sbuff4[0];
    }


    rpc4called = 1;
    sceSifCallRpc(&gCd4, command, 0, sbuff4, 0x10, sbuff4, 0x40, 0, 0);

    rpc4called = 0;
    return sbuff4[0];
}

void ccSound::strSeInit(int code)
{
    int i;

    strsndtbl = strSndTbl[code];

    for (i = 0; i < 4; i++) {
        loopNum[i][0] = -1;
        loopNum[i][1] = -1;
    }
}

void ccSound::strSeEnd()
{
    int i;

    for (i = 0; i < 4; i++) {
        if (loopNum[i][0] >= 0) {

            ccSeOffLoop(loopNum[i][1], loopNum[i][0]);
            loopNum[i][0] = -1;
            loopNum[i][1] = -1;
        }
    }
}

void ccSndGetStatus()
{

    ccSndCmd3(0x80C0, 0);

    mStatus = *(SND_STATUS*)sbuff2;
    sSt = mStatus;
}

// FAKEMATCH
static void DroppedDebugDisp(int* out)
{
    font->SetColor(7);
    out[0] = plw.skill;
    out[1] = activeCamPtr != 0;
    font->SetType(0);
    out[2] = ccSys->count;
}
