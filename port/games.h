// The games the port runs, by their disc (docs: the other volumes join when their decomps do).
#pragma once

#include <string>

namespace port {

// The name of the game on the disc, by its boot executable (ps2::cdvd_boot_file: "SLUS_202.67");
// null for a disc it doesn't know.
const char* game_name(const std::string& boot_file);

// The window's title: "Aura - .hack//QUARANTINE", or "Aura" for a disc it doesn't know.
std::string window_title(const std::string& boot_file);

} // namespace port
