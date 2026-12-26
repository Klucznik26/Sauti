/* Compare a measured line-zero .rmtmap against independent SDK options
 * supplied as key=value arguments. No reference data is compiled in. */
#include "sauti_decoder_rmt.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;

static size_t load(const char *path,void *buf,size_t capacity)
{
    FILE *f=fopen(path,"rb");
    if (!f) return 0;
    size_t n=fread(buf,1,capacity,f);
    int failed=ferror(f);
    return fclose(f) || failed || n==capacity ? 0 : n;
}

static int compare(SautiDecoder *player,maktabasauti_decoder_t *sdk,unsigned channels,size_t n)
{
    float pcm[1024];
    int16_t raw[1024];
    size_t got=0;
    if (maktabasauti_decoder_read(sdk,raw,n,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK ||
        got!=n || sauti_legacy_decoder_read(player,pcm,n)!=n) return 0;
    for (size_t i=0;i<n*channels;i++) if (pcm[i]!=raw[i]/32768.0f) return 0;
    return 1;
}

int main(int argc,char **argv)
{
    static uint8_t bytes[131085];
    char text[SAUTI_RMT_MAP_CAPACITY];
    maktabasauti_option_t opts[66]={{"sample_rate","48000"},{"rmt.start_line","0"}};
    if (argc<4 || argc>67) return 2;
    for (int i=3;i<argc;i++) {
        char *eq=strchr(argv[i],'=');
        if (!eq || eq==argv[i] || !eq[1]) return 2;
        *eq=0;
        opts[i-1]=(maktabasauti_option_t){argv[i],eq+1};
    }
    size_t n=load(argv[1],bytes,sizeof bytes);
    size_t len=load(argv[2],text,sizeof text);
    if (!n || !len || memchr(text,0,len)) return 2;
    text[len]=0;
    SautiDecoder player={0};
    maktabasauti_registry_t *registry=NULL;
    maktabasauti_decoder_t *sdk=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0};
    int failed=1;
    if (!sauti_rmt_open_map_text(bytes,n,text,&player)) goto done;
    memset(text,0,sizeof text);
    if (maktabasauti_registry_create(NULL,&registry)!=MAKTABASAUTI_OK ||
        maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)!=MAKTABASAUTI_OK) goto done;
    params.struct_size=sizeof params;
    params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry;
    params.options=opts;
    params.option_count=(unsigned)argc-1;
    if (maktabasauti_io_from_memory(bytes,n,NULL,&params.io)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_decoder_open(&params,&sdk)!=MAKTABASAUTI_OK) {
        params.io.close(params.io.user);
        goto done;
    }
    info.struct_size=sizeof info;
    if (maktabasauti_decoder_get_info(sdk,&info)!=MAKTABASAUTI_OK ||
        info.channels!=player.info.channels || info.sample_rate!=48000 ||
        info.total_frames!=player.info.total_frames || info.total_frames<3 ||
        info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH) goto done;
    for (uint64_t left=info.total_frames;left;) {
        size_t count=left>511?511:(size_t)left;
        if (!compare(&player,sdk,info.channels,count)) goto done;
        left-=count;
    }
    float tail[2];
    int16_t raw[2];
    size_t got=0;
    if (sauti_legacy_decoder_read(&player,tail,1) ||
        maktabasauti_decoder_read(sdk,raw,1,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_EOF || got) goto done;
    uint64_t targets[]={info.total_frames-1,info.total_frames/3,0};
    for (unsigned i=0;i<3;i++) {
        uint64_t actual=0,left=info.total_frames-targets[i];
        if (!sauti_legacy_decoder_seek(&player,targets[i]) ||
            maktabasauti_decoder_seek(sdk,targets[i],MAKTABASAUTI_SEEK_EXACT,&actual)!=MAKTABASAUTI_OK ||
            actual!=targets[i] || !compare(&player,sdk,info.channels,left<257?(size_t)left:257)) goto done;
    }
    printf("PASS %u options, %u channels, %llu frames, EOF and seek\n",
           (unsigned)argc-3,info.channels,(unsigned long long)info.total_frames);
    failed=0;
done:
    sauti_legacy_decoder_close(&player);
    if (sdk) maktabasauti_decoder_close(sdk);
    if (registry) maktabasauti_registry_destroy(registry);
    return failed;
}
