#include "../src/decoders/retro/atari8/atari8_lzss16.h"
#include "../src/decoders/retro/atari8/atari8_lzss_pull.h"
#include "../src/decoders/retro/atari8/atari8_sapr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
typedef struct {const uint8_t *data;size_t size,position,chunk;unsigned calls;bool block;} PullInput;
static int64_t pull_read(void *context,uint8_t *bytes,size_t capacity)
{
    PullInput *p=context;if(p->block&&++p->calls%7u==3u)return -1;
    size_t n=p->size-p->position;if(n>capacity)n=capacity;if(n>p->chunk)n=p->chunk;
    memcpy(bytes,p->data+p->position,n);p->position+=n;return (int64_t)n;
}
static Atari8LzssPullResult pull_next(Atari8LzssPull *s,PullInput *input,uint8_t out[9])
{
    uint8_t saved[9];memcpy(saved,out,9);Atari8LzssPullResult r;unsigned attempts=0;
    while((r=atari8_lzss_pull_next(s,pull_read,input,out))==ATARI8_LZSS_PULL_WOULD_BLOCK){CHECK(++attempts<100&&!memcmp(saved,out,9));}
    return r;
}
typedef struct { uint8_t bytes[8192]; size_t size, flag; unsigned bits; } Encoded;

static Encoded initial(uint8_t skip, const uint8_t values[9])
{
    Encoded e = {{0}, 10, 0, 0};
    e.bytes[0] = skip;
    for (unsigned i=0;i<9;++i) e.bytes[9-i]=values[i];
    return e;
}

static void token(Encoded *e, bool literal, uint8_t a, uint8_t b)
{
    CHECK(e->size+3 < sizeof e->bytes);
    if (!e->bits) { e->flag=e->size++; e->bytes[e->flag]=0; }
    if (literal) e->bytes[e->flag] |= (uint8_t)(1u << e->bits);
    e->bits=(e->bits+1)%8;
    e->bytes[e->size++]=a;
    if (!literal) e->bytes[e->size++]=b;
}

static void literals_and_pcm(bool ntsc, bool nonlinear)
{
    enum { count=32 };
    uint8_t expected[count][9], decoded[count][9];
    for (unsigned n=0;n<count;++n)
        for (unsigned r=0;r<9;++r)
            expected[n][r]=r==8 ? (n&1 ? 0x64 : 0) :
                (r&1 ? (uint8_t)(0x10+((n+r)%16)) : (uint8_t)(n*7+r));
    Encoded e=initial(0,expected[0]);
    for (unsigned n=1;n<count;++n)
        for (int r=8;r>=0;--r) token(&e,true,expected[n][r],0);
    Atari8Lzss16 s={0};
    CHECK(atari8_lzss16_open(&s,e.bytes,e.size,count)==ATARI8_LZSS16_OK);
    for (unsigned n=0;n<count;++n) {
        CHECK(atari8_lzss16_next(&s,decoded[n])==ATARI8_LZSS16_OK);
        CHECK(!memcmp(decoded[n],expected[n],9));
    }
    CHECK(atari8_lzss16_next(&s,decoded[0])==ATARI8_LZSS16_EOF);
    CHECK(atari8_lzss16_next(&s,decoded[0])==ATARI8_LZSS16_EOF);
    uint8_t a[512], b[512];
    const char *header=ntsc ? "SAP\r\nTYPE R\r\nNTSC\r\nFASTPLAY 156\r\n\r\n" :
                            "SAP\r\nTYPE R\r\n\r\n";
    size_t h=strlen(header);
    memcpy(a,header,h); memcpy(b,header,h);
    memcpy(a+h,expected,sizeof expected); memcpy(b+h,decoded,sizeof decoded);
    Atari8Sapr original, unpacked;
    unsigned rate=ntsc ? 22050 : 48000;
    CHECK(atari8_sapr_open(&original,a,h+sizeof expected,rate)==ATARI8_SAPR_OK);
    CHECK(atari8_sapr_open(&unpacked,b,h+sizeof decoded,rate)==ATARI8_SAPR_OK);
    original.nonlinear_mix=unpacked.nonlinear_mix=nonlinear;
    uint64_t frames=0; bool audible=false;
    for (;;) {
        int16_t x[2],y[2];
        Atari8SaprResult rx=atari8_sapr_next(&original,x), ry=atari8_sapr_next(&unpacked,y);
        CHECK(rx==ry);
        if (rx!=ATARI8_SAPR_OK) { CHECK(rx==ATARI8_SAPR_EOF); break; }
        CHECK(x[0]==y[0] && x[1]==y[1]);
        audible |= x[0]!=0; ++frames;
    }
    CHECK(audible && frames==atari8_sapr_length(&original));
}

