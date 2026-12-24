; Chaos Music Composer voice kernels, written from docs/ATARI8_CMC_FORMAT.md.
; NASM x86-64 / SysV ABI. C twin: src/portable/sauti_cmc_portable.c.
default rel
global sauti_cmc_note
global sauti_cmc_row
global sauti_cmc_voice
global sauti_cmc_chip
global sauti_cmc_level

; Atari8CmcVoice, 20 bytes; checked in atari8_cmc_kernel.h
%define V_CONTROL 0
%define V_TYPE    1
%define V_CHORD   2
%define V_DECAY   3
%define V_MASK    4
%define V_FIRST   6
%define V_SECOND  7
%define V_ALT     8
%define V_ALTTONE 9
%define V_STEP    10
%define V_VOLUME  11
%define V_FADE    12
%define V_TICK    13
%define V_ENV     14
%define V_STATE   15
%define V_POS     16
%define V_WAIT    17
%define V_PATTERN 18
%define V_NUMBER  19
%define V_SIZE    20
%define P_BASS    256
%define P_WIDE    512

section .rodata
note_tone:  db 0x80,0xa0,0x20,0x40
note_alt:   db 48,55,62                 ; high nibble 13, 14, 15
; level<<4|volume, result
level_keys: db 0x33,0x45,0xc8,0xc9,0xca,0xcd,0xd4,0xd5
level_vals: db 0,2,7,8,9,11,4,5
; voice for each POKEY channel, bit 7 silences it
route:      db 0,1,2,0x83, 0,1,2,3, 1,0,2,0x83, 1,0,2,3, 1,2,0x80,3
; by sound type 0..7: route line, AUDCTL, subtracted from channel 4
type_route: db 0,0,0,0,1,2,3,4
type_ctl:   db 0,0,0,0,0,2,2,0x28
type_less:  db 0,0,0,0,0,1,1,0

section .text

; uint8_t level(edi level, esi volume)
sauti_cmc_level:
    movzx edi,dil
    movzx esi,sil
level_body:                             ; edi, esi -> eax; clobbers ecx, rdx
    mov ecx,edi
    shl ecx,4
    or ecx,esi
    movd xmm0,ecx
    punpcklbw xmm0,xmm0
    pshuflw xmm0,xmm0,0
    movq xmm1,[level_keys]
    pcmpeqb xmm0,xmm1
    pmovmskb ecx,xmm0
    and ecx,0xff
    jnz .exact
    mov eax,edi
    imul eax,esi
    lea eax,[rax*2+15]
    imul eax,eax,2185                   ; /30 for values up to 465
    shr eax,16
    ret
.exact:
    bsf ecx,ecx
    lea rdx,[level_vals]
    movzx eax,byte [rdx+rcx]
    ret

; void note(rdi voice, rsi block, rdx pitch, cl note)
sauti_cmc_note:
    movzx r8d,byte [rdi+V_NUMBER]
    lea r9d,[r8*8]
    mov [rdi+V_ENV],r9b
    lea r8d,[r8+r8*2]
    add r8d,r8d
    xor r9d,r9d
.copy:                                  ; the index wraps in 8 bits
    lea eax,[r8+r9]
    movzx eax,al
    mov al,[rsi+rax]
    mov [rdi+r9],al
    inc r9d
    cmp r9d,6
    jb .copy
    xor eax,eax
    mov [rdi+V_STEP],al
    mov [rdi+V_FADE],al
    mov [rdi+V_TICK],al
    movzx r8d,byte [rdi+V_TYPE]
    and r8d,7
    movzx r9d,byte [rdi+V_CHORD]
    mov r10d,r9d
    shr r9d,4
    and r10d,15
    add r9d,ecx
    movzx r9d,r9b                       ; note with transposition
    cmp r8d,7
    je .wide
    lea r11,[rdx+P_BASS]
    cmp r8d,3
    cmovne r11,rdx
    mov al,[r11+r9]
    add r10d,r9d
    movzx r10d,r10b
    mov cl,[r11+r10]
    jmp .second
.wide:
    lea r10d,[r9+r9]
    movzx r10d,r10b
    mov al,[rdx+P_WIDE+r10]
    mov cl,[rdx+P_WIDE+r10+1]
.second:
    mov [rdi+V_FIRST],al
    cmp r8d,5
    je .keep
    cmp cl,al
    jne .keep
    dec cl
.keep:
    mov [rdi+V_SECOND],cl
    movzx eax,byte [rdi+V_CONTROL]
    mov ecx,eax
    and ecx,3
    lea r11,[note_tone]
    mov cl,[r11+rcx]
    mov [rdi+V_ALTTONE],cl
    shr eax,4
    cmp eax,13
    jb .relative
    lea r11,[note_alt]
    movzx eax,byte [r11+rax-13]
    jmp .alternate
.relative:
    add eax,r9d
    movzx eax,al
.alternate:
    mov al,[rdx+rax]
    mov [rdi+V_ALT],al
    ret

; void row(rdi voice, rsi memory, dx address, rcx pitch)
sauti_cmc_row:
    mov al,[rdi+V_WAIT]
    test al,al
    jz .read
    dec al
    mov [rdi+V_WAIT],al
    ret
.read:
    cmp byte [rdi+V_STATE],0
    jne .done
    movzx r8d,byte [rdi+V_PATTERN]
    cmp r8d,0x40
    jae .done
    movzx edx,dx
    add r8d,edx
    lea eax,[r8+0x54]
    movzx eax,ax
    movzx eax,byte [rsi+rax]
    cmp eax,0xff
    je .done
    add r8d,0x14
    movzx r8d,r8w
    movzx r8d,byte [rsi+r8]
    shl eax,8
    add r8d,eax                         ; pattern address
    movzx r9d,byte [rdi+V_POS]
