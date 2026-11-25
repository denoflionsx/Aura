#include "cchalt.h"
#include "eekernel.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"

ccRingBufferTh::ccRingBufferTh()
{
    wbend = 0;
    wbptr = 0;
    rbend = 0;
    rbptr = 0;
    buffAdrs = 0;
    buffSize = 0;
    blockInfo = 0;
    blockSize = 0;
    blockNum = 0;
    wsema = -1;
    rsema = -1;
    wblock = 0;
    rblock = 0;
    buffType = 0;
    exitWrite = 0;
    overCheck = 0;
}

ccRingBufferTh::~ccRingBufferTh()
{
    CloseBuffer();
}

// Reads straight from memory; one block from adrs up
void ccRingBufferTh::OpenData(void* adrs)
{
    OpenDataSize(adrs, (0xFFFFFFFF - (upointer)adrs) & 0xFFFFFFBF);
}

void ccRingBufferTh::OpenDataSize(void* adrs, unsigned int size)
{
    CloseBuffer();
    blockSize = size;
    blockNum = 1;
    buffSize = size;
    buffMine = 0;
    buffAdrs = (char*)adrs;
    blockInfo = (BlockInfo*)ccMemalign(0x80, sizeof(BlockInfo));
    exitWrite = 0;
    ResetBuffer();
    buffType = 2;
    SetWriteBlock(CheckWriteBlock(0));
    EndWriteBlock();
}

void ccRingBufferTh::OpenBufferData(void* adrs, unsigned int size, unsigned int bsize)
{
    unsigned int bnum;
    unsigned int brest;

    brest = size + bsize - 1;
    bnum = brest / bsize;
    OpenBuffer(adrs, bsize, bnum);
    buffType = 1;
}

void ccRingBufferTh::OpenBuffer(unsigned int bsize, unsigned int bnum)
{
    OpenBuffer(0, bsize, bnum);
}

void ccRingBufferTh::OpenBuffer(void* adrs, unsigned int bsize, unsigned int bnum)
{
    CloseBuffer();
    CreateSemas();
    blockSize = bsize;
    blockNum = bnum;
    buffSize = bsize * bnum;
    if (adrs) {
        buffMine = 0;
        buffAdrs = (char*)adrs;
    }
    else {
        buffMine = 1;
        buffAdrs = (char*)ccMemalign(0x80, buffSize);
    }

    blockInfo = (BlockInfo*)ccMemalign(0x80, bnum * sizeof(BlockInfo));
    exitWrite = 0;
    ResetBuffer();
    buffType = 0;
}

void ccRingBufferTh::CloseBuffer()
{
    if (wsema != -1) {
        DeleteSema(wsema);
        wsema = -1;
    }

    if (rsema != -1) {
        DeleteSema(rsema);
        rsema = -1;
    }

    ccFree(blockInfo);
    blockInfo = 0;
#ifdef PC_PORT
    wblock = 0;
    rblock = 0;
    wbptr = 0;
    wbend = 0;
    rbptr = 0;
    rbend = 0;
    blockNum = 0;
#endif
    if (buffMine && buffAdrs) {
        ccFree(buffAdrs);
    }

    buffMine = 0;
    buffAdrs = 0;
    buffSize = 0;
}

void ccRingBufferTh::ResetBuffer()
{
    unsigned int i;

    rbyte = 0;
    wbyte = 0;
    wbend = 0;
    wbptr = 0;
    rbend = 0;
    rbptr = 0;
    wblock = blockInfo;
    rblock = blockInfo;
    if (blockInfo) {
        for (i = 0; i < blockNum; i++) {
            blockInfo[i].size = 0;
            blockInfo[i].adrs = buffAdrs + blockSize * i;
            blockInfo[i].state = 0;
        }
    }
}

int ccRingBufferTh::CheckCancelWriteBlock()
{
    return exitWrite;
}

void ccRingBufferTh::EndWriteBlock()
{
    int f;

    f = DIntr();
    if (wbend) {
        wblock->size = wbptr - wblock->adrs;
        wblock->state = 2;
        wbyte += wblock->size;
        wblock = wblock + 1 < blockInfo + blockNum ? wblock + 1 : blockInfo;
        wbptr = 0;
        wbend = 0;
    }

    exitWrite = 0;
    if (f) {
        EIntr();
    }
}

unsigned int ccRingBufferTh::CheckWriteBlock(char** wadrs)
{
    int f;
    unsigned int wsize;

    f = DIntr();
    if (wbend) {
        wsize = wbend - wbptr;
        if (wsize) {
            goto end;
        }

        wblock->size = wbptr - wblock->adrs;
        wblock->state = 1;
        wbyte += wblock->size;
        wblock = wblock + 1 < blockInfo + blockNum ? wblock + 1 : blockInfo;
        wbend = 0;
    }

    if (f) {
        EIntr();
    }

    while (wblock->state) {
        ccBreathThread(1);
    }

    f = DIntr();
    wbptr = wblock->adrs;
    wbend = wblock->adrs + blockSize;
    wsize = blockSize;
end:
    if (f) {
        EIntr();
    }

    if (wadrs) {
        *wadrs = wbptr;
    }

    if (wblock->state) {
        ccHalt();
    }

    return wsize;
}

