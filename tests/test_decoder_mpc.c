/* Musepack SV7.  Wzorzec float to libmpcdec r475, pliki z mppenc 1.16.
 * Porownanie jest bitowe: surowe float stereo w tests/data/mpc, rozszerzenie f32. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_mpc_desc;

static int g_failures;
#define CHECK(cond) do { if (!(cond)) { g_failures++; printf("FAIL %s:%d\n", __FILE__, __LINE__); } } while (0)

typedef struct {
    const uint8_t *p; size_t n, pos; int seekable;
    size_t live; int bad;
} Mem;

static void *H_alloc(void *user, size_t n) { Mem *m = user; void *p = malloc(n ? n : 1); if (p) m->live++; return p; }
static void H_free(void *user, void *p) { Mem *m = user; if (!p) { m->bad++; return; } free(p); m->live--; }
static void *H_realloc(void *user, void *p, size_t n) { (void)user; return realloc(p, n ? n : 1); }
static int64_t H_read(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    Mem *m = user; size_t k; (void)rd;
    if (m->pos >= m->n) return 0;
    k = m->n - m->pos; if (k > n) k = n;
    memcpy(buf, m->p + m->pos, k); m->pos += k; return (int64_t)k;
}
static int64_t H_seek(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    Mem *m = user; (void)rd; (void)whence;
    if (!m->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (off < 0 || (size_t)off > m->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    m->pos = (size_t)off; return off;
}
static void host_of(maktabasauti_host_t *h, Mem *m) {
    memset(h, 0, sizeof *h);
    h->struct_size = sizeof *h; h->user = m;
    h->alloc = H_alloc; h->realloc = H_realloc; h->free = H_free;
    h->read = H_read; h->seek = H_seek;
}

static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); long sz; uint8_t *b;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f); if (sz < 0) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    b = (uint8_t *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f); *n = (size_t)sz; return b;
}

static maktabasauti_result_t do_open(Mem *mem, const uint8_t *p, size_t n, int seekable,
                                     void **st, maktabasauti_stream_info_t *info, maktabasauti_host_t *h) {
    memset(mem, 0, sizeof *mem); mem->p = p; mem->n = n; mem->seekable = seekable;
    host_of(h, mem);
    return maktabasauti_mpc_desc.open(&maktabasauti_mpc_desc, h, NULL, info, st);
}

static maktabasauti_result_t read_all(void *st, float *dst, size_t cap, size_t step, unsigned ch, size_t *got) {
    size_t n = 0;
    while (n < cap) {
        size_t k = 0, ask = cap - n;
        maktabasauti_result_t r;
        if (ask > step) ask = step;
        r = maktabasauti_mpc_desc.read(st, dst + n * ch, ask, &k);
        n += k;
        if (r != MAKTABASAUTI_OK) { *got = n; return r; }
    }
    *got = n;
    return MAKTABASAUTI_OK;
}

static void check_file(const char *stem, uint32_t rate, uint64_t frames, unsigned ch, const char *profile, size_t step, uint64_t seek_at) {
    char pa[96], pr[96];
    uint8_t *file = NULL, *refb = NULL; size_t fn = 0, rn = 0, got = 0;
    float *pcm = NULL, *ref = NULL; void *st = NULL; Mem mem; maktabasauti_host_t h;
    maktabasauti_stream_info_t info; maktabasauti_result_t r; uint64_t actual = 1;
    snprintf(pa, sizeof pa, "tests/data/mpc/%s.mpc", stem);
    snprintf(pr, sizeof pr, "tests/data/mpc/%s.f32", stem);
    file = load(pa, &fn); refb = load(pr, &rn);
    CHECK(file && refb && rn == frames * (size_t)ch * sizeof(float));
    if (!file || !refb) { free(file); free(refb); return; }
    ref = (float *)refb;
    pcm = (float *)calloc(frames * (size_t)ch + 4u, sizeof(float));
    CHECK(pcm);
    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, file, fn < 64 ? fn : 64, NULL) == 90);
    r = do_open(&mem, file, fn, 0, &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(pcm); free(file); free(refb); return; }
    CHECK(info.sample_rate == rate && info.channels == ch && info.total_frames == frames);
    CHECK(info.native_format == MAKTABASAUTI_FORMAT_F32 && info.bits_per_sample == 0);
    CHECK(info.channel_mask == (ch == 1u ? MAKTABASAUTI_LAYOUT_MONO : MAKTABASAUTI_LAYOUT_STEREO));
    CHECK((info.flags & MAKTABASAUTI_STREAM_LOSSLESS) == 0u);
    CHECK((info.flags & MAKTABASAUTI_STREAM_GAPLESS_TRIMMED) != 0u);
    CHECK(info.priming_frames == 481u && info.end_padding_frames == 0u);
    CHECK(strcmp(info.codec_name, "musepack") == 0 && strcmp(info.codec_profile, profile) == 0);
    CHECK(strcmp(info.container_name, "mpc") == 0);
    r = read_all(st, pcm, (size_t)frames, step, ch, &got);
    CHECK(r == MAKTABASAUTI_OK && got == (size_t)frames);
    CHECK(memcmp(pcm, ref, frames * (size_t)ch * sizeof(float)) == 0);
    r = maktabasauti_mpc_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0);
    CHECK(maktabasauti_mpc_desc.seek(st, frames + 1u, 0, &actual) == MAKTABASAUTI_E_OUT_OF_RANGE);
    r = maktabasauti_mpc_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0);
    CHECK(maktabasauti_mpc_desc.seek(st, frames, 0, &actual) == MAKTABASAUTI_OK && actual == frames);
    r = maktabasauti_mpc_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0);
    CHECK(maktabasauti_mpc_desc.seek(st, seek_at, 0, &actual) == MAKTABASAUTI_OK && actual == seek_at);
    r = read_all(st, pcm, (size_t)(frames - seek_at), step, ch, &got);
    CHECK(r == MAKTABASAUTI_OK && got == (size_t)(frames - seek_at));
    CHECK(memcmp(pcm, ref + seek_at * ch, (frames - seek_at) * (size_t)ch * sizeof(float)) == 0);
    /* Read through EOF after partial-frame seeks, rather than stopping at
     * the expected length (which could hide extra samples at the tail). */
    {
        uint64_t targets[] = {frames-1u, 1u, 670u, 671u, 672u, 1153u, frames/2u, frames, 0u};
        for (size_t t=0;t<sizeof targets/sizeof targets[0];t++) {
            uint64_t target=targets[t];
            if(target>frames)continue;
            CHECK(maktabasauti_mpc_desc.seek(st,target,0,&actual)==MAKTABASAUTI_OK&&actual==target);
            size_t left=(size_t)(frames-target);
            r=read_all(st,pcm,left,137u,ch,&got);
            CHECK(r==MAKTABASAUTI_OK&&got==left);
            CHECK(memcmp(pcm,ref+target*ch,left*ch*sizeof(float))==0);
            got=99;
            r=maktabasauti_mpc_desc.read(st,pcm,1,&got);
            CHECK(r==MAKTABASAUTI_EOF&&got==0);
        }
    }
    /* Dense forward seeks and short backward seeks share partially read
     * PCM buffers; compare their continuation against the independent oracle. */
    CHECK(maktabasauti_mpc_desc.reset(st)==MAKTABASAUTI_OK);
    for (uint64_t target=0;target+16u<=frames;target+=37u) {
        uint64_t points[]={target,target+7u,target+2u};
        for(size_t t=0;t<3;t++) {
            CHECK(maktabasauti_mpc_desc.seek(st,points[t],0,&actual)==MAKTABASAUTI_OK&&actual==points[t]);
            r=read_all(st,pcm,9u,3u,ch,&got);
            CHECK(r==MAKTABASAUTI_OK&&got==9u);
            CHECK(memcmp(pcm,ref+points[t]*ch,9u*ch*sizeof(float))==0);
        }
    }
    CHECK(maktabasauti_mpc_desc.reset(st) == MAKTABASAUTI_OK);
    r = read_all(st, pcm, 16, 3, ch, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 16);
    CHECK(memcmp(pcm, ref, 16u * (size_t)ch * sizeof(float)) == 0);
    maktabasauti_mpc_desc.close(st);
    free(pcm); free(file); free(refb);
    CHECK(mem.live == 0 && mem.bad == 0);
}

