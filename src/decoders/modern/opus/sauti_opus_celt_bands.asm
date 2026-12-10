; CELT Haar, renormalise, denormalise bands, stereo merge.
; Hand-written x86-64 SysV NASM, float32 SSE. Matches sauti_opus_celt.c.
default rel
global sauti_opus_celt_haar1_asm
global sauti_opus_celt_renorm_asm
global sauti_opus_celt_denorm_asm
global sauti_opus_celt_stereo_merge_asm
extern sauti_opus_eband5ms
extern sauti_opus_emeans
extern sqrtf
extern exp

section .rodata
align 16
invsqrt2: dd 0x3f3504f3          ; 0.70710678f
eps:      dd 0x26901d7d          ; 1e-15f
f32:      dd 0x42000000          ; 32.0f
one:      dd 0x3f800000
two:      dd 0x40000000
elmin:    dd 0x3a1d4952          ; 6e-4f
ln2:      dq 0x3fe62e42fefa39ef  ; 0.6931471805599453094

section .text

; rdi=X  esi=N0  edx=stride
sauti_opus_celt_haar1_asm:
    shr esi,1
    xor r8d,r8d
.i:
    cmp r8d,edx
    jge .done
    xor r9d,r9d
.j:
    cmp r9d,esi
    jge .ni
    mov eax,edx
    add eax,eax
    imul eax,r9d
    add eax,r8d
    movsxd rax,eax
    movss xmm0,[rdi+rax*4]
    mulss xmm0,[rel invsqrt2]
    mov ecx,r9d
    add ecx,ecx
    inc ecx
    imul ecx,edx
    add ecx,r8d
    movsxd rcx,ecx
    movss xmm1,[rdi+rcx*4]
    mulss xmm1,[rel invsqrt2]
    movss xmm2,xmm0
    addss xmm2,xmm1
    subss xmm0,xmm1
    movss [rdi+rax*4],xmm2
    movss [rdi+rcx*4],xmm0
    inc r9d
    jmp .j
.ni:
    inc r8d
    jmp .i
.done:
    ret

; rdi=X  esi=N  xmm0=gain
sauti_opus_celt_renorm_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    sub rsp,16
    and rsp,-16
    mov rbx,rdi
    mov r12d,esi
    movss [rsp],xmm0            ; gain
    movss xmm1,[rel eps]
    xor eax,eax
.acc:
    cmp eax,r12d
    jge .accdone
    movss xmm2,[rbx+rax*4]
    mulss xmm2,xmm2
    addss xmm1,xmm2
    inc eax
    jmp .acc
.accdone:
    movaps xmm0,xmm1
    call sqrtf wrt ..plt
    movss xmm1,[rsp]
    divss xmm1,xmm0             ; g = gain/sqrt(e)
    xor eax,eax
.sc:
    cmp eax,r12d
    jge .leave
    movss xmm0,[rbx+rax*4]
    mulss xmm0,xmm1
    movss [rbx+rax*4],xmm0
    inc eax
    jmp .sc
.leave:
    lea rsp,[rbp-16]
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=X  rsi=freq  rdx=bandLogE  ecx=start  r8d=end  r9d=M  [rbp+16]=silence
sauti_opus_celt_denorm_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,80
    and rsp,-16
    mov rbx,rdi                 ; X
    mov r12,rsi                 ; freq
    mov r13,rdx                 ; bandLogE
    mov [rsp+0],ecx             ; start
    mov [rsp+4],r8d             ; end
    mov [rsp+8],r9d             ; M
    mov eax,[rbp+16]
    mov [rsp+12],eax            ; silence
    ; N = M*120
    mov eax,r9d
    imul eax,eax,120
    mov [rsp+16],eax            ; N
    ; bound = M*eband[end]
    mov edx,r8d
    lea r14,[rel sauti_opus_eband5ms]
    movsx eax,word [r14+rdx*2]
    imul eax,r9d
    mov [rsp+20],eax            ; bound
    cmp dword [rsp+12],0
    je .nosil
    mov dword [rsp+20],0
    mov dword [rsp+0],0
    mov dword [rsp+4],0
.nosil:
    mov r15,r12                 ; f = freq
    mov eax,[rsp+0]
    movsx eax,word [r14+rax*2]
    imul eax,[rsp+8]            ; M*eband[start]
    mov [rsp+24],eax            ; prefix
    movsxd rcx,eax
    lea rax,[rbx+rcx*4]         ; x = X + prefix
    mov [rsp+32],rax
    xor ecx,ecx
.zpre:
    cmp ecx,[rsp+24]
    jge .zpredone
    mov dword [r15],0
    add r15,4
    inc ecx
    jmp .zpre
.zpredone:
    mov r8d,[rsp+0]             ; i = start
