// Archipelago multiworld client, the runtime's side (archipelago.h). One thread holds a WebSocket
// (RFC 6455, client frames masked, text only; TLS for wss://: net/tls.cpp; permessage-deflate, RFC 7692,
// with miniz) to the room's server and speaks its protocol
// (docs/network protocol.md in ArchipelagoMW/Archipelago): RoomInfo -> GetDataPackage ->
// Connect -> Connected, then ReceivedItems, LocationInfo (all the slot's locations scouted once,
// for "Sword for Friend"), PrintJSON and so on. The game thread only reads what the thread keeps
// and queues what it sends, under g_mutex. In a browser the WebSocket is the browser's own (its
// TLS, compression and certificate checks), as net.cpp's lobby uses it.
#include "net/archipelago.h"

#include "assets/json.h"
#include "net/tls.h"
#include "host/config_file.h"
#include "host/own_server.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "include/pc_loc.h"

#if IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#ifdef __EMSCRIPTEN__ // (a browser: its own WebSocket)
#include <condition_variable>
#include <memory>
#include <emscripten/em_asm.h>
#include <emscripten/em_js.h>
#include <emscripten/websocket.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
constexpr socket_t kNoSocket = INVALID_SOCKET;
#else
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
constexpr socket_t kNoSocket = -1;
#endif

using assets::Json;

namespace {

constexpr const char* kGame = "Aura";

struct Item {
    long long item;
    long long location;
    int player;
    int flags;
    std::string name {}, from {}; // (the server we're on told it: its words)
};

struct Placed { // what one of our locations holds
    long long item;
    int player;
    std::string name {}, whose {}; // (told by the server we're on; whose "": our own)
};

std::mutex g_mutex;
bool g_started;
std::atomic<int> g_state { 0 };
std::atomic<unsigned> g_generation { 0 }; // each start (the page's Connect): an older thread stops

// What the connection is doing, for the desktop's page (status_text: short, to fit its row; the
// details are in the notices and the log).
enum Status { kNoServer, kNotConnected, kConnecting, kConnected, kReconnecting, kFailed,
    kWrongSlot, kWrongPassword, kWrongGame, kOldVersion, kRefused };
Status g_status = kNotConnected;
thread_local unsigned t_generation;       // (the connection thread's start)

// The connection thread's start was replaced (the page's Connect or Disconnect): what it still
// reads goes nowhere. Checked with g_mutex held, as restart_locked changes the state.
bool stale()
{
    return t_generation != g_generation;
}
unsigned g_session;
std::string g_seed;
std::set<long long> g_locations; // the slot's, checked or not
std::vector<Item> g_items;       // received, in the server's order
std::map<long long, Placed> g_placed;
int g_ending_group = -1;
std::map<std::string, int> g_slot_ints; // slot_data's numbers (data_drain, ...)
int g_slot = -1;
std::map<int, std::string> g_player_names; // slot -> alias
std::map<int, std::string> g_player_games; // slot -> game
std::map<std::string, std::map<long long, std::string>> g_item_names; // game -> id -> name
std::map<std::string, std::map<long long, std::string>> g_location_names;
std::deque<std::string> g_outbox; // JSON texts waiting for the thread
std::set<long long> g_checked_here;  // sent this run (sent again on each new session)
bool g_goal;

// The room of the server we're on (mmo/server/src/slots.rs, which lays its messages out): it has
// the connection, and this game asks and tells through it instead of connecting itself.
std::atomic<bool> g_by_server { false };
bool g_page_off;                  // the page's Disconnect: no slot there
std::mutex g_inbox_mutex;
std::deque<std::vector<unsigned char>> g_inbox; // its messages (an empty one: we left), taken on the game's thread
struct Hold {
    std::vector<unsigned> locations;
    int drain = 0, ending = 0;
    bool operator==(const Hold&) const = default;
} g_held;                         // what it was last told the save plays with
int g_took = -1;                  // ... and how many of the items it has

#ifdef __EMSCRIPTEN__
EM_JS_DEPS(imoq_ap_websocket, "emscripten_websocket_new");

bool sockets_ready()
{
    return emscripten_websocket_is_supported();
}

// One connection, the browser's WebSocket: TLS (wss://) and compression are the browser's, and
// so is the certificate's check. Its events come on the runtime's main thread and wait in a queue
// for the connection thread (port/net/net.cpp's lobby does the same).
class Socket {
    struct Queue {
        std::mutex m;
        std::condition_variable cv;
        std::deque<std::string> in;
        bool open = false, closed = false;
        std::string why; // (the close's reason, if it gave one)
    };

public:
    ~Socket()
    {
        if (m_ws > 0) {
            emscripten_websocket_close(m_ws, 1000, "bye");
            emscripten_websocket_delete(m_ws);
        }
        // (an event already on its way to the main thread may still use the queue: the last few
        // are kept a while)
        static std::mutex kept_m;
        static std::deque<std::shared_ptr<Queue>> kept;
        std::lock_guard<std::mutex> lock(kept_m);
        kept.push_back(m_q);
        if (kept.size() > 8) {
            kept.pop_front();
        }
    }

