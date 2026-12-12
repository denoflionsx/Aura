// libmpeg: MPEG-2 movie playback for the game's SDK-style player (IMOQ_Decomp's mpeg.cpp).
//
// The game demuxes its PSS files with sceMpegDemuxPssRing: video goes into a ring that DMA
// channel 4 feeds to the IPU, PCM to the IOP. sceMpegGetPicture is the IPU side here: it
// pulls the video bitstream through channel 4's tag chain (ps2::ipu_dma_pull, so the game's
// ring accounting sees the DMA advance), calls the game's Nodata callback when the chain
// runs dry (it re-arms the chain with what the reader has added), decodes with the movie
// decoder library (imoq_mpeg.dll / libimoq_mpeg.so: FFmpeg's MPEG-2 decoder, LGPL; see
// port/mpeg/mpg_api.h) and writes RGB32 macroblocks as the IPU's colour conversion would.
// Without the library, PC_MpegDecoderAvailable is 0 and the game skips movies.
#include "ps2/dynlib.h"
#include "ps2/clock.h"
#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include "libmpeg.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

namespace {

// ---- Decoder library ----

struct MpgFrame {
    int width, height;
    const uint8_t* plane[3];
    int stride[3];
    int picture_type;
};

constexpr int kMpgApiVersion = 1; // MPG_API_VERSION

struct MpgApi {
    void* (*create)();
    void (*destroy)(void*);
    void (*reset)(void*);
    int (*send)(void*, const uint8_t*, size_t);
    void (*end)(void*);
    int (*receive)(void*, MpgFrame*);
    bool ok = false;
};

const MpgApi& mpg()
{
    static MpgApi api = [] {
        MpgApi a {};
        void* lib = ps2::dynlib_open("imoq_mpeg");
        if (!lib) {
            ps2_log("[mpeg] %s not found; movies are skipped", ps2::dynlib_file("imoq_mpeg"));
            return a;
        }
        auto version = reinterpret_cast<int (*)()>(ps2::dynlib_symbol(lib, "mpg_api_version"));
        a.create = reinterpret_cast<void* (*)()>(ps2::dynlib_symbol(lib, "mpg_create"));
        a.destroy = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(lib, "mpg_destroy"));
        a.reset = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(lib, "mpg_reset"));
        a.send = reinterpret_cast<int (*)(void*, const uint8_t*, size_t)>(ps2::dynlib_symbol(lib, "mpg_send"));
        a.end = reinterpret_cast<void (*)(void*)>(ps2::dynlib_symbol(lib, "mpg_end"));
        a.receive = reinterpret_cast<int (*)(void*, MpgFrame*)>(ps2::dynlib_symbol(lib, "mpg_receive"));
        a.ok = version && version() == kMpgApiVersion && a.create && a.destroy && a.reset && a.send && a.end && a.receive;
        if (!a.ok) {
            ps2_log("[mpeg] %s is not a matching build (API %d expected); movies are skipped", ps2::dynlib_file("imoq_mpeg"), kMpgApiVersion);
        }
        return a;
    }();
    return api;
}

// ---- Player state behind sceMpeg::sys ----

constexpr int kCallbackTypes = 7; // sceMpegCbError .. sceMpegCbStr
constexpr int kMaxStrCallbacks = 0x40;

struct Callback {
    sceMpegCallback func;
    void* data;
};

struct StrCallback {
    unsigned long long id, mask;
    sceMpegCallback func;
    void* arg;
};

struct MpegState {
    Callback cb[kCallbackTypes];
    StrCallback str[kMaxStrCallbacks];
    int nStr;
    void* dec;
    // Decoding runs one picture ahead, so sceMpegIsEnd is right after the last one.
    std::vector<uint32_t> pending; // RGB32 macroblocks, in the game's upload order
    int pending_w, pending_h;
    bool have_pending;
    bool eof; // every picture decoded
    bool seq_end; // the sequence end code went to the decoder
    uint32_t tail; // the last bytes sent, to find a start code split between pulls
    int pictures; // pictures returned
    std::vector<uint8_t> input;
};

MpegState* state_of(sceMpeg* mp)
{
    return mp ? static_cast<MpegState*>(mp->sys) : nullptr;
}

// The SDK's stream ids (_strmap/_type2id in IMOQ_Decomp's libmpeg): a PES stream id and the
// first payload bytes of private streams, matched under a mask; the channel is shifted into
// the masked field.
struct StrDesc {
    unsigned long long id;
    unsigned long long mask;
};

