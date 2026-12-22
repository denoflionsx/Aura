// Playing on a server with its mods, for a player who hasn't them (docs/online.md: mods sent by a
// server). What the server sent is checked and unpacked in mods/.servers/, apart from the player's
// own mods; the game then starts again with it and joins. Only that start has it: the next ordinary
// one has the player's own mods back.
#pragma once

#include "net/net.h"

#include <filesystem>
#include <string>
#include <vector>

namespace host::server_mods {

// The mods this start plays with, in load order (empty: the player's own).
struct Playing {
    std::vector<std::filesystem::path> folders;
    std::vector<std::string> names;
};
// At the start, before the mods are read: what the last one left to play, once. *join: where to.
Playing take(const std::filesystem::path& mods, net::Config* join, bool* joins);
bool playing(); // (this start has a server's mods)

// Follows the session: the player's answers. The archive is checked on a thread of its own.
enum class Phase { kNone, kOffered, kGetting, kChecking, kRestarting };
Phase update();
net::ModsOffer offer();
bool here(); // (the offered mods were sent before: nothing to download)
void accept();
void refuse();
// Starts again with the player's own mods.
void leave();

int selftest(); // (what a server sends is checked: --mods-selftest)

} // namespace host::server_mods
