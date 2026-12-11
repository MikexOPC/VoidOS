# System V AMD64 ABI §3.6.2 (Fig. 3.36): DWARF register numbers 0..16.
# VOID_UNWIND_CONTEXT.Regs[0..16] occupies offsets 0..128 (17 * 8 = 136 bytes).
# Callee-saved regs: rbx(3), rbp(6), rsp(7), r12(12), r13(13), r14(14), r15(15), rip(16).

.section .text

.macro SAVE_UNWIND_CONTEXT
    # Reserve 176 bytes (16-byte aligned with return address on stack) for VOID_UNWIND_CONTEXT.
    subq $168, %rsp
    movq %rax, 0(%rsp)
    movq %rdx, 8(%rsp)
    movq %rcx, 16(%rsp)
    movq %rbx, 24(%rsp)
    movq %rsi, 32(%rsp)
    movq %rdi, 40(%rsp)
    movq %rbp, 48(%rsp)
    leaq 176(%rsp), %rax
    movq %rax, 56(%rsp)
    movq %r8,  64(%rsp)
    movq %r9,  72(%rsp)
    movq %r10, 80(%rsp)
    movq %r11, 88(%rsp)
    movq %r12, 96(%rsp)
    movq %r13, 104(%rsp)
    movq %r14, 112(%rsp)
    movq %r15, 120(%rsp)
    movq 168(%rsp), %rax
    movq %rax, 128(%rsp)
    movq $0,   136(%rsp)
    movq $0,   144(%rsp)
    movq $0,   152(%rsp)
    movq $0,   160(%rsp)
.endm

# ====== _Unwind_RaiseException ======

.global _Unwind_RaiseException
.type _Unwind_RaiseException, @function
_Unwind_RaiseException:
    SAVE_UNWIND_CONTEXT
    # rdi = exception_object (already in rdi), rsi = &ctx (%rsp)
    movq %rsp, %rsi
    call void_unwind_raise_impl
    addq $168, %rsp
    ret

# ====== _Unwind_Resume ======

.global _Unwind_Resume
.type _Unwind_Resume, @function
_Unwind_Resume:
    SAVE_UNWIND_CONTEXT
    movq %rsp, %rsi
    call void_unwind_resume_impl
    ud2

# ====== void_unwind_restore_context ======

.global void_unwind_restore_context
.type void_unwind_restore_context, @function
void_unwind_restore_context:
    # rdi = const VOID_UNWIND_CONTEXT *ctx
    # Restore callee-saved registers, landing-pad args (rax, rdx), rsp, and jump to rip.
    movq 24(%rdi), %rbx
    movq 48(%rdi), %rbp
    movq 96(%rdi), %r12
    movq 104(%rdi), %r13
    movq 112(%rdi), %r14
    movq 120(%rdi), %r15
    movq 0(%rdi), %rax
    movq 8(%rdi), %rdx
    movq 128(%rdi), %rcx
    movq 56(%rdi), %rsp
    jmp *%rcx
