// Mods' own update checks (docs/ui-mods-api.md, "Versions and updates"). A mod's folder may have a
// mod.json: its name, version and the https address of a small file saying the latest version. At the
// start the game reads that file for each mod that's on, and says when a newer one is out; the player
// opens its page. Nothing is installed here, and a mod's scripts have no part in it.
#pragma once

#include <string>
#include <vector>

namespace host::mod_updates {

struct Info {
    enum Phase { kNone, kWaiting, kCurrent, kNewer, kFailed }; // (kNone: it has no update address, or its check is off)
    std::string mod;     // its folder's or archive's name in mods/
    std::string title;   // mod.json's name
    std::string version; // the installed one's; empty: unknown (an old copy of a mod the game knows)
    std::string site;    // the host its update address is on; empty: none
    bool off = false;    // the player turned this mod's check off
    Phase phase = kNone;
    std::string latest, notes, page, error; // (page: an https address for the player)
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

// 1.10.0 over 1.9: the numbers between the dots, in order; a missing one is 0. A version that isn't
// numbers and dots isn't one.
bool valid_version(const std::string& v);
bool newer_version(const std::string& a, const std::string& b);

int selftest();

} // namespace host::mod_updates
