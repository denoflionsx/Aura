#include "source/sdmng.h"
#include "source/ccSaveData.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/charitem.h"
#include "source/chartbl.h"
#include "system/system.h"
#include "string.h"
#include "stdlib.h"
#include "source/mcard.h"
#include "system/thread.h"
#include "system/sysmem.h"
#include "source/camera.h"
#include "source/common.h"
#include "system/font.h"
#include "source/walltbl.h"
#include "source/wavetbl.h"
#include "source/message.h"
#include "source/fetbl.h"
#include "source/menumsg.h"
#include "source/msgtbl.h"

class ccEvMsgData;

short f_limitTbl[20] = {
    5, 15, 26, 38, 51, 11, 21, 36, 52, 69, 9, 19, 30, 42, 55, 15, 25, 40, 56, 73,
};

// NUL-separated lines
static char* saveSysMsgNOCARD1 = "memory card (8MB) (for\0PlayStation%E2) is not inserted\0in MEMORY CARD slot 1.\0\0";
static char* saveSysMsgNOCARD2 = "memory card (8MB) (for\0PlayStation%E2) is not inserted\0in MEMORY CARD slot 2.\0\0";
static char* saveSysMsgTYPE = "This is not a memory card (8MB)\0(for PlayStation%E2).\0\0\0";
static char* saveSysMsgMEMFULL = "There is not enough space on\0this memory card (8MB) (for\0PlayStation%E2).\0\0";
static char* saveSysMsgMEMFULL2 = "To save this game, at least\0"
                                  "685KB is needed.\0\0\0";
static char* saveSysMsgNOFORMAT = "This memory card (8MB) (for\0PlayStation%E2) is not formatted.\0\0\0";
static char* saveSysMsgNOFORMAT2 = "Format this memory card (8MB)\0(for PlayStation%E2)?\0\0\0";
static char* saveSysMsgSLOTSEL = "Select MEMORY CARD slot. \0\0\0\0";
static char* saveSysMsgLOADSEL = "Select data to load.\0\0\0\0";
static char* saveSysMsgLOAD = "Load this data?\0\0\0\0";
static char* saveSysMsgLOADING1 = "Loading....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static char* saveSysMsgLOADING2 = "Loading....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static char* saveSysMsgLOADEND = "Data loaded.\0\0\0\0";
static char* saveSysMsgLOADERR = "Load failed.\0\0\0\0";
static char* saveSysMsgSAVESEL = "Select a place to save.\0\0\0\0";
static char* saveSysMsgSAVE1 = "Saving....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static char* saveSysMsgSAVE2 = "Saving....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static char* saveSysMsgSAVEEND = "Data saved.\0\0\0\0";
static char* saveSysMsgSAVEERR = "Save failed.\0\0\0\0";
static char* saveSysMsgNEWWRITE = "Create new data?\0\0\0\0";
static char* saveSysMsgOVERWRITE = "Data already exists.\0Overwrite data?\0\0\0";
static char* saveSysMsgFORMAT1 = "Formatting....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static char* saveSysMsgFORMAT2 = "Formatting....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static char* saveSysMsgFORMATEND = "Formatted memory card (8MB)\0(for PlayStation%E2).\0\0\0";
static char* saveSysMsgFORMATERR = "Format failed.\0\0\0\0";
static char* saveSysMsgMKDIR1 = "Creating save data.\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static char* saveSysMsgMKDIR2 = "Creating save data.\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static char* saveSysMsgMKDIREND = "Save data created.\0\0\0\0";
static char* saveSysMsgMKDIRERR = "Data creation failed.\0\0\0\0";
static char* saveSysMsgClrDataOVERWRITE_10 =
    "Data about to be overwritten is\0#R.hack//INFECTION Clear Data#W.\0This is required to transfer data\0to the next volume.\0";
static char* saveSysMsgClrDataOVERWRITE_11 = "Saving will result in loss of\0#R.hack//INFECTION Clear Data#W.\0Overwrite data?\0\0";
static char* saveSysMsgClrDataOVERWRITE_20 = "Data about to be overwritten is\0#R.hack//MUTATION Clear Data#W.\0This is required to transfer data\0to the next volume.\0";
static char* saveSysMsgClrDataOVERWRITE_21 = "Saving will result in loss of\0#R.hack//MUTATION Clear Data#W.\0Overwrite data?\0\0";
static char* saveSysMsgClrDataOVERWRITE_30 = "Data about to be overwritten is\0#R.hack//OUTBREAK Clear Data#W.\0This is required to transfer data\0to the next volume.\0";
static char* saveSysMsgClrDataOVERWRITE_31 = "Saving will result in loss of\0#R.hack//OUTBREAK Clear Data#W.\0Overwrite data?\0\0";
static char* saveSysMsgClrDataOVERWRITE_40 = "Data about to be overwritten is\0#R.hack//QUARANTINE Clear Data#W.\0\0\0";
static char* saveSysMsgClrDataOVERWRITE_41 = "Saving will result in loss of\0#R.hack//QUARANTINE Clear Data#W.\0Overwrite data?\0\0";
static char* saveSysMsgNODIR = "There is no saved data for this\0game. Create new save data?\0\0\0";
static char* saveSysMsgNODIR_10 = "There is no saved data for\0.hack//INFECTION (each volume\0requires its own saved data).\0\0";
static char* saveSysMsgNODIR_11 = "Create new save data for\0.hack//INFECTION?\0\0\0";
static char* saveSysMsgNODIR_20 = "There is no saved data for\0.hack//MUTATION (each volume\0requires its own saved data).\0\0";
static char* saveSysMsgNODIR_21 = "Create new save data for\0.hack//MUTATION?\0\0\0";
static char* saveSysMsgNODIR_30 = "There is no saved data for\0.hack//OUTBREAK. (each volume\0requires its own saved data).\0\0";
static char* saveSysMsgNODIR_31 = "Create new save data for\0.hack//OUTBREAK?\0\0\0";
static char* saveSysMsgNODIR_40 = "There is no saved data for\0.hack//QUARANTINE (each volume\0requires its own saved data).\0\0";
static char* saveSysMsgNODIR_41 = "Create new save data for\0.hack//QUARANTINE?\0\0\0";
static char* saveSysMsgNODIR_10_LD = "There is no .hack//INFECTION\0saved data.\0\0\0";
static char* saveSysMsgNODIR_20_LD = "There is no .hack//MUTATION\0saved data.\0\0\0";
static char* saveSysMsgNODIR_30_LD = "There is no .hack//OUTBREAK\0saved data.\0\0\0";
static char* saveSysMsgNODIR_40_LD = "There is no .hack//QUARANTINE\0saved data.\0\0\0";
static char* saveSysMsgDATA_BRK = "Data is corrupted.\0\0\0\0";
static char* saveSysMsgNOCARD_Boot = "memory card (8MB) (for PlayStation%E2) is not\0inserted. At least 685KB is needed to\0save this game.\0Start the game anyway?\0";
static char* saveSysMsgMEMFULL_Boot =
    "There is not enough space in this memory card\0(8MB) (for PlayStation%E2). At least 685KB\0is needed to save this game.\0Start the game anyway?\0";

// Indexed by message number
static char* saveSysMsg[64] = {
    0,
    0,
    0,
    0,
    0,
    saveSysMsgNOCARD1,
    saveSysMsgNOCARD2,
    saveSysMsgTYPE,
    saveSysMsgMEMFULL,
    saveSysMsgMEMFULL2,
    saveSysMsgNOFORMAT,
    saveSysMsgNOFORMAT2,
    saveSysMsgNODIR,
    saveSysMsgSLOTSEL,
    0,
    0,
    saveSysMsgLOADSEL,
    saveSysMsgLOAD,
    saveSysMsgLOAD,
    saveSysMsgLOADING1,
    saveSysMsgLOADING2,
    saveSysMsgLOADING1,
    saveSysMsgLOADING2,
    saveSysMsgLOADEND,
    saveSysMsgLOADERR,
    saveSysMsgSAVESEL,
    saveSysMsgSAVE1,
    saveSysMsgSAVE2,
    saveSysMsgSAVEEND,
    saveSysMsgSAVEERR,
    saveSysMsgNEWWRITE,
    saveSysMsgOVERWRITE,
    saveSysMsgFORMAT1,
    saveSysMsgFORMAT2,
    saveSysMsgFORMATEND,
    saveSysMsgFORMATERR,
    saveSysMsgMKDIR1,
    saveSysMsgMKDIR2,
    saveSysMsgMKDIREND,
    saveSysMsgMKDIRERR,
    saveSysMsgNOCARD_Boot,
    saveSysMsgMEMFULL_Boot,
    saveSysMsgClrDataOVERWRITE_10,
    saveSysMsgClrDataOVERWRITE_11,
    saveSysMsgClrDataOVERWRITE_20,
    saveSysMsgClrDataOVERWRITE_21,
    saveSysMsgClrDataOVERWRITE_30,
    saveSysMsgClrDataOVERWRITE_31,
    saveSysMsgClrDataOVERWRITE_40,
    saveSysMsgClrDataOVERWRITE_41,
    saveSysMsgNODIR_10,
    saveSysMsgNODIR_11,
    saveSysMsgNODIR_20,
    saveSysMsgNODIR_21,
    saveSysMsgNODIR_30,
    saveSysMsgNODIR_31,
    saveSysMsgNODIR_40,
    saveSysMsgNODIR_41,
    saveSysMsgNOFORMAT,
    saveSysMsgNODIR_10_LD,
    saveSysMsgNODIR_20_LD,
    saveSysMsgNODIR_30_LD,
    saveSysMsgNODIR_40_LD,
    saveSysMsgDATA_BRK,
};

ccSaveSys* saveSys;

static void ccThSaveSys(ccTscb*);

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

static void ccThSaveSys(ccTscb* tscb)
{
    tscb->name = "SAVE SYS";
    while (1) {
        tscb->Breath(1);
        saveSys->MainProccess();
    }
}

ccSaveSys::ccSaveSys()
{
    InitInfo();
    port = 0;
    fileNum = 0;
    result = 4;
    proccess = 1;
    operate = 0;
    tscb = 0;
}

void ccSaveSys::InitInfo()
{
    int i;

    for (i = 0; i < 12; i++) {
        info[i].status = 0;
        info[i].level = 0;
        info[i].clearFlag = 0;
        info[i].parodyFlag = 0;
        info[i].sum = 0;
        info[i].playtime = 0;
        infoPrev[i].status = 0;
        infoPrev[i].level = 0;
        infoPrev[i].clearFlag = 0;
        infoPrev[i].parodyFlag = 0;
        infoPrev[i].sum = 0;
        infoPrev[i].playtime = 0;
    }
}

