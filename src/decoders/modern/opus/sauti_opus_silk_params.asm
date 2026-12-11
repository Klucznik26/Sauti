; SILK indices + parameters (RFC 6716 §4.2.3). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_decode_indices_asm
global sauti_opus_silk_decode_parameters_asm
extern sauti_opus_range_icdf
extern sauti_opus_silk_nlsf_unpack_asm
extern sauti_opus_silk_nlsf_decode_asm
extern sauti_opus_silk_nlsf2a_asm
extern sauti_opus_silk_bwexpander_asm
extern sauti_silk_type_offset_vad_icdf
extern sauti_silk_type_offset_no_vad_icdf
extern sauti_silk_gain_icdf
extern sauti_silk_delta_gain_icdf
extern sauti_silk_uniform8_icdf
extern sauti_silk_uniform4_icdf
extern sauti_silk_nlsf_ext_icdf
extern sauti_silk_nlsf_interp_icdf
extern sauti_silk_pitch_lag_icdf
extern sauti_silk_pitch_delta_icdf
extern sauti_silk_ltp_per_index_icdf
extern sauti_silk_ltp_gain_icdf_0
extern sauti_silk_ltp_gain_icdf_1
extern sauti_silk_ltp_gain_icdf_2
extern sauti_silk_ltpscale_icdf
extern sauti_silk_ltpscales_q14
extern sauti_silk_cb_lags_stage2
extern sauti_silk_cb_lags_stage3
extern sauti_silk_cb_lags_stage2_10ms
extern sauti_silk_cb_lags_stage3_10ms
extern sauti_silk_ltp_vq_0
extern sauti_silk_ltp_vq_1
extern sauti_silk_ltp_vq_2

MAX_LPC_ORDER   equ 16
MAX_NB_SUBFR    equ 4
LTP_ORDER       equ 5
TYPE_VOICED     equ 2
CODE_INDEP      equ 0
CODE_COND       equ 2
NLSF_AMP        equ 4
N_LEVELS_QGAIN  equ 64
MIN_DELTA_GAIN  equ -4
MAX_DELTA_GAIN  equ 36
GAIN_OFFSET     equ 2090
GAIN_INV_Q16    equ 1907825
BWE_LOSS_Q16    equ 63570
PE_MIN_MS       equ 2
PE_MAX_MS       equ 18
PE_S2           equ 11
PE_S2_10        equ 3
PE_S3           equ 34
PE_S3_10        equ 12

D_LASTGAIN      equ 2312
D_FSKHZ         equ 2316
D_NBSUBFR       equ 2324
D_LPCORDER      equ 2340
D_PREVNLSF      equ 2344
D_FIRST         equ 2376
D_PITCHLAG_ICDF equ 2384
D_PITCHCONT_ICDF equ 2392
D_EC_STYPE      equ 2408
D_EC_LAG        equ 2412
D_VAD           equ 2416
D_NLSFCB        equ 2600
D_IX            equ 2608
D_IX_LTP        equ 2612
D_IX_NLSF       equ 2616
D_IX_LAG        equ 2634
D_IX_CONTOUR    equ 2636
D_IX_SIG        equ 2637
D_IX_QOFF       equ 2638
D_IX_INTERP     equ 2639
D_IX_PER        equ 2640
D_IX_LTPSC      equ 2641
D_IX_SEED       equ 2642
D_LOSSCNT       equ 4032

CB_NVEC         equ 0
CB_ORDER        equ 2
CB_ICDF         equ 24
CB_ECICDF       equ 48

CT_PITCHL       equ 0
CT_GAINS        equ 16
CT_PRED         equ 32
CT_LTP          equ 96
CT_LTPSCALE     equ 136

; indices stack
EC_IX           equ 0
PRED8           equ 32
SV_D            equ 48
SV_RD           equ 56
SV_FI           equ 64
SV_LBRR         equ 68
SV_COND         equ 72
SV_ABS          equ 76
FRAME_IX        equ 96

; parameters stack
NLSF            equ 0
NLSF0           equ 32
PV_D            equ 64
PV_C            equ 72
PV_COND         equ 80
FRAME_PR        equ 96

section .text

