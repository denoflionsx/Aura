// The port's movie player (docs/modernization.md, milestone 6): in place of the game's PS2 player
// (IMOQ_Decomp's mpeg.cpp, its IPU, DMA, vblank handler and IOP audio), a host thread that reads
// a movie, decodes it with the movie library (imoq_mpeg, FFmpeg), hands its pictures to the main
// loop to present (frame()) and its sound to the mixer (audio.cpp's movie_*), timed by the sound
// it has played (or the wall clock without sound). The game's thread waits, as it did for its
// own player, and stops it when the player skips.
//
// What it plays, by the game's name for it ("opening.pss"):
//   - the asset overlay's PSS/<NAME>.mkv, .webm, .mp4 or .mov, any codec the library has (the
//     extracted movies, or a modder's replacements);
//   - else the disc's (or the overlay's) PSS/<NAME>.PSS: MPEG-PS, MPEG-2 video and the PS2's PCM
//     (private stream 1: an SShd header, then 16-bit samples, 512 bytes of each channel in turn),
//     demuxed here.
// --extract-movies DIR writes the disc's as DIR/PSS/<NAME>.mkv, the video and sound as they are.
#include "ps2/movie.h"

#include "ps2/audio.h"
#include "ps2/clock.h"
#include "ps2/cdvd.h"
#include "ps2/dynlib.h"
#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <cstddef>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ---- The movie library ----

struct MpgFrame {
    int width, height;
    const uint8_t* plane[3];
    int stride[3];
    int picture_type;
};

struct MpgInfo {
    int width, height;
    double fps;
    double aspect;
    int has_audio;
    double duration;
};

struct MpgEvent {
    int kind;
    double pts;
    MpgFrame video;
    const int16_t* audio;
    int audio_frames;
};

struct Lib {
    void* (*create)();
    void (*destroy)(void*);
    int (*send)(void*, const uint8_t*, size_t);
    void (*end)(void*);
    int (*receive)(void*, MpgFrame*);
    void* (*open)(const char*, MpgInfo*, char*, int);
    int (*next)(void*, MpgEvent*);
    void (*close)(void*);
    int (*write_movie)(const char*, const uint8_t*, size_t, const int16_t*, size_t, int, int, char*, int);
    bool ok = false;
};

const Lib& lib()
{
    static Lib l = [] {
        Lib a {};
        void* h = ps2::dynlib_open("imoq_mpeg");
        if (!h) {
            return a;
        }
        if (!ps2::dynlib_symbol(h, "mpg_open")) {
            ps2_log("[movie] %s is an older build (no movie files): the game's own player plays the disc's", ps2::dynlib_file("imoq_mpeg"));
            return a;
        }
        a.create = reinterpret_cast<void* (*)()>(ps2::dynlib_symbol(h, "mpg_create"));
        a.destroy = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(h, "mpg_destroy"));
        a.send = reinterpret_cast<int (*)(void*, const uint8_t*, size_t)>(ps2::dynlib_symbol(h, "mpg_send"));
        a.end = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(h, "mpg_end"));
        a.receive = reinterpret_cast<int (*)(void*, MpgFrame*)>(ps2::dynlib_symbol(h, "mpg_receive"));
        a.open = reinterpret_cast<void* (*)(const char*, MpgInfo*, char*, int)>(ps2::dynlib_symbol(h, "mpg_open"));
        a.next = reinterpret_cast<int (*)(void*, MpgEvent*)>(ps2::dynlib_symbol(h, "mpg_next"));
        a.close = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(h, "mpg_close"));
        a.write_movie = reinterpret_cast<int (*)(const char*, const uint8_t*, size_t, const int16_t*, size_t, int, int, char*, int)>(
            ps2::dynlib_symbol(h, "mpg_write_movie"));
        a.ok = a.create && a.destroy && a.send && a.end && a.receive && a.open && a.next && a.close && a.write_movie;
        return a;
    }();
    return l;
}

