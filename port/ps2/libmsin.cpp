// libmsin: MIDI messages into the sound library's stream buffers, ported from
// IMOQ_Decomp/src/sdk/libmsin/sceMSIn_Init.c. The buffers are game memory that the
// IOP-side synthesizer drains; until the sound replacement exists nobody drains them,
// so they fill up and further messages fail as they would with a stalled IOP.
#include <cstdint>

namespace {

// Same field order as the game's declarations (sndSYS.CPP), so host layouts agree.
struct CslBuffCtx {
    int sema;
    void* buff;
};

struct CslBuffGrp {
    int buffNum;
    CslBuffCtx* buffCtx;
};

struct CslCtx {
    int buffGrpNum;
    CslBuffGrp* buffGrp;
    void* conf;
    void* callBack;
    char** extmod;
};

struct CslMidiStream {
    uint32_t buffsize;
    uint32_t validsize;
    unsigned char data[1];
};

int put_message(CslCtx* ctx, unsigned int port, const unsigned char* data, unsigned int size)
{
    if (!ctx) {
        return -1;
    }
    CslBuffGrp* group = &ctx->buffGrp[1];
    if (port >= static_cast<unsigned int>(group->buffNum)) {
        return -1;
    }
    CslMidiStream* buffer = static_cast<CslMidiStream*>(group->buffCtx[port].buff);
    uint32_t used = buffer->validsize;
    uint32_t next = used + size;
    if (buffer->buffsize < next + 8) {
        return -1;
    }
    unsigned char* out = buffer->data + used;
    buffer->validsize = next;
    while (size--) {
        *out++ = *data++;
    }
    return 0;
}

} // namespace

extern "C" {

int sceMSIn_Init(CslCtx* ctx)
{
    if (!ctx || ctx->buffGrpNum < 2 || !ctx->buffGrp) {
        return -1;
    }
    int count = ctx->buffGrp[1].buffNum;
    CslBuffCtx* buffers = ctx->buffGrp[1].buffCtx;
    if (!count || !buffers) {
        return -1;
    }
    for (int i = 0; i < count; i++) {
        CslMidiStream* buffer = static_cast<CslMidiStream*>(buffers[i].buff);
        if (!buffer || buffer->buffsize < 8) {
            return -1;
        }
    }
    return 0;
}

int sceMSIn_ATick(CslCtx*)
{
    return 0;
}

int sceMSIn_Load(CslCtx*)
{
    return 0;
}

// Channel messages: 2 bytes for note-off/program/channel pressure, 3 for the rest.
int sceMSIn_PutMsg(CslCtx* ctx, unsigned int port, unsigned int msg)
{
    unsigned int size;
    switch (msg & 0xF0) {
    case 0x80:
    case 0xC0:
    case 0xD0:
        size = 2;
        break;
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        size = 3;
        break;
    default:
        return -1;
    }
    // The packed message's low bytes are the MIDI bytes (little-endian, as on the EE).
    unsigned char bytes[4] = {
        static_cast<unsigned char>(msg),
        static_cast<unsigned char>(msg >> 8),
        static_cast<unsigned char>(msg >> 16),
        static_cast<unsigned char>(msg >> 24),
    };
    return put_message(ctx, port, bytes, size);
}

// System exclusive: 0xF0 ... 0xF7 within size bytes.
int sceMSIn_PutExcMsg(CslCtx* ctx, unsigned int port, unsigned char* msg, unsigned int size)
{
    const unsigned char* p = msg;
    if (*p++ != 0xF0) {
        return -1;
    }
    for (unsigned int length = 2; length <= size; length++) {
        if (*p++ == 0xF7) {
            return put_message(ctx, port, msg, length);
        }
    }
    return -1;
}

// Sony's extended messages: 0xF9 (5 bytes) and 0xFD (7 bytes).
int sceMSIn_PutHsMsg(CslCtx* ctx, unsigned int port, unsigned char* msg)
{
    unsigned int size;
    switch (msg[0]) {
    case 0xF9:
        size = 5;
        break;
    case 0xFD:
        size = 7;
        break;
    default:
        return -1;
    }
    return put_message(ctx, port, msg, size);
}

} // extern "C"
