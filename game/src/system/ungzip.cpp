// Adapted from gzip 1.2.4; inflate by Mark Adler (public domain).

#include "cchalt.h"
#include "stdio.h"
#include "string.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/ungzip.h"

typedef ccUngzip::huft huft;

#define GZIP_MAGIC "\037\213"
#define OLD_GZIP_MAGIC "\037\236"
#define DEFLATED 8
#define EXTRA_FIELD 0x04
#define ORIG_NAME 0x08
#define COMMENT 0x10

#define slide window
#define wp outcnt
#define flush_output(w) (wp = (w), flush_window())

inline void memzero(char* s, unsigned int len)
{
    while (len != 0) {
        *s++ = 0;
        len--;
    }
}

#define BMAX 16
#define N_MAX 288

inline unsigned char ccUngzip::get_byte()
{
    if (inptr >= insize) {
        rb->SetReadBlock(inptr);
        insize = rb->CheckReadBlock((char**)(void*)&inbuf);
        if (insize == 0) {
            ccHalt();
        }

        inptr = 0;
    }

    return inbuf[inptr++];
}

#define NEEDBITS(n)                                                                                                                                                      \
    {                                                                                                                                                                    \
        while (k < (n)) {                                                                                                                                                \
            b |= ((unsigned int)get_byte()) << k;                                                                                                                        \
            k += 8;                                                                                                                                                      \
        }                                                                                                                                                                \
    }
#define DUMPBITS(n)                                                                                                                                                      \
    {                                                                                                                                                                    \
        b >>= (n);                                                                                                                                                       \
        k -= (n);                                                                                                                                                        \
    }

