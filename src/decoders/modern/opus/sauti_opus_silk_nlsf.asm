; SILK NLSF / LPC (RFC 6716 §4.2). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM, integer arithmetic.
default rel
global sauti_opus_silk_nlsf_decode_asm
global sauti_opus_silk_nlsf_unpack_asm
global sauti_opus_silk_nlsf2a_asm
global sauti_opus_silk_bwexpander_asm
global sauti_opus_silk_lpc_analysis_filter_asm
global sauti_opus_silk_lpc_inverse_pred_gain_asm
global sauti_opus_silk_sum_sqr_shift_asm
extern sauti_silk_lsf_cos_tab_q12

CB_ORDER        equ 2
CB_QSTEP        equ 4
CB_NLSF         equ 8
CB_WGHT         equ 16
CB_PRED         equ 32
CB_ECSEL        equ 40
CB_DMIN         equ 56
MAX_LPC_ORDER   equ 16
A_LIMIT         equ 16773028
FIX_01_Q10      equ 102
FIX_0999_Q16    equ 65470
INV_GAIN_MIN    equ 107374

section .rodata
align 16
ordering16: db 0,15,8,7,4,11,12,3,2,13,10,5,6,9,14,1
ordering10: db 0,9,6,3,4,5,8,1,2,7

section .text

; edi=x -> eax  (0 -> 32)
clz32:
    test edi,edi
    jnz .nz
    mov eax,32
    ret
.nz:
    bsr eax,edi
    xor eax,31
    ret

; edi=a esi=s -> eax
rshift_round:
    cmp esi,1
    jne .n
    mov eax,edi
    sar eax,1
    mov edx,edi
    and edx,1
    add eax,edx
    ret
.n:
    mov ecx,esi
    dec ecx
    mov eax,edi
    sar eax,cl
    inc eax
    sar eax,1
    ret

; rdi=a esi=s -> rax
rshift_round64:
    cmp esi,1
    jne .n
    mov rax,rdi
    sar rax,1
    mov rdx,rdi
    and edx,1
    add rax,rdx
    ret
.n:
    mov ecx,esi
    dec ecx
    mov rax,rdi
    sar rax,cl
    inc rax
    sar rax,1
    ret

; edi=a -> eax clamped i16
sat16:
    cmp edi,32767
    jg .hi
    cmp edi,-32768
    jl .lo
    mov eax,edi
    ret
.hi:
    mov eax,32767
    ret
.lo:
    mov eax,-32768
    ret

; edi=a esi=l1 edx=l2 -> eax
limit:
    cmp esi,edx
    jle .n
    ; l1>l2: clamp [l2,l1]
    cmp edi,esi
    cmovg edi,esi
    cmp edi,edx
    cmovl edi,edx
    mov eax,edi
    ret
.n:
    cmp edi,edx
    cmovg edi,edx
    cmp edi,esi
    cmovl edi,esi
    mov eax,edi
    ret

; edi=a -> eax
abs32:
    mov eax,edi
    test eax,eax
    jge .p
    neg eax
.p:
    ret

; edi=a esi=b -> eax  silk_SUB_SAT32
sub_sat32:
    mov eax,edi
    sub eax,esi
    mov ecx,edi
    sub ecx,esi
    test ecx,ecx
    js .neg
    ; (a-b) sign bit 0
    mov ecx,esi
    xor ecx,0x80000000
    and ecx,edi
    test ecx,ecx
    jns .ok
    mov eax,0x80000000
    ret
.neg:
    mov ecx,edi
    xor ecx,0x80000000
    and ecx,esi
    test ecx,ecx
    jns .ok
    mov eax,0x7fffffff
    ret
.ok:
    ret

; edi=a esi=s -> eax  lshift_sat32
lshift_sat32:
    push rbx
    mov ebx,esi                 ; s
    mov r8d,edi                 ; a
    mov ecx,ebx
    mov eax,0x80000000
    sar eax,cl                  ; INT32_MIN>>s
    mov edx,0x7fffffff
    sar edx,cl                  ; INT32_MAX>>s
    mov edi,r8d
    mov esi,eax
    call limit
    mov ecx,ebx
    shl eax,cl
    pop rbx
    ret