; edi=in -> eax
silk_log2lin:
    test edi,edi
    js .zero
    cmp edi,3967
    jge .max
    mov ecx,edi
    shr ecx,7
    mov eax,1
    shl eax,cl
    mov r8d,eax                     ; out
    mov edx,edi
    and edx,0x7F                    ; frac
    mov eax,128
    sub eax,edx
    movsx ecx,dx
    movsx eax,ax
    imul eax,ecx                    ; SMULBB(frac,128-frac)
    movsxd r9,eax
    mov rcx,-174                    ; i64 -174 (mov r32 would zero-extend)
    imul r9,rcx
    sar r9,16
    add r9d,edx                     ; SMLAWB
    cmp edi,2048
    jge .hi
    mov eax,r8d
    mul r9d                         ; MUL32 unsigned low 32
    sar eax,7
    add eax,r8d
    ret
.hi:
    mov eax,r8d
    sar eax,7
    mul r9d
    add eax,r8d
    ret
.zero:
    xor eax,eax
    ret
.max:
    mov eax,0x7FFFFFFF
    ret

; rdi=gain_q16 rsi=ind rdx=prev_ind ecx=conditional r8d=nb_subfr
gains_dequant:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,24                      ; keep rsp 16-aligned for silk_log2lin
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15d,ecx                    ; conditional
    mov [rsp],r8d                   ; nb_subfr
    xor ebx,ebx                     ; k
.k:
    cmp ebx,[rsp]
    jge .done
    test ebx,ebx
    jnz .delta
    test r15d,r15d
    jnz .delta
    movsx eax,byte [r13+rbx]
    movsx edx,byte [r14]
    sub edx,16
    cmp eax,edx
    cmovl eax,edx
    mov [r14],al
    jmp .limit
.delta:
    movsx eax,byte [r13+rbx]
    add eax,MIN_DELTA_GAIN
    movsx edx,byte [r14]
    add edx,2*MAX_DELTA_GAIN
    sub edx,N_LEVELS_QGAIN
    cmp eax,edx
    jle .add
    mov ecx,eax
    shl ecx,1
    movsx eax,byte [r14]
    add eax,ecx
    sub eax,edx
    mov [r14],al
    jmp .limit
.add:
    movsx ecx,byte [r14]
    add ecx,eax
    mov [r14],cl
.limit:
    movsx eax,byte [r14]
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx
    mov edx,N_LEVELS_QGAIN-1
    cmp eax,edx
    cmovg eax,edx
    mov [r14],al
    mov r9d,GAIN_INV_Q16
    movsxd r9,r9d
    movsx rcx,al
    imul r9,rcx
    sar r9,16
    add r9d,GAIN_OFFSET
    mov eax,3967
    cmp r9d,eax
    cmovg r9d,eax
    mov edi,r9d
    call silk_log2lin
    movsxd rcx,ebx
    mov [r12+rcx*4],eax
    inc ebx
    jmp .k
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; edi=lag_index sil=contour edx=pitch_lags ecx=fs_khz r8d=nb_subfr
; wait: rdi unused as ptr: edi=lag_index, esi=contour (int8 in sil), rdx=pitchl, ecx=fs, r8d=nb
decode_pitch:
    push rbx
    push r12
    push r13
    mov r12,rdx                     ; pitch_lags
    mov r13d,ecx                    ; fs
    mov ebx,r8d                     ; nb
    mov r9d,esi                     ; contour (int8 already in esi? caller movsx)
    cmp r13d,8
    jne .not8
    cmp ebx,MAX_NB_SUBFR
    jne .s210
    lea r11,[rel sauti_silk_cb_lags_stage2]
    mov r10d,PE_S2
    jmp .gotcb
.s210:
    lea r11,[rel sauti_silk_cb_lags_stage2_10ms]
    mov r10d,PE_S2_10
    jmp .gotcb
.not8:
    cmp ebx,MAX_NB_SUBFR
    jne .s310
    lea r11,[rel sauti_silk_cb_lags_stage3]
    mov r10d,PE_S3
    jmp .gotcb
.s310:
    lea r11,[rel sauti_silk_cb_lags_stage3_10ms]
    mov r10d,PE_S3_10
