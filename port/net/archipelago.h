// Archipelago (archipelago.gg) multiworld client: the runtime's side (archipelago.cpp). A thread
// keeps a WebSocket to the room's server and speaks its JSON protocol; the game's side
// (port/game/archipelago.cpp) calls the imoq_ap_* functions below on the game thread each frame.
//
// imoq.ini: archipelago-server (host:port; wss:// TLS only, ws:// plain only, no scheme tries TLS
// and then plain), archipelago-slot, archipelago-password.
// No server set: everything here is off.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* The game thread, each frame: starts the connection the first time. 0 off (no server set),
   1 connecting, 2 connected to the room (the slot accepted), 3 refused (wrong slot, password...). */
int imoq_ap_state(void);
/* Counts each time the slot is accepted: the game sends its finds again when it changes. */
unsigned imoq_ap_session(void);
/* The room's seed name (a save belongs to one room): its length, 0 before the first connection. */
int imoq_ap_seed(char* out, int size);
/* Whether a location id is one of this slot's (as the server listed them). */
int imoq_ap_has_location(long long id);
/* A location was found: told to the server (now, or once connected). */
void imoq_ap_check(long long id);
/* The goal is done (StatusUpdate 30). */
void imoq_ap_goal(void);
/* From slot data: the event group whose ending is the goal, -1 before. */
int imoq_ap_ending_group(void);
/* Items received for this slot, in the server's order: how many there are, and item i's id and a
   line for the player ("Book of Law from BlackRose"). */
int imoq_ap_item_count(void);
long long imoq_ap_item(int i, char* text, int size);
/* What's at one of this slot's locations, for the player: "Sword for Friend", "Book of Law".
   0 when not known yet, 1 an item of this slot's own, 2 another player's. */
int imoq_ap_location_text(long long id, char* out, int size);
/* The slot's locations (up to max of them): how many there are, 0 before the first connection. */
int imoq_ap_locations(long long* out, int max);
/* On a server with an Archipelago room the room comes through it: its story holds back what the
   save plays with too, so it's told (when that changes): the slot's locations (none: no room's
   save), whether the Data Drain is held back, and the goal's event group. */
void imoq_ap_hold(const unsigned* locations, int n, int drain, int ending);
/* ... and how many of the room's items are in the save, said as soon as one is put in: the server
   then knows where it came from, in its fields too. */
void imoq_ap_took(int n);
/* A line in the overlay's toasts. */
void imoq_ap_toast(const char* text);

#ifdef __cplusplus
}

#include <string>
#include <vector>

namespace archipelago {
// The lines to show as toasts since the last call (the overlay takes them each frame: a host
// without one, headless, just leaves them, the last few kept).
std::vector<std::string> take_toasts();
// From the server we're on (online.cpp; any thread): a kRoom message, and that we left it.
void from_server(const unsigned char* data, size_t size);
void server_gone();
} // namespace archipelago
#endif
