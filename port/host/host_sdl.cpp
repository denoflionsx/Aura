// SDL3 host backend: DPI-aware window, Native Vulkan renderer (default) or legacy SDL_Renderer, input, and audio.
#include "host/host.h"

#include "host/debug_overlay.h"
#include "host/input.h"
#include "host/settings.h"
#include "ps2/audio.h"
#include "ps2/clock.h"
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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

extern "C" int g_swap_count;

namespace host {

namespace {

SDL_Window* g_window = nullptr;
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

void update_title()
{
    if (g_title != g_title_shown && g_window) { g_title_shown = g_title; SDL_SetWindowTitle(g_window, g_title.c_str()); }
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

bool screenshot_due(long& out_id)
{
    if (g_in_status) return false;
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
    long cur = static_cast<long>(*(volatile int*)&g_swap_count);
    if (cur < next_shot) return false;
    out_id = cur;
    next_shot = (every > 0) ? (next_shot + ((cur - next_shot) / every + 1) * every) : LONG_MAX;
    return true;
}

} // namespace

bool init(const Options& options)
{
    settings::load();
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { SDL_Log("SDL_Init failed: %s", SDL_GetError()); return false; }

    bool use_vk = want_vulkan_backend();
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
        | (options.fullscreen ? SDL_WINDOW_FULLSCREEN : 0) | (use_vk ? SDL_WINDOW_VULKAN : 0);

    int sc = std::max(1, options.scale);
    int win_w = (sc > 2) ? ((ps2::widescreen() ? 796 : 640) * sc) : (ps2::widescreen() ? 1280 : 640 * sc);
    int win_h = (sc > 2) ? (448 * sc) : (ps2::widescreen() ? 720 : 448 * sc);

    g_title = g_title_shown = options.title;
    g_window = SDL_CreateWindow(options.title.c_str(), win_w, win_h, flags);
    if (!g_window) { SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError()); return false; }
    update_window_aspect();

#ifdef IMOQ_VULKAN
    if (use_vk) {
        int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
        g_vk = std::make_unique<vk::Renderer>();
        if (g_vk->init(g_window, static_cast<uint32_t>(std::max(1, pw)), static_cast<uint32_t>(std::max(1, ph)))) {
            render::set_vk_active(true);
            overlay::init_vulkan(g_window, g_vk.get());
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
    return true;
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

bool pump_events()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_RESIZED) {
            update_window_aspect();
#ifdef IMOQ_VULKAN
            if (g_vk) g_vk->on_resize();
#endif
        } else if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
            overlay::on_dpi_changed();
        }
        overlay::event(e);
        input::event(e);
        if (e.type == SDL_EVENT_QUIT) return false;
    }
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
    if (!s.interpolation) return (s.fps_cap > 0 && s.fps_cap < 60) ? static_cast<float>(s.fps_cap) : 60.0f;
    if (s.fps_cap > 0) return s.vsync ? std::min(g_display_hz, static_cast<float>(s.fps_cap)) : static_cast<float>(s.fps_cap);
    return g_display_hz;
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
    if (s.interpolation && pair.prev && pair.curr_time > pair.prev_time) {
        double tick = std::clamp(std::chrono::duration<double>(pair.curr_time - pair.prev_time).count(), 1.0 / 65.0, 1.0 / 15.0);
        alpha = static_cast<float>(std::clamp(std::chrono::duration<double>(now - pair.curr_time).count() / tick, 0.0, 1.0));
    }

    overlay::frame();
    long shot_id = 0;
    if (screenshot_due(shot_id)) g_vk->request_screenshot("screenshot" + std::to_string(shot_id) + ".bmp");
    if (g_vk->render_scene(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph), pair, alpha,
            ps2::fixed_aspect_now(), 4.0f / 3.0f, [](VkCommandBuffer c) { overlay::render_vulkan(c); })) {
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
    if (hz >= 59.5f && hz <= 60.5f) {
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

const char* name()
{
#ifdef IMOQ_VULKAN
    return (g_vk && g_vk->valid()) ? "sdl3+vulkan" : "sdl3";
#else
    return "sdl3";
#endif
}

} // namespace host
