; Opus packet parse + decoder glue (RFC 6716). Matches sauti_opus_decoder.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_packet_parse_asm
global sauti_opus_packet_samples_asm
global sauti_opus_decoder_new_asm
global sauti_opus_decoder_free_asm
global sauti_opus_decoder_reset_asm
global sauti_opus_decoder_decode_asm
global sauti_opus_decoder_decode_fec_asm
global sauti_opus_decoder_conceal_asm
extern sauti_opus_mem_zalloc
extern sauti_opus_mem_free
extern sauti_opus_range_init
extern sauti_opus_range_tell
extern sauti_opus_range_bit_logp
extern sauti_opus_range_uint
extern sauti_opus_celt_new_asm
extern sauti_opus_celt_free_asm
extern sauti_opus_celt_reset_asm
extern sauti_opus_celt_window_asm
extern sauti_opus_celt_decode_asm
extern sauti_opus_celt_conceal_asm
extern sauti_opus_silk_new_asm
extern sauti_opus_silk_free_asm
extern sauti_opus_silk_reset_asm
extern sauti_opus_silk_decode_asm

MODE_SILK       equ 1
MODE_HYBRID     equ 2
MODE_CELT       equ 3
BW_NB           equ 1
BW_MB           equ 2
BW_WB           equ 3
BW_SWB          equ 4
BW_FB           equ 5
F20             equ 960
F10             equ 480
F5              equ 240
F2_5            equ 120
DEC_SIZE        equ 104
PKT_SIZE        equ 520
RD_SIZE         equ 56
RD_STORAGE      equ 8

P_TOC           equ 0
P_MODE          equ 4
P_BW            equ 8
P_STEREO        equ 12
P_FRAMES        equ 16
P_FSAMP         equ 20
P_FRAME         equ 24
P_SIZE          equ 408
P_POFF          equ 504
P_CONS          equ 512

D_HAS           equ 24
D_CH            equ 28
D_CELT          equ 32
D_SILK          equ 40
D_CTL           equ 48
D_CTL_API       equ 48
D_CTL_INT       equ 52
D_CTL_RATE      equ 56
D_CTL_PAY       equ 60
D_MODE          equ 64
D_BW            equ 68
D_FSZ           equ 72
D_SCH           equ 76
D_PREV          equ 80
D_PREVRED       equ 84
D_PCMS          equ 88
D_WORK          equ 96

; packet_parse frame
PS_LEN          equ 0
PS_SELF         equ 8
PS_COUNT        equ 12
PS_CBR          equ 16
PS_PAD          equ 20
PS_LAST         equ 24
PS_TOC          equ 32
PS_CFG          equ 36
PS_BYTES        equ 40
PS_I            equ 44
PS_TMP          equ 48
PS_CH           equ 52
PS_P            equ 56
PS_SIZES        equ 64
FRAME_PARSE     equ 176

; decode_frame frame
SV_ST           equ 0
SV_DATA         equ 8
SV_LEN          equ 16
SV_PCM          equ 24
SV_FSZ          equ 32
SV_FEC          equ 36
SV_CH           equ 40
SV_AUDIO        equ 44
SV_MODE         equ 48
SV_BW           equ 52
SV_TRANS        equ 56
SV_START        equ 60
SV_RED          equ 64
SV_REDB         equ 68
SV_C2S          equ 72
SV_END          equ 76
SV_PT           equ 80
SV_RA           equ 88
SV_LOST         equ 96
SV_DEC          equ 100
SV_PCMP         equ 104
SV_OK           equ 112
SV_LM           equ 116
SV_SFS          equ 120
SV_WIN          equ 128
SV_LEFT         equ 136
SV_N            equ 140
SV_RET          equ 144
SV_I            equ 148
SV_C            equ 152
SV_RD           equ 160
SV_R2           equ 224
SV_SR           equ 288
SV_TMP          equ 352
SV_SIL          equ 2272
FRAME_DF        equ 2304

section .rodata
align 16
silk_dur:       dd 480,960,1920,2880
fone:           dd 1.0
f1_32768:       dd 0x38000000
silence:        db 0xFF,0xFF

section .text

; rdi=data rsi=len rdx=size* -> eax bytes or -1
parse_size:
    cmp rsi,1
    jb .bad
    movzx eax,byte [rdi]
    cmp eax,252
    jae .two
    mov [rdx],ax
    mov eax,1
    ret
.two:
    cmp rsi,2
    jb .bad
    movzx ecx,byte [rdi+1]
    shl ecx,2
    add ecx,eax
    mov [rdx],cx
    mov eax,2
    ret
.bad:
    mov word [rdx],-1
    mov eax,-1
    ret

; rdi=data rsi=len edx=self_delimited rcx=out -> eax 1/0
sauti_opus_packet_parse_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_PARSE
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov r14,rdi
    mov r15,rcx
    mov [r12+PS_LEN],rsi
    mov [r12+PS_SELF],edx
    xor eax,eax
    mov [r12+PS_CBR],eax
    mov [r12+PS_PAD],eax
    test rsi,rsi
    jz .fail
    mov rdi,r15
    xor eax,eax
    mov ecx,PKT_SIZE/8
    cld
    rep stosq
    movzx eax,byte [r13]
    inc r13
    mov [r12+PS_TOC],eax
    mov ecx,eax
    shr ecx,3
    mov [r12+PS_CFG],ecx
    mov [r15+P_TOC],al
    mov edx,eax
    shr edx,2
    and edx,1
    mov [r15+P_STEREO],edx
    cmp ecx,12
    jge .hyb
    mov dword [r15+P_MODE],MODE_SILK
    cmp ecx,4
    jge .mb
    mov dword [r15+P_BW],BW_NB
    jmp .sdur
