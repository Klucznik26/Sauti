; CELT PLC kernels: LPC, autocorr, FIR, IIR. Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM, float32 SSE.
default rel
global sauti_opus_celt_lpc_asm
global sauti_opus_celt_autocorr_asm
global sauti_opus_celt_fir_asm
global sauti_opus_celt_iir_asm

section .rodata
align 16
acmin:  dd 0x2edbe6ff            ; 1e-10f
lpc001: dd 0x3a83126f            ; 0.001f

section .text

; rdi=lpc  rsi=ac  edx=p
sauti_opus_celt_lpc_asm:
    push rbx
    push r12
    push r13
    mov rbx,rdi
    mov r12,rsi
    mov r13d,edx
    xor eax,eax
.z:
    cmp eax,r13d
    jge .zdone
    mov dword [rbx+rax*4],0
    inc eax
    jmp .z
.zdone:
    movss xmm0,[r12]
    comiss xmm0,[rel acmin]
    jbe .leave
    xor r8d,r8d                 ; i
.iloop:
    cmp r8d,r13d
    jge .leave
    xorps xmm1,xmm1             ; rr
    xor r9d,r9d                 ; j
.rr:
    cmp r9d,r8d
    jge .rrdone
    mov eax,r8d
    sub eax,r9d                 ; i-j
    movss xmm2,[rbx+r9*4]
    mulss xmm2,[r12+rax*4]
    addss xmm1,xmm2
    inc r9d
    jmp .rr
.rrdone:
    mov eax,r8d
    inc eax
    addss xmm1,[r12+rax*4]      ; rr += ac[i+1]
    xorps xmm2,xmm2
    subss xmm2,xmm1
    divss xmm2,xmm0             ; r = -rr/error
    movss [rbx+r8*4],xmm2
    mov eax,r8d
    inc eax
    shr eax,1                   ; (i+1)>>1
    xor r9d,r9d
.upd:
    cmp r9d,eax
    jge .upddone
    mov ecx,r8d
    dec ecx
    sub ecx,r9d                 ; i-1-j
    movss xmm3,[rbx+r9*4]       ; t1
    movss xmm4,[rbx+rcx*4]      ; t2
    movss xmm5,xmm3
    movss xmm6,xmm2
    mulss xmm6,xmm4
    addss xmm5,xmm6             ; t1+r*t2
    movss [rbx+r9*4],xmm5
    mulss xmm3,xmm2             ; r*t1
    addss xmm4,xmm3             ; t2+r*t1
    movss [rbx+rcx*4],xmm4
    inc r9d
    jmp .upd
.upddone:
    ; error = error - r*r*error
    movss xmm3,xmm2
    mulss xmm3,xmm2
    mulss xmm3,xmm0
    subss xmm0,xmm3
    movss xmm3,[rel lpc001]
    mulss xmm3,[r12]
    comiss xmm3,xmm0            ; .001*ac[0] >= error  => error <= .001*ac[0]
    jae .leave
    inc r8d
    jmp .iloop
.leave:
    pop r13
    pop r12
    pop rbx
    ret

; rdi=x  rsi=ac  rdx=window  ecx=overlap  r8d=lag  r9d=n
sauti_opus_celt_autocorr_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,8256
    and rsp,-16
    mov rbx,rdi                 ; x
    mov r12,rsi                 ; ac
    mov r13,rdx                 ; window
    mov r14d,r8d                ; lag
    mov r15d,r9d                ; n
    mov [rsp+8192],ecx          ; overlap
    mov eax,r9d
    sub eax,r8d
    mov [rsp+8196],eax          ; fastN
    mov rdi,rbx                 ; xp = x
    cmp ecx,0
    je .nowin
    xor eax,eax
.cp:
    cmp eax,r15d
    jge .win
    mov edx,[rbx+rax*4]
    mov [rsp+rax*4],edx
    inc eax
    jmp .cp
.win:
    xor eax,eax