int ccSaveSys::CheckRightInfo(ccSaveDataInfo* inf)
{
    int ret;
    int i;

    ret = 1;
    for (i = 0; i < 12; i++) {
        switch (inf[i].status) {
        default:
            ret = 0;
            break;
        case 0:
            if (inf[i].level || inf[i].clearFlag || inf[i].parodyFlag || inf[i].sum || inf[i].playtime) {
                ret = 0;
            }
            break;
        case 1:
            if (inf[i].level < 0 || inf[i].level > 99 || inf[i].clearFlag < 0 || inf[i].clearFlag > 4 || inf[i].parodyFlag < 0 || inf[i].parodyFlag > 1
                || inf[i].playtime < 0 || inf[i].playtime > 215999940) {
                ret = 0;
            }
            break;
        }

        if (!ret) {
            break;
        }
    }

    return ret;
}

void ccSaveSys::StartReq(int op)
{
    tscb = ccStartThread(ccThSaveSys, 20, 0x1000);
    result = 4;
    proccess = 0;
    operate = op;
}

void ccSaveSys::EndReq()
{
    if (tscb) {
        ccDeleteThread(tscb);
        tscb = 0;
    }
}

void ccSaveSys::SlotSelectReq()
{
    proccess = 2;
    result = 13;
}

void ccSaveSys::LoadInfoReq(int pn)
{
    InitInfo();
    proccess = 3;
    result = 4;
    port = pn;
    if (operate == 2) {
        operate = 1;
    }
}

void ccSaveSys::LoadInfoPrevReq(int pn)
{
    InitInfo();
    proccess = 4;
    result = 4;
    operate = 2;
    port = pn;
}

void ccSaveSys::LoadSelectReq()
{
    proccess = 5;
    result = 16;
}

void ccSaveSys::LoadDataReq(int fn)
{
    proccess = 6;
    result = 4;
    fileNum = fn;
    if (operate == 2) {
        operate = 1;
    }
}

void ccSaveSys::LoadDataPrevReq(int fn)
{
    proccess = 7;
    result = 4;
    fileNum = fn;
    operate = 2;
}

void ccSaveSys::SaveSelectReq()
{
    proccess = 10;
    result = 25;
}

void ccSaveSys::SaveDataReq(int fn)
{
    proccess = 11;
    result = 4;
    fileNum = fn;
}

void ccSaveSys::BootCheckReq()
{
    proccess = 16;
    result = 4;
}

void ccSaveSys::BootCheckProccess()
{
    int pr;
    int chk0;
    int chk1;

    pr = 0;
    while (1) {
        ccBreathThread(1);
        if (result == 1) {
            break;
        }

        switch (pr) {
        case 0:
            chk0 = ccMc->CheckPort(0, 0);
            if (chk0 != 3 && chk0 != 1 && chk0 != 0) {
                proccess = 1;
                result = 1;
            }

            pr++;
            break;
        case 1:
            chk1 = ccMc->CheckPort(1, 0);
            if (chk1 != 3 && chk1 != 1 && chk1 != 0) {
                proccess = 1;
                result = 1;
            }

            pr++;
            break;
        case 2:
            if (chk0 == 3) {
                result = 0x8029;
            }
            else if (chk1 == 3) {
                result = 0x8029;
            }
            else if (chk0 == 1 || chk0 == 0) {
                result = 0x8028;
            }
            else if (chk1 == 1 || chk1 == 0) {
                result = 0x8028;
            }

            pr = 0;
            break;
        }
    }
}

// FAKEMATCH
static int DroppedVolume()
{
    return volumeNum;
}

