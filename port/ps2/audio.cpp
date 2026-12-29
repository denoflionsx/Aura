// See audio.h. Formats: Sony HD bank headers (chunks Vers/Head/Vagi/Smpl/Sset/Prog), BD
// bodies of SPU PS-ADPCM blocks, and SQ sequences (MIDI with an implied-zero-delta flag in
// the last data byte and NRPN 99 loop marks), as on IMOQ_Decomp's asset-research branch.
#include "ps2/clock.h"
#include "ps2/audio.h"
#include "ps2/cdvd.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace ps2::audio {
namespace {

using Blob = std::shared_ptr<const std::vector<uint8_t>>;

constexpr uint32_t kSpuSize = 2 * 1024 * 1024;
constexpr int kVoices = 48;
constexpr int kPorts = 4;
constexpr int kMidiPorts = 3;
constexpr int kBlock = 64;           // frames between sequencer steps
constexpr float kBendRange = 2.0f;  // semitones

std::mutex g_mutex;
std::condition_variable g_stream_cv; // the feeder waits on it while no stream wants data
std::atomic<bool> g_output { false };
std::vector<uint8_t> g_spu(kSpuSize);

// ---- IOP memory ----

struct IopImage {
    uint32_t addr;
    Blob data;
};
std::deque<IopImage> g_iop;

// The image holding IOP address `addr`, and the offset of `addr` in it.
Blob iop_find(uint32_t addr, size_t* offset)
{
    for (auto it = g_iop.rbegin(); it != g_iop.rend(); ++it) {
        if (addr >= it->addr && addr - it->addr < it->data->size()) {
            *offset = addr - it->addr;
            return it->data;
        }
    }
    return nullptr;
}

// Little-endian reads, zero past the end.
struct View {
    const std::vector<uint8_t>* d = nullptr;
    uint8_t u8(size_t p) const { return d && p < d->size() ? (*d)[p] : 0; }
    int8_t s8(size_t p) const { return static_cast<int8_t>(u8(p)); }
    uint16_t u16(size_t p) const { return static_cast<uint16_t>(u8(p) | u8(p + 1) << 8); }
    uint32_t u32(size_t p) const { return u16(p) | static_cast<uint32_t>(u16(p + 2)) << 16; }
};

// ---- HD bank ----

struct Bank {
    Blob blob;
    View v;
    size_t hd = 0;
    uint32_t spu = 0;
    size_t prog = 0, sset = 0, smpl = 0, vagi = 0;

    bool valid() const { return blob != nullptr; }

    // Entry `index` of the indexed chunk at `chunk`, or 0.
    size_t entry(size_t chunk, unsigned index) const
    {
        if (!chunk || index > v.u32(chunk + 12)) {
            return 0;
        }
        int32_t offset = static_cast<int32_t>(v.u32(chunk + 16 + 4 * index));
        return offset < 0 ? 0 : chunk + static_cast<size_t>(offset);
    }
};

bool tag_is(const View& v, size_t p, const char* tag)
{
    for (int i = 0; i < 8; i++) {
        if (v.u8(p + i) != static_cast<uint8_t>(tag[i])) {
            return false;
        }
    }
    return true;
}

Bank parse_bank(Blob blob, size_t hd, uint32_t spu)
{
    Bank b;
    View v { blob.get() };
    if (!tag_is(v, hd, "IECSsreV") || !tag_is(v, hd + 16, "IECSdaeH")) {
        ps2_log("[audio] no HD header at the bank address");
        return b;
    }
    auto chunk = [&](size_t field, const char* tag) -> size_t {
        size_t p = hd + v.u32(hd + field);
        return tag_is(v, p, tag) ? p : 0;
    };
    b.blob = std::move(blob);
    b.v = View { b.blob.get() };
    b.hd = hd;
    b.spu = spu;
    b.prog = chunk(0x24, "IECSgorP");
    b.sset = chunk(0x28, "IECStesS");
    b.smpl = chunk(0x2C, "IECSlpmS");
    b.vagi = chunk(0x30, "IECSigaV");
    return b;
}

// ---- SPU voice ----

// The SPU's envelope stepper (rate 0..127, linear or exponential, up or down).
struct Envelope {
    int rate = 0;
    bool decrease = false;
    bool exponential = false;
    int32_t counter = 0;
    int32_t increment = 0;
    int32_t step = 0;

    void reset(int r, bool dec, bool exp)
    {
        rate = r & 0x7F;
        decrease = dec;
        exponential = exp;
        counter = 0;
        increment = 0x8000;
        int base = 7 - (rate & 3);
        step = dec ? -1 - base : base;
        if (rate < 44) {
            step *= 1 << (11 - (rate >> 2));
        }
        else if (rate >= 48) {
            increment >>= (rate >> 2) - 11;
        }
    }

    int tick(int level)
    {
        int32_t s = step;
        int32_t inc = increment;
        if (exponential) {
            if (decrease) {
                s = (s * level) >> 15;
            }
            else if (level >= 0x6000) {
                if (rate < 40) {
                    s >>= 2;
                }
                else if (rate >= 44) {
                    inc >>= 2;
                }
                else {
                    s >>= 1;
                    inc >>= 1;
                }
            }
        }
        counter += inc;
        if (!(counter & 0x8000)) {
            return level;
        }
        counter = 0;
        return std::clamp(level + s, 0, 0x7FFF);
    }
};

enum class Phase { Off, Attack, Decay, Sustain, Release };

struct Voice {
    Phase phase = Phase::Off;
    int port = 0, ch = 0, note = 0, id = -1;
    uint64_t age = 0;
    bool held = false; // released while the sustain pedal is down

