; Ogg Opus container kernels (RFC 7845). Matches maktabasauti_opus.c.
; Hand-written x86-64 SysV NASM.
default rel
global sauti_opus_ogg_crc_update_asm
global sauti_opus_ogg_crc_ok_asm
global sauti_opus_ogg_is_head_asm
global sauti_opus_ogg_page_is_ident_asm
global sauti_opus_ogg_probe_asm
global sauti_opus_ogg_gain_of_asm
global sauti_opus_ogg_apply_gain_asm
global sauti_opus_ogg_demux_asm
global sauti_opus_ogg_parse_link_asm
global sauti_opus_ogg_load_file_asm
global sauti_opus_ogg_rewind_asm
global sauti_opus_ogg_setup_link_asm
global sauti_opus_ogg_produce_asm
global sauti_opus_ogg_fill_info_asm
global sauti_opus_ogg_end_link_asm
global sauti_opus_ogg_read_asm
global sauti_opus_ogg_seek_asm
global sauti_opus_ogg_host_alloc
global sauti_opus_ogg_host_free
global sauti_opus_ogg_free_all_asm
global sauti_opus_ogg_open_asm
global sauti_opus_ogg_reset_asm
global sauti_opus_ogg_flush_asm
global sauti_opus_ogg_get_tag_asm
global sauti_opus_ogg_last_error_asm
global sauti_opus_ogg_get_info_asm
global sauti_opus_ogg_close_asm
extern sauti_opus_packet_parse_asm
extern sauti_opus_decoder_new_asm
extern sauti_opus_decoder_free_asm
extern sauti_opus_decoder_reset_asm
extern sauti_opus_decoder_decode_asm
extern sauti_opus_decoder_decode_fec_asm
extern sauti_opus_decoder_conceal_asm

OGGS            equ 0x5367674F
OPUSHEAD        equ 0x646165487375704F
CRC_POLY        equ 0x04C11DB7
O_MAX_LINKS     equ 256
O_MAX_PKT       equ 2000000
O_MAX_PKT_BYTES equ 329221
PKT_SIZE        equ 48
LINK_SIZE       equ 368

E_INVARG        equ -1
E_NOMEM         equ -2
E_UNSUP_FMT     equ -4
E_UNSUP_FEAT    equ -5
E_CORRUPT       equ -6
E_TRUNC         equ -7
E_NOT_SEEK      equ -8
E_OUT_RANGE     equ -9
E_BUF           equ -12
E_WOULD_BLOCK   equ -13
E_FMTCHG        equ -17
OK              equ 0
EOF_OK          equ 1
OPUS_SIZE       equ 94568
OPUS_QWORDS     equ 11821
PCM_BYTES       equ 46080
PCM_MS_BYTES    equ 46080
P_CONS          equ 512
PK_TOC          equ 0
PK_FRAMES       equ 16
PK_FSAMP        equ 20
OPUSTAGS        equ 0x736761547375704F
O_MAX_FILE      equ 0x80000000
O_PREROLL_CELT  equ 24000
O_PREROLL_SILK  equ 480000
PK_SIZE         equ 520
INFO_SIZE       equ 160
STREAM_FLAGS    equ 25
STREAM_LIVE_FL  equ 26
INPUT_SEEKABLE  equ 1
UNKNOWN_LEN     equ 0xFFFFFFFFFFFFFFFF
FMT_F32         equ 5
LAYOUT_MONO     equ 4
LAYOUT_STEREO   equ 3

O_HOST          equ 0
O_FILE          equ 8
O_FILEN         equ 16
O_BLOB          equ 24
O_BLOBN         equ 32
O_BLOBCAP       equ 40
O_PKTS          equ 48
O_PKTN          equ 56
O_PKTCAP        equ 64
O_LINKS         equ 72
O_NLINKS        equ 94280
O_LINK          equ 94284
O_MEM           equ 94288
O_MEM_ALLOC     equ 94288
O_MEM_RELEASE   equ 94296
O_MEM_USER      equ 94304
O_DEC           equ 94312
O_DEC_CH        equ 94320
O_PKT_I         equ 94328
O_OUT_POS       equ 94336
O_SKIP_LEFT     equ 94344
O_PCM           equ 94352
O_PCM_N         equ 94360
O_PCM_I         equ 94368
O_GAIN          equ 94376
O_PEND          equ 94380
O_ERR           equ 94384
O_DECS          equ 94392
O_PCM_MS        equ 94400
O_NSTREAMS      equ 94408
O_FEC_USED      equ 94412
O_FEC_DONE      equ 0xFFFFFFFF
O_RD            equ 94416
O_LIVE          equ 94424
O_PULL_EOF      equ 94428
O_DX_POS        equ 94432
O_DX_EXPECT     equ 94440
O_DX_ACC        equ 94444
O_DX_SKIP       equ 94448
O_DX_SERIAL     equ 94452
O_DX_SEQ        equ 94456
O_DX_NIGN       equ 94460
O_DX_IGN        equ 94464
O_DX_ACCOFF     equ 94528
O_DX_ACCLEN     equ 94536
O_DX_CUT        equ 94544
O_DX_LINK       equ 94548
O_FILECAP       equ 94552
O_DOWNMIX       equ 94560

H_SIZE          equ 0
H_USER          equ 8
H_ALLOC         equ 16
H_REALLOC       equ 24
H_FREE          equ 32
H_READ          equ 40
H_OPTION        equ 88
H_INPUT_FLAGS   equ 104
HOST_MIN        equ 112
HOST_OPT_MIN    equ 96

I_SIZE          equ 0
I_RATE          equ 4
I_CH            equ 8
I_FLAGS         equ 12
I_MASK          equ 16
I_FMT           equ 24
I_TOTAL         equ 32
I_PRIM          equ 40
I_ENDP          equ 48
I_BR            equ 56
I_CNAME         equ 64
I_CPROF         equ 96
I_CONT          equ 128

L_PKT0          equ 0
L_NPKT          equ 8
L_CHANNELS      equ 16
L_FAMILY        equ 20
L_STREAMS       equ 24
L_COUPLED       equ 28
L_MAP           equ 32
L_PRESKIP       equ 288
L_INPUT_RATE    equ 292
L_GAIN_Q8       equ 296
L_MISSING       equ 300
L_HOLES         equ 304
L_TOTAL         equ 312
L_DUR_TOTAL     equ 320
L_GP_START      equ 328
L_VENDOR        equ 336
L_CMT           equ 344
L_NCMT          equ 352
L_BITRATE       equ 356
L_HAS_SILK      equ 360

P_OFF           equ 0
P_LEN           equ 8
P_GRAN          equ 16
P_HASG          equ 24
P_HOLE          equ 28
P_START         equ 32
P_DUR           equ 40

SV_O            equ 0
SV_POS          equ 8
SV_LINK         equ 16
SV_EXPECT       equ 20
SV_ACC          equ 24
SV_SKIP         equ 28
SV_ACCOFF       equ 32
SV_ACCLEN       equ 40
SV_SERIAL       equ 48
SV_SEQ          equ 52
SV_NIGN         equ 56
SV_CUT          equ 60
SV_IGN          equ 64
SV_SEGS         equ 128
SV_BODY         equ 132
SV_FLAGS        equ 136
SV_FIN          equ 140
SV_GRAN         equ 144
SV_SER          equ 152
SV_PSEQ         equ 156
SV_FOR          equ 160
SV_HDR          equ 168
SV_PAGEN        equ 176
SV_STORED       equ 184
SV_K            equ 188
SV_LSEG         equ 192
SV_DATA         equ 200
SV_I            equ 208
SV_PG           equ 216
SV_Q            equ 224
SV_AR           equ 232
FRAME_DX        equ 256

section .rodata
align 16
fone:           dd 1.0
d5120:          dq 5120.0
dln10:          dq 2.302585092994046
done:           dq 1.0
msg_notogg:     db "to nie Ogg",0
msg_links:      db "za duzo linkow",0
msg_pklim:      db "pakiet ponad limit",0
msg_nomem:      db "brak pamieci",0
msg_toomany:    db "za duzo pakietow",0
msg_cut:        db "urwana strona",0
msg_nostream:   db "brak strumienia Opus",0
msg_nohdr:      db "brak naglowkow Opus",0
msg_nohead:     db "brak OpusHead",0
msg_ver:        db "wersja OpusHead",0
msg_zeroch:     db "zero kanalow",0
msg_fam0:       db "rodzina 0: najwyzej 2 kanaly",0
msg_map:        db "odwzorowanie kanalow rodziny 1/255",0
msg_filelim:    db "plik ponad limit",0
msg_read:       db "odczyt",0
msg_empty:      db "pusty odczyt",0
msg_badpkt:     db "pakiet Opus nie daje sie zdekodowac",0
msg_noeos:      db "brak EOS",0
str_opus:       db "opus",0
str_Opus:       db "Opus",0
str_ogg:        db "ogg",0
str_vendor:     db "vendor",0
str_empty:      db 0
str_r128_track: db "R128_TRACK_GAIN",0
str_r128_album: db "R128_ALBUM_GAIN",0
str_opus_dm:    db "opus.downmix",0
str_stereo:     db "stereo",0
str_on:         db "on",0
str_one:        db "1",0
str_two:        db "2",0
%define S2 0.7071067811865476
%define HF 0.5
align 16
dm_coef:
dd 1.0,0.0, S2,S2, 0.0,1.0, 0.0,0.0, 0.0,0.0, 0.0,0.0, 0.0,0.0, 0.0,0.0
dd 1.0,0.0, 0.0,1.0, S2,0.0, 0.0,S2, 0.0,0.0, 0.0,0.0, 0.0,0.0, 0.0,0.0
dd 1.0,0.0, S2,S2, 0.0,1.0, S2,0.0, 0.0,S2, 0.0,0.0, 0.0,0.0, 0.0,0.0
dd 1.0,0.0, S2,S2, 0.0,1.0, S2,0.0, 0.0,S2, HF,HF, 0.0,0.0, 0.0,0.0
dd 1.0,0.0, S2,S2, 0.0,1.0, S2,0.0, 0.0,S2, S2,0.0, 0.0,S2, 0.0,0.0
dd 1.0,0.0, S2,S2, 0.0,1.0, S2,0.0, 0.0,S2, S2,0.0, 0.0,S2, HF,HF

section .text

; edi=crc rsi=p rdx=n -> eax
sauti_opus_ogg_crc_update_asm:
    xor ecx,ecx
.i:
    cmp rcx,rdx
    jae .d
    movzx eax,byte [rsi+rcx]
    shl eax,24
    xor edi,eax
    mov r8d,8
.b:
    add edi,edi
    jnc .nb
    xor edi,CRC_POLY
.nb:
    dec r8d
    jnz .b
    inc rcx
    jmp .i
.d:
    mov eax,edi
    ret

; rdi=page rsi=n edx=stored -> eax 0/1
sauti_opus_ogg_crc_ok_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    cmp rsi,26
    jb .no
    mov r12,rdi
    mov r13,rsi
    mov r14d,edx
    xor edi,edi
    mov rsi,r12
    mov edx,22
    call sauti_opus_ogg_crc_update_asm
    mov ebx,eax
    xor eax,eax
    mov [rsp],eax
    mov edi,ebx
    mov rsi,rsp
    mov edx,4
    call sauti_opus_ogg_crc_update_asm
    mov edi,eax
    lea rsi,[r12+26]
    mov rdx,r13
    sub rdx,26
    call sauti_opus_ogg_crc_update_asm
    cmp eax,r14d
    sete al
    movzx eax,al
    jmp .leave
.no:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=p rsi=n -> eax
sauti_opus_ogg_is_head_asm:
    cmp rsi,19
    jb .no
    test rdi,rdi
    jz .no
    mov rax,OPUSHEAD
    cmp qword [rdi],rax
    jne .no
    mov eax,1
    ret
.no:
    xor eax,eax
    ret

; rdi=pg esi=segs rdx=body_at -> eax
sauti_opus_ogg_page_is_ident_asm:
    xor ecx,ecx
    xor eax,eax
.k:
    cmp ecx,esi
    jae .sum
    movzx r8d,byte [rdi+27+rcx]
    add eax,r8d
    cmp r8d,255
    jb .sum
    inc ecx
    jmp .k
.sum:
    add rdi,rdx
    mov esi,eax
    jmp sauti_opus_ogg_is_head_asm

; rdi=prefix rsi=n -> eax
sauti_opus_ogg_probe_asm:
    test rdi,rdi
    jz .z
    cmp rsi,27
    jb .z
    cmp dword [rdi],OGGS
    jne .z
    cmp byte [rdi+4],0
    jne .z
    movzx eax,byte [rdi+26]
    cmp eax,1
    jb .z
    lea rcx,[rax+27]
    cmp rsi,rcx
    jb .z
    add rcx,19
    cmp rsi,rcx
    jb .z
    movzx eax,byte [rdi+26]
    add rdi,rax
    add rdi,27
    mov rax,OPUSHEAD
    cmp qword [rdi],rax
    jne .z
    mov eax,90
    ret
.z:
    xor eax,eax
    ret

; edi=gain_q8 -> xmm0
sauti_opus_ogg_gain_of_asm:
    test edi,edi
    jnz .s
    movss xmm0,[rel fone]
    ret
.s:
    cvtsi2sd xmm0,edi
    divsd xmm0,[rel d5120]
    mulsd xmm0,[rel dln10]
    movsd xmm1,[rel done]
    movsd xmm2,[rel done]
    mov eax,1
