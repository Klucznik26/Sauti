/* Plain MD1/MD2 modules: the file, its sample bank and nothing else. The bank
 * is a second file on the Atari disk, so its path comes in mpt.samples. The
 * original driver starts in full frames, on PAL unless told otherwise. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_mpt_md1_stream.h"
#include "atari8_mpt_md2_stream.h"
#include "atari8_mpt_selection_tags.h"
#include "atari8_mpt_standard.h"
#include <string.h>
#define BANK_LIMIT (65536u+6u)
#define MODULE_LIMIT (128u*1024u)
#define FRAME_LINES 312u
typedef struct {
    const maktabasauti_host_t *host;
    Atari8MptMd1Stream *md1;
    Atari8MptMd2Stream *md2;
    uint64_t seek_limit,length,loop_calls,position;
    Atari8MptSelectionTags selection;
    const char *error;
    bool allocation_failed;
} SampleCodec;
static void *allocate(void *context,size_t size)
{
    SampleCodec *s=context;void *p=s->host->alloc(s->host->user,size);
    if(!p)s->allocation_failed=true;
    return p;
}
static void release(void *context,void *pointer)
{SampleCodec *s=context;s->host->free(s->host->user,pointer);}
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
/* The extension of a path or a bare "md1", compared without case. */
static bool extension(const char *name,const char *want)
{
    if(!name)return false;
    const char *dot=strrchr(name,'.');
    if(dot)name=dot+1;
    for(;*want;++name,++want)if(((unsigned char)*name|32u)!=((unsigned char)*want|32u))return false;
    return !*name;
}
static bool second_kind(const maktabasauti_codec_t *self){return !strcmp(self->name,"md2");}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{return extension(hint,self->name)&&atari8_mpt_plain_module(data,size)?95:0;}
static maktabasauti_result_t load_bank(const maktabasauti_host_t *host,const char *path,uint8_t **out,size_t *size)
{
    maktabasauti_io_t io;maktabasauti_result_t r=maktabasauti_io_from_file(path,NULL,&io);
    if(r!=MAKTABASAUTI_OK)return r;
    uint8_t *data=host->alloc(host->user,BANK_LIMIT+1u);size_t at=0;
    if(!data)r=MAKTABASAUTI_E_NO_MEMORY;
    while(r==MAKTABASAUTI_OK&&at<=BANK_LIMIT){
        int64_t n=io.read(io.user,data+at,BANK_LIMIT+1u-at);
        if(n<0)r=MAKTABASAUTI_E_IO;
        if(n<=0)break;
        at+=(size_t)n;
    }
    if(io.close)io.close(io.user);
    if(r==MAKTABASAUTI_OK&&at>BANK_LIMIT)r=MAKTABASAUTI_E_CORRUPT_DATA;
    if(r!=MAKTABASAUTI_OK){if(data)host->free(host->user,data);return r;}
    *out=data;*size=at;return MAKTABASAUTI_OK;
}
static Atari8MptResult open_stream(SampleCodec *s,const uint8_t *module,size_t module_size,
    const uint8_t *samples,size_t samples_size,Atari8MptVariant kind,Atari8MptVariant bank_kind,
    unsigned start,bool select_song,unsigned song,unsigned loops,Atari8MptEndPolicy end,unsigned rate,bool ntsc)
{
    Atari8Mpt parsed;Atari8MptBank bank;uint8_t resident[ATARI8_MPT_RESIDENT_SIZE];
    Atari8MptResult r=atari8_mpt_parse(module,module_size,kind,&parsed);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_bank_parse(samples,samples_size,bank_kind,&bank);
    if(r!=ATARI8_MPT_OK)return r;
    if(select_song){
        Atari8MptSongs songs;r=atari8_mpt_songs(&parsed,&songs);
        if(r!=ATARI8_MPT_OK)return r;
        if(song>=songs.count)return ATARI8_MPT_OUT_OF_RANGE;
        start=songs.positions[song];
    }
    s->selection=atari8_mpt_selection_tags(&parsed,start);
    /* A looped song is cut exactly where its last wanted pass ends; one more
     * PLAY keeps the sampler running up to that sample. A finite song ends
     * when its last call, which only silences the chip, is due. */
    uint64_t calls=UINT64_MAX;Atari8MptSongPass pass;
    if(atari8_mpt_song_pass(&parsed,start,end,loops?loops:1u,1000000u,&pass)==ATARI8_MPT_OK){
        s->loop_calls=pass.loop_calls;
        if(loops||!pass.loop_calls){
            bool cut=pass.loop_calls||pass.cut;
            s->length=(pass.calls-(cut||!pass.calls?0u:1u))*FRAME_LINES*114u*rate/(ntsc?1789773u:1773447u);
            if(cut)calls=pass.calls+1u;
        }
    }
    atari8_mpt_standard_resident(resident);
    if(kind==ATARI8_MPT_MD1){
        Atari8MptMd1StreamConfig c={0};Atari8MptMd1Allocator a={s,allocate,release};
        c.resident=resident;c.resident_size=sizeof resident;c.call_limit=calls;c.rate=rate;
        c.start_position=start;c.scanlines=FRAME_LINES;c.play_address=0x503;c.init_address=0xbcd;
        c.bass=(Atari8MptBassTable){resident+0x4c6,resident+0x505,256};
        c.bass_low_address=0x9c6;c.bass_high_address=0xa05;c.wrapper_address=0xd200;c.end_policy=end;
        c.ntsc=ntsc;c.dc_block=true;c.nonlinear=true;c.refresh=true;c.framed_startup=true;
        return atari8_mpt_md1_stream_open(&s->md1,&parsed,&bank,&c,&a);
    }
    Atari8MptMd2StreamConfig c={0};Atari8MptMd2Allocator a={s,allocate,release};
    c.resident=resident;c.resident_size=sizeof resident;c.call_limit=calls;c.rate=rate;
    c.start_position=start;c.scanlines=FRAME_LINES;c.play_address=0x503;c.wrapper_address=0xd200;
    c.end_policy=end;c.ntsc=ntsc;c.dc_block=true;c.nonlinear=true;c.refresh=true;c.framed_startup=true;
    return atari8_mpt_md2_stream_open(&s->md2,&parsed,&bank,&c,&a);
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    if(!state)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if(!self||!host||!host->alloc||!host->free||!host->map||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    bool md2=second_kind(self),ntsc=false,select_song=option(host,"mpt.subsong")!=NULL;
    unsigned rate=48000,start=0,song=0,seek_seconds=3600,loops=1;
    const char *text=option(host,"mpt.clock");
    if(text){ntsc=!strcmp(text,"ntsc");if(!ntsc&&strcmp(text,"pal"))return MAKTABASAUTI_E_INVALID_ARGUMENT;}
    text=option(host,"sample_rate");if(!text)text=option(host,"mpt.sample_rate");
    if((text&&!number(text,192000,&rate))||rate<8000||!setting(host,"mpt.start_position",127,&start)||
        !setting(host,"mpt.seek_limit_seconds",UINT32_MAX,&seek_seconds)||
        (select_song&&(option(host,"mpt.start_position")||!setting(host,"mpt.subsong",127,&song))))
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptEndPolicy end=ATARI8_MPT_END_TRACK0;text=option(host,"mpt.end");
    if(text&&!strcmp(text,"strict"))end=ATARI8_MPT_END_STRICT;
    else if(text&&strcmp(text,"track0"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"loop");
    if(text&&!strcmp(text,"on"))loops=0;
    else if(text&&strcmp(text,"off"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(option(host,"mpt.loops")&&(!loops||!setting(host,"mpt.loops",1000,&loops)||!loops))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const char *path=option(host,"mpt.samples"),*format=option(host,"mpt.sample_format");
    if(!path||!*path){
        if(host->log)host->log(host->user,MAKTABASAUTI_LOG_ERROR,"MD1/MD2 needs its sample bank (.d15 or .d8): set mpt.samples to its path");
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    Atari8MptVariant bank_kind=ATARI8_MPT_D8;
    if(!format)format=extension(path,"d15")?"d15":extension(path,"d8")||md2?"d8":"";
    if(!strcmp(format,"d15"))bank_kind=ATARI8_MPT_D15;
    else if(strcmp(format,"d8"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const uint8_t *data;size_t size,bank_size=0;uint8_t *bank=NULL,*copy;
    maktabasauti_result_t r=host->map(host->user,reader,&data,&size);
    if(r!=MAKTABASAUTI_OK)return r;
    if(size>MODULE_LIMIT)return MAKTABASAUTI_E_CORRUPT_DATA;
    r=load_bank(host,path,&bank,&bank_size);
    if(r!=MAKTABASAUTI_OK)return r;
    SampleCodec *s=host->alloc(host->user,sizeof *s);copy=host->alloc(host->user,size);
    if(!s||!copy)r=MAKTABASAUTI_E_NO_MEMORY;
    else{
        memset(s,0,sizeof *s);s->host=host;s->seek_limit=(uint64_t)seek_seconds*rate;
        s->length=MAKTABASAUTI_UNKNOWN_LENGTH;
        memcpy(copy,data,size);atari8_mpt_drop_outside_instruments(copy,size);
        Atari8MptResult mr=open_stream(s,copy,size,bank,bank_size,md2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,bank_kind,
            start,select_song,song,loops,end,rate,ntsc);
        r=s->allocation_failed?MAKTABASAUTI_E_NO_MEMORY:mapped(mr);
    }
    /* The stream keeps its own relocated copies. */
    if(copy)host->free(host->user,copy);
    host->free(host->user,bank);
    if(r!=MAKTABASAUTI_OK){if(s)host->free(host->user,s);return r;}
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;info->sample_rate=rate;info->channels=1;
    info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;info->native_format=MAKTABASAUTI_FORMAT_S16;info->bits_per_sample=16;
    info->total_frames=s->length;info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,self->name,4);memcpy(info->container_name,self->name,4);
    *state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *output,size_t capacity,size_t *frames)
{
    SampleCodec *s=state;int16_t *out=output;if(frames)*frames=0;
    if(!s||!frames||(capacity&&!out)||capacity>SIZE_MAX/sizeof *out)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!capacity)return MAKTABASAUTI_OK;
    while(*frames<capacity){
        int16_t pcm[256][2];size_t n,chunk=capacity-*frames;if(chunk>256)chunk=256;
        if(s->length!=MAKTABASAUTI_UNKNOWN_LENGTH&&chunk>s->length-s->position)chunk=(size_t)(s->length-s->position);
        if(!chunk)return *frames?MAKTABASAUTI_OK:MAKTABASAUTI_EOF;
        Atari8MptResult r=s->md1?atari8_mpt_md1_stream_read(s->md1,pcm,chunk,&n):atari8_mpt_md2_stream_read(s->md2,pcm,chunk,&n);
        for(size_t i=0;i<n;++i)out[*frames+i]=pcm[i][0];
        *frames+=n;s->position+=n;
        if(r!=ATARI8_MPT_OK){
            s->error=r==ATARI8_MPT_EOF?NULL:"MD1/MD2 playback failed (check the module and its sample bank)";
            return r==ATARI8_MPT_EOF&&*frames?MAKTABASAUTI_OK:mapped(r);
        }
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    SampleCodec *s=state;
    if(!s||!actual||(flags!=MAKTABASAUTI_SEEK_EXACT&&flags!=MAKTABASAUTI_SEEK_APPROX))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(frame>s->seek_limit||(s->length!=MAKTABASAUTI_UNKNOWN_LENGTH&&frame>s->length))return MAKTABASAUTI_E_OUT_OF_RANGE;
    Atari8MptResult r=s->md1?atari8_mpt_md1_stream_seek(s->md1,frame):atari8_mpt_md2_stream_seek(s->md2,frame);
    if(r==ATARI8_MPT_OK){*actual=s->position=frame;s->error=NULL;}
    return mapped(r);
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{
    SampleCodec *s=state;if(!s)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptResult r=s->md1?atari8_mpt_md1_stream_reset(s->md1):atari8_mpt_md2_stream_reset(s->md2);
    if(r==ATARI8_MPT_OK){s->position=0;s->error=NULL;}
    return mapped(r);
}
static maktabasauti_result_t MAKTABASAUTI_CALL tag_codec(const void *state,const char *key,char *buffer,size_t cap,size_t *needed)
{
    const SampleCodec *s=state;if(!s||!key)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(strcmp(key,"mpt.loop.calls"))return atari8_mpt_selection_tag(&s->selection,key,buffer,cap,needed);
    char text[21];size_t at=sizeof text;uint64_t value=s->loop_calls;
    text[--at]=0;
    do{text[--at]=(char)('0'+value%10);value/=10;}while(value);
    size_t size=sizeof text-at;
    if(needed)*needed=size;
    if(!buffer||cap<size)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,text+at,size);return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{return state?((const SampleCodec *)state)->error:NULL;}
static void MAKTABASAUTI_CALL close_codec(void *state)
{
    SampleCodec *s=state;if(!s)return;
    const maktabasauti_host_t *h=s->host;
    atari8_mpt_md1_stream_close(s->md1);atari8_mpt_md2_stream_close(s->md2);h->free(h->user,s);
}
#define SAMPLE_CODEC(symbol,name,text) const maktabasauti_codec_t symbol={ \
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,name,text,"maktabasauti_mpt", \
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL, \
    0u,NULL,probe,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}}
SAMPLE_CODEC(maktabasauti_md1_plain_desc,"md1","Atari Music ProTracker with samples (MD1, needs a .d15 or .d8 bank)");
SAMPLE_CODEC(maktabasauti_md2_plain_desc,"md2","Atari Music ProTracker with samples (MD2, needs a .d8 bank)");
