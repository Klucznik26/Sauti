; CELT packet decode glue (RFC 6716 §4.3). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_decode_asm
extern sauti_opus_range_tell
extern sauti_opus_range_tell_frac
extern sauti_opus_range_bit_logp
extern sauti_opus_range_uint
extern sauti_opus_range_bits
extern sauti_opus_range_icdf
extern sauti_opus_spread_icdf
extern sauti_opus_trim_icdf
extern sauti_opus_cache_caps
extern sauti_opus_eband5ms
extern sauti_opus_celt_unquant_coarse_asm
extern sauti_opus_celt_unquant_fine_asm
extern sauti_opus_celt_unquant_finalise_asm
extern sauti_opus_celt_tf_decode_asm
extern sauti_opus_celt_compute_allocation_asm
extern sauti_opus_celt_quant_all_bands_asm
extern sauti_opus_celt_anti_collapse_asm
extern sauti_opus_celt_prefilter_fold_asm
extern sauti_opus_celt_synthesis_asm
extern sauti_opus_celt_comb_asm
extern sauti_opus_celt_deemph_asm

NBANDS          equ 21
SHORT_MDCT      equ 120
OVERLAP         equ 120
MAX_LM          equ 3
DECODE_BUFFER   equ 2048
BITRES          equ 3
COMB_MINPERIOD  equ 15
SPREAD_NORMAL   equ 2
MEM_STRIDE      equ 8672

ST_CH           equ 28
ST_START        equ 32
ST_END          equ 36
ST_RNG          equ 40
ST_PERIOD       equ 44
ST_PERIOD_OLD   equ 48
ST_TAPSET       equ 52
ST_TAPSET_OLD   equ 56
ST_GAIN         equ 60
ST_GAIN_OLD     equ 64
ST_PREEMPH      equ 68
ST_LOSS         equ 76
ST_SKIP         equ 80
ST_PREFF        equ 88
ST_OLDE         equ 92
ST_OLDL         equ 260
ST_OLDL2        equ 428
ST_BG           equ 596
ST_WINDOW       equ 764
ST_MEM          equ 1344

RD_NBITS        equ 24
RD_RNG          equ 32

SV_ST           equ 0
SV_RD           equ 8
SV_LEN          equ 16
SV_PCM          equ 24
SV_START        equ 32
SV_END          equ 36
SV_LM           equ 40
SV_C            equ 44
SV_CC           equ 48
SV_M            equ 52
SV_N            equ 56
SV_EFFEND       equ 60
SV_SIL          equ 64
SV_TRANS        equ 68
SV_SHORT        equ 72
SV_TOTAL        equ 76
SV_TELL         equ 80
SV_PFGAIN       equ 84
SV_PFPITCH      equ 88
SV_PFTAP        equ 92
SV_INTRA        equ 96
SV_SPREAD       equ 100
SV_DYNLOGP      equ 104
SV_TELLF        equ 108
SV_TRIM         equ 112
SV_BITS         equ 116
SV_ACRSV        equ 120
SV_INTEN        equ 124
SV_DUAL         equ 128
SV_BAL          equ 132
SV_CODED        equ 136
SV_ACON         equ 140
SV_MISSING      equ 144
SV_SAFETY       equ 148
SV_BOOST        equ 152
SV_QUANTA       equ 156
SV_LOOPLOGP     equ 160
SV_TMP          equ 164
SV_DM           equ 176
SV_OUT          equ 192
SV_TF           equ 208
SV_CAP          equ 292
SV_OFF          equ 376
SV_FINE         equ 460
SV_FPRI         equ 544
SV_PUL          equ 628
SV_CM           equ 712
SV_X            equ 768
FRAME           equ 8512

section .rodata
align 16
half:    dd 0.5
one5:    dd 1.5
nm20:    dd -20.0
nm28:    dd -28.0
f09375:  dd 0.09375
f0001:   dd 0.001
tapset_icdf: db 2,1,0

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

; edi=i -> eax = eband5ms[i+1]-eband5ms[i]
band_width:
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rax,edi
    movsx ecx,word [r11+rax*2]
    movsx eax,word [r11+rax*2+2]
    sub eax,ecx
    ret

