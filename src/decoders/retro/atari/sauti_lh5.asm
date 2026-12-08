; Sauti original LH5 hot paths, x86-64 System V ABI.
; All input is MSB first. No speculative read beyond the supplied bytes.
default rel
section .text
global sauti_lh5_bits_asm
global sauti_lh5_symbol_asm
global sauti_lh5_match_asm
global sauti_lha_crc16

; int bits(Bits *b, unsigned n), Bits: pointer, byte count, bit position.
; Returns -1 on short input, leaving position unchanged.
sauti_lh5_bits_asm:
    cmp esi,16
    ja .fail
    mov r8,[rdi+16]
    mov r9,[rdi]
    mov r10,[rdi+8]
    mov r11d,esi
    xor eax,eax
    test r11d,r11d
    jz .done
.loop:
    mov rdx,r8
    shr rdx,3
    cmp rdx,r10
    jae .fail
    movzx edx,byte [r9+rdx]
    mov ecx,r8d
    not ecx
    and ecx,7
    shr edx,cl
    and edx,1
    lea eax,[rax*2+rdx]
    inc r8
    dec r11d
    jnz .loop
.done:
    mov [rdi+16],r8
    ret
.fail:
    mov eax,-1
    ret

; int symbol(Bits *, const Tree *)
; Tree offsets checked in C: counts[17], first[17], base[17],
; sorted uint16_t symbols[510], int32_t fixed.
sauti_lh5_symbol_asm:
    mov eax,[rsi+1224]
    test eax,eax
    jns .fixed
    push r12
    push r13
    push r14
    push r15
    push rbx
    mov r12,rdi
    mov r13,rsi
    xor r14d,r14d
    mov r15d,1
.next:
    mov rdi,r12
    mov esi,1
    call sauti_lh5_bits_asm
    test eax,eax
    js .bad
    lea r14d,[r14*2+rax]
    mov ebx,r14d
    sub ebx,[r13+r15*4+68]
    cmp ebx,[r13+r15*4]
    jb .found
    inc r15d
    cmp r15d,16
    jbe .next
.bad:
    mov eax,-1
    jmp .restore
.found:
    add ebx,[r13+r15*4+136]
    movzx eax,word [r13+rbx*2+204]
.restore:
    pop rbx
    pop r15
    pop r14
    pop r13
    pop r12
.fixed:
    ret

; void match(uint8_t *dst,size_t pos,unsigned distance,unsigned length)
; Caller verifies output capacity, distance 1..8192, length 3..256.
; Forward copying intentionally handles overlapping matches.
; The pre-output dictionary is initialized to ASCII spaces.
sauti_lh5_match_asm:
    mov edx,edx
    test ecx,ecx
    jz .done
.loop:
    mov al,32
    cmp rsi,rdx
    jb .store
    mov r8,rsi
    sub r8,rdx
    mov al,[rdi+r8]
.store:
    mov [rdi+rsi],al
    inc rsi
    dec ecx
    jnz .loop
.done:
    ret

; CRC-16/ARC, reflected 0xa001, initial value zero.
sauti_lha_crc16:
    xor eax,eax
    test rsi,rsi
    jz .done
.byte:
    xor al,[rdi]
    mov ecx,8
.bit:
    shr ax,1
    jnc .no_xor
    xor ax,0xa001
.no_xor:
    dec ecx
    jnz .bit
    inc rdi
    dec rsi
    jnz .byte
.done:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
