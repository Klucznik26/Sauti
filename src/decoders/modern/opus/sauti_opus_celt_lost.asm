; CELT packet-loss concealment glue (RFC 6716 §4.4). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_decode_lost_asm
extern sauti_opus_celt_prefilter_fold_asm
extern sauti_opus_celt_renorm_asm
extern sauti_opus_celt_synthesis_asm
extern sauti_opus_celt_plc_pitch_search_asm
extern sauti_opus_celt_autocorr_asm
extern sauti_opus_celt_lpc_asm
extern sauti_opus_celt_fir_asm
extern sauti_opus_celt_iir_asm
extern sauti_opus_eband5ms
extern sqrtf

NBANDS          equ 21
OVERLAP         equ 120
MAX_LM          equ 3
DECODE_BUFFER   equ 2048
MAX_PERIOD      equ 1024
CELT_LPC_ORDER  equ 24
MEM_STRIDE      equ 8672
LPC_STRIDE      equ 96

ST_CH           equ 28
ST_START        equ 32
ST_END          equ 36
ST_RNG          equ 40
ST_LOSS         equ 76
ST_SKIP         equ 80
ST_PITCH        equ 84
ST_PREFF        equ 88
ST_OLDE         equ 92
ST_BG           equ 596
ST_WINDOW       equ 764
ST_MEM          equ 1344
ST_LPC          equ 18688

SV_ST           equ 0
SV_N            equ 8
SV_LM           equ 12
SV_C            equ 16
SV_START        equ 20
SV_LOSS         equ 24
SV_END          equ 28
SV_EFFEND       equ 32
SV_SEED         equ 36
SV_PITCH        equ 40
SV_EXCLEN       equ 44
SV_FADE         equ 48
SV_DECAY        equ 52
SV_ATT          equ 56
SV_S1           equ 60
SV_S2           equ 64
SV_EXOFF        equ 68
SV_EXLEN        equ 72
SV_J            equ 76
SV_DM           equ 80
SV_OUT          equ 96
SV_X            equ 128
SV_EXCSTORE     equ 7808
SV_FIR          equ 12000
SV_AC           equ 16096
SV_LPCMEM       equ 16200
FRAME           equ 16512

section .rodata
align 16
one:     dd 1.0
half:    dd 0.5
one5:    dd 1.5
f08:     dd 0.8
f0001:   dd 1.0001
f008sq:  dd 0.000064
f02:     dd 0.2
f1:      dd 1.0

section .text

; rdi=dst rsi=src ecx=nfloats (dest < src or disjoint)
copy_fwd:
    test ecx,ecx
    jle .d
    xor eax,eax
.c:
    cmp eax,ecx
    jge .d
    mov edx,[rsi+rax*4]
    mov [rdi+rax*4],edx
    inc eax
    jmp .c
.d:
    ret

; rdi=dst ecx=nfloats
zero_n:
    xor eax,eax
    test ecx,ecx
    jle .d
.z:
    mov dword [rdi+rax*4],0
    inc eax
    cmp eax,ecx
    jl .z
.d:
    ret

; rdi=st esi=N edx=LM
sauti_opus_celt_decode_lost_asm:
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
    mov r13,rdi                     ; st
    mov [r12+SV_ST],rdi
    mov [r12+SV_N],esi
    mov [r12+SV_LM],edx
    mov eax,[r13+ST_CH]
    mov [r12+SV_C],eax
    mov eax,[r13+ST_START]
    mov [r12+SV_START],eax
    mov eax,[r13+ST_LOSS]
    mov [r12+SV_LOSS],eax
    mov eax,[r13+ST_END]
    mov [r12+SV_END],eax

    xor eax,eax
    mov [r12+SV_DM],rax
    mov [r12+SV_DM+8],rax
    mov [r12+SV_OUT],rax
    mov [r12+SV_OUT+8],rax
    xor ebx,ebx
.setdm:
    cmp ebx,[r12+SV_C]
    jge .setdmd
    mov eax,ebx
    imul eax,eax,MEM_STRIDE
    movsxd rax,eax
    add rax,r13
    add rax,ST_MEM
    mov [r12+SV_DM+rbx*8],rax
    mov ecx,[r12+SV_N]
    mov edx,DECODE_BUFFER
    sub edx,ecx
    movsxd rdx,edx
    shl rdx,2
    add rdx,rax
    mov [r12+SV_OUT+rbx*8],rdx
    inc ebx
    jmp .setdm
