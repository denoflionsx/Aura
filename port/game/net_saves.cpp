// Keep the local character aside during online play. Mod data stays local per server and slot.
#include "portability.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "string.h"
#include "stdio.h"
#include "pc_memory.h"
#include "pc_loc.h"
#include "../net/presence.h"

#include "source/party.h"

#include "../ps2/dynlib.h"

#include <deque>
#include <cstdlib>
#include <string>
#include <vector>

extern "C" int imoq_savedata_file(unsigned char* out, int max); // port/ps2/savedata.h
extern "C" void imoq_savedata_loaded(const unsigned char* data, int n);
extern "C" int imoq_savedata_read_path(const char* path, unsigned char* out, int max);
extern "C" int imoq_savedata_write_path(const char* path, const unsigned char* data, int n);
enum { kModsMax = 0x10000 };                                     // (IMOQ_SAVEDATA_MAX)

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
bool g_showing;             // our own save was shown to the server (show_save): waiting for its word
std::deque<bool> g_sent_quiet; // the saves sent and not answered yet: by itself (no notice), or the player's
unsigned long long g_kept;     // what the character has (belongings) as last sent
bool g_kept_known;
unsigned g_changed_ms;         // when that first differed, 0 not
unsigned g_last_ms;            // the last save sent
unsigned long long g_seen;     // ... as last looked at
unsigned g_seen_ms;            // ... when it last changed
int g_shown;                   // the save the server was shown last, counted (PC_SaveShown)
bool g_shown_plays;            // ... and it's still the one in play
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
    add(saveExt.randomizer.data(), saveExt.randomizer.size() * sizeof(u32)); // (its randomizer seed)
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

// UI mods' data (see the top): the card save's, kept aside while the server's character plays
static std::string g_card_mods;
static std::string g_mods_path; // the server character's file, "" none
static std::string g_mods_kept; // ... as last written
static int g_mods_frame;

static std::string mods_now()
{
    std::string s(kModsMax, '\0');
    int n = imoq_savedata_file(reinterpret_cast<unsigned char*>(s.data()), kModsMax);
    s.resize(n > 0 ? n : 0);
    return s;
}

// The server's character's mods data written, when it changed
static void mods_keep()
{
    if (g_mods_path.empty()) {
        return;
    }
    std::string now = mods_now();
    if (now == g_mods_kept) {
        return;
    }
    if (imoq_savedata_write_path(g_mods_path.c_str(), reinterpret_cast<const unsigned char*>(now.data()), (int)now.size())) {
        g_mods_kept = now;
    }
}

// The server's character came into play: the card's mods data put aside, the character's loaded
// (none kept yet: the card's goes on, and becomes the character's); mods get on("save_loaded")
static void mods_enter()
{
    g_card_mods = mods_now();
    char key[200];
    g_mods_path.clear();
    if (!imoq_character_key(key, sizeof key)) {
        ps2_log("[characters] UI mods' data: no key for this character (not kept)");
        return;
    }
    g_mods_path = ps2::exe_dir() + "ui-settings/characters/" + key + ".json";
    std::string data(kModsMax, '\0');
    int n = imoq_savedata_read_path(g_mods_path.c_str(), reinterpret_cast<unsigned char*>(data.data()), kModsMax);
    if (n >= 0) {
        data.resize(n);
        imoq_savedata_loaded(reinterpret_cast<const unsigned char*>(data.data()), (int)data.size());
        g_mods_kept = data;
        ps2_log("[characters] UI mods' data for this character loaded (%s)", g_mods_path.c_str());
    }
    else {
        // (none kept yet: the card save's, which mods are told of as this character's)
        imoq_savedata_loaded(reinterpret_cast<const unsigned char*>(g_card_mods.data()), g_card_mods.empty() ? -1 : (int)g_card_mods.size());
        g_mods_kept.clear();
        ps2_log("[characters] UI mods' data for this character: none kept yet (%s)", g_mods_path.c_str());
    }
}

