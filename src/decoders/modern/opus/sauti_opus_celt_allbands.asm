; CELT quant_all_bands (RFC 6716 §4.3.4). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_quant_all_bands_asm
extern sauti_opus_eband5ms
extern sauti_opus_range_tell_frac
extern sauti_opus_celt_quant_band_asm
extern sauti_opus_celt_quant_band_stereo_asm

NBANDS              equ 21
BITRES              equ 3
SPREAD_AGGRESSIVE   equ 3
CTX_SIZE            equ 40
CTX_I               equ 0
CTX_INTENSITY       equ 4
CTX_SPREAD          equ 8
CTX_TF              equ 12
CTX_DISABLE         equ 16
CTX_RD              equ 24
CTX_REMAINING       equ 32
CTX_SEED            equ 36

SV_START            equ 0
SV_END              equ 4
SV_X                equ 8
SV_Y                equ 16
SV_MASKS            equ 24
SV_PULSES           equ 32
SV_SHORT            equ 40
SV_SPREAD           equ 44
SV_DUAL             equ 48
SV_INTENSITY        equ 52
SV_TF               equ 56
SV_TOTAL            equ 64
SV_BALANCE          equ 68
SV_RD               equ 72
SV_LM               equ 80
SV_CODED            equ 84
SV_SEEDP            equ 88
SV_DISABLE          equ 96
SV_M                equ 100
SV_B                equ 104
SV_C                equ 108
SV_NOFF             equ 112
SV_LBOFF            equ 116
SV_UPDATE           equ 120
SV_TELL             equ 128
SV_REMAIN           equ 132
SV_BBITS            equ 136
SV_N                equ 140
SV_EFFLOW           equ 144
SV_TFCHG            equ 148
SV_XCM              equ 152
SV_YCM              equ 156
SV_LAST             equ 160
SV_XP               equ 168
SV_YP               equ 176
SV_SCRATCH          equ 184
SV_NORM             equ 192
SV_NORM2            equ 200
SV_LOWBAND_SCR      equ 208
SV_FOLD_S           equ 216
SV_FOLD_E           equ 220
SV_CTX              equ 224
SV_LOW              equ 264
SV_LOUT             equ 272
SV_NORMSTORE        equ 288
FRAME               equ 8000

section .rodata
align 16
half: dd 0.5
one:  dd 0x3f800000

section .text

; rdi=dst rsi=src ecx=nfloats (n<=0: nop)
copy_nfloats:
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

; ecx=idx, r14=eband, r15d=M -> eax=M*eband[idx]
eband_m:
    movsxd rax,ecx
    movsx eax,word [r14+rax*2]
    imul eax,r15d
    ret

; r13=norm base -> [r12+SV_LOW], [r12+SV_LOUT]
prep_low_lout:
    xor rax,rax
    cmp dword [r12+SV_EFFLOW],-1
    je .nl
    movsxd rax,dword [r12+SV_EFFLOW]
    shl rax,2
    add rax,r13
.nl:
    mov [r12+SV_LOW],rax
    xor rax,rax
    cmp dword [r12+SV_LAST],0
    jne .no
    mov ecx,ebx
    call eband_m
    sub eax,[r12+SV_NOFF]
    movsxd rax,eax
    shl rax,2
    add rax,r13
.no:
    mov [r12+SV_LOUT],rax
    ret

