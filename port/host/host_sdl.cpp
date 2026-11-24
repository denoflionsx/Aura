// SDL3 host backend: DPI-aware window, Native Vulkan renderer (default) or opt-in legacy
// SDL_Renderer / paraLLEl-GS / builtin backends, input, and audio output.
#include "host/host.h"

#include "host/debug_overlay.h"
#include "host/input.h"
#include "host/settings.h"

#include "ps2/audio.h"
#include "ps2/clock.h"
#include "ps2/gs_gpu.h"
#include "ps2/movie.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "render/scene_capture.h"
#ifdef IMOQ_VULKAN
#include "vk/vk_renderer.h"
#endif

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

extern "C" int g_swap_count; // port/ps2/libgraph.cpp (game frames / buffer swaps)

namespace host {

namespace {

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
SDL_Texture* g_texture = nullptr;
int g_tex_w = 0;
int g_tex_h = 0;
#ifdef IMOQ_VULKAN
std::unique_ptr<vk::Renderer> g_vk;
#endif
SDL_AudioStream* g_audio = nullptr;
std::string g_title;
std::string g_title_shown;
long g_frame = 0;
bool g_in_status = false;
float g_display_hz = 60.0f;
std::chrono::steady_clock::time_point g_last_present;

void update_title()
{
    if (g_title != g_title_shown && g_window) {
        g_title_shown = g_title;
        SDL_SetWindowTitle(g_window, g_title.c_str());
    }
}

void update_window_aspect()
{
    if (!g_window) return;
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    if (pw > 0 && ph > 0) {
        ps2::set_window_aspect(static_cast<float>(pw) / static_cast<float>(ph));
    }
}

void update_display_rate()
{
    static std::chrono::steady_clock::time_point checked;
    auto now = std::chrono::steady_clock::now();
    if (now - checked < std::chrono::seconds(1)) return;
    checked = now;
    float hz = 60.0f;
    if (g_window) {
        if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window))) {
            if (m->refresh_rate > 1.0f) hz = m->refresh_rate;
        }
    }
    g_display_hz = hz;
}

void SDLCALL audio_callback(void*, SDL_AudioStream* stream, int additional, int)
{
    static std::vector<float> buffer;
    int frames = additional / static_cast<int>(2 * sizeof(float));
    if (frames <= 0) return;
    buffer.resize(static_cast<size_t>(frames) * 2);
    ps2::audio::render(buffer.data(), frames);
    SDL_PutAudioStreamData(stream, buffer.data(), frames * static_cast<int>(2 * sizeof(float)));
}

void open_audio()
{
    const char* env = std::getenv("IMOQ_AUDIO");
    if (env && std::strcmp(env, "0") == 0) return;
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
}

bool want_vulkan_backend()
{
#ifdef IMOQ_VULKAN
    if (ps2::deterministic()) {
        return false; // Deterministic tests use pixel readback
    }
    const char* env = std::getenv("IMOQ_GS_BACKEND");
    if (!env || !*env || std::strcmp(env, "vulkan") == 0) {
        return true; // Native Vulkan is the default!
    }
    return false;
#else
    return false;
#endif
}

SDL_FRect picture_rect(int out_w, int out_h)
{
    float want_aspect = ps2::active_aspect();
    if (double a = ps2::movie::aspect(); a > 0.0) {
        want_aspect = static_cast<float>(a);
    }
    SDL_FRect dst = { 0.0f, 0.0f, static_cast<float>(out_w), static_cast<float>(out_h) };
    if (out_w > 0 && out_h > 0) {
        float win_aspect = static_cast<float>(out_w) / static_cast<float>(out_h);
        if (win_aspect > want_aspect) {
            dst.h = static_cast<float>(out_h);
            dst.w = std::floor(dst.h * want_aspect);
        }
        else {
            dst.w = static_cast<float>(out_w);
            dst.h = std::floor(dst.w / want_aspect);
        }
        dst.x = (static_cast<float>(out_w) - dst.w) * 0.5f;
        dst.y = (static_cast<float>(out_h) - dst.h) * 0.5f;
    }
    return dst;
}

bool screenshot_due(long& out_id)
{
    if (g_in_status) {
        return false;
    }
    static const long shot = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT");
        return e && *e ? std::atol(e) : -1L;
    }();
    static const long every = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT_EVERY");
        return e && *e ? std::atol(e) : 0L;
    }();
    static const bool by_swaps = [] {
        if (const char* e = std::getenv("IMOQ_SCREENSHOT_SWAPS"); e && *e) {
            return *e != '0';
        }
        if (const char* e = std::getenv("IMOQ_INPUT_SWAPS"); e && *e) {
            return *e != '0';
        }
        return false;
    }();
    if (shot < 0) {
        return false;
    }
    if (!by_swaps) {
        if (g_frame >= shot && (g_frame == shot || (every > 0 && (g_frame - shot) % every == 0))) {
            out_id = g_frame;
            return true;
        }
        return false;
    }
    static long next_shot = shot;
    long cur = static_cast<long>(*(volatile int*)&g_swap_count);
    if (cur >= next_shot) {
        out_id = cur;
        if (every > 0) {
            long steps = (cur - next_shot) / every + 1;
            next_shot += steps * every;
        }
        else {
            next_shot = LONG_MAX;
        }
        return true;
    }
    return false;
}

} // namespace

