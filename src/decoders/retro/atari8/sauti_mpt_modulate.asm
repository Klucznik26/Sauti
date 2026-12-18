; Independent MPT 2.4 modulation state kernel. NASM x86-64, SysV ABI.
; rdi: nine-byte Atari8MptFrequency (layout checked by atari8_mpt_kernels.h)
; rsi: 256 module frequency bytes; dl: global call phase.
; Preserves delay/bank/mode/transpose_phase and all callee-saved registers.
default rel
global sauti_mpt_modulate
section .text
sauti_mpt_modulate:
    movzx eax,byte [rdi+7]
    lea r8,[.modes]
    movsxd rax,dword [r8+rax*4]
    add rax,r8
    jmp rax
.mode0:
    xor eax,eax
    test dl,2
    jz .add_offset
    mov al,[rdi+2]
    test dl,4
    jz .add_offset
    neg al
    jmp .add_offset
.mode1:
    mov al,[rdi+2]
    neg al
    jmp .add_offset
.mode2:
    mov al,[rdi+3]
    mov [rdi+4],al
    add [rdi],al
    jmp .advance
.mode3:
    mov al,[rdi+1]
    sub al,[rdi+3]
    jmp .pitch_advance
.mode4:
    mov al,[rdi+3]
    neg al
    mov [rdi+4],al
    add [rdi],al
    jmp .advance
.mode5:
    mov al,[rdi+1]
    add al,[rdi+3]
.pitch_advance:
    call .lookup
.advance:
    mov al,[rdi+2]
    add [rdi+3],al
    ret
.mode6:
    call .triangle
.add_offset:
    mov [rdi+4],al
    add [rdi],al
    ret
.mode7:
    call .triangle
    add al,[rdi+1]
.lookup:
    mov [rdi+1],al
    and eax,63
    or al,[rdi+6]
    mov al,[rsi+rax]
    mov [rdi],al
    ret
.triangle:
    mov al,[rdi+3]
    test byte [rdi+2],128
    jnz .down
    inc al
    jmp .check_turn
.down:
    dec al
.check_turn:
    mov [rdi+3],al
    cmp al,[rdi+2]
    jne .triangle_done
    not byte [rdi+2]
.triangle_done:
    ret
align 4
.modes:
    dd .mode0-.modes,.mode1-.modes,.mode2-.modes,.mode3-.modes
    dd .mode4-.modes,.mode5-.modes,.mode6-.modes,.mode7-.modes
section .note.GNU-stack noalloc noexec nowrite progbits

; Seven frequency actions. rdi: state, rsi: tables, dl: base pitch,
; cx: parameter:action, r8d: channel, r9b: RANDOM. al: extra AUDCTL bits.
global sauti_mpt_action
section .text
sauti_mpt_action:
    movzx r10d,cl
    dec r10d
    lea r11,[.actions]
    movsxd r10,dword [r11+r10*4]
    add r10,r11
    movzx eax,cx
    shr eax,8
    jmp r10
.action1:
    mov [rdi],al
    xor eax,eax
    ret
.action2:
    add [rdi],al
    xor eax,eax
    ret
.action3:
    add al,dl
    mov [rdi+1],al
    and eax,63
    or al,[rdi+6]
    mov al,[rsi+rax]
    jmp .action1
.action4:
    mov [rdi],al
    xor eax,eax
    test r8d,r8d
    jz .channel0
    cmp r8d,2
    jne .action_done
    mov eax,32
    ret
.channel0:
    mov eax,64
.action_done:
    ret
.action5:
    mov [rdi],al
    mov eax,128
    ret
.action6:
    mov [rdi],al
    mov eax,1
    ret
.action7:
    and al,r9b
    jmp .action1
align 4
.actions:
    dd .action1-.actions,.action2-.actions,.action3-.actions,.action4-.actions
    dd .action5-.actions,.action6-.actions,.action7-.actions

