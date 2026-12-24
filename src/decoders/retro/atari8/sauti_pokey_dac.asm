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

align 16
global sauti_pokey_receive_idle_step
sauti_pokey_receive_idle_step:
    mov edx, esi
    shr edx, 1
    and edx, 1
    neg edx                         ; asynchronous-enable mask
    mov ecx, edi
    shr ecx, 8                      ; old request
    mov eax, edi
    shr eax, 7                      ; last sample-history stage
    or ecx, eax
    and ecx, 1
    and ecx, edx                    ; request at first phase / next hold
    mov r11d, edi
    shr r11d, 6                     ; penultimate sample-history stage
    or r11d, ecx
    and r11d, 1
    and r11d, edx                   ; request after second phase
    mov r9d, edi
    xor r9d, esi
    and r9d, 1
    or r9d, ecx
    mov edx, esi
    shr edx, 2
    and edx, 1
    neg edx
    and r9d, edx                    ; divide-by-two receive clock
    mov r10d, 1
    test esi, 4
    cmovnz r10d, r9d                ; external idle-high or internal clock
    mov edx, r10d
    xor edx, 1
    mov eax, edi
    shr eax, 1
    and eax, edx
    and eax, 1
    shl eax, 2                      ; new falling-edge history mark
    mov r8d, edi
    and r8d, 0x7c
    shl r8d, 1
    or eax, r8d
    or eax, r9d
    shl r10d, 1
    or eax, r10d
    shl r11d, 8
    or eax, r11d
    shl ecx, 9
    or eax, ecx
    ret

section .rodata
weights: db 0,6,13,19,28,34,41,47,56,62,69,75,84,90,97,103
; float sauti_pcm_fir(const float samples[256], const float coefficients[256])
; Order of additions as in atari8_pcm_fir_kernel.h.
section .text
align 16
global sauti_pcm_fir
sauti_pcm_fir:
    xorps xmm0,xmm0
    xorps xmm1,xmm1
    xorps xmm2,xmm2
    xorps xmm3,xmm3
    xor eax,eax
.block:
%assign lane 0
%rep 4
    movups xmm4,[rdi+rax+16*lane]
    movups xmm5,[rsi+rax+16*lane]
    mulps xmm4,xmm5
    addps xmm%+lane,xmm4
%assign lane lane+1
%endrep
    add eax,64
    cmp eax,1024
    jb .block
    addps xmm0,xmm1
    addps xmm2,xmm3
    addps xmm0,xmm2
    movhlps xmm1,xmm0                   ; lanes 2, 3
    addps xmm0,xmm1
    movaps xmm1,xmm0
    shufps xmm1,xmm1,1
    addss xmm0,xmm1
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
