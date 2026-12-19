// The UI mods' snapshot of the game (ui_state.h) between the game's thread and the host's: the game
// fills it at each buffer swap while the host has asked for it lately (the UI mods draw), and the
// host takes the newest.
#pragma once

#include "ps2/ui_state.h"

#include <memory>
#include <vector>

namespace ps2 {

// The game's thread, each buffer swap (libgraph.cpp).
void ui_state_poll();

// The host: asked for each frame UI mods draw (the game stops filling it a second after the last).
void ui_state_want();
// The newest snapshot; false when there's none yet.
bool ui_state_get(imoq_ui_state* out);
// The newest snapshot without a copy (it never changes once published), null when there's none yet.
std::shared_ptr<const imoq_ui_state> ui_state_latest();

// The damage numbers shown since the last take (imoq_ui_damage_push), oldest first: how many.
int ui_state_damage_take(imoq_ui_damage* out, int max);
// The pickups since the last take (imoq_ui_pickup_push), oldest first: for UI mods (while they draw),
// and for the online branch's toasts (the quick ones, always; the newest 16).
int ui_state_pickup_take(imoq_ui_pickup* out, int max);
int ui_state_pickup_toast_take(imoq_ui_pickup* out, int max);

// A UI mod draws the open menu itself (menu.replace): the game hides its menu layer while set
// (imoq_menu_hidden); and a request to close the game's open menu (imoq_menu_close_take).
void menu_set_hidden(bool on);
void menu_close_request();
void personal_set_claimed(bool on); // menu.claim("personal"), for the game
bool personal_pressed_take();       // ... the game left a press of it to the mods
void personal_open_request();       // menu.open("personal"): the game's own menu, past the claim

// menu.act: queues an action for the game's menu thread (false: the queue is full), and takes the
// results it gave since (oldest first: how many).
bool menu_act_queue(const imoq_ui_action& a);
int menu_act_results(imoq_ui_action* out, int max);

// game.gate_status: asks the game's menu thread for three words' area (the newest asking replaces
// one not yet taken), and takes the answers it gave since (oldest first: how many).
void gate_preview_ask(const int ids[3]);
int gate_preview_results(imoq_gate_preview* out, int max);

// game.gate_find: a scan of every three words of the gate's columns (word ids) on `server`, for the
// game's menu thread to work through (imoq_gate_scan_take); a new one replaces the last. The answers
// given since the last call are added to `out` (oldest first); how many of the scan's are left.
void gate_scan_start(int server, const std::vector<int> (&columns)[3]);
size_t gate_scan_results(std::vector<imoq_gate_preview>& out);

// dialog.next (choice -1) / dialog.choose (0, 1): OK on the message window, or one of its question's
// choices, for the game's message check to take (imoq_ui_dialog_take) within a second.
void dialog_request(int choice);

// menu.act("trade_request", player) (request 65): a trade with that player (peer), for the game's
// trades to take (imoq_ui_trade_request_take) within a second, as the Party menu's Trade starts one.
void trade_request(int peer);

// A mod's action on the registration screen (request 43: kind as imoq_ui_name_take's), for the
// screen to take within a second.
void name_request(int kind, const char* text);

// Autosave's results since the last take (imoq_autosave_done), oldest first: how many.
int autosave_take(imoq_autosave* out, int max);

// The HUD parts UI mods hide (port/include/pc_hud.h: a bit each); the game asks imoq_hud_hidden.
void hud_set_hidden(unsigned mask);
void items_set_protected(const std::vector<int>& codes); // (category << 16 | id), what every mod locks

// The kinds of effects on characters UI mods hide (hud.hide_effect): on everyone, on the party only
// (a bit per ccChar::conditionNum); the game asks imoq_effect_hidden.
void effects_set_hidden(unsigned long long everyone, unsigned long long party);

} // namespace ps2