    // Sample stream.
    uint32_t addr = 0, loop_addr = 0;
    uint8_t flags = 0;
    int16_t decoded[28] = {};
    int pos = 28;
    int32_t h1 = 0, h2 = 0;
    float hist[4] = {};
    uint32_t counter = 0;
    uint32_t pitch = 0x1000;
    bool ending = false; // the last block was played

    // Envelope.
    uint16_t adsr1 = 0, adsr2 = 0;
    int level = 0;
    Envelope env;

    // Synthesizer parameters.
    float semis = 0;   // pitch relative to the sample's rate, before bend
    float rate = 1;    // sample rate / output rate
    float gain = 1;    // bank volumes
    float velocity = 1;
    int pan = 0;       // bank pan offsets, added to the channel's or the key's pan
    int key_pan = -1;  // set by 0xFD 0x01, replacing the channel's
};

const int kFilter[5][2] = { { 0, 0 }, { 60, 0 }, { 115, -52 }, { 98, -55 }, { 122, -60 } };

void decode_block(Voice& v)
{
    const uint8_t* b = &g_spu[v.addr & (kSpuSize - 16)];
    int shift = b[0] & 15;
    int filter = std::min(b[0] >> 4, 4);
    v.flags = b[1];
    if (v.flags & 4) {
        v.loop_addr = v.addr;
    }
    if (shift > 12) {
        shift = 9;
    }
    int k0 = kFilter[filter][0], k1 = kFilter[filter][1];
    for (int i = 0; i < 28; i++) {
        int nibble = (b[2 + i / 2] >> ((i & 1) * 4)) & 15;
        int32_t s = static_cast<int16_t>(nibble << 12) >> shift;
        s += (v.h1 * k0 + v.h2 * k1 + 32) >> 6;
        s = std::clamp(s, -32768, 32767);
        v.decoded[i] = static_cast<int16_t>(s);
        v.h2 = v.h1;
        v.h1 = s;
    }
    v.pos = 0;
}

// The next raw sample; ends the voice after a final block without a loop.
float next_sample(Voice& v)
{
    if (v.pos >= 28) {
        if (v.ending) {
            v.phase = Phase::Off;
            return 0;
        }
        decode_block(v);
    }
    float s = v.decoded[v.pos++];
    if (v.pos == 28) {
        if (v.flags & 1) {
            if (v.flags & 2) {
                v.addr = v.loop_addr;
            }
            else {
                v.ending = true;
            }
        }
        else {
            v.addr += 16;
        }
    }
    return s;
}

void enter(Voice& v, Phase p)
{
    v.phase = p;
    switch (p) {
    case Phase::Attack:
        v.env.reset(v.adsr1 >> 8, false, v.adsr1 & 0x8000);
        break;
    case Phase::Decay:
        v.env.reset(((v.adsr1 >> 4) & 15) << 2, true, true);
        break;
    case Phase::Sustain:
        v.env.reset(v.adsr2 >> 6, v.adsr2 & 0x4000, v.adsr2 & 0x8000);
        break;
    case Phase::Release:
        v.env.reset((v.adsr2 & 0x1F) << 2, true, v.adsr2 & 0x20);
        break;
    case Phase::Off:
        break;
    }
}

void tick_envelope(Voice& v)
{
    v.level = v.env.tick(v.level);
    switch (v.phase) {
    case Phase::Attack:
        if (v.level >= 0x7FFF) {
            enter(v, Phase::Decay);
        }
        break;
    case Phase::Decay:
        if (v.level <= std::min(((v.adsr1 & 15) + 1) * 0x800, 0x7FFF)) {
            enter(v, Phase::Sustain);
        }
        break;
    case Phase::Release:
        if (v.level == 0) {
            v.phase = Phase::Off;
        }
        break;
    default:
        break;
    }
}

// ---- Synthesizer ----

struct Channel {
    uint8_t program = 0;
    uint8_t volume = 127;
    uint8_t expression = 127;
    uint8_t pan = 64;
    bool sustain = false;
    int bend = 0; // -8192..8191
    uint8_t nrpn = 127;
};

struct Port {
    Bank bank;
    float volume = 1.0f;
    Channel ch[16];
    // Running status of the MIDI input.
    uint8_t status = 0;
    std::vector<uint8_t> partial;
};

Voice g_voice[kVoices];
Port g_port[kPorts];
uint64_t g_age = 0;
float g_master[2] = { 1.0f, 1.0f };
bool g_stereo = true;

void update_pitch(Voice& v)
{
    const Channel& c = g_port[v.port].ch[v.ch];
    float semis = v.semis + c.bend * (kBendRange / 8192.0f);
    double ratio = v.rate * std::exp2(semis / 12.0);
    v.pitch = static_cast<uint32_t>(std::clamp(std::lround(ratio * 4096.0), 0L, 0x3FFFL));
}

void release(Voice& v)
{
    if (v.phase != Phase::Off && v.phase != Phase::Release) {
        enter(v, Phase::Release);
    }
}

Voice& allocate()
{
    Voice* best = nullptr;
    for (Voice& v : g_voice) {
        if (v.phase == Phase::Off) {
            return v;
        }
    }
    // Steal the quietest releasing voice, else the oldest.
    for (Voice& v : g_voice) {
        if (v.phase == Phase::Release && (!best || v.level < best->level)) {
            best = &v;
        }
    }
    if (!best) {
        best = &g_voice[0];
        for (Voice& v : g_voice) {
            if (v.age < best->age) {
                best = &v;
            }
        }
    }
    return *best;
}

void note_off(int port, int ch, int note, int id)
{
    Channel& c = g_port[port].ch[ch];
    for (Voice& v : g_voice) {
        if (v.phase != Phase::Off && v.phase != Phase::Release && v.port == port && v.ch == ch && v.note == note && (id < 0 || v.id == id)) {
            if (c.sustain) {
                v.held = true;
            }
            else {
                release(v);
            }
        }
    }
}

void note_on(int port, int ch, int note, int velocity, int id)
{
    if (velocity == 0) {
        note_off(port, ch, note, id);
        return;
    }
    // A key struck again replaces its sounding voices.
    for (Voice& v : g_voice) {
        if (v.phase != Phase::Off && v.port == port && v.ch == ch && v.note == note && v.id == id) {
            release(v);
        }
    }
    const Bank& b = g_port[port].bank;
    if (!b.valid()) {
        return;
    }
    const View& d = b.v;
    const Channel& c = g_port[port].ch[ch];
    size_t prog = b.entry(b.prog, c.program);
    if (!prog) {
        return;
    }
    size_t splits = prog + d.u32(prog);
    int nsplit = d.u8(prog + 4), split_size = d.u8(prog + 5);
    float prog_vol = d.u8(prog + 6) / 127.0f;
    int prog_pan = d.u8(prog + 7) - 64;
    int prog_transpose = d.s8(prog + 8), prog_detune = d.s8(prog + 9);
    for (int i = 0; i < nsplit; i++) {
        size_t s = splits + static_cast<size_t>(i) * split_size;
        if (note < d.u8(s + 2) || note > d.u8(s + 4)) {
            continue;
        }
        size_t set = b.entry(b.sset, d.u16(s));
        if (!set || velocity < d.u8(set + 1) || velocity > d.u8(set + 2)) {
            continue;
        }
        float split_vol = d.u8(s + 16) / 127.0f;
        int split_pan = d.u8(s + 17) - 64;
        int split_transpose = d.s8(s + 18), split_detune = d.s8(s + 19);
        int nsample = d.u8(set + 3);
        for (int j = 0; j < nsample; j++) {
            size_t sm = b.entry(b.smpl, d.u16(set + 4 + 2 * j));
            if (!sm || velocity < d.u8(sm + 2) || velocity > d.u8(sm + 4)) {
                continue;
            }
            size_t vag = b.entry(b.vagi, d.u16(sm));
            if (!vag) {
                continue;
            }
            Voice& v = allocate();
            v = Voice {};
            v.port = port;
            v.ch = ch;
            v.note = note;
            v.id = id;
            v.age = ++g_age;
            v.addr = (b.spu + d.u32(vag)) & (kSpuSize - 16);
            v.loop_addr = v.addr;
            v.adsr1 = d.u16(sm + 18);
            v.adsr2 = d.u16(sm + 20);
            v.rate = d.u16(vag + 4) / static_cast<float>(kRate);
            v.semis = static_cast<float>(note - d.u8(sm + 11) + prog_transpose + split_transpose)
                + (prog_detune + split_detune + d.s8(sm + 12)) / 128.0f;
            v.gain = prog_vol * split_vol * (d.u8(sm + 16) / 127.0f);
            v.velocity = velocity / 127.0f;
            v.pan = prog_pan + split_pan + (d.u8(sm + 13) - 64);
            update_pitch(v);
            enter(v, Phase::Attack);
        }
    }
}

void reset_port_channels(int port)
{
    for (Channel& c : g_port[port].ch) {
        c = Channel {};
    }
    for (Voice& v : g_voice) {
        if (v.port == port) {
            release(v);
        }
    }
}

void control(int port, int ch, int cc, int value)
{
    Channel& c = g_port[port].ch[ch];
    switch (cc) {
    case 7:
        c.volume = static_cast<uint8_t>(value);
        break;
    case 10:
        c.pan = static_cast<uint8_t>(value);
        break;
    case 11:
        c.expression = static_cast<uint8_t>(value);
        break;
    case 64:
        c.sustain = value >= 64;
        if (!c.sustain) {
            for (Voice& v : g_voice) {
                if (v.held && v.port == port && v.ch == ch) {
                    v.held = false;
                    release(v);
                }
            }
        }
        break;
    case 120: // all sound off
    case 123: // all notes off
        for (Voice& v : g_voice) {
            if (v.port == port && v.ch == ch) {
                release(v);
            }
        }
        break;
    case 121: // reset controllers
        c.volume = 127;
        c.expression = 127;
        c.pan = 64;
        c.bend = 0;
        c.sustain = false;
        break;
    default:
        break;
    }
}

void bend(int port, int ch, int value)
{
    g_port[port].ch[ch].bend = value - 8192;
    for (Voice& v : g_voice) {
        if (v.phase != Phase::Off && v.port == port && v.ch == ch) {
            update_pitch(v);
        }
    }
}

// One channel message (status, then 1 or 2 data bytes).
void channel_message(int port, uint8_t status, const uint8_t* d)
{
    int ch = status & 15;
    switch (status >> 4) {
    case 0x8:
        note_off(port, ch, d[0], -1);
        break;
    case 0x9:
        note_on(port, ch, d[0], d[1], -1);
        break;
    case 0xB:
        control(port, ch, d[0], d[1]);
        break;
    case 0xC:
        g_port[port].ch[ch].program = d[0];
        break;
    case 0xE:
        bend(port, ch, d[0] | d[1] << 7);
        break;
    default:
        break;
    }
}

// Sony's extended messages from the game: 0xF9 (5 bytes) and 0xFD (7 bytes).
void sony_message(int port, const uint8_t* m)
{
    int ch = m[2] & 15;
    if (m[0] == 0xF9) {
        if (m[1] == 1) { // channel panpot (3D sound effects)
            g_port[port].ch[ch].pan = m[3] & 0x7F;
        }
        // m[1] == 2 (sounds behind the camera) has no effect here.
    }
    else if (m[0] == 0xFD) { // a key with an id (looping effects)
        int note = m[3] & 0x7F, id = m[4];
        switch (m[1]) {
        case 0x10: // key on, or off with velocity 0
            note_on(port, ch, note, m[5] & 0x7F, id);
            break;
        case 0x00: // velocity (volume by distance)
        case 0x01: // panpot
            for (Voice& v : g_voice) {
                if (v.phase != Phase::Off && v.port == port && v.ch == ch && v.note == note && v.id == id) {
                    if (m[1] == 0) {
                        v.velocity = (m[5] & 0x7F) / 127.0f;
                    }
                    else {
                        v.key_pan = m[5] & 0x7F;
                    }
                }
            }
            break;
        default: // 0x02: behind the camera; no effect here
            break;
        }
    }
}

int message_size(uint8_t status)
{
    switch (status >> 4) {
    case 0x8: // note off without velocity in the msin stream, as libmsin puts it
    case 0xC:
    case 0xD:
        return 2;
    case 0x9:
    case 0xA:
    case 0xB:
    case 0xE:
        return 3;
    default:
        break;
    }
    switch (status) {
    case 0xF9:
        return 5;
    case 0xFD:
        return 7;
    default:
        return 0;
    }
}

// ---- Sequencer ----

const int kDataBytes[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 2, 2, 1, 1, 2, 0 };

struct Sequence {
    Blob blob;
    View v;
    size_t start = 0, end = 0; // event data
    int resolution = 480;
    bool loaded = false;
    bool playing = false;
    // Position.
    size_t pos = 0;
    uint8_t status = 0;
    bool delta_next = true;
    double wait = 0;   // ticks until the next event
    double tempo = 500000.0;
    // Loop (NRPN 99: 0 = start, 1 = end; data entry = count, 0 = forever).
    size_t loop_pos = 0;
    uint8_t loop_status = 0;
    bool loop_delta_next = true;
    int loop_left = -1;
};

Sequence g_seq[kMidiPorts];

uint32_t read_vlq(const Sequence& s, size_t* p)
{
    uint32_t value = 0;
    for (int i = 0; i < 4 && *p < s.end; i++) {
        uint8_t b = s.v.u8((*p)++);
        value = value << 7 | (b & 0x7F);
        if (!(b & 0x80)) {
            break;
        }
    }
    return value;
}

void read_delta(Sequence& s)
{
    s.wait += s.delta_next ? read_vlq(s, &s.pos) : 0;
}

// Runs the event at s.pos; returns false at the end of the sequence.
bool sequence_event(Sequence& s, int port)
{
    if (s.pos >= s.end) {
        return false;
    }
    uint8_t b = s.v.u8(s.pos);
    if (b == 0xFF) {
        uint8_t kind = s.v.u8(s.pos + 1), size = s.v.u8(s.pos + 2);
        if (kind == 0x51 && size == 3) {
            uint32_t t = s.v.u8(s.pos + 3) << 16 | s.v.u8(s.pos + 4) << 8 | s.v.u8(s.pos + 5);
            if (t) {
                s.tempo = t;
            }
        }
        s.pos += 3u + size;
        s.status = 0;
        s.delta_next = true;
        return kind != 0x2F;
    }
    if (b & 0x80) {
        s.status = b;
        s.pos++;
    }
    int count = kDataBytes[s.status >> 4];
    if (!count) {
        return false;
    }
    uint8_t d[2] = { s.v.u8(s.pos), count > 1 ? s.v.u8(s.pos + 1) : uint8_t(0) };
    s.pos += count;
    s.delta_next = !(d[count - 1] & 0x80);
    d[count - 1] &= 0x7F;
    int ch = s.status & 15;
    if (s.status >> 4 == 0x8) {
        note_off(port, ch, d[0], -1);
        return true;
    }
    if (s.status >> 4 == 0xB) {
        Channel& c = g_port[port].ch[ch];
        if (d[0] == 99) {
            c.nrpn = d[1];
            return true;
        }
        if (d[0] == 6 && (c.nrpn == 0 || c.nrpn == 1)) {
            if (c.nrpn == 0) {
                s.loop_pos = s.pos;
                s.loop_status = s.status;
                s.loop_delta_next = s.delta_next;
                s.loop_left = d[1] ? d[1] : -1;
            }
            else if (s.loop_pos && (s.loop_left < 0 || --s.loop_left > 0)) {
                s.pos = s.loop_pos;
                s.status = s.loop_status;
                s.delta_next = s.loop_delta_next;
            }
            c.nrpn = 127;
            return true;
        }
    }
    channel_message(port, s.status, d);
    return true;
}

void sequence_rewind(Sequence& s)
{
    s.pos = s.start;
    s.status = 0;
    s.delta_next = true;
    s.wait = 0;
    s.tempo = 500000.0;
    s.loop_pos = 0;
    s.loop_left = -1;
    read_delta(s);
}

void sequence_advance(int index, int frames)
{
    Sequence& s = g_seq[index];
    if (!s.playing) {
        return;
    }
    int port = index + 1;
    s.wait -= frames * (s.resolution * 1e6 / s.tempo) / kRate;
    int guard = 0;
    while (s.playing && s.wait <= 0 && guard++ < 4096) {
        if (!sequence_event(s, port)) {
            s.playing = false;
            break;
        }
        read_delta(s);
    }
}

void sequence_stop(int index)
{
    g_seq[index].playing = false;
    int port = index + 1;
    for (Voice& v : g_voice) {
        if (v.port == port) {
            release(v);
        }
    }
}

// ---- Streams ----

// A ring of stereo frames.
struct Ring {
    std::vector<int16_t> data;
    size_t read = 0, count = 0;

