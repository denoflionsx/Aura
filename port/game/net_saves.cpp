// Server-side saves (docs/server-scripting.md): the mmo server keeps players' characters. The player's game plays the server's copy of their character there, and saves
// it there, so a save file edited at home has no effect on that server.
//
// Logging into The World (toppage.cpp: the desktop's "The World") with such a server: the
// character it keeps is loaded in place of the card's (as the title's Continue loads one), or, the
// first time, the card's is sent to it (checked there) and from then on it's the
// server's. The card's save is kept aside, and put back when Kite is at the desktop again: the
// memory card never gets the server's character. Saving in The World (the save system's write,
// sdmng.cpp) sends the save to the server instead of the card; the server checks it against the
// one it keeps and keeps it, or refuses it (and says why).
//
// And without being asked (PC_KeepUp): what was changed is sent within seconds, so leaving without
// saving undoes nothing (an item given away in a trade came back with the old save: two of it).
#include "portability.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "string.h"
#include "stdio.h"
#include "pc_memory.h"
#include "../net/presence.h"

#include "source/party.h"

#include <deque>
#include <cstdlib>
#include <vector>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" void imoq_party_notice(const char* text);
void PC_SaveLoaded(); // body.cpp
void PC_SaveOwnStory(int on); // net_story.cpp
int PC_NetTradeOffering();    // net_trade.cpp
extern "C" unsigned imoq_clock_ms();

namespace {

bool g_active;              // the server's character is the one in play
int g_serial;               // which of the session's characters it is (imoq_character_serial)
bool g_in_world;            // Kite logged into The World (PC_WorldEnter) and not back at the desktop
unsigned char* g_local;     // the card's save, kept aside while it is
int g_local_size;
bool g_first;               // ours was sent as the server's first: a refusal ends the session
int g_wait;                 // frames waited for the server's character
bool g_said_wait;
std::deque<bool> g_sent_quiet; // the saves sent and not answered yet: by itself (no notice), or the player's
unsigned long long g_kept;     // what the character has (belongings) as last sent
bool g_kept_known;
unsigned g_changed_ms;         // when that first differed, 0 not
unsigned g_last_ms;            // the last save sent
unsigned long long g_seen;     // ... as last looked at
unsigned g_seen_ms;            // ... when it last changed
char g_last_refusal[160];      // an automatic save's refusal, said once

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
    unsigned char* f = static_cast<unsigned char*>(ps2_malloc(kFileMax));
    ccSyncExtensionToSave();
    PC_SaveDataPack(saveData, f);
    PC_SaveDataExPack(saveDataEx, f + PC_SAVE_FILE_SIZE);
    int ext = saveExt.Write(f + PC_SAVE_SLOT_FILE_SIZE, kSaveExtensionMaxBytes);
    *size = PC_SAVE_SLOT_FILE_SIZE + (ext > 0 ? ext : 0);
    return f;
}

