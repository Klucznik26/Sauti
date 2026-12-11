; SILK resampler to 48 kHz (up2 HQ IIR + 12-phase FIR). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_resampler_init_asm
global sauti_opus_silk_resample_asm
extern sauti_silk_resampler_frac_fir12
extern sauti_silk_resampler_delay_dec

RS_SIIR     equ 0
RS_SFIR     equ 24
RS_DELAY    equ 40
RS_BATCH    equ 136
RS_INVRATIO equ 140
RS_FSIN     equ 144
RS_FSOUT    equ 148
RS_DELAYN   equ 152
RS_SIZE     equ 156
FIR_ORDER   equ 8

section .rodata
align 16
up2_0: dw 1746, 14986, -26453
up2_1: dw 6854, 25769, -9994

section .text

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

copy8i16:
    mov rax,[rsi]
    mov [rdi],rax
    mov rax,[rsi+8]
    mov [rdi+8],rax
    ret

; rdi=Y esi=coeff_i16 -> eax = SMULWB(Y, coeff)
smulwb:
    movsxd rax,edi
    movsx rcx,si
    imul rax,rcx
    sar rax,16
    ret

; rdi=S rsi=out rdx=in ecx=len
up2_hq:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15d,ecx
    sub rsp,8
    xor ebx,ebx
.k:
    cmp ebx,r15d
    jge .done
    movsx r8d,word [r14+rbx*2]
    shl r8d,10                  ; in32
    lea r11,[rel up2_0]
    ; --- even allpass S[0..2] ---
    mov edi,r8d
    sub edi,[r12]               ; Y
    movsx esi,word [r11]
    call smulwb                 ; X
    mov r9d,[r12]
    add r9d,eax                 ; o1
    mov edx,r8d
    add edx,eax
    mov [r12],edx               ; S[0]
    mov edi,r9d
    sub edi,[r12+4]
    movsx esi,word [r11+2]
    call smulwb
    mov r10d,[r12+4]
    add r10d,eax                ; o2
    add r9d,eax
    mov [r12+4],r9d             ; S[1]=o1+X
    mov edi,r10d
    sub edi,[r12+8]             ; Y=o2-S[2]
    mov r9d,edi                 ; keep Y
    movsx esi,word [r11+4]
    call smulwb                 ; (Y*(i16)c)>>16
    add eax,r9d                 ; SMLAWB(Y,Y,c)
    mov r9d,[r12+8]
    add r9d,eax                 ; o1
    add r10d,eax
    mov [r12+8],r10d            ; S[2]=o2+X
    mov edi,r9d
    mov esi,10
    call rshift_round
    mov edi,eax
    call sat16
    mov ecx,ebx
    add ecx,ecx
    mov [r13+rcx*2],ax          ; out[2*k]
    ; --- odd allpass S[3..5] ---
    lea r11,[rel up2_1]
    mov edi,r8d
    sub edi,[r12+12]
    movsx esi,word [r11]
    call smulwb
    mov r9d,[r12+12]
    add r9d,eax
    mov edx,r8d
    add edx,eax
    mov [r12+12],edx
    mov edi,r9d
    sub edi,[r12+16]
    movsx esi,word [r11+2]
    call smulwb
    mov r10d,[r12+16]
    add r10d,eax
    add r9d,eax
    mov [r12+16],r9d
    mov edi,r10d
    sub edi,[r12+20]
    mov r9d,edi
    movsx esi,word [r11+4]
    call smulwb
    add eax,r9d
    mov r9d,[r12+20]
    add r9d,eax
    add r10d,eax
    mov [r12+20],r10d
    mov edi,r9d
    mov esi,10
    call rshift_round
    mov edi,eax
    call sat16
    mov ecx,ebx
    add ecx,ecx
    inc ecx
    mov [r13+rcx*2],ax          ; out[2*k+1]
    inc ebx
    jmp .k
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=out rsi=buf edx=max_index_q16 ecx=index_increment_q16 -> rax=out
iir_fir_interpol:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi                 ; out
    mov r13,rsi                 ; buf
    mov r14d,edx                ; max
    mov r15d,ecx                ; inc
    sub rsp,8
    xor ebx,ebx                 ; index
.lp:
    cmp ebx,r14d
    jge .done
    mov eax,ebx
    and eax,0xFFFF
    imul eax,eax,12
    shr eax,16                  ; table_index
    mov r8d,eax
    mov eax,ebx
    sar eax,16
    movsxd rax,eax
    lea r9,[r13+rax*2]          ; bp
    lea r11,[rel sauti_silk_resampler_frac_fir12]
    ; r = SMULBB(bp[0], fir[ti][0]) then SMLABB with bp[1..3] and mirrored [11-ti]
    movsx eax,word [r9]
    movsx ecx,word [r11+r8*8]
    imul eax,ecx
    mov r10d,eax
    movsx eax,word [r9+2]
    movsx ecx,word [r11+r8*8+2]
    imul eax,ecx
    add r10d,eax
    movsx eax,word [r9+4]
    movsx ecx,word [r11+r8*8+4]
    imul eax,ecx
    add r10d,eax
    movsx eax,word [r9+6]
    movsx ecx,word [r11+r8*8+6]
    imul eax,ecx
    add r10d,eax
    mov eax,11
    sub eax,r8d
    mov r8d,eax                 ; 11-table_index
    movsx eax,word [r9+8]
    movsx ecx,word [r11+r8*8+6]
    imul eax,ecx
    add r10d,eax
    movsx eax,word [r9+10]
    movsx ecx,word [r11+r8*8+4]
    imul eax,ecx
    add r10d,eax
    movsx eax,word [r9+12]
    movsx ecx,word [r11+r8*8+2]
    imul eax,ecx
    add r10d,eax
    movsx eax,word [r9+14]
    movsx ecx,word [r11+r8*8]
    imul eax,ecx
    add r10d,eax
    mov edi,r10d
    mov esi,15
    call rshift_round
    mov edi,eax
    call sat16
    mov [r12],ax
    add r12,2
    add ebx,r15d
    jmp .lp
