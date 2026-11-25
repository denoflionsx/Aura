// SDL3 backend: window + streaming texture (or, with the GPU renderer, the window presented
// through its SDL_GPU device), keyboard and gamepad input, audio output.
#include "host/host.h"

#include "host/debug_overlay.h"
#include "host/input.h"

#include "ps2/audio.h"
#include "ps2/gs_gpu.h"
#include "ps2/movie.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace host {

namespace {

SDL_Window* g_window;
SDL_Renderer* g_renderer;
SDL_Texture* g_texture;
int g_tex_w;
int g_tex_h;
// With the GPU renderer (--gs-backend gpu) the window is presented through its device instead
// of SDL's renderer: its displayed frame is drawn straight from the texture it composed
// (present_display), and frames given as pixels go through an upload texture.
SDL_GPUDevice* g_gpu;
SDL_GPUTexture* g_up_tex;
SDL_GPUTransferBuffer* g_up_buf;
int g_up_w, g_up_h;
SDL_GPUTexture* g_shot_tex; // a frame being saved (IMOQ_SCREENSHOT): drawn here, then shown
int g_shot_w, g_shot_h;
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
    if (SDL_GPUDevice* dev = gs::gpu::device()) {
        g_window = SDL_CreateWindow(options.title.c_str(), width * options.scale, 448 * options.scale, flags);
        if (!g_window) {
            SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
            return false;
        }
        if (SDL_ClaimWindowForGPUDevice(dev, g_window)) {
            // The EE loop paces frames itself: no waiting for the display's refresh (mailbox:
            // the newest frame at each refresh, without tearing, where the driver has it).
            SDL_GPUPresentMode mode = SDL_WindowSupportsGPUPresentMode(dev, g_window, SDL_GPU_PRESENTMODE_MAILBOX) ? SDL_GPU_PRESENTMODE_MAILBOX
                : SDL_WindowSupportsGPUPresentMode(dev, g_window, SDL_GPU_PRESENTMODE_IMMEDIATE)                 ? SDL_GPU_PRESENTMODE_IMMEDIATE
                                                                                                                  : SDL_GPU_PRESENTMODE_VSYNC;
            SDL_SetGPUSwapchainParameters(dev, g_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
            g_gpu = dev;
            gs::gpu::set_presenting(true);
            overlay::init_gpu(g_window, dev, SDL_GetGPUSwapchainTextureFormat(dev, g_window));
            SDL_Log("presenting through SDL_GPU (%s)", mode == SDL_GPU_PRESENTMODE_MAILBOX ? "mailbox" : mode == SDL_GPU_PRESENTMODE_IMMEDIATE ? "immediate" : "vsync");
        }
        else {
            SDL_Log("SDL_ClaimWindowForGPUDevice failed: %s (SDL's renderer instead)", SDL_GetError());
            g_renderer = SDL_CreateRenderer(g_window, nullptr);
            if (!g_renderer) {
                SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
                return false;
            }
        }
    }
    else if (!SDL_CreateWindowAndRenderer(options.title.c_str(), width * options.scale, 448 * options.scale, flags, &g_window, &g_renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return false;
    }
    if (g_renderer) {
        SDL_SetRenderVSync(g_renderer, 0); // the EE loop paces frames itself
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
    // The wait, the overlay's release and ours under the GPU renderer's recording lock: the GS
    // thread may still be recording, and a wait cleans up command buffers (gs_gpu.cpp g_record_m).
    std::unique_lock<std::recursive_mutex> rec(gs::gpu::record_lock(), std::defer_lock);
    if (g_gpu) {
        rec.lock();
        SDL_WaitForGPUIdle(g_gpu);
    }
    overlay::shutdown();
    if (g_gpu) {
        // (the device stays: the GPU renderer's, still drawing on the GS thread)
        gs::gpu::set_presenting(false);
        if (g_up_tex) {
            SDL_ReleaseGPUTexture(g_gpu, g_up_tex);
        }
        if (g_shot_tex) {
            SDL_ReleaseGPUTexture(g_gpu, g_shot_tex);
        }
        if (g_up_buf) {
            SDL_ReleaseGPUTransferBuffer(g_gpu, g_up_buf);
        }
        SDL_ReleaseWindowFromGPUDevice(g_gpu, g_window);
        g_gpu = nullptr;
    }
    if (rec.owns_lock()) {
        rec.unlock();
    }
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

namespace {

// Where the picture goes in a window of out_w x out_h pixels: 16:9 with the widescreen option
// (the game renders a wider view), 4:3 otherwise and while a movie plays; letterboxed, centred,
// as SDL's logical presentation would place it. Placed by hand rather than by that presentation,
// so the renderer stays in window pixels for the overlay: SDL_RenderPresent paints the
// letterbox's bars over whatever is drawn in them while a logical presentation is on, which cut
// off the overlay's windows near the edges once the window was wider than the picture
// (maximized).
SDL_FRect picture_rect(int out_w, int out_h)
{
    int want_w = ps2::widescreen_now() ? 796 : 640;
    if (double a = ps2::movie::aspect(); a > 0.0) {
        want_w = static_cast<int>(448.0 * a + 0.5); // (a movie from the overlay: its own shape)
    }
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
    return dst;
}

// Widescreen, or an image beyond 640x448 (paraLLEl-GS high-resolution scanout, the GPU renderer
// at a scale), is scaled by a non-integer factor: nearest sampling would double some columns and
// not others (uneven text), so it is filtered then.
bool filtered(int width, int height)
{
    return ps2::widescreen() || width > 640 || height > 448;
}

// Debugging: IMOQ_SCREENSHOT=N saves presented frame N (the overlay included) as
// screenshot<N>.bmp, and IMOQ_SCREENSHOT_EVERY=K every K frames after it.
bool screenshot_due(long frame)
{
    static long shot = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT");
        return e && *e ? std::atol(e) : -1L;
    }();
    static long every = [] {
        const char* e = std::getenv("IMOQ_SCREENSHOT_EVERY");
        return e && *e ? std::atol(e) : 0L;
    }();
    return shot >= 0 && frame >= shot && (frame == shot || (every > 0 && (frame - shot) % every == 0));
}

long g_frame; // frames presented

// The GPU path: `tex` (w x h of it) letterboxed into the swapchain, the overlay over it. `cmd`
// may hold work already (an upload into `tex`); it is submitted here.
void present_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* tex, int w, int h)
{
    overlay::frame();
    SDL_GPUTexture* swap = nullptr;
    Uint32 sw = 0, sh = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, g_window, &swap, &sw, &sh) || !swap) {
        SDL_SubmitGPUCommandBuffer(cmd); // (minimized: nothing to draw into)
        g_frame++;
        return;
    }
    bool shot = screenshot_due(g_frame);
    SDL_GPUTexture* target = swap;
    SDL_GPUTextureFormat fmt = SDL_GetGPUSwapchainTextureFormat(g_gpu, g_window);
    if (shot) {
        if (!g_shot_tex || g_shot_w != (int)sw || g_shot_h != (int)sh) {
            if (g_shot_tex) {
                SDL_ReleaseGPUTexture(g_gpu, g_shot_tex);
            }
            SDL_GPUTextureCreateInfo ti {};
            ti.type = SDL_GPU_TEXTURETYPE_2D;
            ti.format = fmt;
            ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            ti.width = sw;
            ti.height = sh;
            ti.layer_count_or_depth = 1;
            ti.num_levels = 1;
            g_shot_tex = SDL_CreateGPUTexture(g_gpu, &ti);
            g_shot_w = (int)sw;
            g_shot_h = (int)sh;
        }
        if (g_shot_tex) {
            target = g_shot_tex;
        }
        else {
            shot = false;
        }
    }
    SDL_FRect dst = picture_rect((int)sw, (int)sh);
    // "Ambient mode": where the picture doesn't fill the window (a 4:3 screen, a movie, a window of
    // another shape), the frame shrunk to a few pixels (two filtered steps, a blur) and stretched
    // dimly over the window behind it, rather than black bars (IMOQ_AMBIENT=0: black).
    bool ambient = false;
    static const bool ambient_on = [] {
        const char* e = std::getenv("IMOQ_AMBIENT"); // IMOQ_AMBIENT=0: black bars where the picture doesn't fill the window, not its dimmed blur
        return !(e && *e == '0');
    }();
    if (ambient_on && (dst.w < static_cast<float>(sw) - 2.0f || dst.h < static_cast<float>(sh) - 2.0f)) {
        static SDL_GPUTexture* step[2];
        static const int size[2][2] = { { 128, 72 }, { 16, 9 } };
        for (int k = 0; k < 2; k++) {
            if (!step[k]) {
                SDL_GPUTextureCreateInfo ti {};
                ti.type = SDL_GPU_TEXTURETYPE_2D;
                ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
                ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
                ti.width = size[k][0];
                ti.height = size[k][1];
                ti.layer_count_or_depth = 1;
                ti.num_levels = 1;
                step[k] = SDL_CreateGPUTexture(g_gpu, &ti);
            }
        }
        if (step[0] && step[1]) {
            for (int k = 0; k < 2; k++) {
                SDL_GPUBlitInfo sb {};
                sb.source.texture = k == 0 ? tex : step[0];
                sb.source.w = k == 0 ? (Uint32)w : (Uint32)size[0][0];
                sb.source.h = k == 0 ? (Uint32)h : (Uint32)size[0][1];
                sb.destination.texture = step[k];
                sb.destination.w = (Uint32)size[k][0];
                sb.destination.h = (Uint32)size[k][1];
                sb.load_op = SDL_GPU_LOADOP_DONT_CARE;
                sb.filter = SDL_GPU_FILTER_LINEAR;
                SDL_BlitGPUTexture(cmd, &sb);
            }
            ambient = gs::gpu::draw_ambient(cmd, step[1], target, static_cast<int>(fmt), (int)sw, (int)sh, 0.45f);
        }
    }
    SDL_GPUBlitInfo bi {};
    bi.source.texture = tex;
    bi.source.w = (Uint32)w;
    bi.source.h = (Uint32)h;
    bi.destination.texture = target;
    bi.destination.x = (Uint32)dst.x;
    bi.destination.y = (Uint32)dst.y;
    bi.destination.w = (Uint32)dst.w;
    bi.destination.h = (Uint32)dst.h;
    bi.load_op = ambient ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR; // (the bars black, or the ambient background)
    bi.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
    bi.filter = filtered(w, h) ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd, &bi);
    overlay::render_gpu(cmd, target);
    if (!shot) {
        SDL_SubmitGPUCommandBuffer(cmd);
        g_frame++;
        return;
    }
    // The saved frame: downloaded, and shown as well.
    uint32_t bytes = sw * sh * 4;
    SDL_GPUTransferBufferCreateInfo tbi {};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    tbi.size = bytes;
    SDL_GPUTransferBuffer* down = SDL_CreateGPUTransferBuffer(g_gpu, &tbi);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src {};
    src.texture = g_shot_tex;
    src.w = sw;
    src.h = sh;
    src.d = 1;
    SDL_GPUTextureTransferInfo dl {};
    dl.transfer_buffer = down;
    SDL_DownloadFromGPUTexture(cp, &src, &dl);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUBlitInfo show {};
    show.source.texture = g_shot_tex;
    show.source.w = sw;
    show.source.h = sh;
    show.destination.texture = swap;
    show.destination.w = sw;
    show.destination.h = sh;
    show.load_op = SDL_GPU_LOADOP_DONT_CARE;
    show.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd, &show);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    SDL_WaitForGPUFences(g_gpu, true, &fence, 1);
    SDL_ReleaseGPUFence(g_gpu, fence);
    if (void* p = SDL_MapGPUTransferBuffer(g_gpu, down, false)) {
        SDL_PixelFormat pf = fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32;
        if (SDL_Surface* s = SDL_CreateSurfaceFrom((int)sw, (int)sh, pf, p, (int)sw * 4)) {
            std::string path = "screenshot" + std::to_string(g_frame) + ".bmp";
            SDL_SaveBMP(s, path.c_str());
            SDL_DestroySurface(s);
        }
        SDL_UnmapGPUTransferBuffer(g_gpu, down);
    }
    SDL_ReleaseGPUTransferBuffer(g_gpu, down);
    g_frame++;
}

} // namespace

