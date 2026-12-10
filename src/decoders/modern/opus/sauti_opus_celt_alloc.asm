; CELT bit allocation and TF (RFC 6716 §4.3.3 / §4.3.4.5). Matches sauti_opus_celt.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_celt_bits2pulses_asm
global sauti_opus_celt_pulses2bits_asm
global sauti_opus_celt_compute_allocation_asm
global sauti_opus_celt_tf_decode_asm
extern sauti_opus_eband5ms
extern sauti_opus_band_allocation
extern sauti_opus_logn400
extern sauti_opus_cache_index
extern sauti_opus_cache_bits
extern sauti_opus_log2_frac
extern sauti_opus_tf_select
extern sauti_opus_range_bit_logp
extern sauti_opus_range_uint
extern sauti_opus_range_tell

section .text

; edi=i -> eax = eband5ms[i+1]-eband5ms[i]
band_width:
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rax,edi
    movsx ecx,word [r11+rax*2]
    movsx eax,word [r11+rax*2+2]
    sub eax,ecx
    ret

; edi=band  esi=LM  edx=bits -> eax
sauti_opus_celt_bits2pulses_asm:
    push rbx
    push r12
    push r13
    inc esi
    imul esi,esi,21
    add esi,edi
    lea r11,[rel sauti_opus_cache_index]
    movsxd rax,esi
    movsx eax,word [r11+rax*2]
    lea r11,[rel sauti_opus_cache_bits]
    movsxd rax,eax
    lea r12,[r11+rax]           ; cache
    xor ebx,ebx                 ; lo
    movzx r13d,byte [r12]       ; hi
    dec edx                     ; bits--
    xor ecx,ecx                 ; i
.bs:
    cmp ecx,6
    jge .bsdone
    lea eax,[ebx+r13d]
    inc eax
    sar eax,1                   ; mid
    movzx r8d,byte [r12+rax]
    cmp r8d,edx
    jl .lo
    mov r13d,eax
    jmp .nxt
.lo:
    mov ebx,eax
.nxt:
    inc ecx
    jmp .bs
.bsdone:
    test ebx,ebx
    jz .lo0
    movzx eax,byte [r12+rbx]
    jmp .cmp
.lo0:
    mov eax,-1
.cmp:
    mov ecx,edx
    sub ecx,eax                 ; bits-(lo==0?-1:cache[lo])
    movzx eax,byte [r12+r13]
    sub eax,edx                 ; cache[hi]-bits
    cmp ecx,eax
    jg .hi
    mov eax,ebx
    pop r13
    pop r12
    pop rbx
    ret
.hi:
    mov eax,r13d
    pop r13
    pop r12
    pop rbx
    ret

; edi=band  esi=LM  edx=pulses -> eax
sauti_opus_celt_pulses2bits_asm:
    inc esi
    imul esi,esi,21
    add esi,edi
    lea r11,[rel sauti_opus_cache_index]
    movsxd rax,esi
    movsx eax,word [r11+rax*2]
    lea r11,[rel sauti_opus_cache_bits]
    movsxd rax,eax
    test edx,edx
    jz .z
    movsxd rdx,edx
    add rax,rdx
    movzx eax,byte [r11+rax]
    inc eax
    ret
.z:
    xor eax,eax
    ret

; edi=start esi=end edx=isTransient rcx=tf_res r8d=LM r9=rd
sauti_opus_celt_tf_decode_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,48
    and rsp,-16
    mov [rsp],edi               ; start
    mov [rsp+4],esi             ; end
    mov [rsp+8],edx             ; isTransient
    mov r12,rcx                 ; tf_res
    mov [rsp+12],r8d            ; LM
    mov r13,r9                  ; rd
    xor r14d,r14d               ; curr
    xor r15d,r15d               ; tf_changed
    cmp edx,0
    je .lp4
    mov ebx,2                   ; logp
    jmp .gotlogp
.lp4:
    mov ebx,4
