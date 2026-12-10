; CELT band shape decode (RFC 6716 §4.3.4). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_quant_band_n1_asm
global sauti_opus_celt_quant_partition_asm
global sauti_opus_celt_quant_band_asm
global sauti_opus_celt_quant_band_stereo_asm
extern sauti_opus_celt_compute_theta_asm
extern sauti_opus_celt_bits2pulses_asm
extern sauti_opus_celt_pulses2bits_asm
extern sauti_opus_celt_alg_unquant_asm
extern sauti_opus_celt_renorm_asm
extern sauti_opus_celt_haar1_asm
extern sauti_opus_celt_deinterleave_hadamard_asm
extern sauti_opus_celt_interleave_hadamard_asm
extern sauti_opus_celt_stereo_merge_asm
extern sauti_opus_range_bits
extern sauti_opus_cache_index
extern sauti_opus_cache_bits
extern sqrtf

CTX_I           equ 0
CTX_SPREAD      equ 8
CTX_TF          equ 12
CTX_RD          equ 24
CTX_REMAINING   equ 32
CTX_SEED        equ 36
SC_INV          equ 0
SC_IMID         equ 4
SC_ISIDE        equ 8
SC_DELTA        equ 12
SC_ITHETA       equ 16
SC_QALLOC       equ 20
BITRES          equ 3
NBANDS          equ 21

section .rodata
align 16
inv32768: dd 0x38000000
one:      dd 0x3f800000
inv256:   dd 0x3b800000
ninv256:  dd 0xbb800000
m1:       dd 0xbf800000
bit_interleave:
    db 0,1,1,1,2,3,3,3,2,3,3,3,2,3,3,3
bit_deinterleave:
    db 0x00,0x03,0x0C,0x0F,0x30,0x33,0x3C,0x3F,0xC0,0xC3,0xCC,0xCF,0xF0,0xF3,0xFC,0xFF

section .text

; edi=i -> eax
get_pulses:
    cmp edi,8
    jl .s
    mov eax,edi
    and eax,7
    add eax,8
    mov ecx,edi
    sar ecx,3
    dec ecx
    shl eax,cl
    ret
.s:
    mov eax,edi
    ret

; rdi=dst rsi=src ecx=nfloats
copy_nfloats:
    xor eax,eax
.c1:
    cmp eax,ecx
    jge .cd
    mov edx,[rsi+rax*4]
    mov [rdi+rax*4],edx
    inc eax
    jmp .c1
.cd:
    ret

; rdi=ctx rsi=X rdx=Y rcx=lowband_out -> eax=1
sauti_opus_celt_quant_band_n1_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov r12,rdi                 ; ctx
    mov r13,rsi                 ; X
    mov r14,rdx                 ; Y
    mov r15,rcx                 ; lowband_out
    mov rbx,rsi                 ; x=X
    xor r8d,r8d                 ; c
    xor r9d,r9d
    test r14,r14
    setnz r9b
    inc r9d                     ; 1+stereo
.c:
    cmp r8d,r9d
    jge .out
    xor eax,eax                 ; sign=0
    cmp dword [r12+CTX_REMAINING],8
    jl .set
    mov [rsp],r8d
    mov [rsp+4],r9d
    mov rdi,[r12+CTX_RD]
    mov esi,1
    call sauti_opus_range_bits wrt ..plt
    sub dword [r12+CTX_REMAINING],8
    mov r8d,[rsp]
    mov r9d,[rsp+4]
.set:
    test eax,eax
    jz .p1
    mov dword [rbx],0xbf800000  ; -1.f
    jmp .nxtx
.p1:
    mov dword [rbx],0x3f800000  ; 1.f
.nxtx:
    mov rbx,r14
    inc r8d
    jmp .c
.out:
    test r15,r15
    jz .ret1
    mov eax,[r13]
    mov [r15],eax
