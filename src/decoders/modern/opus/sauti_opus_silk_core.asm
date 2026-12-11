; SILK decode_core: excitation + LTP + LPC (RFC 6716 §4.2.4). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_decode_core_asm
extern sauti_opus_silk_lpc_analysis_filter_asm
extern sauti_silk_quant_offsets_q10

MAX_LPC_ORDER   equ 16
LTP_ORDER       equ 5
TYPE_VOICED     equ 2
QADJ            equ 1280            ; QUANT_LEVEL_ADJUST_Q10<<4
FIX_025_Q14     equ 4096

D_PREVGAIN      equ 0
D_EXC           equ 4
D_SLPCBUF       equ 1284
D_OUTBUF        equ 1348
D_LAGPREV       equ 2308
D_NBSUBFR       equ 2324
D_FRAMELEN      equ 2328
D_SUBFR         equ 2332
D_LTPMEM        equ 2336
D_LPCORDER      equ 2340
D_IX_SIGTYPE    equ 2637
D_IX_QOFF       equ 2638
D_IX_INTERP     equ 2639
D_IX_SEED       equ 2642
D_LOSSCNT       equ 4032
D_PREVSTYPE     equ 4036

CT_PITCHL       equ 0
CT_GAINS        equ 16
CT_PRED         equ 32
CT_LTP          equ 96
CT_LTPSCALE     equ 136

A12             equ 0
SLTP            equ 32
SLTPQ15         equ 672
RESQ14          equ 3232
SLPC            equ 3552
SV_D            equ 3936
SV_C            equ 3944
SV_XQ           equ 3952
SV_PULSES       equ 3960
SV_PEXC         equ 3968
SV_PXQ          equ 3976
SV_PRES         equ 3984
SV_B            equ 3992
SV_A            equ 4000
SV_LAG          equ 4008
SV_START        equ 4012
SV_SIDX         equ 4016
SV_INTERP       equ 4020
SV_STYPE        equ 4024
SV_GAIN10       equ 4028
SV_INV31        equ 4032
SV_ADJ          equ 4036
SV_RSEED        equ 4040
SV_OFF          equ 4044
SV_K            equ 4048
FRAME           equ 4112

section .text

; edi=x -> eax
clz32:
    test edi,edi
    jnz .nz
    mov eax,32
    ret
.nz:
    bsr eax,edi
    xor eax,31
    ret

; edi=a esi=b -> eax
add_sat32:
    mov eax,edi
    add eax,esi
    test eax,eax
    jns .nn
    mov ecx,edi
    or ecx,esi
    test ecx,ecx
    jns .ovmax
    ret
.nn:
    mov ecx,edi
    and ecx,esi
    test ecx,ecx
    js .ovmin
    ret
.ovmax:
    mov eax,0x7FFFFFFF
    ret
.ovmin:
    mov eax,0x80000000
    ret

; edi=a esi=s -> eax
lshift_sat32:
    mov ecx,esi
    mov eax,0x80000000
    sar eax,cl
    mov r8d,eax                     ; l1 = INT32_MIN>>s
    mov eax,0x7FFFFFFF
    sar eax,cl
    cmp edi,eax
    cmovg edi,eax
    cmp edi,r8d
    cmovl edi,r8d
    mov eax,edi
    shl eax,cl
    ret

; rdi=b32 esi=qres -> eax
inverse32_varq:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    mov ebx,edi
    mov r12d,esi
    mov edi,ebx
    test edi,edi
    jg .abs
    neg edi
.abs:
    call clz32
    dec eax
    mov r13d,eax                    ; b_headrm
    mov ecx,r13d
    mov eax,ebx
    shl eax,cl
    mov r8d,eax                     ; b_nrm
    mov ecx,eax
    sar ecx,16
    mov eax,0x1FFFFFFF
    cdq
    idiv ecx
    mov r9d,eax                     ; b_inv
    shl eax,16
    mov r10d,eax                    ; result
    movsxd rax,r8d
    movsx rcx,r9w
    imul rax,rcx
    sar rax,16
    mov ecx,0x20000000
    sub ecx,eax
    shl ecx,3                       ; err
    movsxd rax,ecx
    movsxd rdx,r9d
    imul rax,rdx
    sar rax,16
    add r10d,eax                    ; SMLAWW
    mov eax,61
    sub eax,r13d
    sub eax,r12d                    ; lshift
    cmp eax,0
    jle .sat
    cmp eax,32
    jge .zero
    mov ecx,eax
    mov eax,r10d
    sar eax,cl
    jmp .done
.zero:
    xor eax,eax
    jmp .done
.sat:
    mov edi,r10d
    mov esi,eax
    neg esi
    call lshift_sat32