.gotlogp:
    mov eax,[r13+8]             ; rd->storage
    shl eax,3
    mov [rsp+16],eax            ; budget
    mov rdi,r13
    call sauti_opus_range_tell wrt ..plt
    mov [rsp+20],eax            ; tell
    ; tf_select_rsv = LM>0 && tell+logp+1 <= budget
    xor r8d,r8d
    cmp dword [rsp+12],0
    jle .norsv
    mov ecx,eax
    add ecx,ebx
    inc ecx
    cmp ecx,[rsp+16]
    ja .norsv
    mov r8d,1
.norsv:
    mov [rsp+24],r8d            ; tf_select_rsv
    sub [rsp+16],r8d            ; budget -= rsv
    mov r9d,[rsp]               ; i=start
.i:
    cmp r9d,[rsp+4]
    jge .idone
    mov eax,[rsp+20]
    add eax,ebx
    cmp eax,[rsp+16]
    ja .store
    mov [rsp+28],r9d
    mov rdi,r13
    mov esi,ebx
    call sauti_opus_range_bit_logp wrt ..plt
    xor r14d,eax
    mov rdi,r13
    call sauti_opus_range_tell wrt ..plt
    mov [rsp+20],eax
    or r15d,r14d
    mov r9d,[rsp+28]
.store:
    mov [r12+r9*4],r14d
    cmp dword [rsp+8],0
    je .l5
    mov ebx,4
    jmp .inext
.l5:
    mov ebx,5
.inext:
    inc r9d
    jmp .i
.idone:
    xor ebx,ebx                 ; tf_select=0
    cmp dword [rsp+24],0
    je .doapply
    lea r11,[rel sauti_opus_tf_select]
    mov eax,[rsp+12]
    shl eax,3
    mov ecx,[rsp+8]
    shl ecx,2
    add eax,ecx                 ; LM*8+4*isTransient
    movsxd rdx,eax
    add rdx,r15
    movsx r8d,byte [r11+rdx]
    movsx r9d,byte [r11+rdx+2]
    cmp r8d,r9d
    je .doapply
    mov rdi,r13
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov ebx,eax
.doapply:
    mov r9d,[rsp]               ; i
.appi:
    cmp r9d,[rsp+4]
    jge .leave
    lea r11,[rel sauti_opus_tf_select]
    mov eax,[rsp+12]
    shl eax,3
    mov ecx,[rsp+8]
    shl ecx,2
    add eax,ecx
    lea eax,[eax+ebx*2]         ; +2*tf_select
    add eax,[r12+r9*4]          ; +tf_res[i]
    movsxd rax,eax
    movsx eax,byte [r11+rax]
    mov [r12+r9*4],eax
    inc r9d
    jmp .appi
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; edi=start esi=end rdx=offsets rcx=cap r8d=alloc_trim r9=intensity
; [rbp+16]=dual_stereo  [rbp+24]=total  [rbp+32]=balance_out
; [rbp+40]=pulses  [rbp+48]=ebits  [rbp+56]=fine_priority
; [rbp+64]=C  [rbp+72]=LM  [rbp+80]=rd
sauti_opus_celt_compute_allocation_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,640
    and rsp,-16

    mov [rsp+384],edi           ; start
    mov [rsp+388],esi           ; end
    mov [rsp+488],rdx           ; offsets
    mov [rsp+496],rcx           ; cap
    mov [rsp+392],r8d           ; alloc_trim
    mov [rsp+504],r9            ; intensity*
    mov rax,[rbp+16]
    mov [rsp+512],rax           ; dual_stereo*
    mov eax,[rbp+24]
    mov [rsp+412],eax           ; total
    mov rax,[rbp+32]
    mov [rsp+520],rax           ; balance_out
    mov rax,[rbp+40]
    mov [rsp+528],rax           ; pulses
    mov rax,[rbp+48]
    mov [rsp+536],rax           ; ebits
    mov rax,[rbp+56]
    mov [rsp+544],rax           ; fine_priority
    mov eax,[rbp+64]
    mov [rsp+476],eax           ; C
    mov eax,[rbp+72]
    mov [rsp+480],eax           ; LM
    mov rax,[rbp+80]
    mov [rsp+552],rax           ; rd

    cmp dword [rsp+412],0
    jge .totok
    mov dword [rsp+412],0