static void overlap_and_wrap(void)
{
    uint8_t values[9]={42,0,0,0,0,0,0,0,0};
    Encoded e=initial(255,values);
    token(&e,false,254,0); /* seed at 255; overlapping copy of 256 bytes */
    token(&e,false,255,1); /* full 256-byte distance, after ring wrap */
    token(&e,true,99,0);
    Atari8Lzss16 s={0}; uint8_t out[9];
    CHECK(atari8_lzss16_open(&s,e.bytes,e.size,259)==ATARI8_LZSS16_OK);
    for (unsigned n=0;n<259;++n) {
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK);
        CHECK(out[0]==(n==258 ? 99 : 42));
        for (unsigned r=1;r<9;++r) CHECK(out[r]==0);
    }
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_EOF);
}

static void reject_and_bound(void)
{
    uint8_t values[9]={42}, out[9], saved[9];
    Encoded e=initial(255,values);
    Atari8Lzss16 s={0}, before=s;
    CHECK(atari8_lzss16_open(NULL,e.bytes,e.size,10)==ATARI8_LZSS16_BAD_FORMAT);
    CHECK(atari8_lzss16_open(&s,NULL,e.size,10)==ATARI8_LZSS16_BAD_FORMAT);
    CHECK(atari8_lzss16_open(&s,e.bytes,e.size,0)==ATARI8_LZSS16_BAD_FORMAT);
    CHECK(!memcmp(&s,&before,sizeof s));
    for (size_t size=0;size<10;++size)
        CHECK(atari8_lzss16_open(&s,e.bytes,size,10)==ATARI8_LZSS16_BAD_FORMAT);
    CHECK(atari8_lzss16_open(&s,e.bytes,e.size,1)==ATARI8_LZSS16_OK);
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK);
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_EOF);
    token(&e,true,17,0);
    CHECK(atari8_lzss16_open(&s,e.bytes,e.size,1)==ATARI8_LZSS16_OK);
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK);
    memcpy(saved,out,9);
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_LIMIT);
    CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_LIMIT && !memcmp(saved,out,9));
    for (unsigned kind=0;kind<3;++kind) {
        e=initial(255,values);
        if (kind==0) token(&e,false,0,1); /* references uninitialized history */
        if (kind==1) token(&e,false,254,0); /* ambiguous EOF with a copy pending */
        if (kind==2) { token(&e,false,254,1); --e.size; } /* missing match length */
        CHECK(atari8_lzss16_open(&s,e.bytes,e.size,1000)==ATARI8_LZSS16_OK);
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK);
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT);
        CHECK(s.frames==1 && !memcmp(saved,out,9));
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT);
    }
    /* Every prefix is bounded, including prefixes that happen to be valid
     * shorter songs: this format has no checksum or declared duration. */
    e=initial(0,values);
    for (unsigned i=0;i<36;++i) token(&e,true,(uint8_t)i,0);
    for (size_t size=10;size<=e.size;++size) {
        CHECK(atari8_lzss16_open(&s,e.bytes,size,10)==ATARI8_LZSS16_OK);
        unsigned calls=0;
        while (atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK) CHECK(++calls<=10);
    }
}

