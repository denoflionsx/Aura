// libpad: a DualShock 2 in analog mode on each connected port, fed by the host.
#include "include/pc_frames.h"
#include "ps2/clock.h"
#include "ps2/ps2.h"
#include "include/pc_timestep.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "libpad.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>


namespace {

std::mutex g_mutex;
ps2::PadState g_pads[2];
ps2::PadState g_player_input; // Latched with port 1 on the game thread.
int g_test_ly = -1; // PC_TestHoldStick
bool g_swapped; // imoq_pad_swap: the game's port 1 reads the host's port 2, and the reverse
// Per game port: buttons held when the swap changed, reported released until they are let go.
// The game finds presses by comparing each port with its last frame (syspad.cpp), so a button
// still held across a swap would otherwise read as a new press on the other port.
uint16_t g_held[2];

constexpr int kPadStateStable = 6; // scePadStateStable
constexpr int kPadReqComplete = 0; // scePadReqComplete

// IMOQ_INPUT_RECORD=file (--record-input): writes pad 1 as the game reads it, one line
// "swap buttons rx ry lx ly" (hex) whenever it changes, keyed by game frame.
// IMOQ_INPUT_REPLAY=file (--replay-input): feeds pad 1 from such a file instead of the host,
// each state from its game frame on; after the last line, the host's input again.
struct Recorded {
    long swap;
    ps2::PadState pad;
};

std::FILE* record_file()
{
    static std::FILE* f = [] {
        const char* path = std::getenv("IMOQ_INPUT_RECORD");
        std::FILE* out = path && *path ? std::fopen(path, "w") : nullptr;
        if (path && *path) {
            ps2_log(out ? "[pad] recording pad 1 to %s" : "[pad] cannot write %s", path);
        }
        return out;
    }();
    return f;
}

const std::vector<Recorded>& replay()
{
    static std::vector<Recorded> r = [] {
        ps2::HostAllocScope host_alloc;
        std::vector<Recorded> v;
        const char* path = std::getenv("IMOQ_INPUT_REPLAY");
        if (!path || !*path) {
            return v;
        }
        if (std::FILE* f = std::fopen(path, "r")) {
            long swap;
            unsigned b, rx, ry, lx, ly;
            while (std::fscanf(f, "%ld %x %x %x %x %x", &swap, &b, &rx, &ry, &lx, &ly) == 6) {
                ps2::PadState p;
                p.connected = true;
                p.buttons = static_cast<uint16_t>(b);
                p.rx = static_cast<uint8_t>(rx);
                p.ry = static_cast<uint8_t>(ry);
                p.lx = static_cast<uint8_t>(lx);
                p.ly = static_cast<uint8_t>(ly);
                v.push_back({ swap, p });
            }
            std::fclose(f);
        }
        ps2_log("[pad] replaying %zu pad 1 changes from %s", v.size(), path);
        return v;
    }();
    return r;
}

// Pad 1 as the game sees it this frame: the replay while it lasts, else the host's.
ps2::PadState pad1(const ps2::PadState& host)
{
    const std::vector<Recorded>& r = replay();
    if (!r.empty() && gSwapCount.load() <= r.back().swap + 1) {
        const Recorded* cur = nullptr;
        for (const Recorded& e : r) {
            if (e.swap > gSwapCount.load()) {
                break;
            }
            cur = &e;
        }
        if (cur) {
            return cur->pad;
        }
        ps2::PadState idle;
        idle.connected = true;
        return idle;
    }
    if (std::FILE* f = record_file()) {
        static ps2::PadState last;
        static bool any = false;
        if (!any || host.buttons != last.buttons || host.rx != last.rx || host.ry != last.ry || host.lx != last.lx || host.ly != last.ly) {
            any = true;
            last = host;
            std::fprintf(f, "%d %x %x %x %x %x\n", gSwapCount.load(), host.buttons, host.rx, host.ry, host.lx, host.ly);
            std::fflush(f);
        }
    }
    if (!host.connected) { // pad 1 is always plugged in (a PC has its keyboard; headless runs a neutral pad): no "connect a controller" pause
        ps2::PadState idle;
        idle.connected = true;
        return idle;
    }
    return host;
}

} // namespace

