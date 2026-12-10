; CELT anti-collapse (RFC 6716 §4.3.4.4). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_anti_collapse_asm
extern sauti_opus_eband5ms
extern sauti_opus_celt_renorm_asm
extern sqrtf
extern exp

NBANDS equ 21

section .rodata
align 16
ln2:     dq 0.6931471805599453094
half:    dd 0.5
m125:    dd -0.125
two:     dd 2.0
sqrt2:   dd 1.41421356
one:     dd 1.0

section .text

; xmm0=x -> xmm0=fexp2(x)=exp(ln2*x) as float
fexp2:
    push rbp
    mov rbp,rsp
    sub rsp,16
    cvtss2sd xmm0,xmm0
    mulsd xmm0,[rel ln2]
    call exp wrt ..plt
    cvtsd2ss xmm0,xmm0
    leave
    ret

; rdi=X_ rsi=collapse_masks edx=LM ecx=C r8d=size r9d=start
; [rbp+16]=end [rbp+24]=logE [rbp+32]=prev1 [rbp+40]=prev2
; [rbp+48]=pulses [rbp+56]=seed
sauti_opus_celt_anti_collapse_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,160
    and rsp,-16
    mov [rsp],rdi               ; X_
    mov [rsp+8],rsi             ; masks
    mov [rsp+16],edx            ; LM
    mov [rsp+20],ecx            ; C
    mov [rsp+24],r8d            ; size
    mov [rsp+28],r9d            ; start
    mov eax,[rbp+16]
    mov [rsp+32],eax            ; end
    mov rax,[rbp+24]
    mov [rsp+40],rax            ; logE
    mov rax,[rbp+32]
    mov [rsp+48],rax            ; prev1
    mov rax,[rbp+40]
    mov [rsp+56],rax            ; prev2
    mov rax,[rbp+48]
    mov [rsp+64],rax            ; pulses
    mov eax,[rbp+56]
    mov [rsp+72],eax            ; seed
    mov ebx,[rsp+28]            ; i=start
.i:
    cmp ebx,[rsp+32]
    jge .leave
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rax,ebx
    movsx ecx,word [r11+rax*2]
    movsx eax,word [r11+rax*2+2]
    sub eax,ecx
    mov [rsp+76],eax            ; N0
    ; depth=(1+pulses[i])/N0 >> LM
    mov rdx,[rsp+64]
    mov eax,[rdx+rbx*4]
    inc eax
    cdq
    idiv dword [rsp+76]
    mov ecx,[rsp+16]
    sar eax,cl
    mov [rsp+80],eax            ; depth
    cvtsi2ss xmm0,eax
    mulss xmm0,[rel m125]
    call fexp2
    mulss xmm0,[rel half]
    movss [rsp+84],xmm0         ; thresh
    mov eax,[rsp+76]
    mov ecx,[rsp+16]
    shl eax,cl
    cvtsi2ss xmm0,eax
    call sqrtf wrt ..plt
    movss xmm1,[rel one]
    divss xmm1,xmm0
    movss [rsp+88],xmm1         ; sqrt_1
    xor r12d,r12d               ; c
.c:
    cmp r12d,[rsp+20]
    jge .inext
    ; prev1=prev1logE[c*21+i]
    mov eax,r12d
    imul eax,eax,21
    add eax,ebx
    movsxd rdx,eax
    mov rax,[rsp+48]
    movss xmm0,[rax+rdx*4]
    movss [rsp+92],xmm0         ; prev1
    mov rax,[rsp+56]
    movss xmm1,[rax+rdx*4]
    movss [rsp+96],xmm1         ; prev2
    cmp dword [rsp+20],1
    jne .ediff
    ; max with other channel stored at NBANDS+i
    mov rax,[rsp+48]
    lea rcx,[rbx+21]
    movss xmm2,[rax+rcx*4]
    maxss xmm0,xmm2
    movss [rsp+92],xmm0
    mov rax,[rsp+56]
    movss xmm2,[rax+rcx*4]
    maxss xmm1,xmm2
    movss [rsp+96],xmm1
.ediff:
    movss xmm2,[rsp+92]
    minss xmm2,[rsp+96]         ; min(prev1,prev2)
    mov rax,[rsp+40]
    mov eax,r12d
    imul eax,eax,21
    add eax,ebx
    movsxd rdx,eax
    mov rax,[rsp+40]
    movss xmm0,[rax+rdx*4]
    subss xmm0,xmm2             ; Ediff
    xorps xmm3,xmm3
    maxss xmm0,xmm3
    xorps xmm1,xmm1
    subss xmm1,xmm0             ; -Ediff
    movss xmm0,xmm1
    mov [rsp+100],r12d
    call fexp2
    mulss xmm0,[rel two]
    cmp dword [rsp+16],3
    jne .rth
    mulss xmm0,[rel sqrt2]
.rth:
    minss xmm0,[rsp+84]         ; r=min(r,thresh)
    mulss xmm0,[rsp+88]
    movss [rsp+104],xmm0        ; r
    ; X = X_ + c*size + (eband[i]<<LM)
    mov eax,r12d
    imul eax,[rsp+24]
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rdx,ebx
    movsx edx,word [r11+rdx*2]
    mov ecx,[rsp+16]
    shl edx,cl
    add eax,edx
    movsxd rax,eax
    mov rdi,[rsp]
    lea r13,[rdi+rax*4]         ; X
    xor r14d,r14d               ; renormalize
    xor r15d,r15d               ; k
    mov eax,1
    mov ecx,[rsp+16]
    shl eax,cl
    mov [rsp+108],eax           ; 1<<LM
.k:
    cmp r15d,[rsp+108]
    jge .kdone
    ; collapse_masks[i*C+c] & (1<<k)
    mov eax,ebx
    imul eax,[rsp+20]
    add eax,r12d
    movsxd rdx,eax
    mov rax,[rsp+8]
    movzx eax,byte [rax+rdx]
    mov ecx,r15d
    mov edx,1
    shl edx,cl
    test eax,edx
    jnz .knext
    mov dword [rsp+112],0       ; j
.j:
    mov eax,[rsp+112]
    cmp eax,[rsp+76]
    jge .jdone
    mov eax,[rsp+72]
    imul eax,eax,1664525
    add eax,1013904223
    mov [rsp+72],eax
    test eax,0x8000
    jz .nr
    movss xmm0,[rsp+104]
    jmp .store
.nr:
    movss xmm0,[rsp+104]
    xorps xmm1,xmm1
    subss xmm1,xmm0
    movss xmm0,xmm1
.store:
    ; X[(j<<LM)+k]
    mov eax,[rsp+112]
    mov ecx,[rsp+16]
    shl eax,cl
    add eax,r15d
    movsxd rdx,eax
    movss [r13+rdx*4],xmm0
    inc dword [rsp+112]
    jmp .j
.jdone:
    mov r14d,1
.knext:
    inc r15d
    jmp .k
.kdone:
    test r14d,r14d
    jz .cnext
    mov rdi,r13
    mov esi,[rsp+76]
    mov ecx,[rsp+16]
    shl esi,cl                  ; N0<<LM
    movss xmm0,[rel one]
    mov [rsp+116],ebx
    call sauti_opus_celt_renorm_asm wrt ..plt
    mov ebx,[rsp+116]
.cnext:
    mov r12d,[rsp+100]
    inc r12d
    jmp .c
.inext:
    inc ebx
    jmp .i
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
