; CELT theta / band split helpers (RFC 6716 §4.3.4.2). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_compute_qn_asm
global sauti_opus_celt_compute_theta_asm
extern sauti_opus_logn400
extern sauti_opus_range_decode
extern sauti_opus_range_update
extern sauti_opus_range_uint
extern sauti_opus_range_bit_logp
extern sauti_opus_range_tell_frac

; BandCtx
CTX_I           equ 0
CTX_INTENSITY   equ 4
CTX_DISABLE_INV equ 16
CTX_RD          equ 24
CTX_REMAINING   equ 32

; SplitCtx
SC_INV          equ 0
SC_IMID         equ 4
SC_ISIDE        equ 8
SC_DELTA        equ 12
SC_ITHETA       equ 16
SC_QALLOC       equ 20

QTHETA_OFFSET          equ 4
QTHETA_OFFSET_TWOPHASE equ 16
BITRES                 equ 3

section .rodata
align 16
exp2_table8:
    dw 16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048

section .text

; edi=v -> eax = floor(log2(v))+1, 0 if v==0
ilog32:
    xor eax,eax
    test edi,edi
    jz .z
    bsr eax,edi
    inc eax
.z:
    ret

; edi=v -> eax = isqrt32(v)
isqrt32:
    push rbx
    push r12
    mov r12d,edi                ; v
    call ilog32
    dec eax
    sar eax,1
    mov ebx,eax                 ; bshift
    mov ecx,eax
    mov eax,1
    shl eax,cl
    mov r8d,eax                 ; b
    xor r9d,r9d                 ; r
.do:
    mov eax,r9d
    add eax,eax
    add eax,r8d                 ; (r<<1)+b
    mov ecx,ebx
    shl eax,cl                  ; t
    cmp eax,r12d
    ja .nobit
    sub r12d,eax
    add r9d,r8d
.nobit:
    shr r8d,1
    mov eax,ebx
    dec ebx
    test eax,eax
    jg .do
    mov eax,r9d
    pop r12
    pop rbx
    ret

; edi=a  esi=b -> eax = (16384+a*b)>>15
frac_mul16:
    mov eax,edi
    imul eax,esi
    add eax,16384
    sar eax,15
    ret

; edi=x (int16) -> eax int16 bitexact_cos
bitexact_cos:
    push rbx
    movsx ebx,di                ; x2 starts as x
    mov eax,ebx
    imul eax,eax
    add eax,4096
    sar eax,13
    movsx ebx,ax                ; x2
    ; frac_mul16(-626, x2)
    mov edi,-626
    mov esi,ebx
    call frac_mul16
    add eax,8277
    mov edi,ebx
    mov esi,eax
    call frac_mul16
    add eax,-7651
    mov edi,ebx
    mov esi,eax
    call frac_mul16
    mov ecx,32767
    sub ecx,ebx
    add ecx,eax
    movsx ecx,cx
    inc ecx
    movsx eax,cx
    pop rbx
    ret

; edi=isin  esi=icos -> eax
bitexact_log2tan:
    push rbx
    push r12
    push r13
    mov r12d,edi                ; isin
    mov r13d,esi                ; icos
    mov edi,r13d
    call ilog32
    mov ebx,eax                 ; lc
    mov edi,r12d
    call ilog32
    mov r8d,eax                 ; ls
    mov ecx,15
    sub ecx,ebx
    shl r13d,cl                 ; icos<<=15-lc
    mov ecx,15
    sub ecx,r8d
    shl r12d,cl                 ; isin<<=15-ls
    ; (ls-lc)<<11 + frac_mul16(isin, frac_mul16(isin,-2597)+7932)
    ;             - frac_mul16(icos, frac_mul16(icos,-2597)+7932)
    mov edi,r12d
    mov esi,-2597
    call frac_mul16
    add eax,7932
    mov edi,r12d
    mov esi,eax
    call frac_mul16
    mov r9d,eax                 ; sin part
    mov edi,r13d
    mov esi,-2597
    call frac_mul16
    add eax,7932
    mov edi,r13d
    mov esi,eax
    call frac_mul16
    sub r9d,eax
    mov eax,r8d
    sub eax,ebx
    shl eax,11
    add eax,r9d
    pop r13
    pop r12
    pop rbx
    ret

