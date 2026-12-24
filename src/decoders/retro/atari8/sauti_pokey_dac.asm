; SysV x86-64: edi = four little-endian AUDC bytes, esi = post-filter gates.
; Returns weighted DAC sum 0..412. No structure offsets or mutable storage.
default rel
global sauti_pokey_dac_weight
section .text
sauti_pokey_dac_weight:
    lea r8,[weights]
    xor edx,edx
    mov ecx,4
.channel:
    test dil,16
    jnz .active
    test sil,1
    jz .next
.active:
    mov eax,edi
    and eax,15
    movzx eax,byte [r8+rax]
    add edx,eax
.next:
    shr edi,8
    shr esi,1
    dec ecx
    jnz .channel
    mov eax,edx
    ret
align 16
global sauti_pokey_source_clock_step
sauti_pokey_source_clock_step:
    test esi, esi
    setnz sil
    movzx esi, sil
    mov ecx, edi
    and ecx, 31
    mov edx, edi
    shr edx, 5
    and edx, 127
    xor r8d, r8d
    cmp ecx, 2
    sete r8b
    xor r9d, r9d
    cmp edx, 73
    sete r9b
    mov eax, ecx
    shr eax, 2
    mov r10d, ecx
    shr r10d, 4
    xor eax, r10d
    and eax, 1
    or eax, r8d
    or eax, esi
    shl ecx, 1
    and ecx, 30
    or ecx, eax
    mov eax, edx
    shr eax, 5
    mov r10d, edx
    shr r10d, 6
    xor eax, r10d
    and eax, 1
    xor eax, 1
    or eax, r9d
    xor esi, 1
    and eax, esi
    shl edx, 1
    and edx, 126
    or edx, eax
    shl edx, 5
    mov eax, edi
    and eax, 0x3000
    shl eax, 4
    or eax, ecx
    or eax, edx
    shl r8d, 12
    or eax, r8d
    shl r9d, 13
    or eax, r9d
    ret

align 16
global sauti_pokey_receive_idle_step
sauti_pokey_receive_idle_step:
    mov edx, esi
    shr edx, 1
    and edx, 1
    neg edx                         ; asynchronous-enable mask
    mov ecx, edi
    shr ecx, 8                      ; old request
    mov eax, edi
    shr eax, 7                      ; last sample-history stage
    or ecx, eax
    and ecx, 1
    and ecx, edx                    ; request at first phase / next hold
    mov r11d, edi
    shr r11d, 6                     ; penultimate sample-history stage
    or r11d, ecx
    and r11d, 1
    and r11d, edx                   ; request after second phase
    mov r9d, edi
    xor r9d, esi
    and r9d, 1
    or r9d, ecx
    mov edx, esi
    shr edx, 2
    and edx, 1
    neg edx
    and r9d, edx                    ; divide-by-two receive clock
    mov r10d, 1
    test esi, 4
    cmovnz r10d, r9d                ; external idle-high or internal clock
    mov edx, r10d
    xor edx, 1
    mov eax, edi
    shr eax, 1
    and eax, edx
    and eax, 1
    shl eax, 2                      ; new falling-edge history mark
    mov r8d, edi
    and r8d, 0x7c
    shl r8d, 1
    or eax, r8d
    or eax, r9d
    shl r10d, 1
    or eax, r10d
    shl r11d, 8
    or eax, r11d
    shl ecx, 9
    or eax, ecx
    ret

section .rodata
weights: db 0,6,13,19,28,34,41,47,56,62,69,75,84,90,97,103
; float sauti_pcm_fir(const float samples[256], const float coefficients[256])
; Order of additions as in atari8_pcm_fir_kernel.h.
section .text
align 16
global sauti_pcm_fir
sauti_pcm_fir:
    xorps xmm0,xmm0
    xorps xmm1,xmm1
    xorps xmm2,xmm2
    xorps xmm3,xmm3
    xor eax,eax
.block:
%assign lane 0
%rep 4
    movups xmm4,[rdi+rax+16*lane]
    movups xmm5,[rsi+rax+16*lane]
    mulps xmm4,xmm5
    addps xmm%+lane,xmm4
%assign lane lane+1
%endrep
    add eax,64
    cmp eax,1024
    jb .block
    addps xmm0,xmm1
    addps xmm2,xmm3
    addps xmm0,xmm2
    movhlps xmm1,xmm0                   ; lanes 2, 3
    addps xmm0,xmm1
    movaps xmm1,xmm0
    shufps xmm1,xmm1,1
    addss xmm0,xmm1
    ret