void ccSaveSys::MainProccess()
{
    int chk;
    int ret;
    ccSaveDataInfo infoTemp[12];
    ccSaveDataInfo* info;
    ccSaveData* sd;
    int vol;
#ifdef PC_PORT
    unsigned char* pcFile; // the save file's bytes (PC_SaveDataPack)
#endif

    if (proccess == 0) {
        return;
    }

    if (proccess == 16) {
        BootCheckProccess();
        return;
    }

    if (proccess != 2 && !(result & 0x2000) && (result & 0xFFF) && (result & 0xFFF) != 1) {
        chk = ccMc->CheckPort(port, 0);
        if (chk == 0) {
            if (port == 0) {
                result = 0x2005;
            }
            else {
                result = 0x2006;
            }

            proccess = 1;
            return;
        }

        if (GetProccess() != 2 && !(result & 0x2000) && (result & 0xFFF) && (result & 0xFFF) != 1 && proccess != 1) {
            if (!(result & 0x3000) && !(result & 0x8000) && (result & 0xFFF) != 0 && (result & 0xFFF) != 0x20 && (result & 0xFFF) != 0x21 && (result & 0xFFF) != 0x24
                && (result & 0xFFF) != 0x25 && chk >= 0) {
                switch (chk) {
                case 1:
                    result = 0x2007;
                    proccess = 1;
                    return;
                case 3:
                    if (operate == 2) {
                        break;
                    }

                    if (operate == 1) {
                        switch (volumeNum) {
                        default:
                            result = 0x103B;
                            break;
                        case 2:
                            result = 0x103C;
                            break;
                        case 3:
                            result = 0x103D;
                            break;
                        case 4:
                            result = 0x103E;
                            break;
                        }

                        proccess = 1;
                        return;
                    }

                    result = 0x2008;
                    proccess = 1;
                    return;
                case 2:
                    if (operate == 1 || operate == 2) {
                        result = 0x103A;
                        proccess = 1;
                    }
                    else {
                        result = 0x100A;
                        proccess = 1;
                    }

                    return;
                case 4:
                    if (operate == 2) {
                        break;
                    }

                    if (operate == 1) {
                        switch (volumeNum) {
                        default:
                            result = 0x103B;
                            break;
                        case 2:
                            result = 0x103C;
                            break;
                        case 3:
                            result = 0x103D;
                            break;
                        case 4:
                            result = 0x103E;
                            break;
                        }

                        proccess = 1;
                        return;
                    }

                    switch (volumeNum) {
                    default:
                        result = 0x1032;
                        break;
                    case 2:
                        result = 0x1034;
                        break;
                    case 3:
                        result = 0x1036;
                        break;
                    case 4:
                        result = 0x1038;
                        break;
                    }

                    proccess = 1;
                    return;
                }
            }

            memset(infoTemp, -1, sizeof(infoTemp));
            switch (proccess) {
            case 3:
                proccess = 1;
                info = infoTemp;
                ret = ccMc->ReadSys(port, 0, info, sizeof(infoTemp), volumeNum);
                if (ret == 5) {
                    if (operate == 1 || operate == 2) {
                        switch (volumeNum) {
                        default:
                            result = 0x103B;
                            break;
                        case 2:
                            result = 0x103C;
                            break;
                        case 3:
                            result = 0x103D;
                            break;
                        case 4:
                            result = 0x103E;
                            break;
                        }
                    }
                    else {
                        switch (volumeNum) {
                        default:
                            result = 0x1032;
                            break;
                        case 2:
                            result = 0x1034;
                            break;
                        case 3:
                            result = 0x1036;
                            break;
                        case 4:
                            result = 0x1038;
                            break;
                        }
                    }
                }
                else if (saveSys->CheckRightInfo(info)) {
                    info = saveSys->GetInfo(0);
                    for (int i = 0; i < 12; i++) {
                        info[i] = infoTemp[i];
                    }

                    result = 1;
                }
                else {
                    result = 1;
                }
                break;
            case 4:
                proccess = 1;
                info = infoTemp;
                vol = volumeNum - 1;
                if (vol <= 0 || vol > 3) {
                    vol = 1;
                }

                ret = ccMc->ReadSys(port, 0, info, sizeof(infoTemp), vol);
                if (ret == 5) {
                    if (operate == 1 || operate == 2) {
                        switch (vol) {
                        default:
                            result = 0x103B;
                            break;
                        case 2:
                            result = 0x103C;
                            break;
                        case 3:
                            result = 0x103D;
                            break;
                        case 4:
                            result = 0x103E;
                            break;
                        }
                    }
                    else {
                        switch (vol) {
                        default:
                            result = 0x1032;
                            break;
                        case 2:
                            result = 0x1034;
                            break;
                        case 3:
                            result = 0x1036;
                            break;
                        case 4:
                            result = 0x1038;
                            break;
                        }
                    }
                }
                else if (saveSys->CheckRightInfo(info)) {
                    info = saveSys->GetInfoPrev(0);
                    for (int i = 0; i < 12; i++) {
                        info[i] = infoTemp[i];
                    }

                    result = 1;
                }
                else {
                    result = 1;
                }
                break;
            case 6:
                proccess = 1;
                result = 0x8011;
                break;
            case 7:
                proccess = 1;
                result = 0x8012;
                break;
            case 8:
                proccess = 1;
                if (game) {
                    game->gameCntStop = 1;
                }

                if (port == 0) {
                    result = 0x10013;
                }
                else {
                    result = 0x10014;
                }

                sd = (ccSaveData*)ccMalloc(sizeof(ccSaveData));
#ifdef PC_PORT
                pcFile = (unsigned char*)ccMalloc(PC_SAVE_FILE_SIZE);
                ret = ccMc->DataRead(port, 0, fileNum, pcFile, PC_SAVE_FILE_SIZE, volumeNum);
                PC_SaveDataUnpack(sd, pcFile);
#else
                ret = ccMc->DataRead(port, 0, fileNum, sd, sizeof(ccSaveData), volumeNum);
#endif
                if (ret == 5) {
                    result = 0x2018;
                }
                else {
                    unsigned short sum0;
                    unsigned short sum1;
                    unsigned char* sdc;
                    int im;
                    int i;

                    im = 0; // UNUSED: for DWARF
                    info = saveSys->GetInfo(fileNum);
                    sum0 = 0;
#ifdef PC_PORT
                    sdc = pcFile;
                    for (i = 0; i < PC_SAVE_FILE_SIZE; i++) {
#else
                    sdc = (unsigned char*)sd;
                    for (i = 0; i < (int)sizeof(ccSaveData); i++) {
#endif
                        sum0 += sdc[i];
                    }

                    sum1 = info->sum;
                    if (sum1 == sum0) {
                        *saveData = *sd;
                        result = 0x2017;
                    }
                    else {
                        result = 0x203F;
                    }
                }

                ccFree(sd);
#ifdef PC_PORT
                ccFree(pcFile);
#endif
                if (game) {
                    game->gameCntStop = 0;
                }
                break;
            case 9:
                proccess = 1;
                if (game) {
                    game->gameCntStop = 1;
                }

                if (port == 0) {
                    result = 0x10013;
                }
                else {
                    result = 0x10014;
                }

                sd = (ccSaveData*)ccMalloc(sizeof(ccSaveData));
                vol = volumeNum - 1;
                if (vol <= 0 || vol > 3) {
                    vol = 1;
                }

#ifdef PC_PORT
                pcFile = (unsigned char*)ccMalloc(PC_SAVE_FILE_SIZE);
                ret = ccMc->DataRead(port, 0, fileNum, pcFile, PC_SAVE_FILE_SIZE, vol);
                PC_SaveDataUnpack(sd, pcFile);
#else
                ret = ccMc->DataRead(port, 0, fileNum, sd, sizeof(ccSaveData), vol);
#endif
                if (ret == 5) {
                    result = 0x2018;
                }
                else {
                    unsigned short sum0;
                    unsigned short sum1;
                    unsigned char* sdc;
                    int im;
                    int i;

                    im = 0; // UNUSED: for DWARF
                    info = saveSys->GetInfoPrev(fileNum);
                    sum0 = 0;
#ifdef PC_PORT
                    sdc = pcFile;
                    for (i = 0; i < PC_SAVE_FILE_SIZE; i++) {
#else
                    sdc = (unsigned char*)sd;
                    for (i = 0; i < (int)sizeof(ccSaveData); i++) {
#endif
                        sum0 += sdc[i];
                    }

                    sum1 = info->sum;
                    if (sum1 == sum0) {
                        *saveData = *sd;
                        result = 0x2017;
                    }
                    else {
                        result = 0x203F;
                    }
                }

                ccFree(sd);
#ifdef PC_PORT
                ccFree(pcFile);
#endif
                if (game) {
                    game->gameCntStop = 0;
                }
                break;
            case 11:
                proccess = 1;
                info = saveSys->GetInfo(fileNum);
                if (info->status) {
                    if (info->clearFlag < volumeNum || info->clearFlag == saveData->clearFlag) {
                        result = 0x801F;
                    }
                    else {
                        switch (volumeNum) {
                        case 1:
                            result = 0x102A;
                            break;
                        case 2:
                            result = 0x102C;
                            break;
                        case 3:
                            result = 0x102E;
                            break;
                        case 4:
                            result = 0x1030;
                            break;
                        }
                    }
                }
                else {
                    result = 0x801E;
                }
                break;
            case 12:
            case 13: {
                unsigned short sum0;
                unsigned short sum1;
                unsigned char* sdc;
                int im;
                int i;

                sum1 = im = 0; // UNUSED: for DWARF
                proccess = 1;
                if (game) {
                    game->gameCntStop = 1;
                }

                if (port == 0) {
                    result = 0x1001A;
                }
                else {
                    result = 0x1001B;
                }

                sum0 = 0;
#ifdef PC_PORT
                pcFile = (unsigned char*)ccMalloc(PC_SAVE_FILE_SIZE);
                PC_SaveDataPack(saveData, pcFile);
                sum0 = PC_SaveDataSum(pcFile);
                (void)sdc;
#else
                sdc = (unsigned char*)saveData;
                for (i = 0; i < (int)sizeof(ccSaveData); i++) {
                    sum0 += sdc[i];
                }
#endif

                info = saveSys->GetInfo(fileNum);
                info->status = 1;
                info->level = saveData->spcParam[0].base.level;
                strcpy(info->name, saveData->spcParam[0].base.name);
                info->playtime = saveData->playTime;
                info->clearFlag = saveData->clearFlag;
                info->parodyFlag = saveData->parodyFlag;
                info->sum = sum0;
                info = saveSys->GetInfo(0);
                if (ccMc->SaveSys(port, 0, info, sizeof(infoTemp)) == 6) {
                    result = 0x201D;
                }
#ifdef PC_PORT
                else if (ccMc->DataWrite(port, 0, fileNum, pcFile, PC_SAVE_FILE_SIZE) == 6) {
#else
                else if (ccMc->DataWrite(port, 0, fileNum, saveData, sizeof(ccSaveData)) == 6) {
#endif
                    result = 0x201D;
                }
                else {
                    result = 0x101C;
                }
#ifdef PC_PORT
                ccFree(pcFile);
#endif

                if (game) {
                    game->gameCntStop = 0;
                }
                break;
            }
            case 14:
                proccess = 1;
                if (ccMc->Format(port, 0) == 8) {
                    result = 0x2023;
                }
                else {
                    result = 0x1022;
                }
                break;
            case 15: {
                int mkdirres;

                proccess = 1;
                mkdirres = ccMc->MakeDir(port, 0);
                if (mkdirres == 9 || mkdirres == 6) {
                    result = 0x2027;
                    break;
                }

                InitInfo();
                info = saveSys->GetInfo(0);
                if (ccMc->SaveSys(port, 0, info, sizeof(infoTemp)) == 5) {
                    result = 0x2027;
                }
                else {
                    result = 0x1026;
                }
                break;
            }
            }
        }
    }
}

void ccSaveSys::NextProccess(int sel)
{
    switch (result & 0xFFF) {
    case 0x5:
    case 0x6:
    case 0x7:
    case 0x18:
    case 0x1D:
    case 0x23:
    case 0x27:
    case 0x3A:
    case 0x3B:
    case 0x3C:
    case 0x3D:
    case 0x3E:
    case 0x3F:
        result = 0;
        proccess = 1;
        return;
    case 0x8:
        result = 0x2009;
        proccess = 1;
        return;
    case 0x9:
        result = 0;
        proccess = 1;
        return;
    case 0xA:
        result = 0x800B;
        proccess = 1;
        return;
    case 0xB:
        if (sel == 0) {
            result = 0;
            proccess = 1;
            return;
        }

        if (port == 0) {
            result = 0x10020;
        }
        else {
            result = 0x10021;
        }

        proccess = 0xE;
        return;
    case 0x22:
        result = 2;
        proccess = 1;
        return;
    case 0x32:
        result = 0x8033;
        proccess = 1;
        return;
    case 0x34:
        result = 0x8035;
        proccess = 1;
        return;
    case 0x36:
        result = 0x8037;
        proccess = 1;
        return;
    case 0x38:
        result = 0x8039;
        proccess = 1;
        return;
    case 0x33:
    case 0x35:
    case 0x37:
    case 0x39:
        if (sel == 0) {
            result = 0;
            proccess = 1;
            return;
        }

        if (port == 0) {
            result = 0x10024;
        }
        else {
            result = 0x10025;
        }

        proccess = 0xF;
        return;
    case 0x26:
        result = 2;
        proccess = 1;
        return;
    case 0x1E:
        if (sel == 0) {
            result = 1;
            proccess = 1;
            return;
        }

        result = 4;
        proccess = 0xC;
        return;
    case 0x1F:
        if (sel == 0) {
            result = 1;
            proccess = 1;
            return;
        }

        result = 4;
        proccess = 0xD;
        return;
    case 0x11:
        if (sel == 0) {
            result = 1;
            proccess = 1;
            return;
        }

        result = 4;
        proccess = 8;
        return;
    case 0x12:
        if (sel == 0) {
            result = 1;
            proccess = 1;
            return;
        }

        result = 4;
        proccess = 9;
        return;
    case 0x28:
    case 0x29:
        if (sel == 0) {
            // FAKEMATCH
            sel = 0;
            return;
        }

        result = 1;
        proccess = 1;
        return;
    case 0x2A:
        result = 0x802B;
        proccess = 1;
        return;
    case 0x2C:
        result = 0x802D;
        proccess = 1;
        return;
    case 0x2E:
        result = 0x802F;
        proccess = 1;
        return;
    case 0x30:
        result = 0x8031;
        proccess = 1;
        return;
    case 0x2B:
    case 0x2D:
    case 0x2F:
    case 0x31:
        if (sel == 0) {
            result = 1;
            proccess = 1;
            return;
        }

        result = 4;
        proccess = 0xD;
        return;
    default:
        result = 1;
        return;
    }
}

char* ccSaveSys::GetMessage(int pn)
{
    char* str;

    str = saveSysMsg[pn & 0xFFF];
    return str;
}

ccSaveData::ccSaveData()
{
    char* sdc;
    int i;

    sdc = (char*)this;
    for (i = 0; i < sizeof(ccSaveData); i++) {
        sdc[i] = 0;
    }

    Init(0);
}

ccSaveData::~ccSaveData()
{
}

#ifdef PC_PORT
// Until mother.cpp allocates it, the PS2 reads and writes saveData's fields through the
// null pointer, landing in low memory. PC ports give it zeroed scratch storage instead.
static char pcBootSaveData[sizeof(ccSaveData)] __attribute__((aligned(16)));
ccSaveData* saveData = (ccSaveData*)pcBootSaveData;
#else
ccSaveData* saveData;
#endif

#ifdef PC_PORT
// The save file's layout (the PS2's): everything before spcParam and after it is the same bytes
// as the struct; each ccSpcParam's base starts with two pointers and ends with one (4 bytes each
// in the file), and the rest of it matches.
namespace {
const int kFileSpcParam = 0x7488; // spcParam[18], 0xDC each in the file
const int kFileSpcSize = 0xDC;
const int kFileBaseSize = 0x24; // ccCharBaseParam in the file
const int kFileTail = kFileSpcParam + 18 * kFileSpcSize; // playTime onwards
const int kBaseScalars = 0x24 - 0x08 - 4; // type .. width, between the pointers
typedef char check_head[__builtin_offsetof(ccSaveData, spcParam) == kFileSpcParam ? 1 : -1];
typedef char check_tail[sizeof(ccSaveData) - __builtin_offsetof(ccSaveData, playTime) == PC_SAVE_FILE_SIZE - kFileTail ? 1 : -1];
typedef char check_scalars[__builtin_offsetof(ccCharBaseParam, msg) - __builtin_offsetof(ccCharBaseParam, type) == kBaseScalars ? 1 : -1];
typedef char check_rest[sizeof(ccSpcParam) - __builtin_offsetof(ccSpcParam, maxHP) == kFileSpcSize - kFileBaseSize ? 1 : -1];
}

void PC_SaveDataPack(const ccSaveData* sd, unsigned char* file)
{
    const unsigned char* src = (const unsigned char*)sd;
    memcpy(file, src, kFileSpcParam);
    for (int i = 0; i < 18; i++) {
        const ccSpcParam* p = &sd->spcParam[i];
        unsigned char* d = file + kFileSpcParam + i * kFileSpcSize;
        memset(d, 0, 8); // name, ccsname: the game sets them again on load (LoadGame)
        memcpy(d + 8, &p->base.type, kBaseScalars);
        memset(d + 0x20, 0, 4); // msg
        memcpy(d + kFileBaseSize, &p->maxHP, kFileSpcSize - kFileBaseSize);
    }
    memcpy(file + kFileTail, &sd->playTime, PC_SAVE_FILE_SIZE - kFileTail);
}

void PC_SaveDataUnpack(ccSaveData* sd, const unsigned char* file)
{
    unsigned char* dst = (unsigned char*)sd;
    memcpy(dst, file, kFileSpcParam);
    for (int i = 0; i < 18; i++) {
        ccSpcParam* p = &sd->spcParam[i];
        const unsigned char* s = file + kFileSpcParam + i * kFileSpcSize;
        p->base.name = 0; // (the PS2's addresses: LoadGame points them at the port's names)
        p->base.ccsname = 0;
        p->base.msg = 0;
        memcpy(&p->base.type, s + 8, kBaseScalars);
        memcpy(&p->maxHP, s + kFileBaseSize, kFileSpcSize - kFileBaseSize);
    }
    memcpy(&sd->playTime, file + kFileTail, PC_SAVE_FILE_SIZE - kFileTail);
}

unsigned short PC_SaveDataSum(const unsigned char* file)
{
    unsigned short sum = 0;
    for (int i = 0; i < PC_SAVE_FILE_SIZE; i++) {
        sum += file[i];
    }
    return sum;
}
#endif

static char ccsNameList[18][32];
static char spcNameList[17][24];

void ccSaveData::Init(int flag)
{
    int i;
    int j;
    ccItemList* il;
    short* sl;
    GROWTH_PARAM* g;

    plRealName[0] = 0;
    il = plItemList;
    for (j = 0; j < 99; il++, j++) {
        il->id = -1;
        il->category = -1;
        il->num = 0;
    }

    for (j = 0; j < 320; j++) {
        impItemList[j] = 0;
    }

    for (i = 0; i < 18; i++) {
        il = itemList[i];
        for (j = 0; j < 40; il++, j++) {
            il->id = -1;
            il->category = -1;
            il->num = 0;
        }

        sl = skillList[i];
        for (j = 0; j < 20; sl++, j++) {
            *sl = -1;
        }
    }

    partyMemberFlag = 0;
    partyMemberCall = 0x3FFFE;
    partyMemberExp = 0;
    partyMemberSave = 0;
    townMoveFlag = 1;
    lastTown = 0;
    assignPADaction = 0x40;
    assignPADpersonal = 0x10;
    assignPADchat = 0x80;
    assignPADoption = 0x800;
    assignPADmap = 0x100;
    assignPADok = 0x40;
    assignPADcancel = 0x20;
    assignPADcamIn = 8;
    assignPADcamOut = 2;
    assignPADcamReset = 4;
    assignPADcamMode = 1;
    newGameFlag = 0;
    if (!flag) {
        camType = 0;
        vibration = 1;
        voice = 1;
        screenX = 0;
        screenY = 0;
        mainVol = ccSnd->GetMainVol();
        seVol = SeVolOf(ccSnd);
        bgmVol = BgmVolOf(ccSnd);
        output = ccSnd->GetOutputMode();
        drainDemo = 1;
    }

    playTime = 0;
    clearFlag = 0;
    parodyFlag = 0;
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 5; j++) {
            gateList[i][j] = 0;
            gateListMark[i][j] = 0;
        }
    }

    for (i = 0; i < 5; i++) {
        for (j = 0; j < 64; j++) {
            gateOrderList[i][j] = -1;
        }
    }

    for (i = 0; i < 5; i++) {
        for (j = 0; j < 20; j++) {
            gateRecord[i][j] = -1;
        }
    }

    for (i = 0; i < 15; i++) {
        wordList[i] = 0;
    }

    for (i = 0; i < 512; i++) {
        eventFlag[i] = 0;
    }

    for (i = 0; i < 80; i++) {
        eventStatus[i] = 0;
    }

    for (i = 0; i < 160; i++) {
        for (j = 0; j < 6; j++) {
            eventEntry[i][j] = -1;
        }
    }

    dtWallpaper = ORIGINAL_WALL_1;
    for (i = 0; i < 3; i++) {
        dtWallpaperList[i] = 0;
    }

    dtBgm = MAX_WAVE_NUM;
    for (i = 0; i < 3; i++) {
        dtBgmList[i] = 0;
    }

    for (i = 0; i < 5; i++) {
        dtStrList[i] = 0;
    }

    for (i = 0; i < 512; i++) {
        mailList[i] = 0;
        mailOrderList[i] = -1;
    }

    for (i = 0; i < 128; i++) {
        webnewsList[i] = 0;
    }

    for (i = 0; i < 128; i++) {
        for (j = 0; j < 48; j++) {
            bbsList[i][j] = 0;
        }
    }

    fountainNum = 0;
    for (i = 0; i < 100; i++) {
        fountainRecord[i] = -1;
    }

    for (i = 0; i < 32; i++) {
        areaBan[i][0] = -1;
        areaBan[i][1] = -1;
        areaBan[i][2] = -1;
        areaBan[i][3] = -1;
    }

    // Retail clears 32 entries; only five declared
#ifdef PC_PORT
    // The same 128 bytes, the save fields after the five included (which are set next anyway), as
    // the save's bytes rather than past the array's end.
    for (i = 0; i < 32 * (int)sizeof(int); i++) {
        ((char*)protectArea)[i] = 0;
    }
#else
    for (i = 0; i < 32; i++) {
        protectArea[i] = 0;
    }
#endif

    erosion = 0;
    crisis = 0;
    tactics = 7;
    plcol = 0;
    for (i = 0; i < 5; i++) {
        g = &growth[i];
        g->level = 0;
        g->size = 0;
        g->smell = 0;
        g->crooked = 0;
        g->cruel = 0;
        g->iq = 0;
        g->pure = 0;
        g->type[2] = 0;
        g->type[1] = 0;
        g->type[0] = 0;
        g->foodNum = -1;
    }

    for (i = 0; i < 18; i++) {
        talkNum[i] = 0;
    }

    timeIdolRank = -1;
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 2; j++) {
            strcpy(timeIdolRankStr[i][j], timeIdolRankDefStr[i * 2 + j]);
        }
    }

    for (i = 0; i < 8; i++) {
        hyProccess[i][0] = 0;
        hyProccess[i][1] = 0;
        hyProccess[i][2] = 0;
        hyProccess[i][3] = 0;
    }

    hyItem = 0;
    drainCount = 0;
    drainEvolution = 0;
    areaCount = 0;
    circleCount = 0;
    circleCompleteFieldCount = 0;
    circleCompleteDungeonCount = 0;
    for (i = 0; i < 77; i++) {
        pcTradeCount[i] = -1;
    }

    for (i = 0; i < 313; i++) {
        enemyKillCount[i] = 0;
        enemyKillArea[i][0] = -1;
        enemyKillArea[i][1] = -1;
        enemyKillArea[i][2] = -1;
        enemyKillArea[i][3] = -1;
    }

    for (i = 0; i < 17; i++) {
        partyTime[i] = 0;
    }

    for (i = 0; i < 17; i++) {
        spcPresent[i] = 0;
    }

    itemBoxCount = 0;
    itemObjCount = 0;
    symbolCount = 0;
    for (i = 0; i < 20; i++) {
        pucciFoodCount[i] = 0;
    }

    itemIdolCount = 0;
    fountainCount[0] = 0;
    fountainCount[1] = 0;
    for (i = 0; i < 9; i++) {
        inuCount[i] = 0;
    }

    mapMode[0] = 0;
    mapMode[1] = 0;
    mapMode[2] = 0;
    if (!flag) {
        strWinMode = 1;
    }

    cameraMode = 3;
}