// ... and the card's back
static void mods_leave()
{
    mods_keep();
    g_mods_path.clear();
    imoq_savedata_loaded(reinterpret_cast<const unsigned char*>(g_card_mods.data()), g_card_mods.empty() ? -1 : (int)g_card_mods.size());
}

// Whether the character in play is the one the session we're in keeps (it may have ended, or
// another slot been chosen since).
static bool held()
{
    int state = imoq_character_state();
    return g_active && (state == 2 || state == 3) && imoq_character_serial() == g_serial;
}

// The card's save back in play, the server's put away.
void PC_AskNextVolume(int ask); // evmng.cpp
static void card_back()
{
    g_active = false;
    g_shown_plays = false;
    g_first = false;
    if (g_local) {
        unpack(g_local, g_local_size);
        saveData->LoadGame();
        PC_AskNextVolume(0); // (asked when it was loaded from the card)
        PC_SaveLoaded();
        mods_leave();
        ps2_log("[characters] your own save again");
    }
}

// Our own save, shown to a server that runs our story from it (changed: again, as what we own changes).
static bool show_save(bool changed)
{
    int n;
    PC_SaveOwnStory(1);
    unsigned char* f = pack_current(&n);
    PC_SaveOwnStory(0);
    const bool sent = imoq_character_show(changed, f, n) != 0;
    ps2_free(f);
    if (sent) {
        if (!changed) {
            g_shown++;
            g_shown_plays = true;
        }
        g_seen = g_kept = belongings();
        g_kept_known = true;
        g_changed_ms = 0;
        g_last_ms = imoq_clock_ms();
    }
    return sent;
}

// randomizer.cpp: the save in play as the server knows it, counted from 1 each time it's shown one;
// 0 while it knows of none, or what's in play is another.
int PC_SaveShown()
{
    return g_shown_plays && (g_active ? held() : imoq_character_show_state() == 3) ? g_shown : 0;
}

bool PC_InTheWorld()
{
    return g_in_world;
}

// A server that runs our story from this save (it keeps nothing) is shown it: true while it hasn't answered.
static bool showing()
{
    const int show = imoq_character_show_state();
    if (show && !g_showing && show_save(false)) {
        g_showing = true;
        g_wait = 0;
        return true;
    }
    if (g_showing && show == 2 && ++g_wait < 600) {
        return true;
    }
    g_showing = false;
    return false;
}

// randomizer.cpp, before the login: the save shown already, for a program to know it (the login shows it again).
bool PC_ShowSave()
{
    if (g_active) {
        return false;
    }
    if (!g_showing && imoq_character_state() == 1) {
        return ++g_wait < 600; // (the server isn't in touch yet)
    }
    return showing();
}

// toppage.cpp, as Kite logs into The World: 1 to wait (the server's character isn't here yet),
// else 0 and go on, with the server's character in place if it keeps one.
int PC_WorldEnter()
{
    if (g_active && !held()) {
        card_back(); // (another character chosen since, or the session gone)
    }
    int state = imoq_character_state();
    if (state == 0 && !g_active) {
        if (showing()) { // (each time Kite logs in)
            return 1;
        }
    }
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
                notice(TR("saves.waiting_for_the_servers_copy_of", "Waiting for the server's copy of your character..."));
            }
            return 1;
        }
        notice(TR("saves.the_server_didnt_send_your_character", "The server didn't send your character: playing your own save."));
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
        mods_enter();
        story_dump("kept_");
        g_active = true;
        g_shown++;
        g_shown_plays = true;
        g_serial = imoq_character_serial();
        g_first = false;
        g_sent_quiet.clear();
        g_kept_known = false;
        notice(TR("saves.this_server_keeps_your_character_you", "This server keeps your character: you play its copy. Saving keeps one on your memory card too."));
        return 0;
    }
    // (state 2) Its first time here: ours becomes the server's.
    if (imoq_character_send(1, g_local, g_local_size)) {
        mods_enter(); // (the card's data, kept from now on as this character's)
        g_active = true;
        g_shown++;
        g_shown_plays = true;
        g_serial = imoq_character_serial();
        g_first = true;
        g_sent_quiet.assign(1, false);
        g_kept_known = false;
        notice(TR("saves.this_server_keeps_players_characters", "This server keeps players' characters: sending it yours..."));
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
        snprintf(out, size, "%s", TRG("saves.your_save", "your save"));
        return;
    }
    char name[16];
    int n = 0;
    for (; kite[n] && n < 12; n++) { // (the menus draw printable ASCII, no percent sign)
        name[n] = kite[n] >= ' ' && kite[n] <= '~' && kite[n] != '%' ? kite[n] : '?';
    }
    name[n] = 0;
    snprintf(out, size, TRG("saves.lv", "%s, Lv %d"), name, sd->spcParam[0].base.level);
}

