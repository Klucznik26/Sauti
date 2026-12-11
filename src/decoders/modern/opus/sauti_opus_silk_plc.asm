; SILK PLC + CNG (RFC 6716 §4.2.8). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_plc_reset_asm
global sauti_opus_silk_plc_asm
global sauti_opus_silk_plc_glue_frames_asm
global sauti_opus_silk_cng_reset_asm
global sauti_opus_silk_cng_asm
extern sauti_opus_silk_sum_sqr_shift_asm
extern sauti_opus_silk_bwexpander_asm
extern sauti_opus_silk_lpc_analysis_filter_asm
extern sauti_opus_silk_lpc_inverse_pred_gain_asm
extern sauti_opus_silk_nlsf2a_asm

MAX_LPC_ORDER   equ 16
LTP_ORDER       equ 5
TYPE_VOICED     equ 2
TYPE_NO_VOICE   equ 0
PLC_BWE_COEF    equ 64881
V_PITCH_MIN     equ 11469
V_PITCH_MAX     equ 15565
MAX_PITCH_MS    equ 18
RAND_BUF_MASK   equ 127
PITCH_DRIFT     equ 655
CNG_MASK_MAX    equ 255
CNG_GAIN_SMTH   equ 4634
CNG_GAIN_THR    equ 46396
CNG_NLSF_SMTH   equ 16348
CNG_SEED0       equ 3176576
INV_HIGH        equ 0x08000000          ; 1<<30 >> 3
INV_LOW         equ 0x00400000          ; 1<<30 >> 8

D_EXC           equ 4
D_SLPCBUF       equ 1284
D_OUTBUF        equ 1348
D_FSKHZ         equ 2316
D_NBSUBFR       equ 2324
D_FRAMELEN      equ 2328
D_SUBFR         equ 2332
D_LTPMEM        equ 2336
D_LPCORDER      equ 2340
D_PREVNLSF      equ 2344
D_FIRST         equ 2376
D_IX_SIGTYPE    equ 2637
D_CNG           equ 2644
D_LOSSCNT       equ 4032
D_PREVSTYPE     equ 4036
D_PLC           equ 4040

P_PITCH         equ 0
P_LTP           equ 4
P_LPC           equ 14
P_LASTLOST      equ 48
P_SEED          equ 52
P_RSCALE        equ 56
P_CONC          equ 60
P_CSHIFT        equ 64
P_LTPSC         equ 68
P_GAIN          equ 72
P_FS            equ 80
P_NB            equ 84
P_SUB           equ 88

C_EXC           equ 0
C_NLSF          equ 1280
C_SYNTH         equ 1312
C_GAIN          equ 1376
C_SEED          equ 1380
C_FS            equ 1384

CT_PITCHL       equ 0
CT_GAINS        equ 16
CT_PRED         equ 32
CT_LTP          equ 96
CT_LTPSCALE     equ 136

; conceal stack
SLTPQ14         equ 0                   ; 640 i32
SLTP            equ 2560                ; 320 i16
A12             equ 3200                ; 16 i16
EXCBUF          equ 3232                ; 160 i16
PG10            equ 3552
SV_D            equ 3560
SV_C            equ 3568
SV_FRAME        equ 3576
SV_B            equ 3584
SV_RPTR         equ 3592
SV_E1           equ 3600
SV_SH1          equ 3604
SV_E2           equ 3608
SV_SH2          equ 3612
SV_RSEED        equ 3616
SV_HARM         equ 3620
SV_RGAIN        equ 3624
SV_INV          equ 3628
SV_LAG          equ 3632
SV_IDX          equ 3636
SV_BIDX         equ 3640
SV_RSC          equ 3644
SV_SLPC         equ 3648
FRAME_CON       equ 3712

; cng stack
CNGSIG          equ 0                   ; 336 i32
CNG_A12         equ 1344
CNG_D           equ 1376
CNG_C           equ 1384
CNG_FRAME       equ 1392
CNG_LEN         equ 1400
CNG_G10         equ 1404
CNG_SEED        equ 1408
CNG_MASK        equ 1412
FRAME_CNG       equ 1472

section .rodata
harm_att_q15:
    dw 32440, 31130
rand_att_v_q15:
    dw 31130, 26214
rand_att_uv_q15:
    dw 32440, 29491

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

