// The online build: games (and the lobby's lists, and the launcher's: launcher/build.rs reads this
// line) only meet others of the same number. Bump it when the game's online messages change, or
// when builds mustn't play together (3: the online port onto modern's game tree; 4: sessions compare the game data, mods included).
#pragma once
#define IMOQ_ONLINE_BUILD 4
