// See games.h.
#include "games.h"

namespace port {

namespace {

struct Game {
    const char* boot; // SYSTEM.CNF BOOT2's executable
    const char* name;
};

// One row per game the port runs (the others in the series as their decomps are added).
const Game kGames[] = {
    { "SLUS_202.67", ".hack//INFECTION" },
};

} // namespace

const char* game_name(const std::string& boot_file)
{
    for (const Game& g : kGames) {
        if (boot_file == g.boot) {
            return g.name;
        }
    }
    return "IMOQ";
}

} // namespace port