; edi=b32 esi=qres -> eax
inverse32_varq:
    push rbx
    push r12
    push r13
    push r14
    mov ebx,edi                 ; b32
    mov r12d,esi                ; qres
    call abs32
    mov edi,eax
    call clz32
    dec eax
    mov r13d,eax                ; b_headrm
    mov ecx,eax
    mov eax,ebx
    shl eax,cl                  ; b_nrm
    mov r14d,eax
    sar eax,16
    mov ecx,eax
    mov eax,0x1fffffff          ; INT32_MAX>>2
    cdq
    idiv ecx                    ; b_inv
    mov r8d,eax                 ; b_inv
    shl eax,16
    mov r9d,eax                 ; result
    ; err = LSHIFT32((1<<29)-SMULWB(b_nrm,b_inv),3)
    movsxd rax,r14d
    movsx rcx,r8w
    imul rax,rcx
    sar rax,16
    mov ecx,0x20000000
    sub ecx,eax
    shl ecx,3                   ; err
    ; result = SMLAWW(result, err, b_inv) = result + ((err*b_inv)>>16)
    movsxd rax,ecx
    movsxd rdx,r8d
    imul rax,rdx
    sar rax,16
    add r9d,eax
    ; lshift=61-b_headrm-qres
    mov eax,61
    sub eax,r13d
    sub eax,r12d
    cmp eax,0
    jg .pos
    neg eax
    mov edi,r9d
    mov esi,eax
    call lshift_sat32
    jmp .done
.pos:
    cmp eax,32
    jge .zero
    mov ecx,eax
    mov eax,r9d
    sar eax,cl
    jmp .done
.zero:
    xor eax,eax
.done:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=a esi=L
insertion_sort_all_i16:
    push rbx
    mov ebx,1
.i:
    cmp ebx,esi
    jge .leave
    movsx ecx,word [rdi+rbx*2]  ; value
    mov edx,ebx
    dec edx
    movsxd rdx,edx
.j:
    test rdx,rdx
    js .ins
    movsx eax,word [rdi+rdx*2]
    cmp ecx,eax
    jge .ins
    mov [rdi+rdx*2+2],ax
    dec rdx
    jmp .j
.ins:
    mov [rdi+rdx*2+2],cx
    inc ebx
    jmp .i
.leave:
    pop rbx
    ret

; rdi=nlsf rsi=dmin edx=L
nlsf_stabilize:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],rsi
    mov [rsp+16],edx
    xor r12d,r12d               ; loops
.loop:
    cmp r12d,20
    jge .sort
    mov rdi,[rsp]
    mov rsi,[rsp+8]
    movsx eax,word [rdi]
    movsx ecx,word [rsi]
    sub eax,ecx
    mov [rsp+20],eax            ; min_diff
    xor r13d,r13d               ; I
    mov ebx,1
.mn:
    cmp ebx,[rsp+16]
    jge .tail
    movsx eax,word [rdi+rbx*2]
    movsx ecx,word [rdi+rbx*2-2]
    movsx edx,word [rsi+rbx*2]
    add ecx,edx
    sub eax,ecx
    cmp eax,[rsp+20]
    jge .mn1
    mov [rsp+20],eax
    mov r13d,ebx
.mn1:
    inc ebx
    jmp .mn
.tail:
    mov eax,[rsp+16]
    dec eax
    movsxd rax,eax
    movsx ebx,word [rdi+rax*2]
    inc eax
    movsx ecx,word [rsi+rax*2]
    add ebx,ecx
    mov eax,32768
    sub eax,ebx                 ; (1<<15)-(nlsf[L-1]+dmin[L])
    cmp eax,[rsp+20]
    jge .chk
    mov [rsp+20],eax
    mov r13d,[rsp+16]
.chk:
    cmp dword [rsp+20],0
    jge .leave
    test r13d,r13d
    jnz .iL
    mov ax,[rsi]
    mov [rdi],ax
    jmp .next
.iL:
    cmp r13d,[rsp+16]
    jne .mid
    mov eax,[rsp+16]
    movsxd rdx,eax
    movsx ecx,word [rsi+rdx*2]
    mov eax,32768
    sub eax,ecx
    dec rdx
    mov [rdi+rdx*2],ax
    jmp .next
.mid:
    xor r14d,r14d               ; min_center
    xor ebx,ebx
.mc:
    cmp ebx,r13d
    jge .mc1
    movsx eax,word [rsi+rbx*2]
    add r14d,eax
    inc ebx
    jmp .mc
.mc1:
    movsx eax,word [rsi+r13*2]
    sar eax,1
    add r14d,eax
    mov r15d,32768              ; max_center
    mov ebx,[rsp+16]
