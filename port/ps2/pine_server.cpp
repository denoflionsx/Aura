// See pine_server.h. The protocol (PCSX2's PINE): a message is a u32 size (counting itself) and
// then commands, each an opcode byte and its arguments; the reply is a u32 size, a result byte (0
// ok, 0xFF failed) and the results of every command in order. Little-endian throughout.
#include "ps2/pine_server.h"

#include "ps2/ps2_log.h"

#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
static constexpr socket_t kNoSocket = INVALID_SOCKET;
static void close_socket(socket_t s)
{
    closesocket(s);
}
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
static constexpr socket_t kNoSocket = -1;
static void close_socket(socket_t s)
{
    close(s);
}
#endif

namespace pine {

namespace {

struct Region {
    uint32_t va, size;
    Resolve base;
};

std::mutex g_regions_lock;
std::vector<Region>& regions()
{
    static std::vector<Region> r; // (filled by static constructors elsewhere)
    return r;
}

enum Op : uint8_t {
    kRead8 = 0, kRead16 = 1, kRead32 = 2, kRead64 = 3,
    kWrite8 = 4, kWrite16 = 5, kWrite32 = 6, kWrite64 = 7,
    kVersion = 8, kTitle = 11, kId = 12, kUuid = 13, kGameVersion = 14, kStatus = 15,
};

// The host bytes of [va, va + n) when one region holds them all.
uint8_t* host(uint32_t va, uint32_t n)
{
    std::lock_guard<std::mutex> lock(g_regions_lock);
    for (const Region& r : regions()) {
        if (va >= r.va && n <= r.size && va - r.va <= r.size - n) {
            return static_cast<uint8_t*>(r.base(va - r.va, n));
        }
    }
    return nullptr;
}

bool recv_all(socket_t s, uint8_t* p, size_t n)
{
    while (n) {
        auto got = recv(s, reinterpret_cast<char*>(p), static_cast<int>(n), 0);
        if (got <= 0) {
            return false;
        }
        p += got;
        n -= static_cast<size_t>(got);
    }
    return true;
}

bool send_all(socket_t s, const uint8_t* p, size_t n)
{
    while (n) {
        auto sent = send(s, reinterpret_cast<const char*>(p), static_cast<int>(n), 0);
        if (sent <= 0) {
            return false;
        }
        p += sent;
        n -= static_cast<size_t>(sent);
    }
    return true;
}

uint32_t le32(const uint8_t* p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24;
}

void put(std::vector<uint8_t>& out, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        out.push_back(static_cast<uint8_t>(v >> 8 * i));
    }
}

void put_string(std::vector<uint8_t>& out, const char* s)
{
    put(out, std::strlen(s) + 1, 4);
    out.insert(out.end(), s, s + std::strlen(s) + 1);
}

// Runs the commands of one message; false when one fails (the whole reply is then a failure).
bool run(const uint8_t* p, size_t n, std::vector<uint8_t>& out)
{
    static const int kWidth[8] = { 1, 2, 4, 8, 1, 2, 4, 8 };
    while (n) {
        uint8_t op = *p++;
        n--;
        if (op <= kWrite64) {
            int w = kWidth[op];
            bool write = op >= kWrite8;
            if (n < 4u + (write ? w : 0)) {
                return false;
            }
            uint32_t va = le32(p);
            if (va & (w - 1)) {
                return false;
            }
            uint8_t* h = host(va, static_cast<uint32_t>(w));
            if (!h) {
                return false;
            }
            if (write) {
                std::memcpy(h, p + 4, w); // (an aligned word in one store: what the game reads is whole)
            }
            else {
                uint64_t v = 0;
                std::memcpy(&v, h, w);
                put(out, v, w);
            }
            p += 4 + (write ? w : 0);
            n -= 4 + (write ? w : 0);
        }
        else if (op == kStatus) {
            put(out, 0, 4); // running
        }
        else if (op == kVersion) {
            put_string(out, "IMOQ PC port");
        }
        else if (op == kTitle || op == kId || op == kUuid || op == kGameVersion) {
            put_string(out, op == kTitle ? ".hack//IMOQ" : op == kId ? "SLUS-20564" : "");
        }
        else {
            return false;
        }
    }
    return true;
}

void serve(socket_t client)
{
    int one = 1;
    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
    std::vector<uint8_t> msg, out;
    for (;;) {
        uint8_t head[4];
        if (!recv_all(client, head, 4)) {
            return;
        }
        uint32_t size = le32(head);
        if (size < 5 || size > (1u << 20)) {
            return;
        }
        msg.resize(size - 4);
        if (!recv_all(client, msg.data(), msg.size())) {
            return;
        }
        out.assign(5, 0);
        if (!run(msg.data(), msg.size(), out)) {
            out.assign(5, 0);
            out[4] = 0xFF;
        }
        uint32_t total = static_cast<uint32_t>(out.size());
        std::memcpy(out.data(), &total, 4);
        if (!send_all(client, out.data(), out.size())) {
            return;
        }
    }
}

} // namespace

void map(uint32_t va, uint32_t size, Resolve at)
{
    std::lock_guard<std::mutex> lock(g_regions_lock);
    regions().push_back({ va, size, at });
}

bool start(int port)
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return false;
    }
#endif
    socket_t listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == kNoSocket) {
        return false;
    }
    int one = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // (this machine only)
    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(listener, 4) != 0) {
        ps2_log("[test] the test hook can't listen on 127.0.0.1:%d (in use?)", port);
        close_socket(listener);
        return false;
    }
    ps2_log("[test] test hook: PINE on 127.0.0.1:%d", port);
    std::thread([listener] {
        for (;;) {
            socket_t client = accept(listener, nullptr, nullptr);
            if (client == kNoSocket) {
                continue;
            }
            std::thread([client] { // (one thread each: a probe can look while the runner holds its connection)
                serve(client);
                close_socket(client);
            }).detach();
        }
    }).detach();
    return true;
}

} // namespace pine