.ret1:
    mov eax,1
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ctx rsi=X edx=N ecx=b r8d=B r9=lowband
; [rbp+16]=LM  xmm0=gain  [rbp+24]=fill
sauti_opus_celt_quant_partition_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,192
    and rsp,-16
    mov [rsp],rdi               ; ctx
    mov [rsp+8],rsi             ; X
    mov [rsp+24],edx            ; N
    mov [rsp+28],ecx            ; b
    mov [rsp+32],r8d            ; B
    mov [rsp+44],r8d            ; B0=B
    mov [rsp+16],r9             ; lowband
    mov eax,[rbp+16]
    mov [rsp+40],eax            ; LM
    movss [rsp+48],xmm0         ; gain
    mov eax,[rbp+24]
    mov [rsp+36],eax            ; fill
    mov eax,[rdi+CTX_I]
    mov [rsp+52],eax            ; i
    mov dword [rsp+56],0        ; cm

    cmp dword [rsp+40],-1
    je .leaf
    ; cache = cache_bits + cache_index[(LM+1)*21+i]
    mov eax,[rsp+40]
    inc eax
    imul eax,eax,21
    add eax,[rsp+52]
    lea r11,[rel sauti_opus_cache_index]
    movsxd rdx,eax
    movsx eax,word [r11+rdx*2]
    lea r11,[rel sauti_opus_cache_bits]
    movsxd rdx,eax
    add r11,rdx                 ; cache
    movzx eax,byte [r11]        ; cache[0]
    movzx eax,byte [r11+rax]
    add eax,12
    cmp [rsp+28],eax            ; b>cache[cache[0]]+12
    jle .leaf
    cmp dword [rsp+24],2
    jle .leaf

    ; split
    sar dword [rsp+24],1        ; N>>=1
    mov eax,[rsp+24]
    movsxd rax,eax
    mov rsi,[rsp+8]
    lea rsi,[rsi+rax*4]
    mov [rsp+64],rsi            ; Y=X+N
    dec dword [rsp+40]          ; LM-=1
    cmp dword [rsp+32],1
    jne .bhalve
    mov eax,[rsp+36]
    mov edx,eax
    and eax,1
    add edx,edx
    or eax,edx
    mov [rsp+36],eax            ; fill=(fill&1)|(fill<<1)
.bhalve:
    mov eax,[rsp+32]
    inc eax
    sar eax,1
    mov [rsp+32],eax            ; B=(B+1)>>1

    ; compute_theta(ctx,&sctx,N,&b,B,B0,LM,0,&fill)
    sub rsp,32
    mov eax,[rsp+32+40]         ; LM (after sub, +32)
    mov [rsp],rax
    mov qword [rsp+8],0         ; stereo=0
    lea rax,[rsp+32+36]
    mov [rsp+16],rax            ; &fill
    mov rdi,[rsp+32]
    lea rsi,[rsp+32+80]         ; sctx
    mov edx,[rsp+32+24]         ; N
    lea rcx,[rsp+32+28]         ; &b
    mov r8d,[rsp+32+32]         ; B
    mov r9d,[rsp+32+44]         ; B0
    call sauti_opus_celt_compute_theta_asm wrt ..plt
    add rsp,32

    cvtsi2ss xmm0,dword [rsp+80+SC_IMID]
    mulss xmm0,[rel inv32768]
    movss [rsp+120],xmm0        ; mid
    cvtsi2ss xmm0,dword [rsp+80+SC_ISIDE]
    mulss xmm0,[rel inv32768]
    movss [rsp+124],xmm0        ; side
    mov eax,[rsp+80+SC_DELTA]
    mov [rsp+116],eax
    mov eax,[rsp+80+SC_ITHETA]
    mov [rsp+112],eax

    cmp dword [rsp+44],1
    jle .bits
    test dword [rsp+112],0x3fff
    jz .bits
    cmp dword [rsp+112],8192
    jle .dlo
    ; delta -= delta>>(4-LM)
    mov ecx,4
    sub ecx,[rsp+40]
    mov eax,[rsp+116]
    sar eax,cl
    sub [rsp+116],eax
    jmp .bits
.dlo:
    ; delta = imin(0, delta+(N<<3>>(5-LM)))
    mov ecx,5
    sub ecx,[rsp+40]
    mov eax,[rsp+24]
    shl eax,3
    sar eax,cl
    add eax,[rsp+116]
    xor edx,edx
    cmp eax,edx
    cmovg eax,edx
    mov [rsp+116],eax
.bits:
    ; mbits=imax(0,imin(b,(b-delta)/2))
    mov eax,[rsp+28]
    sub eax,[rsp+116]
    mov ecx,2
    cdq
    idiv ecx                    ; (b-delta)/2
    mov edx,[rsp+28]
    cmp eax,edx
    cmovg eax,edx               ; imin(b, ...)
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx               ; imax(0,...)
    mov [rsp+104],eax           ; mbits
    mov edx,[rsp+28]
    sub edx,eax
    mov [rsp+108],edx           ; sbits
    mov eax,[rsp+80+SC_QALLOC]
    mov rdi,[rsp]
    sub [rdi+CTX_REMAINING],eax
    ; next_lowband2
    mov rax,[rsp+16]
    test rax,rax
    jz .nl0
    mov ecx,[rsp+24]
    movsxd rcx,ecx
    lea rax,[rax+rcx*4]
    jmp .nl1
