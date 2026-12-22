// Test of port/net (online sessions): guests in this process against a host made of the servers' own
// network code (mmo/net/examples/test_host.rs), over loopback with packets lost both ways. Checks
// joining, reliable in-order delivery between guests, unreliable delivery, refused joins (another
// build, other game data), the host's mods sent to one of those, leaving, and the host going away; then the lobby: finding a listed
// session and joining it through it. tools/net_test/run.py starts the other side.
//
//   net_test PORT LOSS_PERCENT LOBBY    (reads a line from stdin before the host may go)
#include "net/net.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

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
    if (argc < 4) {
        std::printf("net_test PORT LOSS_PERCENT LOBBY (tools/net_test/run.py runs it)\n");
        return 2;
    }
    const int loss = std::atoi(argv[2]);
    std::string err;

    Player a, b;
    net::Config gc;
    gc.address = "127.0.0.1";
    gc.port = static_cast<uint16_t>(std::atoi(argv[1]));
    gc.build = 7;
    gc.content = "0123456789abcdef0123456789abcdef01234567"; // (the game data's fingerprint)
    gc.timeout_ms = 1500;
    gc.name = "alice";
    check(a.s.start(gc, &err), "guest A starts");

    auto pump = [&] {
        a.pump();
        b.pump();
    };
    check(wait_for([&] { return a.present.size() == 1; }, 5000, pump), "A sees the host");
    gc.name = "bob";
    check(b.s.start(gc, &err), "guest B starts");
    auto sees = [](Player& p, const char* name) {
        for (auto& [id, n] : p.present) {
            if (n == name) {
                return static_cast<int>(id);
            }
        }
        return -1;
    };
    bool joined = wait_for([&] { return a.present.size() == 2 && b.present.size() == 2; }, 5000, pump);
    check(joined && sees(a, "bob") > 0 && sees(b, "alice") > 0, "everyone sees everyone");
    check(a.present[net::kHost] == "host" && b.present[net::kHost] == "host", "guests know the host's name");
    check(a.already == 0 && b.already == 1, "joins say who was already there"); // (B finds A)
    check(a.s.connected() && a.s.server_run() && a.s.peers().size() == 2, "A is in a server's session of two others");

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
    // ... but the host can send its mods: they come whole over the losses, and the join waits meanwhile
    const auto pump_d = [&] { d.pump(); pump(); };
    check(wait_for([&] { return d.s.mods().phase == net::ModsOffer::kOffered; }, 4000, pump_d), "a host's mods are offered");
    net::ModsOffer offer = d.s.mods();
    check(offer.size == 1500000 && offer.mods == "harder enemies" && offer.sha256 == std::string("ab") + std::string(62, '0') && d.failed.empty(), "the offer says what they are");
    d.s.mods_get();
    check(wait_for([&] { return d.s.mods().phase == net::ModsOffer::kGot; }, 30000, pump_d), "the mods arrive");
    std::vector<uint8_t> data = d.s.mods_take();
    bool same = data.size() == offer.size;
    for (size_t k = 0; same && k < data.size(); k++) {
        same = data[k] == static_cast<uint8_t>(k * 7 >> 3);
    }
    check(same, "the mods are whole");
    d.s.mods_refuse();
    wait_for([&] { return !d.failed.empty(); }, 2000, pump_d);
    check(d.failed.find("different game data") != std::string::npos && d.failed.find("harder enemies") != std::string::npos,
        "different game data is refused, naming the mods");
    check(d.s.mods().phase == net::ModsOffer::kNone, "nothing is offered once refused");
    d.s.stop();

    // Reliable, both ways at once: 2000 numbered messages each; the other gets all, in order.
    const int kCount = 2000;
    const uint8_t alice = static_cast<uint8_t>(sees(b, "alice")), bob = static_cast<uint8_t>(sees(a, "bob"));
    for (int i = 0; i < kCount; i++) {
        a.s.send(net::kBroadcast, 1, &i, sizeof(i), true);
        b.s.send(alice, 1, &i, sizeof(i), true);
        if (i % 50 == 0) {
            pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    bool all = wait_for([&] { return b.reliable_got == kCount && a.reliable_got == kCount; }, 20000, pump);
    std::printf("     B got %d, A got %d of %d\n", b.reliable_got, a.reliable_got, kCount);
    check(all, "reliable messages all arrive (to everyone, and to one player)");
    check(a.in_order && b.in_order, "reliable messages arrive in order");
    check(b.next[alice] == kCount && a.next[bob] == kCount, "they are from who sent them");

    // Unreliable: most arrive (the host sends them back: lost on either way).
    for (int i = 0; i < 200; i++) {
        b.s.send(net::kHost, 2, &i, sizeof(i), false);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        pump();
    }
    wait_for([&] { return false; }, 300, pump);
    std::printf("     %d of 200 unreliable came back\n", b.unreliable_got);
    check(b.unreliable_got > 200 * (100 - loss) / 100 * (100 - loss) / 100 / 2 && b.unreliable_got <= 200, "unreliable messages mostly arrive, once");

    // B leaves: A hears of it.
    b.s.stop();
    check(wait_for([&] { return a.present.size() == 1; }, 4000, pump), "a guest leaving is seen");

    // The host goes away: A notices.
    std::printf("the host may go\n");
    std::fflush(stdout);
    std::getchar();
    check(wait_for([&] { return !a.failed.empty(); }, 4000, pump), "a guest notices the host leaving");
    a.s.stop();

    // Nobody there: the join gives up.
    Player n;
    net::Config nobody = gc;
    nobody.timeout_ms = 600;
    n.s.start(nobody, &err);
    check(wait_for([&] { return !n.failed.empty(); }, 4000, [&] { n.pump(); }), "joining nobody gives up");
    n.s.stop();

    // The lobby: a listed session is found, and joined through it.
    const std::string lobby = argv[3];
    std::vector<net::LobbySession> v;
    bool got = wait_for([&] { return net::lobby_list(lobby, 7, &v, &err) && v.size() == 1; }, 6000, [] { });
    check(got && v[0].name == "host" && v[0].players == 0 && !v[0].server, "the listing shows the session");
    check(got && v[0].content == 0x01234567u && v[0].mods == "a mod", "the listing shows its game data and mods");
    std::vector<net::LobbySession> other;
    net::lobby_list(lobby, 8, &other, &err);
    check(other.empty(), "other builds don't see it");
    Player lg;
    net::Config jc = gc;
    jc.name = "lobby guest";
    jc.timeout_ms = 3000;
    jc.lobby = lobby;
    jc.lobby_session = got ? v[0].id : 0;
    check(lg.s.start(jc, &err), "a guest joining through the lobby starts");
    check(wait_for([&] { return lg.s.connected() && lg.present.size() == 1; }, 4000, [&] { lg.pump(); }), "the guest joins through the lobby");
    lg.s.stop();
    Player gone;
    jc.lobby_session = 12345;
    gone.s.start(jc, &err);
    wait_for([&] { return !gone.failed.empty(); }, 3000, [&] { gone.pump(); });
    check(gone.failed.find("no longer listed") != std::string::npos, "joining an unknown session fails");
    gone.s.stop();

    std::printf("%s (%d failures, %d%% loss)\n", g_failures ? "FAILED" : "PASSED", g_failures, loss);
    return g_failures ? 1 : 0;
}