; edi=a esi=s -> eax  (clobbers r8)
lshift_sat32:
    mov ecx,esi
    mov eax,0x80000000
    sar eax,cl
    mov r8d,eax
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
    mov r13d,eax
    mov ecx,r13d
    mov eax,ebx
    shl eax,cl
    mov r8d,eax
    mov ecx,eax
    sar ecx,16
    mov eax,0x1FFFFFFF
    cdq
    idiv ecx
    mov r9d,eax
    shl eax,16
    mov r10d,eax
    movsxd rax,r8d
    movsx rcx,r9w
    imul rax,rcx
    sar rax,16
    mov ecx,0x20000000
    sub ecx,eax
    shl ecx,3
    movsxd rax,ecx
    movsxd rdx,r9d
    imul rax,rdx
    sar rax,16
    add r10d,eax
    mov eax,61
    sub eax,r13d
    sub eax,r12d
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

; edi=x -> eax  (no nested calls)
sqrt_approx:
    test edi,edi
    jle .zero
    bsr eax,edi
    xor eax,31                      ; lz
    mov ecx,24
    sub ecx,eax                     ; rot = 24-lz
    mov edx,edi
    test ecx,ecx
    jz .gotfrac
    js .rol
    ror edx,cl
    jmp .gotfrac
.rol:
    neg ecx
    rol edx,cl
.gotfrac:
    and edx,0x7F                    ; frac
    mov r8d,eax                     ; lz
    test eax,1
    mov eax,46214
    mov r9d,32768
    cmovnz eax,r9d
    mov ecx,r8d
    shr ecx,1
    sar eax,cl                      ; y
    movsx ecx,dx
    imul ecx,ecx,213                ; SMULBB(213,frac)
    movsx ecx,cx
    movsxd r9,eax
    imul r9,rcx
    sar r9,16
    add eax,r9d
    ret
.zero:
    xor eax,eax
    ret

; rdi=d
sauti_opus_silk_plc_reset_asm:
    mov eax,[rdi+D_FRAMELEN]
    shl eax,7
    mov [rdi+D_PLC+P_PITCH],eax
    mov eax,65536
    mov [rdi+D_PLC+P_GAIN],eax
    mov [rdi+D_PLC+P_GAIN+4],eax
    mov dword [rdi+D_PLC+P_SUB],20
    mov dword [rdi+D_PLC+P_NB],2
    ret

; rdi=d
sauti_opus_silk_cng_reset_asm:
    mov ecx,[rdi+D_LPCORDER]
    inc ecx
    mov eax,32767
    cdq
    idiv ecx
    mov r8d,eax                     ; step
    xor eax,eax                     ; acc
    xor ecx,ecx
.lp:
    cmp ecx,[rdi+D_LPCORDER]
    jge .done
    add eax,r8d
    mov [rdi+D_CNG+C_NLSF+rcx*2],ax
    inc ecx
    jmp .lp
.done:
    mov dword [rdi+D_CNG+C_GAIN],0
    mov dword [rdi+D_CNG+C_SEED],CNG_SEED0
    ret

; rdi=d rsi=c
plc_update:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    cld
    mov r12,rdi
    mov r13,rsi
    movsx eax,byte [r12+D_IX_SIGTYPE]
    mov [r12+D_PREVSTYPE],eax
    cmp eax,TYPE_VOICED
    jne .unvoiced
    xor r15d,r15d                   ; ltp_gain
    xor ebx,ebx                     ; j
.jloop:
    mov eax,ebx
    imul eax,[r12+D_SUBFR]
    mov ecx,[r12+D_NBSUBFR]
    dec ecx
    movsxd rcx,ecx
    mov edx,[r13+rcx*4]
    cmp eax,edx
    jge .jdone
    cmp ebx,[r12+D_NBSUBFR]
    je .jdone
    xor r8d,r8d                     ; tmp_gain
    xor r9d,r9d                     ; i
.i:
    mov eax,[r12+D_NBSUBFR]
    dec eax
    sub eax,ebx
    imul eax,eax,5
    add eax,r9d
    movsxd rax,eax
    movsx edx,word [r13+CT_LTP+rax*2]
    add r8d,edx
    inc r9d
    cmp r9d,5
    jl .i
    cmp r8d,r15d
    jle .nextj
    mov r15d,r8d
    mov eax,[r12+D_NBSUBFR]
    dec eax
    sub eax,ebx
    imul eax,eax,5
    movsxd rax,eax
    lea rsi,[r13+CT_LTP+rax*2]
    lea rdi,[r12+D_PLC+P_LTP]
    mov ecx,5
    rep movsw
    mov eax,[r12+D_NBSUBFR]
    dec eax
    sub eax,ebx
    movsxd rax,eax
    mov eax,[r13+rax*4]
    shl eax,8
    mov [r12+D_PLC+P_PITCH],eax
