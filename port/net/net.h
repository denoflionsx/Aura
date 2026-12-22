// Online sessions over UDP (docs/online.md).
//
// The game joins a host, which relays the players' messages (a star, so only the host needs a
// reachable port). The host is always a server (mmo/): a player who hosts runs one beside the game
// (host/own_server.h). Peers are numbered as the host tells us: it is 0, the others 1..kMaxPeers-1.
// A message goes to one peer or to everyone (kBroadcast), on a channel the caller picks, and
// is either reliable (delivered once, in order per sender and receiver) or unreliable (the
// latest state: may be lost, duplicated or reordered, so carry your own tick).
//
// The session runs on its own thread. send() and poll() may be called from any thread.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <functional>
#include <string>
#include <vector>

namespace net {

constexpr uint16_t kDefaultPort = 47267;
constexpr int kMaxPeers = 32;
// The most other players a game sees (a server started to host takes this many guests besides).
constexpr int kMaxPlayerGuests = 15;
constexpr uint8_t kHost = 0;
constexpr uint8_t kBroadcast = 0xFF;
constexpr size_t kMaxMessage = 1024; // payload bytes; larger messages are refused
constexpr uint8_t kSystemChannel = 0xFF; // reserved

struct Config {
    std::string address;  // joining: the host's name or IPv4 address (unused through the lobby)
    uint16_t port = kDefaultPort;
    std::string name;     // this player's name, shown to the others
    uint32_t build = 0;   // must match between host and guests
    // The game data's content fingerprint (assets::content_id: the base and the mods' shared files),
    // which must match too, and the mods behind it, named when it doesn't (docs/online.md: mods).
    std::string content;
    std::string content_mods;
    int timeout_ms = 10000;
    int join_timeout_ms = 0; // joining: how long to wait for the host's first answer (0: timeout_ms)
    bool own_server = false; // joining the server this game runs in the background (host/own_server.h)
    int loss_percent = 0; // testing: drop this share of outgoing packets
    // The lobby server (net/lobby.h; name or IPv4, optionally :port): a host lists its session
    // there; a guest with lobby_session (an id from lobby_list) joins that session through it.
    std::string lobby;
    uint32_t lobby_session = 0;
    std::string listed_server; // joining a dedicated server from the public lobby's list: its name there
};

struct Event {
    enum Type {
        Joined,  // peer (with name) is in the session; a guest gets one for each player already there
        Left,    // peer left or timed out
        Message, // data from peer on channel
        Failed,  // the session ended: text says why (joining failed, the host went away)
    };
    Type type = Message;
    uint8_t peer = 0;
    uint8_t channel = 0;
    std::string text; // Joined: the name; Failed: the reason
    // Joined/Left: the player's lasting id (an mmo server's; 0 from a player host, or a server peer);
    // in_view: Joined, they were already in the session (came into view, or were there when we
    // joined); Left, they only left our view (an mmo server, reason "view")
    uint32_t player = 0;
    bool in_view = false;
    std::vector<uint8_t> data;
};

struct PeerInfo {
    uint8_t id = 0;
    std::string name;
    int rtt_ms = -1; // round trip to this peer's link (guests: to the host), -1 unknown
};

// The host's mods, offered when it refuses this game for having others (docs/online.md: mods sent by
// a server; mmo/net/src/share.rs). The session waits, neither joined nor ended, until the player
// takes them (mods_get) or not (mods_refuse: it ends with the host's reason).
struct ModsOffer {
    enum Phase { kNone, kOffered, kGetting, kGot };
    Phase phase = kNone;
    size_t size = 0, done = 0; // bytes of the archive, and how many are here
    std::string sha256;        // (hex)
    std::string fingerprint;   // the content fingerprint this game has with them
    std::string mods;          // their names, ", " between
};

class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Starts joining (a host is a server: host/own_server.h, mmo/). False with error set if the socket fails.
    bool start(const Config& config, std::string* error);
    void stop(); // tells the others and closes

    bool connected() const; // once the host accepted
    // How long since the host was last heard (it sends at least every 100 ms), 0 when not
    // joined; the session ends at timeout_ms.
    int quiet_ms() const;
    int timeout_ms() const;
    uint8_t self() const;
    bool server_run() const; // the host is an mmo server (per-client ids, it keeps the board, tells by id)

    // Queues a message. Returns false if it is too large or there is no session.
    bool send(uint8_t to, uint8_t channel, const void* data, size_t size, bool reliable);
    bool poll(Event* out);
    // Waits up to ms for an event to poll (returns at once when one is waiting).
    void wait(int ms);
    std::vector<PeerInfo> peers() const; // everyone else in the session
    ModsOffer mods() const;
    void mods_get();
    std::vector<uint8_t> mods_take(); // the whole archive, once (kGot)
    void mods_refuse(const std::string& why = std::string()); // (why: in place of the host's reason)

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

// A session listed on a lobby.
struct LobbySession {
    uint32_t id = 0;
    std::string name; // its host's
    int players = 0, max = 0;
    uint32_t content = 0; // its content fingerprint's first 32 bits (content_short)
    std::string mods;     // the mods others must have ("" none), shortened
    std::string ws;       // where a browser joins (an mmo server's public WebSocket address), "" none
    bool server = false;   // a dedicated server, always on (else a player's game, while they play)
    bool official = false; // the official server: the lobby vouches for it, and lists it first
};
// A content fingerprint's first 32 bits (its first eight hex digits), as the lobby lists sessions.
uint32_t content_short(const std::string& fingerprint);
// Asks the lobby for the sessions of this build (blocks up to about two seconds).
bool lobby_list(const std::string& lobby, uint32_t build, std::vector<LobbySession>* out, std::string* error);

} // namespace net
