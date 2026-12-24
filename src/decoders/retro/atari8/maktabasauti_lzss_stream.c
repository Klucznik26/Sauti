/* Pull-based LZSS POKEY; bounded input window, no full input mapping. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_lzss_pull.h"
#include "atari8_sapr.h"
#include <stddef.h>
#include <string.h>
typedef struct {Atari8LzssPull compressed;Atari8Sapr render;uint64_t position;bool finished;} Playback;
typedef struct {
    const maktabasauti_host_t *host;maktabasauti_reader_t *reader;
    unsigned bits,rate,scanlines,limit,expected;uint64_t seek_limit;
    bool legacy,ntsc,repeat,seekable;Playback play;
    maktabasauti_result_t terminal;const char *error;
} Stream;
static const char *option(const maktabasauti_host_t *h,const char *key)
{return h->option?h->option(h->user,key):NULL;}
static bool number(const char *text,unsigned max,unsigned *out)
{unsigned n=0;if(!text||!*text)return false;while(*text){unsigned digit=(unsigned char)*text++-'0';if(digit>9||digit>max||n>(max-digit)/10)return false;n=n*10+digit;}*out=n;return true;}
static bool setting(const maktabasauti_host_t *h,const char *key,unsigned max,unsigned *value)
{const char *s=option(h,key);return !s||number(s,max,value);}
static bool word(const char *text,const char *expected)
{while(*text&&*expected){unsigned char c=(unsigned char)*text++;if(c>='A'&&c<='Z')c=(unsigned char)(c-'A'+'a');if(c!=(unsigned char)*expected++)return false;}return !*text&&!*expected;}
typedef struct {const Stream *stream;maktabasauti_result_t error;} Source;
static int64_t read_source(void *context,uint8_t *data,size_t capacity)
{
    Source *source=context;const Stream *s=source->stream;int64_t n=s->host->read(s->host->user,s->reader,data,capacity);
    if(n==MAKTABASAUTI_E_WOULD_BLOCK)return -1;
    if(n<0){source->error=n>=MAKTABASAUTI_E_FORMAT_CHANGED?(maktabasauti_result_t)n:MAKTABASAUTI_E_IO;return -2;}
    return n;
}
static maktabasauti_result_t registers(const Stream *s,Playback *p,uint8_t values[9])
{
    Source source={s,MAKTABASAUTI_E_IO};Atari8LzssPullResult r=atari8_lzss_pull_next(&p->compressed,read_source,&source,values);
    switch(r){case ATARI8_LZSS_PULL_OK:return MAKTABASAUTI_OK;case ATARI8_LZSS_PULL_EOF:return MAKTABASAUTI_EOF;
    case ATARI8_LZSS_PULL_WOULD_BLOCK:return MAKTABASAUTI_E_WOULD_BLOCK;case ATARI8_LZSS_PULL_IO:return source.error;
    case ATARI8_LZSS_PULL_LIMIT:return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;default:return MAKTABASAUTI_E_CORRUPT_DATA;}
}
static maktabasauti_result_t initialize(const Stream *s,Playback *p)
{
    memset(p,0,sizeof *p);
    if(atari8_lzss_pull_open(&p->compressed,s->limit,8u*1024u*1024u,s->bits,s->legacy,s->expected)!=ATARI8_LZSS_PULL_OK)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(atari8_sapr_open_frames(&p->render,s->expected?s->expected:s->limit,s->scanlines*114u,s->ntsc,false,s->rate)!=ATARI8_SAPR_OK)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t next_pcm(const Stream *s,Playback *p,int16_t *value)
{
    if(p->finished)return MAKTABASAUTI_EOF;
    for(;;){
        int16_t pcm[2];Atari8SaprResult rr=atari8_sapr_next(&p->render,pcm);
        if(rr==ATARI8_SAPR_OK){*value=pcm[0];++p->position;return MAKTABASAUTI_OK;}
        if(rr!=ATARI8_SAPR_NEEDS_FRAME&&rr!=ATARI8_SAPR_EOF)return MAKTABASAUTI_E_CORRUPT_DATA;
        uint8_t values[9];maktabasauti_result_t r=registers(s,p,values);
        if(r==MAKTABASAUTI_EOF){p->finished=true;return MAKTABASAUTI_EOF;}
        if(r!=MAKTABASAUTI_OK)return r;
        if(rr==ATARI8_SAPR_EOF||atari8_sapr_queue_frame(&p->render,values,9)!=ATARI8_SAPR_OK)return MAKTABASAUTI_E_CORRUPT_DATA;
    }
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{(void)self;(void)data;(void)size;(void)hint;return 0;}
static maktabasauti_result_t rewind_source(const Stream *s,uint64_t position)
{
    if(!s->seekable||position>INT64_MAX)return MAKTABASAUTI_E_NOT_SEEKABLE;
    int64_t n=s->host->seek(s->host->user,s->reader,(int64_t)position,0);
    return n==(int64_t)position?MAKTABASAUTI_OK:n<0&&n>=MAKTABASAUTI_E_FORMAT_CHANGED?(maktabasauti_result_t)n:MAKTABASAUTI_E_IO;
}
/* The stream has no signature. The players that come with the compressor name
 * their input .lz8, .lz12 and .lz16, and that is the only trace of a profile. */
