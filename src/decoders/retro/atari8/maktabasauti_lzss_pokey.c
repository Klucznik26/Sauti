/* Explicit LZSS POKEY: owned compressed input, on-demand register frames. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_lzss16.h"
#include "atari8_sapr.h"
#include <string.h>

enum { DEFAULT_FRAMES=30000, MAX_FRAMES=1000000, MAX_INPUT=8*1024*1024 };
typedef struct { Atari8Lzss16 decoder; Atari8Sapr render; } Playback;
typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *source; size_t size,count;
    unsigned bits,rate,scanlines,limit,expected;
    bool legacy,ntsc,repeat;
    uint64_t length,seek_limit;
    Playback play;
    maktabasauti_result_t terminal;
    const char *error;
} LzssCodec;
static const char *option(const maktabasauti_host_t *host,const char *key)
{ return host->option ? host->option(host->user,key) : NULL; }
static bool number(const char *text,unsigned max,unsigned *out)
{
    unsigned value=0;
    if (!text || !*text) return false;
    while (*text) {
        unsigned digit=(unsigned char)*text++-'0';
        if (digit>9 || digit>max || value>(max-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value;return true;
}
static bool equal(const char *a,const char *b)
{
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,
    const uint8_t *data,size_t size,const char *hint)
{ (void)self;(void)data;(void)size;(void)hint;return 0; }
static maktabasauti_result_t compressed_result(Atari8Lzss16Result r)
{ return r==ATARI8_LZSS16_LIMIT ? MAKTABASAUTI_E_UNSUPPORTED_FEATURE : MAKTABASAUTI_E_CORRUPT_DATA; }
static maktabasauti_result_t initialize(const LzssCodec *s,Playback *play)
{
    Atari8Lzss16Result r=atari8_lzss16_open_version(&play->decoder,s->source,s->size,s->limit,s->bits,s->legacy);
    if (r!=ATARI8_LZSS16_OK) return compressed_result(r);
    if (s->expected && atari8_lzss16_set_frames(&play->decoder,s->expected)!=ATARI8_LZSS16_OK)
        return MAKTABASAUTI_E_CORRUPT_DATA;
    if (atari8_sapr_open_frames(&play->render,s->count,s->scanlines*114u,s->ntsc,false,s->rate)!=ATARI8_SAPR_OK)
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t next_pcm(Playback *play,int16_t *value)
{
    for (;;) {
        int16_t pcm[2];Atari8SaprResult r=atari8_sapr_next(&play->render,pcm);
        if (r==ATARI8_SAPR_OK) { *value=pcm[0];return MAKTABASAUTI_OK; }
        if (r==ATARI8_SAPR_EOF) return MAKTABASAUTI_EOF;
        if (r!=ATARI8_SAPR_NEEDS_FRAME) return MAKTABASAUTI_E_CORRUPT_DATA;
        uint8_t registers[9];Atari8Lzss16Result cr=atari8_lzss16_next(&play->decoder,registers);
        if (cr!=ATARI8_LZSS16_OK) return compressed_result(cr);
        if (atari8_sapr_queue_frame(&play->render,registers,sizeof registers)!=ATARI8_SAPR_OK)
            return MAKTABASAUTI_E_CORRUPT_DATA;
    }
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    (void)self;
    if (!state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if (!host || !host->alloc || !host->free || !host->map || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const char *profile=option(host,"lzss.profile"),*clock=option(host,"lzss.clock");
    if (!profile || !clock) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    LzssCodec config={0};config.host=host;
    config.bits=!strcmp(profile,"lzss8") ? 8u : !strcmp(profile,"lzss12") ? 12u : !strcmp(profile,"lzss16") ? 16u : 0u;
    if (!config.bits) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    const char *text=option(host,"lzss.version");
    config.legacy=text && !strcmp(text,"legacy");
    if (text && !config.legacy && strcmp(text,"current")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    config.ntsc=!strcmp(clock,"ntsc");
    if (!config.ntsc && strcmp(clock,"pal")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    config.limit=DEFAULT_FRAMES;config.scanlines=config.ntsc?262u:312u;config.rate=48000u;
    unsigned seek_seconds=600u;
    text=option(host,"lzss.frame_limit");
    if (text && (!number(text,MAX_FRAMES,&config.limit) || !config.limit)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"lzss.frames");
    if (text && (!number(text,config.limit,&config.expected) || !config.expected)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"lzss.fastplay");
    if (text && (!number(text,32767u,&config.scanlines) || !config.scanlines)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"sample_rate");if (!text) text=option(host,"lzss.sample_rate");
    if (text && (!number(text,192000u,&config.rate) || config.rate<8000u)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"lzss.seek_limit_seconds");
    if (text && !number(text,UINT32_MAX,&seek_seconds)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    config.seek_limit=(uint64_t)seek_seconds*config.rate;
    text=option(host,"loop");
    if (text) { if (equal(text,"on")) config.repeat=true;else if (!equal(text,"off")) return MAKTABASAUTI_E_INVALID_ARGUMENT; }
    const uint8_t *data;size_t size;
    maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if (result!=MAKTABASAUTI_OK) return result;
    if (size>MAX_INPUT) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    /* Keep one bounded validation pass for exact duration and early refusal.
     * No expanded register image is retained or allocated. */
    Atari8Lzss16 decoder={0};uint8_t registers[9];
    Atari8Lzss16Result r=atari8_lzss16_open_version(&decoder,data,size,config.limit,config.bits,config.legacy);
    if (r!=ATARI8_LZSS16_OK) return compressed_result(r);
    if (config.expected && atari8_lzss16_set_frames(&decoder,config.expected)!=ATARI8_LZSS16_OK)
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    while ((r=atari8_lzss16_next(&decoder,registers))==ATARI8_LZSS16_OK) {}
    if (r!=ATARI8_LZSS16_EOF) return compressed_result(r);
    config.size=size;config.count=(size_t)decoder.frames;
    LzssCodec *s=host->alloc(host->user,sizeof *s);
    if (!s) return MAKTABASAUTI_E_NO_MEMORY;
    *s=config;s->source=host->alloc(host->user,size);
    if (!s->source) { host->free(host->user,s);return MAKTABASAUTI_E_NO_MEMORY; }
    memcpy(s->source,data,size);result=initialize(s,&s->play);
    s->length=s->play.render.total_frames;
    if (result==MAKTABASAUTI_OK && s->repeat && !s->length) result=MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    if (result!=MAKTABASAUTI_OK) { host->free(host->user,s->source);host->free(host->user,s);return result; }
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;
    info->sample_rate=s->rate;info->channels=1;info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;
    info->native_format=MAKTABASAUTI_FORMAT_S16;info->bits_per_sample=16;
    info->total_frames=s->repeat?MAKTABASAUTI_UNKNOWN_LENGTH:s->length;
    info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"lzss-pokey-experimental",sizeof "lzss-pokey-experimental");
    memcpy(info->container_name,profile,strlen(profile)+1);
    *state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *output,size_t capacity,size_t *frames)
{
    LzssCodec *s=state;int16_t *out=output;
    if (frames) *frames=0;
    if (!s || !frames || (capacity && !out) || capacity>SIZE_MAX/sizeof *out) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (!capacity) return MAKTABASAUTI_OK;
    if (s->terminal!=MAKTABASAUTI_OK) return s->terminal;
    unsigned restarts=0;
    while (*frames<capacity) {
        maktabasauti_result_t r=next_pcm(&s->play,out+*frames);
        if (r==MAKTABASAUTI_OK) { ++*frames;continue; }
        if (r==MAKTABASAUTI_EOF && s->repeat) {
            if (restarts++==16u) return *frames?MAKTABASAUTI_OK:MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            r=initialize(s,&s->play);if (r==MAKTABASAUTI_OK) continue;
        }
        s->terminal=r;s->error=r==MAKTABASAUTI_EOF?NULL:"LZSS POKEY playback failed";
        return r==MAKTABASAUTI_EOF && *frames?MAKTABASAUTI_OK:r;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    LzssCodec *s=state;
    if (!s || !actual || (flags!=MAKTABASAUTI_SEEK_EXACT && flags!=MAKTABASAUTI_SEEK_APPROX)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if ((!s->repeat && frame>s->length) || frame>s->seek_limit) return MAKTABASAUTI_E_OUT_OF_RANGE;
    uint64_t target=s->repeat?frame%s->length:frame;
    Playback next=s->play;
    if (!target || target<next.render.position || (s->terminal!=MAKTABASAUTI_OK && s->terminal!=MAKTABASAUTI_EOF)) {
        maktabasauti_result_t r=initialize(s,&next);if (r!=MAKTABASAUTI_OK) return r;
    }
    int16_t pcm;
    while (next.render.position<target) { maktabasauti_result_t r=next_pcm(&next,&pcm);if (r!=MAKTABASAUTI_OK) return r; }
    s->play=next;s->terminal=MAKTABASAUTI_OK;s->error=NULL;*actual=frame;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{ uint64_t actual;return seek_codec(state,0,MAKTABASAUTI_SEEK_EXACT,&actual); }
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{ return state?((const LzssCodec *)state)->error:NULL; }
static void MAKTABASAUTI_CALL close_codec(void *state)
{
    LzssCodec *s=state;if (s) { const maktabasauti_host_t *h=s->host;h->free(h->user,s->source);h->free(h->user,s); }
}
const maktabasauti_codec_t maktabasauti_lzss_pokey_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"lzss-pokey-experimental",
    "Atari LZSS POKEY (explicit profile and clock, experimental)","maktabasauti_lzss_pokey",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|
    MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,0u,NULL,
    probe,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,{NULL},{NULL}
};