.totok:
    ; skip_rsv = total>=8 ? 8 : 0
    xor eax,eax
    cmp dword [rsp+412],8
    jl .sk0
    mov eax,8
.sk0:
    mov [rsp+400],eax           ; skip_rsv
    sub [rsp+412],eax
    mov eax,[rsp+384]
    mov [rsp+396],eax           ; skip_start=start
    xor eax,eax
    mov [rsp+404],eax           ; intensity_rsv
    mov [rsp+408],eax           ; dual_stereo_rsv
    cmp dword [rsp+476],2
    jne .nostereo_rsv
    mov eax,[rsp+388]
    sub eax,[rsp+384]           ; end-start
    lea r11,[rel sauti_opus_log2_frac]
    movsxd rdx,eax
    movzx eax,byte [r11+rdx]
    mov [rsp+404],eax
    cmp eax,[rsp+412]
    jle .intok
    mov dword [rsp+404],0
    jmp .nostereo_rsv
.intok:
    sub [rsp+412],eax
    xor eax,eax
    cmp dword [rsp+412],8
    jl .ds0
    mov eax,8
.ds0:
    mov [rsp+408],eax
    sub [rsp+412],eax
.nostereo_rsv:

    ; thresh / trim_offset
    mov ebx,[rsp+384]           ; j=start
.trj:
    cmp ebx,[rsp+388]
    jge .trdone
    mov edi,ebx
    call band_width
    mov r12d,eax                ; N
    ; thresh = imax(C<<3, (3*N<<LM<<3)>>4)
    mov ecx,[rsp+480]           ; LM
    mov eax,r12d
    imul eax,eax,3
    shl eax,cl
    shl eax,3
    sar eax,4
    mov edx,[rsp+476]
    shl edx,3                   ; C<<BITRES
    cmp eax,edx
    cmovl eax,edx
    mov [rsp+192+rbx*4],eax     ; thresh[j]
    ; trim = C*N*(alloc_trim-5-LM)*(end-j-1)*(1<<(LM+3))>>6
    mov eax,[rsp+476]
    imul eax,r12d
    mov edx,[rsp+392]
    sub edx,5
    sub edx,[rsp+480]
    imul eax,edx
    mov edx,[rsp+388]
    sub edx,ebx
    dec edx                     ; end-j-1
    imul eax,edx
    mov ecx,[rsp+480]
    add ecx,3
    mov edx,1
    shl edx,cl
    imul eax,edx
    sar eax,6
    ; if (N<<LM==1) trim -= C<<3
    mov ecx,[rsp+480]
    mov edx,r12d
    shl edx,cl
    cmp edx,1
    jne .trstore
    mov edx,[rsp+476]
    shl edx,3
    sub eax,edx
.trstore:
    mov [rsp+288+rbx*4],eax     ; trim_offset[j]
    inc ebx
    jmp .trj
.trdone:

    ; binary search lo=1 hi=10
    mov dword [rsp+416],1       ; lo
    mov dword [rsp+420],10      ; hi
.bin:
    mov eax,[rsp+416]
    cmp eax,[rsp+420]
    jg .bindone
    add eax,[rsp+420]
    sar eax,1
    mov [rsp+472],eax           ; mid
    xor r14d,r14d               ; done
    xor r15d,r15d               ; psum
    mov ebx,[rsp+388]           ; j=end