    // secure: wss:// (the certificate checked by the browser, always)
    bool open(const std::string& host, const std::string& port, bool secure, bool, std::string* why)
    {
        std::string url = (secure ? "wss://" : "ws://") + host + ":" + port;
        EmscriptenWebSocketCreateAttributes attr;
        emscripten_websocket_init_create_attributes(&attr);
        attr.url = url.c_str();
        attr.protocols = nullptr;
        attr.createOnMainThread = true;
        // (an address the browser refuses outright throws: ws:// from a page on https)
        m_ws = MAIN_THREAD_EM_ASM_INT({
            try {
                return _emscripten_websocket_new($0);
            } catch (e) {
                console.warn('[archipelago] WebSocket refused: ' + e);
                return e && e.name === 'SecurityError' ? -1001 : -1002;
            }
        }, &attr);
        if (m_ws <= 0) {
            *why = m_ws == -1001 ? "this page (https) can only open wss:// rooms" : "can't open " + url;
            m_ws = 0;
            return false;
        }
        pthread_t main_thread = EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD;
        Queue* q = m_q.get();
        emscripten_websocket_set_onopen_callback_on_thread(m_ws, q, [](int, const EmscriptenWebSocketOpenEvent*, void* u) -> EM_BOOL {
            Queue* q = static_cast<Queue*>(u);
            std::lock_guard<std::mutex> lock(q->m);
            q->open = true;
            q->cv.notify_all();
            return EM_TRUE;
        }, main_thread);
        emscripten_websocket_set_onmessage_callback_on_thread(m_ws, q, [](int, const EmscriptenWebSocketMessageEvent* e, void* u) -> EM_BOOL {
            Queue* q = static_cast<Queue*>(u);
            size_t n = e->numBytes;
            if (e->isText && n > 0 && e->data[n - 1] == 0) {
                n--; // (text comes with its terminator)
            }
            std::lock_guard<std::mutex> lock(q->m);
            q->in.emplace_back(reinterpret_cast<const char*>(e->data), n);
            q->cv.notify_all();
            return EM_TRUE;
        }, main_thread);
        emscripten_websocket_set_onclose_callback_on_thread(m_ws, q, [](int, const EmscriptenWebSocketCloseEvent* e, void* u) -> EM_BOOL {
            Queue* q = static_cast<Queue*>(u);
            std::lock_guard<std::mutex> lock(q->m);
            q->closed = true;
            if (e && e->reason[0]) {
                q->why = e->reason;
            }
            q->cv.notify_all();
            return EM_TRUE;
        }, main_thread);
        emscripten_websocket_set_onerror_callback_on_thread(m_ws, q, [](int, const EmscriptenWebSocketErrorEvent*, void* u) -> EM_BOOL {
            Queue* q = static_cast<Queue*>(u);
            std::lock_guard<std::mutex> lock(q->m);
            q->closed = true;
            q->cv.notify_all();
            return EM_TRUE;
        }, main_thread);
        std::unique_lock<std::mutex> lock(q->m);
        q->cv.wait_for(lock, std::chrono::seconds(20), [&] { return q->open || q->closed; });
        if (!q->open || q->closed) {
            *why = "can't connect to " + url + (q->why.empty() ? "" : " (" + q->why + ")");
            return false;
        }
        return true;
    }

    bool send_text(const std::string& text)
    {
        return emscripten_websocket_send_utf8_text(m_ws, text.c_str()) == EMSCRIPTEN_RESULT_SUCCESS;
    }

    bool compressed() const { return false; } // (the browser's own, which it doesn't tell)

    bool poll(int ms, std::string* message, bool* got)
    {
        *got = false;
        std::unique_lock<std::mutex> lock(m_q->m);
        m_q->cv.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !m_q->in.empty() || m_q->closed; });
        if (!m_q->in.empty()) {
            *message = std::move(m_q->in.front());
            m_q->in.pop_front();
            *got = true;
            return true;
        }
        return !m_q->closed;
    }

private:
    EMSCRIPTEN_WEBSOCKET_T m_ws = 0;
    std::shared_ptr<Queue> m_q = std::make_shared<Queue>();
};
#else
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

std::string base64(const unsigned char* p, size_t n)
{
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        out += k[v >> 18 & 63];
        out += k[v >> 12 & 63];
        out += i + 1 < n ? k[v >> 6 & 63] : '=';
        out += i + 2 < n ? k[v & 63] : '=';
    }
    return out;
}

// One connection: the socket, and what came in but isn't a whole frame yet.
class Socket {
public:
    ~Socket()
    {
#if IMOQ_HAVE_MINIZ
        if (m_deflate_in) {
            mz_inflateEnd(&m_inflate);
        }
#endif
        m_tls.reset();
        if (m_s != kNoSocket) {
            close_socket(m_s);
        }
    }

    // secure: TLS (wss://), the certificate checked unless verify is false (test builds only).
    bool open(const std::string& host, const std::string& port, bool secure, bool verify, std::string* why)
    {
        addrinfo hints {}, *res = nullptr;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) {
            *why = "can't find " + host;
            return false;
        }
        for (addrinfo* a = res; a && m_s == kNoSocket; a = a->ai_next) {
            socket_t s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (s == kNoSocket) {
                continue;
            }
            if (connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) == 0) {
                m_s = s;
            }
            else {
                close_socket(s);
            }
        }
        freeaddrinfo(res);
        if (m_s == kNoSocket) {
            *why = "can't connect to " + host + ":" + port;
            return false;
        }
        int one = 1;
        setsockopt(m_s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
        if (secure && !(m_tls = tls::connect(static_cast<uintptr_t>(m_s), host, verify, why))) {
            return false;
        }
        return handshake(host, port, why);
    }

    bool send_text(const std::string& text)
    {
#if IMOQ_HAVE_MINIZ
        std::string packed;
        if (m_deflate_out && text.size() >= kCompressFrom && deflate_message(text, &packed)) {
            return send_frame(0x1, packed, true);
        }
#endif
        return send_frame(0x1, text);
    }

    bool compressed() const { return m_deflate_in; }

    // Waits up to ms for data; a whole text message, if one came. False when the connection ended.
    bool poll(int ms, std::string* message, bool* got)
    {
        *got = false;
        for (;;) {
            if (take_frame(message, got)) {
                if (*got) {
                    return true;
                }
                continue; // (a control frame, handled: look for more)
            }
            if (m_closed) {
                return false;
            }
            if (m_tls && m_tls->pending()) {
                char buf[16384];
                int n = m_tls->recv(buf, sizeof buf);
                if (n <= 0) {
                    return false;
                }
                m_in.append(buf, static_cast<size_t>(n));
                continue;
            }
            fd_set r;
            FD_ZERO(&r);
            FD_SET(m_s, &r);
            timeval tv { ms / 1000, (ms % 1000) * 1000 };
            int n = select(static_cast<int>(m_s) + 1, &r, nullptr, nullptr, &tv);
            if (n < 0) {
                return false;
            }
            if (n == 0) {
                return true;
            }
            char buf[16384];
            int got_bytes = read_some(buf, sizeof buf);
            if (got_bytes <= 0) {
                return false;
            }
            m_in.append(buf, static_cast<size_t>(got_bytes));
            ms = 0;
        }
    }