// Whether the save in play (the card's, as imoq_save_who) is a New Game's that has gone nowhere yet,
// for a server that starts characters fresh. The server judges it by the same rules
// (mmo/server/src/saves.rs `fresh`): keep the two alike.
extern "C" int imoq_save_fresh(void)
{
    if (!saveData) {
        return 0;
    }
    int size = g_local_size;
    unsigned char* mine = g_active && g_local ? 0 : pack_current(&size);
    const unsigned char* f = mine ? mine : g_local;
    auto s16 = [&](int at) { return (int)(short)(f[at] | f[at + 1] << 8); };
    auto s32 = [&](int at) { return (int)((unsigned)f[at] | (unsigned)f[at + 1] << 8 | (unsigned)f[at + 2] << 16 | (unsigned)f[at + 3] << 24); };
    static const struct { int category, id, most; } kStart[] = { { 10, 0, 5 }, { 10, 3, 5 }, { 10, 4, 5 }, { 10, 5, 5 }, { 10, 18, 5 }, { 13, 0, 5 }, { 13, 2, 5 }, { 11, 56, 2 } };
    const int kite = 0x7488; // (the file's layout: sdmng.cpp, PC_SaveDataPack)
    bool ok = size >= PC_SAVE_SLOT_FILE_SIZE && s16(kite + 0x0E) == 1 && s32(kite + 0x10) == 0 && s32(kite + 0x14) <= 1000 && s16(kite + 0xD0) <= 0;
    for (int k = 0; ok && k < 4; k++) {
        ok = s16(kite + 0xC8 + 2 * k) == -1 || s16(kite + 0xC8 + 2 * k) == 20;
    }
    for (int i = 0; ok && i < 40; i++) { // the bag: what a New Game puts there, or nothing
        int at = 0x30 + i * 4;
        bool known = s16(at) < 0;
        for (const auto& it : kStart) {
            known = known || (it.category == (signed char)f[at + 2] && it.id == s16(at) && f[at + 3] <= it.most);
        }
        ok = known;
    }
    for (int i = 0; ok && i < 99; i++) {
        ok = s16(0xB70 + i * 4) < 0; // storage
    }
    for (int i = 0; ok && i < 320; i++) {
        ok = !f[0xCFC + i]; // key items
    }
    for (int g = 2; ok && g < 512; g++) {
        ok = !(f[0x54F8 + g * 8 + 7] & 0x40); // an event done, past the opening
    }
    if (mine) {
        ps2_free(mine);
    }
    return ok;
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
    g_shown_plays = false;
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

// net_story.cpp: a story's step played here, and the server told so. It gives the step's key items
// in its own story then; a save of ours from during the step's scene had them already, so one that
// follows puts the counts right.
void PC_KeepSoon()
{
    if (g_kept_known) {
        g_kept = ~belongings();
    }
}

// Each frame: belongings that changed are sent once they've been still for two seconds (five at
// most after the first change); the rest (the story's lists, records, time) each minute.
static void PC_KeepUp()
{
    const bool shown = !g_active && imoq_character_show_state() == 3;
    if (!g_in_world || !(held() || shown) || g_first || !saveData) {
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
        shown ? show_save(true) : send_save(true);
        g_last_ms = now; // (also when it couldn't be sent: not tried each frame)
    }
}

// Whether the character in play is a server's.
bool PC_ServerCharacter()
{
    return g_active;
}

static const char* gone_text()
{
    return TR("saves.disconnected_save_in_town", "Not saved: you're disconnected from this character's server. Saving in town still keeps a copy on your memory card.");
}

// autosave.cpp, before a save: whether the server that keeps the character in play is gone. An
// autosave has nowhere to go then; the player hears so once each time, and that saving by hand works.
bool PC_ServerGone()
{
    if (!g_active || held()) {
        return false;
    }
    static int said = -1;
    if (said != g_serial) {
        said = g_serial;
        notice(gone_text());
    }
    return true;
}

// A save made: a server's character goes to its server. card: 1 it's on the memory card too, 0 the
// card failed, -1 it isn't for the card. 0 when the character is the player's own, else the result
// to show when the card isn't in it (0x101C saved, 0x201D failed).
int PC_ServerSave(int card)
{
    if (!g_active) {
        return 0;
    }
    if (!held()) {
        notice(card < 0 ? gone_text()
               : card ? TR("saves.saved_on_your_card_only", "Not with the server that keeps this character: saved on your memory card only.")
                      : TR("saves.not_with_the_server_that_keeps", "Not with the server that keeps this character: it can't be saved."));
        return 0x201D;
    }
    if (!send_save(false)) {
        notice(card == 1 ? TR("saves.not_sent_on_your_card_only", "The save couldn't be sent to the server: it's on your memory card only.")
                         : TR("saves.the_save_couldnt_be_sent_to", "The save couldn't be sent to the server."));
        return 0x201D;
    }
    ps2_log("[characters] the save went to the server%s", card == 1 ? " and the memory card" : "");
    return 0x101C;
}

// Each frame, in a session or not (net_presence.cpp).
void PC_HostPlace()
{
    imoq_host_from(!(g_in_world && game && (game->area == 1 || game->area == 2)));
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
                snprintf(line, sizeof line, TR("saves.the_server_cant_keep_your_progress", "The server can't keep your progress: %s."), why);
                notice(line);
            }
            continue;
        }
        if (r == 1) {
            notice(g_first ? TR("saves.the_server_keeps_your_character_now", "The server keeps your character now. Saving keeps a copy on your memory card too.") : TR("saves.saved_on_the_server", "Saved on the server."));
            g_first = false;
        }
        else if (g_first) {
            snprintf(line, sizeof line, TR("saves.the_server_refused_your_character", "The server refused your character: %s. Leaving it."), why);
            notice(line);
            g_active = false; // (it's our own save in play: it stays ours, saved to the card)
            g_first = false;
            imoq_online_leave(); // (a server that keeps characters plays only with those it has)
        }
        else {
            snprintf(line, sizeof line, TR("saves.the_server_refused_the_save", "The server refused the save: %s."), why);
            notice(line);
        }
    }
    PC_KeepUp();
    // Hosted, or joined, while already in The World: our story runs there from the next town we stand in
    // (a field's events are half played: they end here first).
    if (g_in_world && !g_active && !g_showing && game && game->area == 0 && imoq_character_show_state() == 1) {
        show_save(false);
    }
    if (g_active && held() && ++g_mods_frame >= 120) { // (every two seconds or so)
        g_mods_frame = 0;
        mods_keep();
    }
    // Joined in The World, our own save in play: such a server plays only its own characters.
    if (g_in_world && !g_active && imoq_character_state() >= 2) {
        notice(TR("saves.this_server_keeps_players_characters_log", "This server keeps players' characters: log out to the desktop, then into The World with it."));
        imoq_online_leave();
    }
}
