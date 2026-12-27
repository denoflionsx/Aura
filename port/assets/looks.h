// Shared looks (docs/online.md: mods, shared looks): what this game's mods make of the player's
// own character, as something other players' games can rebuild, and those games' rebuilding.
//
// Nothing that comes in is used as it is. A body look is a recipe on the receiver's own game
// data: which of the game's 18 bodies it starts from (the player's own, or another's when the mod
// swaps them: renamed as the swap tools rename) and replacement chunks for that file's models,
// textures and palettes, each held to the original chunk's layout (port/assets/ccs.cpp:
// ccs_model_same_layout; textures and palettes the same size with the same headers). Every other
// chunk (the name table, the skeleton, the materials, the animations) is the receiver's own, so
// the game's loader reads the same structure it always does, with only positions, normals,
// colours, texture coordinates and pixels changed. A whole-model look (ILB2: a new mesh, its own
// materials, textures and palettes) may also replace models in another layout and add materials,
// textures and palettes, each checked against what the loader trusts (looks.cpp: full_check); the
// skeleton and the motions stay the receiver's. A voice look is replaced stretches of one of
// the game's voice banks, the same size as the game's (16-bit PCM read where the game's own tables
// say: nothing in it is a pointer or a count). A portrait is plain pixels, always the same number,
// cut to the game's round frame again here. Size limits apply on both sides.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace assets {
struct BodyPortrait; // mod_bodies.h
}

namespace assets::looks {

enum Kind : uint8_t {
    kBody = 1,   // key: the body (0-17, port/game/body.cpp kBodies)
    kVoice = 2,  // key: the voice bank (the cast member, 0-20): VOICE2/SPCnn.BIN
    kVoiceE = 3, // ... the English one: VOICE2_E/SPCnn_E.BIN
    // (4: a server's NPC look, net/looks.cpp)
    kPortrait = 5, // key: the body it goes with; a mod body's own portrait (bodies.json)
};
constexpr int kBodies = 18;
constexpr size_t kMaxBlob[6] = { 0, 2u << 20, 24u << 20, 24u << 20, 0, 512u << 10 }; // a blob's size (compressed), by kind
constexpr size_t kMaxRaw[6] = { 0, 4u << 20, 40u << 20, 40u << 20, 0, 512u << 10 };  // ... once inflated

struct Item {
    Kind kind;
    uint8_t key;
    std::vector<uint8_t> blob;
    std::string what; // for the log and the overlay ("a swap to cbu1, 3 textures")
};

// The looks this game's mods give a character with body `body` (its model and its voice banks;
// Kite's own body, 0, has no party voice). A mod's new body (18 and up) is offered as a look of the
// body it stands in for (its key), keeping its own colours (keeps_colours). Notes say why something the mods change there can't be
// shared. Reads the mounted game data: call once the mods are mounted (any thread).
std::vector<Item> offer(int body, std::vector<std::string>* notes);

// A body file as a mod would have it (body's: a model, texture or palette edit on one of the
// game's bodies) as a body look, the item a server's script NPC wears (docs/server-scripting.md,
// milestone 6); false and why when it can't be one.
bool body_look(int body, const std::vector<uint8_t>& file, Item* item, std::string* why);

// The file a blob makes from this game's own base data for player `peer` (a body: its stream
// named body_stream_name), or empty with *why when the blob is refused.
std::vector<uint8_t> build(Kind kind, int key, int peer, const std::vector<uint8_t>& blob, std::string* why);

// The portrait a kPortrait blob holds, for body `key`; null with *why when it's refused.
std::shared_ptr<const BodyPortrait> build_portrait(int key, const std::vector<uint8_t>& blob, std::string* why);

// Whether a body look is a mod's new body, whose colours the game doesn't change (appearance.cpp:
// no recolouring for it, as on the sender's game).
bool keeps_colours(Kind kind, const std::vector<uint8_t>& blob);

// What a blob holds, in a few words ("a swap to cbu1, 2 textures, 1 model"), or empty when it
// doesn't read.
std::string describe(Kind kind, const std::vector<uint8_t>& blob);

// Where a peer's built file is served from (a session file, ps2::cdvd_session_put), and a body's
// stream name (the file's header: the game finds a loaded file by it). Distinct per peer and body.
std::string body_stream_name(int peer, int body);          // "n1cwm4body"
std::string session_path(int peer, Kind kind, int key);    // "DATA/spc/N1CWM4BODY.CCS", "NET/N1/SPC05.BIN"
std::string voice_disc_path(int peer, Kind kind, int key); // the game's form: "cdrom0:\\NET\\N1\\SPC05.BIN"

// --looks-selftest: the rules over the mounted base's bodies and voices (renames, swaps, allowed
// and refused edits); the count of failures (the log lists them).
int selftest();

} // namespace assets::looks
