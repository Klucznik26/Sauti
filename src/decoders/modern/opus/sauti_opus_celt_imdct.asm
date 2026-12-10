; CELT inverse MDCT + de-emphasis (RFC 6716 §4.3.6 / §4.3.7.2).
; Hand-written x86-64 SysV NASM, float32 SSE. Matches sauti_opus_celt.c.
default rel
global sauti_opus_celt_imdct_asm
global sauti_opus_celt_deemph_asm

section .rodata
deemph_a: dd 0x3f599a00          ; 0.8500061035f
deemph_s: dd 0x38000000          ; 1/32768

section .text

; rdi=in Cx*  rsi=istride  rdx=out Cx*  ecx=n  r8=tw  r9d=n0
fft_rec:
    cmp ecx,1
    jne .work
    movq xmm0,[rdi]
    movq [rdx],xmm0
    ret
.work:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,160
    and rsp,-16
    mov rbx,rdi                 ; in
    mov r12,rsi                 ; istride
    mov r13,rdx                 ; out
    mov r14,r8                  ; tw
    mov r15d,r9d                ; n0
    mov [rsp+80],ecx            ; n
    mov [rsp+84],r9d            ; n0
    ; p
    mov eax,ecx
    test eax,3
    jnz .not4
    mov dword [rsp+88],4
    jmp .gotp
.not4:
    test eax,1
    jnz .not2
    mov dword [rsp+88],2
    jmp .gotp
.not2:
    xor edx,edx
    mov r8d,3
    div r8d
    test edx,edx
    jnz .p5
    mov dword [rsp+88],3
    jmp .gotp
.p5:
    mov dword [rsp+88],5
.gotp:
    mov eax,[rsp+80]
    xor edx,edx
    div dword [rsp+88]
    mov [rsp+92],eax            ; m = n/p
    ; recurse q = 0 .. p-1
    xor r10d,r10d
.recq:
    cmp r10d,[rsp+88]
    jae .recdone
    mov rax,r12
    mov ecx,r10d
    imul rax,rcx
    shl rax,3
    lea rdi,[rbx+rax]           ; in + q*istride
    mov rsi,r12
    mov eax,[rsp+88]
    imul rsi,rax                ; istride * p
    mov eax,[rsp+92]
    imul eax,r10d
    shl eax,3
    mov edx,eax
    add rdx,r13                 ; out + q*m
    mov ecx,[rsp+92]
    mov r8,r14
    mov r9d,r15d
    mov [rsp+104],r10d
    call fft_rec
    mov r10d,[rsp+104]
    inc r10d
    jmp .recq
.recdone:
    ; step = n0 / n
    mov eax,[rsp+84]
    xor edx,edx
    div dword [rsp+80]
    mov [rsp+96],eax            ; step
    ; k = 0 .. m-1
    xor r10d,r10d
.kloop:
    cmp r10d,[rsp+92]
    jae .kdone
    mov [rsp+100],r10d
    ; t[q] = out[q*m+k] * tw[(q*k*step)%n0]
    xor r11d,r11d
.tq:
    cmp r11d,[rsp+88]
    jae .tqdone
    mov eax,r11d
    mul dword [rsp+100]         ; q*k
    mul dword [rsp+96]          ; *step
    xor edx,edx
    div dword [rsp+84]          ; % n0 -> edx
    lea rax,[r14+rdx*8]         ; w
    movss xmm4,[rax]
    movss xmm5,[rax+4]
    mov eax,[rsp+92]
    imul eax,r11d
    add eax,[rsp+100]
    shl eax,3
    add rax,r13                 ; v
    movss xmm0,[rax]
    movss xmm1,[rax+4]
    movss xmm2,xmm0
    mulss xmm2,xmm4
    movss xmm3,xmm1
    mulss xmm3,xmm5
    subss xmm2,xmm3             ; t.r
    movss xmm3,xmm0
    mulss xmm3,xmm5
    movss xmm6,xmm1
    mulss xmm6,xmm4
    addss xmm3,xmm6             ; t.i
    mov eax,r11d
    shl eax,3
    movss [rsp+rax],xmm2
    movss [rsp+rax+4],xmm3
    inc r11d
    jmp .tq
.tqdone:
    ; o[r]
    xor r11d,r11d
.or:
    cmp r11d,[rsp+88]
    jae .ordone
    movss xmm0,[rsp]            ; s = t[0]
    movss xmm1,[rsp+4]
    mov r8d,1