.setdmd:
    ; noise_based = loss>=40 || start!=0 || skip_plc
    cmp dword [r12+SV_LOSS],40
    jge .noise
    cmp dword [r12+SV_START],0
    jne .noise
    cmp dword [r13+ST_SKIP],0
    jne .noise
    jmp .pitch

.noise:
    xor ebx,ebx
.nshift:
    cmp ebx,[r12+SV_C]
    jge .nshiftd
    mov rdi,[r12+SV_DM+rbx*8]
    mov eax,[r12+SV_N]
    movsxd rsi,eax
    shl rsi,2
    add rsi,rdi
    mov ecx,DECODE_BUFFER
    sub ecx,eax
    add ecx,OVERLAP
    call copy_fwd
    inc ebx
    jmp .nshift
.nshiftd:
    cmp dword [r13+ST_PREFF],0
    je .nopre
    mov rdi,r13
    mov esi,[r12+SV_N]
    call sauti_opus_celt_prefilter_fold_asm wrt ..plt
.nopre:
    cmp dword [r12+SV_LOSS],0
    jne .d05
    movss xmm0,[rel one5]
    jmp .dgot
.d05:
    movss xmm0,[rel half]
.dgot:
    movss [r12+SV_DECAY],xmm0
    xor ebx,ebx                     ; c
.nbe:
    cmp ebx,[r12+SV_C]
    jge .nbed
    mov r14d,[r12+SV_START]         ; i
.nbei:
    cmp r14d,[r12+SV_END]
    jge .nbeid
    mov eax,ebx
    imul eax,eax,NBANDS
    add eax,r14d
    movsxd rax,eax
    lea r8,[r13+ST_OLDE]
    lea r9,[r13+ST_BG]
    movss xmm0,[r8+rax*4]
    subss xmm0,[r12+SV_DECAY]
    movss xmm1,[r9+rax*4]
    maxss xmm1,xmm0
    movss [r8+rax*4],xmm1
    inc r14d
    jmp .nbei
.nbeid:
    inc ebx
    jmp .nbe
.nbed:
    ; effEnd = max(start, min(end, 21))
    mov eax,[r12+SV_END]
    mov ecx,NBANDS
    cmp eax,ecx
    cmovg eax,ecx
    mov ecx,[r12+SV_START]
    cmp eax,ecx
    cmovl eax,ecx
    mov [r12+SV_EFFEND],eax
    mov eax,[r13+ST_RNG]
    mov [r12+SV_SEED],eax
    lea rdi,[r12+SV_X]
    mov eax,[r12+SV_C]
    imul eax,[r12+SV_N]
    mov ecx,eax
    call zero_n
    xor ebx,ebx
.nxc:
    cmp ebx,[r12+SV_C]
    jge .nxcd
    mov r14d,[r12+SV_START]
.nxi:
    cmp r14d,[r12+SV_EFFEND]
    jge .nxid
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rax,r14d
    movsx edx,word [r11+rax*2]
    mov ecx,[r12+SV_LM]
    shl edx,cl                      ; eband[i]<<LM
    mov eax,[r12+SV_N]
    imul eax,ebx
    add eax,edx                     ; boffs
    mov r15d,eax                    ; boffs
    movsxd rax,r14d
    movsx edx,word [r11+rax*2+2]
    movsx eax,word [r11+rax*2]
    sub edx,eax
    mov ecx,[r12+SV_LM]
    shl edx,cl                      ; blen
    mov r8d,edx
    xor r9d,r9d                     ; j
    mov eax,[r12+SV_SEED]
.nxj:
    cmp r9d,r8d
    jge .nxjd
    imul eax,eax,1664525
    add eax,1013904223
    mov ecx,eax
    sar ecx,20
    cvtsi2ss xmm0,ecx
    mov edx,r15d
    add edx,r9d
    movsxd rdx,edx
    movss [r12+SV_X+rdx*4],xmm0
    inc r9d
    jmp .nxj
