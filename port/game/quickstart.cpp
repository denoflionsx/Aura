// Debug: --quick-start (IMOQ_QUICK_START=N): skip the title and the desktop, load memory card
// file N (1 if just set) and log straight into The World, as the desktop's "The World" does
// (toppage.cpp: ccThToppageCtrl::_Exit: request 5, then the save's last town).
//
// mother.cpp asks here once, where the game would first show its title (a soft reset goes to the
// title as usual). The file is read as the load screen does (sdmng.cpp, process 6), without the
// load screen's checksum check against the card's file list, which only it reads, then set up
// as the title's Continue does (ccSaveData::LoadGame: the save's pointers, such as the
// characters' names, point into this game).
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/sdmng.h"
#include "source/constants.h"
#include "source/mcard.h"
#include "source/mother.h"
#include "system/sysmem.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);
extern int volumeNum; // mother.cpp: which volume's save folder


// 1: the save is loaded, log in; 0: show the title as usual.
int PC_QuickStart()
{
    static int asked;
    if (asked) {
        return 0;
    }
    asked = 1;
    const char* e = getenv("IMOQ_QUICK_START");
    if (!e || !*e || *e == '0') {
        return 0;
    }
    int file = atoi(e) >= 1 && atoi(e) <= 12 ? atoi(e) : 1;
    if (!ccMc || !saveData || !saveSys) {
        ps2_log("[quick] no memory card: showing the title");
        return 0;
    }
    saveData->NewGame(1); // as the title does before any load (mother.cpp: ccSetupDemo): the cast's name buffers
    // As the load screen reads it (sdmng.cpp: ReadInfo, then ReadSlot), the four-volume folder
    // first, then the volumes' own (Infection's saves among them)
    saveSys->port = 0;
    saveSys->fileNum = file - 1;
    int ret = 0x2018;
    for (int vol = imoq::kUnifiedSaveVolume; vol >= 1 && ret != 0x1017; vol--) {
        if (saveSys->ReadInfo(vol) && (vol == imoq::kUnifiedSaveVolume ? saveSys->GetInfo(file - 1) : saveSys->GetInfoPrev(file - 1))->status) {
            ret = saveSys->ReadSlot(vol);
        }
    }
    if (ret != 0x1017) {
        ps2_log("[quick] memory card file %d did not load: showing the title", file);
        return 0;
    }
    saveData->LoadGame(); // as the title's Continue does (demo.cpp): names and settings from the save

    // IMOQ_TEST_TOWN=N (testing): into that root town (0 Mac Anu, 1 Dun Loireag, ...), not the save's last
    if (const char* town = getenv("IMOQ_TEST_TOWN"); town && *town >= '0' && *town <= '5') {
        saveData->lastTown = *town - '0';
    }
    ps2_log("[quick] loaded memory card file %d; logging into The World (town %d)", file, saveData->lastTown);
    return 1;
}

// Enter the save's last town.
void PC_QuickEnterWorld()
{
    game->ChangeRequest(5, 8);
    game->ChangeArea(0, saveData->lastTown);
}
