; CELT synthesis (denormalise + IMDCT loop + sat). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_synthesis_asm
global sauti_opus_celt_prefilter_fold_asm
extern sauti_opus_celt_denorm_asm
extern sauti_opus_celt_imdct_asm
extern sauti_opus_celt_comb_asm

NBANDS          equ 21
SHORT_MDCT      equ 120
OVERLAP         equ 120
MAX_LM          equ 3
DECODE_BUFFER   equ 2048
ST_CH           equ 28
ST_PERIOD       equ 44
ST_PERIOD_OLD   equ 48
ST_TAPSET       equ 52
ST_TAPSET_OLD   equ 56
ST_GAIN         equ 60
ST_GAIN_OLD     equ 64
ST_WINDOW       equ 764
ST_MDCT         equ 1248
ST_MEM          equ 1344
MDCT_SIZE       equ 24
MEM_STRIDE      equ 8672

SV_ST       equ 0
SV_X        equ 8
SV_OUT      equ 16
SV_OLDE     equ 24
SV_START    equ 32
SV_EFFEND   equ 36
SV_C        equ 40
SV_CC       equ 44
SV_TRANS    equ 48
SV_LM       equ 52
SV_SIL      equ 56
SV_M        equ 60
SV_N        equ 64
SV_B        equ 68
SV_NB       equ 72
SV_SHIFT    equ 76
SV_NN       equ 80
SV_FREQ     equ 96
SV_FREQ2    equ 3936
FRAME       equ 7808

section .rodata
align 16
half:    dd 0.5
sig_sat: dd 300000000.0
nsat:    dd -300000000.0

section .text

; rdi=st rsi=X rdx=out_syn rcx=oldBandE r8d=start r9d=effEnd
; [rbp+16]=C [rbp+24]=CC [rbp+32]=isTransient [rbp+40]=LM [rbp+48]=silence
sauti_opus_celt_synthesis_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME
    and rsp,-16
    mov r12,rsp

    mov [r12+SV_ST],rdi
    mov [r12+SV_X],rsi
    mov [r12+SV_OUT],rdx
    mov [r12+SV_OLDE],rcx
    mov [r12+SV_START],r8d
    mov [r12+SV_EFFEND],r9d
    mov eax,[rbp+16]
    mov [r12+SV_C],eax
    mov eax,[rbp+24]
    mov [r12+SV_CC],eax
    mov eax,[rbp+32]
    mov [r12+SV_TRANS],eax
    mov eax,[rbp+40]
    mov [r12+SV_LM],eax
    mov eax,[rbp+48]
    mov [r12+SV_SIL],eax

    mov ecx,[r12+SV_LM]
    mov eax,1
    shl eax,cl
    mov [r12+SV_M],eax
    imul eax,eax,SHORT_MDCT
    mov [r12+SV_N],eax              ; N = 120<<LM
    cmp dword [r12+SV_TRANS],0
    je .ntr
    mov eax,[r12+SV_M]
    mov [r12+SV_B],eax
    mov dword [r12+SV_NB],SHORT_MDCT
    mov dword [r12+SV_SHIFT],MAX_LM
    jmp .sh
.ntr:
    mov dword [r12+SV_B],1
    mov eax,[r12+SV_N]
    mov [r12+SV_NB],eax
    mov eax,MAX_LM
    sub eax,[r12+SV_LM]
    mov [r12+SV_SHIFT],eax
.sh:
    mov ecx,[r12+SV_SHIFT]
    mov eax,1920
    shr eax,cl
    mov [r12+SV_NN],eax

    mov eax,[r12+SV_CC]
    cmp eax,2
    jne .c1c2
    cmp dword [r12+SV_C],1
    jne .c1c2
    ; CC==2 && C==1
    call denorm0
    xor ebx,ebx
.m0:
    cmp ebx,[r12+SV_B]
    jge .m0d
    xor r13d,r13d                   ; ch=0
    call imdct_b
    inc ebx
    jmp .m0
.m0d:
    xor ebx,ebx
.m1:
    cmp ebx,[r12+SV_B]
    jge .sat
    mov r13d,1
    call imdct_b
    inc ebx
    jmp .m1

.c1c2:
    cmp dword [r12+SV_CC],1
    jne .gen
    cmp dword [r12+SV_C],2
    jne .gen
    call denorm0
    ; denorm X+N -> freq2, oldBandE+NBANDS
    mov rdi,[r12+SV_X]
    mov eax,[r12+SV_N]
    movsxd rax,eax
    shl rax,2
    add rdi,rax
    lea rsi,[r12+SV_FREQ2]
    mov rdx,[r12+SV_OLDE]
    add rdx,NBANDS*4
    call denorm_call
    ; freq[i] = 0.5*(freq[i]+freq2[i])
    xor ecx,ecx
    movss xmm2,[rel half]
.mix:
    cmp ecx,[r12+SV_N]
    jge .mixd
    movss xmm0,[r12+SV_FREQ+rcx*4]
    addss xmm0,[r12+SV_FREQ2+rcx*4]
    mulss xmm0,xmm2
    movss [r12+SV_FREQ+rcx*4],xmm0
    inc ecx
    jmp .mix
.mixd:
    xor ebx,ebx
.m2:
    cmp ebx,[r12+SV_B]
    jge .sat
    xor r13d,r13d
    call imdct_b
    inc ebx
    jmp .m2

.gen:
    xor r15d,r15d                   ; c