.nxjd:
    mov [r12+SV_SEED],eax
    lea rdi,[r12+SV_X]
    mov eax,r15d
    movsxd rax,eax
    shl rax,2
    add rdi,rax
    mov esi,r8d
    movss xmm0,[rel one]
    call sauti_opus_celt_renorm_asm wrt ..plt
    inc r14d
    jmp .nxi
.nxid:
    inc ebx
    jmp .nxc
.nxcd:
    mov eax,[r12+SV_SEED]
    mov [r13+ST_RNG],eax
    mov rdi,r13
    lea rsi,[r12+SV_X]
    lea rdx,[r12+SV_OUT]
    lea rcx,[r13+ST_OLDE]
    mov r8d,[r12+SV_START]
    mov r9d,[r12+SV_EFFEND]
    sub rsp,48
    mov eax,[r12+SV_C]
    mov [rsp],rax
    mov [rsp+8],rax
    mov qword [rsp+16],0
    mov eax,[r12+SV_LM]
    mov [rsp+24],rax
    mov qword [rsp+32],0
    call sauti_opus_celt_synthesis_asm wrt ..plt
    add rsp,48
    mov dword [r13+ST_PREFF],0
    mov dword [r13+ST_SKIP],1
    jmp .dur

.pitch:
    mov dword [r12+SV_FADE],0x3f800000  ; 1.f
    cmp dword [r12+SV_LOSS],0
    jne .oldp
    lea rdi,[r12+SV_DM]
    mov esi,[r12+SV_C]
    call sauti_opus_celt_plc_pitch_search_asm wrt ..plt
    mov [r12+SV_PITCH],eax
    mov [r13+ST_PITCH],eax
    jmp .pgot
.oldp:
    mov eax,[r13+ST_PITCH]
    mov [r12+SV_PITCH],eax
    mov eax,[rel f08]
    mov [r12+SV_FADE],eax
.pgot:
    mov eax,[r12+SV_PITCH]
    add eax,eax
    mov ecx,MAX_PERIOD
    cmp eax,ecx
    cmovg eax,ecx
    mov [r12+SV_EXCLEN],eax
    xor ebx,ebx                     ; c
.pc:
    cmp ebx,[r12+SV_C]
    jge .pcd
    mov r14,[r12+SV_DM+rbx*8]       ; buf
    ; exc_store[i] = buf[DECODE_BUFFER-MAX_PERIOD-LPC+i]  i=0..MAX_PERIOD+LPC
    xor ecx,ecx
.excp:
    cmp ecx,MAX_PERIOD+CELT_LPC_ORDER
    jge .excpd
    mov eax,DECODE_BUFFER-MAX_PERIOD-CELT_LPC_ORDER
    add eax,ecx
    movsxd rax,eax
    mov edx,[r14+rax*4]
    mov [r12+SV_EXCSTORE+rcx*4],edx
    inc ecx
    jmp .excp
.excpd:
    cmp dword [r12+SV_LOSS],0
    jne .nolpc
    lea rdi,[r12+SV_EXCSTORE+CELT_LPC_ORDER*4]
    lea rsi,[r12+SV_AC]
    lea rdx,[r13+ST_WINDOW]
    mov ecx,OVERLAP
    mov r8d,CELT_LPC_ORDER
    mov r9d,MAX_PERIOD
    call sauti_opus_celt_autocorr_asm wrt ..plt
    movss xmm0,[r12+SV_AC]
    mulss xmm0,[rel f0001]
    movss [r12+SV_AC],xmm0
    mov r15d,1
.acd:
    cmp r15d,CELT_LPC_ORDER
    jg .acdd
    cvtsi2ss xmm1,r15d
    mulss xmm1,xmm1
    mulss xmm1,[rel f008sq]
    movss xmm0,[r12+SV_AC+r15*4]
    mulss xmm1,xmm0
    subss xmm0,xmm1
    movss [r12+SV_AC+r15*4],xmm0
    inc r15d
    jmp .acd
.acdd:
    lea rdi,[r13+ST_LPC]
    mov eax,ebx
    imul eax,eax,LPC_STRIDE
    movsxd rax,eax
    add rdi,rax
    lea rsi,[r12+SV_AC]
    mov edx,CELT_LPC_ORDER
    call sauti_opus_celt_lpc_asm wrt ..plt