.nextj:
    inc ebx
    jmp .jloop
.jdone:
    lea rdi,[r12+D_PLC+P_LTP]
    xor eax,eax
    mov ecx,5
    rep stosw
    mov [r12+D_PLC+P_LTP+4],r15w
    cmp r15d,V_PITCH_MIN
    jl .minscale
    cmp r15d,V_PITCH_MAX
    jg .maxscale
    jmp .afterscale
.minscale:
    mov eax,V_PITCH_MIN
    shl eax,10
    mov ecx,r15d
    cmp ecx,1
    jg .mindiv
    mov ecx,1
.mindiv:
    cdq
    idiv ecx
    xor ebx,ebx
.minlp:
    movsx edx,word [r12+D_PLC+P_LTP+rbx*2]
    movsx ecx,ax
    imul edx,ecx
    sar edx,10
    mov [r12+D_PLC+P_LTP+rbx*2],dx
    inc ebx
    cmp ebx,5
    jl .minlp
    jmp .afterscale
.maxscale:
    mov eax,V_PITCH_MAX
    shl eax,14
    mov ecx,r15d
    cmp ecx,1
    jg .maxdiv
    mov ecx,1
.maxdiv:
    cdq
    idiv ecx
    xor ebx,ebx
.maxlp:
    movsx edx,word [r12+D_PLC+P_LTP+rbx*2]
    movsx ecx,ax
    imul edx,ecx
    sar edx,14
    mov [r12+D_PLC+P_LTP+rbx*2],dx
    inc ebx
    cmp ebx,5
    jl .maxlp
    jmp .afterscale
.unvoiced:
    mov eax,[r12+D_FSKHZ]
    movsx eax,ax
    imul eax,eax,18
    shl eax,8
    mov [r12+D_PLC+P_PITCH],eax
    lea rdi,[r12+D_PLC+P_LTP]
    xor eax,eax
    mov ecx,5
    rep stosw
.afterscale:
    mov ecx,[r12+D_LPCORDER]
    lea rsi,[r13+CT_PRED+32]
    lea rdi,[r12+D_PLC+P_LPC]
    rep movsw
    mov eax,[r13+CT_LTPSCALE]
    mov [r12+D_PLC+P_LTPSC],ax
    mov eax,[r12+D_NBSUBFR]
    sub eax,2
    movsxd rax,eax
    lea rsi,[r13+CT_GAINS+rax*4]
    lea rdi,[r12+D_PLC+P_GAIN]
    mov ecx,2
    rep movsd
    mov eax,[r12+D_SUBFR]
    mov [r12+D_PLC+P_SUB],eax
    mov eax,[r12+D_NBSUBFR]
    mov [r12+D_PLC+P_NB],eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=c rdx=frame
plc_conceal:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_CON
    and rsp,-16
    cld
    mov r12,rdi
    mov r13,rsi
    mov [rsp+SV_D],rdi
    mov [rsp+SV_C],rsi
    mov [rsp+SV_FRAME],rdx
    lea rax,[r12+D_PLC+P_LTP]
    mov [rsp+SV_B],rax
    mov eax,[r12+D_PLC+P_GAIN]
    sar eax,6
    mov [rsp+PG10],eax
    mov eax,[r12+D_PLC+P_GAIN+4]
    sar eax,6
    mov [rsp+PG10+4],eax
    cmp dword [r12+D_FIRST],0
    je .nofirst
    lea rdi,[r12+D_PLC+P_LPC]
    xor eax,eax
    mov ecx,16
    rep stosw
.nofirst:
    xor ebx,ebx                     ; k
.exck:
    cmp ebx,2
    jge .excdone
    xor r15d,r15d                   ; i
.exci:
    cmp r15d,[r12+D_SUBFR]
    jge .exckn
    mov eax,ebx
    add eax,[r12+D_NBSUBFR]
    sub eax,2
    imul eax,[r12+D_SUBFR]
    add eax,r15d
    movsxd rax,eax
    movsxd r8,dword [r12+D_EXC+rax*4]
    movsxd r9,dword [rsp+PG10+rbx*4]
    imul r8,r9
    sar r8,16
    sar r8,8
    mov eax,r8d
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov ecx,ebx
    imul ecx,[r12+D_SUBFR]
    add ecx,r15d
    movsxd rcx,ecx
    mov [rsp+EXCBUF+rcx*2],ax
    inc r15d
    jmp .exci