; rdi=start esi=end rdx=X_ rcx=Y_ r8=collapse_masks r9=pulses
; [rbp+16]=shortBlocks [rbp+24]=spread [rbp+32]=dual_stereo [rbp+40]=intensity
; [rbp+48]=tf_res [rbp+56]=total_bits [rbp+64]=balance [rbp+72]=rd
; [rbp+80]=LM [rbp+88]=codedBands [rbp+96]=seed [rbp+104]=disable_inv
sauti_opus_celt_quant_all_bands_asm:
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

    mov [r12+SV_START],edi
    mov [r12+SV_END],esi
    mov [r12+SV_X],rdx
    mov [r12+SV_Y],rcx
    mov [r12+SV_MASKS],r8
    mov [r12+SV_PULSES],r9
    mov eax,[rbp+16]
    mov [r12+SV_SHORT],eax
    mov eax,[rbp+24]
    mov [r12+SV_SPREAD],eax
    mov eax,[rbp+32]
    mov [r12+SV_DUAL],eax
    mov eax,[rbp+40]
    mov [r12+SV_INTENSITY],eax
    mov rax,[rbp+48]
    mov [r12+SV_TF],rax
    mov eax,[rbp+56]
    mov [r12+SV_TOTAL],eax
    mov eax,[rbp+64]
    mov [r12+SV_BALANCE],eax
    mov rax,[rbp+72]
    mov [r12+SV_RD],rax
    mov eax,[rbp+80]
    mov [r12+SV_LM],eax
    mov eax,[rbp+88]
    mov [r12+SV_CODED],eax
    mov rax,[rbp+96]
    mov [r12+SV_SEEDP],rax
    mov eax,[rbp+104]
    mov [r12+SV_DISABLE],eax

    mov ecx,[r12+SV_LM]
    mov eax,1
    shl eax,cl
    mov [r12+SV_M],eax
    mov r15d,eax
    cmp dword [r12+SV_SHORT],0
    je .b1
    mov [r12+SV_B],eax
    jmp .bg
.b1:
    mov dword [r12+SV_B],1
.bg:
    cmp qword [r12+SV_Y],0
    je .c1
    mov dword [r12+SV_C],2
    jmp .cg
.c1:
    mov dword [r12+SV_C],1
.cg:
    lea r14,[rel sauti_opus_eband5ms]
    mov ecx,[r12+SV_START]
    call eband_m
    mov [r12+SV_NOFF],eax
    lea rax,[r12+SV_NORMSTORE]
    mov [r12+SV_NORM],rax
    mov ecx,NBANDS-1
    call eband_m
    sub eax,[r12+SV_NOFF]
    movsxd rax,eax
    shl rax,2
    add rax,[r12+SV_NORM]
    mov [r12+SV_NORM2],rax
    mov ecx,NBANDS-1
    call eband_m
    movsxd rax,eax
    shl rax,2
    add rax,[r12+SV_X]
    mov [r12+SV_LOWBAND_SCR],rax
    mov dword [r12+SV_LBOFF],0
    mov dword [r12+SV_UPDATE],1

    lea rdi,[r12+SV_CTX]
    xor eax,eax
    mov ecx,5
    rep stosq
    mov rax,[r12+SV_RD]
    mov [r12+SV_CTX+CTX_RD],rax
    mov eax,[r12+SV_INTENSITY]
    mov [r12+SV_CTX+CTX_INTENSITY],eax
    mov rax,[r12+SV_SEEDP]
    mov eax,[rax]
    mov [r12+SV_CTX+CTX_SEED],eax
    mov eax,[r12+SV_SPREAD]
    mov [r12+SV_CTX+CTX_SPREAD],eax
    mov eax,[r12+SV_DISABLE]
    mov [r12+SV_CTX+CTX_DISABLE],eax

    mov ebx,[r12+SV_START]
.loop:
    cmp ebx,[r12+SV_END]
    jge .done
    mov [r12+SV_CTX+CTX_I],ebx
    xor eax,eax
    mov ecx,[r12+SV_END]
    dec ecx
    cmp ebx,ecx
    sete al
    mov [r12+SV_LAST],eax
    mov dword [r12+SV_EFFLOW],-1

    mov ecx,ebx
    call eband_m
    movsxd r13,eax
    shl r13,2
    mov rax,[r12+SV_X]
    add rax,r13
    mov [r12+SV_XP],rax
    cmp qword [r12+SV_Y],0
    je .ynull
    mov rax,[r12+SV_Y]
    add rax,r13
    mov [r12+SV_YP],rax
    jmp .yg
