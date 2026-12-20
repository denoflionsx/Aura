// Online sessions over UDP: see net.h.
//
// Packets (little-endian), each starting with the magic and a type byte:
//   CONNECT    protocol u16, build u32, name (u8 length + bytes), content, content mods, version
//              (the commit, u8-length strings), ids u8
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
// lobby server itself is mmo/net (imoq_mmo_lobby).
#include "net/net.h"
#include "net/lobby.h"
#include "imoq_version.h" // (generated: cmake/version.cmake)
#include "include/pc_loc.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <unordered_map>
#ifdef __EMSCRIPTEN__
#include <emscripten/em_asm.h>
#include <emscripten/em_js.h>
#include <emscripten/websocket.h>
#endif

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


// Versions: games and servers meet only those built from the same commit (an older or newer one
// is refused at CONNECT, with both named). A build without one (no git, or a game from before this
// was sent) isn't checked here: the online build (net.h Config::build) turns those away.
static bool version_meets(const std::string& theirs)
{
    return theirs.empty() || std::string(IMOQ_VERSION).empty() || theirs == IMOQ_VERSION;
}
static std::string version_refusal(const char* who, const std::string& theirs)
{
    return PC_LocFormat(TRG("net.different_game_version_yours_is_update", "different game version: {0} {1}, yours is {2}. Update the game (in a browser, reload the page)"),
        { who, std::string(IMOQ_VERSION).substr(0, 7), theirs.substr(0, 7) });
}
namespace net {

#ifdef __EMSCRIPTEN__
EM_JS_DEPS(imoq_net_websocket, "emscripten_websocket_new");

// Whether the page came over https: the browser lets it open wss:// only (but to this computer).
static bool page_is_secure()
{
    return MAIN_THREAD_EM_ASM_INT({ return typeof location === 'object' && location.protocol === 'https:' ? 1 : 0; }) != 0;
}

// emscripten_websocket_new, but an address the browser refuses outright (it throws: ws:// from a
// page on https, or no address at all) is a failure with its reason, not the end of the program.
static EMSCRIPTEN_WEBSOCKET_T open_websocket(EmscriptenWebSocketCreateAttributes& attr, std::string* why)
{
    const int ws = MAIN_THREAD_EM_ASM_INT({
        try {
            return _emscripten_websocket_new($0);
        } catch (e) {
            console.warn('[web] WebSocket refused: ' + e);
            return e && e.name === 'SecurityError' ? -1001 : e && e.name === 'SyntaxError' ? -1002 : -1003;
        }
    }, &attr);
    if (ws == -1001) {
        *why = TRG("net.needs_a_wss_address", "needs a wss:// address");
    }
    else if (ws == -1002) {
        *why = TRG("net.not_a_servers_address", "not a server's address");
    }
    else if (ws <= 0) {
        *why = PC_LocFormat(TRG("net.could_not_open", "could not open {0}"), { attr.url });
    }
    return ws;
}
#endif

namespace {

constexpr uint32_t kMagic = 0x4E514D49; // "IMQN"
// The one protocol (docs/wire-protocol.md): CONNECT carries the game data's content, an instance's
// key and how many local ids the guest takes; ACCEPT says whether the session is server-run (an mmo
// server, which numbers peers per client); SYS_JOIN carries the lasting player id and whether the
// player was already there. Older games are refused ("different game version").
constexpr uint16_t kProtocol = 4;
constexpr uint8_t kAcceptServerRun = 1; // ACCEPT flags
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

// A non-blocking UDP socket bound to port (0: any), or kNoSocket. IMOQ_NET_LOCAL=1 (testing): for this
// machine only, so that Windows doesn't make firewall rules for every test copy.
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
    static const bool this_machine = [] {
        const char* e = std::getenv("IMOQ_NET_LOCAL");
        return e && *e && std::strcmp(e, "0") != 0;
    }();
    sockaddr_in local {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(this_machine ? INADDR_LOOPBACK : INADDR_ANY);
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
    bool server_run = false; // guest: the host is an mmo server (ACCEPT's kAcceptServerRun)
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
#ifdef __EMSCRIPTEN__
    // The browser has no UDP: a guest reaches the server over a WebSocket (the mmo server's
    // ws://host:port/imoq, docs/web.md), one binary message carrying one datagram, both ways. The
    // socket lives on the runtime's main thread (its callbacks run there and only queue what comes
    // in); the session's thread sends through it and takes what came in from ws_in.
    EMSCRIPTEN_WEBSOCKET_T ws = 0;
    std::mutex ws_mutex;
    std::condition_variable ws_cv;
    std::deque<std::vector<uint8_t>> ws_in; // guarded by ws_mutex
    std::atomic<bool> ws_open { false }, ws_closed { false };
    std::string ws_why;                     // guarded by ws_mutex: why it closed
    bool ws_was_open = false;               // (the session's thread: CONNECT at once on opening)

    static bool ws_on_open(int, const EmscriptenWebSocketOpenEvent*, void* user)
    {
        Impl* s = static_cast<Impl*>(user);
        s->ws_open = true;
        s->ws_cv.notify_all();
        return true;
    }
    static bool ws_on_message(int, const EmscriptenWebSocketMessageEvent* e, void* user)
    {
        Impl* s = static_cast<Impl*>(user);
        if (e->isText || e->numBytes == 0 || e->numBytes > 65536) {
            return true; // (the server sends none; ignored)
        }
        {
            std::lock_guard<std::mutex> lock(s->ws_mutex);
            s->ws_in.emplace_back(e->data, e->data + e->numBytes);
        }
        s->ws_cv.notify_all();
        return true;
    }
    static bool ws_on_close(int, const EmscriptenWebSocketCloseEvent* e, void* user)
    {
        Impl* s = static_cast<Impl*>(user);
        {
            std::lock_guard<std::mutex> lock(s->ws_mutex);
            if (s->ws_why.empty()) {
                s->ws_why = s->ws_open ? TR("net.the_connection_to_the_server_closed", "the connection to the server closed") : TR("net.cant_reach_the_server", "can't reach the server");
                // (the close code says who: 1006, no close frame: the network or a proxy dropped it;
                // 1000/1001, closed cleanly; 1002/1009, the server refused a message)
                s->ws_why += " (code " + std::to_string(e->code) + (e->wasClean ? "" : ", not clean");
                if (e->reason[0]) {
                    s->ws_why += std::string(": ") + e->reason;
                }
                s->ws_why += ")";
            }
        }
        s->ws_closed = true;
        s->ws_cv.notify_all();
        return true;
    }
    static bool ws_on_error(int, const EmscriptenWebSocketErrorEvent*, void* user)
    {
        Impl* s = static_cast<Impl*>(user);
        {
            std::lock_guard<std::mutex> lock(s->ws_mutex);
            if (s->ws_why.empty()) {
                s->ws_why = s->ws_open ? TRG("net.the_connection_to_the_server_failed", "the connection to the server failed") : TRG("net.cant_reach_the_server", "can't reach the server");
            }
        }
        s->ws_closed = true;
        s->ws_cv.notify_all();
        return true;
    }
    void ws_close()
    {
        if (ws) {
            emscripten_websocket_close(ws, 1000, "bye");
            emscripten_websocket_delete(ws);
            ws = 0;
        }
        ws_open = false;
    }
#endif

    // ---- sockets ----

    void ws_cv_notify()
    {
#ifdef __EMSCRIPTEN__
        ws_cv.notify_all(); // (run_ws waits on it: stop() wakes it)
#endif
    }

    void raw_send(const sockaddr_in& to, const std::vector<uint8_t>& b)
    {
        if (cfg.loss_percent > 0 && static_cast<int>(rng() % 100) < cfg.loss_percent) {
            return;
        }
#ifdef __EMSCRIPTEN__
        if (ws) {
            (void)to; // (the one link: the server)
            if (ws_open && !ws_closed) {
                emscripten_websocket_send_binary(ws, const_cast<uint8_t*>(b.data()), static_cast<uint32_t>(b.size()));
            }
            return;
        }
#endif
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

    // SYS_JOIN: then player u32 (0: a player host has no lasting ids), flags u8 (bit 0: already
    // in the session, not just arrived)
    void system_to(Link& l, uint8_t what, uint8_t id, const std::string& name, bool already = false)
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
        if (what == SYS_JOIN) {
            w.u32(0);
            w.u8(already ? 1 : 0);
        }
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
            if (what == SYS_JOIN) { // (player u32, flags u8)
                e.player = r.u32();
                e.in_view = (r.u8() & 1) != 0;
                if (!r.ok) {
                    return;
                }
            }
            if (what == SYS_JOIN) {
                names[id] = text;
                e.type = Event::Joined;
            }
            else {
                names.erase(id);
                e.type = Event::Left;
                e.in_view = text == "view"; // (only an mmo server says so)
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
            if (cfg.guest_filter && !cfg.guest_filter(l.id, m.channel, m.data)) {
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
                fail(TRG("net.that_session_is_no_longer_listed", "that session is no longer listed"));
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
                std::string content, content_mods, version;
                if (proto == kProtocol) {
                    content = r.str();
                    content_mods = r.str();
                    version = r.str(); // (the commit; once the retired C++ server's instance key)
                    r.u8(); // ids: how many local ids the guest takes (ours are the session's, < kMaxPeers)
                }
                if (!r.ok && proto == kProtocol) {
                    return;
                }
                if (l) { // our ACCEPT was lost
                    Writer w = header(ACCEPT);
                    w.u8(l->id);
                    w.u16(kProtocol);
                    w.u8(0);
                    raw_send(from, w.b);
                    return;
                }
                const char* reject = nullptr;
                std::string reject_text;
                if (proto != kProtocol || build != cfg.build) {
                    reject = TRG("net.different_game_version_update_the_game", "different game version: update the game (in a browser, reload the page)");
                }
                else if (!version_meets(version)) {
                    reject_text = version_refusal(TRG("net.the_host_plays", "the host plays"), version);
                    reject = reject_text.c_str();
                }
                else if (content != cfg.content) {
                    // (named both ways: which mods change the game for whom)
                    auto named = [](const std::string& m) { return m.empty() ? std::string(TRG("net.none", "none")) : m; };
                    reject_text = PC_LocFormat(TRG("net.different_game_data_mods_the_host", "different game data: mods the host plays with: {0}; yours: {1}"), { named(cfg.content_mods), named(content_mods) });
                    reject = reject_text.c_str();
                }
                int id = -1, guests = 0;
                for (int i = 1; i < kMaxPeers; i++) {
                    if (links[i].active) {
                        guests++;
                    }
                    else if (id < 0) {
                        id = i;
                    }
                }
                if (!reject && (id < 0 || guests >= kMaxPlayerGuests)) {
                    reject = TRG("net.the_session_is_full", "the session is full");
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
                nl.last_recv_ms = t;
                Writer w = header(ACCEPT);
                w.u8(nl.id);
                w.u16(kProtocol);
                w.u8(0); // (not server-run: everyone sees everyone, ids are the session's)
                raw_send(from, w.b);
                // Tell the newcomer who is here, and everyone else about the newcomer.
                system_to(nl, SYS_JOIN, kHost, cfg.name, true);
                for (Link& o : links) {
                    if (o.active && &o != &nl) {
                        system_to(nl, SYS_JOIN, o.id, o.name, true);
                        system_to(o, SYS_JOIN, nl.id, nl.name);
                    }
                }
                names[nl.id] = name;
                Event e;
                e.type = Event::Joined;
                e.peer = nl.id;
                e.text = name;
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
            uint16_t proto = r.u16();
            uint8_t flags = r.u8();
            if (r.ok && !connected && proto == kProtocol) {
                connected = true;
                self = id;
                server_run = (flags & kAcceptServerRun) != 0;
                links[0].last_recv_ms = t;
            }
        }
        else if (type == REJECT) {
            std::string why = r.str();
            fail(PC_LocFormat(TRG("net.the_host_refused", "the host refused: {0}"), { why }));
        }
        else if (type == DATA && connected) {
            on_data(links[0], r, t);
        }
        else if (type == DISCONNECT && connected) {
            fail(TRG("net.the_host_left", "the host left"));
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
            int players = 1; // (the host, and the guests)
            for (int i = 1; i < kMaxPeers; i++) {
                players += links[i].active ? 1 : 0;
            }
            w.u16(static_cast<uint16_t>(players));
            w.u16(static_cast<uint16_t>(1 + kMaxPlayerGuests));
            w.u32(lan_ip);
            w.u16(cfg.port);
            w.u32(content_short(cfg.content));
            w.str(cfg.content_mods.substr(0, kLobbyModsMax));
            w.str(""); // ws: a game host takes no browser players
            w.u8(0);   // flags: a player's game, not a server
            raw_send(lobby_addr, w.b);
        }
        if (!cfg.host && !connected) {
            if (t - started_ms > cfg.timeout_ms) {
                fail(links[0].active ? TRG("net.no_answer_from_the_host", "no answer from the host") : TRG("net.no_answer_from_the_lobby", "no answer from the lobby"));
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
                w.str(IMOQ_VERSION); // the commit (once the retired C++ server's instance key)
                w.u8(static_cast<uint8_t>(kMaxPeers)); // ids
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
                fail(TRG("net.lost_the_connection_to_the_host", "lost the connection to the host"));
                return;
            }
            if (!l.reliable_out.empty() && l.reliable_out.front().first_ms >= 0 && t - l.reliable_out.front().first_ms > cfg.timeout_ms) {
                if (cfg.host) {
                    drop_guest(l, "stopped answering");
                    continue;
                }
                fail(TRG("net.the_host_stopped_answering", "the host stopped answering"));
                return;
            }
            flush(l, t, false);
        }
    }

#ifdef __EMSCRIPTEN__
    // The WebSocket's loop (run()'s, with the socket's queue in place of select and recvfrom).
    void run_ws()
    {
        int64_t last_tick = 0;
        std::deque<std::vector<uint8_t>> got;
        while (!quit) {
            {
                std::unique_lock<std::mutex> lock(ws_mutex);
                int64_t due = std::clamp<int64_t>(last_tick + kFlushMs - now_ms(), 1, kFlushMs);
                ws_cv.wait_for(lock, std::chrono::milliseconds(due), [&] { return !ws_in.empty() || ws_closed || quit; });
                got.swap(ws_in);
            }
            std::lock_guard<std::mutex> lock(mutex);
            int64_t t = now_ms();
            if (ws_open && !ws_was_open) {
                ws_was_open = true;
                last_connect_ms = 0; // CONNECT right away
            }
            for (const std::vector<uint8_t>& p : got) {
                on_packet(links[0].addr, p.data(), p.size(), t);
                if (quit) {
                    break;
                }
            }
            got.clear();
            if (!quit && ws_closed) {
                std::string why;
                {
                    std::lock_guard<std::mutex> wl(ws_mutex);
                    why = ws_why;
                }
                fail(why.empty() ? std::string(TRG("net.the_connection_to_the_server_closed", "the connection to the server closed")) : why);
                break;
            }
            if (!quit && t - last_tick >= kFlushMs) {
                last_tick = t;
                tick(t);
            }
        }
        std::lock_guard<std::mutex> lock(mutex);
        if (links[0].active) {
            raw_send(links[0].addr, header(DISCONNECT).b); // (one is enough: the socket is reliable)
        }
        running = false;
    }
#endif

    void run()
    {
#ifdef __EMSCRIPTEN__
        if (ws) {
            run_ws();
            return;
        }
#endif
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
        return failed(TRG("net.winsock_did_not_start", "Winsock did not start"));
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
#ifdef __EMSCRIPTEN__
    // The browser joins a server over a WebSocket: config.address is its ws:// or wss:// URL, or a
    // host name, then ws://host:port/imoq (wss://host/imoq from a page on https).
    if (config.host) {
        return failed(TRG("net.a_browser_cant_host_a_session", "a browser can't host a session: join a server"));
    }
    if (!config.lobby.empty() && config.lobby_session != 0) {
        return failed("the browser joins a lobby's server by its WebSocket address (online::join_lobby_session)");
    }
    {
        std::string url = config.address;
        if (url.find("://") == std::string::npos) {
            // (from a page on https only wss:// may be opened: a server's proxy there, on 443 unless
            // a port of its own was typed)
            const bool secure = page_is_secure();
            const bool own_port = !secure || config.port != kDefaultPort;
            url = (secure ? "wss://" : "ws://") + url + (own_port ? ":" + std::to_string(config.port) : "") + "/imoq";
        }
        if (!emscripten_websocket_is_supported()) {
            return failed(TRG("net.this_browser_has_no_websockets", "this browser has no WebSockets"));
        }
        {
            std::lock_guard<std::mutex> lock(s.ws_mutex);
            s.ws_in.clear();
            s.ws_why.clear();
        }
        s.ws_open = false;
        s.ws_closed = false;
        s.ws_was_open = false;
        EmscriptenWebSocketCreateAttributes attr;
        emscripten_websocket_init_create_attributes(&attr);
        attr.url = url.c_str();
        attr.protocols = "imoq";
        attr.createOnMainThread = true; // (alive on the runtime's main thread, where its callbacks run)
        std::string why;
        EMSCRIPTEN_WEBSOCKET_T ws = open_websocket(attr, &why);
        if (ws <= 0) {
            return failed(why);
        }
        s.ws = ws;
        pthread_t main_thread = EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD;
        emscripten_websocket_set_onopen_callback_on_thread(ws, &s, &Impl::ws_on_open, main_thread);
        emscripten_websocket_set_onmessage_callback_on_thread(ws, &s, &Impl::ws_on_message, main_thread);
        emscripten_websocket_set_onclose_callback_on_thread(ws, &s, &Impl::ws_on_close, main_thread);
        emscripten_websocket_set_onerror_callback_on_thread(ws, &s, &Impl::ws_on_error, main_thread);
        Link& h = s.links[0];
        h.active = true;
        h.id = kHost;
        h.addr = make_addr(0x7F000001u, config.port); // (a stand-in: every packet comes from the server)
        s.use_lobby = false;
        s.started_ms = now_ms();
        s.last_connect_ms = 0;
        s.running = true;
        s.thread = std::thread([&s] { s.run(); });
        return true;
    }
#endif
    s.sock = open_udp(config.host ? config.port : 0);
    if (s.sock == kNoSocket) {
        return failed(PC_LocFormat(TRG("net.could_not_use_udp_port_in", "could not use UDP port {0} (in use?)"), { std::to_string(config.host ? config.port : 0) }));
    }
    s.use_lobby = !config.lobby.empty() && (config.host || config.lobby_session != 0);
    s.last_lobby_ms = 0;
    s.lobby_seen_ms = -1;
    s.lobby_id = 0;
    s.listing_name.clear();
    if (s.use_lobby) {
        if (!resolve(config.lobby, kLobbyPort, &s.lobby_addr)) {
            return failed(PC_LocFormat(TRG("net.could_not_find_the_lobby", "could not find the lobby '{0}'"), { config.lobby }));
        }
        s.lan_ip = local_address_toward(s.lobby_addr);
    }
    if (!config.host && !s.use_lobby) {
        addrinfo hints {};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(config.address.c_str(), nullptr, &hints, &res) != 0 || !res) {
            return failed(PC_LocFormat(TRG("net.could_not_find_the_host", "could not find the host '{0}'"), { config.address }));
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
    s.ws_cv_notify();
    if (s.thread.joinable()) {
        s.thread.join();
    }
#ifdef __EMSCRIPTEN__
    s.ws_close();
#endif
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

int Session::quiet_ms() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->running || !m_impl->connected || m_impl->cfg.host || !m_impl->links[0].active) {
        return 0;
    }
    return static_cast<int>(now_ms() - m_impl->links[0].last_recv_ms);
}

int Session::timeout_ms() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->cfg.timeout_ms;
}

uint8_t Session::self() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->self;
}

bool Session::server_run() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->server_run;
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
        return TR("net.listed_on_the_lobby_once_a", "listed on the lobby once a save is loaded");
    }
    if (s.lobby_seen_ms >= 0 && now_ms() - s.lobby_seen_ms < kLobbyRegisterMs * 3) {
        return PC_LocFormat(TR("net.listed_on_the_lobby_session", "listed on the lobby (session {0})"), { std::to_string(s.lobby_id) });
    }
    return s.lobby_seen_ms < 0 ? TR("net.waiting_for_the_lobby", "waiting for the lobby") : TR("net.the_lobby_stopped_answering", "the lobby stopped answering");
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

#ifdef __EMSCRIPTEN__
namespace {
// The browser asks the lobby over its WebSocket (TCP on the lobby's port, /lobby; one binary
// message per lobby datagram): lobby protocol 4's LIST, a page at a time until the LISTING's total.
struct LobbySocket {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::vector<uint8_t>> in;
    bool open = false, closed = false;
};

bool lobby_ws_open(int, const EmscriptenWebSocketOpenEvent*, void* user)
{
    auto* l = static_cast<LobbySocket*>(user);
    std::lock_guard<std::mutex> lock(l->m);
    l->open = true;
    l->cv.notify_all();
    return true;
}

bool lobby_ws_message(int, const EmscriptenWebSocketMessageEvent* e, void* user)
{
    auto* l = static_cast<LobbySocket*>(user);
    if (e->isText || e->numBytes > 65536) {
        return true;
    }
    std::lock_guard<std::mutex> lock(l->m);
    l->in.emplace_back(e->data, e->data + e->numBytes);
    l->cv.notify_all();
    return true;
}

bool lobby_ws_closed(int, const void*, void* user)
{
    auto* l = static_cast<LobbySocket*>(user);
    std::lock_guard<std::mutex> lock(l->m);
    l->closed = true;
    l->cv.notify_all();
    return true;
}

// The lobby's WebSocket: a ws:// or wss:// URL as it is; a host with a port, ws://host:port/lobby
// (wss:// from a page on https, which may open nothing else); a bare host, wss://host/lobby.
std::string lobby_url(const std::string& lobby)
{
    if (lobby.rfind("ws://", 0) == 0 || lobby.rfind("wss://", 0) == 0) {
        return lobby;
    }
    if (lobby.find(':') != std::string::npos) {
        return (page_is_secure() ? "wss://" : "ws://") + lobby + "/lobby";
    }
    return "wss://" + lobby + "/lobby";
}
} // namespace
#endif

bool lobby_list(const std::string& lobby, uint32_t build, std::vector<LobbySession>* out, std::string* error)
{
#ifdef __EMSCRIPTEN__
    {
        auto failed = [&](const std::string& why) {
            if (error) {
                *error = why;
            }
            return false;
        };
        out->clear();
        if (!emscripten_websocket_is_supported()) {
            return failed(TRG("net.this_browser_has_no_websockets", "this browser has no WebSockets"));
        }
        const std::string url = lobby_url(lobby);
        auto l = std::make_shared<LobbySocket>(); // (kept by the callbacks' user pointer until the socket is deleted)
        EmscriptenWebSocketCreateAttributes attr;
        emscripten_websocket_init_create_attributes(&attr);
        attr.url = url.c_str();
        attr.protocols = nullptr;
        attr.createOnMainThread = true;
        std::string why;
        EMSCRIPTEN_WEBSOCKET_T ws = open_websocket(attr, &why);
        if (ws <= 0) {
            return failed(why);
        }
        pthread_t main_thread = EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD;
        emscripten_websocket_set_onopen_callback_on_thread(ws, l.get(), &lobby_ws_open, main_thread);
        emscripten_websocket_set_onmessage_callback_on_thread(ws, l.get(), &lobby_ws_message, main_thread);
        emscripten_websocket_set_onclose_callback_on_thread(ws, l.get(),
            [](int t, const EmscriptenWebSocketCloseEvent*, void* u) { return lobby_ws_closed(t, nullptr, u); }, main_thread);
        emscripten_websocket_set_onerror_callback_on_thread(ws, l.get(),
            [](int t, const EmscriptenWebSocketErrorEvent*, void* u) { return lobby_ws_closed(t, nullptr, u); }, main_thread);
        auto done = [&](bool ok, const std::string& why) {
            emscripten_websocket_close(ws, 1000, "done");
            emscripten_websocket_delete(ws);
            // (a callback already on its way to the main runtime thread may still use the state:
            // the last few are kept a while, until it can't)
            static std::mutex kept_m;
            static std::deque<std::shared_ptr<LobbySocket>> kept;
            std::lock_guard<std::mutex> lock(kept_m);
            kept.push_back(l);
            if (kept.size() > 8) {
                kept.pop_front();
            }
            return ok ? true : failed(why);
        };
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        {
            std::unique_lock<std::mutex> lock(l->m);
            if (!l->cv.wait_until(lock, until, [&] { return l->open || l->closed; }) || !l->open) {
                lock.unlock();
                return done(false, PC_LocFormat(TRG("net.could_not_reach_the_lobby_at", "could not reach the lobby at {0}"), { url }));
            }
        }
        uint16_t from = 0;
        for (int page = 0; page < 64; page++) {
            Writer w = lobby_header(LOBBY_LIST);
            w.u16(3);
            w.u32(build);
            w.u16(from);
            emscripten_websocket_send_binary(ws, w.b.data(), static_cast<uint32_t>(w.b.size()));
            std::vector<uint8_t> msg;
            for (;;) {
                std::unique_lock<std::mutex> lock(l->m);
                if (!l->cv.wait_until(lock, until, [&] { return !l->in.empty() || l->closed; }) || l->in.empty()) {
                    lock.unlock();
                    return done(false, TRG("net.no_answer_from_the_lobby", "no answer from the lobby"));
                }
                msg = std::move(l->in.front());
                l->in.pop_front();
                Reader r { msg.data(), msg.size() };
                if (r.u32() == kLobbyMagic && r.u8() == LOBBY_LISTING) {
                    break;
                }
            }
            Reader r { msg.data(), msg.size() };
            r.u32();
            r.u8();
            int total = r.u16();
            r.u16(); // (from: ours)
            int count = r.u8();
            for (int i = 0; i < count && r.ok; i++) {
                LobbySession e;
                e.id = r.u32();
                e.name = r.str();
                e.players = r.u16();
                e.max = r.u16();
                e.content = r.u32();
                e.mods = r.str();
                e.ws = r.str();
                const uint8_t flags = r.u8();
                e.server = (flags & kLobbyFlagServer) != 0;
                e.official = (flags & kLobbyFlagOfficial) != 0;
                if (r.ok) {
                    out->push_back(e);
                }
            }
            if (!r.ok) {
                return done(false, TRG("net.the_lobbys_answer_didnt_read_an", "the lobby's answer didn't read (an older lobby?)"));
            }
            from = static_cast<uint16_t>(from + count);
            if (count == 0 || from >= total) {
                break;
            }
        }
        return done(true, "");
    }
#endif
    auto failed = [&](const std::string& why) {
        if (error) {
            *error = why;
        }
        return false;
    };
    out->clear();
    if (!sockets_ready()) {
        return failed(TRG("net.winsock_did_not_start", "Winsock did not start"));
    }
    sockaddr_in to {};
    if (!resolve(lobby, kLobbyPort, &to)) {
        return failed(PC_LocFormat(TRG("net.could_not_find_the_lobby", "could not find the lobby '{0}'"), { lobby }));
    }
    socket_t s = open_udp(0);
    if (s == kNoSocket) {
        return failed(TRG("net.could_not_create_a_udp_socket", "could not create a UDP socket"));
    }
    std::vector<uint8_t> buf(2048);
    // Paged: ask from the first not yet had until we have the lobby's total.
    int total = -1;
    for (int attempt = 0; attempt < 4 && (total < 0 || (int)out->size() < total);) {
        Writer w = lobby_header(LOBBY_LIST);
        w.u16(kLobbyProtocol);
        w.u32(build);
        w.u16(static_cast<uint16_t>(out->size()));
        bool answered = false;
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
            int page_total = r.u16();
            int page_from = r.u16();
            int count = r.u8();
            if (!r.ok || page_from != (int)out->size()) {
                continue; // (an answer to an earlier ask)
            }
            for (int i = 0; i < count && r.ok; i++) {
                LobbySession e;
                e.id = r.u32();
                e.name = r.str();
                e.players = r.u16();
                e.max = r.u16();
                e.content = r.u32();
                e.mods = r.str();
                e.ws = r.str();
                const uint8_t flags = r.u8();
                e.server = (flags & kLobbyFlagServer) != 0;
                e.official = (flags & kLobbyFlagOfficial) != 0;
                if (r.ok) {
                    out->push_back(e);
                }
            }
            total = count == 0 ? (int)out->size() : page_total; // (an empty page: no more, whatever it said)
            answered = true;
            break;
        }
        attempt = answered ? 0 : attempt + 1;
    }
    close_socket(s);
    if (total < 0) {
        return failed(TRG("net.no_answer_from_the_lobby", "no answer from the lobby"));
    }
    return true;
}

} // namespace net