.k:
    cmp eax,40
    jge .d
    cvtsi2sd xmm3,eax
    movsd xmm4,xmm0
    divsd xmm4,xmm3
    mulsd xmm1,xmm4
    addsd xmm2,xmm1
    inc eax
    jmp .k
.d:
    cvtsd2ss xmm0,xmm2
    ret

; rdi=pcm rsi=n xmm0=gain
sauti_opus_ogg_apply_gain_asm:
    ucomiss xmm0,[rel fone]
    jp .do
    je .ret
.do:
    xor ecx,ecx
.lp:
    cmp rcx,rsi
    jae .ret
    movss xmm1,[rdi+rcx*4]
    mulss xmm1,xmm0
    movss [rdi+rcx*4],xmm1
    inc rcx
    jmp .lp
.ret:
    ret

; rdi=o rsi=p rdx=n -> eax 0/-1
blob_add:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov rax,[r12+O_BLOBN]
    add rax,r14
    cmp rax,[r12+O_BLOBN]
    jb .fail
    cmp rax,[r12+O_BLOBCAP]
    jbe .copy
    mov r15,[r12+O_BLOBCAP]
    test r15,r15
    jnz .grow
    mov r15,4096
.grow:
    cmp r15,rax
    jae .gotnc
    add r15,r15
    jc .fail
    jmp .grow
.gotnc:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,[r12+O_BLOB]
    test rsi,rsi
    jz .al
    mov rdx,r15
    call [r11+H_REALLOC]
    jmp .got
.al:
    mov rsi,r15
    call [r11+H_ALLOC]
.got:
    test rax,rax
    jz .fail
    mov [r12+O_BLOB],rax
    mov [r12+O_BLOBCAP],r15
.copy:
    test r14,r14
    jz .inc
    mov rdi,[r12+O_BLOB]
    add rdi,[r12+O_BLOBN]
    mov rsi,r13
    mov rcx,r14
    cld
    rep movsb
.inc:
    add [r12+O_BLOBN],r14
    xor eax,eax
    jmp .leave
.fail:
    mov eax,-1
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=off rdx=len -> eax 0/-1/-2
add_pkt:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    cmp qword [r12+O_PKTN],O_MAX_PKT
    jae .too
    cmp r14,O_MAX_PKT_BYTES
    ja .too
    mov rax,[r12+O_PKTN]
    cmp rax,[r12+O_PKTCAP]
    jne .slot
    mov r15,[r12+O_PKTCAP]
    test r15,r15
    jnz .dbl
    mov r15,64
    jmp .allocp
.dbl:
    add r15,r15
.allocp:
    mov rax,r15
    mov ecx,PKT_SIZE
    mul rcx
    jo .fail
    mov rdx,rax
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,[r12+O_PKTS]
    test rsi,rsi
    jz .alp
    call [r11+H_REALLOC]
    jmp .gotp
.alp:
    mov rsi,rdx
    call [r11+H_ALLOC]
.gotp:
    test rax,rax
    jz .fail
    mov [r12+O_PKTS],rax
    mov [r12+O_PKTCAP],r15
.slot:
    mov rax,[r12+O_PKTN]
    mov ecx,PKT_SIZE
    mul rcx
    mov rdi,[r12+O_PKTS]
    add rdi,rax
    xor eax,eax
    mov ecx,PKT_SIZE/8
    cld
    rep stosq
    mov rax,[r12+O_PKTN]
    mov ecx,PKT_SIZE
    mul rcx
    mov rdi,[r12+O_PKTS]
    add rdi,rax
    mov [rdi+P_OFF],r13
    mov [rdi+P_LEN],r14d
    inc qword [r12+O_PKTN]
    xor eax,eax
    jmp .leave
.too:
    mov eax,-2
    jmp .leave
.fail:
    mov eax,-1
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o esi=code rdx=msg -> eax=code
oerr:
    mov [rdi+O_ERR],rdx
    mov eax,esi
    ret

; rdi=o. Live: drop demuxed file bytes and consumed blob payloads.
trim_live:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r13,rdi
    cmp dword [r13+O_LIVE],0
    je .leave
    mov r14,[r13+O_DX_POS]
    test r14,r14
    jz .blob
    mov r15,[r13+O_FILEN]
    cmp r14,r15
    jbe .fok
    mov r14,r15
.fok:
    test r14,r14
    jz .blob
    mov rcx,r15
    sub rcx,r14
    mov rdi,[r13+O_FILE]
    test rdi,rdi
    jz .fset
    mov rsi,rdi
    add rsi,r14
    test rcx,rcx
    jz .fset
    cld
    rep movsb
.fset:
    sub r15,r14
    mov [r13+O_FILEN],r15
    mov qword [r13+O_DX_POS],0
.blob:
    mov r12,[r13+O_BLOBN]
    cmp dword [r13+O_DX_ACC],0
    je .noacc
    cmp qword [r13+O_DX_ACCLEN],0
    je .noacc
    mov rax,[r13+O_DX_ACCOFF]
    cmp rax,r12
    jae .noacc
    mov r12,rax
.noacc:
    mov rbx,[r13+O_PKT_I]
.bloop:
    cmp rbx,[r13+O_PKTN]
    jae .bdone
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    cmp dword [rax+P_LEN],0
    je .bnxt
    mov rdx,[rax+P_OFF]
    cmp rdx,r12
    jae .bnxt
    mov r12,rdx
.bnxt:
    inc rbx
    jmp .bloop
.bdone:
    mov r14,[r13+O_BLOBN]
    test r12,r12
    jz .zcons
    cmp r12,r14
    jb .shift
    mov qword [r13+O_BLOBN],0
    cmp dword [r13+O_DX_ACC],0
    je .zcons
    mov qword [r13+O_DX_ACCOFF],0
    jmp .zcons
.shift:
    mov rcx,r14
    sub rcx,r12
    mov rdi,[r13+O_BLOB]
    test rdi,rdi
    jz .setbn
    mov rsi,rdi
    add rsi,r12
    test rcx,rcx
    jz .setbn
    cld
    rep movsb
.setbn:
    sub r14,r12
    mov [r13+O_BLOBN],r14
    cmp dword [r13+O_DX_ACC],0
    je .adj
    sub qword [r13+O_DX_ACCOFF],r12
.adj:
    mov rbx,[r13+O_PKT_I]
.aloop:
    cmp rbx,[r13+O_PKTN]
    jae .zcons
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    mov rdx,[rax+P_OFF]
    cmp rdx,r12
    jb .anxt
    sub rdx,r12
    mov [rax+P_OFF],rdx
.anxt:
    inc rbx
    jmp .aloop
.zcons:
    xor ebx,ebx
.zloop:
    cmp rbx,[r13+O_PKT_I]
    jae .compact
    cmp rbx,[r13+O_PKTN]
    jae .compact
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    mov qword [rax+P_OFF],0
    mov dword [rax+P_LEN],0
    inc rbx
    jmp .zloop
.compact:
    cmp dword [r13+O_NLINKS],1
    jl .leave
    cmp qword [r13+O_PKTS],0
    je .leave
    mov eax,[r13+O_LINK]
    movsxd rax,eax
    imul rax,rax,LINK_SIZE
    lea r14,[r13+O_LINKS]
    add r14,rax
    mov r12,[r14+L_PKT0]
    add r12,2
    mov rbx,[r13+O_PKT_I]
    cmp rbx,r12
    jbe .leave
    mov r8,r12
    mov r9,r12
.findg:
    cmp r9,rbx
    jae .gotk
    mov rax,r9
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    cmp dword [rax+P_HASG],0
    je .fnxt
    mov r8,r9
.fnxt:
    inc r9
    jmp .findg
.gotk:
    cmp r8,r12
    jbe .leave
    mov r15,r8
    sub r15,r12
    mov rcx,[r13+O_PKTN]
    sub rcx,r8
    jz .noslide
    mov r9,rcx
    mov rdi,[r13+O_PKTS]
    imul rax,r12,PKT_SIZE
    add rdi,rax
    mov rsi,[r13+O_PKTS]
    imul rax,r8,PKT_SIZE
    add rsi,rax
    imul rcx,r9,PKT_SIZE
    cld
    rep movsb
    mov rcx,r9
.noslide:
    lea rax,[r12+rcx]
    mov [r13+O_PKTN],rax
    sub rax,[r14+L_PKT0]
    mov [r14+L_NPKT],rax
    sub rbx,r15
    mov [r13+O_PKT_I],rbx
    mov eax,[r13+O_LINK]
    inc eax
    movsxd r12,eax
.liloop:
    cmp r12d,[r13+O_NLINKS]
    jge .leave
    imul rax,r12,LINK_SIZE
    lea rdx,[r13+O_LINKS]
    add rdx,rax
    mov rax,[rdx+L_PKT0]
    cmp rax,r8
    jb .linxt
    sub rax,r15
    mov [rdx+L_PKT0],rax
.linxt:
    inc r12
    jmp .liloop
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o -> eax result
sauti_opus_ogg_demux_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,FRAME_DX
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov [r12+SV_O],rdi
    mov rax,[r13+O_DX_POS]
    mov [r12+SV_POS],rax
    mov eax,[r13+O_DX_LINK]
    mov [r12+SV_LINK],eax
    mov eax,[r13+O_DX_EXPECT]
    mov [r12+SV_EXPECT],eax
    mov eax,[r13+O_DX_ACC]
    mov [r12+SV_ACC],eax
    mov eax,[r13+O_DX_SKIP]
    mov [r12+SV_SKIP],eax
    mov eax,[r13+O_DX_SERIAL]
    mov [r12+SV_SERIAL],eax
    mov eax,[r13+O_DX_SEQ]
    mov [r12+SV_SEQ],eax
    mov eax,[r13+O_DX_NIGN]
    mov [r12+SV_NIGN],eax
    mov eax,[r13+O_DX_CUT]
    mov [r12+SV_CUT],eax
    mov rax,[r13+O_DX_ACCOFF]
    mov [r12+SV_ACCOFF],rax
    mov rax,[r13+O_DX_ACCLEN]
    mov [r12+SV_ACCLEN],rax
    xor ebx,ebx
.ldign:
    cmp ebx,[r12+SV_NIGN]
    jge .ldignd
    mov eax,[r13+O_DX_IGN+rbx*4]
    mov [r12+SV_IGN+rbx*4],eax
    inc ebx
    jmp .ldign
.ldignd:
    mov rax,[r13+O_FILEN]
    cmp rax,4
    jae .have4
    cmp dword [r13+O_LIVE],0
    je .notogg
    cmp dword [r13+O_PULL_EOF],0
    jne .notogg
    jmp .saveok
.have4:
    cmp qword [r12+SV_POS],0
    jne .loop
    mov rdx,[r13+O_FILE]
    cmp dword [rdx],OGGS
    jne .notogg
.loop:
    mov rax,[r12+SV_POS]
    add rax,27
    cmp rax,[r13+O_FILEN]
    ja .end
    mov rdx,[r13+O_FILE]
    add rdx,[r12+SV_POS]
    mov [r12+SV_PG],rdx
    cmp dword [rdx],OGGS
    jne .resync
    cmp byte [rdx+4],0
    jne .resync
    movzx eax,byte [rdx+5]
    mov [r12+SV_FLAGS],eax
    mov rax,[rdx+6]
    mov [r12+SV_GRAN],rax
    movzx eax,byte [rdx+26]
    mov [r12+SV_SEGS],eax
    add eax,27
    movsxd rax,eax
    mov [r12+SV_HDR],rax
    mov rax,[r12+SV_POS]
    add rax,[r12+SV_HDR]
    cmp rax,[r13+O_FILEN]
    ja .needmore
    xor eax,eax
    mov [r12+SV_BODY],eax
    xor ebx,ebx
.body:
    cmp ebx,[r12+SV_SEGS]
    jae .bodyd
    mov rdx,[r12+SV_PG]
    movzx eax,byte [rdx+27+rbx]
    add [r12+SV_BODY],eax
    inc ebx
    jmp .body
.bodyd:
    mov eax,[r12+SV_BODY]
    add rax,[r12+SV_HDR]
    mov [r12+SV_PAGEN],rax
    mov rcx,[r12+SV_POS]
    add rcx,rax
    cmp rcx,[r13+O_FILEN]
    ja .cutholes
    mov rdx,[r12+SV_PG]
    mov eax,[rdx+22]
    mov [r12+SV_STORED],eax
    mov rdi,[r12+SV_PG]
    mov rsi,[r12+SV_PAGEN]
    mov edx,eax
    call sauti_opus_ogg_crc_ok_asm
    test eax,eax
    jnz .crcok
    cmp dword [r12+SV_LINK],0
    jl .crcskip
    cmp dword [r12+SV_EXPECT],0
    jne .crcskip
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],0
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov dword [rax+O_LINKS+L_HOLES],1
.crcskip:
    inc qword [r12+SV_POS]
    jmp .loop
.crcok:
    mov rdx,[r12+SV_PG]
    mov eax,[rdx+14]
    mov [r12+SV_SER],eax
    mov eax,[rdx+18]
    mov [r12+SV_PSEQ],eax
    mov dword [r12+SV_FOR],0
    xor ebx,ebx
.ign:
    cmp ebx,[r12+SV_NIGN]
    jge .ignd
    mov eax,[r12+SV_IGN+rbx*4]
    cmp eax,[r12+SV_SER]
    je .isfor
    inc ebx
    jmp .ign
