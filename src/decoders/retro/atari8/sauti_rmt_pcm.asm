; SysV AMD64, SSE2. Interleaved signed 16-bit samples to normalized floats.
default rel
section .rodata
align 16
scale: times 4 dd 0x38000000             ; 2^-15
section .text
global sauti_rmt_pcm_f32
sauti_rmt_pcm_f32:
    movaps xmm3,[scale]
    cmp rdx,8
    jb .tail
.eight:
    movdqu xmm0,[rdi]
    pxor xmm2,xmm2
    pcmpgtw xmm2,xmm0
    movdqa xmm1,xmm0
    punpcklwd xmm0,xmm2
    punpckhwd xmm1,xmm2
    cvtdq2ps xmm0,xmm0
    cvtdq2ps xmm1,xmm1
    mulps xmm0,xmm3
    mulps xmm1,xmm3
    movups [rsi],xmm0
    movups [rsi+16],xmm1
    add rdi,16
    add rsi,32
    sub rdx,8
    cmp rdx,8
    jae .eight
.tail:
    test rdx,rdx
    jz .done
.one:
    movsx eax,word [rdi]
    cvtsi2ss xmm0,eax
    mulss xmm0,xmm3
    movss [rsi],xmm0
    add rdi,2
    add rsi,4
    dec rdx
    jnz .one
.done:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
