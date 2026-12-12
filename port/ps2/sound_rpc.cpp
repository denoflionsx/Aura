// The game's IOP sound modules as RPC services, driving port/ps2/audio.cpp:
//   0x12346, 0x12347  SNDBASE.IRX: banks, the hardware synthesizer, the SQ sequencer
//   0x12348           SEWORDS.IRX: streamed voice and BGM from VOICE/*.BIN
//   0x12349           SEWORDS.IRX: cutscene PCM sent from the EE in blocks
// plus libsdr's sceSdRemote (master volume) and the MIDI stream (libmsin) the game DMAs
// to the IOP every frame for its sound effects.
//
// Commands arrive as the RPC function number (sndSYS.CPP). Those with bit 0x1000 send a
// 64-byte structure; the rest send their argument in word 0. The reply's word 0 is the result.
#include "ps2/audio.h"
#include "ps2/cdvd.h"
#include "ps2/iop.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include "sifrpc.h"

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {

// SND_DATALOAD (sndSYS.CPP): load a bank from SNDDATA.BIN into IOP and sound memory.
struct DataLoad {
    uint32_t iopAddr;
    uint32_t ofs;
    uint32_t hdSize;
    uint32_t bdSize;
    uint32_t sqSize;
    uint32_t spuAddr;
    char name[0x28];
};

// CCSND_ADD: the bank a synthesizer port plays.
struct BankAddr {
    uint32_t hdAddr;
    uint32_t spuAddr;
};

// VOICE_BANK (sndlib.cpp): a stretch of a VOICE file to stream.
struct VoiceBank {
    uint32_t ofs;
    uint32_t siz;
    uint32_t mode;
    uint32_t vol; // left << 16 | right, 0..0x7FFF
    char fName[48];
};

// Where the game's MIDI stream buffer "is" on the IOP: returned by command 0x8010 and
// recognised when sceSifSetDma targets it.
constexpr uint32_t kMsinAddr = 0x01F00000;

std::mutex g_mutex;
std::set<unsigned int> g_seen;

// IMOQ_TRACE_SND=1 logs every command (except the per-frame MIDI stream).
bool trace()
{
    static const bool on = [] {
        const char* env = std::getenv("IMOQ_TRACE_SND");
        return env && *env && *env != '0';
    }();
    return on;
}

void trace_command(unsigned int service, unsigned int fno, const void* send, int ssize)
{
    if (trace()) {
        uint32_t w[4] = {};
        if (send) {
            std::memcpy(w, send, std::min<size_t>(sizeof w, static_cast<size_t>(std::max(ssize, 0))));
        }
        ps2_log("[snd] 0x%X:%X %08X %08X %08X %08X", service, fno, w[0], w[1], w[2], w[3]);
    }
}

void note(unsigned int service, unsigned int fno, const char* what)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_seen.insert((service << 16) ^ fno).second) {
        ps2_log("[snd] service 0x%X command 0x%X: %s", service, fno, what);
    }
}

// "cdrom0:\VOICE\X.BIN;1" or "\DATA\X.BIN;1" -> the file's first sector and size.
bool find_file(const char* name, uint32_t* lsn, uint32_t* size)
{
    std::string path(name, strnlen(name, 64));
    if (path.rfind("cdrom0:", 0) == 0) {
        path.erase(0, 7);
    }
    return !path.empty() && ps2::cdvd_find(path.c_str(), lsn, size);
}

bool read_file(uint32_t lsn, uint32_t file_size, uint32_t offset, uint32_t size, std::vector<uint8_t>* out)
{
    out->clear();
    if (offset > file_size || size > file_size - offset) {
        return false;
    }
    if (!size) {
        return true;
    }
    uint32_t first = offset / 2048;
    uint32_t last = (offset + size - 1) / 2048;
    std::vector<uint8_t> sectors((last - first + 1) * 2048);
    if (!ps2::cdvd_read_sectors(lsn + first, last - first + 1, sectors.data())) {
        return false;
    }
    const uint8_t* p = sectors.data() + (offset - first * 2048);
    out->assign(p, p + size);
    return true;
}