    explicit Ring(size_t frames) : data(frames * 2) {}
    size_t capacity() const { return data.size() / 2; }
    size_t space() const { return capacity() - count; }
    void clear() { read = count = 0; }
    void push(int16_t l, int16_t r)
    {
        size_t w = (read + count) % capacity();
        data[w * 2] = l;
        data[w * 2 + 1] = r;
        count++;
    }
    bool pop(int16_t* l, int16_t* r)
    {
        if (!count) {
            return false;
        }
        *l = data[read * 2];
        *r = data[read * 2 + 1];
        read = (read + 1) % capacity();
        count--;
        return true;
    }
};

struct Stream {
    bool active = false;
    uint32_t generation = 0;
    uint32_t lsn = 0;
    uint32_t file_size = 0;
    uint32_t offset = 0, size = 0;
    uint32_t done = 0; // bytes read so far
    int channels = 1;
    bool loop = false;
    bool eof = false;
    float vol[2] = { 1, 1 };
    Ring ring { kRate };
};

Stream g_stream;
Ring g_pcm { kRate * 8 };
std::atomic<bool> g_pcm_playing { false };
std::atomic<size_t> g_pcm_queued_atomic { 0 };
Ring g_movie { kRate * 4 };      // the movie player's sound (movie.cpp)
bool g_movie_playing = false;
uint64_t g_movie_played = 0;     // its frames mixed: the movie's clock

// SPU2 block transfer playing a loop from IOP memory (the movie player's PCM): 1024-byte
// blocks of 256 left then 256 right samples. Without an output device the position follows
// the wall clock, so the game's refill logic still sees playback advance.
struct Block {
    bool playing = false;
    const uint8_t* ring = nullptr;
    uint32_t frames = 0; // ring length in stereo frames
    uint32_t pos = 0; // next frame
    float vol[2] = { 1, 1 };
    std::chrono::steady_clock::time_point clock;
    double clock_frac = 0;
};
Block g_block;

void block_follow_clock()
{
    Block& b = g_block;
    if (!b.playing || g_output || !b.frames) {
        return;
    }
    auto now = ps2::clock_now(); // (the runtime's clock: virtual in a deterministic run)
    double f = std::chrono::duration<double>(now - b.clock).count() * kRate + b.clock_frac;
    b.clock = now;
    auto whole = static_cast<uint64_t>(f);
    b.clock_frac = f - static_cast<double>(whole);
    b.pos = static_cast<uint32_t>((b.pos + whole) % b.frames);
}

// Reads ahead the disc stream on its own thread, so render() never waits for the disc.
void feeder()
{
    std::vector<uint8_t> sectors;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        uint32_t generation, lsn, pos, want;
        int channels;
        {
            std::unique_lock<std::mutex> lock(g_mutex);
            Stream& s = g_stream;
            if (!s.active || s.eof) {
                // Nothing to read until a stream plays (it polled every 5 ms for ever before).
                g_stream_cv.wait(lock, [&] { return s.active && !s.eof; });
                continue;
            }
            int frame_bytes = 2 * s.channels;
            size_t space = s.ring.space();
            if (space < 8192) {
                continue;
            }
            if (s.done >= s.size) {
                if (!s.loop || !s.size) {
                    s.eof = true;
                    continue;
                }
                s.done = 0;
            }
            generation = s.generation;
            lsn = s.lsn;
            pos = s.offset + s.done;
            want = std::min<uint32_t>(static_cast<uint32_t>(space) * frame_bytes, 64 * 1024);
            want = std::min(want, s.size - s.done);
            want -= want % frame_bytes;
            channels = s.channels;
            if (!want) {
                s.eof = !s.loop;
                s.done = s.size;
                continue;
            }
        }
        uint32_t first = pos / 2048;
        uint32_t last = (pos + want - 1) / 2048;
        sectors.resize((last - first + 1) * 2048);
        if (!cdvd_read_sectors(lsn + first, last - first + 1, sectors.data())) {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_stream.generation == generation) {
                g_stream.eof = true;
            }
            continue;
        }
        const uint8_t* p = sectors.data() + (pos - first * 2048);
        std::lock_guard<std::mutex> lock(g_mutex);
        Stream& s = g_stream;
        if (!s.active || s.generation != generation) {
            continue;
        }
        for (uint32_t i = 0; i + 2 * channels <= want; i += 2 * channels) {
            int16_t l = static_cast<int16_t>(p[i] | p[i + 1] << 8);
            int16_t r = channels == 2 ? static_cast<int16_t>(p[i + 2] | p[i + 3] << 8) : l;
            s.ring.push(l, r);
        }
        s.done += want;
    }
}

