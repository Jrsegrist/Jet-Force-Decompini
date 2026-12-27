; The x86_64 build's assembly (stage 5, docs/port.md), in MASM syntax: assembled by llvm-ml (stage2.py --x64, WSL)
; or by MSVC's ml64 (the same file), for both x64 links (mingw's ld and MSVC's link).  Until round 147 these were GCC
; inline assembly in host.c and runlink.c, which MSVC can't compile.  Windows x64 ABI: arguments in rcx rdx r8 r9 and
; xmm0-xmm3, a 32-byte home area above the return address, rbx rbp rdi rsi r12-r15 xmm6-xmm15 callee-saved.

EXTERN fiber_entry:PROC
EXTERN port_rl_resolve:PROC

.code

; host.c: host_ctx_switch(uintptr_t *save_sp, uintptr_t new_sp): the callee-saved registers, MXCSR and the x87
; control word saved on the old stack (its pointer to *save_sp), then loaded from the new one
host_ctx_switch PROC
    push rbp
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 168
    stmxcsr dword ptr [rsp]
    fnstcw word ptr [rsp+4]
    movdqu xmmword ptr [rsp+8], xmm6
    movdqu xmmword ptr [rsp+24], xmm7
    movdqu xmmword ptr [rsp+40], xmm8
    movdqu xmmword ptr [rsp+56], xmm9
    movdqu xmmword ptr [rsp+72], xmm10
    movdqu xmmword ptr [rsp+88], xmm11
    movdqu xmmword ptr [rsp+104], xmm12
    movdqu xmmword ptr [rsp+120], xmm13
    movdqu xmmword ptr [rsp+136], xmm14
    movdqu xmmword ptr [rsp+152], xmm15
    mov qword ptr [rcx], rsp
    mov rsp, rdx
    ldmxcsr dword ptr [rsp]
    fldcw word ptr [rsp+4]
    movdqu xmm6, xmmword ptr [rsp+8]
    movdqu xmm7, xmmword ptr [rsp+24]
    movdqu xmm8, xmmword ptr [rsp+40]
    movdqu xmm9, xmmword ptr [rsp+56]
    movdqu xmm10, xmmword ptr [rsp+72]
    movdqu xmm11, xmmword ptr [rsp+88]
    movdqu xmm12, xmmword ptr [rsp+104]
    movdqu xmm13, xmmword ptr [rsp+120]
    movdqu xmm14, xmmword ptr [rsp+136]
    movdqu xmm15, xmmword ptr [rsp+152]
    add rsp, 168
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    pop rbp
    ret
host_ctx_switch ENDP

; host.c: a new fiber's first switch returns here, its record in rbx (host_fiber_create)
host_fiber_start PROC
    mov rcx, rbx
    and rsp, -16
    sub rsp, 32
    call fiber_entry
    ud2
host_fiber_start ENDP

; host.c: the TEB's words (gs:[offset]): host_teb_get(offset), host_teb_set(offset, value)
host_teb_get PROC
    mov rax, qword ptr gs:[rcx]
    ret
host_teb_get ENDP

host_teb_set PROC
    mov qword ptr gs:[rcx], rdx
    ret
host_teb_set ENDP

; host.c: the x87 control word (fnstcw), for a new fiber's first frame
host_x87_cw PROC
    fnstcw word ptr [rsp+8]
    movzx eax, word ptr [rsp+8]
    ret
host_x87_cw ENDP

; runlink.c: the trap (func_80054530): the caller's return address looked up (port_rl_resolve), the argument
; registers kept across the lookup, then a jump to the target, which returns straight to the caller (0 if none)
func_80054530 PROC
    mov rax, qword ptr [rsp]
    push rcx
    push rdx
    push r8
    push r9
    sub rsp, 104
    movdqu xmmword ptr [rsp+32], xmm0
    movdqu xmmword ptr [rsp+48], xmm1
    movdqu xmmword ptr [rsp+64], xmm2
    movdqu xmmword ptr [rsp+80], xmm3
    mov ecx, eax
    call port_rl_resolve
    movdqu xmm0, xmmword ptr [rsp+32]
    movdqu xmm1, xmmword ptr [rsp+48]
    movdqu xmm2, xmmword ptr [rsp+64]
    movdqu xmm3, xmmword ptr [rsp+80]
    add rsp, 104
    pop r9
    pop r8
    pop rdx
    pop rcx
    test rax, rax
    jz trap_none
    jmp rax
trap_none:
    ret
func_80054530 ENDP

END