private:
    int read_some(char* buf, size_t size)
    {
        return m_tls ? m_tls->recv(buf, size) : static_cast<int>(recv(m_s, buf, static_cast<int>(size), 0));
    }

    bool send_all(const std::string& data)
    {
        if (m_tls) {
            return m_tls->send(data.data(), data.size());
        }
        size_t at = 0;
        while (at < data.size()) {
            int n = static_cast<int>(::send(m_s, data.data() + at, static_cast<int>(data.size() - at), 0));
            if (n <= 0) {
                return false;
            }
            at += static_cast<size_t>(n);
        }
        return true;
    }

    bool handshake(const std::string& host, const std::string& port, std::string* why)
    {
        unsigned char key[16];
        std::random_device rd;
        for (unsigned char& k : key) {
            k = static_cast<unsigned char>(rd());
        }
        std::string req = "GET / HTTP/1.1\r\nHost: " + host + ":" + port + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: " + base64(key, sizeof key) + "\r\nSec-WebSocket-Version: 13\r\n"
#if IMOQ_HAVE_MINIZ
            // permessage-deflate (RFC 7692); each of ours compressed on its own
            "Sec-WebSocket-Extensions: permessage-deflate; client_no_context_takeover\r\n"
#endif
            "\r\n";
        if (!send_all(req)) {
            *why = "the connection dropped";
            return false;
        }
        while (m_in.find("\r\n\r\n") == std::string::npos) {
            char buf[4096];
            int n = read_some(buf, sizeof buf);
            if (n <= 0 || m_in.size() > 65536) {
                *why = "the server didn't answer as a WebSocket server";
                return false;
            }
            m_in.append(buf, static_cast<size_t>(n));
        }
        size_t end = m_in.find("\r\n\r\n");
        std::string head = m_in.substr(0, end);
        m_in.erase(0, end + 4);
        if (head.compare(0, 12, "HTTP/1.1 101") != 0) {
            *why = "the server refused the WebSocket: " + head.substr(0, head.find("\r\n"));
            return false;
        }
#if IMOQ_HAVE_MINIZ
        // The extension the server took (header names any case), and its terms.
        std::string lower;
        for (char c : head) {
            lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        size_t ext = lower.find("\r\nsec-websocket-extensions:");
        if (ext != std::string::npos) {
            std::string line = lower.substr(ext + 2, lower.find("\r\n", ext + 2) - (ext + 2));
            if (line.find("permessage-deflate") != std::string::npos) {
                m_deflate_in = mz_inflateInit2(&m_inflate, -MZ_DEFAULT_WINDOW_BITS) == MZ_OK;
                m_inflate_reset = line.find("server_no_context_takeover") != std::string::npos;
                // (miniz's window is 32 KB: a smaller one asked of us, ours go uncompressed)
                size_t bits = line.find("client_max_window_bits=");
                m_deflate_out = m_deflate_in && (bits == std::string::npos || std::atoi(line.c_str() + bits + 23) >= 15);
            }
        }
#endif
        return true;
    }

#if IMOQ_HAVE_MINIZ
    static constexpr size_t kCompressFrom = 128; // (shorter ones aren't worth it: they go as they are)

    // A whole message, raw deflate with a sync flush and its last four bytes (00 00 ff ff) cut.
    static bool deflate_message(const std::string& text, std::string* out)
    {
        mz_stream z {};
        if (mz_deflateInit2(&z, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 9, MZ_DEFAULT_STRATEGY) != MZ_OK) {
            return false;
        }
        out->resize(mz_deflateBound(&z, static_cast<mz_ulong>(text.size())) + 16);
        z.next_in = reinterpret_cast<const unsigned char*>(text.data());
        z.avail_in = static_cast<unsigned>(text.size());
        z.next_out = reinterpret_cast<unsigned char*>(out->data());
        z.avail_out = static_cast<unsigned>(out->size());
        int st = mz_deflate(&z, MZ_SYNC_FLUSH);
        size_t n = out->size() - z.avail_out;
        mz_deflateEnd(&z);
        if (st != MZ_OK || z.avail_in != 0 || n < 4 || out->compare(n - 4, 4, std::string("\0\0\xff\xff", 4)) != 0) {
            return false;
        }
        out->resize(n - 4);
        return true;
    }

    // A compressed message's payload: the server's stream goes on from message to message
    // unless it said server_no_context_takeover.
    bool inflate_message(std::string* data)
    {
        data->append("\0\0\xff\xff", 4);
        std::string out;
        m_inflate.next_in = reinterpret_cast<const unsigned char*>(data->data());
        m_inflate.avail_in = static_cast<unsigned>(data->size());
        unsigned char buf[65536];
        for (;;) {
            m_inflate.next_out = buf;
            m_inflate.avail_out = sizeof buf;
            int st = mz_inflate(&m_inflate, MZ_SYNC_FLUSH);
            out.append(reinterpret_cast<const char*>(buf), sizeof buf - m_inflate.avail_out);
            if (st != MZ_OK && st != MZ_BUF_ERROR && st != MZ_STREAM_END) {
                return false;
            }
            if (m_inflate.avail_in == 0 && m_inflate.avail_out != 0) {
                break;
            }
            if (st == MZ_BUF_ERROR && m_inflate.avail_out != 0) {
                return false; // (no progress, input left)
            }
        }
        if (m_inflate_reset) {
            mz_inflateReset(&m_inflate);
        }
        data->swap(out);
        return true;
    }
#endif

    // compressed: the payload is deflated (permessage-deflate's RSV1 bit)
    bool send_frame(int opcode, const std::string& payload, bool compressed = false)
    {
        std::string f;
        f += static_cast<char>(0x80 | (compressed ? 0x40 : 0) | opcode);
        size_t n = payload.size();
        if (n < 126) {
            f += static_cast<char>(0x80 | n);
        }
        else if (n < 65536) {
            f += static_cast<char>(0x80 | 126);
            f += static_cast<char>(n >> 8);
            f += static_cast<char>(n);
        }
        else {
            f += static_cast<char>(0x80 | 127);
            for (int i = 7; i >= 0; i--) {
                f += static_cast<char>(static_cast<unsigned long long>(n) >> (i * 8));
            }
        }
        unsigned char mask[4];
        for (unsigned char& m : mask) {
            m = static_cast<unsigned char>(m_rng());
        }
        f.append(reinterpret_cast<const char*>(mask), 4);
        size_t at = f.size();
        f += payload;
        for (size_t i = 0; i < n; i++) {
            f[at + i] = static_cast<char>(f[at + i] ^ mask[i & 3]);
        }
        return send_all(f);
    }

    // One frame out of m_in, if it's all there: true. A text message's last frame sets *got.
    bool take_frame(std::string* message, bool* got)
    {
        if (m_in.size() < 2) {
            return false;
        }
        const unsigned char* p = reinterpret_cast<const unsigned char*>(m_in.data());
        bool fin = p[0] & 0x80;
        bool rsv1 = p[0] & 0x40;
        int op = p[0] & 0x0f;
        bool masked = p[1] & 0x80;
        unsigned long long n = p[1] & 0x7f;
        size_t at = 2;
        if (n == 126) {
            if (m_in.size() < 4) {
                return false;
            }
            n = static_cast<unsigned long long>(p[2]) << 8 | p[3];
            at = 4;
        }
        else if (n == 127) {
            if (m_in.size() < 10) {
                return false;
            }
            n = 0;
            for (int i = 0; i < 8; i++) {
                n = n << 8 | p[2 + i];
            }
            at = 10;
        }
        size_t mask_at = at;
        at += masked ? 4 : 0;
        if (m_in.size() < at + n) {
            return false;
        }
        std::string payload = m_in.substr(at, static_cast<size_t>(n));
        if (masked) {
            for (size_t i = 0; i < payload.size(); i++) {
                payload[i] = static_cast<char>(payload[i] ^ m_in[mask_at + (i & 3)]);
            }
        }
        m_in.erase(0, at + static_cast<size_t>(n));
        if (op == 0x8) {
            m_closed = true;
        }
        else if (op == 0x9) {
            send_frame(0xA, payload);
        }
        else if (op == 0x1 || op == 0x2 || op == 0x0) {
            if (op != 0x0) {
                m_message_compressed = rsv1; // (RSV1 on a message's first frame)
            }
            m_message += payload;
            if (fin) {
                if (m_message_compressed) {
#if IMOQ_HAVE_MINIZ
                    if (!m_deflate_in || !inflate_message(&m_message)) {
                        m_closed = true; // (a message that doesn't inflate: the stream is lost)
                        return false;
                    }
#else
                    m_closed = true;
                    return false;
#endif
                }
                *message = std::move(m_message);
                m_message.clear();
                *got = true;
            }
        }
        return true;
    }

    socket_t m_s = kNoSocket;
    std::unique_ptr<tls::Session> m_tls; // (wss://; destroyed before the socket closes)
    std::string m_in, m_message;
    bool m_closed = false;
    bool m_message_compressed = false;
    bool m_deflate_in = false, m_deflate_out = false, m_inflate_reset = false;
#if IMOQ_HAVE_MINIZ
    mz_stream m_inflate {};
#endif
    std::mt19937 m_rng { std::random_device {}() };
};

