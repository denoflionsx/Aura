// Adapted from gzip 1.2.4; inflate by Mark Adler (public domain).

#include "system/ungzip.h"

#include "system/ringbuff.h"
#include "system/sysmem.h"

#include "cchalt.h"
#include "stdio.h"
#include "string.h"
#include <iterator>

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
    window2 = 0;
    window = 0;
    WSIZE = 0;
    insize = 0;
    inptr = 0;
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
    int n;
    int res;
    bytes_out = 0;
    exit_code = 0;
    time_stamp = 0;
    crc = 0xFFFFFFFF;

    insize = rb->CheckReadBlock((char**)&inbuf);
    inptr = 0;

    // Peek the first two magic bytes to dispatch Standard LZ4 Frame (0x184D2204) vs legacy gzip (0x1F8B).
    const unsigned char m0 = get_byte();
    const unsigned char m1 = get_byte();
    if (m0 == 0x04 && m1 == 0x22) {
        return DecodeLz4Frame();
    }

    // Rewind the 2 peeked bytes for legacy gzip GetMethod().
    // m0/m1 are always at the start of the first 32 KiB block, so inptr >= 2.
    inptr -= 2;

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

    // Skip the gzip trailer (CRC32 and ISIZE); the decoded size is already known.
    for (n = 0; n < 8; n++) {
        get_byte();
    }

    updcrc((unsigned char*)-1, 0);

    rb->EndReadBlock();
    wb->EndWriteBlock();
    ccFree(window);
    window = 0;
    return bytes_out;
}

void ccUngzip::read_bytes(unsigned char* dst, unsigned int len)
{
    while (len > 0) {
        if (inptr >= insize) {
            rb->SetReadBlock(inptr);
            insize = rb->CheckReadBlock(reinterpret_cast<char**>(&inbuf));
            if (insize == 0) {
                ccHalt();
            }
            inptr = 0;
        }
        const unsigned int avail = insize - inptr;
        const unsigned int take = len < avail ? len : avail;
        memcpy(dst, inbuf + inptr, take);
        dst += take;
        inptr += take;
        len -= take;
    }
}

unsigned int ccUngzip::read_u32_le()
{
    unsigned char b[4];
    read_bytes(b, 4);
    return static_cast<unsigned int>(b[0]) | (static_cast<unsigned int>(b[1]) << 8) | (static_cast<unsigned int>(b[2]) << 16) | (static_cast<unsigned int>(b[3]) << 24);
}

