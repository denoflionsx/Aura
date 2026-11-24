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

extern "C" void ps2_log(const char* fmt, ...);
extern int volumeNum; // mother.cpp: which volume's save folder

// A dedicated server that can't log into The World stops, saying why, rather than running on at the
// title: a hub's instances start from its memory card, so none could run a place, and every player
// entering one waited out its timeouts (a minute a loading screen, a tester's server).
// The save a dedicated server logs in with when its memory card has none (the harness's test save,
// named "Server"): a server needs no save of its own to run.
static const unsigned char kServerSave[] = {
#include "server_save.inc"
};
typedef char check_server_save_size[sizeof(kServerSave) == PC_SAVE_FILE_SIZE ? 1 : -1];

static void server_cannot_start(const char* why)
{
    ps2_log("[server] can't start: %s", why);
    fprintf(stderr, "\nIMOQ server: can't start: %s\n\n", why);
    fflush(0);
    _Exit(2); // (not exit: static destructors would wait on the threads still running)
}
void PC_SaveLoaded();  // port/game/body.cpp: Kite's body follows the loaded save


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
    bool server = getenv("IMOQ_SERVER") != 0;
    if (!saveData || !saveSys || (!ccMc && !server)) {
        ps2_log("[quick] no memory card: showing the title");
        if (server) {
            server_cannot_start("the game's save data isn't set up");
        }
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
    if (ret != 0x1017 && server) {
        // A server with no save of its own logs in with the built-in one: an Infection save, taken
        // as the load screen takes an earlier volume's (sdmng.cpp: ReadSlot)
        ccSaveData* sd = static_cast<ccSaveData*>(ccMalloc(sizeof(ccSaveData)));
        PC_SaveDataUnpack(sd, kServerSave);
        saveData->Init(1);
        *saveData = *sd;
        ccFree(sd);
        saveExt.Clear();
        ccSyncExtensionFromSave();
        ps2_log("[server] memory card file %d holds no save: logging in with the built-in one", file);
        ret = 0x1017;
    }
    if (ret != 0x1017) {
        ps2_log("[quick] memory card file %d did not load: showing the title", file);
        if (server) {
            char why[160];
            snprintf(why, sizeof why, "memory card file %d holds no save: a server logs in with one (any save that reaches a town; docs/server-admins.md)", file);
            server_cannot_start(why);
        }
        return 0;
    }
    saveData->LoadGame(); // as the title's Continue does (demo.cpp): names and settings from the save
    PC_SaveLoaded();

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
// session already running (--host, --join), a dedicated server, or a build without the sign-in.
static int g_quick_world;

int PC_QuickSignInFirst()
{
    if (getenv("IMOQ_SERVER") || imoq_dt_world_skip()) {
        return 0;
    }
    g_quick_world = 1;
    ps2_log("[quick] by the desktop: The World's sign-in first");
    return 1;
}

int PC_QuickWorldTake()
{
    int w = g_quick_world;
    g_quick_world = 0;
    return w;
}