.isfor:
    mov dword [r12+SV_FOR],1
.ignd:
    cmp dword [r12+SV_FOR],0
    jne .forpage
    test dword [r12+SV_FLAGS],2
    jz .nobos
    cmp dword [r12+SV_EXPECT],0
    je .markfor
    test dword [r12+SV_FLAGS],1
    jnz .markfor
    mov rdi,[r12+SV_PG]
    mov esi,[r12+SV_SEGS]
    mov rdx,[r12+SV_HDR]
    call sauti_opus_ogg_page_is_ident_asm
    test eax,eax
    jnz .idok
.markfor:
    cmp dword [r12+SV_NIGN],16
    jge .setfor
    mov eax,[r12+SV_NIGN]
    mov ecx,[r12+SV_SER]
    mov [r12+SV_IGN+rax*4],ecx
    inc dword [r12+SV_NIGN]
.setfor:
    mov dword [r12+SV_FOR],1
    jmp .forpage
.idok:
    jmp .notfor
.nobos:
    cmp dword [r12+SV_EXPECT],0
    jne .setfor
    mov eax,[r12+SV_SER]
    cmp eax,[r12+SV_SERIAL]
    jne .setfor
.notfor:
    cmp dword [r12+SV_FOR],0
    jne .forpage
    cmp dword [r12+SV_EXPECT],0
    je .chkseq
    mov eax,[r12+SV_LINK]
    inc eax
    cmp eax,O_MAX_LINKS
    jge .toomany
    mov [r12+SV_LINK],eax
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov rcx,[r13+O_PKTN]
    mov [rax+O_LINKS+L_PKT0],rcx
    mov eax,[r12+SV_SER]
    mov [r12+SV_SERIAL],eax
    mov eax,[r12+SV_PSEQ]
    mov [r12+SV_SEQ],eax
    mov dword [r12+SV_EXPECT],0
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],0
    jmp .seqinc
.chkseq:
    mov eax,[r12+SV_PSEQ]
    cmp eax,[r12+SV_SEQ]
    je .seqinc
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov dword [rax+O_LINKS+L_HOLES],1
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],1
    mov eax,[r12+SV_PSEQ]
    mov [r12+SV_SEQ],eax
.seqinc:
    inc dword [r12+SV_SEQ]
    test dword [r12+SV_FLAGS],1
    jz .nocont
    cmp dword [r12+SV_ACC],0
    jne .segs
    mov dword [r12+SV_SKIP],1
    jmp .segs
.nocont:
    cmp dword [r12+SV_ACC],0
    je .clrskip
    mov dword [r12+SV_ACC],0
.clrskip:
    mov dword [r12+SV_SKIP],0
.segs:
    mov dword [r12+SV_FIN],-1
    mov rax,[r12+SV_POS]
    add rax,[r12+SV_HDR]
    mov [r12+SV_DATA],rax
    xor ebx,ebx
.segk:
    cmp ebx,[r12+SV_SEGS]
    jae .segd
    mov rdx,[r12+SV_PG]
    movzx eax,byte [rdx+27+rbx]
    mov [r12+SV_LSEG],eax
    cmp dword [r12+SV_SKIP],0
    je .noskipseg
    mov eax,[r12+SV_LSEG]
    add [r12+SV_DATA],rax
    cmp dword [r12+SV_LSEG],255
    jae .nextseg
    mov dword [r12+SV_SKIP],0
    jmp .nextseg
.noskipseg:
    cmp dword [r12+SV_ACC],0
    jne .accok
    mov rax,[r13+O_BLOBN]
    mov [r12+SV_ACCOFF],rax
    mov qword [r12+SV_ACCLEN],0
    mov dword [r12+SV_ACC],1
.accok:
    mov eax,[r12+SV_LSEG]
    mov ecx,O_MAX_PKT_BYTES
    sub ecx,eax
    cmp [r12+SV_ACCLEN],rcx
    ja .pklim
    mov rdi,r13
    mov rsi,[r13+O_FILE]
    add rsi,[r12+SV_DATA]
    mov edx,[r12+SV_LSEG]
    call blob_add
    test eax,eax
    jnz .nomem
    mov eax,[r12+SV_LSEG]
    add [r12+SV_ACCLEN],rax
    add [r12+SV_DATA],rax
    cmp dword [r12+SV_LSEG],255
    jae .nextseg
    mov rdi,r13
    mov rsi,[r12+SV_ACCOFF]
    mov rdx,[r12+SV_ACCLEN]
    call add_pkt
    mov [r12+SV_AR],eax
    cmp eax,-2
    je .toomany_pk
    test eax,eax
    jnz .nomem
    mov rax,[r13+O_PKTN]
    dec rax
    mov [r12+SV_FIN],eax
    mov dword [r12+SV_ACC],0
.nextseg:
    inc ebx
    jmp .segk
.segd:
    cmp dword [r12+SV_FIN],-1
    je .nogr
    cmp qword [r12+SV_GRAN],-1
    je .nogr
    mov eax,[r12+SV_FIN]
    mov ecx,PKT_SIZE
    mul rcx
    mov rdi,[r13+O_PKTS]
    add rdi,rax
    mov dword [rdi+P_HASG],1
    mov rax,[r12+SV_GRAN]
    mov [rdi+P_GRAN],rax
.nogr:
    test dword [r12+SV_FLAGS],4
    jz .noeos
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov rcx,[r13+O_PKTN]
    sub rcx,[rax+O_LINKS+L_PKT0]
    mov [rax+O_LINKS+L_NPKT],rcx
    mov dword [rax+O_LINKS+L_MISSING],0
    mov dword [r12+SV_EXPECT],1
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],0
.noeos:
    mov rax,[r12+SV_PAGEN]
    add [r12+SV_POS],rax
    jmp .loop
.forpage:
    mov rax,[r12+SV_PAGEN]
    add [r12+SV_POS],rax
    jmp .loop
.resync:
    mov rax,[r12+SV_POS]
    inc rax
    mov [r12+SV_Q],rax
.rsq:
    mov rax,[r12+SV_Q]
    add rax,4
    cmp rax,[r13+O_FILEN]
    ja .rsend
    mov rdx,[r13+O_FILE]
    add rdx,[r12+SV_Q]
    cmp dword [rdx],OGGS
    je .rsend
    inc qword [r12+SV_Q]
    jmp .rsq
.rsend:
    mov rax,[r12+SV_Q]
    add rax,4
    cmp rax,[r13+O_FILEN]
    jbe .rsgot
    cmp dword [r13+O_LIVE],0
    je .rstrunc
    cmp dword [r13+O_PULL_EOF],0
    je .saveok
.rstrunc:
    cmp dword [r12+SV_LINK],0
    jl .end
    cmp dword [r12+SV_EXPECT],0
    jne .end
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],0
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov dword [rax+O_LINKS+L_HOLES],1
    jmp .end
.rsgot:
    cmp dword [r12+SV_LINK],0
    jl .rshole
    cmp dword [r12+SV_EXPECT],0
    jne .rshole
    mov dword [r12+SV_ACC],0
    mov dword [r12+SV_SKIP],0
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov dword [rax+O_LINKS+L_HOLES],1
.rshole:
    mov rax,[r12+SV_Q]
    mov [r12+SV_POS],rax
    jmp .loop
.cutholes:
    cmp dword [r13+O_LIVE],0
    je .cuthole2
    cmp dword [r13+O_PULL_EOF],0
    je .saveok
.cuthole2:
    cmp dword [r12+SV_LINK],0
    jl .cutbrk
    cmp dword [r12+SV_EXPECT],0
    jne .cutbrk
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov dword [rax+O_LINKS+L_HOLES],1
.cutbrk:
    mov dword [r12+SV_CUT],1
    jmp .end
.needmore:
    cmp dword [r13+O_LIVE],0
    je .cutbrk
    cmp dword [r13+O_PULL_EOF],0
    jne .cutbrk
    jmp .saveok
.notogg:
    mov rdi,r13
    mov esi,E_UNSUP_FMT
    lea rdx,[rel msg_notogg]
    call oerr
    jmp .leave
.toomany:
    mov rdi,r13
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_links]
    call oerr
    jmp .leave
.pklim:
    mov rdi,r13
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_pklim]
    call oerr
    jmp .leave
.nomem:
    mov rdi,r13
    mov esi,E_NOMEM
    lea rdx,[rel msg_nomem]
    call oerr
    jmp .leave
.toomany_pk:
    mov rdi,r13
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_toomany]
    call oerr
    jmp .leave
.end:
    cmp dword [r12+SV_LINK],0
    jge .haslink
    cmp dword [r13+O_LIVE],0
    je .nolive0
    cmp dword [r13+O_PULL_EOF],0
    je .saveok
.nolive0:
    cmp dword [r12+SV_CUT],0
    jne .trunc
    cmp qword [r13+O_FILEN],27
    jb .trunc
    mov rdi,r13
    mov esi,E_UNSUP_FMT
    lea rdx,[rel msg_nostream]
    call oerr
    jmp .leave
.trunc:
    mov rdi,r13
    mov esi,E_TRUNC
    lea rdx,[rel msg_cut]
    call oerr
    jmp .leave
.haslink:
    cmp dword [r12+SV_EXPECT],0
    jne .setn
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov rcx,[r13+O_PKTN]
    sub rcx,[rax+O_LINKS+L_PKT0]
    mov [rax+O_LINKS+L_NPKT],rcx
    mov dword [rax+O_LINKS+L_MISSING],1
.setn:
    mov eax,[r12+SV_LINK]
    inc eax
    mov [r13+O_NLINKS],eax
