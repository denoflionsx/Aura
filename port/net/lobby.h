// The lobby server's protocol (docs/online.md: Discovery). The server (tools/lobby/lobby.cpp)
// lists the sessions being hosted and introduces a joining player to the host.
//
// A host registers from its session's own socket every few seconds, so the lobby learns the
// address the internet sees for that socket; a listing expires when its host stops. A guest asks
// for the list from any socket, then asks to join one from its session's socket: the lobby tells
// it where the host is, and tells the host where the guest is, so the host sends a packet that
// opens its router to the guest (UDP hole punching), and the guest's CONNECT gets through. Two
// players behind the same public address (the same home) are given the host's own LAN address.
//
// Packets (little-endian, net.cpp's Writer and Reader), each starting with kLobbyMagic and a type:
//   REGISTER    protocol u16, build u32, name str, players u8, max u8, LAN ip u32, LAN port u16,
//               content u32 (the fingerprint's first 32 bits), mods str (the mods others must have)
//   REGISTERED  session id u32                                  (to the host)
//   UNREGISTER                                                  (the host stopped)
//   LIST        protocol u16, build u32
//   LISTING     count u8, then per session: id u32, name str, players u8, max u8, content u32, mods str
//   JOIN        protocol u16, session id u32
//   JOININFO    session id u32, ip u32, port u16                (to the guest: the host's address)
//   NOSESSION   session id u32                                  (to the guest: gone)
//   PUNCH       ip u32, port u16                                (to the host: the guest's address)
// Addresses are IPv4 in host byte order.
#pragma once

#include <cstddef>
#include <cstdint>

namespace net {

constexpr uint32_t kLobbyMagic = 0x4C514D49; // "IMQL"
constexpr uint16_t kLobbyProtocol = 3; // the one lobby protocol (docs/wire-protocol.md 7.9): u16 counts, ws, paged listings
constexpr uint16_t kLobbyPort = 47268;
constexpr int kLobbyRegisterMs = 2000; // a host's heartbeat
constexpr int kLobbyExpireMs = 8000;   // a listing without one is dropped
constexpr std::size_t kLobbyListingBytes = 1100; // a LISTING page's entries stop before this
constexpr std::size_t kLobbyWsMax = 120;          // a listing's ws address (where browsers join)
constexpr std::size_t kLobbyModsMax = 32;   // a listing's mods text, shortened to this

enum LobbyPacket : uint8_t { LOBBY_REGISTER = 1, LOBBY_REGISTERED, LOBBY_UNREGISTER, LOBBY_LIST, LOBBY_LISTING, LOBBY_JOIN, LOBBY_JOININFO, LOBBY_NOSESSION, LOBBY_PUNCH };

} // namespace net