static int64_t broken_read(void *context,uint8_t *bytes,size_t capacity)
{(void)bytes;return *(unsigned *)context?(int64_t)capacity+1:-2;}
static void pull_lookahead(void)
{
    uint8_t values[9],out[9]={0};for(unsigned r=0;r<9;++r)values[r]=(uint8_t)(42u+r);
    Encoded e=initial(0,values);
    for(unsigned r=0;r<9;++r)token(&e,false,254,2);
    for(int r=8;r>=0;--r)token(&e,true,(uint8_t)(99+r),0);
    Atari8LzssPull pull;PullInput input={e.bytes,e.size,0,21,0,false};
    CHECK(atari8_lzss_pull_open(&pull,4,100,16,false,0)==ATARI8_LZSS_PULL_OK);
    for(unsigned frame=0;frame<4;++frame){CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==ATARI8_LZSS_PULL_OK);
        for(unsigned r=0;r<9;++r)CHECK(out[r]==(frame==3?99u+r:42u+r));}
    CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==ATARI8_LZSS_PULL_EOF);
}
static void pull_boundaries(void)
{
    uint8_t values[9]={42},out[9]={0},saved[9];Encoded e=initial(255,values);
    for(unsigned i=0;i<32;++i)token(&e,true,(uint8_t)i,0);
    for(unsigned shortfall=0;shortfall<2;++shortfall){
        Atari8LzssPull pull;PullInput input={e.bytes,e.size,0,1,0,false};
        CHECK(atari8_lzss_pull_open(&pull,100,e.size-shortfall,16,false,0)==ATARI8_LZSS_PULL_OK);
        Atari8LzssPullResult r;do{memcpy(saved,out,9);r=atari8_lzss_pull_next(&pull,pull_read,&input,out);}while(r==ATARI8_LZSS_PULL_OK);
        CHECK(r==(shortfall?ATARI8_LZSS_PULL_LIMIT:ATARI8_LZSS_PULL_EOF)&&!memcmp(saved,out,9));
        CHECK(input.position==e.size&&pull.input_bytes==e.size);
        unsigned calls=input.calls;CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==r&&input.calls==calls);
    }
    for(unsigned over=0;over<2;++over){Atari8LzssPull pull;CHECK(atari8_lzss_pull_open(&pull,100,100,16,false,0)==ATARI8_LZSS_PULL_OK);
        memcpy(saved,out,9);CHECK(atari8_lzss_pull_next(&pull,broken_read,&over,out)==ATARI8_LZSS_PULL_IO&&!memcmp(out,saved,9));}
    Atari8LzssPull pull;PullInput input={e.bytes,e.size,0,3,0,false};CHECK(atari8_lzss_pull_open(&pull,100,100,16,false,0)==ATARI8_LZSS_PULL_OK);
    CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==ATARI8_LZSS_PULL_OK&&out[0]==42);
    Atari8LzssPull copy=pull;PullInput other=input;memset(pull.bytes,0,sizeof pull.bytes);
    for(unsigned i=0;i<32;++i)CHECK(atari8_lzss_pull_next(&copy,pull_read,&other,out)==ATARI8_LZSS_PULL_OK&&out[0]==i);
    CHECK(atari8_lzss_pull_next(&copy,pull_read,&other,out)==ATARI8_LZSS_PULL_EOF);
}

/* Canonical -2 compressor output with interleaved literals, matches and
 * shared half-bytes across four changing register streams. */
static void profile12_interleaving(void)
{
    static const uint8_t bytes[]={
        0x1f,0,0,0,0,0,0,0,0,0,0xfc,0xfc,0x22,0xfc,0x11,0x0d,0x12,
        0x1a,0x13,0x27,0x33,0x14,0x34,0xfd,0xff,0xfd,0x11,0x19,0x0a,
        0x22,0x0a,0x03,0x12,0x32,0x18,0x22,0x18,0xfc,0xbb,0xfc,0x03,
        0x22,0x02,0x01,0x34};
    Atari8Lzss16 s={0}; uint8_t actual[9];
    CHECK(atari8_lzss16_open_profile(&s,bytes,sizeof bytes,45,12)==ATARI8_LZSS16_OK);
    for (unsigned n=0;n<45;++n) {
        const uint8_t expected[9]={(uint8_t)((n%5)*13), (uint8_t)(n%5 ? 0x10|(n%5) : 0),
            (uint8_t)(((n/7)%3)*25), (uint8_t)((n/7)%3 ? 0x10|((n/7)%3) : 0),0,0,0,0,0};
        CHECK(atari8_lzss16_next(&s,actual)==ATARI8_LZSS16_OK);
        CHECK(!memcmp(actual,expected,sizeof expected));
    }
    CHECK(atari8_lzss16_next(&s,actual)==ATARI8_LZSS16_EOF);
}