const StrDesc kStrMap[10] = {
    { 0xE000000000ULL, 0xFF00000000ULL }, { 0xBDFFC00000ULL, 0xFFFFFFFFFFULL }, { 0xBDFFA00000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFFA10000ULL, 0xFFFFFFFFFFULL }, { 0xBDFF900000ULL, 0xFFFFFFFFFFULL }, { 0xC000000000ULL, 0xFF00000000ULL },
    { 0xBD80000000ULL, 0xFFFF000000ULL }, { 0xBDA0000000ULL, 0xFFFF000000ULL }, { 0xBD88000000ULL, 0xFFFF000000ULL },
    { 0xBD90000000ULL, 0xFFFF000000ULL },
};

long long stream_id(int type, int ch)
{
    if (static_cast<unsigned int>(type) >= 10) {
        return 0;
    }
    int sh = 0;
    if (kStrMap[type].mask == 0xFFFF000000ULL) {
        sh = 24;
    }
    else if (kStrMap[type].mask == 0xFF00000000ULL) {
        sh = 32;
    }
    return static_cast<long long>(kStrMap[type].id | (static_cast<unsigned long long>(static_cast<long long>(ch)) << sh));
}

// ---- Colour conversion (the IPU's CSC: ITU-R BT.601, studio range) ----

inline uint32_t clamp8(int v)
{
    return static_cast<uint32_t>(v < 0 ? 0 : v > 255 ? 255 : v);
}

// Writes the picture as 16x16 RGB32 macroblocks, column by column (the order mpeg.cpp's
// setImageTag uploads them in). Alpha is 0x80, as the IPU gives with thresholds 0.
void convert(const MpgFrame& f, std::vector<uint32_t>& out)
{
    int mbx = (f.width + 15) / 16;
    int mby = (f.height + 15) / 16;
    out.resize(static_cast<size_t>(mbx) * mby * 256);
    uint32_t* o = out.data();
    for (int x = 0; x < mbx; x++) {
        for (int y = 0; y < mby; y++) {
            for (int py = 0; py < 16; py++) {
                int sy = std::min(y * 16 + py, f.height - 1);
                const uint8_t* yl = f.plane[0] + static_cast<ptrdiff_t>(sy) * f.stride[0];
                const uint8_t* ul = f.plane[1] + static_cast<ptrdiff_t>(sy / 2) * f.stride[1];
                const uint8_t* vl = f.plane[2] + static_cast<ptrdiff_t>(sy / 2) * f.stride[2];
                for (int px = 0; px < 16; px++) {
                    int sx = std::min(x * 16 + px, f.width - 1);
                    int yy = (yl[sx] - 16) * 298;
                    int cb = ul[sx / 2] - 128;
                    int cr = vl[sx / 2] - 128;
                    uint32_t r = clamp8((yy + 409 * cr + 128) >> 8);
                    uint32_t g = clamp8((yy - 100 * cb - 208 * cr + 128) >> 8);
                    uint32_t b = clamp8((yy + 516 * cb + 128) >> 8);
                    *o++ = r | g << 8 | b << 16 | 0x80000000u;
                }
            }
        }
    }
}

// ---- Decoding ----

// IMOQ_TRACE_MPEG=1: demux, DMA and picture activity.
bool trace()
{
    static const bool on = std::getenv("IMOQ_TRACE_MPEG") != nullptr;
    return on;
}

void call_nodata(sceMpeg* mp, MpegState* s)
{
    if (s->cb[sceMpegCbNodata].func) {
        sceMpegCbData d {};
        d.type = sceMpegCbNodata;
        s->cb[sceMpegCbNodata].func(mp, &d, s->cb[sceMpegCbNodata].data);
    }
}

// Sends bitstream bytes to the decoder up to a sequence end code, then ends the stream: the
// player pads its last DMA element with stale ring contents after the code.
void send(MpegState* s, const uint8_t* p, size_t n)
{
    if (s->seq_end) {
        return;
    }
    const MpgApi& api = mpg();
    size_t i = 0;
    for (; i < n; i++) {
        s->tail = s->tail << 8 | p[i];
        if (s->tail == 0x000001B7u) {
            s->seq_end = true;
            i++;
            break;
        }
    }
    api.send(s->dec, p, i);
    if (s->seq_end) {
        api.end(s->dec);
    }
}

// Decodes the next picture into `pending` (or sets eof), pulling input as needed.
void decode_next(sceMpeg* mp, MpegState* s)
{
    const MpgApi& api = mpg();
    s->have_pending = false;
    while (!s->eof) {
        MpgFrame f {};
        int r = api.receive(s->dec, &f);
        if (r > 0) {
            convert(f, s->pending);
            s->pending_w = f.width;
            s->pending_h = f.height;
            s->have_pending = true;
            return;
        }
        if (r < 0) {
            s->eof = true;
            break;
        }
        size_t n = ps2::ipu_dma_pull(s->input.data(), s->input.size());
        if (trace()) {
            static long pulls, bytes, nodatas;
            pulls++;
            bytes += static_cast<long>(n);
            nodatas += n == 0;
            if (pulls % 200 == 1) {
                ps2_log("[mpeg] pulls %ld, %ld bytes, %ld empty, pictures %d", pulls, bytes, nodatas, s->pictures);
            }
        }
        if (n) {
            send(s, s->input.data(), n);
            continue;
        }
        if (s->seq_end) {
            // Everything is in the decoder: receive drains the held-back pictures, then
            // reports the end. No Nodata call now, as the IPU makes none after the end code:
            // the player's DMA accounting then keeps the movie "unflushed", so its reader
            // waits for the decoder thread to finish showing the last pictures rather than
            // stopping the display under it.
            continue;
        }
        if (!s->cb[sceMpegCbNodata].func) {
            return; // nobody can supply more
        }
        call_nodata(mp, s); // the reader adds data and re-arms the chain
    }
}

