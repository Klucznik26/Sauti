; Synteza Layer III: iloczyn skalarny wiersza macierzy i suma co stride.
; Własny NASM, SysV AMD64, SSE2, ta sama kolejność co src/portable/sauti_mp3_synth_portable.c.
; float sauti_mp3_dot_asm(const float *a=rdi, const float *b=rsi, size_t n=rdx) -> xmm0
; float sauti_mp3_stride_sum_asm(const float *p=rdi, size_t stride=rsi, size_t n=rdx) -> xmm0
default rel
global sauti_mp3_dot_asm
global sauti_mp3_stride_sum_asm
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