.exckn:
    inc ebx
    jmp .exck
.excdone:
    lea rdi,[rsp+SV_E1]
    lea rsi,[rsp+SV_SH1]
    lea rdx,[rsp+EXCBUF]
    mov ecx,[r12+D_SUBFR]
    call sauti_opus_silk_sum_sqr_shift_asm wrt ..plt
    lea rdi,[rsp+SV_E2]
    lea rsi,[rsp+SV_SH2]
    mov eax,[r12+D_SUBFR]
    movsxd rax,eax
    lea rdx,[rsp+EXCBUF+rax*2]
    mov ecx,[r12+D_SUBFR]
    call sauti_opus_silk_sum_sqr_shift_asm wrt ..plt
    mov eax,[rsp+SV_E1]
    mov ecx,[rsp+SV_SH2]
    sar eax,cl
    mov edx,[rsp+SV_E2]
    mov ecx,[rsp+SV_SH1]
    sar edx,cl
    cmp eax,edx
    jge .e2win
    mov eax,[r12+D_PLC+P_NB]
    dec eax
    imul eax,[r12+D_PLC+P_SUB]
    sub eax,128
    jmp .rptr
.e2win:
    mov eax,[r12+D_PLC+P_NB]
    imul eax,[r12+D_PLC+P_SUB]
    sub eax,128
.rptr:
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx
    movsxd rax,eax
    lea rax,[r12+D_EXC+rax*4]
    mov [rsp+SV_RPTR],rax
    movsx eax,word [r12+D_PLC+P_RSCALE]
    mov [rsp+SV_RSC],eax
    mov eax,[r12+D_LOSSCNT]
    cmp eax,1
    mov edx,1
    cmovg eax,edx
    movsxd rax,eax
    lea r11,[rel harm_att_q15]
    movsx eax,word [r11+rax*2]
    mov [rsp+SV_HARM],eax
    mov eax,[r12+D_PREVSTYPE]
    cmp eax,TYPE_VOICED
    jne .uvatt
    lea r11,[rel rand_att_v_q15]
    jmp .att
.uvatt:
    lea r11,[rel rand_att_uv_q15]
.att:
    mov eax,[r12+D_LOSSCNT]
    cmp eax,1
    mov edx,1
    cmovg eax,edx
    movsxd rax,eax
    movsx eax,word [r11+rax*2]
    mov [rsp+SV_RGAIN],eax
    lea rdi,[r12+D_PLC+P_LPC]
    mov esi,[r12+D_LPCORDER]
    mov edx,PLC_BWE_COEF
    call sauti_opus_silk_bwexpander_asm wrt ..plt
    mov ecx,[r12+D_LPCORDER]
    lea rsi,[r12+D_PLC+P_LPC]
    lea rdi,[rsp+A12]
    rep movsw
    cmp dword [r12+D_LOSSCNT],0
    jne .noloss0
    mov dword [rsp+SV_RSC],16384
    cmp dword [r12+D_PREVSTYPE],TYPE_VOICED
    jne .uv0
    xor ebx,ebx
.subb:
    mov rax,[rsp+SV_B]
    movsx edx,word [rax+rbx*2]
    mov eax,[rsp+SV_RSC]
    sub eax,edx
    movsx eax,ax
    mov [rsp+SV_RSC],eax
    inc ebx
    cmp ebx,5
    jl .subb
    mov eax,[rsp+SV_RSC]
    movsx eax,ax
    mov edx,3277
    cmp eax,edx
    cmovl eax,edx
    movsx edx,word [r12+D_PLC+P_LTPSC]
    movsx eax,ax
    imul eax,edx
    sar eax,14
    movsx eax,ax
    mov [rsp+SV_RSC],eax
    jmp .noloss0
.uv0:
    lea rdi,[r12+D_PLC+P_LPC]
    mov esi,[r12+D_LPCORDER]
    call sauti_opus_silk_lpc_inverse_pred_gain_asm wrt ..plt
    mov edx,INV_HIGH
    cmp eax,edx
    cmovg eax,edx
    mov edx,INV_LOW
    cmp eax,edx
    cmovl eax,edx
    shl eax,3
    movsxd r8,eax
    movsx rcx,word [rsp+SV_RGAIN]
    imul r8,rcx
    sar r8,16
    sar r8,14
    mov [rsp+SV_RGAIN],r8d
