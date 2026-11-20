#ifndef MWCPLUSLIB_H
#define MWCPLUSLIB_H

#include "types.h"

#include "eetypes.h"

typedef usize size_t;
typedef void* ConstructorDestructor;
typedef void (*ObjectCallback)(void*, int);
#define CTORCALL_COMPLETE(ctor, objptr) (((ObjectCallback)ctor)(objptr, 1))
#define DTORCALL_COMPLETE(dtor, objptr) (((ObjectCallback)dtor)(objptr, -1))

#ifdef __cplusplus
extern "C" {
#endif

void* __construct_new_array(void* block, ConstructorDestructor ctor, ConstructorDestructor dtor, size_t size, size_t n);
void __construct_array(void* ptr, ConstructorDestructor ctor, ConstructorDestructor dtor, size_t size, size_t n);
void __destroy_arr(void* block, ConstructorDestructor dtor, size_t size, size_t n);
void __destroy_new_array(void* block, ConstructorDestructor dtor);

#ifdef __cplusplus
}
#endif

#endif
