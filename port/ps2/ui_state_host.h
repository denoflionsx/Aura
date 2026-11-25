// The UI mods' snapshot of the game (ui_state.h) between the game's thread and the host's: the game
// fills it at each buffer swap while the host has asked for it lately (the UI mods draw), and the
// host takes the newest.
#pragma once

#include "ps2/ui_state.h"

namespace ps2 {

// The game's thread, each buffer swap (libgraph.cpp).
void ui_state_poll();

// The host: asked for each frame UI mods draw (the game stops filling it a second after the last).
void ui_state_want();
// The newest snapshot; false when there's none yet.
bool ui_state_get(imoq_ui_state* out);

} // namespace ps2