.nl0:
    xor eax,eax
.nl1:
    mov [rsp+72],rax
    mov rdi,[rsp]
    mov eax,[rdi+CTX_REMAINING]
    mov [rsp+128],eax           ; rebalance
    mov eax,[rsp+104]
    cmp eax,[rsp+108]
    jl .sfirst

    ; mbits>=sbits: partition X then Y
    sub rsp,16
    mov eax,[rsp+16+40]
    mov [rsp],rax               ; LM
    mov eax,[rsp+16+36]
    mov [rsp+8],rax             ; fill
    mov rdi,[rsp+16]
    mov rsi,[rsp+16+8]
    mov edx,[rsp+16+24]
    mov ecx,[rsp+16+104]
    mov r8d,[rsp+16+32]
    mov r9,[rsp+16+16]
    movss xmm0,[rsp+16+48]
    mulss xmm0,[rsp+16+120]     ; gain*mid
    call sauti_opus_celt_quant_partition_asm
    add rsp,16
    mov [rsp+56],eax            ; cm
    ; rebalance=mbits-(rebalance-remaining)
    mov rdi,[rsp]
    mov eax,[rsp+128]
    sub eax,[rdi+CTX_REMAINING]
    mov edx,[rsp+104]
    sub edx,eax
    mov [rsp+128],edx
    cmp edx,24
    jle .y2
    cmp dword [rsp+112],0
    je .y2
    sub edx,24
    add [rsp+108],edx
.y2:
    sub rsp,16
    mov eax,[rsp+16+40]
    mov [rsp],rax
    mov eax,[rsp+16+36]
    mov ecx,[rsp+16+32]         ; B
    sar eax,cl                  ; fill>>B
    mov [rsp+8],rax
    mov rdi,[rsp+16]
    mov rsi,[rsp+16+64]         ; Y
    mov edx,[rsp+16+24]
    mov ecx,[rsp+16+108]
    mov r8d,[rsp+16+32]
    mov r9,[rsp+16+72]
    movss xmm0,[rsp+16+48]
    mulss xmm0,[rsp+16+124]
    call sauti_opus_celt_quant_partition_asm
    add rsp,16
    mov ecx,[rsp+44]
    shr ecx,1
    shl eax,cl
    or [rsp+56],eax
    jmp .retcm

.sfirst:
    sub rsp,16
    mov eax,[rsp+16+40]
    mov [rsp],rax
    mov eax,[rsp+16+36]
    mov ecx,[rsp+16+32]
    sar eax,cl
    mov [rsp+8],rax
    mov rdi,[rsp+16]
    mov rsi,[rsp+16+64]
    mov edx,[rsp+16+24]
    mov ecx,[rsp+16+108]
    mov r8d,[rsp+16+32]
    mov r9,[rsp+16+72]
    movss xmm0,[rsp+16+48]
    mulss xmm0,[rsp+16+124]
    call sauti_opus_celt_quant_partition_asm
    add rsp,16
    mov ecx,[rsp+44]
    shr ecx,1
    shl eax,cl
    mov [rsp+56],eax
    mov rdi,[rsp]
    mov eax,[rsp+128]
    sub eax,[rdi+CTX_REMAINING]
    mov edx,[rsp+108]
    sub edx,eax
    mov [rsp+128],edx
    cmp edx,24
    jle .x2
    cmp dword [rsp+112],16384
    je .x2
    sub edx,24
    add [rsp+104],edx
.x2:
    sub rsp,16
    mov eax,[rsp+16+40]
    mov [rsp],rax
    mov eax,[rsp+16+36]
    mov [rsp+8],rax
    mov rdi,[rsp+16]
    mov rsi,[rsp+16+8]
    mov edx,[rsp+16+24]
    mov ecx,[rsp+16+104]
    mov r8d,[rsp+16+32]
    mov r9,[rsp+16+16]
    movss xmm0,[rsp+16+48]
    mulss xmm0,[rsp+16+120]
    call sauti_opus_celt_quant_partition_asm
    add rsp,16
    or [rsp+56],eax
    jmp .retcm

.leaf:
    mov edi,[rsp+52]
    mov esi,[rsp+40]
    mov edx,[rsp+28]
    call sauti_opus_celt_bits2pulses_asm wrt ..plt
    mov [rsp+60],eax            ; q
    mov edi,[rsp+52]
    mov esi,[rsp+40]
    mov edx,eax
    call sauti_opus_celt_pulses2bits_asm wrt ..plt
    mov r12,[rsp]
    sub [r12+CTX_REMAINING],eax
    mov r13d,eax                ; curr_bits
