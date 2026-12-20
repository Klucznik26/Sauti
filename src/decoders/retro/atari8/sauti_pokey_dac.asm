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
section .rodata
weights: db 0,6,13,19,28,34,41,47,56,62,69,75,84,90,97,103
section .note.GNU-stack noalloc noexec nowrite progbits
