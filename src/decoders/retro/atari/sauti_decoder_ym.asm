; Experimental YM2149 square tone + 17-bit noise, x86-64 SysV NASM.
; Experimental tone/noise/envelope: not cycle-accurate.
default rel
global sauti_ym_tone_step_asm
global sauti_ym_noise_step_asm
section .rodata
; Original nominal DAC: round(65535 * 2^((level-31)/4)), level 0 = 0.
; Yamaha nominal logarithmic characteristic, independently described in
; https://d4.princess.ne.jp/msx/psg/ . Not a measured three-channel mixer.
ym_dac: dw 0,362,431,512,609,724,861,1024
        dw 1218,1448,1722,2048,2435,2896,3444,4096
        dw 4871,5793,6889,8192,9742,11585,13777,16384
        dw 19484,23170,27554,32768,38967,46340,55108,65535
%ifdef SAUTI_YM_REFERENCE_DAC
; Experimental ST-Sound volume curve (16 entries expanded to 32).
; For diagnostics only: ST-Sound filtering/DC removal is NOT reproduced.
ref_dac: dw 62,62,161,161,265,265,377,377
         dw 580,580,774,774,1155,1155,1575,1575
         dw 2260,2260,3088,3088,4570,4570,6233,6233
         dw 9330,9330,13187,13187,21220,21220,32767,32767
ref_gain: dd 0x372aac00 ; approx 1/(3*32767), diagnostic scale
%else
gain: dd 0x36aaab55 ; 1/(3*65535)
%endif
; Original normalized conductance Q16, derived from a nominal
; 900 ohm full-level output into a 1k load. Not a calibrated chip.
align 4
node_g:
        dd 0,191,227,271,322,383,456,543
        dd 647,771,919,1096,1307,1561,1864,2229
        dd 2668,3197,3838,4615,5563,6723,8153,9930
        dd 12157,14983,18624,23406,29851,38848,52034,72818

align 8
node_scale: dq 0.00001525902189669642 ; 1/65535
dc_alpha: dq 0.001953125 ; 1/512, nominal DC coupling at 44.1 kHz
section .text

; double fir_dot(const double *coeff, const float *samples, size_t count)
; SSE2 multiplies two taps at once, but accumulates in original scalar
; order to preserve exact rounding. Unaligned loads, no overread/tail.
global sauti_ym_fir_dot_asm
sauti_ym_fir_dot_asm:
    xorpd xmm0,xmm0
    cmp rdx,2
    jb .tail
.pair:
    movq xmm1,[rsi]
    cvtps2pd xmm1,xmm1
    movupd xmm2,[rdi]
    mulpd xmm1,xmm2
    addsd xmm0,xmm1
    unpckhpd xmm1,xmm1
    addsd xmm0,xmm1
    add rsi,8
    add rdi,16
    sub rdx,2
    cmp rdx,2
    jae .pair
.tail:
    test rdx,rdx
    jz .done
    cvtss2sd xmm1,[rsi]
    mulsd xmm1,[rdi]
    addsd xmm0,xmm1
.done:
    ret

; float dc_block(double *baseline, uint32_t node)
; x=node/65535; y=x-baseline; baseline+=y/512.
; For x in [0,1] and initial baseline 0, y stays in [-1,1].
; Original one-pole coupling model, not measured ST board response.
global sauti_ym_dc_block_asm
sauti_ym_dc_block_asm:
    and esi,65535
    cvtsi2sd xmm0,esi
    mulsd xmm0,[rel node_scale]
    movsd xmm1,[rdi]
    subsd xmm0,xmm1
    movapd xmm2,xmm0
    mulsd xmm2,[rel dc_alpha]
    addsd xmm1,xmm2
    movsd [rdi],xmm1
    cvtsd2ss xmm0,xmm0
    ret