.nolpc:
    ; fir(exc+MAX_PERIOD-exc_length, lpc, fir_tmp, exc_length, LPC)
    lea rdi,[r12+SV_EXCSTORE+CELT_LPC_ORDER*4]
    mov eax,MAX_PERIOD
    sub eax,[r12+SV_EXCLEN]
    movsxd rax,eax
    shl rax,2
    add rdi,rax
    lea rsi,[r13+ST_LPC]
    mov eax,ebx
    imul eax,eax,LPC_STRIDE
    movsxd rax,eax
    add rsi,rax
    lea rdx,[r12+SV_FIR]
    mov ecx,[r12+SV_EXCLEN]
    mov r8d,CELT_LPC_ORDER
    call sauti_opus_celt_fir_asm wrt ..plt
    lea rdi,[r12+SV_EXCSTORE+CELT_LPC_ORDER*4]
    mov eax,MAX_PERIOD
    sub eax,[r12+SV_EXCLEN]
    movsxd rax,eax
    shl rax,2
    add rdi,rax
    lea rsi,[r12+SV_FIR]
    mov ecx,[r12+SV_EXCLEN]
    call copy_fwd
    ; E1,E2
    movss xmm2,[rel one]            ; E1
    movss xmm3,[rel one]            ; E2
    mov eax,[r12+SV_EXCLEN]
    sar eax,1
    mov r15d,eax                    ; decay_length
    xor ecx,ecx
.e12:
    cmp ecx,r15d
    jge .e12d
    mov eax,MAX_PERIOD
    sub eax,r15d
    add eax,ecx
    movsxd rax,eax
    lea r8,[r12+SV_EXCSTORE+CELT_LPC_ORDER*4]
    movss xmm0,[r8+rax*4]
    mulss xmm0,xmm0
    addss xmm2,xmm0
    mov eax,MAX_PERIOD
    sub eax,r15d
    sub eax,r15d
    add eax,ecx
    movsxd rax,eax
    movss xmm0,[r8+rax*4]
    mulss xmm0,xmm0
    addss xmm3,xmm0
    inc ecx
    jmp .e12
.e12d:
    minss xmm2,xmm3
    divss xmm2,xmm3
    movss xmm0,xmm2
    call sqrtf wrt ..plt
    movss [r12+SV_DECAY],xmm0
    ; memmove(buf, buf+N, DECODE_BUFFER-N)
    mov rdi,r14
    mov eax,[r12+SV_N]
    movsxd rsi,eax
    shl rsi,2
    add rsi,r14
    mov ecx,DECODE_BUFFER
    sub ecx,eax
    call copy_fwd
    mov eax,MAX_PERIOD
    sub eax,[r12+SV_PITCH]
    mov [r12+SV_EXOFF],eax
    mov eax,[r12+SV_N]
    add eax,OVERLAP
    mov [r12+SV_EXLEN],eax
    movss xmm0,[r12+SV_FADE]
    mulss xmm0,[r12+SV_DECAY]
    movss [r12+SV_ATT],xmm0
    xorps xmm6,xmm6                 ; S1
    xor r15d,r15d                   ; i
    xor ecx,ecx                     ; j
.extrap:
    cmp r15d,[r12+SV_EXLEN]
    jge .extrapd
    cmp ecx,[r12+SV_PITCH]
    jl .jok
    sub ecx,[r12+SV_PITCH]
    movss xmm0,[r12+SV_ATT]
    mulss xmm0,[r12+SV_DECAY]
    movss [r12+SV_ATT],xmm0
.jok:
    lea r8,[r12+SV_EXCSTORE+CELT_LPC_ORDER*4]
    mov eax,[r12+SV_EXOFF]
    add eax,ecx
    movsxd rax,eax
    movss xmm0,[r8+rax*4]
    mulss xmm0,[r12+SV_ATT]
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    add eax,r15d
    movsxd rdx,eax
    movss [r14+rdx*4],xmm0
    mov eax,DECODE_BUFFER-MAX_PERIOD
    sub eax,[r12+SV_N]
    add eax,[r12+SV_EXOFF]
    add eax,ecx
    movsxd rax,eax
    movss xmm1,[r14+rax*4]
    mulss xmm1,xmm1
    addss xmm6,xmm1
    inc r15d
    inc ecx
    jmp .extrap
