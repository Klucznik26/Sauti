#include "maktabasauti/maktabasauti_codec.h"
#include "rmt_fault_fixture.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include "rmt_extended_sequence_fixture.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;

typedef struct { size_t live; } Memory;
typedef union { long double align; size_t size; } Header;
static void *MAKTABASAUTI_CALL mem_alloc(void *u,size_t n)
{
    Memory *m=u; Header *h=malloc(sizeof(*h)+n);
    if (!h) return NULL;
    h->size=n; m->live+=n; return h+1;
}
static void MAKTABASAUTI_CALL mem_free(void *u,void *p)
{
    Memory *m=u; Header *h=(Header *)p-1;
    CHECK(p && m->live>=h->size); m->live-=h->size; free(h);
}

static size_t fixture(uint8_t *f,bool stereo)
{
    uint8_t *m=f+6;
    size_t size=6u+(stereo ? 0x37u : 0x33u), jump=stereo ? 0x33u : 0x2fu;
    memset(f,0,size); f[0]=f[1]=0xff; f[3]=f[5]=0x40; f[4]=stereo ? 0x36 : 0x32;
    memcpy(m,stereo ? "RMT8" : "RMT4",4); m[4]=1; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40; m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=m[0x24]=0xff; m[0x22]=m[0x25]=0x1a; m[0x23]=60; m[0x26]=100;
    m[0x27]=0xc0; m[0x28]=3; m[0x29]=0x3e; m[0x2a]=63;
    memset(m+0x2b,0xff,stereo ? 8u : 4u); m[0x2b]=0; if (stereo) m[0x2f]=0;
    m[jump]=0xfe; m[jump+2]=0x2b; m[jump+3]=0x40;
    return size;
}

static void legacy_v0_test(const maktabasauti_registry_t *registry, bool stereo)
{
    uint8_t v1[128], v0[128], *m=v0+6;
    int16_t expected[8192], actual_pcm[8192];
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t loop={"loop","on"};
    maktabasauti_decoder_t *decoder=NULL; maktabasauti_io_t io;
    size_t size=fixture(v1,stereo), got, pcm_bytes=4096u*(stereo ? 2u : 1u)*sizeof(int16_t); uint64_t position;
    memcpy(v0,v1,size);
    memmove(m+0x2a,m+0x27,stereo ? 0x10u : 0x0cu); /* track and sequence follow the larger v0 instrument */
    memmove(m+0x24,m+0x21,6u);
    memset(m+0x14,0,16u); m[0x1c]=8u; /* one note-table entry, two envelope entries */
    m[7]=0; m[14]=0x2e; m[0x12]=0x2a;
    m[stereo ? 0x38 : 0x34]=0x2e; /* target address of the sequence jump */
    v0[4]+=3u; size+=3u;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=&loop; params.option_count=1;
    /* Adapter equivalence uses the native v0 stream. v1 has a different
     * historical output pipeline and is not a valid PCM oracle for v0. */
    Atari8RmtStream *native=NULL;
    int16_t native_pcm[4096][2];
    CHECK(atari8_rmt_stream_open(&native,v0,size,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(native,native_pcm,4096,&got)==ATARI8_RMT_OK && got==4096);
    for (size_t i=0;i<4096;++i) {
        expected[i*(stereo ? 2u : 1u)]=native_pcm[i][0];
        if (stereo) expected[2u*i+1u]=native_pcm[i][1];
    }
    atari8_rmt_stream_close(native);
    CHECK(maktabasauti_io_from_memory(v0,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,4096,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==4096 && !memcmp(expected,actual_pcm,pcm_bytes));
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==0);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,4096,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==4096 && !memcmp(expected,actual_pcm,pcm_bytes));
    maktabasauti_decoder_close(decoder);
}

static void partial_discovery_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128],*m=data+6; fixture(data,false); data[4]=0x46;
    static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x2b,0x40,
        0,255,255,255,0xfe,2,0x33,0x40,1,255,255,255,
        0,255,255,255,0xfe,5,0x3f,0x40};
    memcpy(m+0x2b,sequence,sizeof sequence);
    maktabasauti_option_t opts[]={{"rmt.subsong","1"},{"rmt.subsong.lines","legacy"}};
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
    CHECK(maktabasauti_io_from_memory(data,6u+0x47u,NULL,&params.io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    char tag[16]="guard"; size_t needed=0;
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.discovery",tag,2,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==8 && !strcmp(tag,"guard"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.discovery",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"partial"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.known_count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"2"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_E_CORRUPT_DATA);
    maktabasauti_decoder_close(decoder);
}

static void explicit_duration_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]; int16_t pcm[256]; size_t got; uint64_t position;
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.duration_ms","101"}};
    size_t size=fixture(data,false);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.io=io; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==808);
    CHECK(maktabasauti_decoder_seek(decoder,800,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==800);
    CHECK(maktabasauti_decoder_read(decoder,pcm,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==8);
    CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==0);
    CHECK(maktabasauti_decoder_read(decoder,pcm,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    maktabasauti_decoder_close(decoder);
}

static void control_loop_option_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]; int16_t pcm[1000]; size_t got,needed; char text[24];
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.loop_basis","control"},
                                 {"rmt.write_timing","staggered"}};
    size_t size=fixture(data,false);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.io=io; params.options=opts; params.option_count=3;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK &&
          info.total_frames==(uint64_t)5u*312u*114u*8000u/1773447u);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.control.intro_ticks",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.control.loop_ticks",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
    strcpy(text,"guard");
    CHECK(maktabasauti_decoder_get_tag(decoder,"RMT.CONTROL.LOOP_TICKS",text,1,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==2 && !strcmp(text,"guard"));
    CHECK(maktabasauti_decoder_read(decoder,pcm,1000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==info.total_frames);
    CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && !got);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    opts[1].value="sequence";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.control.loop_ticks",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    maktabasauti_decoder_close(decoder);
}

static void high_speed_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]; int16_t pcm[128]; size_t got;
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    size_t size=fixture(data,false);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; info.struct_size=sizeof(info);
    for (unsigned speed=5;speed<=8;++speed) {
        data[12]=(uint8_t)speed;
        CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames>128 && info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH);
        CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
        maktabasauti_decoder_close(decoder); decoder=NULL;
    }
}

