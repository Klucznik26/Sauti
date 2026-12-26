#ifndef SAUTI_TEST_RMT_REFERENCE_SDK_H
#define SAUTI_TEST_RMT_REFERENCE_SDK_H
#include "maktabasauti/maktabasauti_codec.h"
extern const maktabasauti_codec_t maktabasauti_rmt_desc;

/* Compare the public, batched decoder with the clock-by-clock samples
 * already checked against C012294. For RMX1 use its own clock and TIME. */
static bool verify_sdk(const uint8_t *data,size_t size,const int16_t *samples,
    size_t frames,unsigned channels,unsigned rate,bool ntsc,Atari8RmtWriteTiming timed,
    bool init_frame,unsigned song,unsigned ms)
{
    char rate_text[16],index[16],duration[16];
    snprintf(rate_text,sizeof rate_text,"%u",rate);
    snprintf(index,sizeof index,"%u",song);
    snprintf(duration,sizeof duration,"%u",ms);
    const char *profile=timed==RMT_WRITES_40 ? "staggered-40" :
        timed==RMT_WRITES_41 ? "staggered-41" : timed ? "staggered" : "simultaneous";
    const maktabasauti_option_t opts[]={{"sample_rate",rate_text},{"rmt.subsong",index},
        {"rmt.pokey_init","skctl64"},{"rmt.write_timing",profile},{"rmt.init_frame",init_frame?"on":"off"},
        {"rmt.clock",ntsc?"ntsc":"pal"},{"rmt.duration_ms",duration}};
    maktabasauti_registry_t *registry=NULL;
    maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0};
    bool ok=false;
    size_t got;
    uint64_t position;
    int16_t pcm[514];
    if (maktabasauti_registry_create(NULL,&registry)!=MAKTABASAUTI_OK) return false;
    if (maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)!=MAKTABASAUTI_OK) goto done;
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=data[13]==2 ? 5 : 7;
    if (maktabasauti_io_from_memory(data,size,NULL,&params.io)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_decoder_open(&params,&decoder)!=MAKTABASAUTI_OK) {
        params.io.close(params.io.user);
        goto done;
    }
    info.struct_size=sizeof info;
    if (maktabasauti_decoder_get_info(decoder,&info)!=MAKTABASAUTI_OK ||
        info.channels!=channels || info.sample_rate!=rate || info.total_frames!=frames) goto done;
    for (size_t pos=0;pos<frames;pos+=got) {
        size_t count=frames-pos<257 ? frames-pos : 257;
        if (maktabasauti_decoder_read(decoder,pcm,count,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK ||
            got!=count || memcmp(pcm,samples+pos*channels,count*channels*sizeof(*pcm))) goto done;
    }
    if (maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_EOF || got) goto done;
    const size_t targets[]={frames/3,frames-1,0};
    for (unsigned i=0;i<3;++i) {
        size_t pos=targets[i],count=frames-pos<73 ? frames-pos : 73;
        if (i==2) {
            if (maktabasauti_decoder_reset(decoder)!=MAKTABASAUTI_OK) goto done;
        } else if (maktabasauti_decoder_seek(decoder,pos,MAKTABASAUTI_SEEK_EXACT,&position)!=MAKTABASAUTI_OK ||
                   position!=pos) goto done;
        if (maktabasauti_decoder_read(decoder,pcm,count,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK ||
            got!=count || memcmp(pcm,samples+pos*channels,count*channels*sizeof(*pcm))) goto done;
    }
    ok=true;
done:
    if (decoder) maktabasauti_decoder_close(decoder);
    maktabasauti_registry_destroy(registry);
    return ok;
}
#endif
