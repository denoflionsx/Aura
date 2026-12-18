// Online sessions over UDP (docs/online.md).
//
// One player hosts; the others join the host, which relays their messages (a star, so only
// the host needs a reachable port). Peers are numbered: the host is 0, guests 1..kMaxPeers-1.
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
// Guests that are players; the rest of kMaxPeers - 1 is kept for a hub's instances (instance_key).
constexpr int kMaxPlayerGuests = 15;
constexpr int kMaxInstanceGuests = kMaxPeers - 1 - kMaxPlayerGuests;
constexpr uint8_t kHost = 0;
constexpr uint8_t kBroadcast = 0xFF;
constexpr size_t kMaxMessage = 1024; // payload bytes; larger messages are refused
constexpr uint8_t kSystemChannel = 0xFF; // reserved

struct Config {
    bool host = false;
    bool dedicated = false; // a dedicated server (docs/server.md), not a player itself: the host,
                            // or (not host) one of its instances
    int instances = 0;      // dedicated host: the most instances it runs at once (milestone 5), 0 none
    int instances_min = 1;  // ... and the least, started at once
    std::string address;  // joining: the host's name or IPv4 address (unused through the lobby)
    uint16_t port = kDefaultPort;
    std::string name;     // this player's name, shown to the others
    uint32_t build = 0;   // must match between host and guests
    // The game data's content fingerprint (assets::content_id: the base and the mods' shared files),
    // which must match too, and the mods behind it, named when it doesn't (docs/online.md: mods).
    std::string content;
    std::string content_mods;
    int timeout_ms = 10000;
    int loss_percent = 0; // testing: drop this share of outgoing packets
    // The lobby server (net/lobby.h; name or IPv4, optionally :port): a host lists its session
    // there; a guest with lobby_session (an id from lobby_list) joins that session through it.
    std::string lobby;
    uint32_t lobby_session = 0;
    // Host: whether an unreliable broadcast from `from` (the host's own too) goes to guest `to` (a
    // filter for state the others needn't have at full rate). Called under the session's lock: it
    // must take no other. Unset: everything goes.
    std::function<bool(uint8_t from, uint8_t to, uint8_t channel, const std::vector<uint8_t>& data)> relay_filter;
    // A hub's own instances (docs/server.md): the host takes a guest that joins with this key as
    // one of them, in their own slots (kMaxInstanceGuests), not a player's; an instance sends it.
    // Empty: none.
    std::string instance_key;
    // Host: whether a guest's message is taken (relayed and delivered here); false drops it, for
    // messages only some guests may send (instance: one of its hub's instances). Called under
    // the session's lock: it must take no other. Unset: all are.
    std::function<bool(uint8_t from, bool instance, uint8_t channel, const std::vector<uint8_t>& data)> guest_filter;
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
    bool instance = false; // Joined, on the host: one of its hub's instances (Config::instance_key)
    // Protocol 4 (an mmo server; docs/wire-protocol.md section 7): ids are this client's view of the
    // session, not who is in it. Joined/Left: the player's lasting id (0 a server peer, or protocol 3);
    // in_view, they only came into view (Joined, already in the session) or left it (Left, reason "view")
    uint32_t player = 0;
    bool in_view = false;
    std::vector<uint8_t> data;
};

struct PeerInfo {
    uint8_t id = 0;
    std::string name;
    int rtt_ms = -1; // round trip to this peer's link (guests: to the host), -1 unknown
};

class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Hosts (binds the port) or starts joining. False with error set if the socket fails.
    bool start(const Config& config, std::string* error);
    void stop(); // tells the others and closes

    bool connected() const; // host: always; guest: once the host accepted
    uint8_t self() const;
    int protocol() const; // guest: 4 once an mmo server accepted us so, else 3

    // Queues a message. Returns false if it is too large or there is no session.
    bool send(uint8_t to, uint8_t channel, const void* data, size_t size, bool reliable);
    bool poll(Event* out);
    // Waits up to ms for an event to poll (returns at once when one is waiting).
    void wait(int ms);
    std::vector<PeerInfo> peers() const; // everyone else in the session
    // Host with a lobby: the name the lobby lists the session under. Not listed until it is set.
    void set_listing_name(const std::string& name);
    std::string lobby_status() const;    // host with a lobby: whether it lists us; else empty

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
};
// A content fingerprint's first 32 bits (its first eight hex digits), as the lobby lists sessions.
uint32_t content_short(const std::string& fingerprint);
// Asks the lobby for the sessions of this build (blocks up to about two seconds).
bool lobby_list(const std::string& lobby, uint32_t build, std::vector<LobbySession>* out, std::string* error);
// Runs a lobby server on port until quit (tools/lobby); log gets a line per listing change.
int run_lobby(uint16_t port, const std::atomic<bool>& quit, void (*log)(const char* line));

} // namespace net