.noloss0:
    mov eax,[r12+D_PLC+P_SEED]
    mov [rsp+SV_RSEED],eax
    mov eax,[r12+D_PLC+P_PITCH]
    sar eax,7
    inc eax
    sar eax,1
    mov [rsp+SV_LAG],eax
    mov eax,[r12+D_LTPMEM]
    mov [rsp+SV_BIDX],eax
    sub eax,[rsp+SV_LAG]
    sub eax,[r12+D_LPCORDER]
    sub eax,2
    cmp eax,0
    jg .idxok
    mov eax,1
.idxok:
    mov [rsp+SV_IDX],eax
    movsxd rax,eax
    lea rdi,[rsp+SLTP+rax*2]
    lea rsi,[r12+D_OUTBUF+rax*2]
    lea rdx,[rsp+A12]
    mov ecx,[r12+D_LTPMEM]
    sub ecx,[rsp+SV_IDX]
    mov r8d,[r12+D_LPCORDER]
    call sauti_opus_silk_lpc_analysis_filter_asm wrt ..plt
    mov edi,[r12+D_PLC+P_GAIN+4]
    mov esi,46
    call inverse32_varq
    mov edx,0x3FFFFFFF
    cmp eax,edx
    cmovg eax,edx
    mov [rsp+SV_INV],eax
    mov ebx,[rsp+SV_IDX]
    add ebx,[r12+D_LPCORDER]
.invlp:
    cmp ebx,[r12+D_LTPMEM]
    jge .invdone
    movsxd rax,ebx
    movsx esi,word [rsp+SLTP+rax*2]
    movsxd r8,dword [rsp+SV_INV]
    movsx r9,si
    imul r8,r9
    sar r8,16
    mov [rsp+SLTPQ14+rax*4],r8d
    inc ebx
    jmp .invlp
.invdone:
    xor r15d,r15d                   ; k
.kloop:
    cmp r15d,[r12+D_NBSUBFR]
    jge .kdone
    mov eax,[rsp+SV_BIDX]
    sub eax,[rsp+SV_LAG]
    add eax,2
    movsxd rax,eax
    lea r8,[rsp+SLTPQ14+rax*4]
    xor ebx,ebx                     ; i
.ilp:
    cmp ebx,[r12+D_SUBFR]
    jge .idone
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
    mov eax,[rsp+SV_RSEED]
    imul eax,eax,196314165
    add eax,907633515
    mov [rsp+SV_RSEED],eax
    mov ecx,eax
    sar ecx,25
    and ecx,RAND_BUF_MASK
    movsxd rcx,ecx
    mov rax,[rsp+SV_RPTR]
    movsxd rdx,dword [rax+rcx*4]
    movsx rcx,word [rsp+SV_RSC]
    imul rdx,rcx
    sar rdx,16
    add r10d,edx
    shl r10d,2
    mov eax,[rsp+SV_BIDX]
    movsxd rax,eax
    mov [rsp+SLTPQ14+rax*4],r10d
    inc dword [rsp+SV_BIDX]
    inc ebx
    jmp .ilp
.idone:
    xor ebx,ebx
.batt:
    mov rax,[rsp+SV_B]
    movsx edx,word [rax+rbx*2]
    movsx ecx,word [rsp+SV_HARM]
    imul edx,ecx
    sar edx,15
    mov [rax+rbx*2],dx
    inc ebx
    cmp ebx,5
    jl .batt
    movsx eax,word [rsp+SV_RSC]
    movsx ecx,word [rsp+SV_RGAIN]
    imul eax,ecx
    sar eax,15
    movsx eax,ax
    mov [rsp+SV_RSC],eax
    mov eax,[r12+D_PLC+P_PITCH]
    mov ecx,PITCH_DRIFT
    movsxd r8,eax
    movsx rcx,cx
    imul r8,rcx
    sar r8,16
    add eax,r8d
    mov edx,[r12+D_FSKHZ]
    movsx edx,dx
    imul edx,edx,MAX_PITCH_MS
    shl edx,8
    cmp eax,edx
    cmovg eax,edx
    mov [r12+D_PLC+P_PITCH],eax
    sar eax,7
    inc eax
    sar eax,1
    mov [rsp+SV_LAG],eax
    inc r15d
    jmp .kloop
.kdone:
    mov eax,[r12+D_LTPMEM]
    sub eax,MAX_LPC_ORDER
    movsxd rax,eax
    lea rdi,[rsp+SLTPQ14+rax*4]
    mov [rsp+SV_SLPC],rdi
    lea rsi,[r12+D_SLPCBUF]
    mov ecx,16
    rep movsd
    xor ebx,ebx                     ; i