; rdi=st rsi=rd rdx=len ecx=start r8d=end r9d=LM
; [rbp+16]=stream_channels [rbp+24]=pcm  -> eax 1/0
sauti_opus_celt_decode_asm:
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
    mov r13,rdi
    mov [r12+SV_ST],rdi
    mov [r12+SV_RD],rsi
    mov [r12+SV_LEN],rdx
    mov [r12+SV_START],ecx
    mov [r12+SV_END],r8d
    mov [r12+SV_LM],r9d
    mov eax,[rbp+16]
    mov [r12+SV_C],eax
    mov rax,[rbp+24]
    mov [r12+SV_PCM],rax

    mov eax,[r12+SV_C]
    cmp eax,1
    jl .fail
    cmp eax,2
    jg .fail
    mov eax,[r12+SV_LM]
    cmp eax,0
    jl .fail
    cmp eax,MAX_LM
    jg .fail
    mov rax,[r12+SV_LEN]
    cmp rax,2
    jb .fail
    cmp rax,1275
    ja .fail
    cmp dword [r12+SV_START],0
    jl .fail
    cmp dword [r12+SV_END],NBANDS
    jg .fail
    mov eax,[r12+SV_START]
    cmp eax,[r12+SV_END]
    jge .fail

    mov eax,[r13+ST_CH]
    mov [r12+SV_CC],eax
    mov ecx,[r12+SV_LM]
    mov eax,1
    shl eax,cl
    mov [r12+SV_M],eax
    imul eax,eax,SHORT_MDCT
    mov [r12+SV_N],eax
    mov eax,[r12+SV_END]
    mov ecx,NBANDS
    cmp eax,ecx
    cmovg eax,ecx
    mov [r12+SV_EFFEND],eax
    mov eax,[r12+SV_START]
    mov [r13+ST_START],eax
    mov eax,[r12+SV_END]
    mov [r13+ST_END],eax

    xor eax,eax
    mov [r12+SV_DM],rax
    mov [r12+SV_DM+8],rax
    mov [r12+SV_OUT],rax
    mov [r12+SV_OUT+8],rax
    xor ebx,ebx
.setdm:
    cmp ebx,[r12+SV_CC]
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
    add rax,rdx
    mov [r12+SV_OUT+rbx*8],rax
    inc ebx
    jmp .setdm
.setdmd:
    cmp dword [r13+ST_LOSS],0
    jne .noskip
    mov dword [r13+ST_SKIP],0
.noskip:
    cmp dword [r12+SV_C],1
    jne .noc1max
    xor ebx,ebx
.c1max:
    cmp ebx,NBANDS
    jge .noc1max
    lea r8,[r13+ST_OLDE]
    movss xmm0,[r8+rbx*4]
    movss xmm1,[r8+rbx*4+NBANDS*4]
    maxss xmm0,xmm1
    movss [r8+rbx*4],xmm0
    inc ebx
    jmp .c1max
.noc1max:
    mov eax,[r12+SV_LEN]
    shl eax,3
    mov [r12+SV_TOTAL],eax
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov [r12+SV_TELL],eax
    cmp eax,[r12+SV_TOTAL]
    jl .silchk
    mov dword [r12+SV_SIL],1
    jmp .silset
.silchk:
    cmp eax,1
    jne .sil0
    mov rdi,[r12+SV_RD]
    mov esi,15
    call sauti_opus_range_bit_logp wrt ..plt
    mov [r12+SV_SIL],eax
    jmp .silset
.sil0:
    mov dword [r12+SV_SIL],0
.silset:
    cmp dword [r12+SV_SIL],0
    je .nosil
    mov eax,[r12+SV_LEN]
    shl eax,3
    mov [r12+SV_TELL],eax
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov ecx,[r12+SV_TELL]
    sub ecx,eax
    mov rdi,[r12+SV_RD]
    add [rdi+RD_NBITS],ecx
