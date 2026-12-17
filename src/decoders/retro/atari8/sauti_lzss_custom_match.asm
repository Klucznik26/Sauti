; New custom LZSS token unpacking, no renderer or allocation.
; SysV: RDI=out, ESI=word, EDX=offset bits, ECX=length bits, R8D=minimum.
; Result { uint16 position; padding; uint32 length; }. Errors are atomic.
bits 64
default rel
section .text
global sauti_lzss_custom_match
sauti_lzss_custom_match:
    test rdi,rdi
    jz .bad
    cmp edx,12
    ja .bad
    cmp ecx,2
    jb .bad
    cmp ecx,16
    ja .bad
    cmp r8d,1
    jb .bad
    cmp r8d,16
    ja .bad
    lea r9d,[edx+ecx]
    cmp r9d,16
    ja .bad
    mov r11d,1
    shl r11d,cl                 ; number of length codes, up to 65536
    mov ecx,edx
    mov r10d,1
    shl r10d,cl
    dec r10d                    ; position mask
    cmp r9d,8
    jbe .eight
    cmp r9d,12
    jbe .twelve
    cmp esi,65535
    ja .bad
    mov eax,esi
    and eax,r10d
    shr esi,cl                  ; encoded length+1
    test esi,esi
    jnz .positive
    cmp r9d,16
    jne .bad
    mov esi,r11d                ; wrapped maximum length+1
.positive:
    cmp esi,r11d
    ja .bad
    dec esi
    jmp .store
.eight:
    cmp esi,255
    ja .bad
    mov ecx,r9d
    sub ecx,edx
    mov eax,esi
    shr eax,cl
    cmp eax,r10d
    ja .bad
    dec r11d
    and esi,r11d
    jmp .store
.twelve:
    cmp edx,8
    ja .bad                     ; producer would use a negative shift
    cmp esi,4095
    ja .bad
    mov ecx,8
    sub ecx,edx
    mov eax,esi
    and eax,255
    shr eax,cl
    mov r9d,esi
    shr r9d,8
    shl r9d,cl
    mov ecx,edx
    mov r10d,255
    shr r10d,cl
    and esi,r10d
    or esi,r9d
    cmp esi,r11d
    jae .bad
.store:
    add esi,r8d
    mov [rdi],ax
    mov [rdi+4],esi
    mov eax,1
    ret
.bad:
    xor eax,eax
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
