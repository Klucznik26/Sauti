; Opus range decoder (RFC 6716 §4.1), hand-written x86-64 SysV NASM.
; Same ABI and 32-bit arithmetic as sauti_opus_range.c / the portable C copy.
; Layout of SautiOpusRange (sizeof 56):
;   0 buf, 8 storage, 12 end_offs, 16 end_window, 20 nend_bits,
;  24 nbits_total, 28 offs, 32 rng, 36 val, 40 ext, 44 rem, 48 error.
default rel
global sauti_opus_range_init
global sauti_opus_range_decode
global sauti_opus_range_decode_bin
global sauti_opus_range_update
global sauti_opus_range_bit_logp
global sauti_opus_range_icdf
global sauti_opus_range_icdf16
global sauti_opus_range_uint
global sauti_opus_range_bits
global sauti_opus_range_tell
global sauti_opus_range_tell_frac

CODE_BOT equ 0x00800000

section .rodata
tell_corr:
    dd 35733,38967,42495,46340,50535,55109,60097,65535

section .text

; rdi=rd -> eax byte (0 if past end). Preserves rdi.
read_front:
    mov eax, [rdi+28]
    cmp eax, [rdi+8]
    jae .zf
    mov rcx, [rdi]
    movzx edx, byte [rcx+rax]
    inc eax
    mov [rdi+28], eax
    mov eax, edx
    ret
.zf:
    xor eax, eax
    ret

; rdi=rd -> eax byte from the end of the frame. Preserves rdi.
read_back:
    mov eax, [rdi+12]
    cmp eax, [rdi+8]
    jae .zb
    inc eax
    mov [rdi+12], eax
    mov edx, [rdi+8]
    sub edx, eax
    mov rcx, [rdi]
    movzx eax, byte [rcx+rdx]
    ret
.zb:
    xor eax, eax
    ret

; rdi=rd. Preserves rdi.
normalize:
    cmp dword [rdi+32], CODE_BOT
    ja .done
.nloop:
    add dword [rdi+24], 8
    shl dword [rdi+32], 8
    mov r8d, [rdi+44]
    call read_front
    mov [rdi+44], eax
    shl r8d, 8
    or r8d, eax
    shr r8d, 1
    mov eax, r8d
    not eax
    and eax, 255
    mov edx, [rdi+36]
    shl edx, 8
    add edx, eax
    and edx, 0x7FFFFFFF
    mov [rdi+36], edx
    cmp dword [rdi+32], CODE_BOT
    jbe .nloop
.done:
    ret

; edi=v -> eax = floor(log2(v))+1, 0 if v==0. Clobbers edi.
ilog32:
    xor eax, eax
    test edi, edi
    jz .z
.lp:
    inc eax
    shr edi, 1
    jnz .lp
.z:
    ret

sauti_opus_range_init:
    test rdi, rdi
    jz .ret
    mov [rdi], rsi
    mov [rdi+8], edx
    xor eax, eax
    mov [rdi+12], eax
    mov [rdi+16], eax
    mov [rdi+20], eax
    mov dword [rdi+24], 9
    mov [rdi+28], eax
    mov dword [rdi+32], 128
    mov [rdi+40], eax
    mov [rdi+48], eax
    call read_front
    mov [rdi+44], eax
    shr eax, 1
    mov edx, 127
    sub edx, eax
    mov [rdi+36], edx
    call normalize
.ret:
    ret

; rdi=rd esi=total -> eax fs. ext = rng/total, fs = total-min(val/ext+1,total)
sauti_opus_range_decode:
    xor eax, eax
    test esi, esi
    jz .z
    mov eax, [rdi+32]
    xor edx, edx
    div esi
    mov [rdi+40], eax
    test eax, eax
    jz .z
    mov ecx, eax
    mov eax, [rdi+36]
    xor edx, edx
    div ecx
    lea ecx, [eax+1]
    cmp ecx, esi
    jb .ok
    mov ecx, esi
.ok:
    mov eax, esi
    sub eax, ecx
    ret
.z:
    mov dword [rdi+40], 0
    xor eax, eax
    ret

; rdi=rd esi=bits
sauti_opus_range_decode_bin:
    mov ecx, esi
    mov r8d, 1
    shl r8d, cl
    mov eax, [rdi+32]
    shr eax, cl
    mov [rdi+40], eax
    test eax, eax
    jz .z
    mov ecx, eax
    mov eax, [rdi+36]
    xor edx, edx
    div ecx
    lea ecx, [eax+1]
    cmp ecx, r8d
    jb .ok
    mov ecx, r8d
.ok:
    mov eax, r8d
    sub eax, ecx
    ret
.z:
    xor eax, eax
    ret

; rdi=rd esi=low edx=high ecx=total
sauti_opus_range_update:
    mov r8d, esi
    mov r9d, edx
    mov r10d, ecx
    mov eax, r10d
    sub eax, r9d
    mul dword [rdi+40]
    mov r11d, eax
    sub [rdi+36], eax
    test r8d, r8d
    jz .low0
    mov eax, r9d
    sub eax, r8d
    mul dword [rdi+40]
    mov [rdi+32], eax
    jmp normalize
.low0:
    sub [rdi+32], r11d
    jmp normalize

