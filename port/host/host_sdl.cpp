// SDL3 host backend: DPI-aware window, Native Vulkan renderer (default) or legacy SDL_Renderer, input, and audio.
#include "include/pc_frames.h"
#include "include/pc_loc.h"
#include "host/config_file.h"
#if __has_include("host/updater.h") // (the online branch's: updates from inside the game)
#include "host/updater.h"
#define IMOQ_HOST_UPDATER 1
#endif
#include "host/host.h"
#include "host/overlay_online.h"

#include "host/debug_overlay.h"
#include <imgui.h>
#include "host/input.h"
#include "host/touch.h"
#include "host/software_keyboard.h"
#include "host/settings.h"
#include "net/online.h"
#include "host/ui_mods.h"
#include "ps2/audio.h"
#ifndef _WIN32
#include "host/aura_icon.inc" // (tools/make_aura_icon.py: the Aura mark)
#endif
#include "ps2/clock.h"
#include "ps2/movie.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"
#include "ps2/zip.h"
#include "render/scene_capture.h"
#ifdef IMOQ_VULKAN
#include "vk/vk_renderer.h"
#endif

#include <SDL3/SDL.h>
#ifdef IMOQ_HAVE_ASSETS
#include "assets/iso.h"
#endif

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>


namespace host {

namespace {

SDL_Window* g_window = nullptr;
// Full screen as asked (Alt+Enter, the Display page), and whether pump_events still has to switch
// the window to it (SDL's window calls belong on the main thread; the desktop's rows run elsewhere).
std::atomic<bool> g_fullscreen { false };
std::atomic<bool> g_fullscreen_due { false };

// The first start's setup screen (ask_disc_image): the path being chosen, one the file dialog or a
// drop gave (taken by the screen's next frame), and how it ended.
std::mutex g_setup_mutex;
bool g_setup_active = false;
std::vector<std::string> g_setup_given; // (g_setup_mutex)
int g_setup_slot = -1;                     // (g_setup_mutex: the row whose Choose button opened the dialog)
char g_setup_paths[4][1024];
std::map<std::string, std::vector<std::string>> gSetupQueued;
std::string g_setup_why;
int g_setup_result = 0;
bool g_setup_optional = false;
bool g_setup_ready = false;
SDL_Renderer* g_renderer = nullptr;
SDL_Texture* g_texture = nullptr;
int g_tex_w = 0, g_tex_h = 0;
#ifdef IMOQ_VULKAN
std::unique_ptr<vk::Renderer> g_vk;
#endif
SDL_AudioStream* g_audio = nullptr;
std::string g_title, g_title_shown;
long g_frame = 0;
bool g_in_status = false;
float g_display_hz = 60.0f;
std::chrono::steady_clock::time_point g_next_present;
std::chrono::nanoseconds g_present_dur { std::chrono::milliseconds(1) };

// The window title, when it changes; online, it says who leads a party (the labels only say who
// started the session).
void update_title()
{
    if (!g_window) {
        return;
    }
    std::string t = g_title;
    if (online::started()) {
        online::Party p = online::party();
        if (p.in) {
            t += p.leading ? TR("host.party_leader", " - party leader") : TR("host.party_member", " - party member");
        }
    }
    if (t != g_title_shown) {
        g_title_shown = t;
        SDL_SetWindowTitle(g_window, t.c_str());
    }
}

void update_window_aspect()
{
    int pw = 0, ph = 0;
    if (g_window && SDL_GetWindowSizeInPixels(g_window, &pw, &ph) && pw > 0 && ph > 0)
        ps2::set_window_aspect(static_cast<float>(pw) / ph);
}

void update_display_rate()
{
    static std::chrono::steady_clock::time_point checked;
    auto now = std::chrono::steady_clock::now();
    if (now - checked < std::chrono::seconds(1)) return;
    checked = now;
    g_display_hz = 60.0f;
    if (g_window) {
        if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window)); m && m->refresh_rate > 1.0f)
            g_display_hz = m->refresh_rate;
    }
}

void SDLCALL audio_callback(void*, SDL_AudioStream* stream, int additional, int)
{
    static std::vector<float> buf;
    int frames = additional / static_cast<int>(2 * sizeof(float));
    if (frames <= 0) return;
    buf.resize(static_cast<size_t>(frames) * 2);
    ps2::audio::render(buf.data(), frames);
    SDL_PutAudioStreamData(stream, buf.data(), frames * static_cast<int>(2 * sizeof(float)));
}

void open_audio()
{
    if (const char* env = std::getenv("IMOQ_AUDIO"); env && std::strcmp(env, "0") == 0) return;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { SDL_Log("audio unavailable: %s", SDL_GetError()); return; }
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    SDL_AudioSpec spec { SDL_AUDIO_F32, 2, ps2::audio::kRate };
    g_audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, nullptr);
    if (!g_audio) { SDL_Log("SDL_OpenAudioDeviceStream failed: %s", SDL_GetError()); return; }
    ps2::audio::set_output_active(true);
    SDL_ResumeAudioStreamDevice(g_audio);
}