.ynull:
    mov qword [r12+SV_YP],0
.yg:
    mov ecx,ebx
    inc ecx
    call eband_m
    mov r13d,eax
    mov ecx,ebx
    call eband_m
    sub r13d,eax
    mov [r12+SV_N],r13d

    mov rdi,[r12+SV_RD]
    call sauti_opus_range_tell_frac wrt ..plt
    mov [r12+SV_TELL],eax
    cmp ebx,[r12+SV_START]
    je .nobal
    sub [r12+SV_BALANCE],eax
.nobal:
    mov eax,[r12+SV_TOTAL]
    sub eax,[r12+SV_TELL]
    dec eax
    mov [r12+SV_REMAIN],eax
    mov [r12+SV_CTX+CTX_REMAINING],eax

    mov eax,[r12+SV_CODED]
    dec eax
    cmp ebx,eax
    jg .bzero
    mov eax,[r12+SV_CODED]
    sub eax,ebx
    mov ecx,3
    cmp eax,ecx
    cmovg eax,ecx
    mov ecx,eax
    mov eax,[r12+SV_BALANCE]
    cdq
    idiv ecx
    mov rdx,[r12+SV_PULSES]
    add eax,[rdx+rbx*4]
    mov ecx,eax
    mov eax,[r12+SV_REMAIN]
    inc eax
    cmp eax,ecx
    cmovg eax,ecx
    mov ecx,16383
    cmp eax,ecx
    cmovg eax,ecx
    xor ecx,ecx
    cmp eax,ecx
    cmovl eax,ecx
    mov [r12+SV_BBITS],eax
    jmp .bgot
.bzero:
    mov dword [r12+SV_BBITS],0
.bgot:
    mov ecx,ebx
    call eband_m
    sub eax,[r12+SV_N]
    cmp eax,[r12+SV_NOFF]
    jge .lbok
    mov eax,[r12+SV_START]
    inc eax
    cmp ebx,eax
    jne .nlb
.lbok:
    cmp dword [r12+SV_UPDATE],0
    jne .setlb
    cmp dword [r12+SV_LBOFF],0
    jne .nlb
.setlb:
    mov [r12+SV_LBOFF],ebx
.nlb:
    mov eax,[r12+SV_START]
    inc eax
    cmp ebx,eax
    jne .nomv
    mov ecx,[r12+SV_START]
    call eband_m
    mov r13d,eax
    mov ecx,[r12+SV_START]
    inc ecx
    call eband_m
    sub eax,r13d
    mov r13d,eax                    ; n1
    mov ecx,[r12+SV_START]
    add ecx,2
    call eband_m
    mov r8d,eax
    mov ecx,[r12+SV_START]
    inc ecx
    call eband_m
    sub r8d,eax                     ; n2
    mov ecx,r8d
    sub ecx,r13d                    ; n2-n1
    mov eax,r13d
    add eax,r13d
    sub eax,r8d                     ; 2*n1-n2
    movsxd rsi,eax
    shl rsi,2
    add rsi,[r12+SV_NORM]
    movsxd rdi,r13d
    shl rdi,2
    add rdi,[r12+SV_NORM]
    call copy_nfloats
    cmp dword [r12+SV_DUAL],0
    je .nomv
    mov ecx,r8d
    sub ecx,r13d
    mov eax,r13d
    add eax,r13d
    sub eax,r8d
    movsxd rsi,eax
    shl rsi,2
    add rsi,[r12+SV_NORM2]
    movsxd rdi,r13d
    shl rdi,2
    add rdi,[r12+SV_NORM2]
    call copy_nfloats
.nomv:
    mov rax,[r12+SV_TF]
    mov eax,[rax+rbx*4]
    mov [r12+SV_TFCHG],eax
    mov [r12+SV_CTX+CTX_TF],eax
    mov rax,[r12+SV_LOWBAND_SCR]
    mov [r12+SV_SCRATCH],rax
    cmp dword [r12+SV_LAST],0
    je .scok
    mov qword [r12+SV_SCRATCH],0