// ---- Pictures ----

inline uint32_t clamp8(int v)
{
    return static_cast<uint32_t>(v < 0 ? 0 : v > 255 ? 255 : v);
}

// BT.601, video range: what the IPU's colour conversion gave (libmpeg.cpp).
void to_rgba(const MpgFrame& f, std::vector<uint32_t>* out)
{
    out->resize(static_cast<size_t>(f.width) * f.height);
    for (int y = 0; y < f.height; y++) {
        const uint8_t* yl = f.plane[0] + static_cast<size_t>(y) * f.stride[0];
        const uint8_t* ul = f.plane[1] + static_cast<size_t>(y / 2) * f.stride[1];
        const uint8_t* vl = f.plane[2] + static_cast<size_t>(y / 2) * f.stride[2];
        uint32_t* o = &(*out)[static_cast<size_t>(y) * f.width];
        for (int x = 0; x < f.width; x++) {
            int yy = (yl[x] - 16) * 298;
            int cb = ul[x / 2] - 128;
            int cr = vl[x / 2] - 128;
            uint32_t r = clamp8((yy + 409 * cr + 128) >> 8);
            uint32_t g = clamp8((yy - 100 * cb - 208 * cr + 128) >> 8);
            uint32_t b = clamp8((yy + 516 * cb + 128) >> 8);
            o[x] = r | g << 8 | b << 16 | 0xFF000000u;
        }
    }
}

// ---- The disc's PSS ----

// Reads a disc file in pieces (64 KB), splits it into its packets' payloads.
class Pss {
public:
    bool open(const char* name)
    {
        std::string path = "\\PSS\\" + upper(name) + ";1";
        return ps2::cdvd_find(path.c_str(), &m_lsn, &m_size);
    }

    // The next video (0xE0) or sound (0xBD, the 4 bytes before the samples dropped) payload:
    // 1 video, 2 sound, 0 at the end.
    int next(const uint8_t** data, size_t* len)
    {
        for (;;) {
            if (!fill(6)) {
                return 0;
            }
            const uint8_t* p = &m_buf[m_pos];
            if (p[0] != 0 || p[1] != 0 || p[2] != 1) {
                m_pos++; // (resynchronize)
                continue;
            }
            uint8_t id = p[3];
            if (id == 0xB9) {
                return 0; // program end
            }
            if (id == 0xBA) { // pack header: MPEG-2's 14 bytes and stuffing, or MPEG-1's 12
                if (!fill(14)) {
                    return 0;
                }
                p = &m_buf[m_pos];
                m_pos += (p[4] & 0xC0) == 0x40 ? 14 + (p[13] & 7) : 12;
                continue;
            }
            size_t plen = static_cast<size_t>(p[4]) << 8 | p[5];
            if (!fill(6 + plen)) {
                return 0;
            }
            p = &m_buf[m_pos];
            m_pos += 6 + plen;
            if (id != 0xE0 && id != 0xBD) {
                continue;
            }
            size_t at = 9 + p[8]; // the MPEG-2 PES header's length
            size_t end = 6 + plen;
            if (id == 0xBD) {
                at += 4; // (the substream's bytes: FF A0 00 00)
            }
            if (at >= end) {
                continue;
            }
            *data = p + at;
            *len = end - at;
            return id == 0xE0 ? 1 : 2;
        }
    }

private:
    static std::string upper(const char* s)
    {
        std::string u(s);
        for (char& c : u) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return u;
    }