#endif // __EMSCRIPTEN__ (the native socket)

std::string get(const char* key)
{
    return host::config::get(key);
}

const std::string& name_of(const std::map<std::string, std::map<long long, std::string>>& names, const std::string& game, long long id)
{
    static const std::string unknown = "something";
    auto g = names.find(game);
    if (g == names.end()) {
        return unknown;
    }
    auto n = g->second.find(id);
    return n == g->second.end() ? unknown : n->second;
}

std::string player_name(int slot)
{
    auto p = g_player_names.find(slot);
    return p == g_player_names.end() ? (slot == 0 ? std::string("the server") : "player " + std::to_string(slot)) : p->second;
}

std::string player_game(int slot)
{
    auto p = g_player_games.find(slot);
    return p == g_player_games.end() ? std::string() : p->second;
}

// PrintJSON's parts as plain text (ids named as the data package names them).
std::string print_text(const Json& data)
{
    std::string out;
    for (const Json& part : data.items()) {
        const Json* t = part.find("text");
        const Json* type = part.find("type");
        std::string text = t && t->is_string() ? t->str() : "";
        std::string kind = type && type->is_string() ? type->str() : "";
        const Json* player = part.find("player");
        int owner = player && player->is_number() ? static_cast<int>(player->as_int()) : g_slot;
        if (kind == "player_id") {
            text = player_name(std::atoi(text.c_str()));
        }
        else if (kind == "item_id") {
            text = name_of(g_item_names, player_game(owner), std::atoll(text.c_str()));
        }
        else if (kind == "location_id") {
            text = name_of(g_location_names, player_game(owner), std::atoll(text.c_str()));
        }
        out += text;
    }
    return out;
}

std::mutex g_toasts_mutex;
struct Toast {
    PC_LocText text;
    std::vector<std::string> args;
    Status reason;
};
std::deque<Toast> g_toasts; // (any thread: taken by the overlay, archipelago::take_toasts)

// text: {0}, {1}... stand for args; put in the player's language where it's drawn (take_toasts),
// not on this thread. reason: a refusal, its words the last argument.
void toast(PC_LocText text, std::vector<std::string> args = {}, Status reason = kConnected)
{
    std::lock_guard<std::mutex> lock(g_toasts_mutex);
    g_toasts.push_back({ text, std::move(args), reason });
    if (g_toasts.size() > 16) {
        g_toasts.pop_front(); // (no overlay taking them: the last few)
    }
}

void say(const std::string& line)
{
    ps2_log("[archipelago] %s", line.c_str());
}

void status(Status now)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!stale()) {
        g_status = now;
    }
}

void set_state(int state)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!stale()) {
        g_state = state;
    }
}

Json command(const char* cmd)
{
    Json j = Json::object();
    j.set("cmd", cmd);
    return j;
}

std::string message(Json cmd)
{
    Json list = Json::array();
    list.push(std::move(cmd));
    return list.dump(",", ":");
}

std::string uuid()
{
    std::string u = get("archipelago-uuid");
    if (u.empty()) {
        std::mt19937_64 rng { std::random_device {}() };
        char buf[40];
        std::snprintf(buf, sizeof buf, "%016llx%016llx", static_cast<unsigned long long>(rng()), static_cast<unsigned long long>(rng()));
        u = buf;
    }
    return u;
}