static bool plain(const maktabasauti_codec_t *self){return self->name[0]=='l'&&self->name[1]=='z'&&self->name[2]!='s';}
typedef struct {const uint8_t *data;size_t size;} Prefix;
static int64_t read_prefix(void *context,uint8_t *data,size_t capacity)
{
    Prefix *p=context;size_t n=p->size<capacity?p->size:capacity;
    memcpy(data,p->data,n);p->data+=n;p->size-=n;return (int64_t)n;
}
static int32_t MAKTABASAUTI_CALL probe_plain(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{
    const char *dot=hint?strrchr(hint,'.'):NULL;
    if(!hint||!data||!word(dot?dot+1:hint,self->name))return 0;
    /* A long file is cut anywhere, so only the frames well inside are judged. */
    unsigned bits=self->name[2]=='8'?8u:self->name[3]=='2'?12u:16u;
    for(unsigned legacy=0;legacy<2;++legacy){
        Prefix prefix={data,size};Atari8LzssPull pull;uint8_t values[9];Atari8LzssPullResult r=ATARI8_LZSS_PULL_BAD_FORMAT;
        if(atari8_lzss_pull_open(&pull,1000000u,8u*1024u*1024u,bits,legacy!=0,0)==ATARI8_LZSS_PULL_OK)
            do r=atari8_lzss_pull_next(&pull,read_prefix,&prefix,values);while(r==ATARI8_LZSS_PULL_OK);
        if(r==ATARI8_LZSS_PULL_EOF||(r==ATARI8_LZSS_PULL_BAD_FORMAT&&size>=16384u&&!prefix.size))return 80;
    }
    return 0;
}
/* Counts the frames of a plain file. Read in the wrong format, a real file
 * fails within a frame or two, which tells the two formats apart. */
static maktabasauti_result_t measure(Stream *s,bool known)
{
    maktabasauti_result_t r=MAKTABASAUTI_E_CORRUPT_DATA;
    for(unsigned attempt=0;attempt<(known?1u:2u);++attempt){
        unsigned frames=0;uint8_t values[9];
        if(!known)s->legacy=attempt!=0;
        s->expected=0;
        r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&s->play);
        while(r==MAKTABASAUTI_OK){r=registers(s,&s->play,values);if(r==MAKTABASAUTI_OK)++frames;}
        if(r==MAKTABASAUTI_EOF&&frames){s->expected=frames;return rewind_source(s,0);}
        if(r!=MAKTABASAUTI_EOF&&r!=MAKTABASAUTI_E_CORRUPT_DATA)return r;
    }
    return MAKTABASAUTI_E_CORRUPT_DATA;
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *h,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    if(!state)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if(!self||!h||!h->alloc||!h->free||!h->read||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    bool easy=plain(self);
    Stream c={0};c.host=h;c.reader=reader;c.rate=48000;c.limit=easy?1000000:30000;
    const char *profile=option(h,"lzss.profile"),*clock=option(h,"lzss.clock"),*text;
    if(easy){
        if(!profile)profile=self->name[2]=='8'?"lzss8":self->name[3]=='2'?"lzss12":"lzss16";
        if(!clock)clock="pal";
    }
    if(!profile||!clock)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.bits=!strcmp(profile,"lzss8")?8u:!strcmp(profile,"lzss12")?12u:!strcmp(profile,"lzss16")?16u:0u;
    if(!c.bits)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    c.ntsc=!strcmp(clock,"ntsc");if(!c.ntsc&&strcmp(clock,"pal"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.scanlines=c.ntsc?262:312;text=option(h,"lzss.version");c.legacy=text&&!strcmp(text,"legacy");
    if(text&&!c.legacy&&strcmp(text,"current"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned seek_seconds=easy?3600:600;
    text=option(h,"sample_rate");if(!text)text=option(h,"lzss.sample_rate");
    if((text&&!number(text,192000,&c.rate))||c.rate<8000||
       !setting(h,"lzss.frame_limit",1000000,&c.limit)||!c.limit||
       !setting(h,"lzss.frames",c.limit,&c.expected)||
       (option(h,"lzss.frames")&&!c.expected)||
       !setting(h,"lzss.fastplay",32767,&c.scanlines)||!c.scanlines||
       !setting(h,"lzss.seek_limit_seconds",UINT32_MAX,&seek_seconds))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    c.seek_limit=(uint64_t)seek_seconds*c.rate;text=option(h,"loop");
    if(text){if(word(text,"on"))c.repeat=true;else if(!word(text,"off"))return MAKTABASAUTI_E_INVALID_ARGUMENT;}
    c.seekable=h->seek&&h->struct_size>=offsetof(maktabasauti_host_t,input_flags)+sizeof h->input_flags&&h->input_flags&&
        (h->input_flags(h->user,reader)&MAKTABASAUTI_INPUT_SEEKABLE);
    if(c.repeat&&!c.seekable)return MAKTABASAUTI_E_NOT_SEEKABLE;
    Stream *s=h->alloc(h->user,sizeof *s);if(!s)return MAKTABASAUTI_E_NO_MEMORY;*s=c;
    maktabasauti_result_t r=MAKTABASAUTI_OK;uint8_t values[9];
    if(easy&&c.seekable&&!c.expected){r=measure(s,option(h,"lzss.version")!=NULL);c.expected=s->expected;}
    if(r==MAKTABASAUTI_OK)r=initialize(s,&s->play);
    if(r==MAKTABASAUTI_OK)r=registers(s,&s->play,values);
    if(r==MAKTABASAUTI_OK&&atari8_sapr_queue_frame(&s->play.render,values,9)!=ATARI8_SAPR_OK)r=MAKTABASAUTI_E_CORRUPT_DATA;
    if(r!=MAKTABASAUTI_OK){h->free(h->user,s);return r==MAKTABASAUTI_EOF?MAKTABASAUTI_E_CORRUPT_DATA:r;}
    if(c.repeat&&c.expected&&!s->play.render.total_frames){h->free(h->user,s);return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;}
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;info->sample_rate=s->rate;info->channels=1;
    info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;info->native_format=MAKTABASAUTI_FORMAT_S16;info->bits_per_sample=16;
    info->total_frames=c.expected&&!c.repeat?s->play.render.total_frames:MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags=c.seekable?MAKTABASAUTI_STREAM_SEEKABLE:0;
    memcpy(info->codec_name,self->name,strlen(self->name)+1);memcpy(info->container_name,profile,strlen(profile)+1);
    *state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *out,size_t capacity,size_t *frames)
{
    Stream *s=state;if(frames)*frames=0;
    if(!s||!frames||(capacity&&!out)||capacity>SIZE_MAX/sizeof(int16_t))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!capacity)return MAKTABASAUTI_OK;
    if(s->terminal!=MAKTABASAUTI_OK)return s->terminal;
    unsigned restarts=0;
    while(*frames<capacity){maktabasauti_result_t r=next_pcm(s,&s->play,(int16_t *)out+*frames);
        if(r==MAKTABASAUTI_OK){++*frames;continue;}
        if(r==MAKTABASAUTI_EOF&&s->repeat){
            if(!s->play.render.position)r=MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            else if(restarts++==16u)return *frames?MAKTABASAUTI_OK:MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            else{uint64_t position=s->play.position;r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&s->play);s->play.position=position;if(r==MAKTABASAUTI_OK)continue;}
        }
        if(r!=MAKTABASAUTI_E_WOULD_BLOCK){s->terminal=r;s->error=r==MAKTABASAUTI_EOF?NULL:"LZSS streaming playback failed";}
        return r==MAKTABASAUTI_EOF&&*frames?MAKTABASAUTI_OK:r;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    Stream *s=state;if(!s||!actual||(flags!=MAKTABASAUTI_SEEK_EXACT&&flags!=MAKTABASAUTI_SEEK_APPROX))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!s->seekable)return MAKTABASAUTI_E_NOT_SEEKABLE;
    if(frame>s->seek_limit)return MAKTABASAUTI_E_OUT_OF_RANGE;
    uint64_t restore=s->play.compressed.input_bytes;Playback next;maktabasauti_result_t r;
    r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&next);
    uint64_t target=frame;bool wrapped=false;
    while(r==MAKTABASAUTI_OK&&next.position<target){int16_t pcm;r=next_pcm(s,&next,&pcm);
        if(r==MAKTABASAUTI_EOF){
            if(!s->repeat||!next.position||wrapped)r=MAKTABASAUTI_E_OUT_OF_RANGE;
            else{target=frame%next.position;wrapped=true;r=rewind_source(s,0);if(r==MAKTABASAUTI_OK)r=initialize(s,&next);}
        }
    }
    if(r!=MAKTABASAUTI_OK){if(rewind_source(s,restore)!=MAKTABASAUTI_OK){s->terminal=MAKTABASAUTI_E_IO;s->error="LZSS seek could not restore input position";return s->terminal;}return r;}
    next.position=frame;s->play=next;s->terminal=MAKTABASAUTI_OK;s->error=NULL;*actual=frame;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{uint64_t actual;return seek_codec(state,0,MAKTABASAUTI_SEEK_EXACT,&actual);}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{return state?((const Stream *)state)->error:NULL;}
static void MAKTABASAUTI_CALL close_codec(void *state)
{Stream *s=state;if(s)s->host->free(s->host->user,s);}
const maktabasauti_codec_t maktabasauti_lzss_stream_desc={sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,
    "lzss-pokey-stream-experimental","Atari LZSS POKEY streaming (explicit profile and clock)","maktabasauti_lzss_pokey",
    MAKTABASAUTI_CODEC_FLAG_STREAMING|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
    0u,NULL,probe,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,{NULL},{NULL}};
#define PLAIN_CODEC(symbol,name,text) const maktabasauti_codec_t symbol={sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION, \
    name,text,"maktabasauti_lzss_pokey", \
    MAKTABASAUTI_CODEC_FLAG_STREAMING|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL, \
    0u,NULL,probe_plain,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,{NULL},{NULL}}
PLAIN_CODEC(maktabasauti_lz8_desc,"lz8","Atari LZSS POKEY, 8-bit matches (.lz8)");
PLAIN_CODEC(maktabasauti_lz12_desc,"lz12","Atari LZSS POKEY, 12-bit matches (.lz12)");
PLAIN_CODEC(maktabasauti_lz16_desc,"lz16","Atari LZSS POKEY, 16-bit matches (.lz16)");