static const unsigned int crc_32_tab[256] = {
    0x00000000, 0x77073096, 0xEE0E612C, 0x990951BA, 0x076DC419, 0x706AF48F, 0xE963A535, 0x9E6495A3, 0x0EDB8832, 0x79DCB8A4, 0xE0D5E91E, 0x97D2D988, 0x09B64C2B,
    0x7EB17CBD, 0xE7B82D07, 0x90BF1D91, 0x1DB71064, 0x6AB020F2, 0xF3B97148, 0x84BE41DE, 0x1ADAD47D, 0x6DDDE4EB, 0xF4D4B551, 0x83D385C7, 0x136C9856, 0x646BA8C0,
    0xFD62F97A, 0x8A65C9EC, 0x14015C4F, 0x63066CD9, 0xFA0F3D63, 0x8D080DF5, 0x3B6E20C8, 0x4C69105E, 0xD56041E4, 0xA2677172, 0x3C03E4D1, 0x4B04D447, 0xD20D85FD,
    0xA50AB56B, 0x35B5A8FA, 0x42B2986C, 0xDBBBC9D6, 0xACBCF940, 0x32D86CE3, 0x45DF5C75, 0xDCD60DCF, 0xABD13D59, 0x26D930AC, 0x51DE003A, 0xC8D75180, 0xBFD06116,
    0x21B4F4B5, 0x56B3C423, 0xCFBA9599, 0xB8BDA50F, 0x2802B89E, 0x5F058808, 0xC60CD9B2, 0xB10BE924, 0x2F6F7C87, 0x58684C11, 0xC1611DAB, 0xB6662D3D, 0x76DC4190,
    0x01DB7106, 0x98D220BC, 0xEFD5102A, 0x71B18589, 0x06B6B51F, 0x9FBFE4A5, 0xE8B8D433, 0x7807C9A2, 0x0F00F934, 0x9609A88E, 0xE10E9818, 0x7F6A0DBB, 0x086D3D2D,
    0x91646C97, 0xE6635C01, 0x6B6B51F4, 0x1C6C6162, 0x856530D8, 0xF262004E, 0x6C0695ED, 0x1B01A57B, 0x8208F4C1, 0xF50FC457, 0x65B0D9C6, 0x12B7E950, 0x8BBEB8EA,
    0xFCB9887C, 0x62DD1DDF, 0x15DA2D49, 0x8CD37CF3, 0xFBD44C65, 0x4DB26158, 0x3AB551CE, 0xA3BC0074, 0xD4BB30E2, 0x4ADFA541, 0x3DD895D7, 0xA4D1C46D, 0xD3D6F4FB,
    0x4369E96A, 0x346ED9FC, 0xAD678846, 0xDA60B8D0, 0x44042D73, 0x33031DE5, 0xAA0A4C5F, 0xDD0D7CC9, 0x5005713C, 0x270241AA, 0xBE0B1010, 0xC90C2086, 0x5768B525,
    0x206F85B3, 0xB966D409, 0xCE61E49F, 0x5EDEF90E, 0x29D9C998, 0xB0D09822, 0xC7D7A8B4, 0x59B33D17, 0x2EB40D81, 0xB7BD5C3B, 0xC0BA6CAD, 0xEDB88320, 0x9ABFB3B6,
    0x03B6E20C, 0x74B1D29A, 0xEAD54739, 0x9DD277AF, 0x04DB2615, 0x73DC1683, 0xE3630B12, 0x94643B84, 0x0D6D6A3E, 0x7A6A5AA8, 0xE40ECF0B, 0x9309FF9D, 0x0A00AE27,
    0x7D079EB1, 0xF00F9344, 0x8708A3D2, 0x1E01F268, 0x6906C2FE, 0xF762575D, 0x806567CB, 0x196C3671, 0x6E6B06E7, 0xFED41B76, 0x89D32BE0, 0x10DA7A5A, 0x67DD4ACC,
    0xF9B9DF6F, 0x8EBEEFF9, 0x17B7BE43, 0x60B08ED5, 0xD6D6A3E8, 0xA1D1937E, 0x38D8C2C4, 0x4FDFF252, 0xD1BB67F1, 0xA6BC5767, 0x3FB506DD, 0x48B2364B, 0xD80D2BDA,
    0xAF0A1B4C, 0x36034AF6, 0x41047A60, 0xDF60EFC3, 0xA867DF55, 0x316E8EEF, 0x4669BE79, 0xCB61B38C, 0xBC66831A, 0x256FD2A0, 0x5268E236, 0xCC0C7795, 0xBB0B4703,
    0x220216B9, 0x5505262F, 0xC5BA3BBE, 0xB2BD0B28, 0x2BB45A92, 0x5CB36A04, 0xC2D7FFA7, 0xB5D0CF31, 0x2CD99E8B, 0x5BDEAE1D, 0x9B64C2B0, 0xEC63F226, 0x756AA39C,
    0x026D930A, 0x9C0906A9, 0xEB0E363F, 0x72076785, 0x05005713, 0x95BF4A82, 0xE2B87A14, 0x7BB12BAE, 0x0CB61B38, 0x92D28E9B, 0xE5D5BE0D, 0x7CDCEFB7, 0x0BDBDF21,
    0x86D3D2D4, 0xF1D4E242, 0x68DDB3F8, 0x1FDA836E, 0x81BE16CD, 0xF6B9265B, 0x6FB077E1, 0x18B74777, 0x88085AE6, 0xFF0F6A70, 0x66063BCA, 0x11010B5C, 0x8F659EFF,
    0xF862AE69, 0x616BFFD3, 0x166CCF45, 0xA00AE278, 0xD70DD2EE, 0x4E048354, 0x3903B3C2, 0xA7672661, 0xD06016F7, 0x4969474D, 0x3E6E77DB, 0xAED16A4A, 0xD9D65ADC,
    0x40DF0B66, 0x37D83BF0, 0xA9BCAE53, 0xDEBB9EC5, 0x47B2CF7F, 0x30B5FFE9, 0xBDBDF21C, 0xCABAC28A, 0x53B39330, 0x24B4A3A6, 0xBAD03605, 0xCDD70693, 0x54DE5729,
    0x23D967BF, 0xB3667A2E, 0xC4614AB8, 0x5D681B02, 0x2A6F2B94, 0xB40BBE37, 0xC30C8EA1, 0x5A05DF1B, 0x2D02EF8D,
};

