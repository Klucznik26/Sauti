; Synteza Layer III: iloczyn skalarny wiersza macierzy, suma co stride,
; wiersz IMDCT (akumulator double, wynik float), nakładanie okna długiego
; (18 próbek, mulss/addss), nakładanie trzech okien krótkich (addss),
; odwrócenie nieparzystych próbek nieparzystego podpasma (xor znaku),
; iloczyn okna (mulss, element po elemencie),
; motylek antyaliasingu (osiem par, float)
; zejście po drzewie Huffmana (co najwyżej 19 bitów, MSB pierwszy)
; oraz bity liniowe i znak dużych wartości (do 8206, MSB pierwszy)
; i czynnik 2^(q/4) rekwantyzacji (ldexp float, zaokrąglenie do parzystej),
; złożenie 512 próbek okna polifazowego z linii 1024,
; motylek MS (addss/subss, opcjonalnie mulss przez skalę),
; intensity stereo (L = M*a, R = M*b, mulss),
; przeplot krótkich bloków (kopia 576, potem trzy okna na podpasma).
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
; float sauti_mp3_qexp_asm(const float *qtab=rdi, int q=esi) -> xmm0
; void sauti_mp3_gather_asm(float *u=rdi, const float *fifo=rsi)
; void sauti_mp3_ms_asm(float *L=rdi, float *R=rsi, size_t n=rdx, const float *scale=rcx)
; void sauti_mp3_is_asm(float *L=rdi, float *R=rsi, size_t n=rdx, float a=xmm0, float b=xmm1)
; int sauti_mp3_reorder_asm(float *xr=rdi, const int16_t *bands=rsi, int switch_samples=edx, int short_start=ecx)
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
global sauti_mp3_qexp_asm
global sauti_mp3_gather_asm
global sauti_mp3_ms_asm
global sauti_mp3_is_asm
global sauti_mp3_reorder_asm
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
sauti_mp3_qexp_asm:
    push rbx
    push r12
    xorps xmm0, xmm0
    test rdi, rdi
    jz .qe_out
    mov eax, esi
    cdq
    mov ecx, 4
    idiv ecx
    test edx, edx
    jns .qe_rem
    add edx, 4
    dec eax
.qe_rem:
    mov ebx, eax
    mov r12d, edx
    movss xmm0, [rdi+r12*4]
    movd eax, xmm0
    mov ecx, eax
    shr ecx, 23
    and ecx, 0xff
    cmp ecx, 0
    je .qe_out
    cmp ecx, 255
    je .qe_out
    mov r8d, eax
    and r8d, 0x7fffff
    mov r9d, eax
    and r9d, 0x80000000
    movsxd rcx, ecx
    movsxd r10, ebx
    add rcx, r10
    cmp rcx, 255
    jge .qe_inf
    cmp rcx, 0
    jle .qe_sub
    shl ecx, 23
    or ecx, r9d
    or ecx, r8d
    movd xmm0, ecx
    jmp .qe_out
.qe_inf:
    mov ecx, r9d
    or ecx, 0x7f800000
    movd xmm0, ecx
    jmp .qe_out
.qe_sub:
    or r8d, 0x800000
    mov r10, 1
    sub r10, rcx
    cmp r10, 24
    jg .qe_zero
    mov eax, r8d
    mov ecx, r10d
    shr eax, cl
    and eax, 1
    mov edx, r8d
    mov ecx, r10d
    dec ecx
    shr edx, cl
    and edx, 1
    xor ebx, ebx
    cmp r10d, 2
    jl .qe_round
    mov ecx, r10d
    dec ecx
    mov ebx, 1
    shl ebx, cl
    dec ebx
    and ebx, r8d
.qe_round:
    mov ecx, r10d
    shr r8d, cl
    test edx, edx
    jz .qe_pack
    test ebx, ebx
    jnz .qe_up
    test eax, eax
    jz .qe_pack
.qe_up:
    inc r8d
.qe_pack:
    cmp r8d, 0x800000
    jb .qe_den
    mov r8d, r9d
    or r8d, 0x00800000
    movd xmm0, r8d
    jmp .qe_out
