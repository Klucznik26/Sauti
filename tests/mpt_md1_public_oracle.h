#ifndef MPT_MD1_PUBLIC_ORACLE_H
#define MPT_MD1_PUBLIC_ORACLE_H
/* Test-only bridge: send the independent original CPU's checks through the
 * public registry/decoder API. It never supplies PCM to the reference CPU. */
#include "maktabasauti/maktabasauti_md1.h"
typedef struct {
    maktabasauti_md1_resources_t resources;
    maktabasauti_codec_t codec;
    maktabasauti_registry_t *registry;
    maktabasauti_decoder_t *decoder;
} Md1PublicOracle;
static Atari8MptResult public_open(Md1PublicOracle **out,const Atari8Mpt *module,const Atari8MptBank *bank,
    const Atari8MptMd1StreamConfig *c,const Atari8MptMd1Allocator *allocator)
{
    CHECK(!allocator&&c->refresh&&c->nonlinear&&c->dc_block);
    Md1PublicOracle *s=calloc(1,sizeof *s);CHECK(s);
    s->resources=(maktabasauti_md1_resources_t){sizeof s->resources,c->resident,c->resident_size,
        bank->samples[0].data,0,c->initial_low_ram,c->initial_low_ram?236u:0u,c->play_address,c->wrapper_address,c->scanlines,c->first_play_delay,bank->variant==ATARI8_MPT_D8?8u:15u};
    /* The complete bank view begins at the 32-byte header; the parser keeps
     * sample spans and trailing bytes, not a second file-image pointer. */
    const uint8_t *first=NULL;size_t bytes=0;
    for(unsigned i=0;i<16;++i)if(bank->samples[i].data){
        const uint8_t *p=bank->samples[i].data;if(!first||p<first)first=p;
    }
    CHECK(first);s->resources.bank=first-32u;
    for(unsigned i=0;i<16;++i)if(bank->samples[i].data){size_t end=(size_t)(bank->samples[i].data-s->resources.bank)+bank->samples[i].size;if(end>bytes)bytes=end;}
    s->resources.bank_size=bytes+bank->trailing_bytes;
    CHECK(maktabasauti_md1_codec_init(&s->codec,&s->resources)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_create(NULL,&s->registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(s->registry,&s->codec)==MAKTABASAUTI_OK);
    char rate[16],start[16],limit[32];snprintf(rate,sizeof rate,"%u",c->rate);snprintf(start,sizeof start,"%u",c->start_position);snprintf(limit,sizeof limit,"%llu",(unsigned long long)c->call_limit);
    /* The oracle verifies its complete admitted window, including tail seek.
     * Keep the public default for small cases and explicitly budget long ones. */
    uint64_t period=(uint64_t)c->scanlines*114u,clock=c->ntsc?1789773u:1773447u;
    CHECK(period&&c->call_limit<=(UINT64_MAX-c->first_play_delay)/period);
    uint64_t cycles=c->first_play_delay+c->call_limit*period;
    uint64_t seek_seconds=cycles/clock+(cycles%clock!=0)+1u;
    if(seek_seconds<600u)seek_seconds=600u;
    CHECK(seek_seconds<=UINT32_MAX);
    char seek[32];snprintf(seek,sizeof seek,"%llu",(unsigned long long)seek_seconds);
    if(seek_seconds>600u)printf("MD1 public seek budget=%llu seconds\n",(unsigned long long)seek_seconds);
    const char *song=getenv("MD1_ORACLE_SUBSONG");
    if(song){
        char *end;unsigned long index=strtoul(song,&end,10);
        Atari8MptSongs songs;
        CHECK(*song && !*end && atari8_mpt_songs(module,&songs)==ATARI8_MPT_OK &&
              index<songs.count && songs.positions[index]==c->start_position);
        snprintf(start,sizeof start,"%lu",index);
    }
    const maktabasauti_option_t options[]={{"mpt.clock",c->ntsc?"ntsc":"pal"},{"sample_rate",rate},{song?"mpt.subsong":"mpt.start_position",start},
        {"mpt.call_limit",limit},{"mpt.end",c->end_policy==ATARI8_MPT_END_TRACK0?"track0":"strict"},
        {"mpt.seek_limit_seconds",seek}};
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=s->registry;p.codec="md1-experimental";p.options=options;p.option_count=sizeof options/sizeof options[0];
    CHECK(maktabasauti_io_from_memory(module->data,module->size,NULL,&p.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&p,&s->decoder)==MAKTABASAUTI_OK);*out=s;return ATARI8_MPT_OK;
}
static void public_close(Md1PublicOracle *s)
{maktabasauti_decoder_close(s->decoder);maktabasauti_registry_destroy(s->registry);free(s);}
static uint64_t public_tell(const Md1PublicOracle *s)
{uint64_t frame;CHECK(maktabasauti_decoder_tell(s->decoder,&frame)==MAKTABASAUTI_OK);return frame;}
static Atari8MptResult public_reset(Md1PublicOracle *s)
{CHECK(maktabasauti_decoder_reset(s->decoder)==MAKTABASAUTI_OK);return ATARI8_MPT_OK;}
static Atari8MptResult public_seek(Md1PublicOracle *s,uint64_t target)
{uint64_t actual=UINT64_MAX;maktabasauti_result_t r=maktabasauti_decoder_seek(s->decoder,target,MAKTABASAUTI_SEEK_EXACT,&actual);
 if(r==MAKTABASAUTI_E_OUT_OF_RANGE){CHECK(actual==UINT64_MAX);return ATARI8_MPT_OUT_OF_RANGE;}
 CHECK(r==MAKTABASAUTI_OK&&actual==target);return ATARI8_MPT_OK;}
static Atari8MptResult public_read(Md1PublicOracle *s,int16_t (*pcm)[2],size_t capacity,size_t *n)
{
    int16_t mono[4096];CHECK(capacity<=4096);maktabasauti_result_t r=maktabasauti_decoder_read(s->decoder,mono,capacity,MAKTABASAUTI_FORMAT_S16,n);
    for(size_t i=0;i<*n;++i){pcm[i][0]=mono[i];pcm[i][1]=0;}
    if(r==MAKTABASAUTI_EOF)return ATARI8_MPT_EOF;
    if(r==MAKTABASAUTI_E_UNSUPPORTED_FEATURE){
        const char *error=maktabasauti_decoder_last_error(s->decoder);CHECK(error&&strstr(error,"limit"));return ATARI8_MPT_LIMIT;}
    CHECK(r==MAKTABASAUTI_OK);
    if(*n<capacity){size_t more=99;int16_t sample;CHECK(maktabasauti_decoder_read(s->decoder,&sample,1,MAKTABASAUTI_FORMAT_S16,&more)==MAKTABASAUTI_EOF&&!more);return ATARI8_MPT_EOF;}
    return ATARI8_MPT_OK;
}
#define Atari8MptMd1Stream Md1PublicOracle
#define atari8_mpt_md1_stream_open public_open
#define atari8_mpt_md1_stream_close public_close
#define atari8_mpt_md1_stream_tell public_tell
#define atari8_mpt_md1_stream_reset public_reset
#define atari8_mpt_md1_stream_seek public_seek
#define atari8_mpt_md1_stream_read public_read
#endif