.saveok:
    cmp dword [r12+SV_LINK],0
    jl .svcur
    cmp dword [r12+SV_EXPECT],0
    jne .svn
    mov eax,[r12+SV_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    add rax,r13
    mov rcx,[r13+O_PKTN]
    sub rcx,[rax+O_LINKS+L_PKT0]
    mov [rax+O_LINKS+L_NPKT],rcx
    mov dword [rax+O_LINKS+L_MISSING],1
.svn:
    mov eax,[r12+SV_LINK]
    inc eax
    mov [r13+O_NLINKS],eax
.svcur:
    mov rax,[r12+SV_POS]
    mov [r13+O_DX_POS],rax
    mov eax,[r12+SV_LINK]
    mov [r13+O_DX_LINK],eax
    mov eax,[r12+SV_EXPECT]
    mov [r13+O_DX_EXPECT],eax
    mov eax,[r12+SV_ACC]
    mov [r13+O_DX_ACC],eax
    mov eax,[r12+SV_SKIP]
    mov [r13+O_DX_SKIP],eax
    mov eax,[r12+SV_SERIAL]
    mov [r13+O_DX_SERIAL],eax
    mov eax,[r12+SV_SEQ]
    mov [r13+O_DX_SEQ],eax
    mov eax,[r12+SV_NIGN]
    mov [r13+O_DX_NIGN],eax
    mov eax,[r12+SV_CUT]
    mov [r13+O_DX_CUT],eax
    mov rax,[r12+SV_ACCOFF]
    mov [r13+O_DX_ACCOFF],rax
    mov rax,[r12+SV_ACCLEN]
    mov [r13+O_DX_ACCLEN],rax
    xor ebx,ebx
.svign:
    cmp ebx,[r12+SV_NIGN]
    jge .svignd
    mov eax,[r12+SV_IGN+rbx*4]
    mov [r13+O_DX_IGN+rbx*4],eax
    inc ebx
    jmp .svign
.svignd:
    cmp dword [r13+O_LIVE],0
    je .svdone
    mov rdi,r13
    call trim_live
.svdone:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=s rdx=n -> rax
dup_n:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    lea rsi,[r14+1]
    call [r11+H_ALLOC]
    test rax,rax
    jz .fail
    mov rbx,rax
    mov rdi,rax
    mov rsi,r13
    mov rcx,r14
    cld
    rep movsb
    mov byte [rdi],0
    mov rax,rbx
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=L rdx=p rcx=n -> eax
parse_tags:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,48
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15,rcx
    cmp r15,16
    jb .ok
    mov rax,OPUSTAGS
    cmp qword [r14],rax
    jne .ok
    mov rbx,8
    mov eax,[r14+rbx]
    mov [rsp],rax
    add rbx,4
    mov rdx,r15
    sub rdx,rbx
    cmp rax,rdx
    ja .ok
    mov rdi,r12
    lea rsi,[r14+rbx]
    mov rdx,rax
    call dup_n
    test rax,rax
    jz .nomem
    mov [r13+L_VENDOR],rax
    add rbx,[rsp]
    mov rdx,r15
    sub rdx,rbx
    cmp rdx,4
    jb .ok
    mov eax,[r14+rbx]
    add rbx,4
    cmp eax,4096
    jbe .cntok
    mov eax,4096
.cntok:
    mov [rsp+8],rax
    test eax,eax
    jz .ok
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    shl rax,3
    mov rsi,rax
    call [r11+H_ALLOC]
    test rax,rax
    jz .nomem
    mov [r13+L_CMT],rax
    mov rdi,rax
    mov rcx,[rsp+8]
    xor eax,eax
    cld
    rep stosq
    mov dword [rsp+16],0
.cloop:
    mov eax,[rsp+16]
    cmp eax,[rsp+8]
    jae .ok
    mov rdx,r15
    sub rdx,rbx
    cmp rdx,4
    jb .ok
    mov eax,[r14+rbx]
    add rbx,4
    mov [rsp+24],rax
    mov rdx,r15
    sub rdx,rbx
    cmp rax,rdx
    ja .ok
    cmp rax,256*1024
    jae .skipkeep
    mov rdi,r12
    lea rsi,[r14+rbx]
    mov rdx,rax
    call dup_n
    test rax,rax
    jz .nomem
    mov ecx,[r13+L_NCMT]
    mov rdx,[r13+L_CMT]
    mov [rdx+rcx*8],rax
    inc dword [r13+L_NCMT]
.skipkeep:
    add rbx,[rsp+24]
    inc dword [rsp+16]
    jmp .cloop
.ok:
    xor eax,eax
    jmp .leave
.nomem:
    mov rdi,r12
    mov esi,E_NOMEM
    lea rdx,[rel msg_nomem]
    call oerr
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=data rsi=len edx=streams -> eax duration, edx silk (0/1)
; First N-1 streams are RFC 6716 App B self-delimited; last is undelimited.
pkt_meta:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,PK_SIZE+32
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov r14,rsi
    mov r15d,edx
    xor ebx,ebx
    mov dword [r12+PK_SIZE],-1
    mov dword [r12+PK_SIZE+8],0
    test r15d,r15d
    jle .fail
.sloop:
    cmp ebx,r15d
    jge .sdone
    mov edx,1
    mov eax,r15d
    dec eax
    cmp ebx,eax
    jb .self
    xor edx,edx
.self:
    mov rdi,r13
    mov rsi,r14
    mov rcx,r12
    call sauti_opus_packet_parse_asm wrt ..plt
    test eax,eax
    jz .fail
    mov eax,[r12+PK_FRAMES]
    imul eax,[r12+PK_FSAMP]
    cmp dword [r12+PK_SIZE],-1
    jne .chk
    mov [r12+PK_SIZE],eax
    jmp .silk
.chk:
    cmp eax,[r12+PK_SIZE]
    jne .fail
.silk:
    movzx eax,byte [r12+PK_TOC]
    shr eax,3
    cmp eax,16
    jae .adv
    mov dword [r12+PK_SIZE+8],1
.adv:
    mov rax,[r12+P_CONS]
    cmp r14,rax
    jb .fail
    add r13,rax
    sub r14,rax
    inc ebx
    jmp .sloop
.sdone:
    mov eax,[r12+PK_SIZE]
    cmp eax,-1
    je .fail
    mov edx,[r12+PK_SIZE+8]
    jmp .leave
.fail:
    xor eax,eax
    xor edx,edx
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o esi=idx -> eax
sauti_opus_ogg_parse_link_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,64
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov eax,esi
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r13+O_LINKS]
    add r14,rax
    xor eax,eax
    mov [r12],rax
    mov qword [r12+8],-1
    mov qword [r12+16],-1
    mov [r12+24],rax
    mov [r12+32],rax
    cmp qword [r14+L_NPKT],2
    jb .nohdr
    cmp dword [r14+L_CHANNELS],0
    jne .dur
    mov rax,[r14+L_PKT0]
    mov ecx,PKT_SIZE
    mul rcx
    mov r15,[r13+O_PKTS]
    add r15,rax
    mov rdi,[r13+O_BLOB]
    add rdi,[r15+P_OFF]
    mov esi,[r15+P_LEN]
    call sauti_opus_ogg_is_head_asm
    test eax,eax
    jz .nohead
    mov rdi,[r13+O_BLOB]
    add rdi,[r15+P_OFF]
    movzx eax,byte [rdi+8]
    shr eax,4
    jnz .ver
    movzx eax,byte [rdi+9]
    mov [r14+L_CHANNELS],eax
    movzx eax,word [rdi+10]
    mov [r14+L_PRESKIP],eax
    mov eax,[rdi+12]
    mov [r14+L_INPUT_RATE],eax
    movsx eax,word [rdi+16]
    mov [r14+L_GAIN_Q8],eax
    movzx eax,byte [rdi+18]
    mov [r14+L_FAMILY],eax
    cmp dword [r14+L_CHANNELS],1
    jl .zeroch
    mov eax,[r15+P_LEN]
    mov [r12+48],rax
    cmp dword [r14+L_FAMILY],0
    jne .famx
    cmp dword [r14+L_CHANNELS],2
    jg .fam0
    mov dword [r14+L_STREAMS],1
    xor eax,eax
    cmp dword [r14+L_CHANNELS],2
    sete al
    mov [r14+L_COUPLED],eax
    mov byte [r14+L_MAP],0
    mov byte [r14+L_MAP+1],1
    jmp .tags
.famx:
    mov eax,[r14+L_FAMILY]
    cmp eax,1
    je .fam1
    cmp eax,255
    jne .map
    jmp .need
.fam1:
    cmp dword [r14+L_CHANNELS],8
    jg .map
.need:
    mov ecx,[r14+L_CHANNELS]
    add ecx,21
    cmp [r12+48],rcx
    jb .nohead
    mov rdi,[r13+O_BLOB]
    add rdi,[r15+P_OFF]
    movzx eax,byte [rdi+19]
    mov [r14+L_STREAMS],eax
    movzx eax,byte [rdi+20]
    mov [r14+L_COUPLED],eax
    mov ecx,[r14+L_CHANNELS]
    lea rsi,[rdi+21]
    lea rdi,[r14+L_MAP]
    cld
    rep movsb
    mov eax,[r14+L_STREAMS]
    test eax,eax
    jz .map
    mov ecx,[r14+L_COUPLED]
    cmp ecx,eax
    ja .map
    add eax,ecx
    cmp eax,255
    ja .map
    xor ebx,ebx
.mchk:
    cmp ebx,[r14+L_CHANNELS]
    jge .tags
    movzx eax,byte [r14+L_MAP+rbx]
    cmp al,255
    je .mnxt
    mov ecx,[r14+L_STREAMS]
    add ecx,[r14+L_COUPLED]
    cmp eax,ecx
    jae .map
.mnxt:
    inc ebx
    jmp .mchk
.tags:
    mov rax,[r14+L_PKT0]
    inc rax
    mov ecx,PKT_SIZE
    mul rcx
    mov rbx,[r13+O_PKTS]
    add rbx,rax
    mov rdi,r13
    mov rsi,r14
    mov rdx,[r13+O_BLOB]
    add rdx,[rbx+P_OFF]
    mov ecx,[rbx+P_LEN]
    call parse_tags
    test eax,eax
    jnz .tagsfail
.dur:
    mov rbx,[r14+L_PKT0]
    add rbx,2
    cmp dword [r13+O_LIVE],0
    je .loop
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    cmp rbx,rax
    jae .seeddur
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    cmp dword [rax+P_DUR],0
    je .seeddur
    mov rax,[rax+P_START]
    mov [r12],rax
    jmp .loop
.seeddur:
    mov rax,[r14+L_DUR_TOTAL]
    mov [r12],rax
.loop:
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    cmp rbx,rax
    jae .done
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    mov r15,[r13+O_PKTS]
    add r15,rax
    cmp dword [r15+P_LEN],0
    je .keep
    cmp dword [r13+O_LIVE],0
    je .meta
    cmp dword [r15+P_DUR],0
    jne .keep
    cmp dword [r15+P_HOLE],0
    je .meta
.keep:
    mov rax,[r15+P_START]
    mov ecx,[r15+P_HOLE]
    add rax,rcx
    mov ecx,[r15+P_DUR]
    add rax,rcx
    mov [r12],rax
    jmp .hasg
.meta:
    mov rdi,[r13+O_BLOB]
    add rdi,[r15+P_OFF]
    mov esi,[r15+P_LEN]
    mov edx,[r14+L_STREAMS]
    call pkt_meta
    mov [r15+P_DUR],eax
    mov dword [r15+P_HOLE],0
    test edx,edx
    jz .nosilk
    mov dword [r14+L_HAS_SILK],1
.nosilk:
    mov rax,[r12]
    mov [r15+P_START],rax
    mov eax,[r15+P_DUR]
    add [r12],rax
    mov eax,[r15+P_LEN]
    add [r12+32],rax
.hasg:
    cmp dword [r15+P_HASG],0
    je .next
    cmp qword [r12+16],0
    jge .notfirst
    mov rax,[r15+P_GRAN]
    mov [r12+16],rax
    mov rax,[r12]
    mov [r12+24],rax
.notfirst:
    mov rax,[r15+P_GRAN]
    mov [r12+8],rax
.next:
    inc rbx
    jmp .loop
.done:
    mov rax,[r12]
    mov [r14+L_DUR_TOTAL],rax
    mov qword [r14+L_GP_START],0
    cmp qword [r12+16],0
    jl .nogp
    mov rax,[r12+16]
    cmp rax,[r12+24]
    jb .nogp
    sub rax,[r12+24]
    jz .nogp
    mov [r14+L_GP_START],rax
.nogp:
    mov rax,[r12]
    mov ecx,[r14+L_PRESKIP]
    cmp rax,rcx
    ja .subps
    xor eax,eax
    jmp .gotav
.subps:
    sub rax,rcx
.gotav:
    mov [r12+40],rax
    cmp qword [r12+8],0
    jl .settot
    mov rax,[r12+8]
    sub rax,[r14+L_GP_START]
    mov ecx,[r14+L_PRESKIP]
    sub rax,rcx
    jns .tpos
    xor eax,eax
.tpos:
    cmp rax,[r12+40]
    jae .settot
    mov [r12+40],rax
.settot:
    mov rax,[r12+40]
    mov [r14+L_TOTAL],rax
    test rax,rax
    jz .nobr
    mov rax,[r12+32]
    mov ecx,384000
    mul rcx
    mov r8,[r14+L_DUR_TOTAL]
    test r8,r8
    jnz .div
    mov r8,1
.div:
    div r8
    mov [r14+L_BITRATE],eax
    jmp .holes
.nobr:
    mov dword [r14+L_BITRATE],0
.holes:
    cmp dword [r14+L_HOLES],0
    je .ok
    mov rax,[r14+L_GP_START]
    mov [r12],rax
    xor eax,eax
    mov [r12+16],rax
    mov [r12+24],rax
    cmp dword [r13+O_LIVE],0
    je .hfrom
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    mov rbx,[r14+L_PKT0]
    add rbx,2
    cmp rbx,rax
    jae .hfrom
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    mov rax,[rax+P_START]
    add [r12],rax
.hfrom:
    mov rbx,[r14+L_PKT0]
    add rbx,2
.hloop:
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    cmp rbx,rax
    jae .hstarts
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    mov r15,[r13+O_PKTS]
    add r15,rax
    cmp dword [r15+P_DUR],0
    je .hnext
    cmp qword [r12+16],0
    jne .hacc
    mov [r12+24],r15
.hacc:
    mov eax,[r15+P_DUR]
    add [r12+16],rax
    cmp dword [r15+P_HASG],0
    je .hnext
    mov rax,[r15+P_GRAN]
    sub rax,[r12+16]
    cmp rax,[r12]
    jle .hsetend
    mov rdx,rax
    sub rdx,[r12]
    mov eax,0xFFFFFFFF
    cmp rdx,rax
    jbe .hfit
    mov edx,eax
.hfit:
    mov rcx,[r12+24]
    test rcx,rcx
    jz .hsetend
    mov [rcx+P_HOLE],edx
.hsetend:
    mov rax,[r15+P_GRAN]
    mov [r12],rax
    xor eax,eax
    mov [r12+16],rax
    mov [r12+24],rax
.hnext:
    inc rbx
    jmp .hloop
.hstarts:
    xor eax,eax
    mov [r12+32],rax
    cmp dword [r13+O_LIVE],0
    je .hsrbx
    mov rax,[r14+L_PKT0]
    add rax,2
    mov rcx,[r14+L_PKT0]
    add rcx,[r14+L_NPKT]
    cmp rax,rcx
    jae .hsrbx
    mov ecx,PKT_SIZE
    mul rcx
    add rax,[r13+O_PKTS]
    mov rax,[rax+P_START]
    mov [r12+32],rax
.hsrbx:
    mov rbx,[r14+L_PKT0]
    add rbx,2
.hsloop:
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    cmp rbx,rax
    jae .hsdone
    mov rax,rbx
    mov ecx,PKT_SIZE
    mul rcx
    mov r15,[r13+O_PKTS]
    add r15,rax
    mov rax,[r12+32]
    mov [r15+P_START],rax
    mov eax,[r15+P_HOLE]
    add rax,[r15+P_DUR]
    add [r12+32],rax
    inc rbx
    jmp .hsloop
.hsdone:
    mov rax,[r12+32]
    mov [r14+L_DUR_TOTAL],rax
    mov ecx,[r14+L_PRESKIP]
    cmp rax,rcx
    ja .hsubps
    xor eax,eax
    jmp .hgotav
.hsubps:
    sub rax,rcx
.hgotav:
    mov [r12+40],rax
    cmp qword [r12+8],0
    jl .hsettot
    mov rax,[r12+8]
    sub rax,[r14+L_GP_START]
    mov ecx,[r14+L_PRESKIP]
    sub rax,rcx
    jns .htpos
    xor eax,eax
.htpos:
    cmp rax,[r12+40]
    jae .hsettot
    mov [r12+40],rax
.hsettot:
    mov rax,[r12+40]
    mov [r14+L_TOTAL],rax
.ok:
    cmp dword [r13+O_LIVE],0
    je .ok0
    cmp dword [r14+L_MISSING],0
    je .ok0
    cmp dword [r13+O_PULL_EOF],0
    jne .ok0
    mov rax,-1
    mov [r14+L_TOTAL],rax