.qe_den:
    or r8d, r9d
    movd xmm0, r8d
    jmp .qe_out
.qe_zero:
    movd xmm0, r9d
.qe_out:
    pop r12
    pop rbx
    ret
sauti_mp3_gather_asm:
    test rdi, rdi
    jz .sg_done
    test rsi, rsi
    jz .sg_done
    xor rax, rax
.sg_blk:
    cmp rax, 8
    jae .sg_done
    mov rcx, rax
    shl rcx, 6
    mov rdx, rax
    shl rdx, 7
    lea r8, [rdi+rcx*4]
    lea r9, [rsi+rdx*4]
    xor rcx, rcx
.sg_j:
    cmp rcx, 32
    jae .sg_next
    movss xmm0, [r9+rcx*4]
    movss [r8+rcx*4], xmm0
    movss xmm0, [r9+rcx*4+384]
    movss [r8+rcx*4+128], xmm0
    inc rcx
    jmp .sg_j
.sg_next:
    inc rax
    jmp .sg_blk
.sg_done:
    ret
sauti_mp3_ms_asm:
    test rdi, rdi
    jz .ms_done
    test rsi, rsi
    jz .ms_done
    xor rax, rax
.ms_loop:
    cmp rax, rdx
    jae .ms_done
    movss xmm0, [rdi+rax*4]
    movss xmm1, [rsi+rax*4]
    movss xmm3, xmm0
    addss xmm3, xmm1
    subss xmm0, xmm1
    test rcx, rcx
    jz .ms_store
    mulss xmm3, [rcx]
    mulss xmm0, [rcx]
.ms_store:
    movss [rdi+rax*4], xmm3
    movss [rsi+rax*4], xmm0
    inc rax
    jmp .ms_loop
.ms_done:
    ret
sauti_mp3_is_asm:
    test rdi, rdi
    jz .is_done
    test rsi, rsi
    jz .is_done
    xor rax, rax
.is_loop:
    cmp rax, rdx
    jae .is_done
    movss xmm2, [rdi+rax*4]
    movss xmm3, xmm2
    mulss xmm3, xmm0
    mulss xmm2, xmm1
    movss [rdi+rax*4], xmm3
    movss [rsi+rax*4], xmm2
    inc rax
    jmp .is_loop
.is_done:
    ret
sauti_mp3_reorder_asm:
    push rbx
    push r12
    push r13
    push r14
    push r15
    test rdi, rdi
    jz .ro_fail
    test rsi, rsi
    jz .ro_fail
    sub rsp, 2304
    xor rax, rax
.ro_copy:
    cmp rax, 576
    jae .ro_copied
    movss xmm0, [rdi+rax*4]
    movss [rsp+rax*4], xmm0
    inc rax
    jmp .ro_copy
.ro_copied:
    movsxd rbx, edx
    movsxd r12, ecx
.ro_sfb:
    cmp r12, 13
    jge .ro_end
    movsx r13d, word [rsi+r12*2]
    movsx r14d, word [rsi+r12*2+2]
    sub r14d, r13d
    xor r15d, r15d
.ro_w:
    cmp r15d, 3
    jge .ro_next_sfb
    xor ecx, ecx
.ro_k:
    cmp ecx, r14d
    jge .ro_next_w
    mov eax, r13d
    add eax, ecx
    mov r8d, eax
    cdq
    mov r9d, 6
    idiv r9d
    imul eax, eax, 18
    imul r10d, r15d, 6
    add eax, r10d
    add eax, edx
    movss xmm0, [rsp+rbx*4]
    movsxd r10, eax
    movss [rdi+r10*4], xmm0
    inc rbx
    inc ecx
    jmp .ro_k
.ro_next_w:
    inc r15d
    jmp .ro_w
.ro_next_sfb:
    inc r12
    jmp .ro_sfb
.ro_end:
    add rsp, 2304
    xor eax, eax
    cmp rbx, 576
    je .ro_out
    mov eax, -1
    jmp .ro_out
.ro_fail:
    mov eax, -1
.ro_out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