.xc:
    cmp ebx,r13d
    jle .xc1
    movsx eax,word [rsi+rbx*2]
    sub r15d,eax
    dec ebx
    jmp .xc
.xc1:
    movsx eax,word [rsi+r13*2]
    sar eax,1
    sub r15d,eax
    mov rdi,[rsp]
    mov eax,r13d
    dec eax
    movsxd rax,eax
    movsx edi,word [rdi+rax*2]
    mov rdx,[rsp]
    movsx eax,word [rdx+r13*2]
    add edi,eax
    mov esi,1
    call rshift_round
    mov edi,eax
    mov esi,r14d
    mov edx,r15d
    call limit
    mov ebx,eax                 ; center
    mov rdi,[rsp]
    mov rsi,[rsp+8]
    movsx ecx,word [rsi+r13*2]
    sar ecx,1
    sub ebx,ecx
    mov eax,r13d
    dec eax
    movsxd rax,eax
    mov [rdi+rax*2],bx
    movsx eax,bx
    movsx ecx,word [rsi+r13*2]
    add eax,ecx
    mov [rdi+r13*2],ax
.next:
    inc r12d
    jmp .loop
.sort:
    mov rdi,[rsp]
    mov esi,[rsp+16]
    call insertion_sort_all_i16
    mov rdi,[rsp]
    mov rsi,[rsp+8]
    movsx eax,word [rdi]
    movsx ecx,word [rsi]
    cmp eax,ecx
    cmovl eax,ecx
    mov [rdi],ax
    mov ebx,1
.up:
    cmp ebx,[rsp+16]
    jge .updone
    movsx eax,word [rdi+rbx*2-2]
    movsx ecx,word [rsi+rbx*2]
    add eax,ecx
    mov edi,eax
    call sat16
    mov rdi,[rsp]
    movsx ecx,word [rdi+rbx*2]
    cmp ecx,eax
    cmovl ecx,eax
    mov [rdi+rbx*2],cx
    inc ebx
    jmp .up
.updone:
    mov eax,[rsp+16]
    movsxd rdx,eax
    movsx ecx,word [rsi+rdx*2]
    mov eax,32768
    sub eax,ecx
    dec rdx
    movsx ecx,word [rdi+rdx*2]
    cmp ecx,eax
    cmovg ecx,eax
    mov [rdi+rdx*2],cx
    mov ebx,[rsp+16]
    sub ebx,2
.dn:
    test ebx,ebx
    js .leave
    movsx eax,word [rdi+rbx*2+2]
    movsx ecx,word [rsi+rbx*2+2]
    sub eax,ecx
    movsx ecx,word [rdi+rbx*2]
    cmp ecx,eax
    cmovg ecx,eax
    mov [rdi+rbx*2],cx
    dec ebx
    jmp .dn
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ec_ix rsi=pred_q8 rdx=cb ecx=cb1_index
sauti_opus_silk_nlsf_unpack_asm:
nlsf_unpack:
    push rbx
    push r12
    push r13
    push r14
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    movsx eax,word [rdx+CB_ORDER]
    imul ecx,eax
    sar ecx,1
    mov rax,[rdx+CB_ECSEL]
    add rax,rcx                 ; sel
    xor ebx,ebx
.u:
    movsx ecx,word [r14+CB_ORDER]
    cmp ebx,ecx
    jge .udone
    movzx edx,byte [rax]
    inc rax
    mov r8,rax
    ; ec_ix[i]=SMULBB((entry>>1)&7, 9)
    mov eax,edx
    shr eax,1
    and eax,7
    imul eax,eax,9
    mov [r12+rbx*2],ax
    ; pred_q8[i]=pred_q8[i+(entry&1)*(order-1)]
    mov eax,edx
    and eax,1
    movsx ecx,word [r14+CB_ORDER]
    dec ecx
    imul eax,ecx
    add eax,ebx
    mov rcx,[r14+CB_PRED]
    movzx eax,byte [rcx+rax]
    mov [r13+rbx],al
    ; ec_ix[i+1]
    mov eax,edx
    shr eax,5
    and eax,7
    imul eax,eax,9
    mov [r12+rbx*2+2],ax
    ; pred_q8[i+1]=pred[i+((entry>>4)&1)*(order-1)+1]
    mov eax,edx
    shr eax,4
    and eax,1
    movsx ecx,word [r14+CB_ORDER]
    dec ecx
    imul eax,ecx
    add eax,ebx
    inc eax
    mov rcx,[r14+CB_PRED]
    movzx eax,byte [rcx+rax]
    mov [r13+rbx+1],al
    mov rax,r8
    add ebx,2
    jmp .u
