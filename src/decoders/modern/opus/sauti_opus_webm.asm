; Opus in WebM/Matroska (A_OPUS). Matches maktabasauti_opus_webm.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_webm_probe_asm
global sauti_opus_webm_open_asm
global sauti_opus_webm_read_asm
global sauti_opus_webm_seek_asm
global sauti_opus_webm_reset_asm
global sauti_opus_webm_flush_asm
global sauti_opus_webm_get_tag_asm
global sauti_opus_webm_last_error_asm
global sauti_opus_webm_get_info_asm
global sauti_opus_webm_close_asm
global sauti_opus_webm_produce_asm
global sauti_opus_webm_fill_info_asm
global sauti_opus_webm_free_all_asm
extern sauti_opus_ogg_host_alloc
extern sauti_opus_ogg_host_free
extern sauti_opus_ogg_gain_of_asm
extern sauti_opus_ogg_apply_gain_asm
extern sauti_opus_packet_parse_asm
extern sauti_opus_decoder_new_asm
extern sauti_opus_decoder_free_asm
extern sauti_opus_decoder_reset_asm
extern sauti_opus_decoder_decode_asm

E_INVARG        equ -1
E_NOMEM         equ -2
E_UNSUP_FMT     equ -4
E_UNSUP_FEAT    equ -5
E_CORRUPT       equ -6
E_TRUNC         equ -7
E_OUT_RANGE     equ -9
E_NOT_SEEK      equ -8
E_WOULD_BLOCK   equ -13
E_BUF           equ -12
E_UNSUP_FEAT2   equ -5
OK              equ 0
EOF_OK          equ 1
WEB_SIZE        equ 584
WEB_QWORDS      equ 73
PKT_SIZE        equ 24
PK_SIZE         equ 520
P_CONS          equ 512
PK_TOC          equ 0
PK_FRAMES       equ 16
PK_FSAMP        equ 20
W_MAX_FILE      equ 0x80000000
W_MAX_PKT       equ 2000000
W_MAX_PKT_BYTES equ 329221
W_PREROLL_CELT  equ 24000
W_PREROLL_SILK  equ 480000
INFO_SIZE       equ 160
STREAM_FLAGS    equ 25
STREAM_LIVE_FL  equ 26
FMT_F32         equ 5
LAYOUT_MONO     equ 4
LAYOUT_STEREO   equ 3
H_SIZE          equ 0
H_USER          equ 8
H_ALLOC         equ 16
H_REALLOC       equ 24
H_FREE          equ 32
H_READ          equ 40
H_OPTION        equ 88
H_INPUT_FLAGS   equ 104
HOST_OPT_MIN    equ 96
HOST_MIN        equ 112
INPUT_SEEKABLE  equ 1
UNKNOWN_LEN     equ 0xFFFFFFFFFFFFFFFF

W_HOST          equ 0
W_RD            equ 8
W_FILE          equ 16
W_FILEN         equ 24
W_FILECAP       equ 32
W_BLOB          equ 40
W_BLOBN         equ 48
W_BLOBCAP       equ 56
W_PKTS          equ 64
W_PKTN          equ 72
W_PKTCAP        equ 80
W_CH            equ 88
W_FAM           equ 92
W_STREAMS       equ 96
W_COUPLED       equ 100
W_MAP           equ 104
W_PRESKIP       equ 360
W_RATE          equ 364
W_GAINQ         equ 368
W_DISCARD       equ 372
W_TOTAL         equ 376
W_DURT          equ 384
W_SILK          equ 392
W_DOWNMIX       equ 396
W_MEM           equ 400
W_DEC           equ 424
W_DECS          equ 432
W_PCM           equ 440
W_PCMMS         equ 448
W_PCMN          equ 456
W_PCMI          equ 464
W_PKTI          equ 472
W_OUT           equ 480
W_SKIP          equ 488
W_GAIN          equ 496
W_PEND          equ 500
W_ERR           equ 504
W_NSTREAMS      equ 512
W_DECCH         equ 516
W_TSCALE        equ 520
W_TNO           equ 528
W_ENC           equ 536
W_HAVE          equ 540
W_LIVE          equ 544
W_PULLEOF       equ 548
W_DXPOS         equ 552
W_DONE          equ 560
W_CMT           equ 568
W_NCMT          equ 576

P_OFF           equ 0
P_LEN           equ 8
P_DUR           equ 12
P_START         equ 16

EBML_MAGIC      equ 0xA3DF451A
ID_SEGMENT      equ 0x18538067
ID_CLUSTER      equ 0x1F43B675
ID_BLOCKGROUP   equ 0xA0
ID_INFO         equ 0x1549A966
ID_TRACKS       equ 0x1654AE6B
ID_TRACKENTRY   equ 0xAE
ID_SIMPLEBLOCK  equ 0xA3
ID_BLOCK        equ 0xA1
ID_DISCARD      equ 0x75A2
ID_TSCALE       equ 0x2AD7B1
ID_TRACKNO      equ 0xD7
ID_TRACKTYPE    equ 0x83
ID_CODECID      equ 0x86
ID_CODECPRIV    equ 0x63A2
ID_ENCODINGS    equ 0x6D80
ID_CODECDELAY   equ 0x56AA
ID_TAGS         equ 0x1254C367
ID_TAG          equ 0x7373
ID_SIMPLETAG    equ 0x67C8
ID_TAGNAME      equ 0x45A3
ID_TAGSTRING    equ 0x4487
ID_TITLE        equ 0x7BA9

section .rodata
s_opushead: db 'OpusHead'
s_aopus:    db 'A_OPUS'
s_downmix:  db 'opus.downmix',0
s_stereo:   db 'stereo',0
s_on:       db 'on',0
s_title:    db 'TITLE',0
err_nomem:  db 'brak pamieci',0
err_fmt:    db 'brak sciezki A_OPUS',0
err_head:   db 'brak OpusHead',0
err_pkt:    db 'pakiet Opus nie daje sie zdekodowac',0
err_file:   db 'plik ponad limit',0
err_ebml:   db 'urwany EBML',0
err_empty:  db 'pusty odczyt',0
err_enc:    db 'sciezka Opus',0
err_unk:    db 'nieznany rozmiar EBML',0
err_block:  db 'urwany Block',0
err_lace:   db 'lacing',0
err_ch0:    db 'zero kanalow',0
err_fam0:   db 'rodzina 0: najwyzej 2 kanaly',0
err_map:    db 'odwzorowanie kanalow rodziny 1/255',0
err_ver:    db 'wersja OpusHead',0
err_big:    db 'pakiet Opus za duzy',0
err_many:   db 'za duzo pakietow',0
err_read:   db 'odczyt',0
err_trackn: db 'numer sciezki',0
f1:         dd 1.0
s2:         dq 0.7071067811865476
half:       dd 0.5
dm_coef:
    ; 3ch
    dd 1.0,0.0, 0.7071067811865476,0.7071067811865476, 0.0,1.0, 0,0,0,0,0,0,0,0,0,0
    ; 4ch
    dd 1.0,0.0, 0.0,1.0, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0,0,0,0,0,0,0,0
    ; 5ch
    dd 1.0,0.0, 0.7071067811865476,0.7071067811865476, 0.0,1.0, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0,0,0,0,0,0
    ; 6ch
    dd 1.0,0.0, 0.7071067811865476,0.7071067811865476, 0.0,1.0, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0.5,0.5, 0,0,0,0
    ; 7ch
    dd 1.0,0.0, 0.7071067811865476,0.7071067811865476, 0.0,1.0, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0,0
    ; 8ch
    dd 1.0,0.0, 0.7071067811865476,0.7071067811865476, 0.0,1.0, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0.7071067811865476,0.0, 0.0,0.7071067811865476, 0.5,0.5

section .text

; rdi=prefix rsi=n -> eax
sauti_opus_webm_probe_asm:
    test rdi, rdi
    jz .z
    cmp rsi, 16
    jb .z
    cmp dword [rdi], EBML_MAGIC
    jne .z
    mov rcx, rsi
    sub rcx, 6
    jb .z
    xor eax, eax
.lp:
    cmp rax, rcx
    ja .z
    cmp dword [rdi + rax], 0x504F5F41
    jne .n
    cmp word [rdi + rax + 4], 0x5355
    je .yes
.n:
    inc rax
    jmp .lp
.yes:
    mov eax, 90
    ret
.z:
    xor eax, eax
    ret

; rdi=w esi=code rdx=msg -> eax=code
oerr:
    mov [rdi + W_ERR], rdx
    mov [rdi + W_PEND], esi
    mov eax, esi
    ret

; rdi=p rsi=n -> rax
be_uint:
    xor eax, eax
    test rsi, rsi
    jz .d
    cmp rsi, 8
    jbe .ok
    mov rsi, 8
.ok:
    xor ecx, ecx
.lp:
    cmp rcx, rsi
    jae .d
    shl rax, 8
    movzx edx, byte [rdi + rcx]
    or rax, rdx
    inc rcx
    jmp .lp
.d:
    ret

; rdi=ns -> rax samples
ns_to_samp:
    push rbx
    mov rax, rdi
    xor edx, edx
    mov rcx, 1000000000
    div rcx
    mov rbx, rax
    imul rbx, 48000
    mov rax, rdx
    mov ecx, 48000
    mul rcx
    mov rcx, 1000000000
    div rcx
    add rax, rbx
    pop rbx
    ret

; rdi=a rsi=b -> eax 1 if equal C strings
streq:
    xor ecx, ecx
.lp:
    movzx eax, byte [rdi + rcx]
    movzx edx, byte [rsi + rcx]
    cmp al, dl
    jne .no
    test al, al
    jz .yes
    inc rcx
    jmp .lp
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rdi=str -> eax 1 if stereo/on/1/2
opt_on:
    test rdi, rdi
    jz .no
    push rbx
    mov rbx, rdi
    lea rsi, [rel s_stereo]
    call streq
    test eax, eax
    jnz .yes
    mov rdi, rbx
    lea rsi, [rel s_on]
    call streq
    test eax, eax
    jnz .yes
    cmp byte [rbx], '1'
    jne .t2
    cmp byte [rbx + 1], 0
    je .yes
.t2:
    cmp byte [rbx], '2'
    jne .nop
    cmp byte [rbx + 1], 0
    je .yes
.nop:
    pop rbx
.no:
    xor eax, eax
    ret
.yes:
    pop rbx
    mov eax, 1
    ret

; rdi=field rsi=key -> eax 0/1
field_is:
    test rsi, rsi
    jz .no
    cmp byte [rsi], 0
    je .no
    test rdi, rdi
    jz .no
.lp:
    movzx eax, byte [rsi]
    test al, al
    jz .endk
    movzx ecx, byte [rdi]
    cmp al, 'A'
    jb .fa
    cmp al, 'Z'
    ja .fa
    add al, 32
.fa:
    cmp cl, 'A'
    jb .fb
    cmp cl, 'Z'
    ja .fb
    add cl, 32