.mb:
    cmp ecx,8
    jge .wb
    mov dword [r15+P_BW],BW_MB
    jmp .sdur
.wb:
    mov dword [r15+P_BW],BW_WB
.sdur:
    mov eax,ecx
    and eax,3
    lea r11,[rel silk_dur]
    mov eax,[r11+rax*4]
    mov [r15+P_FSAMP],eax
    jmp .tocsw
.hyb:
    cmp ecx,16
    jge .celt
    mov dword [r15+P_MODE],MODE_HYBRID
    cmp ecx,14
    jge .hfb
    mov dword [r15+P_BW],BW_SWB
    jmp .hfs
.hfb:
    mov dword [r15+P_BW],BW_FB
.hfs:
    test ecx,1
    jnz .h960
    mov dword [r15+P_FSAMP],480
    jmp .tocsw
.h960:
    mov dword [r15+P_FSAMP],960
    jmp .tocsw
.celt:
    mov dword [r15+P_MODE],MODE_CELT
    mov eax,ecx
    sub eax,16
    shr eax,2
    cmp eax,0
    je .cnb
    cmp eax,1
    je .cwb
    cmp eax,2
    je .cswb
    mov dword [r15+P_BW],BW_FB
    jmp .cfs
.cnb:
    mov dword [r15+P_BW],BW_NB
    jmp .cfs
.cwb:
    mov dword [r15+P_BW],BW_WB
    jmp .cfs
.cswb:
    mov dword [r15+P_BW],BW_SWB
.cfs:
    mov eax,ecx
    and eax,3
    mov edx,120
    mov ecx,eax
    shl edx,cl
    mov [r15+P_FSAMP],edx
.tocsw:
    dec qword [r12+PS_LEN]
    mov rax,[r12+PS_LEN]
    mov [r12+PS_LAST],rax
    mov eax,[r12+PS_TOC]
    and eax,3
    cmp eax,0
    je .c0
    cmp eax,1
    je .c1
    cmp eax,2
    je .c2
    jmp .c3
.c0:
    mov dword [r12+PS_COUNT],1
    jmp .afterc
.c1:
    mov dword [r12+PS_COUNT],2
    mov dword [r12+PS_CBR],1
    cmp dword [r12+PS_SELF],0
    jne .afterc
    test qword [r12+PS_LEN],1
    jnz .fail
    mov rax,[r12+PS_LEN]
    shr rax,1
    mov [r12+PS_LAST],rax
    mov [r12+PS_SIZES],ax
    jmp .afterc
.c2:
    mov dword [r12+PS_COUNT],2
    mov rdi,r13
    mov rsi,[r12+PS_LEN]
    lea rdx,[r12+PS_SIZES]
    call parse_size
    cmp eax,0
    jl .fail
    mov [r12+PS_BYTES],eax
    movsxd rax,eax
    sub [r12+PS_LEN],rax
    movsx eax,word [r12+PS_SIZES]
    test eax,eax
    js .fail
    movsxd rax,eax
    cmp rax,[r12+PS_LEN]
    ja .fail
    movsxd rax,dword [r12+PS_BYTES]
    add r13,rax
    movsx rax,word [r12+PS_SIZES]
    mov rcx,[r12+PS_LEN]
    sub rcx,rax
    mov [r12+PS_LAST],rcx
    jmp .afterc
.c3:
    cmp qword [r12+PS_LEN],1
    jb .fail
    movzx eax,byte [r13]
    inc r13
    mov [r12+PS_CH],eax
    and eax,0x3F
    mov [r12+PS_COUNT],eax
    cmp eax,0
    jle .fail
    imul eax,[r15+P_FSAMP]
    cmp eax,5760
    jg .fail
    dec qword [r12+PS_LEN]
    test dword [r12+PS_CH],0x40
    jz .nopad
.padlp:
    cmp qword [r12+PS_LEN],0
    je .fail
    movzx eax,byte [r13]
    inc r13
    dec qword [r12+PS_LEN]
    mov [r12+PS_P],eax
    cmp eax,255
    jne .padt
    mov eax,254
.padt:
    mov [r12+PS_TMP],eax
    movsxd rax,eax
    cmp rax,[r12+PS_LEN]
    ja .fail
    sub [r12+PS_LEN],rax
    mov eax,[r12+PS_TMP]
    add [r12+PS_PAD],eax
    cmp dword [r12+PS_P],255
    je .padlp
.nopad:
    mov eax,[r12+PS_CH]
    test eax,0x80
    setz al
    movzx eax,al
    mov [r12+PS_CBR],eax
    cmp dword [r12+PS_CBR],0
    jne .c3cbr
    mov rax,[r12+PS_LEN]
    mov [r12+PS_LAST],rax
    xor ebx,ebx
.c3vbr:
    mov eax,[r12+PS_COUNT]
    dec eax
    cmp ebx,eax
    jge .afterc
    mov rdi,r13
    mov rsi,[r12+PS_LEN]
    mov eax,ebx
    lea rdx,[r12+PS_SIZES]
    lea rdx,[rdx+rax*2]
    call parse_size
    cmp eax,0
    jl .fail
    mov [r12+PS_BYTES],eax
    movsxd rax,eax
    sub [r12+PS_LEN],rax
    mov eax,ebx
    movsx eax,word [r12+PS_SIZES+rax*2]
    test eax,eax
    js .fail
    movsxd rax,eax
    cmp rax,[r12+PS_LEN]
    ja .fail
    movsxd rax,dword [r12+PS_BYTES]
    add r13,rax
    movsxd rax,dword [r12+PS_BYTES]
    mov ecx,ebx
    movsx rcx,word [r12+PS_SIZES+rcx*2]
    add rax,rcx
    cmp rax,[r12+PS_LAST]
    ja .fail
    sub [r12+PS_LAST],rax
    inc ebx
    jmp .c3vbr
