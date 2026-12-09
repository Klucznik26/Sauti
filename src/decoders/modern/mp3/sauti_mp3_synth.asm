; Synteza Layer III: iloczyn skalarny wiersza macierzy, suma co stride,
; wiersz IMDCT (akumulator double, wynik float), nakładanie okna długiego
; (18 próbek, mulss/addss) i motylek antyaliasingu (osiem par, float).
; Własny NASM, SysV AMD64, SSE2, ta sama kolejność co src/portable/sauti_mp3_synth_portable.c.
; float sauti_mp3_dot_asm(const float *a=rdi, const float *b=rsi, size_t n=rdx) -> xmm0
; float sauti_mp3_stride_sum_asm(const float *p=rdi, size_t stride=rsi, size_t n=rdx) -> xmm0
; float sauti_mp3_imdct_row_asm(const float *x=rdi, const float *coef=rsi, size_t n=rdx) -> xmm0
; void sauti_mp3_overlap18_asm(float *ov=rdi, const float *y=rsi, const float *win=rdx, float *t=rcx)
; void sauti_mp3_antialias_asm(float *xr=rdi, const float *cs=rsi, const float *ca=rdx, int nsb=ecx)
default rel
global sauti_mp3_dot_asm
global sauti_mp3_stride_sum_asm
global sauti_mp3_imdct_row_asm
global sauti_mp3_overlap18_asm
global sauti_mp3_antialias_asm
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