// What a save left unsent could bring back or lose: the bags, the Elf's storage, key items, and each
// character's GP, EXP, level and equipment.
unsigned long long belongings()
{
    unsigned long long h = 14695981039346656037ull;
    auto add = [&](const void* p, size_t n) {
        for (const unsigned char* b = (const unsigned char*)p; n--; b++) {
            h = (h ^ *b) * 1099511628211ull;
        }
    };
    add(saveData->itemList, sizeof saveData->itemList);
    std::span<ccItemList> storage = saveData->GetPlItemList();
    add(storage.data(), storage.size_bytes());
    std::span<char> keys = saveData->KeyItems();
    add(keys.data(), keys.size_bytes());
    for (const auto& p : saveData->spcParam) {
        add(&p.base.level, sizeof p.base.level);
        add(&p.base.gold, sizeof p.base.gold);
        add(&p.base.exp, sizeof p.base.exp);
        add(&p.equipment, sizeof p.equipment);
    }
    return h;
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

std::vector<unsigned char> PC_NetStoryCapture(); // net_story.cpp

// IMOQ_STORY_DUMP=DIR (a test aid, docs/environment.md): the save just loaded, as a server keeps
// it (pack_current), to DIR/<name>_<hours>h<minutes>.save, and the story the game reads from it
// (net_story.cpp's capture, "STB1") beside it as .stb1: the mmo server's story reader
// (imoq_data::story) must read the same story from the .save. A server's kept character, as it
// was sent (the server's story written into it, milestone 7d3), is dumped as <name>_kept_....
static void story_dump(const char* tag)
{
    const char* dir = std::getenv("IMOQ_STORY_DUMP");
    if (!dir || !*dir) {
        return;
    }
    int n;
    unsigned char* f = pack_current(&n);
    std::vector<unsigned char> story = PC_NetStoryCapture();
    char name[24] = {};
    const char* kite = saveData->spcParam[0].base.name;
    snprintf(name, sizeof name, "%s", kite && *kite ? kite : "save");
    for (char* c = name; *c; c++) {
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) {
            *c = '_';
        }
    }
    char base[512];
    snprintf(base, sizeof base, "%s/%s_%s%dh%02d", dir, name, tag, saveData->playTime / 216000, saveData->playTime / 3600 % 60);
    char path[540];
    snprintf(path, sizeof path, "%s.save", base);
    FILE* a = fopen(path, "wb");
    snprintf(path, sizeof path, "%s.stb1", base);
    FILE* b = fopen(path, "wb");
    if (a && b) {
        fwrite(f, 1, n, a);
        fwrite(story.data(), 1, story.size(), b);
        ps2_log("[story] IMOQ_STORY_DUMP: %s.save (%d bytes) and .stb1 (%d bytes)", base, n, (int)story.size());
    }
    else {
        ps2_log("[story] IMOQ_STORY_DUMP: couldn't write %s.save/.stb1", base);
    }
    if (a) {
        fclose(a);
    }
    if (b) {
        fclose(b);
    }
    ps2_free(f);
}

void PC_StoryDump()
{
    story_dump("");
}

void ccEventFlagSet(int grp); // evmng.cpp

// IMOQ_STORY_FLAGSET=DIR (a test aid, docs/environment.md): once in a town, the save as it is
// (DIR/base.save), then, for each event group, the game's own ccEventFlagSet (every step at level
// 1: flags only) on a fresh copy of it, written as DIR/<group>.save when it changed anything. The
// mmo server's level-1 interpreter (imoq_world::story) must make the same changes.
void PC_StoryFlagSetDump()
{
    static bool done;
    const char* dir = std::getenv("IMOQ_STORY_FLAGSET");
    if (done || !dir || !*dir) {
        return;
    }
    done = true;
    int n;
    unsigned char* base = pack_current(&n);
    char path[512];
    snprintf(path, sizeof path, "%s/base.save", dir);
    FILE* f = fopen(path, "wb");
    if (!f) {
        ps2_log("[story] IMOQ_STORY_FLAGSET: couldn't write %s", path);
        ps2_free(base);
        return;
    }
    fwrite(base, 1, n, f);
    fclose(f);
    int changed = 0;
    for (int grp = 0; grp < 500; grp++) {
        ccEventFlagSet(grp);
        int m;
        unsigned char* after = pack_current(&m);
        if (m != n || memcmp(after, base, n) != 0) {
            snprintf(path, sizeof path, "%s/%d.save", dir, grp);
            if ((f = fopen(path, "wb"))) {
                fwrite(after, 1, m, f);
                fclose(f);
                changed++;
            }
            unpack(base, n);
        }
        ps2_free(after);
    }
    ps2_log("[story] IMOQ_STORY_FLAGSET: %d groups changed the save, in %s", changed, dir);
    ps2_free(base);
}

