// Guest memory: everything the game can hand to the (emulated) DMA controller.
//
// PS2 code stores pointers in 32-bit fields and masks DMA addresses to 28 bits
// (DmaAddr), so DMA-visible memory must lie below 256 MiB: the executable's
// data (linked at 0x400000) and an arena at a fixed low address holding EE RAM
// and EE thread stacks. Game code also keeps pointers to its locals in 32-bit fields,
// so the host stacks it runs on lie below 2 GiB (port/ps2/kernel.cpp). The process
// itself is large-address aware: limiting it to 2 GiB relocates kernel32.dll, which
// breaks tools that inject DLLs assuming its usual address (Discord's screen capture).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2 {

// The PS2's 32 MiB of main RAM. The port's EE RAM is larger (ee_ram_size): the game heap fills
// it whatever its size (ccHeap::InitFirst, sysmem.cpp), so a scene the PS2 couldn't fit, mods' larger
// models and textures, and a server's many players' characters have room.
constexpr size_t kRetailEeRamSize = 32u * 1024 * 1024;

// Reserves the arena. Called once by the host before booting the EE.
void memory_init();

// The block that replaces EE main RAM (game heaps live here), and its size: IMOQ_EE_RAM_MB
// megabytes (default 128; 32 to 192), less when the address range below 256 MiB can't hold that.
uint8_t* ee_ram();
size_t ee_ram_size();
uint8_t* scratchpad(); // the EE scratchpad (16 KB, 16 KB-aligned)

// The process's own memory now, in bytes (Windows: private bytes; Linux: resident), for logs.
uint64_t process_memory();

// Bump allocation from the arena outside EE RAM (thread stacks, scratchpad).
void* guest_alloc(size_t size, size_t align = 16);

// The game masks DMA addresses to 28 bits, so DMA-visible memory must lie below this.
constexpr uintptr_t kDmaLimit = 0x10000000;

// True when `p` survives the game's 28-bit DMA address masking.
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