// Commands 0x9210/0x9310: the header (and sequences) to IOP memory, the body to sound memory.
// A bank in SNDDATA.BIN is header, sequences, then the body from the next sector.
void load_bank(const DataLoad& load)
{
    uint32_t lsn, size;
    if (!find_file(load.name, &lsn, &size)) {
        ps2_log("[snd] bank file %.40s not on the disc", load.name);
        return;
    }
    std::vector<uint8_t> data;
    if (!read_file(lsn, size, load.ofs, load.hdSize + load.sqSize, &data)) {
        ps2_log("[snd] bank at 0x%X: header out of range", load.ofs);
        return;
    }
    ps2::audio::iop_store(load.iopAddr, std::move(data));
    uint32_t body = load.ofs + ((load.hdSize + load.sqSize + 2047) & ~2047u);
    if (!read_file(lsn, size, body, load.bdSize, &data)) {
        ps2_log("[snd] bank at 0x%X: body out of range", load.ofs);
        return;
    }
    ps2::audio::spu_store(load.spuAddr, data.data(), data.size());
}

void reply_word(void* receive, int rsize, uint32_t value)
{
    if (receive && rsize > 0) {
        std::memset(receive, 0, static_cast<size_t>(rsize));
        if (rsize >= 4) {
            std::memcpy(receive, &value, 4);
        }
    }
}

uint32_t word0(const void* send, int ssize)
{
    uint32_t value = 0;
    if (send && ssize >= 4) {
        std::memcpy(&value, send, 4);
    }
    return value;
}

template <class T> bool structure(const void* send, int ssize, T* out)
{
    if (!send || ssize < static_cast<int>(sizeof(T))) {
        return false;
    }
    std::memcpy(out, send, sizeof(T));
    return true;
}

// SNDBASE: both of its services share one command space.
void sndbase(unsigned int fno, const void* send, int ssize, void* receive, int rsize)
{
    namespace audio = ps2::audio;
    trace_command(0x12346, fno, send, ssize);
    uint32_t arg = word0(send, ssize);
    uint32_t reply = 0;
    if (fno == 0x9210 || fno == 0x9310) { // load the common effects bank / a music bank
        DataLoad load;
        if (structure(send, ssize, &load)) {
            load.name[sizeof(load.name) - 1] = 0;
            load_bank(load);
            reply = load.bdSize; // the game waits for the body size
        }
    }
    else if (fno >= 0x9050 && fno <= 0x9053) { // a synthesizer port's bank
        BankAddr bank;
        if (structure(send, ssize, &bank)) {
            audio::set_port_bank(static_cast<int>(fno - 0x9050), bank.hdAddr, bank.spuAddr);
        }
    }
    else if (fno >= 0x40 && fno <= 0x42) {
        audio::set_sequence(static_cast<int>(fno - 0x40), arg);
    }
    else if (fno >= 0x110 && fno <= 0x112) {
        audio::play_sequence(static_cast<int>(fno - 0x110));
    }
    else if (fno >= 0x20 && fno <= 0x22) {
        audio::stop_sequence(static_cast<int>(fno - 0x20));
    }
    else if (fno >= 0xB0 && fno <= 0xB3) {
        audio::set_port_volume(static_cast<int>(fno - 0xB0), static_cast<int>(arg));
    }
    else {
        switch (fno) {
        case 0x8010: // where to send the MIDI stream
            reply = kMsinAddr;
            break;
        case 0x100: // output mode: 1 stereo, 0 mono
            audio::set_stereo(arg != 0);
            break;
        case 0x130: // start the other loaded sequences (field/battle music switch)
            audio::start_idle_sequences();
            break;
        case 0x140:
            audio::all_sound_off();
            break;
        case 0x8090: // which sequences still play
            reply = audio::sequence_status();
            break;
        case 0xA0: // port voice settings
        case 0xA1:
        case 0xA2:
        case 0xA3:
        case 0x200: // stage type before a load
        case 0x300: // before the church's two sequences start
        case 0x80C0: // channel and voice status (unused by the game)
            break;
        default:
            note(0x12346, fno, "not implemented");
            break;
        }
    }
    reply_word(receive, rsize, reply);
}