.wh:
    cmp dword [r12+CTX_REMAINING],0
    jge .whd
    cmp dword [rsp+60],0
    jle .whd
    add [r12+CTX_REMAINING],r13d
    dec dword [rsp+60]
    mov edi,[rsp+52]
    mov esi,[rsp+40]
    mov edx,[rsp+60]
    call sauti_opus_celt_pulses2bits_asm wrt ..plt
    mov r13d,eax
    mov r12,[rsp]
    sub [r12+CTX_REMAINING],eax
    jmp .wh
.whd:
    cmp dword [rsp+60],0
    je .zero
    mov edi,[rsp+60]
    call get_pulses
    mov rdi,[rsp+8]
    mov esi,[rsp+24]
    mov edx,eax                 ; K
    mov rax,[rsp]
    mov ecx,[rax+CTX_SPREAD]
    mov r8d,[rsp+32]
    mov r9,[rax+CTX_RD]
    movss xmm0,[rsp+48]
    call sauti_opus_celt_alg_unquant_asm wrt ..plt
    mov [rsp+56],eax
    jmp .retcm

.zero:
    mov ecx,[rsp+32]
    mov eax,1
    shl eax,cl
    dec eax
    mov r14d,eax                ; cm_mask
    and [rsp+36],eax            ; fill&=cm_mask
    cmp dword [rsp+36],0
    jne .fold
    ; memset X
    xor eax,eax
    mov ecx,[rsp+24]
    mov rdi,[rsp+8]
.mz:
    cmp eax,ecx
    jge .retcm
    mov dword [rdi+rax*4],0
    inc eax
    jmp .mz

.fold:
    mov rax,[rsp+16]
    test rax,rax
    jnz .lb
    ; LCG noise
    xor ebx,ebx
    mov r12,[rsp]
    mov r13,[rsp+8]
    mov r15d,[rsp+24]
.lcg:
    cmp ebx,r15d
    jge .lcgdone
    mov eax,[r12+CTX_SEED]
    imul eax,eax,1664525
    add eax,1013904223
    mov [r12+CTX_SEED],eax
    sar eax,20
    cvtsi2ss xmm0,eax
    movss [r13+rbx*4],xmm0
    inc ebx
    jmp .lcg
.lcgdone:
    mov [rsp+56],r14d
    jmp .ren
.lb:
    xor ebx,ebx
    mov r12,[rsp]
    mov r13,[rsp+8]
    mov r14,[rsp+16]
    mov r15d,[rsp+24]
.lbf:
    cmp ebx,r15d
    jge .lbdone
    mov eax,[r12+CTX_SEED]
    imul eax,eax,1664525
    add eax,1013904223
    mov [r12+CTX_SEED],eax
    test eax,0x8000
    jz .neg
    movss xmm0,[rel inv256]
    jmp .add
.neg:
    movss xmm0,[rel ninv256]
.add:
    addss xmm0,[r14+rbx*4]
    movss [r13+rbx*4],xmm0
    inc ebx
    jmp .lbf
.lbdone:
    mov eax,[rsp+36]
    mov [rsp+56],eax
.ren:
    mov rdi,[rsp+8]
    mov esi,[rsp+24]
    movss xmm0,[rsp+48]
    call sauti_opus_celt_renorm_asm wrt ..plt
.retcm:
    mov eax,[rsp+56]
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ctx rsi=X edx=N ecx=b r8d=B r9=lowband
; [rbp+16]=LM [rbp+24]=lowband_out xmm0=gain [rbp+32]=scratch [rbp+40]=fill
sauti_opus_celt_quant_band_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,160
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],rsi
    mov [rsp+40],edx            ; N0=N
    mov [rsp+44],ecx            ; b
    mov [rsp+48],r8d            ; B
    mov [rsp+96],r8d            ; orig B / longBlocks source
    mov [rsp+16],r9             ; lowband
    mov eax,[rbp+16]
    mov [rsp+56],eax            ; LM
    mov rax,[rbp+24]
    mov [rsp+24],rax            ; lowband_out
    movss [rsp+60],xmm0
    mov rax,[rbp+32]
    mov [rsp+32],rax            ; scratch
    mov eax,[rbp+40]
    mov [rsp+52],eax            ; fill
    mov dword [rsp+76],0        ; time_divide
    mov dword [rsp+80],0        ; recombine
    mov eax,[rdi+CTX_TF]
    mov [rsp+84],eax            ; tf_change
    xor eax,eax
    cmp dword [rsp+96],1
    sete al
    mov [rsp+88],eax            ; longBlocks
    ; N_B = N/B
    mov eax,[rsp+40]
    xor edx,edx
    div dword [rsp+48]
    mov [rsp+64],eax            ; N_B
    cmp dword [rsp+40],1
    jne .not1
    mov rdi,[rsp]
    mov rsi,[rsp+8]
    xor edx,edx                 ; Y=NULL
    mov rcx,[rsp+24]
    call sauti_opus_celt_quant_band_n1_asm
    jmp .leave
