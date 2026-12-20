// The player's status on Discord: where they are in The World, their level and class and who's with
// them, told to the Discord app on this computer (its local pipe; the game itself sends nothing
// over the network). imoq.ini's discord, PC Settings' Discord status: on, without the area or the server, or off.
#pragma once

namespace host::discord {

// Once, when the game starts. Automated runs tell Discord nothing.
void start(bool automated);

// This build has an application on Discord to speak as (else PC Settings leaves the row out).
bool available();

} // namespace host::discord
