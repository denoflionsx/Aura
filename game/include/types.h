#ifndef TYPES_H
#define TYPES_H

#include <stddef.h>
#include <stdint.h>

typedef signed char s8;
typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef signed int s32;
typedef unsigned int u32;
typedef signed long long s64;
typedef unsigned long long u64;

typedef long long slong;
typedef unsigned long long ulong;
typedef intptr_t spointer;
typedef uintptr_t upointer;
typedef ptrdiff_t ssize;
typedef size_t usize;
typedef unsigned int u128 __attribute__((mode(TI), aligned(16)));

#define ARRAY_ASSIGN(dst, src) __builtin_memcpy((dst), (src), sizeof(dst))

#endif
