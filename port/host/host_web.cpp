// Web backend (the browser build: docs/web.md). The page (port/web/index.html) and the game share the
// wasm memory: the page writes the keys it holds as pad state, which pump_events() passes on. The
// canvas belongs to port/web/boot.js's worker (the runtime's main thread), which draws each animation
// frame: with WebGPU (stage 3), the game's scene records (port/web/wgpu_renderer.cpp, through
// imoq_web_render_tick); without it, the software frames present() publishes here, copied to a 2D
// canvas. No messages, no waiting on either side.
#include "host/config_file.h"
#include "host/host.h"

#include "host/settings.h"
#include "ps2/audio.h"
#include "ps2/movie.h"
#include "ps2/pointer.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/ui_state_host.h"
#include "render/scene_capture.h"
#ifdef IMOQ_WEBGPU
#include "web/wgpu_renderer.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#include "web/web_overlay.h"
#endif
#endif

#include <emscripten/emscripten.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace {

constexpr int kMaxPixels = 1024 * 1024;
constexpr uint32_t kAudioFrames = 16384; // the sound ring (a power of two): about a third of a second
constexpr uint32_t kAudioAhead = 3072; // how far the game's sound is mixed ahead of the speakers (64 ms)
constexpr uint32_t kEvents = 256; // the mouse ring (a power of two)

// Sound for the page's AudioWorklet (port/web/audio_worklet.js), which reads it on the audio thread:
// this host mixes ahead into it (audio_feed) while the page says the worklet plays.
struct AudioRing {
    std::atomic<uint32_t> write; // frames written, ever (wraps)
    std::atomic<uint32_t> read; // frames played, ever: written by the worklet
    uint32_t capacity; // frames (kAudioFrames)
    std::atomic<uint32_t> playing; // written by the page: 1 while its worklet pulls the ring
    float samples[kAudioFrames * 2]; // interleaved stereo, -1..1
};

// The mouse over the canvas, from the page (index.html's mouse handlers): taken by pump_events.
// Each event is 4 words: kind, then by kind (x and y are fractions of the canvas, as floats):
// 1 move x y; 2 button down (0 left, 1 middle, 2 right) x y; 3 button up; 4 wheel (1 down, -1 up);
// 5 look: dx dy in CSS pixels while the right button is held.
struct EventRing {
    std::atomic<uint32_t> write; // written by the page
    std::atomic<uint32_t> read;
    uint32_t capacity; // events (kEvents)
    uint32_t pad;
    uint32_t events[kEvents][4];
};

// The layout port/web/index.html and boot.js read (word offsets there): keep the three in step.
struct WebShared {
    std::atomic<uint32_t> frame_seq; // 0: bumped once a frame is complete; its low bit names the buffer
    uint32_t width; // 1: of the newest frame
    uint32_t height; // 2
    std::atomic<uint32_t> buttons; // 3: written by the page: PS2 pad bits (ps2::PadButton), 1 = held
    std::atomic<uint32_t> sticks; // 4: written by the page: lx | ly << 8 | rx << 16 | ry << 24
    uint32_t pixels_offset; // 5: byte offset of pixels[0] from this struct
    uint32_t pixels_stride; // 6: bytes from one buffer to the next
    std::atomic<float> pixels_aspect; // 7: the newest frame's shape (a movie's own, or the game's)
    std::atomic<uint32_t> fixed_aspect; // 8: the game's picture keeps 4:3 now (WebGPU: its records)
    uint32_t audio_offset; // 9: byte offset of audio from this struct
    uint32_t events_offset; // 10: byte offset of events from this struct
    std::atomic<uint32_t> game_frames; // 11: the game's frames shown, ever (the page's speed reading)
    uint32_t busy_offset; // 12: byte offset of busy from this struct
    std::atomic<uint32_t> buttons2; // 13: as buttons, port 2's (--coop: the page's second gamepad)
    std::atomic<uint32_t> sticks2; // 14: as sticks, port 2's
    uint32_t coop; // 15: the game runs with --coop (or imoq.ini's coop): the page feeds port 2
    std::atomic<uint32_t> keys_taken; // 16: a text box (UI mods) or the game's name entry has the keys: the page's pad leaves them
    AudioRing audio;
    EventRing events;
    // A long job's status (main.cpp's busy: building the game data), shown on the page: bumped
    // after each new text; empty when none runs.
    struct {
        std::atomic<uint32_t> seq;
        char text[508];
    } busy;
    alignas(16) uint32_t pixels[2][kMaxPixels]; // RGBA8 (R first in memory), as present() gets it
};

