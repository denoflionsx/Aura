#ifndef EXCEPTIONHANDLER_H
#define EXCEPTIONHANDLER_H

#include "NMWException.h"

struct RegisterContext {
    /* 0x000 */ u_long128 regs[32];
    /* 0x200 */ unsigned int frameSize;
    /* 0x204 */ unsigned int regOffset;
    /* 0x208 */ int regCount;
    /* 0x20C */ int flags10;
    /* 0x210 */ int usesFp;
    /* 0x214 */ unsigned int fpCount;
    /* 0x218 */ unsigned int fpregs[32];
}; /* size 0x2A0 */

struct ThrowContext {
    /* 0x000 */ const char* type;
    /* 0x004 */ void* object;
    /* 0x008 */ ObjectCallback destructor;
    /* 0x00C */ CatchInfo* recent;
    /* 0x010 */ char* pc;
    /* 0x014 */ char* sp;
    /* 0x018 */ char* frame;
    /* 0x01C */ char* originalSp;
    /* 0x020 */ RegisterContext registers;
}; /* size 0x2C0 */

struct ExceptionRecord {
    char* start;
    unsigned int length;
    char* unwind;
}; /* size 0xC */

struct TargetExceptionInfo {
    /* 0x00 */ float field0;
}; /* size 0x4 */

struct ExceptionInfo {
    char* function;
    char* unwind;
    char* action;
    ExceptionRecord* begin;
    ExceptionRecord* end;
    /* 0x14 */ TargetExceptionInfo target;
}; /* size 0x18 */

struct ActionIterator {
    ExceptionInfo info;
    ThrowContext context;
}; /* size 0x2E0 */

extern "C" ExceptionRecord __exception_table_start__[];
extern "C" ExceptionRecord __exception_table_end__[];

char* __DecodeUnsignedNumber(char*, unsigned int*);
char* __DecodeSignedNumber(char*, int*);

char* __SkipUnwindInfo(char*);
int __FindExceptionTable(ExceptionInfo*, char*);
void __SetupFrameInfo(ThrowContext*, ExceptionInfo*);
char* __PopStackFrame(ThrowContext*, ExceptionInfo*);
void __TransferControl(ThrowContext*, ExceptionInfo*, char*);

void __ThrowHandler(ThrowContext*);

#endif