.nosil:
    mov dword [r12+SV_PFGAIN],0
    mov dword [r12+SV_PFPITCH],0
    mov dword [r12+SV_PFTAP],0
    mov dword [r12+SV_TRANS],0
    cmp dword [r12+SV_START],0
    jne .nopf
    mov eax,[r12+SV_TELL]
    add eax,16
    cmp eax,[r12+SV_TOTAL]
    jg .nopf
    mov rdi,[r12+SV_RD]
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    test eax,eax
    jz .pftell
    mov rdi,[r12+SV_RD]
    mov esi,6
    call sauti_opus_range_uint wrt ..plt
    mov [r12+SV_TMP],eax
    mov ecx,eax
    mov edx,16
    shl edx,cl
    mov [r12+SV_PFPITCH],edx
    mov rdi,[r12+SV_RD]
    mov esi,4
    add esi,[r12+SV_TMP]
    call sauti_opus_range_bits wrt ..plt
    add eax,[r12+SV_PFPITCH]
    dec eax
    mov [r12+SV_PFPITCH],eax
    mov rdi,[r12+SV_RD]
    mov esi,3
    call sauti_opus_range_bits wrt ..plt
    inc eax
    cvtsi2ss xmm0,eax
    mulss xmm0,[rel f09375]
    movss [r12+SV_PFGAIN],xmm0
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    add eax,2
    cmp eax,[r12+SV_TOTAL]
    jg .pftell
    mov rdi,[r12+SV_RD]
    lea rsi,[rel tapset_icdf]
    mov edx,2
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+SV_PFTAP],eax
.pftell:
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov [r12+SV_TELL],eax
.nopf:
    cmp dword [r12+SV_LM],0
    jle .notr
    mov eax,[r12+SV_TELL]
    add eax,3
    cmp eax,[r12+SV_TOTAL]
    jg .notr
    mov rdi,[r12+SV_RD]
    mov esi,3
    call sauti_opus_range_bit_logp wrt ..plt
    mov [r12+SV_TRANS],eax
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov [r12+SV_TELL],eax
.notr:
    xor eax,eax
    cmp dword [r12+SV_TRANS],0
    je .sh0
    mov eax,[r12+SV_M]
.sh0:
    mov [r12+SV_SHORT],eax
    mov dword [r12+SV_INTRA],0
    mov eax,[r12+SV_TELL]
    add eax,3
    cmp eax,[r12+SV_TOTAL]
    jg .nointra
    mov rdi,[r12+SV_RD]
    mov esi,3
    call sauti_opus_range_bit_logp wrt ..plt
    mov [r12+SV_INTRA],eax
.nointra:
    cmp dword [r12+SV_INTRA],0
    jne .nosafe
    cmp dword [r13+ST_LOSS],0
    je .nosafe
    mov eax,[r13+ST_LOSS]
    mov ecx,[r12+SV_LM]
    sar eax,cl
    mov ecx,10
    cmp eax,ecx
    cmovg eax,ecx
    mov [r12+SV_MISSING],eax
    xorps xmm0,xmm0
    cmp dword [r12+SV_LM],0
    jne .safelm1
    movss xmm0,[rel one5]
    jmp .safegot
.safelm1:
    cmp dword [r12+SV_LM],1
    jne .safegot
    movss xmm0,[rel half]
.safegot:
    movss [r12+SV_SAFETY],xmm0
    xor ebx,ebx
.safec:
    cmp ebx,2
    jge .nosafe
    mov r14d,[r12+SV_START]
.safei:
    cmp r14d,[r12+SV_END]
    jge .safeid
    mov eax,ebx
    imul eax,eax,NBANDS
    add eax,r14d
    movsxd rax,eax
    lea r8,[r13+ST_OLDE]
    lea r9,[r13+ST_OLDL]
    lea r10,[r13+ST_OLDL2]
    movss xmm0,[r8+rax*4]
    movss xmm1,[r9+rax*4]
    movss xmm2,[r10+rax*4]
    movss xmm3,xmm1
    maxss xmm3,xmm2
    ucomiss xmm0,xmm3
    jae .safemin
    movss xmm4,xmm1
    subss xmm4,xmm0
    movss xmm5,xmm2
    subss xmm5,xmm0
    mulss xmm5,[rel half]
    ucomiss xmm4,xmm5
    ja .slopeok
    movss xmm4,xmm5
