; CELT pitch search (RFC 6716 §4.4 PLC). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_pitch_downsample_asm
global sauti_opus_celt_pitch_search_asm
global sauti_opus_celt_plc_pitch_search_asm
extern sauti_opus_celt_autocorr_asm
extern sauti_opus_celt_lpc_asm

DECODE_BUFFER   equ 2048
PLC_PITCH_LAG_MAX equ 720
PLC_PITCH_LAG_MIN equ 100

section .rodata
align 16
one:     dd 1.0
m1:      dd -1.0
e12:     dd 1.0e-12
qtr:     dd 0.25
half:    dd 0.5
c10001:  dd 1.0001
c008:    dd 0.008
c09:     dd 0.9
c08:     dd 0.8
c07:     dd 0.7

section .text

; rdi=xcorr rsi=y edx=len ecx=max_pitch r8=best_pitch
find_best_pitch:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    sub rsp,64
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],rsi
    mov [rsp+16],edx
    mov [rsp+20],ecx
    mov [rsp+24],r8
    mov dword [r8],0
    mov dword [r8+4],1
    movss xmm0,[rel one]
    xor eax,eax
.s0:
    cmp eax,[rsp+16]
    jge .s0d
    movss xmm1,[rsi+rax*4]
    mulss xmm1,xmm1
    addss xmm0,xmm1
    inc eax
    jmp .s0
.s0d:
    movss [rsp+32],xmm0         ; Syy
    movss xmm0,[rel m1]
    movss [rsp+36],xmm0         ; best_num0
    movss [rsp+40],xmm0         ; best_num1
    xorps xmm0,xmm0
    movss [rsp+44],xmm0         ; best_den0
    movss [rsp+48],xmm0         ; best_den1
    xor ebx,ebx                 ; i
.i:
    cmp ebx,[rsp+20]
    jge .leave
    mov rax,[rsp]
    movss xmm0,[rax+rbx*4]
    xorps xmm1,xmm1
    comiss xmm0,xmm1
    jbe .slide
    mulss xmm0,[rel e12]
    mulss xmm0,xmm0             ; num
    movss [rsp+52],xmm0
    movss xmm1,[rsp+48]
    mulss xmm1,xmm0             ; num*best_den1
    movss xmm2,[rsp+40]
    mulss xmm2,[rsp+32]         ; best_num1*Syy
    comiss xmm1,xmm2
    jbe .slide
    movss xmm1,[rsp+44]
    mulss xmm1,xmm0
    movss xmm2,[rsp+36]
    mulss xmm2,[rsp+32]
    comiss xmm1,xmm2
    jbe .second
    movss xmm3,[rsp+36]
    movss [rsp+40],xmm3
    movss xmm3,[rsp+44]
    movss [rsp+48],xmm3
    mov r8,[rsp+24]
    mov eax,[r8]
    mov [r8+4],eax
    movss xmm0,[rsp+52]
    movss [rsp+36],xmm0
    movss xmm0,[rsp+32]
    movss [rsp+44],xmm0
    mov [r8],ebx
    jmp .slide
.second:
    movss xmm0,[rsp+52]
    movss [rsp+40],xmm0
    movss xmm0,[rsp+32]
    movss [rsp+48],xmm0
    mov r8,[rsp+24]
    mov [r8+4],ebx
.slide:
    mov rsi,[rsp+8]
    mov eax,ebx
    add eax,[rsp+16]
    movsxd rax,eax
    movss xmm0,[rsi+rax*4]
    mulss xmm0,xmm0
    movss xmm1,[rsi+rbx*4]
    mulss xmm1,xmm1
    subss xmm0,xmm1
    addss xmm0,[rsp+32]
    movss xmm1,[rel one]
    maxss xmm0,xmm1
    movss [rsp+32],xmm0
    inc ebx
    jmp .i
