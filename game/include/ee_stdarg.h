#ifndef EE_STDARG_H
#define EE_STDARG_H

#if defined(__clang__) || __GNUC__ >= 3
// Current GCC and Clang lack `__builtin_args_info`
typedef __builtin_va_list va_list;

#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_end(ap) __builtin_va_end(ap)
#else
typedef char* va_list;

// EE EABI saves 8-byte argument registers before stack arguments
#define va_start(ap, last) \
    ((ap) = (char*)__builtin_next_arg(last) - (__builtin_args_info(2) >= 8 ? 0 : (8 - __builtin_args_info(2)) * 8))
#define va_end(ap) ((void)0)
#endif

#endif