.lpclp:
    cmp ebx,[r12+D_FRAMELEN]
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
    mov rdx,[rsp+SV_SLPC]
    mov edi,[rdx+rax*4]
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
    mov rdx,[rsp+SV_SLPC]
    mov eax,MAX_LPC_ORDER
    add eax,ebx
    movsxd rax,eax
    mov edi,[rdx+rax*4]
    mov esi,r14d
    call add_sat32
    mov rdx,[rsp+SV_SLPC]
    mov ecx,MAX_LPC_ORDER
    add ecx,ebx
    movsxd rcx,ecx
    mov [rdx+rcx*4],eax
    movsxd rax,eax
    movsxd r8,dword [rsp+PG10+4]
    imul rax,r8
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
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov rdx,[rsp+SV_FRAME]
    movsxd rcx,ebx
    mov [rdx+rcx*2],ax
    inc ebx
    jmp .lpclp
.lpcdone:
    mov rax,[rsp+SV_SLPC]
    mov ecx,[r12+D_FRAMELEN]
    movsxd rcx,ecx
    lea rsi,[rax+rcx*4]
    lea rdi,[r12+D_SLPCBUF]
    mov ecx,16
    rep movsd
    mov eax,[rsp+SV_RSEED]
    mov [r12+D_PLC+P_SEED],eax
    mov eax,[rsp+SV_RSC]
    mov [r12+D_PLC+P_RSCALE],ax
    mov eax,[rsp+SV_LAG]
    xor ebx,ebx
.pit:
    mov [r13+rbx*4],eax
    inc ebx
    cmp ebx,4
    jl .pit
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=c rdx=frame ecx=lost
sauti_opus_silk_plc_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,8
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15d,ecx
    mov eax,[r12+D_FSKHZ]
    cmp eax,[r12+D_PLC+P_FS]
    je .fsok
    mov rdi,r12
    call sauti_opus_silk_plc_reset_asm
    mov eax,[r12+D_FSKHZ]
    mov [r12+D_PLC+P_FS],eax
.fsok:
    test r15d,r15d
    jz .upd
    mov rdi,r12
    mov rsi,r13
    mov rdx,r14
    call plc_conceal
    inc dword [r12+D_LOSSCNT]
    jmp .done
.upd:
    mov rdi,r12
    mov rsi,r13
    call plc_update
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=frame edx=length
sauti_opus_silk_plc_glue_frames_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,48
    mov r12,rdi
    mov r13,rsi
    mov r14d,edx
    cmp dword [r12+D_LOSSCNT],0
    je .nolos
    lea rdi,[r12+D_PLC+P_CONC]
    lea rsi,[r12+D_PLC+P_CSHIFT]
    mov rdx,r13
    mov ecx,r14d
    call sauti_opus_silk_sum_sqr_shift_asm wrt ..plt
    mov dword [r12+D_PLC+P_LASTLOST],1
    jmp .done
.nolos:
    cmp dword [r12+D_PLC+P_LASTLOST],0
    je .clear
    lea rdi,[rsp]
    lea rsi,[rsp+8]
    mov rdx,r13
    mov ecx,r14d
    call sauti_opus_silk_sum_sqr_shift_asm wrt ..plt
    mov eax,[rsp+8]                 ; energy_shift
    mov edx,[r12+D_PLC+P_CSHIFT]
    cmp eax,edx
    jle .eshle
    sub eax,edx
    mov ecx,eax
    sar dword [r12+D_PLC+P_CONC],cl
    jmp .cmpen
.eshle:
    cmp eax,edx
    jge .cmpen
    mov ecx,edx
    sub ecx,eax
    sar dword [rsp],cl
.cmpen:
    mov eax,[rsp]
    cmp eax,[r12+D_PLC+P_CONC]
    jle .clear
    mov edi,[r12+D_PLC+P_CONC]
    call clz32
    dec eax
    mov r15d,eax                    ; lz
    mov ecx,r15d
    shl dword [r12+D_PLC+P_CONC],cl
    mov eax,24
    sub eax,r15d
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx
    mov ecx,eax
    sar dword [rsp],cl
    mov eax,[r12+D_PLC+P_CONC]
    mov ecx,[rsp]
    cmp ecx,1
    jg .divok
    mov ecx,1
.divok:
    cdq
    idiv ecx                        ; frac_q24
    mov edi,eax
    call sqrt_approx
    shl eax,4
    mov r15d,eax                    ; gain_q16
    mov eax,65536
    sub eax,r15d
    cdq
    mov ecx,r14d
    idiv ecx
    shl eax,2
    mov r8d,eax                     ; slope
    xor ebx,ebx