bool want_vulkan_backend()
{
#ifdef IMOQ_VULKAN
    const char* env = std::getenv("IMOQ_GS_BACKEND");
    return !env || !*env || std::strcmp(env, "vulkan") == 0 || std::strcmp(env, "gpu") == 0;
#else
    return false;
#endif
}

bool dump_frame_due(long frame)
{
    const char* want = std::getenv("IMOQ_DUMP_FRAME");
    if (!want || !*want) return false;
    long first = std::atol(want);
    const char* every_env = std::getenv("IMOQ_DUMP_EVERY");
    long every = (every_env && *every_env) ? std::atol(every_env) : 0L;
    return frame == first || (every > 0 && frame > first && (frame - first) % every == 0);
}

void write_ppm(long frame, const uint32_t* pixels, int width, int height)
{
    std::string path = "frame" + std::to_string(frame) + ".ppm";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < width * height; i++) {
        uint32_t p = pixels[i];
        unsigned char rgb[3] = { static_cast<unsigned char>(p), static_cast<unsigned char>(p >> 8), static_cast<unsigned char>(p >> 16) };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    std::fprintf(stderr, "[host] wrote %s\n", path.c_str());
}

SDL_FRect picture_rect(int out_w, int out_h)
{
    float want = ps2::active_aspect();
    if (double a = ps2::movie::aspect(); a > 0.0) want = static_cast<float>(a);
    SDL_FRect dst { 0, 0, static_cast<float>(out_w), static_cast<float>(out_h) };
    if (out_w > 0 && out_h > 0) {
        if (static_cast<float>(out_w) / out_h > want) dst.w = std::floor(dst.h * want);
        else dst.h = std::floor(dst.w / want);
        dst.x = (out_w - dst.w) * 0.5f;
        dst.y = (out_h - dst.h) * 0.5f;
    }
    return dst;
}

std::atomic<int> g_test_shots { 0 }; // PC_TestShots

bool screenshot_due(long& out_id)
{
    if (g_in_status) return false;
    if (g_test_shots.load() > 0) { // (a test's run of shots: every rendered frame)
        g_test_shots--;
        out_id = g_frame;
        return true;
    }
    static const long shot = [] { const char* e = std::getenv("IMOQ_SCREENSHOT"); return e && *e ? std::atol(e) : -1L; }();
    static const long every = [] { const char* e = std::getenv("IMOQ_SCREENSHOT_EVERY"); return e && *e ? std::atol(e) : 0L; }();
    static const bool by_swaps = [] {
        if (const char* e = std::getenv("IMOQ_SCREENSHOT_SWAPS"); e && *e) return *e != '0';
        if (const char* e = std::getenv("IMOQ_INPUT_SWAPS"); e && *e) return *e != '0';
        return false;
    }();
    if (shot < 0) return false;
    if (!by_swaps) {
        if (g_frame >= shot && (g_frame == shot || (every > 0 && (g_frame - shot) % every == 0))) { out_id = g_frame; return true; }
        return false;
    }
    static long next_shot = shot;
    long cur = static_cast<long>(gSwapCount.load());
    if (cur < next_shot) return false;
    out_id = cur;
    next_shot = (every > 0) ? (next_shot + ((cur - next_shot) / every + 1) * every) : LONG_MAX;
    return true;
}

} // namespace

// The desktop's "Open the ... folder" (host::config): the system's file manager.
bool open_folder_url(const std::string& path)
{
#ifdef IMOQ_ANDROID_APP
    // Android opens no folders for other apps, and asking from the desktop's rows (the game's own stacks)
    // would end the app: android.h.
    (void)path;
    return false;
#else
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    return SDL_OpenURL(("file://" + std::string(p[0] == '/' ? "" : "/") + p).c_str());
#endif
}

#if defined(__ANDROID__) && defined(IMOQ_VULKAN)
// Sent on this thread, from inside SDL's event pump, which then waits while the app is away.
static bool SDLCALL app_event(void*, SDL_Event* e)
{
    if (e->type == SDL_EVENT_DID_ENTER_BACKGROUND && g_vk) {
        ps2_log("[host] in the background");
        g_vk->release_surface();
    }
    else if (e->type == SDL_EVENT_DID_ENTER_FOREGROUND && g_vk) {
        ps2_log("[host] in front again");
        g_vk->remake_surface(g_window);
    }
    return true;
}
#endif