void present(const uint32_t* pixels, int width, int height)
{
    update_title();
    if (g_gpu) {
        // Pixels (a deterministic run, a frame the GPU renderer didn't compose): uploaded.
        if (!g_up_tex || width != g_up_w || height != g_up_h) {
            if (g_up_tex) {
                SDL_ReleaseGPUTexture(g_gpu, g_up_tex);
            }
            if (g_up_buf) {
                SDL_ReleaseGPUTransferBuffer(g_gpu, g_up_buf);
            }
            SDL_GPUTextureCreateInfo ti {};
            ti.type = SDL_GPU_TEXTURETYPE_2D;
            ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            ti.width = (Uint32)width;
            ti.height = (Uint32)height;
            ti.layer_count_or_depth = 1;
            ti.num_levels = 1;
            g_up_tex = SDL_CreateGPUTexture(g_gpu, &ti);
            SDL_GPUTransferBufferCreateInfo bi {};
            bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            bi.size = (Uint32)(width * height * 4);
            g_up_buf = SDL_CreateGPUTransferBuffer(g_gpu, &bi);
            g_up_w = width;
            g_up_h = height;
        }
        if (!g_up_tex || !g_up_buf) {
            return;
        }
        void* p = SDL_MapGPUTransferBuffer(g_gpu, g_up_buf, true);
        if (!p) {
            return;
        }
        std::memcpy(p, pixels, (size_t)width * height * 4);
        SDL_UnmapGPUTransferBuffer(g_gpu, g_up_buf);
        std::lock_guard<std::recursive_mutex> rec(gs::gpu::record_lock());
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_gpu);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src {};
        src.transfer_buffer = g_up_buf;
        SDL_GPUTextureRegion dst {};
        dst.texture = g_up_tex;
        dst.w = (Uint32)width;
        dst.h = (Uint32)height;
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, true);
        SDL_EndGPUCopyPass(cp);
        present_gpu(cmd, g_up_tex, width, height);
        return;
    }
    if (!g_texture || width != g_tex_w || height != g_tex_h) {
        if (g_texture) {
            SDL_DestroyTexture(g_texture);
        }
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        SDL_SetTextureScaleMode(g_texture, filtered(width, height) ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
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
    if (screenshot_due(g_frame)) {
        if (SDL_Surface* s = SDL_RenderReadPixels(g_renderer, nullptr)) {
            std::string path = "screenshot" + std::to_string(g_frame) + ".bmp";
            SDL_SaveBMP(s, path.c_str());
            SDL_DestroySurface(s);
        }
    }
    g_frame++;
    SDL_RenderPresent(g_renderer);
}

std::chrono::steady_clock::time_point g_last_present;

void pump_events_light()
{
    SDL_PumpEvents(); // (the window stays responsive between fields; input is read once a field)
}

// The display the window is on: its refresh rate, for the GS's frames between (checked each second:
// the window can move to another display).
void update_display_rate()
{
    static std::chrono::steady_clock::time_point checked;
    auto now = std::chrono::steady_clock::now();
    if (now - checked < std::chrono::seconds(1)) {
        return;
    }
    checked = now;
    float hz = 60.0f;
    if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window))) {
        if (m->refresh_rate > 1.0f) {
            hz = m->refresh_rate;
        }
    }
    gs::gpu::set_display_rate(hz);
}