    // At least `n` bytes from m_pos in the buffer, reading more of the file as needed.
    bool fill(size_t n)
    {
        if (m_buf.size() - m_pos >= n) {
            return true;
        }
        m_buf.erase(m_buf.begin(), m_buf.begin() + static_cast<std::ptrdiff_t>(m_pos));
        m_pos = 0;
        while (m_buf.size() < n && m_read < m_size) {
            uint32_t sectors = std::min<uint32_t>(32, (m_size - m_read + 2047) / 2048);
            size_t old = m_buf.size();
            m_buf.resize(old + sectors * 2048u);
            if (!ps2::cdvd_read_sectors(m_lsn + m_read / 2048, sectors, &m_buf[old])) {
                m_buf.resize(old);
                return false;
            }
            uint32_t take = std::min<uint32_t>(sectors * 2048u, m_size - m_read);
            m_buf.resize(old + take);
            m_read += take;
        }
        return m_buf.size() >= n;
    }

    uint32_t m_lsn = 0, m_size = 0, m_read = 0;
    std::vector<uint8_t> m_buf;
    size_t m_pos = 0;
};

// The PS2's sound in a PSS: the SShd header (format, rate, channels, interleave), an SSbd
// header, then the samples, each channel's `interleave` bytes in turn. Turned into interleaved
// stereo 16-bit frames.
class PssAudio {
public:
    void add(const uint8_t* d, size_t n, std::vector<int16_t>* out)
    {
        m_in.insert(m_in.end(), d, d + n);
        if (!m_started) {
            size_t sshd = find("SShd"), ssbd = find("SSbd");
            if (sshd == std::string::npos || ssbd == std::string::npos || m_in.size() < ssbd + 8) {
                return;
            }
            auto u32 = [&](size_t at) { return static_cast<uint32_t>(m_in[at] | m_in[at + 1] << 8 | m_in[at + 2] << 16 | m_in[at + 3] << 24); };
            m_rate = static_cast<int>(u32(sshd + 12));
            m_channels = static_cast<int>(u32(sshd + 16));
            m_interleave = u32(sshd + 20);
            if (m_channels < 1 || m_channels > 2 || m_interleave == 0 || m_interleave > 0x10000) {
                m_channels = 2;
                m_interleave = 512;
            }
            m_in.erase(m_in.begin(), m_in.begin() + static_cast<std::ptrdiff_t>(ssbd + 8));
            m_started = true;
        }
        size_t block = m_interleave * static_cast<size_t>(m_channels);
        size_t used = 0;
        while (m_in.size() - used >= block) {
            const uint8_t* b = &m_in[used];
            size_t frames = m_interleave / 2;
            for (size_t i = 0; i < frames; i++) {
                auto s = [&](int ch) { return static_cast<int16_t>(b[ch * m_interleave + i * 2] | b[ch * m_interleave + i * 2 + 1] << 8); };
                int16_t l = s(0);
                out->push_back(l);
                out->push_back(m_channels == 2 ? s(1) : l);
            }
            used += block;
        }
        m_in.erase(m_in.begin(), m_in.begin() + static_cast<std::ptrdiff_t>(used));
    }
    int rate() const { return m_rate; }

private:
    size_t find(const char* tag) const
    {
        for (size_t i = 0; i + 4 <= m_in.size(); i++) {
            if (std::memcmp(&m_in[i], tag, 4) == 0) {
                return i;
            }
        }
        return std::string::npos;
    }

    std::vector<uint8_t> m_in;
    bool m_started = false;
    int m_rate = 48000, m_channels = 2;
    size_t m_interleave = 512;
};

// The MPEG-2 video's frame rate, from its sequence header.
double sequence_fps(const uint8_t* d, size_t n)
{
    static const double rates[16] = { 0, 24000.0 / 1001, 24, 25, 30000.0 / 1001, 30, 50, 60000.0 / 1001, 60 };
    for (size_t i = 0; i + 8 <= n; i++) {
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1 && d[i + 3] == 0xB3) {
            double r = rates[d[i + 7] & 15];
            return r > 0 ? r : 30.0;
        }
    }
    return 0.0;
}

