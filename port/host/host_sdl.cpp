// SDL3 backend: window + streaming texture, keyboard and gamepad input, audio output.
#include "host/host.h"

#include "host/debug_overlay.h"
#include "host/input.h"

#include "ps2/audio.h"
#include "ps2/ps2.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace host {

namespace {

SDL_Window* g_window;
SDL_Renderer* g_renderer;
SDL_Texture* g_texture;
int g_tex_w;
int g_tex_h;
SDL_AudioStream* g_audio;
std::string g_title;       // as given (set_title)
std::string g_title_shown;

// The window title, when it changes.
void update_title()
{
    std::string t = g_title;
    if (t != g_title_shown) {
        g_title_shown = t;
        SDL_SetWindowTitle(g_window, t.c_str());
    }
}

// SDL asks for more output: mix it from the sound emulation.
void SDLCALL audio_callback(void*, SDL_AudioStream* stream, int additional, int)
{
    static std::vector<float> buffer;
    int frames = additional / static_cast<int>(2 * sizeof(float));
    if (frames <= 0) {
        return;
    }
    buffer.resize(static_cast<size_t>(frames) * 2);
    ps2::audio::render(buffer.data(), frames);
    SDL_PutAudioStreamData(stream, buffer.data(), frames * static_cast<int>(2 * sizeof(float)));
}

// IMOQ_AUDIO=0 runs silent.
void open_audio()
{
    const char* env = std::getenv("IMOQ_AUDIO");
    if (env && std::strcmp(env, "0") == 0) {
        return;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("audio unavailable: %s", SDL_GetError());
        return;
    }
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    SDL_AudioSpec spec { SDL_AUDIO_F32, 2, ps2::audio::kRate };
    g_audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, nullptr);
    if (!g_audio) {
        SDL_Log("SDL_OpenAudioDeviceStream failed: %s", SDL_GetError());
        return;
    }
    ps2::audio::set_output_active(true);
    SDL_ResumeAudioStreamDevice(g_audio);
    const char* driver = SDL_GetCurrentAudioDriver();
    if (driver && (std::strcmp(driver, "dummy") == 0 || std::strcmp(driver, "disk") == 0)) {
        // SDL built without a real backend (Linux: none of PulseAudio, PipeWire, ALSA found then)
        SDL_Log("audio: SDL's %s driver plays nothing; the build's SDL has no sound backend (docs/building.md)", driver);
    }
    else {
        SDL_Log("audio: %s", driver ? driver : "?");
    }
}

} // namespace

bool init(const Options& options)
{
    // The window's icon: the executable's (CMakeLists.txt: IMOQ_ICON_ISO), on Windows.
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (options.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
    int width = ps2::widescreen() ? 796 : 640; // 16:9 or the PS2's 4:3 over 448 lines
    g_title = g_title_shown = options.title;
    if (!SDL_CreateWindowAndRenderer(options.title.c_str(), width * options.scale, 448 * options.scale, flags, &g_window, &g_renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return false;
    }
    SDL_SetRenderVSync(g_renderer, 0); // the EE loop paces frames itself
    overlay::init(g_window, g_renderer);
    input::init();
    open_audio();
    return true;
}

void shutdown()
{
    if (g_audio) {
        ps2::audio::set_output_active(false);
        SDL_DestroyAudioStream(g_audio);
        g_audio = nullptr;
    }
    input::shutdown();
    overlay::shutdown();
    if (g_texture) {
        SDL_DestroyTexture(g_texture);
    }
    if (g_renderer) {
        SDL_DestroyRenderer(g_renderer);
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
    }
    SDL_Quit();
}

bool pump_events()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        overlay::event(e);
        input::event(e);
        if (e.type == SDL_EVENT_QUIT) {
            return false;
        }
    }
    input::update();
    return true;
}

void present(const uint32_t* pixels, int width, int height)
{
    update_title();
    if (!g_texture || width != g_tex_w || height != g_tex_h) {
        if (g_texture) {
            SDL_DestroyTexture(g_texture);
        }
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        // Widescreen, or an image beyond 640x448 (paraLLEl-GS high-resolution scanout), is scaled
        // by a non-integer factor: nearest sampling would double some columns and not others
        // (uneven text), so it is filtered then.
        bool filter = ps2::widescreen() || width > 640 || height > 448;
        SDL_SetTextureScaleMode(g_texture, filter ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        g_tex_w = width;
        g_tex_h = height;
    }
    // 16:9 with the widescreen option (the game renders a wider view), 4:3 otherwise and
    // while a movie plays: letterboxed in the window, centred, as SDL's logical presentation
    // would place it. Placed here rather than by that presentation, so the renderer stays in
    // window pixels for the overlay: SDL_RenderPresent paints the letterbox's bars over
    // whatever is drawn in them while a logical presentation is on, which cut off the overlay's
    // windows near the edges once the window was wider than the picture (maximized).
    int want_w = ps2::widescreen_now() ? 796 : 640;
    int out_w = 0, out_h = 0;
    SDL_GetRenderOutputSize(g_renderer, &out_w, &out_h);
    SDL_FRect dst = { 0.0f, 0.0f, (float)out_w, (float)out_h };
    if (out_w > 0 && out_h > 0) {
        if ((float)out_w / (float)out_h > (float)want_w / 448.0f) { // wider: bars at the sides
            dst.h = (float)out_h;
            dst.w = std::floor((float)want_w * (float)out_h / 448.0f);
        }
        else { // taller: bars above and below
            dst.w = (float)out_w;
            dst.h = std::floor(448.0f * (float)out_w / (float)want_w);
        }
        dst.x = ((float)out_w - dst.w) / 2.0f;
        dst.y = ((float)out_h - dst.h) / 2.0f;
    }
    SDL_UpdateTexture(g_texture, nullptr, pixels, width * 4);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, &dst);
    overlay::frame();
    // Debugging: IMOQ_SCREENSHOT=N saves presented frame N (the overlay included) as
    // screenshot<N>.bmp, and IMOQ_SCREENSHOT_EVERY=K every K frames after it.
    static long frame = 0, shot = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT");
        return e && *e ? std::atol(e) : -1L;
    }();
    static long every = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT_EVERY");
        return e && *e ? std::atol(e) : 0L;
    }();
    if (shot >= 0 && frame >= shot && (frame == shot || (every > 0 && (frame - shot) % every == 0))) {
        if (SDL_Surface* s = SDL_RenderReadPixels(g_renderer, nullptr)) {
            std::string path = "screenshot" + std::to_string(frame) + ".bmp";
            SDL_SaveBMP(s, path.c_str());
            SDL_DestroySurface(s);
        }
    }
    frame++;
    SDL_RenderPresent(g_renderer);
}

void set_title(const std::string& title)
{
    g_title = title; // shown by the next present (update_title)
}

const char* name()
{
    return "sdl3";
}

} // namespace host
