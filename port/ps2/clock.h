// The runtime's clock (docs/modernization.md, milestone 0). Normally the host's; in a
// deterministic run (IMOQ_DETERMINISTIC=1) a virtual one that advances one NTSC field per vblank
// the host loop gives, so timers, timed waits and the game's clock depend only on how far the
// game has run, never on how fast the machine is.
#pragma once

#include <chrono>

namespace ps2 {

bool deterministic();
std::chrono::steady_clock::time_point clock_now();
void clock_advance_field(); // the host loop, each vblank (deterministic runs)
bool game_waits_for_vblank(); // libgraph.cpp: the game is in sceGsSyncV

} // namespace ps2