.binj:
    dec ebx
    cmp ebx,[rsp+384]
    jl .binjdone
    mov edi,ebx
    call band_width
    mov r12d,eax                ; N
    ; bitsj = C*N*alloc[mid*21+j]<<LM>>2
    mov eax,[rsp+472]
    imul eax,eax,21
    add eax,ebx
    lea r11,[rel sauti_opus_band_allocation]
    movsxd rdx,eax
    movzx eax,byte [r11+rdx]
    imul eax,[rsp+476]
    imul eax,r12d
    mov ecx,[rsp+480]
    shl eax,cl
    sar eax,2
    test eax,eax
    jle .addoff
    add eax,[rsp+288+rbx*4]
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx               ; imax(0, bitsj+trim)
.addoff:
    mov rdx,[rsp+488]
    add eax,[rdx+rbx*4]         ; +offsets[j]
    cmp eax,[rsp+192+rbx*4]
    jge .use
    test r14d,r14d
    jnz .use
    mov edx,[rsp+476]
    shl edx,3
    cmp eax,edx
    jl .binj
    add r15d,edx
    jmp .binj
.use:
    mov r14d,1
    mov rdx,[rsp+496]
    mov edx,[rdx+rbx*4]         ; cap[j]
    cmp eax,edx
    cmovg eax,edx
    add r15d,eax
    jmp .binj
.binjdone:
    mov eax,[rsp+472]
    cmp r15d,[rsp+412]
    jle .blo
    dec eax
    mov [rsp+420],eax           ; hi=mid-1
    jmp .bin
.blo:
    inc eax
    mov [rsp+416],eax           ; lo=mid+1
    jmp .bin
.bindone:
    ; hi=lo--
    mov eax,[rsp+416]
    mov [rsp+420],eax           ; hi=lo
    dec dword [rsp+416]         ; lo--

    ; bits1/bits2
    mov ebx,[rsp+384]
.b12:
    cmp ebx,[rsp+388]
    jge .b12done
    mov edi,ebx
    call band_width
    mov r12d,eax
    ; bits1j
    mov eax,[rsp+416]
    imul eax,eax,21
    add eax,ebx
    lea r11,[rel sauti_opus_band_allocation]
    movsxd rdx,eax
    movzx eax,byte [r11+rdx]
    imul eax,[rsp+476]
    imul eax,r12d
    mov ecx,[rsp+480]
    shl eax,cl
    sar eax,2
    mov r13d,eax                ; bits1j
    ; bits2j
    cmp dword [rsp+420],11
    jl .b2vec
    mov rdx,[rsp+496]
    mov r14d,[rdx+rbx*4]
    jmp .b2got
.b2vec:
    mov eax,[rsp+420]
    imul eax,eax,21
    add eax,ebx
    lea r11,[rel sauti_opus_band_allocation]
    movsxd rdx,eax
    movzx eax,byte [r11+rdx]
    imul eax,[rsp+476]
    imul eax,r12d
    mov ecx,[rsp+480]
    shl eax,cl
    sar eax,2
    mov r14d,eax
.b2got:
    test r13d,r13d
    jle .b1off
    add r13d,[rsp+288+rbx*4]
    xor eax,eax
    cmp r13d,eax
    cmovl r13d,eax
.b1off:
    test r14d,r14d
    jle .b2off
    add r14d,[rsp+288+rbx*4]
    xor eax,eax
    cmp r14d,eax
    cmovl r14d,eax
.b2off:
    cmp dword [rsp+416],0
    jle .no1off
    mov rdx,[rsp+488]
    add r13d,[rdx+rbx*4]
.no1off:
    mov rdx,[rsp+488]
    add r14d,[rdx+rbx*4]
    cmp dword [rdx+rbx*4],0
    jle .noskip
    mov [rsp+396],ebx           ; skip_start=j
.noskip:
    sub r14d,r13d
    xor eax,eax
    cmp r14d,eax
    cmovl r14d,eax
    mov [rsp+0+rbx*4],r13d      ; bits1
    mov [rsp+96+rbx*4],r14d     ; bits2
    inc ebx
    jmp .b12