// One server message; replies go straight out on s.
void handle(Socket& s, const Json& m, const std::string& slot, const std::string& password)
{
    const Json* cmd_p = m.find("cmd");
    if (!cmd_p || !cmd_p->is_string()) {
        return;
    }
    const std::string& cmd = cmd_p->str();
    if (cmd == "RoomInfo") {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (stale()) {
            return;
        }
        if (const Json* seed = m.find("seed_name"); seed && seed->is_string()) {
            g_seed = seed->str();
        }
        Json games = Json::array();
        if (const Json* g = m.find("games"); g && g->is_array()) {
            for (const Json& n : g->items()) {
                games.push(n);
            }
        }
        Json ask = command("GetDataPackage");
        ask.set("games", std::move(games));
        s.send_text(message(std::move(ask)));
    }
    else if (cmd == "DataPackage") {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (stale()) {
            return;
        }
        if (const Json* data = m.find("data"); data && data->is_object()) {
            if (const Json* games = data->find("games"); games && games->is_object()) {
                for (const auto& [game, pkg] : games->members()) {
                    if (const Json* items = pkg.find("item_name_to_id"); items && items->is_object()) {
                        for (const auto& [n, id] : items->members()) {
                            g_item_names[game][id.as_int()] = n;
                        }
                    }
                    if (const Json* locs = pkg.find("location_name_to_id"); locs && locs->is_object()) {
                        for (const auto& [n, id] : locs->members()) {
                            g_location_names[game][id.as_int()] = n;
                        }
                    }
                }
            }
        }
        Json c = command("Connect");
        c.set("password", password);
        c.set("game", kGame);
        c.set("name", slot);
        c.set("uuid", uuid());
        Json v = Json::object();
        v.set("major", 0);
        v.set("minor", 6);
        v.set("build", 0);
        v.set("class", "Version");
        c.set("version", std::move(v));
        c.set("items_handling", 0b111); // other worlds' items, our own, and the starting inventory
        c.set("tags", Json::array());
        c.set("slot_data", true);
        s.send_text(message(std::move(c)));
    }
    else if (cmd == "ConnectionRefused") {
        std::string why;
        if (const Json* e = m.find("errors"); e && e->is_array()) {
            for (const Json& x : e->items()) {
                why += (why.empty() ? "" : ", ") + (x.is_string() ? x.str() : std::string("?"));
            }
        }
        say("the room refused the slot \"" + slot + "\": " + why);
        auto is = [&](const char* error) { return why.find(error) != std::string::npos; };
        Status reason = is("InvalidSlot") ? kWrongSlot : is("InvalidPassword") ? kWrongPassword : is("InvalidGame") ? kWrongGame
            : is("IncompatibleVersion") ? kOldVersion : kRefused;
        status(reason);
        toast(TRN("archipelago.refused_the_slot", "Archipelago refused slot {0}: {1}"), { slot }, reason);
        set_state(3);
    }
    else if (cmd == "Connected") {
        Json scout = command("LocationScouts");
        Json all = Json::array();
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (stale()) {
                return;
            }
            g_slot = static_cast<int>(m.at("slot").as_int());
            g_locations.clear();
            for (const char* key : { "missing_locations", "checked_locations" }) {
                if (const Json* l = m.find(key); l && l->is_array()) {
                    for (const Json& id : l->items()) {
                        g_locations.insert(id.as_int());
                        all.push(id.as_int());
                    }
                }
            }
            if (const Json* players = m.find("players"); players && players->is_array()) {
                for (const Json& p : players->items()) {
                    g_player_names[static_cast<int>(p.at("slot").as_int())] = p.at("alias").str();
                }
            }
            if (const Json* info = m.find("slot_info"); info && info->is_object()) {
                for (const auto& [k, v] : info->members()) {
                    if (const Json* game = v.find("game"); game && game->is_string()) {
                        g_player_games[std::atoi(k.c_str())] = game->str();
                    }
                }
            }
            if (const Json* data = m.find("slot_data"); data && data->is_object()) {
                if (const Json* e = data->find("ending_group"); e && e->is_number()) {
                    g_ending_group = static_cast<int>(e->as_int());
                }
                g_slot_ints.clear();
                for (const auto& [k, v] : data->members()) {
                    if (v.is_number()) {
                        g_slot_ints[k] = static_cast<int>(v.as_int());
                    }
                }
            }
            g_session++;
            g_checked_here.clear();
            g_goal = false;
        }
        scout.set("locations", std::move(all));
        scout.set("create_as_hint", 0);
        s.send_text(message(std::move(scout)));
        say("connected as \"" + slot + "\" (slot " + std::to_string(g_slot) + ")");
        status(kConnected);
        toast(TRN("archipelago.connected_as", "Connected to Archipelago as {0}"), { slot });
        set_state(2);
    }
    else if (cmd == "ReceivedItems") {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (stale()) {
            return;
        }
        size_t index = static_cast<size_t>(m.at("index").as_int());
        if (index == 0) {
            g_items.clear();
        }
        else if (index != g_items.size()) {
            s.send_text(message(command("Sync"))); // (a gap: the server sends the whole list again)
            return;
        }
        for (const Json& it : m.at("items").items()) {
            g_items.push_back({ it.at("item").as_int(), it.at("location").as_int(), static_cast<int>(it.at("player").as_int()), static_cast<int>(it.at("flags").as_int()) });
        }
    }
    else if (cmd == "LocationInfo") {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (stale()) {
            return;
        }
        for (const Json& it : m.at("locations").items()) {
            g_placed[it.at("location").as_int()] = { it.at("item").as_int(), static_cast<int>(it.at("player").as_int()) };
        }
    }
    else if (cmd == "PrintJSON") {
        if (const Json* data = m.find("data"); data && data->is_array()) {
            std::string text;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                if (stale()) {
                    return;
                }
                text = print_text(*data);
            }
            say(text);
        }
    }
    else if (cmd == "InvalidPacket") {
        say("the server called a packet invalid: " + m.dump());
    }
}