.c3cbr:
    cmp dword [r12+PS_SELF],0
    jne .afterc
    mov eax,[r12+PS_COUNT]
    movsxd rcx,eax
    xor edx,edx
    mov rax,[r12+PS_LEN]
    div rcx
    mov [r12+PS_LAST],rax
    imul rax,rcx
    cmp rax,[r12+PS_LEN]
    jne .fail
    xor ebx,ebx
.c3cset:
    mov eax,[r12+PS_COUNT]
    dec eax
    cmp ebx,eax
    jge .afterc
    mov ax,[r12+PS_LAST]
    mov ecx,ebx
    mov [r12+PS_SIZES+rcx*2],ax
    inc ebx
    jmp .c3cset
.afterc:
    cmp dword [r12+PS_SELF],0
    je .noself
    mov eax,[r12+PS_COUNT]
    dec eax
    lea rdx,[r12+PS_SIZES]
    lea rdx,[rdx+rax*2]
    mov rdi,r13
    mov rsi,[r12+PS_LEN]
    call parse_size
    cmp eax,0
    jl .fail
    mov [r12+PS_BYTES],eax
    movsxd rax,eax
    sub [r12+PS_LEN],rax
    mov eax,[r12+PS_COUNT]
    dec eax
    movsx eax,word [r12+PS_SIZES+rax*2]
    test eax,eax
    js .fail
    movsxd rax,eax
    cmp rax,[r12+PS_LEN]
    ja .fail
    movsxd rax,dword [r12+PS_BYTES]
    add r13,rax
    cmp dword [r12+PS_CBR],0
    je .selfvbr
    mov eax,[r12+PS_COUNT]
    dec eax
    movsx eax,word [r12+PS_SIZES+rax*2]
    movsxd rax,eax
    movsxd rcx,dword [r12+PS_COUNT]
    imul rax,rcx
    cmp rax,[r12+PS_LEN]
    ja .fail
    xor ebx,ebx
.selfc:
    mov eax,[r12+PS_COUNT]
    dec eax
    cmp ebx,eax
    jge .fill
    mov ecx,[r12+PS_COUNT]
    dec ecx
    mov ax,[r12+PS_SIZES+rcx*2]
    mov ecx,ebx
    mov [r12+PS_SIZES+rcx*2],ax
    inc ebx
    jmp .selfc
.selfvbr:
    movsxd rax,dword [r12+PS_BYTES]
    mov ecx,[r12+PS_COUNT]
    dec ecx
    movsx rcx,word [r12+PS_SIZES+rcx*2]
    add rax,rcx
    cmp rax,[r12+PS_LAST]
    ja .fail
    jmp .fill
.noself:
    cmp qword [r12+PS_LAST],1275
    ja .fail
    mov eax,[r12+PS_COUNT]
    dec eax
    mov cx,[r12+PS_LAST]
    mov [r12+PS_SIZES+rax*2],cx
.fill:
    mov rax,r13
    sub rax,r14
    mov [r15+P_POFF],rax
    mov eax,[r12+PS_COUNT]
    mov [r15+P_FRAMES],eax
    xor ebx,ebx
.flp:
    cmp ebx,[r12+PS_COUNT]
    jge .fld
    movsxd rax,ebx
    mov [r15+P_FRAME+rax*8],r13
    mov cx,[r12+PS_SIZES+rax*2]
    mov [r15+P_SIZE+rax*2],cx
    movsx rax,cx
    add r13,rax
    inc ebx
    jmp .flp
.fld:
    mov rax,r13
    sub rax,r14
    movsxd rcx,dword [r12+PS_PAD]
    add rax,rcx
    mov [r15+P_CONS],rax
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

; rdi=data rsi=len -> eax
sauti_opus_packet_samples_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    sub rsp,PKT_SIZE+16
    and rsp,-16
    mov r12,rsp
    xor edx,edx
    mov rcx,r12
    call sauti_opus_packet_parse_asm
    test eax,eax
    jz .z
    mov eax,[r12+P_FRAMES]
    imul eax,[r12+P_FSAMP]
    jmp .leave
.z:
    xor eax,eax
.leave:
    lea rsp,[rbp-16]
    pop r12
    pop rbx
    pop rbp
    ret

; edi=bw -> eax
celt_end_band:
    cmp edi,BW_NB
    je .b13
    cmp edi,BW_MB
    je .b17
    cmp edi,BW_WB
    je .b17
    cmp edi,BW_SWB
    je .b19
    mov eax,21
    ret
.b13:
    mov eax,13
    ret
.b17:
    mov eax,17
    ret
.b19:
    mov eax,19
    ret

; edi=samples -> eax
celt_lm:
    xor eax,eax
.lp:
    mov ecx,eax
    mov edx,F2_5
    shl edx,cl
    cmp edx,edi
    jge .d
    inc eax
    jmp .lp
.d:
    ret

; rdi=in1 rsi=in2 rdx=out ecx=overlap r8d=channels r9=window
smooth_fade:
    push rbx
    xor r10d,r10d