bool init(const Options& options)
{
    settings::load();

    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    bool use_vk = want_vulkan_backend();
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    if (use_vk) flags |= SDL_WINDOW_VULKAN;

    // Default logical size: 1280x720 for widescreen (or classic 4:3 scaled)
    int win_w = ps2::widescreen() ? 1280 : (640 * std::max(1, options.scale));
    int win_h = ps2::widescreen() ? 720 : (448 * std::max(1, options.scale));
    if (options.scale > 2) {
        win_w = (ps2::widescreen() ? 796 : 640) * options.scale;
        win_h = 448 * options.scale;
    }

    g_title = g_title_shown = options.title;
    g_window = SDL_CreateWindow(options.title.c_str(), win_w, win_h, flags);
    if (!g_window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }

    update_window_aspect();

#ifdef IMOQ_VULKAN
    if (use_vk) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
        g_vk = std::make_unique<vk::Renderer>();
        if (g_vk->init(g_window, static_cast<uint32_t>(std::max(1, pw)), static_cast<uint32_t>(std::max(1, ph)))) {
            render::set_vk_active(true);
            overlay::init_vulkan(g_window, g_vk.get());
            ps2_log("[host] presenting through Native Vulkan Renderer");
        }
        else {
            ps2_log("[host] Native Vulkan init failed; falling back to SDL Renderer");
            g_vk.reset();
            render::set_vk_active(false);
        }
    }
#endif

    if (!render::vk_active()) {
        g_renderer = SDL_CreateRenderer(g_window, nullptr);
        if (!g_renderer) {
            SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
            return false;
        }
        SDL_SetRenderVSync(g_renderer, 0);
        overlay::init(g_window, g_renderer);
    }

    input::init();
    open_audio();
    // --gpu-scale auto (the default with a window): the GPU renderer at the multiple of the PS2's
    // 448 lines nearest the window's height in pixels (the desktop's, fullscreen), 1 to 4: 1080p 2,
    // 1440p 3, 2160p 4. Read once, when the renderer starts with the game (a window resized later
    // keeps it).
    {
        const char* e = std::getenv("IMOQ_GPU_SCALE");
        if (!e || !*e || std::strcmp(e, "auto") == 0) {
            int h = 0;
            if (options.fullscreen) {
                if (const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(g_window))) {
                    h = static_cast<int>(dm->h * (dm->pixel_density > 0.0f ? dm->pixel_density : 1.0f));
                }
            }
            else {
                int w = 0;
                SDL_GetWindowSizeInPixels(g_window, &w, &h);
            }
            int scale = std::clamp(static_cast<int>(std::lround(h / 448.0)), 1, 4);
            std::string v = std::to_string(scale);
#ifdef _WIN32
            _putenv_s("IMOQ_GPU_SCALE", v.c_str());
#else
            setenv("IMOQ_GPU_SCALE", v.c_str(), 1);
#endif
            ps2_log("[host] the GPU renderer's scale: %dx (the %s %d pixels high)", scale, options.fullscreen ? "screen" : "window", h);
        }
    }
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
#ifdef IMOQ_VULKAN
    if (g_vk) {
        render::set_vk_active(false);
        g_vk->shutdown();
        g_vk.reset();
    }
#endif
    if (g_texture) {
        SDL_DestroyTexture(g_texture);
        g_texture = nullptr;
    }
    if (g_renderer) {
        SDL_DestroyRenderer(g_renderer);
        g_renderer = nullptr;
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
        g_window = nullptr;
    }
    SDL_Quit();
}

bool pump_events()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_RESIZED) {
            update_window_aspect();
#ifdef IMOQ_VULKAN
            if (g_vk) g_vk->on_resize();
#endif
        }
        else if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
            overlay::on_dpi_changed();
        }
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
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
        if (pw <= 0 || ph <= 0) {
            g_frame++;
            return;
        }
        overlay::frame();
        float aspect = 4.0f / 3.0f;
        if (double ma = ps2::movie::aspect(); ma > 0.0) {
            aspect = static_cast<float>(ma);
        }
        else if (height > 0) {
            aspect = ps2::widescreen_now() ? ps2::active_aspect() : (4.0f / 3.0f);
        }
        long shot_id = 0;
        if (screenshot_due(shot_id)) {
            g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
        }
        g_vk->present_rgba(pixels, width, height, static_cast<uint32_t>(pw), static_cast<uint32_t>(ph),
            aspect, ps2::fixed_aspect_now() || ps2::movie_active(),
            [](VkCommandBuffer cmd) { overlay::render_vulkan(cmd); });
        g_frame++;
        return;
    }
