// C interface of the movie library (imoq_mpeg.dll / libimoq_mpeg.so), over FFmpeg (LGPL), loaded
// at run time by port/ps2 (libmpeg.cpp, movie.cpp): an MPEG-2 video elementary-stream decoder
// and, in builds with them, movie files read (any container and codec the build has, for
// the asset overlay's replacements) and the disc's movies written as Matroska. Only plain C
// types cross it.
#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define MPG_API __declspec(dllexport)
#else
#define MPG_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MPG_API_VERSION 1 // (the decoder's; the movie functions below are found by name, so builds that
                          // check for exactly 1, other branches' players, keep loading this library)

// A decoded picture in display order: 8-bit Y, Cb, Cr planes (4:2:0). Valid until the next
// mpg_receive / mpg_reset / mpg_destroy on the same decoder.
typedef struct {
    int width, height;
    const uint8_t* plane[3];
    int stride[3];
    int picture_type; // 1 I, 2 P, 3 B
} MpgFrame;

MPG_API int mpg_api_version(void);
MPG_API void* mpg_create(void);
MPG_API void mpg_destroy(void* dec);
// Forgets all input and buffered pictures (a new stream follows).
MPG_API void mpg_reset(void* dec);
// Elementary-stream bytes, in any pieces. Returns 0, or a negative error.
MPG_API int mpg_send(void* dec, const uint8_t* data, size_t len);
// No more input: the pictures still held back (reordering) can be received.
MPG_API void mpg_end(void* dec);
// Returns 1 with the next picture, 0 when more input is needed, -1 after mpg_end once every
// picture has been received.
MPG_API int mpg_receive(void* dec, MpgFrame* frame);


// ---- Movie files (present when mpg_open is) ----

typedef struct {
    int width, height;
    double fps;        // frames per second (0: unknown)
    double aspect;     // display aspect ratio, width over height
    int has_audio;
    double duration;   // seconds (0: unknown)
} MpgInfo;

// What mpg_next gives: a picture (kind 1) or audio (kind 2: 48 kHz stereo 16-bit, interleaved),
// with its presentation time in seconds. Valid until the next call on the same movie.
typedef struct {
    int kind;
    double pts;
    MpgFrame video;
    const int16_t* audio;
    int audio_frames;
} MpgEvent;

// Opens a movie file (UTF-8 path). NULL if it can't be read; err gets why.
MPG_API void* mpg_open(const char* path, MpgInfo* info, char* err, int err_len);
// Returns 1 with the next event, 0 at the end, -1 on an error.
MPG_API int mpg_next(void* movie, MpgEvent* event);
MPG_API void mpg_close(void* movie);

// Writes a Matroska file: an MPEG-2 video elementary stream as it is (its frame rate from its
// sequence header) and 16-bit PCM, interleaved channels, at `rate`. 0, or negative with err set.
MPG_API int mpg_write_movie(const char* path, const uint8_t* video, size_t video_len, const int16_t* pcm, size_t pcm_frames,
    int rate, int channels, char* err, int err_len);

#ifdef __cplusplus
}
#endif
