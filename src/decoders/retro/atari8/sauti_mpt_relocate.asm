; New LE pointer rebasing kernel, NASM x86-64 / SysV. SSE2 baseline.
; rdi: words, rsi: count, dx: modulo-16-bit delta. Zero pointers stay null.
; Unaligned vectors and exact scalar tail; no access when count is zero.
default rel
global sauti_mpt_relocate_words
section .text
sauti_mpt_relocate_words:
    test rsi,rsi
    jz .done
    movzx edx,dx
    movd xmm2,edx
    pshuflw xmm2,xmm2,0
    punpcklqdq xmm2,xmm2
    pxor xmm3,xmm3
.vector:
    cmp rsi,8
    jb .tail
    movdqu xmm0,[rdi]
    movdqa xmm1,xmm0
    pcmpeqw xmm1,xmm3
    paddw xmm0,xmm2
    pandn xmm1,xmm0
    movdqu [rdi],xmm1
    add rdi,16
    sub rsi,8
    jmp .vector
.tail:
    test rsi,rsi
    jz .done
    movzx eax,word [rdi]
    test ax,ax
    jz .next
    add ax,dx
    mov [rdi],ax
.next:
    add rdi,2
    dec rsi
    jnz .tail
.done:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