// Sleeps up to seconds, less if this thread's start was replaced: whether it still runs.
bool nap(int seconds, unsigned gen)
{
    for (int i = 0; i < seconds * 10 && g_generation == gen; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return g_generation == gen;
}

void run(unsigned gen)
{
    t_generation = gen;
    std::string server = get("archipelago-server"), slot = get("archipelago-slot"), password = get("archipelago-password");
    // wss:// is TLS only, ws:// plain only; no scheme tries TLS first and then plain, as
    // Archipelago's own client does (archipelago.gg's rooms are TLS; a local server mostly isn't).
    enum { kEither, kSecure, kPlain } want = kEither;
    if (server.compare(0, 6, "wss://") == 0) {
        want = kSecure;
        server.erase(0, 6);
    }
    else if (server.compare(0, 5, "ws://") == 0) {
        want = kPlain;
        server.erase(0, 5);
    }
    while (!server.empty() && server.back() == '/') {
        server.pop_back();
    }
    bool verify = true;
#if IMOQ_TEST_SWITCHES
    const char* insecure = std::getenv("IMOQ_TEST_AP_TLS_INSECURE"); // (a local test room's self-signed certificate)
    verify = !(insecure && *insecure && *insecure != '0');
#endif
    size_t colon = server.rfind(':');
    std::string host = colon == std::string::npos ? server : server.substr(0, colon);
    std::string port = colon == std::string::npos ? "38281" : server.substr(colon + 1);
    if (!sockets_ready()) {
        say("no sockets");
        status(kFailed);
        return;
    }
    for (int attempt = 0; g_generation == gen; attempt++) {
        if (g_state == 3) {
            return; // (refused: a wrong slot or password won't come right by itself)
        }
        set_state(1);
        status(kConnecting);
        auto s = std::make_unique<Socket>();
        std::string why;
        bool secure = want != kPlain;
        bool up = s->open(host, port, secure, verify, &why);
        if (!up && want == kEither) {
            std::string plain_why;
            auto plain = std::make_unique<Socket>();
            if (plain->open(host, port, false, verify, &plain_why)) {
                s = std::move(plain);
                secure = false;
                up = true;
            }
        }
        if (g_generation != gen) {
            return;
        }
        if (!up) {
            if (attempt == 0) {
                say(why + ": trying again every 10 seconds");
                toast(TRN("archipelago.cant_connect", "Can't connect to Archipelago: {0}"), { why });
            }
            status(kFailed);
            nap(10, gen);
            continue;
        }
        say(std::string("connected to ") + (secure ? "wss://" : "ws://") + host + ":" + port + (s->compressed() ? " (compressed)" : ""));
        up = true;
        while (up && g_generation == gen) {
            std::string text;
            bool got = false;
            up = s->poll(50, &text, &got);
            if (got && g_generation == gen) {
                try {
                    Json list = assets::parse(text);
                    for (const Json& m : list.items()) {
                        handle(*s, m, slot, password);
                    }
                }
                catch (const std::exception& e) {
                    say(std::string("a message didn't read: ") + e.what());
                }
            }
            std::deque<std::string> out;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                if (g_state == 2 && !stale()) {
                    out.swap(g_outbox);
                }
            }
            for (const std::string& o : out) {
                up = up && s->send_text(o);
            }
            if (g_state == 3) {
                return;
            }
        }
        if (g_generation != gen) {
            return; // (the page's Connect or Disconnect: closed on purpose)
        }
        say("the connection to the room ended: connecting again");
        toast(TRN("archipelago.connection_lost", "Archipelago: connection lost, reconnecting"));
        status(kReconnecting);
        nap(3, gen);
    }
}


} // namespace

extern "C" void imoq_room_send(const unsigned char* data, int size); // online.cpp: to the server we're on
static void restart_locked(bool connect);

namespace {

const unsigned char kRoom = 62; // (proto.rs K_ROOM)
std::vector<std::vector<unsigned char>> g_to_server; // waiting for the game's thread (g_mutex; sent without it)

void put_u32(std::vector<unsigned char>& m, unsigned v)
{
    for (int i = 0; i < 4; i++) {
        m.push_back(static_cast<unsigned char>(v >> 8 * i));
    }
}

// Tells the server which slot plays here (g_mutex held).
void join_server()
{
    std::string slot = g_page_off ? "" : get("archipelago-slot");
    slot.resize(std::min<size_t>(slot.size(), 64));
    std::vector<unsigned char> m { kRoom, 0, static_cast<unsigned char>(slot.size()) };
    m.insert(m.end(), slot.begin(), slot.end());
    g_to_server.push_back(std::move(m));
    g_took = -1;
    g_state = slot.empty() ? 0 : 1;
    g_status = slot.empty() ? kNotConnected : kConnecting;
}

// A message's bytes, read in order: past its end everything is 0, and bad says so.
struct Reader {
    const unsigned char* p;
    size_t left;
    bool bad = false;
    unsigned take(int bytes)
    {
        unsigned v = 0;
        if (left < static_cast<size_t>(bytes)) {
            bad = true;
            left = 0;
            return 0;
        }
        for (int i = 0; i < bytes; i++) {
            v |= static_cast<unsigned>(p[i]) << 8 * i;
        }
        p += bytes;
        left -= bytes;
        return v;
    }
    std::string text()
    {
        size_t n = take(1);
        if (left < n) {
            bad = true;
            left = 0;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(p), n);
        p += n;
        left -= n;
        return s;
    }
};

// One of the server's messages (g_mutex held). See slots.rs for them.
void hear_server(const std::vector<unsigned char>& m)
{
    if (m.empty()) { // we left it: back to this game's own connection, if one is set
        if (g_by_server) {
            g_by_server = false;
            g_to_server.clear();
            g_held = {};
            restart_locked(true);
        }
        return;
    }
    Reader r { m.data() + 1, m.size() - 1 };
    unsigned kind = r.take(1);
    if (kind == 0 && r.left && r.p[0] == 0) {
        say("this server has an Archipelago room");
        g_by_server = true;
        g_held = {};
        g_took = -1;
        restart_locked(true);
        return;
    }
    if (!g_by_server) {
        return;
    }
    switch (kind) {
    case 0: {
        unsigned state = r.take(1), reason = r.take(1);
        std::string why = r.text();
        std::string slot = get("archipelago-slot");
        if (state == 1) {
            say(why + ": the server tries again");
            toast(TRN("archipelago.cant_connect", "Can't connect to Archipelago: {0}"), { why });
            g_state = 1;
            g_status = kFailed;
        }
        else if (state == 2) {
            say("the server plays slot \"" + slot + "\" for us");
            toast(TRN("archipelago.connected_as", "Connected to Archipelago as {0}"), { slot });
            g_state = 2;
            g_status = kConnected;
            g_session++;
        }
        else if (state == 3) {
            static const Status kReasons[] = { kRefused, kWrongSlot, kWrongPassword, kWrongGame, kOldVersion, kRefused };
            say("the room refused the slot \"" + slot + "\": " + why);
            g_state = 3;
            g_status = kReasons[std::min(reason, 5u)];
            toast(TRN("archipelago.refused_the_slot", "Archipelago refused slot {0}: {1}"), { slot }, g_status);
        }
        break;
    }
    case 1:
        g_checked_here.clear();
        g_goal = false;
        g_seed = r.text();
        g_slot_ints.clear();
        for (unsigned n = r.take(1); n && !r.bad; n--) {
            std::string key = r.text();
            g_slot_ints[key] = static_cast<int>(r.take(4));
        }
        g_ending_group = g_slot_ints.count("ending_group") ? g_slot_ints["ending_group"] : -1;
        break;
    case 2:
        if (r.take(1)) {
            g_locations.clear();
        }
        while (r.left >= 4) {
            g_locations.insert(r.take(4));
        }
        break;
    case 3: {
        size_t index = r.take(2);
        if (index == 0) {
            g_items.clear();
        }
        if (index != g_items.size()) {
            break; // (not the next: the whole list comes with the next connection)
        }
        while (r.left && !r.bad) {
            Item it { r.take(4), 0, 0, 0 };
            it.name = r.text();
            it.from = r.text();
            if (!r.bad) {
                g_items.push_back(std::move(it));
            }
        }
        break;
    }
    case 4:
        while (r.left && !r.bad) {
            unsigned at = r.take(4);
            Placed p { 0, 0 };
            p.name = r.text();
            p.whose = r.text();
            if (!r.bad) {
                g_placed[at] = std::move(p);
            }
        }
        break;
    }
}

// The game's thread: what came from the server, and what waits for it.
void server_frame()
{
    std::deque<std::vector<unsigned char>> in;
    {
        std::lock_guard<std::mutex> lock(g_inbox_mutex);
        in.swap(g_inbox);
    }
    std::vector<std::vector<unsigned char>> out;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (const auto& m : in) {
            hear_server(m);
        }
        out.swap(g_to_server);
    }
    for (const auto& m : out) {
        imoq_room_send(m.data(), static_cast<int>(m.size()));
    }
}