; rdi=rd esi=logp -> eax 0/1
sauti_opus_range_bit_logp:
    mov ecx, esi
    mov eax, [rdi+32]
    mov r8d, eax
    shr eax, cl
    mov edx, [rdi+36]
    xor ecx, ecx
    cmp edx, eax
    jae .zero
    mov [rdi+32], eax
    mov ecx, 1
    jmp .norm
.zero:
    sub edx, eax
    mov [rdi+36], edx
    sub r8d, eax
    mov [rdi+32], r8d
.norm:
    push rcx
    call normalize
    pop rax
    ret

; rdi=rd rsi=icdf edx=ftb
sauti_opus_range_icdf:
    push rbx
    push r12
    push r13
    mov rbx, rdi
    mov r12, rsi
    mov ecx, edx
    mov r8d, [rbx+32]
    mov r9d, [rbx+36]
    mov eax, r8d
    shr eax, cl
    mov r10d, eax
    mov r13d, -1
.lp:
    mov r11d, r8d
    inc r13d
    movzx eax, byte [r12+r13]
    mul r10d
    mov r8d, eax
    cmp r9d, r8d
    jb .lp
    sub r9d, r8d
    mov [rbx+36], r9d
    sub r11d, r8d
    mov [rbx+32], r11d
    mov rdi, rbx
    call normalize
    mov eax, r13d
    pop r13
    pop r12
    pop rbx
    ret

; rdi=rd rsi=icdf16 edx=ftb
sauti_opus_range_icdf16:
    push rbx
    push r12
    push r13
    mov rbx, rdi
    mov r12, rsi
    mov ecx, edx
    mov r8d, [rbx+32]
    mov r9d, [rbx+36]
    mov eax, r8d
    shr eax, cl
    mov r10d, eax
    mov r13d, -1
.lp:
    mov r11d, r8d
    inc r13d
    movzx eax, word [r12+r13*2]
    mul r10d
    mov r8d, eax
    cmp r9d, r8d
    jb .lp
    sub r9d, r8d
    mov [rbx+36], r9d
    sub r11d, r8d
    mov [rbx+32], r11d
    mov rdi, rbx
    call normalize
    mov eax, r13d
    pop r13
    pop r12
    pop rbx
    ret

; rdi=rd esi=bits -> eax
sauti_opus_range_bits:
    push rbx
    mov rbx, rdi
    mov r10d, esi
    mov r8d, [rbx+16]
    mov r9d, [rbx+20]
    cmp r9d, r10d
    jae .enough
.fill:
    mov rdi, rbx
    call read_back
    mov ecx, r9d
    shl eax, cl
    or r8d, eax
    add r9d, 8
    cmp r9d, 24
    jle .fill
.enough:
    mov eax, 1
    mov ecx, r10d
    shl eax, cl
    dec eax
    and eax, r8d
    shr r8d, cl
    sub r9d, r10d
    mov [rbx+16], r8d
    mov [rbx+20], r9d
    add [rbx+24], r10d
    pop rbx
    ret

; rdi=rd esi=total -> eax
sauti_opus_range_uint:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rbx, rdi
    mov r13d, esi
    mov r14d, esi
    dec r14d
    mov edi, r14d
    call ilog32
    cmp eax, 8
    jle .small
    sub eax, 8
    mov r15d, eax
    mov ecx, r15d
    mov eax, r14d
    shr eax, cl
    inc eax
    mov r12d, eax
    mov rdi, rbx
    mov esi, eax
    call sauti_opus_range_decode
    mov r8d, eax
    mov rdi, rbx
    mov esi, r8d
    lea edx, [r8d+1]
    mov ecx, r12d
    push r8
    call sauti_opus_range_update
    pop r8
    mov rdi, rbx
    mov esi, r15d
    push r8
    call sauti_opus_range_bits
    pop r8
    mov ecx, r15d
    shl r8d, cl
    or eax, r8d
    cmp eax, r14d
    jbe .leave
    mov dword [rbx+48], 1
    mov eax, r14d
    jmp .leave
.small:
    mov rdi, rbx
    mov esi, r13d
    call sauti_opus_range_decode
    mov r8d, eax
    mov rdi, rbx
    mov esi, r8d
    lea edx, [r8d+1]
    mov ecx, r13d
    push r8
    call sauti_opus_range_update
    pop rax
.leave:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=rd -> eax
sauti_opus_range_tell:
    mov r8d, [rdi+24]
    mov edi, [rdi+32]
    call ilog32
    sub r8d, eax
    mov eax, r8d
    ret

; rdi=rd -> eax
sauti_opus_range_tell_frac:
    push rbx
    mov rbx, rdi
    mov r8d, [rbx+24]
    shl r8d, 3
    mov edi, [rbx+32]
    call ilog32
    mov ecx, eax
    sub ecx, 16
    mov edx, [rbx+32]
    shr edx, cl
    mov ecx, edx
    shr ecx, 12
    sub ecx, 8
    lea r9, [rel tell_corr]
    cmp edx, [r9+rcx*4]
    seta r10b
    movzx r10d, r10b
    add ecx, r10d
    shl eax, 3
    add eax, ecx
    sub r8d, eax
    mov eax, r8d
    pop rbx
    ret