.c:
    cmp r10d,r8d
    jge .done
    xor ebx,ebx
.i:
    cmp ebx,ecx
    jge .id
    movss xmm0,[r9+rbx*4]
    mulss xmm0,xmm0
    mov eax,ebx
    imul eax,r8d
    add eax,r10d
    movsxd rax,eax
    movss xmm1,[rsi+rax*4]
    mulss xmm1,xmm0
    movss xmm2,[rel fone]
    subss xmm2,xmm0
    mulss xmm2,[rdi+rax*4]
    addss xmm1,xmm2
    movss [rdx+rax*4],xmm1
    inc ebx
    jmp .i
.id:
    inc r10d
    jmp .c
.done:
    pop rbx
    ret

; rdi=st rsi=data edx=len rcx=pcm r8d=frame_size r9d=decode_fec -> eax samples or <0
decode_frame:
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
    mov r12,rsp
    mov r13,rdi
    mov [r12+SV_ST],rdi
    mov [r12+SV_DATA],rsi
    mov [r12+SV_LEN],edx
    mov [r12+SV_PCM],rcx
    mov [r12+SV_FSZ],r8d
    mov [r12+SV_FEC],r9d
    mov eax,[r13+D_CH]
    mov [r12+SV_CH],eax
    xor eax,eax
    mov [r12+SV_TRANS],eax
    mov [r12+SV_START],eax
    mov [r12+SV_RED],eax
    mov [r12+SV_REDB],eax
    mov [r12+SV_C2S],eax
    mov qword [r12+SV_PT],0
    mov qword [r12+SV_RA],0
    lea rdi,[r12+SV_RD]
    xor eax,eax
    mov ecx,RD_SIZE/8
    rep stosq
    cmp dword [r12+SV_FSZ],F2_5
    jl .err
    cmp dword [r12+SV_FSZ],5760
    jle .fsok
    mov dword [r12+SV_FSZ],5760
.fsok:
    cmp dword [r12+SV_LEN],1
    jg .havelen
    mov qword [r12+SV_DATA],0
    mov eax,[r12+SV_FSZ]
    cmp eax,[r13+D_FSZ]
    jle .dtxx
    mov eax,[r13+D_FSZ]
.dtxx:
    mov [r12+SV_FSZ],eax
.havelen:
    cmp qword [r12+SV_DATA],0
    je .nodata
    mov eax,[r13+D_FSZ]
    mov [r12+SV_AUDIO],eax
    mov eax,[r13+D_MODE]
    mov [r12+SV_MODE],eax
    mov eax,[r13+D_BW]
    mov [r12+SV_BW],eax
    lea rdi,[r12+SV_RD]
    mov rsi,[r12+SV_DATA]
    mov edx,[r12+SV_LEN]
    call sauti_opus_range_init wrt ..plt
    jmp .gotmode
.nodata:
    mov eax,[r12+SV_FSZ]
    mov [r12+SV_AUDIO],eax
    cmp dword [r13+D_PREVRED],0
    je .useprev
    mov dword [r12+SV_MODE],MODE_CELT
    jmp .bw0
.useprev:
    mov eax,[r13+D_PREV]
    mov [r12+SV_MODE],eax
.bw0:
    mov dword [r12+SV_BW],0
    cmp dword [r12+SV_MODE],0
    jne .hasmode
    mov ecx,[r12+SV_AUDIO]
    imul ecx,[r12+SV_CH]
    mov rdi,[r12+SV_PCM]
    xor eax,eax
    rep stosd
    mov eax,[r12+SV_AUDIO]
    jmp .leave
.hasmode:
    cmp dword [r12+SV_AUDIO],F20
    jle .smalla
    mov eax,[r12+SV_AUDIO]
    mov [r12+SV_LEFT],eax
.split:
    cmp dword [r12+SV_LEFT],0
    jle .splitd
    mov eax,[r12+SV_LEFT]
    cmp eax,F20
    jle .sn
    mov eax,F20
.sn:
    mov [r12+SV_N],eax
    mov rdi,r13
    xor esi,esi
    xor edx,edx
    mov rcx,[r12+SV_PCM]
    mov r8d,eax
    xor r9d,r9d
    call decode_frame
    cmp eax,0
    jl .leave
    mov [r12+SV_RET],eax
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    add [r12+SV_PCM],rax
    mov eax,[r12+SV_RET]
    sub [r12+SV_LEFT],eax
    jmp .split
.splitd:
    mov eax,[r12+SV_FSZ]
    jmp .leave
.smalla:
    cmp dword [r12+SV_AUDIO],F20
    jge .gotmode
    cmp dword [r12+SV_AUDIO],F10
    jle .le10
    mov dword [r12+SV_AUDIO],F10
    jmp .gotmode
.le10:
    cmp dword [r12+SV_MODE],MODE_SILK
    je .gotmode
    cmp dword [r12+SV_AUDIO],F5
    jle .gotmode
    cmp dword [r12+SV_AUDIO],F10
    jge .gotmode
    mov dword [r12+SV_AUDIO],F5
.gotmode:
    cmp qword [r12+SV_DATA],0
    je .notr1
    cmp dword [r13+D_PREV],0
    jle .notr1
    mov eax,[r12+SV_MODE]
    cmp eax,MODE_CELT
    jne .trsilk
    cmp dword [r13+D_PREV],MODE_CELT
    je .notr1
    cmp dword [r13+D_PREVRED],0
    jne .notr1
    jmp .dotr
.trsilk:
    cmp dword [r13+D_PREV],MODE_CELT
    jne .notr1
