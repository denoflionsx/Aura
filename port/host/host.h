// Platform backend: window, presentation, input. Implementations live in
// host_sdl.cpp (default) and host_headless.cpp (CI and automated tests).
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace host {

struct Options {
    std::string title = "Aura"; // until set_title (main.cpp: "Aura - " and the game's name, once the disc is read)
    int scale = 2;
    bool fullscreen = false;
};

inline std::pair<int, int> Window_Size(int scale, bool wide)
{
    if (wide && scale == 2) {
        return { 1280, 720 };
    }
    return { (wide ? 796 : 640) * scale, 448 * scale };
}

bool init(const Options& options);
void shutdown();
// The window in front of the others, as far as the system lets it. Any thread.
void to_front();

// Processes OS events and pushes controller state to ps2::pad_set_state.
// Returns false when the user closed the window.
bool pump_events();

// Shows one frame of RGBA8 pixels (A8B8G8R8 in memory order R, G, B, A).
void present(const uint32_t* pixels, int width, int height);

// Shows the GPU renderer's newest displayed frame straight from its texture (the window
// presented through its device, port/ps2/gs_gpu.h). False when the host doesn't present that
// way or no frame is composed yet: the caller reads pixels (gs::read_display) instead.
bool present_display();

// Deterministic mode (--deterministic): render the active Vulkan scene synchronously and dump
// frame<N>.ppm when IMOQ_DUMP_FRAME matches. Returns false to fall back to gs::read_display.
bool present_deterministic();

// Waits until `deadline` (the next field), presenting again at the display's refresh meanwhile when
// interpolated frames are drawn for a display faster than 60 Hz (milestone 4); else just waits.
void present_until(std::chrono::steady_clock::time_point deadline);

// Full screen: Alt+Enter and Aura Settings' Display page switch it now, and imoq.ini keeps it
// (fullscreen) for the next start. The window changes on the main thread's next pump_events.
// (A browser's page has its own Full screen button: these do nothing there.)
bool fullscreen();
void set_fullscreen(bool on);

// The window's title (main.cpp: the game's name, port/games.cpp, and online which copy it is).
void set_title(const std::string& title);

// A long job is running (title non-empty): the window shows a status box with the title and what
// the job is doing now (ps2::status_get), until set_busy(""). Drawn by the next present.
void set_busy(const std::string& title);
// Shows the status box over a black screen, without counting as a frame (screenshot and dump
// numbering stays the game's). Headless: nothing.
void present_status();
// An error the player has to see before the game closes: a message box over the window (headless:
// the log only).
void show_error(const std::string& title, const std::string& message);
// Choose one complete set in volume order. Optional imports accept multiple sets or cancel.
std::vector<std::string> ask_disc_images(const std::vector<std::string>& tried, const std::string& why, bool optional = false);

// Where a window point (SDL window coordinates) falls on the game's picture, in fractions of it
// (0..1 across and down); false off the picture or without a window.
bool picture_point(float wx, float wy, float* x, float* y);
// The game's picture in window coordinates (where ImGui draws); false without a window.
bool picture_window_rect(float* x, float* y, float* w, float* h);

// Automated runs (IMOQ_INPUT's uiclick=): the window's left button down (or up) at a point of the
// picture (fractions), as SDL events, so the overlay's ImGui sees a click. Headless: nothing.
void test_mouse(float x, float y, bool down);
// ... and uitype=: letters typed (UTF-8), as an SDL event. Headless: nothing.
void test_text(const std::string& text);
// ... and key=NAME: a key (as SDL names it: "P", "F7") down or up, as an SDL event. Headless: nothing.
uint16_t test_pad(uint16_t buttons); // IMOQ_INPUT's pad buttons past the overlay: what's left for the game
void test_key(const char* name, bool down);

// Current display refresh rate in Hz (60.0f headless or unknown).
float display_hz();

// Platform name for logs.
const char* name();

void sign_in_joining(); // the desktop's The World page waits for a join it didn't start (desktop_world.cpp)

} // namespace host
