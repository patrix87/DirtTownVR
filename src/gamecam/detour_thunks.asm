; detour_thunks.asm - the entry points MinHook sends hooked game functions to: they hand the argument registers to C++.
;
; Each thunk loads its slot number and jumps to gamecam_thunk_common, which saves rcx, rdx, r8, r9 and xmm0-xmm3 (the
; argument registers of the Windows x64 convention) into a Registers struct (gamecam_internal.h), and xmm4-xmm5 (also
; arguments under __vectorcall, and volatile, so C++ may overwrite them), calls
; gamecam_on_call(slot, registers), loads the registers back (the call may have changed one: the camera argument) and
; jumps to the slot's trampoline, the original function. The stack is as the caller left it, so arguments on the stack
; and the return address are untouched, whatever the hooked function's signature.

EXTERN gamecam_on_call:PROC
EXTERN gamecam_trampolines:QWORD

REGS_OFFSET   EQU 32          ; after the 32-byte shadow space of the call
XMM45_OFFSET  EQU 128         ; after the 96-byte Registers struct
SLOT_OFFSET   EQU 160         ; after xmm4 and xmm5
FRAME_BYTES   EQU 168         ; 32 + 96 + 32 + 8; entry rsp is 8 mod 16, so rsp - 168 is 16-aligned

.code

gamecam_thunk_common PROC FRAME
    sub rsp, FRAME_BYTES
    .allocstack FRAME_BYTES
    .endprolog
    mov [rsp + REGS_OFFSET], rcx
    mov [rsp + REGS_OFFSET + 8], rdx
    mov [rsp + REGS_OFFSET + 16], r8
    mov [rsp + REGS_OFFSET + 24], r9
    movdqu [rsp + REGS_OFFSET + 32], xmm0
    movdqu [rsp + REGS_OFFSET + 48], xmm1
    movdqu [rsp + REGS_OFFSET + 64], xmm2
    movdqu [rsp + REGS_OFFSET + 80], xmm3
    movdqu [rsp + XMM45_OFFSET], xmm4
    movdqu [rsp + XMM45_OFFSET + 16], xmm5
    mov [rsp + SLOT_OFFSET], rax
    mov rcx, rax
    lea rdx, [rsp + REGS_OFFSET]
    call gamecam_on_call
    mov rax, [rsp + SLOT_OFFSET]
    mov rcx, [rsp + REGS_OFFSET]
    mov rdx, [rsp + REGS_OFFSET + 8]
    mov r8, [rsp + REGS_OFFSET + 16]
    mov r9, [rsp + REGS_OFFSET + 24]
    movdqu xmm0, [rsp + REGS_OFFSET + 32]
    movdqu xmm1, [rsp + REGS_OFFSET + 48]
    movdqu xmm2, [rsp + REGS_OFFSET + 64]
    movdqu xmm3, [rsp + REGS_OFFSET + 80]
    movdqu xmm4, [rsp + XMM45_OFFSET]
    movdqu xmm5, [rsp + XMM45_OFFSET + 16]
    add rsp, FRAME_BYTES
    lea r10, gamecam_trampolines
    jmp qword ptr [r10 + rax * 8]
gamecam_thunk_common ENDP

THUNK MACRO slot
gamecam_thunk_&slot& PROC
    mov eax, slot
    jmp gamecam_thunk_common
gamecam_thunk_&slot& ENDP
ENDM

THUNK 0
THUNK 1
THUNK 2
THUNK 3
THUNK 4
THUNK 5
THUNK 6
THUNK 7

END