static void pokey_init_test(const maktabasauti_registry_t *registry, bool stereo, bool timed)
{
    uint8_t data[128];
    size_t size=fixture(data,stereo), got;
    unsigned channels=stereo ? 2u : 1u;
    int16_t pcm[1024], reference[1024], native[1024];
    uint64_t position;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t opts[]={{"rmt.duration_ms","100"},{"rmt.write_timing",timed ? "staggered" : "simultaneous"},
                                 {"rmt.pokey_init","native"}};
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=3;
    for (unsigned mode=0;mode<3;++mode) {
        maktabasauti_decoder_t *decoder=NULL;
        opts[2].value=mode==0 ? "native" : mode==1 ? "SKCTL64" : "invalid";
        CHECK(maktabasauti_io_from_memory(data,size,NULL,&params.io)==MAKTABASAUTI_OK);
        if (mode==2) {
            CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
            params.io.close(params.io.user);
            continue;
        }
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        Atari8RmtPlayer player;
        CHECK(atari8_rmt_player_open(&player,data,size,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_set_timed_writes(&player,timed)==ATARI8_RMT_OK);
        if (mode) for (unsigned ch=0;ch<channels;++ch) {
            Atari8Pokey *chip=&player.core.pokey[ch];
            CHECK(atari8_pokey_write(chip,15,0));
            atari8_pokey_step(chip,64);
            CHECK(atari8_pokey_write(chip,15,3));
        }
        for (size_t i=0;i<512;++i) {
            int16_t frame[2];
            bool ready=false;
            while (!ready) CHECK(atari8_rmt_player_cycle(&player,frame,&ready)==ATARI8_RMT_OK);
            memcpy(reference+i*channels,frame,channels*sizeof(*frame));
        }
        size_t bytes=512u*channels*sizeof(*pcm);
        CHECK(maktabasauti_decoder_read(decoder,pcm,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
              got==512 && !memcmp(reference,pcm,bytes));
        if (!mode) memcpy(native,pcm,bytes);
        else CHECK(memcmp(native,pcm,bytes));
        CHECK(maktabasauti_decoder_seek(decoder,77,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==77);
        CHECK(maktabasauti_decoder_read(decoder,pcm,435,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
              got==435 && !memcmp(reference+77*channels,pcm,435u*channels*sizeof(*pcm)));
        CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(decoder,pcm,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
              got==512 && !memcmp(reference,pcm,bytes));
        maktabasauti_decoder_close(decoder);
    }
}

static void write_timing_test(const maktabasauti_registry_t *registry, bool stereo)
{
    uint8_t data[128]; int16_t normal[4096], timed[4096], repeated[4096];
    size_t size=fixture(data,stereo), got, bytes=2048u*(stereo ? 2u : 1u)*sizeof(int16_t);
    uint64_t position; maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t opts[]={{"loop","on"},{"rmt.write_timing","staggered"}};
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,normal,2048,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==2048);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    params.option_count=2;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,timed,2048,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==2048 && memcmp(normal,timed,bytes));
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==0);
    CHECK(maktabasauti_decoder_read(decoder,repeated,2048,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==2048 && !memcmp(timed,repeated,bytes));
    maktabasauti_decoder_close(decoder); decoder=NULL; opts[1].value="simultaneous";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,repeated,2048,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==2048 && !memcmp(normal,repeated,bytes));
    maktabasauti_decoder_close(decoder); decoder=NULL; opts[1].value="invalid";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
    if (stereo) {
        static const uint8_t meta[]="RMX1\x9b" "FASTPLAY 1\x9b" "\0\x60";
        size_t pos=size, len=sizeof(meta)-1u; unsigned end=0x2000u+(unsigned)len-1u;
        data[13]=2; data[pos]=0; data[pos+1]=0x20; data[pos+2]=(uint8_t)end; data[pos+3]=(uint8_t)(end>>8); pos+=4;
        memcpy(data+pos,meta,len); pos+=len;
        data[pos]=0xe0; data[pos+1]=2; data[pos+2]=0xe1; data[pos+3]=2;
        data[pos+4]=(uint8_t)end; data[pos+5]=(uint8_t)(end>>8); pos+=6;
        opts[1].value="staggered";
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !decoder);
        io.close(io.user); params.option_count=1;
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        maktabasauti_decoder_close(decoder);
    }
}

