// Seamless room changes (pc_room.h): with Aura Settings' Room changes on Quick or Instant, a walk
// through a dungeon door carries on in the next room. Kite keeps the way he was facing and his run's
// step, and the party comes through behind him where they were, instead of the game's fresh start
// (Kite turned square to the door, standing a frame, the party placed ahead of him, standing).
// The camera needs nothing: within a floor the game keeps its angle and distance (cameraInit). The
// screen holds the old room's last picture through the change instead of fading to black
// (PC_VkHoldPicture), until the new room has faded in.
#include "pc_frames.h"
#include "pc_room.h"
#include "portability.h"
#include "source/party.h"
#include "source/player.h"
#include "source/spcchar.h"
#include "pc_vk_render.h"

#include <cmath>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int imoq_room_changes(); // port/host/config_file.cpp: Aura Settings' Room changes

namespace {

constexpr float kPi = 3.1415927f;
constexpr float kKeepFacing = kPi / 3.0f; // his own facing within 60 degrees of the door's way
constexpr float kBehindMin = 150.0f;      // the party: this far behind him at least
constexpr float kBehindMax = 450.0f;      // and at most (inside the doorway he came through)
constexpr float kSideMax = 300.0f;        // and to either side at most (the game's own spread)
constexpr unsigned kCarryFrames = 120;    // what's kept goes stale after this many frames

struct Carry {
    bool party = false;  // the party's places, for the next SetCharPosition
    bool anim = false;   // Kite's step, for his next run or walk
    int act = -1;        // his act (5 run, 6 walk)
    unsigned frame = 0;  // its animation's frameNow
    float behind[3] = {}; // members 1-2 (and 3): how far behind him, and right of him
    float right[3] = {};
    bool member[3] = {};
    unsigned at = 0;     // gSwapCount when taken
};
Carry g_carry;

float wrap(float a)
{
    while (a > kPi) {
        a -= 2.0f * kPi;
    }
    while (a < -kPi) {
        a += 2.0f * kPi;
    }
    return a;
}

bool fresh()
{
    return (unsigned)gSwapCount.load() - g_carry.at <= kCarryFrames;
}

} // namespace

bool PC_RoomSeamless()
{
    return imoq_room_changes() != 0;
}

void PC_RoomDoorTaken(float* nxt)
{
    g_carry = Carry {};
    ccPlayer* k = plw.pw;
    if (!PC_RoomSeamless() || !k) {
        return;
    }
    const float r = k->dirc[2];
    if (std::fabs(wrap(r - nxt[3])) < kKeepFacing) {
        nxt[3] = r;
    }
    const float facing = nxt[3];
    const float fx = sinf(facing), fy = -cosf(facing); // his forward (ccPlayer::ControlMove's movePos)
    for (int i = 1; i <= 3; i++) {
        ccChar* m = ccPartyManager.GetMemberChar(i);
        if (!m) {
            continue;
        }
        const float dx = m->pos[0] - k->pos[0], dy = m->pos[1] - k->pos[1];
        const float ahead = dx * fx + dy * fy;
        const float right = dx * -fy + dy * fx;
        g_carry.member[i - 1] = true;
        g_carry.behind[i - 1] = std::fmin(kBehindMax, std::fmax(kBehindMin, -ahead));
        g_carry.right[i - 1] = std::fmin(kSideMax, std::fmax(-kSideMax, right));
    }
    g_carry.party = true;
    if ((k->actNum == 5 || k->actNum == 6) && k->moveFlag && k->anm) {
        g_carry.anim = true;
        g_carry.act = k->actNum;
        g_carry.frame = k->anm->frameNow;
    }
    g_carry.at = (unsigned)gSwapCount.load();
    PC_VkHoldPicture(1); // (the old room's last picture through the change)
    if (PC_RoomTiming()) {
        ps2_log("[room] carried: facing %.3f (the door's way %.3f), act %d frame %u", facing, nxt[3], g_carry.act, g_carry.frame);
    }
}

int PC_RoomCarryMember(int slot, const float* kite, float facing, float* out)
{
    if (!g_carry.party || slot < 1 || slot > 3 || !g_carry.member[slot - 1] || !fresh()) {
        return 0;
    }
    const float fx = sinf(facing), fy = -cosf(facing);
    const float b = g_carry.behind[slot - 1], r = g_carry.right[slot - 1];
    out[0] = kite[0] - b * fx + r * -fy;
    out[1] = kite[1] - b * fy + r * fx;
    out[2] = kite[2];
    return 1;
}

void PC_RoomCarryPlaced()
{
    g_carry.party = false;
}

void PC_RoomCarryAnim(int act, unsigned* frameNow)
{
    if (!g_carry.anim || !fresh()) {
        g_carry.anim = false;
        return;
    }
    if (act == g_carry.act) {
        *frameNow = g_carry.frame;
        g_carry.anim = false;
        if (PC_RoomTiming()) {
            ps2_log("[room] Kite's step carried on: act %d frame %u", act, g_carry.frame);
        }
    }
}

static void hold_let_go(int static_meshes)
{
    if (PC_RoomTiming()) {
        PC_RoomTime("picture let go: the scene drawn (static)", static_meshes);
    }
}

void PC_RoomHoldEnd()
{
    PC_VkHoldPictureUntilDrawn(hold_let_go); // (the room comes a frame or two after its fade-in)
}
