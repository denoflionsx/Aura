// Autosave (issue #7): when Kite leaves a town for a field or a dungeon, or comes back to one, the
// game saves by itself to one of the memory card's last files, kept in rotation, with no save screen
// (Aura Settings, Game: Autosave, and how many files it keeps). Off by default.
//
// It runs the save screen's steps without the screen (menu.cpp RecordMenu: ccSaveSys's requests,
// the card's overwrite question answered Yes, its notices confirmed), once the new place is up and
// nothing else is going on (no menu, no event, no battle, Kite free), with the world held still as
// a save point holds it. A file in its range that holds a save it didn't write is the player's own
// and is never overwritten. The result goes to the overlay's notice and UI mods' on("autosave").
#include <chrono> // (first: the game's headers define abs)
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/sdmng.h"
#include "source/party.h"
#include "string.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int imoq_autosave_config(int* files);        // port/host/config_file.cpp: 0 off, 1 leaving, 2 entering, 3 both; how many files
extern "C" int imoq_autosave_owned(int file);           // ... the files autosave wrote (from 0)
extern "C" void imoq_autosave_mark(int file);
extern "C" int imoq_autosave_next();                    // ... the rotation's next turn
extern "C" void imoq_autosave_set_next(int n);
extern "C" void imoq_autosave_done(int file, int ok, const char* why); // port/ps2/ui_state.cpp: the notice and on("autosave")
int PC_UiPersonalReady();                               // port/game/ui_actions.cpp
void PC_AutosaveHold(int on);                           // menu.cpp: the world held still (as a save point), or let go
int PC_FixedTicks();
bool PC_ServerCharacter();                              // net_saves.cpp
bool PC_ServerGone();                                   // ... its server gone: the player is told once

namespace {

int g_prev_area = -2;   // the place last seen (game->area)
int g_pending = 0;      // a save asked for by a change of place
int g_quiet = 0;        // ticks the place has been calm since
int g_step = 0;         // the save's step, 0 none
int g_file = -1;        // the file it writes (0-11)
int g_wait = 0;         // ticks in this step
int g_turn = 0;         // the rotation's turn it's taking
int g_held = 0;
bool g_server = false;  // a server's character is saved: there, not to the file
std::chrono::steady_clock::time_point g_began; // (the trace's times)

void finish(int ok, const char* why)
{
    if (g_step >= 2) {
        saveSys->EndReq();
    }
    if (g_held) {
        PC_AutosaveHold(0);
        g_held = 0;
    }
    if (ok && !g_server) {
        imoq_autosave_mark(g_file); // (a server's character went to its server: the file is as it was)
    }
    ps2_log("[autosave] %s%s%s (file %d)", ok ? "saved" : "not saved", why ? ": " : "", why ? why : "", g_file + 1);
    imoq_autosave_done(g_file, ok, why);
    g_step = 0;
    g_pending = 0;
}

// The file this turn writes: the rotation's (the last `files` files, newest turn first), skipping
// any that hold a save autosave didn't write. -1 when all of them do.
int pick_file(int files, int* turn)
{
    int next = imoq_autosave_next();
    for (int k = 0; k < files; k++) {
        int t = (next + k) % files;
        int file = 11 - t;
        ccSaveDataInfo* info = saveSys->GetInfo(file);
        if (!info->status || imoq_autosave_owned(file)) {
            *turn = t;
            return file;
        }
    }
    return -1;
}

} // namespace

// sdmng.cpp, the save system writing a save: whether it's an autosave's.
bool PC_AutosaveWriting()
{
    return g_step != 0;
}

