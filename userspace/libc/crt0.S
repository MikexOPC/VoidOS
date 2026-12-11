// System V AMD64 ABI entry point for VoidOS Ring 3 C/C++ PIE binaries.
.section .text._start, "ax", @progbits
.global _start
.type _start, @function

_start:
    xor %rbp, %rbp
    and $-16, %rsp

    lea __init_array_start(%rip), %rbx
    lea __init_array_end(%rip), %r12
.Linit_loop:
    cmp %r12, %rbx
    jae .Linit_done
    mov (%rbx), %rax
    test %rax, %rax
    jz .Linit_next
    call *%rax
.Linit_next:
    add $8, %rbx
    jmp .Linit_loop

.Linit_done:
    xor %edi, %edi
    xor %esi, %esi
    call main
    mov %eax, %edi
    call exit

.Lhang:
    ud2
    jmp .Lhang

.size _start, . - _start