; uint32_t mix_levels(a,b,c) -> normalized unipolar node voltage Q16.
; Gsum / (1 + Gsum), scaled so three full levels produce 65535.
; All arguments masked to 5 bits. Integer division truncates.
global sauti_ym_mix_levels_asm
sauti_ym_mix_levels_asm:
    and edi,31
    and esi,31
    and edx,31
    lea r8,[rel node_g]
    mov eax,[r8+rdi*4]
    add eax,[r8+rsi*4]
    add eax,[r8+rdx*4]
    lea ecx,[rax+65536]
    mov r8d,218454
    imul rcx,r8
    mov r8,18611284650
    mul r8
    div rcx
    ret

; uint32_t mix_node(regs, tone_states, noise_bit, envelope_level)
; The gate selects either DAC level zero or the programmed amplitude.
; Unlike the bipolar diagnostic mixer, a closed gate is level zero.
global sauti_ym_mix_node_asm
sauti_ym_mix_node_asm:
    mov r10d,edx
    and ecx,31
    xor r8d,r8d
    xor r9d,r9d
.gate:
    movzx eax,byte [rdi+7]
    bt eax,r8d
    jc .noise
    test dword [rsi+r8*4],0x80000000
    jnz .zero
.noise:
    lea edx,[r8+3]
    bt eax,edx
    jc .volume
    test r10d,r10d
    jz .zero
.volume:
    movzx eax,byte [rdi+r8+8]
    test eax,16
    jnz .envelope
    and eax,15
    jz .pack
    lea eax,[rax*2+1]
    jmp .pack
.envelope:
    mov eax,ecx
    jmp .pack
.zero:
    xor eax,eax
.pack:
    ; Pack 3 x 5-bit levels, channel C at low end.
    shl r9d,5
    or r9d,eax
    inc r8d
    cmp r8d,3
    jb .gate
    mov edx,r9d
    mov esi,r9d
    shr esi,5
    mov edi,r9d
    shr edi,10
    jmp sauti_ym_mix_levels_asm

; uint32_t noise_step(uint32_t *phase_q16, uint32_t *lfsr,
;                     uint32_t step_q16, uint32_t period)
; 17-bit maximal-length LFSR. Right-shift representation:
; feedback parity of stages 0 and 3, output stage 0.
; Model supported by published AY/YM hardware observations:
; https://cpcwiki.eu/index.php/AY-3-8912 (Noise Generator).
; Seed 1, period zero treated as 1. No separate inversion latch.
sauti_ym_noise_step_asm:
    test ecx,ecx
    jnz .noise_period
    mov ecx,1
.noise_period:
    shl rcx,16
    mov eax,[rdi]
    add rax,rdx
    mov r8d,[rsi]
    and r8d,0x1ffff
    jnz .noise_loop
    mov r8d,1
.noise_loop:
    cmp rax,rcx
    jb .noise_done
    sub rax,rcx
    mov r9d,r8d
    shr r9d,3
    xor r9d,r8d
    and r9d,1
    shr r8d,1
    shl r9d,16
    or r8d,r9d
    jmp .noise_loop
.noise_done:
    mov [rdi],eax
    mov [rsi],r8d
    mov eax,r8d
    and eax,1
    ret

; void tone_counter(regs, states[3], ticks)
; Each packed state holds count in bits 0..11 and low-output flag in bit 31.
; One update per eight master cycles. Period writes leave count unchanged.
; Expire at the next tick reaching/exceeding the period, reset to zero.
; Hardware observations: https://clarets.org/steve/projects/2021_ym2149_sync_square.html
global sauti_ym_tone_counter_asm
sauti_ym_tone_counter_asm:
    test edx,edx
    jz .done
    mov r11d,edx
    xor r8d,r8d
.channel:
    movzx r9d,word [rdi+r8*2]
    and r9d,4095
    jnz .period
    mov r9d,1
.period:
    mov r10d,[rsi+r8*4]
    mov eax,r10d
    and eax,4095
    and r10d,0x80000000
    ; Ticks until the first expiration. A shortened period can already
    ; be below count; in that case expire on exactly the next tick.
    mov ecx,r9d
    sub ecx,eax
    jg .distance
    mov ecx,1
