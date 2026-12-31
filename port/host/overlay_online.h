// The overlay's online windows (overlay_online.cpp), for the native overlay (debug_overlay.cpp)
// and the browser build's overlay. Each draw_* is called inside the ImGui frame.
#pragma once

#include "net/online.h"

#include <cstdint>
#include <string>
#include <vector>

namespace host::overlay::online_ui {

extern bool g_online_visible; // the session and lobby window (F4)
extern bool g_look_visible;   // Kite's look (F7)
extern bool g_mail_visible;   // writing mail (F6)
extern bool g_bbs_visible;    // posting to the board (F8)
extern bool g_chat_open;
extern bool g_chat_focus;     // the box has just opened: focus it, dropping the "t" that opened it
extern bool g_chat_replaced;  // a UI mod draws the chat window this frame (chat.replace)
extern bool g_chat_refocus;   // a mod's line went with keep_open: its box takes the keyboard next frame

void load_look();
void draw_look();
bool chat_showing();
void open_chat();
void close_chat();
void draw_chat(float top);
void open_mail();
void close_mail();
void draw_mail();
void open_bbs();
void close_bbs();
void draw_bbs();
void board_request_update(); // the board or the mailbox asks to write: the terms first, then its own page
void draw_loot(const std::vector<online::LootOffer>& offers);
// The loot window from the pad (and the keys the controls put on it). While it has a roll to choose
// in, R3 (a button the game never reads) gives it the D-pad, OK and Cancel: the D-pad picks, OK
// chooses, Cancel or R3 gives them back. The sticks and the other buttons stay the game's. Given
// port 1's buttons as they are now, once an input update, before the UI mods get them (one may have
// R3 for its own); returns what's left for them and the game.
uint16_t loot_pad(uint16_t buttons);
void draw_lobby(bool ended);
void draw_online();
// The terms of use, asked before the first chat, mail or post (open_chat and the others ask), then
// what was asked for opens. And a report about a player.
bool terms_ok(); // accepted; if not, they're shown
bool terms_asking();
void draw_terms();
void open_report(const std::string& name);
bool report_asking();
void close_report();
void draw_report();
// The connection's state, always on screen while it matters (not only in the F4 window): a banner
// while the server has gone quiet, a panel when the session ends, then an "Offline" badge.
bool connection_notice_update();
void draw_connection_notice();
// A friend's Join, clicked in Discord (host/discord.h): asks first if the player is in The World or in
// a session, waits for them to log out, joins, and says how it went. True while there's something to draw.
bool join_notice_update();
bool join_asking(); // it waits for an answer: the pointer is needed
void draw_join_notice();
// A server's mods, for a player without them (host/server_mods.h): the question, the download, and the
// way back to their own.
bool server_mods_update();
bool server_mods_asking();
void draw_server_mods();

} // namespace host::overlay::online_ui