static void malformed_streams(void)
{
    uint32_t random=0x6c7a7373u;
    const unsigned profiles[]={8,12,16};
    for (unsigned legacy=0;legacy<2;++legacy) for (unsigned p=0;p<3;++p)
    for (unsigned trial=0;trial<4096;++trial) {
        uint8_t bytes[80], out[9], previous[9];
        size_t size=legacy ? 1+trial%80 : 10+trial%71;
        for (size_t i=0;i<size;++i) {
            random=random*1664525u+1013904223u;
            bytes[i]=(uint8_t)(random>>24);
        }
        Atari8Lzss16 s={0};memset(out,0xa5,sizeof out);Atari8LzssPull pull;PullInput input={bytes,size,0,1u+trial%21u,0,true};
        CHECK(atari8_lzss_pull_open(&pull,16,1024,profiles[p],legacy!=0,0)==ATARI8_LZSS_PULL_OK);
        Atari8Lzss16Result opened=atari8_lzss16_open_version(&s,bytes,size,16,profiles[p],legacy!=0);
        if (opened!=ATARI8_LZSS16_OK) { CHECK(legacy && opened==ATARI8_LZSS16_BAD_FORMAT); CHECK(pull_next(&pull,&input,out)==ATARI8_LZSS_PULL_BAD_FORMAT); continue; }
        memset(out,0xa5,sizeof out);
        Atari8Lzss16Result result;
        unsigned calls=0;
        do {
            memcpy(previous,out,9);
            result=atari8_lzss16_next(&s,out);
            uint8_t streamed[9];memcpy(streamed,previous,9);Atari8LzssPullResult pr=pull_next(&pull,&input,streamed);
            CHECK(pr==(result==ATARI8_LZSS16_OK?ATARI8_LZSS_PULL_OK:result==ATARI8_LZSS16_EOF?ATARI8_LZSS_PULL_EOF:result==ATARI8_LZSS16_LIMIT?ATARI8_LZSS_PULL_LIMIT:ATARI8_LZSS_PULL_BAD_FORMAT));
            CHECK(!memcmp(out,streamed,9));
            CHECK(++calls<=17 && s.offset<=size && s.frames<=16);
        } while (result==ATARI8_LZSS16_OK);
        CHECK(result==ATARI8_LZSS16_BAD_FORMAT || result==ATARI8_LZSS16_LIMIT ||
              result==ATARI8_LZSS16_EOF);
        CHECK(!memcmp(out,previous,9));
        CHECK(atari8_lzss16_next(&s,out)==result);
    }
}

static void legacy_bounds(void)
{
    static const uint8_t short_header[]={0xff};
    static const uint8_t first_match[]={0,0,0,1};
    const unsigned profiles[]={8,12,16};
    for (unsigned i=0;i<3;++i) {
        Atari8Lzss16 s={0}, before=s;
        CHECK(atari8_lzss16_open_version(&s,short_header,sizeof short_header,8,profiles[i],true)==ATARI8_LZSS16_BAD_FORMAT);
        CHECK(!memcmp(&s,&before,sizeof s));
        CHECK(atari8_lzss16_open_version(&s,first_match,sizeof first_match,8,profiles[i],true)==ATARI8_LZSS16_OK);
        uint8_t out[9], saved[9]; memset(out,0xa5,sizeof out); memcpy(saved,out,sizeof out);
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT);
        CHECK(!memcmp(out,saved,sizeof out));
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT);
    }
}