std::atomic<bool> g_feeder_started { false };

// ---- Mixing ----

// Linear up to 0.75, then a smooth knee towards full scale instead of hard clipping.
float soft_clip(float x)
{
    float a = std::abs(x);
    if (a <= 0.75f) {
        return x;
    }
    float y = 0.75f + 0.25f * std::tanh((a - 0.75f) / 0.25f);
    return x < 0 ? -y : y;
}

void mix_block(float* out, int frames)
{
    for (int i = 0; i < kMidiPorts; i++) {
        sequence_advance(i, frames);
    }
    std::fill(out, out + frames * 2, 0.0f);
    for (Voice& v : g_voice) {
        if (v.phase == Phase::Off) {
            continue;
        }
        const Port& p = g_port[v.port];
        const Channel& c = p.ch[v.ch];
        int pan = std::clamp(v.pan + (v.key_pan >= 0 ? v.key_pan : c.pan), 0, 127);
        float gain = 0.5f / 32768.0f * v.gain * v.velocity * p.volume * (c.volume / 127.0f) * (c.expression / 127.0f);
        float gl = gain * std::min(1.0f, (127 - pan) / 63.5f);
        float gr = gain * std::min(1.0f, pan / 63.5f);
        for (int f = 0; f < frames && v.phase != Phase::Off; f++) {
            v.counter += v.pitch;
            while (v.counter >= 0x1000) {
                v.counter -= 0x1000;
                v.hist[0] = v.hist[1];
                v.hist[1] = v.hist[2];
                v.hist[2] = v.hist[3];
                v.hist[3] = next_sample(v);
                if (v.phase == Phase::Off) {
                    break;
                }
            }
            if (v.phase == Phase::Off) {
                break;
            }
            // Cubic Hermite between hist[1] and hist[2].
            float t = (v.counter & 0xFFF) / 4096.0f;
            float a = v.hist[0], b = v.hist[1], cc = v.hist[2], d = v.hist[3];
            float c1 = 0.5f * (cc - a);
            float c2 = a - 2.5f * b + 2.0f * cc - 0.5f * d;
            float c3 = 0.5f * (d - a) + 1.5f * (b - cc);
            float s = ((c3 * t + c2) * t + c1) * t + b;
            tick_envelope(v);
            float e = s * v.level / 32767.0f;
            out[f * 2] += e * gl;
            out[f * 2 + 1] += e * gr;
        }
    }
    if (g_stream.active) {
        for (int f = 0; f < frames; f++) {
            int16_t l, r;
            if (!g_stream.ring.pop(&l, &r)) {
                if (g_stream.eof) {
                    g_stream.active = false;
                }
                break;
            }
            out[f * 2] += l / 32768.0f * g_stream.vol[0];
            out[f * 2 + 1] += r / 32768.0f * g_stream.vol[1];
        }
    }
    if (g_block.playing && g_block.frames) {
        Block& b = g_block;
        for (int f = 0; f < frames; f++) {
            const uint8_t* blk = b.ring + (b.pos / 256) * 1024 + (b.pos % 256) * 2;
            auto l = static_cast<int16_t>(blk[0] | blk[1] << 8);
            auto r = static_cast<int16_t>(blk[512] | blk[513] << 8);
            out[f * 2] += l / 32768.0f * b.vol[0];
            out[f * 2 + 1] += r / 32768.0f * b.vol[1];
            b.pos = (b.pos + 1) % b.frames;
        }
    }
    if (g_pcm_playing) {
        for (int f = 0; f < frames; f++) {
            int16_t l, r;
            if (!g_pcm.pop(&l, &r)) {
                break;
            }
            out[f * 2] += l / 32768.0f;
            out[f * 2 + 1] += r / 32768.0f;
        }
        g_pcm_queued_atomic.store(g_pcm.count, std::memory_order_relaxed);
    }
    if (g_movie_playing) {
        for (int f = 0; f < frames; f++) {
            int16_t l, r;
            if (!g_movie.pop(&l, &r)) {
                break;
            }
            out[f * 2] += l / 32768.0f;
            out[f * 2 + 1] += r / 32768.0f;
            g_movie_played++;
        }
    }
    for (int f = 0; f < frames; f++) {
        float l = out[f * 2] * g_master[0];
        float r = out[f * 2 + 1] * g_master[1];
        if (!g_stereo) {
            l = r = 0.5f * (l + r);
        }
        out[f * 2] = soft_clip(l);
        out[f * 2 + 1] = soft_clip(r);
    }
}

} // namespace

