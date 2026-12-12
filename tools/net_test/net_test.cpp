// Loopback test of port/net (online sessions): a host and two guests in one process, with
// simulated packet loss. Checks joining, reliable in-order delivery between guests (relayed
// by the host), unreliable delivery, rejected joins (another build, other game data), and leaving
// / timing out; then a lobby
// server: a host listing its session there and a guest finding and joining it through it.
//
//   net_test [loss percent, default 20]
#include "net/net.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <atomic>
#include <map>
#include <memory>
#include <vector>
#include <thread>

namespace {

int g_failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        g_failures++;
    }
}

// Polls everyone until done() or the time runs out.
bool wait_for(std::function<bool()> done, int ms, std::function<void()> pump)
{
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) {
        pump();
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

struct Player {
    net::Session s;
    std::map<uint8_t, std::string> present;
    std::map<uint8_t, int> next;        // next expected reliable number from each sender
    bool in_order = true;
    int reliable_got = 0, unreliable_got = 0;
    int already = 0; // Joined events for players already there (SYS_JOIN flags bit 0)
    std::string failed;
    void pump()
    {
        net::Event e;
        while (s.poll(&e)) {
            switch (e.type) {
            case net::Event::Joined:
                present[e.peer] = e.text;
                already += e.in_view ? 1 : 0;
                break;
            case net::Event::Left:
                present.erase(e.peer);
                break;
            case net::Event::Failed:
                failed = e.text;
                break;
            case net::Event::Message: {
                int v = 0;
                std::memcpy(&v, e.data.data(), sizeof(v));
                if (e.channel == 1) {
                    if (v != next[e.peer]) {
                        in_order = false;
                    }
                    next[e.peer] = v + 1;
                    reliable_got++;
                }
                else {
                    unreliable_got++;
                }
                break;
            }
            }
        }
    }
};

} // namespace