; uint32_t sauti_pokey_quiet(Atari8Pokey *p, uint32_t cycles)
; Clocks without timer, filter, reset or receiver work; the rules are in
; atari8_pokey_quiet_kernel.h. That header checks these offsets when the C
; side is compiled.
%define P_audf                       0
%define P_audctl                     8
%define P_skctl                      9
%define P_initial_poly_delay         10
%define P_init_pending_pulse         13
%define P_mux_active                 15
%define P_mux_block                  16
%define P_same_clock_join            22
%define P_counter                    32
%define P_slow_high_delay            48
%define P_slow_filter_capture        52
%define P_slow_pair_event            60
%define P_fast_borrow                64
%define P_deferred_join_event        80
%define P_unjoin_delayed_high        116
%define P_borrow_skip_slow           124
%define P_previous_audf              140
%define P_stimer_delay               153
%define P_stimer_irq_reset           154
%define P_experimental_slow_irq      172
%define P_irq_hold                   183
%define P_filter_latch               188
%define P_filter_delay               192
%define P_filter_unjoin_arm          194
%define P_filter_fast_join_pending   196
%define P_filter_enabled_history     197
%define P_filter_timing_history      200
%define P_filter_early               208
%define P_phase28                    216
%define P_phase114                   220
%define P_pot_count                  225
%define P_poly                       228
%define P_poly_shared                236
%define P_poly_select_delay          240
%define P_poly_feedback_delay        241
%define P_noise_history              242
%define P_slow_join_origin_delay     251
%define P_idle_receive_state         256
%define P_receive_timer4_pulse       258
%define P_receive_wave_tail          259
%define P_source_clock_state         266
%define P_source_clock_queue         268
%define P_source_clock_active        270
%define P_clock_undo_valid           562
section .rodata
align 16
; Lanes with a 1.79 MHz timer, by AUDCTL bits 3..6 (join 3+4, join 1+2,
; fast 3, fast 1). A high channel is fast only when joined.
quiet_fast:
%assign i 0
%rep 16
    dd -((i>>3)&1), -(((i>>3)&(i>>1))&1), -((i>>2)&1), -(((i>>2)&i)&1)
%assign i i+1
%endrep
quiet_five: times 4 dd 5
; Least count a slow timer must exceed: no tick, tick, filters enabled.
quiet_slow: times 4 dd 0x80000000
            times 4 dd 1
            times 4 dd 2
            times 4 dd 2
section .text
align 16
global sauti_pokey_quiet
sauti_pokey_quiet:
    test esi,esi
    jz .none
    ; Pending pipelines
    mov eax,[rdi+P_mux_block]
    or eax,[rdi+P_slow_high_delay]
    or eax,[rdi+P_slow_filter_capture]
    or eax,[rdi+P_slow_pair_event]
    or eax,[rdi+P_fast_borrow]
    or eax,[rdi+P_deferred_join_event]
    or eax,[rdi+P_unjoin_delayed_high]
    movzx ecx,word [rdi+P_stimer_delay]         ; and stimer_irq_reset
    or eax,ecx
    movzx ecx,word [rdi+P_filter_delay]
    or eax,ecx
    movzx ecx,word [rdi+P_receive_wave_tail]
    or eax,ecx
    movzx ecx,word [rdi+P_slow_join_origin_delay]
    or eax,ecx
    or al,[rdi+P_initial_poly_delay]
    or al,[rdi+P_init_pending_pulse]
    or al,[rdi+P_mux_active]
    or al,[rdi+P_experimental_slow_irq]
    or al,[rdi+P_filter_unjoin_arm]
    or al,[rdi+P_filter_fast_join_pending]
    movzx ecx,word [rdi+P_idle_receive_state]
    xor ecx,2
    or eax,ecx
    jnz .none
    movzx edx,byte [rdi+P_skctl]
    test dl,0x30
    jnz .none
    test dl,3
    jz .none
    movzx ecx,byte [rdi+P_audctl]
    ; A disabled filter must already hold its latch high.
    test cl,4
    jnz .latch1
    cmp byte [rdi+P_filter_latch],0
    je .none
.latch1:
    test cl,2
    jnz .setup
    cmp byte [rdi+P_filter_latch+1],0
    je .none