.not1:
    cmp dword [rsp+84],0
    jle .norec
    mov eax,[rsp+84]
    mov [rsp+80],eax            ; recombine=tf_change
.norec:
    mov rax,[rsp+32]
    test rax,rax
    jz .nocopy
    mov rax,[rsp+16]
    test rax,rax
    jz .nocopy
    cmp dword [rsp+80],0
    jne .docopy
    test dword [rsp+64],1
    jnz .copy2
    cmp dword [rsp+84],0
    jl .docopy
.copy2:
    cmp dword [rsp+96],1
    jle .nocopy
.docopy:
    mov rdi,[rsp+32]
    mov rsi,[rsp+16]
    mov ecx,[rsp+40]
    call copy_nfloats
    mov rax,[rsp+32]
    mov [rsp+16],rax            ; lowband=scratch
.nocopy:
    xor ebx,ebx                 ; k
.rec:
    cmp ebx,[rsp+80]
    jge .recdone
    mov rax,[rsp+16]
    test rax,rax
    jz .reci
    mov rdi,rax
    mov ecx,ebx
    mov esi,[rsp+40]
    sar esi,cl                  ; N>>k
    mov edx,1
    shl edx,cl                  ; 1<<k
    call sauti_opus_celt_haar1_asm wrt ..plt
.reci:
    mov eax,[rsp+52]
    mov edx,eax
    and eax,0xF
    shr edx,4
    lea r11,[rel bit_interleave]
    movzx eax,byte [r11+rax]
    movzx edx,byte [r11+rdx]
    shl edx,2
    or eax,edx
    mov [rsp+52],eax
    inc ebx
    jmp .rec
.recdone:
    mov ecx,[rsp+80]
    sar dword [rsp+48],cl       ; B>>=recombine
    shl dword [rsp+64],cl       ; N_B<<=recombine
.tdiv:
    test dword [rsp+64],1
    jnz .tdone
    cmp dword [rsp+84],0
    jge .tdone
    mov rax,[rsp+16]
    test rax,rax
    jz .tdi
    mov rdi,rax
    mov esi,[rsp+64]
    mov edx,[rsp+48]
    call sauti_opus_celt_haar1_asm wrt ..plt
.tdi:
    mov ecx,[rsp+48]
    mov eax,[rsp+52]
    shl eax,cl
    or [rsp+52],eax
    shl dword [rsp+48],1
    sar dword [rsp+64],1
    inc dword [rsp+76]
    inc dword [rsp+84]
    jmp .tdiv
.tdone:
    mov eax,[rsp+48]
    mov [rsp+68],eax            ; B0=B
    mov eax,[rsp+64]
    mov [rsp+72],eax            ; N_B0
    cmp dword [rsp+68],1
    jle .part
    mov rax,[rsp+16]
    test rax,rax
    jz .part
    mov rdi,rax
    mov ecx,[rsp+80]
    mov esi,[rsp+64]
    sar esi,cl                  ; N_B>>recombine
    mov edx,[rsp+68]
    shl edx,cl                  ; B0<<recombine
    mov ecx,[rsp+88]
    call sauti_opus_celt_deinterleave_hadamard_asm wrt ..plt
.part:
    sub rsp,16
    mov eax,[rsp+16+56]
    mov [rsp],rax               ; LM
    mov eax,[rsp+16+52]
    mov [rsp+8],rax             ; fill
    mov rdi,[rsp+16]
    mov rsi,[rsp+16+8]
    mov edx,[rsp+16+40]         ; N
    mov ecx,[rsp+16+44]
    mov r8d,[rsp+16+48]
    mov r9,[rsp+16+16]
    movss xmm0,[rsp+16+60]
    call sauti_opus_celt_quant_partition_asm
    add rsp,16
    mov [rsp+92],eax            ; cm
    cmp dword [rsp+68],1
    jle .noint
    mov rdi,[rsp+8]
    mov ecx,[rsp+80]
    mov esi,[rsp+64]
    sar esi,cl
    mov edx,[rsp+68]
    shl edx,cl
    mov ecx,[rsp+88]
    call sauti_opus_celt_interleave_hadamard_asm wrt ..plt
