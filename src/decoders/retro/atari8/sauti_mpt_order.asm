; Independent bounded order/jump resolver. NASM x86-64 / SysV ABI.
; rdi: 11-byte voice, rsi: track, rdx: physical bytes, rcx: logical bytes,
; r8b: padded-save repair, r9: {position,stopped}. eax: MptResult.
; Writes only at resolution/stop. A 128-bit stack bitmap bounds jump cycles.
default rel
global sauti_mpt_order
section .text
sauti_mpt_order:
    movzx r10d,byte [r9]
    cmp r10d,128
    jae .invalid_position
    sub rsp,24
    xor eax,eax
    mov [rsp],rax
    mov [rsp+8],rax
.next:
    bts qword [rsp],r10
    jc .cycle
    lea r11,[r10*2+2]           ; exclusive end of the complete pair
    cmp r11,rcx
    ja .bad
    sub r11,2
    test r8b,r8b
    jz .physical
    cmp r11,rdx
    jae .stop                   ; historical missing bytes are FF/FF
.physical:
    inc r11
    cmp r11,rdx
    jae .short_pair
    dec r11
    test rsi,rsi
    jz .bad
    movzx eax,byte [rsi+r11]
    movzx r11d,byte [rsi+r11+1]
    cmp al,254
    je .stop
    cmp al,255
    je .jump
    cmp al,64
    jae .unsupported
    mov [rdi],al
    mov [rdi+1],r11b
    mov [rdi+2],r10b
    mov word [rdi+8],0          ; skip/cursor; other voice bytes survive
    mov [r9],r10b
    mov byte [r9+1],0
    xor eax,eax
    jmp .return
.jump:
    cmp r11d,128
    jae .stop
    mov r10d,r11d
    jmp .next
.stop:
    mov byte [r9+1],1           ; whole-sequence clearing belongs to caller
    xor eax,eax
    jmp .return
.bad:
    mov eax,1
    jmp .return
.unsupported:
    mov eax,2
    jmp .return
.cycle:
    mov eax,3
    jmp .return
.short_pair:
    mov eax,5
.return:
    add rsp,24
    ret
.invalid_position:
    mov eax,1
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