bool init(const Options& options)
{
    config::set_opener(open_folder_url);
    settings::load();
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); // (fingers: touch.cpp)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); // (Back is a key: Aura's menu)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight"); // (phones: else a resizable window follows the phone into portrait)
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { SDL_Log("SDL_Init failed: %s", SDL_GetError()); return false; }

    bool use_vk = want_vulkan_backend();
    // KMSDRM (a handheld with no desktop, such as dArkOS on an R36S): such GPUs often have OpenGL ES
    // only, but SDL's first GL try finds a desktop GL library by name (libOpenGL.so.0) and asks the
    // driver for a desktop GL config, which it hasn't got: the window fails. OpenGL ES 2 up front.
    if (!use_vk) {
        const char* video = SDL_GetCurrentVideoDriver();
        if (video && std::strcmp(video, "kmsdrm") == 0) {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
            ps2_log("[host] KMSDRM: OpenGL ES 2 for the window");
        }
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
        | (options.fullscreen ? SDL_WINDOW_FULLSCREEN : 0) | (use_vk ? SDL_WINDOW_VULKAN : 0);

    const auto [win_w, win_h] = Window_Size(std::max(1, options.scale), ps2::widescreen());

    g_title = g_title_shown = options.title;
    g_fullscreen = options.fullscreen;
    g_window = SDL_CreateWindow(options.title.c_str(), win_w, win_h, flags);
    if (!g_window) { SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError()); return false; }
#ifndef _WIN32
    // (Windows takes the executable's icon 1, port/host/aura.ico, by the hints above)
    if (SDL_Surface* icon = SDL_CreateSurfaceFrom(kAuraIconSize, kAuraIconSize, SDL_PIXELFORMAT_RGBA32,
            const_cast<unsigned char*>(kAuraIcon), kAuraIconSize * 4)) {
        SDL_SetWindowIcon(g_window, icon);
        SDL_DestroySurface(icon);
    }
#endif
    update_window_aspect();

#ifdef IMOQ_VULKAN
    if (use_vk) {
        int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
        g_vk = std::make_unique<vk::Renderer>();
        if (g_vk->init(g_window, static_cast<uint32_t>(std::max(1, pw)), static_cast<uint32_t>(std::max(1, ph)))) {
            render::set_vk_active(true);
            overlay::init_vulkan(g_window, g_vk.get());
            g_vk->ShaderProgress = overlay::shader_progress;
            ps2_log("[host] presenting through Native Vulkan Renderer");
        } else {
            ps2_log("[host] Native Vulkan init failed; falling back to SDL Renderer");
            g_vk.reset(); render::set_vk_active(false);
        }
    }
#endif
    if (!render::vk_active()) {
        g_renderer = SDL_CreateRenderer(g_window, nullptr);
        if (!g_renderer) { SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError()); return false; }
        SDL_SetRenderVSync(g_renderer, 0);
        overlay::init(g_window, g_renderer);
    }

#if defined(__ANDROID__) && defined(IMOQ_VULKAN)
    SDL_AddEventWatch(app_event, nullptr);
#endif
    touch::init(g_window);
    input::init();
    open_audio();
    if (const char* e = std::getenv("IMOQ_GPU_SCALE"); !e || !*e || std::strcmp(e, "auto") == 0) {
        int w = 0, h = 0;
        if (options.fullscreen) {
            if (const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(g_window)))
                h = static_cast<int>(dm->h * (dm->pixel_density > 0.0f ? dm->pixel_density : 1.0f));
        } else SDL_GetWindowSizeInPixels(g_window, &w, &h);
        std::string v = std::to_string(std::clamp(static_cast<int>(std::lround(h / 448.0)), 1, 4));
#ifdef _WIN32
        _putenv_s("IMOQ_GPU_SCALE", v.c_str());
#else
        setenv("IMOQ_GPU_SCALE", v.c_str(), 1);
#endif
    }
#ifdef IMOQ_HOST_UPDATER
    updater::at_start(); // (the last update's leftovers go; a check in the background, update-check on)
#endif
    return true;
}

void to_front()
{
    SDL_RunOnMainThread([](void*) {
        if (!g_window) {
            return;
        }
        if (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED) {
            SDL_RestoreWindow(g_window);
        }
        SDL_RaiseWindow(g_window);
    }, nullptr, false);
}

void shutdown()
{
    if (g_audio) { ps2::audio::set_output_active(false); SDL_DestroyAudioStream(g_audio); g_audio = nullptr; }
    input::shutdown();
    overlay::shutdown();
#ifdef IMOQ_VULKAN
    if (g_vk) { render::set_vk_active(false); g_vk->shutdown(); g_vk.reset(); }
#endif
    if (g_texture) { SDL_DestroyTexture(g_texture); g_texture = nullptr; }
    if (g_renderer) { SDL_DestroyRenderer(g_renderer); g_renderer = nullptr; }
    if (g_window) { SDL_DestroyWindow(g_window); g_window = nullptr; }
    SDL_Quit();
}

bool fullscreen()
{
    return g_fullscreen.load();
}

void set_fullscreen(bool on)
{
    g_fullscreen = on;
    g_fullscreen_due = true;
    config::set("fullscreen", on ? "true" : ""); // (the next start too)
}

