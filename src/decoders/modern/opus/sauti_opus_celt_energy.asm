; CELT band energy unquant (RFC 6716 §4.3.2). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM, float32 SSE.
default rel
global sauti_opus_celt_unquant_coarse_asm
global sauti_opus_celt_unquant_fine_asm
global sauti_opus_celt_unquant_finalise_asm
extern sauti_opus_range_decode_bin
extern sauti_opus_range_update
extern sauti_opus_range_tell
extern sauti_opus_range_icdf
extern sauti_opus_range_bit_logp
extern sauti_opus_range_bits
extern sauti_opus_e_prob_model

section .rodata
align 16
small_energy_icdf: db 2, 1, 0
pred_coef: dd 0x3f660000, 0x3f4c0000, 0x3f260000, 0x3f000000
beta_coef: dd 0x3f6b8600, 0x3f2e1400, 0x3ebd7000, 0x3e4cd000
beta_intra: dd 0x3e199800          ; 4915/32768
m9: dd 0xc1100000                 ; -9.0f
half: dd 0x3f000000
inv16384: dd 0x38800000           ; 1/16384

section .text

; rdi=rd  esi=fs  edx=decay  -> eax=val
laplace_decode:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rbx,rdi
    mov r12d,esi                ; fs
    mov r13d,edx                ; decay
    mov esi,15
    call sauti_opus_range_decode_bin wrt ..plt
    mov r14d,eax                ; fm
    xor r15d,r15d               ; val=0
    xor r8d,r8d                 ; fl=0
    cmp r14d,r12d
    jb .upd
    inc r15d
    mov r8d,r12d                ; fl=fs
    mov eax,32768-32
    sub eax,r12d                ; ft
    mov ecx,16384
    sub ecx,r13d                ; 16384-decay
    mul ecx                     ; ft*(16384-decay) in edx:eax — we need low 32
    shr eax,15
    inc eax
    mov r12d,eax                ; fs
.wh:
    cmp r12d,1
    jbe .whdone
    mov eax,r8d
    lea ecx,[r12d*2]
    add eax,ecx                 ; fl+2*fs
    cmp r14d,eax
    jb .whdone
    add r12d,r12d               ; fs*=2
    add r8d,r12d                ; fl+=fs
    mov eax,r12d
    sub eax,2
    mul r13d                    ; (fs-2)*decay
    shr eax,15
    inc eax
    mov r12d,eax
    inc r15d
    jmp .wh
.whdone:
    cmp r12d,1
    ja .sign
    mov eax,r14d
    sub eax,r8d
    shr eax,1                   ; di
    add r15d,eax
    add eax,eax
    add r8d,eax                 ; fl+=2*di
.sign:
    mov eax,r8d
    add eax,r12d                ; fl+fs
    cmp r14d,eax
    jae .pos
    neg r15d
    jmp .upd
.pos:
    mov r8d,eax                 ; fl+=fs
.upd:
    mov rdi,rbx
    mov esi,r8d                 ; low=fl
    mov edx,r8d
    add edx,r12d
    cmp edx,32768
    jb .hiok
    mov edx,32768
.hiok:
    mov ecx,32768
    call sauti_opus_range_update wrt ..plt
    mov eax,r15d
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; edi=start  esi=end  rdx=old  ecx=intra  r8=rd  r9d=C  [rbp+16]=LM
sauti_opus_celt_unquant_coarse_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,64
    and rsp,-16
    mov r12d,edi                ; start
    mov r13d,esi                ; end
    mov rbx,rdx                 ; old
    mov r14,r8                  ; rd
    mov r15d,r9d                ; C
    mov eax,[rbp+16]
    mov [rsp],eax               ; LM
    mov [rsp+4],ecx             ; intra
    ; prob_model = e_prob_model[LM][intra]
    imul eax,eax,2
    add eax,ecx
    imul eax,eax,42
    lea rdx,[rel sauti_opus_e_prob_model]
    add rdx,rax
    mov [rsp+8],rdx             ; prob_model
    test ecx,ecx
    jz .inter
    xorps xmm4,xmm4             ; coef=0
    movss xmm5,[rel beta_intra]
    jmp .gotcb
.inter:
    mov eax,[rsp]
    lea rdx,[rel pred_coef]
    movss xmm4,[rdx+rax*4]
    lea rdx,[rel beta_coef]
    movss xmm5,[rdx+rax*4]
.gotcb:
    movss [rsp+16],xmm4
    movss [rsp+20],xmm5
    mov dword [rsp+24],0        ; prev[0]
    mov dword [rsp+28],0        ; prev[1]
    mov eax,[r14+8]             ; storage
    shl eax,3
    mov [rsp+32],eax            ; budget
    mov [rsp+36],r12d           ; i
.i:
    mov eax,[rsp+36]
    cmp eax,r13d
    jge .cleave
    xor r8d,r8d                 ; c
.c:
    cmp r8d,r15d
    jge .inext
    mov [rsp+40],r8d
    mov rdi,r14
    call sauti_opus_range_tell wrt ..plt
    mov ecx,[rsp+32]
    sub ecx,eax                 ; budget-tell
    cmp ecx,15
    jl .try2
    mov eax,[rsp+36]
    cmp eax,20
    jle .piok
    mov eax,20
.piok:
    add eax,eax                 ; pi=2*imin(i,20)
    mov rdx,[rsp+8]
    movzx esi,byte [rdx+rax]
    shl esi,7
    movzx edx,byte [rdx+rax+1]
    shl edx,6
    mov rdi,r14
    call laplace_decode
    jmp .haveqi