.b12done:

    mov eax,[rsp+476]
    shl eax,3
    mov [rsp+436],eax           ; alloc_floor
    xor eax,eax
    cmp dword [rsp+476],1
    setg al
    movzx eax,al
    mov [rsp+440],eax           ; stereo
    mov eax,[rsp+480]
    shl eax,3
    mov [rsp+444],eax           ; logM
    mov dword [rsp+448],0       ; lo2
    mov dword [rsp+452],64      ; hi2
    xor r12d,r12d               ; i
.interp:
    cmp r12d,6
    jge .intdone
    mov eax,[rsp+448]
    add eax,[rsp+452]
    sar eax,1
    mov [rsp+472],eax           ; mid
    xor r15d,r15d               ; psum
    xor r14d,r14d               ; done
    mov ebx,[rsp+388]
.intj:
    dec ebx
    cmp ebx,[rsp+384]
    jl .intjdone
    mov eax,[rsp+96+rbx*4]
    imul eax,[rsp+472]
    sar eax,6
    add eax,[rsp+0+rbx*4]       ; tmp
    cmp eax,[rsp+192+rbx*4]
    jge .intuse
    test r14d,r14d
    jnz .intuse
    cmp eax,[rsp+436]
    jl .intj
    add r15d,[rsp+436]
    jmp .intj
.intuse:
    mov r14d,1
    mov rdx,[rsp+496]
    mov edx,[rdx+rbx*4]
    cmp eax,edx
    cmovg eax,edx
    add r15d,eax
    jmp .intj
.intjdone:
    mov eax,[rsp+472]
    cmp r15d,[rsp+412]
    jle .intlo
    mov [rsp+452],eax           ; hi2=mid
    inc r12d
    jmp .interp
.intlo:
    mov [rsp+448],eax           ; lo2=mid
    inc r12d
    jmp .interp
.intdone:

    xor r15d,r15d               ; psum
    xor r14d,r14d               ; done
    mov ebx,[rsp+388]
.finj:
    dec ebx
    cmp ebx,[rsp+384]
    jl .finjdone
    mov eax,[rsp+96+rbx*4]
    imul eax,[rsp+448]
    sar eax,6
    add eax,[rsp+0+rbx*4]
    cmp eax,[rsp+192+rbx*4]
    jge .finuse
    test r14d,r14d
    jnz .finuse
    cmp eax,[rsp+436]
    jl .finz
    mov eax,[rsp+436]
    jmp .fincap
.finz:
    xor eax,eax
    jmp .fincap
.finuse:
    mov r14d,1
.fincap:
    mov rdx,[rsp+496]
    mov edx,[rdx+rbx*4]
    cmp eax,edx
    cmovg eax,edx
    mov rdx,[rsp+528]
    mov [rdx+rbx*4],eax         ; pulses[j]=tmp
    add r15d,eax
    jmp .finj
.finjdone:
    mov [rsp+424],r15d          ; psum

    ; skip coded bands
    mov eax,[rsp+388]
    mov [rsp+432],eax           ; codedBands=end
.skip:
    mov ebx,[rsp+432]
    dec ebx                     ; j=codedBands-1
    cmp ebx,[rsp+396]
    jg .skiptry
    mov eax,[rsp+400]
    add [rsp+412],eax           ; total+=skip_rsv
    jmp .skipdone
