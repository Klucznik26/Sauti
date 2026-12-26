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

; SysV AMD64: rdi = envelope cursor, rsi = seven-byte decoded step.
; All checks precede publication, including the three v0 address translations.
; For x in [0,255], x*inverse(3) modulo 2^32 is <= UINT32_MAX/3 iff 3 divides x.
%macro aligned_step 1
    mov eax,%1
    sub eax,edx
    jb .bad
    imul eax,eax,0xaaaaaaab
    cmp eax,0x55555555
    ja .bad
%endmacro

; v0 has a virtual table at 12 and a physical envelope at 16. Wrapped
; offsets may visit the table, or cross its end inside a single step.
%macro legacy_byte 2
    lea r11d,[r9+%2]
    cmp r11d,255
    ja .bad                         ; wraps to 0 or 1, below virtual table
    cmp r11d,12
    jb .bad
    cmp r11d,edx
    jae %%envelope
    sub r11d,12
    jmp %%check
%%envelope:
    sub r11d,edx
    add r11d,16
%%check:
    cmp r11,[rdi+8]
    jae .bad
    movzx %1,byte [r10+r11]
%endmacro

global atari8_rmt_envelope_next
atari8_rmt_envelope_next:
    test rdi,rdi
    jz .bad
    test rsi,rsi
    jz .bad
    mov r10,[rdi]
    test r10,r10
    jz .bad
    movzx edx,byte [rdi+18]         ; first virtual step = table_end + 1
    inc edx
    cmp edx,12
    jb .bad
    movzx r8d,byte [rdi+20]         ; last step
    movzx ecx,byte [rdi+21]         ; loop target
    cmp ecx,r8d
    ja .bad
    aligned_step ecx
    mov r9,[rdi+32]
    cmp r9,r8
    ja .bad
    cmp r8d,253
    jae .wrapped
    aligned_step r9d
    cmp byte [rdi+29],0
    jne .legacy
    lea r11,[r9+3]
    cmp r11,[rdi+8]
    ja .bad
    movzx eax,byte [r10+r9]
    movzx ecx,byte [r10+r9+1]
    movzx edx,byte [r10+r9+2]
    jmp .advance
.wrapped:
    cmp byte [rdi+29],0
    jne .legacy
    cmp qword [rdi+8],256
    jb .bad
    movzx eax,byte [r10+r9]
    lea r11d,[r9+1]
    movzx r11d,r11b
    movzx ecx,byte [r10+r11]
    inc r11b
    movzx edx,byte [r10+r11]
    jmp .advance
.legacy:
    legacy_byte eax,0
    legacy_byte ecx,1
    legacy_byte edx,2
.advance:
    ; end < 253 implies offset + 3 <= 255, so byte addition works for both.
    add r9b,3
    cmp r9d,r8d
    jbe .save
    movzx r9d,byte [rdi+21]
    mov byte [rdi+40],1
.save:
    mov [rdi+32],r9
    mov [rsi+4],dl
    mov edx,eax
    and eax,15
    shr edx,4
    mov [rsi],al
    mov [rsi+1],dl
    mov eax,ecx
    and eax,14
    mov [rsi+2],al
    mov eax,ecx
    and eax,1
    mov [rsi+6],al
    shr ecx,4
    mov eax,ecx
    and eax,7
    shr ecx,3
    mov [rsi+3],al
    mov [rsi+5],cl
    xor eax,eax
    ret
.bad:
    mov eax,1
    ret

; One effects tick on the caller's working Atari8RmtVoice copy.
; Offsets checked by RmtModulationLayout in atari8_rmt_voice.c.
global atari8_rmt_modulate
atari8_rmt_modulate:
    movzx ecx,byte [rdi+18]          ; last table index
    cmp byte [rdi+29],0
    je .table
    cmp ecx,12                       ; v0 can omit the table
    jbe .effects
.table:
    cmp byte [rdi+57],0
    je .fetch
    dec byte [rdi+57]
    jmp .effects
.fetch:
    movzx eax,byte [rdi+55]          ; index and loop are logical offsets
    movzx edx,byte [rdi+19]
    cmp eax,12
    jb .bad
    cmp eax,ecx
    ja .bad
    cmp edx,12
    jb .bad
    cmp edx,ecx
    ja .bad
    mov r8,[rdi]
    test r8,r8
    jz .bad
    lea r9d,[rax-12]
    cmp byte [rdi+29],0
    cmove r9d,eax                    ; v0 stores its first entry at byte 0
    cmp r9,[rdi+8]
    jae .bad
    movzx r9d,byte [r8+r9]
    movzx r8d,byte [rdi+22]
    cmp ecx,12                       ; singleton tables never accumulate
    je .assign
    test r8b,64
    jz .assign
    add r9b,[rdi+56]
.assign:
    mov [rdi+56],r9b
    lea r9d,[rax+1]
    cmp eax,ecx
    cmove r9d,edx
    mov [rdi+55],r9b
    and r8d,63                       ; first tick already consumed
    mov [rdi+57],r8b
.effects:
    xor eax,eax
    cmp byte [rdi+66],0
    je .done
    cmp byte [rdi+58],0
    je .shift
    dec byte [rdi+58]
    jnz .done
.shift:
    mov dl,[rdi+28]
    add [rdi+52],dl
    movzx ecx,byte [rdi+27]
    test ecx,ecx
    jz .done
    cmp ecx,3
    ja .bad
    lea r8,[.waves]
    movzx edx,byte [rdi+59]
    movzx r9d,byte [r8+rcx]          ; period
    cmp edx,r9d
    jae .bad
    movzx ecx,byte [r8+rcx+3]        ; start of the selected wave
    add rcx,r8
    movsx eax,byte [rcx+rdx]
    inc edx
    xor ecx,ecx
    cmp edx,r9d
    cmove edx,ecx
    mov [rdi+59],dl
.done:
    ret
.bad:
    mov eax,3
    ret

section .rodata
.waves:
    db 0,4,6,10
    db .one-.waves,.two-.waves,.three-.waves
.one:   db 1,0,-1,0
.two:   db 1,1,0,-1,-1,0
.three: db 1,2,2,1,0,-1,-2,-2,-1,0
section .text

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