.distance:
    cmp r11d,ecx
    jb .no_edge
    mov eax,r11d
    sub eax,ecx
    xor edx,edx
    div r9d
    ; First expiration plus quotient further edges.
    inc eax
    and eax,1
    shl eax,31
    xor r10d,eax
    mov eax,edx
    jmp .store
.no_edge:
    add eax,r11d
.store:
    or eax,r10d
    mov [rsi+r8*4],eax
    inc r8d
    cmp r8d,3
    jb .channel
.done:
    ret

; void tone_step(regs, phase3, master_clock_div8_q16, out, noise_bit)
; Each channel's output gate = (tone_disabled || tone_on) &&
;                               (noise_disabled || noise_bit).
; Preserve original provisional bipolar output normalization.
sauti_ym_tone_step_asm:
    push r12
    push r13
    mov r13d,r9d
    mov r12d,r8d
    mov r11d,edx
    xor r8d,r8d
    xorps xmm1,xmm1
.ch:
    movzx eax,byte [rdi+r8*2]
    movzx r9d,byte [rdi+r8*2+1]
    and r9d,15
    shl r9d,8
    or eax,r9d
    test eax,eax
    jnz .have_period
    mov eax,1
.have_period:
    ; A zero step uses only the sign bit of the hardware counter state.
    test r11d,r11d
    jz .mix_only
    ; Legacy diagnostic: 32-bit free-running phase, with a period-dependent
    ; increment. Unlike period-modulo counters, register writes do not
    ; reinterpret or reset the accumulated phase.
    mov r10d,eax
    mov eax,r11d
    shl rax,15
    xor edx,edx
    div r10
    mov r10d,eax               ; increment per sample
    mov eax,[rsi+r8*4]        ; phase BEFORE increment
    add dword [rsi+r8*4],r10d
    jmp .volume
.mix_only:
    mov eax,[rsi+r8*4]
.volume:
    movzx r9d,byte [rdi+r8+8]
    test r9d,16
    jz .fixed_volume
    mov r9d,r13d
    and r9d,31
    jmp .volume_ready
.fixed_volume:
    and r9d,15
    test r9d,r9d
    jz .next
    lea r9d,[r9*2+1]
.volume_ready:
%ifdef SAUTI_YM_REFERENCE_DAC
    lea rdx,[rel ref_dac]
    movzx r9d,word [rdx+r9*2]
    cvtsi2ss xmm0,r9d
    mulss xmm0,[rel ref_gain]
%else
    lea rdx,[rel ym_dac]
    movzx r9d,word [rdx+r9*2]
    test r9d,r9d
    jz .next
    cvtsi2ss xmm0,r9d
    mulss xmm0,[rel gain]
%endif
    movzx edx,byte [rdi+7]
    bt edx,r8d
    jc .tone_ok
    test eax,0x80000000
    jnz .negative
.tone_ok:
    lea r9d,[r8+3]
    bt edx,r9d
    jc .positive
    test r12d,r12d
    jz .negative
.positive:
    addss xmm1,xmm0
    jmp .next
.negative:
    subss xmm1,xmm0
.next:
    inc r8d
    cmp r8d,3
    jne .ch
    movss [rcx],xmm1
    pop r13
    pop r12
    ret

; YM2149 32-level envelope (YM, not 16-level AY).
; struct Env { uint32_t phase, index, attack, alternate, hold, holding; }
; void env_init(Env *state, uint32_t shape)
global sauti_ym_env_init_asm
sauti_ym_env_init_asm:
    mov dword [rdi],0
    mov dword [rdi+4],31
    mov eax,esi
    and eax,15
    mov ecx,eax
    shr ecx,2
    and ecx,1
    neg ecx
    and ecx,31
    mov [rdi+8],ecx
    test eax,8
    jnz .cont
    mov eax,[rdi+8]
    shr eax,4
    and eax,1
    mov [rdi+12],eax
    mov dword [rdi+16],1
    jmp .finish
.cont:
    mov ecx,eax
    shr ecx,1
    and ecx,1
    mov [rdi+12],ecx
    and eax,1
    mov [rdi+16],eax
