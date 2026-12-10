; CELT spreading rotation and Hadamard interleave (RFC 6716 §4.3.4).
; Hand-written x86-64 SysV NASM, float32 SSE. Matches sauti_opus_celt.c.
default rel
global sauti_opus_celt_exp_rotation_asm
global sauti_opus_celt_deinterleave_hadamard_asm
global sauti_opus_celt_interleave_hadamard_asm
extern sauti_opus_ordery
extern cos

section .rodata
align 16
spread_factor: dd 15, 10, 5
half_pi: dq 0x3ff921fb54442d18   ; 0.5 * pi
one_d:   dq 0x3ff0000000000000
half:    dd 0x3f000000

section .text

; rdi=X  esi=len  edx=stride  xmm0=c  xmm1=s
exp_rotation1:
    test esi,esi
    jle .ret
    test edx,edx
    jle .ret
    movss xmm2,xmm1
    xorps xmm3,xmm3
    subss xmm3,xmm1             ; ms = -s
    movsxd r8,edx
    shl r8,2                    ; byte stride
    mov eax,esi
    sub eax,edx                 ; len-stride
    jle .second
    mov rcx,rdi
.fwd:
    movss xmm4,[rcx]
    movss xmm5,[rcx+r8]
    movss xmm6,xmm0
    mulss xmm6,xmm5
    movss xmm7,xmm1
    mulss xmm7,xmm4
    addss xmm6,xmm7
    movss [rcx+r8],xmm6
    movss xmm6,xmm0
    mulss xmm6,xmm4
    movss xmm7,xmm3
    mulss xmm7,xmm5
    addss xmm6,xmm7
    movss [rcx],xmm6
    add rcx,4
    dec eax
    jnz .fwd
.second:
    mov eax,esi
    sub eax,edx
    sub eax,edx
    dec eax                     ; len-2*stride-1
    js .ret
    lea rcx,[rdi+rax*4]
    inc eax                     ; iterations
.bak:
    movss xmm4,[rcx]
    movss xmm5,[rcx+r8]
    movss xmm6,xmm0
    mulss xmm6,xmm5
    movss xmm7,xmm1
    mulss xmm7,xmm4
    addss xmm6,xmm7
    movss [rcx+r8],xmm6
    movss xmm6,xmm0
    mulss xmm6,xmm4
    movss xmm7,xmm3
    mulss xmm7,xmm5
    addss xmm6,xmm7
    movss [rcx],xmm6
    sub rcx,4
    dec eax
    jnz .bak
.ret:
    ret

; rdi=X  esi=len  edx=dir  ecx=stride  r8d=K  r9d=spread
sauti_opus_celt_exp_rotation_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,64
    and rsp,-16
    test r9d,r9d
    jz .leave                   ; SPREAD_NONE
    mov eax,r8d
    add eax,eax
    cmp eax,esi
    jge .leave                  ; 2*K >= len
    mov rbx,rdi
    mov r12d,esi                ; len
    mov r13d,edx                ; dir
    mov r14d,ecx                ; stride
    mov r15d,r8d                ; K
    mov eax,r9d
    dec eax
    lea rdx,[rel spread_factor]
    mov eax,[rdx+rax*4]         ; factor
    imul eax,r15d
    add eax,r12d                ; len+factor*K
    cvtsi2ss xmm1,eax
    cvtsi2ss xmm0,r12d
    divss xmm0,xmm1             ; gain
    mulss xmm0,xmm0
    mulss xmm0,[rel half]       ; theta
    movss [rsp],xmm0
    cvtss2sd xmm0,xmm0
    mulsd xmm0,[rel half_pi]
    call cos wrt ..plt
    cvtsd2ss xmm0,xmm0
    movss [rsp+4],xmm0          ; c
    movss xmm1,[rsp]
    cvtss2sd xmm1,xmm1
    movsd xmm0,[rel one_d]
    subsd xmm0,xmm1
    mulsd xmm0,[rel half_pi]
    call cos wrt ..plt
    cvtsd2ss xmm0,xmm0
    movss [rsp+8],xmm0          ; s
    xor r8d,r8d                 ; stride2
    mov eax,r14d
    shl eax,3                   ; 8*stride
    cmp r12d,eax
    jl .no2
    mov r8d,1
.s2:
    ; while ((stride2*stride2+stride2)*stride+(stride>>2)<len)
    mov eax,r8d
    imul eax,r8d
    add eax,r8d
    imul eax,r14d
    mov edx,r14d
    shr edx,2
    add eax,edx
    cmp eax,r12d
    jge .no2
    inc r8d
    jmp .s2
.no2:
    mov [rsp+12],r8d            ; stride2
    ; len /= stride
    xor edx,edx
    mov eax,r12d
    div r14d
    mov r12d,eax                ; len
    xor r9d,r9d                 ; i
