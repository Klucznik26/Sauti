/* Explicit LZSS POKEY -> owned SAP-R playback adapter. No autodetection. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_lzss16.h"
#include <stdio.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_sap_desc;
enum { DEFAULT_FRAMES=30000, MAX_FRAMES=1000000, MAX_INPUT=8*1024*1024 };
typedef struct {
    const maktabasauti_host_t *parent;
    maktabasauti_host_t bridge;
    const uint8_t *image;
    size_t image_size;
    void *sap;
} LzssCodec;

static const char *option(const maktabasauti_host_t *host, const char *key)
{ return host->option ? host->option(host->user,key) : NULL; }
static bool number(const char *text, unsigned max, unsigned *out)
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
static void *MAKTABASAUTI_CALL allocate(void *user, size_t size)
{ LzssCodec *s=user; return s->parent->alloc(s->parent->user,size); }
static void *MAKTABASAUTI_CALL reallocate(void *user, void *p, size_t size)
{ LzssCodec *s=user; return s->parent->realloc(s->parent->user,p,size); }
static void MAKTABASAUTI_CALL release(void *user, void *p)
{ LzssCodec *s=user; s->parent->free(s->parent->user,p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_image(void *user,
    maktabasauti_reader_t *reader, const uint8_t **data, size_t *size)
{
    LzssCodec *s=user; (void)reader;
    *data=s->image; *size=s->image_size; return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL playback_option(void *user, const char *key)
{
    LzssCodec *s=user;
    if (!strcmp(key,"sample_rate")) {
        const char *value=option(s->parent,key);
        return value ? value : option(s->parent,"lzss.sample_rate");
    }
    if (!strcmp(key,"loop")) return option(s->parent,key);
    if (!strcmp(key,"sap.seek_limit_seconds")) return option(s->parent,"lzss.seek_limit_seconds");
    return NULL; /* SAP scheduler/subsong options do not apply to LZSS. */
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,
    const uint8_t *data, size_t size, const char *hint)
{
    (void)self; (void)data; (void)size; (void)hint;
    return 0; /* Raw profile has no signature; forced codec only. */
}
static maktabasauti_result_t compressed_result(Atari8Lzss16Result r)
{
    return r==ATARI8_LZSS16_LIMIT ? MAKTABASAUTI_E_UNSUPPORTED_FEATURE :
                                   MAKTABASAUTI_E_CORRUPT_DATA;
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(
    const maktabasauti_codec_t *self, const maktabasauti_host_t *host,
    maktabasauti_reader_t *reader, maktabasauti_stream_info_t *info, void **state)
{
    (void)self;
    if (!state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if (!host || !host->alloc || !host->realloc || !host->free || !host->map || !info)
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const char *profile=option(host,"lzss.profile"), *clock=option(host,"lzss.clock");
    if (!profile || !clock) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned bits=!strcmp(profile,"lzss8") ? 8u : !strcmp(profile,"lzss12") ? 12u :
        !strcmp(profile,"lzss16") ? 16u : 0u;
    if (!bits) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    const char *version=option(host,"lzss.version");
    bool legacy=version && !strcmp(version,"legacy");
    if (version && !legacy && strcmp(version,"current")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    bool ntsc=!strcmp(clock,"ntsc");
    if (!ntsc && strcmp(clock,"pal")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned limit=DEFAULT_FRAMES, expected=0, scanlines=ntsc ? 262u : 312u;
    const char *text=option(host,"lzss.frame_limit");
    if (text && (!number(text,MAX_FRAMES,&limit) || !limit)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"lzss.frames");
    if (text && (!number(text,limit,&expected) || !expected)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    text=option(host,"lzss.fastplay");
    if (text && (!number(text,32767,&scanlines) || !scanlines)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const uint8_t *data; size_t size;
    maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if (result!=MAKTABASAUTI_OK) return result;
    if (size>MAX_INPUT) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    Atari8Lzss16 decoder={0}; uint8_t registers[9];
    Atari8Lzss16Result r=atari8_lzss16_open_version(&decoder,data,size,limit,bits,legacy);
    if (r!=ATARI8_LZSS16_OK) return compressed_result(r);
    if (expected && atari8_lzss16_set_frames(&decoder,expected)!=ATARI8_LZSS16_OK) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    while ((r=atari8_lzss16_next(&decoder,registers))==ATARI8_LZSS16_OK) {}
    if (r!=ATARI8_LZSS16_EOF) return compressed_result(r);
    char header[64];
    int h=snprintf(header,sizeof header,"SAP\r\nTYPE R\r\n%sFASTPLAY %u\r\n\r\n",ntsc ? "NTSC\r\n" : "",scanlines);
    if (h<0 || (size_t)h>=sizeof header) return MAKTABASAUTI_E_INTERNAL;
    /* Two passes: validate/count before allocating exactly the bounded image.
     * The SAP backend owns its copy; the temporary image is freed on open. */
    size_t image_size=(size_t)h+(size_t)decoder.frames*9u;
    uint8_t *image=host->alloc(host->user,image_size);
    if (!image) return MAKTABASAUTI_E_NO_MEMORY;
    memcpy(image,header,(size_t)h);
    r=atari8_lzss16_open_version(&decoder,data,size,limit,bits,legacy);
    if (r!=ATARI8_LZSS16_OK) {
        host->free(host->user,image); return compressed_result(r);
    }
    if (expected && atari8_lzss16_set_frames(&decoder,expected)!=ATARI8_LZSS16_OK) {
        host->free(host->user,image); return MAKTABASAUTI_E_INVALID_ARGUMENT;
    }
    size_t offset=(size_t)h;
    while ((r=atari8_lzss16_next(&decoder,registers))==ATARI8_LZSS16_OK) {
        if (image_size-offset<9) {
            host->free(host->user,image); return MAKTABASAUTI_E_CORRUPT_DATA;
        }
        memcpy(image+offset,registers,9); offset+=9;
    }
    if (r!=ATARI8_LZSS16_EOF || offset!=image_size) {
        host->free(host->user,image); return MAKTABASAUTI_E_CORRUPT_DATA;
    }
    LzssCodec *s=host->alloc(host->user,sizeof *s);
    if (!s) { host->free(host->user,image); return MAKTABASAUTI_E_NO_MEMORY; }
    memset(s,0,sizeof *s); s->parent=host; s->image=image; s->image_size=image_size;
    s->bridge.struct_size=sizeof s->bridge; s->bridge.user=s;
    s->bridge.alloc=allocate; s->bridge.realloc=reallocate; s->bridge.free=release;
    s->bridge.map=map_image; s->bridge.option=playback_option;
    result=maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&s->bridge,NULL,info,&s->sap);
    host->free(host->user,image); s->image=NULL; s->image_size=0;
    if (result!=MAKTABASAUTI_OK) { host->free(host->user,s); return result; }
    memset(info->codec_name,0,sizeof info->codec_name);
    memset(info->container_name,0,sizeof info->container_name);
    memcpy(info->codec_name,"lzss-pokey-experimental",sizeof "lzss-pokey-experimental");
    memcpy(info->container_name,profile,strlen(profile)+1);
    *state=s; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state, void *out, size_t cap, size_t *frames)
{
    LzssCodec *s=state;
    return maktabasauti_sap_desc.read(s ? s->sap : NULL,out,cap,frames);
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state, uint64_t frame, uint32_t flags, uint64_t *actual)
{
    LzssCodec *s=state;
    return maktabasauti_sap_desc.seek(s ? s->sap : NULL,frame,flags,actual);
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{
    LzssCodec *s=state;
    return maktabasauti_sap_desc.reset(s ? s->sap : NULL);
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{
    const LzssCodec *s=state;
    return maktabasauti_sap_desc.last_error(s ? s->sap : NULL);
}
static void MAKTABASAUTI_CALL close_codec(void *state)
{
    LzssCodec *s=state;
    if (s) { maktabasauti_sap_desc.close(s->sap); s->parent->free(s->parent->user,s); }
}
const maktabasauti_codec_t maktabasauti_lzss_pokey_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"lzss-pokey-experimental",
    "Atari LZSS POKEY (explicit profile and clock, experimental)","maktabasauti_lzss_pokey",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|
    MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,0u,NULL,
    probe,open_codec,read_codec,seek_codec,reset_codec,NULL,NULL,error_codec,NULL,close_codec,
    {NULL},{NULL}
};
const maktabasauti_codec_t *maktabasauti_lzss_pokey_codec(void)
{ return &maktabasauti_lzss_pokey_desc; }
