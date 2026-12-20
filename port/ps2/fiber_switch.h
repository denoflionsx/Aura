// Switching stacks where the C library has no swapcontext (Android): the registers a call keeps go on
// the old stack, and the new stack's come back.
#pragma once

#include <cstdint>

extern "C" void imoq_fiber_switch(void** save_sp, void* to_sp);

#if defined(__aarch64__)
asm(R"(
    .text
    .balign 16
    .globl imoq_fiber_switch
    .hidden imoq_fiber_switch
    .type imoq_fiber_switch, %function
imoq_fiber_switch:
    sub sp, sp, #176
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mrs x9, fpcr
    str x9, [sp, #160]
    mov x9, sp
    str x9, [x0]
    mov sp, x1
    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    ldr x9, [sp, #160]
    msr fpcr, x9
    add sp, sp, #176
    ret
    .size imoq_fiber_switch, . - imoq_fiber_switch
    .globl imoq_fiber_entry
    .hidden imoq_fiber_entry
    .type imoq_fiber_entry, %function
imoq_fiber_entry: // (no return address: where a crash report's list of calls ends)
    mov x30, xzr
    br x19
    .size imoq_fiber_entry, . - imoq_fiber_entry
)");
extern "C" void imoq_fiber_entry();

// A new stack's first registers: the switch "returns" into entry.
inline void* imoq_fiber_first(void* stack, uintptr_t size, void (*entry)())
{
    auto* sp = reinterpret_cast<uint64_t*>(((reinterpret_cast<uintptr_t>(stack) + size) & ~uintptr_t(15)) - 176);
    for (int i = 0; i < 22; i++) {
        sp[i] = 0;
    }
    sp[0] = reinterpret_cast<uint64_t>(entry);             // x19
    sp[11] = reinterpret_cast<uint64_t>(imoq_fiber_entry); // x30
    asm("mrs %0, fpcr" : "=r"(sp[20]));
    return sp;
}
#elif defined(__x86_64__)
asm(R"(
    .text
    .balign 16
    .globl imoq_fiber_switch
    .hidden imoq_fiber_switch
    .type imoq_fiber_switch, @function
imoq_fiber_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $8, %rsp
    stmxcsr (%rsp)
    fnstcw 4(%rsp)
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    ldmxcsr (%rsp)
    fldcw 4(%rsp)
    addq $8, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
    .size imoq_fiber_switch, . - imoq_fiber_switch
)");

inline void* imoq_fiber_first(void* stack, uintptr_t size, void (*entry)())
{
    auto* sp = reinterpret_cast<uint64_t*>((reinterpret_cast<uintptr_t>(stack) + size) & ~uintptr_t(15));
    *--sp = 0; // (entry's return address: it doesn't return)
    *--sp = reinterpret_cast<uint64_t>(entry);
    for (int i = 0; i < 6; i++) {
        *--sp = 0;
    }
    --sp;
    asm("stmxcsr (%0)\n\tfnstcw 4(%0)" : : "r"(sp) : "memory");
    return sp;
}
#endif