int main(int argc, char** argv)
{
    int loss = argc > 1 ? std::atoi(argv[1]) : 20;
    const uint16_t port = 47300;
    std::string err;

    Player host, a, b;
    net::Config hc;
    hc.host = true;
    hc.port = port;
    hc.name = "host";
    hc.build = 7;
    hc.content = "0123456789abcdef0123456789abcdef01234567"; // (the game data's fingerprint)
    hc.loss_percent = loss;
    hc.timeout_ms = 1500;
    check(host.s.start(hc, &err), "host starts");

    net::Config gc = hc;
    gc.host = false;
    gc.address = "127.0.0.1";
    gc.name = "alice";
    check(a.s.start(gc, &err), "guest A starts");
    gc.name = "bob";
    check(b.s.start(gc, &err), "guest B starts");

    auto pump = [&] {
        host.pump();
        a.pump();
        b.pump();
    };
    bool joined = wait_for([&] { return host.present.size() == 2 && a.present.size() == 2 && b.present.size() == 2; }, 5000, pump);
    check(joined, "everyone sees everyone");
    check(a.present[0] == "host" && b.present[0] == "host", "guests know the host's name");
    // (each guest finds the host there, and the second in finds the first: three in all)
    check(a.already + b.already == 3 && host.already == 0, "joins say who was already there");
    check(host.s.peers().size() == 2, "host lists two peers");

    // A wrong version is refused.
    Player c;
    net::Config bad = gc;
    bad.build = 8;
    bad.name = "carol";
    c.s.start(bad, &err);
    wait_for([&] { return !c.failed.empty(); }, 5000, [&] { c.pump(); pump(); });
    check(c.failed.find("different game version") != std::string::npos, "a different build is refused");
    c.s.stop();

    // Different game data (a mod that changes the game, on one side) is refused, naming the mods.
    Player d;
    net::Config modded = gc;
    modded.name = "dave";
    modded.content = "fedcba9876543210fedcba9876543210fedcba98";
    modded.content_mods = "harder enemies";
    d.s.start(modded, &err);
    wait_for([&] { return !d.failed.empty(); }, 5000, [&] { d.pump(); pump(); });
    check(d.failed.find("different game data") != std::string::npos && d.failed.find("harder enemies") != std::string::npos,
        "different game data is refused, naming the mods");
    d.s.stop();

    // Reliable: A sends 2000 numbered messages to everyone; B and the host get all, in order.
    const int kCount = 2000;
    uint8_t aid = a.s.self();
    for (int i = 0; i < kCount; i++) {
        a.s.send(net::kBroadcast, 1, &i, sizeof(i), true);
        if (i % 50 == 0) {
            pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    bool all = wait_for([&] { return b.reliable_got == kCount && host.reliable_got == kCount; }, 20000, pump);
    std::printf("     B got %d, host got %d of %d\n", b.reliable_got, host.reliable_got, kCount);
    check(all, "reliable messages all arrive (relayed through the host)");
    check(b.in_order && host.in_order, "reliable messages arrive in order");
    check(b.next[aid] == kCount, "B's messages are from A");

    // Unreliable: most arrive.
    for (int i = 0; i < 200; i++) {
        b.s.send(net::kHost, 2, &i, sizeof(i), false);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        pump();
    }
    wait_for([&] { return false; }, 300, pump);
    std::printf("     host got %d of 200 unreliable\n", host.unreliable_got);
    check(host.unreliable_got > 200 * (100 - loss) / 100 / 2, "unreliable messages mostly arrive");

    // B leaves: the others hear of it.
    b.s.stop();
    bool left = wait_for([&] { return host.present.size() == 1 && a.present.size() == 1; }, 4000, pump);
    check(left, "a guest leaving is seen by everyone");

    // The host goes away: A notices.
    host.s.stop();
    bool lost = wait_for([&] { return !a.failed.empty(); }, 4000, pump);
    check(lost, "a guest notices the host leaving");
    a.s.stop();

    // The lobby: a host lists its session, a guest finds it and joins through the lobby. The lobby is
    // mmo/net's: start `imoq_mmo_lobby --port 47301 --no-websocket` and set IMOQ_NET_TEST_LOBBY=127.0.0.1:47301.
    const char* lobby_at = std::getenv("IMOQ_NET_TEST_LOBBY");
    if (!lobby_at || !*lobby_at) {
        std::printf("     (the lobby part is skipped: IMOQ_NET_TEST_LOBBY isn't set)\n");
    }
    else {
        Player lh, lg;
        net::Config lc;
        lc.host = true;
        lc.port = 47302;
        lc.name = "lobby host";
        lc.build = 7;
        lc.content = "89abcdef00000000000000000000000000000000";
        lc.content_mods = "a mod";
        lc.timeout_ms = 3000;
        lc.lobby = lobby_at;
        check(lh.s.start(lc, &err), "a host with a lobby starts");
        wait_for([&] { return false; }, 300, [&] { lh.pump(); });
        std::vector<net::LobbySession> v;
        net::lobby_list(lc.lobby, 7, &v, &err);
        check(v.empty(), "not listed before it has a name");
        lh.s.set_listing_name("lobby host");
        bool listed = wait_for([&] { return lh.s.lobby_status().find("listed") == 0; }, 3000, [&] { lh.pump(); });
        check(listed, "the lobby lists the host");
        bool got = net::lobby_list(lc.lobby, 7, &v, &err);
        check(got && v.size() == 1 && v[0].name == "lobby host" && v[0].players == 1, "the listing shows the session");
        check(got && v.size() == 1 && v[0].content == 0x89abcdefu && v[0].mods == "a mod", "the listing shows its game data and mods");
        std::vector<net::LobbySession> other;
        net::lobby_list(lc.lobby, 8, &other, &err);
        check(other.empty(), "other builds don't see it");
        net::Config jc;
        jc.name = "lobby guest";
        jc.build = 7;
        jc.content = lc.content;
        jc.timeout_ms = 3000;
        jc.lobby = lc.lobby;
        jc.lobby_session = got && !v.empty() ? v[0].id : 0;
        check(lg.s.start(jc, &err), "a guest joining through the lobby starts");
        bool in = wait_for([&] { return lg.s.connected() && lh.present.size() == 1 && lg.present.size() == 1; }, 4000, [&] { lh.pump(); lg.pump(); });
        check(in, "the guest joins through the lobby");
        Player gone;
        jc.lobby_session = 12345;
        gone.s.start(jc, &err);
        wait_for([&] { return !gone.failed.empty(); }, 3000, [&] { gone.pump(); });
        check(gone.failed.find("no longer listed") != std::string::npos, "joining an unknown session fails");
        gone.s.stop();
        lg.s.stop();
        lh.s.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        net::lobby_list(lc.lobby, 7, &v, &err);
        check(v.empty(), "a stopped host is unlisted");
        // Many sessions: listings come in pages (about 1100 bytes each), and the lister asks for
        // them all.
        {
            const int kHosts = 30;
            std::vector<std::unique_ptr<Player>> hosts;
            for (int i = 0; i < kHosts; i++) {
                hosts.push_back(std::make_unique<Player>());
                net::Config hc = lc;
                hc.port = static_cast<uint16_t>(47310 + i);
                hc.content_mods = "a mod with a long name, number " + std::to_string(i);
                hosts.back()->s.start(hc, &err);
                hosts.back()->s.set_listing_name("a long host name, number " + std::to_string(i));
            }
            bool all = wait_for([&] {
                for (auto& h : hosts) {
                    if (h->s.lobby_status().find("listed") != 0) {
                        return false;
                    }
                }
                return true;
            }, 6000, [&] { for (auto& h : hosts) h->pump(); });
            check(all, "thirty hosts are listed");
            got = net::lobby_list(lc.lobby, 7, &v, &err);
            std::map<uint32_t, int> ids;
            for (auto& e : v) {
                ids[e.id]++;
            }
            std::printf("     listed %d of %d (%d distinct)\n", (int)v.size(), kHosts, (int)ids.size());
            check(got && (int)v.size() == kHosts && (int)ids.size() == kHosts, "a listing of thirty comes whole, over pages");
            for (auto& h : hosts) {
                h->s.stop();
            }
        }
    }

    std::printf("%s (%d failures, %d%% loss)\n", g_failures ? "FAILED" : "PASSED", g_failures, loss);
    return g_failures ? 1 : 0;
}