void reset_stream(MpegState* s)
{
    if (s->dec) {
        mpg().reset(s->dec);
    }
    s->have_pending = false;
    s->eof = false;
    s->seq_end = false;
    s->tail = 0xFFFFFFFFu;
    s->pictures = 0;
}

// ---- Program stream demultiplexing ----

struct Ring {
    const unsigned char* top;
    int size;
    int base; // offset of the first byte to read

    unsigned char at(int i) const
    {
        return top[(base + i) % size];
    }
    unsigned char* ptr(int i) const
    {
        return const_cast<unsigned char*>(top) + (base + i) % size;
    }
};

long long read_ts(const Ring& r, int i)
{
    return static_cast<long long>(r.at(i) >> 1 & 7) << 30 | static_cast<long long>(r.at(i + 1)) << 22 | static_cast<long long>(r.at(i + 2) >> 1) << 15
        | static_cast<long long>(r.at(i + 3)) << 7 | static_cast<long long>(r.at(i + 4) >> 1);
}

} // namespace

extern "C" {

// mpeg.cpp's ccDecodeMpeg plays movies only when the decoder library is there.
int PC_MpegDecoderAvailable(void)
{
    // A deterministic run (clock.h) skips movies: they aren't the game's state, and their decoder
    // thread runs flat out, never letting the EE go idle for the run's pacing.
    return mpg().ok && !ps2::deterministic() ? 1 : 0;
}

int sceMpegInit(void)
{
    return 0;
}

int sceMpegCreate(sceMpeg* mp, unsigned char* work_area, int work_area_size)
{
    ps2::HostAllocScope host_alloc;
    (void)work_area;
    (void)work_area_size;
    std::memset(mp, 0, sizeof(*mp));
    auto* s = new (std::nothrow) MpegState {};
    if (!s) {
        return -1;
    }
    s->dec = mpg().ok ? mpg().create() : nullptr;
    s->input.resize(64 * 1024);
    reset_stream(s);
    mp->sys = s;
    ps2::movie_playing(true);
    return 0;
}

int sceMpegDelete(sceMpeg* mp)
{
    ps2::HostAllocScope host_alloc;
    MpegState* s = state_of(mp);
    if (s && s->dec) {
        mpg().destroy(s->dec);
    }
    if (s) {
        ps2::movie_playing(false);
    }
    delete s;
    if (mp) {
        mp->sys = nullptr;
    }
    return 0;
}

sceMpegCallback sceMpegAddCallback(sceMpeg* mp, sceMpegCbType type, sceMpegCallback callback, void* anyData)
{
    MpegState* s = state_of(mp);
    if (!s || static_cast<unsigned int>(type) >= kCallbackTypes) {
        return nullptr;
    }
    sceMpegCallback old = s->cb[type].func;
    s->cb[type].func = callback;
    s->cb[type].data = anyData;
    return old;
}

sceMpegCallback sceMpegAddStrCallback(sceMpeg* mp, sceMpegStrType strType, int ch, sceMpegCallback callback, void* anyData)
{
    MpegState* s = state_of(mp);
    if (!s || static_cast<unsigned int>(strType) >= 10) {
        return nullptr;
    }
    auto id = static_cast<unsigned long long>(stream_id(strType, ch));
    sceMpegCallback old = nullptr;
    int i;
    for (i = 0; i < s->nStr; i++) {
        if (s->str[i].id == id) {
            old = s->str[i].func;
            break;
        }
    }
    if (i < kMaxStrCallbacks) {
        if (i == s->nStr) {
            s->nStr++;
        }
        s->str[i] = StrCallback { id, kStrMap[strType].mask, callback, anyData };
    }
    return old;
}

// Returns the next picture in display order as RGB32 macroblocks (at most `mbcount`).
int sceMpegGetPicture(sceMpeg* mp, sceIpuRGB32* rgb32, int mbcount)
{
    ps2::HostAllocScope host_alloc;
    MpegState* s = state_of(mp);
    if (!s || !s->dec) {
        return -1;
    }
    if (!s->have_pending && !s->eof) {
        decode_next(mp, s);
    }
    if (!s->have_pending) {
        return -1;
    }
    size_t mbs = std::min(s->pending.size() / 256, static_cast<size_t>(std::max(mbcount, 0)));
    std::memcpy(rgb32, s->pending.data(), mbs * sizeof(sceIpuRGB32));
    mp->width = s->pending_w;
    mp->height = s->pending_h;
    mp->frameCount = s->pictures++; // 0 for the first picture (mpeg.cpp sets up its upload then)
    if (trace() && (s->pictures < 4 || s->pictures % 60 == 0)) {
        ps2_log("[mpeg] picture %d (%dx%d)", s->pictures, s->pending_w, s->pending_h);
    }
    decode_next(mp, s); // look ahead, so sceMpegIsEnd is right
    return static_cast<int>(mbs);
}

int sceMpegReset(sceMpeg* mp)
{
    MpegState* s = state_of(mp);
    if (s) {
        reset_stream(s);
    }
    return 1;
}

int sceMpegIsEnd(sceMpeg* mp)
{
    MpegState* s = state_of(mp);
    return !s || !s->dec || (s->eof && !s->have_pending);
}

int sceMpegIsRefBuffEmpty(sceMpeg* mp)
{
    MpegState* s = state_of(mp);
    return !s || !s->have_pending;
}

// Hands each complete PES packet in the ring to its stream's callback. Returns the bytes
// consumed; stops at an incomplete packet or one a callback can't take yet.
int sceMpegDemuxPssRing(sceMpeg* mp, unsigned char* buff, int size, unsigned char* buff_top, int buff_size)
{
    MpegState* s = state_of(mp);
    if (!s || size <= 0 || buff_size <= 0) {
        return size > 0 ? size : 0;
    }
    Ring r { buff_top, buff_size, static_cast<int>(buff - buff_top) };
    int pos = 0;
    while (pos + 4 <= size) {
        if (r.at(pos) != 0 || r.at(pos + 1) != 0 || r.at(pos + 2) != 1) {
            pos++; // resynchronise on the next start code
            continue;
        }
        unsigned char sid = r.at(pos + 3);
        if (sid == 0xB9) { // program end
            pos += 4;
            continue;
        }
        if (sid == 0xBA) { // pack header
            if (pos + 14 > size) {
                break;
            }
            int len = (r.at(pos + 4) & 0xC0) == 0x40 ? 14 + (r.at(pos + 13) & 7) : 12; // MPEG-2 : MPEG-1
            if (pos + len > size) {
                break;
            }
            pos += len;
            continue;
        }
        if (sid < 0xBB) {
            pos++;
            continue;
        }
        if (pos + 6 > size) {
            break;
        }
        int total = 6 + (r.at(pos + 4) << 8 | r.at(pos + 5));
        if (pos + total > size) {
            break;
        }
        bool pes = sid == 0xBD || (sid >= 0xC0 && sid <= 0xEF);
        if (!pes || total < 9 || (r.at(pos + 6) & 0xC0) != 0x80) {
            pos += total; // system header, padding, private 2, or MPEG-1 PES (not in PSS files)
            continue;
        }
        int flags = r.at(pos + 7);
        int hdr = 9 + r.at(pos + 8);
        long long pts = -1, dts = -1;
        if ((flags & 0x80) && hdr >= 14) {
            pts = read_ts(r, pos + 9);
            dts = pts;
        }
        if ((flags & 0x40) && hdr >= 19) {
            dts = read_ts(r, pos + 14);
        }
        if (hdr > total) {
            pos += total;
            continue;
        }
        unsigned long long id = static_cast<unsigned long long>(sid) << 32;
        if (sid == 0xBD && total >= hdr + 4) {
            id |= static_cast<unsigned long long>(r.at(pos + hdr)) << 24 | static_cast<unsigned long long>(r.at(pos + hdr + 1)) << 16
                | static_cast<unsigned long long>(r.at(pos + hdr + 2)) << 8 | r.at(pos + hdr + 3);
        }
        const StrCallback* cb = nullptr;
        for (int i = 0; i < s->nStr; i++) {
            if ((id & s->str[i].mask) == (s->str[i].id & s->str[i].mask) && s->str[i].func) {
                cb = &s->str[i];
                break;
            }
        }
        if (cb) {
            sceMpegCbData d {};
            d.str.type = sceMpegCbStr;
            d.str.header = r.ptr(pos);
            d.str.data = r.ptr(pos + hdr);
            d.str.len = static_cast<unsigned int>(total - hdr);
            d.str.pts = pts;
            d.str.dts = dts;
            if (!cb->func(mp, &d, cb->arg)) {
                break; // no room yet: the packet is offered again next time
            }
        }
        pos += total;
    }
    return pos;
}

} // extern "C"