.wlp:
    cmp eax,[rsp+8192]
    jge .xpxx
    movss xmm0,[rbx+rax*4]
    mulss xmm0,[r13+rax*4]
    movss [rsp+rax*4],xmm0
    mov edx,r15d
    sub edx,eax
    dec edx                     ; n-i-1
    movsxd rdx,edx
    movss xmm0,[rbx+rdx*4]
    mulss xmm0,[r13+rax*4]
    movss [rsp+rdx*4],xmm0
    inc eax
    jmp .wlp
.xpxx:
    mov rdi,rsp                 ; xp = xx
.nowin:
    mov [rsp+8200],rdi          ; xp
    xor r8d,r8d                 ; k
.kloop:
    cmp r8d,r14d
    jg .aleave
    xorps xmm0,xmm0             ; a
    xor eax,eax
.al:
    cmp eax,[rsp+8196]
    jge .aldone
    mov edx,eax
    add edx,r8d                 ; j+k
    movss xmm1,[rdi+rax*4]
    mulss xmm1,[rdi+rdx*4]
    addss xmm0,xmm1
    inc eax
    jmp .al
.aldone:
    xorps xmm1,xmm1             ; d
    mov eax,r8d
    add eax,[rsp+8196]          ; k+fastN
.dl:
    cmp eax,r15d
    jge .dldone
    mov edx,eax
    sub edx,r8d                 ; i-k
    movss xmm2,[rdi+rax*4]
    mulss xmm2,[rdi+rdx*4]
    addss xmm1,xmm2
    inc eax
    jmp .dl
.dldone:
    addss xmm0,xmm1
    movss [r12+r8*4],xmm0
    inc r8d
    jmp .kloop
.aleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=x  rsi=num  rdx=y  ecx=N  r8d=ord
sauti_opus_celt_fir_asm:
    push rbx
    push r12
    push r13
    push r14
    mov rbx,rdi
    mov r12,rsi
    mov r13,rdx
    mov r14d,r8d
    xor r9d,r9d                 ; i
.i:
    cmp r9d,ecx
    jge .fleave
    movss xmm0,[rbx+r9*4]
    xor eax,eax                 ; j
.j:
    cmp eax,r14d
    jge .jdone
    mov edx,r14d
    sub edx,eax
    dec edx                     ; ord-j-1
    movsxd rdx,edx
    mov r8d,r9d
    add r8d,eax
    sub r8d,r14d                ; i+j-ord
    movsxd r8,r8d
    movss xmm1,[r12+rdx*4]
    mulss xmm1,[rbx+r8*4]
    addss xmm0,xmm1
    inc eax
    jmp .j
.jdone:
    movss [r13+r9*4],xmm0
    inc r9d
    jmp .i
.fleave:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=x  rsi=den  rdx=y_out  ecx=N  r8d=ord  r9=mem
; y local at rsp+96 (1104 floats), rden at rsp+0 (24 floats)
sauti_opus_celt_iir_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,4608
    and rsp,-16
    mov rbx,rdi                 ; x
    mov r12,rsi                 ; den
    mov r13,rdx                 ; y_out
    mov r14d,ecx                ; N
    mov r15d,r8d                ; ord
    ; rden[i]=den[ord-i-1]
    xor eax,eax
.rd:
    cmp eax,r15d
    jge .rdone
    mov edx,r15d
    sub edx,eax
    dec edx
    movsxd rdx,edx
    mov ecx,[r12+rdx*4]
    mov [rsp+rax*4],ecx
    inc eax
    jmp .rd
.rdone:
    ; y[i]=-mem[ord-i-1]
    xor eax,eax
.ym:
    cmp eax,r15d
    jge .ymdone
    mov edx,r15d
    sub edx,eax
    dec edx
    movsxd rdx,edx
    movss xmm0,[r9+rdx*4]
    xorps xmm1,xmm1
    subss xmm1,xmm0
    movss [rsp+96+rax*4],xmm1
    inc eax
    jmp .ym
.ymdone:
    ; y[ord .. N+ord) = 0
    mov eax,r15d
    mov edx,r14d
    add edx,r15d
.yz:
    cmp eax,edx
    jge .yzdone
    mov dword [rsp+96+rax*4],0
    inc eax
    jmp .yz
.yzdone:
    xor r8d,r8d                 ; i
    mov eax,r14d
    sub eax,3
    jle .tail