.fb:
    cmp al, cl
    jne .no
    inc rdi
    inc rsi
    jmp .lp
.endk:
    cmp byte [rdi], '='
    jne .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rdi=buf rsi=cap rdx=needed rcx=s -> eax
write_tag:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    mov r12, rdi
    mov r13, rsi
    mov r14, rdx
    mov r15, rcx
    xor ecx, ecx
.sl:
    cmp byte [r15 + rcx], 0
    je .sld
    inc rcx
    jmp .sl
.sld:
    inc rcx
    mov rbx, rcx
    test r14, r14
    jz .nn
    mov [r14], rbx
.nn:
    test r12, r12
    jz .small
    cmp r13, rbx
    jb .small
    mov rdi, r12
    mov rsi, r15
    mov rcx, rbx
    cld
    rep movsb
    xor eax, eax
    jmp .lv
.small:
    mov eax, E_BUF
.lv:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=key -> eax
has_field:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    mov r12, rdi
    mov r13, rsi
    xor r14d, r14d
.lp:
    cmp r14d, [r12 + W_NCMT]
    jge .no
    mov rax, [r12 + W_CMT]
    test rax, rax
    jz .no
    mov rdi, [rax + r14 * 8]
    test rdi, rdi
    jz .n
    mov rsi, r13
    call field_is
    test eax, eax
    jnz .yes
.n:
    inc r14d
    jmp .lp
.yes:
    mov eax, 1
    jmp .lv
.no:
    xor eax, eax
.lv:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=name rdx=nlen rcx=val r8=vlen -> eax
add_cmt:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov r14, rcx
    mov r15, r8
.stripn:
    test r13, r13
    jz .stripv
    cmp byte [r12 + r13 - 1], 0
    jne .stripv
    dec r13
    jmp .stripn
.stripv:
    test r15, r15
    jz .chk
    cmp byte [r14 + r15 - 1], 0
    jne .chk
    dec r15
    jmp .stripv
.chk:
    test r13, r13
    jz .ok
    mov rax, r13
    add rax, r15
    inc rax
    cmp rax, 256 * 1024
    jae .ok
    cmp dword [rbx + W_NCMT], 4096
    jge .ok
    mov rax, [rbx + W_CMT]
    test rax, rax
    jz .first
    mov ecx, [rbx + W_NCMT]
    cmp ecx, 8
    jl .slot
    mov edx, ecx
    dec edx
    test ecx, edx
    jnz .slot
    mov r11, [rbx + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, [rbx + W_CMT]
    mov edx, ecx
    shl rdx, 4
    call [r11 + H_REALLOC]
    test rax, rax
    jz .nomem
    mov [rbx + W_CMT], rax
    jmp .slot
.first:
    mov r11, [rbx + W_HOST]
    mov rdi, [r11 + H_USER]
    mov esi, 64
    call [r11 + H_ALLOC]
    test rax, rax
    jz .nomem
    mov [rbx + W_CMT], rax
.slot:
    mov rax, r13
    add rax, r15
    add rax, 2
    mov r11, [rbx + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, rax
    call [r11 + H_ALLOC]
    test rax, rax
    jz .nomem
    mov rdi, rax
    mov rsi, r12
    mov rcx, r13
    test rcx, rcx
    jz .eq
    cld
    rep movsb
.eq:
    mov byte [rdi], '='
    inc rdi
    mov rsi, r14
    mov rcx, r15
    test rcx, rcx
    jz .z
    cld
    rep movsb
.z:
    mov byte [rdi], 0
    mov ecx, [rbx + W_NCMT]
    mov rdx, [rbx + W_CMT]
    mov [rdx + rcx * 8], rax
    inc dword [rbx + W_NCMT]
.ok:
    xor eax, eax
    jmp .leave
.nomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=mm esi=is_id -> rax value or -1. mm: p@0 n@8 at@16
mm_vint:
    push rbx
    push r12
    push r13
    mov rbx, rdi
    mov r12d, esi
    mov rdx, [rbx + 16]
    mov rcx, [rbx + 8]
    cmp rdx, rcx
    jae .fail
    mov r13, [rbx]
    movzx eax, byte [r13 + rdx]
    inc rdx
    mov [rbx + 16], rdx
    mov r8d, 1
    mov r9b, 0x80
.clen:
    test al, r9b
    jnz .gotlen
    inc r8d
    shr r9b, 1
    cmp r8d, 8
    jbe .clen
    jmp .fail
.gotlen:
    cmp r8d, 8
    ja .fail
    mov r10, rdx
    add r10, r8
    dec r10
    cmp r10, rcx
    ja .fail
    test r12d, r12d
    jnz .keep
    movzx r11d, r9b
    dec r11d
    and eax, r11d
.keep:
    xor r11d, r11d
    inc r11d
.more:
    cmp r11d, r8d
    jae .ok
    shl rax, 8
    movzx r10d, byte [r13 + rdx]
    or rax, r10
    inc rdx
    inc r11d
    jmp .more
.ok:
    mov [rbx + 16], rdx
    pop r13
    pop r12
    pop rbx
    ret
.fail:
    mov rax, -1
    pop r13
    pop r12
    pop rbx
    ret

; rdi=mm rsi=id* rdx=data* rcx=size* r8=unk* -> eax 0/1
mm_next:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov r14, rcx
    mov r15, r8
    xor esi, esi
    inc esi
    call mm_vint
    cmp rax, -1
    je .no
    mov [r12], eax
    ; parse size at mm.at
    mov rdx, [rbx + 16]
    mov rcx, [rbx + 8]
    cmp rdx, rcx
    jae .no
    mov r8, [rbx]
    movzx eax, byte [r8 + rdx]
    mov r9d, 1
    mov r10b, 0x80
.sl:
    test al, r10b
    jnz .sg
    inc r9d
    shr r10b, 1
    cmp r9d, 8
    jbe .sl
    jmp .no
.sg:
    cmp r9d, 8
    ja .no
    lea r11, [rdx + r9]
    cmp r11, rcx
    ja .no
    movzx r11d, r10b
    dec r11d
    and eax, r11d
    inc rdx
    mov esi, 1
    mov r11, r10
    dec r11
.sbytes:
    cmp esi, r9d
    jae .sdone
    shl rax, 8
    movzx r10d, byte [r8 + rdx]
    or rax, r10
    shl r11, 8
    or r11, 0xff
    inc rdx
    inc esi
    jmp .sbytes
.sdone:
    mov [rbx + 16], rdx
    cmp rax, r11
    jne .known
    test r15, r15
    jz .unk0
    mov dword [r15], 1
.unk0:
    mov rax, [rbx]
    add rax, rdx
    mov [r13], rax
    mov rax, rcx
    sub rax, rdx
    mov [r14], rax
    mov eax, 1
    jmp .leave
.known:
    test r15, r15
    jz .k0
    mov dword [r15], 0
.k0:
    mov rsi, rcx
    sub rsi, rdx
    cmp rax, rsi
    ja .no
    mov rsi, [rbx]
    add rsi, rdx
    mov [r13], rsi
    mov [r14], rax
    add rdx, rax
    mov [rbx + 16], rdx
    mov eax, 1
    jmp .leave
.no:
    xor eax, eax
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n rcx=off*
blob_add:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov r14, rcx
    cmp r13, W_MAX_PKT_BYTES
    ja .big
    mov rax, [rbx + W_BLOBN]
    mov ecx, W_MAX_FILE
    cmp rax, rcx
    ja .lim
    sub rcx, rax
    cmp r13, rcx
    ja .lim
    add rax, r13
    cmp rax, [rbx + W_BLOBCAP]
    jbe .copy
    mov r15, [rbx + W_BLOBCAP]
    test r15, r15
    jnz .grow
    mov r15, 4096
.grow:
    cmp r15, rax
    jae .realloc
    add r15, r15
    jc .nomem
    jmp .grow
.realloc:
    mov r11, [rbx + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, [rbx + W_BLOB]
    test rsi, rsi
    jz .al
    mov rdx, r15
    call [r11 + H_REALLOC]
    jmp .gotb
.al:
    mov rsi, r15
    call [r11 + H_ALLOC]
.gotb:
    test rax, rax
    jz .nomem
    mov [rbx + W_BLOB], rax
    mov [rbx + W_BLOBCAP], r15
.copy:
    mov rdi, [rbx + W_BLOB]
    add rdi, [rbx + W_BLOBN]
    mov rsi, r12
    mov rcx, r13
    test rcx, rcx
    jz .nocp
    rep movsb
.nocp:
    mov rax, [rbx + W_BLOBN]
    mov [r14], rax
    add qword [rbx + W_BLOBN], r13
    xor eax, eax
    jmp .leave
.big:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_big]
    call oerr
    jmp .leave
.lim:
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_file]
    call oerr
    jmp .leave
.nomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=off edx=len
add_pkt:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13d, edx
    cmp qword [rbx + W_PKTN], W_MAX_PKT
    jae .many
    mov rax, [rbx + W_PKTN]
    cmp rax, [rbx + W_PKTCAP]
    jb .slot
    mov r15, [rbx + W_PKTCAP]
    test r15, r15
    jnz .dbl
    mov r15, 64
    jmp .do
.dbl:
    add r15, r15
    jc .nomem
.do:
    mov rax, r15
    mov ecx, PKT_SIZE
    mul rcx
    jc .nomem
    mov rdx, rax
    mov r11, [rbx + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, [rbx + W_PKTS]
    test rsi, rsi
    jz .alp
    call [r11 + H_REALLOC]
    jmp .gotp
.alp:
    mov rsi, rdx
    call [r11 + H_ALLOC]
.gotp:
    test rax, rax
    jz .nomem
    mov [rbx + W_PKTS], rax
    mov [rbx + W_PKTCAP], r15
.slot:
    mov rax, [rbx + W_PKTN]
    mov ecx, PKT_SIZE
    mul rcx
    add rax, [rbx + W_PKTS]
    mov [rax + P_OFF], r12
    mov [rax + P_LEN], r13d
    mov dword [rax + P_DUR], 0
    mov qword [rax + P_START], 0
    inc qword [rbx + W_PKTN]
    xor eax, eax
    jmp .leave
.many:
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_many]
    call oerr
    jmp .leave
.nomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n
add_frame:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 24
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    test r13, r13
    jz .ok
    lea rcx, [rsp]
    call blob_add
    test eax, eax
    jnz .leave
    mov rdi, rbx
    mov rsi, [rsp]
    mov edx, r13d
    call add_pkt
    jmp .leave
.ok:
    xor eax, eax
.leave:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n  (payload after track number: tc2 + flags + frames)
block_frames:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8 + 256 * 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    cmp r13, 4
    jb .bad
    movzx eax, byte [r12 + 2]
    shr eax, 1
    and eax, 3
    mov r14d, eax                 ; lacing
    mov r15, 3                    ; at
    test r14d, r14d
    jnz .lace
    mov rdi, rbx
    lea rsi, [r12 + 3]
    lea rdx, [r13 - 3]
    call add_frame
    jmp .leave
.lace:
    movzx eax, byte [r12 + r15]
    inc r15
    inc eax
    mov [rsp], rax                ; nframes at [rsp]
    cmp rax, 256
    ja .lacee
    cmp r14d, 2
    jne .notfixed
    mov rcx, r13
    sub rcx, r15
    xor edx, edx
    div rcx                       ; wait nframes in rax already destroyed
    ; recompute
    mov rax, rcx                  ; remaining
    xor edx, edx
    div qword [rsp]               ; rax=each rdx=rem
    test rdx, rdx
    jnz .lacee
    test rax, rax
    jz .lacee
    mov r8, rax                   ; each
    xor r9, r9
.fx:
    cmp r9, [rsp]
    jae .ok
    mov rdi, rbx
    mov rsi, r12
    add rsi, r15
    mov rax, r8
    mul r9
    add rsi, rax
    mov rdx, r8
    push r8
    push r9
    call add_frame
    pop r9
    pop r8
    test eax, eax
    jnz .leave
    inc r9
    jmp .fx
.notfixed:
    ; sizes at rsp+8
    xor r9, r9                    ; i
    xor r10, r10                  ; total
    cmp r14d, 1
    jne .ebml
.xiph:
    mov rax, [rsp]
    dec rax
    cmp r9, rax
    jae .last
    xor r11, r11
.xb:
    cmp r15, r13
    jae .lacee
    movzx eax, byte [r12 + r15]
    inc r15
    add r11, rax
    cmp al, 255
    je .xb
    mov [rsp + 8 + r9 * 8], r11
    add r10, r11
    inc r9
    jmp .xiph
.ebml:
    ; mm on stack at rsp+8+256*8 is tight; use a small mm at rbp- something
    ; reuse: build mm at rsp+2056? we have 8+2048 = 2056 local. mm 24 more.
    ; simpler: inline first-size then signed deltas using r15 as at
    xor r9, r9
    xor r10, r10
    xor r8, r8                    ; prev
.elp:
    mov rax, [rsp]
    dec rax
    cmp r9, rax
    jae .last
    ; vint size at r12+r15
    cmp r15, r13
    jae .lacee
    movzx eax, byte [r12 + r15]
    mov ecx, 1
    mov dl, 0x80
.ecl:
    test al, dl
    jnz .eg
    inc ecx
    shr dl, 1
    cmp ecx, 8
    jbe .ecl
    jmp .lacee
.eg:
    lea rsi, [r15 + rcx]
    cmp rsi, r13
    ja .lacee
    movzx esi, dl
    dec esi
    and eax, esi
    mov esi, 1
    inc r15
.eby:
    cmp esi, ecx
    jae .edone
    shl rax, 8
    movzx edi, byte [r12 + r15]
    or rax, rdi
    inc r15
    inc esi
    jmp .eby
.edone:
    test r9, r9
    jnz .edelta
    mov r8, rax
    jmp .eok
.edelta:
    ; prev += v - (1<<(7*len-1)) + 1
    mov esi, ecx
    imul esi, 7
    dec esi
    mov edx, 1
    mov ecx, esi
    shl rdx, cl
    sub rax, rdx
    inc rax
    add r8, rax
.eok:
    test r8, r8
    js .lacee
    cmp r8, r13
    ja .lacee
    mov rax, r13
    sub rax, r10
    cmp r8, rax
    ja .lacee
    mov [rsp + 8 + r9 * 8], r8
    add r10, r8
    inc r9
    jmp .elp
.last:
    mov rax, r13
    sub rax, r15
    cmp r10, rax
    ja .lacee
    sub rax, r10
    mov rcx, [rsp]
    dec rcx
    mov [rsp + 8 + rcx * 8], rax
    xor r9, r9
.out:
    cmp r9, [rsp]
    jae .ok
    mov rdi, rbx
    mov rsi, r12
    add rsi, r15
    mov rdx, [rsp + 8 + r9 * 8]
    push r9
    push r10
    call add_frame
    pop r10
    pop r9
    test eax, eax
    jnz .leave
    add r15, [rsp + 8 + r9 * 8]
    inc r9
    jmp .out
.ok:
    xor eax, eax
    jmp .leave
.bad:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_block]
    call oerr
    jmp .leave
