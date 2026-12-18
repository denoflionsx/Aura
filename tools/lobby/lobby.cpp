// The online lobby server (docs/online.md: Discovery; protocol in port/net/lobby.h).
//
//   imoq_lobby [--port N]
//
// Lists the sessions hosted with --lobby and introduces joining players to their hosts. It needs
// one reachable UDP port (47268 by default); game traffic never passes through it.
#include "net/lobby.h"
#include "net/net.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace {

std::atomic<bool> g_quit { false };

void on_signal(int)
{
    g_quit = true;
}

void log_line(const char* line)
{
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    std::printf("%s %s\n", stamp, line);
    std::fflush(stdout);
}

} // namespace

int main(int argc, char** argv)
{
    unsigned port = net::kLobbyPort;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = static_cast<unsigned>(std::atoi(argv[++i]));
        }
        else {
            std::printf("usage: %s [--port N]   (UDP, default %u)\n", argv[0], static_cast<unsigned>(net::kLobbyPort));
            return 2;
        }
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return net::run_lobby(static_cast<uint16_t>(port), g_quit, log_line);
}
