; SILK decode_frame + set_fs + dec_reset (RFC 6716 §4.2). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_decode_frame_asm
global sauti_opus_silk_set_fs_asm
global sauti_opus_silk_dec_reset_asm
extern sauti_opus_silk_decode_indices_asm
extern sauti_opus_silk_decode_pulses_asm
extern sauti_opus_silk_decode_parameters_asm
extern sauti_opus_silk_decode_core_asm
extern sauti_opus_silk_plc_asm
extern sauti_opus_silk_plc_reset_asm
extern sauti_opus_silk_plc_glue_frames_asm
extern sauti_opus_silk_cng_asm
extern sauti_opus_silk_cng_reset_asm
extern sauti_opus_silk_resampler_init_asm
extern sauti_silk_pitch_contour_icdf
extern sauti_silk_pitch_contour_nb_icdf
extern sauti_silk_pitch_contour_10ms_icdf
extern sauti_silk_pitch_contour_10ms_nb_icdf
extern sauti_silk_uniform4_icdf
extern sauti_silk_uniform6_icdf
extern sauti_silk_uniform8_icdf
extern sauti_silk_nlsf_cb1_nbmb_q8
extern sauti_silk_nlsf_cb1_nbmb_wght_q9
extern sauti_silk_nlsf_cb1_nbmb_icdf
extern sauti_silk_nlsf_pred_nbmb_q8
extern sauti_silk_nlsf_cb2_nbmb_select
extern sauti_silk_nlsf_cb2_nbmb_icdf
extern sauti_silk_nlsf_delta_min_nbmb_q15
extern sauti_silk_nlsf_cb1_wb_q8
extern sauti_silk_nlsf_cb1_wb_wght_q9
extern sauti_silk_nlsf_cb1_wb_icdf
extern sauti_silk_nlsf_pred_wb_q8
extern sauti_silk_nlsf_cb2_wb_select
extern sauti_silk_nlsf_cb2_wb_icdf
extern sauti_silk_nlsf_delta_min_wb_q15

DEC_SIZE        equ 4136
OUTBUF_BYTES    equ 960
SLPC_BYTES      equ 64
CTRL_SIZE       equ 140
PULSES_BYTES    equ 640
MAX_NB_SUBFR    equ 4
MIN_LPC_ORDER   equ 10
MAX_LPC_ORDER   equ 16
SUBFR_MS        equ 5
LTP_MEM_MS      equ 20
TYPE_NO_VAD     equ 0
SILK_NORMAL     equ 0
SILK_LBRR       equ 2

D_PREVGAIN      equ 0
D_SLPC          equ 1284
D_OUTBUF        equ 1348
D_LAG_PREV      equ 2308
D_LASTGAIN      equ 2312
D_FSKHZ         equ 2316
D_FSAPI         equ 2320
D_NBSUBFR       equ 2324
D_FRAMELEN      equ 2328
D_SUBFR         equ 2332
D_LTP_MEM       equ 2336
D_LPCORDER      equ 2340
D_FIRST         equ 2376
D_PITCHLAG_ICDF equ 2384
D_PITCHCONT_ICDF equ 2392
D_FRAMES_DEC    equ 2400
D_LBRR_FLAGS    equ 2432
D_RESAMP        equ 2444
D_NLSFCB        equ 2600
D_IX_SIG        equ 2637
D_IX_QOFF       equ 2638
D_LOSSCNT       equ 4032
D_PREV_SIG      equ 4036

PULSES          equ 0
CTRL            equ 640
SV_D            equ 800
SV_RD           equ 808
SV_OUT          equ 816
SV_LOST         equ 824
SV_COND         equ 828
SV_L            equ 832
FRAME_DF        equ 848

section .rodata
align 8
cb_nb_mb:
    dw 32, 10, 11796, 356
    dq sauti_silk_nlsf_cb1_nbmb_q8
    dq sauti_silk_nlsf_cb1_nbmb_wght_q9
    dq sauti_silk_nlsf_cb1_nbmb_icdf
    dq sauti_silk_nlsf_pred_nbmb_q8
    dq sauti_silk_nlsf_cb2_nbmb_select
    dq sauti_silk_nlsf_cb2_nbmb_icdf
    dq sauti_silk_nlsf_delta_min_nbmb_q15