bool pump_events()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        // Alt+Enter: full screen or back. Taken here, before the overlay and the pad: Enter alone is
        // the pad's Start.
        if (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER)
            && (e.key.mod & SDL_KMOD_ALT) && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
            if (!e.key.repeat) {
                set_fullscreen(!g_fullscreen.load());
            }
            continue;
        }
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_RESIZED) {
            update_window_aspect();
#ifdef IMOQ_VULKAN
            if (g_vk) g_vk->on_resize();
#endif
        } else if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
            overlay::on_dpi_changed();
        }
        if (e.type == SDL_EVENT_DROP_FILE && g_setup_active && e.drop.data) {
            std::lock_guard<std::mutex> lock(g_setup_mutex);
            g_setup_given.push_back(e.drop.data); // (a file dropped on the window: a disc image)
        }
        if (SoftwareKeyboard::Event(e) || touch::event(e)) {
            continue;
        }
        overlay::event(e);
        input::event(e);
        if (e.type == SDL_EVENT_QUIT) return false;
    }
    if (g_fullscreen_due.exchange(false) && g_window) {
        const bool on = g_fullscreen.load();
        if (!SDL_SetWindowFullscreen(g_window, on)) {
            ps2_log("[host] full screen %s failed: %s", on ? "on" : "off", SDL_GetError());
        }
    }
    if (config::restart_requested()) return false; // (the desktop's Restart now: main starts the game again)
    if (config::quit_requested()) return false; // (Game > Quit: as the window's close)
    input::update();
    return true;
}

void present(const uint32_t* pixels, int width, int height)
{
    update_title();
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
        if (pw <= 0 || ph <= 0) { g_frame++; return; }
        overlay::frame();
        float aspect = 4.0f / 3.0f;
        if (double ma = ps2::movie::aspect(); ma > 0.0) aspect = static_cast<float>(ma);
        else if (height > 0 && ps2::widescreen_now()) aspect = ps2::active_aspect();
        long shot_id = 0;
        if (screenshot_due(shot_id)) g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
        g_vk->present_rgba(pixels, width, height, static_cast<uint32_t>(pw), static_cast<uint32_t>(ph),
            aspect, ps2::fixed_aspect_now() || ps2::movie_active(), [](VkCommandBuffer c) { overlay::render_vulkan(c); });
        g_frame++;
        return;
    }
#endif
    if (!g_renderer) return;
    if (!g_texture || width != g_tex_w || height != g_tex_h) {
        if (g_texture) SDL_DestroyTexture(g_texture);
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_LINEAR);
        g_tex_w = width; g_tex_h = height;
    }
    int out_w = 0, out_h = 0; SDL_GetRenderOutputSize(g_renderer, &out_w, &out_h);
    SDL_FRect dst = picture_rect(out_w, out_h);
    SDL_UpdateTexture(g_texture, nullptr, pixels, width * 4);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, &dst);
    overlay::frame();
    long shot_id = 0;
    if (screenshot_due(shot_id)) {
        if (SDL_Surface* s = SDL_RenderReadPixels(g_renderer, nullptr)) {
            SDL_SaveBMP(s, ("screenshot" + std::to_string(shot_id) + ".bmp").c_str());
            SDL_DestroySurface(s);
        }
    }
    g_frame++;
    SDL_RenderPresent(g_renderer);
}

#ifdef IMOQ_VULKAN
namespace {

float target_present_hz(const RenderSettings& s)
{
    float cap = s.fps_cap == kMonitorRefreshFps ? g_display_hz : static_cast<float>(s.fps_cap);
    if (!s.interpolation) {
        return std::min(cap, 60.0f);
    }
    return s.vsync ? std::min(g_display_hz, cap) : cap;
}

void advance_present_schedule(std::chrono::steady_clock::time_point now, std::chrono::steady_clock::time_point after, std::chrono::nanoseconds period)
{
    if (g_next_present == std::chrono::steady_clock::time_point{} || now - g_next_present > period) g_next_present = now + period;
    else g_next_present += period;
    if (g_next_present < after) g_next_present = after + period;
}

bool render_vk_frame(const RenderSettings& s, std::chrono::steady_clock::time_point now)
{
    int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    if (pw <= 0 || ph <= 0) return true;

    render::FramePair pair = render::acquire_frame_pair();
    if (!pair.curr) return true;

    float alpha = 1.0f;
    if (!ps2::timestep_dynamic_enabled() && s.interpolation && pair.prev && pair.curr_time > pair.prev_time) {
        double tick = std::clamp(std::chrono::duration<double>(pair.curr_time - pair.prev_time).count(), 1.0 / 65.0, 1.0 / 15.0);
        alpha = static_cast<float>(std::clamp(std::chrono::duration<double>(now - pair.curr_time).count() / tick, 0.0, 1.0));
    }

    overlay::frame();
    long shot_id = 0;
    if (screenshot_due(shot_id)) g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
    const bool hold = render::picture_held() && !overlay::wants_pointer() && !overlay::Controller_Menu();
    if ((hold && g_vk->Keep_Picture(*pair.curr)) ||
        g_vk->render_scene(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph), pair, alpha, ps2::fixed_aspect_now(), 4.0f / 3.0f, overlay::render_vulkan)) {
        g_frame++;
    }
    auto dur = std::min<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - now, std::chrono::milliseconds(16));
    g_present_dur = (dur > g_present_dur) ? dur : (g_present_dur * 7 + dur) / 8;
    return true;
}

} // namespace
#endif