.udone:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=nlsf_q15 rsi=indices rdx=cb
sauti_opus_silk_nlsf_decode_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,128
    and rsp,-16
    mov [rsp],rdi               ; nlsf
    mov [rsp+8],rsi             ; indices
    mov [rsp+16],rdx            ; cb
    lea rdi,[rsp+32]            ; ec_ix
    lea rsi,[rsp+64]            ; pred_q8
    mov rax,[rsp+8]
    movsx ecx,byte [rax]
    mov rdx,[rsp+16]
    call nlsf_unpack
    xor r12d,r12d               ; out_q10=0
    mov rdx,[rsp+16]
    movsx ebx,word [rdx+CB_ORDER]
    dec ebx                     ; i=order-1
.res:
    test ebx,ebx
    js .resd
    ; pred_q10 = SMULBB(out_q10, (i16)pred_q8[i]) >> 8
    ; pred_q8 is uint8_t; (i16) of 179 is 179, not sign-extended i8
    movsx eax,r12w
    movzx ecx,byte [rsp+64+rbx]
    imul eax,ecx
    sar eax,8
    mov r13d,eax                ; pred_q10
    mov rax,[rsp+8]
    movsx eax,byte [rax+rbx+1]
    shl eax,10                  ; out_q10
    cmp eax,0
    jle .neg
    sub eax,FIX_01_Q10
    jmp .adj
.neg:
    je .adj
    add eax,FIX_01_Q10
.adj:
    ; SMLAWB(pred_q10, out_q10, quant_step_q16)
    mov rdx,[rsp+16]
    movsx ecx,word [rdx+CB_QSTEP]
    movsxd r8,eax
    movsx r9,cx
    imul r8,r9
    sar r8,16
    add r13d,r8d
    mov r12d,r13d
    mov [rsp+96+rbx*2],r13w     ; res_q10[i]
    dec ebx
    jmp .res
.resd:
    mov rax,[rsp+8]
    movsx eax,byte [rax]        ; indices[0]
    mov rdx,[rsp+16]
    movsx ecx,word [rdx+CB_ORDER]
    imul eax,ecx
    mov r14,[rdx+CB_NLSF]
    add r14,rax                 ; elem = cb1_nlsf_q8[indices[0]*order]
    mov r15,[rdx+CB_WGHT]
    movsxd rax,eax
    lea r15,[r15+rax*2]         ; wght = cb1_wght_q9[indices[0]*order]
    xor ebx,ebx
.comb:
    movsx ecx,word [rdx+CB_ORDER]
    cmp ebx,ecx
    jge .stab
    movsx eax,word [rsp+96+rbx*2]
    shl eax,14
    movsx ecx,word [r15+rbx*2]
    cdq
    idiv ecx
    movzx ecx,byte [r14+rbx]
    shl ecx,7
    add eax,ecx
    mov edi,eax
    xor esi,esi
    mov edx,32767
    call limit
    mov rdi,[rsp]
    mov [rdi+rbx*2],ax
    mov rdx,[rsp+16]
    inc ebx
    jmp .comb
.stab:
    mov rdi,[rsp]
    mov rsi,[rdx+CB_DMIN]
    movsx edx,word [rdx+CB_ORDER]
    call nlsf_stabilize
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ar esi=d edx=chirp_q16
sauti_opus_silk_bwexpander_asm:
    push rbx
    push r12
    push r13
    mov r12,rdi
    mov r13d,esi
    mov ebx,edx
    mov r8d,edx
    sub r8d,65536               ; minus_one
    xor ecx,ecx
.b:
    mov eax,r13d
    dec eax
    cmp ecx,eax
    jge .last
    movsx eax,word [r12+rcx*2]
    imul eax,ebx                ; MUL32 wrapping 32
    mov edi,eax
    mov esi,16
    push rcx
    push r8
    call rshift_round
    pop r8
    pop rcx
    mov [r12+rcx*2],ax
    mov eax,ebx
    imul eax,r8d
    mov edi,eax
    mov esi,16
    push rcx
    push r8
    call rshift_round
    pop r8
    pop rcx
    add ebx,eax
    inc ecx
    jmp .b
.last:
    mov eax,r13d
    dec eax
    movsxd rax,eax
    movsx edi,word [r12+rax*2]
    imul edi,ebx
    mov esi,16
    push rax
    call rshift_round
    pop rdx
    mov [r12+rdx*2],ax
    pop r13
    pop r12
    pop rbx
    ret

