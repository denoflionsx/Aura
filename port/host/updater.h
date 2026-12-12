// Updates from inside the game (docs/desktop.md, milestone 6): the launcher's updater
// (launcher/src/update.rs) in the game. The same update.json (tools/package.py), the same curl and
// tar (Windows 10 and every Linux desktop have both), the same files never touched (the player's
// options, saves, game data, mods). Installing renames each file it replaces aside first (Windows
// lets a running executable be renamed, not overwritten), then the game restarts; what was renamed
// aside goes at the next start.
#pragma once

#include <cstdint>
#include <string>

namespace host::updater {

enum class Phase {
    Idle,        // not asked yet
    Checking,
    UpToDate,
    Available,   // a newer package: latest, notes, size
    Downloading, // got of size bytes
    Ready,       // downloaded and checked
    Installed,   // in place: restart to run it
    Failed,      // error says why
};

struct State {
    Phase phase = Phase::Idle;
    std::string installed; // version.txt's commit ("" a development build: not updated)
    std::string latest, notes, error;
    uint64_t size = 0, got = 0;
};

State state();
// In the background: what the update file says; then the package downloaded and checked.
void check();
void download();
// Puts the downloaded package in place (quick: renames) and asks for a restart; false and the
// state's error when it can't (everything put back).
bool install();
// At start: what the last update renamed aside goes; and, when update-check (imoq.ini, on by
// default) and this is a package, a check in the background.
void at_start();
// A short form of a commit (its first 7 digits, -dirty...).
std::string short_version(const std::string& v);

} // namespace host::updater
