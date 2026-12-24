// Apply a package from update.json and roll back replaced files on failure.
#pragma once

#include <cstdint>
#include <string>

namespace host::updater {

enum class Phase {
    Idle,
    Checking,
    UpToDate,
    Available,
    Downloading,
    Ready,
    Installing,
    Installed,
    Failed,
};

struct State {
    Phase phase = Phase::Idle;
    std::string installed; // Empty for development builds.
    std::string latest, notes, error;
    uint64_t size = 0, got = 0;
    bool automatic = false; // the check at start (update-check), not the Updates page's
};

State state();
bool Check_At_Start();
// The app from Google Play: Play updates it, so it isn't checked at start, and download() opens its page there.
bool From_Store();
void check(bool automatic = false);
void download();
// Install requests a restart on success.
bool install();
void at_start();
std::string short_version(const std::string& v);

} // namespace host::updater