; rdi=ar esi=d edx=chirp_q16
bwexpander_32:
    push rbx
    push r12
    push r13
    mov r12,rdi
    mov r13d,esi
    mov ebx,edx
    mov r8d,edx
    sub r8d,65536
    xor ecx,ecx
.b:
    mov eax,r13d
    dec eax
    cmp ecx,eax
    jge .last
    ; SMULWW(chirp, ar[i])
    movsxd rax,ebx
    movsxd rdx,dword [r12+rcx*4]
    imul rax,rdx
    sar rax,16
    mov [r12+rcx*4],eax
    mov eax,ebx
    imul eax,r8d
    mov edi,eax
    mov esi,16
    push rcx
    push r8
    call rshift_round
    pop r8
    pop rcx
    add ebx,eax
    inc ecx
    jmp .b
.last:
    mov eax,r13d
    dec eax
    movsxd rdx,eax
    movsxd rax,ebx
    movsxd rcx,dword [r12+rdx*4]
    imul rax,rcx
    sar rax,16
    mov [r12+rdx*4],eax
    pop r13
    pop r12
    pop rbx
    ret

; rdi=a_qout rsi=a_qin edx=qout ecx=qin r8d=d
lpc_fit:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],rsi
    mov [rsp+16],edx
    mov [rsp+20],ecx
    mov [rsp+24],r8d
    xor r12d,r12d               ; i
.fit:
    cmp r12d,10
    jge .sat
    xor r13d,r13d               ; maxabs
    xor r14d,r14d               ; idx
    xor ebx,ebx
.mx:
    cmp ebx,[rsp+24]
    jge .mxd
    mov rdi,[rsp+8]
    mov edi,[rdi+rbx*4]
    call abs32
    cmp eax,r13d
    jle .mx1
    mov r13d,eax
    mov r14d,ebx
.mx1:
    inc ebx
    jmp .mx
.mxd:
    mov edi,r13d
    mov esi,[rsp+20]
    sub esi,[rsp+16]
    call rshift_round
    mov r13d,eax
    cmp eax,32767
    jle .fitd
    cmp eax,163838
    jle .ch
    mov eax,163838
.ch:
    ; chirp = 65470 - (LSHIFT32(maxabs-32767,14)/((maxabs*(idx+1))>>2))
    mov ecx,eax
    sub ecx,32767
    shl ecx,14
    mov edx,eax
    mov eax,r14d
    inc eax
    imul eax,edx
    sar eax,2
    mov esi,eax
    mov eax,ecx
    cdq
    idiv esi
    mov edx,FIX_0999_Q16
    sub edx,eax
    mov rdi,[rsp+8]
    mov esi,[rsp+24]
    call bwexpander_32
    inc r12d
    jmp .fit
.fitd:
    ; i != 10: round only
    xor ebx,ebx
    mov r15d,[rsp+20]
    sub r15d,[rsp+16]
.round:
    cmp ebx,[rsp+24]
    jge .fdone
    mov rsi,[rsp+8]
    mov edi,[rsi+rbx*4]
    mov esi,r15d
    call rshift_round
    mov rdi,[rsp]
    mov [rdi+rbx*2],ax
    inc ebx
    jmp .round
.sat:
    xor ebx,ebx
    mov r15d,[rsp+20]
    sub r15d,[rsp+16]
.satl:
    cmp ebx,[rsp+24]
    jge .fdone
    mov rsi,[rsp+8]
    mov edi,[rsi+rbx*4]
    mov esi,r15d
    call rshift_round
    mov edi,eax
    call sat16
    mov rdi,[rsp]
    mov [rdi+rbx*2],ax
    movsx eax,ax
    mov ecx,r15d
    shl eax,cl
    mov rsi,[rsp+8]
    mov [rsi+rbx*4],eax
    inc ebx
    jmp .satl
.fdone:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=a_q12 esi=order -> eax
sauti_opus_silk_lpc_inverse_pred_gain_asm:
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
    mov [rsp+8],esi
    xor r12d,r12d               ; dc
    xor ebx,ebx
.dc:
    cmp ebx,[rsp+8]
    jge .dcd
    mov rdi,[rsp]
    movsx eax,word [rdi+rbx*2]
    add r12d,eax
    shl eax,12                  ; QA-12=12
    mov [rsp+16+rbx*4],eax      ; a_qa[k]
    inc ebx
    jmp .dc