.bands:
    cmp r8d,[rsp+4]
    jge .banddone
    mov [rsp+40],r8d
    movsx eax,word [r14+r8*2]
    imul eax,[rsp+8]
    mov [rsp+44],eax            ; j
    mov edx,r8d
    inc edx
    movsx eax,word [r14+rdx*2]
    imul eax,[rsp+8]
    mov [rsp+48],eax            ; band_end
    ; lg = bandLogE[i] + emeans[i]
    movsxd rax,r8d
    movss xmm0,[r13+rax*4]
    lea rdx,[rel sauti_opus_emeans]
    addss xmm0,[rdx+rax*4]
    minss xmm0,[rel f32]
    cvtss2sd xmm0,xmm0
    mulsd xmm0,[rel ln2]
    mov [rsp+56],r15
    call exp wrt ..plt
    cvtsd2ss xmm0,xmm0
    movss [rsp+52],xmm0         ; g
    mov r15,[rsp+56]
    mov rsi,[rsp+32]            ; x
.bcopy:
    movss xmm1,[rsi]
    mulss xmm1,[rsp+52]
    movss [r15],xmm1
    add rsi,4
    add r15,4
    inc dword [rsp+44]
    mov eax,[rsp+44]
    cmp eax,[rsp+48]
    jl .bcopy
    mov [rsp+32],rsi
    mov r8d,[rsp+40]
    inc r8d
    jmp .bands
.banddone:
    mov eax,[rsp+20]            ; bound
.ztail:
    cmp eax,[rsp+16]
    jge .dleave
    mov dword [r12+rax*4],0
    inc eax
    jmp .ztail
.dleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=X  rsi=Y  xmm0=mid  edx=N
sauti_opus_celt_stereo_merge_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    sub rsp,32
    and rsp,-16
    mov rbx,rdi
    mov r12,rsi
    mov r13d,edx
    movss [rsp],xmm0            ; mid
    xorps xmm1,xmm1             ; xp
    xorps xmm2,xmm2             ; side
    xor eax,eax
.dot:
    cmp eax,r13d
    jge .dotdone
    movss xmm3,[r12+rax*4]      ; Y[j]
    movss xmm4,[rbx+rax*4]      ; X[j]
    mulss xmm4,xmm3
    addss xmm1,xmm4             ; xp += Y*X
    mulss xmm3,xmm3
    addss xmm2,xmm3             ; side += Y*Y
    inc eax
    jmp .dot
.dotdone:
    mulss xmm1,[rsp]            ; xp = mid*xp
    movss xmm0,[rsp]
    mulss xmm0,xmm0             ; mid2*mid2
    movss xmm3,xmm0
    addss xmm3,xmm2
    movss xmm4,xmm1
    addss xmm4,xmm1             ; 2*xp
    movss xmm5,xmm3
    subss xmm5,xmm4             ; El
    addss xmm3,xmm4             ; Er = mid2*mid2+side+2*xp
    ; wait: El used xmm3 before add. We copied to xmm5 as El.
    ; Er should be mid2*mid2+side+2*xp = (mid2*mid2+side)+2*xp
    ; xmm3 was (mid2*mid2+side) then we addss xmm3,xmm4 making Er. Good.
    movss xmm6,[rel elmin]
    comiss xmm3,xmm6            ; Er < 6e-4 ?
    jb .copyy
    comiss xmm5,xmm6            ; El < 6e-4 ?
    jb .copyy
    ; lgain=1/sqrtf(El)  rgain=1/sqrtf(Er)
    movss [rsp+4],xmm3          ; Er
    movaps xmm0,xmm5
    movss [rsp+8],xmm5
    call sqrtf wrt ..plt
    movss xmm1,[rel one]
    divss xmm1,xmm0
    movss [rsp+12],xmm1         ; lgain
    movss xmm0,[rsp+4]
    call sqrtf wrt ..plt
    movss xmm2,[rel one]
    divss xmm2,xmm0             ; rgain
    movss xmm1,[rsp+12]
    movss xmm0,[rsp]            ; mid
    xor eax,eax
.mix:
    cmp eax,r13d
    jge .sleave
    movss xmm3,[rbx+rax*4]
    mulss xmm3,xmm0             ; l = mid*X[j]
    movss xmm4,[r12+rax*4]      ; r = Y[j]
    movss xmm5,xmm3
    subss xmm5,xmm4
    mulss xmm5,xmm1
    movss [rbx+rax*4],xmm5
    addss xmm3,xmm4
    mulss xmm3,xmm2
    movss [r12+rax*4],xmm3
    inc eax
    jmp .mix
.copyy:
    xor eax,eax
.cp:
    cmp eax,r13d
    jge .sleave
    mov edx,[rbx+rax*4]
    mov [r12+rax*4],edx
    inc eax
    jmp .cp
.sleave:
    lea rsp,[rbp-24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