.skiptry:
    mov eax,[rsp+412]
    sub eax,[rsp+424]           ; left=total-psum
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rdx,[rsp+432]
    movsx ecx,word [r11+rdx*2]  ; eb[codedBands]
    movsxd rdx,[rsp+384]
    movsx edx,word [r11+rdx*2]  ; eb[start]
    sub ecx,edx                 ; den
    cdq
    idiv ecx                    ; eax=percoeff  edx=remainder
    mov r12d,eax                ; percoeff
    mov eax,edx                 ; left remainder
    ; rem = imax(left-(eb[j]-eb[start]), 0)
    movsxd rdx,ebx
    movsx r8d,word [r11+rdx*2]  ; eb[j]
    movsxd rdx,[rsp+384]
    movsx edx,word [r11+rdx*2]
    sub r8d,edx                 ; eb[j]-eb[start]
    sub eax,r8d
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx               ; rem
    ; bw = eb[codedBands]-eb[j]
    movsxd rdx,[rsp+432]
    movsx r8d,word [r11+rdx*2]
    movsxd rdx,ebx
    movsx edx,word [r11+rdx*2]
    sub r8d,edx                 ; bw
    mov rdx,[rsp+528]
    mov r9d,[rdx+rbx*4]         ; pulses[j]
    imul r12d,r8d
    add r9d,r12d
    add r9d,eax                 ; band_bits
    ; if band_bits >= imax(thresh[j], alloc_floor+8)
    mov eax,[rsp+436]
    add eax,8
    mov edx,[rsp+192+rbx*4]
    cmp edx,eax
    cmovl edx,eax               ; imax
    cmp r9d,edx
    jl .skipoff
    mov [rsp+468],ebx
    mov rdi,[rsp+552]
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov ebx,[rsp+468]
    test eax,eax
    jnz .skipdone
    add dword [rsp+424],8
    sub r9d,8
.skipoff:
    mov rdx,[rsp+528]
    mov eax,[rdx+rbx*4]
    add eax,[rsp+404]
    sub [rsp+424],eax           ; psum -= pulses[j]+intensity_rsv
    cmp dword [rsp+404],0
    jle .nointupd
    mov eax,ebx
    sub eax,[rsp+384]
    lea r11,[rel sauti_opus_log2_frac]
    movsxd rdx,eax
    movzx eax,byte [r11+rdx]
    mov [rsp+404],eax
.nointupd:
    mov eax,[rsp+404]
    add [rsp+424],eax
    cmp r9d,[rsp+436]
    jl .pul0
    mov eax,[rsp+436]
    add [rsp+424],eax
    mov rdx,[rsp+528]
    mov [rdx+rbx*4],eax
    jmp .skipnext
.pul0:
    mov rdx,[rsp+528]
    mov dword [rdx+rbx*4],0
.skipnext:
    dec dword [rsp+432]
    jmp .skip
.skipdone:

    ; intensity
    cmp dword [rsp+404],0
    jle .intz
    mov eax,[rsp+432]
    inc eax
    sub eax,[rsp+384]           ; codedBands+1-start
    mov rdi,[rsp+552]
    mov esi,eax
    call sauti_opus_range_uint wrt ..plt
    add eax,[rsp+384]
    mov rdx,[rsp+504]
    mov [rdx],eax
    jmp .intdual
.intz:
    mov rdx,[rsp+504]
    mov dword [rdx],0
.intdual:
    mov rdx,[rsp+504]
    mov eax,[rdx]
    cmp eax,[rsp+384]
    jg .keepdual
    mov eax,[rsp+408]
    add [rsp+412],eax
    mov dword [rsp+408],0
.keepdual:
    cmp dword [rsp+408],0
    jle .dualz
    mov rdi,[rsp+552]
    mov esi,1
    call sauti_opus_range_bit_logp wrt ..plt
    mov rdx,[rsp+512]
    mov [rdx],eax
    jmp .leftover
.dualz:
    mov rdx,[rsp+512]
    mov dword [rdx],0
.leftover:
    mov eax,[rsp+412]
    sub eax,[rsp+424]           ; left
    mov [rsp+456],eax
    lea r11,[rel sauti_opus_eband5ms]
    movsxd rdx,[rsp+432]
    movsx ecx,word [r11+rdx*2]
    movsxd rdx,[rsp+384]
    movsx edx,word [r11+rdx*2]
    sub ecx,edx
    cdq
    idiv ecx
    mov [rsp+460],eax           ; percoeff
    imul eax,ecx
    sub [rsp+456],eax
    mov ebx,[rsp+384]