.lacee:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_lace]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=h rdx=n
parse_head:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    cmp r13, 19
    jb .nohead
    mov rax, [rel s_opushead]
    cmp qword [r12], rax
    jne .nohead
    movzx eax, byte [r12 + 8]
    shr eax, 4
    jnz .ver
    movzx eax, byte [r12 + 9]
    mov [rbx + W_CH], eax
    movzx eax, word [r12 + 10]
    mov [rbx + W_PRESKIP], eax
    mov eax, [r12 + 12]
    mov [rbx + W_RATE], eax
    movsx eax, word [r12 + 16]
    mov [rbx + W_GAINQ], eax
    movzx eax, byte [r12 + 18]
    mov [rbx + W_FAM], eax
    cmp dword [rbx + W_CH], 1
    jl .ch0
    cmp dword [rbx + W_FAM], 0
    jne .fam
    cmp dword [rbx + W_CH], 2
    jg .fam0
    mov dword [rbx + W_STREAMS], 1
    cmp dword [rbx + W_CH], 2
    sete al
    movzx eax, al
    mov [rbx + W_COUPLED], eax
    mov byte [rbx + W_MAP], 0
    mov byte [rbx + W_MAP + 1], 1
    xor eax, eax
    jmp .leave
.fam:
    cmp dword [rbx + W_FAM], 1
    je .okf
    cmp dword [rbx + W_FAM], 255
    jne .maperr
.okf:
    cmp dword [rbx + W_FAM], 1
    jne .nch
    cmp dword [rbx + W_CH], 8
    jg .maperr
.nch:
    mov eax, [rbx + W_CH]
    add eax, 21
    cmp r13, rax
    jb .nohead
    movzx eax, byte [r12 + 19]
    mov [rbx + W_STREAMS], eax
    movzx eax, byte [r12 + 20]
    mov [rbx + W_COUPLED], eax
    mov ecx, [rbx + W_CH]
    lea rsi, [r12 + 21]
    lea rdi, [rbx + W_MAP]
    rep movsb
    cmp dword [rbx + W_STREAMS], 1
    jl .maperr
    mov eax, [rbx + W_COUPLED]
    cmp eax, [rbx + W_STREAMS]
    jg .maperr
    add eax, [rbx + W_STREAMS]
    cmp eax, 255
    jg .maperr
    mov r8d, eax                  ; nb
    xor ecx, ecx
.chk:
    cmp ecx, [rbx + W_CH]
    jge .ok
    movzx eax, byte [rbx + W_MAP + rcx]
    cmp al, 255
    je .cnext
    cmp eax, r8d
    jae .maperr
.cnext:
    inc ecx
    jmp .chk
.ok:
    xor eax, eax
    jmp .leave
.nohead:
    mov rdi, rbx
    mov esi, E_UNSUP_FMT
    lea rdx, [rel err_head]
    call oerr
    jmp .leave
.ver:
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_ver]
    call oerr
    jmp .leave
.ch0:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_ch0]
    call oerr
    jmp .leave
.fam0:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_fam0]
    call oerr
    jmp .leave
.maperr:
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_map]
    call oerr
.leave:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n -> eax 1 found, 0 skip, -1 error
; rdi=w rsi=p rdx=n -> eax
parse_simple:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 72
    mov rbx, rdi
    mov [rsp], rsi
    mov [rsp + 8], rdx
    mov qword [rsp + 16], 0
    mov qword [rsp + 24], 0
    mov qword [rsp + 32], 0
    mov qword [rsp + 40], 0
    mov qword [rsp + 48], 0
.p1:
    mov rax, [rsp + 16]
    cmp rax, [rsp + 8]
    jae .p1d
    sub rsp, 32
    lea rdi, [rsp + 32]
    lea rsi, [rsp]
    lea rdx, [rsp + 8]
    lea rcx, [rsp + 16]
    lea r8, [rsp + 24]
    call mm_next
    test eax, eax
    jz .p1pop
    cmp dword [rsp + 24], 0
    jne .p1pop
    mov eax, [rsp]
    mov r12, [rsp + 8]
    mov r13, [rsp + 16]
    add rsp, 32
    cmp eax, ID_TAGNAME
    je .name
    cmp eax, ID_TAGSTRING
    je .str
    jmp .p1
.name:
    mov [rsp + 24], r12
    mov [rsp + 32], r13
    jmp .p1
.str:
    mov [rsp + 40], r12
    mov [rsp + 48], r13
    jmp .p1
.p1pop:
    add rsp, 32
.p1d:
    mov rsi, [rsp + 24]
    test rsi, rsi
    jz .p2s
    cmp qword [rsp + 32], 0
    je .p2s
    cmp qword [rsp + 40], 0
    je .p2s
    mov rdi, rbx
    mov rdx, [rsp + 32]
    mov rcx, [rsp + 40]
    mov r8, [rsp + 48]
    call add_cmt
    test eax, eax
    jnz .leave
.p2s:
    mov qword [rsp + 16], 0
.p2:
    mov rax, [rsp + 16]
    cmp rax, [rsp + 8]
    jae .ok
    sub rsp, 32
    lea rdi, [rsp + 32]
    lea rsi, [rsp]
    lea rdx, [rsp + 8]
    lea rcx, [rsp + 16]
    lea r8, [rsp + 24]
    call mm_next
    test eax, eax
    jz .p2pop
    cmp dword [rsp + 24], 0
    jne .p2pop
    mov eax, [rsp]
    mov r12, [rsp + 8]
    mov r13, [rsp + 16]
    add rsp, 32
    cmp eax, ID_SIMPLETAG
    jne .p2
    mov rdi, rbx
    mov rsi, r12
    mov rdx, r13
    call parse_simple
    test eax, eax
    jnz .leave
    jmp .p2
.p2pop:
    add rsp, 32
.ok:
    xor eax, eax
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n -> eax
parse_mkv_tags:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 40
    mov rbx, rdi
    mov [rsp], rsi
    mov [rsp + 8], rdx
    mov qword [rsp + 16], 0
.lp:
    mov rax, [rsp + 16]
    cmp rax, [rsp + 8]
    jae .ok
    sub rsp, 32
    lea rdi, [rsp + 32]
    lea rsi, [rsp]
    lea rdx, [rsp + 8]
    lea rcx, [rsp + 16]
    lea r8, [rsp + 24]
    call mm_next
    test eax, eax
    jz .popok
    cmp dword [rsp + 24], 0
    jne .popok
    mov eax, [rsp]
    mov r12, [rsp + 8]
    mov r13, [rsp + 16]
    add rsp, 32
    cmp eax, ID_SIMPLETAG
    je .simple
    cmp eax, ID_TAG
    je .tag
    jmp .lp
.simple:
    mov rdi, rbx
    mov rsi, r12
    mov rdx, r13
    call parse_simple
    test eax, eax
    jnz .leave
    jmp .lp