bool present_display()
{
#ifdef IMOQ_VULKAN
    if (!g_vk || !g_vk->valid()) return false;
    update_display_rate();
    update_title();

    RenderSettings s = settings::get();
    float hz = target_present_hz(s);
    auto now = std::chrono::steady_clock::now();
    // (the dynamic timestep: every frame the game draws is presented as it comes, none interpolated)
    if (ps2::timestep_dynamic_enabled() || (hz >= 59.5f && hz <= 60.5f)) {
        g_next_present = {};
        return render_vk_frame(s, now);
    }

    auto period = std::chrono::nanoseconds(static_cast<int64_t>(1e9 / hz));
    if (g_next_present > now + period) g_next_present = now + period;
    auto early_tol = (hz < 59.5f) ? std::chrono::milliseconds(2) : std::chrono::milliseconds(0);
    if (g_next_present != std::chrono::steady_clock::time_point{} && now + early_tol < g_next_present) return true;

    if (!render_vk_frame(s, now)) return false;
    advance_present_schedule(now, std::chrono::steady_clock::now(), period);
    return true;
#else
    return false;
#endif
}

bool present_deterministic()
{
#ifdef IMOQ_VULKAN
    if (!g_vk || !g_vk->valid()) return false;
    update_title();
    render::FramePair pair = render::acquire_frame_pair();
    if (!pair.curr) {
        if (dump_frame_due(g_frame)) {
            static const std::vector<uint32_t> black(640 * 448, 0xFF000000u);
            write_ppm(g_frame, black.data(), 640, 448);
        }
        g_frame++;
        return true;
    }

    int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    long frame_idx = g_frame;
    if (pw > 0 && ph > 0) {
        overlay::frame();
        long shot_id = 0;
        if (screenshot_due(shot_id)) g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
        if (g_vk->render_scene(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph), pair, 1.0f,
                ps2::fixed_aspect_now(), 4.0f / 3.0f, [](VkCommandBuffer c) { overlay::render_vulkan(c); })) {
            if (dump_frame_due(frame_idx)) {
                std::vector<uint32_t> rgba;
                int rw = 0, rh = 0;
                if (g_vk->read_scene_rgba(rgba, rw, rh)) write_ppm(frame_idx, rgba.data(), rw, rh);
            }
            g_frame++;
        }
    } else {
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
    if (g_vk && g_vk->valid() && !ps2::movie_active()) {
        RenderSettings s = settings::get();
        float hz = target_present_hz(s);
        if (hz > 60.5f && g_next_present != std::chrono::steady_clock::time_point{}) {
            auto period = std::chrono::nanoseconds(static_cast<int64_t>(1e9 / hz));
            bool is_fifo = g_vk->swapchain().present_mode() == VK_PRESENT_MODE_FIFO_KHR
                || g_vk->swapchain().present_mode() == VK_PRESENT_MODE_FIFO_RELAXED_KHR;
            std::chrono::nanoseconds min_margin = is_fifo ? std::chrono::milliseconds(3) : std::chrono::milliseconds(2);
            for (;;) {
                auto margin = std::max(min_margin, g_present_dur + std::chrono::milliseconds(1));
                if (g_next_present + margin >= deadline) break;
                std::this_thread::sleep_until(g_next_present);
                SDL_PumpEvents();
                auto now = std::chrono::steady_clock::now();
                if (now + margin >= deadline) break;
                if (!render_vk_frame(s, now)) break;
                advance_present_schedule(now, std::chrono::steady_clock::now(), period);
            }
        }
    }
#endif
    std::this_thread::sleep_until(deadline);
}

void set_title(const std::string& title) { g_title = title; }
void set_busy(const std::string& title) { overlay::set_busy(title); }
void show_error(const std::string& title, const std::string& message) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), g_window); }

// The setup screen's file dialog's answer (SDL3: perhaps on another thread).
void SDLCALL setup_file_chosen(void*, const char* const* files, int)
{
    std::lock_guard<std::mutex> lock(g_setup_mutex);
    for (int i = 0; files && files[i]; i++) {
        g_setup_given.push_back(files[i]);
    }
}

#ifdef IMOQ_ANDROID_APP
constexpr bool kPicker = true; // (files are only chosen: there are no paths to type)
#else
constexpr bool kPicker = false;
#endif

struct SetupDisc {
    int volume;
    std::string region;
};

// A row's path, without the quotes Explorer's "Copy as path" puts around it.
std::string setup_path(int row)
{
    std::string p = g_setup_paths[row];
    const size_t from = p.find_first_not_of(" \t\r\n\""), to = p.find_last_not_of(" \t\r\n\"");
    return from == std::string::npos ? std::string() : p.substr(from, to - from + 1);
}

