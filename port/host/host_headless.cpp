// Headless backend: no window, no input. Can dump frames and audio for automated checks.
#include "host/host.h"

#include "host/settings.h"
#include "ps2/audio.h"
#include "ps2/ps2_log.h"
#include "render/scene_capture.h"
#ifdef IMOQ_VULKAN
#include "vk/vk_renderer.h"
#endif

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace host {

namespace {

int g_frame;
#ifdef IMOQ_VULKAN
std::unique_ptr<vk::Renderer> g_vk;

bool want_vulkan_backend()
{
    const char* env = std::getenv("IMOQ_GS_BACKEND");
    return env && (std::strcmp(env, "vulkan") == 0 || std::strcmp(env, "gpu") == 0);
}
#endif

bool dump_due(int frame)
{
    const char* want = std::getenv("IMOQ_DUMP_FRAME");
    if (!want) return false;
    int first = std::atoi(want);
    const char* every_env = std::getenv("IMOQ_DUMP_EVERY");
    int every = every_env ? std::atoi(every_env) : 0;
    return frame == first || (every > 0 && frame > first && (frame - first) % every == 0);
}

void write_ppm(int frame, const uint32_t* pixels, int width, int height)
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

// Writes frame N as a binary PPM when IMOQ_DUMP_FRAME=N is set; IMOQ_DUMP_EVERY=K
// also writes every K-th frame after N.
void maybe_dump(const uint32_t* pixels, int width, int height)
{
    if (dump_due(g_frame)) write_ppm(g_frame, pixels, width, height);
}

// IMOQ_AUDIO_DUMP=file.wav: pulls the sound mix in real time, as a device would, into a WAV.
std::FILE* g_wav;
std::thread g_audio_thread;
std::atomic<bool> g_audio_stop { false };
uint32_t g_wav_frames;

void write_wav_header()
{
    auto u32 = [](uint32_t v) { std::fwrite(&v, 4, 1, g_wav); };
    auto u16 = [](uint16_t v) { std::fwrite(&v, 2, 1, g_wav); };
    uint32_t bytes = g_wav_frames * 4;
    std::fseek(g_wav, 0, SEEK_SET);
    std::fwrite("RIFF", 1, 4, g_wav);
    u32(36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, g_wav);
    u32(16);
    u16(1);
    u16(2);
    u32(ps2::audio::kRate);
    u32(ps2::audio::kRate * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, g_wav);
    u32(bytes);
}

void audio_dump()
{
    using clock = std::chrono::steady_clock;
    auto start = clock::now();
    std::vector<float> mix;
    std::vector<int16_t> pcm;
    while (!g_audio_stop) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        double elapsed = std::chrono::duration<double>(clock::now() - start).count();
        long due = static_cast<long>(elapsed * ps2::audio::kRate) - g_wav_frames;
        if (due <= 0) {
            continue;
        }
        mix.resize(static_cast<size_t>(due) * 2);
        pcm.resize(mix.size());
        ps2::audio::render(mix.data(), static_cast<int>(due));
        for (size_t i = 0; i < mix.size(); i++) {
            pcm[i] = static_cast<int16_t>(mix[i] * 32767.0f);
        }
        std::fwrite(pcm.data(), 2, pcm.size(), g_wav);
        g_wav_frames += static_cast<uint32_t>(due);
    }
}

} // namespace

bool init(const Options&)
{
    settings::load();
#ifdef IMOQ_VULKAN
    if (want_vulkan_backend()) {
        g_vk = std::make_unique<vk::Renderer>();
        if (g_vk->init(nullptr, 0, 0)) {
            render::set_vk_active(true);
            ps2_log("[host] headless rendering through Native Vulkan Renderer");
        } else {
            ps2_log("[host] headless Vulkan init failed; falling back to software GS");
            g_vk.reset();
            render::set_vk_active(false);
        }
    }
#endif
    if (const char* path = std::getenv("IMOQ_AUDIO_DUMP")) {
        g_wav = std::fopen(path, "wb");
        if (g_wav) {
            write_wav_header();
            ps2::audio::set_output_active(true);
            g_audio_thread = std::thread(audio_dump);
        }
    }
    return true;
}

void shutdown()
{
#ifdef IMOQ_VULKAN
    if (g_vk) {
        render::set_vk_active(false);
        g_vk->shutdown();
        g_vk.reset();
    }
#endif
    if (g_wav) {
        g_audio_stop = true;
        g_audio_thread.join();
        ps2::audio::set_output_active(false);
        write_wav_header();
        std::fclose(g_wav);
        g_wav = nullptr;
        std::fprintf(stderr, "[host] wrote %u audio frames\n", g_wav_frames);
    }
}

bool pump_events()
{
    return true;
}

void present(const uint32_t* pixels, int width, int height)
{
    maybe_dump(pixels, width, height);
    g_frame++;
}

void set_busy(const std::string&)
{
}

void present_status()
{
}

std::vector<std::string> ask_disc_images(const std::vector<std::string>&, const std::string&)
{
    return {};
}

DiscAnswer ask_language_discs(const std::array<bool, 4>&, std::array<std::string, 4>*, const std::string&)
{
    return DiscAnswer::Unavailable;
}

void show_error(const std::string&, const std::string&)
{
}

void set_title(const std::string&)
{
}

bool fullscreen()
{
    return false;
}

void set_fullscreen(bool)
{
}

bool present_display()
{
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) return present_deterministic();
#endif
    return false; // (frames are read as pixels: the dumps)
}

bool present_deterministic()
{
#ifdef IMOQ_VULKAN
    if (!g_vk || !g_vk->valid()) return false;
    render::FramePair pair = render::acquire_frame_pair();
    if (!pair.curr) {
        if (dump_due(g_frame)) {
            static const std::vector<uint32_t> black(640 * 448, 0xFF000000u);
            write_ppm(g_frame, black.data(), 640, 448);
        }
        g_frame++;
        return true;
    }
    bool need_dump = dump_due(g_frame);
    static uint64_t last_id = 0;
    if (pair.curr->frame_id != last_id || need_dump) {
        std::vector<uint32_t> rgba;
        int w = 0, h = 0;
        if (g_vk->render_scene_offscreen(pair, need_dump ? &rgba : nullptr, w, h)) {
            last_id = pair.curr->frame_id;
            if (need_dump && !rgba.empty()) write_ppm(g_frame, rgba.data(), w, h);
        }
    }
    g_frame++;
    return true;
#else
    return false;
#endif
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
#ifdef IMOQ_VULKAN
    return (g_vk && g_vk->valid()) ? "headless+vulkan" : "headless";
#else
    return "headless";
#endif
}

} // namespace host

// Tests (debug_tools.cpp IMOQ_TEST_DOOR_SHOTS): screenshots are the SDL host's.
extern "C" void PC_TestShots(int)
{
}
