#ifndef MWCPLUSLIB_H
#define MWCPLUSLIB_H

#include "types.h"

#include "eetypes.h"

typedef usize size_t;
typedef void* ConstructorDestructor;
typedef void (*ObjectCallback)(void*, short);
#define CTORCALL_COMPLETE(ctor, objptr) (((ObjectCallback)ctor)(objptr, 1))
#define DTORCALL_COMPLETE(dtor, objptr) (((ObjectCallback)dtor)(objptr, -1))

// Pointer-to-member function representation used by the runtime cast helper.
typedef struct PTMF {
    int this_delta;
    int vtbl_offset;
    union {
        void* func_addr;
        int ventry_offset;
    } func_data;
} PTMF;

#ifdef __cplusplus
extern "C" {
#endif

PTMF* __ptmf_cast(slong offset, const PTMF* source, PTMF* destination);

void* __construct_new_array(void* block, ConstructorDestructor ctor, ConstructorDestructor dtor, size_t size, size_t n);
void __construct_array(void* ptr, ConstructorDestructor ctor, ConstructorDestructor dtor, size_t size, size_t n);
void __destroy_arr(void* block, ConstructorDestructor dtor, size_t size, size_t n);
void __destroy_new_array(void* block, ConstructorDestructor dtor);
void* __destroy_new_array2(void* block, ConstructorDestructor dtor);
void __destroy_new_array3(void* block, ConstructorDestructor dtor, void* dealloc_func, short has_size_t_param);

void __initialize_cpp_rts_overlay(void (**si_start)(void), void (**si_end)(void), void* et_start, void* et_end);
void __destroy_global_chain(void);

#ifdef __cplusplus
}
#endif

#endif