.tag:
    mov rdi, rbx
    mov rsi, r12
    mov rdx, r13
    call parse_mkv_tags
    test eax, eax
    jnz .leave
    jmp .lp
.popok:
    add rsp, 32
.ok:
    xor eax, eax
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

parse_track:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8 + 160
    ; mm at rsp: p,n,at
    ; locals: number@24 type@32 codec[16]@36 priv@56 privlen@64 encoded@72 delay@80 have_delay@88
    mov rbx, rdi
    mov [rsp], rsi
    mov [rsp + 8], rdx
    mov qword [rsp + 16], 0
    xor eax, eax
    mov [rsp + 24], rax           ; number
    mov dword [rsp + 32], 0
    mov qword [rsp + 36], 0
    mov qword [rsp + 44], 0
    mov qword [rsp + 56], 0       ; priv
    mov qword [rsp + 64], 0
    mov dword [rsp + 72], 0
    mov qword [rsp + 80], 0
    mov dword [rsp + 88], 0
.lp:
    mov rax, [rsp + 16]
    cmp rax, [rsp + 8]
    jae .done
    mov rdi, rsp
    lea rsi, [rsp + 96]
    ; need more stack for id/data/size/unk
    jmp .use
.use:
    ; id at rsp+96 data@104 size@112 unk@120 — not allocated. Use registers via mm_next with stack
    sub rsp, 32
    lea rsi, [rsp]                ; id
    lea rdx, [rsp + 8]            ; data
    lea rcx, [rsp + 16]           ; size
    lea r8, [rsp + 24]            ; unk
    lea rdi, [rsp + 32]           ; mm is at rbp-40-8-64 = original rsp... messy
    ; reset: mm is at [rbp-40-8-64] = rbp-112. After sub 32, mm at rsp+32.
    lea rdi, [rsp + 32]
    call mm_next
    test eax, eax
    jz .badpop
    cmp dword [rsp + 24], 0
    jne .badpop
    mov eax, [rsp]                ; id
    mov r12, [rsp + 8]
    mov r13, [rsp + 16]
    add rsp, 32
    cmp eax, ID_TRACKNO
    je .tno
    cmp eax, ID_TRACKTYPE
    je .ttype
    cmp eax, ID_CODECID
    je .cid
    cmp eax, ID_CODECPRIV
    je .priv
    cmp eax, ID_ENCODINGS
    je .enc
    cmp eax, ID_CODECDELAY
    je .delay
    jmp .lp
.tno:
    mov rdi, r12
    mov rsi, r13
    call be_uint
    mov [rsp + 24], rax
    jmp .lp
.ttype:
    mov rdi, r12
    mov rsi, r13
    call be_uint
    mov [rsp + 32], eax
    jmp .lp
.cid:
    mov ecx, 15
    cmp r13, rcx
    cmovb rcx, r13
    lea rdi, [rsp + 36]
    mov rsi, r12
    push rcx
    rep movsb
    pop rcx
    mov byte [rsp + 36 + rcx], 0
    jmp .lp
.priv:
    mov [rsp + 56], r12
    mov [rsp + 64], r13
    jmp .lp
.enc:
    mov dword [rsp + 72], 1
    jmp .lp
.delay:
    mov rdi, r12
    mov rsi, r13
    call be_uint
    mov [rsp + 80], rax
    mov dword [rsp + 88], 1
    jmp .lp
.done:
    cmp dword [rsp + 32], 2
    jne .skip
    mov eax, [rsp + 36]
    cmp eax, 0x55504F41           ; 'AOPU' wait A_OP = 41 5F 4F 50 little 0x504F5F41
    ; codec at rsp+36: A_OPUS
    cmp dword [rsp + 36], 0x504F5F41
    jne .skip
    cmp word [rsp + 40], 0x5355
    jne .skip
    cmp dword [rsp + 72], 0
    jne .bad
    cmp qword [rsp + 56], 0
    je .bad
    cmp qword [rsp + 64], 0
    je .bad
    mov rdi, rbx
    mov rsi, [rsp + 56]
    mov rdx, [rsp + 64]
    call parse_head
    test eax, eax
    jnz .bad
    cmp dword [rsp + 88], 0
    je .nodelay
    mov rdi, [rsp + 80]
    call ns_to_samp
    mov [rbx + W_PRESKIP], eax
.nodelay:
    mov rax, [rsp + 24]
    mov [rbx + W_TNO], rax
    mov dword [rbx + W_HAVE], 1
    mov eax, 1
    jmp .leave
.skip:
    xor eax, eax
    jmp .leave
.badpop:
    add rsp, 32
.bad:
    mov eax, -1
    jmp .leave
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=p rdx=n
take_block:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    cmp r13, 4
    jb .ok
    movzx eax, byte [r12]
    test eax, eax
    jz .badn
    mov ecx, 1
    mov dl, 0x80
.tl:
    test al, dl
    jnz .tg
    inc ecx
    shr dl, 1
    cmp ecx, 8
    jbe .tl
    jmp .badn
.tg:
    cmp ecx, 8
    ja .badn
    cmp rcx, r13
    jae .badn
    movzx eax, dl
    dec eax
    movzx r14d, byte [r12]
    and r14d, eax
    mov esi, 1
.tmore:
    cmp esi, ecx
    jae .tdone
    shl r14, 8
    movzx eax, byte [r12 + rsi]
    or r14, rax
    inc esi
    jmp .tmore
.tdone:
    cmp r14, [rbx + W_TNO]
    jne .ok
    mov rdi, rbx
    lea rsi, [r12 + rcx]
    mov rdx, r13
    sub rdx, rcx
    call block_frames
    jmp .leave
.ok:
    xor eax, eax
    jmp .leave
.badn:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_trackn]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w
trim_live:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r13, rdi
    cmp dword [r13 + W_LIVE], 0
    je .leave
    mov r14, [r13 + W_DXPOS]
    test r14, r14
    jz .blob
    mov r15, [r13 + W_FILEN]
    cmp r14, r15
    jbe .fok
    mov r14, r15
.fok:
    test r14, r14
    jz .blob
    mov rdi, [r13 + W_FILE]
    test rdi, rdi
    jz .blob
    mov rcx, r15
    sub rcx, r14
    mov rsi, rdi
    add rsi, r14
    test rcx, rcx
    jz .fset
    cld
    rep movsb
.fset:
    sub r15, r14
    mov [r13 + W_FILEN], r15
    mov qword [r13 + W_DXPOS], 0
.blob:
    mov r12, [r13 + W_BLOBN]
    mov rbx, [r13 + W_PKTI]
.bloop:
    cmp rbx, [r13 + W_PKTN]
    jae .bdone
    imul rax, rbx, PKT_SIZE
    add rax, [r13 + W_PKTS]
    cmp dword [rax + P_LEN], 0
    je .bnxt
    mov rdx, [rax + P_OFF]
    cmp rdx, r12
    jae .bnxt
    mov r12, rdx
.bnxt:
    inc rbx
    jmp .bloop
.bdone:
    mov r14, [r13 + W_BLOBN]
    test r12, r12
    jz .zcons
    cmp r12, r14
    jb .shift
    mov qword [r13 + W_BLOBN], 0
    jmp .zcons
.shift:
    mov rcx, r14
    sub rcx, r12
    mov rdi, [r13 + W_BLOB]
    test rdi, rdi
    jz .setbn
    mov rsi, rdi
    add rsi, r12
    test rcx, rcx
    jz .setbn
    cld
    rep movsb
.setbn:
    sub r14, r12
    mov [r13 + W_BLOBN], r14
    mov rbx, [r13 + W_PKTI]
.aloop:
    cmp rbx, [r13 + W_PKTN]
    jae .zcons
    imul rax, rbx, PKT_SIZE
    add rax, [r13 + W_PKTS]
    mov rdx, [rax + P_OFF]
    cmp rdx, r12
    jb .anxt
    sub rdx, r12
    mov [rax + P_OFF], rdx
.anxt:
    inc rbx
    jmp .aloop
.zcons:
    xor ebx, ebx
.zloop:
    cmp rbx, [r13 + W_PKTI]
    jae .compact
    cmp rbx, [r13 + W_PKTN]
    jae .compact
    imul rax, rbx, PKT_SIZE
    add rax, [r13 + W_PKTS]
    mov qword [rax + P_OFF], 0
    mov dword [rax + P_LEN], 0
    inc rbx
    jmp .zloop
.compact:
    mov rbx, [r13 + W_PKTI]
    test rbx, rbx
    jz .leave
    mov rax, [r13 + W_PKTS]
    test rax, rax
    jz .leave
    mov r12, [r13 + W_PKTN]
    xor r14, r14
    cmp r12, rbx
    jbe .setn
    mov r14, r12
    sub r14, rbx
    mov rdi, rax
    mov rsi, rax
    imul rcx, rbx, PKT_SIZE
    add rsi, rcx
    imul rcx, r14, PKT_SIZE
    test rcx, rcx
    jz .setn
    cld
    rep movsb
.setn:
    mov [r13 + W_PKTN], r14
    mov qword [r13 + W_PKTI], 0
    mov rax, [r13 + W_DONE]
    cmp rax, rbx
    jb .done0
    sub rax, rbx
    mov [r13 + W_DONE], rax
    jmp .leave
.done0:
    mov qword [r13 + W_DONE], 0
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=host rsi=rd -> eax 0/1
is_live:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    mov r12, rdi
    cmp dword [r12 + H_SIZE], HOST_MIN
    jb .no
    mov rax, [r12 + H_INPUT_FLAGS]
    test rax, rax
    jz .no
    mov rdi, [r12 + H_USER]
    call rax
    test eax, INPUT_SEEKABLE
    jnz .no
    mov eax, 1
    jmp .leave
.no:
    xor eax, eax