.noint:
    mov eax,[rsp+72]
    mov [rsp+64],eax            ; N_B=N_B0
    mov eax,[rsp+68]
    mov [rsp+48],eax            ; B=B0
    xor ebx,ebx
.td2:
    cmp ebx,[rsp+76]
    jge .td2d
    sar dword [rsp+48],1
    shl dword [rsp+64],1
    mov ecx,[rsp+48]
    mov eax,[rsp+92]
    shr eax,cl
    or [rsp+92],eax
    mov rdi,[rsp+8]
    mov esi,[rsp+64]
    mov edx,[rsp+48]
    call sauti_opus_celt_haar1_asm wrt ..plt
    inc ebx
    jmp .td2
.td2d:
    xor ebx,ebx
.rec2:
    cmp ebx,[rsp+80]
    jge .rec2d
    mov eax,[rsp+92]
    lea r11,[rel bit_deinterleave]
    movzx eax,byte [r11+rax]
    mov [rsp+92],eax
    mov rdi,[rsp+8]
    mov ecx,ebx
    mov esi,[rsp+40]
    sar esi,cl
    mov edx,1
    shl edx,cl
    call sauti_opus_celt_haar1_asm wrt ..plt
    inc ebx
    jmp .rec2
.rec2d:
    mov ecx,[rsp+80]
    shl dword [rsp+48],cl
    mov rax,[rsp+24]
    test rax,rax
    jz .mask
    cvtsi2ss xmm0,dword [rsp+40]
    call sqrtf wrt ..plt
    xor ebx,ebx
    mov r12,[rsp+8]
    mov r13,[rsp+24]
    mov r14d,[rsp+40]
.lbo:
    cmp ebx,r14d
    jge .mask
    movss xmm1,[r12+rbx*4]
    mulss xmm1,xmm0
    movss [r13+rbx*4],xmm1
    inc ebx
    jmp .lbo
.mask:
    mov ecx,[rsp+48]
    mov eax,1
    shl eax,cl
    dec eax
    and eax,[rsp+92]
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ctx rsi=X rdx=Y ecx=N r8d=b r9d=B
; [rbp+16]=lowband [rbp+24]=LM [rbp+32]=lowband_out [rbp+40]=scratch [rbp+48]=fill
sauti_opus_celt_quant_band_stereo_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,192
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],rsi
    mov [rsp+16],rdx
    mov [rsp+48],ecx            ; N
    mov [rsp+52],r8d            ; b
    mov [rsp+56],r9d            ; B
    mov rax,[rbp+16]
    mov [rsp+24],rax            ; lowband
    mov eax,[rbp+24]
    mov [rsp+68],eax            ; LM
    mov rax,[rbp+32]
    mov [rsp+32],rax            ; lowband_out
    mov rax,[rbp+40]
    mov [rsp+40],rax            ; scratch
    mov eax,[rbp+48]
    mov [rsp+60],eax            ; fill
    mov [rsp+64],eax            ; orig_fill
    cmp ecx,1
    jne .n1no
    mov rsi,[rsp+8]
    mov rdx,[rsp+16]
    mov rcx,[rsp+32]
    call sauti_opus_celt_quant_band_n1_asm
    jmp .sleave
.n1no:
    ; compute_theta(ctx,&sctx,N,&b,B,B,LM,1,&fill)
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax               ; LM
    mov qword [rsp+8],1         ; stereo
    lea rax,[rsp+32+60]
    mov [rsp+16],rax            ; &fill
    mov rdi,[rsp+32]
    lea rsi,[rsp+32+72]         ; sctx
    mov edx,[rsp+32+48]
    lea rcx,[rsp+32+52]         ; &b
    mov r8d,[rsp+32+56]
    mov r9d,[rsp+32+56]         ; B0=B
    call sauti_opus_celt_compute_theta_asm wrt ..plt
    add rsp,32
    mov eax,[rsp+72+SC_INV]
    mov [rsp+104],eax
    mov eax,[rsp+72+SC_DELTA]
    mov [rsp+112],eax
    mov eax,[rsp+72+SC_ITHETA]
    mov [rsp+108],eax
    mov eax,[rsp+72+SC_QALLOC]
    mov [rsp+116],eax
    cvtsi2ss xmm0,dword [rsp+72+SC_IMID]
    mulss xmm0,[rel inv32768]
    movss [rsp+120],xmm0
    cvtsi2ss xmm0,dword [rsp+72+SC_ISIDE]
    mulss xmm0,[rel inv32768]
    movss [rsp+124],xmm0
    cmp dword [rsp+48],2
    jne .wide

    xor eax,eax
    mov [rsp+132],eax           ; sign=0
    mov eax,[rsp+52]
    mov [rsp+96],eax            ; mbits=b
    mov dword [rsp+100],0       ; sbits=0
    mov eax,[rsp+108]
    test eax,eax
    jz .n2s
    cmp eax,16384
    je .n2s
    mov dword [rsp+100],8