WebShared g_shared;

std::atomic<bool> g_gpu { false }; // (the WebGPU renderer draws: set before main() starts)
std::atomic<uint32_t> g_canvas_w { 0 }, g_canvas_h { 0 }; // (the canvas on the page, device pixels)
std::atomic<float> g_pixel_ratio { 1.0f }; // (the page's device pixels a CSS pixel: the overlay's size)
bool g_ui = false; // (UI mods' ImGui: with the WebGPU renderer, which draws it)

// Mixes the game's sound ahead into the ring while the page plays it (a thread of its own, as SDL's
// audio callback is natively). Without a player (no AudioContext yet, or the page muted) the output
// is off, so streams don't wait for one.
void audio_feed()
{
    AudioRing& ring = g_shared.audio;
    std::vector<float> mix(1024 * 2);
    bool active = false;
    for (;;) {
        const bool on = ring.playing.load(std::memory_order_acquire) != 0;
        if (on != active) {
            active = on;
            ps2::audio::set_output_active(on);
            ps2_log("[audio] %s", on ? "playing in the browser" : "not playing");
        }
        if (!on) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }
        const uint32_t w = ring.write.load(std::memory_order_relaxed);
        const uint32_t queued = w - ring.read.load(std::memory_order_acquire);
        if (queued >= kAudioAhead) {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            continue;
        }
        const uint32_t n = std::min<uint32_t>(kAudioAhead - queued, 1024);
        ps2::audio::render(mix.data(), static_cast<int>(n));
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t j = ((w + i) & (kAudioFrames - 1)) * 2;
            ring.samples[j] = mix[i * 2];
            ring.samples[j + 1] = mix[i * 2 + 1];
        }
        ring.write.store(w + n, std::memory_order_release);
    }
}