void to_inbox(std::vector<unsigned char> m)
{
    std::lock_guard<std::mutex> lock(g_inbox_mutex);
    g_inbox.push_back(std::move(m));
}

} // namespace

void archipelago::from_server(const unsigned char* data, size_t size)
{
    if (size >= 2) {
        to_inbox({ data, data + size });
    }
}

void archipelago::server_gone()
{
    to_inbox({});
}

// (Re)starts the connection with imoq.ini's settings as they are now, or stops it (connect false,
// or no server set). The room's state goes: a new connection reads it all again.
static void restart_locked(bool connect)
{
    unsigned gen = ++g_generation;
    g_started = true;
    g_seed.clear();
    g_locations.clear();
    g_items.clear();
    g_placed.clear();
    g_outbox.clear();
    g_checked_here.clear();
    g_goal = false;
    g_ending_group = -1;
    g_slot_ints.clear();
    g_slot = -1;
    if (g_by_server) { // (the page's Connect and Disconnect there: a slot, or none)
        g_page_off = !connect;
        join_server();
        return;
    }
    if (!connect || get("archipelago-server").empty()) {
        g_state = 0;
        g_status = get("archipelago-server").empty() ? kNoServer : kNotConnected;
        return;
    }
    g_state = 1;
    g_status = kConnecting;
    std::thread(run, gen).detach();
}

extern "C" int imoq_ap_state()
{
    ps2::HostAllocScope host_alloc;
    server_frame();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started) {
        restart_locked(true);
    }
    return g_state;
}

extern "C" unsigned imoq_ap_session()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session;
}

extern "C" int imoq_ap_seed(char* out, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::snprintf(out, static_cast<size_t>(size), "%s", g_seed.c_str());
    return static_cast<int>(g_seed.size());
}

extern "C" int imoq_ap_has_location(long long id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_locations.count(id) ? 1 : 0;
}

extern "C" void imoq_ap_check(long long id)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_checked_here.insert(id).second) {
        return;
    }
    if (g_by_server) {
        std::vector<unsigned char> m { kRoom, 2 };
        put_u32(m, static_cast<unsigned>(id));
        g_to_server.push_back(std::move(m));
        return;
    }
    Json c = command("LocationChecks");
    Json ids = Json::array();
    ids.push(id);
    c.set("locations", std::move(ids));
    g_outbox.push_back(message(std::move(c)));
}

extern "C" void imoq_ap_goal()
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_goal) {
        return;
    }
    g_goal = true;
    if (g_by_server) {
        g_to_server.push_back({ kRoom, 3 });
        return;
    }
    Json c = command("StatusUpdate");
    c.set("status", 30);
    g_outbox.push_back(message(std::move(c)));
}

extern "C" int imoq_ap_ending_group()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_ending_group;
}

extern "C" int imoq_ap_slot_int(const char* key, int fallback)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_slot_ints.find(key);
    return it == g_slot_ints.end() ? fallback : it->second;
}

extern "C" int imoq_ap_item_count()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return static_cast<int>(g_items.size());
}

extern "C" long long imoq_ap_item(int i, char* text, int size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (i < 0 || static_cast<size_t>(i) >= g_items.size()) {
        return 0;
    }
    const Item& it = g_items[static_cast<size_t>(i)];
    std::string line = it.name.empty() ? name_of(g_item_names, kGame, it.item) : it.name;
    if (!it.name.empty()) {
        line += it.from.empty() ? "" : " from " + it.from;
    }
    else if (it.player != g_slot && it.player != 0) { // (0: the server's, the starting items)
        line += " from " + player_name(it.player);
    }
    std::snprintf(text, static_cast<size_t>(size), "%s", line.c_str());
    return it.item;
}

extern "C" int imoq_ap_location_text(long long id, char* out, int size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto p = g_placed.find(id);
    if (p == g_placed.end()) {
        return 0;
    }
    if (!p->second.name.empty()) { // (the server's words)
        const Placed& at = p->second;
        std::string line = at.whose.empty() ? at.name : PC_LocFormat(TR("archipelago.item_for_player", "{0} for {1}"), { at.name, at.whose });
        std::snprintf(out, static_cast<size_t>(size), "%s", line.c_str());
        return at.whose.empty() ? 1 : 2;
    }
    std::string line = name_of(g_item_names, player_game(p->second.player), p->second.item);
    if (p->second.player != g_slot) {
        line = PC_LocFormat(TR("archipelago.item_for_player", "{0} for {1}"), { line, player_name(p->second.player) });
    }
    std::snprintf(out, static_cast<size_t>(size), "%s", line.c_str());
    return p->second.player == g_slot ? 1 : 2;
}

extern "C" int imoq_ap_locations(long long* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    for (long long id : g_locations) {
        if (n < max) {
            out[n] = id;
        }
        n++;
    }
    return n;
}