unsigned int ccUngzip::DecodeLz4Frame()
{
    // Magic bytes 0x04, 0x22 already consumed; verify remaining 0x4D, 0x18.
    if (get_byte() != 0x4D || get_byte() != 0x18) {
        ccHalt();
    }

    const unsigned char flg = get_byte();
    (void)get_byte(); // BD (block max size)
    if (flg & 0x08) {
        unsigned char skip8[8];
        read_bytes(skip8, 8);
    }
    if (flg & 0x01) {
        (void)read_u32_le();
    }
    (void)get_byte(); // Header checksum

    const bool hasBlockChecksum = (flg & 0x10) != 0;
    const bool hasContentChecksum = (flg & 0x04) != 0;

    // Acquire the initial output slot before entering the loop so wb->EndWriteBlock()
    // always observes wbend != 0 even if cancelled before block 0 completes.
    unsigned char* dst = nullptr;
    unsigned int dstCap = wb->CheckWriteBlock(reinterpret_cast<char**>(&dst));
    if (dstCap == 0) {
        ccHalt();
    }

    unsigned char* const flatOut = dst;
    const unsigned int flatCap = dstCap;
    bool wroteAny = false;

    for (;;) {
        if (wb->CheckCancelWriteBlock()) {
            wb->EndWriteBlock();
            rb->CancelReadBlock();
            rb->EndReadBlock();
            ccFree(window);
            window = nullptr;
            WSIZE = 0;
            return bytes_out;
        }

        const unsigned int bhdr = read_u32_le();
        if (bhdr == 0) {
            break; // Standard LZ4 Frame EndMark
        }

        const bool uncomp = (bhdr & 0x80000000U) != 0;
        const unsigned int bsz = bhdr & 0x7FFFFFFFU;

        if (wb->buffType != 2) {
            if (wroteAny) {
                dstCap = wb->CheckWriteBlock(reinterpret_cast<char**>(&dst));
                if (dstCap == 0) {
                    ccHalt();
                }
            }
        }
        else {
            dst = flatOut + bytes_out;
            dstCap = flatCap - bytes_out;
        }

        unsigned int op = 0;
        if (uncomp) {
            if (bsz > dstCap) {
                ccHalt();
            }
            read_bytes(dst, bsz);
            op = bsz;
        }
        else {
            // Fast path: decode directly out of the current rb ring block when contiguous.
            const unsigned char* src = nullptr;
            if (inptr + bsz <= insize) {
                src = inbuf + inptr;
                inptr += bsz;
            }
            else {
                if (!window || WSIZE < bsz) {
                    ccFree(window);
                    WSIZE = bsz > 0x8000U ? bsz : 0x8000U;
                    window = static_cast<unsigned char*>(ccMalloc(WSIZE));
                }
                read_bytes(window, bsz);
                src = window;
            }

            const unsigned char* ip = src;
            const unsigned char* const iend = src + bsz;
            while (ip < iend) {
                const unsigned int tok = *ip++;
                unsigned int lit = tok >> 4;
                if (lit == 15U) {
                    unsigned int s;
                    do {
                        s = *ip++;
                        lit += s;
                    } while (s == 255U);
                }
                if (lit > 0) {
                    memcpy(dst + op, ip, lit);
                    ip += lit;
                    op += lit;
                }
                if (ip >= iend) {
                    break;
                }
                const unsigned int off = static_cast<unsigned int>(ip[0]) | (static_cast<unsigned int>(ip[1]) << 8);
                ip += 2;
                unsigned int ml = (tok & 0x0FU) + 4U;
                if ((tok & 0x0FU) == 15U) {
                    unsigned int s;
                    do {
                        s = *ip++;
                        ml += s;
                    } while (s == 255U);
                }
                unsigned char* outp = dst + op;
                const unsigned char* match = outp - off;
                if (off >= ml) {
                    memcpy(outp, match, ml);
                }
                else {
                    for (unsigned int k = 0; k < ml; k++) {
                        outp[k] = match[k];
                    }
                }
                op += ml;
            }
        }

        if (hasBlockChecksum) {
            (void)read_u32_le();
        }

        if (wb->buffType != 2) {
            wb->SetWriteBlock(op);
        }
        bytes_out += op;
        wroteAny = true;
    }

    if (hasContentChecksum) {
        (void)read_u32_le();
    }

    rb->EndReadBlock();
    wb->EndWriteBlock();
    ccFree(window);
    window = nullptr;
    WSIZE = 0;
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

int ccUngzip::GetMethod(int)
{
    unsigned int stamp, len;
    char c;
    char magic[2];
    method = -1;
    magic[0] = static_cast<char>(get_byte());
    magic[1] = static_cast<char>(get_byte());
    // The old-format check compares both bytes with the first byte of its signature.
    if ((magic[0] == static_cast<const char*>(GZIP_MAGIC)[0] && magic[1] == static_cast<const char*>(GZIP_MAGIC)[1])
        || (magic[0] == static_cast<const char*>(OLD_GZIP_MAGIC)[0] && magic[1] == static_cast<const char*>(OLD_GZIP_MAGIC)[0])) {
        method = get_byte();

        if (method != DEFLATED) {
            exit_code = 1;
            return -1;
        }

        flags = get_byte();

        stamp = get_byte();
        stamp |= (unsigned int)get_byte() << 8;
        stamp |= (unsigned int)get_byte() << 16;
        stamp |= (unsigned int)get_byte() << 24;
        if (stamp != 0) {
            time_stamp = stamp;
        }

        (void)get_byte(); // Extra flags
        (void)get_byte(); // Originating operating system

        if ((flags & EXTRA_FIELD) != 0) {
            len = get_byte();
            len |= (unsigned int)get_byte() << 8;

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
    unsigned int a; // counter for codes of length k
    unsigned int c[BMAX + 1]; // bit length count table
    unsigned int f; // i repeats in table every f entries
    int g;
    int h; // table level
    unsigned int i; // counter, current code
    unsigned int j;
    int k; // number of bits in current code
    int l; // bits per table (returned in m)
    unsigned int* p; // pointer into c[], b[], or v[]
    huft* q; // points to current table
    huft r;
    huft* u[BMAX]; // table stack
    unsigned int v[N_MAX]; // values in order of bit length
    int w; // bits before this table == (l * h)
    unsigned int x[BMAX + 1]; // bit offsets, then code stack
    unsigned int* xp;
    int y; // number of dummy codes added
    unsigned int z; // number of entries in current table

    // Generate counts for each bit length
    memzero((char*)c, sizeof(c));
    p = b;
    i = n;
    do {
        // Width zero denotes an unused symbol, but must be counted for the empty-tree test.
        // Every width must be in 0..BMAX because it directly indexes the count table.
        c[*p]++;
        p++;
    } while (--i);
    if (c[0] == n) // null input--all zero length codes
    {
        *t = (huft*)0;
        *m = 0;
        return 0;
    }

    // Find minimum and maximum length, bound *m by those
    l = *m;
    for (j = 1; j <= BMAX; j++) {
        if (c[j]) {
            break;
        }
    }
    k = j; // minimum code length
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

    // Adjust last length count to fill out codes, if needed
    for (y = 1 << j; j < i; j++, y <<= 1) {
        if ((y -= c[j]) < 0) {
            return 2; // bad input: more codes than bits
        }
    }
    if ((y -= c[i]) < 0) {
        return 2;
    }
    c[i] += y;

    // Generate starting offsets into the value table for each length
    x[1] = j = 0;
    p = c + 1;
    xp = x + 2;
    while (--i) { // note that i == g from above
        *xp++ = (j += *p++);
    }

    // Make a table of values in order of bit lengths
    p = b;
    i = 0;
    do {
        if ((j = *p++) != 0) {
            v[x[j]++] = i;
        }
    } while (++i < n);

    // Generate the Huffman codes and for each, make the table entries
    x[0] = i = 0; // first Huffman code is zero
    p = v;
    h = -1; // no tables yet--level -1
    w = -l;
    u[0] = (huft*)0;
    q = (huft*)0;
    z = 0;

    // go through the bit lengths (k already is bits in shortest code)
    for (; k <= g; k++) {
        a = c[k];
        while (a--) {
            // here i is the Huffman code of length k bits for value *p
            // make tables up to required level
            while (k > w + l) {
                h++;
                w += l; // previous table always l bits

                // compute minimum size table less than or equal to l bits
                z = (z = g - w) > (unsigned int)l ? l : z;
                if ((f = 1 << (j = k - w)) > a + 1) // try a k-w bit table
                { // too few codes for k-w bit table
                    f -= a + 1; // deduct codes from patterns left
                    xp = c + k;
                    while (++j < z) // try smaller tables up to z bits
                    {
                        if ((f <<= 1) <= *++xp) {
                            break; // enough codes to use up j bits
                        }
                        f -= *xp;
                    }
                }
                z = 1 << j;

                // allocate and link in new table
                if ((q = (huft*)ccMalloc((z + 1) * sizeof(huft))) == (huft*)0) {
                    if (h) {
                        huft_free(u[0]);
                    }
                    return 3; // not enough memory
                }
                hufts += z + 1;
                *t = q + 1; // link to list for huft_free()
                *(t = &(q->v.t)) = (huft*)0;
                u[h] = ++q; // table starts after link

                // connect to last table, if there is one
                if (h) {
                    x[h] = i; // save pattern for backing up
                    r.b = (unsigned char)l; // bits to dump before this table
                    r.e = (unsigned char)(16 + j); // bits in this table
                    r.v.t = q;
                    j = i >> (w - l);
                    u[h - 1][j] = r;
                }
            }

            // set up table entry in r
            r.b = (unsigned char)(k - w);
            if (p >= v + n) {
                r.e = 99; // out of values--invalid code
            }
            else if (*p < s) {
                r.e = (unsigned char)(*p < 256 ? 16 : 15); // 256 is end-of-block code
                r.v.n = (unsigned short)(*p);
                p++;
            }
            else {
                r.e = (unsigned char)e[*p - s]; // non-simple--look up in lists
                r.v.n = d[*p++ - s];
            }

            // fill code-like entries with r
            f = 1 << (k - w);
            for (j = i >> w; j < z; j += f) {
                q[j] = r;
            }

            // backwards increment the k-bit code i
            for (j = 1 << (k - 1); i & j; j >>= 1) {
                i ^= j;
            }
            i ^= j;

            // backup over finished tables
            while ((i & ((1 << w) - 1)) != x[h]) {
                h--; // don't need to update q
                w -= l;
            }
        }
    }

    // Return true (1) if we were given an incomplete table
    return y != 0 && g != 1;
}

int ccUngzip::huft_free(huft* t)
{
    huft* p;
    huft* q;

    // Each allocation begins with a dummy entry holding the next table link.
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
    // The stored block starts on the next byte boundary.
    //   LEN   Unsigned 16-bit byte count, little-endian
    //   NLEN  One's complement of LEN, little-endian
    unsigned int n;
    unsigned int w;
    unsigned int b;
    unsigned int k;

    // The block header may have brought payload bytes into the bit buffer.
    b = bb;
    k = bk;
    w = wp;

    // Discard only the bits before the next byte boundary.
    n = k & 7;
    DUMPBITS(n);

    // Check LEN against NLEN before writing any bytes to the window.
    NEEDBITS(16)
    n = b & 0xffff;
    DUMPBITS(16)
    NEEDBITS(16)
    if (n != (~b & 0xffff)) {
        return 1;
    }

    DUMPBITS(16)

    // Copy the stored data through the same output window as decoded blocks.
    while (n--) {
        NEEDBITS(8)
        slide[w++] = static_cast<unsigned char>(b);
        if (w == WSIZE) {
            flush_output(w);

            w = 0;
        }
        DUMPBITS(8)
    }

    // Hand the remaining bits and partial window back to the next block.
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

    // Fixed literal/length codes include reserved symbols 286 and 287,
    // since their lengths still affect the canonical code assignment.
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

    // Distance symbols 30 and 31 are reserved, leaving 30 five-bit codes.
    for (i = 0; i < 30; i++) {
        l[i] = 5;
    }
    bd = 5;

    if ((i = huft_build(l, 30, 0, cpdist, cpdext, &td, &bd)) > 1) {
        huft_free(tl);
        return i;
    }

    // Decode through literal/length symbol 256, the end-of-block code.
    if (inflate_codes(tl, td, bl, bd)) {
        return 1;
    }

    // Each table owns a linked allocation chain.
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

    // The header gives the sizes of the code-length, literal/length and distance alphabets.
    unsigned int nb;
    unsigned int nl;
    unsigned int nd;
    // A repeat may span the boundary between the literal/length and distance alphabets.
    unsigned int ll[286 + 30];

    unsigned int b;
    unsigned int k;

    // The preceding block header may share a byte with HLIT.
    b = bb;
    k = bk;

    // The three fields store counts minus 257, 1 and 4 respectively.
    NEEDBITS(5)
    nl = 257 + (b & 0x1f);
    DUMPBITS(5)
    NEEDBITS(5)
    nd = 1 + (b & 0x1f);
    DUMPBITS(5)
    NEEDBITS(4)
    nb = 4 + (b & 0xf);
    DUMPBITS(4)

    // Two encodings in each five-bit count field are reserved.
    if (nl > 286 || nd > 30) {
        return 1;
    }

    // The code-length alphabet is transmitted in border order. Omitted symbols have length zero.
    for (j = 0; j < nb; j++) {
        NEEDBITS(3)
        ll[border[j]] = b & 7;
        DUMPBITS(3)
    }
    for (; j < 19; j++) {
        ll[border[j]] = 0;
    }

    // The lengths of the code-length codes are three-bit fields, so one lookup level is enough.
    bl = 7;

    if ((i = huft_build(ll, 19, 19, 0, 0, &tl, &bl)) != 0) {
        if (i == 1) {
            huft_free(tl);
        }
        return i;
    }

    // Code 16 repeats the preceding length. Codes 17 and 18 repeat a length of zero.
    n = nl + nd;
    m = mask_bits[bl];
    i = l = 0;
    while (static_cast<unsigned int>(i) < n) {
        NEEDBITS(static_cast<unsigned int>(bl))
        j = (td = tl + (b & m))->b;
        DUMPBITS(j)
        j = td->v.n;
        if (j < 16) {
            ll[i++] = l = j;
        }
        else if (j == 16) {
            NEEDBITS(2)
            j = 3 + (b & 3);
            DUMPBITS(2)
            if (static_cast<unsigned int>(i) + j > n) {
                return 1;
            }
            while (j--) {
                ll[i++] = l;
            }
        }
        else if (j == 17) {
            NEEDBITS(3)
            j = 3 + (b & 7);
            DUMPBITS(3)
            if (static_cast<unsigned int>(i) + j > n) {
                return 1;
            }
            while (j--) {
                ll[i++] = 0;
            }
            l = 0;
        }
        else {
            NEEDBITS(7)
            j = 11 + (b & 0x7f);
            DUMPBITS(7)
            if (static_cast<unsigned int>(i) + j > n) {
                return 1;
            }
            while (j--) {
                ll[i++] = 0;
            }
            l = 0;
        }
    }

    huft_free(tl);

    // The payload decoder resumes at the first compressed symbol.
    bb = b;
    bk = k;

    // A return of 1 leaves an incomplete table for the caller to free.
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
    // The DEFLATE header starts at the current bit position.
    //   First bit      BFINAL
    //   Next two bits  BTYPE, least-significant bit first
    unsigned int t;
    unsigned int b;
    unsigned int k;

    // bb can still hold lookahead from the previous block.
    b = bb;
    k = bk;

    // The outer loop decodes the final block's payload before stopping.
    NEEDBITS(1)
    *e = (int)b & 1;
    DUMPBITS(1)

    // Codes 0, 1 and 2 select stored, fixed and dynamic blocks respectively.
    NEEDBITS(2)
    t = (unsigned int)b & 3;
    DUMPBITS(2)

    // Refilling the bit buffer may already have read part of the payload.
    bb = b;
    bk = k;

    // A stored block discards bits up to the next byte boundary.
    // A Huffman block begins immediately after BTYPE and can share
    // the last header byte with the first Huffman code.
    if (t == 2) {
        return inflate_dynamic();
    }
    if (t == 0) {
        return inflate_stored();
    }
    if (t == 1) {
        return inflate_fixed();
    }

    // BTYPE 3 is reserved.
    return 2;
}

int ccUngzip::inflate()
{
    int e;
    int r;
    unsigned int h;

    // Reset the output window and input bit accumulator.
    wp = 0;
    bk = 0;
    bb = 0;

    // Decode blocks until the final-block flag is set.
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

    // Return whole lookahead bytes to the input for the trailer.
    // The next read is byte-aligned, so unused bits in the last
    // meaningful byte can be discarded.
    while (bk >= 8) {
        bk -= 8;
        inptr--;
    }

    // Flush the final output remaining in the window.
    flush_window();

    // h is the peak number of Huffman table entries for any one block.
#ifdef DEBUG
    fprintf(stderr, "<%u> ", h);
#endif
    return 0;
}

// huft_build adapted from Mark Adler's gzip 1.2.4 inflate.c by the IMOQ decompilation project, 2026-11-20.
