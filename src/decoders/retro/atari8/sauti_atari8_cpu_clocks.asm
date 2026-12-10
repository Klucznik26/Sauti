; SysV x86-64: uint64_t cpu_clocks(uint32_t phase, uint32_t cycles).
; Rank CPU slots in the starting line, advance in groups of 105, then
; select the last CPU slot among the 114 master clocks. No state/memory.
bits 64
default rel
section .text
global sauti_atari8_cpu_clocks
sauti_atari8_cpu_clocks:
    xor eax,eax
    test esi,esi
    jz .done
    mov r8d,edi
    xor ecx,ecx
    cmp edi,25
    jbe .rank
    lea ecx,[rdi-22]
    shr ecx,2
    mov edx,9
    cmp ecx,edx
    cmova ecx,edx
.rank:
    mov eax,edi
    sub eax,ecx
    mov esi,esi
    add rax,rsi
    dec rax
    xor edx,edx
    mov ecx,105
    div rcx
    imul r9,rax,114
    mov r10d,edx
    cmp edx,25
    jb .finish
    lea eax,[rdx-25]
    xor edx,edx
    mov ecx,3
    div ecx
    inc eax
    mov ecx,9
    cmp eax,ecx
    cmova eax,ecx
    add r9,rax
.finish:
    lea rax,[r9+r10+1]
    sub rax,r8
.done:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
