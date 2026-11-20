#ifndef MPEG_SYSBIT_H
#define MPEG_SYSBIT_H

typedef struct {
    /* 0x00 */ unsigned long long buffer;
    /* 0x08 */ unsigned char* start;
    /* 0x0C */ unsigned char* ptr;
    /* 0x10 */ unsigned int bits;
    /* 0x18 */ long long position;
    /* 0x20 */ unsigned char* ring_start;
    /* 0x24 */ unsigned char* ring_end;
    /* 0x28 */ int ring_size;
} SysBit; /* size 0x30 */

#ifdef __cplusplus
extern "C" {
#endif
void _sysbitInit(SysBit* bit, unsigned char* start, unsigned char* ring_start, int ring_size);
int _sysbitNext(SysBit* bit, int n);
void _sysbitFlush(SysBit* bit, int n);
int _sysbitGet(SysBit* bit, int n);
int _sysbitMarker(SysBit* bit);
void _sysbitJump(SysBit* bit, int n);
unsigned char* _sysbitPtr(SysBit* bit, int n);
#ifdef __cplusplus
}
#endif

#endif