.scok:
    cmp dword [r12+SV_LBOFF],0
    je .fullcm
    cmp dword [r12+SV_SPREAD],SPREAD_AGGRESSIVE
    jne .dofold
    cmp dword [r12+SV_B],1
    jg .dofold
    cmp dword [r12+SV_TFCHG],0
    jge .fullcm
.dofold:
    mov ecx,[r12+SV_LBOFF]
    call eband_m
    sub eax,[r12+SV_NOFF]
    sub eax,[r12+SV_N]
    xor ecx,ecx
    cmp eax,ecx
    cmovl eax,ecx
    mov [r12+SV_EFFLOW],eax
    mov r13d,[r12+SV_LBOFF]
.fs:
    dec r13d
    mov ecx,r13d
    call eband_m
    mov edx,[r12+SV_EFFLOW]
    add edx,[r12+SV_NOFF]
    cmp eax,edx
    jg .fs
    mov [r12+SV_FOLD_S],r13d
    mov r13d,[r12+SV_LBOFF]
    dec r13d
.fe:
    inc r13d
    cmp r13d,ebx
    jge .fed
    mov ecx,r13d
    call eband_m
    mov edx,[r12+SV_EFFLOW]
    add edx,[r12+SV_NOFF]
    add edx,[r12+SV_N]
    cmp eax,edx
    jl .fe
.fed:
    mov [r12+SV_FOLD_E],r13d
    mov dword [r12+SV_XCM],0
    mov dword [r12+SV_YCM],0
    mov r13d,[r12+SV_FOLD_S]
.foldi:
    mov eax,r13d
    imul eax,[r12+SV_C]
    mov rdx,[r12+SV_MASKS]
    movzx ecx,byte [rdx+rax]
    or [r12+SV_XCM],ecx
    mov eax,r13d
    imul eax,[r12+SV_C]
    add eax,[r12+SV_C]
    dec eax
    movzx ecx,byte [rdx+rax]
    or [r12+SV_YCM],ecx
    inc r13d
    cmp r13d,[r12+SV_FOLD_E]
    jl .foldi
    jmp .cmok
.fullcm:
    mov ecx,[r12+SV_B]
    mov eax,1
    shl eax,cl
    dec eax
    mov [r12+SV_XCM],eax
    mov [r12+SV_YCM],eax
.cmok:
    cmp dword [r12+SV_DUAL],0
    je .nomerge
    cmp ebx,[r12+SV_INTENSITY]
    jne .nomerge
    mov dword [r12+SV_DUAL],0
    mov ecx,ebx
    call eband_m
    sub eax,[r12+SV_NOFF]
    mov ecx,eax
    xor r13d,r13d
    movss xmm2,[rel half]
.mj:
    cmp r13d,ecx
    jge .nomerge
    mov rax,[r12+SV_NORM]
    movss xmm0,[rax+r13*4]
    mov rdx,[r12+SV_NORM2]
    addss xmm0,[rdx+r13*4]
    mulss xmm0,xmm2
    movss [rax+r13*4],xmm0
    inc r13d
    jmp .mj