#endif
    if (!g_renderer) return;
    if (!g_texture || width != g_tex_w || height != g_tex_h) {
        if (g_texture) SDL_DestroyTexture(g_texture);
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_LINEAR);
        g_tex_w = width;
        g_tex_h = height;
    }
    int out_w = 0, out_h = 0;
    SDL_GetRenderOutputSize(g_renderer, &out_w, &out_h);
    SDL_FRect dst = picture_rect(out_w, out_h);
    SDL_UpdateTexture(g_texture, nullptr, pixels, width * 4);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, &dst);
    overlay::frame();
    long shot_id = 0;
    if (screenshot_due(shot_id)) {
        if (SDL_Surface* s = SDL_RenderReadPixels(g_renderer, nullptr)) {
            std::string path = "screenshot" + std::to_string(shot_id) + ".bmp";
            SDL_SaveBMP(s, path.c_str());
            SDL_DestroySurface(s);
        }
    }
    g_frame++;
    SDL_RenderPresent(g_renderer);
}

bool present_display()
{
#ifdef IMOQ_VULKAN
    if (!g_vk || !g_vk->valid()) {
        return false;
    }
    update_display_rate();
    update_title();
    g_last_present = std::chrono::steady_clock::now();

    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    if (pw <= 0 || ph <= 0) {
        return true; // Minimized: skip rendering cleanly without leaking
    }

    render::FramePair pair = render::acquire_frame_pair();
    if (!pair.curr) {
        return false; // No Vulkan RenderFrame published yet (let fallback show initial screen)
    }

    // Compute smooth interpolation fraction between prev -> curr game tick
    float alpha = 1.0f;
    RenderSettings s = settings::get();
    if (s.interpolation && pair.prev && pair.curr_time > pair.prev_time) {
        double tick_sec = std::chrono::duration<double>(pair.curr_time - pair.prev_time).count();
        tick_sec = std::clamp(tick_sec, 1.0 / 65.0, 1.0 / 15.0);
        double elapsed = std::chrono::duration<double>(g_last_present - pair.curr_time).count();
        alpha = static_cast<float>(std::clamp(elapsed / tick_sec, 0.0, 1.0));
    }

    overlay::frame();
    long shot_id = 0;
    if (screenshot_due(shot_id)) {
        g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
    }
    bool ok = g_vk->render_scene(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph),
        pair, alpha, ps2::fixed_aspect_now(), 4.0f / 3.0f,
        [](VkCommandBuffer cmd) { overlay::render_vulkan(cmd); });
    if (ok) {
        g_frame++;
    }
    return true;
#else
    return false;
#endif
}

void present_until(std::chrono::steady_clock::time_point deadline)
{
#ifdef IMOQ_VULKAN
    if (!g_vk || !g_vk->valid() || ps2::movie_active()) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    RenderSettings s = settings::get();
    if (!s.interpolation) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    float target_hz = g_display_hz;
    if (s.fps_cap > 0) {
        target_hz = std::min(target_hz, static_cast<float>(s.fps_cap));
    }
    if (target_hz < 62.0f) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    const auto period = std::chrono::nanoseconds(static_cast<int64_t>(1e9 / target_hz));
    for (;;) {
        auto at = g_last_present + period;
        if (at + std::chrono::microseconds(600) >= deadline) {
            break;
        }
        std::this_thread::sleep_until(at);
        SDL_PumpEvents();
        present_display();
    }
#endif
    std::this_thread::sleep_until(deadline);
}

void set_title(const std::string& title)
{
    g_title = title;
}

void set_busy(const std::string& title)
{
    overlay::set_busy(title);
}

void show_error(const std::string& title, const std::string& message)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), g_window);
}

void present_status()
{
    static const std::vector<uint32_t> black(640 * 448, 0xFF000000u);
    long frame = g_frame;
    g_in_status = true;
    present(black.data(), 640, 448);
    g_in_status = false;
    g_frame = frame;
}

bool picture_point(float wx, float wy, float* x, float* y)
{
    int w = 0, h = 0, pw = 0, ph = 0;
    if (!g_window || !SDL_GetWindowSize(g_window, &w, &h) || !SDL_GetWindowSizeInPixels(g_window, &pw, &ph) || w <= 0 || h <= 0) {
        return false;
    }
    SDL_FRect dst = picture_rect(pw, ph);
    if (dst.w <= 0.0f || dst.h <= 0.0f) {
        return false;
    }
    *x = (wx * (float)pw / (float)w - dst.x) / dst.w;
    *y = (wy * (float)ph / (float)h - dst.y) / dst.h;
    return *x >= 0.0f && *x <= 1.0f && *y >= 0.0f && *y <= 1.0f;
}

const char* name()
{
#ifdef IMOQ_VULKAN
    return (g_vk && g_vk->valid()) ? "sdl3+vulkan" : "sdl3";
#else
    return "sdl3";
#endif
}

} // namespace host