void ccSaveData::NewGame(int f)
{
    int i;
    int j;
    ccSpcParamData* s;
    ccSpcParam* d;
    ccCharBaseParam* base;
    char* nl;

    for (i = 0; i < 18; i++) {
        s = &charTbl[i];
        d = &spcParam[i];
        d->base.name = s->base.name;
        d->base.ccsname = s->base.ccsname;
        d->base.type = s->base.type;
        d->base.id = s->base.id;
        d->base.level = s->base.level;
        d->base.exp = s->base.exp;
        d->base.gold = s->base.gold;
        d->base.height = s->base.height;
        d->base.width = s->base.width;
        d->base.msg = s->base.msg;
        d->maxHP = s->maxHP;
        d->maxSP = s->maxSP;
        d->elm = s->elm;
        d->equipment = s->equipment;
        d->velocity = s->velocity;
        d->job = s->job;
        d->friendship = s->friendship;
        base = &d->base;
        if (i == 0) {
            nl = plName;
        }
        else {
            nl = spcNameList[i - 1];
        }

        if (base->name) {
            for (j = 0; j < 20; j++) {
                if (!(nl[j] = base->name[j])) {
                    break;
                }
            }
        }
        else {
            nl[0] = 0;
        }

        base->name = nl;
        nl = ccsNameList[i];
        if (s->base.ccsname) {
            for (j = 0; j < 32; j++) {
                if (!(nl[j] = base->ccsname[j])) {
                    break;
                }
            }
        }
        else {
            nl[0] = 0;
        }

        base->ccsname = nl;
        if (!f && !i && parodyFlag) {
            switch (volumeNum) {
            default:
                base->level = 20;
                break;
            case 2:
                base->level = 50;
                break;
            case 3:
                base->level = 70;
                break;
            case 4:
                base->level = 90;
                break;
            }
        }
    }

    ccResetPlayTime();
    SetDefaultWord();
    InitTradeItem();
    setCameraCtrlType(camType);
    ccPad::actuaterSw = vibration;
    ccSys->SetDisplayOffset(screenX, screenY);
    SetSoundEnv();
}

void ccSaveData::LoadGame()
{
    int i;
    ccCharBaseParam* base;
    ccSpcParamData* s;
    char* nl;
    int j;

    for (i = 0; i < 18; i++) {
        base = &spcParam[i].base;
        if (i == 0) {
            base->name = plName;
        }
        else {
            base->name = spcNameList[i - 1];
        }

        s = &charTbl[i];
        nl = ccsNameList[i];
        if (s->base.ccsname) {
            for (j = 0; j < 32; j++) {
                if (!(nl[j] = s->base.ccsname[j])) {
                    break;
                }
            }
        }
        else {
            nl[0] = 0;
        }

        base->ccsname = nl;
        spcParam[i].velocity = s->velocity;
    }

    SetDefaultWord();
    setCameraCtrlType(camType);
    ccPad::actuaterSw = vibration;
    ccSys->SetDisplayOffset(screenX, screenY);
    SetSoundEnv();
}