.done:
    mov rax,r12
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=S rsi=out rdx=in ecx=inLen
iir_fir:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,704
    and rsp,-16
    mov [rsp+656],rdi           ; S
    mov [rsp+664],rsi           ; out
    mov [rsp+672],rdx           ; in
    mov [rsp+680],ecx           ; inLen
    lea rdi,[rsp]
    mov rsi,[rsp+656]
    add rsi,RS_SFIR
    call copy8i16
.loop:
    mov rdi,[rsp+656]
    mov eax,[rsp+680]
    mov ecx,[rdi+RS_BATCH]
    cmp eax,ecx
    cmovg eax,ecx
    mov [rsp+684],eax           ; n_in
    mov rdi,[rsp+656]           ; S->s_iir at offset 0
    lea rsi,[rsp+FIR_ORDER*2]
    mov rdx,[rsp+672]
    mov ecx,eax
    call up2_hq
    mov rdi,[rsp+664]
    lea rsi,[rsp]
    mov eax,[rsp+684]
    shl eax,17                  ; n_in<<17
    mov edx,eax
    mov rcx,[rsp+656]
    mov ecx,[rcx+RS_INVRATIO]
    call iir_fir_interpol
    mov [rsp+664],rax
    mov eax,[rsp+684]
    movsxd rax,eax
    add [rsp+672],rax
    add [rsp+672],rax           ; in += n_in  (i16)
    mov eax,[rsp+684]
    sub [rsp+680],eax
    cmp dword [rsp+680],0
    jle .break
    mov eax,[rsp+684]
    add eax,eax                 ; n_in<<1
    movsxd rax,eax
    lea rsi,[rsp+rax*2]
    lea rdi,[rsp]
    call copy8i16
    jmp .loop
.break:
    mov eax,[rsp+684]
    add eax,eax
    movsxd rax,eax
    lea rsi,[rsp+rax*2]
    mov rdi,[rsp+656]
    add rdi,RS_SFIR
    call copy8i16
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=S esi=fs_in_hz -> eax
sauti_opus_silk_resampler_init_asm:
    push rbx
    push r12
    mov r12,rdi
    mov ebx,esi
    xor eax,eax
    mov ecx,RS_SIZE/4
    rep stosd
    cmp ebx,8000
    je .ok
    cmp ebx,12000
    je .ok
    cmp ebx,16000
    je .ok
    xor eax,eax
    jmp .leave
.ok:
    mov eax,ebx
    shr eax,12
    xor ecx,ecx
    cmp ebx,16000
    setg cl
    sub eax,ecx
    dec eax                     ; rate_id
    lea r11,[rel sauti_silk_resampler_delay_dec]
    imul eax,eax,5
    add eax,4
    movsxd rax,eax
    movsx eax,byte [r11+rax]
    mov [r12+RS_DELAYN],eax
    mov eax,ebx
    mov ecx,1000
    xor edx,edx
    div ecx
    mov [r12+RS_FSIN],eax
    mov dword [r12+RS_FSOUT],48
    imul eax,eax,10
    mov [r12+RS_BATCH],eax
    mov eax,ebx
    shl eax,15
    xor edx,edx
    mov ecx,48000
    div ecx
    shl eax,2
    mov [r12+RS_INVRATIO],eax
.adj:
    movsxd rax,dword [r12+RS_INVRATIO]
    imul rax,48000
    sar rax,16
    mov ecx,ebx
    add ecx,ecx
    cmp eax,ecx
    jge .adjd
    inc dword [r12+RS_INVRATIO]
    jmp .adj
.adjd:
    mov eax,1
.leave:
    pop r12
    pop rbx
    ret

; rdi=S rsi=out rdx=in ecx=inLen
sauti_opus_silk_resample_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15d,ecx
    sub rsp,8
    mov eax,[r12+RS_FSIN]
    sub eax,[r12+RS_DELAYN]
    mov ebx,eax                 ; n
    ; memcpy(&delay_buf[input_delay], in, n*2)
    mov edx,[r12+RS_DELAYN]
    movsxd rdx,edx
    lea rdi,[r12+RS_DELAY+rdx*2]
    mov rsi,r14
    mov ecx,ebx
    rep movsw
    mov rdi,r12
    mov rsi,r13
    lea rdx,[r12+RS_DELAY]
    mov ecx,[r12+RS_FSIN]
    call iir_fir
    mov eax,[r12+RS_FSOUT]
    movsxd rax,eax
    lea rsi,[r13+rax*2]         ; &out[fs_out_khz]
    mov eax,ebx
    movsxd rax,eax
    lea rdx,[r14+rax*2]         ; &in[n]
    mov rdi,r12
    mov ecx,r15d
    sub ecx,[r12+RS_FSIN]
    call iir_fir
    ; memcpy(delay_buf, &in[inLen-input_delay], input_delay*2)
    lea rdi,[r12+RS_DELAY]
    mov eax,r15d
    sub eax,[r12+RS_DELAYN]
    movsxd rax,eax
    lea rsi,[r14+rax*2]
    mov ecx,[r12+RS_DELAYN]
    rep movsw
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
