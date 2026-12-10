; CELT comb / pitch post-filter (RFC 6716 §4.3.7.1).
; Hand-written x86-64 SysV NASM, float32 SSE. Matches sauti_opus_celt.c.
;
; void sauti_opus_celt_comb_asm(float *y, const float *x, int T0, int T1, int N,
;     float g0, float g1, int tapset0, int tapset1, const float *window, int overlap);
; rdi=y  rsi=x  edx=T0  ecx=T1  r8d=N  xmm0=g0  xmm1=g1  r9d=tapset0
; [rbp+16]=tapset1  [rbp+24]=window  [rbp+32]=overlap
default rel
global sauti_opus_celt_comb_asm

section .rodata
align 16
gains:
    dd 0x3e9d0000, 0x3e5e4000, 0x3e04c000   ; 0.3066406250, 0.2170410156, 0.1296386719
    dd 0x3eed8000, 0x3e894000, 0x00000000   ; 0.4638671875, 0.2680664062, 0
    dd 0x3f4cc000, 0x3dcd0000, 0x00000000   ; 0.7998046875, 0.1000976562, 0
one:     dd 0x3f800000                       ; 1.0f
sig_sat: dd 0x4d8f0d18                       ; 300000000.0f
sig_neg: dd 0xcd8f0d18                       ; -300000000.0f

section .text

; rdi=dst  rsi=src  ecx=nfloats   overlapping copy
copy_floats:
    cmp rdi,rsi
    je .ret
    ja .back
    xor eax,eax
.fwd:
    cmp eax,ecx
    jae .ret
    mov edx,[rsi+rax*4]
    mov [rdi+rax*4],edx
    inc eax
    jmp .fwd
.back:
    mov eax,ecx
.b1:
    test eax,eax
    jz .ret
    dec eax
    mov edx,[rsi+rax*4]
    mov [rdi+rax*4],edx
    jmp .b1
.ret:
    ret

sauti_opus_celt_comb_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,128
    and rsp,-16

    mov rbx,rdi                 ; y
    mov r12,rsi                 ; x
    mov r13d,edx                ; T0
    mov r14d,ecx                ; T1
    mov r15d,r8d                ; N
    movss [rsp+0],xmm0          ; g0
    movss [rsp+4],xmm1          ; g1
    mov [rsp+8],r9d             ; tapset0
    mov eax,[rbp+16]
    mov [rsp+12],eax            ; tapset1
    mov rax,[rbp+24]
    mov [rsp+16],rax            ; window
    mov eax,[rbp+32]
    mov [rsp+24],eax            ; overlap

    ; if (g0==0 && g1==0)
    xorps xmm2,xmm2
    ucomiss xmm0,xmm2
    jne .notboth0
    jp .notboth0
    ucomiss xmm1,xmm2
    jne .notboth0
    jp .notboth0
    cmp rbx,r12
    je .leave
    mov rdi,rbx
    mov rsi,r12
    mov ecx,r15d
    call copy_floats
    jmp .leave
.notboth0:
    cmp r13d,15
    jge .t0ok
    mov r13d,15
.t0ok:
    cmp r14d,15
    jge .t1ok
    mov r14d,15
.t1ok:
    ; g0x = g0 * gains[tapset0][x]
    mov eax,[rsp+8]
    imul eax,eax,12
    lea rdx,[rel gains]
    movss xmm0,[rsp+0]
    movss xmm1,[rdx+rax]
    mulss xmm1,xmm0
    movss [rsp+32],xmm1         ; g00
    movss xmm1,[rdx+rax+4]
    mulss xmm1,xmm0
    movss [rsp+36],xmm1         ; g01
    movss xmm1,[rdx+rax+8]
    mulss xmm1,xmm0
    movss [rsp+40],xmm1         ; g02
    mov eax,[rsp+12]
    imul eax,eax,12
    movss xmm0,[rsp+4]
    movss xmm1,[rdx+rax]
    mulss xmm1,xmm0
    movss [rsp+44],xmm1         ; g10
    movss xmm1,[rdx+rax+4]
    mulss xmm1,xmm0
    movss [rsp+48],xmm1         ; g11
    movss xmm1,[rdx+rax+8]
    mulss xmm1,xmm0
    movss [rsp+52],xmm1         ; g12

    ; delay line from x[-T1 ...]
    mov eax,1
    sub eax,r14d                ; 1-T1
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+64],xmm0         ; x1
    mov eax,0
    sub eax,r14d                ; -T1
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+68],xmm0         ; x2
    mov eax,-1
    sub eax,r14d                ; -1-T1
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+72],xmm0         ; x3
    mov eax,-2
    sub eax,r14d                ; -2-T1
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+76],xmm0         ; x4

    ; if (g0==g1 && T0==T1 && tapset0==tapset1) overlap=0
    movss xmm0,[rsp+0]
    ucomiss xmm0,[rsp+4]
    jne .keepov
    jp .keepov
    cmp r13d,r14d
    jne .keepov
    mov eax,[rsp+8]
    cmp eax,[rsp+12]
    jne .keepov
    mov dword [rsp+24],0
.keepov:
    xor r8d,r8d                 ; i = 0
    movss xmm15,[rel one]
