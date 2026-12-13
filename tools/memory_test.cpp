#include "pc_memory.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"

#ifdef IMOQ_HAVE_MINIZ
#include "system/ungzip.h"
#include <algorithm>
#include <miniz.h>
#include <vector>
#endif

#include <cassert>
#include <cstdlib>
#include <cstring>

alignas(16) static char sMemory[2 << 20];

extern "C" u8* imoq_ee_ram()
{
    return reinterpret_cast<u8*>(sMemory);
}

extern "C" size_t imoq_ee_ram_size()
{
    return sizeof(sMemory);
}

extern "C" void* ps2_malloc(usize size)
{
    assert(size <= sizeof(sMemory));
    return sMemory;
}

extern "C" int DIntr()
{
    return 1;
}

extern "C" int EIntr()
{
    return 0;
}

void ccBreathThread(int)
{
    std::abort();
}

int PC_HeapChecking()
{
    return 1;
}

void PC_HeapBadFree(void*)
{
    std::abort();
}

void PC_HeapFill(void* address, usize size)
{
    std::memset(address, 0, size);
}

static void Check_Heap()
{
    assert(PC_In_EE_RAM(sMemory, sizeof(sMemory)));
    assert(PC_In_EE_RAM(sMemory + sizeof(sMemory), 0));
    assert(!PC_In_EE_RAM(sMemory + sizeof(sMemory), 1));
    assert(!PC_In_EE_RAM(sMemory + 1, SIZE_MAX));
    assert(!PC_In_EE_RAM(nullptr, 0));

    usize capacity = ccHeap::heapTop->Gap();
    assert(!ccMemalignTryTop(64, capacity));
    assert(!ccMemalignTryTop(64, SIZE_MAX));
    assert(!ccMemalignTryTop(3, 16));
    assert(ccHeapFree::Find(capacity) == ccHeap::heapTop);

    void* top = ccMemalignB(128, 1024);
    void* bottom = ccMemalign(64, 128);
    assert(reinterpret_cast<upointer>(top) % 128 == 0);
    assert(reinterpret_cast<upointer>(bottom) % 64 == 0);
    assert(ccMemReduce(top, 128));
    assert(!ccMemReduce(top, 1024));
    assert(ccHeap::firstTop == static_cast<ccHeap*>(top) - 1);

    void* second = ccMallocB(256);
    assert(second > top);
    ccFree(top);
    ccFree(bottom);
    ccFree(second);
    assert(ccHeap::heapTop->Gap() == capacity);
    assert(ccHeapFree::Find(capacity) == ccHeap::heapTop);
}

static void Check_Stream()
{
    ccStreamReader stream;
    alignas(8) char data[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    stream.OpenDataSize(data + 1, 5);
    assert(stream.ReadU32() == 0x04030201);
    assert(stream.ReadU16() == 5);
    assert(stream.ReadU8() == 0);
    stream.SetReadPointer(data + 2);
    stream.SetReadPointer(data + 8);
    assert(stream.ReadU32() == 0x05040302);

    stream.OpenBufferData(data, 8, 3);
    assert(stream.CheckWriteBlock(nullptr) == 3);
    stream.SetWriteBlock(3);
    assert(stream.CheckWriteBlock(nullptr) == 3);
    stream.SetWriteBlock(3);
    assert(stream.CheckWriteBlock(nullptr) == 2);
    stream.SetWriteBlock(1);
    stream.EndWriteBlock();
    assert(stream.ReadU32() == 0x03020100);
    assert(stream.ReadU32() == 0x00060504);
    assert(stream.CheckReadBlock(nullptr) == 0);
    stream.SetReadPointer(data + 5);
    assert(stream.ReadU16() == 0x0605);
    stream.SetReadPointer(data + 1);
    stream.ReadStruct(nullptr, 4);
    assert(stream.ReadU16() == 0x0605);

    stream.SetReadPointer(data + 1);
    stream.ReadPadding(4);
    assert(stream.ReadU8() == 4);
    stream.ReadPadding(8);
    assert(stream.CheckReadBlock(nullptr) == 0);

    stream.OpenBuffer(16, 1);
    for (int index = 0; index < 3; ++index) {
        char* output;
        assert(stream.CheckWriteBlock(&output) == 16);
        std::memcpy(output, data, index);
        stream.SetWriteBlock(index);
        stream.EndWriteBlock();
        assert(stream.CheckReadBlock(nullptr) == static_cast<usize>(index));
        stream.EndReadBlock();
    }
    stream.CloseBuffer();
    assert(!stream.ReadU8());
}

#ifdef IMOQ_HAVE_MINIZ
static void Check_Decode(std::vector<u8> encoded, const std::vector<u8>& expected, usize input_block, usize output_block)
{
    ccRingBufferTh source;
    source.OpenBufferData(encoded.data(), encoded.size(), input_block);
    for (usize remaining = encoded.size(); remaining;) {
        const usize count = source.CheckWriteBlock(nullptr);
        source.SetWriteBlock(count);
        remaining -= count;
    }
    source.EndWriteBlock();

    ccRingBufferTh destination;
    std::vector<u8> actual(expected.size());
    destination.OpenBufferData(actual.data(), actual.size(), output_block);
    ccUngzip decoder(source, destination);
    decoder.Decode();
    assert(actual == expected);
    destination.ReadStruct(nullptr, actual.size());
    assert(!destination.CheckReadBlock(nullptr));
}

static void Check_Compression()
{
    std::vector<u8> original(70013);
    for (usize index = 0; index < original.size(); ++index) {
        original[index] = static_cast<u8>(index * 23);
    }
    mz_ulong size = mz_compressBound(original.size());
    std::vector<u8> compressed(size);
    assert(mz_compress(compressed.data(), &size, original.data(), original.size()) == MZ_OK);
    std::vector<u8> gzip = { 0x1F, 0x8B, 8, 0x1C, 0, 0, 0, 0, 0, 3, 2, 0, 0, 0, 'a', 0, 'b', 0 };
    gzip.insert(gzip.end(), compressed.begin() + 2, compressed.begin() + size - 4);
    for (u32 value : { static_cast<u32>(mz_crc32(0, original.data(), original.size())), static_cast<u32>(original.size()) }) {
        for (int shift = 0; shift < 32; shift += 8) {
            gzip.push_back(static_cast<u8>(value >> shift));
        }
    }
    Check_Decode(gzip, original, 1, 127);
    Check_Decode(gzip, original, 4096, 32768);

    std::vector<u8> lz4 = {
        4, 0x22, 0x4D, 0x18, 0x60, 0x40, 0x82,
        3, 0, 0, 0x80, 'r', 'a', 'w',
        10, 0, 0, 0, 0x18, 'a', 1, 0, 0x50, 'b', 'c', 'd', 'e', 'f',
        0, 0, 0, 0
    };
    std::vector<u8> unpacked = { 'r', 'a', 'w' };
    unpacked.insert(unpacked.end(), 13, 'a');
    unpacked.insert(unpacked.end(), { 'b', 'c', 'd', 'e', 'f' });
    Check_Decode(lz4, unpacked, 2, 3);
}
#endif

int main()
{
    ccHeap::InitFirst();
    Check_Heap();
    Check_Stream();
#ifdef IMOQ_HAVE_MINIZ
    Check_Compression();
#endif
    assert(ccHeap::useSize == 0);
    assert(ccHeap::heapTop->next == ccHeap::heapEnd);
}