/* VUPlayer header: 18 skip bits, spare, speed-1, NTSC, stereo; then every
 * initial value, last register first, and tokens as in the 16-bit profile. */
static Encoded vuplayer(uint32_t header,const uint8_t *values,unsigned registers)
{
    Encoded e={{0},3u+registers,0,0};
    for(unsigned i=0;i<3;++i)e.bytes[i]=(uint8_t)(header>>(8u*i));
    for(unsigned r=0;r<registers;++r)e.bytes[2u+registers-r]=values[r];
    return e;
}
/* C012294 be236d42, Init64. Fingerprint both chips' four raw outputs
 * and two filter latches at every clock of probe_atari8_lzss_vu_pcm.c's
 * changing AUDCTL pattern. The oracle received the original literal values. */
static void vuplayer_clocks(void)
{
    static const uint64_t expected[16]={
        UINT64_C(0x5494a74dc169e854), UINT64_C(0x5b86a33d25390da7),
        UINT64_C(0xaa5a9aca7514d403), UINT64_C(0x2999e229b015822e),
        UINT64_C(0xf91160d72aaa9918), UINT64_C(0x921583064358b945),
        UINT64_C(0x8abf42ca4c846052), UINT64_C(0x434d387801659ad2),
        UINT64_C(0x6d18e9c8c58fdfaf), UINT64_C(0x5b113bd019017892),
        UINT64_C(0xc33beb2fcbf0a6bc), UINT64_C(0x9852d975a1563c27),
        UINT64_C(0xb8338ca174c0059a), UINT64_C(0x28d5b427af06f1e6),
        UINT64_C(0x1d91cc6b28ab5878), UINT64_C(0xeb371ec94b25b111),
    };
    for(unsigned ntsc=0;ntsc<2;ntsc++)for(unsigned speed=1;speed<=8;speed++){
        unsigned period=((ntsc?29868u:35568u)+speed/2u)/speed;
        uint8_t rows[32][18];
        for(unsigned i=0;i<32;i++)for(unsigned j=0;j<18;j++){
            unsigned r=j%9,c=j/9;
            rows[i][j]=(uint8_t)(r==8?i*13+c*23:r%2?160+(r+c+i)%16:i*7+r*9+c*49);
        }
        Encoded e=vuplayer((1u<<23)|(ntsc<<22)|((speed-1u)<<19),rows[0],18);
        for(unsigned i=1;i<32;i++)for(unsigned j=18;j-->0;)token(&e,true,rows[i][j],0);
        Atari8Lzss16 decoder;
        CHECK(atari8_lzss16_open_vuplayer(&decoder,e.bytes,e.size,32,16,0)==ATARI8_LZSS16_OK);
        CHECK(decoder.speed==speed&&decoder.ntsc==ntsc&&decoder.registers==18);
        Atari8Core core;
        atari8_core_reset(&core,ntsc!=0,true);
        for(unsigned c=0;c<2;c++)CHECK(atari8_core_write(&core,0xd20f+c*16,0));
        atari8_core_step(&core,64);
        for(unsigned c=0;c<2;c++)CHECK(atari8_core_write(&core,0xd20f+c*16,3));
        uint64_t hash=UINT64_C(14695981039346656037);
        uint8_t out[18];
        for(unsigned i=0;i<32;i++){
            CHECK(atari8_lzss16_next(&decoder,out)==ATARI8_LZSS16_OK&&!memcmp(out,rows[i],18));
            static const unsigned order[]={0,2,4,6,8,1,3,5,7};
            for(unsigned c=0;c<2;c++)for(unsigned j=0;j<9;j++)
                CHECK(atari8_core_write(&core,0xd200+16*c+order[j],out[9*c+order[j]]));
            for(unsigned t=0;t<period;t++){
                atari8_core_step(&core,1);
                for(unsigned c=0;c<2;c++){
                    const Atari8Pokey *p=&core.pokey[c];
                    unsigned state=(p->filter_latch[0]<<4)|(p->filter_latch[1]<<5);
                    for(unsigned j=0;j<4;j++)state|=p->output[j]<<j;
                    hash=(hash^state)*UINT64_C(1099511628211);
                }
            }
        }
        CHECK(atari8_lzss16_next(&decoder,out)==ATARI8_LZSS16_EOF);
        CHECK(hash==expected[ntsc*8+speed-1]);
    }
    puts("PASS: VUPlayer stereo AUDCTL transitions, PAL/NTSC speeds 1-8, C012294 fingerprints");
}

