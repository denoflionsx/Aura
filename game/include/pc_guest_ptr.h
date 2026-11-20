#ifndef PC_GUEST_PTR_H
#define PC_GUEST_PTR_H

// PC ports only (included under PC_PORT). A pointer stored as a 32-bit guest address, for
// structures whose PS2 layout must hold on a 64-bit host: DMA tags, which the DMA controller
// reads. Guest memory lies below 4 GiB.
template <class T> class PcGuestPtr {
public:
    PcGuestPtr& operator=(T* p)
    {
        v = (unsigned int)(__UINTPTR_TYPE__)p;
        return *this;
    }
    operator T*() const
    {
        return (T*)(__UINTPTR_TYPE__)v;
    }
    T* operator->() const
    {
        return (T*)(__UINTPTR_TYPE__)v;
    }

private:
    unsigned int v;
};

#endif
