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
};

State state();
void check();
void download();
// Install requests a restart on success.
bool install();
void at_start();
std::string short_version(const std::string& v);

} // namespace host::updater
