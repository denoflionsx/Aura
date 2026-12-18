// What the host layer (port/host, port/main.cpp) needs from the PS2 replacement.
#pragma once

#include "ps2/cdvd.h"
#include "ps2/gs.h"
#include "ps2/kernel.h"
#include "ps2/memory.h"

#include <cstdint>
#include <string>

namespace ps2 {

// One display refresh: advances the GS field, posts the VBLANK interrupts and wakes sceGsSyncV
// (after the handlers). wake_timers: a deterministic run's field (kernel_post_vblank).
void vblank(bool wake_timers = false);

// Runs a source-chain DMA from guest address `tadr` on `channel` (1 = VIF1, 2 = GIF).
// Returns the last tag's low word and the guest address just past its data (MADR).
struct DmaChainEnd {
    uint32_t tag_lo = 0;
    uint32_t madr = 0;
};
DmaChainEnd dma_run_chain(int channel, uint32_t tadr, bool tte, bool tie);

// Chains the game starts through the channel registers (its per-frame display list) run on
// a DMA thread, overlapping the EE as the DMAC, VU1 and GS do on the PS2. Code that
// touches the GS or VU1 directly from the EE first waits here for that work to finish
// (a no-op on the DMA thread itself, e.g. inside a DMA interrupt handler).
void dma_wait_idle(const char* why = "?");
// The DMA thread's host handle (pthread_t), once it exists (profiling).
bool dma_host_thread(unsigned long* out);
// Logs how long the EE waited in dma_wait_idle, by caller (debugging).
void dma_dump_waits();
// Total time the EE has waited for the DMA thread (ms).
double dma_wait_ms();

// The IPU's input: up to `max` bytes the game's DMA channel 4 (to IPU) chain delivers, as the
// DMAC would feed the IPU FIFO. Follows the tags (CNT, NEXT, REF, REFE, END) and keeps
// CHCR/MADR/QWC/TADR as the hardware leaves them; STR clears when the chain ends. Returns
// the bytes copied (0: the channel is stopped or has nothing more).
size_t ipu_dma_pull(uint8_t* dst, size_t max);

// Widescreen / free-aspect display options: enabled by default (host/settings.h).
bool widescreen();
void movie_playing(bool on);
bool movie_active();
// Whether the active screen expands beyond 4:3 right now (false for TOPPAGE, DESKTOP, movies,
// Book of Ryu, Staff Roll; true for 3D gameplay, menus, cutscenes, and SimplePlayStream).
bool widescreen_now();
// True when the active game screen requires fixed 4:3 framing (shows Ambient Mode or black bars).
bool fixed_aspect_now();
// Live window aspect ratio updated by host_sdl on resize (drives Free Aspect mode).
void set_window_aspect(float aspect);
float active_aspect();

// Local co-op (--coop, IMOQ_COOP): the host feeds pad port 2 from a second gamepad (or the
// only gamepad, leaving the keyboard to port 1), and that pad drives a party member.
bool coop();

// A dedicated server (--server, IMOQ_SERVER; docs/server.md): nothing is drawn or shown. GIF
// and VIF1 transfers are dropped (dma.cpp, gs::gif_path) and the display isn't read out.
bool server_mode();

// Windows scheduling hints (port/ps2/host_tune.cpp): for the process at start-up, and for a
// thread that paces the game (the DMA and GS parse threads). No-ops elsewhere.
void host_tune_process();
void host_tune_pacing_thread();

// Fills the data the game links from its executable (VU0 init list, fonts) from the disc.
// Needs cdvd_open() first.
bool load_executable_assets();

// Controller state pushed by the host each frame.
// Buttons use the PS2 bit layout, active-high (1 = pressed); libpad inverts on read.
enum PadButton : uint16_t {
    PAD_SELECT = 1 << 0,
    PAD_L3 = 1 << 1,
    PAD_R3 = 1 << 2,
    PAD_START = 1 << 3,
    PAD_UP = 1 << 4,
    PAD_RIGHT = 1 << 5,
    PAD_DOWN = 1 << 6,
    PAD_LEFT = 1 << 7,
    PAD_L2 = 1 << 8,
    PAD_R2 = 1 << 9,
    PAD_L1 = 1 << 10,
    PAD_R1 = 1 << 11,
    PAD_TRIANGLE = 1 << 12,
    PAD_CIRCLE = 1 << 13,
    PAD_CROSS = 1 << 14,
    PAD_SQUARE = 1 << 15,
};

struct PadState {
    bool connected = false;
    uint16_t buttons = 0;
    // Analog sticks, 0x00..0xff with 0x80 centered: right X/Y, left X/Y.
    uint8_t rx = 0x80, ry = 0x80, lx = 0x80, ly = 0x80;
};

void pad_set_state(int port, const PadState& state);

// Mouse look: camera turn and tilt (the game's angle units, 65536 a turn) and distance, added up
// until the camera (game/src/source/camera.cpp, through port/game/mouse_camera.cpp) takes them.
void mouse_add(float yaw, float pitch, float zoom);
// The mouse camera's reset (the middle button, issue #10): a press, taken by the game
// (port/game/mouse_camera.cpp) as its camera reset button.
void mouse_reset_press();

// Debug save anywhere (F5): request_debug_save() from any thread; the next buffer swap
// (on the game thread) writes the live save data to memory card slot 12.
void request_debug_save();

// The card folder the game keeps its saves in: the Super-ROM's one folder for all four volumes
// (game/src/source/mcard.cpp, mcDirName[kUnifiedSaveDirIndex]), its system file of the same name.
inline constexpr const char* kSaveDir = "BASLUS-20564DOTHACK";
// A slot's save file there (dhdataNN): ccSaveData then ccSaveDataEx, in the PS2's layout.
inline constexpr int kSaveSlotFileSize = 0x8530 + 0x854;

// The game's saves from a PCSX2 memory card (.ps2), a .psu export or a folder into the card
// folder (what's there moved aside first), and out as a .psu (memcard_files.cpp). 0 on success.
int import_saves(const std::string& from);
int export_saves(const std::string& to);
void debug_save_poll();

} // namespace ps2