.ovloop:
    cmp r8d,[rsp+24]
    jge .ovdone
    ; x0 = x[i-T1+2]
    mov eax,r8d
    sub eax,r14d
    add eax,2
    movsxd rax,eax
    movss xmm14,[r12+rax*4]
    movss [rsp+60],xmm14        ; x0
    ; f = window[i]*window[i]
    mov rax,[rsp+16]
    movss xmm0,[rax+r8*4]
    mulss xmm0,xmm0             ; f
    movss xmm1,xmm15
    subss xmm1,xmm0             ; 1-f
    ; v = x[i]
    movss xmm2,[r12+r8*4]
    ; + ((1-f)*g00)*x[i-T0]
    movss xmm3,xmm1
    mulss xmm3,[rsp+32]
    mov eax,r8d
    sub eax,r13d
    movsxd rax,eax
    mulss xmm3,[r12+rax*4]
    addss xmm2,xmm3
    ; + ((1-f)*g01)*(x[i-T0+1]+x[i-T0-1])
    movss xmm3,xmm1
    mulss xmm3,[rsp+36]
    mov eax,r8d
    sub eax,r13d
    inc eax
    movsxd r9,eax
    movss xmm4,[r12+r9*4]
    mov eax,r8d
    sub eax,r13d
    dec eax
    movsxd rax,eax
    addss xmm4,[r12+rax*4]
    mulss xmm3,xmm4
    addss xmm2,xmm3
    ; + ((1-f)*g02)*(x[i-T0+2]+x[i-T0-2])
    movss xmm3,xmm1
    mulss xmm3,[rsp+40]
    mov eax,r8d
    sub eax,r13d
    add eax,2
    movsxd r9,eax
    movss xmm4,[r12+r9*4]
    mov eax,r8d
    sub eax,r13d
    sub eax,2
    movsxd rax,eax
    addss xmm4,[r12+rax*4]
    mulss xmm3,xmm4
    addss xmm2,xmm3
    ; + (f*g10)*x2
    movss xmm3,xmm0
    mulss xmm3,[rsp+44]
    mulss xmm3,[rsp+68]
    addss xmm2,xmm3
    ; + (f*g11)*(x1+x3)
    movss xmm3,xmm0
    mulss xmm3,[rsp+48]
    movss xmm4,[rsp+64]
    addss xmm4,[rsp+72]
    mulss xmm3,xmm4
    addss xmm2,xmm3
    ; + (f*g12)*(x0+x4)
    mulss xmm0,[rsp+52]
    movss xmm4,[rsp+60]
    addss xmm4,[rsp+76]
    mulss xmm0,xmm4
    addss xmm2,xmm0
    minss xmm2,[rel sig_sat]
    maxss xmm2,[rel sig_neg]
    movss [rbx+r8*4],xmm2
    ; shift delay: x4=x3; x3=x2; x2=x1; x1=x0
    mov eax,[rsp+72]
    mov [rsp+76],eax
    mov eax,[rsp+68]
    mov [rsp+72],eax
    mov eax,[rsp+64]
    mov [rsp+68],eax
    mov eax,[rsp+60]
    mov [rsp+64],eax
    inc r8d
    jmp .ovloop
.ovdone:
    ; if (g1==0) copy tail and return
    xorps xmm0,xmm0
    ucomiss xmm0,[rsp+4]
    jne .steady
    jp .steady
    cmp rbx,r12
    je .leave
    mov eax,[rsp+24]
    lea rdi,[rbx+rax*4]
    lea rsi,[r12+rax*4]
    mov ecx,r15d
    sub ecx,eax
    call copy_floats
    jmp .leave
.steady:
    ; reload delay from x[i-T1 ...]
    mov eax,r8d
    sub eax,r14d
    sub eax,2
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+76],xmm0         ; x4
    mov eax,r8d
    sub eax,r14d
    dec eax
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+72],xmm0         ; x3
    mov eax,r8d
    sub eax,r14d
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+68],xmm0         ; x2
    mov eax,r8d
    sub eax,r14d
    inc eax
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+64],xmm0         ; x1
.stloop:
    cmp r8d,r15d
    jge .leave
    ; x0 = x[i-T1+2]
    mov eax,r8d
    sub eax,r14d
    add eax,2
    movsxd rax,eax
    movss xmm0,[r12+rax*4]
    movss [rsp+60],xmm0
    ; v = x[i] + g10*x2 + g11*(x1+x3) + g12*(x0+x4)
    movss xmm2,[r12+r8*4]
    movss xmm3,[rsp+44]
    mulss xmm3,[rsp+68]
    addss xmm2,xmm3
    movss xmm3,[rsp+48]
    movss xmm4,[rsp+64]
    addss xmm4,[rsp+72]
    mulss xmm3,xmm4
    addss xmm2,xmm3
    movss xmm3,[rsp+52]
    movss xmm4,[rsp+60]
    addss xmm4,[rsp+76]
    mulss xmm3,xmm4
    addss xmm2,xmm3
    minss xmm2,[rel sig_sat]
    maxss xmm2,[rel sig_neg]
    movss [rbx+r8*4],xmm2
    mov eax,[rsp+72]
    mov [rsp+76],eax
    mov eax,[rsp+68]
    mov [rsp+72],eax
    mov eax,[rsp+64]
    mov [rsp+68],eax
    mov eax,[rsp+60]
    mov [rsp+64],eax
    inc r8d
    jmp .stloop
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