.dotr:
    mov dword [r12+SV_TRANS],1
    mov rax,[r13+D_WORK]
    mov [r12+SV_PT],rax
    cmp dword [r12+SV_MODE],MODE_CELT
    jne .notr1
    mov eax,[r12+SV_AUDIO]
    cmp eax,F5
    jle .trn
    mov eax,F5
.trn:
    mov rdi,r13
    xor esi,esi
    xor edx,edx
    mov rcx,[r12+SV_PT]
    mov r8d,eax
    xor r9d,r9d
    call decode_frame
    cmp eax,0
    jl .err
.notr1:
    mov eax,[r12+SV_AUDIO]
    cmp eax,[r12+SV_FSZ]
    jg .err
    mov [r12+SV_FSZ],eax
    cmp dword [r12+SV_MODE],MODE_CELT
    je .aftersilk
    cmp dword [r13+D_PREV],MODE_CELT
    jne .nosilkreset
    mov rdi,[r13+D_SILK]
    call sauti_opus_silk_reset_asm wrt ..plt
.nosilkreset:
    mov eax,[r12+SV_AUDIO]
    imul eax,eax,1000
    xor edx,edx
    mov ecx,48000
    div ecx
    cmp eax,10
    jge .payok
    mov eax,10
.payok:
    mov [r13+D_CTL_PAY],eax
    cmp qword [r12+SV_DATA],0
    je .lostf
    mov eax,[r13+D_SCH]
    mov [r13+D_CTL_INT],eax
    cmp dword [r12+SV_MODE],MODE_SILK
    jne .hybrate
    cmp dword [r12+SV_BW],BW_NB
    jne .mbchk
    mov dword [r13+D_CTL_RATE],8000
    jmp .lostf
.mbchk:
    cmp dword [r12+SV_BW],BW_MB
    jne .wbrate
    mov dword [r13+D_CTL_RATE],12000
    jmp .lostf
.wbrate:
    mov dword [r13+D_CTL_RATE],16000
    jmp .lostf
.hybrate:
    mov dword [r13+D_CTL_RATE],16000
.lostf:
    cmp qword [r12+SV_DATA],0
    jne .notnull
    mov dword [r12+SV_LOST],1
    jmp .silkloop
.notnull:
    xor eax,eax
    cmp dword [r12+SV_FEC],0
    je .lost0
    mov eax,2
.lost0:
    mov [r12+SV_LOST],eax
.silkloop:
    mov dword [r12+SV_DEC],0
    mov rax,[r13+D_PCMS]
    mov [r12+SV_PCMP],rax
.silkdo:
    mov dword [r12+SV_SFS],0
    mov rdi,[r13+D_SILK]
    lea rsi,[r13+D_CTL]
    mov edx,[r12+SV_LOST]
    xor ecx,ecx
    cmp dword [r12+SV_DEC],0
    jne .notnew
    mov ecx,1
.notnew:
    lea r8,[r12+SV_RD]
    mov r9,[r12+SV_PCMP]
    sub rsp,16
    lea rax,[r12+SV_SFS]
    mov [rsp],rax
    call sauti_opus_silk_decode_asm wrt ..plt
    add rsp,16
    test eax,eax
    jnz .silkok
    cmp dword [r12+SV_LOST],0
    je .err
    mov eax,[r12+SV_FSZ]
    mov [r12+SV_SFS],eax
    mov ecx,eax
    imul ecx,[r12+SV_CH]
    mov rdi,[r12+SV_PCMP]
    xor eax,eax
    rep stosw
.silkok:
    mov eax,[r12+SV_SFS]
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,1
    add [r12+SV_PCMP],rax
    mov eax,[r12+SV_SFS]
    add [r12+SV_DEC],eax
    mov eax,[r12+SV_DEC]
    cmp eax,[r12+SV_FSZ]
    jl .silkdo
.aftersilk:
    cmp dword [r12+SV_FEC],0
    jne .nored
    cmp dword [r12+SV_MODE],MODE_CELT
    je .nored
    cmp qword [r12+SV_DATA],0
    je .nored
    lea rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    add eax,17
    cmp dword [r12+SV_MODE],MODE_HYBRID
    jne .tchk
    add eax,20
.tchk:
    mov ecx,[r12+SV_LEN]
    shl ecx,3
    cmp eax,ecx
    jg .nored
    cmp dword [r12+SV_MODE],MODE_HYBRID
    jne .red1
    lea rdi,[r12+SV_RD]
    mov esi,12
    call sauti_opus_range_bit_logp wrt ..plt
    mov [r12+SV_RED],eax
    jmp .redq
.red1:
    mov dword [r12+SV_RED],1
.redq:
    cmp dword [r12+SV_RED],0
    je .nored
    lea rdi,[r12+SV_RD]
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov [r12+SV_C2S],eax
    cmp dword [r12+SV_MODE],MODE_HYBRID
    jne .redcelt
    lea rdi,[r12+SV_RD]
    mov esi,256
    call sauti_opus_range_uint wrt ..plt
    add eax,2
    mov [r12+SV_REDB],eax
    jmp .redsub
.redcelt:
    lea rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    add eax,7
    sar eax,3
    mov ecx,[r12+SV_LEN]
    sub ecx,eax
    mov [r12+SV_REDB],ecx
.redsub:
    mov eax,[r12+SV_REDB]
    sub [r12+SV_LEN],eax
    lea rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov ecx,[r12+SV_LEN]
    shl ecx,3
    cmp ecx,eax
    jge .stor
    mov dword [r12+SV_LEN],0
    mov dword [r12+SV_REDB],0
    mov dword [r12+SV_RED],0