// Video elementary-stream bytes up to the sequence end code (what follows it is stale padding,
// libmpeg.cpp found); false once it has been seen.
bool video_bytes(const uint8_t* d, size_t n, size_t* keep, bool* ended)
{
    if (*ended) {
        *keep = 0;
        return false;
    }
    for (size_t i = 0; i + 4 <= n; i++) {
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1 && d[i + 3] == 0xB7) {
            *keep = i + 4;
            *ended = true;
            return true;
        }
    }
    *keep = n;
    return true;
}

// ---- The player ----

struct Picture {
    double pts;
    std::vector<uint32_t> rgba;
    int w, h;
};

std::mutex g_mutex; // the shown picture
std::vector<uint32_t> g_shown;
int g_shown_w = 0, g_shown_h = 0;
double g_aspect = 0.0;
std::atomic<bool> g_on { false }; // a movie is playing (its pictures replace the game's)

std::thread g_thread;
std::atomic<bool> g_stop { false };
std::atomic<bool> g_done { true };
std::atomic<int> g_frames { 0 };

class Clock {
public:
    explicit Clock(bool audio) : m_audio(audio && ps2::audio::output_active()) {}
    bool audio() const { return m_audio; }
    // Seconds into the movie: the sound played, or the wall clock from the first picture.
    double now()
    {
        if (m_audio) {
            return static_cast<double>(ps2::audio::movie_played()) / 48000.0;
        }
        auto t = std::chrono::steady_clock::now();
        if (!m_started) {
            m_started = true;
            m_t0 = t;
        }
        return std::chrono::duration<double>(t - m_t0).count();
    }

private:
    bool m_audio;
    bool m_started = false;
    std::chrono::steady_clock::time_point m_t0;
};

void show(Picture& p)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_shown.swap(p.rgba);
    g_shown_w = p.w;
    g_shown_h = p.h;
    g_frames++;
}