.slopeok:
    mov edx,[r12+SV_MISSING]
    inc edx
    cvtsi2ss xmm5,edx
    mulss xmm5,xmm4
    xorps xmm4,xmm4
    ucomiss xmm5,xmm4
    jbe .nodec
    subss xmm0,xmm5
.nodec:
    maxss xmm0,[rel nm20]
    jmp .safesub
.safemin:
    minss xmm0,xmm1
    minss xmm0,xmm2
.safesub:
    subss xmm0,[r12+SV_SAFETY]
    movss [r8+rax*4],xmm0
    inc r14d
    jmp .safei
.safeid:
    inc ebx
    jmp .safec
.nosafe:
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    lea rdx,[r13+ST_OLDE]
    mov ecx,[r12+SV_INTRA]
    mov r8,[r12+SV_RD]
    mov r9d,[r12+SV_C]
    sub rsp,16
    mov eax,[r12+SV_LM]
    mov [rsp],rax
    call sauti_opus_celt_unquant_coarse_asm wrt ..plt
    add rsp,16
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    mov edx,[r12+SV_TRANS]
    lea rcx,[r12+SV_TF]
    mov r8d,[r12+SV_LM]
    mov r9,[r12+SV_RD]
    call sauti_opus_celt_tf_decode_asm wrt ..plt
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov [r12+SV_TELL],eax
    mov dword [r12+SV_SPREAD],SPREAD_NORMAL
    add eax,4
    cmp eax,[r12+SV_TOTAL]
    jg .nospread
    mov rdi,[r12+SV_RD]
    lea rsi,[rel sauti_opus_spread_icdf]
    mov edx,5
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+SV_SPREAD],eax
.nospread:
    xor ebx,ebx
.cap:
    cmp ebx,NBANDS
    jge .capd
    mov edi,ebx
    call band_width
    mov ecx,[r12+SV_LM]
    shl eax,cl
    mov r15d,eax
    mov eax,[r12+SV_LM]
    add eax,eax
    add eax,[r12+SV_C]
    dec eax
    imul eax,eax,NBANDS
    add eax,ebx
    movsxd rax,eax
    lea r11,[rel sauti_opus_cache_caps]
    movzx eax,byte [r11+rax]
    add eax,64
    imul eax,[r12+SV_C]
    imul eax,r15d
    sar eax,2
    movsxd rdx,ebx
    mov [r12+SV_CAP+rdx*4],eax
    inc ebx
    jmp .cap
.capd:
    mov dword [r12+SV_DYNLOGP],6
    shl dword [r12+SV_TOTAL],BITRES
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell_frac wrt ..plt
    mov [r12+SV_TELLF],eax
    mov ebx,[r12+SV_START]
.dyni:
    cmp ebx,[r12+SV_END]
    jge .dynid
    mov edi,ebx
    call band_width
    imul eax,[r12+SV_C]
    mov ecx,[r12+SV_LM]
    shl eax,cl
    mov edx,eax
    shl edx,BITRES
    mov ecx,6<<BITRES
    cmp eax,ecx
    cmovg ecx,eax
    cmp edx,ecx
    cmovl ecx,edx
    mov [r12+SV_QUANTA],ecx
    mov eax,[r12+SV_DYNLOGP]
    mov [r12+SV_LOOPLOGP],eax
    mov dword [r12+SV_BOOST],0
.dynw:
    mov eax,[r12+SV_TELLF]
    mov ecx,[r12+SV_LOOPLOGP]
    shl ecx,BITRES
    add eax,ecx
    cmp eax,[r12+SV_TOTAL]
    jge .dynwd
    movsxd rdx,ebx
    mov eax,[r12+SV_BOOST]
    cmp eax,[r12+SV_CAP+rdx*4]
    jge .dynwd
    mov rdi,[r12+SV_RD]
    mov esi,[r12+SV_LOOPLOGP]
    call sauti_opus_range_bit_logp wrt ..plt
    mov r15d,eax
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell_frac wrt ..plt
    mov [r12+SV_TELLF],eax
    test r15d,r15d
    jz .dynwd
    mov eax,[r12+SV_QUANTA]
    add [r12+SV_BOOST],eax
    sub [r12+SV_TOTAL],eax
    mov dword [r12+SV_LOOPLOGP],1
    jmp .dynw
