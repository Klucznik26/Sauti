; Independent transactional pattern row parser, NASM x86-64 / SysV.
; rdi: 11-byte voice, rsi: pattern or NULL, rdx: available bytes,
; rcx: {row,timer,tempo}, r8b: rows, r9: flag byte. eax: MptResult.
; All caller state is staged on the stack. No callee-saved registers touched.
default rel
global sauti_mpt_pattern
section .text
sauti_mpt_pattern:
    test rsi,rsi
    jz .absent
    sub rsp,24
    mov r10,[rdi]
    mov [rsp],r10
    mov r10w,[rdi+8]
    mov [rsp+8],r10w
    mov r10b,[rdi+10]
    mov [rsp+10],r10b
    mov r10w,[rcx]
    mov [rsp+12],r10w
    mov r10b,[rcx+2]
    mov [rsp+14],r10b
    mov r10b,[r9]
    mov [rsp+15],r10b
    mov byte [rsp+6],0
    mov r10d,256
.next:
    movzx eax,byte [rsp+9]
    cmp rax,rdx
    jae .bad
    movzx r11d,byte [rsi+rax]
    inc byte [rsp+9]             ; byte cursor wraps, including last token
    cmp r11b,254
    je .no_note
    cmp r11b,224
    jae .break
    cmp r11b,208
    jae .tempo
    cmp r11b,192
    jae .volume
    cmp r11b,128
    jae .spacing
    cmp r11b,64
    jae .instrument
    mov [rsp+4],r11b
    add r11b,[rsp+1]
    mov [rsp+5],r11b
    or byte [rsp+15],1
    jmp .commit
.no_note:
    or byte [rsp+15],64
    jmp .commit
.break:
    mov [rsp+12],r8b
    or byte [rsp+15],32
    jmp .continue
.tempo:
    and r11b,15
    mov [rsp+13],r11b
    mov [rsp+14],r11b
    or byte [rsp+15],16
    jmp .continue
.volume:
    and r11b,15
    xor r11b,15
    mov [rsp+6],r11b
    or byte [rsp+15],4
    jmp .continue
.spacing:
    and r11b,63
    mov [rsp+7],r11b
    or byte [rsp+15],8
    jmp .continue
.instrument:
    and r11b,31
    mov [rsp+3],r11b
    mov byte [rsp+10],1
    mov byte [rsp+6],0
    or byte [rsp+15],2
.continue:
    dec r10d
    jnz .next
    mov eax,3                   ; unterminated chain: LIMIT
    jmp .return
.bad:
    mov eax,1                   ; byte outside module: BAD_FORMAT
    jmp .return
.commit:
    mov r10,[rsp]
    mov [rdi],r10
    mov r10w,[rsp+8]
    mov [rdi+8],r10w
    mov r10b,[rsp+10]
    mov [rdi+10],r10b
    mov r10w,[rsp+12]
    mov [rcx],r10w
    mov r10b,[rsp+14]
    mov [rcx+2],r10b
    mov r10b,[rsp+15]
    mov [r9],r10b
    xor eax,eax
.return:
    add rsp,24
    ret
.absent:
    xor eax,eax
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