; edi=N  esi=b  edx=offset  ecx=pulse_cap  r8d=stereo -> eax=qn
sauti_opus_celt_compute_qn_asm:
    push rbx
    push r12
    push r13
    mov r12d,esi                ; b
    mov r13d,edx                ; offset
    mov ebx,ecx                 ; pulse_cap
    lea eax,[edi+edi-1]         ; N2=2N-1
    test r8d,r8d
    jz .n2ok
    cmp edi,2
    jne .n2ok
    dec eax
.n2ok:
    mov r9d,eax                 ; N2
    imul eax,r13d
    add eax,r12d
    cdq
    idiv r9d                    ; qb
    ; qb = imin(b-pulse_cap-(4<<3), qb)
    mov ecx,r12d
    sub ecx,ebx
    sub ecx,32                  ; 4<<BITRES
    cmp eax,ecx
    cmovg eax,ecx
    ; qb = imin(8<<BITRES, qb) = imin(64, qb)
    mov ecx,64
    cmp eax,ecx
    cmovg eax,ecx
    cmp eax,4                   ; 1<<BITRES>>1
    jge .exp
    mov eax,1
    pop r13
    pop r12
    pop rbx
    ret
.exp:
    mov ecx,eax
    and ecx,7
    lea r11,[rel exp2_table8]
    movzx edx,word [r11+rcx*2]
    sar eax,3                   ; qb>>BITRES
    mov ecx,14
    sub ecx,eax
    shr edx,cl                  ; table>>(14-(qb>>3))
    lea eax,[edx+1]
    sar eax,1
    shl eax,1                   ; even
    pop r13
    pop r12
    pop rbx
    ret

; rdi=ctx  rsi=sctx  edx=N  rcx=b*  r8d=B  r9d=B0
; [rbp+16]=LM  [rbp+24]=stereo  [rbp+32]=fill*
sauti_opus_celt_compute_theta_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,128
    and rsp,-16
    mov [rsp],rdi               ; ctx
    mov [rsp+8],rsi             ; sctx
    mov [rsp+16],edx            ; N
    mov [rsp+24],rcx            ; b*
    mov [rsp+32],r8d            ; B
    mov [rsp+36],r9d            ; B0
    mov eax,[rbp+16]
    mov [rsp+40],eax            ; LM
    mov eax,[rbp+24]
    mov [rsp+44],eax            ; stereo
    mov rax,[rbp+32]
    mov [rsp+48],rax            ; fill*
    xor eax,eax
    mov [rsp+96],eax            ; inv
    mov [rsp+56],eax            ; itheta

    mov eax,[rdi+CTX_I]
    mov [rsp+60],eax            ; i
    mov r12,[rdi+CTX_RD]        ; rd
    lea r11,[rel sauti_opus_logn400]
    movsxd rdx,eax
    movsx eax,word [r11+rdx*2]
    mov ecx,[rsp+40]
    shl ecx,BITRES
    add eax,ecx
    mov [rsp+64],eax            ; pulse_cap
    mov ebx,eax
    sar ebx,1                   ; pulse_cap>>1
    cmp dword [rsp+44],0
    je .off4
    cmp dword [rsp+16],2
    jne .off4
    sub ebx,QTHETA_OFFSET_TWOPHASE
    jmp .offgot
.off4:
    sub ebx,QTHETA_OFFSET
.offgot:
    ; qn = compute_qn(N, *b, offset, pulse_cap, stereo)
    mov rdi,[rsp+16]
    mov rax,[rsp+24]
    mov esi,[rax]
    mov edx,ebx
    mov ecx,[rsp+64]
    mov r8d,[rsp+44]
    call sauti_opus_celt_compute_qn_asm
    mov r13d,eax                ; qn
    cmp dword [rsp+44],0
    je .qnok
    mov rax,[rsp]
    mov eax,[rax+CTX_INTENSITY]
    cmp [rsp+60],eax            ; i >= intensity
    jl .qnok
    mov r13d,1
