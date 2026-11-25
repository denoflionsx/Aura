// Headless backend: no window, no input. Can dump frames and audio for automated checks.
#include "host/host.h"

#include "ps2/audio.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

namespace host {

namespace {

int g_frame;

// Writes frame N as a binary PPM when IMOQ_DUMP_FRAME=N is set; IMOQ_DUMP_EVERY=K
// also writes every K-th frame after N.
void maybe_dump(const uint32_t* pixels, int width, int height)
{
    const char* want = std::getenv("IMOQ_DUMP_FRAME");
    if (!want) {
        return;
    }
    int first = std::atoi(want);
    const char* every_env = std::getenv("IMOQ_DUMP_EVERY");
    int every = every_env ? std::atoi(every_env) : 0;
    bool hit = g_frame == first || (every > 0 && g_frame > first && (g_frame - first) % every == 0);
    if (!hit) {
        return;
    }
    std::string path = "frame" + std::to_string(g_frame) + ".ppm";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < width * height; i++) {
        uint32_t p = pixels[i];
        unsigned char rgb[3] = { static_cast<unsigned char>(p), static_cast<unsigned char>(p >> 8), static_cast<unsigned char>(p >> 16) };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    std::fprintf(stderr, "[host] wrote %s\n", path.c_str());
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

void show_error(const std::string&, const std::string&)
{
}

void set_title(const std::string&)
{
}

bool present_display()
{
    return false; // (frames are read as pixels: the dumps)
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

bool picture_window_rect(float*, float*, float*, float*)
{
    return false;
}

const char* name()
{
    return "headless";
}

} // namespace host