.ok0:
    xor eax,eax
    jmp .leave
.nohdr:
    mov rdi,r13
    mov esi,E_TRUNC
    lea rdx,[rel msg_nohdr]
    call oerr
    jmp .leave
.nohead:
    mov rdi,r13
    mov esi,E_UNSUP_FMT
    lea rdx,[rel msg_nohead]
    call oerr
    jmp .leave
.ver:
    mov rdi,r13
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_ver]
    call oerr
    jmp .leave
.zeroch:
    mov rdi,r13
    mov esi,E_CORRUPT
    lea rdx,[rel msg_zeroch]
    call oerr
    jmp .leave
.fam0:
    mov rdi,r13
    mov esi,E_CORRUPT
    lea rdx,[rel msg_fam0]
    call oerr
    jmp .leave
.map:
    mov rdi,r13
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_map]
    call oerr
    jmp .leave
.tagsfail:
    mov eax,E_NOMEM
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=rd -> eax
sauti_opus_ogg_load_file_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r15,4096
    xor ebx,ebx
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r15
    call [r11+H_ALLOC]
    test rax,rax
    jz .nomem
    mov r14,rax
.loop:
    cmp rbx,r15
    jne .rd
    mov eax,O_MAX_FILE
    cmp rbx,rax
    jae .lim
    mov rax,r15
    add rax,rax
    jc .lim
    mov r15,rax
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    mov rdx,r15
    call [r11+H_REALLOC]
    test rax,rax
    jz .nomemf
    mov r14,rax
.rd:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r13
    mov rdx,r14
    add rdx,rbx
    mov rcx,r15
    sub rcx,rbx
    call [r11+H_READ]
    test rax,rax
    js .rderr
    jz .done
    add rbx,rax
    jmp .loop
.done:
    test rbx,rbx
    jz .empty
    mov [r12+O_FILE],r14
    mov [r12+O_FILEN],rbx
    mov [r12+O_FILECAP],r15
    xor eax,eax
    jmp .leave
.lim:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    call [r11+H_FREE]
    mov rdi,r12
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_filelim]
    call oerr
    jmp .leave
.nomemf:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    call [r11+H_FREE]
.nomem:
    mov rdi,r12
    mov esi,E_NOMEM
    lea rdx,[rel msg_nomem]
    call oerr
    jmp .leave
.rderr:
    mov r15,rax
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    call [r11+H_FREE]
    mov rdi,r12
    mov esi,r15d
    lea rdx,[rel msg_read]
    call oerr
    jmp .leave
.empty:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    call [r11+H_FREE]
    mov rdi,r12
    mov esi,E_TRUNC
    lea rdx,[rel msg_empty]
    call oerr
.leave:
    lea rsp,[rbp-40]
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
    mov rbp,rsp
    push rbx
    push r12
    and rsp,-16
    mov r12,rdi
    cmp dword [r12+H_SIZE],HOST_MIN
    jb .no
    mov rax,[r12+H_INPUT_FLAGS]
    test rax,rax
    jz .no
    mov rdi,[r12+H_USER]
    call rax
    test eax,INPUT_SEEKABLE
    jnz .no
    mov eax,1
    jmp .leave
.no:
    xor eax,eax
.leave:
    lea rsp,[rbp-16]
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o -> eax
pull:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    cmp dword [r12+O_PULL_EOF],0
    jne .eof
    mov r14,[r12+O_FILE]
    mov r15,[r12+O_FILECAP]
    mov rbx,[r12+O_FILEN]
    test r14,r14
    jnz .have
    mov r15,4096
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r15
    call [r11+H_ALLOC]
    test rax,rax
    jz .nomem
    mov r14,rax
    mov [r12+O_FILE],rax
    mov [r12+O_FILECAP],r15
.have:
    cmp rbx,r15
    jne .rd
    mov eax,O_MAX_FILE
    cmp rbx,rax
    jae .lim
    mov rax,r15
    add rax,rax
    jc .lim
    mov r15,rax
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r14
    mov rdx,r15
    call [r11+H_REALLOC]
    test rax,rax
    jz .nomem
    mov r14,rax
    mov [r12+O_FILE],rax
    mov [r12+O_FILECAP],r15
.rd:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,[r12+O_RD]
    mov rdx,r14
    add rdx,rbx
    mov rcx,r15
    sub rcx,rbx
    call [r11+H_READ]
    test rax,rax
    js .rderr
    jz .gotend
    add rbx,rax
    mov [r12+O_FILEN],rbx
    xor eax,eax
    jmp .leave
.gotend:
    mov dword [r12+O_PULL_EOF],1
.eof:
    mov eax,EOF_OK
    jmp .leave
.lim:
    mov rdi,r12
    mov esi,E_UNSUP_FEAT
    lea rdx,[rel msg_filelim]
    call oerr
    jmp .leave
.nomem:
    mov rdi,r12
    mov esi,E_NOMEM
    lea rdx,[rel msg_nomem]
    call oerr
    jmp .leave
.rderr:
    cmp eax,E_WOULD_BLOCK
    je .leave
    mov r15,rax
    mov rdi,r12
    mov esi,r15d
    lea rdx,[rel msg_read]
    call oerr
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o -> eax
live_more:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    call pull
    cmp eax,E_WOULD_BLOCK
    je .leave
    test eax,eax
    jz .dx
    cmp eax,EOF_OK
    jne .leave
.dx:
    mov rdi,r12
    call sauti_opus_ogg_demux_asm
    test eax,eax
    jnz .leave
    xor r14d,r14d
.pl:
    cmp r14d,[r12+O_NLINKS]
    jge .ok
    mov eax,r14d
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea rdx,[r12+O_LINKS]
    add rdx,rax
    cmp qword [rdx+L_NPKT],2
    jb .pn
    mov rdi,r12
    mov esi,r14d
    call sauti_opus_ogg_parse_link_asm
    test eax,eax
    jnz .leave
.pn:
    inc r14d
    jmp .pl
.ok:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=decimal after '=' -> eax value, edx 1 if a signed Q7.8 decimal, else 0
parse_r128:
    xor eax,eax
    xor edx,edx
    xor r9d,r9d
    cmp byte [rdi],'-'
    jne .p
    mov edx,1
    inc rdi
    jmp .d
.p:
    cmp byte [rdi],'+'
    jne .d
    inc rdi
.d:
    movzx ecx,byte [rdi]
    test cl,cl
    jz .end
    sub cl,'0'
    cmp cl,9
    ja .bad
    inc r9d
    imul eax,10
    add eax,ecx
    cmp eax,32768
    ja .bad
    inc rdi
    jmp .d
.end:
    test r9d,r9d
    jz .bad
    test edx,edx
    jnz .neg
    cmp eax,32767
    ja .bad
    mov edx,1
    ret
.neg:
    neg eax
    mov edx,1
    ret
.bad:
    xor eax,eax
    xor edx,edx
    ret

; rdi=L -> eax extra Q7.8 from R128_TRACK_GAIN, else R128_ALBUM_GAIN, else 0
r128_extra:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    xor r13d,r13d
    xor r14d,r14d
    xor r15d,r15d
    xor ebx,ebx
    mov r10,[r12+L_CMT]
    test r10,r10
    jz .done
.loop:
    cmp ebx,[r12+L_NCMT]
    jge .done
    mov rdi,[r10+rbx*8]
    test rdi,rdi
    jz .next
    lea rsi,[rel str_r128_track]
    call field_is
    test eax,eax
    jz .album
    test r15d,1
    jnz .next
    mov rdi,[r10+rbx*8]
.skt:
    cmp byte [rdi],'='
    je .eqt
    inc rdi
    jmp .skt
.eqt:
    inc rdi
    call parse_r128
    test edx,edx
    jz .next
    mov r13d,eax
    or r15d,1
    jmp .next
.album:
    mov rdi,[r10+rbx*8]
    lea rsi,[rel str_r128_album]
    call field_is
    test eax,eax
    jz .next
    test r15d,2
    jnz .next
    mov rdi,[r10+rbx*8]
.ska:
    cmp byte [rdi],'='
    je .eqa
    inc rdi
    jmp .ska
.eqa:
    inc rdi
    call parse_r128
    test edx,edx
    jz .next
    mov r14d,eax
    or r15d,2
.next:
    inc ebx
    jmp .loop
.done:
    test r15d,1
    jz .trya
    mov eax,r13d
    jmp .leave
.trya:
    test r15d,2
    jz .zero
    mov eax,r14d
    jmp .leave
.zero:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=first_pkt rdx=skip
sauti_opus_ogg_rewind_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15,[r12+O_DECS]
    test r15,r15
    jz .onedec
    xor ebx,ebx
.rloop:
    cmp ebx,[r12+O_NSTREAMS]
    jge .nodec
    mov rdi,[r15+rbx*8]
    test rdi,rdi
    jz .rnext
    call sauti_opus_decoder_reset_asm wrt ..plt
.rnext:
    inc ebx
    jmp .rloop
.onedec:
    mov rax,[r12+O_DEC]
    test rax,rax
    jz .nodec
    mov rdi,rax
    call sauti_opus_decoder_reset_asm wrt ..plt
