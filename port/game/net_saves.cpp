// Server-side saves (docs/server-scripting.md): a dedicated server that keeps players' characters
// (--server-saves). The player's game plays the server's copy of their character there, and saves
// it there, so a save file edited at home has no effect on that server.
//
// Logging into The World (toppage.cpp: the desktop's "The World") with such a server: the
// character it keeps is loaded in place of the card's (as the title's Continue loads one), or, the
// first time, the card's is sent to it (checked: PC_CharacterCheck) and from then on it's the
// server's. The card's save is kept aside, and put back when Kite is at the desktop again: the
// memory card never gets the server's character. Saving in The World (the save system's write,
// sdmng.cpp) sends the save to the server instead of the card; the server checks it against the
// one it keeps and keeps it, or refuses it (and says why).
#include "portability.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int PC_NetItemValid(int category, int id);    // net_valid.cpp
extern "C" int PC_NetWeaponValid(int job, int weapon);
extern "C" int PC_NetArmourValid(int slot, int id);
extern "C" void imoq_party_notice(const char* text);
void PC_SaveLoaded(); // body.cpp

namespace {

bool g_active;              // the server's character is the one in play
bool g_in_world;            // Kite logged into The World (PC_WorldEnter) and not back at the desktop
unsigned char* g_local;     // the card's save, kept aside while it is
int g_local_size;
bool g_first;               // ours was sent as the server's first: a refusal ends the session
int g_wait;                 // frames waited for the server's character
bool g_said_wait;

void notice(const char* text)
{
    ps2_log("[characters] %s", text);
    imoq_party_notice(text);
}

// The save as a server keeps it: the four volumes' slot (the PS2's layout: sdmng.cpp, WriteSlot),
// then its extension (savext.h); *size its bytes.
const int kFileMax = PC_SAVE_SLOT_FILE_SIZE + kSaveExtensionMaxBytes;

unsigned char* pack_current(int* size)
{
    unsigned char* f = (unsigned char*)malloc(kFileMax);
    ccSyncExtensionToSave();
    PC_SaveDataPack(saveData, f);
    PC_SaveDataExPack(saveDataEx, f + PC_SAVE_FILE_SIZE);
    int ext = saveExt.Write(f + PC_SAVE_SLOT_FILE_SIZE, kSaveExtensionMaxBytes);
    *size = PC_SAVE_SLOT_FILE_SIZE + (ext > 0 ? ext : 0);
    return f;
}

// ... and one taken into the game: that, or Infection's layout alone (a server's from before the
// four volumes: taken as the load screen takes an earlier volume's, sdmng.cpp: ReadSlot)
void unpack(const unsigned char* f, int size)
{
    if (size >= PC_SAVE_SLOT_FILE_SIZE) {
        PC_SaveDataUnpack(saveData, f);
        PC_SaveDataExUnpack(saveDataEx, f + PC_SAVE_FILE_SIZE);
        saveExt.Read(f + PC_SAVE_SLOT_FILE_SIZE, size - PC_SAVE_SLOT_FILE_SIZE);
    }
    else {
        saveData->Init(1);
        PC_SaveDataUnpack(saveData, f);
        saveExt.Clear();
    }
    ccSyncExtensionFromSave();
}

} // namespace

// Whether a save (the file's layout) may be a server's character: what the game itself keeps in
// range (items it knows, 1 to 99 of each; levels 1 to 99; GP to 9,999,999; Kite's equipment), and,
// given the one the server keeps (before), the same character (the player's name). Why not, in why.
// (The server's network thread calls it: the game's heap isn't for it, so the saves are unpacked
// into buffers of its own.)
extern "C" int PC_CharacterCheck(const unsigned char* file, const unsigned char* before, char* why, int size)
{
    static char now_buf[sizeof(ccSaveData)] __attribute__((aligned(16)));
    static char was_buf[sizeof(ccSaveData)] __attribute__((aligned(16)));
    memset(now_buf, 0, sizeof now_buf);
    memset(was_buf, 0, sizeof was_buf);
    ccSaveData* sd = (ccSaveData*)now_buf;
    ccSaveData* was = before ? (ccSaveData*)was_buf : 0;
    PC_SaveDataUnpack(sd, file);
    if (was) {
        PC_SaveDataUnpack(was, before);
    }
    why[0] = 0;
    for (int p = 0; p < 18 && !why[0]; p++) {
        for (int i = 0; i < 40; i++) {
            const ccItemList& it = sd->itemList[p][i];
            if (it.id < 0) {
                continue; // (an empty slot)
            }
            int num = (unsigned char)it.num;
            if (!PC_NetItemValid(it.category, it.id)) {
                snprintf(why, size, "an item the game doesn't have (%d:%d)", it.category, it.id);
                break;
            }
            if (num < 1 || num > 99) {
                snprintf(why, size, "%d of an item (%d:%d): the game keeps 1 to 99", num, it.category, it.id);
                break;
            }
        }
    }
    for (int i = 0; i < 320 && !why[0]; i++) {
        int n = (unsigned char)sd->impItemList[i];
        if (n > 99 || (n > 0 && !PC_NetItemValid(15, i))) {
            snprintf(why, size, "%d of a key item (15:%d): the game keeps up to 99 of those it has", n, i);
        }
    }
    for (int p = 0; p < 18 && !why[0]; p++) {
        const ccSpcParam& c = sd->spcParam[p];
        if (c.base.level < 0 || c.base.level > 99 || (p == 0 && c.base.level < 1)) {
            snprintf(why, size, "a level out of the game's range (%d)", c.base.level);
        }
        else if (c.base.gold < 0 || c.base.gold > 9999999) {
            snprintf(why, size, "more GP than the game allows (%d)", c.base.gold);
        }
        else if (c.maxHP < 0 || c.maxSP < 0) {
            snprintf(why, size, "a character's HP or SP out of range");
        }
    }
    if (!why[0]) {
        const ccSpcParam& k = sd->spcParam[0];
        if (!PC_NetWeaponValid(k.job, k.equipment.weapon) || !PC_NetArmourValid(0, k.equipment.head) || !PC_NetArmourValid(1, k.equipment.body)
            || !PC_NetArmourValid(2, k.equipment.arm) || !PC_NetArmourValid(3, k.equipment.leg)) {
            snprintf(why, size, "equipment the game doesn't have");
        }
    }
    if (!why[0] && was && strncmp(sd->plName, was->plName, sizeof sd->plName) != 0) {
        snprintf(why, size, "a different character than the one this server keeps");
    }
    return why[0] == 0;
}