.dcd:
    cmp r12d,4096
    jl .okdc
    xor eax,eax
    jmp .igleave
.okdc:
    mov dword [rsp+112],0x40000000 ; inv_gain_q30
    mov ebx,[rsp+8]
    dec ebx                     ; k=order-1
.k:
    test ebx,ebx
    jle .k0
    mov eax,[rsp+16+rbx*4]
    cmp eax,A_LIMIT
    jg .fail
    cmp eax,-A_LIMIT
    jl .fail
    ; rc_q31 = -LSHIFT32(a_qa[k], 7)  because 31-QA=7
    shl eax,7
    neg eax
    mov r13d,eax                ; rc_q31
    ; rc_mult1 = SUB32(1<<30, SMMUL(rc,rc))
    mov eax,r13d
    imul r13d
    ; edx = high 32
    mov ecx,0x40000000
    sub ecx,edx
    mov r14d,ecx                ; rc_mult1
    ; inv_gain = LSHIFT32(SMMUL(inv_gain, rc_mult1), 2)
    mov eax,[rsp+112]
    imul r14d
    shl edx,2
    mov [rsp+112],edx
    cmp edx,INV_GAIN_MIN
    jl .fail
    mov edi,r14d
    call abs32
    mov edi,eax
    call clz32
    mov ecx,32
    sub ecx,eax
    mov [rsp+116],ecx           ; mult2q
    mov edi,r14d
    mov esi,ecx
    add esi,30
    call inverse32_varq
    mov r15d,eax                ; rc_mult2
    xor r12d,r12d               ; n
.n:
    mov eax,ebx
    inc eax
    sar eax,1
    cmp r12d,eax
    jge .nd
    mov r8d,[rsp+16+r12*4]      ; tmp1
    mov eax,ebx
    sub eax,r12d
    dec eax
    mov r9d,[rsp+16+rax*4]      ; tmp2
    ; RSHIFT_ROUND64((i64)tmp2*rc_q31, 31)
    movsxd rax,r9d
    movsxd rcx,r13d
    imul rax,rcx
    mov rdi,rax
    mov esi,31
    mov [rsp+120],r8d
    mov [rsp+124],r9d
    call rshift_round64
    mov esi,eax
    mov edi,[rsp+120]
    call sub_sat32
    movsxd rdi,eax
    movsxd rcx,r15d
    imul rdi,rcx
    mov esi,[rsp+116]
    call rshift_round64
    cmp rax,2147483647
    jg .fail
    cmp rax,-2147483648
    jl .fail
    mov [rsp+16+r12*4],eax
    ; second half
    movsxd rax,dword [rsp+120]  ; tmp1
    movsxd rcx,r13d
    imul rax,rcx
    mov rdi,rax
    mov esi,31
    call rshift_round64
    mov esi,eax
    mov edi,[rsp+124]
    call sub_sat32
    movsxd rdi,eax
    movsxd rcx,r15d
    imul rdi,rcx
    mov esi,[rsp+116]
    call rshift_round64
    cmp rax,2147483647
    jg .fail
    cmp rax,-2147483648
    jl .fail
    mov ecx,ebx
    sub ecx,r12d
    dec ecx
    mov [rsp+16+rcx*4],eax
    inc r12d
    jmp .n
.nd:
    dec ebx
    jmp .k
.k0:
    mov eax,[rsp+16]
    cmp eax,A_LIMIT
    jg .fail
    cmp eax,-A_LIMIT
    jl .fail
    shl eax,7
    neg eax
    mov r13d,eax
    mov eax,r13d
    imul r13d
    mov ecx,0x40000000
    sub ecx,edx
    mov eax,[rsp+112]
    imul ecx
    shl edx,2
    cmp edx,INV_GAIN_MIN
    jl .fail
    mov eax,edx
    jmp .igleave
.fail:
    xor eax,eax
.igleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=out rsi=cLSF edx=dd
nlsf2a_find_poly:
    push rbx
    push r12
    push r13
    push r14
    mov r12,rdi
    mov r13,rsi
    mov r14d,edx
    mov dword [r12],0x10000
    mov eax,[r13]
    neg eax
    mov [r12+4],eax
    mov ebx,1                   ; k
