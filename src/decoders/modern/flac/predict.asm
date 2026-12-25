; System V AMD64. Warm-up samples precede the residuals in the same plane.
; int restore(int64_t *pcm, unsigned count, const int32_t *coeff,
;             unsigned order, unsigned shift, unsigned width)
; Up to 32 products of signed 33-bit samples and signed 15-bit coefficients.
default rel
section .text
global sauti_flac_restore
sauti_flac_restore:
    mov eax,ecx
    sub esi,ecx
    jbe .ok
    lea rdi,[rdi+rax*8]
    mov r10d,ecx
    mov ecx,r8d
    push rbx
    mov ebx,r9d
    dec ebx
.frame:
    xor eax,eax
    xor r8d,r8d
    mov r11,rdi
    test r10d,r10d
    jz .add
.dot:
    sub r11,8
    movsxd r9,dword [rdx+r8*4]
    imul r9,[r11]
    add rax,r9
    inc r8d
    cmp r8d,r10d
    jb .dot
.add:
    sar rax,cl
    add rax,[rdi]
    mov r11,rax
    mov r8d,ecx
    mov ecx,ebx
    sar r11,cl
    mov ecx,r8d
    cmp r11,1
    jae .check
.store:
    mov [rdi],rax
    add rdi,8
    dec esi
    jnz .frame
    pop rbx
.ok:
    mov eax,1
    ret
.check:
    cmp r11,-1
    je .store
    pop rbx
    xor eax,eax
    ret

; CRC-8 and CRC-16, MSB first. Keep the remainder in the high bits of eax.
global sauti_flac_crc
sauti_flac_crc:
    mov r8d,ecx
    mov ecx,32
    sub ecx,edx
    shl r8d,cl
    xor eax,eax
    test rsi,rsi
    jz .done
.byte:
    movzx edx,byte [rdi]
    shl edx,24
    xor eax,edx
    inc rdi
%rep 8
    add eax,eax
    sbb edx,edx
    and edx,r8d
    xor eax,edx
%endrep
    dec rsi
    jnz .byte
.done:
    shr eax,cl
    ret

; Decorrelation in signed 64 bits, including 33-bit side channels.
; (first plane, second plane, count, layout, depth)
global sauti_flac_stereo
sauti_flac_stereo:
    mov r9d,ecx
    mov ecx,r8d
    dec ecx
    mov r10d,1
    shl r10,cl
    lea r11,[r10+r10]
    test edx,edx
    jz .ok
.loop:
    mov rax,[rdi]
    mov r8,[rsi]
    cmp r9d,8
    je .left
    cmp r9d,9
    je .right
    ; right = mid - floor(side/2), left = right + side
    mov rcx,r8
    sar rcx,1
    sub rax,rcx
    xchg rax,r8
.right:
    add rax,r8
    jmp .check
.left:
    neg r8
    add r8,rax
.check:
    lea rcx,[rax+r10]
    cmp rcx,r11
    jae .invalid
    lea rcx,[r8+r10]
    cmp rcx,r11
    jae .invalid
    mov [rdi],rax
    mov [rsi],r8
    add rdi,8
    add rsi,8
    dec edx
    jnz .loop
.ok:
    mov eax,1
    ret
.invalid:
    xor eax,eax
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