void ccSaveData::ConvGame()
{
    int i;
    int j;
    ccSpcParamData* s;
    ccSpcParam* d;
    ccItemList* il;
    short* sl;

    for (i = 1; i < 18; i++) {
        if (!(partyMemberFlag & (1 << i))) {
            s = &charTbl[i];
            d = &spcParam[i];
            d->base.name = s->base.name;
            d->base.ccsname = s->base.ccsname;
            d->base.type = s->base.type;
            d->base.id = s->base.id;
            d->base.level = s->base.level;
            d->base.exp = s->base.exp;
            d->base.gold = s->base.gold;
            d->base.height = s->base.height;
            d->base.width = s->base.width;
            d->base.msg = s->base.msg;
            d->maxHP = s->maxHP;
            d->maxSP = s->maxSP;
            d->elm = s->elm;
            d->equipment = s->equipment;
            d->velocity = s->velocity;
            d->job = s->job;
            d->friendship = s->friendship;
            il = itemList[i];
            for (j = 0; j < 40; il++, j++) {
                il->id = -1;
                il->category = -1;
                il->num = 0;
            }

            sl = skillList[i];
            for (j = 0; j < 20; sl++, j++) {
                *sl = -1;
            }
        }
    }

    LoadGame();
    saveData->InitTradeItem();
    newGameFlag = 2;
}

void ccSaveData::SetDefaultWord()
{
    if (volumeNum > 0) {
        wordList[3] |= 0x100000;
        wordList[3] |= 0x200000;
        wordList[3] |= 0x400000;
        wordList[3] |= 0x800000;
        wordList[3] |= 0x01000000;
        wordList[3] |= 0x02000000;
        wordList[3] |= 0x04000000;
        wordList[3] |= 0x08000000;
        wordList[3] |= 0x10000000;
        wordList[3] |= 0x20000000;
        wordList[3] |= 0x40000000;
        wordList[3] |= 0x80000000;
        wordList[4] |= 1;
        wordList[4] |= 2;
        wordList[4] |= 8;
        wordList[4] |= 0x10;
        wordList[4] |= 0x20;
        wordList[4] |= 0x40;
        wordList[4] |= 0x80;
        wordList[4] |= 0x100;
        wordList[4] |= 0x200;
        wordList[4] |= 0x400;
        wordList[4] |= 0x800;
        wordList[4] |= 0x1000;
        wordList[4] |= 0x2000;
        wordList[4] |= 0x4000;
        wordList[4] |= 0x8000;
        wordList[4] |= 0x10000;
        wordList[4] |= 0x40000;
        wordList[4] |= 0x80000;
        wordList[4] |= 0x100000;
    }

    if (volumeNum >= 2) {
        wordList[3] |= 0x800000;
        wordList[4] |= 0x200;
        wordList[4] |= 0x200000;
        wordList[5] |= 2;
        wordList[5] |= 4;
        wordList[5] |= 8;
        wordList[5] |= 0x10;
        wordList[5] |= 0x20;
        wordList[5] |= 0x40;
        wordList[5] |= 0x80;
        wordList[5] |= 0x100;
        wordList[5] |= 0x200;
        wordList[5] |= 0x400;
        wordList[5] |= 0x800;
        wordList[5] |= 0x1000;
        wordList[5] |= 0x10000;
        wordList[5] |= 0x20000;
        wordList[5] |= 0x40000;
        wordList[5] |= 0x80000;
        wordList[5] |= 0x100000;
        wordList[5] |= 0x200000;
        wordList[5] |= 0x400000;
        wordList[5] |= 0x800000;
        wordList[5] |= 0x01000000;
        wordList[5] |= 0x02000000;
        wordList[5] |= 0x04000000;
        wordList[5] |= 0x08000000;
        wordList[5] |= 0x10000000;
        wordList[5] |= 0x80000000;
        wordList[6] |= 1;
        wordList[6] |= 2;
        wordList[6] |= 4;
        wordList[6] |= 8;
        wordList[6] |= 0x10;
        wordList[6] |= 0x20;
        wordList[6] |= 0x40;
        wordList[6] |= 0x80;
    }

    if (volumeNum >= 3) {
        wordList[5] |= 4;
        wordList[5] |= 0x40000000;
        wordList[6] |= 0x2000;
        wordList[6] |= 0x4000;
        wordList[6] |= 0x8000;
        wordList[6] |= 0x10000;
        wordList[6] |= 0x20000;
        wordList[6] |= 0x40000;
        wordList[6] |= 0x80000;
        wordList[6] |= 0x100000;
        wordList[6] |= 0x200000;
        wordList[6] |= 0x400000;
        wordList[6] |= 0x800000;
        wordList[6] |= 0x01000000;
        wordList[6] |= 0x02000000;
        wordList[6] |= 0x04000000;
        wordList[6] |= 0x08000000;
        wordList[6] |= 0x20000000;
        wordList[6] |= 0x40000000;
        wordList[6] |= 0x80000000;
        wordList[7] |= 1;
        wordList[7] |= 2;
        wordList[7] |= 4;
        wordList[7] |= 8;
        wordList[7] |= 0x10;
        wordList[7] |= 0x20;
        wordList[7] |= 0x40;
        wordList[7] |= 0x80;
        wordList[7] |= 0x100;
        wordList[7] |= 0x1000;
        wordList[7] |= 0x2000;
        wordList[7] |= 0x4000;
        wordList[7] |= 0x8000;
        wordList[7] |= 0x10000;
        wordList[7] |= 0x20000;
        wordList[7] |= 0x40000;
        wordList[7] |= 0x80000;
    }

    if (volumeNum >= 4) {
        wordList[1] |= 0x10000;
        wordList[6] |= 0x40000000;
        wordList[7] |= 0x04000000;
        wordList[7] |= 0x08000000;
        wordList[7] |= 0x10000000;
        wordList[7] |= 0x20000000;
        wordList[7] |= 0x40000000;
        wordList[7] |= 0x80000000;
        wordList[8] |= 1;
        wordList[8] |= 2;
        wordList[8] |= 4;
        wordList[8] |= 8;
        wordList[8] |= 0x10;
        wordList[8] |= 0x20;
        wordList[8] |= 0x40;
        wordList[8] |= 0x80;
        wordList[8] |= 0x400;
        wordList[8] |= 0x800;
        wordList[8] |= 0x1000;
        wordList[8] |= 0x2000;
        wordList[8] |= 0x4000;
        wordList[8] |= 0x8000;
        wordList[8] |= 0x10000;
        wordList[8] |= 0x20000;
        wordList[8] |= 0x40000;
        wordList[8] |= 0x80000;
        wordList[8] |= 0x100000;
        wordList[8] |= 0x200000;
        wordList[8] |= 0x02000000;
        wordList[8] |= 0x04000000;
        wordList[8] |= 0x08000000;
        wordList[8] |= 0x10000000;
        wordList[8] |= 0x20000000;
        wordList[8] |= 0x40000000;
        wordList[8] |= 0x80000000;
        wordList[9] |= 1;
        wordList[9] |= 2;
        wordList[9] |= 4;
        wordList[9] |= 8;
        wordList[9] |= 0x10;
        wordList[9] |= 0x20;
        wordList[9] |= 0x40;
        wordList[9] |= 0x80;
    }
}

void ccSaveData::InitSpcParam()
{
    int i;
    int j;
    ccItemList* il1;
    ccSpcParam* spc;
    ccItemList* il;

    if (newGameFlag == 0 || newGameFlag == 2) {
        for (i = 1; i < 18; i++) {
            if (newGameFlag == 0 || !(partyMemberFlag & (1 << i))) {
                ChangeEquipment(i, ccGetJobWeaponCategory(spcParam[i].job), -1);
                ChangeEquipment(i, 6, -1);
                ChangeEquipment(i, 7, -1);
                ChangeEquipment(i, 8, -1);
                ChangeEquipment(i, 9, -1);
                il1 = spcDefaultItemList[i];
                for (j = 0; j < 10; il1++, j++) {
                    if (il1->category >= 0) {
                        AddItem(i, il1->category, il1->id, il1->num);
                    }
                }
            }
        }
    }

    if (newGameFlag == 0) {
        spc = &spcParam[0];
        ChangeEquipment(0, ccGetJobWeaponCategory(spc->job), -1);
        ChangeEquipment(0, 6, -1);
        ChangeEquipment(0, 7, -1);
        ChangeEquipment(0, 8, -1);
        ChangeEquipment(0, 9, -1);
        il = playerDefaultItemList;
        for (i = 0; i < 24; il++, i++) {
            AddItem(0, il->category, il->id, il->num);
        }

        il = playerDefaultImportantItemList;
        for (i = 0; i < 24; il++, i++) {
            AddItem(0, il->category, il->id, il->num);
        }

        if (parodyFlag) {
            switch (volumeNum) {
            default:
                spcParam[0].base.level = 1;
                ccSetLevelParam(&spcParam[0], 20);
                break;
            case 2:
                spcParam[0].base.level = 30;
                ccSetLevelParam(&spcParam[0], 50);
                break;
            case 3:
                spcParam[0].base.level = 50;
                ccSetLevelParam(&spcParam[0], 70);
                break;
            case 4:
                spcParam[0].base.level = 70;
                ccSetLevelParam(&spcParam[0], 90);
                break;
            }

            AddItem(0, 15, 0, 50);
            AddItem(0, 15, 1, 50);
            AddItem(0, 15, 2, 50);
            AddItem(0, 15, 3, 50);
            AddItem(0, 15, 4, 50);
            AddItem(0, 15, 5, 50);
            AddItem(0, 15, 6, 50);
            AddItem(0, 15, 7, 50);
            AddItem(0, 15, 8, 50);
            AddItem(0, 15, 9, 50);
            AddItem(0, 15, 10, 50);
            AddItem(0, 15, 11, 50);
        }
    }
}

void ccSaveData::SetSpcBaseMsg()
{
    int i;
    ccCharBaseParam* base;

    for (i = 1; i < 18; i++) {
        base = &spcParam[i].base;
        base->msg = spcMsgTbl[i];
    }
}

