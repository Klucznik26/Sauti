; Independent checked envelope kernel. NASM x86-64 / SysV ABI.
; rdi: envelope state (pointer + five bytes), rsi: instrument or NULL,
; rdx: available bytes, cl: attenuation, r8b: NOTE=1 / STOP=128,
; r9: six-byte frame. al: success. No callee-saved registers touched.
default rel
global sauti_mpt_envelope_step
section .text
sauti_mpt_envelope_step:
    test r8b,128
    jnz .stop
    test rsi,rsi
    jz .absent
    cmp rdx,36
    jb .bad
    movzx r10d,byte [rdi+8]
    test r8b,1
    jz .check_parameter
    xor r10d,r10d
.check_parameter:
    cmp r10d,32
    je .validated
    movzx r11d,byte [rsi+r10+1]
    test r11b,7
    jz .validated
    shr r11d,5
    add r11d,40
    cmp r11,rdx
    jae .bad
.validated:
    mov dword [r9],0
    mov word [r9+4],0
    test r8b,1
    jz .step
    mov byte [rdi+8],0
    mov al,[rsi+34]
    mov [rdi+11],al
    mov [rdi+12],al
.step:
    cmp r10d,32
    je .fade
    movzx eax,byte [rsi+r10+1]
    mov edx,eax
    and dl,7
    mov [r9+2],dl
    jz .volume
    shr eax,5
    add eax,40
    mov al,[rsi+rax]
    mov [r9+3],al
.volume:
    mov al,[rsi+r10]
    sub al,cl
    test al,16
    jz .store_volume
    and al,240                 ; SPRVOL=10, not low-nibble saturation
.store_volume:
    mov [rdi+9],al
    add r10b,2
    mov [rdi+8],r10b
    mov byte [r9+5],1
    jmp .audctl
.fade:
    mov al,[rdi+11]
    test al,al
    jz .audctl
    dec byte [rdi+12]
    jnz .audctl
    mov [rdi+12],al
    test byte [rdi+9],15
    jz .audctl
    dec byte [rdi+9]
.audctl:
    xor eax,eax
    cmp byte [r9+2],0
    jne .store_audctl
    mov al,[rsi+35]
.store_audctl:
    mov [rdi+10],al
    mov [r9+1],al
    mov al,[rdi+9]
    mov [r9],al
    mov byte [r9+4],1
    mov eax,1
    ret
.stop:
    ; Original INIT leaves the zero-page cursor and AUDZER intact.
    mov byte [rdi+9],0
    mov word [rdi+11],0
    jmp .clear_frame
.absent:
    mov word [rdi+9],0          ; volume/AUDCTL, retain cursor/fade
.clear_frame:
    mov dword [r9],0
    mov word [r9+4],0
    mov eax,1
    ret
.bad:
    xor eax,eax
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
