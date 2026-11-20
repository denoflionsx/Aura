.include "macro.inc"

.set noat
.set noreorder
.section .text, "ax"
.balign 16

.equ SYSCALL_SETUP_THREAD, 0x3C
.equ SYSCALL_SETUP_HEAP, 0x3D
.equ SYSCALL_EXIT_THREAD, 0x23

    nop
.balign 8

glabel ENTRYPOINT
.global _start
_start:
    lui $v0, %hi(heapTop__6ccHeap)
    lui $v1, %hi(_end)
    addiu $v0, $v0, %lo(heapTop__6ccHeap)
    addiu $v1, $v1, %lo(_end)
.Lclear_bss:
    sq $zero, 0($v0)
    nop
    sltu $at, $v0, $v1
    nop
    nop
    bnez $at, .Lclear_bss
    addiu $v0, $v0, 16

    lui $a0, %hi(_gp)
    lui $a1, 0
    lui $a2, %hi(_stack_size)
    lui $a3, %hi(_args)
    lui $t0, %hi(_root)
    addiu $a0, $a0, %lo(_gp)
    addiu $a1, $a1, -1
    addiu $a2, $a2, %lo(_stack_size)
    addiu $a3, $a3, %lo(_args)
    addiu $t0, $t0, %lo(_root)
    or $gp, $a0, $zero
    addiu $v1, $zero, SYSCALL_SETUP_THREAD
    syscall
    or $sp, $v0, $zero

    lui $a0, %hi(_end)
    lui $a1, 0
    addiu $a0, $a0, %lo(_end)
    addiu $a1, $a1, -1
    addiu $v1, $zero, SYSCALL_SETUP_HEAP
    syscall

    jal _InitSys
    nop
    jal FlushCache
    or $a0, $zero, $zero
    ei
    lui $v0, %hi(_args)
    addiu $v0, $v0, %lo(_args)
    lw $a0, 0($v0)
    jal main
    addiu $a1, $v0, 4
    j Exit
    or $a0, $v0, $zero
endlabel ENTRYPOINT
.balign 8

glabel _exit
    j Exit
    or $a0, $zero, $zero
endlabel _exit

glabel _root
    addiu $v1, $zero, SYSCALL_EXIT_THREAD
    syscall
endlabel _root
.balign 16

/* Program arguments from the loader; SetupThread receives this block. */
.section .bss
.balign 128

dlabel _args
    .space 0x150
enddlabel _args