.pk:
    cmp ebx,r14d
    jge .pdone
    mov eax,ebx
    add eax,eax
    movsxd rax,eax
    mov r8d,[r13+rax*4]         ; ftmp=cLSF[2*k]
    ; out[k+1]=SUB32(LSHIFT32(out[k-1],1), RSHIFT_ROUND64(ftmp*out[k],16))
    mov eax,ebx
    dec eax
    mov eax,[r12+rax*4]
    add eax,eax
    mov r9d,eax                 ; LSHIFT32(out[k-1],1)
    movsxd rax,r8d
    movsxd rcx,dword [r12+rbx*4]
    imul rax,rcx
    mov rdi,rax
    mov esi,16
    push r8
    call rshift_round64
    pop r8
    sub r9d,eax
    mov eax,ebx
    inc eax
    mov [r12+rax*4],r9d
    mov ecx,ebx                 ; n=k
.pn:
    cmp ecx,1
    jle .pn1
    ; out[n]+= SUB32(out[n-2], RSHIFT_ROUND64(ftmp*out[n-1],16))
    mov eax,ecx
    dec eax
    movsxd rdx,eax
    movsxd rax,r8d
    movsxd r9,dword [r12+rdx*4]
    imul rax,r9
    mov rdi,rax
    mov esi,16
    push rcx
    push r8
    call rshift_round64
    pop r8
    pop rcx
    mov edx,ecx
    sub edx,2
    mov edx,[r12+rdx*4]
    sub edx,eax
    add [r12+rcx*4],edx
    dec ecx
    jmp .pn
.pn1:
    sub [r12+4],r8d             ; out[1]-=ftmp
    inc ebx
    jmp .pk
.pdone:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=a_q12 rsi=nlsf edx=d
sauti_opus_silk_nlsf2a_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,400
    and rsp,-16
    mov [rsp],rdi               ; a_q12
    mov [rsp+8],rsi             ; nlsf
    mov [rsp+16],edx            ; d
    mov eax,edx
    sar eax,1
    mov [rsp+20],eax            ; dd
    cmp edx,16
    jne .o10
    lea r12,[rel ordering16]
    jmp .ord
.o10:
    lea r12,[rel ordering10]
.ord:
    xor ebx,ebx
    lea r13,[rel sauti_silk_lsf_cos_tab_q12]
.cos:
    cmp ebx,[rsp+16]
    jge .cosd
    mov rsi,[rsp+8]
    movsx eax,word [rsi+rbx*2]
    mov ecx,eax
    sar ecx,8                   ; f_int = nlsf>>(15-7)
    mov edx,ecx
    shl edx,8
    sub eax,edx                 ; f_frac
    movsx r8d,word [r13+rcx*2]  ; cos_val
    inc ecx
    movsx r9d,word [r13+rcx*2]
    sub r9d,r8d                 ; delta
    ; ADD32(LSHIFT32(cos_val,8), MUL32(delta,f_frac))
    mov edx,r8d
    shl edx,8
    imul r9d,eax
    add edx,r9d
    mov edi,edx
    mov esi,4                   ; 20-16
    call rshift_round
    movzx ecx,byte [r12+rbx]
    mov [rsp+32+rcx*4],eax      ; cos_lsf[ordering[k]]
    inc ebx
    jmp .cos
.cosd:
    lea rdi,[rsp+128]           ; P[13]
    lea rsi,[rsp+32]            ; cos_lsf[0]
    mov edx,[rsp+20]
    call nlsf2a_find_poly
    lea rdi,[rsp+180]           ; Q[13]
    lea rsi,[rsp+36]            ; cos_lsf[1]
    mov edx,[rsp+20]
    call nlsf2a_find_poly
    xor ebx,ebx
.comb:
    cmp ebx,[rsp+20]
    jge .combd
    mov eax,[rsp+128+rbx*4+4]
    add eax,[rsp+128+rbx*4]     ; ptmp
    mov ecx,[rsp+180+rbx*4+4]
    sub ecx,[rsp+180+rbx*4]     ; qtmp
    ; a32[k]=SUB32(-qtmp,ptmp)
    mov edx,ecx
    neg edx
    sub edx,eax
    mov [rsp+240+rbx*4],edx
    ; a32[d-k-1]=SUB32(qtmp,ptmp)
    sub ecx,eax
    mov eax,[rsp+16]
    sub eax,ebx
    dec eax
    mov [rsp+240+rax*4],ecx
    inc ebx
    jmp .comb
.combd:
    mov rdi,[rsp]
    lea rsi,[rsp+240]
    mov edx,12
    mov ecx,17
    mov r8d,[rsp+16]
    call lpc_fit
    xor r12d,r12d