namespace ps2 {

void pad_set_state(int port, const PadState& state)
{
    if (port < 0 || port > 1) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    const uint16_t taps = g_pads[port].target_taps | state.target_taps;
    g_pads[port] = state;
    g_pads[port].target_taps = port == 0 && state.connected && !g_swapped ? taps : 0;
}

} // namespace ps2

// Local co-op (port/game/coop.cpp): while player 2 has the game's menu open, the menu (which
// reads port 1) gets player 2's controller, and port 2 gets player 1's.
extern "C" void imoq_pad_swap(int on)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_swapped == (on != 0)) {
        return;
    }
    g_swapped = on != 0;
    g_pads[0].target_taps = 0;
    for (int port = 0; port < 2; port++) {
        const ps2::PadState& pad = g_pads[g_swapped ? 1 - port : port];
        g_held[port] = pad.connected ? pad.buttons : 0;
    }
}

int scePadInit(int)
{
    return 1;
}

int scePadEnd(void)
{
    return 1;
}

int scePadPortOpen(int port, int slot, u_long128*)
{
    return port >= 0 && port < 2 && slot == 0 ? 1 : 0;
}

int scePadPortClose(int, int)
{
    return 1;
}


namespace {
uint16_t g_press;          // buttons the game's screens press for the mouse (PC_PadPress), wire order
int g_press_at = -10;      // the swap frame they were pressed in
unsigned int g_press_fixed_at = 0; // fixed tick when pressed, so CC_TH_FIXED threads also see it
} // namespace

// A screen's mouse click or right-click as the pad's button (port/include/pc_input.h): `bits` in the
// game's order (ccPad: the wire's two bytes swapped), held through the next two frames (and at least
// one fixed tick), so every thread reading the pad sees it pressed, as a real press.
extern "C" void PC_PadPress(unsigned int bits)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_press = static_cast<uint16_t>(((bits & 0xff) << 8) | ((bits >> 8) & 0xff));
    g_press_at = gSwapCount.load();
    g_press_fixed_at = PC_FixedTickCount();
}

// Whether PC_PadPress's last press is still down, or was let go too lately for the game to have seen
// it up: a press now would run into it and be no new one.
extern "C" int PC_PadPressing(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return gSwapCount.load() <= g_press_at + 3 || PC_FixedTickCount() - static_cast<unsigned int>(PC_FixedTicks()) <= g_press_fixed_at + 1;
}

// The player's own pad on port 1 (not PC_PadPress's presses), for a button kept down
// (port/game/auto_attack.cpp), bits as PC_PadPress takes them. PC_PadDown: whether any is down.
// PC_PadSwallow: reported released until it's let go, so PC_PadPress can press it again and the end
// of its use is no press either; 1 when that's new.
namespace {
uint16_t port1_buttons() // (g_mutex held)
{
    return g_swapped ? g_pads[1].buttons : pad1(g_pads[0]).buttons;
}

uint16_t wire(unsigned int bits)
{
    return static_cast<uint16_t>(((bits & 0xff) << 8) | ((bits >> 8) & 0xff));
}
} // namespace

extern "C" int PC_PadDown(unsigned int bits)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return (port1_buttons() & wire(bits)) != 0;
}

extern "C" unsigned PC_TargetButtons()
{
    return wire(g_player_input.target_buttons);
}

bool PC_FreeCamera()
{
    return g_player_input.free_camera;
}

bool PC_StickZoom()
{
    return g_player_input.stick_zoom;
}

extern "C" int PC_PadSwallow(unsigned int bits)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    const uint16_t fresh = static_cast<uint16_t>(port1_buttons() & wire(bits) & ~g_held[0]);
    g_held[0] |= fresh;
    return fresh != 0;
}