.nodec:
    mov [r12+O_PKT_I],r13
    mov [r12+O_SKIP_LEFT],r14
    xor eax,eax
    mov [r12+O_PCM_N],rax
    mov [r12+O_PCM_I],rax
    mov dword [r12+O_PEND],0
    mov dword [r12+O_FEC_USED],0
    mov eax,[r12+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea rdx,[r12+O_LINKS]
    add rdx,rax
    mov r13,rdx
    mov rdi,r13
    call r128_extra
    add eax,[r13+L_GAIN_Q8]
    mov edi,eax
    call sauti_opus_ogg_gain_of_asm
    movss [r12+O_GAIN],xmm0
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o -> eax
sauti_opus_ogg_setup_link_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov eax,[r12+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r12+O_LINKS]
    add r14,rax
    mov eax,[r14+L_STREAMS]
    shl eax,16
    or eax,[r14+L_COUPLED]
    cmp qword [r12+O_DECS],0
    je .rebuild
    cmp eax,[r12+O_DEC_CH]
    je .ready
.rebuild:
    mov r13,[r12+O_DECS]
    test r13,r13
    jz .freed
    xor ebx,ebx
.fold:
    cmp ebx,[r12+O_NSTREAMS]
    jge .farr
    mov rdi,[r13+rbx*8]
    test rdi,rdi
    jz .fnxt
    call sauti_opus_decoder_free_asm wrt ..plt
.fnxt:
    inc ebx
    jmp .fold
.farr:
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov rsi,r13
    call [r11+H_FREE]
    xor eax,eax
    mov [r12+O_DECS],rax
    mov [r12+O_DEC],rax
.freed:
    mov eax,[r14+L_STREAMS]
    test eax,eax
    jz .nomem
    mov [r12+O_NSTREAMS],eax
    shl eax,3
    mov r11,[r12+O_HOST]
    mov rdi,[r11+H_USER]
    mov esi,eax
    call [r11+H_ALLOC]
    test rax,rax
    jz .nomem
    mov [r12+O_DECS],rax
    mov rdi,rax
    mov ecx,[r12+O_NSTREAMS]
    xor eax,eax
    cld
    rep stosq
    xor r15d,r15d
.mk:
    cmp r15d,[r14+L_STREAMS]
    jge .mkd
    mov edi,1
    cmp r15d,[r14+L_COUPLED]
    jae .m1
    mov edi,2
.m1:
    lea rsi,[r12+O_MEM]
    call sauti_opus_decoder_new_asm wrt ..plt
    mov rcx,[r12+O_DECS]
    mov [rcx+r15*8],rax
    test rax,rax
    jz .nomem
    inc r15d
    jmp .mk
.mkd:
    mov rcx,[r12+O_DECS]
    mov rax,[rcx]
    mov [r12+O_DEC],rax
    mov eax,[r14+L_STREAMS]
    shl eax,16
    or eax,[r14+L_COUPLED]
    mov [r12+O_DEC_CH],eax
.ready:
    xor eax,eax
    mov [r12+O_OUT_POS],rax
    mov rdi,r12
    mov rsi,[r14+L_PKT0]
    add rsi,2
    mov edx,[r14+L_PRESKIP]
    call sauti_opus_ogg_rewind_asm
    xor eax,eax
    jmp .leave
.nomem:
    mov rdi,r12
    mov esi,E_NOMEM
    lea rdx,[rel msg_nomem]
    call oerr
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=a rsi=b -> eax 1 if equal
streq:
.lp:
    movzx ecx,byte [rdi]
    movzx edx,byte [rsi]
    cmp ecx,edx
    jne .no
    inc rdi
    inc rsi
    test ecx,ecx
    jnz .lp
    mov eax,1
    ret
.no:
    xor eax,eax
    ret

; rdi=value -> eax 1 if stereo/on/1/2
opt_is_on:
    test rdi,rdi
    jz .no
    mov r8,rdi
    lea rsi,[rel str_stereo]
    call streq
    test eax,eax
    jnz .yes
    mov rdi,r8
    lea rsi,[rel str_on]
    call streq
    test eax,eax
    jnz .yes
    mov rdi,r8
    lea rsi,[rel str_one]
    call streq
    test eax,eax
    jnz .yes
    mov rdi,r8
    lea rsi,[rel str_two]
    call streq
    test eax,eax
    jnz .yes
.no:
    xor eax,eax
    ret
.yes:
    mov eax,1
    ret

; rdi=o esi=n frames. Fold >2ch pcm to stereo when o->downmix.
downmix_pcm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    movsxd r15,esi
    cmp dword [r12+O_DOWNMIX],0
    je .leave
    test r15,r15
    jle .leave
    mov eax,[r12+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r12+O_LINKS]
    add r14,rax
    mov r13d,[r14+L_CHANNELS]
    cmp r13d,2
    jle .leave
    mov r8,[r12+O_PCM]
    test r8,r8
    jz .leave
    cmp dword [r14+L_FAMILY],1
    jne .fam255
    cmp r13d,3
    jl .fam255
    cmp r13d,8
    jg .fam255
    lea r11,[rel dm_coef]
    mov eax,r13d
    sub eax,3
    shl eax,6
    add r11,rax
    xor ebx,ebx
.tloop:
    cmp rbx,r15
    jge .leave
    xorps xmm0,xmm0
    xorps xmm1,xmm1
    xor ecx,ecx
.clp:
    cmp ecx,r13d
    jge .store
    mov esi,ebx
    imul esi,r13d
    add esi,ecx
    movss xmm2,[r8+rsi*4]
    mov eax,ecx
    shl eax,3
    movss xmm3,[r11+rax]
    mulss xmm3,xmm2
    addss xmm0,xmm3
    movss xmm3,[r11+rax+4]
    mulss xmm3,xmm2
    addss xmm1,xmm3
    inc ecx
    jmp .clp
.store:
    mov esi,ebx
    add esi,esi
    movss [r8+rsi*4],xmm0
    movss [r8+rsi*4+4],xmm1
    inc ebx
    jmp .tloop
.fam255:
    xor eax,eax
    xor edx,edx
    xor ecx,ecx
.cnt:
    cmp ecx,r13d
    jge .cntd
    movzx ebx,byte [r14+L_MAP+rcx]
    cmp bl,255
    je .cnxt
    test ecx,1
    jnz .codd
    inc eax
    jmp .cnxt
.codd:
    inc edx
.cnxt:
    inc ecx
    jmp .cnt
.cntd:
    xorps xmm4,xmm4
    xorps xmm5,xmm5
    test eax,eax
    jz .nol
    cvtsi2ss xmm4,eax
    sqrtss xmm4,xmm4
    movss xmm3,[rel fone]
    divss xmm3,xmm4
    movss xmm4,xmm3
.nol:
    test edx,edx
    jz .nor
    cvtsi2ss xmm5,edx
    sqrtss xmm5,xmm5
    movss xmm3,[rel fone]
    divss xmm3,xmm5
    movss xmm5,xmm3
.nor:
    mov r8,[r12+O_PCM]
    xor ebx,ebx
.t2:
    cmp rbx,r15
    jge .leave
    xorps xmm0,xmm0
    xorps xmm1,xmm1
    xor ecx,ecx
.c2:
    cmp ecx,r13d
    jge .st2
    movzx eax,byte [r14+L_MAP+rcx]
    cmp al,255
    je .c2n
    mov esi,ebx
    imul esi,r13d
    add esi,ecx
    movss xmm2,[r8+rsi*4]
    test ecx,1
    jnz .radd
    mulss xmm2,xmm4
    addss xmm0,xmm2
    jmp .c2n
.radd:
    mulss xmm2,xmm5
    addss xmm1,xmm2
.c2n:
    inc ecx
    jmp .c2
.st2:
    mov esi,ebx
    add esi,esi
    movss [r8+rsi*4],xmm0
    movss [r8+rsi*4+4],xmm1
    inc ebx
    jmp .t2
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o -> eax
sauti_opus_ogg_produce_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,PK_SIZE+16
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
.loop:
    cmp dword [r13+O_LIVE],0
    je .ntrim
    mov rdi,r13
    call trim_live
.ntrim:
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r13+O_LINKS]
    add r14,rax
    mov rax,[r14+L_PKT0]
    add rax,[r14+L_NPKT]
    cmp [r13+O_PKT_I],rax
    jae .eof
    mov rax,[r13+O_PKT_I]
    mov ecx,PKT_SIZE
    mul rcx
    mov r15,[r13+O_PKTS]
    add r15,rax
    cmp dword [r15+P_DUR],0
    jne .use
    cmp dword [r15+P_HOLE],0
    jne .use
    inc qword [r13+O_PKT_I]
    mov dword [r13+O_FEC_USED],0
    jmp .loop
.use:
    cmp dword [r15+P_HOLE],0
    je .pkt
    cmp dword [r13+O_FEC_USED],O_FEC_DONE
    je .pkt
    mov rdi,r13
    mov rsi,r15
    call emit_hole
    test eax,eax
    jle .holenone
    mov ebx,eax
    cmp dword [r13+O_FEC_USED],0
    jne .gotn
    mov dword [r13+O_FEC_USED],O_FEC_DONE
    jmp .gotn
.holenone:
    mov dword [r13+O_FEC_USED],O_FEC_DONE
.pkt:
    cmp dword [r15+P_DUR],0
    jne .dec
    inc qword [r13+O_PKT_I]
    mov dword [r13+O_FEC_USED],0
    jmp .loop
.dec:
    inc qword [r13+O_PKT_I]
    mov dword [r13+O_FEC_USED],0
    cmp dword [r14+L_FAMILY],0
    jne .ms
    mov rdi,[r13+O_BLOB]
    add rdi,[r15+P_OFF]
    mov esi,[r15+P_LEN]
    xor edx,edx
    mov rcx,r12
    call sauti_opus_packet_parse_asm wrt ..plt
    test eax,eax
    jz .loop
    mov rdi,[r13+O_DEC]
    mov rsi,r12
    mov rdx,[r13+O_PCM]
    call sauti_opus_decoder_decode_asm wrt ..plt
    test eax,eax
    jle .bad
    mov ebx,eax
    jmp .gotn
.ms:
    mov rdi,r13
    mov rsi,[r13+O_BLOB]
    add rsi,[r15+P_OFF]
    mov edx,[r15+P_LEN]
    xor ecx,ecx
    call decode_ms
    test eax,eax
    jle .bad
    mov ebx,eax
.gotn:
    mov rdi,[r13+O_PCM]
    movsxd rsi,ebx
    movsxd rax,dword [r14+L_CHANNELS]
    imul rsi,rax
    movss xmm0,[r13+O_GAIN]
    call sauti_opus_ogg_apply_gain_asm
    mov rdi,r13
    mov esi,ebx
    call downmix_pcm
    movsxd rax,ebx
    cmp rax,[r13+O_SKIP_LEFT]
    jb .skn
    mov rax,[r13+O_SKIP_LEFT]
.skn:
    sub [r13+O_SKIP_LEFT],rax
    mov [r13+O_PCM_I],rax
    movsxd rax,ebx
    mov [r13+O_PCM_N],rax
    cmp [r13+O_PCM_I],rax
    jb .ok
    jmp .loop
.ok:
    xor eax,eax
    jmp .leave
.eof:
    cmp dword [r13+O_LIVE],0
    je .realeof
    cmp dword [r13+O_PULL_EOF],0
    jne .realeof
    mov rdi,r13
    call live_more
    cmp eax,E_WOULD_BLOCK
    je .leave
    test eax,eax
    jz .loop
    cmp eax,EOF_OK
    je .loop
    jmp .leave
.realeof:
    mov eax,EOF_OK
    jmp .leave
.bad:
    mov rdi,r13
    mov esi,E_CORRUPT
    lea rdx,[rel msg_badpkt]
    call oerr
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=data rdx=len ecx=fec -> eax samples (0 = fail)
decode_ms:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,PK_SIZE+64
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov [r12+PK_SIZE],rsi
    mov [r12+PK_SIZE+8],rdx
    mov qword [r12+PK_SIZE+16],-1
    mov [r12+PK_SIZE+24],ecx
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r13+O_LINKS]
    add r14,rax
    xor r15d,r15d
.sloop:
    cmp r15d,[r14+L_STREAMS]
    jge .sdone
    mov edx,1
    mov eax,[r14+L_STREAMS]
    dec eax
    cmp r15d,eax
    jb .self
    xor edx,edx
.self:
    mov rdi,[r12+PK_SIZE]
    mov rsi,[r12+PK_SIZE+8]
    mov rcx,r12
    call sauti_opus_packet_parse_asm wrt ..plt
    test eax,eax
    jz .fail
    mov rax,[r13+O_DECS]
    test rax,rax
    jz .fail
    mov rdi,[rax+r15*8]
    test rdi,rdi
    jz .fail
    mov rsi,r12
    mov rdx,[r13+O_PCM_MS]
    test rdx,rdx
    jz .fail
    cmp dword [r12+PK_SIZE+24],0
    jne .dofec
    call sauti_opus_decoder_decode_asm wrt ..plt
    jmp .gotd
.dofec:
    call sauti_opus_decoder_decode_fec_asm wrt ..plt
.gotd:
    test eax,eax
    jle .fail
    cmp qword [r12+PK_SIZE+16],-1
    jne .chk
    movsxd rax,eax
    mov [r12+PK_SIZE+16],rax
    mov rdi,[r13+O_PCM]
    test rdi,rdi
    jz .fail
    mov ecx,[r14+L_CHANNELS]
    imul ecx,eax
    xor eax,eax
    cld
    rep stosd
    jmp .mix
.chk:
    movsxd rax,eax
    cmp rax,[r12+PK_SIZE+16]
    jne .fail
.mix:
    mov eax,1
    cmp r15d,[r14+L_COUPLED]
    jae .sch
    mov eax,2
.sch:
    mov [r12+PK_SIZE+32],eax
    xor ebx,ebx
.clp:
    cmp ebx,[r14+L_CHANNELS]
    jge .cadv
    movzx eax,byte [r14+L_MAP+rbx]
    cmp al,255
    je .cnxt
    mov ecx,[r14+L_COUPLED]
    add ecx,ecx
    cmp eax,ecx
    jae .mono
    mov edx,eax
    shr edx,1
    and eax,1
    jmp .got
.mono:
    sub eax,ecx
    add eax,[r14+L_COUPLED]
    mov edx,eax
    xor eax,eax
.got:
    cmp edx,r15d
    jne .cnxt
    mov [r12+PK_SIZE+40],eax
    mov r8,[r13+O_PCM_MS]
    mov r9,[r13+O_PCM]
    mov r10,[r12+PK_SIZE+16]
    xor ecx,ecx
.tlp:
    cmp rcx,r10
    jge .cnxt
    mov esi,ecx
    imul esi,[r12+PK_SIZE+32]
    add esi,[r12+PK_SIZE+40]
    movss xmm0,[r8+rsi*4]
    mov esi,ecx
    imul esi,[r14+L_CHANNELS]
    add esi,ebx
    movss [r9+rsi*4],xmm0
    inc ecx
    jmp .tlp
.cnxt:
    inc ebx
    jmp .clp
.cadv:
    mov rax,[r12+P_CONS]
    cmp [r12+PK_SIZE+8],rax
    jb .fail
    add [r12+PK_SIZE],rax
    sub [r12+PK_SIZE+8],rax
    inc r15d
    jmp .sloop
.sdone:
    mov eax,[r12+PK_SIZE+16]
    cmp qword [r12+PK_SIZE+16],-1
    je .fail
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o esi=samples -> eax
conceal_ms:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,64
    and rsp,-16
    mov r13,rdi
    movsxd rax,esi
    mov [rsp],rax
    mov qword [rsp+8],-1
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r13+O_LINKS]
    add r14,rax
    xor r15d,r15d
.sloop:
    cmp r15d,[r14+L_STREAMS]
    jge .sdone
    mov rax,[r13+O_DECS]
    test rax,rax
    jz .fail
    mov rdi,[rax+r15*8]
    test rdi,rdi
    jz .fail
    mov esi,[rsp]
    mov rdx,[r13+O_PCM_MS]
    test rdx,rdx
    jz .fail
    call sauti_opus_decoder_conceal_asm wrt ..plt
    test eax,eax
    jle .fail
    cmp qword [rsp+8],-1
    jne .chk
    movsxd rax,eax
    mov [rsp+8],rax
    mov rdi,[r13+O_PCM]
    test rdi,rdi
    jz .fail
    mov ecx,[r14+L_CHANNELS]
    imul ecx,eax
    xor eax,eax
    cld
    rep stosd
    jmp .mix
.chk:
    movsxd rax,eax
    cmp rax,[rsp+8]
    jne .fail
.mix:
    mov eax,1
    cmp r15d,[r14+L_COUPLED]
    jae .sch
    mov eax,2
.sch:
    mov [rsp+16],eax
    xor ebx,ebx
.clp:
    cmp ebx,[r14+L_CHANNELS]
    jge .cadv
    movzx eax,byte [r14+L_MAP+rbx]
    cmp al,255
    je .cnxt
    mov ecx,[r14+L_COUPLED]
    add ecx,ecx
    cmp eax,ecx
    jae .mono
    mov edx,eax
    shr edx,1
    and eax,1
    jmp .got
.mono:
    sub eax,ecx
    add eax,[r14+L_COUPLED]
    mov edx,eax
    xor eax,eax
.got:
    cmp edx,r15d
    jne .cnxt
    mov [rsp+24],eax
    mov r8,[r13+O_PCM_MS]
    mov r9,[r13+O_PCM]
    mov r10,[rsp+8]
    xor ecx,ecx