extern "C" void imoq_ap_hold(const unsigned* locations, int n, int drain, int ending)
{
    ps2::HostAllocScope host_alloc;
    server_frame(); // (whether we're on one)
    if (!g_by_server) {
        return;
    }
    if (static_cast<int>(g_held.locations.size()) == n && g_held.drain == drain && g_held.ending == ending
        && std::equal(locations, locations + n, g_held.locations.begin())) {
        return;
    }
    g_held = { { locations, locations + n }, drain, ending };
    const int each = 200;
    for (int at = 0; at == 0 || at < n; at += each) {
        std::vector<unsigned char> m { kRoom, 1, static_cast<unsigned char>(at == 0), static_cast<unsigned char>(at + each >= n),
            static_cast<unsigned char>(drain), static_cast<unsigned char>(ending), static_cast<unsigned char>(ending >> 8) };
        for (int i = at; i < std::min(n, at + each); i++) {
            put_u32(m, locations[i]);
        }
        imoq_room_send(m.data(), static_cast<int>(m.size()));
    }
}

extern "C" void imoq_ap_took(int n)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_by_server || n == g_took) {
        return;
    }
    g_took = n;
    const unsigned char m[] = { kRoom, 4, static_cast<unsigned char>(n), static_cast<unsigned char>(n >> 8) };
    imoq_room_send(m, sizeof m);
}

// The server lets the room's items stay in a field: the room is its own (imoq_ap_took), or the
// player's own game runs it (own_server.h).
extern "C" int imoq_ap_server_keeps()
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_by_server) {
            return 1;
        }
    }
    return host::own_server_keeps_gains() ? 1 : 0;
}

extern "C" void imoq_ap_toast(const char* text)
{
    ps2::HostAllocScope host_alloc;
    ps2_log("[archipelago] %s", text);
    toast(PC_LOC_AS_IS("{0}"), { text }); // (the game's: in the player's language already)
}

// ---- The desktop's Archipelago page (PC Settings > Archipelago; port/host/desktop_options.cpp
// forwards its rows here): the room's address, the slot, its password, what the connection is
// doing, and Connect / Disconnect. The settings are imoq.ini's, saved as they're typed.

namespace {

enum ApRow { kApServer, kApSlot, kApPassword, kApStatus, kApConnect, kApDisconnect, kApRows };
const char* const kApKeys[] = { "archipelago-server", "archipelago-slot", "archipelago-password" };

// The status in the game's font: the row has room for about 21 letters.
std::string status_text(Status s, size_t items)
{
    switch (s) {
    case kNoServer: return TRG("archipelago.no_server_set", "no server set");
    case kNotConnected: return TRG("archipelago.not_connected", "not connected");
    case kConnecting: return TRG("archipelago.connecting", "connecting...");
    case kConnected:
        return items == 1 ? TRG("archipelago.connected_1_item", "connected, 1 item")
                          : PC_LocFormat(TRG("archipelago.connected_items", "connected, {0} items"), { std::to_string(items) });
    case kReconnecting: return TRG("archipelago.reconnecting", "reconnecting...");
    case kFailed: return TRG("archipelago.failed_retrying", "failed, retrying");
    case kWrongSlot: return TRG("archipelago.no_such_slot", "no such slot");
    case kWrongPassword: return TRG("archipelago.wrong_password", "wrong password");
    case kWrongGame: return TRG("archipelago.not_an_aura_slot", "not an Aura slot");
    case kOldVersion: return TRG("archipelago.version_too_old", "version too old");
    case kRefused: break;
    }
    return TRG("archipelago.refused", "refused");
}

void put(char* out, int size, const std::string& s)
{
    if (size > 0) {
        std::snprintf(out, static_cast<size_t>(size), "%s", s.c_str());
    }
}

} // namespace

extern "C" int imoq_dt_ap_rows(void)
{
    return g_state != 0 ? kApRows : kApDisconnect; // (Disconnect while a connection runs)
}

extern "C" int imoq_dt_ap_kind(int i)
{
    return i <= kApPassword ? 1 /* PC_DT_TEXT */ : i == kApStatus ? 3 /* PC_DT_INFO */ : 2 /* PC_DT_ACTION */;
}

extern "C" void imoq_dt_ap_row(int i, char* label, int label_size, char* value, int value_size)
{
    ps2::HostAllocScope host_alloc;
    static const PC_LocText kLabels[] = { TRGN("archipelago.server", "Server"), TRGN("archipelago.slot_name", "Slot name"),
        TRGN("archipelago.password", "Password"), TRGN("archipelago.status", "Status"), TRGN("archipelago.connect", "Connect"),
        TRGN("archipelago.disconnect", "Disconnect") };
    put(label, label_size, i >= 0 && i < kApRows ? PC_LocGameText(kLabels[i]) : "");
    std::string v;
    if (i >= 0 && i <= kApPassword) {
        v = get(kApKeys[i]);
        v = v.empty() ? TRG("archipelago.not_set", "(none)") : i == kApPassword ? "****" : v;
    }
    else if (i == kApStatus) {
        std::lock_guard<std::mutex> lock(g_mutex);
        v = status_text(g_started ? g_status : get("archipelago-server").empty() ? kNoServer : kNotConnected, g_items.size());
    }
    else if (i == kApConnect) {
        v = TRG("archipelago.with_these_settings", "with these settings");
    }
    put(value, value_size, v);
}

extern "C" void imoq_dt_ap_text(int i, char* text, int size)
{
    ps2::HostAllocScope host_alloc;
    put(text, size, i >= 0 && i <= kApPassword ? get(kApKeys[i]) : std::string());
}

extern "C" void imoq_dt_ap_set_text(int i, const char* text)
{
    ps2::HostAllocScope host_alloc;
    if (i < 0 || i > kApPassword || !text) {
        return;
    }
    std::string t = text;
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    while (!t.empty() && t.front() == ' ') {
        t.erase(0, 1);
    }
    host::config::set(kApKeys[i], t); // (used at the next Connect)
}

extern "C" int imoq_dt_ap_step(int i)
{
    ps2::HostAllocScope host_alloc;
    if (i != kApConnect && i != kApDisconnect) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    restart_locked(i == kApConnect);
    return 1;
}

std::vector<std::string> archipelago::take_toasts()
{
    std::deque<Toast> toasts;
    {
        std::lock_guard<std::mutex> lock(g_toasts_mutex);
        toasts.swap(g_toasts);
    }
    std::vector<std::string> out;
    for (Toast& t : toasts) {
        std::string text = PC_LocUiText(t.text);
        if (t.reason != kConnected) {
            t.args.push_back(PC_LocGameToUi(status_text(t.reason, 0)));
        }
        t.args.resize(2);
        out.push_back(PC_LocFormat(text.c_str(), { t.args[0], t.args[1] }));
    }
    return out;
}