.done:
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=a32 esi=b32 edx=qres -> eax
div32_varq:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,8
    mov ebx,edi
    mov r12d,esi
    mov r13d,edx
    mov edi,ebx
    test edi,edi
    jg .aabs
    neg edi
.aabs:
    call clz32
    dec eax
    mov r14d,eax                    ; a_headrm
    mov edi,r12d
    test edi,edi
    jg .babs
    neg edi
.babs:
    call clz32
    dec eax
    mov r15d,eax                    ; b_headrm
    mov ecx,r14d
    mov eax,ebx
    shl eax,cl
    mov ebx,eax                     ; a_nrm
    mov ecx,r15d
    mov eax,r12d
    shl eax,cl
    mov r12d,eax                    ; b_nrm
    mov ecx,eax
    sar ecx,16
    mov eax,0x1FFFFFFF
    cdq
    idiv ecx
    mov r8d,eax                     ; b_inv
    movsxd rax,ebx
    movsx rcx,r8w
    imul rax,rcx
    sar rax,16
    mov r9d,eax                     ; result
    mov eax,r12d
    imul r9d                        ; edx = SMMUL
    shl edx,3
    sub ebx,edx                     ; a_nrm
    movsxd rax,ebx
    movsx rcx,r8w
    imul rax,rcx
    sar rax,16
    add r9d,eax
    mov eax,29
    add eax,r14d
    sub eax,r15d
    sub eax,r13d
    cmp eax,0
    jl .sat
    cmp eax,32
    jge .zero
    mov ecx,eax
    mov eax,r9d
    sar eax,cl
    jmp .done
.zero:
    xor eax,eax
    jmp .done
.sat:
    mov edi,r9d
    mov esi,eax
    neg esi
    call lshift_sat32
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=c rdx=xq rcx=pulses
sauti_opus_silk_decode_core_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov [rsp+SV_D],rdi
    mov [rsp+SV_C],rsi
    mov [rsp+SV_XQ],rdx
    mov [rsp+SV_PULSES],rcx
    lea rax,[r12+D_EXC]
    mov [rsp+SV_PEXC],rax
    mov [rsp+SV_PXQ],rdx
    movsx eax,byte [r12+D_IX_SIGTYPE]
    sar eax,1
    movsx ecx,byte [r12+D_IX_QOFF]
    lea eax,[eax*2+ecx]
    movsxd rax,eax
    lea r11,[rel sauti_silk_quant_offsets_q10]
    movsx eax,word [r11+rax*2]
    mov [rsp+SV_OFF],eax
    movsx eax,byte [r12+D_IX_INTERP]
    cmp eax,4
    setl al
    movzx eax,al
    mov [rsp+SV_INTERP],eax
    movsx eax,byte [r12+D_IX_SEED]
    mov [rsp+SV_RSEED],eax
    xor ebx,ebx
.exc:
    cmp ebx,[r12+D_FRAMELEN]
    jge .excdone
    mov eax,[rsp+SV_RSEED]
    imul eax,eax,196314165
    add eax,907633515
    mov [rsp+SV_RSEED],eax
    mov rax,[rsp+SV_PULSES]
    movsx ecx,word [rax+rbx*2]
    shl ecx,14
    cmp ecx,0
    jg .excpos
    jl .excneg
    jmp .excz
.excpos:
    sub ecx,QADJ
    jmp .excz
.excneg:
    add ecx,QADJ
.excz:
    mov eax,[rsp+SV_OFF]
    shl eax,4
    add ecx,eax
    cmp dword [rsp+SV_RSEED],0
    jge .excnpos
    neg ecx
.excnpos:
    mov [r12+D_EXC+rbx*4],ecx
    mov rax,[rsp+SV_PULSES]
    movsx eax,word [rax+rbx*2]
    add [rsp+SV_RSEED],eax
    inc ebx
    jmp .exc
.excdone:
    lea rdi,[rsp+SLPC]
    lea rsi,[r12+D_SLPCBUF]
    mov ecx,16
    rep movsd
    mov eax,[r12+D_LTPMEM]
    mov [rsp+SV_SIDX],eax
    xor ebx,ebx
    mov [rsp+SV_K],ebx
