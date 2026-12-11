; SILK packet decode + reset (RFC 6716 §4.2). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_decode_asm
global sauti_opus_silk_reset_asm
global sauti_opus_silk_new_asm
global sauti_opus_silk_free_asm
extern sauti_opus_mem_zalloc
extern sauti_opus_mem_free
extern sauti_opus_silk_dec_reset_asm
extern sauti_opus_silk_set_fs_asm
extern sauti_opus_silk_decode_frame_asm
extern sauti_opus_silk_decode_indices_asm
extern sauti_opus_silk_decode_pulses_asm
extern sauti_opus_silk_stereo_decode_pred_asm
extern sauti_opus_silk_stereo_ms_to_lr_asm
extern sauti_opus_silk_resample_asm
extern sauti_opus_range_bit_logp
extern sauti_opus_range_icdf
extern sauti_silk_lbrr_flags2_icdf
extern sauti_silk_lbrr_flags3_icdf
extern sauti_silk_stereo_only_mid_icdf

DEC_SIZE        equ 4136
RS_SIZE         equ 156
OUTBUF_BYTES    equ 960
SLPC_BYTES      equ 64
TMP_STRIDE      equ 644
MAX_NB_SUBFR    equ 4
CODE_INDEP      equ 0
CODE_INDEP_NLTP equ 1
CODE_COND       equ 2
SILK_NORMAL     equ 0
SILK_LOST       equ 1
SILK_LBRR       equ 2
TYPE_NO_VAD     equ 0

SILK_SIZE       equ 8328
S_HAS_MEM       equ 24
S_CH0           equ 32
S_CH1           equ 4168
S_PRED          equ 8304
S_MID           equ 8308
S_SIDE          equ 8312
S_CH_API        equ 8316
S_CH_INT        equ 8320
S_PREV_MID      equ 8324

CTL_API         equ 0
CTL_INT         equ 4
CTL_RATE        equ 8
CTL_PAY         equ 12

D_SLPC          equ 1284
D_OUTBUF        equ 1348
D_LAG_PREV      equ 2308
D_LASTGAIN      equ 2312
D_FSKHZ         equ 2316
D_NBSUBFR       equ 2324
D_FRAMELEN      equ 2328
D_FIRST         equ 2376
D_FRAMES_DEC    equ 2400
D_FRAMES_PP     equ 2404
D_VAD           equ 2416
D_LBRR_FLAG     equ 2428
D_LBRR_FLAGS    equ 2432
D_RESAMP        equ 2444
D_IX_SIG        equ 2637
D_IX_QOFF       equ 2638
D_PREV_SIG      equ 4036

TMP0            equ 0
OUT2            equ 1288
PULSES          equ 3208
MS_PRED         equ 3880
SV_LOST         equ 3888
SV_NEW          equ 3892
SV_SAMPLES      equ 3896
SV_NCH          equ 3904
SV_DOM          equ 3908
SV_HAS          equ 3912
SV_STM          equ 3916
SV_NS           equ 3920
SV_I            equ 3924
SV_N            equ 3928
SV_COND         equ 3932
FRAME_DC        equ 3968

section .text

; rdi=mem -> rax
sauti_opus_silk_new_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r14,rdi
    mov esi,SILK_SIZE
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
    mov dword [r13+S_HAS_MEM],1
.nomem:
    mov rdi,r13
    call sauti_opus_silk_reset_asm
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

; rdi=s
sauti_opus_silk_free_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    test rdi,rdi
    jz .leave
    mov r12,rdi
    xor r13,r13
    cmp dword [r12+S_HAS_MEM],0
    je .am
    mov rax,[r12]
    mov [rsp],rax
    mov rax,[r12+8]
    mov [rsp+8],rax
    mov rax,[r12+16]
    mov [rsp+16],rax
    mov r13,rsp
.am:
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