void render(float* out, int frames)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    while (frames > 0) {
        int n = std::min(frames, kBlock);
        mix_block(out, n);
        out += n * 2;
        frames -= n;
    }
}

void set_output_active(bool active)
{
    g_output = active;
}

void iop_store(uint32_t addr, std::vector<uint8_t> data)
{
    auto blob = std::make_shared<const std::vector<uint8_t>>(std::move(data));
    std::lock_guard<std::mutex> lock(g_mutex);
    g_iop.push_back({ addr, std::move(blob) });
    while (g_iop.size() > 8) {
        g_iop.pop_front(); // banks and sequences keep their own references
    }
}

void spu_store(uint32_t addr, const uint8_t* data, size_t size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (addr >= kSpuSize) {
        return;
    }
    size = std::min<size_t>(size, kSpuSize - addr);
    std::memcpy(&g_spu[addr], data, size);
}

void set_port_bank(int port, uint32_t hd_addr, uint32_t spu_addr)
{
    if (port < 0 || port >= kPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    size_t offset = 0;
    Blob blob = iop_find(hd_addr, &offset);
    if (!blob) {
        ps2_log("[audio] port %d: no bank loaded at IOP 0x%X", port, hd_addr);
        return;
    }
    g_port[port].bank = parse_bank(std::move(blob), offset, spu_addr);
}

void set_port_volume(int port, int volume)
{
    if (port < 0 || port >= kPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_port[port].volume = std::max(0, volume) / 256.0f;
}

void midi_input(int port, const uint8_t* data, size_t size)
{
    if (port < 0 || port >= kPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Port& p = g_port[port];
    for (size_t i = 0; i < size; i++) {
        uint8_t b = data[i];
        if (b & 0x80) {
            p.partial.assign(1, b);
            if (b < 0xF0) {
                p.status = b;
            }
        }
        else if (p.partial.empty()) {
            if (!p.status) {
                continue;
            }
            p.partial.assign(1, p.status);
            p.partial.push_back(b);
        }
        else {
            p.partial.push_back(b);
        }
        uint8_t status = p.partial[0];
        if (status == 0xF0) { // system exclusive: skipped up to 0xF7
            if (b == 0xF7) {
                p.partial.clear();
            }
            continue;
        }
        int need = message_size(status);
        if (!need) {
            p.partial.clear();
            continue;
        }
        if (static_cast<int>(p.partial.size()) < need) {
            continue;
        }
        if (status >= 0xF0) {
            sony_message(port, p.partial.data());
        }
        else if (status >> 4 == 0x8) {
            note_off(port, status & 15, p.partial[1], -1);
        }
        else {
            channel_message(port, status, p.partial.data() + 1);
        }
        p.partial.clear();
    }
}

void all_sound_off()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    for (Sequence& s : g_seq) {
        s.playing = false;
    }
    for (Voice& v : g_voice) {
        v.phase = Phase::Off;
    }
}

void set_master_volume(int left, int right)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_master[0] = std::clamp(left, 0, 0x3FFF) / 16383.0f;
    g_master[1] = std::clamp(right, 0, 0x3FFF) / 16383.0f;
}

void set_stereo(bool stereo)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_stereo = stereo;
}

