// UI mods' data kept with a save (port/ps2/savedata.h)
enum { IMOQ_SAVEDATA_MAX = 0x10000 };
extern "C" int imoq_savedata_file(unsigned char* out, int max);
extern "C" void imoq_savedata_loaded(const unsigned char* data, int n);
#include "pc_loc.h"
#include "pc_exec_assets.h"
#include "source/voltables.h"
#include <vector>
#include "source/testhook.h"
#include <algorithm>
#include <iterator>
#include "source/constants.h"
#include "source/debugmode.h"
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
#include "source/equiptbl.h"
#include "source/itemtbl.h"
#include "source/pgrace.h"

void PC_AskNextVolume(int ask); // evmng.cpp
#include "imoq/text.h"
#include "../../../port/game/randomizer.h" // PC_Stock...: a randomizer's own entries

short f_limitTbl[20] = {
    5, 15, 26, 38, 51, 11, 21, 36, 52, 69, 9, 19, 30, 42, 55, 15, 25, 40, 56, 73,
};

// NUL-separated lines
static_assert(imoq::kSaveRequiredKb == 701, "update the KB figure in the memory card messages");
static const char* saveSysMsgNOCARD1 = "Memory card (8MB) (for\0PlayStation%E2) is not inserted\0in MEMORY CARD slot 1.\0\0";
static const char* saveSysMsgNOCARD2 = "Memory card (8MB) (for\0PlayStation%E2) is not inserted\0in MEMORY CARD slot 2.\0\0";
static const char* saveSysMsgTYPE = "This is not a memory card (8MB)\0(for PlayStation%E2).\0\0\0";
static const char* saveSysMsgMEMFULL = "There is not enough space on\0this memory card (8MB) (for\0PlayStation%E2).\0\0";
static const char* saveSysMsgMEMFULL2 = "To save this game, at least\0"
                                        "701KB is needed.\0\0\0";
static const char* saveSysMsgNOFORMAT = "This memory card (8MB) (for\0PlayStation%E2) is not formatted.\0\0\0";
static const char* saveSysMsgNOFORMAT2 = "Format this memory card (8MB)\0(for PlayStation%E2)?\0\0\0";
static const char* saveSysMsgSLOTSEL = "Select MEMORY CARD slot. \0\0\0\0";
static const char* saveSysMsgLOADSEL = "Select data to load.\0\0\0\0";
static const char* saveSysMsgLOAD = "Load this data?\0\0\0\0";
static const char* saveSysMsgLOADING1 = "Loading....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static const char* saveSysMsgLOADING2 = "Loading....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static const char* saveSysMsgLOADEND = "Data loaded.\0\0\0\0";
static const char* saveSysMsgLOADERR = "Load failed.\0\0\0\0";
static const char* saveSysMsgSAVESEL = "Select a place to save.\0\0\0\0";
static const char* saveSysMsgSAVE1 = "Saving....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static const char* saveSysMsgSAVE2 = "Saving....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static const char* saveSysMsgSAVEEND = "Data saved.\0\0\0\0";
static const char* saveSysMsgSAVEERR = "Save failed.\0\0\0\0";
static const char* saveSysMsgNEWWRITE = "Create new data?\0\0\0\0";
static const char* saveSysMsgOVERWRITE = "Data already exists.\0Overwrite data?\0\0\0";
static const char* saveSysMsgFORMAT1 = "Formatting....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static const char* saveSysMsgFORMAT2 = "Formatting....\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static const char* saveSysMsgFORMATEND = "Formatted memory card (8MB)\0(for PlayStation%E2).\0\0\0";
static const char* saveSysMsgFORMATERR = "Format failed.\0\0\0\0";
static const char* saveSysMsgMKDIR1 = "Creating save data.\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 1.\0";
static const char* saveSysMsgMKDIR2 = "Creating save data.\0Do not remove memory card\0(8MB) (for PlayStation%E2)\0in MEMORY CARD slot 2.\0";
static const char* saveSysMsgMKDIREND = "Save data created.\0\0\0\0";
static const char* saveSysMsgMKDIRERR = "Data creation failed.\0\0\0\0";
static const char* saveSysMsgClrDataOVERWRITE_10 =
    "Data about to be overwritten is\0#R.hack//INFECTION Clear Data#W.\0\0\0";
static const char* saveSysMsgClrDataOVERWRITE_11 = "Saving will result in loss of\0#R.hack//INFECTION Clear Data#W.\0Overwrite data?\0\0";
static const char* saveSysMsgClrDataOVERWRITE_20 = "Data about to be overwritten is\0#R.hack//MUTATION Clear Data#W.\0\0\0";
static const char* saveSysMsgClrDataOVERWRITE_21 = "Saving will result in loss of\0#R.hack//MUTATION Clear Data#W.\0Overwrite data?\0\0";
static const char* saveSysMsgClrDataOVERWRITE_30 = "Data about to be overwritten is\0#R.hack//OUTBREAK Clear Data#W.\0\0\0";
static const char* saveSysMsgClrDataOVERWRITE_31 = "Saving will result in loss of\0#R.hack//OUTBREAK Clear Data#W.\0Overwrite data?\0\0";
static const char* saveSysMsgClrDataOVERWRITE_40 = "Data about to be overwritten is\0#R.hack//QUARANTINE Clear Data#W.\0\0\0";
static const char* saveSysMsgClrDataOVERWRITE_41 = "Saving will result in loss of\0#R.hack//QUARANTINE Clear Data#W.\0Overwrite data?\0\0";
static const char* saveSysMsgNODIR = "There is no saved data for this\0game. Create new save data?\0\0\0";
static const char* saveSysMsgMissing = "No IMOQ save data was found.\0All four volumes share the same\0save data.\0\0";
static const char* saveSysMsgCreate = "Create new IMOQ save data?\0\0\0\0";
static const char* saveSysMsgNODIR_10_LD = "There is no .hack//INFECTION\0saved data.\0\0\0";
static const char* saveSysMsgNODIR_20_LD = "There is no .hack//MUTATION\0saved data.\0\0\0";
static const char* saveSysMsgNODIR_30_LD = "There is no .hack//OUTBREAK\0saved data.\0\0\0";
static const char* saveSysMsgDATA_BRK = "Data is corrupted.\0\0\0\0";
static const char* saveSysMsgNOCARD_Boot =
    "Memory card (8MB) (for PlayStation%E2) is not\0inserted. At least 701KB is needed to\0save this game.\0Start the game anyway?\0";
static const char* saveSysMsgMEMFULL_Boot =
    "There is not enough space in this memory card\0(8MB) (for PlayStation%E2). At least 701KB\0is needed to save this game.\0Start the game anyway?\0";

// Read each string after any language switch.
static const char* const* const saveSysMsg[64] = {
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    &saveSysMsgNOCARD1,
    &saveSysMsgNOCARD2,
    &saveSysMsgTYPE,
    &saveSysMsgMEMFULL,
    &saveSysMsgMEMFULL2,
    &saveSysMsgNOFORMAT,
    &saveSysMsgNOFORMAT2,
    &saveSysMsgNODIR,
    &saveSysMsgSLOTSEL,
    nullptr,
    nullptr,
    &saveSysMsgLOADSEL,
    &saveSysMsgLOAD,
    &saveSysMsgLOAD,
    &saveSysMsgLOADING1,
    &saveSysMsgLOADING2,
    &saveSysMsgLOADING1,
    &saveSysMsgLOADING2,
    &saveSysMsgLOADEND,
    &saveSysMsgLOADERR,
    &saveSysMsgSAVESEL,
    &saveSysMsgSAVE1,
    &saveSysMsgSAVE2,
    &saveSysMsgSAVEEND,
    &saveSysMsgSAVEERR,
    &saveSysMsgNEWWRITE,
    &saveSysMsgOVERWRITE,
    &saveSysMsgFORMAT1,
    &saveSysMsgFORMAT2,
    &saveSysMsgFORMATEND,
    &saveSysMsgFORMATERR,
    &saveSysMsgMKDIR1,
    &saveSysMsgMKDIR2,
    &saveSysMsgMKDIREND,
    &saveSysMsgMKDIRERR,
    &saveSysMsgNOCARD_Boot,
    &saveSysMsgMEMFULL_Boot,
    &saveSysMsgClrDataOVERWRITE_10,
    &saveSysMsgClrDataOVERWRITE_11,
    &saveSysMsgClrDataOVERWRITE_20,
    &saveSysMsgClrDataOVERWRITE_21,
    &saveSysMsgClrDataOVERWRITE_30,
    &saveSysMsgClrDataOVERWRITE_31,
    &saveSysMsgClrDataOVERWRITE_40,
    &saveSysMsgClrDataOVERWRITE_41,
    &saveSysMsgMissing,
    &saveSysMsgCreate,
    &saveSysMsgMissing,
    &saveSysMsgCreate,
    &saveSysMsgMissing,
    &saveSysMsgCreate,
    &saveSysMsgMissing,
    &saveSysMsgCreate,
    &saveSysMsgNOFORMAT,
    &saveSysMsgNODIR_10_LD,
    &saveSysMsgNODIR_20_LD,
    &saveSysMsgNODIR_30_LD,
    &saveSysMsgMissing,
    &saveSysMsgDATA_BRK,
};

ccSaveSys* saveSys;

static void ccThSaveSys(ccTscb*);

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

static inline void SlotChecksum(unsigned short& sum, const void* data, int size)
{
    sum = 0;
    for (int i = 0; i < size; i++) {
        sum += *(unsigned char*)((spointer)data + i);
    }
}

// Reads base save `file` of a slot, which must be exactly `size` bytes. Returns the SlotRead status:
// the size on success, kSlotMissing, or kSlotError (also for a file of the wrong size).
static int ReadSlotFile(int port, int fileNum, int file, void* buf, int size, int vol = imoq::kUnifiedSaveVolume, int alt = -1)
{
    const int read = ccMc->SlotRead(port, fileNum, file, buf, size, vol);
    return read == ccMcard::kSlotMissing ? read : read == size || read == alt ? read : ccMcard::kSlotError;
}