static void unaligned_jump(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0}, *m=data+6;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL; int16_t first[256],again[256];
    size_t got,needed; uint64_t actual; char text[16];
    maktabasauti_option_t option={"rmt.subsong","0"};
    fixture(data,false); data[4]=0x37;
    { static const uint8_t sequence[]={0xfe,0,0x30,0x40,0xff,
                                       0,0xff,0xff,0xff,0xfe,0,0x30,0x40};
      memcpy(m+0x2b,sequence,sizeof(sequence)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x38u,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_read(decoder,first,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 &&
          !memcmp(first,again,sizeof(first)));
    maktabasauti_decoder_close(decoder);
}

static void jump_before_sequence(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0}, *m=data+6; maktabasauti_io_t io;
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_option_t option={"rmt.subsong","0"};
    int16_t first[256],again[256]; size_t got,needed; uint64_t actual; char text[16];
    fixture(data,false); data[4]=0x43; m[14]=0x40;
    { static const uint8_t before[]={0,255,255,255,254,0,0x38,0x40};
      static const uint8_t jump[]={254,0,0x38,0x40};
      memcpy(m+0x38,before,sizeof(before)); memcpy(m+0x40,jump,sizeof(jump)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x44u,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_read(decoder,first,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 && !memcmp(first,again,sizeof(first)));
    maktabasauti_decoder_close(decoder);
}

static void short_stereo_jump(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0}, *m=data+6; maktabasauti_io_t io;
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_option_t option={"rmt.loops","2"};
    int16_t samples[10000]; size_t got; uint64_t actual;
    size_t size=fixture(data,true);
    m[0x33]=0; m[0x34]=0xfe; m[0x35]=0x2b; m[0x36]=0x40;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,samples,5000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==5000);
    CHECK(maktabasauti_decoder_seek(decoder,4000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==4000);
    CHECK(maktabasauti_decoder_read(decoder,samples,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200);
    maktabasauti_decoder_close(decoder);
}

static void long_sequence_jumps(const maktabasauti_registry_t *registry)
{
    uint8_t seed[128], data[6u+0x2bu+256u*4u+8u]={0}, *m=data+6;
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL; maktabasauti_option_t option={"rmt.subsong","0"};
    int16_t first[256],again[256]; size_t got; uint64_t actual;
    fixture(seed,false); memcpy(m,seed+6,0x2b);
    data[0]=data[1]=0xff; data[3]=0x40;
    unsigned end=0x4000u+(unsigned)sizeof(data)-7u;
    data[4]=(uint8_t)end; data[5]=(uint8_t)(end>>8);
    for (unsigned i=0;i<256u;++i) {
        unsigned offset=0x2bu+4u*i, target=0x4000u+offset+4u;
        m[offset]=0xfe; m[offset+2]=(uint8_t)target; m[offset+3]=(uint8_t)(target>>8);
    }
    unsigned pos=0x2bu+256u*4u, target=0x4000u+pos;
    m[pos]=0; m[pos+1]=m[pos+2]=m[pos+3]=0xff;
    m[pos+4]=0xfe; m[pos+6]=(uint8_t)target; m[pos+7]=(uint8_t)(target>>8);
    CHECK(maktabasauti_io_from_memory(data,sizeof(data),NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,first,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 && !memcmp(first,again,sizeof(first)));
    maktabasauti_decoder_close(decoder);
}

static void long_empty_patterns(const maktabasauti_registry_t *registry)
{
    uint8_t seed[128], data[6u+0x2eu+256u*4u+8u]={0}, *m=data+6;
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL; maktabasauti_option_t option={"rmt.subsong","0"};
    int16_t first[256],again[256]; size_t got; uint64_t actual;
    fixture(seed,false); memcpy(m,seed+6,16);
    data[0]=data[1]=0xff; data[3]=0x40;
    unsigned end=0x4000u+(unsigned)sizeof(data)-7u;
    data[4]=(uint8_t)end; data[5]=(uint8_t)(end>>8);
    m[10]=0x12; m[12]=0x14; m[14]=0x2e; m[0x10]=0x16; m[0x11]=0x40;
    m[0x12]=0x29; m[0x13]=0x2d; m[0x14]=m[0x15]=0x40;
    memcpy(m+0x16,seed+6+0x14,19); memcpy(m+0x29,seed+6+0x27,4); m[0x2d]=0xff;
    for (unsigned i=0;i<256u;++i) {
        unsigned offset=0x2eu+4u*i;
        m[offset]=1; m[offset+1]=m[offset+2]=m[offset+3]=0xff;
    }
    unsigned pos=0x2eu+256u*4u, target=0x4000u+pos;
    m[pos]=0; m[pos+1]=m[pos+2]=m[pos+3]=0xff;
    m[pos+4]=0xfe; m[pos+6]=(uint8_t)target; m[pos+7]=(uint8_t)(target>>8);
    CHECK(maktabasauti_io_from_memory(data,sizeof(data),NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,first,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 && !memcmp(first,again,sizeof(first)));
    maktabasauti_decoder_close(decoder);
}

static void high_track(const maktabasauti_registry_t *registry, bool full)
{
    uint8_t original[128], data[6u+0x231u]={0}, *m=data+6;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL; int16_t first[256],again[256];
    size_t got, count=full ? 256u : 255u, high=0x12u+count, instrument=high+count;
    size_t track=instrument+19u, sequence=track+4u, size=6u+sequence+8u;
    uint16_t end=(uint16_t)(0x4000u+sequence+7u); uint64_t actual;
    fixture(original,false);
    data[0]=data[1]=0xff; data[3]=0x40; data[4]=(uint8_t)end; data[5]=(uint8_t)(end>>8);
    memcpy(m,original+6,16);
    m[12]=(uint8_t)high; m[13]=(uint8_t)((0x4000u+high)>>8);
    m[14]=(uint8_t)sequence; m[15]=(uint8_t)((0x4000u+sequence)>>8);
    m[0x10]=(uint8_t)instrument; m[0x11]=(uint8_t)((0x4000u+instrument)>>8);
    m[0x12+253]=(uint8_t)track; m[high+253]=(uint8_t)((0x4000u+track)>>8);
    if (full) { m[0x12+255]=(uint8_t)track; m[high+255]=(uint8_t)((0x4000u+track)>>8); }
    memcpy(m+instrument,original+6+0x14,19); memcpy(m+track,original+6+0x27,4);
    m[sequence]=0xff; m[sequence+1]=253; m[sequence+2]=m[sequence+3]=0xff;
    m[sequence+4]=0xfe; m[sequence+6]=(uint8_t)sequence; m[sequence+7]=(uint8_t)((0x4000u+sequence)>>8);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,first,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 &&
          !memcmp(first,again,sizeof(first)));
    maktabasauti_decoder_close(decoder);
}

static void exercise(const maktabasauti_registry_t *registry,bool stereo)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo), got;
    Memory memory={0};
    maktabasauti_allocator_t allocator={sizeof(allocator),&memory,mem_alloc,NULL,mem_free};
    maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_stream_info_t info={0};
    uint64_t actual,pos;
    int16_t native[256]; float converted[256];
    CHECK(maktabasauti_io_from_memory(data,n,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.allocator=&allocator;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK && decoder);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK &&
          info.sample_rate==48000 && info.channels==(stereo ? 2u : 1u) &&
          info.total_frames>128 && info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH);
    char selected_tag[16]; size_t tag_needed;
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.selected",selected_tag,sizeof selected_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(selected_tag,"0"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.start_line",selected_tag,sizeof selected_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(selected_tag,"0"));
    CHECK(maktabasauti_decoder_read(decoder,native,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_tell(decoder,&pos)==MAKTABASAUTI_OK && pos==128);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,converted,128,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK && got==128);
    for (size_t i=0;i<128u*info.channels;++i) CHECK(converted[i]==native[i]*(1.0f/32768.0f));
    CHECK(maktabasauti_decoder_seek(decoder,info.total_frames,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,native,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_seek(decoder,info.total_frames+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    maktabasauti_decoder_close(decoder);
    CHECK(memory.live==0);
}

static void shared_instruments(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0},*m=data+6;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL; size_t got; uint64_t actual;
    int16_t samples[1200*2],replayed[200*2];
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x4e;
    memcpy(m,"RMT8",4); m[4]=64; m[5]=m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x14; m[11]=0x40;
    m[12]=0x16; m[13]=0x40; m[14]=0x43; m[15]=0x40;
    m[0x10]=0x18; m[0x11]=0x40; m[0x12]=0x28; m[0x13]=0x40;
    m[0x14]=0x3b; m[0x15]=0x3f; m[0x16]=m[0x17]=0x40;
    { static const uint8_t first[]={12,12,25,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0};
      static const uint8_t second[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      memcpy(m+0x18,first,sizeof(first)); memcpy(m+0x28,second,sizeof(second)); }
    { static const uint8_t tracks[]={0xd8,3,0x3e,63,0xde,7,0x3e,63};
      memcpy(m+0x3b,tracks,sizeof(tracks)); }
    { static const uint8_t sequence[]={0,1,0,1,0,1,0,1,0xfe,0,0x43,0x40};
      memcpy(m+0x43,sequence,sizeof(sequence)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x4fu,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,samples,1200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1200);
    CHECK(maktabasauti_decoder_seek(decoder,900,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==900);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          !memcmp(replayed,samples+900u*2u,sizeof(replayed)));
    maktabasauti_decoder_close(decoder);
}

static void shared_tracks(const maktabasauti_registry_t *registry)
{
    uint8_t original[128],data[128]={0},*m=data+6;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL; size_t got; uint64_t actual;
    int16_t samples[1500*2],replayed[200*2];
    fixture(original,true);
    memcpy(m,original+6,16);
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x3a;
    m[4]=2; m[5]=1; m[8]=0x10; m[10]=0x12; m[12]=0x14; m[14]=0x2f;
    m[0x10]=0x16; m[0x11]=0x40;
    m[0x12]=0x29; m[0x13]=0x2b; m[0x14]=m[0x15]=0x40;
    memcpy(m+0x16,original+6+0x14,19);
    { static const uint8_t track[]={0xd8,3,0xde,3,0xe4,3};
      memcpy(m+0x29,track,sizeof(track)); }
    { static const uint8_t sequence[]={0,1,0,1,0,1,0,1,0xfe,0,0x2f,0x40};
      memcpy(m+0x2f,sequence,sizeof(sequence)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,samples,1500,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1500);
    CHECK(maktabasauti_decoder_seek(decoder,950,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==950);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          !memcmp(replayed,samples+950u*2u,sizeof(replayed)));
    maktabasauti_decoder_close(decoder);
    /* The next track events are the same bytes as the sequence entries. */
    data[4]=0x38; m[14]=0x2d;
    { static const uint8_t sequence[]={0,1,0,1,0,1,0,1,0xfe,0,0x2d,0x40};
      memcpy(m+0x2d,sequence,sizeof(sequence)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x39u,NULL,&io)==MAKTABASAUTI_OK);
    params.io=io; decoder=NULL;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,samples,1500,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1500);
    CHECK(maktabasauti_decoder_seek(decoder,950,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==950);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          !memcmp(replayed,samples+950u*2u,sizeof(replayed)));
    maktabasauti_decoder_close(decoder);
    /* Track 1 starts one byte into the shared first sequence line. */
    { maktabasauti_option_t option={"rmt.subsong","0"}; char text[8]; size_t needed;
      m[0x13]=0x2e; params.options=&option; params.option_count=1; decoder=NULL;
      CHECK(maktabasauti_io_from_memory(data,6u+0x39u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
      CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
      CHECK(maktabasauti_decoder_read(decoder,samples,1200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1200);
      CHECK(maktabasauti_decoder_seek(decoder,900,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==900);
      CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
            !memcmp(replayed,samples+900u*2u,sizeof(replayed)));
      maktabasauti_decoder_close(decoder); }
}

static void instrument_after_sequence(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0},*m=data+6;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL; size_t got; uint64_t actual;
    int16_t samples[1200*2],replayed[200*2]; char text[16]; size_t needed;
    maktabasauti_option_t option={"rmt.subsong","0"};
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x3e;
    memcpy(m,"RMT8",4); m[4]=64; m[5]=m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x14; m[11]=0x40;
    m[12]=0x16; m[13]=0x40; m[14]=0x20; m[15]=0x40;
    { static const uint8_t pointers[]={0x2c,0x40,0,0,0x18,0x1c,0x40,0x40};
      static const uint8_t tracks[]={0xd8,3,0x3e,63,0xde,3,0x3e,63};
      static const uint8_t sequence[]={0,1,0,1,0,1,0,1,0xfe,0,0x20,0x40};
      static const uint8_t ins[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      memcpy(m+0x10,pointers,sizeof(pointers)); memcpy(m+0x18,tracks,sizeof(tracks));
      memcpy(m+0x20,sequence,sizeof(sequence)); memcpy(m+0x2c,ins,sizeof(ins)); }
    CHECK(maktabasauti_io_from_memory(data,6u+0x3fu,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_read(decoder,samples,1200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1200);
    CHECK(maktabasauti_decoder_seek(decoder,900,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==900);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          !memcmp(replayed,samples+900u*2u,sizeof(replayed)));
    maktabasauti_decoder_close(decoder);
    /* A broken unused slot must not hide names or prevent the valid slot playing. */
    m[0x10]=m[0x11]=0xff; m[0x12]=0x2c; m[0x13]=0x40;
    m[0x19]=m[0x1d]=7; /* both tracks use instrument 1 */
    { size_t end=6u+0x3fu;
      data[end]=0x3f; data[end+1]=0x40; data[end+2]=0x4c; data[end+3]=0x40;
      memcpy(data+end+4,"Song\0Bad\0Bass\0",14);
      CHECK(maktabasauti_io_from_memory(data,end+18,NULL,&io)==MAKTABASAUTI_OK); }
    params.io=io; decoder=NULL;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.0",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Bad"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.1",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Bass"));
    CHECK(maktabasauti_decoder_read(decoder,samples,1200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1200);
    maktabasauti_decoder_close(decoder);
}

static void late_error(const maktabasauti_registry_t *registry)
{
    uint8_t original[128], data[128]={0}, *m=data+6;
    maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL;
    int16_t output[5000];
    size_t got;
    uint64_t pos;
    fixture(original,false);
    memcpy(m,original+6,16);
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x4d;
    m[4]=2; m[8]=0x10; m[10]=0x14; m[12]=0x16; m[14]=0x46;
    const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40};
    memcpy(m+0x10,pointers,sizeof(pointers));
    memcpy(m+0x18,original+6+0x14,19); memcpy(m+0x2b,m+0x18,19);
    m[0x33]=1; m[0x34]=4;
    const uint8_t track[]={0xd8,3,0xe3,7};
    memcpy(m+0x3e,track,4); memcpy(m+0x42,track,4);
    m[0x46]=0; m[0x47]=m[0x48]=m[0x49]=0xff;
    m[0x4a]=0xfe; m[0x4c]=0x46; m[0x4d]=0x40;
    CHECK(maktabasauti_io_from_memory(data,6+0x4e,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    /* Public seek failures are sticky until a successful seek, while the
     * failed attempt must not move the underlying playback position. */
    int16_t prefix[128], replay[64];
    CHECK(maktabasauti_decoder_read(decoder,prefix,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_seek(decoder,64,MAKTABASAUTI_SEEK_EXACT,&pos)==MAKTABASAUTI_OK && pos==64);
    pos=999u;
    CHECK(maktabasauti_decoder_seek(decoder,5000,MAKTABASAUTI_SEEK_EXACT,&pos)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && pos==999u);
    CHECK(maktabasauti_decoder_tell(decoder,&pos)==MAKTABASAUTI_OK && pos==64);
    CHECK(maktabasauti_decoder_read(decoder,replay,64,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !got);
    CHECK(maktabasauti_decoder_seek(decoder,64,MAKTABASAUTI_SEEK_EXACT,&pos)==MAKTABASAUTI_OK && pos==64);
    CHECK(maktabasauti_decoder_read(decoder,replay,64,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==64 &&
          !memcmp(replay,prefix+64,sizeof(replay)));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,output,5000,MAKTABASAUTI_FORMAT_S16,&got)==
          MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got>0 && got<5000);
    CHECK(maktabasauti_decoder_tell(decoder,&pos)==MAKTABASAUTI_OK && pos==got);
    CHECK(maktabasauti_decoder_read(decoder,output,1,MAKTABASAUTI_FORMAT_S16,&got)==
          MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got==0);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,output,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1);
    maktabasauti_decoder_close(decoder);
}

static void late_sequence_error(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]; maktabasauti_io_t io;
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_stream_info_t info={0}; int16_t output[5000]; size_t got;
    maktabasauti_option_t loops={"rmt.loops","1"}, first={"rmt.subsong","0"};
    size_t size=fixture(data,false);
    data[6+0x2f]=1; data[6+0x30]=data[6+0x31]=data[6+0x32]=0xff;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(maktabasauti_decoder_read(decoder,output,5000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got>0 && got<5000);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,output,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.io=io; params.options=&first; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,output,5000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got>0 && got<5000);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.io=io; params.options=&loops; params.option_count=1;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_CORRUPT_DATA && !decoder);
    /* A failed open leaves ownership of the input with the caller. */
    io.close(io.user);
}

static void real_module(const maktabasauti_registry_t *registry, const char *path)
{
    FILE *file=fopen(path,"rb");
    maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_stream_info_t info={0};
    int16_t first[256], again[256], middle[256], block[2048];
    uint64_t actual;
    size_t got;
    CHECK(file && fseek(file,0,SEEK_END)==0);
    long size=ftell(file);
    CHECK(size>0 && size<8*1024*1024 && fseek(file,0,SEEK_SET)==0);
    uint8_t *data=malloc((size_t)size);
    CHECK(data && fread(data,1,(size_t)size,file)==(size_t)size && fclose(file)==0);
    CHECK(maktabasauti_io_from_memory(data,(size_t)size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels<=2);
    CHECK(maktabasauti_decoder_read(decoder,first,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    for (unsigned i=0;i<46;++i) {
        CHECK(maktabasauti_decoder_read(decoder,block,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1024);
        if (i==15u) memcpy(middle,block,128u*info.channels*sizeof(int16_t));
    }
    CHECK(maktabasauti_decoder_seek(decoder,128u+15u*1024u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK &&
          actual==128u+15u*1024u);
    CHECK(maktabasauti_decoder_read(decoder,again,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==128 && !memcmp(middle,again,128u*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,again,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==128 && memcmp(first,again,128u*info.channels*sizeof(int16_t))==0);
    maktabasauti_decoder_close(decoder);
    free(data);
}

static void options_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128];
    size_t size=fixture(data,false);
    maktabasauti_option_t options[]={{"sample_rate","8000"},{"rmt.sample_rate","44100"},
                                    {"rmt.clock","NTSC"},{"loop","on"},{"rmt.loops","2"}};
    maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0};
    maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=options; params.option_count=5;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.sample_rate==8000 &&
          info.total_frames==(uint64_t)8u*262u*114u*8000u*2u/3579545u);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    params.option_count=4; /* common loop=on without the RMT override */
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    maktabasauti_decoder_close(decoder); decoder=NULL; params.option_count=5;
    options[4].value="infinite";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    options[4].value="0";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==0);
    int16_t sample;
    size_t got;
    CHECK(maktabasauti_decoder_read(decoder,&sample,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    options[4].value="bogus";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
}

static void leading_silent_subsong_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128], *m=data+6;
    maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t option={"rmt.start_line","3"};
    int16_t automatic[128], explicit_line[128], silent[128];
    size_t got, needed;
    char text[8];
    fixture(data,false); data[4]=0x3e;
    { static const uint8_t seq[]={255,255,255,255, 255,255,255,255,
                                 0xfe,0,0x2b,0x40,
                                 0,255,255,255, 0xfe,3,0x37,0x40};
      memcpy(m+0x2b,seq,sizeof(seq)); }
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry;
    CHECK(maktabasauti_io_from_memory(data,6u+0x3fu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
    CHECK(maktabasauti_decoder_read(decoder,automatic,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,6u+0x3fu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,explicit_line,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(automatic,explicit_line,sizeof(automatic)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.value="0";
    CHECK(maktabasauti_io_from_memory(data,6u+0x3fu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,silent,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 &&
          memcmp(automatic,silent,sizeof(automatic)));
    maktabasauti_decoder_close(decoder);
}

static void silent_channel_association_test(const maktabasauti_registry_t *registry,bool stereo)
{
    unsigned channels=stereo?8u:4u,lanes=stereo?2u:1u;
    uint8_t data[128]={0},*m=data+6;
    size_t size=6u+0x37u+4u*channels+4u;
    data[0]=data[1]=255;data[3]=0x40;data[4]=(uint8_t)(size-7u);data[5]=0x40;
    memcpy(m,stereo?"RMT8":"RMT4",4);m[4]=4;m[5]=m[6]=m[7]=1;
    m[8]=0x10;m[9]=0x40;m[10]=0x12;m[11]=0x40;m[12]=0x15;m[13]=0x40;m[14]=0x37;m[15]=0x40;
    m[0x10]=0x18;m[0x11]=0x40;
    const uint8_t tables[]={0x2b,0x2f,0x33,0x40,0x40,0x40};memcpy(m+0x12,tables,sizeof tables);
    const uint8_t instrument[]={12,12,16,13,0,0,0,0,0,0,0,0,0,255,10,0,255,10,0};
    const uint8_t tracks[]={0,0,62,3,253,3,62,3,192,3,62,3};
    memcpy(m+0x18,instrument,sizeof instrument);memcpy(m+0x2b,tracks,sizeof tracks);
    memset(m+0x37,255,4u*channels+4u);m[0x37]=0;m[0x37+2u*channels-1u]=1;
    uint8_t *jump=m+0x37+2u*channels;jump[0]=254;jump[1]=0;jump[2]=0x37;jump[3]=0x40;
    m[0x37+3u*channels]=2;jump=m+0x37+4u*channels;
    jump[0]=254;jump[1]=3;jump[2]=(uint8_t)(0x37+3u*channels);jump[3]=0x40;
    maktabasauti_option_t options[]={{"sample_rate","8000"},{"loop","on"},{"rmt.start_line","3"}};
    maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry;params.options=options;params.option_count=2;
    int16_t automatic[1024],explicit_line[1024],silent[1024];size_t got,needed;char text[16];
    for(unsigned mode=0;mode<3;++mode){
        maktabasauti_decoder_t *decoder=NULL;params.option_count=mode?3:2;options[2].value=mode==2?"0":"3";
        CHECK(maktabasauti_io_from_memory(data,size,NULL,&params.io)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        if(!mode){
            CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"1"));
            CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"3"));
        }
        int16_t *out=mode==0?automatic:mode==1?explicit_line:silent;
        CHECK(maktabasauti_decoder_read(decoder,out,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==512);
        if(!mode){
            CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
            int16_t reset[128];CHECK(maktabasauti_decoder_read(decoder,reset,64,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==64&&!memcmp(reset,automatic,64u*lanes*sizeof *reset));
            uint64_t actual=999;
            CHECK(maktabasauti_decoder_seek(decoder,37,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==37);
            CHECK(maktabasauti_decoder_read(decoder,reset,64,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==64&&!memcmp(reset,automatic+37u*lanes,64u*lanes*sizeof *reset));
        }
        maktabasauti_decoder_close(decoder);
    }
    CHECK(!memcmp(automatic,explicit_line,512u*lanes*sizeof *automatic));
    bool active=false;for(unsigned i=0;i<512u*lanes;++i){active|=automatic[i]!=0;CHECK(!silent[i]);}CHECK(active);
}

static void silent_subsong_selection_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128], *m=data+6;
    maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t option={"rmt.subsong","1"};
    int16_t selected[128], explicit_line[128];
    size_t got, needed;
    char text[8];
    fixture(data,false); data[4]=0x42;
    { static const uint8_t seq[]={0,255,255,255, 0xfe,0,0x2b,0x40,
                                 255,255,255,255, 0xfe,2,0x33,0x40,
                                 0,255,255,255, 0xfe,4,0x3b,0x40};
      memcpy(m+0x2b,seq,sizeof(seq)); }
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,6u+0x43u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
    CHECK(maktabasauti_decoder_read(decoder,selected,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.key="rmt.start_line"; option.value="4";
    CHECK(maktabasauti_io_from_memory(data,6u+0x43u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,explicit_line,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(selected,explicit_line,sizeof(selected)));
    maktabasauti_decoder_close(decoder);
}

static void subsong_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128], *m=data+6;
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t option={"rmt.start_line","2"};
    size_t got,needed; uint64_t actual; char text[8];
    int16_t selected[128],replayed[128],first[128];
    fixture(data,false); data[4]=0x3a;
    { static const uint8_t sequence[]={0,255,255,255, 0xfe,0,0x2b,0x40,
                                        255,255,255,255, 0xfe,2,0x33,0x40};
      memcpy(m+0x2b,sequence,sizeof(sequence)); }
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_decoder_read(decoder,selected,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(selected,replayed,sizeof(selected)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.key="rmt.subsong"; option.value="0";
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,first,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 &&
          memcmp(selected,first,sizeof(first))!=0);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.value="1";
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_OUT_OF_RANGE && !decoder);
    io.close(io.user);
    option.key="rmt.start_line"; option.value="255";
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_OUT_OF_RANGE && !decoder);
    io.close(io.user);
    for (unsigned kind=0;kind<2u;++kind) {
        option.key=kind ? "rmt.subsong" : "rmt.start_line";
        option.value="256";
        CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_OUT_OF_RANGE && !decoder);
        io.close(io.user);
        option.value="1x";
        CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
        io.close(io.user);
    }
    /* An explicit line still reproduces the equivalent v1 audio. This
     * fixture is opened by line, not by the SONGS-count structural walk. */
    { static const uint8_t meta[]="RMX1\x9b" "SONGS 2\x9b" "DEFSONG 1\x9b" "TIME 0:00.001\x9b" "TIME 0:00.250\x9b" "\0\x60";
      size_t pos=6u+0x3bu, len=sizeof(meta)-1u; unsigned end=0x2000u+(unsigned)len-1u;
      data[13]=2; data[pos]=0; data[pos+1]=0x20; data[pos+2]=(uint8_t)end; data[pos+3]=(uint8_t)(end>>8); pos+=4;
      memcpy(data+pos,meta,len); pos+=len;
      data[pos]=0xe0; data[pos+1]=2; data[pos+2]=0xe1; data[pos+3]=2;
      data[pos+4]=(uint8_t)end; data[pos+5]=(uint8_t)(end>>8); pos+=6;
      option.key="rmt.start_line"; option.value="2";
      CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
      CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
      { char value[24]; size_t required;
        CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.declared_song_count",value,sizeof(value),&required)==MAKTABASAUTI_OK && !strcmp(value,"2"));
        CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.default_song",value,sizeof(value),&required)==MAKTABASAUTI_OK && !strcmp(value,"1"));
        CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.song.0.time",value,sizeof(value),&required)==MAKTABASAUTI_OK && !strcmp(value,"0:00.001"));
        CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.song.1.time",value,sizeof(value),&required)==MAKTABASAUTI_OK && !strcmp(value,"0:00.250"));
        CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.song.2.time",value,sizeof(value),&required)==MAKTABASAUTI_E_OUT_OF_RANGE); }
      CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(selected,replayed,sizeof(selected)));
      maktabasauti_decoder_close(decoder); decoder=NULL;
      option.value="0";
      CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
      CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(first,replayed,sizeof(first)));
      maktabasauti_decoder_close(decoder); decoder=NULL;
      { maktabasauti_option_t named[]={{"rmt.start_line","2"},{"rmt.subsong","1"},{"loop","off"}};
        maktabasauti_stream_info_t named_info={0}; params.options=named; params.option_count=3;
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        named_info.struct_size=sizeof(named_info);
        CHECK(maktabasauti_decoder_get_info(decoder,&named_info)==MAKTABASAUTI_OK && named_info.total_frames==12000);
        maktabasauti_decoder_close(decoder); decoder=NULL;
      }
      { maktabasauti_option_t both[]={{"rmt.start_line","2"},{"rmt.subsong","1"},{"rmt.loops","1"}};
        uint64_t cycle_frames;
        maktabasauti_stream_info_t info={0}; params.options=both; params.option_count=2;
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        info.struct_size=sizeof(info);
        CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==12000);
        CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(selected,replayed,sizeof(selected)));
        CHECK(maktabasauti_decoder_seek(decoder,11990,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==11990);
        CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==10);
        CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
        CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
        CHECK(maktabasauti_decoder_read(decoder,replayed,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(selected,replayed,sizeof(selected)));
        maktabasauti_decoder_close(decoder); decoder=NULL;
        params.option_count=3;
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames!=12000);
        cycle_frames=info.total_frames;
        maktabasauti_decoder_close(decoder); decoder=NULL; params.option_count=2;
        { size_t t=0;
          for (size_t i=0;i+13u<=pos;++i) if (!memcmp(data+i,"TIME 0:00.250",13u)) { t=i; break; }
          CHECK(t!=0); data[t+7]='9';
          CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
          CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
          CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==cycle_frames);
          maktabasauti_decoder_close(decoder); decoder=NULL; data[t+7]='0';
          data[t]='X'; /* A missing second TIME also uses cycle analysis. */
          CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
          CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
          CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==cycle_frames);
          maktabasauti_decoder_close(decoder); decoder=NULL; data[t]='T'; }
        both[1].value="0";
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==48);
        maktabasauti_decoder_close(decoder); decoder=NULL;
        both[1].value="2";
        CHECK(maktabasauti_io_from_memory(data,pos,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
        CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_OUT_OF_RANGE && !decoder);
        io.close(io.user); params.options=&option; params.option_count=1; }
    }
}

static void command7_option_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]; size_t size=fixture(data,false),got;
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t option={"rmt.command7","audctl"};
    int16_t modern[512],replayed[512],classic[512]; uint64_t actual;
    data[6+0x22]=0x7a; data[6+0x23]=0x80;
    data[6+0x25]=0x0a; data[6+0x26]=0;
    data[6+0x27]=0xd8;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,modern,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,replayed,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512 &&
          !memcmp(modern,replayed,sizeof(modern)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.value="classic";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,classic,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512 &&
          memcmp(modern,classic,sizeof(modern)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.value="audctl"; data[6+0x23]=0xfe;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    { int16_t output[1500],after_seek[200];
      CHECK(maktabasauti_decoder_read(decoder,output,1500,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1500);
      CHECK(maktabasauti_decoder_seek(decoder,1000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==1000);
      CHECK(maktabasauti_decoder_read(decoder,after_seek,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
            !memcmp(output+1000,after_seek,sizeof(after_seek))); }
    maktabasauti_decoder_close(decoder); decoder=NULL;
    option.value="invalid";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
}

static void linked_profile_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128]={0},*m=data+6;
    maktabasauti_io_t io; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t opts[]={{"rmt.linked_voice","hold"},{"rmt.linked_dac","preserve"},
                                  {"rmt.command7","audctl"},{"rmt.linked_filter","filter"}};
    int16_t held[14000],continued[14000],replayed[200],dac[512];
    size_t got; uint64_t actual;
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x51;
    memcpy(m,"RMT4",4); m[4]=64; m[5]=m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x14; m[11]=0x40;
    m[12]=0x16; m[13]=0x40; m[14]=0x4a; m[15]=0x40;
    { static const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40};
      static const uint8_t low[]={12,12,16,13,0,0,0x80,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      static const uint8_t high[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x06,0,0xff,0x06,0};
      static const uint8_t tracks[]={0xd8,3,0x3e,63,0xcc,7,0x3e,10,0x3d,0,0x3e,53};
      static const uint8_t sequence[]={0,1,255,255,0xfe,0,0x4a,0x40};
      memcpy(m+0x10,pointers,sizeof(pointers)); memcpy(m+0x18,low,sizeof(low));
      memcpy(m+0x2b,high,sizeof(high)); memcpy(m+0x3e,tracks,sizeof(tracks));
      memcpy(m+0x4a,sequence,sizeof(sequence)); }
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=4;
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,held,14000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==14000);
    CHECK(maktabasauti_decoder_seek(decoder,11000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==11000);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          !memcmp(held+11000,replayed,sizeof(replayed)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    opts[0].value="continue";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,continued,14000,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==14000 &&
          memcmp(held,continued,sizeof(held)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    m[0x26]=m[0x29]=0x7a; m[0x27]=m[0x2a]=0xff;
    opts[1].value="preserve";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,dac,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512);
    maktabasauti_decoder_close(decoder); decoder=NULL; opts[1].value="mute";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          memcmp(dac,replayed,sizeof(replayed)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    m[0x26]=m[0x29]=0x8a; m[0x27]=m[0x2a]=0;
    opts[0].value="hold"; opts[1].value="preserve"; opts[3].value="filter";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,dac,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512);
    maktabasauti_decoder_close(decoder); decoder=NULL; opts[3].value="linked";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,replayed,200,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==200 &&
          memcmp(dac,replayed,sizeof(replayed)));
    maktabasauti_decoder_close(decoder); decoder=NULL; opts[1].value="invalid";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
    opts[1].value="preserve"; opts[0].value="invalid";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
    opts[0].value="hold"; opts[3].value="invalid";
    CHECK(maktabasauti_io_from_memory(data,6u+0x52u,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
}

static void tags_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128];
    size_t size=fixture(data,false), needed;
    maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    maktabasauti_decoder_t *decoder=NULL;
    char text[16];
    data[size]=0x33; data[size+1]=0x40; data[size+2]=0x3c; data[size+3]=0x40;
    memcpy(data+size+4,"Song\0Bass\0",10); size+=14;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.io=io; params.registry=registry;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==5 && !strcmp(text,"Song"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"TITLE",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Song"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.0",text,2,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==5);
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.0",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Bass"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"INSTRUMENT.0",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Bass"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.1",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.-1",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    maktabasauti_decoder_close(decoder);
    data[size-10]=0xc4; data[size-9]=0x85; /* valid UTF-8 title */
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==5 && (unsigned char)text[0]==0xc4 && (unsigned char)text[1]==0x85);
    maktabasauti_decoder_close(decoder);
    data[size-10]=0xff; /* unknown legacy encoding must not escape as invalid UTF-8 */
    data[size-1]='x'; /* incomplete instrument name */
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"title",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
    CHECK(maktabasauti_decoder_get_tag(decoder,"instrument.0",text,sizeof(text),&needed)==MAKTABASAUTI_E_CORRUPT_DATA);
    maktabasauti_decoder_close(decoder);
    decoder=NULL;
    data[size-1]=0;
    maktabasauti_option_t option={"rmt.text_encoding","latin1"};
    params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_tag(decoder,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==7 && !memcmp(text,"\xc3\xbf\xc2\x85" "ng",7));
    maktabasauti_decoder_close(decoder);
}

static void tuning_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128];
    size_t size=fixture(data,false), got;
    char table[123];
    maktabasauti_option_t option={"rmt.tuning.pure",table};
    maktabasauti_open_params_t params={0};
    maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL;
    int16_t baseline[1024], custom[1024], repeat[1024];
    uint64_t actual;
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION; params.registry=registry;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,baseline,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1024);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    memset(table,'0',122); table[122]=0; table[2*24+1]='4';
    params.options=&option; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    table[2*24+1]='9';
    CHECK(maktabasauti_decoder_read(decoder,custom,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==1024 && memcmp(custom,baseline,sizeof(custom))!=0);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,repeat,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==1024 && memcmp(custom,repeat,sizeof(custom))==0);
    maktabasauti_decoder_close(decoder); decoder=NULL;
    table[0]='z';
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_E_INVALID_ARGUMENT && !decoder);
    io.close(io.user);
    option.key="rmt.tuning.dispatch"; option.value="0002043c080a0a2c";
    data[6+0x22]=data[6+0x25]=0x0c;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,custom,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK &&
          got==1024 && memcmp(custom,baseline,sizeof(custom))==0);
    maktabasauti_decoder_close(decoder);
}

static void tuned_subsong_test(const maktabasauti_registry_t *registry)
{
    uint8_t data[128], *m=data+6; char table[123];
    maktabasauti_option_t options[]={{"rmt.subsong","1"},{"rmt.tuning.pure",table}};
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io;
    maktabasauti_decoder_t *decoder=NULL; int16_t tuned[1024],again[256],baseline[1024];
    size_t got; uint64_t actual;
    fixture(data,false); data[4]=0x3a;
    m[0x27]=0xd8; m[0x22]=m[0x25]=0x0a; m[0x23]=m[0x26]=0;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x2b,0x40,
                                       0,255,255,255,0xfe,2,0x33,0x40};
      memcpy(m+0x2b,sequence,sizeof(sequence)); }
    memset(table,'0',122); table[122]=0; table[49]='4';
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=options; params.option_count=2;
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    table[49]='9'; /* option storage may be reused after opening */
    CHECK(maktabasauti_decoder_read(decoder,tuned,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(maktabasauti_decoder_seek(decoder,512,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==512);
    CHECK(maktabasauti_decoder_read(decoder,again,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256 &&
          !memcmp(tuned+512,again,sizeof(again)));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    params.option_count=1; /* same subsong with the default tuning */
    CHECK(maktabasauti_io_from_memory(data,6u+0x3bu,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,baseline,1024,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1024 &&
          memcmp(tuned,baseline,sizeof(tuned))!=0);
    maktabasauti_decoder_close(decoder);
}

static void seek_host_recovery(const maktabasauti_registry_t *registry,bool stereo)
{
    uint8_t data[512]; size_t size=fixture(data,stereo);
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.seek_limit_seconds","0"}};
    maktabasauti_decoder_t *decoder=NULL,*reference=NULL;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&reference)==MAKTABASAUTI_OK);
    int16_t first[64],actual_pcm[8192],expected[64]; size_t got,ref_got;
    unsigned channels=stereo ? 2u : 1u; uint64_t actual=77,position;
    CHECK(maktabasauti_decoder_read(decoder,first,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32);
    CHECK(maktabasauti_decoder_read(reference,expected,32,MAKTABASAUTI_FORMAT_S16,&ref_got)==MAKTABASAUTI_OK && ref_got==32);
    CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==32);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32);
    CHECK(maktabasauti_decoder_read(reference,expected,32,MAKTABASAUTI_FORMAT_S16,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    maktabasauti_decoder_close(reference);
    maktabasauti_result_t r;
    do { r=maktabasauti_decoder_read(decoder,actual_pcm,4096,MAKTABASAUTI_FORMAT_S16,&got); } while (r==MAKTABASAUTI_OK);
    CHECK(r==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK);
    actual=77;
    CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_APPROX,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    uint64_t after;
    CHECK(maktabasauti_decoder_tell(decoder,&after)==MAKTABASAUTI_OK && after==position);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(first,actual_pcm,got*channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder);

}

static void early_fault_reset(const maktabasauti_registry_t *registry,bool stereo,bool ntsc)
{
    uint8_t data[128]; size_t size=rmt_fault_fixture(data,stereo);
    maktabasauti_decoder_t *decoder=NULL; maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.fastplay","1"},
        {"loop","on"},{"rmt.clock",ntsc ? "ntsc" : "pal"}};
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.io=io; params.options=opts; params.option_count=4;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    int16_t pcm[64],sentinel[64]; memset(sentinel,0xa5,sizeof sentinel);
    for (unsigned repeat=0;repeat<3;++repeat) {
        memcpy(pcm,sentinel,sizeof pcm); size_t got=99; uint64_t position=99,actual=77;
        CHECK(maktabasauti_decoder_read(decoder,pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got==0 && !memcmp(pcm,sentinel,sizeof pcm));
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==0);
        CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && actual==77);
        CHECK(maktabasauti_decoder_read(decoder,pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got==0);
        CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    }
    maktabasauti_decoder_close(decoder);
}

static void loop_boundary_seek(const maktabasauti_registry_t *registry,bool stereo)
{
    uint8_t data[128]; size_t size=fixture(data,stereo),got;
    maktabasauti_decoder_t *decoder=NULL,*reference=NULL; maktabasauti_io_t io;
    maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"loop","off"},{"rmt.seek_limit_seconds","1"}};
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=3;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames>0 && info.total_frames<2000);
    uint64_t length=info.total_frames,actual; unsigned channels=stereo ? 2u : 1u;
    int16_t pcm[130],expected[16384],guard[130]; memset(guard,0xa5,sizeof guard); memcpy(pcm,guard,sizeof pcm);
    CHECK(maktabasauti_decoder_seek(decoder,length-1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,pcm,65,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1);
    CHECK(!memcmp(pcm+channels,guard+channels,sizeof pcm-channels*sizeof(int16_t)));
    CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    maktabasauti_decoder_close(decoder);
    opts[1].value="on";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&reference)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(reference,expected,8192,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==8192);
    CHECK(!memcmp(pcm,expected+(length-1u)*channels,channels*sizeof(int16_t)));
    maktabasauti_decoder_close(reference);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    const uint64_t targets[]={length-1,length,length+1,3u*length+7u,8000};
    for (size_t j=0;j<sizeof targets/sizeof targets[0];++j) {
        uint64_t position;
        CHECK(maktabasauti_decoder_seek(decoder,targets[j],j&1u ? MAKTABASAUTI_SEEK_APPROX : MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==targets[j]);
        CHECK(maktabasauti_decoder_read(decoder,pcm,65,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==65 && !memcmp(pcm,expected+targets[j]*channels,got*channels*sizeof(int16_t)));
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==targets[j]+65);
    }
    actual=77;
    CHECK(maktabasauti_decoder_seek(decoder,8001,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_decoder_read(decoder,pcm,65,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==65 && !memcmp(pcm,expected+8065u*channels,got*channels*sizeof(int16_t)));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,pcm,65,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==65 && !memcmp(pcm,expected,got*channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder);
}

static void extended_subsong_test(const maktabasauti_registry_t *registry,bool stereo,bool all_entries)
{
    uint8_t base[128],data[8192]; (void)fixture(base,stereo);
    size_t size=rmt_extended_sequence_fixture(data,base,stereo ? 8u : 4u,all_entries),got,needed;
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL; maktabasauti_io_t io;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"loop","on"},{"rmt.subsong",all_entries ? "255" : "1"}};
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=3;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    char tag[24];
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,all_entries ? "256" : "2"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"rmt.subsong.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"255"));
    int16_t expected[3200],actual[3200]; uint64_t position;
    CHECK(maktabasauti_decoder_read(decoder,expected,1600,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1600);
    CHECK(maktabasauti_decoder_seek(decoder,800,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==800);
    CHECK(maktabasauti_decoder_read(decoder,actual,800,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==800 && !memcmp(actual,expected+800*(stereo ? 2 : 1),got*(stereo ? 2 : 1)*sizeof(int16_t)));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,actual,1600,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==1600 && !memcmp(actual,expected,got*(stereo ? 2 : 1)*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder);
}

int main(int argc, char **argv)
{
#ifdef MKS_TEST_RMT_DEFAULT
    const maktabasauti_registry_t *registry=maktabasauti_default_registry();
    bool found=false;
    for (size_t i=0;i<maktabasauti_registry_codec_count(registry);++i) {
        maktabasauti_codec_info_t info={0};
        info.struct_size=sizeof(info);
        CHECK(maktabasauti_registry_codec_info(registry,i,&info)==MAKTABASAUTI_OK);
        if (!strcmp(info.name,"atari-rmt-experimental")) {
            CHECK(info.flags&MAKTABASAUTI_CODEC_CAN_DECODE);
            CHECK(!(info.flags&MAKTABASAUTI_CODEC_EXPERIMENTAL));
            CHECK(!strcmp(info.description,"Raster Music Tracker (RMT)"));
            found=true;
        }
    }
    CHECK(found);
#else
    maktabasauti_registry_t *registry=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)==MAKTABASAUTI_OK);
#endif
    for (unsigned st=0;st<2;++st) for (unsigned all=0;all<2;++all) extended_subsong_test(registry,st!=0,all!=0);
    seek_host_recovery(registry,false); seek_host_recovery(registry,true);
    for (unsigned st=0;st<2;++st) for (unsigned n=0;n<2;++n) early_fault_reset(registry,st!=0,n!=0);
    loop_boundary_seek(registry,false); loop_boundary_seek(registry,true);
    exercise(registry,false); exercise(registry,true);
    legacy_v0_test(registry,false); legacy_v0_test(registry,true);
    high_speed_test(registry);
    partial_discovery_test(registry);
    explicit_duration_test(registry);
    control_loop_option_test(registry);
    for (unsigned i=0;i<4;++i) pokey_init_test(registry,(i&1)!=0,(i&2)!=0);
    write_timing_test(registry,false); write_timing_test(registry,true);
    high_track(registry,false); high_track(registry,true);
    unaligned_jump(registry);
    jump_before_sequence(registry);
    short_stereo_jump(registry);
    long_sequence_jumps(registry);
    long_empty_patterns(registry);
    shared_tracks(registry);
    instrument_after_sequence(registry);
    shared_instruments(registry);
    late_error(registry);
    late_sequence_error(registry);
    options_test(registry);
    subsong_test(registry);
    silent_subsong_selection_test(registry);
    leading_silent_subsong_test(registry);
    silent_channel_association_test(registry,false); silent_channel_association_test(registry,true);
    command7_option_test(registry);
    linked_profile_test(registry);
    tags_test(registry);
    tuning_test(registry);
    tuned_subsong_test(registry);
    for (int i=1;i<argc;++i) real_module(registry,argv[i]);
#ifndef MKS_TEST_RMT_DEFAULT
    maktabasauti_registry_destroy(registry);
#endif
    puts("PASS: RMT adapter through MaktabaSauti host");
    return 0;
}
