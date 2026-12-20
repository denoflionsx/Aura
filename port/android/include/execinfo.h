// <execinfo.h> for Android, whose own is Android 13's: the stack by the compiler's unwinder, with
// each address as its library's offset (llvm-symbolizer --obj=libmain.so 0xOFFSET).
#pragma once

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <unwind.h>

struct imoq_backtrace {
    void** frames;
    int n, max;
};

static inline _Unwind_Reason_Code imoq_backtrace_frame(struct _Unwind_Context* context, void* to)
{
    auto* b = static_cast<imoq_backtrace*>(to);
    uintptr_t pc = _Unwind_GetIP(context);
    if (pc && b->n < b->max) {
        b->frames[b->n++] = reinterpret_cast<void*>(pc);
    }
    return b->n < b->max ? _URC_NO_REASON : _URC_END_OF_STACK;
}

static inline int backtrace(void** frames, int max)
{
    imoq_backtrace b = { frames, 0, max };
    _Unwind_Backtrace(imoq_backtrace_frame, &b);
    return b.n;
}

static inline void imoq_backtrace_name(void* address, char* out, size_t size)
{
    Dl_info info;
    if (dladdr(address, &info) && info.dli_fname) {
        const char* slash = strrchr(info.dli_fname, '/');
        snprintf(out, size, "%s(+0x%zx) [%p]", slash ? slash + 1 : info.dli_fname,
            static_cast<size_t>(static_cast<char*>(address) - static_cast<char*>(info.dli_fbase)), address);
    }
    else {
        snprintf(out, size, "[%p]", address);
    }
}

static inline void backtrace_symbols_fd(void* const* frames, int n, int fd)
{
    for (int i = 0; i < n; i++) {
        char line[256];
        imoq_backtrace_name(frames[i], line, sizeof line - 1);
        strcat(line, "\n");
        (void)!write(fd, line, strlen(line));
    }
}

static inline char** backtrace_symbols(void* const* frames, int n)
{
    constexpr size_t kLine = 256;
    char** names = static_cast<char**>(malloc(static_cast<size_t>(n) * (sizeof(char*) + kLine)));
    for (int i = 0; names && i < n; i++) {
        names[i] = reinterpret_cast<char*>(names + n) + static_cast<size_t>(i) * kLine;
        imoq_backtrace_name(frames[i], names[i], kLine);
    }
    return names;
}