.stor:
    mov eax,[r12+SV_RD+RD_STORAGE]
    sub eax,[r12+SV_REDB]
    mov [r12+SV_RD+RD_STORAGE],eax
.nored:
    cmp dword [r12+SV_MODE],MODE_CELT
    je .start0
    mov dword [r12+SV_START],17
.start0:
    cmp dword [r12+SV_RED],0
    je .notrclr
    mov dword [r12+SV_TRANS],0
.notrclr:
    cmp dword [r12+SV_TRANS],0
    je .notr2
    cmp dword [r12+SV_MODE],MODE_CELT
    je .notr2
    mov eax,[r12+SV_AUDIO]
    cmp eax,F5
    jle .trn2
    mov eax,F5
.trn2:
    mov rdi,r13
    xor esi,esi
    xor edx,edx
    mov rcx,[r12+SV_PT]
    mov r8d,eax
    xor r9d,r9d
    call decode_frame
    cmp eax,0
    jl .err
.notr2:
    cmp dword [r12+SV_BW],0
    je .end21
    mov edi,[r12+SV_BW]
    call celt_end_band
    mov [r12+SV_END],eax
    jmp .endset
.end21:
    mov dword [r12+SV_END],21
.endset:
    cmp dword [r12+SV_RED],0
    je .nora
    mov eax,F5
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    add rax,[r13+D_WORK]
    mov [r12+SV_RA],rax
.nora:
    cmp dword [r12+SV_RED],0
    je .noc2s
    cmp dword [r12+SV_C2S],0
    je .noc2s
    lea rdi,[r12+SV_R2]
    xor eax,eax
    mov ecx,RD_SIZE/8
    rep stosq
    mov rax,[r12+SV_DATA]
    movsxd rcx,dword [r12+SV_LEN]
    add rax,rcx
    lea rdi,[r12+SV_R2]
    mov rsi,rax
    mov edx,[r12+SV_REDB]
    call sauti_opus_range_init wrt ..plt
    mov rdi,[r13+D_CELT]
    lea rsi,[r12+SV_R2]
    movsxd rdx,dword [r12+SV_REDB]
    xor ecx,ecx
    mov r8d,[r12+SV_END]
    mov r9d,1
    sub rsp,16
    mov eax,[r13+D_SCH]
    mov [rsp],rax
    mov rax,[r12+SV_RA]
    mov [rsp+8],rax
    call sauti_opus_celt_decode_asm wrt ..plt
    add rsp,16
    test eax,eax
    jz .err
.noc2s:
    cmp dword [r12+SV_MODE],MODE_SILK
    je .silkonly
    mov edi,[r12+SV_FSZ]
    cmp edi,F20
    jle .lmfs
    mov edi,F20
.lmfs:
    call celt_lm
    mov [r12+SV_LM],eax
    mov eax,[r12+SV_MODE]
    cmp eax,[r13+D_PREV]
    je .nocreset
    cmp dword [r13+D_PREV],0
    jle .nocreset
    cmp dword [r13+D_PREVRED],0
    jne .nocreset
    mov rdi,[r13+D_CELT]
    call sauti_opus_celt_reset_asm wrt ..plt
.nocreset:
    cmp qword [r12+SV_DATA],0
    je .doconc
    cmp dword [r12+SV_FEC],0
    jne .doconc
    mov rdi,[r13+D_CELT]
    lea rsi,[r12+SV_RD]
    movsxd rdx,dword [r12+SV_LEN]
    mov ecx,[r12+SV_START]
    mov r8d,[r12+SV_END]
    mov r9d,[r12+SV_LM]
    sub rsp,16
    mov eax,[r13+D_SCH]
    mov [rsp],rax
    mov rax,[r12+SV_PCM]
    mov [rsp+8],rax
    call sauti_opus_celt_decode_asm wrt ..plt
    add rsp,16
    jmp .celtok
.doconc:
    mov rdi,[r13+D_CELT]
    mov esi,[r12+SV_LM]
    mov rdx,[r12+SV_PCM]
    call sauti_opus_celt_conceal_asm wrt ..plt
.celtok:
    test eax,eax
    jz .err
    jmp .addsilk
.silkonly:
    mov ecx,[r12+SV_FSZ]
    imul ecx,[r12+SV_CH]
    mov rdi,[r12+SV_PCM]
    xor eax,eax
    rep stosd
    cmp dword [r13+D_PREV],MODE_HYBRID
    jne .addsilk
    cmp dword [r12+SV_RED],0
    je .dohybridc
    cmp dword [r12+SV_C2S],0
    je .dohybridc
    cmp dword [r13+D_PREVRED],0
    jne .addsilk
.dohybridc:
    lea rdi,[r12+SV_SR]
    xor eax,eax
    mov ecx,RD_SIZE/8
    rep stosq
    lea rdi,[r12+SV_SR]
    lea rsi,[rel silence]
    mov edx,2
    call sauti_opus_range_init wrt ..plt
    mov rdi,[r13+D_CELT]
    lea rsi,[r12+SV_SR]
    mov edx,2
    xor ecx,ecx
    mov r8d,[r12+SV_END]
    xor r9d,r9d
    sub rsp,16
    mov eax,[r13+D_SCH]
    mov [rsp],rax
    lea rax,[r12+SV_TMP]
    mov [rsp+8],rax
    call sauti_opus_celt_decode_asm wrt ..plt
    add rsp,16
    test eax,eax
    jz .err
    xor ebx,ebx