.unr:
    cmp r8d,eax
    jge .tail
    ; sum[k] at rsp+4528, away from rden[0..23] and y[]
    xor r10d,r10d               ; k
.k:
    cmp r10d,4
    jge .kdone
    mov edx,r8d
    add edx,r10d
    movss xmm0,[rbx+rdx*4]
    xor r11d,r11d
.kj:
    cmp r11d,r15d
    jge .kjdone
    mov ecx,edx
    add ecx,r11d                ; i+k+j
    movss xmm1,[rsp+r11*4]      ; rden[j]
    mulss xmm1,[rsp+96+rcx*4]
    addss xmm0,xmm1
    inc r11d
    jmp .kj
.kjdone:
    mov ecx,r10d
    shl ecx,2
    movss [rsp+4528+rcx],xmm0
    inc r10d
    jmp .k
.kdone:
    ; y[i+ord]=-sum[0]; y_out[i]=sum[0]
    movss xmm0,[rsp+4528]
    movss [r13+r8*4],xmm0
    xorps xmm1,xmm1
    subss xmm1,xmm0
    mov edx,r8d
    add edx,r15d
    movss [rsp+96+rdx*4],xmm1
    ; sum[1]+=y[i+ord]*den[0]
    movss xmm2,[rsp+4532]
    mulss xmm1,[r12]
    addss xmm2,xmm1
    mov eax,r8d
    inc eax
    movss [r13+rax*4],xmm2
    xorps xmm3,xmm3
    subss xmm3,xmm2
    mov edx,r8d
    add edx,r15d
    inc edx
    movss [rsp+96+rdx*4],xmm3
    ; sum[2]+=y[i+ord+1]*den[0] + y[i+ord]*den[1]
    movss xmm4,[rsp+4536]
    movss xmm5,xmm3
    mulss xmm5,[r12]
    addss xmm4,xmm5
    mov edx,r8d
    add edx,r15d
    movss xmm5,[rsp+96+rdx*4]
    mulss xmm5,[r12+4]
    addss xmm4,xmm5
    mov eax,r8d
    add eax,2
    movss [r13+rax*4],xmm4
    xorps xmm6,xmm6
    subss xmm6,xmm4
    add edx,2
    movss [rsp+96+rdx*4],xmm6
    ; sum[3]+=y[i+ord+2]*den[0] + y[i+ord+1]*den[1] + y[i+ord]*den[2]
    movss xmm7,[rsp+4540]
    movss xmm5,xmm6
    mulss xmm5,[r12]
    addss xmm7,xmm5
    mov edx,r8d
    add edx,r15d
    inc edx
    movss xmm5,[rsp+96+rdx*4]
    mulss xmm5,[r12+4]
    addss xmm7,xmm5
    mov edx,r8d
    add edx,r15d
    movss xmm5,[rsp+96+rdx*4]
    mulss xmm5,[r12+8]
    addss xmm7,xmm5
    mov eax,r8d
    add eax,3
    movss [r13+rax*4],xmm7
    xorps xmm0,xmm0
    subss xmm0,xmm7
    add edx,3
    movss [rsp+96+rdx*4],xmm0
    add r8d,4
    mov eax,r14d
    sub eax,3
    jmp .unr
.tail:
    cmp r8d,r14d
    jge .mem
    movss xmm0,[rbx+r8*4]
    xor eax,eax
.tj:
    cmp eax,r15d
    jge .tjdone
    mov edx,r8d
    add edx,eax
    movss xmm1,[rsp+rax*4]
    mulss xmm1,[rsp+96+rdx*4]
    subss xmm0,xmm1
    inc eax
    jmp .tj
.tjdone:
    movss [r13+r8*4],xmm0
    mov edx,r8d
    add edx,r15d
    movss [rsp+96+rdx*4],xmm0
    inc r8d
    jmp .tail
.mem:
    xor eax,eax
.ms:
    cmp eax,r15d
    jge .ileave
    mov edx,r14d
    sub edx,eax
    dec edx                     ; N-i-1
    movsxd rdx,edx
    mov ecx,[r13+rdx*4]
    mov [r9+rax*4],ecx
    inc eax
    jmp .ms
.ileave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