.leave:
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w -> eax
pull:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    mov r12, rdi
    cmp dword [r12 + W_PULLEOF], 0
    jne .eof
    mov r14, [r12 + W_FILE]
    mov r15, [r12 + W_FILECAP]
    mov rbx, [r12 + W_FILEN]
    test r14, r14
    jnz .have
    mov r15, 4096
    mov r11, [r12 + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, r15
    call [r11 + H_ALLOC]
    test rax, rax
    jz .nomem
    mov r14, rax
    mov [r12 + W_FILE], rax
    mov [r12 + W_FILECAP], r15
.have:
    cmp rbx, r15
    jne .rd
    mov eax, W_MAX_FILE
    cmp rbx, rax
    jae .lim
    mov rax, r15
    add rax, rax
    jc .lim
    mov r15, rax
    mov r11, [r12 + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, r14
    mov rdx, r15
    call [r11 + H_REALLOC]
    test rax, rax
    jz .nomem
    mov r14, rax
    mov [r12 + W_FILE], rax
    mov [r12 + W_FILECAP], r15
.rd:
    mov r11, [r12 + W_HOST]
    mov rdi, [r11 + H_USER]
    mov rsi, [r12 + W_RD]
    mov rdx, r14
    add rdx, rbx
    mov rcx, r15
    sub rcx, rbx
    call [r11 + H_READ]
    test rax, rax
    js .rderr
    jz .gotend
    add rbx, rax
    mov [r12 + W_FILEN], rbx
    xor eax, eax
    jmp .leave
.gotend:
    mov dword [r12 + W_PULLEOF], 1
.eof:
    mov eax, EOF_OK
    jmp .leave
.lim:
    mov rdi, r12
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_file]
    call oerr
    jmp .leave
.nomem:
    mov rdi, r12
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
    jmp .leave
.rderr:
    cmp eax, E_WOULD_BLOCK
    je .leave
    mov r15, rax
    mov rdi, r12
    mov esi, r15d
    lea rdx, [rel err_read]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w -> eax
live_more:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    mov r12, rdi
    call pull
    cmp eax, E_WOULD_BLOCK
    je .leave
    test eax, eax
    jz .dx
    cmp eax, EOF_OK
    jne .leave
.dx:
    mov rdi, r12
    call demux
    test eax, eax
    jnz .leave
    mov rdi, r12
    call finish_pkts
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w
demux:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8 + 48
    ; mm at rsp
    mov rbx, rdi
    mov rax, [rbx + W_FILE]
    mov [rsp], rax
    mov rax, [rbx + W_FILEN]
    mov [rsp + 8], rax
    mov rax, [rbx + W_DXPOS]
    mov [rsp + 16], rax
    cmp qword [rbx + W_TSCALE], 0
    jne .lp
    mov qword [rbx + W_TSCALE], 1000000
.lp:
    mov rax, [rsp + 16]
    cmp rax, [rsp + 8]
    jae .end
    mov r12, rax
    sub rsp, 32
    lea rdi, [rsp + 32]
    lea rsi, [rsp]
    lea rdx, [rsp + 8]
    lea rcx, [rsp + 16]
    lea r8, [rsp + 24]
    call mm_next
    test eax, eax
    jz .truncpop
    mov r12d, [rsp]               ; id
    mov r13, [rsp + 8]            ; data
    mov r14, [rsp + 16]           ; size
    mov r15d, [rsp + 24]          ; unk
    add rsp, 32
    cmp r12d, ID_SEGMENT
    je .nest
    cmp r12d, ID_CLUSTER
    je .nest
    cmp r12d, ID_BLOCKGROUP
    je .nest
    cmp r12d, ID_INFO
    je .nest
    test r15d, r15d
    jnz .unksz
    cmp r12d, ID_TSCALE
    je .ts
    cmp r12d, ID_TRACKS
    je .tracks
    cmp r12d, ID_SIMPLEBLOCK
    je .blk
    cmp r12d, ID_BLOCK
    je .blk
    cmp r12d, ID_DISCARD
    je .disc
    cmp r12d, ID_TITLE
    je .title
    cmp r12d, ID_TAGS
    je .tags
    jmp .lp
.nest:
    mov rax, [rsp]
    sub r13, rax
    mov [rsp + 16], r13
    jmp .lp
.ts:
    mov rdi, r13
    mov rsi, r14
    call be_uint
    test rax, rax
    jz .lp
    mov [rbx + W_TSCALE], rax
    jmp .lp
.tracks:
    ; nested mm of Tracks payload
    mov [rsp + 24], r13
    mov [rsp + 32], r14
    mov qword [rsp + 40], 0
.tlp:
    mov rax, [rsp + 40]
    cmp rax, [rsp + 32]
    jae .lp
    sub rsp, 32
    lea rdi, [rsp + 32 + 24]
    lea rsi, [rsp]
    lea rdx, [rsp + 8]
    lea rcx, [rsp + 16]
    lea r8, [rsp + 24]
    call mm_next
    test eax, eax
    jz .tpop
    cmp dword [rsp + 24], 0
    jne .tpop
    mov eax, [rsp]
    mov r8, [rsp + 8]
    mov r9, [rsp + 16]
    add rsp, 32
    cmp eax, ID_TRACKENTRY
    jne .tlp
    cmp dword [rbx + W_HAVE], 0
    jne .tlp
    mov rdi, rbx
    mov rsi, r8
    mov rdx, r9
    call parse_track
    cmp eax, 0
    jl .badtrack
    jmp .tlp
.tpop:
    add rsp, 32
    jmp .lp
.blk:
    cmp dword [rbx + W_HAVE], 0
    je .lp
    cmp r14, 4
    jb .lp
    mov rax, 1
    shl rax, 24
    cmp r14, rax
    ja .lp
    mov rdi, rbx
    mov rsi, r13
    mov rdx, r14
    call take_block
    test eax, eax
    jnz .leave
    jmp .lp
.disc:
    ; signed be
    mov rdi, r13
    mov rsi, r14
    call be_uint
    test r14, r14
    jz .lp
    movzx ecx, byte [r13]
    test cl, 0x80
    jnz .lp                       ; negative -> ignore
    mov rdi, rax
    call ns_to_samp
    mov [rbx + W_DISCARD], eax
    jmp .lp
.title:
    mov rdi, rbx
    lea rsi, [rel s_title]
    call has_field
    test eax, eax
    jnz .lp
    mov rdi, rbx
    lea rsi, [rel s_title]
    mov edx, 5
    mov rcx, r13
    mov r8, r14
    call add_cmt
    test eax, eax
    jnz .leave
    jmp .lp
.tags:
    mov rdi, rbx
    mov rsi, r13
    mov rdx, r14
    call parse_mkv_tags
    test eax, eax
    jnz .leave
    jmp .lp
.truncpop:
    add rsp, 32
    mov [rsp + 16], r12
    lea rdi, [rsp]
    mov esi, 1
    call mm_vint
    cmp rax, -1
    je .wait
    cmp eax, ID_SEGMENT
    je .enter
    cmp eax, ID_CLUSTER
    je .enter
    cmp eax, ID_INFO
    je .enter
    mov [rsp + 16], r12
    jmp .wait
.enter:
    lea rdi, [rsp]
    xor esi, esi
    call mm_vint
    cmp rax, -1
    je .entfail
    jmp .lp
.entfail:
    mov [rsp + 16], r12
.wait:
    mov [rbx + W_DXPOS], r12
    cmp dword [rbx + W_LIVE], 0
    je .tseek
    cmp dword [rbx + W_PULLEOF], 0
    jne .tseek
    mov rdi, rbx
    call trim_live
    xor eax, eax
    jmp .leave
.tseek:
    cmp dword [rbx + W_HAVE], 0
    je .trunc
    cmp qword [rbx + W_PKTN], 0
    jne .end
.trunc:
    mov rdi, rbx
    mov esi, E_TRUNC
    lea rdx, [rel err_ebml]
    call oerr
    jmp .leave
.unksz:
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_unk]
    call oerr
    jmp .leave
.badtrack:
    mov eax, [rbx + W_PEND]
    test eax, eax
    jnz .leave
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_enc]
    call oerr
    jmp .leave
.end:
    mov rax, [rsp + 16]
    mov [rbx + W_DXPOS], rax
    cmp dword [rbx + W_LIVE], 0
    je .endchk
    mov rdi, rbx
    call trim_live
    xor eax, eax
    jmp .leave
.endchk:
    cmp dword [rbx + W_HAVE], 0
    je .nofmt
    cmp qword [rbx + W_PKTN], 0
    je .nofmt
    xor eax, eax
    jmp .leave
.nofmt:
    mov rdi, rbx
    mov esi, E_UNSUP_FMT
    lea rdx, [rel err_fmt]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w
finish_pkts:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 64 + PK_SIZE + 16
    and rsp, -16
    mov rbx, rdi
    mov r12, [rbx + W_DONE]
    xor r13, r13
    test r12, r12
    jz .seed
    cmp r12, [rbx + W_PKTN]
    ja .lp
    mov rax, r12
    dec rax
    imul rax, rax, PKT_SIZE
    add rax, [rbx + W_PKTS]
    mov r13, [rax + P_START]
    mov ecx, [rax + P_DUR]
    add r13, rcx
    jmp .lp
.seed:
    mov r13, [rbx + W_DURT]
.lp:
    cmp r12, [rbx + W_PKTN]
    jae .done
    imul rax, r12, PKT_SIZE
    add rax, [rbx + W_PKTS]
    mov r14, rax                  ; pkt
    mov ecx, [r14 + P_LEN]
    test ecx, ecx
    jnz .doparse
    mov r13, [r14 + P_START]
    mov eax, [r14 + P_DUR]
    add r13, rax
    inc r12
    jmp .lp
.doparse:
    mov r15, [rbx + W_BLOB]
    add r15, [r14 + P_OFF]
    mov [rsp], r15                ; q
    mov [rsp + 8], rcx            ; rem
    xor r8d, r8d                  ; silk
    mov r9d, -1                   ; n_out
    xor r10d, r10d                ; s
    mov [rsp + 16], r8
    mov [rsp + 24], r9
    mov [rsp + 32], r10
.sloop:
    mov eax, [rsp + 32]
    cmp eax, [rbx + W_STREAMS]
    jge .sok
    mov edi, [rbx + W_STREAMS]
    dec edi
    xor esi, esi
    cmp [rsp + 32], edi
    setl sil
    mov rdi, [rsp]
    mov rdx, [rsp + 8]
    lea rcx, [rsp + 48]
    ; esi already self
    mov rsi, rdx
    ; wait ABI: rdi=data rsi=len edx=self rcx=out
    ; I clobbered. reload.
    mov rdi, [rsp]
    mov rsi, [rsp + 8]
    mov edx, 0
    mov eax, [rbx + W_STREAMS]
    dec eax
    cmp [rsp + 32], eax
    setl dl
    lea rcx, [rsp + 48]
    call sauti_opus_packet_parse_asm
    test eax, eax
    jz .badp
    mov eax, [rsp + 48 + PK_FRAMES]
    imul eax, [rsp + 48 + PK_FSAMP]
    cmp dword [rsp + 24], -1
    jne .cmpn
    mov [rsp + 24], eax
    jmp .silk
.cmpn:
    cmp eax, [rsp + 24]
    jne .badp
.silk:
    movzx eax, byte [rsp + 48 + PK_TOC]
    shr eax, 3
    cmp eax, 16
    jae .cons
    mov dword [rsp + 16], 1
.cons:
    mov rax, [rsp + 48 + P_CONS]
    cmp rax, [rsp + 8]
    ja .badp
    add [rsp], rax
    sub [rsp + 8], rax
    inc dword [rsp + 32]
    jmp .sloop
.sok:
    cmp dword [rsp + 24], -1
    je .zdur
    mov eax, [rsp + 24]
    mov [r14 + P_DUR], eax
    jmp .st
.zdur:
    mov dword [r14 + P_DUR], 0
.badp:
    mov dword [r14 + P_DUR], 0