/* tag_body bajtow tagu, potem plik. Rozmiar w naglowku to tylko tag, nie audio. */
static uint8_t *wrap_id3(const uint8_t *p, size_t n, size_t tag_body, size_t *out) {
    uint8_t *b = (uint8_t *)malloc(10u + tag_body + n);
    uint32_t sz = (uint32_t)tag_body;
    if (!b) return NULL;
    memset(b, 0, 10u + tag_body);
    memcpy(b, "ID3", 3); b[3] = 3; b[4] = 0; b[5] = 0;
    b[6] = (uint8_t)((sz >> 21) & 0x7f); b[7] = (uint8_t)((sz >> 14) & 0x7f);
    b[8] = (uint8_t)((sz >> 7) & 0x7f); b[9] = (uint8_t)(sz & 0x7f);
    memcpy(b + 10u + tag_body, p, n);
    *out = 10u + tag_body + n; return b;
}

/* A tiny mono silence stream: one zero-band frame per AP. The seven
 * remaining bits in each payload are packet padding, not audio syntax. */
static size_t silent_sv8(uint8_t out[80],unsigned packets,unsigned padding,unsigned ending){
    static const uint8_t sh[]={8,0x97,0x38,0,0,0}; /* 3000 samples, band 1, mono */
    uint32_t crc=0xffffffffu;
    for(size_t i=0;i<sizeof sh;i++){
        crc^=sh[i];
        for(unsigned b=0;b<8;b++)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    crc^=0xffffffffu;
    size_t n=0;memcpy(out,"MPCKSH",6);n=6;out[n++]=13;
    out[n++]=(uint8_t)(crc>>24);out[n++]=(uint8_t)(crc>>16);
    out[n++]=(uint8_t)(crc>>8);out[n++]=(uint8_t)crc;
    memcpy(out+n,sh,sizeof sh);n+=sizeof sh;
    memcpy(out+n,"RG\x0c\x01",4);n+=4;memset(out+n,0,8);n+=8;
    for(unsigned i=0;i<packets;i++){
        out[n++]='A';out[n++]='P';out[n++]=4;out[n++]=(uint8_t)(i?0:padding);
    }
    out[n++]='S';out[n++]='E';
    if(ending==2){out[n++]=0x80;out[n++]=4;}
    else{out[n++]=(uint8_t)(ending?4:3);if(ending)out[n++]=0;}
    return n;
}
static void check_packet_stream(const uint8_t *file,size_t n,maktabasauti_result_t expected,size_t expected_frames){
    Mem mem;maktabasauti_host_t h;maktabasauti_stream_info_t info;void *st=NULL;
    maktabasauti_result_t r=do_open(&mem,file,n,0,&st,&info,&h);
    CHECK(r==MAKTABASAUTI_OK&&st);
    if(st){
        size_t got=0;float pcm[3001];
        r=read_all(st,pcm,3001,137,1,&got);
        CHECK(r==expected&&got==expected_frames);
        for(size_t i=0;i<got;i++)CHECK(pcm[i]==0.0f);
        if(expected!=MAKTABASAUTI_EOF){
            CHECK(maktabasauti_mpc_desc.read(st,pcm,1,&got)==expected&&got==0);
        }
        maktabasauti_mpc_desc.close(st);
    }
    CHECK(mem.live==0&&mem.bad==0);
}
static void check_sv8_packets(void){
    uint8_t file[80];size_t n=silent_sv8(file,4,0,0);
    check_packet_stream(file,n,MAKTABASAUTI_EOF,3000);
    /* An unknown, complete metadata packet between two APs stays skippable. */
    memmove(file+38,file+33,n-33);memcpy(file+33,"ZZ\x05\xaa\x55",5);n+=5;
    check_packet_stream(file,n,MAKTABASAUTI_EOF,3000);
    /* Its declared payload is absent: preserve the first frame's PCM only. */
    check_packet_stream(file,37,MAKTABASAUTI_E_TRUNCATED,671);
    for(unsigned padding=1;padding<128;padding++){
        n=silent_sv8(file,4,padding,0);
        check_packet_stream(file,n,MAKTABASAUTI_E_CORRUPT_DATA,0);
    }
    n=silent_sv8(file,1,0,0);
    check_packet_stream(file,n,MAKTABASAUTI_E_TRUNCATED,671);
    for(unsigned ending=1;ending<=2;ending++){
        n=silent_sv8(file,1,0,ending);
        check_packet_stream(file,n,MAKTABASAUTI_E_CORRUPT_DATA,671);
    }
    /* Remove the first AP payload but keep following packet bytes present. */
    n=silent_sv8(file,4,0,0);
    file[31]=3;memmove(file+32,file+33,n-33);n--;
    check_packet_stream(file,n,MAKTABASAUTI_E_CORRUPT_DATA,0);
}
static size_t sv8_uint(uint8_t *out,uint64_t value){
    uint8_t tmp[10];size_t n=0;
    do{tmp[n++]=(uint8_t)(value&127u);value>>=7;}while(value);
    for(size_t i=0;i<n;i++)out[i]=(uint8_t)(tmp[n-i-1u]|(i+1u<n?128u:0u));
    return n;
}
/* Rewrite SH sample count / beginning silence, preserving the encoded audio.
 * Recompute CRC independently; seek-table offsets are unused by this decoder. */
static uint8_t *sv8_trim_header(const uint8_t *file,size_t n,uint64_t samples,uint64_t beg,size_t *out_n){
    if(n<17u||memcmp(file,"MPCKSH",6)||file[6]>=128u||file[6]<10u||file[6]>n-4u)return NULL;
    size_t old_end=4u+file[6],p=12u,sample_start=12u;
    while(p<old_end&&(file[p++]&128u));
    size_t sample_end=p;
    while(p<old_end&&(file[p++]&128u));
    if(p>=old_end)return NULL;
    uint8_t body[40];size_t k=0;body[k++]=8;
    if(samples)k+=sv8_uint(body+k,samples);
    else{memcpy(body+k,file+sample_start,sample_end-sample_start);k+=sample_end-sample_start;}
    k+=sv8_uint(body+k,beg);memcpy(body+k,file+p,old_end-p);k+=old_end-p;
    size_t sh_size=7u+k,sz=4u+sh_size+n-old_end;
    uint8_t *out=(uint8_t *)malloc(sz);if(!out)return NULL;
    memcpy(out,"MPCKSH",6);out[6]=(uint8_t)sh_size;
    uint32_t crc=0xffffffffu;
    for(size_t i=0;i<k;i++){crc^=body[i];for(unsigned b=0;b<8;b++)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);}
    crc^=0xffffffffu;out[7]=(uint8_t)(crc>>24);out[8]=(uint8_t)(crc>>16);out[9]=(uint8_t)(crc>>8);out[10]=(uint8_t)crc;
    memcpy(out+11,body,k);memcpy(out+4u+sh_size,file+old_end,n-old_end);*out_n=sz;return out;
}
static void check_sv8_trim(void){
    static const char *names[]={"sv8-tone","sv8-mono","sv8-r32","sv8-noise"};
    static const uint64_t beginnings[]={1,190,670,671,672,1151,1152,1153,1632,1633,2304,3456};
    for(size_t f=0;f<4;f++){
        char path[96];size_t n=0,rn=0;
        snprintf(path,sizeof path,"tests/data/mpc/%s.mpc",names[f]);uint8_t *file=load(path,&n);
        snprintf(path,sizeof path,"tests/data/mpc/%s.f32",names[f]);uint8_t *ref=load(path,&rn);
        unsigned ch=f==1?1u:2u;size_t total=rn/(ch*sizeof(float));float *pcm=(float *)malloc(rn+ch*sizeof(float));
        CHECK(file&&ref&&pcm);
        if(file&&ref&&pcm)for(size_t b=0;b<=sizeof beginnings/sizeof beginnings[0];b++){
            uint64_t beg=b==sizeof beginnings/sizeof beginnings[0]?total-1u:beginnings[b];
            if(beg>=total)continue;
            size_t changed_n=0;uint8_t *changed=sv8_trim_header(file,n,0,beg,&changed_n);
            Mem mem;maktabasauti_host_t h;maktabasauti_stream_info_t info;void *st=NULL;
            CHECK(changed);if(!changed)continue;
            maktabasauti_result_t r=do_open(&mem,changed,changed_n,0,&st,&info,&h);
            CHECK(r==MAKTABASAUTI_OK&&st);
            if(st){
                size_t left=total-(size_t)beg,got=0;
                CHECK(info.total_frames==left&&info.priming_frames==481u+beg);
                r=read_all(st,pcm,left+1u,137u,ch,&got);
                CHECK(r==MAKTABASAUTI_EOF&&got==left);
                CHECK(memcmp(pcm,ref+beg*ch*sizeof(float),left*ch*sizeof(float))==0);
                uint64_t targets[]={0,1,left/2u,left-1u,left};
                for(size_t t=0;t<5;t++)if(targets[t]<=left){
                    uint64_t actual=99;size_t rest=left-(size_t)targets[t];
                    CHECK(maktabasauti_mpc_desc.seek(st,targets[t],0,&actual)==MAKTABASAUTI_OK&&actual==targets[t]);
                    r=read_all(st,pcm,rest+1u,97u,ch,&got);
                    CHECK(r==MAKTABASAUTI_EOF&&got==rest);
                    CHECK(memcmp(pcm,ref+(beg+targets[t])*ch*sizeof(float),rest*ch*sizeof(float))==0);
                }
                CHECK(maktabasauti_mpc_desc.reset(st)==MAKTABASAUTI_OK);
                size_t prefix=left<17u?left:17u;
                r=read_all(st,pcm,prefix,3u,ch,&got);
                CHECK(r==MAKTABASAUTI_OK&&got==prefix);
                CHECK(memcmp(pcm,ref+beg*ch*sizeof(float),prefix*ch*sizeof(float))==0);
                maktabasauti_mpc_desc.close(st);
            }
            CHECK(mem.live==0&&mem.bad==0);free(changed);
        }
        free(file);free(ref);free(pcm);
    }
    /* Large, valid skip must not become negative through an int cast. Only
     * one AP is available, so no audible output precedes premature SE. */
    uint8_t silent[80];size_t n=silent_sv8(silent,1,0,0),changed_n=0;
    const uint64_t large[]={
        (uint64_t)INT32_MAX-482u,(uint64_t)INT32_MAX-481u,
        (uint64_t)INT32_MAX-480u,(uint64_t)UINT32_MAX-481u
    };
    for(size_t b=0;b<sizeof large/sizeof large[0];b++){
        uint64_t beg=large[b];
        uint8_t *changed=sv8_trim_header(silent,n,beg+1u,beg,&changed_n);
        CHECK(changed);if(changed){check_packet_stream(changed,changed_n,MAKTABASAUTI_E_TRUNCATED,0);free(changed);}
    }
    const uint64_t invalid[]={3000u,3001u,(uint64_t)UINT32_MAX-480u};
    for(size_t b=0;b<3;b++){
        uint64_t samples=b==2?invalid[b]+1u:3000u;
        uint8_t *changed=sv8_trim_header(silent,n,samples,invalid[b],&changed_n);
        CHECK(changed);
        if(changed){
            Mem mem;maktabasauti_host_t h;maktabasauti_stream_info_t info;void *st=NULL;
            CHECK(do_open(&mem,changed,changed_n,0,&st,&info,&h)==MAKTABASAUTI_E_CORRUPT_DATA&&!st);
            if(st)maktabasauti_mpc_desc.close(st);
            CHECK(mem.live==0&&mem.bad==0);free(changed);
        }
    }
}
/* ---- znaczniki APEv2: doklejane do fixture w pamieci; dzwiek nie moze sie zmienic ---- */
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static size_t ape_item(uint8_t *p, const char *key, const void *val, uint32_t len, uint32_t flags) {
    size_t k = strlen(key) + 1; put32(p, len); put32(p + 4, flags); memcpy(p + 8, key, k); memcpy(p + 8 + k, val, len); return 8 + k + len;
}
static size_t ape_footer(uint8_t *p, uint32_t items_bytes, uint32_t count, uint32_t version, uint32_t flags) {
    memcpy(p, "APETAGEX", 8); put32(p + 8, version); put32(p + 12, items_bytes + 32u); put32(p + 16, count); put32(p + 20, flags); memset(p + 24, 0, 8); return 32;
}
static void check_tags(const char *stem) {
    char pa[96]; uint8_t *file, *buf; size_t fn = 0, at, items, need = 99; void *st = NULL; Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info;
    char out[64]; float a[4096], b[4096]; size_t got_a = 0, got_b = 0; unsigned variant;
    snprintf(pa, sizeof pa, "tests/data/mpc/%s.mpc", stem);
    file = load(pa, &fn); CHECK(file != NULL); if (!file) return;
    buf = (uint8_t *)malloc(fn + 4096); CHECK(buf != NULL); if (!buf) { free(file); return; }
    CHECK(do_open(&mem, file, fn, 1, &st, &info, &h) == MAKTABASAUTI_OK);
    CHECK(maktabasauti_mpc_desc.get_tag(st, "title", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE && need == 0);   /* bez znacznika */
    (void)read_all(st, a, 1024, 1024, info.channels, &got_a);
    maktabasauti_mpc_desc.close(st); CHECK(mem.live == 0);
    for (variant = 0; variant < 2; variant++) {                    /* sam APEv2 i APEv2 + ID3v1 */
        memcpy(buf, file, fn); at = fn;
        items = ape_item(buf + at, "Title", "Pies\0drugi", 10, 0);
        items += ape_item(buf + at + items, "Cover Art (Front)", "\1\2\3", 3, 1u << 1);
        items += ape_item(buf + at + items, "Artist", "Zespol", 6, 0);
        items += ape_item(buf + at + items, "replaygain_track_gain", "-6.50 dB", 8, 0);
        at += items; at += ape_footer(buf + at, (uint32_t)items, 4, 2000, 0);
        if (variant) { memset(buf + at, 0, 128); memcpy(buf + at, "TAG", 3); at += 128; }
        CHECK(do_open(&mem, buf, at, 1, &st, &info, &h) == MAKTABASAUTI_OK);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "TITLE", out, sizeof out, &need) == MAKTABASAUTI_OK && !strcmp(out, "Pies") && need == 5);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artist", out, sizeof out, &need) == MAKTABASAUTI_OK && !strcmp(out, "Zespol"));
        CHECK(maktabasauti_mpc_desc.get_tag(st, "ReplayGain_Track_Gain", out, sizeof out, &need) == MAKTABASAUTI_OK && !strcmp(out, "-6.50 dB"));
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artist", out, 6, &need) == MAKTABASAUTI_E_BUFFER_TOO_SMALL && need == 7);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artist", out, 7, &need) == MAKTABASAUTI_OK);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artis", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artists", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "Cover Art (Front)", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE);   /* binarny */
        CHECK(maktabasauti_mpc_desc.get_tag(st, "", out, sizeof out, &need) == MAKTABASAUTI_E_INVALID_ARGUMENT);
        (void)read_all(st, b, 1024, 1024, info.channels, &got_b);
        CHECK(got_a == got_b && memcmp(a, b, got_a * info.channels * sizeof(float)) == 0);
        maktabasauti_mpc_desc.close(st); CHECK(mem.live == 0);
    }
    /* uszkodzone stopki i pozycje: brak znacznikow albo koniec przegladania, bez wyjscia poza plik (ASan; dokladny rozmiar bufora) */
    for (variant = 0; variant < 7; variant++) {
        uint8_t *exact; size_t total; uint32_t isize;
        memcpy(buf, file, fn); at = fn;
        items = ape_item(buf + at, "Title", "x", 1, 0);
        isize = (uint32_t)items;
        if (variant == 0) put32(buf + at, 0xFFFFFFFFu);                      /* dlugosc wartosci poza plik */
        if (variant == 1) memset(buf + at + 8, 'A', items - 8);              /* klucz bez NUL */
        at += items; total = at + ape_footer(buf + at, variant == 2 ? 0xFFFFFF00u : variant == 3 ? 0u - 32u : isize, variant == 4 ? 5000u : 2u,
                                            variant == 5 ? 3000u : 2000u, variant == 6 ? 0x20000000u : 0u);
        exact = (uint8_t *)malloc(total); CHECK(exact != NULL); if (!exact) break; memcpy(exact, buf, total);
        CHECK(do_open(&mem, exact, total, 1, &st, &info, &h) == MAKTABASAUTI_OK);
        CHECK(maktabasauti_mpc_desc.get_tag(st, "artist", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE);
        if (variant != 4) CHECK(maktabasauti_mpc_desc.get_tag(st, "title", out, sizeof out, &need) == MAKTABASAUTI_E_OUT_OF_RANGE);
        maktabasauti_mpc_desc.close(st); CHECK(mem.live == 0);
        free(exact);
    }
    free(buf); free(file);
}