; rdi=s
sauti_opus_silk_reset_asm:
    push rbx
    push r12
    sub rsp,8
    mov r12,rdi
    lea rdi,[r12+S_CH0]
    call sauti_opus_silk_dec_reset_asm wrt ..plt
    lea rdi,[r12+S_CH1]
    call sauti_opus_silk_dec_reset_asm wrt ..plt
    xor eax,eax
    mov [r12+S_PRED],eax
    mov [r12+S_MID],eax
    mov [r12+S_SIDE],eax
    mov dword [r12+S_PREV_MID],0
    mov dword [r12+S_CH_API],0
    mov dword [r12+S_CH_INT],0
    add rsp,8
    pop r12
    pop rbx
    ret

; rdi=s rsi=ctl edx=lost ecx=new_packet r8=rd r9=pcm  [rbp+16]=samples
sauti_opus_silk_decode_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_DC
    and rsp,-16
    cld
    mov r12,rdi
    mov r13,rsi
    mov r14,r8
    mov r15,r9
    mov [rsp+SV_LOST],edx
    mov [rsp+SV_NEW],ecx
    mov rax,[rbp+16]
    mov [rsp+SV_SAMPLES],rax
    xor eax,eax
    mov [rsp+SV_DOM],eax
    mov [rsp+SV_NS],eax
    mov qword [rsp+MS_PRED],0
    mov eax,[r13+CTL_INT]
    mov [rsp+SV_NCH],eax
    cmp eax,1
    jl .fail
    cmp eax,2
    jg .fail
    mov eax,[r13+CTL_API]
    cmp eax,1
    jl .fail
    cmp eax,2
    jg .fail
    cmp dword [rsp+SV_NEW],0
    je .nonew
    xor ebx,ebx
.newlp:
    cmp ebx,[rsp+SV_NCH]
    jge .nonew
    mov eax,ebx
    imul eax,DEC_SIZE
    mov dword [r12+S_CH0+rax+D_FRAMES_DEC],0
    inc ebx
    jmp .newlp
.nonew:
    mov eax,[rsp+SV_NCH]
    cmp eax,[r12+S_CH_INT]
    jle .noreset1
    lea rdi,[r12+S_CH1]
    call sauti_opus_silk_dec_reset_asm wrt ..plt
.noreset1:
    xor eax,eax
    cmp dword [rsp+SV_NCH],1
    jne .nostm
    cmp dword [r12+S_CH_INT],2
    jne .nostm
    mov ecx,[r12+S_CH0+D_FSKHZ]
    imul ecx,1000
    cmp ecx,[r13+CTL_RATE]
    jne .nostm
    mov eax,1
.nostm:
    mov [rsp+SV_STM],eax
    cmp dword [r12+S_CH0+D_FRAMES_DEC],0
    jne .afterfs
    xor ebx,ebx
.fslp:
    cmp ebx,[rsp+SV_NCH]
    jge .afterfs
    mov eax,ebx
    imul eax,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rax
    mov eax,[r13+CTL_PAY]
    cmp eax,0
    je .p10
    cmp eax,10
    je .p10
    cmp eax,20
    je .p20
    cmp eax,40
    je .p40
    cmp eax,60
    je .p60
    jmp .fail
.p10:
    mov dword [r8+D_FRAMES_PP],1
    mov dword [r8+D_NBSUBFR],2
    jmp .gotpay
.p20:
    mov dword [r8+D_FRAMES_PP],1
    mov dword [r8+D_NBSUBFR],MAX_NB_SUBFR
    jmp .gotpay
.p40:
    mov dword [r8+D_FRAMES_PP],2
    mov dword [r8+D_NBSUBFR],MAX_NB_SUBFR
    jmp .gotpay
.p60:
    mov dword [r8+D_FRAMES_PP],3
    mov dword [r8+D_NBSUBFR],MAX_NB_SUBFR
.gotpay:
    mov eax,[r13+CTL_RATE]
    sar eax,10
    inc eax
    cmp eax,8
    je .fsok
    cmp eax,12
    je .fsok
    cmp eax,16
    je .fsok
    jmp .fail
.fsok:
    mov rdi,r8
    mov esi,eax
    mov edx,48000
    mov [rsp+SV_N],ebx
    call sauti_opus_silk_set_fs_asm wrt ..plt
    test eax,eax
    jz .fail
    mov ebx,[rsp+SV_N]
    inc ebx
    jmp .fslp
