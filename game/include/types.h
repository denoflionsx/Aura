#ifndef TYPES_H
#define TYPES_H

typedef signed char s8;
typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef signed int s32;
typedef unsigned int u32;
typedef signed long long s64;
typedef unsigned long long u64;

// Retail sizes current compilers lack: 64-bit long, address-sized ints,
// object sizes, the 16-byte-aligned 128-bit int
#if defined(__MWERKS__) || (!defined(__clang__) && __GNUC__ < 3)
typedef long slong;
typedef unsigned long ulong;
typedef int spointer;
typedef unsigned int upointer;
typedef int ssize;
typedef unsigned int usize;
typedef unsigned int u128 __attribute__((mode(TI)));
#else
typedef long long slong;
typedef unsigned long long ulong;
typedef __INTPTR_TYPE__ spointer;
typedef __UINTPTR_TYPE__ upointer;
typedef __PTRDIFF_TYPE__ ssize;
typedef __SIZE_TYPE__ usize;
typedef unsigned int u128 __attribute__((mode(TI), aligned(16)));
#endif

// Metrowerks assigns arrays of one type like structs
#ifdef __MWERKS__
#define ARRAY_ASSIGN(dst, src) ((dst) = (src))
#else
#define ARRAY_ASSIGN(dst, src) __builtin_memcpy((dst), (src), sizeof(dst))
#endif

#endif