void ccSaveData::SetSpcItemTown()
{
    int i;

    for (i = 1; i < 18; i++) {
        if ((partyMemberFlag & (1 << i)) && (partyMemberCall & (1 << i))) {
            int j;
            ccItemList* il;
            ccItemList* il0;
            ccItemList* il1;
            ccSpcParam* spc;
            int mn;
            int dn;
            int vp;
            int vpn;

            il0 = itemList[i];
            il1 = spcDefaultItemList[i];
            spc = GetSpcParam(i);
            mn = 0;
            il = il0;
            for (j = 0; j < 40; il++, j++) {
                if (il->category >= 0) {
                    mn++;
                }
            }

            if (mn - 20 > 0) {
                for (dn = 0; mn - 20 > dn; dn++) {
                    int j;

                    vp = 9999999;
                    vpn = -1;
                    il = il0;
                    for (j = 0; j < 40; j++, il++) {
                        if (il->category >= 0 && !(il->category == 10 && il->id >= 0 && il->id <= 5) && !(il->category == 10 && il->id >= 18 && il->id <= 23)
                            && !(il->category == 13 && il->id == 1) && !(i == 1 && il->category == 14 && il->id == 10)) {
                            int vpr;

                            vpr = ccGetItemPrice(il->category, il->id);
                            if (vp >= vpr) {
                                vp = vpr;
                                vpn = j;
                            }
                        }
                    }

                    if (vpn < 0) {
                        break;
                    }

                    il = (ccItemList*)saveData->itemList[i] + vpn;
                    int pr;

                    pr = spc->base.gold + il->num * vp / 2;
                    if (pr > 9999999) {
                        pr = 9999999;
                    }

                    spc->base.gold = pr;
                    saveData->DelItem(i, il->category, il->id, il->num);
                }
            }

            for (j = 0; j < 10; il1++, j++) {
                if (il1->category >= 0) {
                    int pr;
                    int n;

                    pr = 0;
                    n = GetItemNum(i, il1->category, il1->id);
                    if (n < il1->num) {
                        pr = (il1->num - n) * ccGetItemPrice(il1->category, il1->id);
                        AddItem(i, il1->category, il1->id, il1->num - n);
                    }

                    pr = spc->base.gold - pr;
                    if (pr < 0) {
                        pr = 0;
                    }

                    spc->base.gold = pr;
                }
            }
        }
    }
}

void ccSaveData::InitTradeItem()
{
    for (int i = 1; i < 18; i++) {
        ccItemList* il;
        ccTradeList* tl;
        int j;

        il = spcTradeList[i - 1];
        tl = spcDefTradeList[i - 1];
        for (j = 0; j < 16; tl++, il++, j++) {
            *il = tl->lst;
        }
    }

    for (int i = 0; i < 48; i++) {
        ccItemList* il;
        ccTradeList* tl;
        int j;

        il = npcTradeList[i];
        tl = npcDefTradeList[i];
        for (j = 0; j < 16; tl++, il++, j++) {
            *il = tl->lst;
        }
    }

    for (int i = 0; i < 24; i++) {
        int j;

        for (j = 0; j < 3; j++) {
            // Retail tests list 0 for all three
            if (tpcTradeList[i][0][0].category >= 0) {
                tpcTradeListSW[i][j] = 1;
            }
            else {
                tpcTradeListSW[i][j] = 0;
            }
        }
    }
}

void ccSaveData::SetTradeItemTown()
{
    for (int i = 1; i < 18; i++) {
        ccItemList* il;
        ccTradeList* tl;
        int j;

        il = spcTradeList[i - 1];
        tl = spcDefTradeList[i - 1];
        for (j = 0; j < 16; tl++, il++, j++) {
            if (tl->sw) {
                *il = tl->lst;
            }
        }
    }

    for (int i = 0; i < 48; i++) {
        ccItemList* il;
        ccTradeList* tl;
        int j;

        il = npcTradeList[i];
        tl = npcDefTradeList[i];
        for (j = 0; j < 15; tl++, il++, j++) {
            if (tl->sw) {
                *il = tl->lst;
            }
        }

        if (rand() & 1) {
            int ca;
            int id;
            int im;
            short* fe;
            short* fe0;
            int j;

            ca = rand() % 10;
            id = 0;
            im = 0;
            fe = 0;
            fe0 = 0;
            switch (ca) {
            case 0:
                id = spcParam[0].equipment.weapon;
                fe = feTbl1;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 10];
                break;
            case 1:
                id = spcParam[0].equipment.weapon;
                fe = feTbl2;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 10];
                break;
            case 3:
                id = spcParam[0].equipment.weapon;
                fe = feTbl4;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 10];
                break;
            case 4:
                id = spcParam[0].equipment.weapon;
                fe = feTbl5;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 10];
                break;
            case 5:
                id = spcParam[0].equipment.weapon;
                fe = feTbl6;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 10];
                break;
            case 2:
                id = spcParam[0].equipment.weapon;
                fe = feTbl3;
                fe0 = feTbl1;
                im = f_limitTbl[game->server + 15];
                break;
            case 6:
                id = spcParam[0].equipment.head;
                fe = feTblH;
                fe0 = feTblH;
                im = f_limitTbl[game->server + 10];
                break;
            case 7:
                id = spcParam[0].equipment.body;
                fe = feTblA;
                fe0 = feTblA;
                im = f_limitTbl[game->server + 10];
                break;
            case 8:
                id = spcParam[0].equipment.arm;
                fe = feTblG;
                fe0 = feTblG;
                im = f_limitTbl[game->server + 10];
                break;
            case 9:
                id = spcParam[0].equipment.leg;
                fe = feTblB;
                fe0 = feTblB;
                im = f_limitTbl[game->server + 10];
                break;
            }

            if (im) {
                for (j = 0; j < im; j++) {
                    if (id == fe0[j]) {
                        j += rand() % 4 - 1;
                        if (j > im) {
                            j = im;
                        }
                        else if (j < 0) {
                            j = 0;
                        }

                        id = fe[j];
                        im = 0;
                        break;
                    }
                }

                if (im == 0) {
                    ccItemList* ilt;
                    int j;

                    im = 0;
                    ilt = npcTradeList[i];
                    for (j = 0; j < 15; ilt++, j++) {
                        if (ilt->category == ca && ilt->id == id) {
                            im++;
                            break;
                        }
                    }

                    if (!im) {
                        il->category = ca;
                        il->id = id;
                        il->num = 1;
                    }
                }
            }
        }
    }
}

int ccCheckSkillCount(ccEquipment* eq, int sn, ccSpcParam* d)
{
    ccEquipmentParam* eqp;
    int ret;
    int i;

    ret = 0;
    if (sn != -1) {
        eqp = ccGetEquipHeadParam(eq->head);
        for (i = 0; i < 3; i++) {
            if (eqp->skillID[i] == sn) {
                ret++;
            }
        }

        eqp = ccGetEquipBodyParam(eq->body);
        for (i = 0; i < 3; i++) {
            if (eqp->skillID[i] == sn) {
                ret++;
            }
        }

        eqp = ccGetEquipArmParam(eq->arm);
        for (i = 0; i < 3; i++) {
            if (eqp->skillID[i] == sn) {
                ret++;
            }
        }

        eqp = ccGetEquipLegParam(eq->leg);
        for (i = 0; i < 3; i++) {
            if (eqp->skillID[i] == sn) {
                ret++;
            }
        }

        switch (d->job) {
        case 0:
            eqp = ccGetEquipWeapon1Param(eq->weapon);
            break;
        case 1:
            eqp = ccGetEquipWeapon2Param(eq->weapon);
            break;
        case 2:
            eqp = ccGetEquipWeapon3Param(eq->weapon);
            break;
        case 3:
            eqp = ccGetEquipWeapon4Param(eq->weapon);
            break;
        case 4:
            eqp = ccGetEquipWeapon5Param(eq->weapon);
            break;
        case 5:
            eqp = ccGetEquipWeapon6Param(eq->weapon);
            break;
        default:
            eqp = 0;
            break;
        }

        if (eqp) {
            for (i = 0; i < 3; i++) {
                if (eqp->skillID[i] == sn) {
                    ret++;
                }
            }
        }
    }

    return ret;
}

int ccSaveData::GetEquipmentNum(int id, int type)
{
    ccSpcParam* d;
    ccEquipment* eq;

    d = &spcParam[id];
    eq = &d->equipment;
    return ccGetEquipmentNum(eq, type);
}

int ccGetEquipmentNum(ccEquipment* eq, int type)
{
    int e;

    e = -1;
    switch (type) {
    case 6:
        e = eq->head;
        break;
    case 7:
        e = eq->body;
        break;
    case 8:
        e = eq->arm;
        break;
    case 9:
        e = eq->leg;
        break;
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        e = eq->weapon;
        break;
    }

    return e;
}

void ccSaveData::ChangeEquipment(int id, int type, int e)
{
    ccSpcParam* d;
    ccEquipment* eq;

    d = &spcParam[id];
    eq = &d->equipment;
    ccChangeEquipment(eq, skillList[id], type, e, d);
}

void ccChangeEquipment(ccEquipment* eq, short* sl, int type, int e, ccSpcParam* d)
{
    ccEquipmentParam* eqp;
    int i;
    int j;
    short list[3];

    if (e != -1) {
        eqp = ccGetEquipParam(type, ccGetEquipmentNum(eq, type));
        for (i = 0; i < 3; i++) {
            if (ccCheckSkillCount(eq, eqp->skillID[i], d) < 2) {
                list[i] = eqp->skillID[i];
            }
            else {
                list[i] = -1;
            }
        }

        for (i = 0; i < 3; i++) {
            if (list[i] != -1) {
                for (j = 0; j < 20; j++) {
                    if (sl[j] == list[i]) {
                        sl[j] = -1;
                        break;
                    }
                }
            }
        }

        switch (type) {
        case 6:
            eq->head = e;
            break;
        case 7:
            eq->body = e;
            break;
        case 8:
            eq->arm = e;
            break;
        case 9:
            eq->leg = e;
            break;
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            eq->weapon = e;
            break;
        }
    }
    else {
        e = ccGetEquipmentNum(eq, type);
    }

    eqp = ccGetEquipParam(type, e);
    for (i = 0; i < 3; i++) {
        if (eqp->skillID[i] != -1) {
            ccAddSkill(sl, eqp->skillID[i]);
        }
    }

    if (eq->head == 60 && eq->body == 60 && eq->arm == 60 && eq->leg == 60) {
        ccAddSkill(sl, 291);
    }
    else if (eq->head == 61 && eq->body == 61 && eq->arm == 61 && eq->leg == 61) {
        ccAddSkill(sl, 292);
    }
    else if (eq->head == 62 && eq->body == 62 && eq->arm == 62 && eq->leg == 62) {
        ccAddSkill(sl, 293);
    }
    else if (eq->head == 63 && eq->body == 63 && eq->arm == 63 && eq->leg == 63) {
        ccAddSkill(sl, 294);
    }
    else {
        ccDelSkill(sl, 291);
        ccDelSkill(sl, 292);
        ccDelSkill(sl, 293);
        ccDelSkill(sl, 294);
    }

    if (eq->head == 68 && eq->body == 67 && eq->arm == 66 && eq->leg == 67 && eq->weapon == 8) {
        ccAddSkill(sl, 289);
    }
    else {
        ccDelSkill(sl, 289);
    }
}

