// Shared looks over the session (docs/online.md: mods, shared looks): each game offers the looks its
// mods give its player's character (port/assets/looks.h: a body's model and textures, its voice),
// and fetches the ones it needs from the others: the body each other player has now, and that
// body's voice in the language it plays. A fetched look is rebuilt from this game's own data and
// served as a session file under a name of its own (a body's stream "n3cwm4body", a voice at
// "NET/N3/SPC16.BIN"), which the game loads for that player's avatar, party member and voice
// lines only. Nothing is written to disk, and everything goes when the session ends.
//
// Channel 2, reliable: OFFER (what a game has: kind, key, size and SHA-1 of each), REQUEST (a range
// of a blob's 960-byte chunks) and DATA (a chunk). The receiver asks for a window of chunks at a
// time, so a transfer never holds up the session's other reliable messages for long.
#pragma once

#include "net/net.h"

#include <memory>
#include <string>
#include <vector>

namespace assets {
struct BodyPortrait; // assets/mod_bodies.h
}

namespace online::looks {

constexpr uint8_t kChannel = 2;

void set_mode(bool send, bool receive); // --looks (at start-up)

// The session's pump thread (online.cpp, with its lock held).
void on_joined(net::Session* s, uint8_t peer);
void on_left(uint8_t peer);
void on_message(net::Session* s, const net::Event& e);
void set_body(uint8_t peer, int body); // their body, from their info
void tick(net::Session* s);
void reset(); // the session ended

// The game thread: our character's body (what we offer follows it) and the voices' language.
void set_self(int body);
void set_language(int english); // 1 English, 0 Japanese, -1 not known yet (no save)

// For the game: the stream name of a player's body look, or "" (the game's own file then); the
// game's path of a voice bank of theirs, or "".
std::string body_name(int peer, int body);
std::string voice_file(int peer, int bank);
bool own_colours(const std::string& stream); // a body look's stream (body_name): a mod's new body, not recoloured

// The portrait a player's mod gives their body (bodies.json): its number in this run, 0 while there
// is none, and the picture (null once it's let go: no player has used it for a while).
int portrait_id(int peer, int body);
std::shared_ptr<const assets::BodyPortrait> portrait(int id);

// A server's script NPCs' looks (docs/server-scripting.md, milestone 6). A server: offers a body
// look (assets::looks::body_look's blob, on body) as its NPC look `key` (0-23), or takes them all
// back (a reload). A player: the stream name of server `peer`'s NPC look `key`, fetched and built
// as players' looks are, or "" until then.
bool set_npc_look(int key, int body, const std::vector<uint8_t>& blob);
void clear_npc_looks();
std::string npc_look_name(int peer, int key);

// For the overlay.
struct PeerView {
    int peer;
    std::string body, portrait, voice; // "", or what it is and its state ("a swap to cbu1: in use", "fetching 40%")
};
struct View {
    bool send = true, receive = true;
    std::string self;              // what we offer ("" nothing)
    std::vector<std::string> notes; // why some of our mods' looks can't be shared
    std::vector<PeerView> peers;
};
View view();

} // namespace online::looks
