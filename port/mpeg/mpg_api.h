// C interface of the movie decoder library (imoq_mpeg.dll / libimoq_mpeg.so): an MPEG-2
// video elementary-stream decoder over FFmpeg's libavcodec (LGPL), loaded at run time by
// port/ps2/libmpeg.cpp. Only plain C types cross it.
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

#define MPG_API_VERSION 1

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

#ifdef __cplusplus
}
#endif
