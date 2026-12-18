// Online sessions over UDP: see net.h.
//
// Packets (little-endian), each starting with the magic and a type byte:
//   CONNECT    protocol u16, build u32, name (u8 length + bytes)
//   ACCEPT     your id u8
//   REJECT     reason (u8 length + bytes)
//   DATA       seq u16, ack u16, ack bits u32, then messages to the end of the packet
//   DISCONNECT
//   PUNCH      (host to a guest the lobby introduced: opens the host's router to it; ignored)
// A message: flags u8 (bit 0 reliable), from u8, to u8, channel u8, [reliable id u16],
// length u16, payload. Each link numbers its packets; every packet acknowledges the latest
// packet seen from the other side plus the 32 before it (ack bits). A reliable message is
// resent until a packet carrying it is acknowledged, and is delivered in id order.
//
// With a lobby (Config::lobby), the same socket also talks to the lobby server (net/lobby.h): a
// host lists its session there, a guest asks it for the host's address before connecting. The
// lobby server itself is run_lobby() below.
#include "net/net.h"
#include "net/lobby.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
using socklen_t = int;
constexpr socket_t kNoSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
constexpr socket_t kNoSocket = -1;
#endif

namespace net {

namespace {

constexpr uint32_t kMagic = 0x4E514D49; // "IMQN"
constexpr uint16_t kProtocol = 3; // (2: CONNECT carries the game data's content; 3: and an instance's key)
// Offered after protocol 3's CONNECT (offer u16, ids u8): an mmo server answers ACCEPT with it and
// numbers the session per client (docs/wire-protocol.md section 7); other hosts ignore the offer
constexpr uint16_t kProtocolViews = 4;
constexpr size_t kMaxPacket = 1200;     // stays under common path MTUs
constexpr int kKeepaliveMs = 100;       // a packet at least this often (it carries the acks)
constexpr int kFlushMs = 16;            // queued messages wait at most this long
constexpr int kConnectRetryMs = 250;
constexpr uint16_t kWindow = 256;       // reliable messages in flight past the oldest unacknowledged one

enum PacketType : uint8_t { CONNECT = 1, ACCEPT, REJECT, DATA, DISCONNECT, PUNCH };
enum SystemMessage : uint8_t { SYS_JOIN = 1, SYS_LEAVE };

using Clock = std::chrono::steady_clock;

int64_t now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// a is newer than b, with wraparound
bool seq_newer(uint16_t a, uint16_t b)
{
    return a != b && static_cast<uint16_t>(a - b) < 0x8000;
}

struct Writer {
    std::vector<uint8_t> b;
    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v) { u8(v & 0xff); u8(v >> 8); }
    void u32(uint32_t v) { u16(v & 0xffff); u16(v >> 16); }
    void str(const std::string& s)
    {
        size_t n = std::min<size_t>(s.size(), 255);
        u8(static_cast<uint8_t>(n));
        b.insert(b.end(), s.begin(), s.begin() + n);
    }
    void bytes(const void* p, size_t n) { b.insert(b.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
};

struct Reader {
    const uint8_t* p;
    size_t n;
    bool ok = true;
    bool need(size_t k)
    {
        if (!ok || n < k) {
            ok = false;
            return false;
        }
        return true;
    }
    uint8_t u8()
    {
        if (!need(1)) {
            return 0;
        }
        n--;
        return *p++;
    }
    uint16_t u16() { uint16_t lo = u8(); return static_cast<uint16_t>(lo | (u8() << 8)); }
    uint32_t u32() { uint32_t lo = u16(); return lo | (static_cast<uint32_t>(u16()) << 16); }
    std::string str()
    {
        size_t k = u8();
        if (!need(k)) {
            return {};
        }
        std::string s(reinterpret_cast<const char*>(p), k);
        p += k;
        n -= k;
        return s;
    }
};

// One message as queued or received.
struct Msg {
    bool reliable = false;
    uint8_t from = 0, to = 0, channel = 0;
    uint16_t id = 0;
    std::vector<uint8_t> data;
    int64_t sent_ms = -1;  // reliable: last time it went out (-1: not yet)
    int64_t first_ms = -1; // reliable: first time it went out
    size_t wire_size() const { return 6 + (reliable ? 2 : 0) + data.size(); }
};

// A connection to one other machine (the host has one per guest; a guest has one, to the host).
struct Link {
    bool active = false;
    sockaddr_in addr {};
    uint8_t id = 0;
    std::string name;
    bool instance = false; // host: one of its hub's instances (Config::instance_key), not a player
    int64_t last_recv_ms = 0, last_send_ms = 0;
    // Packets
    uint16_t next_seq = 0;
    uint16_t remote_seq = 0; // newest packet received
    uint32_t recv_bits = 0;  // the 32 packets before remote_seq: bit i = remote_seq - 1 - i
    bool received_any = false;
    struct Sent {
        uint16_t seq = 0;
        bool used = false, acked = false;
        int64_t ms = 0;
        std::vector<uint16_t> reliable; // ids carried
    };
    Sent sent[256]; // by seq % 256
    int rtt_ms = -1;
    // Messages
    uint16_t next_reliable = 0;
    std::deque<Msg> reliable_out; // unacknowledged, in id order
    std::vector<Msg> unreliable_out;
    uint16_t next_expected = 0;
    std::map<uint16_t, Msg> reliable_in; // arrived ahead of next_expected
};

bool sockaddr_equal(const sockaddr_in& a, const sockaddr_in& b)
{
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

void close_socket(socket_t s)
{
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

bool sockets_ready()
{
#ifdef _WIN32
    static bool wsa = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return wsa;
#else
    return true;
#endif
}

// A non-blocking UDP socket bound to port (0: any), or kNoSocket.
socket_t open_udp(uint16_t port)
{
    socket_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNoSocket) {
        return s;
    }
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    // Don't let an ICMP "port unreachable" end the socket's reads (Windows reports it on recv).
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof(off), nullptr, 0, &ret, nullptr, nullptr);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    sockaddr_in local {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(port);
    if (bind(s, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
        close_socket(s);
        return kNoSocket;
    }
    return s;
}

// "name", "1.2.3.4" or either with ":port".
bool resolve(const std::string& text, uint16_t default_port, sockaddr_in* out)
{
    std::string name = text;
    uint16_t port = default_port;
    size_t colon = name.rfind(':');
    if (colon != std::string::npos) {
        port = static_cast<uint16_t>(std::atoi(name.c_str() + colon + 1));
        name.resize(colon);
    }
    addrinfo hints {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (name.empty() || getaddrinfo(name.c_str(), nullptr, &hints, &res) != 0 || !res) {
        return false;
    }
    std::memcpy(out, res->ai_addr, sizeof(sockaddr_in));
    out->sin_port = htons(port);
    freeaddrinfo(res);
    return true;
}

// The address of this machine on the network that reaches to (its LAN address), 0 if unknown.
uint32_t local_address_toward(const sockaddr_in& to)
{
    socket_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNoSocket) {
        return 0;
    }
    uint32_t ip = 0;
    sockaddr_in me {};
    socklen_t len = sizeof(me);
    if (connect(s, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) == 0 && getsockname(s, reinterpret_cast<sockaddr*>(&me), &len) == 0) {
        ip = ntohl(me.sin_addr.s_addr);
    }
    close_socket(s);
    return ip;
}

// A loopback or private (RFC 1918, link-local) address: one only its own network reaches.
bool is_local_ip(uint32_t ip)
{
    uint32_t a = ip >> 24, b = (ip >> 16) & 0xff;
    return a == 127 || a == 10 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

sockaddr_in make_addr(uint32_t ip, uint16_t port)
{
    sockaddr_in a {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    return a;
}

Writer lobby_header(LobbyPacket t)
{
    Writer w;
    w.u32(kLobbyMagic);
    w.u8(t);
    return w;
}

} // namespace

struct Session::Impl {
    Config cfg;
    socket_t sock = kNoSocket;
    std::thread thread;
    std::atomic<bool> quit { false };
    std::atomic<bool> running { false };
    mutable std::mutex mutex;
    // Guarded by mutex
    bool connected = false;
    uint8_t self = 0;
    int protocol = kProtocol; // guest: what the host accepted us with (kProtocolViews from an mmo server)
    Link links[kMaxPeers]; // host: by guest id; guest: links[0] is the host
    std::map<uint8_t, std::string> names; // everyone else in the session, by id
    std::deque<Event> events;
    std::condition_variable event_cv; // Session::wait
    int64_t started_ms = 0, last_connect_ms = 0;
    std::mt19937 rng { 12345 };
    // The lobby (cfg.lobby set)
    bool use_lobby = false;
    sockaddr_in lobby_addr {};
    uint32_t lan_ip = 0;          // host: ours, for players behind the same router
    int64_t last_lobby_ms = 0;    // host: last REGISTER; guest: last JOIN
    int64_t lobby_seen_ms = -1;   // host: last REGISTERED
    uint32_t lobby_id = 0;        // host: our listing's id
    std::string listing_name;     // host: the name listed (set_listing_name); unlisted until set

    // ---- sockets ----

    void raw_send(const sockaddr_in& to, const std::vector<uint8_t>& b)
    {
        if (cfg.loss_percent > 0 && static_cast<int>(rng() % 100) < cfg.loss_percent) {
            return;
        }
        sendto(sock, reinterpret_cast<const char*>(b.data()), static_cast<int>(b.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    }

    static Writer header(PacketType t)
    {
        Writer w;
        w.u32(kMagic);
        w.u8(t);
        return w;
    }

    // ---- links ----

    Link* link_for_peer(uint8_t id)
    {
        if (cfg.host) {
            return id < kMaxPeers && id != kHost && links[id].active ? &links[id] : nullptr;
        }
        return links[0].active ? &links[0] : nullptr;
    }

    Link* link_from(const sockaddr_in& a)
    {
        for (Link& l : links) {
            if (l.active && sockaddr_equal(l.addr, a)) {
                return &l;
            }
        }
        return nullptr;
    }

    void queue(Link& l, Msg m)
    {
        if (m.reliable) {
            m.id = l.next_reliable++;
            l.reliable_out.push_back(std::move(m));
        }
        else {
            l.unreliable_out.push_back(std::move(m));
        }
    }

    void emit(Event e)
    {
        events.push_back(std::move(e));
        event_cv.notify_all();
    }

    void system_to(Link& l, uint8_t what, uint8_t id, const std::string& name)
    {
        Msg m;
        m.reliable = true;
        m.from = kHost;
        m.to = l.id;
        m.channel = kSystemChannel;
        Writer w;
        w.u8(what);
        w.u8(id);
        w.str(name);
        m.data = std::move(w.b);
        queue(l, std::move(m));
    }

    // Host: a guest left (or timed out).
    void drop_guest(Link& l, const char* why)
    {
        uint8_t id = l.id;
        l = Link {};
        names.erase(id);
        for (Link& o : links) {
            if (o.active) {
                system_to(o, SYS_LEAVE, id, why);
            }
        }
        Event e;
        e.type = Event::Left;
        e.peer = id;
        e.text = why;
        emit(std::move(e));
    }

    // Guest: the session is over.
    void fail(const std::string& why)
    {
        for (auto& [id, name] : names) {
            Event e;
            e.type = Event::Left;
            e.peer = id;
            emit(std::move(e));
        }
        names.clear();
        links[0] = Link {};
        connected = false;
        Event e;
        e.type = Event::Failed;
        e.text = why;
        emit(std::move(e));
        quit = true;
    }

    // ---- receiving ----

    void deliver(Msg&& m)
    {
        if (m.channel == kSystemChannel) {
            if (cfg.host) {
                return; // guests don't send these
            }
            Reader r { m.data.data(), m.data.size() };
            uint8_t what = r.u8();
            uint8_t id = r.u8();
            std::string text = r.str();
            if (!r.ok || id == self) {
                return;
            }
            Event e;
            e.peer = id;
            e.text = text;
            if (protocol >= kProtocolViews && what == SYS_JOIN && r.n >= 5) { // (player u32, flags u8)
                e.player = r.u32();
                e.in_view = (r.u8() & 1) != 0;
            }
            if (what == SYS_JOIN) {
                names[id] = text;
                e.type = Event::Joined;
            }
            else {
                names.erase(id);
                e.type = Event::Left;
                e.in_view = protocol >= kProtocolViews && text == "view";
            }
            emit(std::move(e));
            return;
        }
        Event e;
        e.type = Event::Message;
        e.peer = m.from;
        e.channel = m.channel;
        e.data = std::move(m.data);
        emit(std::move(e));
    }

    // A message arrived from link l (in order, for reliable ones).
    void route(Link& l, Msg&& m)
    {
        if (cfg.host) {
            m.from = l.id; // guests can't speak for others
            if (cfg.guest_filter && !cfg.guest_filter(l.id, l.instance, m.channel, m.data)) {
                return; // (neither relayed nor taken here)
            }
            uint8_t to = m.to;
            if (to == kBroadcast || (to != kHost && to < kMaxPeers)) {
                bool filtered = to == kBroadcast && !m.reliable && cfg.relay_filter;
                for (Link& o : links) {
                    if (o.active && &o != &l && (to == kBroadcast || o.id == to) && (!filtered || cfg.relay_filter(m.from, o.id, m.channel, m.data))) {
                        Msg f;
                        f.reliable = m.reliable;
                        f.from = m.from;
                        f.to = to;
                        f.channel = m.channel;
                        f.data = m.data;
                        queue(o, std::move(f));
                    }
                }
            }
            if (to != kHost && to != kBroadcast) {
                return;
            }
        }
        deliver(std::move(m));
    }

    void on_ack(Link& l, uint16_t seq, int64_t t)
    {
        Link::Sent& s = l.sent[seq % 256];
        if (!s.used || s.seq != seq || s.acked) {
            return;
        }
        s.acked = true;
        int sample = static_cast<int>(t - s.ms);
        l.rtt_ms = l.rtt_ms < 0 ? sample : (l.rtt_ms * 7 + sample) / 8;
        for (uint16_t id : s.reliable) {
            auto it = std::find_if(l.reliable_out.begin(), l.reliable_out.end(), [id](const Msg& m) { return m.id == id; });
            if (it != l.reliable_out.end()) {
                l.reliable_out.erase(it);
            }
        }
    }

    void on_data(Link& l, Reader& r, int64_t t)
    {
        uint16_t seq = r.u16();
        uint16_t ack = r.u16();
        uint32_t bits = r.u32();
        if (!r.ok) {
            return;
        }
        l.last_recv_ms = t;
        // Acknowledgements of our packets
        on_ack(l, ack, t);
        for (int i = 0; i < 32; i++) {
            if (bits & (1u << i)) {
                on_ack(l, static_cast<uint16_t>(ack - 1 - i), t);
            }
        }
        // Their packet number; drop duplicates
        if (!l.received_any) {
            l.received_any = true;
            l.remote_seq = seq;
            l.recv_bits = 0;
        }
        else if (seq_newer(seq, l.remote_seq)) {
            uint16_t d = static_cast<uint16_t>(seq - l.remote_seq);
            l.recv_bits = d >= 33 ? 0 : d == 32 ? (1u << 31) : ((l.recv_bits << d) | (1u << (d - 1)));
            l.remote_seq = seq;
        }
        else {
            uint16_t d = static_cast<uint16_t>(l.remote_seq - seq);
            if (d == 0 || d > 32 || (l.recv_bits & (1u << (d - 1)))) {
                return; // a duplicate, or too old to tell
            }
            l.recv_bits |= 1u << (d - 1);
        }
        // Messages
        while (r.ok && r.n > 0) {
            Msg m;
            uint8_t flags = r.u8();
            m.reliable = flags & 1;
            m.from = r.u8();
            m.to = r.u8();
            m.channel = r.u8();
            if (m.reliable) {
                m.id = r.u16();
            }
            uint16_t len = r.u16();
            if (!r.need(len)) {
                return;
            }
            m.data.assign(r.p, r.p + len);
            r.p += len;
            r.n -= len;
            if (!m.reliable) {
                route(l, std::move(m));
                continue;
            }
            if (m.id == l.next_expected) {
                l.next_expected++;
                route(l, std::move(m));
                for (auto it = l.reliable_in.find(l.next_expected); it != l.reliable_in.end(); it = l.reliable_in.find(l.next_expected)) {
                    Msg next = std::move(it->second);
                    l.reliable_in.erase(it);
                    l.next_expected++;
                    route(l, std::move(next));
                }
            }
            else if (seq_newer(m.id, l.next_expected)) {
                l.reliable_in.emplace(m.id, std::move(m));
            }
        }
    }

    void on_lobby(Reader& r, int64_t t)
    {
        uint8_t type = r.u8();
        if (cfg.host) {
            if (type == LOBBY_REGISTERED) {
                uint32_t id = r.u32();
                if (r.ok) {
                    lobby_id = id;
                    lobby_seen_ms = t;
                }
            }
            else if (type == LOBBY_PUNCH) {
                uint32_t ip = r.u32();
                uint16_t port = r.u16();
                if (r.ok && !link_from(make_addr(ip, port))) {
                    Writer w = header(PUNCH);
                    for (int i = 0; i < 2; i++) {
                        raw_send(make_addr(ip, port), w.b);
                    }
                }
            }
            return;
        }
        if (connected || links[0].active) {
            return;
        }
        if (type == LOBBY_JOININFO) {
            uint32_t id = r.u32();
            uint32_t ip = r.u32();
            uint16_t port = r.u16();
            if (r.ok && id == cfg.lobby_session) {
                Link& h = links[0];
                h.active = true;
                h.id = kHost;
                // 0: the host is where the lobby is (the lobby runs on its machine or network).
                h.addr = make_addr(ip ? ip : ntohl(lobby_addr.sin_addr.s_addr), port);
                last_connect_ms = 0; // CONNECT right away
            }
        }
        else if (type == LOBBY_NOSESSION) {
            uint32_t id = r.u32();
            if (r.ok && id == cfg.lobby_session) {
                fail("that session is no longer listed");
            }
        }
    }

    void on_packet(const sockaddr_in& from, const uint8_t* p, size_t n, int64_t t)
    {
        Reader r { p, n };
        uint32_t magic = r.u32();
        if (magic == kLobbyMagic && use_lobby && sockaddr_equal(from, lobby_addr)) {
            on_lobby(r, t);
            return;
        }
        if (magic != kMagic) {
            return;
        }
        uint8_t type = r.u8();
        Link* l = link_from(from);
        if (cfg.host) {
            if (type == CONNECT) {
                uint16_t proto = r.u16();
                uint32_t build = r.u32();
                std::string name = r.str();
                std::string content, content_mods, key;
                if (proto == kProtocol) {
                    content = r.str();
                    content_mods = r.str();
                    key = r.str();
                }
                if (!r.ok) {
                    return;
                }
                if (l) { // our ACCEPT was lost
                    Writer w = header(ACCEPT);
                    w.u8(l->id);
                    raw_send(from, w.b);
                    return;
                }
                const char* reject = nullptr;
                std::string reject_text;
                if (proto != kProtocol || build != cfg.build) {
                    reject = "different game version";
                }
                else if (content != cfg.content) {
                    // (named both ways: which mods change the game for whom)
                    auto named = [](const std::string& m) { return m.empty() ? std::string("none") : m; };
                    reject_text = "different game data: mods the host plays with: " + named(cfg.content_mods) + "; yours: " + named(content_mods);
                    reject = reject_text.c_str();
                }
                // Players and a hub's instances each have their own slots: instances never take a
                // player's place.
                bool instance = !cfg.instance_key.empty() && key == cfg.instance_key;
                int id = -1, same_kind = 0;
                for (int i = 1; i < kMaxPeers; i++) {
                    if (!links[i].active) {
                        id = id < 0 ? i : id;
                    }
                    else if (links[i].instance == instance) {
                        same_kind++;
                    }
                }
                if (!reject && (id < 0 || same_kind >= (instance ? kMaxInstanceGuests : kMaxPlayerGuests))) {
                    reject = instance ? "no room for another instance" : "the session is full";
                }
                if (reject) {
                    Writer w = header(REJECT);
                    w.str(reject);
                    raw_send(from, w.b);
                    return;
                }
                Link& nl = links[id];
                nl = Link {};
                nl.active = true;
                nl.addr = from;
                nl.id = static_cast<uint8_t>(id);
                nl.name = name;
                nl.instance = instance;
                nl.last_recv_ms = t;
                Writer w = header(ACCEPT);
                w.u8(nl.id);
                raw_send(from, w.b);
                // Tell the newcomer who is here, and everyone else about the newcomer.
                system_to(nl, SYS_JOIN, kHost, cfg.name);
                for (Link& o : links) {
                    if (o.active && &o != &nl) {
                        system_to(nl, SYS_JOIN, o.id, o.name);
                        system_to(o, SYS_JOIN, nl.id, nl.name);
                    }
                }
                names[nl.id] = name;
                Event e;
                e.type = Event::Joined;
                e.peer = nl.id;
                e.text = name;
                e.instance = nl.instance;
                emit(std::move(e));
                return;
            }
            if (!l) {
                return;
            }
            if (type == DATA) {
                on_data(*l, r, t);
            }
            else if (type == DISCONNECT) {
                drop_guest(*l, "left");
            }
            return;
        }
        // Guest
        if (!sockaddr_equal(from, links[0].addr)) {
            return;
        }
        if (type == ACCEPT) {
            uint8_t id = r.u8();
            uint16_t proto = r.ok && r.n >= 2 ? r.u16() : kProtocol; // (one byte: protocol 3)
            if (r.ok && !connected) {
                connected = true;
                self = id;
                protocol = proto == kProtocolViews ? kProtocolViews : kProtocol;
                links[0].last_recv_ms = t;
            }
        }
        else if (type == REJECT) {
            std::string why = r.str();
            fail("the host refused: " + why);
        }
        else if (type == DATA && connected) {
            on_data(links[0], r, t);
        }
        else if (type == DISCONNECT && connected) {
            fail("the host left");
        }
    }

    // ---- sending ----

    void flush(Link& l, int64_t t, bool force)
    {
        int resend_ms = std::max(50, l.rtt_ms < 0 ? 200 : l.rtt_ms * 3 / 2 + 20);
        // Only the window past the oldest unacknowledged message goes out, so the receiver's
        // reordering buffer and the ids' wraparound stay bounded.
        auto in_window = [&](const Msg& m) { return l.reliable_out.empty() || static_cast<uint16_t>(m.id - l.reliable_out.front().id) < kWindow; };
        bool due_reliable = false;
        for (const Msg& m : l.reliable_out) {
            if (!in_window(m)) {
                break;
            }
            if (m.sent_ms < 0 || t - m.sent_ms >= resend_ms) {
                due_reliable = true;
                break;
            }
        }
        if (!force && !due_reliable && l.unreliable_out.empty() && t - l.last_send_ms < kKeepaliveMs) {
            return;
        }
        // One or more packets until everything due is out.
        size_t next_unreliable = 0;
        auto rel = l.reliable_out.begin();
        bool first = true;
        while (first || rel != l.reliable_out.end() || next_unreliable < l.unreliable_out.size()) {
            first = false;
            Writer w = header(DATA);
            uint16_t seq = l.next_seq++;
            w.u16(seq);
            w.u16(l.remote_seq);
            w.u32(l.recv_bits);
            Link::Sent& s = l.sent[seq % 256];
            s = Link::Sent {};
            s.used = true;
            s.seq = seq;
            s.ms = t;
            auto put = [&](const Msg& m) {
                w.u8(m.reliable ? 1 : 0);
                w.u8(m.from);
                w.u8(m.to);
                w.u8(m.channel);
                if (m.reliable) {
                    w.u16(m.id);
                }
                w.u16(static_cast<uint16_t>(m.data.size()));
                w.bytes(m.data.data(), m.data.size());
            };
            for (; rel != l.reliable_out.end(); ++rel) {
                if (!in_window(*rel)) {
                    rel = l.reliable_out.end();
                    break;
                }
                if (rel->sent_ms >= 0 && t - rel->sent_ms < resend_ms) {
                    continue;
                }
                if (w.b.size() + rel->wire_size() > kMaxPacket) {
                    break;
                }
                put(*rel);
                rel->sent_ms = t;
                if (rel->first_ms < 0) {
                    rel->first_ms = t;
                }
                s.reliable.push_back(rel->id);
            }
            for (; next_unreliable < l.unreliable_out.size(); next_unreliable++) {
                const Msg& m = l.unreliable_out[next_unreliable];
                if (w.b.size() + m.wire_size() > kMaxPacket) {
                    break;
                }
                put(m);
            }
            raw_send(l.addr, w.b);
            l.last_send_ms = t;
            // Stop if nothing fit (can't happen with kMaxMessage < kMaxPacket, but be safe).
            if (s.reliable.empty() && w.b.size() <= 13 && (rel != l.reliable_out.end() || next_unreliable < l.unreliable_out.size())) {
                break;
            }
        }
        l.unreliable_out.clear();
    }

    void tick(int64_t t)
    {
        if (cfg.host && use_lobby && !listing_name.empty() && (last_lobby_ms == 0 || t - last_lobby_ms >= kLobbyRegisterMs)) {
            last_lobby_ms = t;
            Writer w = lobby_header(LOBBY_REGISTER);
            w.u16(kLobbyProtocol);
            w.u32(cfg.build);
            w.str(listing_name);
            // Players: the guests and the host, unless the host is a dedicated server; its
            // instances (guests in their own slots) neither, nor their places.
            int players = cfg.dedicated ? 0 : 1;
            for (int i = 1; i < kMaxPeers; i++) {
                players += links[i].active && !links[i].instance ? 1 : 0;
            }
            w.u8(static_cast<uint8_t>(players));
            w.u8(static_cast<uint8_t>((cfg.dedicated ? 0 : 1) + kMaxPlayerGuests));
            w.u32(lan_ip);
            w.u16(cfg.port);
            w.u32(content_short(cfg.content));
            w.str(cfg.content_mods.substr(0, kLobbyModsMax));
            raw_send(lobby_addr, w.b);
        }
        if (!cfg.host && !connected) {
            if (t - started_ms > cfg.timeout_ms) {
                fail(links[0].active ? "no answer from the host" : "no answer from the lobby");
                return;
            }
            if (!links[0].active) { // joining through the lobby: where is the host?
                if (t - last_lobby_ms >= kConnectRetryMs) {
                    last_lobby_ms = t;
                    Writer w = lobby_header(LOBBY_JOIN);
                    w.u16(kLobbyProtocol);
                    w.u32(cfg.lobby_session);
                    raw_send(lobby_addr, w.b);
                }
                return;
            }
            if (t - last_connect_ms >= kConnectRetryMs) {
                last_connect_ms = t;
                Writer w = header(CONNECT);
                w.u16(kProtocol);
                w.u32(cfg.build);
                w.str(cfg.name);
                w.str(cfg.content);
                w.str(cfg.content_mods.substr(0, 200));
                w.str(cfg.instance_key.substr(0, 200));
                w.u16(kProtocolViews); // (the offer: a protocol 3 host reads no further)
                w.u8(static_cast<uint8_t>(kMaxPeers));
                raw_send(links[0].addr, w.b);
            }
            return;
        }
        for (Link& l : links) {
            if (!l.active) {
                continue;
            }
            if (t - l.last_recv_ms > cfg.timeout_ms) {
                if (cfg.host) {
                    drop_guest(l, "timed out");
                    continue;
                }
                fail("lost the connection to the host");
                return;
            }
            if (!l.reliable_out.empty() && l.reliable_out.front().first_ms >= 0 && t - l.reliable_out.front().first_ms > cfg.timeout_ms) {
                if (cfg.host) {
                    drop_guest(l, "stopped answering");
                    continue;
                }
                fail("the host stopped answering");
                return;
            }
            flush(l, t, false);
        }
    }

    void run()
    {
        std::vector<uint8_t> buf(2048);
        int64_t last_tick = 0;
        while (!quit) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(sock, &set);
            // Until a packet comes or the next tick is due (a fixed 4 ms woke an idle process 250
            // times a second for a tick that runs every kFlushMs).
            int64_t due = last_tick + kFlushMs - now_ms();
            timeval tv { 0, static_cast<long>(std::clamp<int64_t>(due, 1, kFlushMs) * 1000) };
            select(static_cast<int>(sock) + 1, &set, nullptr, nullptr, &tv);
            std::lock_guard<std::mutex> lock(mutex);
            int64_t t = now_ms();
            for (;;) {
                sockaddr_in from {};
                socklen_t len = sizeof(from);
                int n = static_cast<int>(recvfrom(sock, reinterpret_cast<char*>(buf.data()), static_cast<int>(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len));
                if (n <= 0) {
                    break;
                }
                on_packet(from, buf.data(), static_cast<size_t>(n), t);
                if (quit) {
                    break;
                }
            }
            if (!quit && t - last_tick >= kFlushMs) {
                last_tick = t;
                tick(t);
            }
        }
        // Say goodbye (a few times: UDP)
        std::lock_guard<std::mutex> lock(mutex);
        Writer w = header(DISCONNECT);
        Writer unlist = lobby_header(LOBBY_UNREGISTER);
        for (int i = 0; i < 3; i++) {
            for (Link& l : links) {
                if (l.active) {
                    raw_send(l.addr, w.b);
                }
            }
            if (cfg.host && use_lobby && !listing_name.empty()) {
                raw_send(lobby_addr, unlist.b);
            }
        }
        running = false;
    }
};

Session::Session() : m_impl(new Impl) { }

Session::~Session()
{
    stop();
}

bool Session::start(const Config& config, std::string* error)
{
    stop();
    Impl& s = *m_impl;
    auto failed = [&](const std::string& why) {
        if (error) {
            *error = why;
        }
        if (s.sock != kNoSocket) {
            close_socket(s.sock);
            s.sock = kNoSocket;
        }
        return false;
    };
    if (!sockets_ready()) {
        return failed("Winsock did not start");
    }
    s.cfg = config;
    s.quit = false;
    s.connected = config.host;
    s.self = config.host ? kHost : 0;
    for (Link& l : s.links) {
        l = Link {};
    }
    s.names.clear();
    s.events.clear();
    s.sock = open_udp(config.host ? config.port : 0);
    if (s.sock == kNoSocket) {
        return failed("could not use UDP port " + std::to_string(config.host ? config.port : 0) + " (in use?)");
    }
    s.use_lobby = !config.lobby.empty() && (config.host || config.lobby_session != 0);
    s.last_lobby_ms = 0;
    s.lobby_seen_ms = -1;
    s.lobby_id = 0;
    s.listing_name.clear();
    if (s.use_lobby) {
        if (!resolve(config.lobby, kLobbyPort, &s.lobby_addr)) {
            return failed("could not find the lobby '" + config.lobby + "'");
        }
        s.lan_ip = local_address_toward(s.lobby_addr);
    }
    if (!config.host && !s.use_lobby) {
        addrinfo hints {};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(config.address.c_str(), nullptr, &hints, &res) != 0 || !res) {
            return failed("could not find the host '" + config.address + "'");
        }
        Link& h = s.links[0];
        h.active = true;
        h.id = kHost;
        std::memcpy(&h.addr, res->ai_addr, sizeof(sockaddr_in));
        h.addr.sin_port = htons(config.port);
        freeaddrinfo(res);
    }
    s.started_ms = now_ms();
    s.last_connect_ms = 0;
    s.running = true;
    s.thread = std::thread([&s] { s.run(); });
    return true;
}

void Session::stop()
{
    Impl& s = *m_impl;
    s.quit = true;
    if (s.thread.joinable()) {
        s.thread.join();
    }
    if (s.sock != kNoSocket) {
        close_socket(s.sock);
        s.sock = kNoSocket;
    }
    s.running = false;
}

bool Session::connected() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->running && m_impl->connected;
}

uint8_t Session::self() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->self;
}

int Session::protocol() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->protocol;
}

bool Session::send(uint8_t to, uint8_t channel, const void* data, size_t size, bool reliable)
{
    Impl& s = *m_impl;
    if (size > kMaxMessage || channel == kSystemChannel) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.running || !s.connected) {
        return false;
    }
    Msg m;
    m.reliable = reliable;
    m.from = s.self;
    m.to = to;
    m.channel = channel;
    m.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    if (s.cfg.host) {
        bool any = false;
        bool filtered = to == kBroadcast && !reliable && s.cfg.relay_filter;
        for (Link& l : s.links) {
            if (l.active && (to == kBroadcast || l.id == to) && (!filtered || s.cfg.relay_filter(m.from, l.id, channel, m.data))) {
                Msg copy = m;
                s.queue(l, std::move(copy));
                any = true;
            }
        }
        return any || to == kBroadcast;
    }
    if (to == s.self) {
        return false;
    }
    s.queue(s.links[0], std::move(m));
    return true;
}

void Session::wait(int ms)
{
    Impl& s = *m_impl;
    std::unique_lock<std::mutex> lock(s.mutex);
    s.event_cv.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !s.events.empty(); });
}

bool Session::poll(Event* out)
{
    Impl& s = *m_impl;
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.events.empty()) {
        return false;
    }
    *out = std::move(s.events.front());
    s.events.pop_front();
    return true;
}

