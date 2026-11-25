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

// The damage numbers shown since the last take (imoq_ui_damage_push), oldest first: how many.
int ui_state_damage_take(imoq_ui_damage* out, int max);

// The HUD parts UI mods hide (port/include/pc_hud.h: a bit each); the game asks imoq_hud_hidden.
void hud_set_hidden(unsigned mask);

} // namespace ps2