.tlp:
    cmp rcx,r10
    jge .cnxt
    mov esi,ecx
    imul esi,[rsp+16]
    add esi,[rsp+24]
    movss xmm0,[r8+rsi*4]
    mov esi,ecx
    imul esi,[r14+L_CHANNELS]
    add esi,ebx
    movss [r9+rsi*4],xmm0
    inc ecx
    jmp .tlp
.cnxt:
    inc ebx
    jmp .clp
.cadv:
    inc r15d
    jmp .sloop
.sdone:
    mov eax,[rsp+8]
    cmp qword [rsp+8],-1
    je .fail
    jmp .leave
.fail:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=p -> eax samples of this hole chunk
emit_hole:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,PK_SIZE+32
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r15,rsp
    mov eax,[r12+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r12+O_LINKS]
    add r14,rax
    cmp dword [r12+O_FEC_USED],0
    jne .plc
    mov eax,[r13+P_HOLE]
    mov [r12+O_FEC_USED],eax
    cmp dword [r14+L_FAMILY],0
    jne .msfec
    mov rdi,[r12+O_BLOB]
    add rdi,[r13+P_OFF]
    mov esi,[r13+P_LEN]
    xor edx,edx
    mov rcx,r15
    call sauti_opus_packet_parse_asm wrt ..plt
    test eax,eax
    jz .plc
    mov rdi,[r12+O_DEC]
    mov rsi,r15
    mov rdx,[r12+O_PCM]
    call sauti_opus_decoder_decode_fec_asm wrt ..plt
    test eax,eax
    jle .plc
    jmp .takefec
.msfec:
    mov rdi,r12
    mov rsi,[r12+O_BLOB]
    add rsi,[r13+P_OFF]
    mov edx,[r13+P_LEN]
    mov ecx,1
    call decode_ms
    test eax,eax
    jle .plc
.takefec:
    mov ebx,eax
    mov eax,[r12+O_FEC_USED]
    cmp ebx,eax
    jbe .fecok
    mov ebx,eax
.fecok:
    sub [r12+O_FEC_USED],ebx
    mov eax,ebx
    jmp .leave
.plc:
    mov eax,[r12+O_FEC_USED]
    test eax,eax
    jz .z
    mov ebx,eax
    cmp ebx,960
    jbe .ncap
    mov ebx,960
.ncap:
    mov eax,ebx
    xor edx,edx
    mov ecx,120
    div ecx
    imul eax,eax,120
    mov ebx,eax
    test ebx,ebx
    jz .odd
    cmp dword [r14+L_FAMILY],0
    jne .msplc
    mov rdi,[r12+O_DEC]
    mov esi,ebx
    mov rdx,[r12+O_PCM]
    call sauti_opus_decoder_conceal_asm wrt ..plt
    test eax,eax
    jle .z
    mov ebx,eax
    jmp .takeplc
.msplc:
    mov rdi,r12
    mov esi,ebx
    call conceal_ms
    test eax,eax
    jle .z
    mov ebx,eax
.takeplc:
    mov eax,[r12+O_FEC_USED]
    cmp ebx,eax
    jbe .plcok
    mov ebx,eax
.plcok:
    sub [r12+O_FEC_USED],ebx
    mov eax,ebx
    jmp .leave
.odd:
    mov ebx,[r12+O_FEC_USED]
    test ebx,ebx
    jz .z
    mov r15d,ebx
    mov eax,ebx
    xor edx,edx
    mov ecx,120
    div ecx
    test edx,edx
    jz .oddn
    mov eax,r15d
    add eax,120
    sub eax,edx
    mov ebx,eax
.oddn:
    cmp dword [r14+L_FAMILY],0
    jne .msodd
    mov rdi,[r12+O_DEC]
    mov esi,ebx
    mov rdx,[r12+O_PCM]
    call sauti_opus_decoder_conceal_asm wrt ..plt
    test eax,eax
    jle .z
    jmp .oddok
.msodd:
    mov rdi,r12
    mov esi,ebx
    call conceal_ms
    test eax,eax
    jle .z
.oddok:
    mov dword [r12+O_FEC_USED],0
    mov eax,r15d
    jmp .leave