.afterfs:
    cmp dword [r13+CTL_API],2
    jne .setch
    cmp dword [rsp+SV_NCH],2
    jne .setch
    cmp dword [r12+S_CH_API],1
    je .mixup
    cmp dword [r12+S_CH_INT],1
    jne .setch
.mixup:
    xor eax,eax
    mov [r12+S_PRED],eax
    mov [r12+S_SIDE],eax
    lea rdi,[r12+S_CH1+D_RESAMP]
    lea rsi,[r12+S_CH0+D_RESAMP]
    mov ecx,RS_SIZE
    rep movsb
.setch:
    mov eax,[r13+CTL_API]
    mov [r12+S_CH_API],eax
    mov eax,[rsp+SV_NCH]
    mov [r12+S_CH_INT],eax
    cmp dword [rsp+SV_LOST],SILK_LOST
    je .afterhdr
    cmp dword [r12+S_CH0+D_FRAMES_DEC],0
    jne .afterhdr
    xor ebx,ebx
.vadn:
    cmp ebx,[rsp+SV_NCH]
    jge .lbrrflags
    xor ecx,ecx
.vadi:
    mov eax,ebx
    imul eax,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rax
    cmp ecx,[r8+D_FRAMES_PP]
    jge .vaddone
    mov [rsp+SV_N],ebx
    mov [rsp+SV_I],ecx
    mov rdi,r14
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov ebx,[rsp+SV_N]
    mov ecx,[rsp+SV_I]
    mov edx,ebx
    imul edx,DEC_SIZE
    add rdx,r12
    movsxd rsi,ecx
    mov [rdx+S_CH0+D_VAD+rsi*4],eax
    inc ecx
    jmp .vadi
.vaddone:
    mov [rsp+SV_N],ebx
    mov rdi,r14
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov ebx,[rsp+SV_N]
    mov edx,ebx
    imul edx,DEC_SIZE
    mov [r12+S_CH0+rdx+D_LBRR_FLAG],eax
    inc ebx
    jmp .vadn
.lbrrflags:
    xor ebx,ebx
.lbrrn:
    cmp ebx,[rsp+SV_NCH]
    jge .lbrrskip
    mov eax,ebx
    imul eax,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rax
    lea rdi,[r8+D_LBRR_FLAGS]
    xor eax,eax
    mov ecx,3
    rep stosd
    cmp dword [r8+D_LBRR_FLAG],0
    je .lbrrnext
    cmp dword [r8+D_FRAMES_PP],1
    jne .lbrrmulti
    mov dword [r8+D_LBRR_FLAGS],1
    jmp .lbrrnext
.lbrrmulti:
    mov [rsp+SV_N],ebx
    mov rdi,r14
    cmp dword [r8+D_FRAMES_PP],2
    jne .f3
    lea rsi,[rel sauti_silk_lbrr_flags2_icdf]
    jmp .gotf
.f3:
    lea rsi,[rel sauti_silk_lbrr_flags3_icdf]
.gotf:
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    inc eax
    mov ebx,[rsp+SV_N]
    mov edx,ebx
    imul edx,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rdx
    xor ecx,ecx
.symlp:
    cmp ecx,[r8+D_FRAMES_PP]
    jge .lbrrnext
    mov esi,eax
    sar esi,cl
    and esi,1
    movsxd rdi,ecx
    mov [r8+D_LBRR_FLAGS+rdi*4],esi
    inc ecx
    jmp .symlp
.lbrrnext:
    inc ebx
    jmp .lbrrn
.lbrrskip:
    cmp dword [rsp+SV_LOST],SILK_NORMAL
    jne .afterhdr
    xor ecx,ecx
.skipi:
    cmp ecx,[r12+S_CH0+D_FRAMES_PP]
    jge .afterhdr
    xor ebx,ebx
