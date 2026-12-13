#pragma once

#include <stdint.h>

// DMA tags and registers contain guest addresses.
inline uint32_t PC_Guest_Address(const void* pointer)
{
    const auto address = reinterpret_cast<uintptr_t>(pointer);
    if (address > UINT32_MAX) {
        __builtin_trap();
    }
    return static_cast<uint32_t>(address);
}

template <class T> class PcGuestPtr {
public:
    PcGuestPtr& operator=(T* pointer)
    {
        value = PC_Guest_Address(pointer);
        return *this;
    }

    operator T*() const
    {
        return reinterpret_cast<T*>(static_cast<uintptr_t>(value));
    }

    T* operator->() const
    {
        return *this;
    }

private:
    uint32_t value;
};