.st:
    mov [r14 + P_START], r13
    mov eax, [r14 + P_DUR]
    add r13, rax
    cmp dword [rsp + 16], 0
    je .ns
    mov dword [rbx + W_SILK], 1
.ns:
    inc r12
    jmp .lp
.done:
    mov rax, [rbx + W_PKTN]
    mov [rbx + W_DONE], rax
    mov [rbx + W_DURT], r13
    cmp dword [rbx + W_LIVE], 0
    je .calc
    cmp dword [rbx + W_PULLEOF], 0
    jne .calc
    cmp dword [rbx + W_DISCARD], 0
    jne .calc
    mov rax, -1
    mov [rbx + W_TOTAL], rax
    xor eax, eax
    jmp .ret
.calc:
    mov eax, [rbx + W_PRESKIP]
    add eax, [rbx + W_DISCARD]
    mov ecx, eax
    mov rax, r13
    cmp rax, rcx
    ja .tot
    xor eax, eax
    jmp .setw
.tot:
    sub rax, rcx
.setw:
    mov [rbx + W_TOTAL], rax
    xor eax, eax
.ret:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=first rdx=skip
rewind_w:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov rax, [rbx + W_DECS]
    test rax, rax
    jz .onedec
    xor r8d, r8d
.rl:
    cmp r8d, [rbx + W_NSTREAMS]
    jae .did
    mov rdi, [rax + r8 * 8]
    test rdi, rdi
    jz .rn
    push rax
    push r8
    sub rsp, 8
    call sauti_opus_decoder_reset_asm
    add rsp, 8
    pop r8
    pop rax
.rn:
    inc r8d
    jmp .rl
.onedec:
    mov rdi, [rbx + W_DEC]
    test rdi, rdi
    jz .did
    call sauti_opus_decoder_reset_asm
.did:
    mov [rbx + W_PKTI], r12
    mov [rbx + W_SKIP], r13
    mov qword [rbx + W_PCMN], 0
    mov qword [rbx + W_PCMI], 0
    mov dword [rbx + W_PEND], 0
    mov edi, [rbx + W_GAINQ]
    call sauti_opus_ogg_gain_of_asm
    movss [rbx + W_GAIN], xmm0
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w
setup:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 8
    mov rbx, rdi
    mov eax, [rbx + W_STREAMS]
    shl eax, 16
    or eax, [rbx + W_COUPLED]
    mov r12d, eax                 ; sig
    cmp qword [rbx + W_DECS], 0
    je .new
    cmp [rbx + W_DECCH], r12d
    je .rew
    ; free old
    xor r13d, r13d
.fr:
    cmp r13d, [rbx + W_NSTREAMS]
    jae .fd
    mov rax, [rbx + W_DECS]
    mov rdi, [rax + r13 * 8]
    test rdi, rdi
    jz .fn
    call sauti_opus_decoder_free_asm
.fn:
    inc r13d
    jmp .fr
.fd:
    mov r11, [rbx + W_HOST]
    mov rax, [r11 + H_FREE]
    mov rdi, [r11 + H_USER]
    mov rsi, [rbx + W_DECS]
    call rax
    mov qword [rbx + W_DECS], 0
    mov qword [rbx + W_DEC], 0
.new:
    cmp dword [rbx + W_STREAMS], 1
    jl .nomem
    mov eax, [rbx + W_STREAMS]
    mov [rbx + W_NSTREAMS], eax
    mov r11, [rbx + W_HOST]
    mov rax, [r11 + H_ALLOC]
    mov rdi, [r11 + H_USER]
    mov esi, [rbx + W_STREAMS]
    shl rsi, 3
    call rax
    test rax, rax
    jz .nomem
    mov [rbx + W_DECS], rax
    mov ecx, [rbx + W_STREAMS]
    xor edx, edx
.z:
    test ecx, ecx
    jz .mk
    mov qword [rax + rdx * 8], 0
    inc edx
    dec ecx
    jmp .z
.mk:
    xor r13d, r13d
.mkloop:
    cmp r13d, [rbx + W_STREAMS]
    jge .mkdone
    xor edi, edi
    inc edi
    cmp r13d, [rbx + W_COUPLED]
    jae .mono
    inc edi
.mono:
    lea rsi, [rbx + W_MEM]
    call sauti_opus_decoder_new_asm
    test rax, rax
    jz .nomem
    mov rcx, [rbx + W_DECS]
    mov [rcx + r13 * 8], rax
    inc r13d
    jmp .mkloop
.mkdone:
    mov rax, [rbx + W_DECS]
    mov rax, [rax]
    mov [rbx + W_DEC], rax
    mov [rbx + W_DECCH], r12d
.rew:
    mov qword [rbx + W_OUT], 0
    mov rdi, rbx
    xor esi, esi
    mov edx, [rbx + W_PRESKIP]
    call rewind_w
    xor eax, eax
    jmp .leave
.nomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.leave:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w esi=s edx=n ecx=sch
mix_stream:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rbx, rdi
    mov r12d, esi
    mov r13d, edx
    mov r14d, ecx
    xor r15d, r15d                ; c
.clp:
    cmp r15d, [rbx + W_CH]
    jge .done
    movzx eax, byte [rbx + W_MAP + r15]
    cmp al, 255
    je .next
    mov ecx, [rbx + W_COUPLED]
    add ecx, ecx
    cmp eax, ecx
    jae .mono
    xor edx, edx
    mov ecx, 2
    div ecx                       ; eax=stream edx=ch
    jmp .chk
.mono:
    mov ecx, [rbx + W_COUPLED]
    add ecx, ecx
    sub eax, ecx
    add eax, [rbx + W_COUPLED]
    xor edx, edx
.chk:
    cmp eax, r12d
    jne .next
    ; copy n samples: pcm[t*ch+c] = pcm_ms[t*sch+ch]
    xor ecx, ecx
    mov r8, [rbx + W_PCM]
    mov r9, [rbx + W_PCMMS]
    mov r10d, [rbx + W_CH]
.tlp:
    cmp ecx, r13d
    jge .next
    mov eax, ecx
    imul eax, r14d
    add eax, edx
    movss xmm0, [r9 + rax * 4]
    mov eax, ecx
    imul eax, r10d
    add eax, r15d
    movss [r8 + rax * 4], xmm0
    inc ecx
    jmp .tlp
.next:
    inc r15d
    jmp .clp
.done:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rdi=w rsi=data rdx=len -> eax n
decode_ms:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8 + PK_SIZE + 16
    and rsp, -16
    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov r14d, -1                  ; n_out
    xor r15d, r15d                ; s
    cmp qword [rbx + W_DECS], 0
    je .fail
    cmp qword [rbx + W_PCMMS], 0
    je .fail
    cmp qword [rbx + W_PCM], 0
    je .fail
.lp:
    cmp r15d, [rbx + W_STREAMS]
    jge .ok
    mov edi, [rbx + W_STREAMS]
    dec edi
    xor edx, edx
    cmp r15d, edi
    setl dl
    mov rdi, r12
    mov rsi, r13
    lea rcx, [rsp]
    call sauti_opus_packet_parse_asm
    test eax, eax
    jz .fail
    mov rax, [rbx + W_DECS]
    mov rdi, [rax + r15 * 8]
    mov rsi, rsp
    mov rdx, [rbx + W_PCMMS]
    call sauti_opus_decoder_decode_asm
    test eax, eax
    jle .fail
    cmp r14d, -1
    jne .same
    mov r14d, eax
    ; memset pcm
    mov ecx, [rbx + W_CH]
    imul ecx, r14d
    shl ecx, 2
    mov rdi, [rbx + W_PCM]
    xor eax, eax
    rep stosb
    jmp .mix
.same:
    cmp eax, r14d
    jne .fail
.mix:
    xor ecx, ecx
    inc ecx
    cmp r15d, [rbx + W_COUPLED]
    jae .sch
    inc ecx
.sch:
    mov rdi, rbx
    mov esi, r15d
    mov edx, r14d
    call mix_stream
    mov rax, [rsp + P_CONS]
    cmp rax, r13
    ja .fail
    add r12, rax
    sub r13, rax
    inc r15d
    jmp .lp
.ok:
    cmp r14d, -1
    je .fail
    mov eax, r14d
    jmp .leave
.fail:
    xor eax, eax
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w esi=n
downmix_pcm:
    push rbx
    push r12
    push r13
    mov rbx, rdi
    mov r12d, esi
    cmp dword [rbx + W_DOWNMIX], 0
    je .d
    mov eax, [rbx + W_CH]
    cmp eax, 2
    jle .d
    test r12d, r12d
    jle .d
    cmp qword [rbx + W_PCM], 0
    je .d
    cmp dword [rbx + W_FAM], 1
    jne .fold
    cmp eax, 3
    jl .fold
    cmp eax, 8
    jg .fold
    ; ITU matrix
    mov ecx, eax
    sub ecx, 3
    shl ecx, 6                    ; *64 = 8*2*4
    lea r13, [rel dm_coef]
    add r13, rcx
    xor r8d, r8d                  ; t
    mov r9, [rbx + W_PCM]
    mov r10d, [rbx + W_CH]
.titu:
    cmp r8d, r12d
    jge .d
    xorps xmm0, xmm0
    xorps xmm1, xmm1
    xor ecx, ecx
.citu:
    cmp ecx, r10d
    jge .witu
    mov eax, r8d
    imul eax, r10d
    add eax, ecx
    movss xmm2, [r9 + rax * 4]
    movss xmm3, [r13 + rcx * 8]
    mulss xmm3, xmm2
    addss xmm0, xmm3
    movss xmm3, [r13 + rcx * 8 + 4]
    mulss xmm3, xmm2
    addss xmm1, xmm3
    inc ecx
    jmp .citu
.witu:
    mov eax, r8d
    add eax, eax
    movss [r9 + rax * 4], xmm0
    movss [r9 + rax * 4 + 4], xmm1
    inc r8d
    jmp .titu
.fold:
    ; even/odd equal power of non-silent
    xor ecx, ecx
    xor r8d, r8d                  ; nL
    xor r9d, r9d                  ; nR
.cnt:
    cmp ecx, [rbx + W_CH]
    jge .sc
    movzx eax, byte [rbx + W_MAP + rcx]
    cmp al, 255
    je .cn
    test ecx, 1
    jnz .nr
    inc r8d
    jmp .cn
.nr:
    inc r9d
.cn:
    inc ecx
    jmp .cnt
.sc:
    ; sL = 1/sqrt(nL)
    pxor xmm4, xmm4
    pxor xmm5, xmm5
    test r8d, r8d
    jz .sr
    cvtsi2ss xmm4, r8d
    sqrtss xmm4, xmm4
    movss xmm0, [rel f1]
    divss xmm0, xmm4
    movss xmm4, xmm0
.sr:
    test r9d, r9d
    jz .go
    cvtsi2ss xmm5, r9d
    sqrtss xmm5, xmm5
    movss xmm0, [rel f1]
    divss xmm0, xmm5
    movss xmm5, xmm0