.glp:
    cmp ebx,r14d
    jge .clear
    movsxd rax,r15d
    movsx rcx,word [r13+rbx*2]
    imul rax,rcx
    sar rax,16
    mov [r13+rbx*2],ax
    add r15d,r8d
    cmp r15d,65536
    jg .clear
    inc ebx
    jmp .glp
.clear:
    mov dword [r12+D_PLC+P_LASTLOST],0
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=c rdx=frame ecx=length
sauti_opus_silk_cng_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_CNG
    and rsp,-16
    cld
    mov r12,rdi
    mov r13,rsi
    mov [rsp+CNG_D],rdi
    mov [rsp+CNG_C],rsi
    mov [rsp+CNG_FRAME],rdx
    mov [rsp+CNG_LEN],ecx
    mov eax,[r12+D_FSKHZ]
    cmp eax,[r12+D_CNG+C_FS]
    je .fsok
    mov rdi,r12
    call sauti_opus_silk_cng_reset_asm
    mov eax,[r12+D_FSKHZ]
    mov [r12+D_CNG+C_FS],eax
.fsok:
    cmp dword [r12+D_LOSSCNT],0
    jne .lost
    cmp dword [r12+D_PREVSTYPE],TYPE_NO_VOICE
    jne .lost
    xor ebx,ebx
.nlsf:
    cmp ebx,[r12+D_LPCORDER]
    jge .nlsfdone
    movsx eax,word [r12+D_PREVNLSF+rbx*2]
    movsx edx,word [r12+D_CNG+C_NLSF+rbx*2]
    sub eax,edx
    movsxd r8,eax
    mov ecx,CNG_NLSF_SMTH
    imul r8,rcx
    sar r8,16
    add edx,r8d
    mov [r12+D_CNG+C_NLSF+rbx*2],dx
    inc ebx
    jmp .nlsf
.nlsfdone:
    xor r14d,r14d                   ; max_gain
    xor r15d,r15d                   ; subfr
    xor ebx,ebx
.mg:
    cmp ebx,[r12+D_NBSUBFR]
    jge .mgdone
    mov eax,[r13+CT_GAINS+rbx*4]
    cmp eax,r14d
    jle .mgn
    mov r14d,eax
    mov r15d,ebx
.mgn:
    inc ebx
    jmp .mg
.mgdone:
    mov eax,[r12+D_NBSUBFR]
    dec eax
    imul eax,[r12+D_SUBFR]
    test eax,eax
    jz .nocopy
    movsxd rcx,eax
    lea rsi,[r12+D_CNG+C_EXC]
    mov eax,[r12+D_SUBFR]
    movsxd rax,eax
    lea rdi,[rsi+rax*4]
    lea rsi,[rsi+rcx*4-4]
    lea rdi,[rdi+rcx*4-4]
    std
    rep movsd
    cld
.nocopy:
    mov eax,r15d
    imul eax,[r12+D_SUBFR]
    movsxd rax,eax
    lea rsi,[r12+D_EXC+rax*4]
    lea rdi,[r12+D_CNG+C_EXC]
    mov ecx,[r12+D_SUBFR]
    rep movsd
    xor ebx,ebx
.gs:
    cmp ebx,[r12+D_NBSUBFR]
    jge .lost
    mov eax,[r13+CT_GAINS+rbx*4]
    sub eax,[r12+D_CNG+C_GAIN]
    movsxd r8,eax
    mov ecx,CNG_GAIN_SMTH
    imul r8,rcx
    sar r8,16
    add [r12+D_CNG+C_GAIN],r8d
    movsxd r8,dword [r12+D_CNG+C_GAIN]
    mov ecx,CNG_GAIN_THR
    imul r8,rcx
    sar r8,16                       ; SMULWW
    mov eax,[r13+CT_GAINS+rbx*4]
    cmp r8d,eax
    jle .gsn
    mov [r12+D_CNG+C_GAIN],eax
.gsn:
    inc ebx
    jmp .gs
.lost:
    cmp dword [r12+D_LOSSCNT],0
    je .noloss
    movsx eax,word [r12+D_PLC+P_RSCALE]
    movsxd r8,eax
    movsxd r9,dword [r12+D_PLC+P_GAIN+4]
    imul r8,r9
    sar r8,16                       ; gain_q16
    mov eax,r8d
    cmp eax,1<<21
    jge .big
    cmp dword [r12+D_CNG+C_GAIN],1<<23
    jg .big
    movsxd r8,eax
    imul r8,r8
    sar r8,16                       ; SMULWW(gain,gain)
    movsxd r9,dword [r12+D_CNG+C_GAIN]
    imul r9,r9
    sar r9,16
    mov eax,r8d
    shl eax,5
    sub r9d,eax
    mov edi,r9d
    call sqrt_approx
    shl eax,8
    jmp .gotg