.try2:
    cmp ecx,2
    jl .try1
    mov rdi,r14
    lea rsi,[rel small_energy_icdf]
    mov edx,2
    mov [rsp+44],ecx
    call sauti_opus_range_icdf wrt ..plt
    mov edx,eax
    and edx,1
    neg edx                     ; -(qi&1)
    sar eax,1
    xor eax,edx                 ; (qi>>1)^-(qi&1)
    jmp .haveqi
.try1:
    cmp ecx,1
    jl .qim1
    mov rdi,r14
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    neg eax
    jmp .haveqi
.qim1:
    mov eax,-1
.haveqi:
    cvtsi2ss xmm1,eax           ; q
    mov eax,[rsp+36]            ; i
    mov ecx,[rsp+40]            ; c
    imul ecx,ecx,21             ; c*NBANDS
    add eax,ecx
    lea r9,[rbx+rax*4]          ; o
    movss xmm0,[r9]
    comiss xmm0,[rel m9]
    jae .noclamp
    movss xmm0,[rel m9]
    movss [r9],xmm0
.noclamp:
    movss xmm2,[rsp+16]         ; coef
    mulss xmm2,xmm0
    mov eax,[rsp+40]
    addss xmm2,[rsp+24+rax*4]   ; +prev[c]
    addss xmm2,xmm1             ; +q
    movss [r9],xmm2
    ; prev[c] = prev[c]+q - beta*q
    movss xmm3,[rsp+24+rax*4]
    addss xmm3,xmm1
    movss xmm2,xmm1
    mulss xmm2,[rsp+20]
    subss xmm3,xmm2
    movss [rsp+24+rax*4],xmm3
    mov r8d,[rsp+40]
    inc r8d
    jmp .c
.inext:
    inc dword [rsp+36]
    jmp .i
.cleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; edi=start  esi=end  rdx=old  rcx=fine_quant  r8=rd  r9d=C
sauti_opus_celt_unquant_fine_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov r12d,edi
    mov r13d,esi
    mov rbx,rdx
    mov r14,rcx
    mov r15,r8
    mov [rsp],r9d               ; C
.i:
    cmp r12d,r13d
    jge .fleave
    mov eax,[r14+r12*4]
    test eax,eax
    jle .inext
    mov [rsp+4],eax             ; fine_quant[i]
    xor r8d,r8d
.c:
    cmp r8d,[rsp]
    jge .inext
    mov [rsp+8],r8d
    mov rdi,r15
    mov esi,[rsp+4]
    call sauti_opus_range_bits wrt ..plt
    cvtsi2ss xmm0,eax           ; q2
    addss xmm0,[rel half]
    mov ecx,14
    sub ecx,[rsp+4]
    mov eax,1
    shl eax,cl
    cvtsi2ss xmm1,eax
    mulss xmm0,xmm1
    mulss xmm0,[rel inv16384]
    subss xmm0,[rel half]
    mov eax,r12d
    mov ecx,[rsp+8]
    imul ecx,ecx,21
    add eax,ecx
    addss xmm0,[rbx+rax*4]
    movss [rbx+rax*4],xmm0
    mov r8d,[rsp+8]
    inc r8d
    jmp .c
.inext:
    inc r12d
    jmp .i
.fleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; edi=start  esi=end  rdx=old  rcx=fine_quant  r8=fine_priority  r9d=bits_left
; [rbp+16]=rd  [rbp+24]=C
sauti_opus_celt_unquant_finalise_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,48
    and rsp,-16
    mov [rsp],edi               ; start
    mov [rsp+4],esi             ; end
    mov rbx,rdx                 ; old
    mov r12,rcx                 ; fine_quant
    mov r13,r8                  ; fine_priority
    mov [rsp+8],r9d             ; bits_left
    mov r14,[rbp+16]            ; rd
    mov eax,[rbp+24]
    mov [rsp+12],eax            ; C
    xor r15d,r15d               ; prio
.prio:
    cmp r15d,2
    jge .xleave
    mov r8d,[rsp]               ; i=start
.i:
    cmp r8d,[rsp+4]
    jge .pnext
    mov eax,[rsp+8]
    cmp eax,[rsp+12]
    jl .pnext                   ; bits_left < C
    cmp dword [r12+r8*4],8
    jge .inext                  ; fine_quant[i] >= MAX_FINE_BITS
    mov eax,[r13+r8*4]
    cmp eax,r15d
    jne .inext
    mov [rsp+16],r8d            ; i
    xor r9d,r9d                 ; c
.c:
    cmp r9d,[rsp+12]
    jge .inext2
    mov [rsp+20],r9d
    mov rdi,r14
    mov esi,1
    call sauti_opus_range_bits wrt ..plt
    cvtsi2ss xmm0,eax
    subss xmm0,[rel half]       ; q2-0.5
    mov r8d,[rsp+16]
    mov ecx,14
    sub ecx,[r12+r8*4]
    dec ecx                     ; 14-fine-1
    mov eax,1
    shl eax,cl
    cvtsi2ss xmm1,eax
    mulss xmm0,xmm1
    mulss xmm0,[rel inv16384]
    mov eax,r8d
    mov ecx,[rsp+20]
    imul ecx,ecx,21
    add eax,ecx
    addss xmm0,[rbx+rax*4]
    movss [rbx+rax*4],xmm0
    dec dword [rsp+8]
    mov r9d,[rsp+20]
    inc r9d
    jmp .c
.inext2:
    mov r8d,[rsp+16]
.inext:
    inc r8d
    jmp .i
.pnext:
    inc r15d
    jmp .prio
.xleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
