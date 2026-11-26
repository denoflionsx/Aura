#include "cchalt.h"
#include "ccinterrupt.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"

enum {
    BlockEmpty = 0,
    BlockFull = 1,
    BlockEndOfStream = 2
};

static inline void AdvanceBlock(BlockInfo*& current, const ccRingBufferTh* buffer)
{
    current = current + 1 < buffer->blockInfo + buffer->blockNum ? current + 1 : buffer->blockInfo;
}

ccRingBufferTh::ccRingBufferTh()
{
    wbptr = wbend = 0;

    rbptr = rbend = 0;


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
    unsigned int brest = size;








    bnum = (brest + bsize - 1) / bsize;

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

    wbyte = rbyte = 0;

    wbptr = wbend = 0;

    rbptr = rbend = 0;

    wblock = blockInfo;
    rblock = blockInfo;
    if (blockInfo) {
        for (i = 0; i < blockNum; i++) {
            blockInfo[i].size = 0;
            blockInfo[i].adrs = buffAdrs + blockSize * i;
            blockInfo[i].state = BlockEmpty;
        }
    }
}

int ccRingBufferTh::CheckCancelWriteBlock()
{
    return exitWrite;
}

static inline void SetBlockAddress(char** output, char* const& address)
{
    if (output) {
        *output = address;
    }
}

void ccRingBufferTh::EndWriteBlock()
{
    int f;

    f = DIntr();
    if (wbend) {
        wblock->size = wbptr - wblock->adrs;
        wblock->state = BlockEndOfStream;
        wbyte += wblock->size;


        AdvanceBlock(wblock, this);
        wbptr = 0;
        wbend = 0;
    }
    exitWrite = 0;
    RestoreInterrupts(f);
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
        wblock->state = BlockFull;
        wbyte += wblock->size;

        AdvanceBlock(wblock, this);
        wbend = 0;
    }
    RestoreInterrupts(f);





    while (wblock->state != BlockEmpty) {

        ccBreathThread(1);
    }


    f = DIntr();

    wbptr = wblock->adrs;
    wbend = wblock->adrs + blockSize;
    wsize = blockSize;
end:
    RestoreInterrupts(f);

    SetBlockAddress(wadrs, wbptr);
    if (wblock->state != BlockEmpty) {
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


    while (rblock && rblock->state != BlockEndOfStream) {


        if (rblock->state == BlockEmpty) {

            exitWrite = 1;

            RestoreInterrupts(f);




            while (rblock && rblock->state == BlockEmpty) {

                ccBreathThread(1);
            }
            f = DIntr();
        }
        else {


            rblock->size = 0;
            rblock->state = BlockEmpty;


            AdvanceBlock(rblock, this);
        }
    }
    RestoreInterrupts(f);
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
            rblock->state = BlockEmpty;
        }

        AdvanceBlock(rblock, this);
        rbptr = 0;
        rbend = 0;
    }
    RestoreInterrupts(f);
}

unsigned int ccRingBufferTh::CheckReadBlock(char** radrs)
{
    int f;
    unsigned int rsize;
    f = DIntr();



    if (rbend) {

        rsize = rbend - rbptr;
        if (rsize) {
            goto end;
        }
        if (rblock->state == BlockEndOfStream) {
            goto end;
        }
        if (!buffType) {
            rbyte += rblock->size;
            rblock->size = 0;
            rblock->state = BlockEmpty;
        }

        AdvanceBlock(rblock, this);
        rbend = 0;
    }
    RestoreInterrupts(f);




    while (rblock->state == BlockEmpty) {

        ccBreathThread(1);
    }


    f = DIntr();


    rbptr = rblock->adrs;
    rbend = rblock->adrs + blockSize;
    rsize = rblock->size;
end:
    RestoreInterrupts(f);

    SetBlockAddress(radrs, rbptr);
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
    rblock = &blockInfo[cnt];
#else

    cnt = (char*)adrs - buffAdrs;
    rblock = &blockInfo[cnt / blockSize];
#endif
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

template <class T> static inline void CopyBlockValue(void*& data, char*& source, unsigned int present = 1)
{
    if (present) {
        *static_cast<T*>(data) = *reinterpret_cast<T*&>(source)++;
        data = static_cast<T*>(data) + 1;
    }
}

void ccRingBufferTh::ReadStruct(void* data, unsigned int size)
{
    unsigned int rsize;
    unsigned int size1;
    unsigned int i;
    while (size) {
        if (rbptr < rbend || size <= (rsize = CheckReadBlock(0))) {


            size1 = rbend - rbptr;
            size1 = size1 < size ? size1 : size;
            size -= size1;
            if (size1) {
                for (i = 0; i < size1 / 4; i++) {
                    CopyBlockValue<unsigned int>(data, rbptr);
                }
                CopyBlockValue<unsigned short>(data, rbptr, (size1 >> 1) & 1);
                CopyBlockValue<unsigned char>(data, rbptr, size1 & 1);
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