void set_sequence(int midi_port, uint32_t addr)
{
    if (midi_port < 0 || midi_port >= kMidiPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Sequence& s = g_seq[midi_port];
    s = Sequence {};
    size_t offset = 0;
    Blob blob = iop_find(addr, &offset);
    if (!blob) {
        ps2_log("[audio] MIDI port %d: no sequence loaded at IOP 0x%X", midi_port, addr);
        return;
    }
    View v { blob.get() };
    size_t midi = offset + 48;
    if (!tag_is(v, offset, "IECSsreV") || !tag_is(v, midi, "IECSidiM")) {
        ps2_log("[audio] MIDI port %d: no SQ sequence at IOP 0x%X", midi_port, addr);
        return;
    }
    size_t block = midi + v.u32(midi + 16);
    s.start = block + v.u32(block);
    s.resolution = v.u16(block + 4) ? v.u16(block + 4) : 480;
    s.end = std::min<size_t>(blob->size(), midi + v.u32(midi + 8));
    s.blob = std::move(blob);
    s.v = View { s.blob.get() };
    s.loaded = s.start < s.end;
}

void play_sequence(int midi_port)
{
    if (midi_port < 0 || midi_port >= kMidiPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Sequence& s = g_seq[midi_port];
    if (!s.loaded) {
        return;
    }
    reset_port_channels(midi_port + 1);
    sequence_rewind(s);
    s.playing = true;
}

void stop_sequence(int midi_port)
{
    if (midi_port < 0 || midi_port >= kMidiPorts) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    sequence_stop(midi_port);
}

void switch_sequences(int play_type)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    const bool field = g_seq[0].playing, battle = g_seq[1].playing;
    int start;
    if (play_type == 0 || play_type == 1) {
        if (field == battle) {
            return;
        }
        start = field ? 1 : 0;
    }
    else if (play_type == 2 && !battle) {
        start = 1;
    }
    else {
        return;
    }
    Sequence& s = g_seq[start];
    if (s.loaded) {
        reset_port_channels(start + 1);
        sequence_rewind(s);
        s.playing = true;
    }
}

unsigned sequence_status()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    unsigned bits = 0;
    for (int i = 0; i < kMidiPorts; i++) {
        if (g_seq[i].playing) {
            bits |= 1u << i;
        }
    }
    return bits;
}