.n2s:
    mov eax,[rsp+100]
    sub [rsp+96],eax
    xor r12d,r12d
    cmp dword [rsp+108],8192
    setg r12b                   ; c
    mov eax,[rsp+116]
    add eax,[rsp+100]
    mov rdi,[rsp]
    sub [rdi+CTX_REMAINING],eax
    test r12d,r12d
    jz .x2x
    mov rax,[rsp+16]
    mov [rsp+136],rax           ; x2=Y
    mov rax,[rsp+8]
    mov [rsp+144],rax           ; y2=X
    jmp .x2g
.x2x:
    mov rax,[rsp+8]
    mov [rsp+136],rax
    mov rax,[rsp+16]
    mov [rsp+144],rax
.x2g:
    cmp dword [rsp+100],0
    je .nosign
    mov rdi,[rsp]
    mov rdi,[rdi+CTX_RD]
    mov esi,1
    call sauti_opus_range_bits wrt ..plt
    mov [rsp+132],eax
.nosign:
    ; sign=1-2*sign
    mov eax,[rsp+132]
    add eax,eax
    mov edx,1
    sub edx,eax
    mov [rsp+132],edx
    ; quant_band(ctx,x2,N,mbits,B,lowband,LM,lowband_out,1.f,scratch,orig_fill)
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax               ; LM
    mov rax,[rsp+32+32]
    mov [rsp+8],rax             ; lowband_out
    mov rax,[rsp+32+40]
    mov [rsp+16],rax            ; scratch
    mov eax,[rsp+32+64]
    mov [rsp+24],rax            ; orig_fill
    mov rdi,[rsp+32]
    mov rsi,[rsp+32+136]
    mov edx,[rsp+32+48]
    mov ecx,[rsp+32+96]
    mov r8d,[rsp+32+56]
    mov r9,[rsp+32+24]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm
    add rsp,32
    mov [rsp+128],eax           ; cm
    ; y2[0]=-sign*x2[1]; y2[1]=sign*x2[0]
    mov rax,[rsp+136]
    mov rdx,[rsp+144]
    cvtsi2ss xmm1,dword [rsp+132]
    movss xmm0,[rax+4]
    mulss xmm0,xmm1
    xorps xmm2,xmm2
    subss xmm2,xmm0
    movss [rdx],xmm2
    movss xmm0,[rax]
    mulss xmm0,xmm1
    movss [rdx+4],xmm0
    ; scale X,Y by mid/side then butterfly
    mov rax,[rsp+8]
    mov rdx,[rsp+16]
    movss xmm0,[rel one]        ; unused
    movss xmm3,[rsp+120]        ; mid
    movss xmm4,[rsp+124]        ; side
    movss xmm0,[rax]
    mulss xmm0,xmm3
    movss [rax],xmm0
    movss xmm0,[rax+4]
    mulss xmm0,xmm3
    movss [rax+4],xmm0
    movss xmm0,[rdx]
    mulss xmm0,xmm4
    movss [rdx],xmm0
    movss xmm0,[rdx+4]
    mulss xmm0,xmm4
    movss [rdx+4],xmm0
    movss xmm0,[rax]
    movss xmm1,[rdx]
    movss xmm2,xmm0
    subss xmm0,xmm1
    addss xmm2,xmm1
    movss [rax],xmm0
    movss [rdx],xmm2
    movss xmm0,[rax+4]
    movss xmm1,[rdx+4]
    movss xmm2,xmm0
    subss xmm0,xmm1
    addss xmm2,xmm1
    movss [rax+4],xmm0
    movss [rdx+4],xmm2
    jmp .inv