.oq:
    cmp r8d,[rsp+88]
    jae .oqdone
    ; w = tw[(((q*r*m)%n)*step)%n0]
    mov eax,r8d
    mul r11d                    ; q*r
    mul dword [rsp+92]          ; *m
    xor edx,edx
    div dword [rsp+80]          ; % n
    mov eax,edx
    mul dword [rsp+96]          ; *step
    xor edx,edx
    div dword [rsp+84]          ; % n0
    lea rax,[r14+rdx*8]
    movss xmm4,[rax]
    movss xmm5,[rax+4]
    mov eax,r8d
    shl eax,3
    movss xmm2,[rsp+rax]        ; t[q].r
    movss xmm3,[rsp+rax+4]
    movss xmm6,xmm2
    mulss xmm6,xmm4
    movss xmm7,xmm3
    mulss xmm7,xmm5
    subss xmm6,xmm7
    addss xmm0,xmm6
    mulss xmm2,xmm5
    mulss xmm3,xmm4
    addss xmm2,xmm3
    addss xmm1,xmm2
    inc r8d
    jmp .oq
.oqdone:
    mov eax,r11d
    shl eax,3
    movss [rsp+40+rax],xmm0
    movss [rsp+40+rax+4],xmm1
    inc r11d
    jmp .or
.ordone:
    xor r11d,r11d
.wr:
    cmp r11d,[rsp+88]
    jae .wrdone
    mov eax,[rsp+92]
    imul eax,r11d
    add eax,[rsp+100]
    shl eax,3
    add rax,r13
    mov edx,r11d
    shl edx,3
    movq xmm0,[rsp+40+rdx]
    movq [rax],xmm0
    inc r11d
    jmp .wr
.wrdone:
    mov r10d,[rsp+100]
    inc r10d
    jmp .kloop
.kdone:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=ms  esi=n  rdx=in  rcx=out  r8=window  r9d=overlap  8(rsp)=stride
sauti_opus_celt_imdct_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r10d,[rbp+16]           ; stride (7th arg: ret+rbp)
    sub rsp,7808
    and rsp,-16
    ; rsp+0 z[480], rsp+3840 f[480]
    mov rbx,rdi                 ; ms
    mov r12d,esi                ; n
    mov r13,rdx                 ; in
    mov r14,rcx                 ; out
    mov r15,r8                  ; window
    mov [rsp+7680],r9d          ; overlap
    mov [rsp+7684],r10d         ; stride
    mov eax,r12d
    shr eax,2
    mov [rsp+7688],eax          ; N4
    ; pre-rotate into z
    mov rdi,[rbx+8]             ; trig
    mov eax,r12d
    shr eax,1
    dec eax                     ; N2-1
    imul eax,[rsp+7684]         ; stride*(N2-1)
    shl eax,2                   ; *sizeof float
    lea r8,[r13]                ; xp1 = in
    lea r9,[r13+rax]            ; xp2
    xor ecx,ecx
.pre:
    cmp ecx,[rsp+7688]
    jae .predone
    movss xmm0,[r8]             ; xp1[0]
    movss xmm1,[r9]             ; xp2[0]
    movss xmm2,[rdi+rcx*4]      ; t[i]
    mov eax,[rsp+7688]
    add eax,ecx
    movss xmm3,[rdi+rax*4]      ; t[N4+i]
    movss xmm4,xmm1
    mulss xmm4,xmm2             ; xp2*t[i]
    movss xmm5,xmm0
    mulss xmm5,xmm3             ; xp1*t[N4+i]
    addss xmm4,xmm5             ; yr
    mulss xmm0,xmm2             ; xp1*t[i]
    mulss xmm1,xmm3             ; xp2*t[N4+i]
    subss xmm0,xmm1             ; yi
    mov eax,ecx
    shl eax,3
    movss [rsp+rax],xmm0        ; z[i].r = yi
    movss [rsp+rax+4],xmm4      ; z[i].i = yr
    mov eax,[rsp+7684]
    add eax,eax
    shl eax,2
    add r8,rax                  ; xp1 += 2*stride
    sub r9,rax
    inc ecx
    jmp .pre
.predone:
    lea rdi,[rsp]
    mov esi,1
    lea rdx,[rsp+3840]
    mov ecx,[rsp+7688]
    mov r8,[rbx+16]             ; tw
    mov r9d,ecx
    mov [rsp+7696],rdi
    call fft_rec
    ; scatter f into out+(overlap>>1)
    mov eax,[rsp+7680]
    shr eax,1
    shl eax,2
    lea r8,[r14+rax]            ; yp0
    xor ecx,ecx
.scat:
    cmp ecx,[rsp+7688]
    jae .scatdone
    mov eax,ecx
    shl eax,3
    movss xmm0,[rsp+3840+rax]
    movss xmm1,[rsp+3840+rax+4]
    mov eax,ecx
    add eax,eax
    movss [r8+rax*4],xmm0
    movss [r8+rax*4+4],xmm1
    inc ecx
    jmp .scat