void stream_play(uint32_t lsn, uint32_t file_size, uint32_t offset, uint32_t size, int channels, bool loop, float left, float right)
{
    if (!g_feeder_started.exchange(true)) {
        std::thread(feeder).detach();
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Stream& s = g_stream;
    s.generation++;
    s.lsn = lsn;
    s.file_size = file_size;
    s.offset = std::min(offset, file_size);
    s.size = std::min(size, file_size - s.offset);
    s.done = 0;
    s.channels = channels == 2 ? 2 : 1;
    s.loop = loop;
    s.eof = false;
    s.vol[0] = left;
    s.vol[1] = right;
    s.ring.clear();
    s.active = true;
    g_stream_cv.notify_one();
}

void stream_stop()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_stream.generation++;
    g_stream.active = false;
    g_stream.ring.clear();
}

void pcm_reset()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pcm.clear();
    g_pcm_playing = false;
    g_pcm_queued_atomic.store(0, std::memory_order_relaxed);
}

void movie_start()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_movie.clear();
    g_movie_played = 0;
    g_movie_playing = true;
}

void movie_stop()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_movie.clear();
    g_movie_playing = false;
}

size_t movie_push(const int16_t* lr, size_t frames)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    size_t n = std::min(frames, g_movie.space());
    for (size_t i = 0; i < n; i++) {
        g_movie.push(lr[i * 2], lr[i * 2 + 1]);
    }
    return n;
}