.kloop:
    mov ebx,[rsp+SV_K]
    cmp ebx,[r12+D_NBSUBFR]
    jge .kdone
    lea rax,[rsp+RESQ14]
    mov [rsp+SV_PRES],rax
    mov eax,ebx
    sar eax,1
    movsxd rax,eax
    shl rax,5                       ; (k>>1)*32
    lea rax,[r13+CT_PRED+rax]
    mov [rsp+SV_A],rax
    lea rdi,[rsp+A12]
    mov rsi,rax
    mov ecx,[r12+D_LPCORDER]
    rep movsw
    movsxd rax,ebx
    imul rax,rax,10                 ; k*LTP_ORDER*sizeof(i16)
    lea rax,[r13+CT_LTP+rax]
    mov [rsp+SV_B],rax
    movsx eax,byte [r12+D_IX_SIGTYPE]
    mov [rsp+SV_STYPE],eax
    movsxd rax,ebx
    mov eax,[r13+CT_GAINS+rax*4]
    mov ecx,eax
    sar ecx,6
    mov [rsp+SV_GAIN10],ecx
    mov edi,eax
    mov esi,47
    mov r14d,eax                    ; gains_q16[k]
    call inverse32_varq
    mov [rsp+SV_INV31],eax
    cmp r14d,[r12+D_PREVGAIN]
    je .sameg
    mov edi,[r12+D_PREVGAIN]
    mov esi,r14d
    mov edx,16
    call div32_varq
    mov [rsp+SV_ADJ],eax
    xor ecx,ecx
.adjlp:
    cmp ecx,16
    jge .adjd
    movsxd rdx,ecx
    movsxd rax,dword [rsp+SV_ADJ]
    movsxd r8,dword [rsp+SLPC+rdx*4]
    imul rax,r8
    sar rax,16
    mov [rsp+SLPC+rdx*4],eax
    inc ecx
    jmp .adjlp
.adjd:
    jmp .setg
.sameg:
    mov dword [rsp+SV_ADJ],65536
.setg:
    mov [r12+D_PREVGAIN],r14d
    cmp dword [r12+D_LOSSCNT],0
    je .noloss
    cmp dword [r12+D_PREVSTYPE],TYPE_VOICED
    jne .noloss
    movsx eax,byte [r12+D_IX_SIGTYPE]
    cmp eax,TYPE_VOICED
    je .noloss
    mov ebx,[rsp+SV_K]
    cmp ebx,2
    jge .noloss
    mov rdi,[rsp+SV_B]
    xor eax,eax
    mov ecx,5
    rep stosw
    mov rdi,[rsp+SV_B]
    mov word [rdi+4],FIX_025_Q14
    mov dword [rsp+SV_STYPE],TYPE_VOICED
    mov eax,[r12+D_LAGPREV]
    movsxd rcx,ebx
    mov [r13+rcx*4],eax
.noloss:
    cmp dword [rsp+SV_STYPE],TYPE_VOICED
    jne .unvoiced
    mov ebx,[rsp+SV_K]
    movsxd rax,ebx
    mov eax,[r13+rax*4]
    mov [rsp+SV_LAG],eax
    test ebx,ebx
    jz .rewhiten
    cmp ebx,2
    jne .maybeadj
    cmp dword [rsp+SV_INTERP],0
    jne .rewhiten
.maybeadj:
    cmp dword [rsp+SV_ADJ],65536
    je .ltp
    xor ecx,ecx
.sculp:
    mov eax,[rsp+SV_LAG]
    add eax,2
    cmp ecx,eax
    jge .ltp
    mov eax,[rsp+SV_SIDX]
    sub eax,ecx
    dec eax
    movsxd rax,eax
    movsxd r8,dword [rsp+SV_ADJ]
    movsxd r9,dword [rsp+SLTPQ15+rax*4]
    imul r8,r9
    sar r8,16
    mov [rsp+SLTPQ15+rax*4],r8d
    inc ecx
    jmp .sculp
.rewhiten:
    mov eax,[r12+D_LTPMEM]
    sub eax,[rsp+SV_LAG]
    sub eax,[r12+D_LPCORDER]
    sub eax,2
    cmp eax,0
    jg .stok
    mov eax,1
.stok:
    mov [rsp+SV_START],eax
    cmp dword [rsp+SV_K],2
    jne .ncopy
    lea rdi,[r12+D_OUTBUF]
    mov eax,[r12+D_LTPMEM]
    movsxd rax,eax
    lea rdi,[rdi+rax*2]
    mov rsi,[rsp+SV_XQ]
    mov ecx,[r12+D_SUBFR]
    add ecx,ecx
    rep movsw
.ncopy:
    lea rdi,[rsp+SLTP]
    mov eax,[rsp+SV_START]
    movsxd rax,eax
    lea rdi,[rdi+rax*2]
    lea rsi,[r12+D_OUTBUF]
    mov eax,[rsp+SV_START]
    mov ecx,[rsp+SV_K]
    imul ecx,[r12+D_SUBFR]
    add eax,ecx
    movsxd rax,eax
    lea rsi,[rsi+rax*2]
    mov rdx,[rsp+SV_A]
    mov ecx,[r12+D_LTPMEM]
    sub ecx,[rsp+SV_START]
    mov r8d,[r12+D_LPCORDER]
    call sauti_opus_silk_lpc_analysis_filter_asm wrt ..plt
    cmp dword [rsp+SV_K],0
    jne .fillq
    mov edi,[rsp+SV_INV31]
    mov esi,[r13+CT_LTPSCALE]
    movsx esi,si
    movsxd rax,edi
    movsx rcx,si
    imul rax,rcx
    sar rax,16
    shl eax,2
    mov [rsp+SV_INV31],eax