.qnok:
    mov rdi,r12
    call sauti_opus_range_tell_frac wrt ..plt
    mov [rsp+68],eax            ; tell
    cmp r13d,1
    je .qn1
    cmp dword [rsp+44],0
    je .notstn
    cmp dword [rsp+16],2
    jle .notstn
    ; stereo && N>2 : p0=3, x0=qn/2, ft=p0*(x0+1)+x0
    mov eax,r13d
    sar eax,1
    mov [rsp+72],eax            ; x0
    lea ecx,[eax+1]
    imul ecx,ecx,3
    add ecx,eax                 ; ft
    mov [rsp+76],ecx
    mov rdi,r12
    mov esi,ecx
    call sauti_opus_range_decode wrt ..plt
    mov r14d,eax                ; fs
    mov eax,[rsp+72]
    inc eax
    imul eax,eax,3              ; (x0+1)*p0
    cmp r14d,eax
    jge .xhi
    mov eax,r14d
    xor edx,edx
    mov ecx,3
    div ecx                     ; x=fs/p0
    mov r15d,eax
    jmp .xgot
.xhi:
    mov eax,[rsp+72]
    inc eax
    imul eax,eax,3
    mov r15d,[rsp+72]
    inc r15d
    sub r14d,eax
    add r15d,r14d               ; x=x0+1+(fs-(x0+1)*p0)
.xgot:
    ; low = x<=x0 ? p0*x : (x-1-x0)+(x0+1)*p0
    ; high= x<=x0 ? p0*(x+1) : (x-x0)+(x0+1)*p0
    mov eax,[rsp+72]
    cmp r15d,eax
    jg .lowhi
    imul eax,r15d,3             ; p0*x
    mov esi,eax
    lea eax,[r15d+1]
    imul eax,eax,3
    mov edx,eax
    jmp .updtri
.lowhi:
    mov eax,r15d
    dec eax
    sub eax,[rsp+72]            ; x-1-x0
    mov ecx,[rsp+72]
    inc ecx
    imul ecx,ecx,3
    add eax,ecx
    mov esi,eax
    mov eax,r15d
    sub eax,[rsp+72]
    add eax,ecx
    mov edx,eax
.updtri:
    mov rdi,r12
    mov ecx,[rsp+76]
    call sauti_opus_range_update wrt ..plt
    mov [rsp+56],r15d           ; itheta=x
    jmp .scale
.notstn:
    cmp dword [rsp+36],1        ; B0>1
    jg .uint
    cmp dword [rsp+44],0
    jne .uint
    ; triangular isqrt
    mov eax,r13d
    sar eax,1
    inc eax
    imul eax,eax                ; ft=((qn>>1)+1)^2
    mov [rsp+76],eax
    mov rdi,r12
    mov esi,eax
    call sauti_opus_range_decode wrt ..plt
    mov r14d,eax                ; fm
    mov eax,r13d
    sar eax,1
    mov ecx,eax
    inc ecx
    imul eax,ecx
    sar eax,1                   ; (qn>>1)*((qn>>1)+1)>>1
    cmp r14d,eax
    jge .trihi
    lea edi,[r14d*8+1]
    call isqrt32
    dec eax
    sar eax,1
    mov [rsp+56],eax            ; itheta
    lea r15d,[eax+1]            ; fs
    inc eax
    imul eax,[rsp+56]
    sar eax,1
    mov r8d,eax                 ; fl
    jmp .triupd
