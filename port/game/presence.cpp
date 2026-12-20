// The player's Discord status (port/ps2/presence.h), read from the game between its frames.
#include "portability.h" // decomp headers use its macros in inline code
#include "source/constants.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/menumsg.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "string.h"

#include "../ps2/presence.h"

int PC_PlaceName(char* out, int size); // loaddisp.cpp: as the load screen names it
int PC_NetMemberIs(ccChar* c);         // net_members.cpp: another player in the party

static void copy(char* dst, const char* src, int size)
{
    int n = 0;
    for (; src && src[n] && n < size - 1; n++) {
        dst[n] = src[n];
    }
    dst[n] = 0;
}

void game_presence(imoq_presence* p)
{
    p->playing = game && saveData && game->status == imoq::kGameStatusInGame;
    // (Kite only while they exist: player.h, pcLivePlayer)
    ccChar* kite = ccPartyManager.memberChar[0];
    if (!p->playing || !pcLivePlayer || kite != static_cast<ccChar*>(pcLivePlayer) || !kite->base || game->area < 0 || game->area > 2
        || !PC_PlaceName(p->place, sizeof p->place)) {
        return;
    }
    p->in_world = 1;
    p->area = game->area;
    p->floor = game->area == 2 ? game->GetFloor() + 1 : 0;
    p->level = kite->base->level;
    const int id = ccPartyManager.memberID[0];
    int job = id >= 0 && id < imoq::kTotalCharacterCount ? saveData->GetSpcParam(id)->job : -1;
    if (job >= 0 && job < 6) {
        const char* s = statusClassStr; // (the six, NUL by NUL)
        while (job-- > 0) {
            s += strlen(s) + 1;
        }
        copy(p->job, s, sizeof p->job);
    }
    int n = 0;
    for (int i = 1; i < 3 && n < 2; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && c->base && ccPartyManager.memberID[i] >= 0 && !PC_NetMemberIs(c)) { // (other players' names are theirs to show)
            copy(p->members[n++], c->base->name, sizeof p->members[0]);
        }
    }
}