.fillq:
    xor ecx,ecx
.filllp:
    mov eax,[rsp+SV_LAG]
    add eax,2
    cmp ecx,eax
    jge .ltp
    mov eax,[r12+D_LTPMEM]
    sub eax,ecx
    dec eax
    movsxd rax,eax
    movsx esi,word [rsp+SLTP+rax*2]
    movsxd r8,dword [rsp+SV_INV31]
    movsx r9,si
    imul r8,r9
    sar r8,16
    mov eax,[rsp+SV_SIDX]
    sub eax,ecx
    dec eax
    movsxd rax,eax
    mov [rsp+SLTPQ15+rax*4],r8d
    inc ecx
    jmp .filllp
.ltp:
    mov eax,[rsp+SV_SIDX]
    sub eax,[rsp+SV_LAG]
    add eax,2
    movsxd rax,eax
    lea r8,[rsp+SLTPQ15+rax*4]
    xor ebx,ebx
.ltplp:
    cmp ebx,[r12+D_SUBFR]
    jge .lpc
    mov r10d,2
    mov rax,[rsp+SV_B]
    movsxd rdx,dword [r8]
    movsx rcx,word [rax]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    movsxd rdx,dword [r8-4]
    movsx rcx,word [rax+2]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    movsxd rdx,dword [r8-8]
    movsx rcx,word [rax+4]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    movsxd rdx,dword [r8-12]
    movsx rcx,word [rax+6]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    movsxd rdx,dword [r8-16]
    movsx rcx,word [rax+8]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    add r8,4
    mov rax,[rsp+SV_PEXC]
    movsxd rcx,ebx
    mov edx,[rax+rcx*4]
    mov eax,r10d
    shl eax,1
    add edx,eax
    mov rax,[rsp+SV_PRES]
    mov [rax+rcx*4],edx
    shl edx,1
    mov eax,[rsp+SV_SIDX]
    movsxd rax,eax
    mov [rsp+SLTPQ15+rax*4],edx
    inc dword [rsp+SV_SIDX]
    inc ebx
    jmp .ltplp
.unvoiced:
    mov rax,[rsp+SV_PEXC]
    mov [rsp+SV_PRES],rax
.lpc:
    xor ebx,ebx
.lpclp:
    cmp ebx,[r12+D_SUBFR]
    jge .lpcdone
    mov r10d,[r12+D_LPCORDER]
    sar r10d,1
    xor r11d,r11d
.jlp:
    cmp r11d,[r12+D_LPCORDER]
    jge .jdone
    mov eax,MAX_LPC_ORDER
    add eax,ebx
    dec eax
    sub eax,r11d
    movsxd rax,eax
    mov edi,[rsp+SLPC+rax*4]
    movsx esi,word [rsp+A12+r11*2]
    movsxd rax,edi
    movsx rcx,si
    imul rax,rcx
    sar rax,16
    add r10d,eax
    inc r11d
    jmp .jlp
.jdone:
    mov edi,r10d
    mov esi,4
    call lshift_sat32
    mov r14d,eax
    mov rax,[rsp+SV_PRES]
    movsxd rcx,ebx
    mov edi,[rax+rcx*4]
    mov esi,r14d
    call add_sat32
    mov ecx,MAX_LPC_ORDER
    add ecx,ebx
    movsxd rcx,ecx
    mov [rsp+SLPC+rcx*4],eax
    movsxd rax,eax
    movsxd rdx,dword [rsp+SV_GAIN10]
    imul rax,rdx
    sar rax,16
    sar eax,7
    inc eax
    sar eax,1
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov rdx,[rsp+SV_PXQ]
    movsxd rcx,ebx
    mov [rdx+rcx*2],ax
    inc ebx
    jmp .lpclp
.lpcdone:
    lea rdi,[rsp+SLPC]
    mov eax,[r12+D_SUBFR]
    movsxd rax,eax
    lea rsi,[rdi+rax*4]
    mov ecx,16
    rep movsd
    mov eax,[r12+D_SUBFR]
    movsxd rax,eax
    shl rax,2
    add [rsp+SV_PEXC],rax
    shr rax,1
    add [rsp+SV_PXQ],rax
    inc dword [rsp+SV_K]
    jmp .kloop
.kdone:
    lea rdi,[r12+D_SLPCBUF]
    lea rsi,[rsp+SLPC]
    mov ecx,16
    rep movsd
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