.skipn:
    cmp ebx,[rsp+SV_NCH]
    jge .skipinext
    mov eax,ebx
    imul eax,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rax
    movsxd rdx,ecx
    cmp dword [r8+D_LBRR_FLAGS+rdx*4],0
    je .skipnnext
    cmp dword [rsp+SV_NCH],2
    jne .skipcond
    test ebx,ebx
    jnz .skipcond
    mov [rsp+SV_I],ecx
    mov [rsp+SV_N],ebx
    mov rdi,r14
    lea rsi,[rsp+MS_PRED]
    call sauti_opus_silk_stereo_decode_pred_asm wrt ..plt
    mov ecx,[rsp+SV_I]
    movsxd rdx,ecx
    cmp dword [r12+S_CH1+D_LBRR_FLAGS+rdx*4],0
    jne .skipreload
    mov rdi,r14
    lea rsi,[rel sauti_silk_stereo_only_mid_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [rsp+SV_DOM],eax
.skipreload:
    mov ecx,[rsp+SV_I]
    mov ebx,[rsp+SV_N]
.skipcond:
    mov eax,ebx
    imul eax,DEC_SIZE
    lea rdi,[r12+S_CH0]
    add rdi,rax
    mov r8d,CODE_INDEP
    test ecx,ecx
    jle .gotskipcond
    mov eax,ecx
    dec eax
    movsxd rax,eax
    cmp dword [rdi+D_LBRR_FLAGS+rax*4],0
    je .gotskipcond
    mov r8d,CODE_COND
.gotskipcond:
    mov [rsp+SV_I],ecx
    mov [rsp+SV_N],ebx
    mov rsi,r14
    mov edx,ecx
    mov ecx,1
    call sauti_opus_silk_decode_indices_asm wrt ..plt
    mov ebx,[rsp+SV_N]
    mov eax,ebx
    imul eax,DEC_SIZE
    lea r8,[r12+S_CH0]
    add r8,rax
    mov rdi,r14
    lea rsi,[rsp+PULSES]
    movsx edx,byte [r8+D_IX_SIG]
    movsx ecx,byte [r8+D_IX_QOFF]
    mov r8d,[r8+D_FRAMELEN]
    call sauti_opus_silk_decode_pulses_asm wrt ..plt
    mov ecx,[rsp+SV_I]
    mov ebx,[rsp+SV_N]
.skipnnext:
    inc ebx
    jmp .skipn
.skipinext:
    inc ecx
    jmp .skipi
.afterhdr:
    cmp dword [rsp+SV_NCH],2
    jne .midside
    mov eax,[rsp+SV_LOST]
    cmp eax,SILK_NORMAL
    je .stpred
    cmp eax,SILK_LBRR
    jne .stprev
    mov eax,[r12+S_CH0+D_FRAMES_DEC]
    movsxd rax,eax
    cmp dword [r12+S_CH0+D_LBRR_FLAGS+rax*4],1
    jne .stprev
.stpred:
    mov rdi,r14
    lea rsi,[rsp+MS_PRED]
    call sauti_opus_silk_stereo_decode_pred_asm wrt ..plt
    cmp dword [rsp+SV_LOST],SILK_NORMAL
    jne .stlbrr
    mov eax,[r12+S_CH0+D_FRAMES_DEC]
    movsxd rax,eax
    cmp dword [r12+S_CH1+D_VAD+rax*4],0
    je .stmid
    jmp .stmid0
.stlbrr:
    mov eax,[r12+S_CH0+D_FRAMES_DEC]
    movsxd rax,eax
    cmp dword [r12+S_CH1+D_LBRR_FLAGS+rax*4],0
    jne .stmid0
.stmid:
    mov rdi,r14
    lea rsi,[rel sauti_silk_stereo_only_mid_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [rsp+SV_DOM],eax
    jmp .midside
.stmid0:
    mov dword [rsp+SV_DOM],0
    jmp .midside
.stprev:
    movsx eax,word [r12+S_PRED]
    mov [rsp+MS_PRED],eax
    movsx eax,word [r12+S_PRED+2]
    mov [rsp+MS_PRED+4],eax
.midside:
    cmp dword [rsp+SV_NCH],2
    jne .hasside
    cmp dword [rsp+SV_DOM],0
    jne .hasside
    cmp dword [r12+S_PREV_MID],1
    jne .hasside
    lea rdi,[r12+S_CH1+D_OUTBUF]
    xor eax,eax
    mov ecx,OUTBUF_BYTES
    shr ecx,2
    rep stosd
    lea rdi,[r12+S_CH1+D_SLPC]
    xor eax,eax
    mov ecx,SLPC_BYTES
    shr ecx,2
    rep stosd
    mov dword [r12+S_CH1+D_LAG_PREV],100
    mov byte [r12+S_CH1+D_LASTGAIN],10
    mov dword [r12+S_CH1+D_PREV_SIG],TYPE_NO_VAD
    mov dword [r12+S_CH1+D_FIRST],1
.hasside:
    cmp dword [rsp+SV_LOST],SILK_NORMAL
    jne .haslost
    mov eax,[rsp+SV_DOM]
    xor eax,1
    and eax,1
    mov [rsp+SV_HAS],eax
    jmp .framelp
.haslost:
    xor eax,eax
    cmp dword [r12+S_PREV_MID],0
    je .has1
    cmp dword [rsp+SV_NCH],2
    jne .hasstore
    cmp dword [rsp+SV_LOST],SILK_LBRR
    jne .hasstore
    mov ecx,[r12+S_CH1+D_FRAMES_DEC]
    movsxd rcx,ecx
    cmp dword [r12+S_CH1+D_LBRR_FLAGS+rcx*4],1
    jne .hasstore
.has1:
    mov eax,1
.hasstore:
    mov [rsp+SV_HAS],eax
.framelp:
    xor ebx,ebx
.fn:
    cmp ebx,[rsp+SV_NCH]
    jge .fdone
    test ebx,ebx
    jz .doframe
    cmp dword [rsp+SV_HAS],0
    je .zframe
.doframe:
    mov eax,[r12+S_CH0+D_FRAMES_DEC]
    sub eax,ebx
    mov edx,CODE_INDEP
    test eax,eax
    jle .gotcond
    cmp dword [rsp+SV_LOST],SILK_LBRR
    jne .condnorm
    dec eax
    movsxd rax,eax
    mov ecx,ebx
    imul ecx,DEC_SIZE
    add rcx,r12
    cmp dword [rcx+S_CH0+D_LBRR_FLAGS+rax*4],0
    je .gotcond
    mov edx,CODE_COND
    jmp .gotcond
.condnorm:
    test ebx,ebx
    jle .condcond
    cmp dword [r12+S_PREV_MID],0
    je .condcond
    mov edx,CODE_INDEP_NLTP
    jmp .gotcond
.condcond:
    mov edx,CODE_COND
.gotcond:
    mov [rsp+SV_COND],edx
    mov eax,ebx
    imul eax,DEC_SIZE
    lea rdi,[r12+S_CH0]
    add rdi,rax
    mov rsi,r14
    mov eax,ebx
    imul eax,eax,TMP_STRIDE
    lea rdx,[rsp+TMP0]
    add rdx,rax
    add rdx,4
    mov ecx,[rsp+SV_LOST]
    mov r8d,[rsp+SV_COND]
    mov [rsp+SV_N],ebx
    call sauti_opus_silk_decode_frame_asm wrt ..plt
    mov ebx,[rsp+SV_N]
    mov eax,ebx
    imul eax,DEC_SIZE
    mov eax,[r12+S_CH0+rax+D_FRAMELEN]
    mov [rsp+SV_NS],eax
    jmp .incn
.zframe:
    mov eax,ebx
    imul eax,eax,TMP_STRIDE
    lea rdi,[rsp+TMP0]
    add rdi,rax
    add rdi,4
    xor eax,eax
    mov ecx,[r12+S_CH0+D_FRAMELEN]
    rep stosw
.incn:
    mov eax,ebx
    imul eax,DEC_SIZE
    inc dword [r12+S_CH0+rax+D_FRAMES_DEC]
    inc ebx
    jmp .fn
.fdone:
    cmp dword [rsp+SV_NS],0
    jne .gotns
    mov eax,[r12+S_CH0+D_FRAMELEN]
    mov [rsp+SV_NS],eax
.gotns:
    cmp dword [r13+CTL_API],2
    jne .copymid
    cmp dword [rsp+SV_NCH],2
    jne .copymid
    lea rdi,[r12+S_PRED]
    lea rsi,[rsp+TMP0]
    lea rdx,[rsp+TMP0+TMP_STRIDE]
    lea rcx,[rsp+MS_PRED]
    mov r8d,[r12+S_CH0+D_FSKHZ]
    mov r9d,[rsp+SV_NS]
    call sauti_opus_silk_stereo_ms_to_lr_asm wrt ..plt
    jmp .nsamples
.copymid:
    mov eax,[r12+S_MID]
    mov [rsp+TMP0],eax
    mov ecx,[rsp+SV_NS]
    mov eax,[rsp+TMP0+rcx*2]
    mov [r12+S_MID],eax
.nsamples:
    mov eax,[rsp+SV_NS]
    imul eax,48
    xor edx,edx
    mov ecx,[r12+S_CH0+D_FSKHZ]
    div ecx
    mov rdx,[rsp+SV_SAMPLES]
    mov [rdx],eax                   ; *samples
    xor ebx,ebx                     ; n
    mov eax,[r13+CTL_API]
    cmp eax,[rsp+SV_NCH]
    cmovg eax,[rsp+SV_NCH]
    mov [rsp+SV_I],eax              ; nlim
.resn:
    cmp ebx,[rsp+SV_I]
    jge .resdone
    cmp dword [r13+CTL_API],2
    jne .respcm
    lea rsi,[rsp+OUT2]
    jmp .rescall
.respcm:
    mov rsi,r15
.rescall:
    mov eax,ebx
    imul eax,DEC_SIZE
    lea rdi,[r12+S_CH0+rax+D_RESAMP]
    mov eax,ebx
    imul eax,eax,TMP_STRIDE
    lea rdx,[rsp+TMP0]
    add rdx,rax
    add rdx,2                       ; &tmp[n][1]
    mov ecx,[rsp+SV_NS]
    mov [rsp+SV_N],ebx
    call sauti_opus_silk_resample_asm wrt ..plt
    mov ebx,[rsp+SV_N]
    cmp dword [r13+CTL_API],2
    jne .resnext
    mov rdx,[rsp+SV_SAMPLES]
    mov ecx,[rdx]                   ; *samples
    xor eax,eax
.ilv:
    cmp eax,ecx
    jge .resnext
    mov esi,eax
    add esi,esi
    add esi,ebx
    movsxd rsi,esi
    movzx edx,word [rsp+OUT2+rax*2]
    mov [r15+rsi*2],dx
    inc eax
    jmp .ilv
.resnext:
    inc ebx
    jmp .resn
.resdone:
    cmp dword [r13+CTL_API],2
    jne .lostgain
    cmp dword [rsp+SV_NCH],1
    jne .lostgain
    cmp dword [rsp+SV_STM],0
    je .dupmono
    lea rdi,[r12+S_CH1+D_RESAMP]
    lea rsi,[rsp+OUT2]
    lea rdx,[rsp+TMP0+2]
    mov ecx,[rsp+SV_NS]
    call sauti_opus_silk_resample_asm wrt ..plt
    mov rdx,[rsp+SV_SAMPLES]
    mov ecx,[rdx]
    xor eax,eax
.ilv1:
    cmp eax,ecx
    jge .lostgain
    mov esi,eax
    add esi,esi
    inc esi
    movsxd rsi,esi
    movzx edx,word [rsp+OUT2+rax*2]
    mov [r15+rsi*2],dx
    inc eax
    jmp .ilv1
.dupmono:
    mov rdx,[rsp+SV_SAMPLES]
    mov ecx,[rdx]
    xor eax,eax
.duplp:
    cmp eax,ecx
    jge .lostgain
    mov esi,eax
    add esi,esi
    movsxd rsi,esi
    mov dx,[r15+rsi*2]
    mov [r15+rsi*2+2],dx
    inc eax
    jmp .duplp
.lostgain:
    cmp dword [rsp+SV_LOST],SILK_LOST
    jne .sprev
    xor ebx,ebx
.lg:
    cmp ebx,[rsp+SV_NCH]
    jge .ok
    mov eax,ebx
    imul eax,DEC_SIZE
    mov byte [r12+S_CH0+rax+D_LASTGAIN],10
    inc ebx
    jmp .lg
.sprev:
    mov eax,[rsp+SV_DOM]
    mov [r12+S_PREV_MID],eax
.ok:
    mov eax,1
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
.fail:
    xor eax,eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
