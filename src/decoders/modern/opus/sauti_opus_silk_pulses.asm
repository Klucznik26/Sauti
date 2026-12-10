; SILK pulse shell coding (RFC 6716 §4.2.3). Matches sauti_opus_silk.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_silk_decode_pulses_asm
extern sauti_opus_range_icdf
extern sauti_silk_shell_code_table0
extern sauti_silk_shell_code_table1
extern sauti_silk_shell_code_table2
extern sauti_silk_shell_code_table3
extern sauti_silk_shell_code_table_offsets
extern sauti_silk_sign_icdf
extern sauti_silk_rate_levels_icdf
extern sauti_silk_pulses_per_block_icdf
extern sauti_silk_lsb_icdf

SHELL_FRAME     equ 16
SILK_MAX_PULSES equ 16
N_RATE_LEVELS   equ 10
PPB_STRIDE      equ 18
RL_STRIDE       equ 9

section .text

; rdi=c1 rsi=c2 rdx=rd ecx=p r8=table
shell_decode_split:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov ebx,ecx
    mov r15,r8
    test ebx,ebx
    jg .nz
    mov word [r12],0
    mov word [r13],0
    jmp .done
.nz:
    lea r11,[rel sauti_silk_shell_code_table_offsets]
    movzx eax,byte [r11+rbx]
    add r15,rax
    mov rdi,r14
    mov rsi,r15
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [r12],ax
    mov ecx,ebx
    sub ecx,eax
    mov [r13],cx
