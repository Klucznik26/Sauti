/* Native MaktabaSauti adapter for Atari 8-bit SAP B/C/D/S/R. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_sap_stream.h"
#include <string.h>
#include <stdio.h>

typedef struct {
    const maktabasauti_host_t *host;
    Atari8SapStream *stream;
    unsigned channels;
    uint64_t seek_limit;
    bool repeat,frame_restart,stack_service;
    maktabasauti_result_t terminal;
    const char *error;
} SapCodec;

static bool word_equal(const char *a,const char *b)
{
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}
static bool number(const char *s,unsigned max,unsigned *out)
{
    unsigned v=0;
    if (!s || !*s) return false;
    while (*s) {
        unsigned d;
        if (*s<'0' || *s>'9') return false;
        d=(unsigned)(*s++-'0');
        if (d>max || v>(max-d)/10u) return false;
        v=v*10u+d;
    }
    *out=v;
    return true;
}
static void *sap_alloc(void *user,size_t size)
{
    SapCodec *c=user; void *p=c->host->alloc(c->host->user,size);
    return p;
}
static void *sap_realloc(void *user,void *ptr,size_t size)
{
    SapCodec *c=user; void *p=c->host->realloc(c->host->user,ptr,size);
    return p;
}
static void sap_free(void *user,void *ptr)
{
    SapCodec *c=user; c->host->free(c->host->user,ptr);
}
static maktabasauti_result_t mapped(Atari8SapbResult r)
{
    switch (r) {
    case ATARI8_SAPB_OK: return MAKTABASAUTI_OK;
    case ATARI8_SAPB_EOF: return MAKTABASAUTI_EOF;
    case ATARI8_SAPB_BAD_FORMAT: return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_SAPB_UNSUPPORTED: return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    case ATARI8_SAPB_LIMIT: return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    case ATARI8_SAPB_RUNTIME: return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_SAPB_NO_MEMORY: return MAKTABASAUTI_E_NO_MEMORY;
    }
    return MAKTABASAUTI_E_INTERNAL;
}
static int32_t MAKTABASAUTI_CALL sap_probe(const maktabasauti_codec_t *self,const uint8_t *p,size_t n,const char *hint)
{
    (void)self; (void)hint;
    return p && n>=5u && !memcmp(p,"SAP\r\n",5u) ? 95 : 0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL sap_open(const maktabasauti_codec_t *self,const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    const uint8_t *data; size_t size; uint64_t length;
    unsigned rate=48000u, selected=0,seek_seconds=ATARI8_SAP_STREAM_DEFAULT_SEEK_SECONDS;
    unsigned preflight_ms=600000u;
    int song=-1; bool restart=false,repeat=false,automatic=false,stack_service=false,find_loop=false,format=true;
    const char *s; SapCodec *codec; Atari8SapbResult r;
    (void)self;
    if (!host || !host->alloc || !host->realloc || !host->free || !host->map || !info || !state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if (result!=MAKTABASAUTI_OK) return result;
    if (!sap_probe(NULL,data,size,NULL)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (host->option) {
        s=host->option(host->user,"sample_rate"); if (!s) s=host->option(host->user,"sap.sample_rate");
        if (s && (!number(s,192000u,&rate) || rate<8000u)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        s=host->option(host->user,"sap.seek_limit_seconds");
        if (s && !number(s,UINT32_MAX,&seek_seconds)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        s=host->option(host->user,"sap.subsong");
        if (s) { if (!number(s,255u,&selected)) return MAKTABASAUTI_E_INVALID_ARGUMENT; song=(int)selected; }
        s=host->option(host->user,"sap.scheduler");
        if (s) { format=word_equal(s,"format");
            if (word_equal(s,"service-stack")) { restart=true; stack_service=true; }
            else if (word_equal(s,"frame-restart")) restart=true;
            else if (word_equal(s,"auto")) automatic=true;
            else if (!format && !word_equal(s,"standard")) return MAKTABASAUTI_E_INVALID_ARGUMENT; }
        s=host->option(host->user,"sap.preflight_limit_ms");
        if (s && !number(s,UINT32_MAX,&preflight_ms)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        s=host->option(host->user,"loop");
        if (s) { if (word_equal(s,"on")) repeat=true; else if (!word_equal(s,"off")) return MAKTABASAUTI_E_INVALID_ARGUMENT; }
    }
    if (song>=0 || format) {
        Atari8SaprInfo ri; Atari8SapbInfo bi;
        if (atari8_sapr_parse(data,size,&ri)==ATARI8_SAPR_OK) {
            if (song>0) return MAKTABASAUTI_E_OUT_OF_RANGE;
        } else if (atari8_sapb_parse(data,size,&bi)==ATARI8_SAPB_OK) {
            if (song>=0 && (unsigned)song>=bi.songs) return MAKTABASAUTI_E_OUT_OF_RANGE;
            /* TYPE D runs INIT continuously; PLAYER is a periodic service,
             * not a host subroutine that must finish before INIT resumes.
             * Choose its ABI without executing/discarding the entire song. */
            if (format && bi.type=='D' && bi.has_player) { restart=true; stack_service=true; }
            find_loop=format && bi.type=='B';
        }
    }
    codec=host->alloc(host->user,sizeof(*codec));
    if (!codec) return MAKTABASAUTI_E_NO_MEMORY;
    memset(codec,0,sizeof(*codec)); codec->host=host;
    Atari8SapAllocator a={codec,sap_alloc,sap_realloc,sap_free};
    r=automatic ? atari8_sap_stream_open_auto_alloc(&codec->stream,data,size,song,rate,preflight_ms,&restart,&a)
        : atari8_sap_stream_open_model_alloc(&codec->stream,data,size,song,rate,true,restart,
            stack_service ? ATARI8_TIMING_SERVICE_STACK : find_loop ? ATARI8_STREAM_FIND_MAIN_LOOP : 0,&a);
    if (r!=ATARI8_SAPB_OK) { host->free(host->user,codec); return mapped(r); }
    codec->seek_limit=(uint64_t)seek_seconds*rate;
    atari8_sap_stream_set_seek_limit(codec->stream,codec->seek_limit);
    if (repeat && !atari8_sap_stream_set_repeat(codec->stream,true)) {
        atari8_sap_stream_close(codec->stream); host->free(host->user,codec); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    codec->repeat=repeat; codec->frame_restart=atari8_sap_stream_info(codec->stream)->frame_restart;
    codec->stack_service=atari8_sap_stream_info(codec->stream)->stack_service;
    codec->channels=atari8_sap_stream_info(codec->stream)->channels;
    memset(info,0,sizeof(*info)); info->struct_size=sizeof(*info); info->sample_rate=rate; info->channels=codec->channels;
    info->channel_mask=codec->channels==1u ? MAKTABASAUTI_LAYOUT_MONO : MAKTABASAUTI_LAYOUT_STEREO;
    info->native_format=MAKTABASAUTI_FORMAT_S16; info->bits_per_sample=16; info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    info->total_frames=!repeat && atari8_sap_stream_length(codec->stream,&length) ? length : MAKTABASAUTI_UNKNOWN_LENGTH;
    memcpy(info->codec_name,"sap-experimental",17u); memcpy(info->container_name,"sap",4u);
    *state=codec; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL sap_read(void *state,void *dst,size_t capacity,size_t *frames)
{
    SapCodec *codec=state; int16_t *out=dst; int16_t block[128][2];
    if (frames) *frames=0;
    if (!codec || !frames || (capacity && !dst)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (capacity>SIZE_MAX/(codec->channels*sizeof(*out))) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (!capacity) return MAKTABASAUTI_OK;
    if (codec->terminal!=MAKTABASAUTI_OK) return codec->terminal;
    while (*frames<capacity) {
        size_t got=0,n=capacity-*frames; if (n>128u) n=128u;
        Atari8SapbResult r=atari8_sap_stream_read(codec->stream,block,n,&got);
        for (size_t i=0;i<got;++i) {
            out[(*frames+i)*codec->channels]=block[i][0];
            if (codec->channels==2u) out[(*frames+i)*2u+1u]=block[i][1];
        }
        *frames+=got;
        if (r!=ATARI8_SAPB_OK) {
            if (r==ATARI8_SAPB_LIMIT) return *frames ? MAKTABASAUTI_OK : mapped(r);
            codec->terminal=mapped(r);
            codec->error=r==ATARI8_SAPB_EOF ? NULL : "SAP playback failed";
            if (r==ATARI8_SAPB_EOF && *frames) return MAKTABASAUTI_OK;
            return codec->terminal;
        }
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL sap_seek(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    SapCodec *codec=state; uint64_t length,target=frame;
    if (!codec || !actual || (flags!=MAKTABASAUTI_SEEK_EXACT && flags!=MAKTABASAUTI_SEEK_APPROX)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (atari8_sap_stream_length(codec->stream,&length)) {
        if (codec->repeat) {
            /* Repeat was accepted only for a finite, nonempty song. Each
             * cycle restarts the entire machine/integrator, so its PCM is
             * periodic. Keep the public timeline absolute, not modulo. */
            target=frame%length;
        } else if (frame>length) return MAKTABASAUTI_E_OUT_OF_RANGE;
    }
    /* The host keeps OUT_OF_RANGE non-sticky; a policy rejection must not
     * poison an otherwise healthy stream or overwrite its terminal error. */
    if (frame>codec->seek_limit) return MAKTABASAUTI_E_OUT_OF_RANGE;
    Atari8SapbResult r=atari8_sap_stream_seek(codec->stream,target);
    if (r!=ATARI8_SAPB_OK) { codec->error="SAP seek failed"; return mapped(r); }
    codec->terminal=MAKTABASAUTI_OK; codec->error=NULL; *actual=frame; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL sap_reset(void *state)
{ uint64_t actual; return sap_seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual); }
static const char *MAKTABASAUTI_CALL sap_error(const void *state)
{ return state ? ((const SapCodec *)state)->error : NULL; }
/* Indexed tag syntax is case-insensitive, like the existing flat tags. */
static bool song_time_key(const char *key,unsigned *song,const char **field)
{
    const char prefix[]="sap.subsong.";
    for (size_t i=0;i<sizeof(prefix)-1u;i++) {
        unsigned char c=(unsigned char)*key++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)prefix[i]) return false;
    }
    unsigned n=0,digits=0;
    while (*key>='0' && *key<='9') {
        unsigned d=(unsigned)(*key++-'0');
        if (n>(255u-d)/10u) return false;
        n=n*10u+d; ++digits;
    }
    if (!digits || *key++!='.') return false;
    const char time_prefix[]="time.";
    for (size_t i=0;i<sizeof(time_prefix)-1u;i++) {
        unsigned char c=(unsigned char)*key++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)time_prefix[i]) return false;
    }
    *song=n; *field=key; return true;
}
static maktabasauti_result_t MAKTABASAUTI_CALL sap_tag(const void *state,const char *key,char *buffer,size_t cap,size_t *needed)
{
    const SapCodec *codec=state; const Atari8SapText *t; const Atari8SapStreamInfo *i; char value[24];
    if (!codec || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    i=atari8_sap_stream_info(codec->stream);
    if (word_equal(key,"title")) t=&i->metadata.name;
    else if (word_equal(key,"artist") || word_equal(key,"author")) t=&i->metadata.author;
    else if (word_equal(key,"date")) t=&i->metadata.date;
    else if (word_equal(key,"sap.type")) { value[0]=i->type; value[1]='\0'; t=NULL; }
    else if (word_equal(key,"sap.subsong.count")) { (void)snprintf(value,sizeof(value),"%u",i->songs); t=NULL; }
    else if (word_equal(key,"sap.subsong.default")) { (void)snprintf(value,sizeof(value),"%u",i->default_song); t=NULL; }
    else if (word_equal(key,"sap.subsong.selected")) { (void)snprintf(value,sizeof(value),"%u",i->selected_song); t=NULL; }
    else if (word_equal(key,"sap.scheduler.selected")) {
        (void)snprintf(value,sizeof(value),"%s",i->type=='R' ? "none" : codec->stack_service ? "service-stack" : codec->frame_restart ? "frame-restart" : "standard"); t=NULL;
    }
    else if (word_equal(key,"sap.time.status")) {
        const char *status=i->time.status==ATARI8_SAP_TIME_VALID ? "valid"
            : i->time.status==ATARI8_SAP_TIME_INVALID ? "invalid" : "absent";
        (void)snprintf(value,sizeof(value),"%s",status); t=NULL;
    } else if (word_equal(key,"sap.time.duration_ms") || word_equal(key,"sap.time.loop")) {
        if (i->time.status!=ATARI8_SAP_TIME_VALID) return MAKTABASAUTI_E_OUT_OF_RANGE;
        uint32_t number=word_equal(key,"sap.time.loop") ? (i->time.loop ? 1u : 0u) : i->time.duration_ms;
        (void)snprintf(value,sizeof(value),"%lu",(unsigned long)number); t=NULL;
    }
    else {
        unsigned song; const char *field; Atari8SapTime time;
        if (!song_time_key(key,&song,&field) ||
            !atari8_sap_stream_song_time(codec->stream,song,&time)) return MAKTABASAUTI_E_OUT_OF_RANGE;
        if (word_equal(field,"status")) {
            (void)snprintf(value,sizeof(value),"%s",time.status==ATARI8_SAP_TIME_VALID ? "valid"
                : time.status==ATARI8_SAP_TIME_INVALID ? "invalid" : "absent");
        } else if (word_equal(field,"duration_ms") || word_equal(field,"loop")) {
            if (time.status!=ATARI8_SAP_TIME_VALID) return MAKTABASAUTI_E_OUT_OF_RANGE;
            uint32_t v=word_equal(field,"loop") ? (time.loop ? 1u : 0u) : time.duration_ms;
            (void)snprintf(value,sizeof(value),"%lu",(unsigned long)v);
        } else return MAKTABASAUTI_E_OUT_OF_RANGE;
        t=NULL;
    }
    if (t) {
        if (!t->present) return MAKTABASAUTI_E_OUT_OF_RANGE;
        if (t->truncated) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    const char *str=t ? t->value : value; size_t len=strlen(str)+1u;
    if (needed) *needed=len;
    if (!buffer || cap<len) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,str,len); return MAKTABASAUTI_OK;
}
static void MAKTABASAUTI_CALL sap_close(void *state)
{
    SapCodec *codec=state;
    if (codec) { const maktabasauti_host_t *host=codec->host; atari8_sap_stream_close(codec->stream); host->free(host->user,codec); }
}
const maktabasauti_codec_t maktabasauti_sap_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"atari-sap-experimental",
    "Atari 8-bit SAP B/C/D/S/R (experimental)","maktabasauti_sap",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_HAS_TAGS|
    MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,0u,NULL,
    sap_probe,sap_open,sap_read,sap_seek,sap_reset,NULL,sap_tag,sap_error,NULL,sap_close,
    {NULL},{NULL}
};

const maktabasauti_codec_t *maktabasauti_sap_codec(void) { return &maktabasauti_sap_desc; }