.dynwd:
    movsxd rdx,ebx
    mov eax,[r12+SV_BOOST]
    mov [r12+SV_OFF+rdx*4],eax
    test eax,eax
    jle .dynnxt
    mov eax,[r12+SV_DYNLOGP]
    dec eax
    mov ecx,2
    cmp eax,ecx
    cmovl eax,ecx
    mov [r12+SV_DYNLOGP],eax
.dynnxt:
    inc ebx
    jmp .dyni
.dynid:
    mov eax,[r12+SV_TELLF]
    add eax,6<<BITRES
    cmp eax,[r12+SV_TOTAL]
    jg .trim5
    mov rdi,[r12+SV_RD]
    lea rsi,[rel sauti_opus_trim_icdf]
    mov edx,7
    call sauti_opus_range_icdf wrt ..plt
    mov [r12+SV_TRIM],eax
    jmp .trimgot
.trim5:
    mov dword [r12+SV_TRIM],5
.trimgot:
    mov eax,[r12+SV_LEN]
    shl eax,3
    shl eax,BITRES
    mov [r12+SV_TMP],eax
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell_frac wrt ..plt
    mov ecx,[r12+SV_TMP]
    sub ecx,eax
    dec ecx
    mov [r12+SV_BITS],ecx
    mov dword [r12+SV_ACRSV],0
    cmp dword [r12+SV_TRANS],0
    je .noac
    cmp dword [r12+SV_LM],2
    jl .noac
    mov eax,[r12+SV_LM]
    add eax,2
    shl eax,BITRES
    cmp dword [r12+SV_BITS],eax
    jl .noac
    mov dword [r12+SV_ACRSV],1<<BITRES
.noac:
    mov eax,[r12+SV_ACRSV]
    sub [r12+SV_BITS],eax
    mov dword [r12+SV_INTEN],0
    mov dword [r12+SV_DUAL],0
    mov dword [r12+SV_BAL],0
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    lea rdx,[r12+SV_OFF]
    lea rcx,[r12+SV_CAP]
    mov r8d,[r12+SV_TRIM]
    lea r9,[r12+SV_INTEN]
    sub rsp,80
    lea rax,[r12+SV_DUAL]
    mov [rsp],rax
    mov eax,[r12+SV_BITS]
    movsxd rax,eax
    mov [rsp+8],rax
    lea rax,[r12+SV_BAL]
    mov [rsp+16],rax
    lea rax,[r12+SV_PUL]
    mov [rsp+24],rax
    lea rax,[r12+SV_FINE]
    mov [rsp+32],rax
    lea rax,[r12+SV_FPRI]
    mov [rsp+40],rax
    mov eax,[r12+SV_C]
    mov [rsp+48],rax
    mov eax,[r12+SV_LM]
    mov [rsp+56],rax
    mov rax,[r12+SV_RD]
    mov [rsp+64],rax
    call sauti_opus_celt_compute_allocation_asm wrt ..plt
    add rsp,80
    mov [r12+SV_CODED],eax
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    lea rdx,[r13+ST_OLDE]
    lea rcx,[r12+SV_FINE]
    mov r8,[r12+SV_RD]
    mov r9d,[r12+SV_C]
    call sauti_opus_celt_unquant_fine_asm wrt ..plt
    xor ebx,ebx
.mv:
    cmp ebx,[r12+SV_CC]
    jge .mvd
    mov rdi,[r12+SV_DM+rbx*8]
    mov rsi,rdi
    mov eax,[r12+SV_N]
    movsxd rax,eax
    shl rax,2
    add rsi,rax
    mov ecx,DECODE_BUFFER
    sub ecx,[r12+SV_N]
    add ecx,OVERLAP
    call copy_fwd
    inc ebx
    jmp .mv
.mvd:
    lea rdi,[r12+SV_CM]
    xor eax,eax
    mov ecx,48