.addtmp:
    mov eax,F2_5
    imul eax,[r12+SV_CH]
    cmp ebx,eax
    jge .addsilk
    movss xmm0,[r12+SV_TMP+rbx*4]
    mov rax,[r12+SV_PCM]
    addss xmm0,[rax+rbx*4]
    movss [rax+rbx*4],xmm0
    inc ebx
    jmp .addtmp
.addsilk:
    cmp dword [r12+SV_MODE],MODE_CELT
    je .fade
    xor ebx,ebx
.addlp:
    mov eax,[r12+SV_FSZ]
    imul eax,[r12+SV_CH]
    cmp ebx,eax
    jge .fade
    mov rax,[r13+D_PCMS]
    movsx ecx,word [rax+rbx*2]
    cvtsi2ss xmm0,ecx
    mulss xmm0,[rel f1_32768]
    mov rax,[r12+SV_PCM]
    addss xmm0,[rax+rbx*4]
    movss [rax+rbx*4],xmm0
    inc ebx
    jmp .addlp
.fade:
    mov rdi,[r13+D_CELT]
    call sauti_opus_celt_window_asm wrt ..plt
    mov [r12+SV_WIN],rax
    cmp dword [r12+SV_RED],0
    je .nofade1
    cmp dword [r12+SV_C2S],0
    jne .nofade1
    mov rdi,[r13+D_CELT]
    call sauti_opus_celt_reset_asm wrt ..plt
    lea rdi,[r12+SV_R2]
    xor eax,eax
    mov ecx,RD_SIZE/8
    rep stosq
    mov rax,[r12+SV_DATA]
    movsxd rcx,dword [r12+SV_LEN]
    add rax,rcx
    lea rdi,[r12+SV_R2]
    mov rsi,rax
    mov edx,[r12+SV_REDB]
    call sauti_opus_range_init wrt ..plt
    mov rdi,[r13+D_CELT]
    lea rsi,[r12+SV_R2]
    movsxd rdx,dword [r12+SV_REDB]
    xor ecx,ecx
    mov r8d,[r12+SV_END]
    mov r9d,1
    sub rsp,16
    mov eax,[r13+D_SCH]
    mov [rsp],rax
    mov rax,[r12+SV_RA]
    mov [rsp+8],rax
    call sauti_opus_celt_decode_asm wrt ..plt
    add rsp,16
    test eax,eax
    jz .err
    mov eax,[r12+SV_FSZ]
    sub eax,F2_5
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    mov rdi,[r12+SV_PCM]
    add rdi,rax
    mov eax,F2_5
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    mov rsi,[r12+SV_RA]
    add rsi,rax
    mov rdx,rdi
    mov ecx,F2_5
    mov r8d,[r12+SV_CH]
    mov r9,[r12+SV_WIN]
    call smooth_fade
.nofade1:
    cmp dword [r12+SV_RED],0
    je .nofade2
    cmp dword [r12+SV_C2S],0
    je .nofade2
    cmp dword [r13+D_PREV],MODE_SILK
    jne .dofade2
    cmp dword [r13+D_PREVRED],0
    je .nofade2
.dofade2:
    xor ebx,ebx
.cpra:
    mov eax,F2_5
    imul eax,[r12+SV_CH]
    cmp ebx,eax
    jge .cpd
    mov rax,[r12+SV_RA]
    movss xmm0,[rax+rbx*4]
    mov rax,[r12+SV_PCM]
    movss [rax+rbx*4],xmm0
    inc ebx
    jmp .cpra
.cpd:
    mov eax,F2_5
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    mov rdi,[r12+SV_RA]
    add rdi,rax
    mov rsi,[r12+SV_PCM]
    add rsi,rax
    mov rdx,rsi
    mov ecx,F2_5
    mov r8d,[r12+SV_CH]
    mov r9,[r12+SV_WIN]
    call smooth_fade
.nofade2:
    cmp dword [r12+SV_TRANS],0
    je .done
    cmp dword [r12+SV_AUDIO],F5
    jl .trsmall
    xor ebx,ebx
.cpt:
    mov eax,[r12+SV_CH]
    imul eax,F2_5
    cmp ebx,eax
    jge .cptd
    mov rax,[r12+SV_PT]
    movss xmm0,[rax+rbx*4]
    mov rax,[r12+SV_PCM]
    movss [rax+rbx*4],xmm0
    inc ebx
    jmp .cpt
.cptd:
    mov eax,F2_5
    imul eax,[r12+SV_CH]
    movsxd rax,eax
    shl rax,2
    mov rdi,[r12+SV_PT]
    add rdi,rax
    mov rsi,[r12+SV_PCM]
    add rsi,rax
    mov rdx,rsi
    mov ecx,F2_5
    mov r8d,[r12+SV_CH]
    mov r9,[r12+SV_WIN]
    call smooth_fade
    jmp .done
.trsmall:
    mov rdi,[r12+SV_PT]
    mov rsi,[r12+SV_PCM]
    mov rdx,rsi
    mov ecx,F2_5
    mov r8d,[r12+SV_CH]
    mov r9,[r12+SV_WIN]
    call smooth_fade
.done:
    mov eax,[r12+SV_MODE]
    mov [r13+D_PREV],eax
    xor eax,eax
    cmp dword [r12+SV_RED],0
    je .pred0
    cmp dword [r12+SV_C2S],0
    jne .pred0
    mov eax,1
