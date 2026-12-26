// The website's Add to Aura: a link, aura://mod/NAME, that the system opens this copy of the game with
// (--link). A game that's already running in the folder is given it instead, and the second one ends.
// Any page can have such a link, so it's only a name in the official list (mod_updates.h): never an
// address, and nothing is downloaded before the player says so (debug_overlay.cpp).
#pragma once

#include <string>

namespace host::mod_link {

// The mod a link names; empty: it isn't such a link.
std::string mod_of(const std::string& link);

// --link: true when a game running in this folder has it now, and this one is to end. Else this game
// keeps it for take().
bool open(const std::string& link);

// Once, when the game starts: says that aura:// links open this copy, in the folder it runs in now, and
// takes the links of games started after it, each with a call of `to_front` (on a thread of its own).
// Automated runs do neither.
void start(bool automated, void (*to_front)());

// The newest link, once: the mod's name, empty for a link that names none.
bool take(std::string* mod);

// Tells the system that SCHEME:// links start this copy, in the folder it runs in now, with `option`
// (empty: none) and the link after its --folder. For this user only.
bool register_scheme(const std::string& scheme, const std::string& option);

} // namespace host::mod_link