// The game's menu thread, each pass (menu.cpp, beside UI mods' actions).
void PC_AutosavePoll()
{
    if (!game || !saveSys || !ccMenu || !saveData) {
        return;
    }
    int ticks = PC_FixedTicks();
    int area = game->area;
    if (g_step == 0) {
        int files = 3;
        int mode = imoq_autosave_config(&files);
        bool town = area == 0, out = area == 1 || area == 2;
        bool was_town = g_prev_area == 0, was_out = g_prev_area == 1 || g_prev_area == 2;
        // IMOQ_TEST_AUTOSAVE=N (docs/testing.md): a save as if the place had just changed, N ticks
        // into the first town or field, with the setting as it is (or both ways when it's off)
        static int test_at = getenv("IMOQ_TEST_AUTOSAVE") ? atoi(getenv("IMOQ_TEST_AUTOSAVE")) : -1;
        static int test_ticks = 0;
        static bool test_on = false; // (until its save is under way: the setting may be off)
        if (test_at >= 0 && (town || out) && (test_ticks += ticks) >= test_at) {
            test_at = -1;
            g_pending = files;
            test_on = true;
            g_prev_area = area;
            g_quiet = 0;
            ps2_log("[autosave] test: a save asked for (IMOQ_TEST_AUTOSAVE)");
        }
        test_on = test_on && g_pending;
        mode = !mode && test_on ? 3 : mode;
        if (area != g_prev_area) {
            if ((mode & 1) && was_town && out) {
                g_pending = files; // (left a town: saved once the field or dungeon is up)
            }
            else if ((mode & 2) && was_out && town) {
                g_pending = files; // (back in a town)
            }
            g_prev_area = area;
            g_quiet = 0;
        }
        if (!g_pending) {
            return;
        }
        if (!mode || !(town || out)) {
            g_pending = 0;
            return;
        }
        // Not in the opening: while Orca (cast member 2) is in the party, before Skeith's Data
        // Drain puts him in a coma, a save could keep him on for the early game (#7). He never
        // joins again afterwards.
        for (int i = 0; i < 3; i++) {
            if (ccPartyManager.memberChar[i] && ccPartyManager.memberID[i] == 2) {
                ps2_log("[autosave] not now: Orca is in the party (the opening)");
                g_pending = 0;
                return;
            }
        }
        // Calm: no menu, no event, no battle, Kite free to move (the Personal menu could open),
        // for a moment.
        bool calm = ccMenu->CheckMenuType() == -1 && !game->inBattle && eventMng && !eventMng->puppetShow && PC_UiPersonalReady();
        g_quiet = calm ? g_quiet + ticks : 0;
        if (g_quiet < 90) {
            return;
        }
        if (PC_ServerGone()) {
            ps2_log("[autosave] not saved: disconnected from the server that keeps this character");
            g_pending = 0;
            return;
        }
        PC_AutosaveHold(1);
        g_held = 1;
        g_began = std::chrono::steady_clock::now();
        saveSys->StartReq(3);
        g_step = 1;
        g_wait = 0;
        return;
    }
    g_wait += ticks;
    int pn = saveSys->GetResult();
    static const bool trace = getenv("IMOQ_AUTOSAVE_TRACE") != 0;
    static int last_pn = -1, last_step = -1;
    if (trace && (pn != last_pn || g_step != last_step)) {
        ps2_log("[autosave] step %d result %#x (%d) at %d ms", g_step, pn, saveSys->result,
            (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_began).count());
        last_pn = pn;
        last_step = g_step;
    }
    // The card's own questions and notices, as the save screen's player would answer them.
    if (g_step >= 4 && (pn & 0x8000)) {
        saveSys->NextProccess(1); // (overwrite this file: yes, it's autosave's)
        g_wait = 0;
        return;
    }
    if ((pn & 0x3000) && g_wait > 0) {
        saveSys->NextProccess(0); // (a notice: confirmed)
        g_wait = 0;
        return;
    }
    if (g_wait > 60 * 20) {
        finish(0, "the memory card didn't answer");
        return;
    }
    switch (g_step) {
    case 1: // (as RecordMenu: the card's choice asked for, then the card read)
        if (g_wait > 0) {
            saveSys->SlotSelectReq();
            g_step = 2;
            g_wait = 0;
        }
        break;
    case 2:
        if (g_wait > 0) {
            saveSys->LoadInfoReq(0);
            g_step = 3;
            g_wait = 0;
        }
        break;
    case 3: // (the card read: its files known)
        if (saveSys->result == 1) {
            g_file = pick_file(g_pending, &g_turn);
            if (g_file < 0) {
                finish(0, "its files hold your own saves");
                return;
            }
            g_server = PC_ServerCharacter();
            saveSys->SaveSelectReq();
            g_step = 4;
            g_wait = 0;
        }
        else if ((pn & 0xFFF) == 0 && g_wait > 30) {
            finish(0, "no memory card");
        }
        break;
    case 4: // (the file list up: the file chosen)
        if (saveSys->result == 0x19) {
            saveSys->SaveDataReq(g_file);
            g_step = 5;
            g_wait = 0;
        }
        break;
    case 5: // (written)
        if (saveSys->result == 1 && g_wait > 0) {
            g_step = 6;
            g_wait = 0;
        }
        else if ((pn & 0xFFF) == 0 && g_wait > 30) {
            finish(0, "the memory card refused it");
        }
        break;
    case 6:
        if (saveSys->result == 1) {
            imoq_autosave_set_next((g_turn + 1) % (g_pending > 0 ? g_pending : 3));
            finish(1, 0);
        }
        break;
    }
}