void present_until(std::chrono::steady_clock::time_point deadline)
{
    float hz = gs::gpu::display_rate();
    if (!g_gpu || !gs::interp_records() || hz < 62.0f || ps2::movie_active()) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    const auto period = std::chrono::nanoseconds(static_cast<int64_t>(1e9 / hz));
    for (;;) {
        auto at = g_last_present + period;
        if (at + std::chrono::microseconds(500) >= deadline) {
            break;
        }
        std::this_thread::sleep_until(at);
        pump_events_light();
        present_display();
    }
    std::this_thread::sleep_until(deadline);
}

bool present_display()
{
    if (!g_gpu) {
        return false;
    }
    update_display_rate();
    g_last_present = std::chrono::steady_clock::now();
    gs::gpu::DisplayImage img;
    if (!gs::gpu::acquire_display(img)) {
        return false;
    }
    update_title();
    {
        std::lock_guard<std::recursive_mutex> rec(gs::gpu::record_lock());
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_gpu);
        present_gpu(cmd, img.tex, img.w, img.h);
    }
    gs::gpu::release_display(img); // (submitted: the GS thread's next drawing into it comes after)
    return true;
}

void set_title(const std::string& title)
{
    g_title = title; // shown by the next present (update_title)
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
    present(black.data(), 640, 448);
    g_frame = frame;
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
    return "sdl3";
}

} // namespace host