.setup:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp,40                  ; [rsp] least without tick, [rsp+16] with tick
    ; [rsp+32] cycles asked, [rsp+36] AUDCTL
    mov [rsp+32],esi
    mov [rsp+36],ecx
    lea r8,[rel quiet_fast]
    mov eax,ecx
    shr eax,3
    and eax,15
    shl eax,4
    movdqa xmm1,[r8+rax]        ; fast lanes
    movdqa xmm4,xmm1
    pand xmm4,[rel quiet_five]
    xor eax,eax
    test cl,6
    setnz al
    shl eax,5
    lea r8,[rel quiet_slow]
    movdqa xmm2,xmm1
    pandn xmm2,[r8+rax]
    por xmm2,xmm4
    movdqa [rsp],xmm2
    movdqa xmm3,xmm1
    pandn xmm3,[r8+rax+16]
    por xmm3,xmm4
    movdqa [rsp+16],xmm3
    movdqu xmm0,[rdi+P_counter]
    mov r8d,[rdi+P_poly]
    mov r9d,[rdi+P_poly+4]
    mov r10d,[rdi+P_poly_shared]
    movzx ebx,byte [rdi+P_noise_history]
    movzx ebp,byte [rdi+P_noise_history+1]
    movzx r12d,byte [rdi+P_noise_history+2]
    mov r13d,[rdi+P_phase28]
    mov r14d,[rdi+P_phase114]
    movzx r15d,byte [rdi+P_poly_select_delay]
    movzx r11d,byte [rdi+P_poly_feedback_delay]
align 16
.clock:
    ; edx bit 0: 64 kHz edge on this clock, bit 1: 15 kHz edge
    xor edx,edx
    cmp byte [rdi+P_source_clock_active],0
    jne .chain_edges
    xor eax,eax
    cmp r13d,27
    sete dl
    cmp r14d,113
    sete al
    lea edx,[rdx+2*rax]
    jmp .edges
.chain_edges:
    movzx edx,byte [rdi+P_source_clock_queue]
    shr edx,3
    and edx,1
    movzx eax,byte [rdi+P_source_clock_queue+1]
    shr eax,2
    and eax,2
    or edx,eax
.edges:
    mov ecx,[rsp+36]
    and ecx,1
    bt edx,ecx
    jc .slow_tick
    movdqa xmm4,xmm0
    pcmpgtd xmm4,[rsp]
    pmovmskb eax,xmm4
    cmp eax,0xffff
    jne .finish
    paddd xmm0,xmm1             ; only the fast lanes count
    jmp .count_done
.slow_tick:
    cmp dword [rdi+P_borrow_skip_slow],0
    jne .finish
    movdqa xmm4,xmm0
    pcmpgtd xmm4,[rsp+16]
    pmovmskb eax,xmm4
    cmp eax,0xffff
    jne .finish
    pcmpeqd xmm4,xmm4
    paddd xmm0,xmm4
.count_done:
    ; 4-bit generator and its channel delays
    mov eax,r8d
    shr eax,1
    mov ecx,eax
    xor ecx,r8d
    and ecx,1
    shl ecx,3
    or eax,ecx
    mov r8d,eax
    not eax
    and eax,1
    lea ebx,[rax+2*rbx]
    and ebx,15
    ; 5-bit generator
    mov eax,r9d
    shr eax,2
    xor eax,r9d
    and eax,1
    shl eax,4
    shr r9d,1
    or r9d,eax
    mov eax,r9d
    not eax
    and eax,1
    lea ebp,[rax+2*rbp]
    and ebp,31
    ; Shared 9/17-bit generator
    mov eax,r10d
    shr eax,9
    and eax,1
    lea r12d,[rax+2*r12]
    and r12d,15
    mov eax,r10d
    shr eax,5
    xor eax,r10d
    shr eax,8
    not eax
    and eax,1                   ; feedback
    mov ecx,eax
    and ecx,r11d
    test r15d,r15d
    jnz .long_done
    mov ecx,r10d
    and ecx,1
.long_done:
    shr r10d,1
    and r10d,0xff7f
    shl ecx,16
    or r10d,ecx
    shl eax,7
    or r10d,eax
    mov r11d,r15d
    mov r15d,[rsp+36]
    shr r15d,7
    ; Dividers
    inc r13d
    inc r14d
    cmp byte [rdi+P_source_clock_active],0
    jne .chains
    xor eax,eax
    cmp r13d,28
    cmove r13d,eax
    cmp r14d,114
    cmove r14d,eax
