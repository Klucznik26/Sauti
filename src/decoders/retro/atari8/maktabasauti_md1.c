#include "atari8_mpt_selection_tags.h"
/* Explicit-resource native MD1 adapter using the existing registry ABI. */
#include "maktabasauti/maktabasauti_md1.h"
#include "atari8_mpt_md1_stream.h"
#include "atari8_mpt_md1_resident.h"
#include <stddef.h>
#include <string.h>
typedef struct {
    const maktabasauti_host_t *host;
    Atari8MptMd1Stream *stream;
    uint64_t seek_limit;
    Atari8MptSelectionTags selection;
    const char *error;
    bool allocation_failed;
} Md1Codec;
static bool valid_resources(const maktabasauti_md1_resources_t *r)
{
    return r&&r->struct_size>=offsetof(maktabasauti_md1_resources_t,bank_format)+sizeof r->bank_format&&
        r->resident&&r->resident_size==ATARI8_MPT_MD1_RESIDENT_SIZE&&r->bank&&r->bank_size>=32u&&
        ((r->low_ram&&r->low_ram_size==236u)||(!r->low_ram&&!r->low_ram_size))&&
        r->play_address>=0x203u&&
        ((r->wrapper_address>=0x200u&&(uint32_t)r->wrapper_address+15u<=r->play_address-3u)||
         (r->wrapper_address==0xd200u&&!r->first_play_delay))&&
        r->scanlines&&r->scanlines<=65535u&&(r->bank_format==8u||r->bank_format==15u);
}
static void *allocate(void *context,size_t size)
{
    Md1Codec *s=context;void *p=s->host->alloc(s->host->user,size);
    if(!p)s->allocation_failed=true;
    return p;
}
static void release(void *context,void *pointer)
{Md1Codec *s=context;s->host->free(s->host->user,pointer);}
static const char *option(const maktabasauti_host_t *h,const char *key)
{return h->option?h->option(h->user,key):NULL;}
static bool number(const char *text,unsigned max,unsigned *out)
{
    unsigned n=0;if(!text||!*text)return false;
    while(*text){unsigned digit=(unsigned char)*text++-'0';
        if(digit>9||digit>max||n>(max-digit)/10)return false;
        n=n*10+digit;}
    *out=n;return true;
}
static bool setting(const maktabasauti_host_t *h,const char *key,unsigned max,unsigned *value)
{const char *s=option(h,key);return !s||number(s,max,value);}
static maktabasauti_result_t mapped(Atari8MptResult r)
{
    switch(r){
    case ATARI8_MPT_OK:return MAKTABASAUTI_OK;
    case ATARI8_MPT_EOF:return MAKTABASAUTI_EOF;
    case ATARI8_MPT_BAD_FORMAT:return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_MPT_OUT_OF_RANGE:return MAKTABASAUTI_E_OUT_OF_RANGE;
    case ATARI8_MPT_NEEDS_SAMPLES:case ATARI8_MPT_UNSUPPORTED:case ATARI8_MPT_LIMIT:
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    return MAKTABASAUTI_E_INTERNAL;
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{(void)self;(void)data;(void)size;(void)hint;return 0;}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    if(!state)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if(!self||!valid_resources(self->user_data)||!host||!host->alloc||!host->free||!host->map||!info)
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const maktabasauti_md1_resources_t *resources=self->user_data;
    const char *startup=option(host,"mpt.startup");
    bool framed=startup&&!strcmp(startup,"framed");
    if(startup&&!framed&&strcmp(startup,"legacy"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(framed?(resources->wrapper_address!=0xd200u||resources->first_play_delay):
        ((uint32_t)resources->wrapper_address+15u>resources->play_address-3u))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const char *clock=option(host,"mpt.clock");if(!clock)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    bool ntsc=!strcmp(clock,"ntsc");if(!ntsc&&strcmp(clock,"pal"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned rate=48000,start=0,limit=30000,seek_seconds=600;
    const char *text=option(host,"sample_rate");if(!text)text=option(host,"mpt.sample_rate");
    if((text&&!number(text,192000,&rate))||rate<8000||
       !setting(host,"mpt.start_position",127,&start)||
       !setting(host,"mpt.call_limit",1000000,&limit)||!limit||
       !setting(host,"mpt.seek_limit_seconds",UINT32_MAX,&seek_seconds))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned song=0;
    bool select_song=option(host,"mpt.subsong")!=NULL;
    if(select_song && (option(host,"mpt.start_position") ||
        !setting(host,"mpt.subsong",127,&song)))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptEndPolicy end=ATARI8_MPT_END_STRICT;text=option(host,"mpt.end");
    if(text){if(!strcmp(text,"track0"))end=ATARI8_MPT_END_TRACK0;
        else if(strcmp(text,"strict"))return MAKTABASAUTI_E_INVALID_ARGUMENT;}
    text=option(host,"loop");if(text&&strcmp(text,"off"))return !strcmp(text,"on")?
        MAKTABASAUTI_E_UNSUPPORTED_FEATURE:MAKTABASAUTI_E_INVALID_ARGUMENT;
    const uint8_t *data;size_t size;maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if(result!=MAKTABASAUTI_OK)return result;
    Atari8Mpt module;Atari8MptBank bank;Atari8MptResult r=atari8_mpt_parse(data,size,ATARI8_MPT_MD1,&module);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_bank_parse(resources->bank,resources->bank_size,resources->bank_format==8u?ATARI8_MPT_D8:ATARI8_MPT_D15,&bank);
    if(r!=ATARI8_MPT_OK)return mapped(r);
    if(select_song){
        Atari8MptSongs songs;
        r=atari8_mpt_songs(&module,&songs);
        if(r!=ATARI8_MPT_OK)return mapped(r);
        if(song>=songs.count)return MAKTABASAUTI_E_OUT_OF_RANGE;
        start=songs.positions[song];
    }
    Md1Codec *s=host->alloc(host->user,sizeof *s);if(!s)return MAKTABASAUTI_E_NO_MEMORY;
    memset(s,0,sizeof *s);s->host=host;s->seek_limit=(uint64_t)seek_seconds*rate;
    s->selection=atari8_mpt_selection_tags(&module,start);
    Atari8MptMd1StreamConfig c={0};c.resident=resources->resident;c.resident_size=resources->resident_size;
    c.initial_low_ram=resources->low_ram;c.call_limit=limit;c.first_play_delay=resources->first_play_delay;
    c.rate=rate;c.start_position=start;c.scanlines=resources->scanlines;c.play_address=resources->play_address;
    c.init_address=(uint16_t)(c.play_address+0x6cau);
    c.bass=(Atari8MptBassTable){resources->resident+0x4c6,resources->resident+0x505,256};
    c.bass_low_address=(uint16_t)(c.play_address+0x4c3u);c.bass_high_address=(uint16_t)(c.play_address+0x502u);
    c.wrapper_address=resources->wrapper_address;c.end_policy=end;c.ntsc=ntsc;c.dc_block=true;c.nonlinear=true;c.refresh=true;c.framed_startup=framed;
    Atari8MptMd1Allocator a={s,allocate,release};r=atari8_mpt_md1_stream_open(&s->stream,&module,&bank,&c,&a);
    if(r!=ATARI8_MPT_OK){result=s->allocation_failed?MAKTABASAUTI_E_NO_MEMORY:mapped(r);host->free(host->user,s);return result;}
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;info->sample_rate=rate;info->channels=1;
    info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;info->native_format=MAKTABASAUTI_FORMAT_S16;info->bits_per_sample=16;
    info->total_frames=MAKTABASAUTI_UNKNOWN_LENGTH;info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"md1-experimental",sizeof "md1-experimental");memcpy(info->container_name,"md1",4);
    *state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *output,size_t capacity,size_t *frames)
{
    Md1Codec *s=state;int16_t *out=output;if(frames)*frames=0;
    if(!s||!frames||(capacity&&!out)||capacity>SIZE_MAX/sizeof *out)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!capacity)return MAKTABASAUTI_OK;
    while(*frames<capacity){
        int16_t pcm[256][2];size_t n,chunk=capacity-*frames;if(chunk>256)chunk=256;
        Atari8MptResult r=atari8_mpt_md1_stream_read(s->stream,pcm,chunk,&n);
        for(size_t i=0;i<n;++i)out[*frames+i]=pcm[i][0];
        *frames+=n;
        if(r!=ATARI8_MPT_OK){s->error=r==ATARI8_MPT_EOF?NULL:r==ATARI8_MPT_LIMIT?
            "MD1 PLAY call limit reached":"MD1 playback failed (check module, bank and resident profile)";
            return r==ATARI8_MPT_EOF&&*frames?MAKTABASAUTI_OK:mapped(r);}
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    Md1Codec *s=state;if(!s||!actual||(flags!=MAKTABASAUTI_SEEK_EXACT&&flags!=MAKTABASAUTI_SEEK_APPROX))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(frame>s->seek_limit)return MAKTABASAUTI_E_OUT_OF_RANGE;
    Atari8MptResult r=atari8_mpt_md1_stream_seek(s->stream,frame);
    if(r==ATARI8_MPT_OK){*actual=frame;s->error=NULL;}return mapped(r);
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{Md1Codec *s=state;if(!s)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptResult r=atari8_mpt_md1_stream_reset(s->stream);if(r==ATARI8_MPT_OK)s->error=NULL;return mapped(r);}
static maktabasauti_result_t MAKTABASAUTI_CALL tag_codec(const void *state,const char *key,
    char *buffer,size_t cap,size_t *needed)
{
    const Md1Codec *s=state;
    if(!s)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    return atari8_mpt_selection_tag(&s->selection,key,buffer,cap,needed);
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{return state?((const Md1Codec *)state)->error:NULL;}
static void MAKTABASAUTI_CALL close_codec(void *state)
{Md1Codec *s=state;if(s){const maktabasauti_host_t *h=s->host;atari8_mpt_md1_stream_close(s->stream);h->free(h->user,s);}}
maktabasauti_result_t MAKTABASAUTI_CALL maktabasauti_md1_codec_init(maktabasauti_codec_t *out,const maktabasauti_md1_resources_t *resources)
{
    if(!out||!valid_resources(resources))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const maktabasauti_codec_t descriptor={sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,
        "md1-experimental","Atari MD1 (explicit MPT 2.4 resident/D8/D15, experimental)","maktabasauti_md1",
        MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
        0u,resources,probe,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}};
    *out=descriptor;return MAKTABASAUTI_OK;
}
