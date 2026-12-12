#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr size_t kScratchpadSize = 16 * 1024;

extern "C" {
unsigned char* PC_Scratchpad();
unsigned char* imoq_ee_ram();
size_t imoq_ee_ram_size();
void* ps2_malloc(size_t size);
void ps2_free(void* address);
void* imoq_guest_alloc(size_t size);
bool imoq_read_file(const char* name, void* data, size_t size);
void imoq_write_file(const char* name, const void* data, size_t size);
}

inline bool PC_In_EE_RAM(const void* address, size_t size)
{
    auto* start = imoq_ee_ram();
    size_t capacity = imoq_ee_ram_size();
    return start && size <= capacity && reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(start) <= capacity - size;
}