cb_wb:
    dw 32, 16, 9830, 427
    dq sauti_silk_nlsf_cb1_wb_q8
    dq sauti_silk_nlsf_cb1_wb_wght_q9
    dq sauti_silk_nlsf_cb1_wb_icdf
    dq sauti_silk_nlsf_pred_wb_q8
    dq sauti_silk_nlsf_cb2_wb_select
    dq sauti_silk_nlsf_cb2_wb_icdf
    dq sauti_silk_nlsf_delta_min_wb_q15

section .text

; rdi=d rsi=out
shift_outbuf:
    push rbx
    push r12
    push r13
    mov r12,rdi
    mov r13,rsi
    cld
    lea rdi,[r12+D_OUTBUF]
    mov eax,[r12+D_FRAMELEN]
    lea rsi,[rdi+rax*2]
    mov ecx,[r12+D_LTP_MEM]
    sub ecx,eax
    rep movsw
    mov rsi,r13
    mov ecx,[r12+D_FRAMELEN]
    rep movsw
    pop r13
    pop r12
    pop rbx
    ret

; rdi=d
sauti_opus_silk_dec_reset_asm:
    push rbx
    mov rbx,rdi
    cld
    xor eax,eax
    mov ecx,DEC_SIZE
    rep stosb
    mov dword [rbx+D_FIRST],1
    mov dword [rbx+D_PREVGAIN],65536
    mov rdi,rbx
    call sauti_opus_silk_cng_reset_asm wrt ..plt
    mov rdi,rbx
    call sauti_opus_silk_plc_reset_asm wrt ..plt
    pop rbx
    ret

; rdi=d esi=fs_khz edx=fs_api_hz -> eax
sauti_opus_silk_set_fs_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,8
    mov r12,rdi
    mov r13d,esi
    mov r14d,edx
    mov eax,SUBFR_MS
    imul eax,r13d
    mov [r12+D_SUBFR],eax
    imul eax,[r12+D_NBSUBFR]
    mov r15d,eax                    ; frame_length
    cmp [r12+D_FSKHZ],r13d
    jne .reinit
    cmp [r12+D_FSAPI],r14d
    je .checkfl
.reinit:
    lea rdi,[r12+D_RESAMP]
    mov esi,r13d
    imul esi,1000
    call sauti_opus_silk_resampler_init_asm wrt ..plt
    test eax,eax
    jz .fail
    mov [r12+D_FSAPI],r14d
.checkfl:
    cmp [r12+D_FSKHZ],r13d
    jne .retune
    cmp [r12+D_FRAMELEN],r15d
    je .ok
.retune:
    cmp r13d,8
    jne .not8
    cmp dword [r12+D_NBSUBFR],MAX_NB_SUBFR
    jne .c10nb
    lea rax,[rel sauti_silk_pitch_contour_nb_icdf]
    jmp .gotc
.c10nb:
    lea rax,[rel sauti_silk_pitch_contour_10ms_nb_icdf]
    jmp .gotc
.not8:
    cmp dword [r12+D_NBSUBFR],MAX_NB_SUBFR
    jne .c10
    lea rax,[rel sauti_silk_pitch_contour_icdf]
    jmp .gotc
.c10:
    lea rax,[rel sauti_silk_pitch_contour_10ms_icdf]
.gotc:
    mov [r12+D_PITCHCONT_ICDF],rax
    cmp [r12+D_FSKHZ],r13d
    je .setfl
    mov eax,LTP_MEM_MS
    imul eax,r13d
    mov [r12+D_LTP_MEM],eax
    cmp r13d,8
    je .nb
    cmp r13d,12
    je .nb
    mov dword [r12+D_LPCORDER],MAX_LPC_ORDER
    lea rax,[rel cb_wb]
    mov [r12+D_NLSFCB],rax
    jmp .lagicdf
.nb:
    mov dword [r12+D_LPCORDER],MIN_LPC_ORDER
    lea rax,[rel cb_nb_mb]
    mov [r12+D_NLSFCB],rax
.lagicdf:
    cmp r13d,16
    je .u8
    cmp r13d,12
    je .u6
    lea rax,[rel sauti_silk_uniform4_icdf]
    jmp .gotlag
.u8:
    lea rax,[rel sauti_silk_uniform8_icdf]
    jmp .gotlag
.u6:
    lea rax,[rel sauti_silk_uniform6_icdf]
