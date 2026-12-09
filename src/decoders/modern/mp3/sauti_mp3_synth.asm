; Synteza Layer III: iloczyn skalarny wiersza macierzy, suma co stride,
; wiersz IMDCT (akumulator double, wynik float), nakładanie okna długiego
; (18 próbek, mulss/addss), nakładanie trzech okien krótkich (addss),
; odwrócenie nieparzystych próbek nieparzystego podpasma (xor znaku),
; iloczyn okna (mulss, element po elemencie),
; motylek antyaliasingu (osiem par, float)
; zejście po drzewie Huffmana (co najwyżej 19 bitów, MSB pierwszy)
; oraz bity liniowe i znak dużych wartości (do 8206, MSB pierwszy).
; Własny NASM, SysV AMD64, SSE2, ta sama kolejność co src/portable/sauti_mp3_synth_portable.c.
; float sauti_mp3_dot_asm(const float *a=rdi, const float *b=rsi, size_t n=rdx) -> xmm0
; float sauti_mp3_stride_sum_asm(const float *p=rdi, size_t stride=rsi, size_t n=rdx) -> xmm0
; float sauti_mp3_imdct_row_asm(const float *x=rdi, const float *coef=rsi, size_t n=rdx) -> xmm0
; void sauti_mp3_overlap18_asm(float *ov=rdi, const float *y=rsi, const float *win=rdx, float *t=rcx)
; void sauti_mp3_overlap_short_asm(float *ov=rdi, const float *y0=rsi, const float *y1=rdx,
;     const float *y2=rcx, float *t=r8)
; void sauti_mp3_freq_invert_asm(float *t=rdi, int sb=esi)
; void sauti_mp3_scale_asm(float *dst=rdi, const float *a=rsi, const float *b=rdx, size_t n=rcx)
; void sauti_mp3_antialias_asm(float *xr=rdi, const float *cs=rsi, const float *ca=rdx, int nsb=ecx)
; int sauti_mp3_huff_walk_asm(const uint8_t *p=rdi, size_t *bit=rsi, size_t nbits=rdx,
;     size_t end=rcx, const uint16_t *base=r8, unsigned nn=r9d, int *sym=[rsp+8])
; int sauti_mp3_huff_magnitude_asm(const uint8_t *p=rdi, size_t *bit=rsi, size_t nbits=rdx,
;     size_t end=rcx, int v=r8d, int linbits=r9d, int *out=[rsp+8])
default rel
global sauti_mp3_dot_asm
global sauti_mp3_stride_sum_asm
global sauti_mp3_imdct_row_asm
global sauti_mp3_overlap18_asm
global sauti_mp3_overlap_short_asm
global sauti_mp3_freq_invert_asm
global sauti_mp3_scale_asm
global sauti_mp3_antialias_asm
global sauti_mp3_huff_walk_asm
global sauti_mp3_huff_magnitude_asm
section .text
sauti_mp3_dot_asm:
    xorps xmm0, xmm0
    test rdi, rdi
    jz .dot_done
    test rsi, rsi
    jz .dot_done
    xor rcx, rcx
.dot_loop:
    cmp rcx, rdx
    jae .dot_done
    movss xmm1, [rdi+rcx*4]
    mulss xmm1, [rsi+rcx*4]
    addss xmm0, xmm1
    inc rcx
    jmp .dot_loop
.dot_done:
    ret
sauti_mp3_stride_sum_asm:
    xorps xmm0, xmm0
    test rdi, rdi
    jz .sum_done
    xor rcx, rcx
.sum_loop:
    cmp rcx, rdx
    jae .sum_done
    mov rax, rcx
    imul rax, rsi
    movss xmm1, [rdi+rax*4]
    addss xmm0, xmm1
    inc rcx
    jmp .sum_loop
.sum_done:
    ret
sauti_mp3_imdct_row_asm:
    xorpd xmm0, xmm0
    test rdi, rdi
    jz .row_zero
    test rsi, rsi
    jz .row_zero
    xor rcx, rcx
