#ifndef EXCEPTIONHANDLER_H
#define EXCEPTIONHANDLER_H

#include "NMWException.h"
#include "CompressedNumbers.h"
#include "ExceptionTables.h"

// MWLD links the PS2 exception table pointers as absolute addresses.
#define __Relocate(address) (address)

struct RegisterContext {
    /* 0x000 */ long128 regs[32];
    /* 0x200 */ unsigned int frameSize;
    /* 0x204 */ unsigned int regOffset;
    /* 0x208 */ int regCount;
    /* 0x20C */ int flags10;
    /* 0x210 */ int usesFp;
    /* 0x214 */ unsigned int fpCount;
    /* 0x218 */ unsigned int fpregs[32];
}; /* size 0x2A0 */

struct ThrowContext {
    /* 0x000 */ char* type;
    /* 0x004 */ void* object;
    /* 0x008 */ void* destructor;
    /* 0x00C */ CatchInfo* recent;
    /* 0x010 */ char* pc;
    /* 0x014 */ char* sp;
    /* 0x018 */ char* frame;
    /* 0x01C */ char* originalSp;
    /* 0x020 */ RegisterContext registers;
}; /* size 0x2C0 */

struct TargetExceptionInfo {
    /* 0x00 */ int dummy;
}; /* size 0x4 */

struct ExceptionInfo {
    char* function;
    char* unwind;
    char* action;
    ExceptionTableIndex* begin;
    ExceptionTableIndex* end;
    /* 0x14 */ TargetExceptionInfo target;
}; /* size 0x18 */

struct ActionIterator {
    ExceptionInfo info;
    ThrowContext context;
}; /* size 0x2E0 */

extern "C" void __exception_table_start__(void);
extern "C" void __exception_table_end__(void);

extern "C" int _RegisterExceptionTables(void* ets, void* ete);
extern "C" void _UnRegisterExceptionTables(int exix);

char* __SkipUnwindInfo(char*);
int __FindExceptionTable(ExceptionInfo*, char*);
void __SetupFrameInfo(ThrowContext*, ExceptionInfo*);
char* __PopStackFrame(ThrowContext*, ExceptionInfo*);
void __TransferControl(ThrowContext*, ExceptionInfo*, char*);

void __ThrowHandler(ThrowContext*);

#endif