void Session::set_listing_name(const std::string& name)
{
    Impl& s = *m_impl;
    std::lock_guard<std::mutex> lock(s.mutex);
    if (name != s.listing_name) {
        s.listing_name = name;
        s.last_lobby_ms = 0; // register (again) now
    }
}

std::string Session::lobby_status() const
{
    Impl& s = *m_impl;
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.use_lobby || !s.cfg.host) {
        return {};
    }
    if (s.listing_name.empty()) {
        return "listed on the lobby once a save is loaded";
    }
    if (s.lobby_seen_ms >= 0 && now_ms() - s.lobby_seen_ms < kLobbyRegisterMs * 3) {
        return "listed on the lobby (session " + std::to_string(s.lobby_id) + ")";
    }
    return s.lobby_seen_ms < 0 ? "waiting for the lobby" : "the lobby stopped answering";
}

std::vector<PeerInfo> Session::peers() const
{
    Impl& s = *m_impl;
    std::lock_guard<std::mutex> lock(s.mutex);
    std::vector<PeerInfo> v;
    for (auto& [id, name] : s.names) {
        PeerInfo p;
        p.id = id;
        p.name = name;
        Link* l = s.cfg.host ? (id < kMaxPeers && s.links[id].active ? &s.links[id] : nullptr) : (s.links[0].active ? &s.links[0] : nullptr);
        p.rtt_ms = l ? l->rtt_ms : -1;
        v.push_back(p);
    }
    return v;
}

} // namespace net