; Note initialization. dl: base pitch, cx: instrument byte33:byte32.
global sauti_mpt_note
sauti_mpt_note:
    mov eax,ecx
    and al,15
    mov [rdi+2],al
    mov eax,ecx
    shr eax,4
    and al,7
    mov [rdi+7],al
    movzx eax,cx
    shr eax,6                  ; byte33 << 2, ignoring byte32 below bit 8
    and al,252                 ; discard the two remaining byte32 bits
    mov cl,al
    and al,63
    mov [rdi+5],al
    and cl,192
    mov [rdi+6],cl
    mov byte [rdi+3],0
    mov byte [rdi+4],0
    mov byte [rdi+8],0
    mov [rdi+1],dl
    movzx eax,dl
    and al,63
    or al,cl
    mov al,[rsi+rax]
    mov [rdi],al
    ret

; Regular transpose. dl: base, cl: validated byte, r8b: call phase.
global sauti_mpt_transpose
sauti_mpt_transpose:
    movzx eax,dl
    add al,cl
    mov [rdi+1],al
    inc byte [rdi+8]
    and byte [rdi+8],3
    or al,[rdi+6]             ; original CZEST+2 skips AND 3F
    mov al,[rsi+rax]
    mov [rdi],al
    cmp byte [rdi+5],0
    je .modulate
    dec byte [rdi+5]
    ret
.modulate:
    mov dl,r8b
    jmp sauti_mpt_modulate    ; tail call, same state/tables

; Filter source state is read-only. dl: validated instrument byte 40.
global sauti_mpt_filter
sauti_mpt_filter:
    movzx eax,byte [rdi+1]
    add al,dl
    and al,63
    or al,[rdi+6]
    mov al,[rsi+rax]
    add al,[rdi+4]
    inc al                   ; SEC ADC contributes one even across wrap
    ret

; New exact affine RANDOM jump, not a waveform/IRQ shortcut. SysV:
; edi=17-bit shared chain, rsi=uint64 clocks, edx=settled mode 0/1/2.
; 18 basis columns include a constant bit. Square the linearized map on
; the stack; no generated/global writable tables or target CPU extensions.
global sauti_mpt_random_jump
sauti_mpt_random_jump:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,144
    mov rbx,rsp
    mov r12d,edi
    and r12d,0x1ffff
    or r12d,0x20000
    mov r13,rsi
    mov r14d,edx
    xor r15d,r15d
.basis:
    mov ecx,r15d
    mov edi,1
    shl edi,cl
    mov eax,edi
    shr eax,8
    mov edx,edi
    shr edx,13
    xor eax,edx
    mov edx,edi
    shr edx,17
    xor eax,edx
    and eax,1               ; feedback with the basis vector's constant
    xor edx,edx
    test r14d,r14d
    jnz .not_long
    mov edx,edi
    and edx,1
    jmp .top_ready
.not_long:
    cmp r14d,1
    jne .top_ready
    mov edx,eax
.top_ready:
    shl edx,16
    shl eax,7
    or eax,edx
    mov edx,edi
    shr edx,1
    and edx,0xff7f
    or eax,edx
    and edi,0x20000
    or eax,edi
    mov [rbx+r15*4],eax
    inc r15d
    cmp r15d,18
    jb .basis
.power:
    test r13,r13
    jz .done
    test r13b,1
    jz .shift
    mov edi,r12d
    mov rsi,rbx
    call .apply
    mov r12d,eax
.shift:
    shr r13,1
    jz .done
    xor r15d,r15d
.square:
    mov edi,[rbx+r15*4]
    mov rsi,rbx
    call .apply
    mov [rbx+r15*4+72],eax
    inc r15d
    cmp r15d,18
    jb .square
    xor ecx,ecx
.copy:
    mov eax,[rbx+rcx*4+72]
    mov [rbx+rcx*4],eax
    inc ecx
    cmp ecx,18
    jb .copy
    jmp .power
.done:
    mov eax,r12d
    and eax,0x1ffff
    add rsp,144
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.apply:
    xor eax,eax
.bits:
    test edi,edi
    jz .mapped
    bsf edx,edi
    xor eax,[rsi+rdx*4]
    lea ecx,[rdi-1]
    and edi,ecx
    jmp .bits
.mapped:
    ret