.next:
    lea eax,[r8+r9]
    movzx eax,ax
    movzx eax,byte [rsi+rax]
    cmp eax,0xc0
    jae .store
    inc r9b
    cmp eax,0x40
    jae .event
    mov [rdi+V_NUMBER],al
    test r9b,r9b
    jns .next
.store:
    mov [rdi+V_POS],r9b
.done:
    ret
.event:
    mov [rdi+V_POS],r9b
    mov r10d,eax
    and r10d,63
    cmp eax,0x80
    jae .wait
    add edx,0x94
    movzx edx,dx
    add rsi,rdx
    mov rdx,rcx
    mov ecx,r10d
    jmp sauti_cmc_note
.wait:
    mov [rdi+V_WAIT],r10b
    ret

; uint32_t voice(rdi voice, rsi block)
sauti_cmc_voice:                        ; keeps rdi, rsi; clobbers rax, rcx, rdx, r8-r11
    movzx eax,byte [rdi+V_FIRST]
    movzx r10d,byte [rdi+V_TYPE]
    mov edx,r10d
    and edx,0xe0
    shl edx,8                           ; tone and the alternate flag
    movzx r8d,byte [rdi+V_STEP]
    movzx r9d,byte [rdi+V_VOLUME]
    cmp r8d,15
    ja .modulate
    je .decay
    movzx ecx,byte [rdi+V_ENV]
    mov r11d,r8d
    shr r11d,1
    add ecx,r11d
    movzx r9d,byte [rsi+rcx]
    mov ecx,r8d
    and ecx,1
    shl ecx,2
    shr r9d,cl
    and r9d,15
    jmp .modulate
.decay:
    movzx ecx,byte [rdi+V_FADE]
    test ecx,ecx
    jz .modulate
    dec ecx
    jnz .fade
    cmp r9d,1
    adc r9d,-1                          ; stops at zero
    mov cl,[rdi+V_DECAY]
.fade:
    mov [rdi+V_FADE],cl
.modulate:
    mov ecx,r10d
    and ecx,7
    cmp ecx,1
    jne .mask
    lea r11d,[rax-1]
    mov ecx,1
    cmp r11b,[rdi+V_SECOND]
    jne .period
    mov ecx,4
.period:
    test [rdi+V_TICK],cl
    jz .mask
    movzx eax,byte [rdi+V_SECOND]
    cmp eax,255
    jne .mask
    xor r9d,r9d
.mask:
    cmp r8d,15
    jae .slide
    mov ecx,r8d
    shr ecx,3
    movzx r11d,byte [rdi+V_MASK+rcx]
    mov ecx,r8d
    and ecx,7
    shl r11d,cl
    test r11d,0x80
    jz .advance
    movzx eax,byte [rdi+V_ALT]
    movzx edx,byte [rdi+V_ALTTONE]
    shl edx,8
    or edx,0x10000
.advance:
    inc r8d
    mov [rdi+V_STEP],r8b
    cmp r8d,15
    jne .slide
    mov cl,[rdi+V_DECAY]
    mov [rdi+V_FADE],cl
.slide:
    mov [rdi+V_VOLUME],r9b
    or eax,edx
    test r9d,r9d
    jnz .count
    test byte [rdi+V_STATE],0x80
    jz .count
    mov byte [rdi+V_STATE],0x40
.count:
    inc byte [rdi+V_TICK]
    mov ecx,r10d
    shr r10d,4
    and r10d,1
    shr ecx,3
    and ecx,1
    sub r10d,ecx
    add [rdi+V_FIRST],r10b
    cmp byte [rdi+V_SECOND],255
    je .end
    add [rdi+V_SECOND],r10b
.end:
    ret

; void chip(rdi voices, rsi block, dl level, rcx registers)
sauti_cmc_chip:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp,24                          ; four pairs: frequency, control
    mov rbp,rdi
    mov r12,rcx
    movzx r13d,dl
    movzx eax,byte [rdi+V_TYPE]
    and eax,7
    lea r8,[type_route]
    movzx r14d,byte [r8+rax]
    movzx r15d,byte [r8+rax+type_ctl-type_route]
    mov cl,[rdi+V_SECOND]
    sub cl,[r8+rax+type_less-type_route]
    mov [rsp+6],cl
    mov ebx,2
.voice:
    lea eax,[rbx+rbx*4]
    lea rdi,[rbp+rax*4]
    call sauti_cmc_voice
    test ebx,ebx
    jnz .level
    test eax,0x10000
    jz .level
    xor r14d,r14d
    xor r15d,r15d
    mov cl,[rbp+V_ALT]
    mov [rsp+6],cl
.level:
    mov [rsp+rbx*2],ax
    cmp r13d,15
    je .store
    mov r8,rdi
    mov r9,rsi
    movzx esi,byte [rdi+V_VOLUME]
    mov edi,r13d
    call level_body
    mov [r8+V_VOLUME],al
    mov rdi,r8
    mov rsi,r9
.store:
    mov al,[rdi+V_VOLUME]
    or [rsp+rbx*2+1],al
    dec ebx
    jns .voice
    mov al,[rsp+1]
    mov [rsp+7],al
    lea r8,[route]
    lea r8,[r8+r14*4]
    xor ebx,ebx
.output:
    movzx eax,byte [r8+rbx]
    mov ecx,eax
    and ecx,3
    movzx edx,word [rsp+rcx*2]
    test al,al
    jns .audible
    movzx edx,dl
.audible:
    mov [r12+rbx*2],dx
    inc ebx
    cmp ebx,4
    jb .output
    mov [r12+8],r15b
    add rsp,24
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