.cmz:
    mov byte [rdi+rax],0
    inc eax
    cmp eax,ecx
    jl .cmz
    lea rdi,[r12+SV_X]
    mov eax,[r12+SV_C]
    imul eax,[r12+SV_N]
    mov ecx,eax
    call zero_n
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    lea rdx,[r12+SV_X]
    xor rcx,rcx
    cmp dword [r12+SV_C],2
    jne .yok
    mov eax,[r12+SV_N]
    movsxd rax,eax
    shl rax,2
    lea rcx,[r12+SV_X]
    add rcx,rax
.yok:
    lea r8,[r12+SV_CM]
    lea r9,[r12+SV_PUL]
    sub rsp,96
    mov eax,[r12+SV_SHORT]
    mov [rsp],rax
    mov eax,[r12+SV_SPREAD]
    mov [rsp+8],rax
    mov eax,[r12+SV_DUAL]
    mov [rsp+16],rax
    mov eax,[r12+SV_INTEN]
    mov [rsp+24],rax
    lea rax,[r12+SV_TF]
    mov [rsp+32],rax
    mov eax,[r12+SV_LEN]
    shl eax,6
    sub eax,[r12+SV_ACRSV]
    movsxd rax,eax
    mov [rsp+40],rax
    mov eax,[r12+SV_BAL]
    movsxd rax,eax
    mov [rsp+48],rax
    mov rax,[r12+SV_RD]
    mov [rsp+56],rax
    mov eax,[r12+SV_LM]
    mov [rsp+64],rax
    mov eax,[r12+SV_CODED]
    mov [rsp+72],rax
    lea rax,[r13+ST_RNG]
    mov [rsp+80],rax
    xor eax,eax
    cmp dword [r12+SV_CC],1
    sete al
    mov [rsp+88],rax
    call sauti_opus_celt_quant_all_bands_asm wrt ..plt
    add rsp,96
    mov dword [r12+SV_ACON],0
    cmp dword [r12+SV_ACRSV],0
    jle .noacon
    mov rdi,[r12+SV_RD]
    mov esi,1
    call sauti_opus_range_bits wrt ..plt
    mov [r12+SV_ACON],eax
.noacon:
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov ecx,[r12+SV_LEN]
    shl ecx,3
    sub ecx,eax
    mov [r12+SV_TMP],ecx
    mov edi,[r12+SV_START]
    mov esi,[r12+SV_END]
    lea rdx,[r13+ST_OLDE]
    lea rcx,[r12+SV_FINE]
    lea r8,[r12+SV_FPRI]
    mov r9d,[r12+SV_TMP]
    sub rsp,16
    mov rax,[r12+SV_RD]
    mov [rsp],rax
    mov eax,[r12+SV_C]
    mov [rsp+8],rax
    call sauti_opus_celt_unquant_finalise_asm wrt ..plt
    add rsp,16
    cmp dword [r12+SV_ACON],0
    je .noacall
    lea rdi,[r12+SV_X]
    lea rsi,[r12+SV_CM]
    mov edx,[r12+SV_LM]
    mov ecx,[r12+SV_C]
    mov r8d,[r12+SV_N]
    mov r9d,[r12+SV_START]
    sub rsp,48
    mov eax,[r12+SV_END]
    mov [rsp],rax
    lea rax,[r13+ST_OLDE]
    mov [rsp+8],rax
    lea rax,[r13+ST_OLDL]
    mov [rsp+16],rax
    lea rax,[r13+ST_OLDL2]
    mov [rsp+24],rax
    lea rax,[r12+SV_PUL]
    mov [rsp+32],rax
    mov eax,[r13+ST_RNG]
    mov [rsp+40],rax
    call sauti_opus_celt_anti_collapse_asm wrt ..plt
    add rsp,48
.noacall:
    cmp dword [r12+SV_SIL],0
    je .nosile
    xor ebx,ebx
    mov eax,[r12+SV_C]
    imul eax,eax,NBANDS
    mov r14d,eax
    lea r8,[r13+ST_OLDE]
    movss xmm0,[rel nm28]
.sile:
    cmp ebx,r14d
    jge .nosile
    movss [r8+rbx*4],xmm0
    inc ebx
    jmp .sile