// SEWORDS: one stream of 16-bit 48 kHz PCM from a VOICE file (BGM.BIN is stereo).
void sewords(unsigned int fno, const void* send, int ssize, void* receive, int rsize)
{
    trace_command(0x12348, fno, send, ssize);
    switch (fno) {
    case 0x80E0: // voice
    case 0x80F0: { // BGM
        VoiceBank bank;
        if (!structure(send, ssize, &bank)) {
            break;
        }
        bank.fName[sizeof(bank.fName) - 1] = 0;
        uint32_t lsn, size;
        if (!find_file(bank.fName, &lsn, &size)) {
            note(0x12348, fno, "file not found");
            break;
        }
        float left = ((bank.vol >> 16) & 0x7FFF) / 32767.0f;
        float right = (bank.vol & 0x7FFF) / 32767.0f;
        bool bgm = fno == 0x80F0;
        ps2::audio::stream_play(lsn, size, bank.ofs, bank.siz, bgm ? 2 : 1, bgm && (bank.mode & 2), left, right);
        break;
    }
    case 0x120:
        ps2::audio::stream_stop();
        break;
    case 0x130: // stream settings at startup
    case 0x140:
        break;
    default:
        note(0x12348, fno, "not implemented");
        break;
    }
    reply_word(receive, rsize, 0);
}

// SEWORDS cutscene audio (syspcm.cpp).
void sewords_pcm(unsigned int fno, const void* send, int ssize, void* receive, int rsize)
{
    if (fno != 0x220) {
        trace_command(0x12349, fno, send, ssize);
    }
    switch (fno) {
    case 0x200: // open
        ps2::audio::pcm_reset();
        break;
    case 0x210: // close
        ps2::audio::pcm_stop();
        break;
    case 0x220: // one block
        if (send && ssize >= 0x400) {
            ps2::audio::pcm_push(static_cast<const uint8_t*>(send));
        }
        break;
    case 0x230: // start
        ps2::audio::pcm_start();
        break;
    case 0x240: // end: what is queued plays out
    case 0x250:
    case 0x260:
        break;
    default:
        note(0x12349, fno, "not implemented");
        break;
    }
    reply_word(receive, rsize, 0);
}

// sceSdRemote parameters the game sets, by register number.
std::mutex g_sd_mutex;
int g_sd_param[0x2000];
uint32_t g_block_addr; // IOP address of the playing block transfer

} // namespace

namespace ps2 {

void sound_rpc_init()
{
    register_rpc(0x12346, sndbase);
    register_rpc(0x12347, sndbase);
    register_rpc(0x12348, sewords);
    register_rpc(0x12349, sewords_pcm);
}

// The game's MIDI stream buffer (a sceCslMidiStream: size, valid bytes, data).
// IOP memory the EE writes by SIF DMA into heap blocks (sceSifAllocIopHeap), which the
// SPU2 block transfer plays from (the movie player's PCM ring).
constexpr uint32_t kIopRamSize = 0x00200000;
uint8_t* iop_ram()
{
    static uint8_t* ram = [] {
        ps2::HostAllocScope host_alloc;
        return new uint8_t[kIopRamSize]();
    }();
    return ram;
}

void sound_sif_dma(uint32_t iop_addr, const void* data, uint32_t size)
{
    if (data && iop_addr < kIopRamSize && size <= kIopRamSize - iop_addr) {
        std::memcpy(iop_ram() + iop_addr, data, size);
        return;
    }
    if (iop_addr != kMsinAddr || !data || size < 8) {
        return;
    }
    uint32_t valid;
    std::memcpy(&valid, static_cast<const uint8_t*>(data) + 4, 4);
    valid = std::min(valid, size - 8);
    if (trace()) {
        ps2_log("[snd] msin %u bytes: %02X %02X %02X %02X %02X", valid, valid > 0 ? static_cast<const uint8_t*>(data)[8] : 0,
            valid > 1 ? static_cast<const uint8_t*>(data)[9] : 0, valid > 2 ? static_cast<const uint8_t*>(data)[10] : 0,
            valid > 3 ? static_cast<const uint8_t*>(data)[11] : 0, valid > 4 ? static_cast<const uint8_t*>(data)[12] : 0);
    }
    audio::midi_input(0, static_cast<const uint8_t*>(data) + 8, valid);
}

} // namespace ps2

