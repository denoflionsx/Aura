#ifndef NMWEXCEPTION_H
#define NMWEXCEPTION_H

#include "types.h"

#include "MWCPlusLib.h"

typedef struct GlobalDestructorChain {
    struct GlobalDestructorChain* next;
    ConstructorDestructor destructor;
    void* object;
} GlobalDestructorChain; /* size 0xC */

typedef struct CatchInfo {
    void* object;
    void* type;
    void* destructor;
    void* adjusted;
    int pointerValue;
    void* action;
} CatchInfo; /* size 0x18 */

#ifdef __cplusplus
extern "C" {
#endif

extern GlobalDestructorChain* __global_destructor_chain;

void* __register_global_object(void* object, ConstructorDestructor destructor, GlobalDestructorChain* regmem);
char __throw_catch_compare(const char* throwtype, const char* catchtype, slong* offset_result);
void __throw(char* throwtype, void* location, void* dtor);
void __end__catch(CatchInfo* info);

#ifdef __cplusplus
}

namespace std {
typedef void (*terminate_handler)();
typedef void (*unexpected_handler)();

terminate_handler set_terminate(terminate_handler) throw();
void terminate();
unexpected_handler set_unexpected(unexpected_handler) throw();
void unexpected();
}
#endif

#endif