// A point on the canvas (fractions) on the game's picture (fractions), as the renderer placed it.
bool canvas_to_picture(float cx, float cy, float* x, float* y)
{
    float r[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
#ifdef IMOQ_WEBGPU
    if (g_gpu.load(std::memory_order_relaxed)) {
        wgr::last_picture_rect(r);
    } else
#endif
    {
        // (boot.js letterboxes the software frames to their shape: as there)
        const float cw = static_cast<float>(g_canvas_w.load()), ch = static_cast<float>(g_canvas_h.load());
        const float pa = g_shared.pixels_aspect.load(std::memory_order_relaxed);
        if (cw > 0 && ch > 0 && pa > 0) {
            const float ca = cw / ch;
            if (ca > pa) {
                r[2] = pa / ca;
                r[0] = 0.5f * (1.0f - r[2]);
            } else {
                r[3] = ca / pa;
                r[1] = 0.5f * (1.0f - r[3]);
            }
        }
    }
    if (r[2] <= 0.0f || r[3] <= 0.0f) {
        return false;
    }
    *x = (cx - r[0]) / r[2];
    *y = (cy - r[1]) / r[3];
    return *x >= 0.0f && *x <= 1.0f && *y >= 0.0f && *y <= 1.0f;
}

// The page's mouse events, as host/input.cpp takes SDL's: the game's own screens (ps2::pointer),
// and the camera (the right button held turns it, the wheel moves it nearer or farther, the middle
// button resets it).
void take_mouse_events()
{
    constexpr float kLookPerPixel = 24.0f, kZoomPerNotch = 120.0f; // (input.cpp's)
    EventRing& ring = g_shared.events;
    const uint32_t w = ring.write.load(std::memory_order_acquire);
    uint32_t r = ring.read.load(std::memory_order_relaxed);
    if (w - r > kEvents) {
        r = w - kEvents; // (fell behind: the oldest were overwritten)
    }
    for (; r != w; r++) {
        const uint32_t* e = ring.events[r & (kEvents - 1)];
        float a, b, x, y;
        std::memcpy(&a, &e[1], 4);
        std::memcpy(&b, &e[2], 4);
#ifdef IMOQ_UI_MODS
        // UI mods' windows have the pointer while it's over one (as input.cpp: WantCaptureMouse);
        // keys and typed text go to them, the hotkeys, and the game's name entry (web_overlay.cpp).
        if (g_ui) {
            const float cw = static_cast<float>(g_canvas_w.load(std::memory_order_relaxed));
            const float ch = static_cast<float>(g_canvas_h.load(std::memory_order_relaxed));
            switch (e[0]) {
            case 1:
                webui::mouse_move(a * cw, b * ch);
                break;
            case 2: {
                float px, py;
                std::memcpy(&px, &e[2], 4);
                std::memcpy(&py, &e[3], 4);
                webui::mouse_move(px * cw, py * ch);
                webui::mouse_button(static_cast<int>(e[1]), true);
                break;
            }
            case 3:
                webui::mouse_button(static_cast<int>(e[1]), false);
                break;
            case 4:
                webui::wheel(static_cast<int32_t>(e[1]) > 0 ? 1.0f : -1.0f);
                break;
            case 6:
            case 7:
                webui::key(static_cast<int>(e[1]), static_cast<int>(e[2]), e[0] == 6, e[3] != 0);
                continue;
            case 8:
                webui::text(e[1]);
                continue;
            default:
                break;
            }
            if (e[0] != 3 && e[0] != 5 && webui::wants_mouse()) {
                continue; // (a release still reaches the game: one it saw pressed)
            }
        }
#endif
        switch (e[0]) {
        case 1:
            if (canvas_to_picture(a, b, &x, &y)) {
                ps2::pointer::move(x, y);
            }
            break;
        case 2:
            std::memcpy(&a, &e[2], 4);
            std::memcpy(&b, &e[3], 4);
            if (e[1] == 1) {
                ps2::mouse_reset_press();
            } else if (canvas_to_picture(a, b, &x, &y)) {
                if (e[1] == 0) {
                    ps2::pointer::click(x, y);
                } else if (e[1] == 2) {
                    ps2::pointer::back();
                }
            }
            break;
        case 3:
            if (e[1] == 0) {
                ps2::pointer::release();
            }
            break;
        case 4: {
            const int dir = static_cast<int32_t>(e[1]) > 0 ? 1 : -1;
            ps2::pointer::wheel(dir);
            ps2::mouse_add(0.0f, 0.0f, dir * kZoomPerNotch); // (down: farther)
            break;
        }
        case 5:
            ps2::mouse_add(-a * kLookPerPixel, b * kLookPerPixel, 0.0f);
            break;
        default:
            break;
        }
    }
    ring.read.store(r, std::memory_order_release);
}

// The picture's shape, as host_sdl.cpp's present().
float picture_aspect(int height)
{
    if (double ma = ps2::movie::aspect(); ma > 0.0) return static_cast<float>(ma);
    if (height > 0 && ps2::widescreen_now()) return ps2::active_aspect();
    return 4.0f / 3.0f;
}

} // namespace

// The page finds the struct through this (port/web/boot.js asks once the runtime is up).
extern "C" EMSCRIPTEN_KEEPALIVE void* imoq_web_shared()
{
    g_shared.pixels_offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shared.pixels[0]) - reinterpret_cast<uintptr_t>(&g_shared));
    g_shared.pixels_stride = static_cast<uint32_t>(sizeof(g_shared.pixels[0]));
    g_shared.audio_offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shared.audio) - reinterpret_cast<uintptr_t>(&g_shared));
    g_shared.events_offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shared.events) - reinterpret_cast<uintptr_t>(&g_shared));
    g_shared.busy_offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shared.busy) - reinterpret_cast<uintptr_t>(&g_shared));
    g_shared.audio.capacity = kAudioFrames;
    g_shared.events.capacity = kEvents;
    return &g_shared;
}

// boot.js, on the runtime's main thread once the runtime is up (before main() starts), when it has
// a WebGPU device: the renderer. Returns 1 when it draws (else the 2D canvas shows software frames).
extern "C" EMSCRIPTEN_KEEPALIVE int imoq_web_gpu_init(int canvas_bgra, int unclipped_depth)
{
#ifdef IMOQ_WEBGPU
    g_gpu.store(wgr::init(canvas_bgra != 0, unclipped_depth != 0));
#else
    (void)canvas_bgra;
    (void)unclipped_depth;
    ps2_log("[host] built without the WebGPU renderer (no slangc)");
#endif
    return g_gpu.load() ? 1 : 0;
}