// Whether the character in play is the one the session we're in keeps (it may have ended, or
// another slot been chosen since).
static bool held()
{
    int state = imoq_character_state();
    return g_active && (state == 2 || state == 3) && imoq_character_serial() == g_serial;
}

// The card's save back in play, the server's put away.
static void card_back()
{
    g_active = false;
    g_first = false;
    if (g_local) {
        unpack(g_local, g_local_size);
        saveData->LoadGame();
        PC_SaveLoaded();
        ps2_log("[characters] your own save again");
    }
}

// toppage.cpp, as Kite logs into The World: 1 to wait (the server's character isn't here yet),
// else 0 and go on, with the server's character in place if it keeps one.
int PC_WorldEnter()
{
    if (g_active && !held()) {
        card_back(); // (another character chosen since, or the session gone)
    }
    int state = imoq_character_state();
    if (state == 0 || g_active) {
        g_wait = 0;
        g_in_world = true;
        return 0;
    }
    if (state == 4) {
        imoq_slot_auto(); // (no character chosen on the way here: --quick-start, without the desktop)
    }
    if (state == 1 || state == 4) {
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
    ps2_free(g_local);
    g_local = pack_current(&g_local_size); // the card's, put back at the desktop
    if (state == 3) {
        unsigned char* f = static_cast<unsigned char*>(ps2_malloc(kFileMax));
        int n = imoq_character_take(f, kFileMax);
        if (!n) {
            ps2_free(f);
            return 0;
        }
        unpack(f, n);
        ps2_free(f);
        saveData->LoadGame(); // (as the title's Continue: names and settings from the save)
        PC_SaveLoaded();
        story_dump("kept_");
        g_active = true;
        g_serial = imoq_character_serial();
        g_first = false;
        g_sent_quiet.clear();
        g_kept_known = false;
        notice("This server keeps your character: you play its copy, and save here.");
        return 0;
    }
    // (state 2) Its first time here: ours becomes the server's.
    if (imoq_character_send(1, g_local, g_local_size)) {
        g_active = true;
        g_serial = imoq_character_serial();
        g_first = true;
        g_sent_quiet.assign(1, false);
        g_kept_known = false;
        notice("This server keeps players' characters: sending it yours...");
    }
    return 0;
}

// The save in play, for the character screen (desktop_world.cpp): "Kite, Lv 12".
extern "C" void imoq_save_who(char* out, int size)
{
    // (the card's save, also while a server's character is in play: a new character starts from it)
    static char card_buf[sizeof(ccSaveData)] __attribute__((aligned(16)));
    ccSaveData* sd = saveData;
    if (g_active && g_local) {
        memset(card_buf, 0, sizeof card_buf);
        sd = (ccSaveData*)card_buf;
        PC_SaveDataUnpack(sd, g_local);
    }
    const char* kite = sd ? (const char*)sd->plName : 0; // (base.name points at it once a save is loaded)
    if (!kite || !*kite) {
        snprintf(out, size, "your save");
        return;
    }
    char name[16];
    int n = 0;
    for (; kite[n] && n < 12; n++) { // (the menus draw printable ASCII, no percent sign)
        name[n] = kite[n] >= ' ' && kite[n] <= '~' && kite[n] != '%' ? kite[n] : '?';
    }
    name[n] = 0;
    snprintf(out, size, "%s, Lv %d", name, sd->spcParam[0].base.level);
}

// mother.cpp, --quick-start's login: as PC_WorldEnter, waiting here (the game's loop isn't running).
void PC_QuickWorldEnter()
{
    while (PC_WorldEnter()) {
        imoq_sleep_ms(16);
    }
}

// toppage.cpp, the top page opening, and desktopMode.cpp, each of the desktop's frames: Kite is out
// of The World. The server's character stays in play while its session goes on: its story goes on at
// the desktop (the mail and board posts it waits for are in that save, not the card's). The card's
// save comes back once the session ends or another character is chosen.
void PC_WorldLeft()
{
    g_in_world = false;
    if (g_active && !held()) {
        card_back();
    }
}

// sdmng.cpp, a save loaded from the card, and mother.cpp, back at the title: what's in play is the
// player's own now, and isn't to be saved over the server's character.
void PC_CardSaveInPlay()
{
    g_active = false;
    g_first = false;
}

// The character as it is now, to the server (quiet: not asked for by the player).
static bool send_save(bool quiet)
{
    int n;
    PC_SaveOwnStory(1);
    unsigned char* f = pack_current(&n);
    PC_SaveOwnStory(0);
    int sent = imoq_character_send(quiet ? 2 : 0, f, n);
    ps2_free(f);
    if (sent) {
        g_sent_quiet.push_back(quiet);
        g_seen = g_kept = belongings();
        g_kept_known = true;
        g_changed_ms = 0;
        g_last_ms = imoq_clock_ms();
    }
    return sent != 0;
}

// net_trade.cpp: at a trade's steps, what changed since the last save goes now.
void PC_KeepNow()
{
    if (held() && !g_first && (!g_kept_known || belongings() != g_kept)) {
        send_save(true);
    }
}

// Each frame: belongings that changed are sent once they've been still for two seconds (five at
// most after the first change); the rest (the story's lists, records, time) each minute.
static void PC_KeepUp()
{
    if (!g_in_world || !held() || g_first || !saveData) {
        return;
    }
    if (PC_NetTradeOffering()) {
        return; // (an offer waits: the server makes both halves of the trade as it's accepted, and
                // what we send after the offer would undo ours)
    }
    unsigned now = imoq_clock_ms();
    static unsigned looked;
    if (now - looked < 250) {
        return;
    }
    looked = now;
    // Not in the opening, as autosave.cpp: Orca (cast member 2) would stay for the early game (#7)
    for (int i = 0; i < 3; i++) {
        if (ccPartyManager.memberChar[i] && ccPartyManager.memberID[i] == 2) {
            return;
        }
    }
    unsigned long long h = belongings();
    if (!g_kept_known) { // (the character just came from the server, or was taken by it)
        g_seen = g_kept = h;
        g_kept_known = true;
        g_changed_ms = 0;
        g_last_ms = now;
    }
    if (h != g_seen) {
        g_seen = h;
        g_seen_ms = now;
    }
    if (h == g_kept) {
        g_changed_ms = 0;
    }
    else if (!g_changed_ms) {
        g_changed_ms = now ? now : 1;
    }
    if ((g_changed_ms && (now - g_seen_ms >= 2000 || now - g_changed_ms >= 5000)) || now - g_last_ms >= 60000) {
        send_save(true);
        g_last_ms = now; // (also when it couldn't be sent: not tried each frame)
    }
}

// sdmng.cpp, the save system writing a save: 0 to write it to the card as usual; else the result
// to show (0x101C saved, 0x201D failed), the save having gone to the server.
int PC_ServerSave()
{
    if (!g_active) {
        return 0;
    }
    if (!held()) {
        notice("Not with the server that keeps this character: it can't be saved.");
        return 0x201D;
    }
    if (!send_save(false)) {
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
        bool quiet = false;
        if (!g_sent_quiet.empty()) {
            quiet = g_sent_quiet.front();
            g_sent_quiet.pop_front();
        }
        if (quiet) {
            if (r == 1) {
                g_last_refusal[0] = 0;
            }
            else if (strcmp(why, g_last_refusal) != 0) {
                snprintf(g_last_refusal, sizeof g_last_refusal, "%s", why);
                snprintf(line, sizeof line, "The server can't keep your progress: %s.", why);
                notice(line);
            }
            continue;
        }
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
    PC_KeepUp();
    // Joined in The World, our own save in play: such a server plays only its own characters.
    if (g_in_world && !g_active && imoq_character_state() >= 2) {
        notice("This server keeps players' characters: log out to the desktop, then into The World with it.");
        imoq_online_leave();
    }
}