.stab:
    mov rdi,[rsp]
    mov esi,[rsp+16]
    call sauti_opus_silk_lpc_inverse_pred_gain_asm
    test eax,eax
    jnz .sdone
    cmp r12d,16
    jge .sdone
    ; bwexpander_32(a32,d,65536-LSHIFT32(2,i))
    mov ecx,r12d
    mov edx,2
    shl edx,cl
    mov eax,65536
    sub eax,edx
    lea rdi,[rsp+240]
    mov esi,[rsp+16]
    mov edx,eax
    call bwexpander_32
    xor ebx,ebx
.cpy:
    cmp ebx,[rsp+16]
    jge .cpyd
    mov edi,[rsp+240+rbx*4]
    mov esi,5                   ; 16+1-12
    call rshift_round
    mov rdi,[rsp]
    mov [rdi+rbx*2],ax
    inc ebx
    jmp .cpy
.cpyd:
    inc r12d
    jmp .stab
.sdone:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=out rsi=in rdx=B ecx=len r8d=d
sauti_opus_silk_lpc_analysis_filter_asm:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15d,ecx
    mov ebx,r8d                 ; d
    mov r8d,ebx                 ; ix=d
.ix:
    cmp r8d,r15d
    jge .zero
    ; p=&in[ix-1]
    mov eax,r8d
    dec eax
    movsxd rax,eax
    lea r9,[r13+rax*2]
    movsx eax,word [r9]
    movsx ecx,word [r14]
    imul eax,ecx                ; SMULBB
    mov r10d,eax
    mov r11d,1
.j:
    cmp r11d,ebx
    jge .jd
    mov eax,r11d
    neg eax
    movsxd rax,eax
    movsx eax,word [r9+rax*2]
    movsx ecx,word [r14+r11*2]
    imul eax,ecx
    add r10d,eax
    inc r11d
    jmp .j
.jd:
    movsx eax,word [r9+2]       ; p[1]
    shl eax,12
    sub eax,r10d
    mov edi,eax
    mov esi,12
    push r8
    push r10
    call rshift_round
    pop r10
    pop r8
    mov edi,eax
    call sat16
    mov ecx,r8d
    mov [r12+rcx*2],ax
    inc r8d
    jmp .ix
.zero:
    xor eax,eax
.z:
    cmp eax,ebx
    jge .afdone
    mov word [r12+rax*2],0
    inc eax
    jmp .z
.afdone:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=energy rsi=shift rdx=x ecx=len
sauti_opus_silk_sum_sqr_shift_asm:
    push rbx
    push r12
    push r13
    push r14
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov ebx,ecx                 ; len
    mov edi,ecx
    call clz32
    mov r8d,31
    sub r8d,eax                 ; shft
    mov r9d,ebx                 ; nrg=len
    xor r10d,r10d               ; i
.p1:
    mov eax,ebx
    dec eax
    cmp r10d,eax
    jge .p1t
    movsx eax,word [r14+r10*2]
    imul eax,eax
    movsx ecx,word [r14+r10*2+2]
    imul ecx,ecx
    add eax,ecx
    mov ecx,r8d
    shr eax,cl
    add r9d,eax
    add r10d,2
    jmp .p1
.p1t:
    cmp r10d,ebx
    jge .p1d
    movsx eax,word [r14+r10*2]
    imul eax,eax
    mov ecx,r8d
    shr eax,cl
    add r9d,eax
.p1d:
    ; shft = MAXI(0, shft+3-clz32(nrg))
    mov r10d,r8d
    add r10d,3
    mov edi,r9d
    call clz32
    sub r10d,eax
    cmp r10d,0
    jg .sh
    xor r10d,r10d
.sh:
    xor r9d,r9d
    xor r8d,r8d                 ; i
.p2:
    mov eax,ebx
    dec eax
    cmp r8d,eax
    jge .p2t
    movsx eax,word [r14+r8*2]
    imul eax,eax
    movsx ecx,word [r14+r8*2+2]
    imul ecx,ecx
    add eax,ecx
    mov ecx,r10d
    shr eax,cl
    add r9d,eax
    add r8d,2
    jmp .p2
.p2t:
    cmp r8d,ebx
    jge .p2d
    movsx eax,word [r14+r8*2]
    imul eax,eax
    mov ecx,r10d
    shr eax,cl
    add r9d,eax
.p2d:
    mov [r13],r10d
    mov [r12],r9d
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

