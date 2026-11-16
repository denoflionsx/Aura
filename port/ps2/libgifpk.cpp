// libgifpk, ported from IMOQ_Decomp/src/sdk/sceGifPk*.c with 64-bit-safe types.
// The packet struct keeps the SDK's field order (pointers are host-sized).
#include "ps2/memory.h"

#include <cstdint>

namespace {

typedef unsigned __int128 u128;

struct GifPacket {
    uint32_t* current;
    u128* base;
    u128* dma_tag;
    uint64_t* gif_tag;
};

inline bool misaligned(const void* p)
{
    return (reinterpret_cast<uintptr_t>(p) & 0xc) != 0;
}

} // namespace

extern "C" {

void sceGifPkInit(GifPacket* pk, u128* base)
{
    pk->dma_tag = nullptr;
    pk->base = base;
    pk->current = reinterpret_cast<uint32_t*>(base);
}

void sceGifPkReset(GifPacket* pk)
{
    pk->dma_tag = nullptr;
    pk->current = reinterpret_cast<uint32_t*>(pk->base);
}

uint32_t* sceGifPkTerminate(GifPacket* pk)
{
    uint32_t* cur = pk->current;
    while (misaligned(cur)) {
        *cur++ = 0;
    }
    if (pk->dma_tag) {
        int qwc = static_cast<int>(reinterpret_cast<u128*>(cur) - pk->dma_tag - 1);
        *reinterpret_cast<uint32_t*>(pk->dma_tag) += qwc;
    }
    pk->current = cur;
    pk->dma_tag = nullptr;
    return cur;
}

static void put_dma_tag(GifPacket* pk, uint32_t w0, uint32_t w1, uint32_t opt1, uint32_t opt2)
{
    *pk->current++ = w0;
    *pk->current++ = w1;
    *pk->current++ = opt1;
    *pk->current++ = opt2;
}

void sceGifPkCnt(GifPacket* pk, unsigned int opt1, unsigned int opt2, unsigned int flag)
{
    pk->dma_tag = reinterpret_cast<u128*>(sceGifPkTerminate(pk));
    put_dma_tag(pk, flag | 0x10000000, 0, opt1, opt2);
}

void sceGifPkEnd(GifPacket* pk, unsigned int opt1, unsigned int opt2, unsigned int flag)
{
    pk->dma_tag = reinterpret_cast<u128*>(sceGifPkTerminate(pk));
    put_dma_tag(pk, flag | 0x70000000, 0, opt1, opt2);
}

void sceGifPkRef(GifPacket* pk, u128* ref, unsigned int size, unsigned int opt1, unsigned int opt2, unsigned int flag)
{
    sceGifPkTerminate(pk);
    // Keep the scratchpad bit, strip the CPU segment bits (as retail does).
    uint32_t addr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ref)) & 0x9fffffffu;
    put_dma_tag(pk, flag | size | 0x30000000, addr, opt1, opt2);
}

void sceGifPkOpenGifTag(GifPacket* pk, u128 tag)
{
    uint32_t* cur = pk->current;
    pk->current = cur + 4;
    pk->gif_tag = reinterpret_cast<uint64_t*>(cur);
    *reinterpret_cast<u128*>(cur) = tag;
}

void sceGifPkCloseGifTag(GifPacket* pk)
{
    uint64_t* tag = pk->gif_tag;
    uint32_t* cur = pk->current;
    uint64_t value = *tag;
    uint32_t count = static_cast<uint32_t>(reinterpret_cast<uint64_t*>(cur) - tag - 2);
    uint64_t format = (value >> 58) & 3;
    if (format != 1) {
        count >>= 1;
    }
    if (format != 2) {
        uint32_t regs = static_cast<uint32_t>(value >> 60);
        if (!regs) {
            regs = 16;
        }
        count = (count + regs - 1) / regs;
    }
    pk->gif_tag = nullptr;
    *tag = value + count;
    while (misaligned(cur)) {
        *cur++ = 0;
    }
    pk->current = cur;
}

void sceGifPkAddGsAD(GifPacket* pk, unsigned int addr, uint64_t data)
{
    uint64_t* cur = reinterpret_cast<uint64_t*>(pk->current);
    *cur++ = data;
    *cur++ = addr;
    pk->current = reinterpret_cast<uint32_t*>(cur);
}

uint32_t* sceGifPkReserve(GifPacket* pk, unsigned int count)
{
    uint32_t* cur = pk->current;
    pk->current += count;
    return cur;
}

} // extern "C"