.go:
    xor r8d, r8d
    mov r10, [rbx + W_PCM]
    mov r11d, [rbx + W_CH]
.tf:
    cmp r8d, r12d
    jge .d
    xorps xmm0, xmm0
    xorps xmm1, xmm1
    xor ecx, ecx
.cf:
    cmp ecx, r11d
    jge .wf
    movzx eax, byte [rbx + W_MAP + rcx]
    cmp al, 255
    je .cfn
    mov eax, r8d
    imul eax, r11d
    add eax, ecx
    movss xmm2, [r10 + rax * 4]
    test ecx, 1
    jnz .rch
    mulss xmm2, xmm4
    addss xmm0, xmm2
    jmp .cfn
.rch:
    mulss xmm2, xmm5
    addss xmm1, xmm2
.cfn:
    inc ecx
    jmp .cf
.wf:
    mov eax, r8d
    add eax, eax
    movss [r10 + rax * 4], xmm0
    movss [r10 + rax * 4 + 4], xmm1
    inc r8d
    jmp .tf
.d:
    pop r13
    pop r12
    pop rbx
    ret

sauti_opus_webm_produce_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 8 + PK_SIZE + 16
    and rsp, -16
    mov rbx, rdi
.loop:
    cmp dword [rbx + W_LIVE], 0
    je .ntrim
    mov rdi, rbx
    call trim_live
.ntrim:
    mov rax, [rbx + W_PKTI]
    cmp rax, [rbx + W_PKTN]
    jae .eof
    mov ecx, PKT_SIZE
    mul rcx
    add rax, [rbx + W_PKTS]
    mov r12, rax
    cmp dword [r12 + P_DUR], 0
    jne .go
    inc qword [rbx + W_PKTI]
    jmp .loop
.go:
    inc qword [rbx + W_PKTI]
    cmp dword [rbx + W_FAM], 0
    je .fam0
    mov rdi, rbx
    mov rsi, [rbx + W_BLOB]
    add rsi, [r12 + P_OFF]
    mov edx, [r12 + P_LEN]
    call decode_ms
    jmp .got
.fam0:
    mov rdi, [rbx + W_BLOB]
    add rdi, [r12 + P_OFF]
    mov esi, [r12 + P_LEN]
    xor edx, edx
    mov rcx, rsp
    call sauti_opus_packet_parse_asm
    test eax, eax
    jz .loop
    mov rdi, [rbx + W_DEC]
    mov rsi, rsp
    mov rdx, [rbx + W_PCM]
    call sauti_opus_decoder_decode_asm
.got:
    test eax, eax
    jle .bad
    mov r13d, eax
    mov rdi, [rbx + W_PCM]
    mov esi, [rbx + W_CH]
    imul esi, r13d
    movss xmm0, [rbx + W_GAIN]
    call sauti_opus_ogg_apply_gain_asm
    mov rdi, rbx
    mov esi, r13d
    call downmix_pcm
    mov eax, r13d
    cmp rax, [rbx + W_SKIP]
    jbe .skall
    mov rax, [rbx + W_SKIP]
.skall:
    sub [rbx + W_SKIP], rax
    mov [rbx + W_PCMI], rax
    mov [rbx + W_PCMN], r13
    cmp rax, r13
    jb .ok
    jmp .loop
.ok:
    xor eax, eax
    jmp .leave
.eof:
    cmp dword [rbx + W_LIVE], 0
    je .realeof
    cmp dword [rbx + W_PULLEOF], 0
    jne .realeof
    mov rdi, rbx
    call live_more
    cmp eax, E_WOULD_BLOCK
    je .leave
    test eax, eax
    jz .loop
    cmp eax, EOF_OK
    je .loop
    jmp .leave
.realeof:
    mov eax, EOF_OK
    jmp .leave
.bad:
    mov rdi, rbx
    mov esi, E_CORRUPT
    lea rdx, [rel err_pkt]
    call oerr
.leave:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=info
sauti_opus_webm_fill_info_asm:
    push rbx
    push r12
    mov rbx, rdi
    mov r12, rsi
    mov rdi, r12
    xor eax, eax
    mov ecx, INFO_SIZE
    rep stosb
    mov dword [r12], INFO_SIZE
    mov dword [r12 + 4], 48000
    mov eax, [rbx + W_CH]
    cmp dword [rbx + W_DOWNMIX], 0
    je .ch
    cmp eax, 2
    jle .ch
    mov eax, 2
.ch:
    mov [r12 + 8], eax
    cmp dword [rbx + W_LIVE], 0
    je .seekfl
    mov dword [r12 + 12], STREAM_LIVE_FL
    jmp .mask0
.seekfl:
    mov dword [r12 + 12], STREAM_FLAGS
.mask0:
    cmp eax, 1
    je .mono
    cmp eax, 2
    je .st
    xor edx, edx
    jmp .mask
.mono:
    mov edx, LAYOUT_MONO
    jmp .mask
.st:
    mov edx, LAYOUT_STEREO
.mask:
    mov [r12 + 16], rdx
    mov dword [r12 + 24], FMT_F32
    cmp dword [rbx + W_LIVE], 0
    je .tot
    mov rax, -1
    mov [r12 + 32], rax
    mov eax, [rbx + W_PRESKIP]
    mov [r12 + 40], rax
    mov qword [r12 + 48], 0
    jmp .nbr
.tot:
    mov rax, [rbx + W_TOTAL]
    mov [r12 + 32], rax
    mov eax, [rbx + W_PRESKIP]
    mov [r12 + 40], rax
    mov eax, [rbx + W_DISCARD]
    mov [r12 + 48], rax
    cmp qword [rbx + W_DURT], 0
    je .nbr
    cmp qword [rbx + W_FILEN], 0
    je .nbr
    mov rax, [rbx + W_FILEN]
    shl rax, 3
    mov ecx, 48000
    mul rcx
    mov rcx, [rbx + W_DURT]
    xor edx, edx
    div rcx
    mov [r12 + 56], eax
.nbr:
    mov dword [r12 + 64], 0x7375706F
    mov byte [r12 + 68], 0
    mov dword [r12 + 96], 0x7375704F
    mov byte [r12 + 100], 0
    mov dword [r12 + 128], 0x6D626577
    mov byte [r12 + 132], 0
    pop r12
    pop rbx
    ret

sauti_opus_webm_read_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi                  ; dst
    mov r13, rdx                  ; dst_frames
    mov r14, rcx                  ; frames*
    mov qword [r14], 0
    cmp dword [rbx + W_PEND], 0
    je .go
    mov eax, [rbx + W_PEND]
    jmp .leave
.go:
    xor r15, r15                  ; done
.loop:
    cmp r15, r13
    jae .ok
    mov rax, [rbx + W_PCMI]
    cmp rax, [rbx + W_PCMN]
    jb .copy
    mov rax, [rbx + W_OUT]
    cmp rax, [rbx + W_TOTAL]
    jb .prod
    test r15, r15
    jz .eof
    jmp .ok
.prod:
    mov rdi, rbx
    call sauti_opus_webm_produce_asm
    cmp eax, EOF_OK
    je .peof
    test eax, eax
    jz .loop
    cmp eax, E_WOULD_BLOCK
    je .wb
    mov [rbx + W_PEND], eax
    test r15, r15
    jz .leave
    jmp .ok
.wb:
    test r15, r15
    jz .leave
    jmp .ok
.peof:
    test r15, r15
    jz .eof
    jmp .ok
.copy:
    mov rax, [rbx + W_PCMN]
    sub rax, [rbx + W_PCMI]
    mov rcx, [rbx + W_TOTAL]
    sub rcx, [rbx + W_OUT]
    cmp rax, rcx
    cmova rax, rcx
    mov rcx, r13
    sub rcx, r15
    cmp rcx, rax
    cmovb rax, rcx                ; take
    ; ch
    mov ecx, [rbx + W_CH]
    cmp dword [rbx + W_DOWNMIX], 0
    je .ch
    cmp ecx, 2
    jle .ch
    mov ecx, 2
.ch:
    ; memcpy dst+done*ch, pcm+pcmi*ch, take*ch*4
    mov r8, rax
    imul r8, rcx
    shl r8, 2
    mov rdi, r15
    imul rdi, rcx
    shl rdi, 2
    add rdi, r12
    mov rsi, [rbx + W_PCMI]
    imul rsi, rcx
    shl rsi, 2
    add rsi, [rbx + W_PCM]
    mov rcx, r8
    push rax
    rep movsb
    pop rax
    add [rbx + W_PCMI], rax
    add [rbx + W_OUT], rax
    add r15, rax
    mov rax, [rbx + W_OUT]
    cmp rax, [rbx + W_TOTAL]
    jb .loop
    mov rax, [rbx + W_PCMN]
    mov [rbx + W_PCMI], rax
    jmp .loop
.ok:
    mov [r14], r15
    xor eax, eax
    jmp .leave
.eof:
    mov eax, EOF_OK
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

sauti_opus_webm_seek_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r12, rsi                  ; frame
    mov r15, rcx                  ; actual
    cmp dword [rbx + W_LIVE], 0
    je .skok
    mov eax, E_NOT_SEEK
    jmp .leave
.skok:
    cmp r12, [rbx + W_TOTAL]
    ja .oor
    mov r13, r12
    mov eax, [rbx + W_PRESKIP]
    add r13, rax                  ; target = frame + preskip (uint32)
    mov eax, W_PREROLL_CELT
    cmp dword [rbx + W_SILK], 0
    je .pr
    mov eax, W_PREROLL_SILK
.pr:
    mov r14, r13
    cmp r14, rax
    ja .sub
    xor r14, r14
    jmp .bs
.sub:
    sub r14, rax                  ; from
.bs:
    xor r8, r8                    ; lo
    mov r9, [rbx + W_PKTN]        ; hi
    xor r10, r10                  ; i0
.blp:
    cmp r8, r9
    jae .bdone
    mov r11, r9
    sub r11, r8
    shr r11, 1
    add r11, r8                   ; mid
    imul rax, r11, PKT_SIZE
    add rax, [rbx + W_PKTS]
    mov rax, [rax + P_START]
    cmp rax, r14
    ja .bhi
    mov r10, r11                  ; i0 = mid
    lea r8, [r11 + 1]
    jmp .blp
.bhi:
    mov r9, r11
    jmp .blp
.bdone:
    cmp r10, [rbx + W_PKTN]
    jb .iok
    cmp qword [rbx + W_PKTN], 0
    je .iok
    mov r10, [rbx + W_PKTN]
    dec r10
.iok:
    mov [rbx + W_OUT], r12
    imul rax, r10, PKT_SIZE
    add rax, [rbx + W_PKTS]
    mov rdx, [rax + P_START]
    mov rax, r13
    xor ecx, ecx
    cmp rax, rdx
    jbe .sk0
    sub rax, rdx
    mov rcx, rax
.sk0:
    mov rdi, rbx
    mov rsi, r10
    mov rdx, rcx
    call rewind_w
    test r15, r15
    jz .ok
    mov [r15], r12