/* ---- granice konca: KAZDE obciecie kazdego fixture.  Dekoder albo odmawia, albo wydaje poczatek wzorca i blad, a czysty koniec tylko po wydaniu CALEJ dlugosci. ---- */
static void check_truncations(const char *stem) {
    char pa[96], pr[96]; uint8_t *file, *refb; size_t fn = 0, rn = 0, n; unsigned clean = 0, errors = 0, refused = 0;
    snprintf(pa, sizeof pa, "tests/data/mpc/%s.mpc", stem);
    snprintf(pr, sizeof pr, "tests/data/mpc/%s.f32", stem);
    file = load(pa, &fn); refb = load(pr, &rn); CHECK(file && refb); if (!file || !refb) { free(file); free(refb); return; }
    for (n = 0; n < fn; n++) {
        uint8_t *cut = (uint8_t *)malloc(n ? n : 1); void *st = NULL; Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info;
        float pcm[1152 * 2]; uint64_t done = 0; maktabasauti_result_t r;
        CHECK(cut != NULL); if (!cut) break;
        memcpy(cut, file, n);
        if (do_open(&mem, cut, n, 1, &st, &info, &h) != MAKTABASAUTI_OK) { CHECK(mem.live == 0); refused++; free(cut); continue; }
        for (;;) {
            size_t k = 0;
            r = maktabasauti_mpc_desc.read(st, pcm, 1152, &k);
            if (k) { CHECK(done + k <= info.total_frames && (done + k) * info.channels * sizeof(float) <= rn && memcmp(pcm, refb + done * info.channels * sizeof(float), k * info.channels * sizeof(float)) == 0); done += k; }
            if (r != MAKTABASAUTI_OK) break;
            CHECK(k > 0); if (!k) break;
        }
        if (r == MAKTABASAUTI_EOF) { CHECK(done == info.total_frames); clean++; } else errors++;
        maktabasauti_mpc_desc.close(st); CHECK(mem.live == 0);
        free(cut);
    }
    printf("obciecia %s: %zu (odmowa %u, blad po poczatku %u, pelne PCM %u)\n", stem, fn, refused, errors, clean);
    free(file); free(refb);
}

