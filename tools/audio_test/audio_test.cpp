// Offline check of port/ps2/audio.cpp: plays SQ sequences or sound effects from a copy of
// DATA/SNDDATA.BIN and writes the mix to a WAV file.
//   audio_test SNDDATA.BIN out.wav seconds seq <ofs> <hdSize> <sq1> <sq2> <sq3> <bdSize>
//   audio_test SNDDATA.BIN out.wav seconds se <program> [note]...   (common effects bank)
#include "ps2/audio.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

extern "C" void ps2_log(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::fputc('\n', stderr);
}

namespace ps2 {
bool cdvd_read_sectors(uint32_t, uint32_t, void*)
{
    return false;
}
} // namespace ps2

namespace {

std::vector<uint8_t> g_file;

std::vector<uint8_t> slice(uint32_t ofs, uint32_t size)
{
    return std::vector<uint8_t>(g_file.begin() + ofs, g_file.begin() + ofs + size);
}

void load(uint32_t iop, uint32_t ofs, uint32_t hd, uint32_t sq, uint32_t bd, uint32_t spu)
{
    ps2::audio::iop_store(iop, slice(ofs, hd + sq));
    std::vector<uint8_t> body = slice(ofs + ((hd + sq + 2047) & ~2047u), bd);
    ps2::audio::spu_store(spu, body.data(), body.size());
}

void write_wav(const char* path, const std::vector<int16_t>& pcm)
{
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    uint32_t bytes = static_cast<uint32_t>(pcm.size() * 2);
    f.write("RIFF", 4);
    u32(36 + bytes);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(2);
    u32(ps2::audio::kRate);
    u32(ps2::audio::kRate * 4);
    u16(4);
    u16(16);
    f.write("data", 4);
    u32(bytes);
    f.write(reinterpret_cast<const char*>(pcm.data()), bytes);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 5) {
        std::fprintf(stderr, "usage: see the top of audio_test.cpp\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    g_file.assign(std::istreambuf_iterator<char>(in), {});
    double seconds = std::atof(argv[3]);
    namespace audio = ps2::audio;
    audio::set_master_volume(0x3FFF, 0x3FFF);
    // Common effects bank, as ccSndCommSeLoad loads it.
    load(0x100000, 0, 25184, 0, 1221984, 0x5010);
    audio::set_port_bank(0, 0x100000, 0x5010);
    audio::set_port_volume(0, 256);
    std::vector<int> notes;
    int program = 0;
    if (!std::strcmp(argv[4], "seq") && argc >= 11) {
        uint32_t v[6];
        for (int i = 0; i < 6; i++) {
            v[i] = static_cast<uint32_t>(std::strtoul(argv[5 + i], nullptr, 0));
        }
        uint32_t sq = v[2] + v[3] + v[4];
        uint32_t spu = 1221984 + 0x5020;
        load(0x200000, v[0], v[1], sq, v[5], spu);
        uint32_t addr = 0x200000 + v[1];
        for (int i = 0; i < 3; i++) {
            audio::set_port_bank(i + 1, 0x200000, spu);
            audio::set_port_volume(i + 1, 256);
            if (v[2 + i]) {
                audio::set_sequence(i, addr);
                addr += v[2 + i];
            }
        }
        audio::play_sequence(0);
    }
    else if (!std::strcmp(argv[4], "se") && argc >= 6) {
        program = std::atoi(argv[5]);
        for (int i = 6; i < argc; i++) {
            notes.push_back(std::atoi(argv[i]));
        }
        if (notes.empty()) {
            notes.push_back(60);
        }
    }
    std::vector<int16_t> pcm;
    std::vector<float> buf(2 * 4800);
    long total = static_cast<long>(seconds * audio::kRate);
    float peak = 0;
    double sum = 0;
    for (long done = 0, chunk = 0; done < total; done += 4800, chunk++) {
        if (!notes.empty() && chunk % 10 == 0 && static_cast<size_t>(chunk / 10) < notes.size()) {
            uint8_t msg[] = { 0xC0, static_cast<uint8_t>(program), 0x90, static_cast<uint8_t>(notes[chunk / 10]), 0x7F };
            audio::midi_input(0, msg, sizeof msg);
        }
        audio::render(buf.data(), 4800);
        for (float s : buf) {
            peak = std::max(peak, std::abs(s));
            sum += s * s;
            pcm.push_back(static_cast<int16_t>(s * 32767));
        }
    }
    std::printf("peak %.3f rms %.4f status %u\n", peak, std::sqrt(sum / pcm.size()), audio::sequence_status());
    write_wav(argv[2], pcm);
    return 0;
}
