#include "cchalt.h"
#include "ccinterrupt.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"

enum {
    BlockEmpty,
    BlockFull,
    BlockEndOfStream
};

void ccRingBufferTh::AdvanceBlock(BlockInfo*& block) const
{
    ++block;
    if (block == blockInfo + blockNum) {
        block = blockInfo;
    }
}

ccRingBufferTh::~ccRingBufferTh()
{
    CloseBuffer();
}

void ccRingBufferTh::OpenDataSize(void* address, usize size)
{
    CloseBuffer();
    if (!address || !size) {
        return;
    }
    buffAdrs = static_cast<char*>(address);
    buffSize = blockSize = size;
    buffType = 2;
    blockNum = 1;
    blockInfo = static_cast<BlockInfo*>(ccMemalign(0x80, sizeof(BlockInfo)));
    *blockInfo = { size, buffAdrs, BlockEndOfStream };
    rblock = blockInfo;
    rbptr = buffAdrs;
    rbend = buffAdrs + size;
}

void ccRingBufferTh::OpenBufferData(void* address, usize size, usize block_size)
{
    if (!size || !block_size) {
        ccHalt();
    }
    OpenBuffer(address, block_size, 1 + (size - 1) / block_size);
    buffSize = size;
    buffType = 1;
}

void ccRingBufferTh::OpenBuffer(usize block_size, usize count)
{
    OpenBuffer(nullptr, block_size, count);
}

void ccRingBufferTh::OpenBuffer(void* address, usize block_size, usize count)
{
    CloseBuffer();
    if (!block_size || !count || count > SIZE_MAX / block_size || count > SIZE_MAX / sizeof(BlockInfo)) {
        ccHalt();
    }
    blockSize = block_size;
    blockNum = count;
    buffSize = block_size * count;
    buffMine = !address;
    buffAdrs = static_cast<char*>(address ? address : ccMemalign(0x80, buffSize));
    blockInfo = static_cast<BlockInfo*>(ccMemalign(0x80, count * sizeof(BlockInfo)));
    for (usize index = 0; index < count; ++index) {
        blockInfo[index] = { 0, buffAdrs + blockSize * index, BlockEmpty };
    }
    wblock = rblock = blockInfo;
}

void ccRingBufferTh::CloseBuffer()
{
    ccFree(blockInfo);
    if (buffMine) {
        ccFree(buffAdrs);
    }
    blockInfo = wblock = rblock = nullptr;
    wbptr = wbend = rbptr = rbend = buffAdrs = nullptr;
    blockSize = blockNum = buffSize = 0;
    buffMine = exitWrite = false;
    buffType = 0;
}

void ccRingBufferTh::EndWriteBlock()
{
    if (!wbend) {
        CheckWriteBlock(nullptr);
    }
    int enabled = DIntr();
    wblock->size = wbptr - wblock->adrs;
    wblock->state = BlockEndOfStream;
    AdvanceBlock(wblock);
    wbptr = wbend = nullptr;
    exitWrite = false;
    RestoreInterrupts(enabled);
}

usize ccRingBufferTh::CheckWriteBlock(char** address)
{
    if (wbptr == wbend) {
        if (wbptr) {
            int enabled = DIntr();
            wblock->size = wbptr - wblock->adrs;
            wblock->state = BlockFull;
            AdvanceBlock(wblock);
            RestoreInterrupts(enabled);
        }
        while (wblock->state != BlockEmpty) {
            ccBreathThread(1);
        }
        wbptr = wblock->adrs;
        usize remaining = buffSize - (wbptr - buffAdrs);
        wbend = wbptr + (blockSize < remaining ? blockSize : remaining);
    }
    if (address) {
        *address = wbptr;
    }
    return wbend - wbptr;
}

void ccRingBufferTh::SetWriteBlock(usize size)
{
    if (!wbptr || size > static_cast<usize>(wbend - wbptr)) {
        ccHalt();
    }
    wbptr += size;
}

void ccRingBufferTh::CancelReadBlock()
{
    while (rblock && rblock->state != BlockEndOfStream) {
        if (rblock->state == BlockEmpty) {
            exitWrite = true;
            ccBreathThread(1);
        }
        else {
            EndReadBlock();
        }
    }
}

void ccRingBufferTh::EndReadBlock()
{
    if (!rblock || rblock->state == BlockEmpty) {
        return;
    }
    int enabled = DIntr();
    if (!buffType) {
        rblock->size = 0;
        rblock->state = BlockEmpty;
    }
    AdvanceBlock(rblock);
    rbptr = rbend = nullptr;
    RestoreInterrupts(enabled);
}

usize ccRingBufferTh::CheckReadBlock(char** address)
{
    if (rblock && rbptr == rbend) {
        if (rbptr && rblock->state != BlockEndOfStream) {
            EndReadBlock();
        }
        if (!rbptr) {
            while (rblock->state == BlockEmpty) {
                ccBreathThread(1);
            }
            rbptr = rblock->adrs;
            rbend = rbptr + rblock->size;
        }
    }
    if (address) {
        *address = rbptr;
    }
    return rbptr ? rbend - rbptr : 0;
}

void ccRingBufferTh::SetReadBlock(usize size)
{
    if (!rbptr || size > static_cast<usize>(rbend - rbptr)) {
        ccHalt();
    }
    rbptr += size;
}

void* ccRingBufferTh::GetReadPointer() const
{
    return buffType ? rbptr : nullptr;
}

void ccRingBufferTh::SetReadPointer(void* address)
{
    usize offset = reinterpret_cast<upointer>(address) - reinterpret_cast<upointer>(buffAdrs);
    if (!buffType || offset > buffSize) {
        return;
    }
    usize index = offset == buffSize ? blockNum - 1 : offset / blockSize;
    BlockInfo* block = blockInfo + index;
    if (block->state == BlockEmpty || offset - index * blockSize > block->size) {
        return;
    }
    rblock = block;
    rbptr = static_cast<char*>(address);
    rbend = block->adrs + block->size;
}

template <class T> static T Read_Value(ccRingBufferTh& buffer)
{
    T value;
    buffer.ReadStruct(&value, sizeof(value));
    return value;
}

u8 ccRingBufferTh::ReadU8()
{
    return Read_Value<u8>(*this);
}

u16 ccRingBufferTh::ReadU16()
{
    return Read_Value<u16>(*this);
}

s16 ccRingBufferTh::ReadS16()
{
    return Read_Value<s16>(*this);
}

u32 ccRingBufferTh::ReadU32()
{
    return Read_Value<u32>(*this);
}

s32 ccRingBufferTh::ReadS32()
{
    return Read_Value<s32>(*this);
}

float ccRingBufferTh::ReadFloat()
{
    return Read_Value<float>(*this);
}

void ccRingBufferTh::ReadStruct(void* data, usize size)
{
    auto* output = static_cast<char*>(data);
    while (size) {
        if (rbptr == rbend && !CheckReadBlock(nullptr)) {
            if (output) {
                __builtin_memset(output, 0, size);
            }
            return;
        }
        usize available = rbend - rbptr;
        usize count = size < available ? size : available;
        if (output) {
            __builtin_memcpy(output, rbptr, count);
            output += count;
        }
        rbptr += count;
        size -= count;
    }
}

void ccRingBufferTh::ReadPadding(usize alignment)
{
    if (!alignment) {
        return;
    }
    usize padding = -reinterpret_cast<upointer>(rbptr) & (alignment - 1);
    while (padding) {
        usize available = CheckReadBlock(nullptr);
        if (!available) {
            return;
        }
        usize count = padding < available ? padding : available;
        rbptr += count;
        padding -= count;
    }
}