.extrapd:
    movss [r12+SV_S1],xmm6
    ; lpc_mem[i] = buf[DECODE_BUFFER-N-1-i]
    xor ecx,ecx
.lmem:
    cmp ecx,CELT_LPC_ORDER
    jge .lmemd
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    dec eax
    sub eax,ecx
    movsxd rax,eax
    mov edx,[r14+rax*4]
    mov [r12+SV_LPCMEM+rcx*4],edx
    inc ecx
    jmp .lmem
.lmemd:
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    movsxd rdi,eax
    shl rdi,2
    add rdi,r14
    lea rsi,[r13+ST_LPC]
    mov eax,ebx
    imul eax,eax,LPC_STRIDE
    movsxd rax,eax
    add rsi,rax
    mov rdx,rdi
    mov ecx,[r12+SV_EXLEN]
    mov r8d,CELT_LPC_ORDER
    lea r9,[r12+SV_LPCMEM]
    call sauti_opus_celt_iir_asm wrt ..plt
    xorps xmm6,xmm6                 ; S2
    xor ecx,ecx
.s2:
    cmp ecx,[r12+SV_EXLEN]
    jge .s2d
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    add eax,ecx
    movsxd rax,eax
    movss xmm0,[r14+rax*4]
    mulss xmm0,xmm0
    addss xmm6,xmm0
    inc ecx
    jmp .s2
.s2d:
    movss [r12+SV_S2],xmm6
    movss xmm0,[r12+SV_S1]
    movss xmm1,[r12+SV_S2]
    mulss xmm1,[rel f02]
    comiss xmm0,xmm1
    ja .chkscale                    ; S1 > 0.2*S2
    ; zero region
    xor ecx,ecx
.zreg:
    cmp ecx,[r12+SV_EXLEN]
    jge .pcn
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    add eax,ecx
    movsxd rax,eax
    mov dword [r14+rax*4],0
    inc ecx
    jmp .zreg
.chkscale:
    movss xmm0,[r12+SV_S1]
    comiss xmm0,[r12+SV_S2]
    jae .pcn                        ; S1 >= S2: leave
    ; ratio = sqrt((S1+1)/(S2+1))
    movss xmm0,[r12+SV_S1]
    addss xmm0,[rel one]
    movss xmm1,[r12+SV_S2]
    addss xmm1,[rel one]
    divss xmm0,xmm1
    call sqrtf wrt ..plt
    movss [r12+SV_ATT],xmm0         ; ratio
    xor ecx,ecx
.ov:
    cmp ecx,OVERLAP
    jge .ovd
    movss xmm0,[rel one]
    movss xmm1,[rel one]
    subss xmm1,[r12+SV_ATT]         ; 1-ratio
    lea r8,[r13+ST_WINDOW]
    mulss xmm1,[r8+rcx*4]
    subss xmm0,xmm1                 ; tmp_g
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    add eax,ecx
    movsxd rax,eax
    mulss xmm0,[r14+rax*4]
    movss [r14+rax*4],xmm0
    inc ecx
    jmp .ov
.ovd:
    mov ecx,OVERLAP
.rest:
    cmp ecx,[r12+SV_EXLEN]
    jge .pcn
    mov eax,DECODE_BUFFER
    sub eax,[r12+SV_N]
    add eax,ecx
    movsxd rax,eax
    movss xmm0,[r14+rax*4]
    mulss xmm0,[r12+SV_ATT]
    movss [r14+rax*4],xmm0
    inc ecx
    jmp .rest
.pcn:
    inc ebx
    jmp .pc
.pcd:
    mov dword [r13+ST_PREFF],1

.dur:
    mov ecx,[r12+SV_LM]
    mov eax,1
    shl eax,cl
    add eax,[r12+SV_LOSS]
    mov ecx,10000
    cmp eax,ecx
    cmovg eax,ecx
    mov [r13+ST_LOSS],eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