void ccRingBufferTh::SetWriteBlock(unsigned int wsize)
{
    wbptr += wsize;
}

void ccRingBufferTh::CancelReadBlock()
{
    int f;

#ifdef PC_PORT
    if (!rblock || !blockInfo || !blockNum) {
        return;
    }
#endif
    f = DIntr();
    while (rblock && rblock->state != 2) {
        if (rblock->state == 0) {
            exitWrite = 1;
            if (f) {
                EIntr();
            }

            while (rblock && rblock->state == 0) {
                ccBreathThread(1);
            }

            f = DIntr();
        }
        else {
            rblock->size = 0;
            rblock->state = 0;
            rblock = rblock + 1 < blockInfo + blockNum ? rblock + 1 : blockInfo;
        }
    }

    if (f) {
        EIntr();
    }
}

void ccRingBufferTh::EndReadBlock()
{
    int f;

#ifdef PC_PORT
    if (!rblock || !blockInfo || !blockNum) {
        return;
    }
#endif
    f = DIntr();
    if (rbend) {
        if (!buffType) {
            rbyte += rblock->size;
            rblock->size = 0;
            rblock->state = 0;
        }

        rblock = rblock + 1 < blockInfo + blockNum ? rblock + 1 : blockInfo;
        rbptr = 0;
        rbend = 0;
    }

    if (f) {
        EIntr();
    }
}

unsigned int ccRingBufferTh::CheckReadBlock(char** radrs)
{
    int f;
    unsigned int rsize;

    f = DIntr();
    if (rbend) {
        rsize = rbend - rbptr;
        if (rsize || rblock->state == 2) {
            goto end;
        }

        if (!buffType) {
            rbyte += rblock->size;
            rblock->size = 0;
            rblock->state = 0;
        }

        rblock = rblock + 1 < blockInfo + blockNum ? rblock + 1 : blockInfo;
        rbend = 0;
    }

    if (f) {
        EIntr();
    }

    while (!rblock->state) {
        ccBreathThread(1);
    }

    f = DIntr();
    rbptr = rblock->adrs;
    rbend = rblock->adrs + blockSize;
    rsize = rblock->size;
end:
    if (f) {
        EIntr();
    }

    if (radrs) {
        *radrs = rbptr;
    }

    return rsize;
}

void ccRingBufferTh::SetReadBlock(unsigned int rsize)
{
    rbptr += rsize;
}

void* ccRingBufferTh::GetReadPointer()
{
    if (buffType) {
        return rbptr;
    }

    return 0;
}

void ccRingBufferTh::SetReadPointer(void* adrs)
{
    unsigned int cnt;

#ifdef PC_PORT
    if (!blockInfo || !blockSize || !blockNum || !buffAdrs || (char*)adrs < buffAdrs) {
        return;
    }
    cnt = (unsigned int)(((upointer)adrs - (upointer)buffAdrs) / (upointer)blockSize);
    if (cnt >= blockNum) {
        cnt = blockNum - 1;
    }
#else
    cnt = ((char*)adrs - buffAdrs) / blockSize;
#endif
    rblock = &blockInfo[cnt];
    rbptr = (char*)adrs;
    rbend = rblock->adrs + blockSize;
}

unsigned char ccRingBufferTh::ReadU8()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((unsigned char*&)rbptr)++;
    }

    return 0;
}

unsigned short ccRingBufferTh::ReadU16()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((unsigned short*&)rbptr)++;
    }

    return 0;
}

signed short ccRingBufferTh::ReadS16()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((signed short*&)rbptr)++;
    }

    return 0;
}

unsigned int ccRingBufferTh::ReadU32()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((unsigned int*&)rbptr)++;
    }

    return 0;
}

int ccRingBufferTh::ReadS32()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((int*&)rbptr)++;
    }

    return 0;
}

float ccRingBufferTh::ReadFloat()
{
    if (rbptr < rbend || CheckReadBlock(0)) {
        return *((float*&)rbptr)++;
    }

    return 0.0f;
}

void ccRingBufferTh::ReadStruct(void* data, unsigned int size)
{
    unsigned int rsize;
    unsigned int size1;
    unsigned int i;

    while (size) {
        if (rbptr >= rbend) {
            rsize = CheckReadBlock(0);
            if (size > rsize) {
                continue;
            }
        }

        size1 = rbend - rbptr;
        size1 = size1 < size ? size1 : size;
        size -= size1;
        if (size1) {
            for (i = 0; i < size1 / 4; i++) {
                *(unsigned int*)data = *((unsigned int*&)rbptr)++;
                data = (char*)data + 4;
            }

            if ((size1 >> 1) & 1) {
                *(unsigned short*)data = *((unsigned short*&)rbptr)++;
                data = (char*)data + 2;
            }

            if (size1 & 1) {
                *(unsigned char*)data = *((unsigned char*&)rbptr)++;
                data = (char*)data + 1;
            }
        }
    }
}

void ccRingBufferTh::ReadPadding(int val)
{
    if (val) {
        rbptr = (char*)(((upointer)rbptr + (val - 1)) & ~(val - 1));
    }
}

// FAKEMATCH
static int DroppedCreateSema()
{
    SemaParam sp;

    sp.currentCount = 1;
    sp.maxCount = 1;
    sp.initCount = 0;
    return CreateSema(&sp);
}
