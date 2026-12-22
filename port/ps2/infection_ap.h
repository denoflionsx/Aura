/* Archipelago-Infection (github.com/isaiahfuller/Archipelago-Infection): someone else's Archipelago
   world for .hack//Infection, whose client plays through PCSX2, reading and writing the PS2 game's
   memory over PINE. With imoq.ini's archipelago-infection (PC Settings, Game, Infection
   Archipelago) Aura answers in PCSX2's place, with its own data at Infection's addresses
   (port/game/infection_ap.cpp), so that client and world work unchanged. docs/archipelago-infection.md */
#ifndef IMOQ_INFECTION_AP_H
#define IMOQ_INFECTION_AP_H

#ifdef __cplusplus
#include <cstdint>
#include <string>
#include <vector>

namespace ps2 {
struct ApNotice {
    std::string text; // UTF-8
    uint32_t rgb;     // 0xRRGGBB
};
// Once, when the game starts: listens if the setting is on (a number instead of on: that TCP port).
void infection_ap_start();
bool infection_ap_on(); // it listens
// Any thread; the overlay takes them (port/host/overlay_game.cpp).
void ap_notice(std::string text, uint32_t rgb);
std::vector<ApNotice> take_ap_notices();
} // namespace ps2
#endif

#endif
