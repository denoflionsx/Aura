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
#include "source/savext.h"
#include "source/constants.h"
#include "source/mcard.h"
#include "source/mother.h"
#include "pc_desktop.h"
#include "system/sysmem.h"
#include "stdlib.h"
#include "stdio.h"
#include "string.h"
#include "randomizer.h"

extern "C" void ps2_log(const char* fmt, ...);
extern int volumeNum; // mother.cpp: which volume's save folder

void PC_SaveLoaded();  // port/game/body.cpp: Kite's body follows the loaded save
void PC_StoryDump();   // port/game/net_saves.cpp: IMOQ_STORY_DUMP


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
    if (!saveData || !saveSys || !ccMc) {
        ps2_log("[quick] no memory card: showing the title");
        return 0;
    }
    saveData->NewGame(1); // as the title does before any load (mother.cpp: ccSetupDemo): the cast's name buffers
    // As the load screen reads it (sdmng.cpp: ReadInfo, then ReadSlot), the four-volume folder
    // first, then the volumes' own (Infection's saves among them)
    saveSys->port = 0;
    saveSys->fileNum = file - 1;
    int ret = 0x2018;
    for (int vol = imoq::kUnifiedSaveVolume; ccMc && vol >= 1 && ret != 0x1017; vol--) {
        if (saveSys->ReadInfo(vol) && (vol == imoq::kUnifiedSaveVolume ? saveSys->GetInfo(file - 1) : saveSys->GetInfoPrev(file - 1))->status) {
            ret = saveSys->ReadSlot(vol);
        }
    }
    if (ret != 0x1017) {
        ps2_log("[quick] memory card file %d did not load: showing the title", file);
        return 0;
    }
    saveData->LoadGame(); // as the title's Continue does (demo.cpp): names and settings from the save
    PC_SaveLoaded();
    PC_StoryDump();

    // IMOQ_TEST_TOWN=N (testing): into that root town (0 Mac Anu, 1 Dun Loireag, ...), not the save's last
    if (const char* town = getenv("IMOQ_TEST_TOWN"); town && *town >= '0' && *town <= '5') {
        saveData->lastTown = *town - '0';
    }
    ps2_log("[quick] loaded memory card file %d; logging into The World (town %d)", file, saveData->lastTown);
    return 1;
}

// Into The World, as the quick start goes (mother.cpp, or the desktop after The World's sign-in):
// the save's last town.
void PC_QuickWorldEnter(); // port/game/net_saves.cpp: a server's character in place of the card's

void PC_QuickEnterWorld()
{
    PC_QuickWorldEnter();
    game->ChangeRequest(5, 8);
    game->ChangeArea(0, saveData->lastTown);
}

// Whether the quick start goes by the desktop first: The World's sign-in (alone, hosting, joining:
// pc_desktop.h) is to be made, and only the desktop has it. Then the desktop opens The World by
// itself (PC_QuickWorldTake, desktopMode.cpp), and its sign-in goes on into the town. Not for a
// session already running (--host, --join) or a build without the sign-in.
static int g_quick_world;

int PC_QuickSignInFirst()
{
    if (imoq_dt_world_skip() && !PC_RandomizerFirst()) {
        return 0;
    }
    g_quick_world = 1;
    imoq_dt_world_auto(); // (a server's character: the one played last, or --slot's)
    ps2_log("[quick] by the desktop: The World's sign-in first");
    return 1;
}

int PC_QuickWorldTake()
{
    int w = g_quick_world;
    g_quick_world = 0;
    return w;
}