// Fills the 32-byte DMA buffer the same way the pad driver does for an analog controller.
int scePadRead(int port, int slot, unsigned char* rdata)
{
    std::memset(rdata, 0, 32);
    if (port < 0 || port > 1 || slot != 0) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    const int src = g_swapped ? 1 - port : port;
    ps2::PadState pad = src == 0 ? pad1(g_pads[0]) : g_pads[src];
    if (port == 0) {
        pad.buttons |= pad.target_taps;
        pad.target_buttons |= pad.target_taps;
        g_pads[0].target_taps = 0;
        g_player_input = g_swapped ? ps2::PadState{} : pad;
        g_player_input.target_buttons &= pad.buttons & ~g_held[0];
    }
    if (port == 0 && g_test_ly >= 0) { // (PC_TestHoldStick: a test holds the left stick)
        pad.connected = true;
        pad.lx = 128;
        pad.ly = static_cast<unsigned char>(g_test_ly);
    }
    if (!pad.connected) {
        return 0;
    }
    g_held[port] &= pad.buttons;
    uint16_t pressed = static_cast<uint16_t>(pad.buttons & ~g_held[port]);
    // Held through the first frame that carries a tick after the press.
    if (port == 0 && gSwapCount.load() > g_press_at
        && (gSwapCount.load() <= g_press_at + 2
            || PC_FixedTickCount() - static_cast<unsigned int>(PC_FixedTicks()) <= g_press_fixed_at)) {
        pressed |= g_press;
    }
    uint16_t buttons = static_cast<uint16_t>(~pressed); // active-low on the wire
    rdata[0] = 0;    // success
    rdata[1] = 0x73; // DualShock, analog mode, 3 halfwords of payload
    rdata[2] = static_cast<unsigned char>(buttons & 0xff);
    rdata[3] = static_cast<unsigned char>(buttons >> 8);
    rdata[4] = pad.rx;
    rdata[5] = pad.ry;
    rdata[6] = pad.lx;
    rdata[7] = pad.ly;
    return 32;
}

int scePadGetState(int port, int slot)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (port < 0 || port > 1 || slot != 0) {
        return 0; // scePadStateDiscon
    }
    const int src = g_swapped ? 1 - port : port;
    if (src != 0 && !g_pads[src].connected) { // (pad 1 is always connected: pad1())
        return 0; // scePadStateDiscon
    }
    return kPadStateStable;
}

int scePadGetReqState(int, int)
{
    return kPadReqComplete;
}

int scePadInfoMode(int port, int slot, int term, int offs)
{
    if (scePadGetState(port, slot) != kPadStateStable) {
        return 0;
    }
    switch (term) {
    case 1: // InfoModeCurID
        return 7; // analog
    case 2: // InfoModeCurExID
        return 7;
    case 3: // InfoModeCurExOffs
        return 1;
    case 4: // InfoModeIdTable
        if (offs == -1) {
            return 2;
        }
        return offs == 0 ? 4 : offs == 1 ? 7 : 0;
    default:
        return 0;
    }
}

int scePadSetMainMode(int, int, int, int)
{
    return 1;
}

int scePadInfoAct(int, int, int, int)
{
    return 0; // no rumble motors yet
}

int scePadSetActAlign(int, int, const unsigned char*)
{
    return 1;
}

int scePadSetActDirect(int, int, const unsigned char*)
{
    return 1;
}

int scePadInfoPressMode(int, int)
{
    return 0;
}

int scePadEnterPressMode(int, int)
{
    return 0;
}

int scePadSetWarningLevel(int)
{
    return 0;
}

namespace {
std::mutex g_mouse_mutex;
float g_mouse[3]; // yaw, pitch, zoom not yet taken
} // namespace

namespace ps2 {

void mouse_add(float yaw, float pitch, float zoom)
{
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    g_mouse[0] += yaw;
    g_mouse[1] += pitch;
    g_mouse[2] += zoom;
}

} // namespace ps2

// game/src/source/camera.cpp (through port/game/mouse_camera.cpp): the mouse's camera turn, tilt
// and zoom since the last call.
namespace {
int g_mouse_resets; // (under g_mouse_mutex)
} // namespace

namespace ps2 {
void mouse_reset_press()
{
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    g_mouse_resets++;
}
} // namespace ps2

// port/game/mouse_camera.cpp: the mouse camera's resets pressed since the last call.
extern "C" int imoq_mouse_reset_take()
{
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    int n = g_mouse_resets;
    g_mouse_resets = 0;
    return n;
}

extern "C" void imoq_mouse_take(float* yaw, float* pitch, float* zoom)
{
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    *yaw = g_mouse[0];
    *pitch = g_mouse[1];
    *zoom = g_mouse[2];
    g_mouse[0] = g_mouse[1] = g_mouse[2] = 0.0f;
}

// Tests (debug_tools.cpp IMOQ_TEST_DOOR): pad 1's left stick held at ly (0: full up, the camera's
// forward), whatever the host's; -1 lets go.
extern "C" void PC_TestHoldStick(int ly)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_test_ly = ly;
}