.big:
    mov edx,eax
    sar edx,16
    mov ecx,eax
    sar ecx,16
    imul edx,ecx                    ; SMULTT
    mov eax,[r12+D_CNG+C_GAIN]
    mov ecx,eax
    sar eax,16
    sar ecx,16
    imul eax,ecx
    mov ecx,edx
    shl ecx,5
    sub eax,ecx
    mov edi,eax
    call sqrt_approx
    shl eax,16
.gotg:
    sar eax,6
    mov [rsp+CNG_G10],eax
    mov eax,CNG_MASK_MAX
.msk:
    cmp eax,[rsp+CNG_LEN]
    jle .mskok
    sar eax,1
    jmp .msk
.mskok:
    mov [rsp+CNG_MASK],eax
    mov eax,[r12+D_CNG+C_SEED]
    mov [rsp+CNG_SEED],eax
    xor ebx,ebx
.exlp:
    cmp ebx,[rsp+CNG_LEN]
    jge .exdone
    mov eax,[rsp+CNG_SEED]
    imul eax,eax,196314165
    add eax,907633515
    mov [rsp+CNG_SEED],eax
    mov ecx,eax
    sar ecx,24
    and ecx,[rsp+CNG_MASK]
    movsxd rcx,ecx
    mov eax,[r12+D_CNG+C_EXC+rcx*4]
    mov edx,MAX_LPC_ORDER
    add edx,ebx
    movsxd rdx,edx
    mov [rsp+CNGSIG+rdx*4],eax
    inc ebx
    jmp .exlp
.exdone:
    mov eax,[rsp+CNG_SEED]
    mov [r12+D_CNG+C_SEED],eax
    lea rdi,[rsp+CNG_A12]
    lea rsi,[r12+D_CNG+C_NLSF]
    mov edx,[r12+D_LPCORDER]
    call sauti_opus_silk_nlsf2a_asm wrt ..plt
    lea rdi,[rsp+CNGSIG]
    lea rsi,[r12+D_CNG+C_SYNTH]
    mov ecx,16
    rep movsd
    xor ebx,ebx
.syn:
    cmp ebx,[rsp+CNG_LEN]
    jge .syndone
    mov r10d,[r12+D_LPCORDER]
    sar r10d,1
    xor r11d,r11d
.sj:
    cmp r11d,[r12+D_LPCORDER]
    jge .sjd
    mov eax,MAX_LPC_ORDER
    add eax,ebx
    dec eax
    sub eax,r11d
    movsxd rax,eax
    mov edi,[rsp+CNGSIG+rax*4]
    movsx esi,word [rsp+CNG_A12+r11*2]
    movsxd rax,edi
    movsx rcx,si
    imul rax,rcx
    sar rax,16
    add r10d,eax
    inc r11d
    jmp .sj
.sjd:
    mov edi,r10d
    mov esi,4
    call lshift_sat32
    mov r14d,eax
    mov eax,MAX_LPC_ORDER
    add eax,ebx
    movsxd rax,eax
    mov edi,[rsp+CNGSIG+rax*4]
    mov esi,r14d
    call add_sat32
    mov ecx,MAX_LPC_ORDER
    add ecx,ebx
    movsxd rcx,ecx
    mov [rsp+CNGSIG+rcx*4],eax
    movsxd rax,eax
    movsxd r8,dword [rsp+CNG_G10]
    imul rax,r8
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
    mov rdx,[rsp+CNG_FRAME]
    movsx ecx,word [rdx+rbx*2]
    add ecx,eax
    mov eax,ecx
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov rdx,[rsp+CNG_FRAME]
    mov [rdx+rbx*2],ax
    inc ebx
    jmp .syn
.syndone:
    mov eax,[rsp+CNG_LEN]
    movsxd rax,eax
    lea rsi,[rsp+CNGSIG+rax*4]
    lea rdi,[r12+D_CNG+C_SYNTH]
    mov ecx,16
    rep movsd
    jmp .done
.noloss:
    lea rdi,[r12+D_CNG+C_SYNTH]
    xor eax,eax
    mov ecx,[r12+D_LPCORDER]
    rep stosd
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