.pred0:
    mov [r13+D_PREVRED],eax
    mov eax,[r12+SV_AUDIO]
    jmp .leave
.err:
    mov eax,-1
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
sauti_opus_decoder_new_asm:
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
    mov esi,DEC_SIZE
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
    mov dword [r13+D_HAS],1
.nomem:
    mov [r13+D_CH],r12d
    mov edi,r12d
    mov rsi,r14
    call sauti_opus_celt_new_asm wrt ..plt
    mov [r13+D_CELT],rax
    mov rdi,r14
    call sauti_opus_silk_new_asm wrt ..plt
    mov [r13+D_SILK],rax
    mov eax,11520
    imul eax,r12d
    movsxd rsi,eax
    mov rdi,r14
    call sauti_opus_mem_zalloc wrt ..plt
    mov [r13+D_PCMS],rax
    mov eax,1920
    imul eax,r12d
    movsxd rsi,eax
    mov rdi,r14
    call sauti_opus_mem_zalloc wrt ..plt
    mov [r13+D_WORK],rax
    cmp qword [r13+D_CELT],0
    je .bad
    cmp qword [r13+D_SILK],0
    je .bad
    cmp qword [r13+D_PCMS],0
    je .bad
    cmp qword [r13+D_WORK],0
    je .bad
    mov rdi,r13
    call sauti_opus_decoder_reset_asm
    mov rax,r13
    jmp .leave
.bad:
    mov rdi,r13
    call sauti_opus_decoder_free_asm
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

; rdi=dec
sauti_opus_decoder_free_asm:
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
    cmp dword [r12+D_HAS],0
    je .am
    mov rax,[r12]
    mov [rsp],rax
    mov rax,[r12+8]
    mov [rsp+8],rax
    mov rax,[r12+16]
    mov [rsp+16],rax
    mov r13,rsp
.am:
    mov rdi,[r12+D_CELT]
    call sauti_opus_celt_free_asm wrt ..plt
    mov rdi,[r12+D_SILK]
    call sauti_opus_silk_free_asm wrt ..plt
    mov rdi,r13
    mov rsi,[r12+D_PCMS]
    call sauti_opus_mem_free wrt ..plt
    mov rdi,r13
    mov rsi,[r12+D_WORK]
    call sauti_opus_mem_free wrt ..plt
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

; rdi=dec
sauti_opus_decoder_reset_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    mov r12,rdi
    mov rdi,[r12+D_CELT]
    call sauti_opus_celt_reset_asm wrt ..plt
    mov rdi,[r12+D_SILK]
    call sauti_opus_silk_reset_asm wrt ..plt
    xor eax,eax
    mov [r12+D_PREV],eax
    mov [r12+D_PREVRED],eax
    mov [r12+D_MODE],eax
    mov dword [r12+D_BW],BW_FB
    mov dword [r12+D_FSZ],F2_5
    mov eax,[r12+D_CH]
    mov [r12+D_SCH],eax
    xor eax,eax
    mov [r12+D_CTL],rax
    mov [r12+D_CTL+8],rax
    mov eax,[r12+D_CH]
    mov [r12+D_CTL_API],eax
    mov [r12+D_CTL_INT],eax
    mov dword [r12+D_CTL_RATE],16000
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=dec esi=samples rdx=pcm -> eax
sauti_opus_decoder_conceal_asm:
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
    xor r15d,r15d
    cmp r13d,0
    jle .z
    mov eax,r13d
    cdq
    mov ecx,120
    idiv ecx
    test edx,edx
    jnz .z
.lp:
    cmp r15d,r13d
    jge .ok
    mov eax,r15d
    imul eax,[r12+D_CH]
    movsxd rax,eax
    shl rax,2
    mov rdi,r12
    xor esi,esi
    xor edx,edx
    lea rcx,[r14+rax]
    mov r8d,r13d
    sub r8d,r15d
    xor r9d,r9d
    call decode_frame
    cmp eax,0
    jl .z
    add r15d,eax
    jmp .lp
.ok:
    mov eax,r15d
    jmp .leave
.z:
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

; rdi=dec rsi=pkt rdx=pcm -> eax
sauti_opus_decoder_decode_asm:
    xor eax,eax
    jmp decode_pkt
sauti_opus_decoder_decode_fec_asm:
    mov eax,1
decode_pkt:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,16
    and rsp,-16
    mov [rsp],eax
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    xor r15d,r15d
    mov eax,[r13+P_MODE]
    mov [r12+D_MODE],eax
    mov eax,[r13+P_BW]
    mov [r12+D_BW],eax
    mov eax,[r13+P_FSAMP]
    mov [r12+D_FSZ],eax
    mov eax,1
    cmp dword [r13+P_STEREO],0
    je .mono
    mov eax,2
.mono:
    mov [r12+D_SCH],eax
    xor ebx,ebx
.lp:
    cmp ebx,[r13+P_FRAMES]
    jge .ok
    movsxd rax,ebx
    mov rsi,[r13+P_FRAME+rax*8]
    movsx edx,word [r13+P_SIZE+rax*2]
    mov eax,r15d
    imul eax,[r12+D_CH]
    movsxd rax,eax
    shl rax,2
    lea rcx,[r14+rax]
    mov r8d,[r13+P_FRAMES]
    imul r8d,[r13+P_FSAMP]
    sub r8d,r15d
    mov rdi,r12
    mov r9d,[rsp]
    call decode_frame
    cmp eax,0
    jl .z
    add r15d,eax
    inc ebx
    jmp .lp
.ok:
    mov eax,r15d
    jmp .leave
.z:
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