.pot:
    cmp byte [rdi+P_pot_count],228
    jb .scan
.next:
    dec esi
    jnz .clock
.finish:
    mov eax,[rsp+32]
    sub eax,esi
    jz .leave
    movdqu [rdi+P_counter],xmm0
    mov [rdi+P_poly],r8d
    mov [rdi+P_poly+4],r9d
    mov [rdi+P_poly_shared],r10d
    mov [rdi+P_noise_history],bl
    mov [rdi+P_noise_history+1],bpl
    mov [rdi+P_noise_history+2],r12b
    mov [rdi+P_phase28],r13d
    mov [rdi+P_phase114],r14d
    mov [rdi+P_poly_select_delay],r15b
    mov [rdi+P_poly_feedback_delay],r11b
    ; Histories take the same bit on every clock done.
    mov ecx,31
    cmp eax,ecx
    cmovb ecx,eax               ; 31 shifts and the one below fill all 32
    mov r8d,[rsp+36]
    movzx edx,byte [rdi+P_skctl]
    and edx,0x88
    xor r9d,r9d
    xor r10d,r10d
    cmp edx,0x88
    je .timing_known
    mov edx,r8d
    and edx,0x28
    cmp edx,0x28
    setne r9b
    test r8b,8
    setz r10b
.timing_known:
    neg r9d                     ; all ones when the bit is set
    neg r10d
    mov edx,[rdi+P_filter_timing_history]
    call .shift_in
    mov [rdi+P_filter_timing_history],edx
    mov r9d,r10d
    mov edx,[rdi+P_filter_timing_history+4]
    call .shift_in
    mov [rdi+P_filter_timing_history+4],edx
    mov r9d,r8d
    shl r9d,29                  ; AUDCTL bit 2
    sar r9d,31
    movzx edx,byte [rdi+P_filter_enabled_history]
    call .shift_in
    mov [rdi+P_filter_enabled_history],dl
    mov r9d,r8d
    shl r9d,30                  ; AUDCTL bit 1
    sar r9d,31
    movzx edx,byte [rdi+P_filter_enabled_history+1]
    call .shift_in
    mov [rdi+P_filter_enabled_history+1],dl
    mov edx,[rdi+P_audf]
    mov [rdi+P_previous_audf],edx
    xor edx,edx
    mov [rdi+P_receive_timer4_pulse],dl
    mov [rdi+P_irq_hold],dl
    mov [rdi+P_clock_undo_valid],dl
    mov [rdi+P_same_clock_join],dl
    mov [rdi+P_filter_early],dl
.leave:
    add rsp,40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
.none:
    xor eax,eax
    ret
.scan:
    test byte [rdi+P_skctl],4
    jnz .scan_step
    test edx,2
    jz .next
.scan_step:
    inc byte [rdi+P_pot_count]
    jmp .next
.chains:
    ; Same wrap, and an edge restarts its phase.
    xor eax,eax
    cmp r13d,28
    cmove r13d,eax
    test edx,1
    cmovnz r13d,eax
    cmp r14d,114
    cmove r14d,eax
    test edx,2
    cmovnz r14d,eax
    push rdi
    push rsi
    push rdx
    push r8
    push r9
    push r10
    movzx edi,word [rdi+P_source_clock_state]
    xor esi,esi
    call sauti_pokey_source_clock_step
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rsi
    pop rdi
    mov ecx,eax
    and ecx,16383
    mov [rdi+P_source_clock_state],cx
    shr eax,16
    mov ecx,eax
    and ecx,1
    shr eax,1
    and eax,1
    push rdx
    movzx edx,byte [rdi+P_source_clock_queue]
    lea edx,[rcx+2*rdx]
    and edx,31
    mov [rdi+P_source_clock_queue],dl
    movzx edx,byte [rdi+P_source_clock_queue+1]
    lea edx,[rax+2*rdx]
    and edx,31
    mov [rdi+P_source_clock_queue+1],dl
    pop rdx
    jmp .pot
; edx: shift left by the clock count (at most 32), filling with r9d's sign.
.shift_in:
    shl edx,cl
    mov r11d,1
    shl r11d,cl
    dec r11d
    and r11d,r9d
    or edx,r11d
    cmp eax,32
    jb .shifted
    shl edx,1
    mov r11d,r9d
    and r11d,1
    or edx,r11d
.shifted:
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