.row_loop:
    cmp rcx, rdx
    jae .row_cast
    cvtss2sd xmm1, [rdi+rcx*4]
    cvtss2sd xmm2, [rsi+rcx*4]
    mulsd xmm1, xmm2
    addsd xmm0, xmm1
    inc rcx
    jmp .row_loop
.row_cast:
    cvtsd2ss xmm0, xmm0
    ret
.row_zero:
    xorps xmm0, xmm0
    ret
sauti_mp3_overlap18_asm:
    test rdi, rdi
    jz .ov_done
    test rsi, rsi
    jz .ov_done
    test rdx, rdx
    jz .ov_done
    test rcx, rcx
    jz .ov_done
    xor rax, rax
.ov_loop:
    cmp rax, 18
    jae .ov_done
    movss xmm0, [rsi+rax*4]
    mulss xmm0, [rdx+rax*4]
    movss xmm1, [rsi+rax*4+72]
    mulss xmm1, [rdx+rax*4+72]
    movss xmm2, [rdi+rax*4]
    addss xmm2, xmm0
    movss [rcx+rax*4], xmm2
    movss [rdi+rax*4], xmm1
    inc rax
    jmp .ov_loop
.ov_done:
    ret
sauti_mp3_antialias_asm:
    test rdi, rdi
    jz .aa_done
    test rsi, rsi
    jz .aa_done
    test rdx, rdx
    jz .aa_done
    test ecx, ecx
    jle .aa_done
    xor r8d, r8d
.aa_sb:
    cmp r8d, ecx
    jge .aa_done
    mov eax, r8d
    imul eax, 18
    xor r9d, r9d
.aa_i:
    cmp r9d, 8
    jge .aa_next
    mov r10d, eax
    add r10d, 17
    sub r10d, r9d
    mov r11d, eax
    add r11d, 18
    add r11d, r9d
    movss xmm0, [rdi+r10*4]
    movss xmm1, [rdi+r11*4]
    movss xmm2, xmm0
    mulss xmm2, [rsi+r9*4]
    movss xmm3, xmm1
    mulss xmm3, [rdx+r9*4]
    subss xmm2, xmm3
    movss xmm4, xmm1
    mulss xmm4, [rsi+r9*4]
    movss xmm5, xmm0
    mulss xmm5, [rdx+r9*4]
    addss xmm4, xmm5
    movss [rdi+r10*4], xmm2
    movss [rdi+r11*4], xmm4
    inc r9d
    jmp .aa_i
.aa_next:
    inc r8d
    jmp .aa_sb
.aa_done:
    ret
sauti_mp3_huff_walk_asm:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12, rdi
    mov r13, rsi
    mov r14, rdx
    mov r15, rcx
    mov rbx, [rsp+48]
    test r12, r12
    jz .hw_fail
    test r13, r13
    jz .hw_fail
    test r8, r8
    jz .hw_fail
    test rbx, rbx
    jz .hw_fail
    xor r11d, r11d
    xor esi, esi
.hw_loop:
    cmp esi, 19
    jae .hw_fail
    inc esi
    mov rax, [r13]
    lea r10, [rax+1]
    cmp r10, r15
    ja .hw_fail
    cmp r10, r14
    ja .hw_fail
    mov [r13], r10
    cmp r11d, r9d
    jae .hw_fail
    mov r10, rax
    shr r10, 3
    movzx edx, byte [r12+r10]
    mov ecx, eax
    and ecx, 7
    mov r10d, 7
    sub r10d, ecx
    mov ecx, r10d
    shr edx, cl
    and edx, 1
    mov ecx, r11d
    shl ecx, 1
    add ecx, edx
    movzx edx, word [r8+rcx*2]
    test edx, edx
    jz .hw_fail
    test edx, 0x8000
    jnz .hw_leaf
    mov r11d, edx
    jmp .hw_loop
.hw_leaf:
    and edx, 0x7fff
    mov [rbx], edx
    xor eax, eax
    jmp .hw_out
.hw_fail:
    mov eax, -1