namespace net {

uint32_t content_short(const std::string& fingerprint)
{
    return fingerprint.size() >= 8 ? static_cast<uint32_t>(std::strtoul(fingerprint.substr(0, 8).c_str(), nullptr, 16)) : 0;
}

bool lobby_list(const std::string& lobby, uint32_t build, std::vector<LobbySession>* out, std::string* error)
{
    auto failed = [&](const std::string& why) {
        if (error) {
            *error = why;
        }
        return false;
    };
    out->clear();
    if (!sockets_ready()) {
        return failed("Winsock did not start");
    }
    sockaddr_in to {};
    if (!resolve(lobby, kLobbyPort, &to)) {
        return failed("could not find the lobby '" + lobby + "'");
    }
    socket_t s = open_udp(0);
    if (s == kNoSocket) {
        return failed("could not create a UDP socket");
    }
    Writer w = lobby_header(LOBBY_LIST);
    w.u16(kLobbyProtocol);
    w.u32(build);
    std::vector<uint8_t> buf(2048);
    for (int attempt = 0; attempt < 4; attempt++) {
        sendto(s, reinterpret_cast<const char*>(w.b.data()), static_cast<int>(w.b.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
        int64_t until = now_ms() + 500;
        while (now_ms() < until) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(s, &set);
            timeval tv { 0, 20000 };
            select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &tv);
            sockaddr_in from {};
            socklen_t len = sizeof(from);
            int n = static_cast<int>(recvfrom(s, reinterpret_cast<char*>(buf.data()), static_cast<int>(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len));
            if (n <= 0 || !sockaddr_equal(from, to)) {
                continue;
            }
            Reader r { buf.data(), static_cast<size_t>(n) };
            if (r.u32() != kLobbyMagic || r.u8() != LOBBY_LISTING) {
                continue;
            }
            int count = r.u8();
            for (int i = 0; i < count && r.ok; i++) {
                LobbySession e;
                e.id = r.u32();
                e.name = r.str();
                e.players = r.u8();
                e.max = r.u8();
                e.content = r.u32();
                e.mods = r.str();
                if (r.ok) {
                    out->push_back(e);
                }
            }
            close_socket(s);
            return true;
        }
    }
    close_socket(s);
    return failed("no answer from the lobby");
}

int run_lobby(uint16_t port, const std::atomic<bool>& quit, void (*log)(const char* line))
{
    auto say = [&](const std::string& line) {
        if (log) {
            log(line.c_str());
        }
    };
    if (!sockets_ready()) {
        say("Winsock did not start");
        return 1;
    }
    socket_t s = open_udp(port);
    if (s == kNoSocket) {
        say("could not use UDP port " + std::to_string(port) + " (in use?)");
        return 1;
    }
    say("lobby listening on UDP port " + std::to_string(port));
    struct Listing {
        sockaddr_in addr {};      // the host's session socket, as we see it
        uint32_t lan_ip = 0;
        uint16_t lan_port = 0;
        uint32_t build = 0;
        std::string name;
        uint8_t players = 0, max = 0;
        uint32_t content = 0;
        std::string mods;
        int64_t seen_ms = 0;
    };
    const size_t kMaxListings = 4096;
    const int kPacketsPerSecond = 40; // from one address; more are dropped
    std::map<uint32_t, Listing> listings; // by id
    std::unordered_map<uint64_t, std::pair<int64_t, int>> rate; // address: second, packets
    std::random_device seed;
    std::mt19937 rng(seed());
    auto key = [](const sockaddr_in& a) { return (static_cast<uint64_t>(a.sin_addr.s_addr) << 16) | a.sin_port; };
    auto id_of = [&](const sockaddr_in& a) -> uint32_t {
        for (auto& [id, l] : listings) {
            if (sockaddr_equal(l.addr, a)) {
                return id;
            }
        }
        return 0;
    };
    auto send = [&](const sockaddr_in& to, const Writer& w) {
        sendto(s, reinterpret_cast<const char*>(w.b.data()), static_cast<int>(w.b.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    };
    auto text = [](const sockaddr_in& a) {
        char b[32];
        uint32_t ip = ntohl(a.sin_addr.s_addr);
        std::snprintf(b, sizeof b, "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, ntohs(a.sin_port));
        return std::string(b);
    };
    std::vector<uint8_t> buf(2048);
    int64_t last_sweep = 0;
    while (!quit) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv { 0, 100000 };
        select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &tv);
        int64_t t = now_ms();
        for (;;) {
            sockaddr_in from {};
            socklen_t len = sizeof(from);
            int n = static_cast<int>(recvfrom(s, reinterpret_cast<char*>(buf.data()), static_cast<int>(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len));
            if (n <= 0) {
                break;
            }
            auto& rt = rate[key(from)];
            if (rt.first != t / 1000) {
                rt = { t / 1000, 0 };
            }
            if (++rt.second > kPacketsPerSecond) {
                continue;
            }
            Reader r { buf.data(), static_cast<size_t>(n) };
            if (r.u32() != kLobbyMagic) {
                continue;
            }
            uint8_t type = r.u8();
            if (type == LOBBY_REGISTER) {
                uint16_t proto = r.u16();
                uint32_t build = r.u32();
                std::string name = r.str();
                uint8_t players = r.u8();
                uint8_t max = r.u8();
                uint32_t lan_ip = r.u32();
                uint16_t lan_port = r.u16();
                uint32_t content = r.u32();
                std::string mods = r.str();
                if (!r.ok || proto != kLobbyProtocol) {
                    continue;
                }
                uint32_t id = id_of(from);
                if (!id) {
                    if (listings.size() >= kMaxListings) {
                        continue;
                    }
                    do {
                        id = rng();
                    } while (id == 0 || listings.count(id));
                    say("listed " + name + " at " + text(from) + " (session " + std::to_string(id) + ")");
                }
                Listing& l = listings[id];
                l.addr = from;
                l.lan_ip = lan_ip;
                l.lan_port = lan_port;
                l.build = build;
                l.name = name.substr(0, 31);
                l.players = players;
                l.max = max;
                l.content = content;
                l.mods = mods.substr(0, kLobbyModsMax);
                l.seen_ms = t;
                Writer w = lobby_header(LOBBY_REGISTERED);
                w.u32(id);
                send(from, w);
            }
            else if (type == LOBBY_UNREGISTER) {
                uint32_t id = id_of(from);
                if (id) {
                    say("unlisted " + listings[id].name);
                    listings.erase(id);
                }
            }
            else if (type == LOBBY_LIST) {
                uint16_t proto = r.u16();
                uint32_t build = r.u32();
                if (!r.ok || proto != kLobbyProtocol) {
                    continue;
                }
                std::vector<const std::pair<const uint32_t, Listing>*> v;
                for (auto& e : listings) {
                    if (e.second.build == build) {
                        v.push_back(&e);
                    }
                }
                // Sessions with room first, then by name.
                std::sort(v.begin(), v.end(), [](auto* a, auto* b) {
                    bool fa = a->second.players >= a->second.max, fb = b->second.players >= b->second.max;
                    return fa != fb ? fb : a->second.name < b->second.name;
                });
                if (v.size() > static_cast<size_t>(kLobbyListMax)) {
                    v.resize(kLobbyListMax);
                }
                Writer w = lobby_header(LOBBY_LISTING);
                w.u8(static_cast<uint8_t>(v.size()));
                for (auto* e : v) {
                    w.u32(e->first);
                    w.str(e->second.name);
                    w.u8(e->second.players);
                    w.u8(e->second.max);
                    w.u32(e->second.content);
                    w.str(e->second.mods);
                }
                send(from, w);
            }
            else if (type == LOBBY_JOIN) {
                uint16_t proto = r.u16();
                uint32_t id = r.u32();
                if (!r.ok || proto != kLobbyProtocol) {
                    continue;
                }
                auto it = listings.find(id);
                if (it == listings.end()) {
                    Writer w = lobby_header(LOBBY_NOSESSION);
                    w.u32(id);
                    send(from, w);
                    continue;
                }
                const Listing& l = it->second;
                // Where the guest finds the host. Behind the same router as the host: its LAN
                // address (routers seldom loop back). A host that registered from a loopback or
                // private address has the lobby on its machine or its network, and the lobby can't
                // know its public address: a guest elsewhere is told 0, "where you reached me" (the
                // lobby's address; the host's router forwards or punches its port as the lobby's),
                // and a guest on that network the host's LAN address.
                uint32_t host_ip = ntohl(l.addr.sin_addr.s_addr), guest_ip = ntohl(from.sin_addr.s_addr);
                bool same = from.sin_addr.s_addr == l.addr.sin_addr.s_addr && l.lan_ip != 0;
                bool host_local = is_local_ip(host_ip), guest_local = is_local_ip(guest_ip);
                uint32_t ip = host_ip;
                uint16_t port = ntohs(l.addr.sin_port);
                if (same || (host_local && guest_local && (host_ip >> 24) == 127 && l.lan_ip != 0)) {
                    ip = l.lan_ip;
                    port = l.lan_port;
                }
                else if (host_local && !guest_local) {
                    ip = 0;
                }
                Writer w = lobby_header(LOBBY_JOININFO);
                w.u32(id);
                w.u32(ip);
                w.u16(port);
                send(from, w);
                Writer p = lobby_header(LOBBY_PUNCH);
                p.u32(ntohl(from.sin_addr.s_addr));
                p.u16(ntohs(from.sin_port));
                send(l.addr, p);
            }
        }
        if (t - last_sweep >= 1000) {
            last_sweep = t;
            for (auto it = listings.begin(); it != listings.end();) {
                if (t - it->second.seen_ms > kLobbyExpireMs) {
                    say("expired " + it->second.name);
                    it = listings.erase(it);
                }
                else {
                    ++it;
                }
            }
            for (auto it = rate.begin(); it != rate.end();) {
                it = it->second.first < t / 1000 - 1 ? rate.erase(it) : std::next(it);
            }
        }
    }
    close_socket(s);
    return 0;
}

} // namespace net
