// Platform backend: window, presentation, input. Implementations live in
// host_sdl.cpp (default) and host_headless.cpp (CI and automated tests).
#pragma once

#include <cstdint>
#include <string>

namespace host {

struct Options {
    std::string title = "IMOQ";
    int scale = 2;
    bool fullscreen = false;
};

bool init(const Options& options);
void shutdown();

// Processes OS events and pushes controller state to ps2::pad_set_state.
// Returns false when the user closed the window.
bool pump_events();

// Shows one frame of RGBA8 pixels (A8B8G8R8 in memory order R, G, B, A).
void present(const uint32_t* pixels, int width, int height);

// Platform name for logs.
const char* name();

} // namespace host