.nosile:
    cmp dword [r13+ST_PREFF],0
    je .nopref
    mov rdi,r13
    mov esi,[r12+SV_N]
    call sauti_opus_celt_prefilter_fold_asm wrt ..plt
.nopref:
    mov rdi,r13
    lea rsi,[r12+SV_X]
    lea rdx,[r12+SV_OUT]
    lea rcx,[r13+ST_OLDE]
    mov r8d,[r12+SV_START]
    mov r9d,[r12+SV_EFFEND]
    sub rsp,48
    mov eax,[r12+SV_C]
    mov [rsp],rax
    mov eax,[r12+SV_CC]
    mov [rsp+8],rax
    mov eax,[r12+SV_TRANS]
    mov [rsp+16],rax
    mov eax,[r12+SV_LM]
    mov [rsp+24],rax
    mov eax,[r12+SV_SIL]
    mov [rsp+32],rax
    call sauti_opus_celt_synthesis_asm wrt ..plt
    add rsp,48
    xor ebx,ebx
.combc:
    cmp ebx,[r12+SV_CC]
    jge .combcd
    mov eax,[r13+ST_PERIOD]
    cmp eax,COMB_MINPERIOD
    jge .pmin
    mov dword [r13+ST_PERIOD],COMB_MINPERIOD
.pmin:
    mov eax,[r13+ST_PERIOD_OLD]
    cmp eax,COMB_MINPERIOD
    jge .pomin
    mov dword [r13+ST_PERIOD_OLD],COMB_MINPERIOD
.pomin:
    mov rdi,[r12+SV_OUT+rbx*8]
    mov rsi,rdi
    mov edx,[r13+ST_PERIOD_OLD]
    mov ecx,[r13+ST_PERIOD]
    mov r8d,SHORT_MDCT
    mov r9d,[r13+ST_TAPSET_OLD]
    movss xmm0,[r13+ST_GAIN_OLD]
    movss xmm1,[r13+ST_GAIN]
    sub rsp,32
    mov eax,[r13+ST_TAPSET]
    mov [rsp],rax
    lea rax,[r13+ST_WINDOW]
    mov [rsp+8],rax
    mov dword [rsp+16],OVERLAP
    call sauti_opus_celt_comb_asm wrt ..plt
    add rsp,32
    cmp dword [r12+SV_LM],0
    je .combn
    mov rdi,[r12+SV_OUT+rbx*8]
    add rdi,SHORT_MDCT*4
    mov rsi,rdi
    mov edx,[r13+ST_PERIOD]
    mov ecx,[r12+SV_PFPITCH]
    mov r8d,[r12+SV_N]
    sub r8d,SHORT_MDCT
    mov r9d,[r13+ST_TAPSET]
    movss xmm0,[r13+ST_GAIN]
    movss xmm1,[r12+SV_PFGAIN]
    sub rsp,32
    mov eax,[r12+SV_PFTAP]
    mov [rsp],rax
    lea rax,[r13+ST_WINDOW]
    mov [rsp+8],rax
    mov dword [rsp+16],OVERLAP
    call sauti_opus_celt_comb_asm wrt ..plt
    add rsp,32
.combn:
    inc ebx
    jmp .combc
.combcd:
    mov eax,[r13+ST_PERIOD]
    mov [r13+ST_PERIOD_OLD],eax
    mov eax,[r13+ST_GAIN]
    mov [r13+ST_GAIN_OLD],eax
    mov eax,[r13+ST_TAPSET]
    mov [r13+ST_TAPSET_OLD],eax
    mov eax,[r12+SV_PFPITCH]
    mov [r13+ST_PERIOD],eax
    mov eax,[r12+SV_PFGAIN]
    mov [r13+ST_GAIN],eax
    mov eax,[r12+SV_PFTAP]
    mov [r13+ST_TAPSET],eax
    cmp dword [r12+SV_LM],0
    je .noshortpf
    mov eax,[r13+ST_PERIOD]
    mov [r13+ST_PERIOD_OLD],eax
    mov eax,[r13+ST_GAIN]
    mov [r13+ST_GAIN_OLD],eax
    mov eax,[r13+ST_TAPSET]
    mov [r13+ST_TAPSET_OLD],eax