extern "C" {

int sceSdRemoteInit(void)
{
    return 0;
}

// libsdr's remote calls: 0x8010 sets a parameter, 0x8020 reads one. Of the parameters only
// core 1's master volume (0x0981 left, 0x0A81 right) is heard; effects are not emulated.
int sceSdRemote(int arg, ...) // (as libsdr.h declares it: wasm passes the variadic part apart)
{
    va_list args;
    va_start(args, arg);
    const int func = va_arg(args, int);
    int result = 0;
    if (func == 0x8010) {
        int reg = va_arg(args, int);
        int value = va_arg(args, int);
        std::lock_guard<std::mutex> lock(g_sd_mutex);
        if (reg >= 0 && reg < 0x2000) {
            g_sd_param[reg] = value;
        }
        if (reg == 0x981 || reg == 0xA81) {
            ps2::audio::set_master_volume(g_sd_param[0x981], g_sd_param[0xA81]);
        }
        if (reg == 0xF80 || reg == 0x1080) {
            // Sound data input volume (ccSetInputVol sets both): the movie PCM's fade.
            float v = std::clamp(value, 0, 0x7FFF) / 32767.0f;
            ps2::audio::set_input_volume(v, v);
        }
    }
    else if (func == 0x80E0) {
        // sceSdBlockTrans(core, mode, iop_addr, size[, start]): the movie player loops its PCM
        // ring from IOP memory (mode 0x13: loop, start at `start`); mode 2 stops, returning
        // the position. Returned positions are IOP addresses.
        va_arg(args, int);
        int mode = va_arg(args, int);
        auto addr = static_cast<uint32_t>(va_arg(args, int));
        auto size = static_cast<uint32_t>(va_arg(args, int));
        std::lock_guard<std::mutex> lock(g_sd_mutex);
        if ((mode & 3) == 2) {
            result = static_cast<int>(g_block_addr + ps2::audio::block_stop());
        }
        else if (addr < ps2::kIopRamSize && size <= ps2::kIopRamSize - addr) {
            uint32_t start = (mode & 3) == 3 ? static_cast<uint32_t>(va_arg(args, int)) : addr;
            g_block_addr = addr;
            if (trace()) {
                ps2_log("[snd] block transfer from IOP 0x%x, %u bytes, start 0x%x", addr, size, start);
            }
            ps2::audio::block_play(ps2::iop_ram() + addr, size, start >= addr && start < addr + size ? start - addr : 0);
        }
    }
    else if (func == 0x8100) {
        // sceSdBlockTransStatus: the IOP address being played.
        std::lock_guard<std::mutex> lock(g_sd_mutex);
        result = static_cast<int>(g_block_addr + ps2::audio::block_position());
    }
    else if (func == 0x8020) {
        int reg = va_arg(args, int);
        std::lock_guard<std::mutex> lock(g_sd_mutex);
        result = reg >= 0 && reg < 0x2000 ? g_sd_param[reg] : 0;
    }
    va_end(args);
    return result;
}

} // extern "C"