.i:
    cmp r9d,r14d
    jge .leave
    mov [rsp+16],r9d
    mov eax,r9d
    imul eax,r12d
    lea rdi,[rbx+rax*4]         ; X+i*len
    mov esi,r12d
    cmp r13d,0
    jge .pos
    ; dir < 0
    cmp dword [rsp+12],0
    je .neg1
    mov edx,[rsp+12]
    movss xmm0,[rsp+8]          ; s
    movss xmm1,[rsp+4]          ; c
    mov [rsp+24],rdi
    call exp_rotation1
    mov rdi,[rsp+24]
    mov esi,r12d
.neg1:
    mov edx,1
    movss xmm0,[rsp+4]          ; c
    movss xmm1,[rsp+8]          ; s
    call exp_rotation1
    jmp .inext
.pos:
    mov edx,1
    movss xmm0,[rsp+4]
    movss xmm1,[rsp+8]
    xorps xmm2,xmm2
    subss xmm2,xmm1
    movaps xmm1,xmm2            ; -s
    mov [rsp+24],rdi
    call exp_rotation1
    cmp dword [rsp+12],0
    je .inext
    mov rdi,[rsp+24]
    mov esi,r12d
    mov edx,[rsp+12]
    movss xmm0,[rsp+8]          ; s
    movss xmm1,[rsp+4]
    xorps xmm2,xmm2
    subss xmm2,xmm1
    movaps xmm1,xmm2            ; -c
    call exp_rotation1
.inext:
    mov r9d,[rsp+16]
    inc r9d
    jmp .i
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=X  esi=N0  edx=stride  ecx=hadamard
sauti_opus_celt_deinterleave_hadamard_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,4096
    and rsp,-16
    mov rbx,rdi
    mov r12d,esi                ; N0
    mov r13d,edx                ; stride
    mov eax,esi
    imul eax,edx
    mov r15d,eax                ; N
    test ecx,ecx
    jz .plain
    lea r14,[rel sauti_opus_ordery]
    mov eax,r13d
    sub eax,2
    movsxd rax,eax
    lea r14,[r14+rax*4]
    xor r8d,r8d                 ; i
.hi:
    cmp r8d,r13d
    jge .copy
    xor r9d,r9d                 ; j
.hj:
    cmp r9d,r12d
    jge .hni
    mov eax,[r14+r8*4]          ; ordery[i]
    imul eax,r12d
    add eax,r9d
    movsxd rax,eax
    mov ecx,r9d
    imul ecx,r13d
    add ecx,r8d
    movsxd rcx,ecx
    mov edx,[rbx+rcx*4]
    mov [rsp+rax*4],edx
    inc r9d
    jmp .hj
.hni:
    inc r8d
    jmp .hi
.plain:
    xor r8d,r8d
.pi:
    cmp r8d,r13d
    jge .copy
    xor r9d,r9d
.pj:
    cmp r9d,r12d
    jge .pni
    mov eax,r8d
    imul eax,r12d
    add eax,r9d
    movsxd rax,eax
    mov ecx,r9d
    imul ecx,r13d
    add ecx,r8d
    movsxd rcx,ecx
    mov edx,[rbx+rcx*4]
    mov [rsp+rax*4],edx
    inc r9d
    jmp .pj
.pni:
    inc r8d
    jmp .pi
.copy:
    xor eax,eax
.cp:
    cmp eax,r15d
    jge .dleave
    mov edx,[rsp+rax*4]
    mov [rbx+rax*4],edx
    inc eax
    jmp .cp
.dleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=X  esi=N0  edx=stride  ecx=hadamard
sauti_opus_celt_interleave_hadamard_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,4096
    and rsp,-16
    mov rbx,rdi
    mov r12d,esi
    mov r13d,edx
    mov eax,esi
    imul eax,edx
    mov r15d,eax
    test ecx,ecx
    jz .plain
    lea r14,[rel sauti_opus_ordery]
    mov eax,r13d
    sub eax,2
    movsxd rax,eax
    lea r14,[r14+rax*4]
    xor r8d,r8d
.hi:
    cmp r8d,r13d
    jge .copy
    xor r9d,r9d
.hj:
    cmp r9d,r12d
    jge .hni
    mov eax,[r14+r8*4]
    imul eax,r12d
    add eax,r9d
    movsxd rax,eax
    mov ecx,r9d
    imul ecx,r13d
    add ecx,r8d
    movsxd rcx,ecx
    mov edx,[rbx+rax*4]
    mov [rsp+rcx*4],edx
    inc r9d
    jmp .hj
.hni:
    inc r8d
    jmp .hi
.plain:
    xor r8d,r8d
.pi:
    cmp r8d,r13d
    jge .copy
    xor r9d,r9d
.pj:
    cmp r9d,r12d
    jge .pni
    mov eax,r8d
    imul eax,r12d
    add eax,r9d
    movsxd rax,eax
    mov ecx,r9d
    imul ecx,r13d
    add ecx,r8d
    movsxd rcx,ecx
    mov edx,[rbx+rax*4]
    mov [rsp+rcx*4],edx
    inc r9d
    jmp .pj
.pni:
    inc r8d
    jmp .pi
.copy:
    xor eax,eax
.cp:
    cmp eax,r15d
    jge .ileave
    mov edx,[rsp+rax*4]
    mov [rbx+rax*4],edx
    inc eax
    jmp .cp
.ileave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
