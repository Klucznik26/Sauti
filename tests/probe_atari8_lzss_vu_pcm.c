/* VUPlayer: compare public interleaved S16 directly to two independent
 * C012294 instances. The original source rows never pass through Sauti. */
#include "atari8_lzss_reference.h"
#include "maktabasauti/maktabasauti_codec.h"

extern const maktabasauti_codec_t maktabasauti_lzss_desc;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { ROWS=32 };
static uint64_t clocks,frames,values;
static unsigned peak;
static uint64_t sdk_hash=UINT64_C(14695981039346656037);
static bool fixed;
static double squares;

static size_t pack(uint8_t *data,uint8_t rows[ROWS][18],unsigned channels,bool ntsc,unsigned speed)
{
    uint32_t header=((speed-1)<<19)|((unsigned)ntsc<<22)|((channels-1)<<23);
    for (unsigned i=0;i<3;i++) data[i]=(uint8_t)(header>>(8*i));
    size_t n=3,flag=0;
    unsigned bit=0;
    for (unsigned i=0;i<ROWS;i++) {
        for (unsigned j=channels*9;j-->0;) {
            unsigned reg=j%9,chip=j/9;
            unsigned value=reg==8 ? (fixed ? 0 : i*13+chip*23) : (reg&1) ?
                (0xa0|((reg+chip+i)%16)) : (i*7+reg*9+chip*49);
            rows[i][j]=(uint8_t)value;
            if (i) {
                if (!bit) { flag=n++;data[flag]=0; }
                data[flag]|=(uint8_t)(1u<<bit);
                bit=(bit+1)%8;
            }
            data[n++]=(uint8_t)value;
        }
    }
    return n;
}

static bool probe(maktabasauti_registry_t *registry,unsigned channels,bool ntsc,unsigned speed)
{
    const unsigned rate=48000,clock=ntsc?1789773:1773447;
    const unsigned period=(unsigned)round((ntsc?29868.0:35568.0)/speed);
    const uint64_t cycles=ROWS*period,total=cycles*rate/clock;
    uint8_t rows[ROWS][18],packed[1024];
    size_t bytes=pack(packed,rows,channels,ntsc,speed);
    maktabasauti_open_params_t params={0};
    params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry;params.name_hint="generated.lzss";
    CHECK(maktabasauti_io_from_memory(packed,bytes,NULL,&params.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *decoder=NULL;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK);
    CHECK(info.channels==channels && info.sample_rate==rate && info.total_frames==total);
    int16_t *samples=calloc(total*channels,sizeof *samples);
    CHECK(samples);
    size_t n;
    for (uint64_t pos=0;pos<total;pos+=n) {
        size_t want=total-pos>127 ? 127 : total-pos;
        CHECK(maktabasauti_decoder_read(decoder,samples+pos*channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK);
        CHECK(n && n<=want);
    }
    for (uint64_t i=0;i<total*channels;i++)
        sdk_hash=(sdk_hash^(uint16_t)samples[i])*UINT64_C(1099511628211);
    int16_t pair[2];
    CHECK(maktabasauti_decoder_read(decoder,pair,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && !n);
    uint64_t at;
    CHECK(maktabasauti_decoder_seek(decoder,total-1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK && at==total-1);
    CHECK(maktabasauti_decoder_read(decoder,pair,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==1);
    CHECK(!memcmp(pair,samples+at*channels,channels*sizeof *pair));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,pair,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==1);
    CHECK(!memcmp(pair,samples,channels*sizeof *pair));
    maktabasauti_decoder_close(decoder);

    Atari8Core core;
    atari8_core_reset(&core,ntsc,channels==2);
    ad_pokey ref[2];
    for (unsigned c=0;c<channels;c++) {
        ad_pokey_init(&ref[c],clock,rate);
        ad_pokey_write(&ref[c],15,3);
        ad_pokey_write(&ref[c],15,0);
        ad_pokey_advance(&ref[c],64);
        ad_pokey_write(&ref[c],15,3);
    }
    RmtReferencePcm pcm;
    reference_pcm_init(&pcm,channels,rate,false);
    pcm.period=clock;
    bool pcm_ok=true,digital_ok=true;
    for (uint64_t t=0;t<cycles;t++) {
        if (t%period==0) {
            static const unsigned order[]={0,2,4,6,8,1,3,5,7};
            for (unsigned c=0;c<channels;c++) for (unsigned j=0;j<9;j++) {
                unsigned reg=order[j];
                uint8_t value=rows[t/period][c*9+reg];
                CHECK(atari8_core_write(&core,0xd200+16*c+reg,value));
                ad_pokey_write(&ref[c],reg,value);
            }
        }
        int32_t levels[2]={ref[0].audio_level,channels==2?ref[1].audio_level:0};
        bool ready=(t+1)*rate/clock>pcm.frames;
        if (pcm_ok && !reference_pcm_clock(&pcm,t,levels,ready,ready?samples+pcm.frames*channels:NULL)) {
            fprintf(stderr,"PCM channels=%u ntsc=%u speed=%u cycle=%llu\n",
                    channels,ntsc,speed,(unsigned long long)t);
            pcm_ok=false;
        }
        atari8_core_step(&core,1);
        for (unsigned c=0;c<channels;c++) {
            ad_pokey_advance(&ref[c],1);
            if (digital_ok && !digital(&core.pokey[c],&ref[c])) {
                fprintf(stderr,"Digital mismatch channels=%u ntsc=%u speed=%u chip=%u cycle=%llu\n",
                        channels,ntsc,speed,c,(unsigned long long)t);
                digital_ok=false;
            }
        }
    }
    free(samples);
    if (!digital_ok || !pcm_ok) return false;
    CHECK(pcm.frames==total);
    values+=total*channels;
    clocks+=cycles*channels;
    frames+=total;
    for (unsigned c=0;c<channels;c++) {
        if (peak<pcm.peak[c]) peak=pcm.peak[c];
        squares+=pcm.squares[c];
    }
    return true;
}

int main(int argc,char **argv)
{
    fixed=argc==2 && !strcmp(argv[1],"--fixed-audctl");
    if (argc!=1 && !fixed) return 2;
    maktabasauti_registry_t *registry=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_lzss_desc)==MAKTABASAUTI_OK);
    unsigned failed=0;
    for (unsigned channels=1;channels<=2;channels++)
        for (unsigned ntsc=0;ntsc<2;ntsc++)
            for (unsigned speed=1;speed<=8;speed++) failed+=!probe(registry,channels,ntsc!=0,speed);
    maktabasauti_registry_destroy(registry);
    if (failed) { fprintf(stderr,"FAIL VUPlayer %u/32 cases\n",failed);return 1; }
    printf("PASS VUPlayer 32 cases AUDCTL=%s clocks=%llu frames=%llu peak=%u rms=%.8f sdk=%016llx\n",
           fixed?"fixed":"changing",(unsigned long long)clocks,(unsigned long long)frames,peak,sqrt(squares/values),
           (unsigned long long)sdk_hash);
    return 0;
}