static unsigned int border[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
static unsigned short cplens[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 0, 0 };
static unsigned short cplext[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0, 99, 99 };
static unsigned short cpdist[] = { 1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                   193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static unsigned short cpdext[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

unsigned int bb;
unsigned int bk;

unsigned short mask_bits[] = { 0x0000, 0x0001, 0x0003, 0x0007, 0x000f, 0x001f, 0x003f, 0x007f, 0x00ff, 0x01ff, 0x03ff, 0x07ff, 0x0fff, 0x1fff, 0x3fff, 0x7fff, 0xffff };

int lbits = 9;
int dbits = 6;

unsigned int hufts;

ccUngzip::ccUngzip()
{
    ifname = "";
    progname = "ccUngzip";
    bytes_out = 0;
    exit_code = 0;
    time_stamp = 0;
    crc = 0xFFFFFFFF;
    window = window2 = 0;
    WSIZE = 0;
    inptr = insize = 0;
    outcnt = 0;
}

ccUngzip::~ccUngzip()
{
    ccFree(window);
}

void ccUngzip::SetBuffer(ccRingBufferTh* _rb, ccRingBufferTh* _wb)
{
    rb = _rb;
    wb = _wb;
}

unsigned int ccUngzip::Decode(unsigned int)
{
    unsigned int orig_crc;
    unsigned int orig_len;
    int n;
    unsigned char buf[16];
    int res;

    bytes_out = 0;
    exit_code = 0;
    time_stamp = 0;
    crc = 0xFFFFFFFF;
    insize = rb->CheckReadBlock((char**)&inbuf);
    inptr = 0;
    if (wb->buffType != 2) {
        WSIZE = wb->blockSize;
        window = (unsigned char*)ccMalloc(WSIZE);
        wb->CheckWriteBlock((char**)&window2);
        outcnt = 0;
    }
    else {
        WSIZE = wb->blockSize;
        wb->CheckWriteBlock((char**)&window);
        window2 = 0;
        outcnt = 0;
    }

    GetMethod(0);
    if (method < 0) {
        ccHalt();
    }

    updcrc(0, 0);
    if (method == DEFLATED) {
        res = inflate();
        if (res == -1) {
            wb->EndWriteBlock();
            rb->CancelReadBlock();
            rb->EndReadBlock();
            ccFree(window);
            window = 0;
            return bytes_out;
        }
    }

    for (n = 0; n < 8; n++) {
        buf[n] = get_byte();
    }

    orig_crc = buf[0] | (buf[1] << 8) | (buf[2] << 16) | (buf[3] << 24);
    orig_len = buf[4] | (buf[5] << 8) | (buf[6] << 16) | (buf[7] << 24);
    updcrc((unsigned char*)-1, 0);
    rb->EndReadBlock();
    wb->EndWriteBlock();
    ccFree(window);
    window = 0;
    return bytes_out;
}

unsigned int ccUngzip::updcrc(unsigned char* s, unsigned int n)
{
    unsigned int c;

    if (s == 0) {
        c = 0xFFFFFFFF;
    }
    else {
        c = crc;
        if (n) {
            do {
                c = crc_32_tab[((int)c ^ (*s++)) & 0xff] ^ (c >> 8);
            } while (--n);
        }
    }

    crc = c;
    return c ^ 0xFFFFFFFF;
}

static inline unsigned int GzipLong(ccUngzip* z)
{
    unsigned int n;

    n = z->get_byte();
    n |= ((unsigned int)z->get_byte()) << 8;
    n |= ((unsigned int)z->get_byte()) << 16;
    n |= ((unsigned int)z->get_byte()) << 24;
    return n;
}

static inline unsigned int GzipShort(ccUngzip* z)
{
    unsigned int n;

    n = z->get_byte();
    n |= ((unsigned int)z->get_byte()) << 8;
    return n;
}

int ccUngzip::GetMethod(int)
{
    unsigned int stamp;
    unsigned int len;
    char c;
    char magic[2];

    method = -1;
    magic[0] = (char)get_byte();
    magic[1] = (char)get_byte();

    // Retail quirk: magic[1] is compared with OLD_GZIP_MAGIC[0]
    if ((magic[0] == ((char*)GZIP_MAGIC)[0] && magic[1] == ((char*)GZIP_MAGIC)[1])
        || (magic[0] == ((char*)OLD_GZIP_MAGIC)[0] && magic[1] == ((char*)OLD_GZIP_MAGIC)[0])) {
        method = get_byte();
        if (method != DEFLATED) {
            exit_code = 1;
            return -1;
        }

        flags = get_byte();
        stamp = GzipLong(this);
        if (stamp != 0) {
            time_stamp = stamp;
        }

        (void)get_byte();
        (void)get_byte();
        if ((flags & EXTRA_FIELD) != 0) {
            len = GzipShort(this);
            while (len--) {
                (void)get_byte();
            }
        }

        if ((flags & ORIG_NAME) != 0) {
            do {
                c = get_byte();
            } while (c != 0);
        }

        if ((flags & COMMENT) != 0) {
            while (get_byte() != 0) {
            }
        }
    }

    return method;
}

void ccUngzip::flush_window()
{
    unsigned int i;

    if (outcnt == 0) {
        return;
    }

    updcrc(window, outcnt);
    if (window2) {
        for (i = 0; i < outcnt; i++) {
            window2[i] = window[i];
        }

        wb->SetWriteBlock(outcnt);
        bytes_out += (ulong)outcnt;
        outcnt = 0;
        WSIZE = wb->CheckWriteBlock((char**)&window2);
        if (WSIZE == 0) {
            ccHalt();
        }
    }
    else {
        window += outcnt;
        bytes_out += (ulong)outcnt;
        outcnt = 0;
    }
}

int ccUngzip::huft_build(unsigned int* b, unsigned int n, unsigned int s, unsigned short* d, unsigned short* e, huft** t, int* m)
{
    unsigned int a;
    unsigned int c[BMAX + 1];
    unsigned int f;
    int g;
    int h;
    unsigned int i;
    unsigned int j;
    int k;
    int l;
    unsigned int* p;
    huft* q;
    huft r;
    huft* u[BMAX];
    unsigned int v[N_MAX];
    int w;
    unsigned int x[BMAX + 1];
    unsigned int* xp;
    int y;
    unsigned int z;

    memzero((char*)c, sizeof(c));
    p = b;
    i = n;
    do {
        c[*p]++;
        p++;
    } while (--i);
    if (c[0] == n) {
        *t = 0;
        *m = 0;
        return 0;
    }

    l = *m;
    for (j = 1; j <= BMAX; j++) {
        if (c[j]) {
            break;
        }
    }

    k = j;
    if ((unsigned int)l < j) {
        l = j;
    }

    for (i = BMAX; i; i--) {
        if (c[i]) {
            break;
        }
    }

    g = i;
    if ((unsigned int)l > i) {
        l = i;
    }

    *m = l;

    for (y = 1 << j; j < i; j++, y <<= 1) {
        if ((y -= c[j]) < 0) {
            return 2;
        }
    }

    if ((y -= c[i]) < 0) {
        return 2;
    }

    c[i] += y;

    x[1] = j = 0;
    p = c + 1;
    xp = x + 2;
    while (--i) {
        *xp++ = (j += *p++);
    }

    p = b;
    i = 0;
    do {
        if ((j = *p++) != 0) {
            v[x[j]++] = i;
        }
    } while (++i < n);

    x[0] = i = 0;
    p = v;
    h = -1;
    w = -l;
    u[0] = 0;
    q = 0;
    z = 0;

    for (; k <= g; k++) {
        a = c[k];
        while (a--) {
            while (k > w + l) {
                h++;
                w += l;

                z = (z = g - w) > (unsigned int)l ? l : z;
                if ((f = 1 << (j = k - w)) > a + 1) {
                    f -= a + 1;
                    xp = c + k;
                    while (++j < z) {
                        if ((f <<= 1) <= *++xp) {
                            break;
                        }

                        f -= *xp;
                    }
                }

                z = 1 << j;

                if ((q = (huft*)ccMalloc((z + 1) * sizeof(huft))) == 0) {
                    if (h) {
                        huft_free(u[0]);
                    }

                    return 3;
                }

                hufts += z + 1;
                *t = q + 1;
                *(t = &(q->v.t)) = 0;
                u[h] = ++q;

                if (h) {
                    x[h] = i;
                    r.b = (unsigned char)l;
                    r.e = (unsigned char)(16 + j);
                    r.v.t = q;
                    j = i >> (w - l);
                    u[h - 1][j] = r;
                }
            }

            r.b = (unsigned char)(k - w);
            if (p >= v + n) {
                r.e = 99;
            }
            else if (*p < s) {
                r.e = (unsigned char)(*p < 256 ? 16 : 15);
                r.v.n = (unsigned short)(*p);
                p++;
            }
            else {
                r.e = (unsigned char)e[*p - s];
                r.v.n = d[*p++ - s];
            }

            f = 1 << (k - w);
            for (j = i >> w; j < z; j += f) {
                q[j] = r;
            }

            for (j = 1 << (k - 1); i & j; j >>= 1) {
                i ^= j;
            }

            i ^= j;

            while ((i & ((1 << w) - 1)) != x[h]) {
                h--;
                w -= l;
            }
        }
    }

    return y != 0 && g != 1;
}

int ccUngzip::huft_free(huft* t)
{
    huft* p;
    huft* q;

    p = t;
    while (p != 0) {
        q = (--p)->v.t;
        ccFree(p);
        p = q;
    }

    return 0;
}

int ccUngzip::inflate_codes(huft* tl, huft* td, int bl, int bd)
{
    unsigned int e;
    unsigned int n;
    unsigned int d;
    unsigned int w;
    huft* t;
    unsigned int ml;
    unsigned int md;
    unsigned int b;
    unsigned int k;

    b = bb;
    k = bk;
    w = wp;

    ml = mask_bits[bl];
    md = mask_bits[bd];
    for (;;) {
        NEEDBITS((unsigned int)bl)
        if ((e = (t = tl + ((unsigned int)b & ml))->e) > 16) {
            do {
                if (e == 99) {
                    return 1;
                }

                DUMPBITS(t->b)
                e -= 16;
                NEEDBITS(e)
            } while ((e = (t = t->v.t + ((unsigned int)b & mask_bits[e]))->e) > 16);
        }

        DUMPBITS(t->b)
        if (e == 16) {
            slide[w++] = (unsigned char)t->v.n;
            if (w == WSIZE) {
                flush_output(w);
                w = 0;
            }
        }
        else {
            if (e == 15) {
                break;
            }

            NEEDBITS(e)
            n = t->v.n + ((unsigned int)b & mask_bits[e]);
            DUMPBITS(e);

            NEEDBITS((unsigned int)bd)
            if ((e = (t = td + ((unsigned int)b & md))->e) > 16) {
                do {
                    if (e == 99) {
                        return 1;
                    }

                    DUMPBITS(t->b)
                    e -= 16;
                    NEEDBITS(e)
                } while ((e = (t = t->v.t + ((unsigned int)b & mask_bits[e]))->e) > 16);
            }

            DUMPBITS(t->b)
            NEEDBITS(e)
            d = w - t->v.n - ((unsigned int)b & mask_bits[e]);
            DUMPBITS(e)

            do {
                n -= (e = (e = WSIZE - ((d &= WSIZE - 1) > w ? d : w)) > n ? n : e);
                if (w - d >= e) {
                    memcpy(slide + w, slide + d, e);
                    w += e;
                    d += e;
                }
                else {
                    do {
                        slide[w++] = slide[d++];
                    } while (--e);
                }

                if (w == WSIZE) {
                    flush_output(w);
                    w = 0;
                }
            } while (n);
        }
    }

    wp = w;
    bb = b;
    bk = k;
    return 0;
}

int ccUngzip::inflate_stored()
{
    unsigned int n;
    unsigned int w;
    unsigned int b;
    unsigned int k;

    b = bb;
    k = bk;
    w = wp;

    n = k & 7;
    DUMPBITS(n);

    NEEDBITS(16)
    n = ((unsigned int)b & 0xffff);
    DUMPBITS(16)
    NEEDBITS(16)
    if (n != (unsigned int)((~b) & 0xffff)) {
        return 1;
    }

    DUMPBITS(16)

    while (n--) {
        NEEDBITS(8)
        slide[w++] = (unsigned char)b;
        if (w == WSIZE) {
            flush_output(w);
            w = 0;
        }

        DUMPBITS(8)
    }

    wp = w;
    bb = b;
    bk = k;
    return 0;
}

int ccUngzip::inflate_fixed()
{
    int i;
    huft* tl;
    huft* td;
    int bl;
    int bd;
    unsigned int l[288];

    for (i = 0; i < 144; i++) {
        l[i] = 8;
    }

    for (; i < 256; i++) {
        l[i] = 9;
    }

    for (; i < 280; i++) {
        l[i] = 7;
    }

    for (; i < 288; i++) {
        l[i] = 8;
    }

    bl = 7;
    if ((i = huft_build(l, 288, 257, cplens, cplext, &tl, &bl)) != 0) {
        return i;
    }

    for (i = 0; i < 30; i++) {
        l[i] = 5;
    }

    bd = 5;
    if ((i = huft_build(l, 30, 0, cpdist, cpdext, &td, &bd)) > 1) {
        huft_free(tl);
        return i;
    }

    if (inflate_codes(tl, td, bl, bd)) {
        return 1;
    }

    huft_free(tl);
    huft_free(td);
    return 0;
}

int ccUngzip::inflate_dynamic()
{
    int i;
    unsigned int j;
    unsigned int l;
    unsigned int m;
    unsigned int n;
    huft* tl;
    huft* td;
    int bl;
    int bd;
    unsigned int nb;
    unsigned int nl;
    unsigned int nd;
    unsigned int ll[286 + 30];
    unsigned int b;
    unsigned int k;

    b = bb;
    k = bk;

    NEEDBITS(5)
    nl = 257 + ((unsigned int)b & 0x1f);
    DUMPBITS(5)
    NEEDBITS(5)
    nd = 1 + ((unsigned int)b & 0x1f);
    DUMPBITS(5)
    NEEDBITS(4)
    nb = 4 + ((unsigned int)b & 0xf);
    DUMPBITS(4)
    if (nl > 286 || nd > 30) {
        return 1;
    }

    for (j = 0; j < nb; j++) {
        NEEDBITS(3)
        ll[border[j]] = (unsigned int)b & 7;
        DUMPBITS(3)
    }

    for (; j < 19; j++) {
        ll[border[j]] = 0;
    }

    bl = 7;
    if ((i = huft_build(ll, 19, 19, 0, 0, &tl, &bl)) != 0) {
        if (i == 1) {
            huft_free(tl);
        }

        return i;
    }

    n = nl + nd;
    m = mask_bits[bl];
    i = l = 0;
    while ((unsigned int)i < n) {
        NEEDBITS((unsigned int)bl)
        j = (td = tl + ((unsigned int)b & m))->b;
        DUMPBITS(j)
        j = td->v.n;
        if (j < 16) {
            ll[i++] = l = j;
        }
        else if (j == 16) {
            NEEDBITS(2)
            j = 3 + ((unsigned int)b & 3);
            DUMPBITS(2)
            if ((unsigned int)i + j > n) {
                return 1;
            }

            while (j--) {
                ll[i++] = l;
            }
        }
        else if (j == 17) {
            NEEDBITS(3)
            j = 3 + ((unsigned int)b & 7);
            DUMPBITS(3)
            if ((unsigned int)i + j > n) {
                return 1;
            }

            while (j--) {
                ll[i++] = 0;
            }

            l = 0;
        }
        else {
            NEEDBITS(7)
            j = 11 + ((unsigned int)b & 0x7f);
            DUMPBITS(7)
            if ((unsigned int)i + j > n) {
                return 1;
            }

            while (j--) {
                ll[i++] = 0;
            }

            l = 0;
        }
    }

    huft_free(tl);

    bb = b;
    bk = k;

    bl = lbits;
    if ((i = huft_build(ll, nl, 257, cplens, cplext, &tl, &bl)) != 0) {
        if (i == 1) {
            fprintf(stderr, " incomplete literal tree\n");
            huft_free(tl);
        }

        return i;
    }

    bd = dbits;
    if ((i = huft_build(ll + nl, nd, 0, cpdist, cpdext, &td, &bd)) != 0) {
        if (i == 1) {
            fprintf(stderr, " incomplete distance tree\n");
            huft_free(td);
        }

        huft_free(tl);
        return i;
    }

    if (inflate_codes(tl, td, bl, bd)) {
        return 1;
    }

    huft_free(tl);
    huft_free(td);
    return 0;
}

int ccUngzip::inflate_block(int* e)
{
    unsigned int t;
    unsigned int b;
    unsigned int k;

    b = bb;
    k = bk;

    NEEDBITS(1)
    *e = (int)b & 1;
    DUMPBITS(1)

    NEEDBITS(2)
    t = (unsigned int)b & 3;
    DUMPBITS(2)

    bb = b;
    bk = k;

    if (t == 2) {
        return inflate_dynamic();
    }

    if (t == 0) {
        return inflate_stored();
    }

    if (t == 1) {
        return inflate_fixed();
    }

    return 2;
}

int ccUngzip::inflate()
{
    int e;
    int r;
    unsigned int h;

    wp = 0;
    bk = 0;
    bb = 0;

    h = 0;
    do {
        if (wb->CheckCancelWriteBlock()) {
            return -1;
        }

        hufts = 0;
        if ((r = inflate_block(&e)) != 0) {
            return r;
        }

        if (hufts > h) {
            h = hufts;
        }
    } while (!e);

    while (bk >= 8) {
        bk -= 8;
        inptr--;
    }

    flush_window();
    return 0;
}
