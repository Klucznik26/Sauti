/* Explicit custom LZSS POKEY; bounded pull input and two transactional history
 * banks sized to the selected window, no change to preset decoder storage. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_lzss_custom.h"
#include "atari8_sapr.h"
#include <stddef.h>
#include <string.h>
enum { WINDOW=21,INPUT_LIMIT=8*1024*1024 };
typedef struct {
    Atari8LzssCustom decoder;Atari8Sapr render;
    uint8_t bytes[WINDOW];size_t used;
    uint64_t input_bytes,position;
    unsigned bank;bool started,input_eof,finished;
} Playback;
typedef struct {
    const maktabasauti_host_t *host;maktabasauti_reader_t *reader;
    Atari8LzssCustomProfile profile;size_t history_bytes;
    unsigned rate,scanlines,limit,expected;uint64_t seek_limit;
    bool legacy,ntsc,repeat,seekable;Playback play;
    maktabasauti_result_t terminal;const char *error;
    uint8_t histories[];
} Custom;
static const char *option(const maktabasauti_host_t *h,const char *name)
{return h->option?h->option(h->user,name):NULL;}
static bool number(const char *text,unsigned maximum,unsigned *out)
{
    unsigned value=0;if(!text||!*text)return false;
    while(*text){unsigned digit=(unsigned char)*text++-'0';if(digit>9||digit>maximum||value>(maximum-digit)/10)return false;value=value*10u+digit;}
    *out=value;return true;
}
static bool setting(const maktabasauti_host_t *h,const char *name,unsigned maximum,unsigned *out)
{const char *text=option(h,name);return !text||number(text,maximum,out);}
static bool word(const char *text,const char *value)
{
    while(*text&&*value){unsigned char c=(unsigned char)*text++;if(c>='A'&&c<='Z')c=(unsigned char)(c-'A'+'a');if(c!=(unsigned char)*value++)return false;}
    return !*text&&!*value;
}
static maktabasauti_result_t rewind_source(const Custom *s,uint64_t position)
{
    if(!s->seekable||position>INT64_MAX)return MAKTABASAUTI_E_NOT_SEEKABLE;
    int64_t n=s->host->seek(s->host->user,s->reader,(int64_t)position,0);
    return n==(int64_t)position?MAKTABASAUTI_OK:n<0&&n>=MAKTABASAUTI_E_FORMAT_CHANGED?(maktabasauti_result_t)n:MAKTABASAUTI_E_IO;
}
static maktabasauti_result_t fill(const Custom *s,Playback *p)
{
    size_t consumed=p->started?p->decoder.offset:0;
    if(consumed){memmove(p->bytes,p->bytes+consumed,p->used-consumed);p->used-=consumed;p->decoder.offset=0;}
    while(!p->input_eof&&p->used<WINDOW){
        uint8_t probe;bool limit=p->input_bytes==INPUT_LIMIT;size_t capacity=WINDOW-p->used;
        if(capacity>INPUT_LIMIT-p->input_bytes)capacity=(size_t)(INPUT_LIMIT-p->input_bytes);
        int64_t n=s->host->read(s->host->user,s->reader,limit?&probe:p->bytes+p->used,limit?1u:capacity);
        if(n==MAKTABASAUTI_E_WOULD_BLOCK)return MAKTABASAUTI_E_WOULD_BLOCK;
        if(n<0)return n>=MAKTABASAUTI_E_FORMAT_CHANGED?(maktabasauti_result_t)n:MAKTABASAUTI_E_IO;
        if((uint64_t)n>(limit?1u:capacity))return MAKTABASAUTI_E_IO;
        if(!n){p->input_eof=true;break;}
        p->input_bytes+=(uint64_t)n;
        if(limit)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        p->used+=(size_t)n;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t registers(Custom *s,Playback *p,uint8_t out[9])
{
    maktabasauti_result_t r=fill(s,p);if(r!=MAKTABASAUTI_OK)return r;
    if(!p->started){
        Atari8Lzss16Result opened=atari8_lzss_custom_open(&p->decoder,p->bytes,p->used,s->limit,&s->profile,s->legacy,
            s->histories+p->bank*s->history_bytes,s->history_bytes);
        if(opened!=ATARI8_LZSS16_OK)return MAKTABASAUTI_E_CORRUPT_DATA;
        if(s->expected&&atari8_lzss_custom_set_frames(&p->decoder,s->expected)!=ATARI8_LZSS16_OK)return MAKTABASAUTI_E_CORRUPT_DATA;
        p->started=true;r=fill(s,p);if(r!=MAKTABASAUTI_OK)return r;
    }
    p->decoder.data=p->bytes;p->decoder.size=p->used;
    switch(atari8_lzss_custom_next(&p->decoder,out)){
    case ATARI8_LZSS16_OK:return MAKTABASAUTI_OK;
    case ATARI8_LZSS16_EOF:return MAKTABASAUTI_EOF;
    case ATARI8_LZSS16_LIMIT:return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    default:return MAKTABASAUTI_E_CORRUPT_DATA;
    }
}
static maktabasauti_result_t initialize(const Custom *s,Playback *p,unsigned bank)
{
    memset(p,0,sizeof *p);p->bank=bank;
    return atari8_sapr_open_frames(&p->render,s->expected?s->expected:s->limit,s->scanlines*114u,s->ntsc,false,s->rate)==ATARI8_SAPR_OK?
        MAKTABASAUTI_OK:MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
}
static maktabasauti_result_t next_pcm(Custom *s,Playback *p,int16_t *value)
{
    if(p->finished)return MAKTABASAUTI_EOF;
    for(;;){
        int16_t pcm[2];Atari8SaprResult rr=atari8_sapr_next(&p->render,pcm);
        if(rr==ATARI8_SAPR_OK){*value=pcm[0];++p->position;return MAKTABASAUTI_OK;}
        if(rr!=ATARI8_SAPR_NEEDS_FRAME&&rr!=ATARI8_SAPR_EOF)return MAKTABASAUTI_E_CORRUPT_DATA;
        uint8_t values[9];maktabasauti_result_t r=registers(s,p,values);
        if(r==MAKTABASAUTI_EOF){p->finished=true;return r;}
        if(r!=MAKTABASAUTI_OK)return r;
        if(rr==ATARI8_SAPR_EOF||atari8_sapr_queue_frame(&p->render,values,9)!=ATARI8_SAPR_OK)return MAKTABASAUTI_E_CORRUPT_DATA;
    }
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{(void)self;(void)data;(void)size;(void)hint;return 0;}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,const maktabasauti_host_t *h,
    maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    (void)self;if(!state)return MAKTABASAUTI_E_INVALID_ARGUMENT;*state=NULL;
    if(!h||!h->alloc||!h->free||!h->read||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Custom c={0};c.host=h;c.reader=reader;c.rate=48000;c.limit=30000;
    unsigned offset,length,minimum,seek_seconds=600;
    const char *text=option(h,"lzss.profile"),*clock=option(h,"lzss.clock");
    if(text&&strcmp(text,"custom"))return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    if(!clock)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.ntsc=!strcmp(clock,"ntsc");if(!c.ntsc&&strcmp(clock,"pal"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!number(option(h,"lzss.offset_bits"),12,&offset)||!number(option(h,"lzss.length_bits"),16,&length)||
       !number(option(h,"lzss.min_match"),16,&minimum)||!atari8_lzss_custom_profile(&c.profile,offset,length,minimum))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.history_bytes=9u*c.profile.window;c.scanlines=c.ntsc?262:312;
    text=option(h,"lzss.version");c.legacy=text&&!strcmp(text,"legacy");
    if(text&&!c.legacy&&strcmp(text,"current"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(h,"sample_rate");if(!text)text=option(h,"lzss.sample_rate");
    if((text&&!number(text,192000,&c.rate))||c.rate<8000||
       !setting(h,"lzss.frame_limit",1000000,&c.limit)||!c.limit||
       !setting(h,"lzss.frames",c.limit,&c.expected)||(option(h,"lzss.frames")&&!c.expected)||
       !setting(h,"lzss.fastplay",32767,&c.scanlines)||!c.scanlines||
       !setting(h,"lzss.seek_limit_seconds",UINT32_MAX,&seek_seconds))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.seek_limit=(uint64_t)seek_seconds*c.rate;text=option(h,"loop");
    if(text){if(word(text,"on"))c.repeat=true;else if(!word(text,"off"))return MAKTABASAUTI_E_INVALID_ARGUMENT;}
    c.seekable=h->seek&&h->struct_size>=offsetof(maktabasauti_host_t,input_flags)+sizeof h->input_flags&&h->input_flags&&
        (h->input_flags(h->user,reader)&MAKTABASAUTI_INPUT_SEEKABLE);
    if(c.repeat&&!c.seekable)return MAKTABASAUTI_E_NOT_SEEKABLE;
    size_t banks=c.seekable?2u:1u;
    if(c.history_bytes>(SIZE_MAX-sizeof(Custom))/banks)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    Custom *s=h->alloc(h->user,sizeof *s+banks*c.history_bytes);if(!s)return MAKTABASAUTI_E_NO_MEMORY;*s=c;
    maktabasauti_result_t r=initialize(s,&s->play,0);uint8_t values[9];
    if(r==MAKTABASAUTI_OK)r=registers(s,&s->play,values);
    if(r==MAKTABASAUTI_OK&&atari8_sapr_queue_frame(&s->play.render,values,9)!=ATARI8_SAPR_OK)r=MAKTABASAUTI_E_CORRUPT_DATA;
    if(r!=MAKTABASAUTI_OK){h->free(h->user,s);return r==MAKTABASAUTI_EOF?MAKTABASAUTI_E_CORRUPT_DATA:r;}
    if(c.repeat&&c.expected&&!s->play.render.total_frames){h->free(h->user,s);return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;}
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;info->sample_rate=c.rate;info->channels=1;info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;
    info->native_format=MAKTABASAUTI_FORMAT_S16;info->bits_per_sample=16;info->total_frames=c.expected&&!c.repeat?s->play.render.total_frames:MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags=c.seekable?MAKTABASAUTI_STREAM_SEEKABLE:0;
    memcpy(info->codec_name,"lzss-pokey-custom-experimental",sizeof "lzss-pokey-custom-experimental");memcpy(info->container_name,"lzss-custom",sizeof "lzss-custom");
    *state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *out,size_t capacity,size_t *frames)
{
    Custom *s=state;if(frames)*frames=0;
    if(!s||!frames||(capacity&&!out)||capacity>SIZE_MAX/sizeof(int16_t))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!capacity)return MAKTABASAUTI_OK;
    if(s->terminal!=MAKTABASAUTI_OK)return s->terminal;
    unsigned restarts=0;
    while(*frames<capacity){maktabasauti_result_t r=next_pcm(s,&s->play,(int16_t *)out+*frames);
        if(r==MAKTABASAUTI_OK){++*frames;continue;}
        if(r==MAKTABASAUTI_EOF&&s->repeat){
            if(!s->play.render.position)r=MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            else if(restarts++==16u)return *frames?MAKTABASAUTI_OK:MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            else{uint64_t position=s->play.position;unsigned bank=s->play.bank;r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&s->play,bank);s->play.position=position;if(r==MAKTABASAUTI_OK)continue;}
        }
        if(r!=MAKTABASAUTI_E_WOULD_BLOCK){s->terminal=r;s->error=r==MAKTABASAUTI_EOF?NULL:"Custom LZSS POKEY playback failed";}
        return r==MAKTABASAUTI_EOF&&*frames?MAKTABASAUTI_OK:r;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    Custom *s=state;if(!s||!actual||(flags!=MAKTABASAUTI_SEEK_EXACT&&flags!=MAKTABASAUTI_SEEK_APPROX))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!s->seekable)return MAKTABASAUTI_E_NOT_SEEKABLE;
    if(frame>s->seek_limit)return MAKTABASAUTI_E_OUT_OF_RANGE;
    uint64_t restore=s->play.input_bytes,target=frame;Playback next;bool wrapped=false;
    maktabasauti_result_t r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&next,1u-s->play.bank);
    while(r==MAKTABASAUTI_OK&&next.position<target){int16_t pcm;r=next_pcm(s,&next,&pcm);
        if(r==MAKTABASAUTI_EOF){
            if(!s->repeat||!next.position||wrapped)r=MAKTABASAUTI_E_OUT_OF_RANGE;
            else{target=frame%next.position;wrapped=true;r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&next,1u-s->play.bank);}
        }
    }
    if(r!=MAKTABASAUTI_OK){if(rewind_source(s,restore)!=MAKTABASAUTI_OK){s->terminal=MAKTABASAUTI_E_IO;s->error="Custom LZSS seek could not restore input position";return s->terminal;}return r;}
    next.position=frame;s->play=next;if(s->play.started)s->play.decoder.data=s->play.bytes;s->terminal=MAKTABASAUTI_OK;s->error=NULL;*actual=frame;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{uint64_t actual;return seek_codec(state,0,MAKTABASAUTI_SEEK_EXACT,&actual);}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{return state?((const Custom *)state)->error:NULL;}
static void MAKTABASAUTI_CALL close_codec(void *state)
{Custom *s=state;if(s)s->host->free(s->host->user,s);}
const maktabasauti_codec_t maktabasauti_lzss_custom_desc={sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,
    "lzss-pokey-custom-experimental","Atari LZSS POKEY custom token profiles (streaming)","maktabasauti_lzss_pokey",
    MAKTABASAUTI_CODEC_FLAG_STREAMING|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
    0u,NULL,probe,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,{NULL},{NULL}};
