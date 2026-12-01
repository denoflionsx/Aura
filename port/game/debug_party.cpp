// Debug party unlocks (F3, port/host/debug_overlay.cpp): gives Kite the member address of any
// party member, the way the story's "new member address" event command does (evmng.cpp,
// commands 0x4F/0x50: partyMemberFlag and partyMemberExp), and makes them reachable by mail
// (partyMemberCall), so the town's member address menu can invite them. Compiled with the
// game's flags so it sees the game's ccSaveData layout.
#include "portability.h" // decomp headers use its macros in inline code
#include "source/constants.h"
#include "source/ccSaveData.h"
#include "source/party.h"
#include "source/mother.h"

extern "C" void ps2_log(const char* fmt, ...);

namespace {

// Character ids (bit n) the overlay asked to unlock or lock: written by the host's render
// thread, applied on the game thread at the next buffer swap (imoq_party_poll).
volatile int g_unlock;
volatile int g_lock;

int take(volatile int* p)
{
    return __atomic_exchange_n(p, 0, __ATOMIC_ACQ_REL);
}

} // namespace

// For the overlay: character n's state (bit 0: member address, bit 1: reachable by
// mail, bit 2: in Kite's party). Returns 0 before a game is loaded or started.
int game_party_info(int n, int* state) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_party_info)
{
    if (!saveData || n < 1 || n >= imoq::kTotalCharacterCount) {
        return 0;
    }
    int bit = 1 << n;
    *state = ((saveData->partyMemberFlag & bit) ? 1 : 0) | ((saveData->partyMemberCall & bit) ? 2 : 0)
        | (ccPartyManager.CheckMemberID(n) >= 0 ? 4 : 0);
    return 1;
}

// From any thread: unlock (on) or lock character n's member address.
void game_party_request(int n, int on) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_party_request)
{
    if (n < 1 || n >= imoq::kTotalCharacterCount) {
        return;
    }
    __atomic_fetch_or(on ? &g_unlock : &g_lock, 1 << n, __ATOMIC_ACQ_REL);
}

// Game thread, each buffer swap (port/ps2/libgraph.cpp).
void game_party_poll() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_party_poll)
{
    int unlock = take(&g_unlock);
    int lock = take(&g_lock);
    if (!(unlock | lock) || !saveData) {
        return;
    }
    // Events park the mail state in partyMemberCallStore (bit 31 set) and restore it after.
    bool stored = (saveData->partyMemberCall & 0x80000000) != 0;
    int* call = stored ? &saveData->partyMemberCallStore : &saveData->partyMemberCall;
    for (int n = 1; n < imoq::kTotalCharacterCount; n++) {
        int bit = 1 << n;
        if (unlock & bit) {
            saveData->partyMemberFlag |= bit;
            saveData->partyMemberExp |= bit;
            *call |= bit;
            ps2_log("[party] debug: unlocked character %d", n);
        }
        else if ((lock & bit) && ccPartyManager.CheckMemberID(n) < 0) {
            saveData->partyMemberFlag &= ~bit;
            saveData->partyMemberExp &= ~bit;
            ps2_log("[party] debug: locked character %d", n);
        }
    }
}