size_t movie_queued()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_movie.count;
}

uint64_t movie_played()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_movie_played;
}

bool output_active()
{
    return g_output;
}

void pcm_start()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pcm_playing = true;
}

void pcm_stop()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pcm_playing = false;
    g_pcm.clear();
    g_pcm_queued_atomic.store(0, std::memory_order_relaxed);
}

void block_play(const uint8_t* ring, uint32_t size, uint32_t start)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Block& b = g_block;
    b.ring = ring;
    b.frames = size / 1024 * 256;
    b.pos = b.frames ? start / 1024 * 256 % b.frames : 0;
    b.playing = b.frames != 0;
    b.clock = ps2::clock_now();
    b.clock_frac = 0;
}

uint32_t block_position()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    block_follow_clock();
    return g_block.pos / 256 * 1024;
}

uint32_t block_stop()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    block_follow_clock();
    g_block.playing = false;
    return g_block.pos / 256 * 1024;
}

void set_input_volume(float left, float right)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_block.vol[0] = left;
    g_block.vol[1] = right;
}

// A 1024-byte block (256 left samples, then 256 right) onto g_pcm; g_mutex held.
static void pcm_queue_block(const uint8_t* block)
{
    for (int i = 0; i < 256; i++) {
        int16_t l = static_cast<int16_t>(block[i * 2] | block[i * 2 + 1] << 8);
        int16_t r = static_cast<int16_t>(block[512 + i * 2] | block[512 + i * 2 + 1] << 8);
        g_pcm.push(l, r);
    }
    g_pcm_queued_atomic.store(g_pcm.count, std::memory_order_relaxed);
}

void pcm_push(const uint8_t* block)
{
    // Dynamic timestep: ccStream::PlaySceneMain paces the cutscene by the clock itself, so the push never waits.
    if (ps2::timestep_dynamic_enabled()) {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_output) {
            return;
        }
        if (g_pcm.space() < 256) { // (a stalled device: the oldest block makes room)
            g_pcm.read = (g_pcm.read + 256) % g_pcm.capacity();
            g_pcm.count -= 256;
        }
        pcm_queue_block(block);
        return;
    }
    // The IOP takes blocks only as fast as it plays them, and the cutscene is paced by that:
    // its frames carry 1/30 s of audio each, and in parts the game would otherwise run at up
    // to 60 fps. While playing, at most kPlayingQueue frames stay queued and the push waits
    // for room (as the RPC did). Before playback starts the whole prebuffer is taken.
    constexpr size_t kPlayingQueue = kRate * 15 / 100; // 0.15 s
    auto start = std::chrono::steady_clock::now();
    for (bool logged = false;;) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (!g_output) {
                return;
            }
            bool room = g_pcm_playing ? g_pcm.count + 256 <= kPlayingQueue : g_pcm.space() >= 256;
            bool give_up = std::chrono::steady_clock::now() - start > std::chrono::seconds(1); // a stalled device
            if (room || (give_up && g_pcm.space() >= 256)) {
                pcm_queue_block(block);
                return;
            }
            if (!g_pcm_playing || give_up) {
                return;
            }
            if (!logged && give_up) {
                logged = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

} // namespace ps2::audio

extern "C" int PC_PcmClockActive(void)
{
    using namespace ps2::audio;
    return g_output.load(std::memory_order_relaxed) && g_pcm_playing.load(std::memory_order_relaxed) && ps2::timestep_sim_fps() == 0.0;
}

extern "C" unsigned int PC_PcmQueuedFrames(void)
{
    return static_cast<unsigned int>(ps2::audio::g_pcm_queued_atomic.load(std::memory_order_relaxed));
}
