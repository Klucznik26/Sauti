; SysV x86-64: edi = four little-endian AUDC bytes, esi = post-filter gates.
; Returns weighted DAC sum 0..412. No structure offsets or mutable storage.
default rel
global sauti_pokey_dac_weight
section .text
sauti_pokey_dac_weight:
    lea r8,[weights]
    xor edx,edx
    mov ecx,4
.channel:
    test dil,16
    jnz .active
    test sil,1
    jz .next
.active:
    mov eax,edi
    and eax,15
    movzx eax,byte [r8+rax]
    add edx,eax
.next:
    shr edi,8
    shr esi,1
    dec ecx
    jnz .channel
    mov eax,edx
    ret
align 16
global sauti_pokey_source_clock_step
sauti_pokey_source_clock_step:
    test esi, esi
    setnz sil
    movzx esi, sil
    mov ecx, edi
    and ecx, 31
    mov edx, edi
    shr edx, 5
    and edx, 127
    xor r8d, r8d
    cmp ecx, 2
    sete r8b
    xor r9d, r9d
    cmp edx, 73
    sete r9b
    mov eax, ecx
    shr eax, 2
    mov r10d, ecx
    shr r10d, 4
    xor eax, r10d
    and eax, 1
    or eax, r8d
    or eax, esi
    shl ecx, 1
    and ecx, 30
    or ecx, eax
    mov eax, edx
    shr eax, 5
    mov r10d, edx
    shr r10d, 6
    xor eax, r10d
    and eax, 1
    xor eax, 1
    or eax, r9d
    xor esi, 1
    and eax, esi
    shl edx, 1
    and edx, 126
    or edx, eax
    shl edx, 5
    mov eax, edi
    and eax, 0x3000
    shl eax, 4
    or eax, ecx
    or eax, edx
    shl r8d, 12
    or eax, r8d
    shl r9d, 13
    or eax, r9d
    ret

section .rodata
weights: db 0,6,13,19,28,34,41,47,56,62,69,75,84,90,97,103
section .note.GNU-stack noalloc noexec nowrite progbits
