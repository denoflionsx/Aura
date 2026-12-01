# R5900 process entry and thread exit for the EE kernel.

.set noat
.set noreorder

.equ SYSCALL_SETUP_THREAD, 0x3C
.equ SYSCALL_SETUP_HEAP, 0x3D
.equ SYSCALL_EXIT_THREAD, 0x23

# SetupThread writes the argument count, pointers and string data to _args.
.equ MAX_ARGS, 16
.equ MAX_ARGLEN, 256

.extern _fbss
.extern _end
.extern _gp
.extern _stack
.extern _stack_size
.extern _heap_size

.text
.balign 16
.global ENTRYPOINT
.global _start
.extern _InitSys
.extern FlushCache

# Process entry and exit services.
.extern main
.extern Exit

# The ELF entry point is eight bytes into the text section.
# ENTRYPOINT is the link name and _start is the SDK name.

    nop
    nop

.balign 8
ENTRYPOINT:
_start:
    # Clear BSS a quadword at a time. _end is the linker's heap origin.

    lui $v0, %hi(_fbss)
    lui $v1, %hi(_end)
    addiu $v0, $v0, %lo(_fbss)
    addiu $v1, $v1, %lo(_end)
.Lclear_bss:
    sq $zero, 0($v0)
    nop
    sltu $1, $v0, $v1
    nop
    nop
    bnez $1, .Lclear_bss
    addiu $v0, $v0, 16

    # SetupThread(gp, stack, stack_size, args, root) returns the initial sp.
    # The fifth argument is in GPR $8 ($t0 in EABI, $a4 in N32).

    lui $a0, %hi(_gp)
    lui $a1, %hi(_stack)
    lui $a2, %hi(_stack_size)
    lui $a3, %hi(_args)
    lui $8, %hi(_root)
    addiu $a0, $a0, %lo(_gp)
    addiu $a1, $a1, %lo(_stack)
    addiu $a2, $a2, %lo(_stack_size)
    addiu $a3, $a3, %lo(_args)
    addiu $8, $8, %lo(_root)
    or $gp, $a0, $zero
    addiu $v1, $zero, SYSCALL_SETUP_THREAD
    syscall
    or $sp, $v0, $zero

    # SetupHeap starts at the end of the loaded program.
    # A size of -1 lets the kernel select the upper bound.

    lui $a0, %hi(_end)
    lui $a1, %hi(_heap_size)
    addiu $a0, $a0, %lo(_end)
    addiu $a1, $a1, %lo(_heap_size)
    addiu $v1, $zero, SYSCALL_SETUP_HEAP
    syscall

    # Initialize the SDK before enabling interrupts.
    # _InitSys installs the kernel services used by the runtime.

    jal _InitSys
    nop

    # FlushCache(0) writes back the data cache.
    # Interrupts are enabled after it returns.

    jal FlushCache
    or $a0, $zero, $zero

    # The loader's argument block is live once SetupThread returns.
    # main takes argc in a0 and the address of argv in a1.

    ei
    lui $v0, %hi(_args)
    addiu $v0, $v0, %lo(_args)
    lw $a0, 0($v0)
    jal main
    addiu $a1, $v0, 4

    j Exit
    or $a0, $v0, $zero

# _exit discards its argument and exits with status zero.

.balign 8
.global _exit

_exit:
    j Exit
    or $a0, $zero, $zero

# The kernel enters this callback when the initial thread returns.
.balign 8

_root:
    addiu $v1, $zero, SYSCALL_EXIT_THREAD
    syscall

.bss
.balign 128
_args:
    .space 4
    .space MAX_ARGS * 4
    .space MAX_ARGLEN