void ccSaveData::AddSkill(int pid, int n)
{
    ccAddSkill(skillList[pid], n);
}

void ccAddSkill(short* sl, int n)
{
    short sls[20];
    int ix;

    if (n >= 2 && n < 6) {
        n = 2;
    }

    ix = -1;
    for (int i = 0; i < 20; i++) {
        if (n == sl[i]) {
            return;
        }

        if (ix < 0 && sl[i] == -1) {
            ix = i;
        }

        sls[i] = sl[i];
    }

    if (ix >= 0) {
        sl[ix] = n;
        sls[ix] = n;
    }

    for (int i = 0; i < 20; i++) {
        int j;

        n = 304;
        ix = -1;
        for (j = 0; j < 20; j++) {
            if (sls[j] >= 0 && sls[j] < n) {
                n = sls[j];
                ix = j;
            }
        }

        if (n == 304) {
            n = -1;
        }
        else {
            sls[ix] = -1;
        }

        sl[i] = n;
    }
}

void ccDelSkill(short* sl, int n)
{
    int i;

    for (i = 0; i < 20; i++) {
        if (n == sl[i]) {
            sl[i] = -1;
        }
    }
}

// Category, item ID
static short addItemCategoryTbl[15][2] = {
    { 10, 24 }, { 13, 3 }, { 11, 72 }, { 12, 34 }, { 14, 22 }, { 0, 82 }, { 1, 77 }, { 2, 97 },
    { 3, 75 },  { 4, 74 }, { 5, 76 },  { 6, 69 },  { 7, 68 },  { 8, 67 }, { 9, 68 },
};

void ccSaveData::AddItem(int pid, int ca, int iid, int n)
{
    ccItemList* il0;
    ccItemList* il1;
    ccItemList ils[40];

    if (pid == 0 && ca == 15) {
        n += impItemList[iid];
        if (n > 99) {
            n = 99;
        }

        impItemList[iid] = n;
    }
    else {
        il0 = itemList[pid];
        il1 = 0;
        for (int i = 0; i < 40; il0++, i++) {
            ils[i] = *il0;
            if (il0->id == iid && il0->category == ca) {
                il1 = &ils[i];
            }
            else if (!il1 && il0->id < 0) {
                il1 = &ils[i];
            }

            il0->category = -1;
            il0->id = -1;
            il0->num = 0;
        }

        if (il1) {
            int in;

            il1->id = iid;
            il1->category = ca;
            in = il1->num + n;
            if (in > 99) {
                in = 99;
            }

            il1->num = in;
        }

        il0 = itemList[pid];
        for (int c = 0; c < 15; c++) {
            ca = addItemCategoryTbl[c][0];
            for (int i = 0; i < 40; i++) {
                int ix;

                iid = addItemCategoryTbl[c][1];
                ix = -1;
                for (int j = 0; j < 40; j++) {
                    if (ca == ils[j].category && ils[j].id < iid) {
                        iid = ils[j].id;
                        n = ils[j].num;
                        ix = j;
                    }
                }

                if (ix < 0) {
                    break;
                }

                ils[ix].category = -1;
                ils[ix].id = -1;
                ils[ix].num = 0;
                for (int j = 0; j < 40; j++) {
                    if (il0[j].id < 0) {
                        il0[j].category = ca;
                        il0[j].id = iid;
                        il0[j].num = n;
                        break;
                    }
                }
            }
        }
    }
}

int ccSaveData::GetItemNum(int pid, int ca, int iid)
{
    int ret;
    ccItemList* il;
    int i;

    ret = 0;
    if (pid == 0 && ca == 15) {
        ret = impItemList[iid];
    }
    else {
        il = itemList[pid];
        for (i = 0; i < 40; il++, i++) {
            if (il->id == iid && il->category == ca) {
                ret = il->num;
                break;
            }
        }
    }

    return ret;
}

int ccSaveData::GetItemSlot(int pid)
{
    int ret;
    ccItemList* il;
    int i;

    ret = -1;
    il = itemList[pid];
    for (i = 0; i < 40; il++, i++) {
        if (il->id < 0 && il->category < 0) {
            ret = i;
            break;
        }
    }

    return ret;
}

int ccSaveData::GetPlItemSlot()
{
    int ret;
    ccItemList* il;
    int i;

    ret = -1;
    il = plItemList;
    for (i = 0; i < 99; il++, i++) {
        if (il->id < 0 && il->category < 0) {
            ret = i;
            break;
        }
    }

    return ret;
}

void ccSaveData::DelItem(int pid, int ca, int iid, int n)
{
    int n0;
    ccItemList* il;
    int i;

    if (pid == 0 && ca == 15) {
        n0 = impItemList[iid] - n;
        if (n0 < 0) {
            n0 = 0;
        }

        impItemList[iid] = n0;
    }
    else {
        il = itemList[pid];
        for (i = 0; i < 40; il++, i++) {
            if (il->id == iid && il->category == ca) {
                if (il->num > n) {
                    il->num -= n;
                }
                else {
                    il->id = -1;
                    il->category = -1;
                    il->num = 0;
                }
                break;
            }
        }
    }
}

void ccSaveData::AddPlItem(int ca, int iid, int n)
{
    ccItemList* il0;
    ccItemList* il1;
    ccItemList ils[99];

    il0 = plItemList;
    il1 = 0;
    for (int i = 0; i < 99; il0++, i++) {
        ils[i] = *il0;
        if (il0->id == iid && il0->category == ca) {
            il1 = &ils[i];
        }
        else if (!il1 && il0->id < 0) {
            il1 = &ils[i];
        }

        il0->category = -1;
        il0->id = -1;
        il0->num = 0;
    }

    if (il1) {
        il1->id = iid;
        il1->category = ca;
        il1->num += n;
        if (il1->num > 99) {
            il1->num = 99;
        }
    }

    il0 = plItemList;
    for (int c = 0; c < 15; c++) {
        ca = addItemCategoryTbl[c][0];
        for (int i = 0; i < 99; i++) {
            int ix;

            iid = addItemCategoryTbl[c][1];
            ix = -1;
            for (int j = 0; j < 99; j++) {
                if (ca == ils[j].category && ils[j].id < iid) {
                    iid = ils[j].id;
                    n = ils[j].num;
                    ix = j;
                }
            }

            if (ix < 0) {
                break;
            }

            ils[ix].category = -1;
            ils[ix].id = -1;
            ils[ix].num = 0;
            for (int j = 0; j < 99; j++) {
                if (il0[j].id < 0) {
                    il0[j].category = ca;
                    il0[j].id = iid;
                    il0[j].num = n;
                    break;
                }
            }
        }
    }
}

void ccSaveData::DelPlItem(int ca, int iid, int n)
{
    ccItemList* il;
    int i;

    il = plItemList;
    for (i = 0; i < 99; il++, i++) {
        if (il->id == iid && il->category == ca) {
            if (il->num > n) {
                il->num -= n;
            }
            else {
                il->id = -1;
                il->category = -1;
                il->num = 0;
            }
            break;
        }
    }
}

int ccSaveData::GetPlItemNum(int ca, int iid)
{
    int ret;
    ccItemList* il;
    int i;

    ret = 0;
    il = plItemList;
    for (i = 0; i < 99; il++, i++) {
        if (il->id == iid && il->category == ca) {
            ret = il->num;
            break;
        }
    }

    return ret;
}

void ccSaveData::AddFriendship(int sid, int num)
{
    int lim[5] = { 1000, 250, 500, 750, 1000 };
    ccSpcParam* d;

    d = &spcParam[sid];
    d->friendship += num;
    if (d->friendship < 0) {
        d->friendship = 0;
    }
    else if (d->friendship > lim[volumeNum]) {
        d->friendship = lim[volumeNum];
    }
}

void ccSaveData::DelSpcTradeList(int pid, int n)
{
    ccItemList* il;

    il = &spcTradeList[pid][n];
    il->category = -1;
    il->id = -1;
    il->num = 0;
}

void ccSaveData::DelNpcTradeList(int pid, int n)
{
    ccItemList* il;

    il = &npcTradeList[pid][n];
    il->category = -1;
    il->id = -1;
    il->num = 0;
}

void ccSaveData::CheckWriteBbs(int& t, int& m)
{
    int tn;
    int mn;

    t = -1;
    m = -1;
    for (tn = 0; tn < 128; tn++) {
        for (mn = 0; mn < 48; mn++) {
            if (bbsList[tn][mn] == 7) {
                t = tn;
                m = mn;
                return;
            }
        }
    }
}

int ccSaveData::CheckEventEntry(int num)
{
    int ret;
    int fn;

    ret = 0;
    fn = game->GetField();
    if (fn && fn < 161 && num / 32 < 6) {
        ret = eventEntry[fn - 1][num / 32] & (1 << (num % 32));
        if (ret) {
            ret = 1;
        }
    }

    return ret;
}

void ccSaveData::ClearEventEntry(int num)
{
    int fn;

    fn = game->GetField();
    if (fn && fn < 161 && num / 32 < 6) {
        eventEntry[fn - 1][num / 32] &= ~(1 << (num % 32));
    }
}

void ccSaveData::SetGateList(int t, int n)
{
    int i;

    gateList[t][n / 32] |= 1 << (n % 32);
    for (i = 0; i < 64; i++) {
        if (gateOrderList[t][i] == n) {
            gateOrderList[t][i] = -1;
        }
    }

    for (i = 63; i > 0; i--) {
        gateOrderList[t][i] = gateOrderList[t][i - 1];
    }

    gateOrderList[t][0] = n;
}

void ccSaveData::SetGateRecord(int t, int n)
{
    int i;

    for (i = 0; i < 20; i++) {
        if (gateRecord[t][i] == n) {
            return;
        }
    }

    for (i = 19; i > 0; i--) {
        gateRecord[t][i] = gateRecord[t][i - 1];
    }

    gateRecord[t][0] = n;
}

int ccSaveData::CheckFountain(int w)
{
    int ret;
    int i;

    w |= game->server << 29;
    ret = 0;
    for (i = 0; i < 100; i++) {
        if (fountainRecord[i] == w) {
            ret = 1;
            break;
        }
    }

    return ret;
}

void ccSaveData::SetFountain(int w)
{
    if (!CheckFountain(w)) {
        fountainRecord[fountainNum] = w | (game->GetServer() << 29);
        fountainNum++;
        if (fountainNum >= 100) {
            fountainNum = 0;
        }
    }
}

int ccSaveData::CheckAreaBan(int field, int dungeon, int floor, int block)
{
    int ret;
    int i;

    ret = 0;
    for (i = 0; i < 32; i++) {
        if (areaBan[i][0] == field && areaBan[i][1] == dungeon && areaBan[i][2] == floor && areaBan[i][3] == block) {
            ret = 1;
            break;
        }
    }

    return ret;
}

