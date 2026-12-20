// Only memory referenced by PS2 DMA tags needs a low address.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2 {

constexpr size_t kRetailEeRamSize = 32u * 1024 * 1024;

// Reserves the arena. Called once by the host before booting the EE.
void memory_init();

// The block that replaces EE main RAM (game heaps live here), and its size: IMOQ_EE_RAM_MB
// megabytes (default 128; 32 to 192), less when the address range below 2 GiB can't hold that.
uint8_t* ee_ram();
size_t ee_ram_size();
uint8_t* scratchpad(); // the EE scratchpad (16 KB, 16 KB-aligned)

// The process's own memory now, in bytes (Windows: private bytes; Linux: resident), for logs.
uint64_t process_memory();

// Bump allocation from the arena outside EE RAM (scratchpad, textures and fonts).
void* guest_alloc(size_t size, size_t align = 16);

// A DMA tag's address is 31 bits, so DMA-visible memory must lie below this.
constexpr uintptr_t kDmaLimit = 0x80000000;
// Where the EE's segment bits start: memory goes below here when there's room (Android's Java
// runtime can have all of it).
constexpr uintptr_t kSegmentBits = 0x10000000;

// True when a DMA tag can hold `p`.
inline bool is_dma_addressable(const void* p)
{
    return reinterpret_cast<uintptr_t>(p) < kDmaLimit;
}

// While one of these is alive on a thread, global operator new uses the host heap even on
// an EE thread. The port's own code wraps its allocations in one: the game heap is the
// game's (its allocator calls DIntr/EIntr, which can run interrupt handlers).
class HostAllocScope {
public:
    HostAllocScope();
    ~HostAllocScope();
    HostAllocScope(const HostAllocScope&) = delete;
    HostAllocScope& operator=(const HostAllocScope&) = delete;
};
bool host_alloc_forced();
int host_alloc_exchange(int depth); // the scope depth swapped (kernel.cpp: each game thread keeps its own)

// Converts a DMA tag / register address (31 bits; bit 31 selects scratchpad) to a host pointer.
void* dma_address_to_host(uint32_t addr);

} // namespace ps2