// toppage.cpp, as Kite logs into The World: 1 to wait (the server's character isn't here yet),
// else 0 and go on, with the server's character in place if it keeps one.
int PC_WorldEnter()
{
    int state = imoq_character_state();
    if (state == 0 || g_active) {
        g_wait = 0;
        g_in_world = true;
        return 0;
    }
    if (state == 1) {
        if (++g_wait < 600) { // (up to ten seconds for it; said after two, joining any server takes a moment)
            if (g_wait > 120 && !g_said_wait) {
                g_said_wait = true;
                notice("Waiting for the server's copy of your character...");
            }
            return 1;
        }
        notice("The server didn't send your character: playing your own save.");
        g_wait = 0;
        g_in_world = true;
        return 0;
    }
    g_wait = 0;
    g_said_wait = false;
    g_in_world = true;
    free(g_local);
    g_local = pack_current(&g_local_size); // the card's, put back at the desktop
    if (state == 3) {
        unsigned char* f = (unsigned char*)malloc(kFileMax);
        int n = imoq_character_take(f, kFileMax);
        if (!n) {
            free(f);
            return 0;
        }
        unpack(f, n);
        free(f);
        saveData->LoadGame(); // (as the title's Continue: names and settings from the save)
        PC_SaveLoaded();
        g_active = true;
        g_first = false;
        notice("This server keeps your character: you play its copy, and save here.");
        return 0;
    }
    // (state 2) Its first time here: ours becomes the server's.
    if (imoq_character_send(1, g_local, g_local_size)) {
        g_active = true;
        g_first = true;
        notice("This server keeps players' characters: sending it yours...");
    }
    return 0;
}

// mother.cpp, --quick-start's login: as PC_WorldEnter, waiting here (the game's loop isn't running).
void PC_QuickWorldEnter()
{
    while (PC_WorldEnter()) {
        imoq_sleep_ms(16);
    }
}

// toppage.cpp, the desktop showing: the card's save back in play, if the server's was.
void PC_WorldLeft()
{
    g_in_world = false;
    if (!g_active) {
        return;
    }
    g_active = false;
    if (g_local) {
        unpack(g_local, g_local_size);
        saveData->LoadGame();
        PC_SaveLoaded();
        ps2_log("[characters] back at the desktop: your own save again");
    }
}

// sdmng.cpp, the save system writing a save: 0 to write it to the card as usual; else the result
// to show (0x101C saved, 0x201D failed), the save having gone to the server.
int PC_ServerSave()
{
    if (!g_active) {
        return 0;
    }
    if (imoq_character_state() == 0) {
        notice("Not with the server that keeps this character: it can't be saved.");
        return 0x201D;
    }
    int n;
    unsigned char* f = pack_current(&n);
    int sent = imoq_character_send(0, f, n);
    free(f);
    if (!sent) {
        notice("The save couldn't be sent to the server.");
        return 0x201D;
    }
    ps2_log("[characters] the save went to the server");
    return 0x101C;
}

// Each frame (net_presence.cpp): what the server said of what we sent.
void PC_CharacterFrame()
{
    char why[160];
    int r;
    while ((r = imoq_character_reply(why, sizeof why)) != 0) {
        char line[220];
        if (r == 1) {
            notice(g_first ? "The server keeps your character now: you save here, not on your card." : "Saved on the server.");
            g_first = false;
        }
        else if (g_first) {
            snprintf(line, sizeof line, "The server refused your character: %s. Leaving it.", why);
            notice(line);
            g_active = false; // (it's our own save in play: it stays ours, saved to the card)
            g_first = false;
            imoq_online_leave(); // (a server that keeps characters plays only with those it has)
        }
        else {
            snprintf(line, sizeof line, "The server refused the save: %s.", why);
            notice(line);
        }
    }
    // Joined in The World, our own save in play: such a server plays only its own characters.
    if (g_in_world && !g_active && imoq_character_state() >= 2) {
        notice("This server keeps players' characters: log out to the desktop, then into The World with it.");
        imoq_online_leave();
    }
}