int main(void) {
    uint8_t *file = NULL, *refb = NULL, *wrap = NULL, bad[32];
    size_t fn = 0, rn = 0, wn = 0, got = 0;
    void *st = NULL; Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info;
    maktabasauti_result_t r; float pcm[8];
    static const uint8_t mpck[8] = {'M', 'P', 'C', 'K', 0, 0, 0, 0};
    static const uint8_t other[] = "FORM\0\0\0\08SVX";

    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, other, sizeof other - 1, NULL) == 0);
    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, (const uint8_t *)"fLaC", 4, NULL) == 0);
    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, (const uint8_t *)"RIFF", 4, NULL) == 0);
    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, mpck, sizeof mpck, NULL) == 90);
    memset(bad, 0, sizeof bad); memcpy(bad, "MP+", 3); bad[3] = 6;
    CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, bad, sizeof bad, NULL) == 0);
    r = do_open(&mem, bad, sizeof bad, 1, &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && st == NULL);
    CHECK(mem.live == 0);
    r = do_open(&mem, mpck, sizeof mpck, 1, &st, &info, &h);
    CHECK(r != MAKTABASAUTI_OK && st == NULL);
    CHECK(mem.live == 0);
    r = do_open(&mem, (const uint8_t *)"MP+\x07", 4, 1, &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_TRUNCATED && st == NULL);
    CHECK(mem.live == 0);

    check_file("sv7-short", 44100u, 882u, 2, "SV7", 64, 400u);
    check_file("sv7-tone", 44100u, 3528u, 2, "SV7", 1152, 1000u);
    check_file("sv7-r32", 32000u, 960u, 2, "SV7", 17, 700u);
    check_file("sv7-mono", 44100u, 2205u, 2, "SV7", 1, 10u);
    check_file("sv7-noise", 44100u, 5292u, 2, "SV7", 100, 2000u);
    check_file("sv8-tone", 44100u, 3528u, 2, "SV8", 64, 400u);
    check_file("sv8-mono", 44100u, 2205u, 1, "SV8", 17, 10u);
    check_file("sv8-r32", 32000u, 960u, 2, "SV8", 100, 700u);
    check_file("sv8-noise", 44100u, 5292u, 2, "SV8", 1152, 2000u);
    check_file("sv8-pns", 44100u, 5292u, 2, "SV8", 1152, 2000u);      /* mpcenc r475 --thumb --pns 4: ~40% pasm to podstawiany szum */

    file = load("tests/data/mpc/sv7-short.mpc", &fn);
    refb = load("tests/data/mpc/sv7-short.f32", &rn);
    CHECK(file && refb && fn > 80);
    if (file && refb) {
        float *all = (float *)malloc(rn);
        uint64_t actual = 0;
        r = do_open(&mem, file, fn, 0, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_OK);
        if (r == MAKTABASAUTI_OK && all) {
            CHECK(maktabasauti_mpc_desc.seek(st, 671, 0, &actual) == MAKTABASAUTI_OK && actual == 671u);
            r = read_all(st, all, 882u - 671u, 50, 2, &got);
            CHECK(r == MAKTABASAUTI_OK && got == 211u && memcmp(all, refb + 671u * 2u * sizeof(float), 211u * 2u * sizeof(float)) == 0);
            maktabasauti_mpc_desc.close(st); st = NULL;
        }
        CHECK(mem.live == 0);
        wrap = wrap_id3(file, fn, 4, &wn);
        CHECK(wrap && maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, wrap, 12, NULL) == 0);
        CHECK(wrap && maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, wrap, wn, NULL) == 90);
        r = do_open(&mem, wrap, wn, 1, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_OK && info.total_frames == 882u);
        if (r == MAKTABASAUTI_OK && all) {
            r = read_all(st, all, 882, 200, 2, &got);
            CHECK(r == MAKTABASAUTI_OK && got == 882 && memcmp(all, refb, rn) == 0);
            maktabasauti_mpc_desc.close(st); st = NULL;
        }
        free(all);
        CHECK(mem.live == 0);
        wrap[5] = 0x01;
        r = do_open(&mem, wrap, wn, 1, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_E_CORRUPT_DATA && st == NULL);
        CHECK(mem.live == 0);
        r = do_open(&mem, file, 80, 1, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_OK);
        if (r == MAKTABASAUTI_OK) {
            float *tmp = (float *)calloc(882u * 2u, sizeof(float));
            r = read_all(st, tmp, 882, 256, 2, &got);
            CHECK(r == MAKTABASAUTI_E_TRUNCATED && got < 882u);
            CHECK(maktabasauti_mpc_desc.last_error(st) != NULL);
            r = maktabasauti_mpc_desc.read(st, pcm, 1, &got);
            CHECK(r == MAKTABASAUTI_E_TRUNCATED && got == 0);
            CHECK(maktabasauti_mpc_desc.flush(st)==MAKTABASAUTI_OK);
            { uint64_t actual=99;
              CHECK(maktabasauti_mpc_desc.seek(st,0,0,&actual)==MAKTABASAUTI_OK&&actual==0);
              r=maktabasauti_mpc_desc.read(st,pcm,1,&got);
              CHECK(r==MAKTABASAUTI_E_TRUNCATED&&got==0); }
            maktabasauti_mpc_desc.close(st); st = NULL;
            free(tmp);
        }
        CHECK(mem.live == 0 && mem.bad == 0);
    }
    free(wrap); free(file); free(refb);

    file = load("tests/data/mpc/sv8-tone.mpc", &fn);
    CHECK(file && fn > 80);
    if (file) {
        r = do_open(&mem, file, 80, 1, &st, &info, &h);
        CHECK(r != MAKTABASAUTI_OK && st == NULL);
        CHECK(mem.live == 0);
        file[16] ^= 0x01;
        r = do_open(&mem, file, fn, 1, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_E_CORRUPT_DATA && st == NULL);
        CHECK(mem.live == 0 && mem.bad == 0);
    }
    free(file); file = NULL;

    {
        /* SH z kanalami = 3. CRC jest dobre, uklad kanalow nie jest okreslony. */
        static const uint8_t wide[] = {
            0x4d, 0x50, 0x43, 0x4b, 0x53, 0x48, 0x0c, 0x84, 0x3e, 0xfa, 0xca, 0x08, 0x10, 0x00, 0x01, 0x20
        };
        CHECK(maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, wide, sizeof wide, NULL) == 90);
        r = do_open(&mem, wide, sizeof wide, 1, &st, &info, &h);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
        CHECK(mem.live == 0 && mem.bad == 0);
    }

    check_sv8_packets();
    check_sv8_trim();
    { static const char *const stems[] = { "sv7-short", "sv7-tone", "sv7-r32", "sv7-mono", "sv7-noise", "sv8-tone", "sv8-mono", "sv8-r32", "sv8-noise", "sv8-pns" };
      unsigned t; check_tags("sv7-tone"); check_tags("sv8-tone"); for (t = 0; t < 10; t++) check_truncations(stems[t]); }
    if (g_failures) { printf("test_decoder_mpc: %d failures\n", g_failures); return 1; }
    printf("test_decoder_mpc: ok\n");
    return 0;
}