.gotcb:
    mov eax,PE_MIN_MS
    imul eax,r13d
    mov r8d,eax                     ; min_lag
    mov eax,PE_MAX_MS
    imul eax,r13d
    mov ecx,eax                     ; max_lag
    movsx eax,di                    ; lag_index
    add eax,r8d                     ; lag
    xor edx,edx                     ; k
.lp:
    cmp edx,ebx
    jge .done
    mov esi,edx
    imul esi,r10d
    add esi,r9d
    movsxd rsi,esi
    movsx esi,byte [r11+rsi]
    add esi,eax
    cmp esi,ecx
    cmovg esi,ecx
    cmp esi,r8d
    cmovl esi,r8d
    movsxd rdi,edx
    mov [r12+rdi*4],esi
    inc edx
    jmp .lp
.done:
    pop r13
    pop r12
    pop rbx
    ret

; rdi=d rsi=rd edx=frame_index ecx=decode_lbrr r8d=cond_coding
sauti_opus_silk_decode_indices_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_IX
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov [rsp+SV_D],rdi
    mov [rsp+SV_RD],rsi
    mov [rsp+SV_FI],edx
    mov [rsp+SV_LBRR],ecx
    mov [rsp+SV_COND],r8d
    test ecx,ecx
    jnz .vad
    movsxd rax,edx
    cmp dword [r12+D_VAD+rax*4],0
    je .novad