// boot.js, at the start and when the page's canvas changes size (device pixels): the game's view
// follows its shape (free aspect: 4:3 up to 4:1, as the native window's), as host_sdl.cpp's window.
extern "C" EMSCRIPTEN_KEEPALIVE void imoq_web_canvas_size(int w, int h, int pixel_ratio_milli)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    if (pixel_ratio_milli > 0) {
        g_pixel_ratio.store(pixel_ratio_milli / 1000.0f);
    }
    g_canvas_w.store(static_cast<uint32_t>(w));
    g_canvas_h.store(static_cast<uint32_t>(h));
    ps2::set_window_aspect(static_cast<float>(w) / static_cast<float>(h));
}

// boot.js, each animation frame: a frame into the canvas. The game's records, or the pictures
// present() is handed (movies) while they keep coming.
extern "C" EMSCRIPTEN_KEEPALIVE void imoq_web_render_tick(int canvas_w, int canvas_h)
{
#ifdef IMOQ_WEBGPU
    static uint32_t seen_seq = 0;
    static std::chrono::steady_clock::time_point pixels_at {};
    const auto now = std::chrono::steady_clock::now();
    const uint32_t seq = g_shared.frame_seq.load(std::memory_order_acquire);
    if (seq != seen_seq) {
        seen_seq = seq;
        pixels_at = now;
    }
    const bool pixels = seq != 0 && now - pixels_at < std::chrono::milliseconds(250);
    wgr::frame(static_cast<uint32_t>(std::max(0, canvas_w)), static_cast<uint32_t>(std::max(0, canvas_h)),
        g_shared.fixed_aspect.load(std::memory_order_relaxed) != 0,
        pixels ? g_shared.pixels[seq & 1] : nullptr, static_cast<int>(g_shared.width), static_cast<int>(g_shared.height),
        g_shared.pixels_aspect.load(std::memory_order_relaxed));
#else
    (void)canvas_w;
    (void)canvas_h;
#endif
}