.pcj:
    cmp ebx,[rsp+432]
    jge .pcjdone
    mov edi,ebx
    call band_width
    imul eax,[rsp+460]
    mov rdx,[rsp+528]
    add [rdx+rbx*4],eax
    inc ebx
    jmp .pcj
.pcjdone:
    mov ebx,[rsp+384]
.remj:
    cmp ebx,[rsp+432]
    jge .remjdone
    mov edi,ebx
    call band_width
    mov edx,[rsp+456]
    cmp edx,eax
    cmovg edx,eax               ; tmp=imin(left,bw)
    mov rax,[rsp+528]
    add [rax+rbx*4],edx
    sub [rsp+456],edx
    inc ebx
    jmp .remj
.remjdone:

    xor eax,eax
    mov [rsp+464],eax           ; balance=0
    mov ebx,[rsp+384]           ; j
.fine:
    cmp ebx,[rsp+432]
    jge .finedone
    mov edi,ebx
    call band_width
    mov r12d,eax                ; N0
    mov ecx,[rsp+480]
    shl eax,cl
    mov r13d,eax                ; N
    mov rdx,[rsp+528]
    mov eax,[rdx+rbx*4]
    add eax,[rsp+464]           ; bit
    mov r14d,eax                ; bit
    cmp r13d,1
    jle .n1
    mov rdx,[rsp+496]
    mov eax,r14d
    sub eax,[rdx+rbx*4]         ; bit-cap
    xor edx,edx
    cmp eax,edx
    cmovl eax,edx               ; excess
    mov r15d,eax
    mov eax,r14d
    sub eax,r15d
    mov rdx,[rsp+528]
    mov [rdx+rbx*4],eax         ; pulses=bit-excess
    ; den = C*N + (C==2 && N>2 && !*dual_stereo && j<*intensity)
    mov eax,[rsp+476]
    imul eax,r13d
    mov r8d,eax                 ; den
    cmp dword [rsp+476],2
    jne .denok
    cmp r13d,2
    jle .denok
    mov rdx,[rsp+512]
    cmp dword [rdx],0
    jne .denok
    mov rdx,[rsp+504]
    cmp ebx,[rdx]
    jge .denok
    inc r8d
.denok:
    lea r11,[rel sauti_opus_logn400]
    movsx eax,word [r11+rbx*2]
    add eax,[rsp+444]           ; logn400[j]+logM
    imul eax,r8d
    mov r9d,eax                 ; NClogN
    mov eax,r9d
    sar eax,1
    mov edx,r8d
    imul edx,edx,21
    sub eax,edx                 ; offset
    cmp r13d,2
    jne .offn2
    mov edx,r8d
    shl edx,3
    sar edx,2
    add eax,edx
.offn2:
    mov rdx,[rsp+528]
    mov edx,[rdx+rbx*4]
    add edx,eax                 ; pulses+offset
    mov ecx,r8d
    add ecx,ecx
    shl ecx,3                   ; den*2<<BITRES
    cmp edx,ecx
    jge .off3
    mov ecx,r9d
    sar ecx,2
    add eax,ecx
    jmp .offgot
.off3:
    mov ecx,r8d
    imul ecx,ecx,3
    shl ecx,3                   ; den*3<<BITRES
    cmp edx,ecx
    jge .offgot
    mov ecx,r9d
    sar ecx,3
    add eax,ecx
.offgot:
    ; ebits = imax(0, pulses+offset+(den<<2))
    mov rdx,[rsp+528]
    mov edx,[rdx+rbx*4]
    add edx,eax
    mov ecx,r8d
    shl ecx,2
    add edx,ecx
    xor ecx,ecx
    cmp edx,ecx
    cmovl edx,ecx
    ; ebits = (ebits/den)>>3
    mov [rsp+468],ebx
    mov [rsp+580],eax           ; offset
    mov [rsp+584],r8d           ; den
    mov [rsp+588],r15d          ; excess
    mov eax,edx
    cdq
    idiv r8d
    sar eax,3
    mov r10d,eax                ; ebits
    ; if C*ebits > pulses>>BITRES: ebits = pulses>>stereo>>BITRES
    mov eax,[rsp+476]
    imul eax,r10d
    mov rdx,[rsp+528]
    mov ecx,[rdx+rbx*4]
    sar ecx,3
    cmp eax,ecx
    jle .ebok
    mov eax,[rdx+rbx*4]
    mov ecx,[rsp+440]
    sar eax,cl
    sar eax,3
    mov r10d,eax