.nomerge:
    cmp dword [r12+SV_DUAL],0
    je .nonds
    mov r13,[r12+SV_NORM]
    call prep_low_lout
    sub rsp,32
    mov eax,[r12+SV_LM]
    mov [rsp],rax
    mov rax,[r12+SV_LOUT]
    mov [rsp+8],rax
    mov rax,[r12+SV_SCRATCH]
    mov [rsp+16],rax
    mov eax,[r12+SV_XCM]
    mov [rsp+24],rax
    lea rdi,[r12+SV_CTX]
    mov rsi,[r12+SV_XP]
    mov edx,[r12+SV_N]
    mov ecx,[r12+SV_BBITS]
    sar ecx,1
    mov r8d,[r12+SV_B]
    mov r9,[r12+SV_LOW]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm wrt ..plt
    add rsp,32
    mov [r12+SV_XCM],eax
    mov r13,[r12+SV_NORM2]
    call prep_low_lout
    sub rsp,32
    mov eax,[r12+SV_LM]
    mov [rsp],rax
    mov rax,[r12+SV_LOUT]
    mov [rsp+8],rax
    mov rax,[r12+SV_SCRATCH]
    mov [rsp+16],rax
    mov eax,[r12+SV_YCM]
    mov [rsp+24],rax
    lea rdi,[r12+SV_CTX]
    mov rsi,[r12+SV_YP]
    mov edx,[r12+SV_N]
    mov ecx,[r12+SV_BBITS]
    sar ecx,1
    mov r8d,[r12+SV_B]
    mov r9,[r12+SV_LOW]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm wrt ..plt
    add rsp,32
    mov [r12+SV_YCM],eax
    jmp .stored
.nonds:
    mov eax,[r12+SV_XCM]
    or eax,[r12+SV_YCM]
    mov [r12+SV_XCM],eax
    mov r13,[r12+SV_NORM]
    call prep_low_lout
    cmp qword [r12+SV_YP],0
    je .mono
    sub rsp,48
    mov rax,[r12+SV_LOW]
    mov [rsp],rax
    mov eax,[r12+SV_LM]
    mov [rsp+8],rax
    mov rax,[r12+SV_LOUT]
    mov [rsp+16],rax
    mov rax,[r12+SV_SCRATCH]
    mov [rsp+24],rax
    mov eax,[r12+SV_XCM]
    mov [rsp+32],rax
    lea rdi,[r12+SV_CTX]
    mov rsi,[r12+SV_XP]
    mov rdx,[r12+SV_YP]
    mov ecx,[r12+SV_N]
    mov r8d,[r12+SV_BBITS]
    mov r9d,[r12+SV_B]
    call sauti_opus_celt_quant_band_stereo_asm wrt ..plt
    add rsp,48
    mov [r12+SV_XCM],eax
    mov [r12+SV_YCM],eax
    jmp .stored
.mono:
    sub rsp,32
    mov eax,[r12+SV_LM]
    mov [rsp],rax
    mov rax,[r12+SV_LOUT]
    mov [rsp+8],rax
    mov rax,[r12+SV_SCRATCH]
    mov [rsp+16],rax
    mov eax,[r12+SV_XCM]
    mov [rsp+24],rax
    lea rdi,[r12+SV_CTX]
    mov rsi,[r12+SV_XP]
    mov edx,[r12+SV_N]
    mov ecx,[r12+SV_BBITS]
    mov r8d,[r12+SV_B]
    mov r9,[r12+SV_LOW]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm wrt ..plt
    add rsp,32
    mov [r12+SV_XCM],eax
    mov [r12+SV_YCM],eax
.stored:
    mov eax,ebx
    imul eax,[r12+SV_C]
    mov rdx,[r12+SV_MASKS]
    mov ecx,[r12+SV_XCM]
    mov [rdx+rax],cl
    add eax,[r12+SV_C]
    dec eax
    mov ecx,[r12+SV_YCM]
    mov [rdx+rax],cl
    mov rdx,[r12+SV_PULSES]
    mov eax,[rdx+rbx*4]
    add eax,[r12+SV_TELL]
    add [r12+SV_BALANCE],eax
    mov eax,[r12+SV_N]
    shl eax,BITRES
    xor ecx,ecx
    cmp dword [r12+SV_BBITS],eax
    setg cl
    mov [r12+SV_UPDATE],ecx
    inc ebx
    jmp .loop

.done:
    mov rax,[r12+SV_SEEDP]
    mov ecx,[r12+SV_CTX+CTX_SEED]
    mov [rax],ecx
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