.gc:
    cmp r15d,[r12+SV_CC]
    jge .sat
    mov rdi,[r12+SV_X]
    mov eax,[r12+SV_N]
    imul eax,r15d
    movsxd rax,eax
    shl rax,2
    add rdi,rax
    lea rsi,[r12+SV_FREQ]
    mov rdx,[r12+SV_OLDE]
    mov eax,r15d
    imul eax,eax,NBANDS
    movsxd rax,eax
    shl rax,2
    add rdx,rax
    call denorm_call
    xor ebx,ebx
.gb:
    cmp ebx,[r12+SV_B]
    jge .gbn
    mov r13d,r15d
    call imdct_b
    inc ebx
    jmp .gb
.gbn:
    inc r15d
    jmp .gc

.sat:
    xor r15d,r15d
.sc:
    cmp r15d,[r12+SV_CC]
    jge .done
    mov rax,[r12+SV_OUT]
    mov r13,[rax+r15*8]
    xor ebx,ebx
    movss xmm2,[rel sig_sat]
    movss xmm3,[rel nsat]
.si:
    cmp ebx,[r12+SV_N]
    jge .sid
    movss xmm0,[r13+rbx*4]
    maxss xmm0,xmm3
    minss xmm0,xmm2
    movss [r13+rbx*4],xmm0
    inc ebx
    jmp .si
.sid:
    inc r15d
    jmp .sc

.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

denorm0:
    mov rdi,[r12+SV_X]
    lea rsi,[r12+SV_FREQ]
    mov rdx,[r12+SV_OLDE]
    ; fall through
denorm_call:
    ; rdi=X rsi=freq rdx=oldE already set
    sub rsp,16
    mov eax,[r12+SV_SIL]
    mov [rsp],rax
    mov ecx,[r12+SV_START]
    mov r8d,[r12+SV_EFFEND]
    mov r9d,[r12+SV_M]
    call sauti_opus_celt_denorm_asm wrt ..plt
    add rsp,16
    ret

; ebx=b, r13d=ch, uses freq, out_syn[ch]+NB*b
imdct_b:
    mov rdi,[r12+SV_ST]
    mov eax,[r12+SV_SHIFT]
    imul eax,eax,MDCT_SIZE
    add eax,ST_MDCT
    movsxd rax,eax
    add rdi,rax                     ; &st->mdct[shift]
    lea rdx,[r12+SV_FREQ]
    movsxd rax,ebx
    shl rax,2
    add rdx,rax                     ; &freq[b]
    mov rax,[r12+SV_OUT]
    mov rcx,[rax+r13*8]             ; out_syn[ch]
    mov eax,[r12+SV_NB]
    imul eax,ebx
    movsxd rax,eax
    shl rax,2
    add rcx,rax                     ; out_syn[ch]+NB*b
    mov r8,[r12+SV_ST]
    add r8,ST_WINDOW
    mov esi,[r12+SV_NN]
    mov r9d,OVERLAP
    sub rsp,16
    mov eax,[r12+SV_B]
    mov [rsp],rax                   ; stride
    call sauti_opus_celt_imdct_asm wrt ..plt
    add rsp,16
    ret

; rdi=st esi=N
sauti_opus_celt_prefilter_fold_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,520
    mov r12,rdi                     ; st
    mov r13d,esi                    ; N
    xor ebx,ebx                     ; c
.ch:
    cmp ebx,[r12+ST_CH]
    jae .done
    mov eax,ebx
    imul eax,eax,MEM_STRIDE
    movsxd r14,eax
    add r14,r12
    add r14,ST_MEM                  ; dm
    mov eax,DECODE_BUFFER
    sub eax,r13d
    movsxd r15,eax
    shl r15,2
    lea r15,[r14+r15]               ; x = dm+(DECODE_BUFFER-N)
    xorps xmm0,xmm0
    subss xmm0,[r12+ST_GAIN_OLD]
    xorps xmm1,xmm1
    subss xmm1,[r12+ST_GAIN]
    sub rsp,32
    mov eax,[r12+ST_TAPSET]
    mov [rsp],rax
    mov qword [rsp+8],0
    mov qword [rsp+16],0
    lea rdi,[rsp+32]                ; etmp
    mov rsi,r15
    mov edx,[r12+ST_PERIOD_OLD]
    mov ecx,[r12+ST_PERIOD]
    mov r8d,OVERLAP
    mov r9d,[r12+ST_TAPSET_OLD]
    call sauti_opus_celt_comb_asm wrt ..plt
    add rsp,32
    ; fold i=0..OVERLAP/2-1
    ; dm[DECODE_BUFFER-N+i] = window[i]*etmp[OVERLAP-1-i] + window[OVERLAP-1-i]*etmp[i]
    xor ecx,ecx
.fold:
    cmp ecx,OVERLAP/2
    jge .fn
    mov eax,DECODE_BUFFER
    sub eax,r13d
    add eax,ecx
    movsxd rax,eax
    lea r8,[r14+rax*4]              ; &dm[DECODE_BUFFER-N+i]
    mov r9,r12
    add r9,ST_WINDOW
    movss xmm0,[r9+rcx*4]           ; window[i]
    mov eax,OVERLAP-1
    sub eax,ecx
    movsxd rdx,eax
    mulss xmm0,[rsp+rdx*4]          ; *etmp[OVERLAP-1-i]
    movss xmm1,[r9+rdx*4]           ; window[OVERLAP-1-i]
    mulss xmm1,[rsp+rcx*4]          ; *etmp[i]
    addss xmm0,xmm1
    movss [r8],xmm0
    inc ecx
    jmp .fold
.fn:
    inc ebx
    jmp .ch
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