void ccSaveData::SetAreaBan(int field, int dungeon, int floor, int block)
{
    for (int i = 0; i < 32; i++) {
        if (areaBan[i][0] == field && areaBan[i][1] == dungeon && areaBan[i][2] == floor && areaBan[i][3] == block) {
            return;
        }
    }

    for (int i = 0; i < 32; i++) {
        if (areaBan[i][0] == -1 && areaBan[i][1] == -1 && areaBan[i][2] == -1 && areaBan[i][3] == -1) {
            areaBan[i][0] = field;
            areaBan[i][1] = dungeon;
            areaBan[i][2] = floor;
            areaBan[i][3] = block;
            break;
        }
    }
}

void ccSaveData::ClearAreaBan(int field, int dungeon, int floor, int block)
{
    int i;

    for (i = 0; i < 32; i++) {
        if (areaBan[i][0] == field && areaBan[i][1] == dungeon && areaBan[i][2] == floor && areaBan[i][3] == block) {
            areaBan[i][0] = -1;
            areaBan[i][1] = -1;
            areaBan[i][2] = -1;
            areaBan[i][3] = -1;
        }
    }
}

void ccSaveData::SetSoundEnv()
{
    ccSetMainVol(mainVol);
    ccSetBgmVol(bgmVol);
    ccSetSeVol(seVol);
    ccSetOutputMode(output);
}

int ccSaveData::CheckTradeCount(int charType, int id)
{
    int ret;

    ret = -1;
    if (charType & 4) {
        ret = pcTradeCount[id - 1];
    }
    else if (charType & 0x18) {
        if (id >= 30 && id < 66) {
            ret = pcTradeCount[id - 13];
        }
        else if (id >= 66 && id < 80) {
            ret = pcTradeCount[id - 13];
        }
    }

    return ret;
}

void ccSaveData::AddTradeCount(int charType, int id)
{
    int idn;

    idn = 0;
    if (charType & 4) {
        idn = id - 1;
    }
    else if (charType & 0x18) {
        if (id >= 30 && id < 66) {
            idn = id - 13;
        }
        else if (id >= 66 && id < 80) {
            idn = id - 13;
        }
    }

    pcTradeCount[idn]++;
    if (pcTradeCount[idn] > 99) {
        pcTradeCount[idn] = 99;
    }
}

void ccSaveData::AddLvErosion(int n, float f)
{
    int erosionTbl[16] = { 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 20 };

    if (n < -5) {
        n = -5;
    }
    else if (n > 10) {
        n = 10;
    }

    erosion += static_cast<short>(static_cast<int>(f * erosionTbl[static_cast<int>(n + 5)]));
    if (erosion > 100) {
        erosion = 100;
    }
}

void ccSaveData::SetTimeIdolRank(int r, char* n, char* t)
{
    int ro;
    int i;

    if (r < 0 || r > 4) {
        return;
    }

    ro = GetTimeIdolRank();
    if (r != ro) {
        if (ro < 0) {
            ro = 4;
        }

        timeIdolRank = r;
        for (i = ro; i > r; i--) {
            strcpy(timeIdolRankStr[i][0], timeIdolRankStr[i - 1][0]);
            strcpy(timeIdolRankStr[i][1], timeIdolRankStr[i - 1][1]);
        }
    }

    strcpy(timeIdolRankStr[r][0], n);
    strcpy(timeIdolRankStr[r][1], t);
}

int ccSaveData::CheckTimeIdolRankIn(int t)
{
    int ret;
    int i;
    char* strt;
    int h;
    int m;
    int s;
    int tt;

    ret = -1;
    for (i = 0; i < 5; i++) {
        strt = timeIdolRankStr[i][1];
        h = sjis2dec(strt);
        m = sjis2dec(strt + 3);
        s = sjis2dec(strt + 6);
        tt = h * 216000 + m * 3600 + s * 60;
        if (tt > t) {
            ret = i;
            break;
        }
    }

    return ret;
}

int ccSaveData::CheckMail(int num)
{
    int ret;

    ret = mailList[num];
    if (ret == 1) {
        mailList[num] = 2;
    }

    return ret;
}

void ccSaveData::NewMail(int num)
{
    for (int i = 0; i < 512; i++) {
        if (mailOrderList[i] == num) {
            return;
        }
    }

    mailList[num] = 1;
    for (int i = 0; i < 512; i++) {
        if (mailOrderList[i] < 0) {
            mailOrderList[i] = num;
            break;
        }
    }
}

void ccSaveData::ReadNewMail(int num)
{
    for (int i = 0; i < 512; i++) {
        if (mailOrderList[i] == num) {
            return;
        }
    }

    mailList[num] = 4;
    for (int i = 0; i < 512; i++) {
        if (mailOrderList[i] < 0) {
            mailOrderList[i] = num;
            break;
        }
    }
}

char* ccGetItemName(int category, int id)
{
    char* str;

    str = 0;
    switch (category) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
        str = ccGetEquipParam(category, id)->name;
        break;
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        str = ccGetItemParam((category << 16) + (id & 0xFFFF))->name;
        break;
    }

    return str;
}

char* ccGetItemName(ccItemList* il)
{
    return ccGetItemName(il->category, il->id);
}

char* ccGetItemComment(int category, int id)
{
    char* str;

    str = 0;
    switch (category) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
        str = ccGetEquipParam(category, id)->str;
        break;
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        str = ccGetItemParam((category << 16) + (id & 0xFFFF))->str;
        break;
    }

    return str;
}

int ccGetItemIcon(int category, int id)
{
    int ret;

    switch (category) {
    case 6:
        ret = 9;
        break;
    case 7:
        ret = 12;
        break;
    case 8:
        ret = 11;
        break;
    case 9:
        ret = 13;
        break;
    case 0:
        ret = 0;
        break;
    case 1:
        ret = 3;
        break;
    case 2:
        ret = 5;
        break;
    case 3:
        ret = 6;
        break;
    case 4:
        ret = 7;
        break;
    case 5:
        ret = 1;
        break;
    case 10:
        ret = 14;
        break;
    case 11:
        ret = 15;
        break;
    case 12:
        ret = 16;
        break;
    case 13:
        ret = 17;
        break;
    case 14:
        ret = 17;
        break;
    case 15:
        ret = 8;
        break;
    }

    return ret;
}

int ccGetItemIcon(ccItemList* il)
{
    return ccGetItemIcon(il->category, il->id);
}

int ccGetItemPrice(int category, int id)
{
    int r;

    r = 0;
    switch (category) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
        r = ccGetEquipParam(category, id)->price;
        break;
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        r = ccGetItemParam((category << 16) + (id & 0xFFFF))->price;
        break;
    }

    return r;
}

int ccGetItemPrice(ccItemList* il)
{
    return ccGetItemPrice(il->category, il->id);
}

int ccGetItemTradeRate(short* tbl, int category, int id)
{
    int ret;
    ccEquipmentParam* ep;

    ret = 10;
    switch (category) {
    case 10:
        ret = tbl[0];
        break;
    case 11:
        ret = tbl[1];
        break;
    case 12:
        ret = tbl[2];
        break;
    case 13:
        ret = tbl[3];
        break;
    case 14:
        ret = tbl[4];
        break;
    case 6:
    case 7:
    case 8:
    case 9:
        ep = ccGetEquipParam(category, id);
        if (ep) {
            switch (ep->level) {
            case 1:
                ret = tbl[5];
                break;
            case 2:
                ret = tbl[6];
                break;
            case 3:
                ret = tbl[7];
                break;
            }
        }
        break;
    case 0:
        ret = tbl[8];
        break;
    case 1:
        ret = tbl[9];
        break;
    case 2:
        ret = tbl[10];
        break;
    case 3:
        ret = tbl[11];
        break;
    case 4:
        ret = tbl[12];
        break;
    case 5:
        ret = tbl[13];
        break;
    }

    return ret;
}

int ccGetItemEditCode(int code)
{
    int hi;
    int low;
    ccItemParam* ip;
    ccEquipmentParam* ep;
    int ipn;

    hi = code >> 24;
    low = code & 0xFFFFFF;
    ip = 0;
    ep = 0;
    ipn = 0;
    switch (hi) {
    case 'R':
        hi = 10;
        ip = ccGetItemParam(10 << 16);
        ep = 0;
        ipn = 24;
        break;
    case 'D':
        hi = 11;
        ip = ccGetItemParam(11 << 16);
        ep = 0;
        ipn = 72;
        break;
    case 'U':
        hi = 12;
        ip = ccGetItemParam(12 << 16);
        ep = 0;
        ipn = 34;
        break;
    case 'X':
        hi = 13;
        ip = ccGetItemParam(13 << 16);
        ep = 0;
        ipn = 3;
        break;
    case 'T':
        hi = 14;
        ip = ccGetItemParam(14 << 16);
        ep = 0;
        ipn = 22;
        break;
    case 'E':
        hi = 15;
        ip = ccGetItemParam(15 << 16);
        ep = 0;
        ipn = 291;
        break;
    case 'G':
        hi = 8;
        ep = ccGetEquipParam(8 << 16);
        ipn = 67;
        break;
    case 'B':
        hi = 9;
        ep = ccGetEquipParam(9 << 16);
        ipn = 68;
        break;
    case 'H':
        hi = 6;
        ep = ccGetEquipParam(6 << 16);
        ipn = 69;
        break;
    case 'A':
        hi = 7;
        ep = ccGetEquipParam(7 << 16);
        ipn = 68;
        break;
    case '1':
        hi = 0;
        ep = ccGetEquipParam(0 << 16);
        ipn = 82;
        break;
    case '2':
        hi = 1;
        ep = ccGetEquipParam(1 << 16);
        ipn = 77;
        break;
    case '3':
        hi = 2;
        ep = ccGetEquipParam(2 << 16);
        ipn = 97;
        break;
    case '4':
        hi = 3;
        ep = ccGetEquipParam(3 << 16);
        ipn = 75;
        break;
    case '5':
        hi = 4;
        ep = ccGetEquipParam(4 << 16);
        ipn = 74;
        break;
    case '6':
        hi = 5;
        ep = ccGetEquipParam(5 << 16);
        ipn = 76;
        break;
    }

    if (ip) {
        for (int i = 0; i < ipn; ip++, i++) {
            if (ip->code == code) {
                low = i;
                break;
            }
        }
    }
    else if (ep) {
        for (int i = 0; i < ipn; ep++, i++) {
            if (ep->code == code) {
                low = i;
                break;
            }
        }
    }
    else {
        hi = 0;
        low = 0;
    }

    code = (hi << 16) | low;
    return code;
}