.done:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=p0 rsi=rd edx=p4
shell_decoder:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    sub rsp,80
    and rsp,-16
    mov [rsp+64],rdi            ; p0
    mov [rsp+72],rsi            ; rd
    mov ebx,edx                 ; p4
    ; p3 at 0 (2 i16), p2 at 8 (4 i16), p1 at 24 (8 i16)
    lea rdi,[rsp]
    lea rsi,[rsp+2]
    mov rdx,[rsp+72]
    mov ecx,ebx
    lea r8,[rel sauti_silk_shell_code_table3]
    call shell_decode_split
    lea rdi,[rsp+8]
    lea rsi,[rsp+10]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp]
    lea r8,[rel sauti_silk_shell_code_table2]
    call shell_decode_split
    lea rdi,[rsp+24]
    lea rsi,[rsp+26]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+8]
    lea r8,[rel sauti_silk_shell_code_table1]
    call shell_decode_split
    mov r12,[rsp+64]
    lea rdi,[r12]
    lea rsi,[r12+2]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+24]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[r12+4]
    lea rsi,[r12+6]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+26]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[rsp+28]
    lea rsi,[rsp+30]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+10]
    lea r8,[rel sauti_silk_shell_code_table1]
    call shell_decode_split
    lea rdi,[r12+8]
    lea rsi,[r12+10]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+28]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[r12+12]
    lea rsi,[r12+14]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+30]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[rsp+12]
    lea rsi,[rsp+14]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+2]
    lea r8,[rel sauti_silk_shell_code_table2]
    call shell_decode_split
    lea rdi,[rsp+32]
    lea rsi,[rsp+34]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+12]
    lea r8,[rel sauti_silk_shell_code_table1]
    call shell_decode_split
    lea rdi,[r12+16]
    lea rsi,[r12+18]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+32]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[r12+20]
    lea rsi,[r12+22]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+34]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[rsp+36]
    lea rsi,[rsp+38]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+14]
    lea r8,[rel sauti_silk_shell_code_table1]
    call shell_decode_split
    lea rdi,[r12+24]
    lea rsi,[r12+26]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+36]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rdi,[r12+28]
    lea rsi,[r12+30]
    mov rdx,[rsp+72]
    movsx ecx,word [rsp+38]
    lea r8,[rel sauti_silk_shell_code_table0]
    call shell_decode_split
    lea rsp,[rbp-24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=rd rsi=pulses edx=length ecx=signal_type r8d=quant_offset_type r9=sum_pulses
decode_signs:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov [rsp],rdi               ; rd
    mov r12,rsi                 ; q
    mov r13,r9                  ; sum_pulses
    mov r14d,edx                ; length
    add r14d,8
    sar r14d,4                  ; (length+8)>>4
    ; icdf_ptr = sign_icdf[7*(quant_offset_type+(signal_type<<1))]
    mov eax,ecx
    add eax,eax
    add eax,r8d
    imul eax,eax,7
    lea r11,[rel sauti_silk_sign_icdf]
    movsxd rax,eax
    lea r15,[r11+rax]           ; icdf_ptr
    mov word [rsp+16],0         ; icdf[2]={0,0}
    xor ebx,ebx                 ; i
.si:
    cmp ebx,r14d
    jge .sdone
    mov eax,[r13+rbx*4]         ; p=sum_pulses[i]
    test eax,eax
    jle .snext
    and eax,0x1F
    cmp eax,6
    jle .p6
    mov eax,6
.p6:
    movzx eax,byte [r15+rax]
    mov [rsp+16],al
    xor r8d,r8d                 ; j
.sj:
    cmp r8d,SHELL_FRAME
    jge .snext
    movsx eax,word [r12+r8*2]
    test eax,eax
    jle .sj1
    mov rdi,[rsp]
    lea rsi,[rsp+16]
    mov edx,8
    mov [rsp+20],r8d
    call sauti_opus_range_icdf wrt ..plt
    mov r8d,[rsp+20]
    add eax,eax
    dec eax                     ; *2-1
    movsx ecx,word [r12+r8*2]
    imul eax,ecx
    mov [r12+r8*2],ax
.sj1:
    inc r8d
    jmp .sj
.snext:
    add r12,32                  ; SHELL_FRAME * sizeof i16
    inc ebx
    jmp .si
.sdone:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=rd rsi=pulses edx=signal_type ecx=quant_offset_type r8d=frame_length
sauti_opus_silk_decode_pulses_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,256
    and rsp,-16
    mov [rsp+160],rdi           ; rd
    mov [rsp+168],rsi           ; pulses
    mov [rsp+176],edx           ; signal_type
    mov [rsp+180],ecx           ; quant_offset_type
    mov [rsp+184],r8d           ; frame_length
    ; sum_pulses[20] at 0, nlshifts[20] at 80
    mov eax,edx
    sar eax,1
    imul eax,eax,RL_STRIDE
    lea r11,[rel sauti_silk_rate_levels_icdf]
    movsxd rax,eax
    lea rsi,[r11+rax]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    ; rate_level in eax; cdf = pulses_per_block_icdf[rate_level]
    imul eax,eax,PPB_STRIDE
    lea r11,[rel sauti_silk_pulses_per_block_icdf]
    movsxd rax,eax
    lea r15,[r11+rax]           ; cdf
    mov eax,[rsp+184]
    sar eax,4                   ; iter = frame_length>>4
    mov ecx,eax
    shl ecx,4
    cmp ecx,[rsp+184]
    jge .iterok
    inc eax
.iterok:
    mov [rsp+188],eax           ; iter
    xor ebx,ebx
.p1:
    cmp ebx,[rsp+188]
    jge .p1d
    mov dword [rsp+80+rbx*4],0  ; nlshifts[i]=0
    mov rdi,[rsp+160]
    mov rsi,r15
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [rsp+rbx*4],eax         ; sum_pulses[i]
.wh:
    cmp dword [rsp+rbx*4],SILK_MAX_PULSES+1
    jne .p1n
    inc dword [rsp+80+rbx*4]
    lea r11,[rel sauti_silk_pulses_per_block_icdf]
    lea rsi,[r11+(N_RATE_LEVELS-1)*PPB_STRIDE]
    cmp dword [rsp+80+rbx*4],10
    jne .n10
    inc rsi
.n10:
    mov rdi,[rsp+160]
    mov edx,8
    call sauti_opus_range_icdf wrt ..plt
    mov [rsp+rbx*4],eax
    jmp .wh
.p1n:
    inc ebx
    jmp .p1
.p1d:
    xor ebx,ebx
.p2:
    cmp ebx,[rsp+188]
    jge .p2d
    cmp dword [rsp+rbx*4],0
    jle .zblk
    mov eax,ebx
    shl eax,4
    movsxd rax,eax
    mov rsi,[rsp+168]
    lea rdi,[rsi+rax*2]         ; &pulses[i*16]
    mov rsi,[rsp+160]
    mov edx,[rsp+rbx*4]
    call shell_decoder
    jmp .p2n
.zblk:
    mov eax,ebx
    shl eax,4
    movsxd rax,eax
    mov rdi,[rsp+168]
    lea rdi,[rdi+rax*2]
    xor eax,eax
    mov qword [rdi],rax
    mov qword [rdi+8],rax
    mov qword [rdi+16],rax
    mov qword [rdi+24],rax
.p2n:
    inc ebx
    jmp .p2
.p2d:
    xor ebx,ebx
.p3:
    cmp ebx,[rsp+188]
    jge .p3d
    mov r12d,[rsp+80+rbx*4]     ; nls
    test r12d,r12d
    jle .p3n
    mov eax,ebx
    shl eax,4
    movsxd rax,eax
    mov rsi,[rsp+168]
    lea r13,[rsi+rax*2]         ; ptr
    xor r14d,r14d               ; k
.k:
    cmp r14d,SHELL_FRAME
    jge .kor
    movsx r15d,word [r13+r14*2] ; abs_q
    xor r8d,r8d                 ; j
.jlsb:
    cmp r8d,r12d
    jge .jk
    add r15d,r15d               ; unsigned <<1 wrapping via add
    mov rdi,[rsp+160]
    lea rsi,[rel sauti_silk_lsb_icdf]
    mov edx,8
    mov [rsp+192],r8d
    call sauti_opus_range_icdf wrt ..plt
    mov r8d,[rsp+192]
    add r15d,eax
    inc r8d
    jmp .jlsb
.jk:
    mov [r13+r14*2],r15w
    inc r14d
    jmp .k
.kor:
    mov eax,r12d
    shl eax,5
    or [rsp+rbx*4],eax          ; sum_pulses[i] |= nls<<5
.p3n:
    inc ebx
    jmp .p3
.p3d:
    mov rdi,[rsp+160]
    mov rsi,[rsp+168]
    mov edx,[rsp+184]
    mov ecx,[rsp+176]
    mov r8d,[rsp+180]
    lea r9,[rsp]
    call decode_signs
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