static void vuplayer_variant(void)
{
    enum { COUNT=40 };
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned marked=0;marked<2;++marked)for(unsigned skipped=0;skipped<=18;++skipped){
        const unsigned registers=stereo?18:9;if(skipped>registers)continue;
        /* skipped: this register is constant and absent from the tokens; the last value means none. */
        bool above=stereo&&skipped<9; /* its skip bit lies above the first nine, which alone means stereo */
        uint32_t header=skipped<registers?1u<<(registers-1u-skipped):0u;
        if(marked)header|=5u<<19|1u<<22|stereo<<23;
        uint8_t song[COUNT][18];
        for(unsigned n=0;n<COUNT;++n)for(unsigned r=0;r<registers;++r)song[n][r]=(uint8_t)(r==skipped?0x5au:n<20?n*13u+r*31u:song[19][r]);
        Encoded e=vuplayer(header,song[0],registers);
        /* Literals, then a run of 19 repeats and a final literal, interleaved. */
        for(unsigned n=1;n<COUNT;++n)for(unsigned r=registers;r-->0;){
            if(r==skipped||(n>20&&n<39))continue;
            if(n==20)token(&e,false,17,19);else token(&e,true,song[n][r],0);
        }
        unsigned channels=stereo&&!marked&&!above?2u:0u;
        Atari8Lzss16 s={0};uint8_t out[18],streamed[18];memset(out,0xa5,sizeof out);memset(streamed,0xa5,sizeof streamed);
        CHECK(atari8_lzss16_open_vuplayer(&s,e.bytes,e.size,COUNT,16,channels)==ATARI8_LZSS16_OK);
        CHECK(s.registers==registers&&s.speed==(marked?6:1)&&s.ntsc==(marked!=0));
        Atari8LzssPull pull;PullInput input={e.bytes,e.size,0,1u+skipped,0,true};
        CHECK(atari8_lzss_pull_open_vuplayer(&pull,COUNT,8192,16,channels,0)==ATARI8_LZSS_PULL_OK);
        for(unsigned n=0;n<COUNT;++n){
            CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_OK&&!memcmp(out,song[n],registers));
            Atari8LzssPullResult r;while((r=atari8_lzss_pull_next(&pull,pull_read,&input,streamed))==ATARI8_LZSS_PULL_WOULD_BLOCK){}
            CHECK(r==ATARI8_LZSS_PULL_OK&&!memcmp(streamed,out,sizeof out));
            for(unsigned r9=registers;r9<18;++r9)CHECK(out[r9]==0xa5);
        }
        CHECK(atari8_lzss16_next(&s,out)==ATARI8_LZSS16_EOF&&s.offset==e.size);
        CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,streamed)==ATARI8_LZSS_PULL_EOF);
        CHECK(atari8_lzss16_open_vuplayer(&s,e.bytes,e.size,COUNT,16,1)==(stereo&&(marked||above)?ATARI8_LZSS16_BAD_FORMAT:ATARI8_LZSS16_OK));
        CHECK(atari8_lzss16_open_vuplayer(&s,e.bytes,e.size,COUNT,16,3)==ATARI8_LZSS16_BAD_FORMAT);
        for(size_t size=0;size<3u+registers;++size)CHECK(atari8_lzss16_open_vuplayer(&s,e.bytes,size,COUNT,16,stereo+1u)==ATARI8_LZSS16_BAD_FORMAT);
        e.bytes[2]|=4;CHECK(atari8_lzss16_open_vuplayer(&s,e.bytes,e.size,COUNT,16,0)==ATARI8_LZSS16_BAD_FORMAT);
    }
    /* The widest frame: eighteen matches and three flag bytes fit the window. */
    uint8_t values[18],out[18]={0};for(unsigned r=0;r<18;++r)values[r]=(uint8_t)(r+1u);
    Encoded e=vuplayer(1u<<23,values,18);
    for(unsigned n=0;n<30;++n)for(unsigned r=0;r<18;++r)token(&e,false,(uint8_t)(254u+n),1);
    for(unsigned r=18;r-->0;)token(&e,true,(uint8_t)(r+1u),0);
    /* A file cut inside a copy of the second POKEY alone is not a whole song. */
    Encoded cut=vuplayer(1u<<23,values,18);Atari8Lzss16 tail;
    token(&cut,false,254,5);for(unsigned r=17;r-->0;)token(&cut,true,(uint8_t)(r+1u),0);
    CHECK(atari8_lzss16_open_vuplayer(&tail,cut.bytes,cut.size,99,16,0)==ATARI8_LZSS16_OK);
    CHECK(atari8_lzss16_next(&tail,out)==ATARI8_LZSS16_OK&&atari8_lzss16_next(&tail,out)==ATARI8_LZSS16_BAD_FORMAT);
    Atari8LzssPull pull;PullInput input={e.bytes,e.size,0,64,0,false};
    CHECK(atari8_lzss_pull_open_vuplayer(&pull,99,8192,16,0,0)==ATARI8_LZSS_PULL_OK);
    for(unsigned n=0;n<32;++n)CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==ATARI8_LZSS_PULL_OK&&!memcmp(out,values,18));
    CHECK(atari8_lzss_pull_next(&pull,pull_read,&input,out)==ATARI8_LZSS_PULL_EOF);
    CHECK(atari8_lzss_pull_open_vuplayer(&pull,99,8192,16,3,0)==ATARI8_LZSS_PULL_BAD_FORMAT);
    /* Noise stays bounded, and both readers agree on it. */
    uint32_t random=0x76757031u;
    for(unsigned trial=0;trial<20000;++trial){
        uint8_t bytes[90];size_t size=1u+trial%90u;for(size_t i=0;i<size;++i){random=random*1664525u+1013904223u;bytes[i]=(uint8_t)(random>>24);}
        if(size>2){bytes[2]&=trial&1u?0x3bu:0xfbu;if(trial&1u)bytes[1]&=1u;}
        const unsigned bits=8u+4u*(trial%3u);uint8_t a[18]={0},b[18]={0};Atari8Lzss16 s={0};PullInput in={bytes,size,0,1u+trial%41u,0,true};
        Atari8Lzss16Result opened=atari8_lzss16_open_vuplayer(&s,bytes,size,16,bits,0),r;
        CHECK(atari8_lzss_pull_open_vuplayer(&pull,16,1024,bits,0,0)==ATARI8_LZSS_PULL_OK);
        do{r=opened==ATARI8_LZSS16_OK?atari8_lzss16_next(&s,a):opened;
            Atari8LzssPullResult p;while((p=atari8_lzss_pull_next(&pull,pull_read,&in,b))==ATARI8_LZSS_PULL_WOULD_BLOCK){}
            CHECK(p==(r==ATARI8_LZSS16_OK?ATARI8_LZSS_PULL_OK:r==ATARI8_LZSS16_EOF?ATARI8_LZSS_PULL_EOF:r==ATARI8_LZSS16_LIMIT?ATARI8_LZSS_PULL_LIMIT:ATARI8_LZSS_PULL_BAD_FORMAT));
            CHECK(!memcmp(a,b,18)&&s.offset<=size);
        }while(r==ATARI8_LZSS16_OK);
    }
}
/* For tests/probe_atari8_lzss_vuplayer.py: write the registers of one file. */
static int dump(const char *packed,const char *registers,const char *kind)
{
    FILE *f=fopen(packed,"rb");CHECK(f);static uint8_t data[1u<<20];size_t size=fread(data,1,sizeof data,f);CHECK(!ferror(f)&&size<sizeof data&&!fclose(f));
    Atari8Lzss16 s={0};uint8_t out[18];
    Atari8Lzss16Result r=!strncmp(kind,"vuplayer",8)?atari8_lzss16_open_vuplayer(&s,data,size,1000000,16,(unsigned)(kind[8]-'0')):
        atari8_lzss16_open_version(&s,data,size,1000000,16,!strcmp(kind,"legacy"));
    if(r!=ATARI8_LZSS16_OK)return 3;
    CHECK((f=fopen(registers,"wb")));
    while((r=atari8_lzss16_next(&s,out))==ATARI8_LZSS16_OK)CHECK(fwrite(out,1,s.registers,f)==s.registers);
    CHECK(!fclose(f));printf("%u\n",s.registers);return r==ATARI8_LZSS16_EOF?0:3;
}

