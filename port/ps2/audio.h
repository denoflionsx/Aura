// The sound hardware and IOP sound modules, reimplemented on the host: an SPU2-style voice
// engine (PS-ADPCM, ADSR) driven by a Sony CSL-style hardware synthesizer (HD/BD banks, MIDI
// in), the SQ sequencer, and the streamed PCM of SEWORDS.IRX (voice, BGM, cutscene audio).
// port/ps2/sound_rpc.cpp translates the game's RPC commands into these calls.
//
// Everything is thread-safe. The host pulls 48 kHz stereo from render(); without an output
// (headless) the state is still kept but nothing advances.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ps2::audio {

constexpr int kRate = 48000;

// ---- Host ----

// Mixes `frames` stereo frames (interleaved float, -1..1) of everything playing.
void render(float* out, int frames);

// Whether a device pulls render(). Streams wait for it only while it does.
void set_output_active(bool active);

// ---- IOP and sound memory ----

// An image the driver loaded into IOP memory at `addr` (HD headers, SQ sequences).
void iop_store(uint32_t addr, std::vector<uint8_t> data);

// Sound memory (2 MiB, like the SPU2's): bank bodies of PS-ADPCM samples.
void spu_store(uint32_t addr, const uint8_t* data, size_t size);

// ---- Hardware synthesizer ----

// Port `port` plays the HD bank at IOP address `hd_addr`, its samples at `spu_addr`.
void set_port_bank(int port, uint32_t hd_addr, uint32_t spu_addr);
// Port volume, 0x100 = unity.
void set_port_volume(int port, int volume);
// MIDI bytes for port `port` (status bytes, running status, Sony's 0xF9/0xFD messages).
void midi_input(int port, const uint8_t* data, size_t size);
// Silences every voice and stops every sequence.
void all_sound_off();
// Core 1 master volume, 0..0x3FFF per side.
void set_master_volume(int left, int right);
void set_stereo(bool stereo);

// ---- Sequencer (MIDI port n plays into synthesizer port n + 1) ----

void set_sequence(int midi_port, uint32_t addr);
void play_sequence(int midi_port);
void stop_sequence(int midi_port);
// The field/battle music switch, as SNDBASE.IRX's bgmChange: starts the one that is due. Play
// types 0 and 1 have field music (port 0) and battle music (port 1): the one not playing starts
// while the other plays. Type 2 has only battle music, and its port 0 holds the same sequence
// (the bank has no field music), so port 0 never starts. Other types have neither.
void switch_sequences(int play_type);
// Bit n set while MIDI port n plays.
unsigned sequence_status();

// ---- Streams ----

// Headerless 16-bit 48 kHz PCM from a disc file: bytes [offset, offset + size) of the file
// at sector `lsn`. Replaces whatever stream plays. Volumes are 0..1.
void stream_play(uint32_t lsn, uint32_t file_size, uint32_t offset, uint32_t size, int channels, bool loop, float left, float right);
void stream_stop();

// Cutscene audio: 1024-byte blocks of 256 left then 256 right samples.
void pcm_reset();
void pcm_start();
void pcm_stop();
void pcm_push(const uint8_t* block);

// SPU2 block transfer (core 0 input): loops over `size` bytes at `ring` (1024-byte blocks of
// 256 left then 256 right samples, 48 kHz), from byte `start`. The memory must stay valid
// until block_stop; the game refills it behind the play position.
void block_play(const uint8_t* ring, uint32_t size, uint32_t start);
// Byte offset of the block playing now.
uint32_t block_position();
// Stops and returns the position.
uint32_t block_stop();
// Core input volume (the movie player fades it), 0..1.
void set_input_volume(float left, float right);

// The port's movie player (movie.cpp): 48 kHz stereo pushed as decoded (as much as fits: the
// count taken), its frames mixed so far its clock, whether a device pulls the mix at all.
void movie_start();
void movie_stop();
size_t movie_push(const int16_t* lr, size_t frames);
size_t movie_queued();
uint64_t movie_played();
bool output_active();

} // namespace ps2::audio
