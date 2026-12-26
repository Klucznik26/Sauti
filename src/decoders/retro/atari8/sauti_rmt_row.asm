; Raster Music Tracker, SysV AMD64. Cursor and row layout checked in atari8_rmt.c.
; Keep the position and last speed local until a whole row is available.
default rel
section .text
global atari8_rmt_track_next_row
atari8_rmt_track_next_row:
    test rdi,rdi
    jz .bad
    test rsi,rsi
    jz .bad
    mov r8,[rdi+24]                  ; byte offset
    xor r10d,r10d                    ; first eight bytes of Atari8RmtRow
    pxor xmm0,xmm0
    cmp byte [rdi+36],0
    jne .end
    cmp dword [rdi+32],0
    jne .waiting
    mov rdx,[rdi]
    mov rcx,[rdi+8]
    mov r9d,256                      ; bound zero-time jump/speed chains
    test rdx,rdx
    jz .invalid
.fetch:
    cmp r8,rcx
    jae .invalid
    movzx r11d,byte [rdx+r8]
    cmp r11b,0xff
    je .end_byte
    mov eax,r11d
    and eax,63
    cmp eax,62
    jne .pair
    cmp r11b,62
    jne .short_pause
.pair:
    lea rax,[r8+1]
    cmp rax,rcx
    jb .second
    cmp rcx,256                      ; only a full page wraps at byte 255
    jne .invalid
    xor eax,eax
.second:
    movzx eax,byte [rdx+rax]
    cmp r11b,0xbf
    je .jump
    add r8,2
    cmp rcx,256
    jne .classify
    movzx r8d,r8b
.classify:
    cmp r11b,0x3e
    je .long_pause
    cmp r11b,0x3f
    je .speed
    cmp r11b,0x7f
    je .speed

    ; A two-byte note or volume-only event. Join the split volume nibble.
    mov [rdi+24],r8
    or r10,1
    mov [rsi],r10
    mov cl,[rdi+37]
    mov [rsi+4],cl
    movups [rsi+8],xmm0
    mov byte [rsi+16],2
    mov ecx,r11d
    and ecx,63
    mov [rsi+12],cl
    cmp cl,61
    sete [rsi+8]                     ; NOTE=0, VOLUME=1
    mov ecx,eax
    shr ecx,2
    mov [rsi+13],cl
    and eax,3
    shl eax,2
    shr r11d,6
    or eax,r11d
    mov [rsi+14],al
    xor eax,eax
    ret
.jump:
    cmp rax,rcx
    jae .invalid
    mov r8,rax
    jmp .again
.speed:
    shl rax,48
    mov r10,rax
    or r10,0x100                     ; has_speed, even when speed is zero
.again:
    dec r9d
    jnz .fetch
    xor r10d,r10d                    ; stale cycle discards pending tempo
.invalid:
    cmp byte [rdi+37],0
    je .bad
    mov qword [rdi],0
    mov byte [rdi+36],1
    jmp .publish
.short_pause:
    mov eax,r11d
    shr eax,6
    inc r8
    cmp rcx,256
    jne .long_pause
    movzx r8d,r8b
.long_pause:
    test eax,eax
    jz .end
    mov [rdi+32],eax
.waiting:
    dec dword [rdi+32]
    jmp .publish
.end_byte:
    inc r8
    cmp rcx,256
    jne .end
    movzx r8d,r8b
.end:
    mov byte [rdi+36],1
    or r10,0x10000
.publish:
    mov [rdi+24],r8
    mov [rsi],r10
    movups [rsi+8],xmm0
    xor eax,eax
    ret
.bad:
    mov eax,1
    ret

; MaktabaSauti RMT4 output. Each source frame consists of two S16 words.
; Sign-extend the low word before packing so saturation is an identity.
global sauti_rmt_mono_s16
sauti_rmt_mono_s16:
    cmp rdx,8
    jb .tail
.loop:
    movdqu xmm0,[rsi]
    movdqu xmm1,[rsi+16]
    pslld xmm0,16
    pslld xmm1,16
    psrad xmm0,16
    psrad xmm1,16
    packssdw xmm0,xmm1
    movdqu [rdi],xmm0
    add rsi,32
    add rdi,16
    sub rdx,8
    cmp rdx,8
    jae .loop
.tail:
    test rdx,rdx
    jz .done
.one:
    mov ax,[rsi]
    mov [rdi],ax
    add rsi,4
    add rdi,2
    dec rdx
    jnz .one
.done:
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