.vad:
    mov rdi,r13
    lea rsi,[rel sauti_silk_type_offset_vad_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    add eax,2
    jmp .gotix
.novad:
    mov rdi,r13
    lea rsi,[rel sauti_silk_type_offset_no_vad_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
.gotix:
    mov ecx,eax
    sar ecx,1
    mov [r12+D_IX_SIG],cl
    mov ecx,eax
    and ecx,1
    mov [r12+D_IX_QOFF],cl
    cmp dword [rsp+SV_COND],CODE_COND
    jne .indep_gain
    mov rdi,r13
    lea rsi,[rel sauti_silk_delta_gain_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX],al
    jmp .gains1
.indep_gain:
    movsx eax,byte [r12+D_IX_SIG]
    movsxd rax,eax
    lea r11,[rel sauti_silk_gain_icdf]
    lea rsi,[r11+rax*8]
    mov rdi,r13
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    shl eax,3
    mov [r12+D_IX],al
    mov rdi,r13
    lea rsi,[rel sauti_silk_uniform8_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    add [r12+D_IX],al
.gains1:
    mov ebx,1
.glp:
    cmp ebx,[r12+D_NBSUBFR]
    jge .gldone
    mov rdi,r13
    lea rsi,[rel sauti_silk_delta_gain_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX+rbx],al
    inc ebx
    jmp .glp
.gldone:
    mov rax,[r12+D_NLSFCB]
    movsx ecx,byte [r12+D_IX_SIG]
    sar ecx,1
    movsx edx,word [rax+CB_NVEC]
    imul ecx,edx
    mov rsi,[rax+CB_ICDF]
    movsxd rcx,ecx
    add rsi,rcx
    mov rdi,r13
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_NLSF],al
    lea rdi,[rsp+EC_IX]
    lea rsi,[rsp+PRED8]
    mov rdx,[r12+D_NLSFCB]
    movsx ecx,byte [r12+D_IX_NLSF]
    call sauti_opus_silk_nlsf_unpack_asm wrt ..plt
    xor ebx,ebx
.nlsf:
    mov rax,[r12+D_NLSFCB]
    movsx r14d,word [rax+CB_ORDER]
    cmp ebx,r14d
    jge .nlsfdone
    mov rsi,[rax+CB_ECICDF]
    movsx edx,word [rsp+EC_IX+rbx*2]
    movsxd rdx,edx
    add rsi,rdx
    mov rdi,r13
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    cmp eax,0
    jne .nlsfnz
    mov r15d,eax
    mov rdi,r13
    lea rsi,[rel sauti_silk_nlsf_ext_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    sub r15d,eax
    mov eax,r15d
    jmp .nlsfstore
.nlsfnz:
    cmp eax,2*NLSF_AMP
    jne .nlsfstore
    mov r15d,eax
    mov rdi,r13
    lea rsi,[rel sauti_silk_nlsf_ext_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    add r15d,eax
    mov eax,r15d
.nlsfstore:
    sub eax,NLSF_AMP
    mov [r12+D_IX_NLSF+1+rbx],al
    inc ebx
    jmp .nlsf
.nlsfdone:
    cmp dword [r12+D_NBSUBFR],MAX_NB_SUBFR
    jne .interp4
    mov rdi,r13
    lea rsi,[rel sauti_silk_nlsf_interp_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_INTERP],al
    jmp .voiced
.interp4:
    mov byte [r12+D_IX_INTERP],4
.voiced:
    cmp byte [r12+D_IX_SIG],TYPE_VOICED
    jne .seed
    mov dword [rsp+SV_ABS],1
    cmp dword [rsp+SV_COND],CODE_COND
    jne .abslag
    cmp dword [r12+D_EC_STYPE],TYPE_VOICED
    jne .abslag
    mov rdi,r13
    lea rsi,[rel sauti_silk_pitch_delta_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    movsx eax,ax
    cmp eax,0
    jle .abslag
    sub eax,9
    movsx edx,word [r12+D_EC_LAG]
    add eax,edx
    mov [r12+D_IX_LAG],ax
    mov dword [rsp+SV_ABS],0
.abslag:
    cmp dword [rsp+SV_ABS],0
    je .afterlag
    mov rdi,r13
    lea rsi,[rel sauti_silk_pitch_lag_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    movsx eax,ax
    mov ecx,[r12+D_FSKHZ]
    sar ecx,1
    imul eax,ecx
    mov [r12+D_IX_LAG],ax
    mov rdi,r13
    mov rsi,[r12+D_PITCHLAG_ICDF]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    movsx eax,ax
    add [r12+D_IX_LAG],ax
.afterlag:
    mov ax,[r12+D_IX_LAG]
    mov [r12+D_EC_LAG],ax
    mov rdi,r13
    mov rsi,[r12+D_PITCHCONT_ICDF]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_CONTOUR],al
    mov rdi,r13
    lea rsi,[rel sauti_silk_ltp_per_index_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_PER],al
    xor ebx,ebx
.ltp:
    cmp ebx,[r12+D_NBSUBFR]
    jge .ltpdone
    movsx eax,byte [r12+D_IX_PER]
    lea rsi,[rel sauti_silk_ltp_gain_icdf_0]
    cmp eax,0
    je .tab
    lea rsi,[rel sauti_silk_ltp_gain_icdf_1]
    cmp eax,1
    je .tab
    lea rsi,[rel sauti_silk_ltp_gain_icdf_2]
.tab:
    mov rdi,r13
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_LTP+rbx],al
    inc ebx
    jmp .ltp
.ltpdone:
    cmp dword [rsp+SV_COND],CODE_INDEP
    jne .noscale
    mov rdi,r13
    lea rsi,[rel sauti_silk_ltpscale_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_LTPSC],al
    jmp .seed
.noscale:
    mov byte [r12+D_IX_LTPSC],0
.seed:
    movsx eax,byte [r12+D_IX_SIG]
    mov [r12+D_EC_STYPE],eax
    mov rdi,r13
    lea rsi,[rel sauti_silk_uniform4_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+D_IX_SEED],al
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=c edx=cond_coding
sauti_opus_silk_decode_parameters_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_PR
    and rsp,-16
    cld
    mov r12,rdi
    mov r13,rsi
    mov [rsp+PV_D],rdi
    mov [rsp+PV_C],rsi
    mov [rsp+PV_COND],edx
    lea rdi,[r13+CT_GAINS]
    lea rsi,[r12+D_IX]
    lea rdx,[r12+D_LASTGAIN]
    mov ecx,[rsp+PV_COND]
    cmp ecx,CODE_COND
    sete cl
    movzx ecx,cl
    mov r8d,[r12+D_NBSUBFR]
    call gains_dequant
    lea rdi,[rsp+NLSF]
    lea rsi,[r12+D_IX_NLSF]
    mov rdx,[r12+D_NLSFCB]
    call sauti_opus_silk_nlsf_decode_asm wrt ..plt
    lea rdi,[r13+CT_PRED+32]
    lea rsi,[rsp+NLSF]
    mov edx,[r12+D_LPCORDER]
    call sauti_opus_silk_nlsf2a_asm wrt ..plt
    cmp dword [r12+D_FIRST],1
    jne .noreset
    mov byte [r12+D_IX_INTERP],4
.noreset:
    movsx eax,byte [r12+D_IX_INTERP]
    cmp eax,4
    jge .copy
    xor ebx,ebx
.ilp:
    cmp ebx,[r12+D_LPCORDER]
    jge .nlsf0done
    movsx eax,word [r12+D_PREVNLSF+rbx*2]
    movsx edx,word [rsp+NLSF+rbx*2]
    sub edx,eax
    movsx ecx,byte [r12+D_IX_INTERP]
    imul edx,ecx
    sar edx,2
    add eax,edx
    mov [rsp+NLSF0+rbx*2],ax
    inc ebx
    jmp .ilp
.nlsf0done:
    lea rdi,[r13+CT_PRED]
    lea rsi,[rsp+NLSF0]
    mov edx,[r12+D_LPCORDER]
    call sauti_opus_silk_nlsf2a_asm wrt ..plt
    jmp .saveprev
.copy:
    mov ecx,[r12+D_LPCORDER]
    lea rsi,[r13+CT_PRED+32]
    lea rdi,[r13+CT_PRED]
    rep movsw
.saveprev:
    mov ecx,[r12+D_LPCORDER]
    lea rsi,[rsp+NLSF]
    lea rdi,[r12+D_PREVNLSF]
    rep movsw
    cmp dword [r12+D_LOSSCNT],0
    je .pitch
    lea rdi,[r13+CT_PRED]
    mov esi,[r12+D_LPCORDER]
    mov edx,BWE_LOSS_Q16
    call sauti_opus_silk_bwexpander_asm wrt ..plt
    lea rdi,[r13+CT_PRED+32]
    mov esi,[r12+D_LPCORDER]
    mov edx,BWE_LOSS_Q16
    call sauti_opus_silk_bwexpander_asm wrt ..plt
.pitch:
    cmp byte [r12+D_IX_SIG],TYPE_VOICED
    jne .unvoiced
    movsx edi,word [r12+D_IX_LAG]
    movsx esi,byte [r12+D_IX_CONTOUR]
    mov rdx,r13                     ; pitchl at 0
    mov ecx,[r12+D_FSKHZ]
    mov r8d,[r12+D_NBSUBFR]
    call decode_pitch
    movsx eax,byte [r12+D_IX_PER]
    lea r11,[rel sauti_silk_ltp_vq_0]
    cmp eax,0
    je .vq
    lea r11,[rel sauti_silk_ltp_vq_1]
    cmp eax,1
    je .vq
    lea r11,[rel sauti_silk_ltp_vq_2]
.vq:
    xor ebx,ebx
.k:
    cmp ebx,[r12+D_NBSUBFR]
    jge .kdone
    movsx r9d,byte [r12+D_IX_LTP+rbx]
    xor r8d,r8d
.i:
    cmp r8d,LTP_ORDER
    jge .idone
    mov eax,r9d
    imul eax,eax,5
    add eax,r8d
    movsxd rax,eax
    movsx eax,byte [r11+rax]
    shl eax,7
    mov ecx,ebx
    imul ecx,ecx,5
    add ecx,r8d
    movsxd rcx,ecx
    mov [r13+CT_LTP+rcx*2],ax
    inc r8d
    jmp .i
.idone:
    inc ebx
    jmp .k
.kdone:
    movsx eax,byte [r12+D_IX_LTPSC]
    movsxd rax,eax
    lea r11,[rel sauti_silk_ltpscales_q14]
    movsx eax,word [r11+rax*2]
    mov [r13+CT_LTPSCALE],eax
    jmp .done
.unvoiced:
    mov ecx,[r12+D_NBSUBFR]
    lea rdi,[r13+CT_PITCHL]
    xor eax,eax
    rep stosd
    mov eax,[r12+D_NBSUBFR]
    imul eax,eax,LTP_ORDER
    mov ecx,eax
    lea rdi,[r13+CT_LTP]
    xor eax,eax
    rep stosw
    mov byte [r12+D_IX_PER],0
    mov dword [r13+CT_LTPSCALE],0
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