// Shows the pictures that are due and waits a little; false once stopped.
bool pace(std::deque<Picture>& queue, Clock& clock)
{
    double t = clock.now();
    while (!queue.empty() && queue.front().pts <= t) {
        show(queue.front());
        queue.pop_front();
    }
    if (g_stop) {
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    return true;
}

constexpr size_t kAhead = 6;                // pictures decoded ahead
constexpr size_t kSoundLow = 48000 / 4;     // under this much sound queued, read on regardless
constexpr size_t kSoundHigh = 48000 * 3;    // over this much, wait for it to play

bool sound_full(const Clock& clock)
{
    return clock.audio() && ps2::audio::movie_queued() > kSoundHigh;
}

bool want_more(const std::deque<Picture>& queue, const Clock& clock)
{
    if (sound_full(clock)) {
        return false;
    }
    return queue.size() < kAhead || (clock.audio() && ps2::audio::movie_queued() < kSoundLow);
}

void push_sound(const int16_t* lr, size_t frames, Clock& clock, std::deque<Picture>& queue)
{
    if (!clock.audio()) {
        return;
    }
    while (frames > 0) {
        size_t n = ps2::audio::movie_push(lr, frames);
        lr += n * 2;
        frames -= n;
        if (frames && !pace(queue, clock)) {
            return;
        }
    }
}

void drain(std::deque<Picture>& queue, Clock& clock)
{
    if (clock.audio()) {
        while (ps2::audio::movie_queued() > 0) {
            if (!pace(queue, clock)) {
                return;
            }
        }

        // Some openings have pictures after the last audio sample.
        const double elapsed = clock.now();
        for (auto& picture : queue) {
            picture.pts -= elapsed;
        }
        clock = Clock(false);
    }
    while (!queue.empty() && pace(queue, clock)) {
    }
}

void play_pss(Pss pss, bool with_audio)
{
    void* dec = lib().create();
    if (!dec) {
        return;
    }
    Clock clock(with_audio);
    if (clock.audio()) {
        ps2::audio::movie_start();
    }
    PssAudio audio;
    std::vector<int16_t> sound;
    std::deque<Picture> queue;
    double fps = 0;
    long index = 0;
    bool ended = false, input_done = false;
    auto receive = [&]() {
        MpgFrame f;
        while (lib().receive(dec, &f) == 1) {
            Picture p;
            p.pts = static_cast<double>(index++) / (fps > 0 ? fps : 30.0);
            p.w = f.width;
            p.h = f.height;
            to_rgba(f, &p.rgba);
            queue.push_back(std::move(p));
        }
    };
    while (!g_stop) {
        if (!want_more(queue, clock) || input_done) {
            if (input_done) {
                break;
            }
            pace(queue, clock);
            continue;
        }
        const uint8_t* d;
        size_t n;
        int kind = pss.next(&d, &n);
        if (kind == 0) {
            lib().end(dec);
            receive();
            input_done = true;
        }
        else if (kind == 1) {
            if (fps == 0) {
                fps = sequence_fps(d, n);
            }
            size_t keep;
            if (video_bytes(d, n, &keep, &ended) && keep) {
                lib().send(dec, d, keep);
                receive();
            }
        }
        else {
            sound.clear();
            audio.add(d, n, &sound);
            push_sound(sound.data(), sound.size() / 2, clock, queue);
        }
    }
    if (!g_stop) {
        drain(queue, clock);
    }
    lib().destroy(dec);
}

void play_file(void* movie, const MpgInfo& info, bool with_audio)
{
    Clock clock(with_audio && info.has_audio);
    if (clock.audio()) {
        ps2::audio::movie_start();
    }
    std::deque<Picture> queue;
    long index = 0;
    while (!g_stop) {
        if (!want_more(queue, clock)) {
            pace(queue, clock);
            continue;
        }
        MpgEvent ev;
        int r = lib().next(movie, &ev);
        if (r <= 0) {
            break;
        }
        if (ev.kind == 1) {
            Picture p;
            p.pts = ev.pts >= 0 ? ev.pts : static_cast<double>(index) / (info.fps > 0 ? info.fps : 30.0);
            index++;
            p.w = ev.video.width;
            p.h = ev.video.height;
            to_rgba(ev.video, &p.rgba);
            queue.push_back(std::move(p));
        }
        else if (ev.kind == 2) {
            push_sound(ev.audio, static_cast<size_t>(ev.audio_frames), clock, queue);
        }
    }
    if (!g_stop) {
        drain(queue, clock);
    }
}

// A replacement for the movie in a folder layer, if there is one: PSS/<name> with a modern extension.
std::string replacement(const std::string& name)
{
    std::string stem = name.substr(0, name.find('.'));
    for (const fs::path& dir : ps2::cdvd_overlay_dirs()) { // (mods and the asset overlay, the topmost first)
        std::error_code ec;
        for (const fs::directory_entry& e : fs::directory_iterator(dir / "PSS", ec)) {
            std::string fstem = e.path().stem().string();
            std::string ext = e.path().extension().string();
            for (char& c : ext) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (ext != ".mkv" && ext != ".webm" && ext != ".mp4" && ext != ".mov") {
                continue;
            }
            if (fstem.size() == stem.size() && std::equal(fstem.begin(), fstem.end(), stem.begin(),
                    [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); })) {
                return e.path().string();
            }
        }
    }
    return {};
}

} // namespace

namespace ps2::movie {

bool native_player()
{
    return lib().ok;
}

bool frame(std::vector<uint32_t>* pixels, int* w, int* h)
{
    if (!g_on) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_shown.empty()) {
        // (before the first picture: black, the movie's size)
        *w = 640;
        *h = 448;
        pixels->assign(static_cast<size_t>(*w) * *h, 0xFF000000u);
        return true;
    }
    *pixels = g_shown;
    *w = g_shown_w;
    *h = g_shown_h;
    return true;
}

double aspect()
{
    return g_on ? g_aspect : 0.0;
}

