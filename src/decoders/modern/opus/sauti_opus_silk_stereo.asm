; SILK stereo M/S (RFC 6716 §4.2.7). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_stereo_decode_pred_asm
global sauti_opus_silk_stereo_ms_to_lr_asm
extern sauti_opus_range_icdf
extern sauti_silk_stereo_pred_joint_icdf
extern sauti_silk_stereo_pred_quant_q13
extern sauti_silk_uniform3_icdf
extern sauti_silk_uniform5_icdf

STEREO_INTERP_LEN_MS equ 8
FIX_HALF_SUB_Q16     equ 6554

section .text

; rdi=rd rsi=pred_q13
sauti_opus_silk_stereo_decode_pred_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,40                      ; ix[2][3] at 0, 16-aligned for icdf
    mov r12,rdi                     ; rd
    mov r13,rsi                     ; pred_q13
    mov rdi,r12
    lea rsi,[rel sauti_silk_stereo_pred_joint_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    xor edx,edx
    mov ecx,5
    div ecx                         ; eax=n/5 edx=n%5
    mov [rsp+8],eax                 ; ix[0][2]
    mov [rsp+20],edx                ; ix[1][2]
    xor ebx,ebx
.ix:
    mov rdi,r12
    lea rsi,[rel sauti_silk_uniform3_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    imul ecx,ebx,12
    mov [rsp+rcx],eax               ; ix[n][0]
    mov rdi,r12
    lea rsi,[rel sauti_silk_uniform5_icdf]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    imul ecx,ebx,12
    mov [rsp+rcx+4],eax             ; ix[n][1]
    inc ebx
    cmp ebx,2
    jl .ix
    xor ebx,ebx
.pred:
    imul ecx,ebx,12
    mov eax,[rsp+rcx]               ; ix[n][0]
    mov edx,[rsp+rcx+8]             ; ix[n][2]
    lea eax,[eax+edx*2]
    add eax,edx                     ; += 3*ix[n][2]
    mov [rsp+rcx],eax
    lea r11,[rel sauti_silk_stereo_pred_quant_q13]
    movsxd rax,eax
    movsx r14d,word [r11+rax*2]     ; low
    inc rax
    movsx r15d,word [r11+rax*2]
    sub r15d,r14d                   ; quant[ix+1]-low
    movsxd rax,r15d
    mov rcx,FIX_HALF_SUB_Q16
    imul rax,rcx
    sar rax,16                      ; step = SMULWB(..., 6554)
    mov r15d,eax
    imul ecx,ebx,12
    mov edx,[rsp+rcx+4]             ; ix[n][1]
    add edx,edx
    inc edx                         ; 2*ix[n][1]+1
    movsx eax,r15w                  ; (i16)step
    movsx edx,dx
    imul eax,edx                    ; SMULBB
    add eax,r14d                    ; SMLABB(low, step, ...)
    mov [r13+rbx*4],eax
    inc ebx
    cmp ebx,2
    jl .pred
    mov eax,[r13]
    sub eax,[r13+4]
    mov [r13],eax
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=pred_prev (s_mid at +4, s_side at +8)
; rsi=x1 rdx=x2 rcx=pred_q13 r8d=fs_khz r9d=frame_length
sauti_opus_silk_stereo_ms_to_lr_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,24
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15,rcx
    mov [rsp],r8d                   ; fs_khz
    mov [rsp+4],r9d                 ; frame_length
    mov eax,r8d
    shl eax,3                       ; 8*fs_khz
    mov [rsp+8],eax                 ; interp_len
    mov ecx,eax
    mov eax,65536
    xor edx,edx
    div ecx
    mov [rsp+12],eax                ; denom
    ; memcpy x1/s_mid, x2/s_side (2 i16)
    mov eax,[r12+4]
    mov [r13],eax
    mov eax,[r12+8]
    mov [r14],eax
    movsxd rax,r9d
    mov ecx,[r13+rax*2]
    mov [r12+4],ecx
    mov ecx,[r14+rax*2]
    mov [r12+8],ecx
    movsx r8d,word [r12]            ; pred0
    movsx r9d,word [r12+2]          ; pred1
    ; delta0 = RSHIFT_ROUND(SMULBB(pred_q13[0]-pred_prev[0], denom), 16)
    mov eax,[r15]
    sub eax,r8d
    movsx eax,ax
    movsx ecx,word [rsp+12]
    imul eax,ecx
    sar eax,15
    inc eax
    sar eax,1
    mov [rsp+16],eax                ; delta0
    mov eax,[r15+4]
    sub eax,r9d
    movsx eax,ax
    movsx ecx,word [rsp+12]
    imul eax,ecx
    sar eax,15
    inc eax
    sar eax,1
    mov [rsp+20],eax                ; delta1
    xor ebx,ebx
.interp:
    cmp ebx,[rsp+8]
    jge .constp
    add r8d,[rsp+16]
    add r9d,[rsp+20]
    movsxd rcx,ebx
    movsx r10d,word [r13+rcx*2]     ; x1[n]
    movsx eax,word [r13+rcx*2+4]    ; x1[n+2]
    add r10d,eax
    movsx eax,word [r13+rcx*2+2]    ; x1[n+1]
    add eax,eax
    add r10d,eax
    shl r10d,9                      ; sum
    movsx edi,word [r14+rcx*2+2]    ; x2[n+1]
    shl edi,8
    movsxd rax,r10d
    movsx rdx,r8w
    imul rax,rdx
    sar rax,16
    add edi,eax
    mov r10d,edi
    movsx eax,word [r13+rcx*2+2]
    shl eax,11
    movsxd rax,eax
    movsx rdx,r9w
    imul rax,rdx
    sar rax,16
    add r10d,eax
    mov eax,r10d
    sar eax,7
    inc eax
    sar eax,1
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov [r14+rcx*2+2],ax
    inc ebx
    jmp .interp
.constp:
    mov r8d,[r15]
    mov r9d,[r15+4]
    mov ebx,[rsp+8]
.lp2:
    cmp ebx,[rsp+4]
    jge .ms
    movsxd rcx,ebx
    movsx r10d,word [r13+rcx*2]
    movsx eax,word [r13+rcx*2+4]
    add r10d,eax
    movsx eax,word [r13+rcx*2+2]
    add eax,eax
    add r10d,eax
    shl r10d,9
    movsx edi,word [r14+rcx*2+2]
    shl edi,8
    movsxd rax,r10d
    movsx rdx,r8w
    imul rax,rdx
    sar rax,16
    add edi,eax
    mov r10d,edi
    movsx eax,word [r13+rcx*2+2]
    shl eax,11
    movsxd rax,eax
    movsx rdx,r9w
    imul rax,rdx
    sar rax,16
    add r10d,eax
    mov eax,r10d
    sar eax,7
    inc eax
    sar eax,1
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov [r14+rcx*2+2],ax
    inc ebx
    jmp .lp2
.ms:
    mov eax,[r15]
    mov [r12],ax
    mov eax,[r15+4]
    mov [r12+2],ax
    xor ebx,ebx
.lr:
    cmp ebx,[rsp+4]
    jge .done
    movsxd rcx,ebx
    movsx eax,word [r13+rcx*2+2]
    movsx edx,word [r14+rcx*2+2]
    mov esi,eax
    add esi,edx                     ; sum
    sub eax,edx                     ; diff
    mov edx,32767
    cmp esi,edx
    cmovg esi,edx
    mov edx,-32768
    cmp esi,edx
    cmovl esi,edx
    mov [r13+rcx*2+2],si
    mov edx,32767
    cmp eax,edx
    cmovg eax,edx
    mov edx,-32768
    cmp eax,edx
    cmovl eax,edx
    mov [r14+rcx*2+2],ax
    inc ebx
    jmp .lr
.done:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
