// imoq_mmo_lobby lists sessions and introduces guests to hosts. See docs/wire-protocol.md.
#pragma once

#include <cstddef>
#include <cstdint>

namespace net {

constexpr uint32_t kLobbyMagic = 0x4C514D49; // "IMQL"
constexpr uint16_t kLobbyProtocol = 4; // 4: REGISTER and each LISTING entry end with flags (kLobbyFlag*)
constexpr uint8_t kLobbyFlagServer = 1;   // a dedicated server (imoq_mmo), not a player's game
constexpr uint8_t kLobbyFlagOfficial = 2; // a server the lobby vouches for (imoq_mmo_lobby --official)
constexpr uint16_t kLobbyPort = 47268;
constexpr const char* kPublicLobby = "dothack.online"; // (--lobby's default)
constexpr int kLobbyRegisterMs = 2000; // a host's heartbeat
constexpr int kLobbyExpireMs = 8000;   // a listing without one is dropped
constexpr std::size_t kLobbyListingBytes = 1100; // a LISTING page's entries stop before this
constexpr std::size_t kLobbyWsMax = 120;          // a listing's ws address (where browsers join)
constexpr std::size_t kLobbyModsMax = 32;   // a listing's mods text, shortened to this

enum LobbyPacket : uint8_t { LOBBY_REGISTER = 1, LOBBY_REGISTERED, LOBBY_UNREGISTER, LOBBY_LIST, LOBBY_LISTING, LOBBY_JOIN, LOBBY_JOININFO, LOBBY_NOSESSION, LOBBY_PUNCH };

} // namespace net