// Reads a slot's extension: a missing file is an empty extension, but one this build cannot read
// (an I/O error, damage, or a newer format) fails, so the next save cannot silently drop it.
static bool ReadSaveExtension(int port, int fileNum, ccSaveExtension& out)
{
    out.Clear();
    std::vector<unsigned char> buf(kSaveExtensionMaxBytes);
    const int size = ccMc->SlotRead(port, fileNum, ccMcard::kSlotExt, buf.data(), std::ssize(buf));
    if (size == ccMcard::kSlotMissing) {
        return true;
    }
    return size >= 0 && out.Read(buf.data(), size) == ccSaveExtension::ReadResult::Ok;
}

void PC_SaveLoaded(); // port/game/body.cpp: Kite's body follows the loaded save
void PC_CardSaveInPlay(); // port/game/net_saves.cpp: not a server's character any more
void ccSaveSys::InitInfo()
{
    for (int i = 0; i < imoq::kSaveSlotCount; i++) {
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
    int ret = 1;

    for (int i = 0; i < imoq::kSaveSlotCount; i++) {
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
            if (inf[i].level < 0 || inf[i].level > imoq::kMaxLevel || inf[i].clearFlag < 0 || inf[i].clearFlag > imoq::kVolumeCount || inf[i].parodyFlag < 0
                || inf[i].parodyFlag > 1 || inf[i].playtime < 0 || inf[i].playtime > imoq::kMaxPlayTimeFrames) {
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
    game->pauseFlag = 0;
}

void ccSaveSys::SlotSelectReq()
{
    game->pauseFlag = 0;
    proccess = 2;
    result = 13;
}

void ccSaveSys::LoadInfoReq(int pn)
{
    game->pauseFlag = 1;
    InitInfo();

    proccess = 3;
    result = 4;
    port = pn;
    if (operate == 2) {
        operate = 1;
    }
}

void ccSaveSys::LoadInfoPrevReq(int pn, int volume)
{
    InitInfo();
    ImportVolume = volume;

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

// Whether a memory card holds clear data of this volume or a later one
int ccSaveSys::CheckClearData()
{
    ccSaveDataInfo infoTemp[12];
    int port;
    int i;

    for (port = 0; port < 2; port++) {
        if (ccMc->CheckPort(port, 0, false) < 0) {
            if (ccMc->ReadSys(port, 0, infoTemp, sizeof(infoTemp), imoq::kUnifiedSaveVolume) != 5) {
                if (CheckRightInfo(infoTemp)) {
                    for (i = 0; i < std::ssize(infoTemp); i++) {
                        if (infoTemp[i].clearFlag >= volumeNum) {
                            return 1;
                        }
                    }
                }
            }
        }
    }

    return 0;
}

int PC_ServerSave(int card); // port/game/net_saves.cpp: a server's character's save goes to that server
bool PC_AutosaveWriting();   // port/game/autosave.cpp

void ccSaveSys::MainProccess()
{
    int chk;
    int ret;
    ccSaveDataInfo infoTemp[12];
    ccSaveDataInfo* info;
    int vol;
    if (ccTestRunBootLoad()) {
        return; // the test hook's boot load, run here so card commands never interleave
    }
    if (proccess == 0) {
        return;
    }
    // The game is paused around every memory card access
    if (proccess == 16) {
        SetPauseFlag(1, game);
        BootCheckProccess();
        SetPauseFlag(0, game);
        return;
    }

    if (proccess == 2) {
        return;
    }
    if (result & 0x2000) {
        return;
    }
    if (!(result & 0xFFF)) {
        return;
    }
    if ((result & 0xFFF) == 1) {
        return;
    }
    chk = ccMc->CheckPort(port, 0, operate != 1 && operate != 2);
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

    if (GetProccess() == 2) {
        return;
    }
    if (result & 0x2000) {
        return;
    }
    if (!(result & 0xFFF)) {
        return;
    }
    if ((result & 0xFFF) == 1) {
        return;
    }
    if (proccess == 1) {
        return;
    }
    if (!(result & 0x3000) && !(result & 0x8000)) {
        if ((result & 0xFFF) != 0 && (result & 0xFFF) != 0x20 && (result & 0xFFF) != 0x21 && (result & 0xFFF) != 0x24 && (result & 0xFFF) != 0x25) {
            if (chk >= 0) {
                switch (chk) {
                case 1:
                    result = 0x2007;
                    proccess = 1;
                    return;
                case 3:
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
                    result = operate == 1 ? 0x103E : 0x1032;
                    proccess = 1;
                    return;
                }
            }
        }
    }

    memset(infoTemp, -1, sizeof(infoTemp));

    switch (proccess) {
    case 3:

        proccess = 1;

        info = infoTemp;

        if ((ret = ccMc->ReadSys(port, 0, info, sizeof(infoTemp), imoq::kUnifiedSaveVolume)) == 5) {
            result = 0x2018;
        }
        else if (saveSys->CheckRightInfo(info)) {
            info = saveSys->GetInfo(0);
            for (int i = 0; i < 12; i++) {
                info[i] = infoTemp[i];
            }
            result = 1;
        }
        else {
            result = 0x203F;
        }
        break;
    case 4:

        proccess = 1;

        info = infoTemp;
        vol = ImportVolume;

        if ((ret = ccMc->ReadSys(port, 0, info, sizeof(infoTemp), vol)) == 5) {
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
            result = 0x203F;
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

        result = ReadSlot();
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

        result = ReadSlot(ImportVolume, true);

        if (game) {
            game->gameCntStop = 0;
        }
        break;
    case 11:

        proccess = 1;

        info = saveSys->GetInfo(fileNum);
        if (info->status) {
            if (info->clearFlag <= 0 || info->clearFlag <= saveData->clearFlag) {
                result = 0x801F;
            }
            else {
                switch (info->clearFlag) {
                case 1:
                    result = 0x102A;
                    break;
                case 2:
                    result = 0x102C;
                    break;
                case 3:
                    result = 0x102E;
                    break;
                default:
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
        proccess = 1;
        // A server's character: an autosave goes there alone (the player didn't choose a file for it)
        if (int r = PC_AutosaveWriting() ? PC_ServerSave(-1) : 0) {
            result = r;
            break;
        }

        if (game) {
            game->gameCntStop = 1;
        }
        if (port == 0) {
            result = 0x1001A;
        }
        else {
            result = 0x1001B;
        }

        result = WriteSlot();
        if (game) {
            game->gameCntStop = 0;
        }
        PC_ServerSave(result == 0x101C); // ... and one from the save screen to both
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
        result = 0x1026;
        break;
    }
    }
}

#ifdef IMOQ_DEBUG_BUILD
namespace {

// Virus Core A-Z are key items 0-25 (itemTblE)
constexpr int kVirusCoreCount = 26;
constexpr int kMaxKeyItemQuantity = 99;
// Vol. 1 main event 18 (messages evMsgM118): Mia's gate hacking tutorial at Closed Oblivious Twin
// Hills. Hacking a gate before it starts softlocks it; hacking Twin Hills is one of its steps.
constexpr int kGateHackTutorialEvent = 18;

// The tutorial has started (any step) or finished; games started in a later volume are past it
bool GateHackingTaught()
{
    return volumeNum >= 2 || ccEventWordValue(kGateHackTutorialEvent) != 0;
}

} // namespace

void ccDebugRefill(ccSaveData* s)
{
    if (s == saveData && GateHackingTaught()) {
        for (int id = 0; id < kVirusCoreCount; id++) {
            s->AddItem(0, 15, id, kMaxKeyItemQuantity);
        }
    }
    s->GetSpcParam(0)->base.gold = imoq::kMaxGold;
}
#endif

// Reads slot fileNum on port from volume vol's save directory into saveData and saveDataEx;
// unified saves also load their extension file. Returns the result code (0x1017 on success,
// 0x2018 read error, 0x203F checksum mismatch).
int ccSaveSys::ReadSlot(int vol, bool require_clear)
{
    if (fileNum < 0 || fileNum >= imoq::kSaveSlotCount || vol < 1 || vol > imoq::kUnifiedSaveVolume) {
        return 0x2018;
    }
    // Infection saved only ccSaveData and its checksum covers exactly that; Mutation onward also
    // save the ccSaveDataEx block and checksum both
    const bool unified = vol == imoq::kUnifiedSaveVolume;
    // The card holds the PS2's layout (PC_SaveDataPack): read the file's bytes, check them, then
    // unpack them into the native records. In the four volumes' folder an Infection save may stand
    // as it was (one the save converter on the site copied over: site/saves.html): it loads as
    // Infection's own folder's do, the ccSaveDataEx block left as the title set it.
    const int want = vol > 1 ? PC_SAVE_SLOT_FILE_SIZE : PC_SAVE_FILE_SIZE;
    unsigned char* file = static_cast<unsigned char*>(ccMalloc(want));
    ccSaveData* sd = static_cast<ccSaveData*>(ccMalloc(sizeof(ccSaveData) + sizeof(ccSaveDataEx)));
    ccSaveExtension loaded;
    int ret = 0x2018;
    const int size = ReadSlotFile(port, fileNum, ccMcard::kSlotBase, file, want, vol, unified ? PC_SAVE_FILE_SIZE : -1);
    const bool hasEx = size == PC_SAVE_SLOT_FILE_SIZE;
    if (size > 0 && (!unified || ReadSaveExtension(port, fileNum, loaded))) {
        unsigned short sum0;
        SlotChecksum(sum0, file, size);
        PC_SaveDataUnpack(sd, file);
        if (hasEx) {
            PC_SaveDataExUnpack(reinterpret_cast<ccSaveDataEx*>(sd + 1), file + PC_SAVE_FILE_SIZE);
        }
        ret = 0x203F;
        if ((unified ? GetInfo(fileNum) : GetInfoPrev(fileNum))->sum == sum0 && (!require_clear || sd->clearFlag == vol)) {
            if (!unified || !hasEx) {
                saveData->Init(1); // fields earlier volumes did not save
            }
            *saveData = *sd;
            if (PC_Executable_Assets().JapaneseOnly) {
                saveData->voice = 0;
                if (saveData->dtWallpaper >= ccGetWallCount()) {
                    saveData->dtWallpaper = ORIGINAL_WALL_1;
                }
            }
            if (hasEx) {
                *saveDataEx = *reinterpret_cast<ccSaveDataEx*>(sd + 1);
            }
            saveExt = loaded;
            ccSyncExtensionFromSave();
            {
                // UI mods' data kept with it (port/ps2/savedata.h); an earlier volume's save has none
                unsigned char* mods = static_cast<unsigned char*>(ccMalloc(IMOQ_SAVEDATA_MAX));
                const int n = unified ? ccMc->SlotRead(port, fileNum, ccMcard::kSlotPort, mods, IMOQ_SAVEDATA_MAX) : -1;
                imoq_savedata_loaded(mods, n);
                ccFree(mods);
            }
            PC_CardSaveInPlay();
            PC_SaveLoaded(); // Kite's body is chosen afresh from this save's character
#ifdef IMOQ_DEBUG_BUILD
            if (IMOQ_DEBUG_ON()) {
                ccDebugRefill(saveData);
            }
#endif
            ret = 0x1017;
        }
    }
    ccFree(sd);
    ccFree(file);
    return ret;
}

// Writes saveData, saveDataEx and the save extension to slot fileNum on port, then the slot table.
// Returns the result code (0x101C on success, 0x201D write error). The extension is serialized
// first, so one too large for its file fails before anything is written.
void PC_SaveOwnStory(int on); // port/game/net_story.cpp: online, a borrowed story stays out of the save
int ccSaveSys::WriteSlot()
{
    struct OwnStory {
        OwnStory() { PC_SaveOwnStory(1); }
        ~OwnStory() { PC_SaveOwnStory(0); }
    } ownStory;
    std::vector<unsigned char> ext(kSaveExtensionMaxBytes);
    ccSyncExtensionToSave();
    const int extSize = saveExt.Write(ext.data(), ext.size());
    if (extSize < 0) {
        return 0x201D;
    }

    unsigned short sum0;
    // In the PS2's layout, as the PS2's saves (PC_SaveDataPack)
    unsigned char* file = static_cast<unsigned char*>(ccMalloc(PC_SAVE_SLOT_FILE_SIZE));
    PC_SaveDataPack(saveData, file);
    PC_SaveDataExPack(saveDataEx, file + PC_SAVE_FILE_SIZE);
    SlotChecksum(sum0, file, PC_SAVE_SLOT_FILE_SIZE);
    const bool written =
        ccMc->SlotWrite(port, fileNum, ccMcard::kSlotBase, file, PC_SAVE_SLOT_FILE_SIZE) == 0 && ccMc->SlotWrite(port, fileNum, ccMcard::kSlotExt, ext.data(), extSize) == 0;
    ccFree(file);
    if (!written) {
        return 0x201D;
    }
    {
        // UI mods' data for this save (port/ps2/savedata.h), beside it; none: the file goes, so an
        // older save's in this slot doesn't stay with the new one
        unsigned char* mods = static_cast<unsigned char*>(ccMalloc(IMOQ_SAVEDATA_MAX));
        const int n = imoq_savedata_file(mods, IMOQ_SAVEDATA_MAX);
        if (n > 0) {
            ccMc->SlotWrite(port, fileNum, ccMcard::kSlotPort, mods, n);
        }
        else {
            ccMc->SlotDelete(port, fileNum, ccMcard::kSlotPort);
        }
        ccFree(mods);
    }

    ccSaveDataInfo* slot = GetInfo(fileNum);
    slot->status = 1;
    slot->level = saveData->GetSpcParam(0)->base.level;
    imoq::CopyText(slot->name, saveData->plName);
    slot->playtime = saveData->playTime;
    slot->clearFlag = saveData->clearFlag;
    slot->parodyFlag = saveData->parodyFlag;
    slot->sum = sum0;
    return ccMc->SaveSys(port, 0, info, sizeof(info)) == 6 ? 0x201D : 0x101C;
}

// Loads the slot info table for port from volume vol's save directory (infoPrev for previous
// volumes). Returns false when the card has no such directory.
bool ccSaveSys::ReadInfo(int vol)
{
    InitInfo();
    ccSaveDataInfo* table = vol == imoq::kUnifiedSaveVolume ? info : infoPrev;
    return ccMc->ReadSys(port, 0, table, sizeof(info), vol) != 5 && CheckRightInfo(table);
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

const char* ccSaveSys::GetMessage(int pn)
{
    const unsigned index = pn & 0xFFF;
    if (index >= std::size(saveSysMsg) || !saveSysMsg[index]) {
        return nullptr;
    }
    const char* str = *saveSysMsg[index];
    if (str == saveSysMsgMissing) { // (PC: ours, not in the game's language files)
        str = TRG("saves.no_imoq_save_data", "No IMOQ save data was found.\0All four volumes share the same\0save data.\0\0");
    }
    else if (str == saveSysMsgCreate) {
        str = TRG("saves.create_new_imoq_save_data", "Create new IMOQ save data?\0\0\0\0");
    }
    return str;
}

ccSaveData::ccSaveData()
{
    char* sdc;
    int i;
    saveDataEx = new ccSaveDataEx;
    sdc = (char*)this;
    for (i = 0; i < static_cast<int>(sizeof(ccSaveData)); i++) {
        sdc[i] = 0;
    }
    Init(0);
}

ccSaveData::~ccSaveData()
{
    delete saveDataEx;
    saveDataEx = 0;
}

// Until mother.cpp allocates it, the PS2 reads and writes saveData's fields through the
// null pointer, landing in low memory. PC ports give it zeroed scratch storage instead.
static char pcBootSaveData[sizeof(ccSaveData)] __attribute__((aligned(16)));
ccSaveData* saveData = (ccSaveData*)pcBootSaveData;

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

// ccSaveDataEx (Mutation onwards: members 18 to 20, the new NPCs), after the base in the slot's
// file: the same, but its three ccSpcParams have the base's pointers too.
namespace {
const int kFileExSpcParam = 0x4B4; // spcParam[3], 0xDC each in the file
const int kFileExTail = kFileExSpcParam + 3 * kFileSpcSize; // pcTradeCount onwards
typedef char check_ex_head[__builtin_offsetof(ccSaveDataEx, spcPresent) + sizeof(int[3]) == kFileExSpcParam ? 1 : -1]; // (spcParam: aligned for its pointers here)
typedef char check_ex_tail[sizeof(ccSaveDataEx) - __builtin_offsetof(ccSaveDataEx, pcTradeCount) >= PC_SAVE_EX_FILE_SIZE - kFileExTail ? 1 : -1];

void PackSpc(const ccSpcParam* p, unsigned char* d)
{
    memset(d, 0, 8);
    memcpy(d + 8, &p->base.type, kBaseScalars);
    memset(d + 0x20, 0, 4);
    memcpy(d + kFileBaseSize, &p->maxHP, kFileSpcSize - kFileBaseSize);
}

void UnpackSpc(ccSpcParam* p, const unsigned char* s)
{
    p->base.name = 0;
    p->base.ccsname = 0;
    p->base.msg = 0;
    memcpy(&p->base.type, s + 8, kBaseScalars);
    memcpy(&p->maxHP, s + kFileBaseSize, kFileSpcSize - kFileBaseSize);
}
} // namespace

void PC_SaveDataExPack(const ccSaveDataEx* sd, unsigned char* file)
{
    memcpy(file, sd, kFileExSpcParam);
    for (int i = 0; i < 3; i++) {
        PackSpc(&sd->spcParam[i], file + kFileExSpcParam + i * kFileSpcSize);
    }
    memcpy(file + kFileExTail, sd->pcTradeCount, PC_SAVE_EX_FILE_SIZE - kFileExTail);
}

void PC_SaveDataExUnpack(ccSaveDataEx* sd, const unsigned char* file)
{
    memcpy(sd, file, kFileExSpcParam);
    for (int i = 0; i < 3; i++) {
        UnpackSpc(&sd->spcParam[i], file + kFileExSpcParam + i * kFileSpcSize);
    }
    memcpy(sd->pcTradeCount, file + kFileExTail, PC_SAVE_EX_FILE_SIZE - kFileExTail);
}

unsigned short PC_SaveDataSum(const unsigned char* file)
{
    unsigned short sum = 0;
    for (int i = 0; i < PC_SAVE_FILE_SIZE; i++) {
        sum += file[i];
    }
    return sum;
}
ccSaveDataEx* saveDataEx;
static char ccsNameList[21][32];
static char spcNameList[20][24];

bool PC_InfectionSave(); // port/game/infection_ap.cpp: a save that plays Archipelago-Infection
void PC_InfectionNewGame(ccSaveData* data);

void ccSaveData::Init(int flag)
{
    int i;
    int j;
    ccItemList* il;
    ccSkillList sl;
    GROWTH_PARAM* g;
    plRealName[0] = 0;
    for (auto& item : plItemList) {
        item.id = -1;
        item.category = -1;
        item.num = 0;
    }
    for (auto& imp : impItemList) {
        imp = 0;
    }
    // Fresh runtime storage and key item buffers before the defaults below are added
    if (this == saveData) {
        saveExt.Clear();
        ccSyncExtensionFromSave();
    }
    for (i = 0; i < imoq::kTotalCharacterCount; i++) {
        il = GetItemList(i);
        for (j = 0; j < imoq::kSpcInventoryMax; j++) {
            il->id = -1;
            il->category = -1;
            il->num = 0;
            il++;
        }
        sl = GetSkillList(i);
        for (short& skill : sl) {
            skill = -1;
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
        voice = PC_Executable_Assets().JapaneseOnly ? 0 : 1;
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
    for (i = 0; i < static_cast<int>(std::size(gateList)); i++) {
        for (j = 0; j < static_cast<int>(std::size(gateList[i])); j++) {
            gateList[i][j] = 0;
            gateListMark[i][j] = 0;
        }
    }
    for (i = 0; i < static_cast<int>(std::size(gateOrderList)); i++) {
        for (j = 0; j < static_cast<int>(std::size(gateOrderList[i])); j++) {
            gateOrderList[i][j] = -1;
        }
    }
    for (i = 0; i < static_cast<int>(std::size(gateRecord)); i++) {
        for (j = 0; j < static_cast<int>(std::size(gateRecord[i])); j++) {
            gateRecord[i][j] = -1;
        }
    }
    for (int& w : wordList) {
        w = 0;
    }
    for (slong& ef : eventFlag) {
        ef = 0;
    }
    for (char& es : eventStatus) {
        es = 0;
    }
    for (auto& row : eventEntry) {
        for (int& v : row) {
            v = -1;
        }
    }
    dtWallpaper = ORIGINAL_WALL_1;
    for (int& w : dtWallpaperList) {
        w = 0;
    }
    dtBgm = MAX_WAVE_NUM;
    for (int& b : dtBgmList) {
        b = 0;
    }
    for (int& s : dtStrList) {
        s = 0;
    }
    for (i = 0; i < static_cast<int>(std::size(mailList)); i++) {
        mailList[i] = 0;
        mailOrderList[i] = -1;
    }
    for (char& wn : webnewsList) {
        wn = 0;
    }
    for (auto& row : bbsList) {
        for (char& c : row) {
            c = 0;
        }
    }
    fountainNum = 0;
    for (int& fr : fountainRecord) {
        fr = -1;
    }
    for (auto& row : areaBan) {
        for (char& v : row) {
            v = -1;
        }
    }
    for (int& pa : protectArea) {
        pa = 0;
    }

        erosion = 0;
        crisis = 0;
        tactics = 7;
        plcol = 0;
        for (i = 0; i < std::ssize(growth); i++) {
            g = &growth[i];
            g->level = 0;
            g->size = 0;
            g->smell = 0;
            g->crooked = 0;
            g->cruel = 0;
            g->iq = 0;
            g->pure = 0;
            g->type[0] = g->type[1] = g->type[2] = 0;
            g->foodNum = -1;
        }
        for (i = 0; i < 21; i++) {
            SetTalkNum(i, 0);
        }
        timeIdolRank = -1;
        for (i = 0; i < std::ssize(timeIdolRankStr); i++) {
            for (j = 0; j < std::ssize(timeIdolRankStr[0]); j++) {
                imoq::CopyText(timeIdolRankStr[i][j], timeIdolRankDefStr[i * 2 + j]);
            }
        }
        for (i = 0; i < std::ssize(hyProccess); i++) {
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
        for (i = 1; i < 21; i++) {
            SetTradeCount(4, i, -1);
        }
        for (i = 30; i <= 65; i++) {
            SetTradeCount(8, i, -1);
        }
        for (i = 66; i <= 79; i++) {
            SetTradeCount(8, i, -1);
        }
        SetTradeCount(8, 181, -1);
        SetTradeCount(8, 180, -1);
        SetTradeCount(8, 182, -1);
        SetTradeCount(8, 183, -1);
        SetTradeCount(8, 121, -1);
        SetTradeCount(8, 120, -1);
        for (i = 0; i < static_cast<int>(std::size(enemyKillCount)); i++) {
            enemyKillCount[i] = 0;
            for (short& area : enemyKillArea[i]) {
                area = -1;
            }
        }
        for (i = 1; i <= imoq::kPartyMemberCount; i++) {
            SetPartyTime(i, 0);
            SetSpcPresent(i, 0);
        }
        itemBoxCount = 0;
        itemObjCount = 0;
        symbolCount = 0;
        for (short& pf : pucciFoodCount) {
            pf = 0;
        }
        itemIdolCount = 0;
        for (short& fc : fountainCount) {
            fc = 0;
        }
        for (short& ic : inuCount) {
            ic = 0;
        }
        for (char& mm : mapMode) {
            mm = 0;
        }
        if (!flag) {
            strWinMode = 1;
        }
        cameraMode = 3;
        for (i = 0; i < static_cast<int>(std::size(raceRank)); i++) {
            for (j = 0; j < static_cast<int>(std::size(raceRank[i])); j++) {
                raceRank[i][j].time = 0;
                raceRank[i][j].npcNum = 0;
                raceRankFlag[i][j] = 0;
            }
        }
        PC_InfectionNewGame(this);
        saveDataEx->ClearFlag();
        if (this == saveData) {
            ccSyncExtensionToSave();
        }
    }

    void ccSaveData::NewGame(int f)
    {
        int i;
        int j;
        ccSpcParamData* s;
        ccSpcParam* d;
        ccCharBaseParam* base;
        char* nl;
        ccSpcParamData* volCharTbl = ccGetCharTbl(volumeNum);
        for (i = 0; i < 21; i++) {
            s = &volCharTbl[i];

            d = GetSpcParam(i);

            d->base = s->base;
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

        if (!f && volumeNum >= 2) {
            AddItem(0, 15, 5, 1);
        }
        if (!f && volumeNum >= 3) {
            AddItem(0, 15, 0x46, 1);
            for (i = 0; i <= 5; i++) {
                AddItem(0, 15, i, 2);
            }
            for (i = 0x1A; i <= 0x29; i++) {
                AddItem(0, 15, i, 5);
            }
        }
        if (!f && volumeNum >= 4) {
            AddItem(0, 15, 0x11D, 1);
            webnewsList[19] = 3;
            webnewsList[20] = 3;
            webnewsList[21] = 3;
            webnewsList[22] = 3;
            mailList[57] = 0;
            mailList[56] = 0;
            mailList[58] = 0;
            mailList[59] = 0;
            mailList[60] = 0;
            mailList[62] = 0;
            mailList[63] = 0;
            for (i = 0; i <= 8; i++) {
                AddItem(0, 15, i, 2);
            }
            for (i = 0x1A; i <= 0x29; i++) {
                AddItem(0, 15, i, 5);
            }
        }

        setCameraCtrlType(camType);

        ccPad::actuaterSw = vibration;

        ccSys->SetDisplayOffset(screenX, screenY);

        SetSoundEnv();
#ifdef IMOQ_DEBUG_BUILD
        if (IMOQ_DEBUG_ON()) {
            ccDebugRefill(this);
        }
#endif
    }

    bool ccSaveData::LoadGame(bool next_volume)
    {
        int i;
        ccCharBaseParam* base;
        ccSpcParamData* s;
        char* nl;
        int j;

        const bool infection = PC_InfectionSave();
        const bool stay = infection || (!next_volume && ccSaveBetweenVolumes(this));
        volumeNum = infection ? kMinVolume : stay ? clearFlag : ccGetVolumeFromClearFlag(clearFlag);
        PC_AskNextVolume(!infection);
        const int first_event = clearFlag * imoq::kEventBankStride;
        const bool start_volume = !stay && clearFlag >= 1 && clearFlag < kMaxVolume && !(eventFlag[first_event] & imoq::kEventCompleteBit);
        if (start_volume) {
            eventFlag[first_event] |= imoq::kEventCompleteBit;
            ConvGame();
        }
        else {
            RepairTradeItemVolume();
        }

        // Older saves put the last four Test Version replies in the Epitaph thread.
        for (int post = 11; post <= 14; post++) {
            if (!bbsList[4][post]) {
                bbsList[4][post] = bbsList[13][post];
            }
            bbsList[13][post] = 0;
        }

        ccSpcParamData* volCharTbl = ccGetCharTbl(volumeNum);
        for (i = 0; i < 21; i++) {
            base = &GetSpcParam(i)->base;
            if (i == 0) {
                base->name = plName;
            }
            else {
                base->name = spcNameList[i - 1];
            }

            s = &volCharTbl[i];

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

            GetSpcParam(i)->velocity = s->velocity;
        }

        SetDefaultWord();

        setCameraCtrlType(camType);

        ccPad::actuaterSw = vibration;

        ccSys->SetDisplayOffset(screenX, screenY);

        SetSoundEnv();
        return start_volume;
    }

    void ccSaveData::ConvGame()
    {
        int i;
        int j;
        ccSpcParamData* s;
        ccSpcParam* d;
        ccItemList* il;
        ccSkillList sl;
        ccSpcParamData* volCharTbl = ccGetCharTbl(volumeNum);
        for (i = 1; i < 21; i++) {
            if (!(partyMemberFlag & (1 << i))) {
                s = &volCharTbl[i];
                d = GetSpcParam(i);
                d->base = s->base;
                d->maxHP = s->maxHP;
                d->maxSP = s->maxSP;
                d->elm = s->elm;
                d->equipment = s->equipment;
                d->velocity = s->velocity;
                d->job = s->job;
                d->friendship = s->friendship;
                il = GetItemList(i);
                for (j = 0; j < 40; j++) {
                    il->id = -1;
                    il->category = -1;
                    il->num = 0;
                    il++;
                }
                sl = GetSkillList(i);
                for (short& skill : sl) {
                    skill = -1;
                }
            }
        }
        InitTradeItem();
        newGameFlag = 2;
    }

    void ccSaveData::SetDefaultWord()
    {
        if (volumeNum > 0) {
            SetWordFlag(this, 116);
            SetWordFlag(this, 117);
            SetWordFlag(this, 118);
            SetWordFlag(this, 119);
            SetWordFlag(this, 120);
            SetWordFlag(this, 121);
            SetWordFlag(this, 122);
            SetWordFlag(this, 123);
            SetWordFlag(this, 124);
            SetWordFlag(this, 125);
            SetWordFlag(this, 126);
            SetWordFlag(this, 127);
            SetWordFlag(this, 128);
            SetWordFlag(this, 129);
            SetWordFlag(this, 131);

            SetWordFlag(this, 132);
            SetWordFlag(this, 133);
            SetWordFlag(this, 134);
            SetWordFlag(this, 135);
            SetWordFlag(this, 136);
            SetWordFlag(this, 137);
            SetWordFlag(this, 138);
            SetWordFlag(this, 139);
            SetWordFlag(this, 140);
            SetWordFlag(this, 141);
            SetWordFlag(this, 142);
            SetWordFlag(this, 143);
            SetWordFlag(this, 144);

            SetWordFlag(this, 146);
            SetWordFlag(this, 147);
            SetWordFlag(this, 148);
        }

        if (volumeNum >= 2) {
            SetWordFlag(this, 119);
            SetWordFlag(this, 137);
            SetWordFlag(this, 149);

            SetWordFlag(this, 161);
            SetWordFlag(this, 162);
            SetWordFlag(this, 163);
            SetWordFlag(this, 164);
            SetWordFlag(this, 165);
            SetWordFlag(this, 166);
            SetWordFlag(this, 167);
            SetWordFlag(this, 168);
            SetWordFlag(this, 169);
            SetWordFlag(this, 170);
            SetWordFlag(this, 171);
            SetWordFlag(this, 172);

            SetWordFlag(this, 176);
            SetWordFlag(this, 177);
            SetWordFlag(this, 178);
            SetWordFlag(this, 179);
            SetWordFlag(this, 180);
            SetWordFlag(this, 181);
            SetWordFlag(this, 182);
            SetWordFlag(this, 183);
            SetWordFlag(this, 184);
            SetWordFlag(this, 185);
            SetWordFlag(this, 186);
            SetWordFlag(this, 187);
            SetWordFlag(this, 188);

            SetWordFlag(this, 191);
            SetWordFlag(this, 192);
            SetWordFlag(this, 193);
            SetWordFlag(this, 194);
            SetWordFlag(this, 195);
            SetWordFlag(this, 196);
            SetWordFlag(this, 197);
            SetWordFlag(this, 198);
            SetWordFlag(this, 199);
        }

        if (volumeNum >= 3) {
            SetWordFlag(this, 162);
            SetWordFlag(this, 190);
            SetWordFlag(this, 205);

            SetWordFlag(this, 206);
            SetWordFlag(this, 207);
            SetWordFlag(this, 208);
            SetWordFlag(this, 209);
            SetWordFlag(this, 210);
            SetWordFlag(this, 211);
            SetWordFlag(this, 212);
            SetWordFlag(this, 213);
            SetWordFlag(this, 214);
            SetWordFlag(this, 215);
            SetWordFlag(this, 216);
            SetWordFlag(this, 217);
            SetWordFlag(this, 218);
            SetWordFlag(this, 219);

            SetWordFlag(this, 221);
            SetWordFlag(this, 222);
            SetWordFlag(this, 223);
            SetWordFlag(this, 224);
            SetWordFlag(this, 225);
            SetWordFlag(this, 226);
            SetWordFlag(this, 227);
            SetWordFlag(this, 228);
            SetWordFlag(this, 229);
            SetWordFlag(this, 230);
            SetWordFlag(this, 231);
            SetWordFlag(this, 232);

            SetWordFlag(this, 236);
            SetWordFlag(this, 237);
            SetWordFlag(this, 238);
            SetWordFlag(this, 239);
            SetWordFlag(this, 240);
            SetWordFlag(this, 241);
            SetWordFlag(this, 242);
            SetWordFlag(this, 243);
        }

        if (volumeNum >= 4) {
            SetWordFlag(this, 48);
            SetWordFlag(this, 222);
            SetWordFlag(this, 250);

            SetWordFlag(this, 251);
            SetWordFlag(this, 252);
            SetWordFlag(this, 253);
            SetWordFlag(this, 254);
            SetWordFlag(this, 255);
            SetWordFlag(this, 256);
            SetWordFlag(this, 257);
            SetWordFlag(this, 258);
            SetWordFlag(this, 259);
            SetWordFlag(this, 260);
            SetWordFlag(this, 261);
            SetWordFlag(this, 262);
            SetWordFlag(this, 263);

            SetWordFlag(this, 266);
            SetWordFlag(this, 267);
            SetWordFlag(this, 268);
            SetWordFlag(this, 269);
            SetWordFlag(this, 270);
            SetWordFlag(this, 271);
            SetWordFlag(this, 272);
            SetWordFlag(this, 273);
            SetWordFlag(this, 274);
            SetWordFlag(this, 275);
            SetWordFlag(this, 276);
            SetWordFlag(this, 277);

            SetWordFlag(this, 281);
            SetWordFlag(this, 282);
            SetWordFlag(this, 283);
            SetWordFlag(this, 284);
            SetWordFlag(this, 285);
            SetWordFlag(this, 286);
            SetWordFlag(this, 287);
            SetWordFlag(this, 288);
            SetWordFlag(this, 289);
            SetWordFlag(this, 290);
            SetWordFlag(this, 291);
            SetWordFlag(this, 292);
            SetWordFlag(this, 293);
            SetWordFlag(this, 294);
            SetWordFlag(this, 295);
        }
    }

    // Compare the final loadout. Rebuilding it on login can remove and re-add the same skills.
    template <typename Update>
    static void Update_Skills(ccSaveData* data, int id, Update change)
    {
        ccSkillList skills = data->GetSkillList(id);
        if (data != saveData) {
            change(skills);
            return;
        }
        short previous[imoq::kSpcSkillMax];
        std::copy(skills.begin(), skills.end(), previous);
        change(skills);
        const int group = ccSaveExtension::Skills + id;
        for (short skill : previous) {
            if (skill > 0 && std::find(skills.begin(), skills.end(), skill) == skills.end()) {
                saveExt.Record_Acquisition(group, skill, false);
            }
        }
        for (short skill : skills) {
            if (skill > 0 && std::find(std::begin(previous), std::end(previous), skill) == std::end(previous)) {
                saveExt.Record_Acquisition(group, skill);
            }
        }
    }

    void ccSaveData::InitSpcParam()
    {
        int i;
        int j;
        ccItemList* il1;
        ccItemList* il;

        // Equipment skills vary by volume. Data Drain is learned through the story.
        for (int index = 0; index < imoq::kTotalCharacterCount; index++) {
            Update_Skills(this, index, [&](ccSkillList skills) {
                for (short& skill : skills) {
                    if (skill != 2) {
                        skill = -1;
                    }
                }
                ccSpcParam* member = GetSpcParam(index);
                ccChangeEquipment(&member->equipment, skills, ccGetJobWeaponCategory(member->job), -1, member);
                for (int category = imoq::kCatArmorHead; category <= imoq::kCatArmorFeet; category++) {
                    ccChangeEquipment(&member->equipment, skills, category, -1, member);
                }
            });
        }

        if (newGameFlag == 0 || newGameFlag == 2) {
            for (i = 1; i < 21; i++) {
                if (newGameFlag == 0 || !(partyMemberFlag & (1 << i)) || i == 2) {
                    il1 = ccGetSpcDefaultItemList(volumeNum, i);
                    for (j = 0; j < 10; j++) {
                        if (il1->category >= 0) {
                            AddItem(i, il1->category, il1->id, il1->num);
                        }
                        il1++;
                    }
                }
            }
        }

        if (newGameFlag == 0) {
            il = ccGetPlayerDefaultItemList(volumeNum);

            for (i = 0; i < 24; i++) {
                AddItem(0, il->category, il->id, il->num);
                il++;
            }

            il = playerDefaultImportantItemList;

            for (i = 0; i < 24; i++) {
                AddItem(0, il->category, il->id, il->num);
                il++;
            }

            if (parodyFlag) {
                switch (volumeNum) {
                default:
                    GetSpcParam(0)->base.level = 1;
                    ccSetLevelParam(GetSpcParam(0), 20);
                    break;
                case 2:
                    GetSpcParam(0)->base.level = 30;
                    ccSetLevelParam(GetSpcParam(0), 50);
                    break;
                case 3:
                    GetSpcParam(0)->base.level = 50;
                    ccSetLevelParam(GetSpcParam(0), 70);
                    break;
                case 4:
                    GetSpcParam(0)->base.level = 70;
                    ccSetLevelParam(GetSpcParam(0), 90);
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

        for (i = 1; i < 21; i++) {
            base = &GetSpcParam(i)->base;
            base->msg = spcMsgTbl[i];
        }
    }

    void ccSaveData::SetSpcItemTown()
    {
        int i;
        for (i = 1; i < 21; i++) {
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
                il0 = GetItemList(i);

                il1 = ccGetSpcDefaultItemList(volumeNum, i);
                spc = GetSpcParam(i);

                mn = 0;
                il = il0;
                for (j = 0; j < 40; j++) {
                    if (il->category >= 0) {
                        mn++;
                    }

                    il++;
                }

                if (mn - 20 > 0) {
                    dn = 0;
                    while (mn - 20 > dn) {
                        int j;
                        vp = 9999999;
                        vpn = -1;
                        il = il0;
                        for (j = 0; j < 40; j++, il++) {
                            if (il->category >= 0) {
                                if (il->category == 10 && il->id >= 0 && il->id <= 5) {
                                    continue;
                                }

                                if (il->category == 10 && il->id >= 18 && il->id <= 23) {
                                    continue;
                                }

                                if (il->category == 13 && il->id == 1) {
                                    continue;
                                }

                                if (i == 1) {
                                    if (il->category == 14 && il->id == 10) {
                                        continue;
                                    }
                                }
                                int vpr;

                                vpr = ccGetItemPrice(il->category, il->id);
                                if (vp >= vpr) {
                                    vp = vpr;
                                    vpn = j;
                                }
                            }
                        }
                        if (vpn >= 0) {
                            il = saveData->GetItemList(i) + vpn;
                            int pr;
                            pr = spc->base.gold + il->num * vp / 2;
                            if (pr > imoq::kMaxGold) {
                                pr = imoq::kMaxGold;
                            }
                            spc->base.gold = pr;
                            saveData->DelItem(i, il->category, il->id, il->num);
                        }
                        else {
                            break;
                        }
                        dn++;
                    }
                }

                for (j = 0; j < 10; j++) {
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
                    il1++;
                }
            }
        }
    }

    void ccSaveData::InitTradeItem()
    {
        ccItemList* il;
        ccTradeList* tl;
        for (int i = 1; i < 21; i++) {
            int j;
            il = GetSpcTradeList(i - 1);
            tl = spcDefTradeListVol()[i - 1];
            for (j = 0; j < 16; j++) {
                *il = tl->lst;
                tl++;
                il++;
            }
        }

        for (int i = 0; i < 54; i++) {
            int j;
            if (i >= 48) {
                il = saveDataEx->GetNpcTradeList(i - 48);
                tl = npcDefTradeListVol()[i];
            }
            else {
                il = npcTradeList[i];
                tl = npcDefTradeListVol()[i];
            }

            for (j = 0; j < 16; j++) {
                *il = tl->lst;
                tl++;
                il++;
            }
        }

        for (int i = 0; i < 24; i++) {
            int j;
            for (j = 0; j < 3; j++) { // Retail tests list 0 for all three
                if (tpcTradeListVol()[i][0][0].category >= 0) {
                    tpcTradeListSW[i][j] = 1;
                }
                else {
                    tpcTradeListSW[i][j] = 0;
                }
            }
        }
    }

#ifdef PC_PORT
    extern "C" void ps2_log(const char* fmt, ...);
#endif
    // Only migrate entire lists still using Quarantine stock. Preserve completed trades.
    void ccSaveData::RepairTradeItemVolume()
    {
        if (volumeNum < 1 || volumeNum >= kMaxVolume) {
            return;
        }
        auto same = [](const ccItemList& a, const ccItemList& b) { return a.id == b.id && a.category == b.category && a.num == b.num; };
        int fixed = 0;
        auto repair = [&](ccItemList* saved, const ccTradeList* previous, const ccTradeList* current, int count) {
            bool outdated = false;
            for (int index = 0; index < count; index++) {
                if (saved[index].id < 0) {
                    continue;
                }
                if (!same(saved[index], previous[index].lst)) {
                    return;
                }
                outdated |= !same(saved[index], current[index].lst);
            }
            if (outdated) {
                for (int index = 0; index < count; index++) {
                    if ((saved[index].id >= 0 || previous[index].lst.id < 0) && !same(saved[index], current[index].lst)) {
                        saved[index] = current[index].lst;
                        fixed++;
                    }
                }
            }
        };
        for (int index = 0; index < imoq::kPartyMemberCount; index++) {
            repair(GetSpcTradeList(index), spcDefTradeList[index], spcDefTradeListVol()[index], 16);
        }
        for (int index = 0; index < 54; index++) {
            ccItemList* items = index < 48 ? npcTradeList[index] : saveDataEx->GetNpcTradeList(index - 48);
            // The last NPC offer is generated in town.
            repair(items, npcDefTradeList[index], npcDefTradeListVol()[index], 15);
        }
#ifdef PC_PORT
        if (fixed) {
            ps2_log("[save] Vol. %d trades: %d offers set from this volume's tables (were Vol. 4's)", volumeNum, fixed);
        }
#endif
    }

    void ccSaveData::SetTradeItemTown()
    {
        ccItemList* il;
        ccTradeList* tl;
        ccItemList* ilt;

        for (int i = 1; i < 21; i++) {
            int j;
            il = GetSpcTradeList(i - 1);
            tl = spcDefTradeListVol()[i - 1];
            for (j = 0; j < 16; j++) {
                if (tl->sw) {
                    *il = tl->lst;
                }
                tl++;
                il++;
            }
        }

        for (int i = 0; i < 54; i++) {
            int j;
            if (i >= 48) {
                il = saveDataEx->GetNpcTradeList(i - 48);
                tl = npcDefTradeListVol()[i];
            }
            else {
                il = npcTradeList[i];
                tl = npcDefTradeListVol()[i];
            }

            ilt = il;
            for (j = 0; j < 15; j++) {
                if (tl->sw) {
                    *il = tl->lst;
                }
                tl++;
                il++;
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
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[0];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 1:
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[1];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 3:
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[3];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 4:
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[4];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 5:
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[5];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 2:
                    id = GetSpcParam(0)->equipment.weapon;
                    fe = feTblVol()[2];
                    fe0 = feTblVol()[0];
                    im = f_limitTbl[game->server + 15];
                    break;
                case 6:
                    id = GetSpcParam(0)->equipment.head;
                    fe = feTblVol()[6];
                    fe0 = feTblVol()[6];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 7:
                    id = GetSpcParam(0)->equipment.body;
                    fe = feTblVol()[7];
                    fe0 = feTblVol()[7];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 8:
                    id = GetSpcParam(0)->equipment.arm;
                    fe = feTblVol()[8];
                    fe0 = feTblVol()[8];
                    im = f_limitTbl[game->server + 10];
                    break;
                case 9:
                    id = GetSpcParam(0)->equipment.leg;
                    fe = feTblVol()[9];
                    fe0 = feTblVol()[9];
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
                        int j;
                        im = 0;
                        for (j = 0; j < 15; j++) {
                            if (ilt->category == ca && ilt->id == id) {
                                im++;
                                break;
                            }
                            ilt++;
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

    int ccCheckSkillCount(ccEquipment * eq, int sn, ccSpcParam* d)
    {
        ccEquipmentParam* eqp;
        int ret;
        int i;
        ret = 0;

        if (sn != -1) {
            eqp = ccGetEquipHeadParam(eq->head);
            for (i = 0; i < std::ssize(eqp->skillID); i++) {
                if (eqp->skillID[i] == sn) {
                    ret++;
                }
            }
            eqp = ccGetEquipBodyParam(eq->body);
            for (i = 0; i < std::ssize(eqp->skillID); i++) {
                if (eqp->skillID[i] == sn) {
                    ret++;
                }
            }
            eqp = ccGetEquipArmParam(eq->arm);
            for (i = 0; i < std::ssize(eqp->skillID); i++) {
                if (eqp->skillID[i] == sn) {
                    ret++;
                }
            }
            eqp = ccGetEquipLegParam(eq->leg);
            for (i = 0; i < std::ssize(eqp->skillID); i++) {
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
                for (i = 0; i < std::ssize(eqp->skillID); i++) {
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
        ccSpcParam* d = GetSpcParam(id);
        ccEquipment* eq = &d->equipment;
        return ccGetEquipmentNum(eq, type);
    }

    int ccGetEquipmentNum(ccEquipment * eq, int type)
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
        ccSpcParam* member = GetSpcParam(id);
        Update_Skills(this, id, [&](ccSkillList skills) {
            ccChangeEquipment(&member->equipment, skills, type, e, member);
        });
    }

    void ccChangeEquipment(ccEquipment * eq, ccSkillList sl, int type, int e, ccSpcParam* d)
    {
        ccEquipmentParam* eqp;
        int i;
        int j;
        short list[3];

        if (e != -1) {
            eqp = ccGetEquipParam(type, ccGetEquipmentNum(eq, type));
            for (i = 0; i < std::ssize(eqp->skillID); i++) {
                if (ccCheckSkillCount(eq, eqp->skillID[i], d) < 2) {
                    list[i] = eqp->skillID[i];
                }
                else {
                    list[i] = -1;
                }
            }
            for (i = 0; i < std::ssize(list); i++) {
                if (list[i] != -1) {
                    for (j = 0; j < std::ssize(sl); j++) {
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
        for (i = 0; i < std::ssize(eqp->skillID); i++) {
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
        Update_Skills(this, pid, [&](ccSkillList skills) {
            ccAddSkill(skills, n);
        });
    }

    void ccAddSkill(ccSkillList sl, int n)
    {
        // Skills 2..5 share one slot.
        if (n >= 2 && n < 6) {
            n = 2;
        }
        if (std::find(sl.begin(), sl.end(), n) != sl.end()) {
            return;
        }
        auto slot = std::find(sl.begin(), sl.end(), -1);
        if (slot != sl.end()) {
            *slot = n;
        }
        // Keep skills sorted by ID with empty slots last.
        std::sort(sl.begin(), sl.end(), [](short left, short right) { return (left < 0) != (right < 0) ? right < 0 : left < right; });
    }

    void ccDelSkill(ccSkillList sl, int n)
    {
        int i;

        for (i = 0; i < std::ssize(sl); i++) {
            if (n == sl[i]) {
                sl[i] = -1;
            }
        }
    }

    void ccSaveData::AddItem(int pid, int ca, int iid, int n)
    {
        if (pid == 0 && ca == 15) {
            std::span<char> keys = KeyItems();
            if (iid >= 0 && iid < std::ssize(keys)) {
                auto& count = keys[iid];
                const int added = std::clamp(n, -int(count), 99 - int(count));
                count += added;
                if (this == saveData && added > 0) {
                    saveExt.Record_Acquisition(ca, iid);
                }
            }
            return;
        }
        if (ccAddInventoryItem({ GetItemList(pid), std::size(itemList[0]) }, ca, iid, n) && this == saveData && pid == 0) {
            saveExt.Record_Acquisition(ca, iid);
        }
    }

    int ccSaveData::GetItemNum(int pid, int ca, int iid)
    {
        int ret;
        ccItemList* il;
        int i;

        ret = 0;
        if (pid == 0 && ca == 15) {
            std::span<char> keys = KeyItems();
            return iid >= 0 && iid < std::ssize(keys) ? keys[iid] : 0;
        }
        else {
            il = GetItemList(pid);
            for (i = 0; i < 40; i++) {
                if (il->id == iid && il->category == ca) {
                    ret = il->num;
                    break;
                }
                il++;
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

        il = GetItemList(pid);
        for (i = 0; i < 40; i++) {
            if (il->id < 0 && il->category < 0) {
                ret = i;
                break;
            }
            il++;
        }
        return ret;
    }

    std::span<ccItemList> ccSaveData::GetPlItemList()
    {
        if (this == saveData) {
            return ccSharedStorage();
        }
        return plItemList;
    }

    int ccSaveData::GetPlItemSlot()
    {
        int ret;
        ccItemList* il;
        int i;

        ret = -1;

        std::span<ccItemList> items = GetPlItemList();
        il = items.data();
        for (i = 0; i < std::ssize(items); i++) {
            if (il->id < 0 && il->category < 0) {
                ret = i;
                break;
            }
            il++;
        }
        return ret;
    }

    void ccSaveData::DelItem(int pid, int ca, int iid, int n)
    {
        int n0;
        ccItemList* il;
        int i;

        if (pid == 0 && ca == 15) {
            std::span<char> keys = KeyItems();
            if (iid < 0 || iid >= std::ssize(keys)) {
                return;
            }
            n0 = keys[iid] - n;
            keys[iid] = n0 < 0 ? 0 : n0;
            if (this == saveData && keys[iid] == 0) {
                saveExt.Record_Acquisition(ca, iid, false);
            }
        }
        else {
            il = GetItemList(pid);
            for (i = 0; i < 40; i++) {
                if (il->id == iid && il->category == ca) {
                    if (il->num > n) {
                        il->num -= n;
                    }
                    else {
                        il->id = -1;
                        il->category = -1;
                        il->num = 0;
                        if (this == saveData && pid == 0) {
                            saveExt.Record_Acquisition(ca, iid, false);
                        }
                    }
                    break;
                }
                il++;
            }
        }
    }

    void ccSaveData::AddPlItem(int ca, int iid, int n)
    {
        if (ccAddInventoryItem(GetPlItemList(), ca, iid, n) && this == saveData) {
            saveExt.Record_Acquisition(ccSaveExtension::Storage + ca, iid);
        }
    }

    void ccSaveData::DelPlItem(int ca, int iid, int n)
    {
        ccItemList* il;
        int i;

        std::span<ccItemList> items = GetPlItemList();
        il = items.data();
        for (i = 0; i < std::ssize(items); i++) {
            if (il->id == iid && il->category == ca) {
                if (il->num > n) {
                    il->num -= n;
                }
                else {
                    il->id = -1;
                    il->category = -1;
                    il->num = 0;
                    if (this == saveData) {
                        saveExt.Record_Acquisition(ccSaveExtension::Storage + ca, iid, false);
                    }
                }
                break;
            }
            il++;
        }
    }

    int ccSaveData::GetPlItemNum(int ca, int iid)
    {
        int ret;
        ccItemList* il;
        int i;

        ret = 0;
        std::span<ccItemList> items = GetPlItemList();
        il = items.data();
        for (i = 0; i < std::ssize(items); i++) {
            if (il->id == iid && il->category == ca) {
                ret = il->num;
                break;
            }
            il++;
        }
        return ret;
    }

    void ccSaveData::AddFriendship(int sid, int num)
    {
        int lim[5] = { 1000, 250, 500, 750, 1000 };
        ccSpcParam* d;
        d = GetSpcParam(sid);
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

        il = &GetSpcTradeList(pid)[n];
        il->category = -1;
        il->id = -1;
        il->num = 0;
    }

    void ccSaveData::DelNpcTradeList(int pid, int n)
    {
        ccItemList* il;

        il = &GetNpcTradeList(pid)[n];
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
        for (tn = 0; tn < std::ssize(bbsList); tn++) {
            for (mn = 0; mn < std::ssize(bbsList[0]); mn++) {
                if (bbsList[tn][mn] == 7) {
                    t = tn;
                    m = mn;
                    return;
                }
            }
        }
        if (this == saveData) {
            for (const ccSaveExtension::TableValue& v : saveExt.tableValues) {
                if (v.table == static_cast<int>(SaveTable::Bbs) && v.value == 7) {
                    t = v.id;
                    m = v.sub;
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
        if (fn) {
            if (fn < 161) {
                if (num / 32 < 6) {
                    ret = eventEntry[fn - 1][num / 32] & (1 << (num % 32));
                    if (ret) {
                        ret = 1;
                    }
                }
            }
        }

        return ret;
    }

    void ccSaveData::ClearEventEntry(int num)
    {
        int fn;

        fn = game->GetField();
        if (fn) {
            if (fn < 161) {
                if (num / 32 < 6) {
                    eventEntry[fn - 1][num / 32] &= ~(1 << (num % 32));
                }
            }
        }
    }

    void ccSaveData::SetGateList(int t, int n)
    {
        int i;

        gateList[t][n / 32] |= 1 << (n % 32);

        for (i = 0; i < std::ssize(gateOrderList[0]); i++) {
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

        for (i = 0; i < std::ssize(gateRecord[0]); i++) {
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
        for (i = 0; i < std::ssize(fountainRecord); i++) {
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

        for (i = 0; i < std::ssize(areaBan); i++) {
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

        for (i = 0; i < std::ssize(areaBan); i++) {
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

    // NPCs whose trade counts share ccSaveDataEx::pcTradeCount with party members 18-20
    struct TradeSpecialNpc {
        int id;
        int slot;
    };
    static constexpr TradeSpecialNpc kSpecialNpcs[] = { { 181, 3 }, { 180, 4 }, { 182, 5 }, { 183, 6 }, { 121, 7 }, { 120, 8 } };

    // Retail storage for a trade counter: party members 1-20 (charType & 4) and the NPCs below
    // (charType & 0x18). Others have no retail slot and are kept in the save extension.
    char* ccSaveData::TradeCountSlot(int charType, int id)
    {
        if (charType & 4) {
            if (id >= 1 && id < 18) {
                return &pcTradeCount[id - 1];
            }
            if (id >= 18 && id <= 20) {
                return &saveDataEx->pcTradeCount[id - 18];
            }
        }
        else if (charType & 0x18) {
            if (id >= 30 && id < 80) {
                return &pcTradeCount[id - 13];
            }
            for (const TradeSpecialNpc& npc : kSpecialNpcs) {
                if (npc.id == id) {
                    return &saveDataEx->pcTradeCount[npc.slot];
                }
            }
        }
        return nullptr;
    }

    // Extension key for a trade counter without a retail slot, or -1 for characters without one
    static int TradeCountKey(int charType, int id)
    {
        if (id < 0) {
            return -1;
        }
        if (charType & 4) {
            return 1 << 16 | id;
        }
        if (charType & 0x18) {
            return 2 << 16 | id;
        }
        return -1;
    }

    // -1 means no trade yet. Extension values are stored plus one so that unset reads as -1.
    int ccSaveData::CheckTradeCount(int charType, int id)
    {
        if (const char* slot = TradeCountSlot(charType, id)) {
            return *slot;
        }
        const int key = TradeCountKey(charType, id);
        return key >= 0 && this == saveData ? ccSaveTableValue(SaveTable::Trade, key) - 1 : -1;
    }

    void ccSaveData::SetTradeCount(int charType, int id, int n)
    {
        if (char* slot = TradeCountSlot(charType, id)) {
            *slot = n;
            return;
        }
        const int key = TradeCountKey(charType, id);
        if (key >= 0 && this == saveData) {
            ccSetSaveTableValue(SaveTable::Trade, key, n + 1);
        }
    }

    void ccSaveData::AddTradeCount(int charType, int id)
    {
        SetTradeCount(charType, id, std::min(CheckTradeCount(charType, id) + 1, kMaxTradeCount));
    }

    void ccSaveData::AddLvErosion(int n, float f)
    {
#ifdef IMOQ_DEBUG_BUILD
        // Debug mode: Data Drain leaves the bracelet's erosion alone, so a drain never risks the forced
        // game over it can roll at full erosion
        if (IMOQ_DEBUG_ON()) {
            static_cast<void>(n);
            static_cast<void>(f);
            return;
        }
#endif
        int erosionTbl[16] = { 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 20 };

        if (n < -5) {
            n = -5;
        }
        else if (n > 10) {
            n = 10;
        }

        n = erosionTbl[static_cast<int>(n + 5)];
        f *= n;
        erosion += static_cast<short>(static_cast<int>(f));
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

        if (r != (ro = GetTimeIdolRank())) {
            if (ro < 0) {
                ro = 4;
            }
            timeIdolRank = r;

            for (i = ro; i > r; i--) {
                imoq::CopyText(timeIdolRankStr[i][0], timeIdolRankStr[i - 1][0]);
                imoq::CopyText(timeIdolRankStr[i][1], timeIdolRankStr[i - 1][1]);
            }
        }
        imoq::CopyText(timeIdolRankStr[r][0], n);
        imoq::CopyText(timeIdolRankStr[r][1], t);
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
        for (i = 0; i < std::ssize(timeIdolRankStr); i++) {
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
        const int ret = GetMailStatus(num);
        if (ret == 1) {
            SetMailStatus(num, 2);
        }
        return ret;
    }

    // Appends mail `num` to the received order unless it is there already; returns false if it was
    static bool AddMailOrder(ccSaveData * sd, int num)
    {
        int free = -1;
        for (int no = 0;; no++) {
            const int mail = sd->GetMailOrder(no);
            if (mail == num) {
                return false;
            }
            if (mail < 0) {
                free = no;
                break;
            }
        }
        if (free < static_cast<int>(std::size(sd->mailOrderList))) {
            sd->mailOrderList[free] = num;
        }
        else if (sd == saveData) {
            ccSetSaveTableValue(SaveTable::MailOrder, free - std::size(sd->mailOrderList), num + 1);
        }
        return true;
    }

    void ccSaveData::NewMail(int num)
    {
        if (AddMailOrder(this, num)) {
            SetMailStatus(num, 1);
        }
    }

    void ccSaveData::ReadNewMail(int num)
    {
        if (AddMailOrder(this, num)) {
            SetMailStatus(num, 4);
        }
    }

    // Whether any received mail is new or unopened (status 1 or 2)
    bool ccSaveData::HasUnreadMail() const
    {
        for (char m : mailList) {
            if (m == 1 || m == 2) {
                return true;
            }
        }
        if (this == saveData) {
            for (const ccSaveExtension::TableValue& v : saveExt.tableValues) {
                if (v.table == static_cast<int>(SaveTable::Mail) && (v.value == 1 || v.value == 2)) {
                    return true;
                }
            }
        }
        return false;
    }

    // Enters time into the course's three best times; returns the rank (1 to 3), 4 within 30 of
    // the third, or 0
    int ccSaveData::SetGusoRaceRecord(int course, short time, short no)
    {
        int ret;
        int t;
        int d;
        ccGusoRaceRank* rank;
        ccGusoRaceRecord* def;
        int i;
        int j;

        ret = 0;
        t = 0;
        d = 0;
        rank = raceRank[course - 1];
        def = ccGetGusoRaceRecord(course);
        for (i = 0; i < 3; i++) {
            if (rank[i].time == 0) {
                t = def[d].time;
                d++;
            }
            else {
                t = rank[i].time;
            }

            if (time < t) {
                for (j = 2; j > i; j--) {
                    rank[j] = rank[j - 1];
                }

                rank[i].time = time;
                rank[i].npcNum = no;
                ret = i + 1;
                break;
            }
        }

        if (!ret && time - 30 < t) {
            ret = 4;
        }

        return ret;
    }

    ccItemList* ccSaveData::GetItemList(int n)
    {
        return (n >= 18) ? saveDataEx->GetItemList(n - 18) : itemList[n];
    }

    ccItemList* ccSaveData::GetSpcTradeList(int n)
    {
        return (n + 1 >= 18) ? saveDataEx->GetSpcTradeList(n - 17) : spcTradeList[n];
    }

    // Mutation's new NPCs follow the 48 of Infection
    int ccSaveData::GetNpcTradeIndex(int n)
    {
        if (n >= 145 && n < 154) {
            n -= 109;
        }
        else if (n == 181) {
            n = 48;
        }
        else if (n == 180) {
            n = 49;
        }
        else if (n == 182) {
            n = 50;
        }
        else if (n == 183) {
            n = 51;
        }
        else if (n == 121) {
            n = 52;
        }
        else if (n == 120) {
            n = 53;
        }
        else {
            n -= 30;
        }

        return n;
    }

    ccItemList* ccSaveData::GetNpcTradeList(int n)
    {
        n = GetNpcTradeIndex(n);
        return (n >= 48) ? saveDataEx->GetNpcTradeList(n - 48) : npcTradeList[n];
    }

    ccSkillList ccSaveData::GetSkillList(int n)
    {
        return (n >= 18) ? saveDataEx->GetSkillList(n - 18) : skillList[n];
    }

    int ccSaveData::GetTalkNum(int id)
    {
        if (id >= 18) {
            return saveDataEx->talkNum[id - 18];
        }

        return talkNum[id];
    }

    void ccSaveData::SetTalkNum(int id, int n)
    {
        if (id >= 18) {
            saveDataEx->talkNum[id - 18] = n;
        }
        else {
            talkNum[id] = n;
        }
    }

    static inline int GetPartyTimeEx(ccSaveDataEx * ex, int n)
    {
        return ex->partyTime[n];
    }

    int ccSaveData::GetPartyTime(int id)
    {
        return (id >= 18) ? GetPartyTimeEx(saveDataEx, id - 18) : partyTime[id - 1];
    }

    void ccSaveData::SetPartyTime(int id, int t)
    {
        if (id >= 18) {
            saveDataEx->partyTime[id - 18] = t;
        }
        else {
            partyTime[id - 1] = t;
        }
    }

    // Frames, up to 999:59:59
    inline void ccSaveDataEx::UpdatePartyTime(int n)
    {
        partyTime[n] += ccSys->GetFrameRate();
        if (partyTime[n] > imoq::kMaxPlayTimeFrames) {
            partyTime[n] = imoq::kMaxPlayTimeFrames;
        }
    }

    void ccSaveData::UpdatePartyTime(int id)
    {
        if (id >= 18) {
            saveDataEx->UpdatePartyTime(id - 18);
        }
        else {
            partyTime[id - 1] += ccSys->GetFrameRate();
            if (partyTime[id - 1] > 215999940) {
                partyTime[id - 1] = 215999940;
            }
        }
    }

    static inline int GetSpcPresentEx(ccSaveDataEx * ex, int n)
    {
        return ex->spcPresent[n];
    }

    int ccSaveData::GetSpcPresent(int id)
    {
        return (id >= 18) ? GetSpcPresentEx(saveDataEx, id - 18) : spcPresent[id - 1];
    }

    void ccSaveData::SetSpcPresent(int id, int n)
    {
        if (id >= 18) {
            saveDataEx->spcPresent[id - 18] = n;
        }
        else {
            spcPresent[id - 1] = n;
        }
    }

    void ccSaveData::AddSpcPresent(int id, int n)
    {
        if (id >= 18) {
            saveDataEx->AddSpcPresent(id - 18, n);
        }
        else {
            spcPresent[id - 1] += n;
            if (spcPresent[id - 1] > 9999999) {
                spcPresent[id - 1] = 9999999;
            }
        }
    }

    ccSpcParam* ccSaveData::GetSpcParam(int n)
    {
        return (n >= 18) ? saveDataEx->GetSpcParam(n - 18) : &spcParam[n];
    }

    ccSaveDataEx::ccSaveDataEx()
    {
        char* sdc;
        int i;

        sdc = (char*)this;
        for (i = 0; i < static_cast<int>(sizeof(ccSaveDataEx)); i++) {
            sdc[i] = 0;
        }
    }

    int ccSaveDataEx::GetFlagIndex(int id)
    {
        int ret;

        ret = -1;
        switch (id) {
        case 0:
            ret = 0;
            break;
        case 1:
            ret = 1;
            break;
        case 2:
            ret = 2;
            break;
        case 3:
            ret = 3;
            break;
        case 4:
            ret = 4;
            break;
        case 5:
            ret = 5;
            break;
        case 6:
            ret = 6;
            break;
        case 7:
            ret = 7;
            break;
        case 8:
            ret = 8;
            break;
        case 9:
            ret = 9;
            break;
        case 11:
            ret = 10;
            break;
        case 14:
            ret = 12;
            break;
        case -2:
            ret = 13;
            break;
        case -3:
            ret = 14;
            break;
        case -4:
            ret = 15;
            break;
        }

        return ret;
    }

    void ccSaveDataEx::ClearFlag()
    {
        int i;
        int j;

        for (i = 0; i < std::ssize(flag); i++) {
            for (j = 0; j < std::ssize(flag[0]); j++) {
                flag[i][j] = 0;
            }
        }
    }

    void ccSaveDataEx::SetFlag(int id, int n)
    {
        int ix;

        ix = GetFlagIndex(id);
        if (ix >= 0) {
            flag[ix][n / 32] |= 1 << (n % 32);
        }
    }

    int ccSaveDataEx::CheckFlag(int id, int n)
    {
        int ret;
        int ix;

        ret = 0;
        ix = GetFlagIndex(id);
        if (ix >= 0) {
            ret = flag[ix][n / 32] & (1 << (n % 32));
        }

        return ret;
    }

    const char* ccGetItemName(int category, int id)
    {
        const char* str;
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
        case kStockCategory:
            str = PC_StockName(id);
            break;
        }
        return str;
    }

    const char* ccGetItemName(ccItemList * il)
    {
        return ccGetItemName(il->category, il->id);
    }

    const char* ccGetItemComment(int category, int id)
    {
        const char* str;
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
        case kStockCategory:
            str = PC_StockText(id);
            break;
        }
        return str;
    }

    int ccGetItemIcon(int category, int id)
    {
        int ret = 0;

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
        case kStockCategory:
            ret = 8;
            break;
        }
        return ret;
    }

    int ccGetItemIcon(ccItemList * il)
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
        case kStockCategory:
            r = PC_StockWorth(id);
            break;
        }
        return r;
    }

    int ccGetItemPrice(ccItemList * il)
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

    namespace {

        struct EditCodeMap {
            char prefix;
            int category;
            bool isEquip;
        };

        constexpr EditCodeMap kItemEditCodeMap[] = {
            { '1', 0, true }, { '2', 1, true }, { '3', 2, true },   { '4', 3, true },   { '5', 4, true },   { '6', 5, true },   { 'H', 6, true },   { 'A', 7, true },
            { 'G', 8, true }, { 'B', 9, true }, { 'R', 10, false }, { 'D', 11, false }, { 'U', 12, false }, { 'X', 13, false }, { 'T', 14, false }, { 'E', 15, false },
        };

    } // namespace

    int ccGetItemEditCode(int code)
    {
        const char prefix = static_cast<char>(code >> 24);
        for (const auto& entry : kItemEditCodeMap) {
            if (entry.prefix != prefix) {
                continue;
            }
            int low = code & 0xFFFFFF;
            if (entry.isEquip) {
                auto table = ccGetEquipTable(entry.category);
                for (std::size_t i = 0; i < table.size(); ++i) {
                    if (table[i].code == code) {
                        low = static_cast<int>(i);
                        break;
                    }
                }
            }
            else {
                auto table = ccGetItemTable(entry.category);
                for (std::size_t i = 0; i < table.size(); ++i) {
                    if (table[i].code == code) {
                        low = static_cast<int>(i);
                        break;
                    }
                }
            }
            return (entry.category << 16) | low;
        }

        return 0;
    }

#include "pc_text.h"
#include "source/sdmng_registry.inc"
