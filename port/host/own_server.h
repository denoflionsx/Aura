// The server a player's game runs in the background to host (docs/online.md, "Hosting"): imoq_mmo
// beside the game, reading the game's own data and mods, stopped when the hosting ends or the game
// goes away. Windows and Linux.
#pragma once

#include <cstdint>
#include <string>

namespace host {

bool own_server_there(); // the server program is beside the game (a phone and a browser have none)
// What the game reads besides its base.zip and mods: an --assets folder, the disc itself (--from-iso).
void own_server_data(const std::string& assets, const std::string& disc);
// Starts it (at once: it takes connections some seconds later), with imoq.ini's Archipelago room if one
// is set. alone: for this player only (this PC's games, no lobby). False: why, for the log.
bool own_server_start(uint16_t port, const std::string& name, const std::string& lobby, bool alone, std::string* why);
// Started and not ended by itself.
bool own_server_running();
bool own_server_randomizer(); // it serves the randomizer API (imoq.ini's randomizer-api)
// It runs, but with another Archipelago room (or password) than imoq.ini has now.
bool own_server_other_room();
// It ended by itself: what it said last, for the log.
std::string own_server_last_words();
void own_server_stop();

} // namespace host
