/* Local modules only. Dump native register rows or verify public SDK playback. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_cmc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",path,__LINE__,#x); exit(1); } } while (0)
#define DESC(k) extern const maktabasauti_codec_t maktabasauti_##k##_plain_desc
DESC(cmc); DESC(cm3); DESC(cms); DESC(cmr); DESC(dmc);
extern const maktabasauti_codec_t maktabasauti_cmc_desc;

static void inspect(const char *path, const char *mode, maktabasauti_registry_t *registry)
{
    FILE *f=fopen(path,"rb");
    CHECK(f && !fseek(f,0,SEEK_END));
    long size=ftell(f);
    CHECK(size>=6 && size<=65542 && !fseek(f,0,SEEK_SET));
    uint8_t *data=malloc(size);
    CHECK(data && fread(data,1,size,f)==(size_t)size && !fclose(f));
    const char *ext=strrchr(path,'.');
    CHECK(ext); ++ext;
    maktabasauti_option_t opt={"sample_rate","48000"};
    maktabasauti_open_params_t params={0};
    params.struct_size=sizeof params;
    params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.name_hint=path;
    params.options=&opt; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&params.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;
    CHECK(maktabasauti_decoder_open(&params,&d)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
    CHECK(!strcmp(info.codec_name,ext) && info.sample_rate==48000);
    char kind[16]; size_t needed;
    CHECK(maktabasauti_decoder_get_tag(d,"cmc.variant",kind,sizeof kind,&needed)==MAKTABASAUTI_OK);
    CHECK(!strcmp(kind,ext) || (!strcmp(ext,"cmc") && !strcmp(kind,"cms")));
    unsigned channels=!strcmp(kind,"cms")?2:1;
    CHECK(info.channels==channels);
    const uint8_t *module; size_t bytes; uint16_t address;
    CHECK(atari8_cmc_file(data,size,&module,&bytes,&address)==ATARI8_CMC_OK);
    Atari8CmcPitch pitch;
    atari8_cmc_default_pitch(&pitch,!strcmp(kind,"cmr"));
    Atari8CmcPlayer p,scratch;
    Atari8CmcVariant variant=channels==2?ATARI8_CMC_STEREO:
        !strcmp(kind,"cm3")?ATARI8_CMC_THREE_FOUR:ATARI8_CMC_MONO;
    CHECK(atari8_cmc_open(&p,module,bytes,address,variant,0,&pitch)==ATARI8_CMC_OK);
    uint32_t calls,loop;
    CHECK(atari8_cmc_length(&p,&scratch,2000000,&calls,&loop));
    unsigned lines=!strcmp(kind,"dmc")?156:312;
    uint64_t frames=(uint64_t)calls*lines*114*48000/1773447;
    CHECK(frames==info.total_frames);
    if (!strcmp(mode,"rows")) {
        for (uint32_t i=0;i<calls;i++) {
            atari8_cmc_tick(&p);
            CHECK(fwrite(p.registers,9,channels,stdout)==channels);
        }
    } else {
        if (!strcmp(mode,"full")) {
            CHECK(frames && frames<=48000u*3600);
            int16_t *pcm=malloc(frames*channels*sizeof *pcm);
            CHECK(pcm);
            size_t n,at=0;
            while (at<frames) {
                size_t want=frames-at<997?frames-at:997;
                CHECK(maktabasauti_decoder_read(d,pcm+at*channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==want);
                at+=n;
            }
            int16_t block[2*251];
            CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && n==0);
            uint64_t targets[]={frames/2,frames>17?frames-17:0,frames};
            for (unsigned i=0;i<3;i++) {
                uint64_t actual;
                CHECK(maktabasauti_decoder_seek(d,targets[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==targets[i]);
                size_t want=frames-actual<251?frames-actual:251;
                CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==(want?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));
                CHECK(n==want && !memcmp(block,pcm+actual*channels,n*channels*sizeof *pcm));
            }
            CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
            for (at=0;at<frames;at+=n) {
                CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK);
                CHECK(n && n<=251 && n<=frames-at && !memcmp(block,pcm+at*channels,n*channels*sizeof *pcm));
            }
            CHECK(maktabasauti_decoder_read(d,block,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && !n);
            free(pcm);
        }
        printf("%s %s %u %u %llu %s\n",mode,kind,calls,loop,(unsigned long long)frames,path);
    }
    maktabasauti_decoder_close(d);
    free(data);
}

int main(int argc,char **argv)
{
    const char *path=argv[0];
    CHECK(argc>=3 && (!strcmp(argv[1],"full") || !strcmp(argv[1],"open") ||
                      (argc==3 && !strcmp(argv[1],"rows"))));
    maktabasauti_registry_t *r=NULL;
    CHECK(maktabasauti_registry_create(NULL,&r)==MAKTABASAUTI_OK);
    const maktabasauti_codec_t *all[]={&maktabasauti_cmc_desc,&maktabasauti_cmc_plain_desc,
        &maktabasauti_cm3_plain_desc,&maktabasauti_cms_plain_desc,&maktabasauti_cmr_plain_desc,
        &maktabasauti_dmc_plain_desc};
    for (unsigned i=0;i<sizeof all/sizeof *all;i++)
        CHECK(maktabasauti_registry_add(r,all[i])==MAKTABASAUTI_OK);
    for (int i=2;i<argc;i++) inspect(argv[i],argv[1],r);
    maktabasauti_registry_destroy(r);
    return 0;
}