.finish:
    mov dword [rdi+20],0
    ret

; uint32_t env_counter(Env *state, uint32_t ticks, uint32_t period)
; Production clock: whole YM master/8 ticks, ticks <= 65535.
; State.phase stores elapsed integer ticks (not Q16). R13 clears it.
; A shortened period expires on the next tick, without retroactive
; catch-up edges. Reuse the existing shape stepper for elapsed edges.
global sauti_ym_env_counter_asm
sauti_ym_env_counter_asm:
    test esi,esi
    jz .level
    test edx,edx
    jnz .period
    mov edx,1
.period:
    mov r8d,[rdi]
    mov ecx,edx
    sub ecx,r8d
    jg .distance
    mov ecx,1
.distance:
    cmp esi,ecx
    jb .no_edge
    mov eax,esi
    sub eax,ecx
    mov ecx,edx
    xor edx,edx
    div ecx
    inc eax
    ; Preserve elapsed count and state across the shape call.
    push rdi
    sub rsp,16
    mov [rsp],edx
    mov dword [rdi],0
    mov esi,eax
    shl esi,16
    mov edx,1
    call sauti_ym_env_step_asm
    mov edx,[rsp]
    add rsp,16
    pop rdi
    mov [rdi],edx
    ret
.no_edge:
    add [rdi],esi
.level:
    mov eax,[rdi+4]
    xor eax,[rdi+8]
    ret

; uint32_t env_step(Env *state, uint32_t step_q16, uint32_t period)
; Each decrement tick is (period * 65536), 32 steps/cycle.
global sauti_ym_env_step_asm
sauti_ym_env_step_asm:
    test edx,edx
    jnz .period
    mov edx,1
.period:
    mov rcx,rdx
    shl rcx,16
%ifdef SAUTI_YM_ENV_SAMPLE_BEFORE_TICK
    ; A/B only: return the level sampled before updating state.
    ; Do not alter the production step path or accumulated phase.
    mov r9d,[rdi+4]
    xor r9d,[rdi+8]
%endif
    mov eax,[rdi]
    add rax,rsi
.tick:
    cmp rax,rcx
    jb .save
    sub rax,rcx
    cmp dword [rdi+20],0
    jne .tick
    mov r8d,[rdi+4]
    test r8d,r8d
    jnz .decrement
    cmp dword [rdi+16],0
    je .repeat
    mov dword [rdi+20],1
    cmp dword [rdi+12],0
    je .held
    xor dword [rdi+8],31
.held:
    mov dword [rdi+4],0
    jmp .tick
.repeat:
    cmp dword [rdi+12],0
    je .noalternate
    xor dword [rdi+8],31
.noalternate:
    mov dword [rdi+4],31
    jmp .tick
.decrement:
    dec dword [rdi+4]
    jmp .tick
.save:
    mov [rdi],eax
%ifdef SAUTI_YM_ENV_SAMPLE_BEFORE_TICK
    mov eax,r9d
%else
    mov edx,[rdi+4]
    xor edx,[rdi+8]
    mov eax,edx
%endif
    ret

; Convert one embedded YM digi-drum sample to a normalized mono contribution.
; float sample(const uint8_t *byte, uint32_t attributes)
; attr bit 2: unsigned ST 4-bit (0..15); bit 1: signed 8-bit.
; A single drum occupies one of the three YM voices.
section .rodata
drum_gain8: dd 0.002604166666666667
drum_gain4: dd 0.041666666666666664
section .text
global sauti_ym_drum_sample_asm
sauti_ym_drum_sample_asm:
    movzx eax, byte [rdi]
    test esi,4
    jz .eight
    and eax,15
    lea eax,[rax*2-15]
    cvtsi2ss xmm0,eax
    mulss xmm0,[rel drum_gain4]
    ret
.eight:
    test esi,2
    jz .unsigned
    movsx eax,byte [rdi]
    jmp .scaled
.unsigned:
    sub eax,128
.scaled:
    cvtsi2ss xmm0,eax
    mulss xmm0,[rel drum_gain8]
    ret