SetupDisc setup_disc(const std::string& p, bool again = false)
{
    static std::map<std::string, SetupDisc> known;
    auto it = known.find(p);
    if (it != known.end() && !again) {
        return it->second;
    }
    SetupDisc disc { -1, {} };
    bool there = !p.empty();
    if (there && ps2::is_content(p)) { // (some apps' files can only be read from start to end: no use here)
        std::FILE* f = ps2::open_file(std::filesystem::u8path(p), "rb");
        there = f && std::fseek(f, 0, SEEK_END) == 0;
        if (f) {
            std::fclose(f);
        }
    }
    else if (there) {
        std::FILE* f = ps2::open_file(std::filesystem::u8path(p), "rb"); // (long paths too)
        there = f != nullptr;
        if (f) {
            std::fclose(f);
        }
    }
    if (there) {
        disc.volume = 0;
#ifdef IMOQ_HAVE_ASSETS
        assets::IsoImage iso;
        if (iso.open(p)) {
            const std::string boot = iso.boot_file();
            disc = { assets::volume_of_boot_file(boot), assets::region_of_boot_file(boot) };
        }
#endif
    }
    known[p] = disc;
    return disc;
}

// The setup screen, in the Altimit colours (the game's own menus aren't there yet: the
// game data they come from is what this builds).
void draw_setup()
{
    static const char* const kVolumes[4] = { ".hack//INFECTION", ".hack//MUTATION", ".hack//OUTBREAK", ".hack//QUARANTINE" };
    {
        // Files from the dialog or dropped: each to its volume's row (the row whose button opened the
        // dialog when it isn't one of the four, to show why)
        std::lock_guard<std::mutex> lock(g_setup_mutex);
        for (const std::string& f : g_setup_given) {
            int v = setup_disc(f, true).volume;
            int slot = v > 0 ? v - 1 : g_setup_slot;
            if (slot >= 0 && slot < 4) {
                std::snprintf(g_setup_paths[slot], sizeof g_setup_paths[slot], "%s", f.c_str());
            }
        }
        g_setup_given.clear();
    }
    auto rgb = [](unsigned v, float a = 1.0f) { return ImVec4(((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f, a); };
    ImGui::PushStyleColor(ImGuiCol_WindowBg, rgb(0x2A1206, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, rgb(0xCC6633));
    ImGui::PushStyleColor(ImGuiCol_Text, rgb(0xE8D5B8));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, rgb(0xCC9966));
    ImGui::PushStyleColor(ImGuiCol_Button, rgb(0x993300));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgb(0xCC6633));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgb(0xFF9900));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, rgb(0x3D1A08));
    ImGui::PushStyleColor(ImGuiCol_NavCursor, rgb(0xFF9900));
    ImGui::PushStyleColor(ImGuiCol_Separator, rgb(0xCC9966));
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x * 0.7f, 0), ImGuiCond_Always);
    ImGui::Begin("##setup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(rgb(0xFF9900), "%s", g_setup_optional ? "ADD LANGUAGES" : "WELCOME TO THE WORLD");
    ImGui::Separator();
    ImGui::TextWrapped("Choose one disc per volume, all from the same region (US, PAL, JP or KR).");
    ImGui::TextWrapped("%s", g_setup_optional ? "Import game text and artwork from other regions. Your base.zip stays unchanged."
        : "Aura builds the game data and imports this region's languages. You can add more later in Game > Language.");
    if (kPicker) {
        ImGui::TextWrapped("Choose them one by one, or all at once from any of the buttons. Keep Aura open while it builds.");
    }
    ImGui::Spacing();
    if (!g_setup_why.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, rgb(0xFF9900));
        ImGui::TextWrapped("%s", g_setup_why.c_str());
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
    const char* choose = "Choose...";
    const char* hint = "the disc image's path (or drop the files on this window)";
    bool all = true;
    bool empty = true;
    std::string region;
    for (int i = 0; i < 4; i++) {
        ImGui::PushID(i);
        const ImVec2 row = ImGui::GetCursorPos();
        ImGui::Text("%s", kVolumes[i]);
        if (!kPicker) {
            ImGui::SetNextItemWidth(-ImGui::CalcTextSize(choose).x - ImGui::GetStyle().FramePadding.x * 2.0f - ImGui::GetStyle().ItemSpacing.x);
            ImGui::InputTextWithHint("##iso", hint, g_setup_paths[i], sizeof g_setup_paths[i]);
            ImGui::SameLine();
        }
        // (without the path: the button beside the name and what's below it)
        const ImVec2 below = ImGui::GetCursorPos();
        const float button_x = row.x + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(choose).x - ImGui::GetStyle().FramePadding.x * 2.0f;
        if (kPicker) {
            ImGui::SetCursorPos(ImVec2(button_x, row.y));
        }
        if (ImGui::Button(choose)) {
            static const SDL_DialogFileFilter filters[] = { { "Disc images", "iso;bin;img" }, { "All files", "*" } };
            {
                std::lock_guard<std::mutex> lock(g_setup_mutex);
                g_setup_slot = i;
            }
            // (Android's knows types, not extensions, and few apps give a disc image one: all files)
            SDL_ShowOpenFileDialog(setup_file_chosen, nullptr, g_window, kPicker ? nullptr : filters, kPicker ? 0 : 2, nullptr, true);
        }
        if (kPicker) {
            ImGui::SetCursorPos(below);
        }
        ImGui::PushTextWrapPos(kPicker ? button_x - ImGui::GetStyle().ItemSpacing.x : 0.0f);
        const SetupDisc disc = !setup_path(i).empty() ? setup_disc(setup_path(i)) : SetupDisc { -2, {} };
        if (region.empty()) {
            region = disc.region;
        }
        const int v = disc.volume;
        empty = empty && v == -2;
        all = all && v == i + 1 && region == disc.region;
        if (v == -2) {
            ImGui::TextDisabled("No disc image chosen yet.");
        }
        else if (v == -1) {
            ImGui::TextDisabled("%s", kPicker ? "That file can't be read from there. Copy it to this device's storage first." : "There's no file there.");
        }
        else if (v == 0) {
            ImGui::TextDisabled("That isn't one of the four volumes' disc images.");
        }
        else if (v != i + 1) {
            ImGui::TextDisabled("That's %s's disc image.", kVolumes[v - 1]);
        }
        else if (region != disc.region) {
            ImGui::TextDisabled("Choose a disc from the same region as the other volumes (%s).", region.c_str());
        }
        else {
            ImGui::TextDisabled("Found (%s).", region.c_str());
        }
        ImGui::PopTextWrapPos();
        if (kPicker) {
            ImGui::Spacing();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    if (!gSetupQueued.empty()) {
        std::string regions;
        for (const auto& entry : gSetupQueued) {
            regions += " " + entry.first;
        }
        ImGui::Text("Queued%s", regions.c_str());
        if (all && gSetupQueued.count(region)) {
            ImGui::TextDisabled("This region is already in the list.");
            all = false;
        }
    }
    g_setup_ready = all || (empty && !gSetupQueued.empty());
    ImGui::BeginDisabled(!g_setup_ready);
    if (ImGui::Button(g_setup_optional ? "Import" : "Build the game data")) {
        g_setup_result = 1;
    }
    ImGui::EndDisabled();
    if (g_setup_optional) {
        ImGui::SameLine();
        const bool clear = !all && !empty && !gSetupQueued.empty();
        ImGui::BeginDisabled(!all && !clear);
        if (ImGui::Button(clear ? "Clear selection" : "Add another set")) {
            if (all) {
                gSetupQueued[region] = { setup_path(0), setup_path(1), setup_path(2), setup_path(3) };
            }
            for (auto& path : g_setup_paths) {
                path[0] = 0;
            }
        }
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::Button(g_setup_optional ? "Cancel" : "Quit")) {
        g_setup_result = -1;
    }
    ImGui::End();
    ImGui::PopStyleColor(10);
}

// Shows the setup screen until it's answered (g_setup_result). TRIED: the paths in its rows at first.
void run_setup(const std::string* tried, int count, const std::string& why)
{
    for (int i = 0; i < 4; i++) {
        std::snprintf(g_setup_paths[i], sizeof g_setup_paths[i], "%s", i < count ? tried[i].c_str() : "");
    }
    g_setup_why = why;
    g_setup_result = 0;
    g_setup_active = true;
    overlay::set_modal(draw_setup);
    // Testing: IMOQ_SETUP_TEST=path;path;... answers with those disc images after a moment (each to
    // its volume's row), with a screenshot of the screen (setup-screen.bmp) before it.
    const char* test = std::getenv("IMOQ_SETUP_TEST");
    int frames = 0;
    while (g_setup_result == 0) {
        if (!pump_events()) {
            g_setup_result = -1;
            break;
        }
#ifdef IMOQ_VULKAN
        if (test && (frames == 40 || frames == 100) && g_vk) {
            g_vk->request_screenshot(frames == 40 ? "setup-screen.bmp" : "setup-chosen.bmp");
        }
#endif
        if (test && ++frames == 70) {
            std::string list = test;
            for (size_t at = 0; at <= list.size();) {
                size_t semi = list.find(';', at);
                std::string one = list.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
                const bool quoted = one.size() > 2 && one.front() == '"' && one.back() == '"';
                int v = setup_disc(quoted ? one.substr(1, one.size() - 2) : one).volume; // (typed with its quotes, as pasted)
                if (v >= 1) {
                    std::snprintf(g_setup_paths[v - 1], sizeof g_setup_paths[v - 1], "%s", one.c_str());
                }
                at = semi == std::string::npos ? list.size() + 1 : semi + 1;
            }
        }
        if (test && frames == 110) { // (a moment later: the rows' answers drawn, in a second screenshot)
            g_setup_result = g_setup_ready ? 1 : -1;
        }
        present_status();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    overlay::set_modal(nullptr);
    g_setup_active = false;
}

std::vector<std::string> ask_disc_images(const std::vector<std::string>& tried, const std::string& why, bool optional)
{
    g_setup_optional = optional;
    run_setup(tried.data(), static_cast<int>(tried.size()), why);
    std::vector<std::string> out;
    if (g_setup_result > 0) {
        for (const auto& entry : gSetupQueued) {
            out.insert(out.end(), entry.second.begin(), entry.second.end());
        }
        if (g_setup_paths[0][0]) {
            for (int i = 0; i < 4; i++) {
                out.push_back(setup_path(i));
            }
        }
    }
    gSetupQueued.clear();
    return out;
}

void present_status()
{
    static const std::vector<uint32_t> black(640 * 448, 0xFF000000u);
    long saved = g_frame;
    g_in_status = true;
    present(black.data(), 640, 448);
    g_in_status = false;
    g_frame = saved;
}

bool picture_window_rect(float* x, float* y, float* w, float* h)
{
    int ww = 0, wh = 0, pw = 0, ph = 0;
    if (!g_window || !SDL_GetWindowSize(g_window, &ww, &wh) || !SDL_GetWindowSizeInPixels(g_window, &pw, &ph) || pw <= 0 || ph <= 0) {
        return false;
    }
    SDL_FRect dst = picture_rect(pw, ph);
    float sx = static_cast<float>(ww) / static_cast<float>(pw), sy = static_cast<float>(wh) / static_cast<float>(ph);
    *x = dst.x * sx;
    *y = dst.y * sy;
    *w = dst.w * sx;
    *h = dst.h * sy;
    return true;
}

uint16_t test_pad(uint16_t buttons)
{
    buttons = overlay::online_ui::loot_pad(buttons);
#ifdef IMOQ_UI_MODS
    ps2::PadState pad;
    pad.buttons = buttons;
    ui_mods::Filter_Pad(pad, buttons, false); // (UI mods' shortcuts, as input.cpp gives them the player's)
    buttons = pad.buttons;
#endif
    return buttons;
}

void test_key(const char* name, bool down)
{
    const bool ctrl = std::strncmp(name, "Ctrl-", 5) == 0; // (Ctrl-K: Ctrl held with it)
    name += ctrl ? 5 : 0;
    SDL_Scancode sc = SDL_GetScancodeFromName(name);
    if (sc == SDL_SCANCODE_UNKNOWN) {
        return;
    }
    SDL_Event e {};
    e.key.mod = ctrl ? SDL_KMOD_LCTRL : SDL_KMOD_NONE;
    e.key.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = SDL_GetWindowID(g_window);
    e.key.scancode = sc;
    e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    e.key.down = down;
    SDL_PushEvent(&e);
    // A letter or digit also types its character (text boxes take SDL's text input, not the key).
    if (down && !ctrl && name[0] && !name[1] && std::isalnum(static_cast<unsigned char>(name[0]))) {
        static char chars[128][2];
        int c = std::tolower(static_cast<unsigned char>(name[0]));
        chars[c][0] = static_cast<char>(c);
        SDL_Event t {};
        t.text.type = SDL_EVENT_TEXT_INPUT;
        t.text.windowID = SDL_GetWindowID(g_window);
        t.text.text = chars[c];
        SDL_PushEvent(&t);
    }
}

void test_text(const std::string& text)
{
    static std::string kept; // (the event only points at it)
    kept = text;
    SDL_Event e {};
    e.text.type = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = SDL_GetWindowID(g_window);
    e.text.text = kept.c_str();
    SDL_PushEvent(&e);
}

void test_mouse(float x, float y, bool down)
{
    float rx = 0, ry = 0, rw = 0, rh = 0;
    if (!picture_window_rect(&rx, &ry, &rw, &rh)) {
        return;
    }
    SDL_Event e {};
    e.motion.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(g_window);
    e.motion.x = rx + x * rw;
    e.motion.y = ry + y * rh;
    SDL_PushEvent(&e);
    SDL_Event b {};
    b.button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    b.button.windowID = SDL_GetWindowID(g_window);
    b.button.button = SDL_BUTTON_LEFT;
    b.button.down = down;
    b.button.clicks = 1;
    b.button.x = e.motion.x;
    b.button.y = e.motion.y;
    SDL_PushEvent(&b);
}

bool picture_point(float wx, float wy, float* x, float* y)
{
    int w = 0, h = 0, pw = 0, ph = 0;
    if (!g_window || !SDL_GetWindowSize(g_window, &w, &h) || !SDL_GetWindowSizeInPixels(g_window, &pw, &ph) || w <= 0 || h <= 0) return false;
    SDL_FRect dst = picture_rect(pw, ph);
    if (dst.w <= 0.0f || dst.h <= 0.0f) return false;
    *x = (wx * pw / w - dst.x) / dst.w;
    *y = (wy * ph / h - dst.y) / dst.h;
    return *x >= 0.0f && *x <= 1.0f && *y >= 0.0f && *y <= 1.0f;
}

float display_hz()
{
    update_display_rate();
    return g_display_hz;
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

// Tests (debug_tools.cpp IMOQ_TEST_DOOR_SHOTS): a screenshot of each of the next n rendered frames
// (screenshotN.bmp in the working folder, N the rendered frame).
extern "C" void PC_TestShots(int n)
{
    host::g_test_shots = n;
}