/* Optional local oracle mode: compare with canonical SAP-R register bytes
 * compressed by a separately supplied lzss-sap executable. No music bundled. */
static void compare_files(const char *compressed, const char *registers, unsigned bits, bool legacy, bool exact)
{
    FILE *f=fopen(compressed,"rb"); CHECK(f);
    CHECK(!fseek(f,0,SEEK_END)); long length=ftell(f);
    CHECK(length>=1 && length<=8*1024*1024 && !fseek(f,0,SEEK_SET));
    uint8_t *data=malloc((size_t)length); CHECK(data);
    CHECK(fread(data,1,(size_t)length,f)==(size_t)length && !fclose(f));
    f=fopen(registers,"rb"); CHECK(f);
    Atari8Lzss16 s={0};
    CHECK(atari8_lzss16_open_version(&s,data,(size_t)length,131072,bits,legacy)==ATARI8_LZSS16_OK);
    if (exact) {
        CHECK(!fseek(f,0,SEEK_END)); long raw_length=ftell(f);
        CHECK(raw_length>0 && raw_length%9==0 && !fseek(f,0,SEEK_SET));
        CHECK(atari8_lzss16_set_frames(&s,(uint64_t)raw_length/9)==ATARI8_LZSS16_OK);
    }
    Atari8LzssPull pull;PullInput input={data,(size_t)length,0,1,0,true};
    CHECK(atari8_lzss_pull_open(&pull,131072,8u*1024u*1024u,bits,legacy,exact?s.expected_frames:0)==ATARI8_LZSS_PULL_OK);
    uint8_t expected[9], actual[9], streamed[9]={0};
    size_t n;
    while ((n=fread(expected,1,9,f))!=0) {
        CHECK(n==9 && atari8_lzss16_next(&s,actual)==ATARI8_LZSS16_OK);
        CHECK(!memcmp(expected,actual,9));
        CHECK(pull_next(&pull,&input,streamed)==ATARI8_LZSS_PULL_OK&&!memcmp(expected,streamed,9));
    }
    CHECK(!ferror(f) && !fclose(f));
    CHECK(atari8_lzss16_next(&s,actual)==ATARI8_LZSS16_EOF);
    CHECK(pull_next(&pull,&input,streamed)==ATARI8_LZSS_PULL_EOF);
    free(data);
}

int main(int argc, char **argv)
{
    if (argc==5 && !strcmp(argv[1],"dump")) return dump(argv[2],argv[3],argv[4]);
    if (argc>=3 && argc<=6) { compare_files(argv[1],argv[2],argc>=4 ? (unsigned)atoi(argv[3]) : 16u,argc>=5 && !strcmp(argv[4],"legacy"),argc==6 && !strcmp(argv[5],"exact")); puts("PASS: external LZSS register comparison"); return 0; }
    CHECK(argc==1);
    pull_lookahead(); pull_boundaries(); overlap_and_wrap(); reject_and_bound(); profile12_interleaving(); malformed_streams(); legacy_bounds(); vuplayer_variant(); vuplayer_clocks();
    for (unsigned ntsc=0;ntsc<2;++ntsc)
        for (unsigned nonlinear=0;nonlinear<2;++nonlinear)
            literals_and_pcm(ntsc!=0,nonlinear!=0);
    puts("PASS: LZSS16 registers, bounds, overlap and shared SAP-R PCM");
    return 0;
}
