; CELT decoder state: reset, window, conceal, mdct_init, new, free.
; Matches sauti_opus_celt.c. Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_reset_asm
global sauti_opus_celt_window_asm
global sauti_opus_celt_conceal_asm
global sauti_opus_celt_new_asm
global sauti_opus_celt_free_asm
extern sauti_opus_mem_zalloc
extern sauti_opus_mem_free
extern sauti_opus_celt_decode_lost_asm
extern sauti_opus_celt_deemph_asm
extern sin
extern cos

NBANDS          equ 21
SHORT_MDCT      equ 120
OVERLAP         equ 120
MAX_LM          equ 3
DECODE_BUFFER   equ 2048
MEM_STRIDE      equ 8672
CELT_SIZE       equ 18880
MDCT_SIZE       equ 24
RESET_HEAD      equ 724
MEM_BYTES       equ 17344
LPC_BYTES       equ 192

ST_HAS_MEM      equ 24
ST_CH           equ 28
ST_RNG          equ 40
ST_PREEMPH      equ 68
ST_OLDL         equ 260
ST_OLDL2        equ 428
ST_WINDOW       equ 764
ST_MDCT         equ 1248
ST_MEM          equ 1344
ST_LPC          equ 18688

section .rodata
align 16
two_pi:  dq 6.28318530717958647692
pi_half: dq 1.57079632679489661923
eighth:  dq 0.125
dhalf:   dq 0.5
doverlap: dq 120.0
nm28:    dd -28.0

section .text

; rdi=st
sauti_opus_celt_reset_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    mov r12,rdi
    mov ebx,[r12+ST_CH]
    cld
    lea rdi,[r12+ST_RNG]
    xor eax,eax
    mov ecx,RESET_HEAD/4
    rep stosd
    lea rdi,[r12+ST_MEM]
    mov ecx,MEM_BYTES/8
    rep stosq
    lea rdi,[r12+ST_LPC]
    mov ecx,LPC_BYTES/8
    rep stosq
    mov eax,[rel nm28]
    xor ecx,ecx
.fill:
    cmp ecx,2*NBANDS
    jge .fd
    mov [r12+ST_OLDL+rcx*4],eax
    mov [r12+ST_OLDL2+rcx*4],eax
    inc ecx
    jmp .fill
.fd:
    mov [r12+ST_CH],ebx
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=st -> rax
sauti_opus_celt_window_asm:
    lea rax,[rdi+ST_WINDOW]
    ret

; rdi=st esi=LM rdx=pcm -> eax
sauti_opus_celt_conceal_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13d,esi
    mov r14,rdx
    cmp esi,0
    jl .fail
    cmp esi,MAX_LM
    jg .fail
    mov ecx,esi
    mov r15d,SHORT_MDCT
    shl r15d,cl
    mov rdi,r12
    mov esi,r15d
    mov edx,r13d
    call sauti_opus_celt_decode_lost_asm wrt ..plt
    xor ebx,ebx
.d:
    cmp ebx,[r12+ST_CH]
    jge .ok
    mov eax,ebx
    imul eax,eax,MEM_STRIDE
    movsxd rax,eax
    add rax,r12
    add rax,ST_MEM
    mov ecx,DECODE_BUFFER
    sub ecx,r15d
    movsxd rcx,ecx
    shl rcx,2
    add rax,rcx
    mov rdi,rax
    mov rsi,r14
    mov edx,r15d
    mov ecx,[r12+ST_CH]
    mov r8d,ebx
    lea r9,[r12+ST_PREEMPH]
    mov eax,ebx
    shl eax,2
    movsxd rax,eax
    add r9,rax
    call sauti_opus_celt_deemph_asm wrt ..plt
    inc ebx
    jmp .d
.ok:
    mov eax,1
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=st rsi=ms edx=n -> eax 0/1
mdct_init:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r15d,edx
    mov eax,edx
    shr eax,2
    mov [r13],eax
    mov r14d,eax
    xor rbx,rbx
    cmp dword [r12+ST_HAS_MEM],0
    je .am
    mov rbx,r12
.am:
    mov rdi,rbx
    mov esi,r15d
    add esi,r15d
    call sauti_opus_mem_zalloc wrt ..plt
    mov [r13+8],rax
    test rax,rax
    jz .fail
    mov rdi,rbx
    mov esi,r14d
    shl esi,3
    call sauti_opus_mem_zalloc wrt ..plt
    mov [r13+16],rax
    test rax,rax
    jz .fail
    mov eax,r15d
    shr eax,1
    mov [rsp+24],eax
    xor ebx,ebx