.wide:
    ; mbits=imax(0,imin(b,(b-delta)/2))
    mov eax,[rsp+52]
    sub eax,[rsp+112]
    mov ecx,2
    cdq
    idiv ecx
    mov edx,[rsp+52]
    cmp eax,edx
    cmovg eax,edx
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx
    mov [rsp+96],eax
    mov edx,[rsp+52]
    sub edx,eax
    mov [rsp+100],edx
    mov eax,[rsp+116]
    mov rdi,[rsp]
    sub [rdi+CTX_REMAINING],eax
    mov eax,[rdi+CTX_REMAINING]
    mov [rsp+152],eax           ; rebalance
    mov eax,[rsp+96]
    cmp eax,[rsp+100]
    jl .wside
    ; X then Y
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax
    mov rax,[rsp+32+32]
    mov [rsp+8],rax
    mov rax,[rsp+32+40]
    mov [rsp+16],rax
    mov eax,[rsp+32+60]
    mov [rsp+24],rax            ; fill
    mov rdi,[rsp+32]
    mov rsi,[rsp+32+8]
    mov edx,[rsp+32+48]
    mov ecx,[rsp+32+96]
    mov r8d,[rsp+32+56]
    mov r9,[rsp+32+24]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm
    add rsp,32
    mov [rsp+128],eax
    mov rdi,[rsp]
    mov eax,[rsp+152]
    sub eax,[rdi+CTX_REMAINING]
    mov edx,[rsp+96]
    sub edx,eax
    mov [rsp+152],edx
    cmp edx,24
    jle .wy
    cmp dword [rsp+108],0
    je .wy
    sub edx,24
    add [rsp+100],edx
.wy:
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax
    xor eax,eax
    mov [rsp+8],rax             ; lowband_out=NULL
    mov [rsp+16],rax            ; scratch=NULL
    mov eax,[rsp+32+60]
    mov ecx,[rsp+32+56]
    sar eax,cl
    mov [rsp+24],rax            ; fill>>B
    mov rdi,[rsp+32]
    mov rsi,[rsp+32+16]         ; Y
    mov edx,[rsp+32+48]
    mov ecx,[rsp+32+100]
    mov r8d,[rsp+32+56]
    xor r9,r9                   ; lowband=NULL
    movss xmm0,[rsp+32+124]     ; side
    call sauti_opus_celt_quant_band_asm
    add rsp,32
    or [rsp+128],eax
    jmp .merge
.wside:
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax
    xor eax,eax
    mov [rsp+8],rax
    mov [rsp+16],rax
    mov eax,[rsp+32+60]
    mov ecx,[rsp+32+56]
    sar eax,cl
    mov [rsp+24],rax
    mov rdi,[rsp+32]
    mov rsi,[rsp+32+16]
    mov edx,[rsp+32+48]
    mov ecx,[rsp+32+100]
    mov r8d,[rsp+32+56]
    xor r9,r9
    movss xmm0,[rsp+32+124]
    call sauti_opus_celt_quant_band_asm
    add rsp,32
    mov [rsp+128],eax
    mov rdi,[rsp]
    mov eax,[rsp+152]
    sub eax,[rdi+CTX_REMAINING]
    mov edx,[rsp+100]
    sub edx,eax
    mov [rsp+152],edx
    cmp edx,24
    jle .wx
    cmp dword [rsp+108],16384
    je .wx
    sub edx,24
    add [rsp+96],edx
.wx:
    sub rsp,32
    mov eax,[rsp+32+68]
    mov [rsp],rax
    mov rax,[rsp+32+32]
    mov [rsp+8],rax
    mov rax,[rsp+32+40]
    mov [rsp+16],rax
    mov eax,[rsp+32+60]
    mov [rsp+24],rax
    mov rdi,[rsp+32]
    mov rsi,[rsp+32+8]
    mov edx,[rsp+32+48]
    mov ecx,[rsp+32+96]
    mov r8d,[rsp+32+56]
    mov r9,[rsp+32+24]
    movss xmm0,[rel one]
    call sauti_opus_celt_quant_band_asm
    add rsp,32
    or [rsp+128],eax
.merge:
    mov rdi,[rsp+8]
    mov rsi,[rsp+16]
    mov edx,[rsp+48]
    movss xmm0,[rsp+120]
    call sauti_opus_celt_stereo_merge_asm wrt ..plt
.inv:
    cmp dword [rsp+104],0
    je .sret
    xor ebx,ebx
    mov rax,[rsp+16]
    mov ecx,[rsp+48]
.invl:
    cmp ebx,ecx
    jge .sret
    xor dword [rax+rbx*4],0x80000000
    inc ebx
    jmp .invl
.sret:
    mov eax,[rsp+128]
.sleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
