#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_vgm.h"
#include <string.h>

typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *source;
    Atari8Vgm player;
    const char *error;
} VgmCodec;
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,
    const uint8_t *p,size_t n,const char *hint)
{
    (void)self; (void)hint;
    return p && n>=0xb4 && !memcmp(p,"Vgm ",4) && le32(p+0xb0) &&
        (uint64_t)le32(p+0x34)+0x34>=0xb4 ? 95 : 0;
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
    Atari8Vgm initial={0};
    Atari8VgmResult r=atari8_vgm_open(&initial,data,size,rate);
    if (r!=ATARI8_VGM_OK) return mapped(r);
    atari8_vgm_set_seek_limit(&initial,(uint64_t)seek_seconds*rate);
    r=infinite ? atari8_vgm_set_infinite(&initial) : atari8_vgm_set_loops(&initial,loops);
    if (r!=ATARI8_VGM_OK) return mapped(r);
    VgmCodec *s=host->alloc(host->user,sizeof *s);
    if (!s) return MAKTABASAUTI_E_NO_MEMORY;
    memset(s,0,sizeof *s); s->host=host;
    s->source=host->alloc(host->user,size);
    if (!s->source) { host->free(host->user,s); return MAKTABASAUTI_E_NO_MEMORY; }
    memcpy(s->source,data,size); s->player=initial; s->player.info.data=s->source;
    memset(info,0,sizeof *info); info->struct_size=sizeof *info;
    info->sample_rate=rate; info->channels=s->player.info.dual_pokey ? 2u : 1u;
    info->channel_mask=info->channels==2 ? MAKTABASAUTI_LAYOUT_STEREO : MAKTABASAUTI_LAYOUT_MONO;
    info->native_format=MAKTABASAUTI_FORMAT_S16; info->bits_per_sample=16;
    info->total_frames=s->player.length; info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"vgm-pokey-experimental",sizeof "vgm-pokey-experimental");
    memcpy(info->container_name,"vgm",sizeof "vgm");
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
    probe,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,
    {NULL},{NULL}
};
const maktabasauti_codec_t *maktabasauti_vgm_pokey_codec(void)
{ return &maktabasauti_vgm_pokey_desc; }
