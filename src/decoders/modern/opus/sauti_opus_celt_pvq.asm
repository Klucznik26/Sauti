; CELT PVQ decode (RFC 6716 §4.3.4.1). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_alg_unquant_asm
extern sauti_opus_range_uint
extern sauti_opus_celt_exp_rotation_asm
extern sqrtf

section .text

; rdi=u  esi=len  edx=u0
unext:
    mov r8d,1
.u1:
    mov eax,[rdi+r8*4]
    add eax,[rdi+r8*4-4]
    add eax,edx
    mov [rdi+r8*4-4],edx
    mov edx,eax
    inc r8d
    cmp r8d,esi
    jb .u1
    mov eax,r8d
    dec eax
    mov [rdi+rax*4],edx
    ret

; rdi=u  esi=n  edx=u0
uprev:
    mov r8d,1
.p1:
    mov eax,[rdi+r8*4]
    sub eax,[rdi+r8*4-4]
    sub eax,edx
    mov [rdi+r8*4-4],edx
    mov edx,eax
    inc r8d
    cmp r8d,esi
    jb .p1
    mov eax,r8d
    dec eax
    mov [rdi+rax*4],edx
    ret

; edi=n  esi=k  rdx=u  -> eax = u[k]+u[k+1]
pvq_row:
    push rbx
    push r12
    push r13
    push r14
    mov r12d,edi                ; n
    mov r13d,esi                ; k
    mov rbx,rdx                 ; u
    mov dword [rbx],0
    mov dword [rbx+4],1
    mov eax,2
    mov ecx,r13d
    add ecx,2                   ; len=k+2
.odd:
    cmp eax,ecx
    jae .oddone
    mov edx,eax
    add edx,edx
    dec edx                     ; (i<<1)-1
    mov [rbx+rax*4],edx
    inc eax
    jmp .odd
.oddone:
    mov r14d,2                  ; i
.nxt:
    cmp r14d,r12d
    jae .nwdone
    lea rdi,[rbx+4]             ; u+1
    mov esi,r13d
    inc esi                     ; k+1
    mov edx,1
    call unext
    inc r14d
    jmp .nxt
.nwdone:
    mov eax,r13d
    mov eax,[rbx+rax*4]
    mov edx,r13d
    inc edx
    add eax,[rbx+rdx*4]
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=y  esi=n  edx=k  rcx=rd  -> xmm0=yy
pvq_decode:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,704
    and rsp,-16
    mov r12,rdi                 ; y
    mov r13d,esi                ; n
    mov r14d,edx                ; k
    mov rbx,rcx                 ; rd
    mov edi,r13d
    mov esi,r14d
    mov rdx,rsp                 ; u[160]
    call pvq_row
    mov rdi,rbx
    mov esi,eax
    call sauti_opus_range_uint wrt ..plt
    mov r15d,eax                ; idx
    xorps xmm0,xmm0             ; yy
    xor r8d,r8d                 ; j
    mov [rsp+640],r8d
.jloop:
    mov eax,r14d
    inc eax
    mov eax,[rsp+rax*4]         ; p=u[k+1]
    ; s = -(idx>=p)
    cmp r15d,eax
    cmc
    sbb r9d,r9d                 ; s
    mov ecx,eax
    and ecx,r9d
    sub r15d,ecx                ; idx -= p&s
    mov r10d,r14d               ; yj=k
    mov eax,[rsp+r14*4]         ; p=u[k]
.wh:
    cmp eax,r15d
    jbe .whdone
    dec r14d
    mov eax,[rsp+r14*4]
    jmp .wh
.whdone:
    sub r15d,eax                ; idx-=p
    sub r10d,r14d               ; yj-=k
    mov eax,r10d
    add eax,r9d
    xor eax,r9d                 ; val=(yj+s)^s
    mov ecx,[rsp+640]           ; j
    mov [r12+rcx*4],eax
    imul eax,eax
    cvtsi2ss xmm1,eax
    addss xmm0,xmm1
    mov rdi,rsp
    mov esi,r14d
    add esi,2
    xor edx,edx
    movss [rsp+644],xmm0
    mov [rsp+648],r15d
    call uprev
    movss xmm0,[rsp+644]
    mov r15d,[rsp+648]
    mov ecx,[rsp+640]
    inc ecx
    mov [rsp+640],ecx
    cmp ecx,r13d
    jl .jloop
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=X  esi=N  edx=K  ecx=spread  r8d=B  r9=rd  xmm0=gain  -> eax=cm
sauti_opus_celt_alg_unquant_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,1088
    and rsp,-16
    mov rbx,rdi                 ; X
    mov r12d,esi                ; N
    mov r13d,edx                ; K
    mov r14d,ecx                ; spread
    mov r15d,r8d                ; B
    mov [rsp+1024],r9           ; rd
    movss [rsp+1032],xmm0       ; gain
    lea rdi,[rsp]
    mov esi,r12d
    mov edx,r13d
    mov rcx,[rsp+1024]
    call pvq_decode
    ; g = gain/sqrtf(yy)
    movss [rsp+1036],xmm0
    call sqrtf wrt ..plt
    movss xmm1,[rsp+1032]
    divss xmm1,xmm0             ; g
    xor eax,eax
.sc:
    cmp eax,r12d
    jge .scdone
    mov edx,[rsp+rax*4]         ; iy[i] as int
    cvtsi2ss xmm0,edx
    mulss xmm0,xmm1
    movss [rbx+rax*4],xmm0
    inc eax
    jmp .sc
.scdone:
    mov rdi,rbx
    mov esi,r12d
    mov edx,-1
    mov ecx,r15d                ; stride=B
    mov r8d,r13d                ; K
    mov r9d,r14d                ; spread
    call sauti_opus_celt_exp_rotation_asm wrt ..plt
    cmp r15d,1
    jg .mask
    mov eax,1
    jmp .leave
.mask:
    xor edx,edx
    mov eax,r12d
    div r15d                    ; N0 = N/B  (edx clobbered)
    mov r8d,eax                 ; N0
    xor eax,eax                 ; cm
    xor r9d,r9d                 ; i
.mi:
    cmp r9d,r15d
    jge .leave
    xor r10d,r10d               ; tmp
    xor r11d,r11d               ; j
.mj:
    cmp r11d,r8d
    jge .mjdone
    mov ecx,r9d
    imul ecx,r8d
    add ecx,r11d
    or r10d,[rsp+rcx*4]
    inc r11d
    jmp .mj
.mjdone:
    test r10d,r10d
    jz .mnext
    mov ecx,r9d
    mov edx,1
    shl edx,cl
    or eax,edx
.mnext:
    inc r9d
    jmp .mi
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
