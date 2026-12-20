// The player's status on Discord: where they are in The World, their level and class and who's with
// them, told to the Discord app on this computer (its local pipe; the game itself sends nothing
// over the network). imoq.ini's discord, Aura Settings' Discord status: on,
// without the area or the server, or off. On a server the public lobby lists, friends get a Join button.
#pragma once

#include "net/net.h"

#include <string>

namespace host::discord {

// A friend's Join, clicked in Discord: the server they're on, found again in the public lobby's list.
struct Join {
    std::string name;       // the server's
    net::LobbySession session;
    std::string error;      // why it can't be joined (in the player's language), else empty
};
// The newest one, once. (overlay_online.cpp asks the player if need be, and joins.)
bool take_join(Join* out);

// Once, when the game starts. Automated runs tell Discord nothing.
void start(bool automated);

// This build has an application on Discord to speak as (else Aura Settings leaves the row out).
bool available();

} // namespace host::discord
