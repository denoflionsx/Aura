#ifndef UNGZIP_H
#define UNGZIP_H

class ccRingBufferTh;

class ccUngzip {
public:
    /* 0x00 */ ccRingBufferTh* rb;
    /* 0x04 */ ccRingBufferTh* wb;
    /* 0x08 */ int method;
    /* 0x0C */ unsigned int flags;
    /* 0x10 */ unsigned int time_stamp;
    /* 0x14 */ const char* ifname;
    /* 0x18 */ int exit_code;
    /* 0x1C */ unsigned int WSIZE;
    /* 0x20 */ unsigned char* window;
    /* 0x24 */ unsigned char* window2;
    /* 0x28 */ unsigned int outcnt;
    /* 0x2C */ unsigned int bytes_out;
    /* 0x30 */ const char* progname;
    /* 0x34 */ unsigned int inptr;
    /* 0x38 */ unsigned char* inbuf;
    /* 0x3C */ unsigned int insize;
    /* 0x40 */ unsigned int crc;

    struct huft {
        /* 0x0 */ unsigned char e;
        /* 0x1 */ unsigned char b;
        /* 0x4 */ union {
            unsigned short n;
            huft* t;
        } v;
    }; /* size 0x8 */

    ccUngzip();
    ~ccUngzip();
    void SetBuffer(ccRingBufferTh* r, ccRingBufferTh* w);
    unsigned int Decode(unsigned int n);
    unsigned char get_byte();
    unsigned int updcrc(unsigned char* s, unsigned int n);
    int GetMethod(int in);
    void flush_window();
    int huft_build(unsigned int* b, unsigned int n, unsigned int s, unsigned short* d, unsigned short* e, huft** t, int* m);
    int huft_free(huft* t);
    int inflate_codes(huft* tl, huft* td, int bl, int bd);
    int inflate_stored();
    int inflate_fixed();
    int inflate_dynamic();
    int inflate_block(int* e);
    int inflate();
    void read_bytes(unsigned char* dst, unsigned int len);
    unsigned int read_u32_le();
    unsigned int DecodeLz4Frame();
}; /* size 0x44 */

#endif