.leave:
    lea rsp,[rbp-24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=x (float*[2]) rsi=x_lp edx=len ecx=C
sauti_opus_celt_pitch_downsample_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,128
    and rsp,-16
    mov [rsp],rdi               ; x
    mov [rsp+8],rsi             ; x_lp
    mov [rsp+16],edx            ; len
    mov [rsp+20],ecx            ; C
    mov r12,[rdi]               ; x[0]
    mov eax,edx
    sar eax,1
    mov [rsp+24],eax            ; len>>1
    ; x_lp[0]=.25*x[0][1]+.5*x[0][0]
    movss xmm0,[r12+4]
    mulss xmm0,[rel qtr]
    movss xmm1,[r12]
    mulss xmm1,[rel half]
    addss xmm0,xmm1
    movss [rsi],xmm0
    mov ebx,1
.d0:
    cmp ebx,[rsp+24]
    jge .d0d
    mov eax,ebx
    add eax,eax                 ; 2*i
    movsxd rax,eax
    movss xmm0,[r12+rax*4-4]    ; 2*i-1
    mulss xmm0,[rel qtr]
    movss xmm1,[r12+rax*4+4]    ; 2*i+1
    mulss xmm1,[rel qtr]
    addss xmm0,xmm1
    movss xmm1,[r12+rax*4]
    mulss xmm1,[rel half]
    addss xmm0,xmm1
    mov rsi,[rsp+8]
    movss [rsi+rbx*4],xmm0
    inc ebx
    jmp .d0
.d0d:
    cmp dword [rsp+20],2
    jne .ac
    mov rax,[rsp]
    mov r13,[rax+8]             ; x[1]
    mov rsi,[rsp+8]
    movss xmm0,[rsi]
    movss xmm1,[r13+4]
    mulss xmm1,[rel qtr]
    addss xmm0,xmm1
    movss xmm1,[r13]
    mulss xmm1,[rel half]
    addss xmm0,xmm1
    movss [rsi],xmm0
    mov ebx,1
.d1:
    cmp ebx,[rsp+24]
    jge .ac
    mov eax,ebx
    add eax,eax
    movsxd rax,eax
    movss xmm0,[r13+rax*4-4]
    mulss xmm0,[rel qtr]
    movss xmm1,[r13+rax*4+4]
    mulss xmm1,[rel qtr]
    addss xmm0,xmm1
    movss xmm1,[r13+rax*4]
    mulss xmm1,[rel half]
    addss xmm0,xmm1
    mov rsi,[rsp+8]
    addss xmm0,[rsi+rbx*4]
    movss [rsi+rbx*4],xmm0
    inc ebx
    jmp .d1
.ac:
    mov rdi,[rsp+8]
    lea rsi,[rsp+64]            ; ac[5]
    xor edx,edx                 ; window=NULL
    xor ecx,ecx                 ; overlap=0
    mov r8d,4
    mov r9d,[rsp+24]
    call sauti_opus_celt_autocorr_asm wrt ..plt
    movss xmm0,[rsp+64]
    mulss xmm0,[rel c10001]
    movss [rsp+64],xmm0
    mov ebx,1
.acw:
    cmp ebx,4
    jg .lpc
    cvtsi2ss xmm1,ebx
    mulss xmm1,[rel c008]
    mulss xmm1,xmm1
    movss xmm0,[rsp+64+rbx*4]
    movss xmm2,xmm0
    mulss xmm2,xmm1
    subss xmm0,xmm2
    movss [rsp+64+rbx*4],xmm0
    inc ebx
    jmp .acw
.lpc:
    lea rdi,[rsp+88]            ; lpc[4]
    lea rsi,[rsp+64]
    mov edx,4
    call sauti_opus_celt_lpc_asm wrt ..plt
    movss xmm0,[rel one]
    xor ebx,ebx
.lag:
    cmp ebx,4
    jge .lpc2
    mulss xmm0,[rel c09]
    movss xmm1,[rsp+88+rbx*4]
    mulss xmm1,xmm0
    movss [rsp+88+rbx*4],xmm1
    inc ebx
    jmp .lag
.lpc2:
    movss xmm1,[rel c08]
    movss xmm0,[rsp+88]
    addss xmm0,xmm1
    movss [rsp+104],xmm0        ; lpc2[0]
    movss xmm0,[rsp+88+4]
    movss xmm2,[rsp+88]
    mulss xmm2,xmm1
    addss xmm0,xmm2
    movss [rsp+108],xmm0        ; lpc2[1]
    movss xmm0,[rsp+88+8]
    movss xmm2,[rsp+88+4]
    mulss xmm2,xmm1
    addss xmm0,xmm2
    movss [rsp+112],xmm0
    movss xmm0,[rsp+88+12]
    movss xmm2,[rsp+88+8]
    mulss xmm2,xmm1
    addss xmm0,xmm2
    movss [rsp+116],xmm0
    movss xmm0,[rsp+88+12]
    mulss xmm0,xmm1
    movss [rsp+120],xmm0        ; lpc2[4]
    xorps xmm2,xmm2
    movss xmm3,xmm2             ; m0
    movss xmm4,xmm2             ; m1
    movss xmm5,xmm2             ; m2
    ; m3,m4 on stack to free xmm
    movss [rsp+48],xmm2         ; m3
    movss [rsp+52],xmm2         ; m4
    xor ebx,ebx
    mov r12,[rsp+8]
.iir:
    cmp ebx,[rsp+24]
    jge .dleave
    movss xmm0,[r12+rbx*4]      ; sum=x_lp[i]
    movss xmm1,xmm0             ; orig
    movss xmm2,[rsp+104]
    mulss xmm2,xmm3
    addss xmm0,xmm2
    movss xmm2,[rsp+108]
    mulss xmm2,xmm4
    addss xmm0,xmm2
    movss xmm2,[rsp+112]
    mulss xmm2,xmm5
    addss xmm0,xmm2
    movss xmm2,[rsp+116]
    mulss xmm2,[rsp+48]
    addss xmm0,xmm2
    movss xmm2,[rsp+120]
    mulss xmm2,[rsp+52]
    addss xmm0,xmm2
    movss xmm2,[rsp+48]
    movss [rsp+52],xmm2         ; m4=m3
    movss [rsp+48],xmm5         ; m3=m2
    movss xmm5,xmm4             ; m2=m1
    movss xmm4,xmm3             ; m1=m0
    movss xmm3,xmm1             ; m0=orig
    movss [r12+rbx*4],xmm0
    inc ebx
    jmp .iir
.dleave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=x_lp rsi=y edx=len ecx=max_pitch -> eax
sauti_opus_celt_pitch_search_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,6720
    and rsp,-16
    mov [rsp],rdi               ; x_lp
    mov [rsp+8],rsi             ; y
    mov [rsp+16],edx            ; len
    mov [rsp+20],ecx            ; max_pitch
    mov eax,edx
    add eax,ecx
    mov [rsp+24],eax            ; lag
    ; x_lp4[j]=x_lp[2*j]  j<len>>2
    mov eax,edx
    sar eax,2
    mov [rsp+28],eax            ; len>>2
    xor ebx,ebx
    lea r12,[rsp+128]           ; x_lp4
.x4:
    cmp ebx,[rsp+28]
    jge .x4d
    mov eax,ebx
    add eax,eax
    movsxd rax,eax
    mov rdx,[rsp]
    mov edx,[rdx+rax*4]
    mov [r12+rbx*4],edx
    inc ebx
    jmp .x4
.x4d:
    mov eax,[rsp+24]
    sar eax,2
    mov [rsp+32],eax            ; lag>>2
    xor ebx,ebx
    lea r13,[rsp+2176]          ; y_lp4
.y4:
    cmp ebx,[rsp+32]
    jge .y4d
    mov eax,ebx
    add eax,eax
    movsxd rax,eax
    mov rdx,[rsp+8]
    mov edx,[rdx+rax*4]
    mov [r13+rbx*4],edx
    inc ebx
    jmp .y4
.y4d:
    mov eax,[rsp+20]
    sar eax,2
    mov [rsp+36],eax            ; max_pitch>>2
    xor ebx,ebx
    lea r14,[rsp+4480]          ; xcorr
.xc4:
    cmp ebx,[rsp+36]
    jge .xc4d
    xorps xmm0,xmm0
    xor eax,eax
.xc4j:
    cmp eax,[rsp+28]
    jge .xc4js
    mov edx,ebx
    add edx,eax
    movsxd rdx,edx
    movss xmm1,[r12+rax*4]
    mulss xmm1,[r13+rdx*4]
    addss xmm0,xmm1
    inc eax
    jmp .xc4j
.xc4js:
    movss [r14+rbx*4],xmm0
    inc ebx
    jmp .xc4
.xc4d:
    mov rdi,r14
    mov rsi,r13
    mov edx,[rsp+28]
    mov ecx,[rsp+36]
    lea r8,[rsp+6528]
    call find_best_pitch
    ; second pass: i < max_pitch>>1
    mov eax,[rsp+20]
    sar eax,1
    mov [rsp+40],eax            ; max_pitch>>1
    mov eax,[rsp+16]
    sar eax,1
    mov [rsp+44],eax            ; len>>1
    xor ebx,ebx
    lea r14,[rsp+4480]
.xc2:
    cmp ebx,[rsp+40]
    jge .xc2d
    mov dword [r14+rbx*4],0
    mov eax,[rsp+6528]
    add eax,eax
    mov edx,ebx
    sub edx,eax
    mov eax,edx
    cdq
    xor eax,edx
    sub eax,edx                 ; abs(i-2*bp0)
    cmp eax,2
    jle .do2
    mov eax,[rsp+6532]
    add eax,eax
    mov edx,ebx
    sub edx,eax
    mov eax,edx
    cdq
    xor eax,edx
    sub eax,edx
    cmp eax,2
    jg .xc2n
.do2:
    xorps xmm0,xmm0
    xor eax,eax
    mov r12,[rsp]
    mov r13,[rsp+8]
.xc2j:
    cmp eax,[rsp+44]
    jge .xc2js
    mov edx,ebx
    add edx,eax
    movsxd rdx,edx
    movss xmm1,[r12+rax*4]
    mulss xmm1,[r13+rdx*4]
    addss xmm0,xmm1
    inc eax
    jmp .xc2j
.xc2js:
    movss xmm1,[rel m1]
    maxss xmm0,xmm1             ; sum<-1 ? -1 : sum
    movss [r14+rbx*4],xmm0
.xc2n:
    inc ebx
    jmp .xc2
.xc2d:
    mov rdi,r14
    mov rsi,[rsp+8]
    mov edx,[rsp+44]
    mov ecx,[rsp+40]
    lea r8,[rsp+6528]
    call find_best_pitch
    mov eax,[rsp+6528]          ; best_pitch[0]
    xor r12d,r12d               ; offset=0
    test eax,eax
    jle .off0
    mov edx,[rsp+40]
    dec edx
    cmp eax,edx
    jge .off0
    lea r14,[rsp+4480]
    movsxd rdx,eax
    movss xmm1,[r14+rdx*4]      ; b
    movss xmm0,[r14+rdx*4-4]    ; a
    movss xmm2,[r14+rdx*4+4]    ; c
    movss xmm3,xmm2
    subss xmm3,xmm0             ; c-a
    movss xmm4,xmm1
    subss xmm4,xmm0             ; b-a
    mulss xmm4,[rel c07]
    comiss xmm3,xmm4
    jbe .offm
    mov r12d,1
    jmp .off0
.offm:
    movss xmm3,xmm0
    subss xmm3,xmm2             ; a-c
    movss xmm4,xmm1
    subss xmm4,xmm2             ; b-c
    mulss xmm4,[rel c07]
    comiss xmm3,xmm4
    jbe .off0
    mov r12d,-1
.off0:
    mov eax,[rsp+6528]
    add eax,eax
    sub eax,r12d                ; 2*bp0-offset
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=decode_mem (float*[2]) esi=C -> eax
sauti_opus_celt_plc_pitch_search_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,4112
    and rsp,-16
    mov [rsp],rdi
    mov [rsp+8],esi
    lea rsi,[rsp+16]            ; lp_pitch_buf
    mov edx,DECODE_BUFFER
    mov ecx,esi
    call sauti_opus_celt_pitch_downsample_asm
    lea rdi,[rsp+16]
    add rdi,PLC_PITCH_LAG_MAX*2 ; +(720>>1) floats = 360*4 = 1440 = 720*2
    lea rsi,[rsp+16]
    mov edx,DECODE_BUFFER-PLC_PITCH_LAG_MAX
    mov ecx,PLC_PITCH_LAG_MAX-PLC_PITCH_LAG_MIN
    call sauti_opus_celt_pitch_search_asm
    mov edx,PLC_PITCH_LAG_MAX
    sub edx,eax
    mov eax,edx
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