.gotlag:
    mov [r12+D_PITCHLAG_ICDF],rax
    mov dword [r12+D_FIRST],1
    mov dword [r12+D_LAG_PREV],100
    mov byte [r12+D_LASTGAIN],10
    mov dword [r12+D_PREV_SIG],TYPE_NO_VAD
    cld
    lea rdi,[r12+D_OUTBUF]
    xor eax,eax
    mov ecx,OUTBUF_BYTES
    shr ecx,2
    rep stosd
    lea rdi,[r12+D_SLPC]
    xor eax,eax
    mov ecx,SLPC_BYTES
    shr ecx,2
    rep stosd
.setfl:
    mov [r12+D_FSKHZ],r13d
    mov [r12+D_FRAMELEN],r15d
.ok:
    mov eax,1
    jmp .done
.fail:
    xor eax,eax
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=d rsi=rd rdx=out ecx=lost_flag r8d=cond_coding
sauti_opus_silk_decode_frame_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_DF
    and rsp,-16
    cld
    mov r12,rdi
    mov r13,rsi
    mov [rsp+SV_D],rdi
    mov [rsp+SV_RD],rsi
    mov [rsp+SV_OUT],rdx
    mov [rsp+SV_LOST],ecx
    mov [rsp+SV_COND],r8d
    mov eax,[r12+D_FRAMELEN]
    mov [rsp+SV_L],eax
    lea rdi,[rsp+CTRL]
    xor eax,eax
    mov ecx,CTRL_SIZE
    rep stosb
    cmp dword [rsp+SV_LOST],SILK_NORMAL
    je .decode
    cmp dword [rsp+SV_LOST],SILK_LBRR
    jne .lost
    mov eax,[r12+D_FRAMES_DEC]
    movsxd rax,eax
    cmp dword [r12+D_LBRR_FLAGS+rax*4],1
    jne .lost
.decode:
    mov rdi,r12
    mov rsi,r13
    mov edx,[r12+D_FRAMES_DEC]
    mov ecx,[rsp+SV_LOST]
    mov r8d,[rsp+SV_COND]
    call sauti_opus_silk_decode_indices_asm wrt ..plt
    mov rdi,r13
    lea rsi,[rsp+PULSES]
    movsx edx,byte [r12+D_IX_SIG]
    movsx ecx,byte [r12+D_IX_QOFF]
    mov r8d,[r12+D_FRAMELEN]
    call sauti_opus_silk_decode_pulses_asm wrt ..plt
    mov rdi,r12
    lea rsi,[rsp+CTRL]
    mov edx,[rsp+SV_COND]
    call sauti_opus_silk_decode_parameters_asm wrt ..plt
    mov rdi,r12
    lea rsi,[rsp+CTRL]
    mov rdx,[rsp+SV_OUT]
    lea rcx,[rsp+PULSES]
    call sauti_opus_silk_decode_core_asm wrt ..plt
    mov rdi,r12
    mov rsi,[rsp+SV_OUT]
    call shift_outbuf
    mov rdi,r12
    lea rsi,[rsp+CTRL]
    mov rdx,[rsp+SV_OUT]
    xor ecx,ecx
    call sauti_opus_silk_plc_asm wrt ..plt
    mov dword [r12+D_LOSSCNT],0
    movsx eax,byte [r12+D_IX_SIG]
    mov [r12+D_PREV_SIG],eax
    mov dword [r12+D_FIRST],0
    jmp .cng
.lost:
    mov rdi,r12
    lea rsi,[rsp+CTRL]
    mov rdx,[rsp+SV_OUT]
    mov ecx,1
    call sauti_opus_silk_plc_asm wrt ..plt
    mov rdi,r12
    mov rsi,[rsp+SV_OUT]
    call shift_outbuf
.cng:
    mov rdi,r12
    lea rsi,[rsp+CTRL]
    mov rdx,[rsp+SV_OUT]
    mov ecx,[rsp+SV_L]
    call sauti_opus_silk_cng_asm wrt ..plt
    mov rdi,r12
    mov rsi,[rsp+SV_OUT]
    mov edx,[rsp+SV_L]
    call sauti_opus_silk_plc_glue_frames_asm wrt ..plt
    mov eax,[r12+D_NBSUBFR]
    dec eax
    movsxd rax,eax
    mov eax,[rsp+CTRL+rax*4]
    mov [r12+D_LAG_PREV],eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