.hw_out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
sauti_mp3_overlap_short_asm:
    test rdi, rdi
    jz .os_done
    test rsi, rsi
    jz .os_done
    test rdx, rdx
    jz .os_done
    test rcx, rcx
    jz .os_done
    test r8, r8
    jz .os_done
    xor eax, eax
.os_loop:
    cmp eax, 6
    jae .os_done
    movss xmm0, [rdi+rax*4]
    movss [r8+rax*4], xmm0
    movss xmm0, [rdi+rax*4+24]
    addss xmm0, [rsi+rax*4]
    movss [r8+rax*4+24], xmm0
    movss xmm0, [rsi+rax*4+24]
    addss xmm0, [rdx+rax*4]
    movss [r8+rax*4+48], xmm0
    movss xmm0, [rdx+rax*4+24]
    addss xmm0, [rcx+rax*4]
    movss [rdi+rax*4], xmm0
    movss xmm0, [rcx+rax*4+24]
    movss [rdi+rax*4+24], xmm0
    xorps xmm0, xmm0
    movss [rdi+rax*4+48], xmm0
    inc eax
    jmp .os_loop
.os_done:
    ret
sauti_mp3_freq_invert_asm:
    test rdi, rdi
    jz .fi_done
    test esi, 1
    jz .fi_done
    mov eax, 0x80000000
    movd xmm1, eax
    mov eax, 1
.fi_loop:
    cmp eax, 18
    jae .fi_done
    movss xmm0, [rdi+rax*4]
    xorps xmm0, xmm1
    movss [rdi+rax*4], xmm0
    add eax, 2
    jmp .fi_loop
.fi_done:
    ret
sauti_mp3_scale_asm:
    test rdi, rdi
    jz .sc_done
    test rsi, rsi
    jz .sc_done
    test rdx, rdx
    jz .sc_done
    xor rax, rax
.sc_loop:
    cmp rax, rcx
    jae .sc_done
    movss xmm0, [rsi+rax*4]
    mulss xmm0, [rdx+rax*4]
    movss [rdi+rax*4], xmm0
    inc rax
    jmp .sc_loop
.sc_done:
    ret
sauti_mp3_huff_magnitude_asm:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r14, rdx
    mov r12, rcx
    mov r13, [rsp+48]
    test rdi, rdi
    jz .hm_fail
    test rsi, rsi
    jz .hm_fail
    test r13, r13
    jz .hm_fail
    cmp r8d, 15
    jne .hm_range
    cmp r9d, 0
    jle .hm_range
    mov rax, [rsi]
    mov rbx, rax
    mov r10d, r9d
    add rax, r10
    cmp rax, r12
    ja .hm_fail
    cmp rax, r14
    ja .hm_fail
    mov [rsi], rax
    xor r11d, r11d
    xor r15d, r15d
.hm_lin:
    cmp r15d, r9d
    jge .hm_add
    mov rax, rbx
    add rax, r15
    mov r10, rax
    shr r10, 3
    movzx edx, byte [rdi+r10]
    and eax, 7
    mov ecx, 7
    sub ecx, eax
    shr edx, cl
    and edx, 1
    shl r11d, 1
    or r11d, edx
    inc r15d
    jmp .hm_lin
.hm_add:
    add r8d, r11d
.hm_range:
    cmp r8d, 0
    jl .hm_fail
    cmp r8d, 8206
    jg .hm_fail
    cmp r8d, 0
    je .hm_store
    mov rax, [rsi]
    lea r10, [rax+1]
    cmp r10, r12
    ja .hm_fail
    cmp r10, r14
    ja .hm_fail
    mov [rsi], r10
    mov r10, rax
    shr r10, 3
    movzx edx, byte [rdi+r10]
    mov ecx, eax
    and ecx, 7
    mov r10d, 7
    sub r10d, ecx
    mov ecx, r10d
    shr edx, cl
    and edx, 1
    test edx, edx
    jz .hm_store
    neg r8d
.hm_store:
    mov [r13], r8d
    xor eax, eax
    jmp .hm_out
.hm_fail:
    mov eax, -1
.hm_out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