int extract(const std::string& dir)
{
    if (!lib().ok) {
        ps2_log("[movie] %s is missing or older than the movie player: build it with tools/build_ffmpeg.sh", ps2::dynlib_file("imoq_mpeg"));
        return 1;
    }
    const char* names[] = { "LOGO_B.PSS", "LOGO_C.PSS", "LOGO_H.PSS", "OPENING.PSS" };
    std::error_code ec;
    fs::create_directories(fs::path(dir) / "PSS", ec);
    int written = 0;
    for (const char* name : names) {
        Pss pss;
        if (!pss.open(name)) {
            ps2_log("[movie] %s isn't on the disc", name);
            continue;
        }
        std::vector<uint8_t> video;
        std::vector<int16_t> sound;
        PssAudio audio;
        bool ended = false;
        const uint8_t* d;
        size_t n;
        int kind;
        while ((kind = pss.next(&d, &n)) != 0) {
            if (kind == 1) {
                size_t keep;
                if (video_bytes(d, n, &keep, &ended)) {
                    video.insert(video.end(), d, d + keep);
                }
            }
            else {
                audio.add(d, n, &sound);
            }
        }
        std::string stem(name, std::strchr(name, '.'));
        fs::path out = fs::path(dir) / "PSS" / (stem + ".mkv");
        char err[256] = {};
        if (lib().write_movie(out.string().c_str(), video.data(), video.size(), sound.data(), sound.size() / 2, audio.rate(), 2, err, sizeof(err)) != 0) {
            ps2_log("[movie] %s: %s", name, err);
            continue;
        }
        ps2_log("[movie] %s: %.1f s of sound, %zu KB of video", out.string().c_str(), sound.size() / 2 / 48000.0, video.size() / 1024);
        written++;
    }
    return written ? 0 : 1;
}

} // namespace ps2::movie

extern "C" {

// IMOQ_Decomp's mpeg.cpp (ccDecodeMpeg): starts `name` ("opening.pss"); 1 if the port plays it,
// 0 if not (no library of the version it needs: the game's own player then plays the disc's).
int PC_MovieStart(const char* name, int with_audio)
{
    ps2::HostAllocScope host_alloc;
    if (!lib().ok || ps2::deterministic()) {
        return 0;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    std::string file = replacement(name);
    void* movie = nullptr;
    MpgInfo info {};
    if (!file.empty()) {
        char err[256] = {};
        movie = lib().open(file.c_str(), &info, err, sizeof(err));
        if (!movie) {
            ps2_log("[movie] %s: %s; the disc's plays", file.c_str(), err);
        }
    }
    Pss pss;
    if (!movie && !pss.open(name)) {
        ps2_log("[movie] %s: not on the disc", name);
        return 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_shown.clear();
        g_aspect = movie && info.aspect > 0 ? info.aspect : 0.0; // (0: the game's own 640x448 shape)
    }
    g_stop = false;
    g_done = false;
    g_frames = 0;
    g_on = true;
    ps2::movie_playing(true);
    ps2_log("[movie] %s%s%s", name, movie ? " from " : "", movie ? file.c_str() : "");
    g_thread = std::thread([movie, info, pss, with_audio]() mutable {
        if (movie) {
            play_file(movie, info, with_audio != 0);
            lib().close(movie);
        }
        else {
            play_pss(std::move(pss), with_audio != 0);
        }
        ps2::audio::movie_stop();
        g_done = true;
    });
    return 1;
}

int PC_MovieDone(void)
{
    return g_done ? 1 : 0;
}

int PC_MovieFrames(void)
{
    return g_frames;
}

void PC_MovieStop(void)
{
    g_stop = true;
}

// After it's done or stopped: the game's pictures again.
void PC_MovieEnd(void)
{
    ps2::HostAllocScope host_alloc;
    g_stop = true;
    if (g_thread.joinable()) {
        g_thread.join();
    }
    g_on = false;
    ps2::movie_playing(false);
}

} // extern "C"