.trig:
    cmp ebx,[rsp+24]
    jge .trigd
    cvtsi2sd xmm0,ebx
    addsd xmm0,[rel eighth]
    mulsd xmm0,[rel two_pi]
    cvtsi2sd xmm1,r15d
    divsd xmm0,xmm1
    call cos wrt ..plt
    cvtsd2ss xmm0,xmm0
    mov rax,[r13+8]
    movss [rax+rbx*4],xmm0
    inc ebx
    jmp .trig
.trigd:
    xor ebx,ebx
.tw:
    cmp ebx,r14d
    jge .ok
    cvtsi2sd xmm0,ebx
    mulsd xmm0,[rel two_pi]
    cvtsi2sd xmm1,r14d
    divsd xmm0,xmm1
    xorpd xmm1,xmm1
    subsd xmm1,xmm0
    movsd [rsp],xmm1
    movapd xmm0,xmm1
    call cos wrt ..plt
    cvtsd2ss xmm0,xmm0
    mov rax,[r13+16]
    movss [rax+rbx*8],xmm0
    movsd xmm0,[rsp]
    call sin wrt ..plt
    cvtsd2ss xmm0,xmm0
    mov rax,[r13+16]
    movss [rax+rbx*8+4],xmm0
    inc ebx
    jmp .tw
.ok:
    mov eax,1
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; edi=channels rsi=mem -> rax
sauti_opus_celt_new_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    cmp edi,1
    jl .fail
    cmp edi,2
    jg .fail
    mov r12d,edi
    mov r14,rsi
    mov rdi,rsi
    mov esi,CELT_SIZE
    call sauti_opus_mem_zalloc wrt ..plt
    test rax,rax
    jz .fail
    mov r13,rax
    test r14,r14
    jz .nomem
    mov rax,[r14]
    mov [r13],rax
    mov rax,[r14+8]
    mov [r13+8],rax
    mov rax,[r14+16]
    mov [r13+16],rax
    mov dword [r13+ST_HAS_MEM],1
.nomem:
    mov [r13+ST_CH],r12d
    xor ebx,ebx
.win:
    cmp ebx,OVERLAP
    jge .wind
    cvtsi2sd xmm0,ebx
    addsd xmm0,[rel dhalf]
    mulsd xmm0,[rel pi_half]
    divsd xmm0,[rel doverlap]
    call sin wrt ..plt
    mulsd xmm0,xmm0
    mulsd xmm0,[rel pi_half]
    call sin wrt ..plt
    cvtsd2ss xmm0,xmm0
    movss [r13+ST_WINDOW+rbx*4],xmm0
    inc ebx
    jmp .win
.wind:
    xor ebx,ebx
.mdct:
    cmp ebx,MAX_LM+1
    jge .mdctd
    mov eax,1920
    mov ecx,ebx
    shr eax,cl
    mov rdi,r13
    mov ecx,ebx
    imul ecx,ecx,MDCT_SIZE
    movsxd rcx,ecx
    lea rsi,[r13+ST_MDCT]
    add rsi,rcx
    mov edx,eax
    call mdct_init
    test eax,eax
    jnz .mok
    mov rdi,r13
    call sauti_opus_celt_free_asm
    jmp .fail
.mok:
    inc ebx
    jmp .mdct
.mdctd:
    mov rdi,r13
    call sauti_opus_celt_reset_asm
    mov rax,r13
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=st
sauti_opus_celt_free_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    test rdi,rdi
    jz .leave
    mov r12,rdi
    xor r13,r13
    cmp dword [r12+ST_HAS_MEM],0
    je .am
    mov r13,r12
.am:
    xor ebx,ebx
.lp:
    cmp ebx,MAX_LM+1
    jge .lpd
    mov eax,ebx
    imul eax,eax,MDCT_SIZE
    movsxd rax,eax
    lea r14,[r12+ST_MDCT]
    mov rdi,r13
    mov rsi,[r14+rax+8]
    call sauti_opus_mem_free wrt ..plt
    mov eax,ebx
    imul eax,eax,MDCT_SIZE
    movsxd rax,eax
    lea r14,[r12+ST_MDCT]
    mov rdi,r13
    mov rsi,[r14+rax+16]
    call sauti_opus_mem_free wrt ..plt
    inc ebx
    jmp .lp
.lpd:
    mov rdi,r13
    mov rsi,r12
    call sauti_opus_mem_free wrt ..plt
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
