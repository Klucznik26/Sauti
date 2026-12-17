#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_vgm.h"
#include "atari8_vgz.h"
#include <string.h>

typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *source;
    size_t source_size;
    Atari8Vgm player;
    const char *error;
} VgmCodec;
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,
    const uint8_t *p,size_t n,const char *hint)
{
    (void)self; (void)hint;
    /* Low-confidence gzip candidate: open verifies the inner POKEY header. */
    if(p && n>=4 && p[0]==31 && p[1]==139 && p[2]==8 && !(p[3]&224u)) return 40;
    return p && n>=0xb4 && !memcmp(p,"Vgm ",4) && le32(p+0xb0) &&
        (uint64_t)le32(p+0x34)+0x34>=0xb3 ? 95 : 0;
}
static maktabasauti_result_t mapped(Atari8VgmResult r)
{
    switch (r) {
    case ATARI8_VGM_OK: return MAKTABASAUTI_OK;
    case ATARI8_VGM_EOF: return MAKTABASAUTI_EOF;
    case ATARI8_VGM_BAD_FORMAT: return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_VGM_LIMIT: case ATARI8_VGM_UNSUPPORTED: return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    return MAKTABASAUTI_E_INTERNAL;
}
static bool number(const char *text,unsigned max,unsigned *out)
{
    unsigned value=0;
    if (!text || !*text) return false;
    while (*text) {
        unsigned digit=(unsigned char)*text++-'0';
        if (digit>9 || digit>max || value>(max-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value; return true;
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,
    maktabasauti_stream_info_t *info,void **state)
{
    (void)self;
    if (!state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if (!host || !host->alloc || !host->free || !host->map || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned rate=48000,loops=0,seek_seconds=600; bool infinite=false,explicit_loops=false;
    if (host->option) {
        const char *text=host->option(host->user,"sample_rate");
        if (!text) text=host->option(host->user,"vgm.sample_rate");
        if (text && (!number(text,192000,&rate) || rate<8000)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        text=host->option(host->user,"vgm.seek_limit_seconds");
        if (text && !number(text,UINT32_MAX,&seek_seconds)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        text=host->option(host->user,"vgm.loops");
        if (text) {
            explicit_loops=true;
            if (!strcmp(text,"infinite")) infinite=true;
            else if (!number(text,1000000,&loops)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        }
        text=host->option(host->user,"loop");
        if (text && strcmp(text,"on") && strcmp(text,"off")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        if (!explicit_loops && text && !strcmp(text,"on")) infinite=true;
    }
    const uint8_t *data; size_t size;
    maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if (result!=MAKTABASAUTI_OK) return result;
    bool compressed=data && size>=2 && data[0]==31 && data[1]==139;
    uint8_t *expanded=NULL;
    if(compressed){
        if(size>8u*1024u*1024u) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        uint8_t *work=host->alloc(host->user,ATARI8_VGZ_WORKSPACE);
        if(!work)return MAKTABASAUTI_E_NO_MEMORY;
        size_t length=0;
        Atari8VgzResult gr=atari8_vgz_decode(data,size,NULL,0,8u*1024u*1024u,work,ATARI8_VGZ_WORKSPACE,&length);
        if(gr==ATARI8_VGZ_OK && length>=0xb4u){
            expanded=host->alloc(host->user,length);
            if(!expanded){host->free(host->user,work);return MAKTABASAUTI_E_NO_MEMORY;}
            gr=atari8_vgz_decode(data,size,expanded,length,length,work,ATARI8_VGZ_WORKSPACE,&length);
        }
        host->free(host->user,work);
        if(gr!=ATARI8_VGZ_OK){
            if(expanded)host->free(host->user,expanded);
            return gr==ATARI8_VGZ_LIMIT ? MAKTABASAUTI_E_UNSUPPORTED_FEATURE
                : gr==ATARI8_VGZ_TRUNCATED ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_E_CORRUPT_DATA;
        }
        if(!expanded || memcmp(expanded,"Vgm ",4) || !le32(expanded+0xb0)){
            if(expanded)host->free(host->user,expanded);
            return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        }
        data=expanded;size=length;
    }
    Atari8Vgm initial={0};
    Atari8VgmResult r=atari8_vgm_open(&initial,data,size,rate);
    if (r!=ATARI8_VGM_OK) {if(expanded)host->free(host->user,expanded);return mapped(r);}
    atari8_vgm_set_seek_limit(&initial,(uint64_t)seek_seconds*rate);
    r=infinite ? atari8_vgm_set_infinite(&initial) : atari8_vgm_set_loops(&initial,loops);
    if (r!=ATARI8_VGM_OK) {if(expanded)host->free(host->user,expanded);return mapped(r);}
    VgmCodec *s=host->alloc(host->user,sizeof *s);
    if (!s) {if(expanded)host->free(host->user,expanded);return MAKTABASAUTI_E_NO_MEMORY;}
    memset(s,0,sizeof *s); s->host=host;
    s->source=expanded ? expanded : host->alloc(host->user,size);
    if (!s->source) { host->free(host->user,s); return MAKTABASAUTI_E_NO_MEMORY; }
    if(!expanded)memcpy(s->source,data,size);
    s->source_size=size; s->player=initial; s->player.info.data=s->source;
    memset(info,0,sizeof *info); info->struct_size=sizeof *info;
    info->sample_rate=rate; info->channels=s->player.info.dual_pokey ? 2u : 1u;
    info->channel_mask=info->channels==2 ? MAKTABASAUTI_LAYOUT_STEREO : MAKTABASAUTI_LAYOUT_MONO;
    info->native_format=MAKTABASAUTI_FORMAT_S16; info->bits_per_sample=16;
    info->total_frames=s->player.length; info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"vgm-pokey-experimental",sizeof "vgm-pokey-experimental");
    memcpy(info->container_name,compressed?"vgz":"vgm",sizeof "vgm");
    *state=s; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *dst,size_t cap,size_t *frames)
{
    VgmCodec *s=state; int16_t *out=dst;
    if (frames) *frames=0;
    if (!s || !frames || (cap && !dst)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned channels=s->player.info.dual_pokey ? 2u : 1u;
    if (cap>SIZE_MAX/(channels*sizeof *out)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    while (*frames<cap) {
        int16_t sample[2]; Atari8VgmResult r=atari8_vgm_next(&s->player,sample);
        if (r!=ATARI8_VGM_OK) {
            s->error=r==ATARI8_VGM_EOF ? NULL : "VGM POKEY playback failed";
            return r==ATARI8_VGM_EOF && *frames ? MAKTABASAUTI_OK : mapped(r);
        }
        out[*frames*channels]=sample[0];
        if (channels==2) out[*frames*channels+1]=sample[1];
        ++*frames;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    VgmCodec *s=state;
    if (!s || !actual || (flags!=MAKTABASAUTI_SEEK_EXACT && flags!=MAKTABASAUTI_SEEK_APPROX))
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (frame>s->player.length || frame>s->player.seek_limit) return MAKTABASAUTI_E_OUT_OF_RANGE;
    Atari8VgmResult r=atari8_vgm_seek(&s->player,frame);
    if (r!=ATARI8_VGM_OK) { s->error="VGM POKEY seek failed"; return mapped(r); }
    *actual=frame; s->error=NULL; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{ uint64_t actual; return seek_codec(state,0,MAKTABASAUTI_SEEK_EXACT,&actual); }

static bool key_equal(const char *a,const char *b)
{
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}
static uint16_t le16(const uint8_t *p)
{ return (uint16_t)(p[0]|(unsigned)p[1]<<8); }

/* Convert one already bounded UTF-16LE field. The first pass validates and
 * measures; the second writes only after the caller's capacity is known. */
static bool gd3_utf8(const uint8_t *p,size_t size,char *out,size_t *length)
{
    size_t n=0;
    for (size_t i=0;i<size;i+=2) {
        uint32_t cp=le16(p+i);
        if (cp>=0xd800 && cp<=0xdbff) {
            if (size-i<4) return false;
            uint32_t low=le16(p+i+2);
            if (low<0xdc00 || low>0xdfff) return false;
            cp=0x10000u+((cp-0xd800u)<<10)+(low-0xdc00u); i+=2;
        } else if (cp>=0xdc00 && cp<=0xdfff) return false;
        if (cp<0x80) { if (out) out[n]=(char)cp; ++n; }
        else if (cp<0x800) {
            if (out) { out[n]=(char)(0xc0u|(cp>>6)); out[n+1]=(char)(0x80u|(cp&63u)); }
            n+=2;
        } else if (cp<0x10000) {
            if (out) { out[n]=(char)(0xe0u|(cp>>12)); out[n+1]=(char)(0x80u|((cp>>6)&63u)); out[n+2]=(char)(0x80u|(cp&63u)); }
            n+=3;
        } else {
            if (out) { out[n]=(char)(0xf0u|(cp>>18)); out[n+1]=(char)(0x80u|((cp>>12)&63u)); out[n+2]=(char)(0x80u|((cp>>6)&63u)); out[n+3]=(char)(0x80u|(cp&63u)); }
            n+=4;
        }
    }
    *length=n; return true;
}

/* Decimal metadata without allocating or depending on hosted stdio. */
static maktabasauti_result_t decimal_tag(int64_t value,char *buffer,size_t cap,size_t *needed)
{
    char digits[22];
    size_t pos=sizeof digits;
    digits[--pos]=0;
    uint64_t magnitude=value<0 ? 0u-(uint64_t)value : (uint64_t)value;
    do {
        digits[--pos]=(char)('0'+magnitude%10u);
        magnitude/=10u;
    } while (magnitude);
    if (value<0) digits[--pos]='-';
    size_t bytes=sizeof digits-pos;
    if (needed) *needed=bytes;
    if (!buffer || cap<bytes) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,digits+pos,bytes);
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL tag_codec(const void *state,const char *key,
    char *buffer,size_t cap,size_t *needed)
{
    const VgmCodec *s=state;
    if (!s || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    /* Use the validated first pass, independent of repeats and GD3. */
    const Atari8VgmInfo *info=&s->player.info;
    if (key_equal(key,"vgm.total_ticks"))
        return decimal_tag((int64_t)info->ticks,buffer,cap,needed);
    if (info->loop) {
        if (key_equal(key,"vgm.loop.start_ticks"))
            return decimal_tag((int64_t)(info->ticks-info->loop_ticks),buffer,cap,needed);
        if (key_equal(key,"vgm.loop.length_ticks"))
            return decimal_tag((int64_t)info->loop_ticks,buffer,cap,needed);
        if (key_equal(key,"vgm.loop.base")) {
            int base=s->source[0x7e];
            return decimal_tag(base<128?base:base-256,buffer,cap,needed);
        }
        if (key_equal(key,"vgm.loop.modifier"))
            return decimal_tag(s->source[0x7f]?s->source[0x7f]:16,buffer,cap,needed);
    }
    static const char *const keys[]={"vgm.gd3.title.en","vgm.gd3.title.original",
        "vgm.gd3.game.en","vgm.gd3.game.original","vgm.gd3.system.en","vgm.gd3.system.original",
        "vgm.gd3.artist.en","vgm.gd3.artist.original","vgm.gd3.date","vgm.gd3.creator","vgm.gd3.notes"};
    int field=-1; bool fallback=false;
    if (key_equal(key,"title")) { field=0; fallback=true; }
    else if (key_equal(key,"album")) { field=2; fallback=true; }
    else if (key_equal(key,"system")) { field=4; fallback=true; }
    else if (key_equal(key,"artist") || key_equal(key,"author")) { field=6; fallback=true; }
    else if (key_equal(key,"date")) field=8;
    else if (key_equal(key,"comment")) field=10;
    else for (unsigned i=0;i<11;++i) if (key_equal(key,keys[i])) { field=(int)i; break; }
    if (field<0) return MAKTABASAUTI_E_OUT_OF_RANGE;
    const uint8_t *p=s->source; uint32_t relative=le32(p+0x14);
    if (!relative) return MAKTABASAUTI_E_OUT_OF_RANGE;
    uint64_t end=(uint64_t)le32(p+4)+4u, tag=(uint64_t)relative+0x14u;
    if (end>s->source_size || tag<s->player.info.end || tag>end || end-tag<12u ||
        memcmp(p+(size_t)tag,"Gd3 ",4)) return MAKTABASAUTI_E_CORRUPT_DATA;
    if (le32(p+(size_t)tag+4)!=0x100u) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    uint32_t bytes=le32(p+(size_t)tag+8);
    if ((bytes&1u) || bytes>end-tag-12u) return MAKTABASAUTI_E_CORRUPT_DATA;
    size_t pos=(size_t)tag+12u, limit=pos+bytes, starts[11],sizes[11],lengths[11];
    for (unsigned i=0;i<11;++i) {
        starts[i]=pos;
        while (pos+2u<=limit && le16(p+pos)) pos+=2u;
        if (pos+2u>limit) return MAKTABASAUTI_E_CORRUPT_DATA;
        sizes[i]=pos-starts[i];
        if (!gd3_utf8(p+starts[i],sizes[i],NULL,&lengths[i])) return MAKTABASAUTI_E_CORRUPT_DATA;
        pos+=2u;
    }
    if (fallback && !sizes[field]) ++field;
    if (!sizes[field]) return MAKTABASAUTI_E_OUT_OF_RANGE;
    size_t length=lengths[field];
    if (needed) *needed=length+1u;
    if (!buffer || cap<length+1u) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    if (!gd3_utf8(p+starts[field],sizes[field],buffer,&length)) return MAKTABASAUTI_E_CORRUPT_DATA;
    buffer[length]='\0'; return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{ return state ? ((const VgmCodec *)state)->error : NULL; }
static void MAKTABASAUTI_CALL close_codec(void *state)
{
    VgmCodec *s=state;
    if (s) { s->host->free(s->host->user,s->source); s->host->free(s->host->user,s); }
}
const maktabasauti_codec_t maktabasauti_vgm_pokey_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"vgm-pokey-experimental",
    "VGM mono/stereo POKEY (experimental)","maktabasauti_vgm_pokey",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|
    MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,0u,NULL,
    probe,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,
    {NULL},{NULL}
};
const maktabasauti_codec_t *maktabasauti_vgm_pokey_codec(void)
{ return &maktabasauti_vgm_pokey_desc; }