.trihi:
    mov eax,[rsp+76]
    sub eax,r14d
    dec eax
    lea edi,[eax*8+1]
    call isqrt32
    mov ecx,r13d
    inc ecx
    add ecx,ecx                 ; 2*(qn+1)
    sub ecx,eax
    sar ecx,1
    mov [rsp+56],ecx            ; itheta
    mov eax,r13d
    inc eax
    sub eax,ecx                 ; fs=qn+1-itheta
    mov r15d,eax
    inc eax                     ; qn+2-itheta
    mov edx,r13d
    inc edx
    sub edx,ecx                 ; qn+1-itheta
    imul eax,edx
    sar eax,1
    mov r8d,[rsp+76]
    sub r8d,eax                 ; fl
.triupd:
    mov rdi,r12
    mov esi,r8d                 ; fl
    lea edx,[r8d+r15d]          ; fl+fs
    mov ecx,[rsp+76]
    call sauti_opus_range_update wrt ..plt
    jmp .scale
.uint:
    mov rdi,r12
    lea esi,[r13d+1]
    call sauti_opus_range_uint wrt ..plt
    mov [rsp+56],eax
.scale:
    ; itheta = itheta*16384/qn
    mov eax,[rsp+56]
    imul eax,eax,16384
    cdq
    idiv r13d
    mov [rsp+56],eax
    jmp .told
.qn1:
    cmp dword [rsp+44],0
    je .told                    ; itheta already 0
    mov rax,[rsp+24]
    cmp dword [rax],16          ; *b > 2<<BITRES
    jle .inv0
    mov rax,[rsp]
    cmp dword [rax+CTX_REMAINING],16
    jle .inv0
    mov rdi,r12
    mov esi,2
    call sauti_opus_range_bit_logp wrt ..plt
    mov [rsp+96],eax
    jmp .invdis
.inv0:
    mov dword [rsp+96],0
.invdis:
    mov rax,[rsp]
    cmp dword [rax+CTX_DISABLE_INV],0
    je .told
    mov dword [rsp+96],0
.told:
    mov rdi,r12
    call sauti_opus_range_tell_frac wrt ..plt
    sub eax,[rsp+68]
    mov [rsp+80],eax            ; qalloc
    mov rdx,[rsp+24]
    sub [rdx],eax               ; *b -= qalloc
    mov r14d,[rsp+56]           ; itheta
    test r14d,r14d
    jnz .ithnz
    mov r8d,32767               ; imid
    xor r9d,r9d                 ; iside
    mov ecx,[rsp+32]            ; B
    mov eax,1
    shl eax,cl
    dec eax
    mov rdx,[rsp+48]
    and [rdx],eax
    mov r10d,-16384             ; delta
    jmp .store
.ithnz:
    cmp r14d,16384
    jne .ithmid
    xor r8d,r8d
    mov r9d,32767
    mov ecx,[rsp+32]
    mov eax,1
    shl eax,cl
    dec eax
    shl eax,cl                  ; ((1<<B)-1)<<B
    mov rdx,[rsp+48]
    and [rdx],eax
    mov r10d,16384
    jmp .store
.ithmid:
    mov edi,r14d
    call bitexact_cos
    mov r8d,eax                 ; imid
    mov edi,16384
    sub edi,r14d
    mov [rsp+84],r8d
    call bitexact_cos
    mov r9d,eax                 ; iside
    mov r8d,[rsp+84]
    mov edi,r9d
    mov esi,r8d
    mov [rsp+88],r9d
    call bitexact_log2tan
    mov edi,[rsp+16]
    dec edi
    shl edi,7                   ; (N-1)<<7
    mov esi,eax
    call frac_mul16
    mov r10d,eax                ; delta
    mov r8d,[rsp+84]
    mov r9d,[rsp+88]
.store:
    mov rdx,[rsp+8]
    mov eax,[rsp+96]
    mov [rdx+SC_INV],eax
    mov [rdx+SC_IMID],r8d
    mov [rdx+SC_ISIDE],r9d
    mov [rdx+SC_DELTA],r10d
    mov eax,[rsp+56]
    mov [rdx+SC_ITHETA],eax
    mov eax,[rsp+80]
    mov [rdx+SC_QALLOC],eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
