// Mods' own update checks (docs/ui-mods-api.md, "Versions and updates"). A mod's folder may have a
// mod.json: its name, version and the https address of a small file saying the latest version. At the
// start the game reads that file for each mod that's on, and says when a newer one is out; the player
// opens its page, or has the game download it (mod_install.h puts it in place at the next start).
// Nothing is installed without the player's click, and a mod's scripts have no part in it.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace host::mod_updates {

// What mods can ask of the game, for an update file's "needs": raised when the game gives mods
// something new that an older one can't do without (docs/ui-mods-api.md, "Versions and updates").
constexpr int kModLevel = 7;

struct Info {
    // (kNone: it has no update address, or its check is off; kReady: the next start puts it in place)
    enum Phase { kNone, kWaiting, kCurrent, kNewer, kFailed, kDownloading, kReady };
    std::string mod;     // its folder's or archive's name in mods/
    std::string title;   // mod.json's name
    std::string version; // the installed one's; empty: unknown (an old copy of a mod the game knows)
    std::string site;    // the host its update address is on; empty: none
    bool off = false;    // the player turned this mod's check off
    Phase phase = kNone;
    std::string latest, notes, page, error; // (page: an https address for the player; kNewer with an error: the download failed)
    bool can_update = false; // the game can download it: its file says where, and its checksum
    bool changed = false;    // the installed files aren't known to be a released version's: the player's own changes, perhaps
    bool too_new = false;    // it needs a newer game
};

// Once, when the mods are mounted. Automated runs ask nobody.
void start(bool automated);
// Every loaded mod that says something about itself, in load order.
std::vector<Info> list();
// Goes up whenever the list changes.
unsigned generation();

// The whole check (imoq.ini's mod-updates) and one mod's (mod-updates-off).
bool enabled();
void enable(bool on);
void enable_mod(const std::string& mod, bool on);
// Ask again now.
void check();
// The player's click: download a mod's newer version and lay it ready.
void update(const std::string& mod);

// 1.10.0 over 1.9: the numbers between the dots, in order; a missing one is 0. A version that isn't
// numbers and dots isn't one.
bool valid_version(const std::string& v);
bool newer_version(const std::string& a, const std::string& b);

// A mod's download that waited for the next start is given up (the Mods window's Remove).
void dropped(const std::string& mod);

// ---- Get mods: the mods dothack.online lists (tools/ui_mods.py's index.json) ----
// Asked for only when the player opens the list. Nothing in it is an address the player sees or picks:
// a mod is asked for by its id.
struct Listed {
    std::string id; // its folder's name in mods/
    std::string title, version, about;
    uint64_t size = 0;
    bool too_new = false; // it needs a newer game
};
struct Catalog {
    enum State { kNone, kAsking, kReady, kFailed };
    State state = kNone;
    std::string error; // (kFailed: why, in English)
    std::vector<Listed> mods;
};
constexpr const char* kCatalogSite = "dothack.online";
void catalog_ask(); // (on a thread of its own; again after a failure)
Catalog catalog();
// The listed mod's zip into file `out`, checked against the list's size and checksum. Blocks. Empty
// when it worked, else why not, in English.
std::string catalog_fetch(const std::string& id, const std::filesystem::path& out);

int selftest();

} // namespace host::mod_updates