.noshortpf:
    cmp dword [r12+SV_C],1
    jne .noc1cpy
    lea rdi,[r13+ST_OLDE+NBANDS*4]
    lea rsi,[r13+ST_OLDE]
    mov ecx,NBANDS
    call copy_fwd
.noc1cpy:
    cmp dword [r12+SV_TRANS],0
    jne .transmin
    lea rdi,[r13+ST_OLDL2]
    lea rsi,[r13+ST_OLDL]
    mov ecx,2*NBANDS
    call copy_fwd
    lea rdi,[r13+ST_OLDL]
    lea rsi,[r13+ST_OLDE]
    mov ecx,2*NBANDS
    call copy_fwd
    jmp .bginc
.transmin:
    xor ebx,ebx
    lea r8,[r13+ST_OLDE]
    lea r9,[r13+ST_OLDL]
.tmin:
    cmp ebx,2*NBANDS
    jge .bginc
    movss xmm0,[r8+rbx*4]
    movss xmm1,[r9+rbx*4]
    minss xmm1,xmm0
    movss [r9+rbx*4],xmm1
    inc ebx
    jmp .tmin
.bginc:
    mov eax,[r13+ST_LOSS]
    add eax,[r12+SV_M]
    mov ecx,160
    cmp eax,ecx
    cmovg eax,ecx
    cvtsi2ss xmm0,eax
    mulss xmm0,[rel f0001]
    xor ebx,ebx
    lea r8,[r13+ST_BG]
    lea r9,[r13+ST_OLDE]
.bgi:
    cmp ebx,2*NBANDS
    jge .bgid
    movss xmm1,[r8+rbx*4]
    addss xmm1,xmm0
    movss xmm2,[r9+rbx*4]
    minss xmm1,xmm2
    movss [r8+rbx*4],xmm1
    inc ebx
    jmp .bgi
.bgid:
    xor ebx,ebx
.clrc:
    cmp ebx,2
    jge .clrcd
    xor r14d,r14d
.clrs:
    cmp r14d,[r12+SV_START]
    jge .clrse
    mov eax,ebx
    imul eax,eax,NBANDS
    add eax,r14d
    movsxd rax,eax
    lea r8,[r13+ST_OLDE]
    lea r9,[r13+ST_OLDL]
    lea r10,[r13+ST_OLDL2]
    mov dword [r8+rax*4],0
    mov ecx,[rel nm28]
    mov [r9+rax*4],ecx
    mov [r10+rax*4],ecx
    inc r14d
    jmp .clrs
.clrse:
    mov r14d,[r12+SV_END]
.clre:
    cmp r14d,NBANDS
    jge .clred
    mov eax,ebx
    imul eax,eax,NBANDS
    add eax,r14d
    movsxd rax,eax
    lea r8,[r13+ST_OLDE]
    lea r9,[r13+ST_OLDL]
    lea r10,[r13+ST_OLDL2]
    mov dword [r8+rax*4],0
    mov ecx,[rel nm28]
    mov [r9+rax*4],ecx
    mov [r10+rax*4],ecx
    inc r14d
    jmp .clre
.clred:
    inc ebx
    jmp .clrc
.clrcd:
    mov rdi,[r12+SV_RD]
    mov eax,[rdi+RD_RNG]
    mov [r13+ST_RNG],eax
    xor ebx,ebx
.deemph:
    cmp ebx,[r12+SV_CC]
    jge .deemphd
    mov rdi,[r12+SV_OUT+rbx*8]
    mov rsi,[r12+SV_PCM]
    mov edx,[r12+SV_N]
    mov ecx,[r12+SV_CC]
    mov r8d,ebx
    lea r9,[r13+ST_PREEMPH]
    mov eax,ebx
    shl eax,2
    movsxd rax,eax
    add r9,rax
    call sauti_opus_celt_deemph_asm wrt ..plt
    inc ebx
    jmp .deemph
.deemphd:
    mov dword [r13+ST_LOSS],0
    mov dword [r13+ST_PREFF],0
    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell wrt ..plt
    mov ecx,[r12+SV_LEN]
    shl ecx,3
    cmp eax,ecx
    jg .fail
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
