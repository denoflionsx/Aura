// The online build: games (and the lobby's lists, and the launcher's: launcher/build.rs reads this
// line) only meet others of the same number. Bump it when the game's online messages change, or
// when builds mustn't play together (3: the online port onto modern's game tree; 4: sessions compare the game data, mods included;
// 5: the dedicated servers' messages, modern-server; 6: servers that keep players' characters;
// 7: character slots and linked devices; 8: CONNECT carries the commit, and only the same one is let
// in: port/net/net.cpp, mmo/net).
#pragma once
#define IMOQ_ONLINE_BUILD 8