.z:
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=o rsi=info
sauti_opus_ogg_fill_info_asm:
    push rbx
    mov r8,rdi
    mov rbx,rsi
    mov rdi,rsi
    xor eax,eax
    mov ecx,INFO_SIZE/8
    cld
    rep stosq
    mov rdi,rbx
    mov dword [rdi+I_SIZE],INFO_SIZE
    mov dword [rdi+I_RATE],48000
    mov eax,[r8+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea rdx,[r8+O_LINKS]
    add rdx,rax
    mov eax,[rdx+L_CHANNELS]
    cmp dword [r8+O_DOWNMIX],0
    je .chok
    cmp eax,2
    jle .chok
    mov eax,2
.chok:
    mov [rdi+I_CH],eax
    mov ecx,STREAM_FLAGS
    cmp dword [r8+O_LIVE],0
    je .fl
    mov ecx,STREAM_LIVE_FL
.fl:
    mov [rdi+I_FLAGS],ecx
    cmp eax,1
    je .mono
    cmp eax,2
    je .st
    mov qword [rdi+I_MASK],0
    jmp .maskd
.st:
    mov qword [rdi+I_MASK],LAYOUT_STEREO
    jmp .maskd
.mono:
    mov qword [rdi+I_MASK],LAYOUT_MONO
.maskd:
    mov dword [rdi+I_FMT],FMT_F32
    cmp dword [r8+O_LIVE],0
    je .tot
    mov rax,-1
    mov [rdi+I_TOTAL],rax
    mov eax,[rdx+L_PRESKIP]
    mov [rdi+I_PRIM],rax
    mov qword [rdi+I_ENDP],0
    jmp .endp
.tot:
    mov rax,[rdx+L_TOTAL]
    mov [rdi+I_TOTAL],rax
    mov eax,[rdx+L_PRESKIP]
    mov [rdi+I_PRIM],rax
    mov eax,[rdx+L_PRESKIP]
    add rax,[rdx+L_TOTAL]
    cmp [rdx+L_DUR_TOTAL],rax
    jbe .noend
    mov rcx,[rdx+L_DUR_TOTAL]
    sub rcx,rax
    mov [rdi+I_ENDP],rcx
    jmp .endp
.noend:
    mov qword [rdi+I_ENDP],0
.endp:
    mov eax,[rdx+L_BITRATE]
    mov [rdi+I_BR],eax
    lea rsi,[rel str_opus]
    lea rdi,[rbx+I_CNAME]
    mov ecx,5
    rep movsb
    lea rsi,[rel str_Opus]
    lea rdi,[rbx+I_CPROF]
    mov ecx,5
    rep movsb
    lea rsi,[rel str_ogg]
    lea rdi,[rbx+I_CONT]
    mov ecx,4
    rep movsb
    pop rbx
    ret

; rdi=o -> eax
sauti_opus_ogg_end_link_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov eax,[r12+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r14,[r12+O_LINKS]
    add r14,rax
    mov eax,[r12+O_LINK]
    inc eax
    cmp eax,[r12+O_NLINKS]
    jge .last
    mov [r12+O_LINK],eax
    mov rdi,r12
    call sauti_opus_ogg_setup_link_asm
    test eax,eax
    jnz .leave
    mov eax,E_FMTCHG
    jmp .leave
.last:
    cmp dword [r14+L_MISSING],0
    je .eof
    mov rdi,r12
    mov esi,E_TRUNC
    lea rdx,[rel msg_noeos]
    call oerr
    jmp .leave
.eof:
    mov eax,EOF_OK
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state rsi=dst rdx=dst_frames rcx=frames -> eax
sauti_opus_ogg_read_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,32
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov r14,rsi
    mov r15,rdx
    mov [r12],rcx
    xor eax,eax
    mov [rcx],rax
    cmp dword [r13+O_PEND],0
    je .go
    mov eax,[r13+O_PEND]
    jmp .leave
.go:
    xor ebx,ebx
.while:
    cmp rbx,r15
    jae .done
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea rdx,[r13+O_LINKS]
    add rdx,rax
    mov [r12+8],rdx
    mov eax,[rdx+L_CHANNELS]
    cmp dword [r13+O_DOWNMIX],0
    je .chok
    cmp eax,2
    jle .chok
    mov eax,2
.chok:
    mov [r12+16],rax
    mov rax,[r13+O_PCM_I]
    cmp rax,[r13+O_PCM_N]
    jb .copy
    mov rax,[r13+O_OUT_POS]
    cmp rax,[rdx+L_TOTAL]
    jb .prod
    test rbx,rbx
    jz .elink
    mov rax,[r12]
    mov [rax],rbx
    xor eax,eax
    jmp .leave
.elink:
    mov rdi,r13
    call sauti_opus_ogg_end_link_asm
    test eax,eax
    jz .while
    jmp .leave
.prod:
    mov rdi,r13
    call sauti_opus_ogg_produce_asm
    cmp eax,EOF_OK
    jne .pchk
    test rbx,rbx
    jz .elink2
    mov rax,[r12]
    mov [rax],rbx
    xor eax,eax
    jmp .leave
.elink2:
    mov rdi,r13
    call sauti_opus_ogg_end_link_asm
    test eax,eax
    jz .while
    jmp .leave
.pchk:
    test eax,eax
    jz .while
    cmp eax,E_WOULD_BLOCK
    jne .sticky
    test rbx,rbx
    jz .leave
    mov rcx,[r12]
    mov [rcx],rbx
    xor eax,eax
    jmp .leave
.sticky:
    mov [r13+O_PEND],eax
    test rbx,rbx
    jz .leave
    mov rcx,[r12]
    mov [rcx],rbx
    xor eax,eax
    jmp .leave
.copy:
    mov rax,[r13+O_PCM_N]
    sub rax,[r13+O_PCM_I]
    mov rdx,[r12+8]
    mov rcx,[rdx+L_TOTAL]
    sub rcx,[r13+O_OUT_POS]
    cmp rax,rcx
    jbe .have
    mov rax,rcx
.have:
    mov rcx,r15
    sub rcx,rbx
    cmp rcx,rax
    jbe .take
    mov rcx,rax
.take:
    mov r8,[r12+16]
    mov rdi,rbx
    imul rdi,r8
    shl rdi,2
    add rdi,r14
    mov rsi,[r13+O_PCM_I]
    imul rsi,r8
    shl rsi,2
    add rsi,[r13+O_PCM]
    mov rax,rcx
    imul rax,r8
    shl rax,2
    push rcx
    mov rcx,rax
    cld
    rep movsb
    pop rcx
    add [r13+O_PCM_I],rcx
    add [r13+O_OUT_POS],rcx
    add rbx,rcx
    mov rdx,[r12+8]
    mov rax,[r13+O_OUT_POS]
    cmp rax,[rdx+L_TOTAL]
    jb .while
    mov rax,[r13+O_PCM_N]
    mov [r13+O_PCM_I],rax
    jmp .while
.done:
    mov rax,[r12]
    mov [rax],rbx
    xor eax,eax
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state rsi=frame edx=flags rcx=actual -> eax
sauti_opus_ogg_seek_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,48
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov r14,rsi
    mov [r12],rcx
    cmp dword [r13+O_LIVE],0
    je .skok
    mov eax,E_NOT_SEEK
    jmp .leave
.skok:
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r15,[r13+O_LINKS]
    add r15,rax
    cmp r14,[r15+L_TOTAL]
    ja .oor
    mov eax,[r15+L_PRESKIP]
    add rax,r14
    mov [r12+8],rax
    mov ecx,O_PREROLL_CELT
    cmp dword [r15+L_HAS_SILK],0
    je .pr
    mov ecx,O_PREROLL_SILK
.pr:
    cmp rax,rcx
    ja .subpr
    xor eax,eax
    jmp .from
.subpr:
    sub rax,rcx
.from:
    mov [r12+16],rax
    mov rbx,[r15+L_PKT0]
    add rbx,2
    mov rax,[r15+L_PKT0]
    add rax,[r15+L_NPKT]
    mov [r12+24],rbx
    mov [r12+32],rax
    mov [r12+40],rbx
.bs:
    mov rax,[r12+24]
    cmp rax,[r12+32]
    jae .bsdone
    mov rcx,[r12+32]
    sub rcx,rax
    shr rcx,1
    add rcx,rax
    mov rax,rcx
    mov edx,PKT_SIZE
    mul rdx
    mov rdx,[r13+O_PKTS]
    add rdx,rax
    mov rax,[rdx+P_START]
    cmp rax,[r12+16]
    ja .bshi
    mov [r12+40],rcx
    inc rcx
    mov [r12+24],rcx
    jmp .bs
.bshi:
    mov [r12+32],rcx
    jmp .bs
.bsdone:
    mov rax,[r15+L_PKT0]
    add rax,[r15+L_NPKT]
    cmp [r12+40],rax
    jb .iok
    cmp qword [r15+L_NPKT],2
    jbe .iok
    dec rax
    mov [r12+40],rax
.iok:
    mov [r13+O_OUT_POS],r14
    mov rax,[r12+40]
    mov ecx,PKT_SIZE
    mul rcx
    mov rdx,[r13+O_PKTS]
    add rdx,rax
    mov rax,[r12+8]
    xor ecx,ecx
    cmp rax,[rdx+P_START]
    jbe .sk0
    sub rax,[rdx+P_START]
    mov rcx,rax
.sk0:
    mov rdi,r13
    mov rsi,[r12+40]
    mov rdx,rcx
    call sauti_opus_ogg_rewind_asm
    mov rax,[r12]
    test rax,rax
    jz .ok
    mov [rax],r14
.ok:
    xor eax,eax
    jmp .leave
.oor:
    mov eax,E_OUT_RANGE
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=user=host rsi=n -> rax. Address-taken into SautiOpusMem.alloc.
sauti_opus_ogg_host_alloc:
    mov rax,rdi
    mov rdi,[rax+H_USER]
    jmp [rax+H_ALLOC]

; rdi=user=host rsi=ptr. Address-taken into SautiOpusMem.release.
sauti_opus_ogg_host_free:
    mov rax,rdi
    mov rdi,[rax+H_USER]
    jmp [rax+H_FREE]

; rdi=o
sauti_opus_ogg_free_all_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,16
    and rsp,-16
    test rdi,rdi
    jz .leave
    mov r12,rdi
    mov r13,[r12+O_HOST]
    xor r14d,r14d
.ilink:
    cmp r14d,[r12+O_NLINKS]
    jge .ldone
    mov eax,r14d
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r15,[r12+O_LINKS]
    add r15,rax
    mov rsi,[r15+L_VENDOR]
    test rsi,rsi
    jz .nov
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.nov:
    mov rax,[r15+L_CMT]
    mov [rsp],rax
    test rax,rax
    jz .nexti
    xor ebx,ebx
.kloop:
    cmp ebx,[r15+L_NCMT]
    jge .fcmt
    mov rcx,[rsp]
    mov rsi,[rcx+rbx*8]
    test rsi,rsi
    jz .knext
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.knext:
    inc ebx
    jmp .kloop
.fcmt:
    mov rdi,[r13+H_USER]
    mov rsi,[rsp]
    call [r13+H_FREE]
.nexti:
    inc r14d
    jmp .ilink
.ldone:
    mov r15,[r12+O_DECS]
    test r15,r15
    jz .onedec
    xor ebx,ebx
.dloop:
    cmp ebx,[r12+O_NSTREAMS]
    jge .darr
    mov rdi,[r15+rbx*8]
    test rdi,rdi
    jz .dnxt
    call sauti_opus_decoder_free_asm wrt ..plt
.dnxt:
    inc ebx
    jmp .dloop
.darr:
    mov rdi,[r13+H_USER]
    mov rsi,r15
    call [r13+H_FREE]
    jmp .nodec
.onedec:
    mov rdi,[r12+O_DEC]
    test rdi,rdi
    jz .nodec
    call sauti_opus_decoder_free_asm wrt ..plt
.nodec:
    mov rsi,[r12+O_PCM_MS]
    test rsi,rsi
    jz .noms
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.noms:
    mov rsi,[r12+O_PCM]
    test rsi,rsi
    jz .nopcm
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.nopcm:
    mov rsi,[r12+O_FILE]
    test rsi,rsi
    jz .nofile
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.nofile:
    mov rsi,[r12+O_BLOB]
    test rsi,rsi
    jz .noblob
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.noblob:
    mov rsi,[r12+O_PKTS]
    test rsi,rsi
    jz .nopkts
    mov rdi,[r13+H_USER]
    call [r13+H_FREE]
.nopkts:
    mov rdi,[r13+H_USER]
    mov rsi,r12
    call [r13+H_FREE]
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=self rsi=host rdx=reader rcx=info r8=state -> eax
sauti_opus_ogg_open_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,16
    and rsp,-16
    mov r13,rsi
    mov r14,rdx
    mov r15,rcx
    mov rbx,r8
    xor eax,eax
    mov [rbx],rax
    test r13,r13
    jz .invarg
    cmp qword [r13+H_ALLOC],0
    je .invarg
    cmp qword [r13+H_FREE],0
    je .invarg
    cmp qword [r13+H_READ],0
    je .invarg
    cmp qword [r13+H_REALLOC],0
    je .invarg
    test r15,r15
    jz .invarg
    mov rdi,[r13+H_USER]
    mov esi,OPUS_SIZE
    call [r13+H_ALLOC]
    test rax,rax
    jz .nomem
    mov r12,rax
    mov rdi,r12
    xor eax,eax
    mov ecx,OPUS_QWORDS
    cld
    rep stosq
    mov [r12+O_HOST],r13
    lea rax,[rel sauti_opus_ogg_host_alloc]
    mov [r12+O_MEM_ALLOC],rax
    lea rax,[rel sauti_opus_ogg_host_free]
    mov [r12+O_MEM_RELEASE],rax
    mov [r12+O_MEM_USER],r13
    mov [r12+O_RD],r14
    mov dword [r12+O_DX_EXPECT],1
    mov dword [r12+O_DX_LINK],-1
    mov rdi,r13
    mov rsi,r14
    call is_live
    mov [r12+O_LIVE],eax
    xor eax,eax
    mov [r12+O_DOWNMIX],eax
    cmp dword [r13+H_SIZE],HOST_OPT_MIN
    jb .nodm
    cmp qword [r13+H_OPTION],0
    je .nodm
    mov rdi,[r13+H_USER]
    lea rsi,[rel str_opus_dm]
    call [r13+H_OPTION]
    test rax,rax
    jz .nodm
    mov rdi,rax
    call opt_is_on
    mov [r12+O_DOWNMIX],eax
.nodm:
    cmp dword [r12+O_LIVE],0
    jne .live
    mov rdi,r12
    mov rsi,r14
    call sauti_opus_ogg_load_file_asm
    test eax,eax
    jnz .fail_o
    mov rdi,r12
    call sauti_opus_ogg_demux_asm
    test eax,eax
    jnz .fail_all
    xor r14d,r14d
.plink:
    cmp r14d,[r12+O_NLINKS]
    jge .pldone
    mov rdi,r12
    mov esi,r14d
    call sauti_opus_ogg_parse_link_asm
    test eax,eax
    jnz .fail_all
    inc r14d
    jmp .plink
.live:
    mov rdi,r12
    call live_more
    cmp eax,E_WOULD_BLOCK
    je .fail_all
    test eax,eax
    jz .lchk
    cmp eax,EOF_OK
    jne .fail_all
.lchk:
    cmp dword [r12+O_NLINKS],1
    jl .lneed
    cmp qword [r12+O_LINKS+L_NPKT],2
    jae .pldone
.lneed:
    cmp dword [r12+O_PULL_EOF],0
    je .live
    mov rdi,r12
    mov esi,E_TRUNC
    lea rdx,[rel msg_nohdr]
    call oerr
    jmp .fail_all
.pldone:
    xor r14d,r14d
    xor ecx,ecx
.mch:
    cmp ecx,[r12+O_NLINKS]
    jge .gotch
    mov eax,ecx
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea rdx,[r12+O_LINKS]
    add rdx,rax
    mov eax,[rdx+L_CHANNELS]
    cmp eax,r14d
    cmovg r14d,eax
    inc ecx
    jmp .mch
.gotch:
    test r14d,r14d
    jz .fail_pcm
    mov eax,5760
    imul eax,r14d
    shl eax,2
    mov rdi,[r13+H_USER]
    mov esi,eax
    call [r13+H_ALLOC]
    test rax,rax
    jz .fail_pcm
    mov [r12+O_PCM],rax
    mov rdi,[r13+H_USER]
    mov esi,PCM_MS_BYTES
    call [r13+H_ALLOC]
    test rax,rax
    jz .fail_pcm
    mov [r12+O_PCM_MS],rax
    xor eax,eax
    mov [r12+O_LINK],eax
    mov rdi,r12
    call sauti_opus_ogg_setup_link_asm
    test eax,eax
    jnz .fail_all
    mov rdi,r12
    mov rsi,r15
    call sauti_opus_ogg_fill_info_asm
    mov [rbx],r12
    xor eax,eax
    jmp .leave
.fail_pcm:
    mov rdi,r12
    call sauti_opus_ogg_free_all_asm
    mov eax,E_NOMEM
    jmp .leave
.fail_all:
    mov [rsp],eax
    mov rdi,r12
    call sauti_opus_ogg_free_all_asm
    mov eax,[rsp]
    jmp .leave
.fail_o:
    mov [rsp],eax
    mov rdi,[r13+H_USER]
    mov rsi,r12
    call [r13+H_FREE]
    mov eax,[rsp]
    jmp .leave
.nomem:
    mov eax,E_NOMEM
    jmp .leave
.invarg:
    mov eax,E_INVARG
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state -> eax
sauti_opus_ogg_reset_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    cmp dword [r12+O_LIVE],0
    je .go
    mov eax,E_NOT_SEEK
    jmp .leave
.go:
    xor eax,eax
    mov [r12+O_LINK],eax
    mov rdi,r12
    call sauti_opus_ogg_setup_link_asm
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state -> eax
sauti_opus_ogg_flush_asm:
    xor eax,eax
    mov dword [rdi+O_PEND],0
    ret

; rdi=a rsi=b -> eax 0/1 (ASCII fold)
name_eq:
.lp:
    movzx eax,byte [rdi]
    movzx ecx,byte [rsi]
    cmp al,'A'
    jb .fa
    cmp al,'Z'
    ja .fa
    add al,32
.fa:
    cmp cl,'A'
    jb .fb
    cmp cl,'Z'
    ja .fb
    add cl,32
.fb:
    cmp al,cl
    jne .no
    test al,al
    jz .yes
    inc rdi
    inc rsi
    jmp .lp
.yes:
    mov eax,1
    ret
.no:
    xor eax,eax
    ret

; rdi=field rsi=key -> eax 0/1
field_is:
    cmp byte [rsi],0
    je .no
.lp:
    movzx eax,byte [rsi]
    test al,al
    jz .endk
    movzx ecx,byte [rdi]
    cmp al,'A'
    jb .fa
    cmp al,'Z'
    ja .fa
    add al,32
.fa:
    cmp cl,'A'
    jb .fb
    cmp cl,'Z'
    ja .fb
    add cl,32
.fb:
    cmp al,cl
    jne .no
    inc rdi
    inc rsi
    jmp .lp
.endk:
    cmp byte [rdi],'='
    jne .no
    mov eax,1
    ret
.no:
    xor eax,eax
    ret

; rdi=buf rsi=cap rdx=needed rcx=s -> eax
write_tag:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    mov r15,rcx
    xor ecx,ecx
.sl:
    cmp byte [r15+rcx],0
    je .sld
    inc rcx
    jmp .sl
.sld:
    inc rcx
    mov rbx,rcx
    test r14,r14
    jz .nn
    mov [r14],rbx
.nn:
    test r12,r12
    jz .small
    cmp r13,rbx
    jb .small
    mov rdi,r12
    mov rsi,r15
    mov rcx,rbx
    cld
    rep movsb
    xor eax,eax
    jmp .lv
.small:
    mov eax,E_BUF
.lv:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state rsi=key rdx=buf rcx=cap r8=needed -> eax
sauti_opus_ogg_get_tag_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,64
    and rsp,-16
    mov r12,rsp
    mov r13,rdi
    mov r14,rsi
    mov [r12],rdx
    mov [r12+8],rcx
    mov [r12+16],r8
    test r13,r13
    jz .inv
    test r14,r14
    jz .inv
    mov eax,[r13+O_LINK]
    imul eax,eax,LINK_SIZE
    movsxd rax,eax
    lea r15,[r13+O_LINKS]
    add r15,rax
    mov rdi,r14
    lea rsi,[rel str_vendor]
    call name_eq
    test eax,eax
    jz .cmts
    mov rcx,[r15+L_VENDOR]
    test rcx,rcx
    jnz .wv
    lea rcx,[rel str_empty]
.wv:
    mov rdi,[r12]
    mov rsi,[r12+8]
    mov rdx,[r12+16]
    call write_tag
    jmp .leave
.cmts:
    xor ebx,ebx
.cmtlp:
    cmp ebx,[r15+L_NCMT]
    jge .notag
    mov rax,[r15+L_CMT]
    test rax,rax
    jz .notag
    mov rcx,[rax+rbx*8]
    test rcx,rcx
    jz .cnext
    mov [r12+24],rcx
    mov rdi,rcx
.find:
    movzx eax,byte [rdi]
    test al,al
    jz .cnext
    cmp al,'='
    je .got
    inc rdi
    jmp .find
.got:
    mov [r12+32],rdi
    mov rdi,[r12+24]
    mov rsi,r14
    call field_is
    test eax,eax
    jz .cnext
    mov rdi,[r12]
    mov rsi,[r12+8]
    mov rdx,[r12+16]
    mov rcx,[r12+32]
    inc rcx
    call write_tag
    jmp .leave
.cnext:
    inc ebx
    jmp .cmtlp
.notag:
    mov eax,E_UNSUP_FEAT
    jmp .leave
.inv:
    mov eax,E_INVARG
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state -> rax
sauti_opus_ogg_last_error_asm:
    xor eax,eax
    test rdi,rdi
    jz .z
    mov rax,[rdi+O_ERR]
.z:
    ret

; rdi=state rsi=info -> eax
sauti_opus_ogg_get_info_asm:
    push rbp
    mov rbp,rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp,-16
    test rdi,rdi
    jz .inv
    test rsi,rsi
    jz .inv
    call sauti_opus_ogg_fill_info_asm
    xor eax,eax
    jmp .leave
.inv:
    mov eax,E_INVARG
.leave:
    lea rsp,[rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; rdi=state
sauti_opus_ogg_close_asm:
    test rdi,rdi
    jz .z
    jmp sauti_opus_ogg_free_all_asm
.z:
    ret