.ebok:
    cmp r10d,8
    jle .eb8
    mov r10d,8
.eb8:
    xor eax,eax
    cmp r10d,eax
    cmovl r10d,eax
    mov rdx,[rsp+536]
    mov [rdx+rbx*4],r10d        ; ebits[j]
    ; fine_priority = ebits*(den<<3) >= pulses+offset
    mov eax,[rsp+584]
    shl eax,3
    imul eax,r10d
    mov rdx,[rsp+528]
    mov ecx,[rdx+rbx*4]
    add ecx,[rsp+580]
    cmp eax,ecx
    setge al
    movzx eax,al
    mov rdx,[rsp+544]
    mov [rdx+rbx*4],eax
    ; pulses -= C*ebits<<3
    mov eax,[rsp+476]
    imul eax,r10d
    shl eax,3
    mov rdx,[rsp+528]
    sub [rdx+rbx*4],eax
    mov r15d,[rsp+588]
    jmp .extra
.n1:
    mov eax,[rsp+476]
    shl eax,3
    mov edx,r14d
    sub edx,eax                 ; bit-(C<<3)
    xor eax,eax
    cmp edx,eax
    cmovl edx,eax
    mov r15d,edx                ; excess
    mov eax,r14d
    sub eax,r15d
    mov rdx,[rsp+528]
    mov [rdx+rbx*4],eax
    mov rdx,[rsp+536]
    mov dword [rdx+rbx*4],0
    mov rdx,[rsp+544]
    mov dword [rdx+rbx*4],1
.extra:
    test r15d,r15d
    jle .bal
    ; extra_fine = imin(excess>>(stereo+3), 8-ebits)
    mov ecx,[rsp+440]
    add ecx,3
    mov eax,r15d
    sar eax,cl
    mov rdx,[rsp+536]
    mov edx,[rdx+rbx*4]
    mov ecx,8
    sub ecx,edx
    cmp eax,ecx
    cmovg eax,ecx
    xor ecx,ecx
    cmp eax,ecx
    cmovl eax,ecx
    mov r8d,eax                 ; extra_fine
    mov rdx,[rsp+536]
    add [rdx+rbx*4],r8d
    mov eax,r8d
    imul eax,[rsp+476]
    shl eax,3                   ; extra_bits
    ; fine_priority = extra_bits >= excess-balance
    mov ecx,r15d
    sub ecx,[rsp+464]
    cmp eax,ecx
    setge cl
    movzx ecx,cl
    mov rdx,[rsp+544]
    mov [rdx+rbx*4],ecx
    sub r15d,eax
.bal:
    mov [rsp+464],r15d          ; balance=excess
    inc ebx
    jmp .fine
.finedone:
    mov rdx,[rsp+520]
    mov eax,[rsp+464]
    mov [rdx],eax               ; *balance_out
    ; j is codedBands here (ebx)
.tail:
    cmp ebx,[rsp+388]
    jge .retdone
    mov rdx,[rsp+528]
    mov eax,[rdx+rbx*4]
    mov ecx,[rsp+440]
    sar eax,cl
    sar eax,3
    mov rcx,[rsp+536]
    mov [rcx+rbx*4],eax
    mov dword [rdx+rbx*4],0
    cmp eax,1
    setl al
    movzx eax,al
    mov rcx,[rsp+544]
    mov [rcx+rbx*4],eax
    inc ebx
    jmp .tail
.retdone:
    mov eax,[rsp+432]           ; codedBands
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
