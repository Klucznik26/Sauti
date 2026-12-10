default rel
section .text
global sauti_vgz_match
; SysV: window RDI, cursor RSI, distance RDX, count RCX.
; Forward byte copies intentionally propagate overlapping LZ77 matches.
sauti_vgz_match:
    test rcx,rcx
    jz .done
    mov r8,rsi
    sub rsi,rdx
    and esi,32767
    and r8d,32767
.loop:
    mov al,[rdi+rsi]
    mov [rdi+r8],al
    inc esi
    inc r8d
    and esi,32767
    and r8d,32767
    dec rcx
    jnz .loop
.done:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