.ok:
    xor eax, eax
    jmp .leave
.oor:
    mov eax, E_OUT_RANGE
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

sauti_opus_webm_free_all_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    sub rsp, 8
    mov rbx, rdi
    test rbx, rbx
    jz .leave
    mov r12, [rbx + W_HOST]
    mov rax, [rbx + W_DECS]
    test rax, rax
    jz .oned
    xor r13d, r13d
.fl:
    cmp r13d, [rbx + W_NSTREAMS]
    jae .fd
    mov rax, [rbx + W_DECS]
    mov rdi, [rax + r13 * 8]
    test rdi, rdi
    jz .fn
    call sauti_opus_decoder_free_asm
.fn:
    inc r13d
    jmp .fl
.fd:
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_DECS]
    call rax
    jmp .pcm
.oned:
    mov rdi, [rbx + W_DEC]
    test rdi, rdi
    jz .pcm
    call sauti_opus_decoder_free_asm
.pcm:
    mov rsi, [rbx + W_PCMMS]
    test rsi, rsi
    jz .p2
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.p2:
    mov rsi, [rbx + W_PCM]
    test rsi, rsi
    jz .p3
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.p3:
    mov rsi, [rbx + W_FILE]
    test rsi, rsi
    jz .p4
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.p4:
    mov rsi, [rbx + W_BLOB]
    test rsi, rsi
    jz .p5
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.p5:
    mov rsi, [rbx + W_PKTS]
    test rsi, rsi
    jz .pcmt
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.pcmt:
    xor r13d, r13d
.fc:
    cmp r13d, [rbx + W_NCMT]
    jge .fcd
    mov rax, [rbx + W_CMT]
    test rax, rax
    jz .fcd
    mov rsi, [rax + r13 * 8]
    test rsi, rsi
    jz .fcn
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.fcn:
    inc r13d
    jmp .fc
.fcd:
    mov rsi, [rbx + W_CMT]
    test rsi, rsi
    jz .p6
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    call rax
.p6:
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, rbx
    call rax
.leave:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=w rsi=rd
load_file:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov rbx, rdi
    mov r15, rsi
    mov r12, [rbx + W_HOST]
    mov r13, 4096
    xor r14, r14
    mov rax, [r12 + H_ALLOC]
    mov rdi, [r12 + H_USER]
    mov rsi, r13
    call rax
    test rax, rax
    jz .nomem
    mov r8, rax                   ; buf in r8? caller saved. use [rbx+W_FILE] as we go
    mov [rbx + W_FILE], rax
.lp:
    cmp r14, r13
    jne .rd
    mov eax, W_MAX_FILE
    cmp r14, rax
    jae .lim
    add r13, r13
    mov rax, [r12 + H_REALLOC]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_FILE]
    mov rdx, r13
    call rax
    test rax, rax
    jz .freenomem
    mov [rbx + W_FILE], rax
.rd:
    mov rax, [r12 + H_READ]
    mov rdi, [r12 + H_USER]
    mov rsi, r15
    mov rdx, [rbx + W_FILE]
    add rdx, r14
    mov rcx, r13
    sub rcx, r14
    call rax
    test rax, rax
    js .io
    jz .eof
    add r14, rax
    jmp .lp
.eof:
    test r14, r14
    jz .empty
    mov [rbx + W_FILEN], r14
    mov [rbx + W_FILECAP], r13
    xor eax, eax
    jmp .leave
.io:
    mov r13, rax
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_FILE]
    call rax
    mov qword [rbx + W_FILE], 0
    mov rdi, rbx
    mov esi, r13d
    lea rdx, [rel err_read]
    call oerr
    jmp .leave
.empty:
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_FILE]
    call rax
    mov qword [rbx + W_FILE], 0
    mov rdi, rbx
    mov esi, E_TRUNC
    lea rdx, [rel err_empty]
    call oerr
    jmp .leave
.lim:
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_FILE]
    call rax
    mov qword [rbx + W_FILE], 0
    mov rdi, rbx
    mov esi, E_UNSUP_FEAT
    lea rdx, [rel err_file]
    call oerr
    jmp .leave
.freenomem:
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, [rbx + W_FILE]
    call rax
    mov qword [rbx + W_FILE], 0
.nomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

sauti_opus_webm_open_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 8
    mov r12, rsi                  ; host
    mov r13, rdx                  ; reader
    mov r14, rcx                  ; info
    mov r15, r8                   ; state*
    mov qword [r15], 0
    test r12, r12
    jz .inv
    cmp qword [r12 + H_ALLOC], 0
    je .inv
    cmp qword [r12 + H_FREE], 0
    je .inv
    cmp qword [r12 + H_READ], 0
    je .inv
    cmp qword [r12 + H_REALLOC], 0
    je .inv
    test r14, r14
    jz .inv
    mov rax, [r12 + H_ALLOC]
    mov rdi, [r12 + H_USER]
    mov esi, WEB_SIZE
    call rax
    test rax, rax
    jz .nomem0
    mov rbx, rax
    mov rdi, rbx
    xor eax, eax
    mov ecx, WEB_QWORDS
    rep stosq
    mov [rbx + W_HOST], r12
    lea rax, [rel sauti_opus_ogg_host_alloc]
    mov [rbx + W_MEM], rax
    lea rax, [rel sauti_opus_ogg_host_free]
    mov [rbx + W_MEM + 8], rax
    mov [rbx + W_MEM + 16], r12
    mov [rbx + W_RD], r13
    cmp dword [r12], HOST_OPT_MIN
    jb .nodm
    cmp qword [r12 + H_OPTION], 0
    je .nodm
    mov rax, [r12 + H_OPTION]
    mov rdi, [r12 + H_USER]
    lea rsi, [rel s_downmix]
    call rax
    mov rdi, rax
    call opt_on
    mov [rbx + W_DOWNMIX], eax
.nodm:
    mov rdi, r12
    mov rsi, r13
    call is_live
    mov [rbx + W_LIVE], eax
    test eax, eax
    jz .slurp
.livelp:
    mov rdi, rbx
    call live_more
    cmp eax, E_WOULD_BLOCK
    je .fail
    test eax, eax
    jz .lchk
    cmp eax, EOF_OK
    jne .fail
.lchk:
    cmp dword [rbx + W_HAVE], 0
    je .lneed
    cmp qword [rbx + W_PKTN], 0
    jne .got
.lneed:
    cmp dword [rbx + W_PULLEOF], 0
    je .livelp
    mov rdi, rbx
    mov esi, E_TRUNC
    lea rdx, [rel err_fmt]
    call oerr
    jmp .fail
.slurp:
    mov rdi, rbx
    mov rsi, r13
    call load_file
    test eax, eax
    jz .dem
    mov r13d, eax
    mov rax, [r12 + H_FREE]
    mov rdi, [r12 + H_USER]
    mov rsi, rbx
    call rax
    mov eax, r13d
    jmp .leave
.dem:
    mov rdi, rbx
    call demux
    test eax, eax
    jnz .fail
    mov rdi, rbx
    call finish_pkts
    test eax, eax
    jnz .fail
.got:
    mov eax, [rbx + W_CH]
    test eax, eax
    jle .failnomem
    mov r11, r12
    mov rax, [r11 + H_ALLOC]
    mov rdi, [r11 + H_USER]
    mov esi, [rbx + W_CH]
    imul esi, 5760
    shl rsi, 2
    call rax
    test rax, rax
    jz .failnomem
    mov [rbx + W_PCM], rax
    mov rax, [r12 + H_ALLOC]
    mov rdi, [r12 + H_USER]
    mov esi, 5760 * 2 * 4
    call rax
    test rax, rax
    jz .failnomem
    mov [rbx + W_PCMMS], rax
    mov rdi, rbx
    call setup
    test eax, eax
    jnz .fail
    mov rdi, rbx
    mov rsi, r14
    call sauti_opus_webm_fill_info_asm
    mov [r15], rbx
    xor eax, eax
    jmp .leave
.failnomem:
    mov rdi, rbx
    mov esi, E_NOMEM
    lea rdx, [rel err_nomem]
    call oerr
.fail:
    mov r13d, eax
    mov rdi, rbx
    call sauti_opus_webm_free_all_asm
    mov eax, r13d
    jmp .leave
.inv:
    mov eax, E_INVARG
    jmp .leave
.nomem0:
    mov eax, E_NOMEM
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

sauti_opus_webm_reset_asm:
    push rbx
    mov rbx, rdi
    cmp dword [rbx + W_LIVE], 0
    je .go
    mov eax, E_NOT_SEEK
    pop rbx
    ret
.go:
    mov qword [rbx + W_OUT], 0
    mov rdi, rbx
    xor esi, esi
    mov edx, [rbx + W_PRESKIP]
    call rewind_w
    xor eax, eax
    pop rbx
    ret

sauti_opus_webm_flush_asm:
    mov dword [rdi + W_PEND], 0
    xor eax, eax
    ret

; rdi=state rsi=key rdx=buf rcx=cap r8=needed -> eax
sauti_opus_webm_get_tag_asm:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 64
    and rsp, -16
    mov r12, rsp
    mov r13, rdi
    mov r14, rsi
    mov [r12], rdx
    mov [r12 + 8], rcx
    mov [r12 + 16], r8
    test r13, r13
    jz .inv
    test r14, r14
    jz .inv
    xor ebx, ebx
.cmtlp:
    cmp ebx, [r13 + W_NCMT]
    jge .notag
    mov rax, [r13 + W_CMT]
    test rax, rax
    jz .notag
    mov rcx, [rax + rbx * 8]
    test rcx, rcx
    jz .cnext
    mov [r12 + 24], rcx
    mov rdi, rcx
.find:
    movzx eax, byte [rdi]
    test al, al
    jz .cnext
    cmp al, '='
    je .got
    inc rdi
    jmp .find
.got:
    mov [r12 + 32], rdi
    mov rdi, [r12 + 24]
    mov rsi, r14
    call field_is
    test eax, eax
    jz .cnext
    mov rdi, [r12]
    mov rsi, [r12 + 8]
    mov rdx, [r12 + 16]
    mov rcx, [r12 + 32]
    inc rcx
    call write_tag
    jmp .leave
.cnext:
    inc ebx
    jmp .cmtlp
.notag:
    mov eax, E_UNSUP_FEAT
    jmp .leave
.inv:
    mov eax, E_INVARG
.leave:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

sauti_opus_webm_last_error_asm:
    test rdi, rdi
    jz .z
    mov rax, [rdi + W_ERR]
    ret
.z:
    xor eax, eax
    ret

sauti_opus_webm_get_info_asm:
    test rdi, rdi
    jz .inv
    test rsi, rsi
    jz .inv
    call sauti_opus_webm_fill_info_asm
    xor eax, eax
    ret
.inv:
    mov eax, E_INVARG
    ret

sauti_opus_webm_close_asm:
    test rdi, rdi
    jz .d
    jmp sauti_opus_webm_free_all_asm
.d:
    ret