.scatdone:
    ; post-rotate
    mov rdi,[rbx+8]             ; trig
    mov eax,[rsp+7688]
    add eax,eax                 ; N2
    mov [rsp+7692],eax
    mov edx,[rsp+7680]
    shr edx,1
    add edx,eax
    sub edx,2                   ; overlap/2 + N2 - 2
    lea r9,[r14+rdx*4]          ; yp1
    ; yp0 still at out+overlap/2 — recompute
    mov eax,[rsp+7680]
    shr eax,1
    lea r8,[r14+rax*4]
    xor ecx,ecx
.post:
    mov eax,[rsp+7688]
    inc eax
    shr eax,1
    cmp ecx,eax
    jae .postdone
    movss xmm0,[r8+4]           ; re = yp0[1]
    movss xmm1,[r8]             ; im = yp0[0]
    movss xmm2,[rdi+rcx*4]      ; t0 = t[i]
    mov eax,[rsp+7688]
    add eax,ecx
    movss xmm3,[rdi+rax*4]      ; t1
    movss xmm4,xmm0
    mulss xmm4,xmm2
    movss xmm5,xmm1
    mulss xmm5,xmm3
    addss xmm4,xmm5             ; yr
    movss xmm5,xmm0
    mulss xmm5,xmm3
    movss xmm6,xmm1
    mulss xmm6,xmm2
    subss xmm5,xmm6             ; yi
    movss xmm0,[r9+4]           ; re = yp1[1]
    movss xmm1,[r9]             ; im = yp1[0]
    movss [r8],xmm4             ; yp0[0] = yr
    movss [r9+4],xmm5           ; yp1[1] = yi
    mov eax,[rsp+7688]
    sub eax,ecx
    dec eax
    movss xmm2,[rdi+rax*4]      ; t[N4-i-1]
    mov eax,[rsp+7692]
    sub eax,ecx
    dec eax
    movss xmm3,[rdi+rax*4]      ; t[N2-i-1]
    movss xmm4,xmm0
    mulss xmm4,xmm2
    movss xmm5,xmm1
    mulss xmm5,xmm3
    addss xmm4,xmm5             ; yr
    mulss xmm0,xmm3
    mulss xmm1,xmm2
    subss xmm0,xmm1             ; yi
    movss [r9],xmm4
    movss [r8+4],xmm0
    add r8,8
    sub r9,8
    inc ecx
    jmp .post
.postdone:
    ; windowed overlap
    mov eax,[rsp+7680]
    dec eax
    lea r8,[r14+rax*4]          ; xq = out+overlap-1
    mov r9,r14                  ; yq
    mov r10,r15                 ; w1
    lea r11,[r15+rax*4]         ; w2 = window+overlap-1
    xor ecx,ecx
    mov edx,[rsp+7680]
    shr edx,1
.ov:
    cmp ecx,edx
    jae .ovdone
    movss xmm0,[r8]             ; x1
    movss xmm1,[r9]             ; x2
    movss xmm2,[r10]            ; w1
    movss xmm3,[r11]            ; w2
    movss xmm4,xmm3
    mulss xmm4,xmm1
    movss xmm5,xmm2
    mulss xmm5,xmm0
    subss xmm4,xmm5
    movss [r9],xmm4
    add r9,4
    mulss xmm2,xmm1
    mulss xmm3,xmm0
    addss xmm2,xmm3
    movss [r8],xmm2
    sub r8,4
    add r10,4
    sub r11,4
    inc ecx
    jmp .ov
.ovdone:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=x  rsi=pcm  edx=n  ecx=cc  r8d=c  r9=mem
sauti_opus_celt_deemph_asm:
    test rdi,rdi
    jz .ret
    test rsi,rsi
    jz .ret
    test r9,r9
    jz .ret
    test edx,edx
    jle .ret
    movss xmm2,[r9]             ; m
    movss xmm3,[rel deemph_a]
    movss xmm4,[rel deemph_s]
    xor eax,eax
.lp:
    cmp eax,edx
    jge .done
    movss xmm0,[rdi+rax*4]
    addss xmm0,xmm2             ; tmp
    movss xmm2,xmm0
    mulss xmm2,xmm3             ; m = a*tmp
    movss xmm1,xmm0
    mulss xmm1,xmm4             ; tmp/32768
    ; dest = pcm[(j*cc+c)]
    mov r10d,eax
    imul r10d,ecx
    add r10d,r8d
    movss [rsi+r10*4],xmm1
    inc eax
    jmp .lp
.done:
    movss [r9],xmm2
.ret:
    ret