namespace host {

bool init(const Options&)
{
    settings::load();
    g_shared.sticks.store(0x7F7F7F7Fu); // (centred as input.cpp's stick_byte: 127)
    g_shared.sticks2.store(0x7F7F7F7Fu);
    g_shared.coop = ps2::coop() ? 1u : 0u;
    g_shared.pixels_aspect.store(4.0f / 3.0f);
    if (g_gpu.load()) {
        render::set_vk_active(true); // (the game makes scene records, and no software frames)
        ps2_log("[host] drawing with WebGPU");
#ifdef IMOQ_UI_MODS
        webui::init();
        g_ui = true;
#endif
    }
    if (const char* env = std::getenv("IMOQ_AUDIO"); !env || std::strcmp(env, "0") != 0) {
        std::thread(audio_feed).detach();
    }
    return true;
}

void shutdown()
{
}

// UI mods' frame, on the game's thread with the frame it drew (as the native overlay's).
static void ui_frame()
{
#ifdef IMOQ_UI_MODS
    if (g_ui) {
        webui::frame(g_canvas_w.load(std::memory_order_relaxed), g_canvas_h.load(std::memory_order_relaxed), g_pixel_ratio.load(std::memory_order_relaxed));
        g_shared.keys_taken.store(webui::typing() ? 1u : 0u, std::memory_order_relaxed);
    }
#endif
}

static ps2::PadState page_pad(const std::atomic<uint32_t>& buttons, const std::atomic<uint32_t>& sticks_word)
{
    ps2::PadState pad;
    pad.connected = true;
    pad.buttons = static_cast<uint16_t>(buttons.load(std::memory_order_relaxed));
    const uint32_t sticks = sticks_word.load(std::memory_order_relaxed);
    pad.lx = static_cast<uint8_t>(sticks);
    pad.ly = static_cast<uint8_t>(sticks >> 8);
    pad.rx = static_cast<uint8_t>(sticks >> 16);
    pad.ry = static_cast<uint8_t>(sticks >> 24);
    return pad;
}

bool pump_events()
{
    ps2::PadState pad1 = page_pad(g_shared.buttons, g_shared.sticks);
#ifdef IMOQ_UI_MODS
    // A UI mod draws the game's open menu itself (menu.replace): the pad moves through its windows,
    // not the hidden menu, but for Cancel, which closes it; a replaced tutorial waiting for OK or
    // Action gets that button's press (as input.cpp's update).
    static uint16_t last1, passing;
    if (g_ui && ui_mods::menu_takes_pad()) {
        uint16_t cancel = ui_mods::cancel_button();
        if (cancel && (pad1.buttons & cancel) && !(last1 & cancel)) {
            ps2::menu_close_request();
        }
        uint16_t pass = ui_mods::tutorial_button() & ~cancel;
        uint16_t choose = ui_mods::tutorial_choose_button() & ~cancel;
        if (choose && (pad1.buttons & choose) && !(last1 & choose)) {
            ui_mods::tutorial_choose();
        }
        passing = (passing | (pad1.buttons & ~last1 & pass)) & pad1.buttons;
        last1 = pad1.buttons;
        pad1.buttons = passing;
        pad1.lx = pad1.ly = pad1.rx = pad1.ry = 0x80;
    } else {
        last1 = pad1.buttons;
        passing = 0;
    }
#endif
    ps2::pad_set_state(0, pad1);
    if (ps2::coop()) {
        // (as input.cpp: port 2 for the party member port/game/coop.cpp hands to it)
        ps2::pad_set_state(1, page_pad(g_shared.buttons2, g_shared.sticks2));
    }
    if (config::restart_requested()) {
        return false; // (PC Settings' Restart now: main.cpp asks the page to start the game again)
    }
    take_mouse_events();
    return true;
}

void present(const uint32_t* pixels, int width, int height)
{
    if (!pixels || width <= 0 || height <= 0 || width * height > kMaxPixels) {
        return;
    }
    // Into the buffer the page isn't showing (the one after the newest), then published.
    const uint32_t seq = g_shared.frame_seq.load(std::memory_order_relaxed) + 1;
    std::memcpy(g_shared.pixels[seq & 1], pixels, static_cast<size_t>(width) * height * 4);
    g_shared.width = static_cast<uint32_t>(width);
    g_shared.height = static_cast<uint32_t>(height);
    g_shared.pixels_aspect.store(picture_aspect(height), std::memory_order_relaxed);
    g_shared.frame_seq.store(seq, std::memory_order_release);
    g_shared.game_frames.fetch_add(1, std::memory_order_relaxed);
    ui_frame();
}

namespace {
std::string g_busy_title, g_busy_shown;

void publish_busy(const std::string& text)
{
    if (text == g_busy_shown) {
        return;
    }
    g_busy_shown = text;
    const size_t n = std::min(text.size(), sizeof(g_shared.busy.text) - 1);
    std::memcpy(g_shared.busy.text, text.data(), n);
    g_shared.busy.text[n] = 0;
    g_shared.busy.seq.fetch_add(1, std::memory_order_release);
}
} // namespace

void set_busy(const std::string& title)
{
    g_busy_title = title;
    publish_busy(title);
}

void present_status()
{
    if (g_busy_title.empty()) {
        return;
    }
    const std::string what = ps2::status_get();
    publish_busy(what.empty() ? g_busy_title : g_busy_title + ": " + what);
}

std::vector<std::string> ask_disc_images(const std::vector<std::string>&, const std::string&)
{
    return {};
}

void show_error(const std::string& title, const std::string& message)
{
    ps2_log("[host] %s: %s", title.c_str(), message.c_str());
}

void set_title(const std::string&)
{
}

bool present_display()
{
    if (!g_gpu.load(std::memory_order_relaxed)) {
        return false; // (frames are read as pixels: present)
    }
    // (the records are drawn by boot.js's worker each animation frame: imoq_web_render_tick)
    g_shared.fixed_aspect.store(ps2::fixed_aspect_now() ? 1u : 0u, std::memory_order_relaxed);
    g_shared.game_frames.fetch_add(1, std::memory_order_relaxed);
    ui_frame();
    return true;
}

bool present_deterministic()
{
    return false;
}

void present_until(std::chrono::steady_clock::time_point deadline)
{
    std::this_thread::sleep_until(deadline);
}

bool picture_point(float, float, float*, float*)
{
    return false;
}

void test_mouse(float, float, bool)
{
}

void test_key(const char*, bool)
{
}

bool picture_window_rect(float*, float*, float*, float*)
{
    return false;
}

float display_hz()
{
    return 60.0f;
}

const char* name()
{
    return "web";
}

} // namespace host
