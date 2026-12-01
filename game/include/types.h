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

// Platform-sized integer types for R5900 N32 ABI (64-bit long long, 32-bit pointers, 128-bit quadword)
typedef long long slong;
typedef unsigned long long ulong;
typedef __INTPTR_TYPE__ spointer;
typedef __UINTPTR_TYPE__ upointer;
typedef __PTRDIFF_TYPE__ ssize;
typedef __SIZE_TYPE__ usize;
typedef unsigned int u128 __attribute__((mode(TI), aligned(16)));

#define ARRAY_ASSIGN(dst, src) __builtin_memcpy((dst), (src), sizeof(dst))

#endif
