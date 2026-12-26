/* The external chip receives only absolute SAP bus events from the test
 * harness. The other side uses the public decoder on a packed RMT image. */
#include "maktabasauti/maktabasauti_codec.h"
#include "c012294.h"
#include "rmt_reference_pcm.h"
#include <stdlib.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;

typedef struct {
    uint32_t clock;
    unsigned chip,reg,value;
} Event;

/* Little-endian clock, D2xx address, value. No native struct layout. */
static bool next_event(FILE *f,Event *e,unsigned chips,uint32_t end)
{
    uint8_t bytes[7];
    size_t n=fread(bytes,1,sizeof bytes,f);
    if (!n && feof(f) && !ferror(f)) { e->clock=end; return true; }
    if (n!=sizeof bytes || bytes[5]!=0xd2 || bytes[4]>=16u*chips) return false;
    uint32_t t=bytes[0]+256u*bytes[1]+65536u*bytes[2]+16777216u*bytes[3];
    if (t<e->clock || t>=end) return false;
    e->clock=t;
    e->chip=bytes[4]>>4;
    e->reg=bytes[4]&15;
    e->value=bytes[6];
    return e->reg<=8 || e->reg==15;
}

static bool compare(maktabasauti_decoder_t *d,FILE *events,unsigned ms,unsigned chips)
{
    const uint32_t init=35568,frames=ms*48u;
    const uint32_t end=init+(uint32_t)(((uint64_t)ms*1773447+999)/1000);
    const uint32_t target[]={0,frames/3,frames-1};
    int16_t saved[3][146]={{0}},pcm[514];
    ad_pokey p[2];
    RmtReferencePcm ref;
    reference_pcm_init(&ref,chips,48000,false);
    for (unsigned i=0;i<chips;++i) {
        ad_pokey_init(&p[i],1773447,48000);
        ad_pokey_write(&p[i],15,3);
        ad_pokey_write(&p[i],15,0);
        ad_pokey_advance(&p[i],64);
        ad_pokey_write(&p[i],15,3);
    }
    Event e={0};
    if (!next_event(events,&e,chips,end)) return false;
    unsigned before=0,writes=0,phase=0;
    size_t got=0,index=0;
    for (uint32_t t=0;t<end;++t) {
        while (e.clock==t) {
            ad_pokey_write(&p[e.chip],e.reg,e.value);
            if (t<init) ++before; else ++writes;
            if (!next_event(events,&e,chips,end)) return false;
        }
        if (t>=init) {
            int32_t level[2]={p[0].audio_level,chips==2?p[1].audio_level:0};
            phase+=48000;
            bool ready=phase>=1773447;
            const int16_t *actual=NULL;
            if (ready) {
                phase-=1773447;
                if (ref.frames>=frames) return false;
                if (index==got) {
                    size_t n=frames-ref.frames;
                    if (n>257) n=257;
                    if (maktabasauti_decoder_read(d,pcm,n,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK || got!=n)
                        return false;
                    index=0;
                }
                actual=pcm+index++*chips;
                for (unsigned j=0;j<3;j++)
                    if (ref.frames>=target[j] && ref.frames-target[j]<73)
                        memcpy(saved[j]+(ref.frames-target[j])*chips,actual,chips*sizeof(*actual));
            }
            if (!reference_pcm_clock(&ref,t-init,level,ready,actual)) return false;
        }
        for (unsigned i=0;i<chips;i++) ad_pokey_advance(&p[i],1);
    }
    if (ref.frames!=frames || before!=11*chips || !writes || index!=got ||
        maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_EOF || got) return false;
    for (unsigned j=3;j--;) {
        uint64_t pos;
        size_t n=frames-target[j];
        if (n>73) n=73;
        if (j==0) {
            if (maktabasauti_decoder_reset(d)!=MAKTABASAUTI_OK) return false;
        } else if (maktabasauti_decoder_seek(d,target[j],MAKTABASAUTI_SEEK_EXACT,&pos)!=MAKTABASAUTI_OK ||
                   pos!=target[j]) return false;
        if (maktabasauti_decoder_read(d,pcm,n,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK || got!=n ||
            memcmp(pcm,saved[j],n*chips*sizeof(*pcm))) return false;
    }
    printf("%u %u %u\n",frames,before,writes);
    for (unsigned i=0;i<chips;i++) printf("%u %.9f\n",ref.peak[i],sqrt(ref.squares[i]/frames));
    return true;
}

int main(int argc,char **argv)
{
    if (argc!=9 || !*argv[3] || strlen(argv[3])>6 || strspn(argv[3],"0123456789")!=strlen(argv[3]) ||
        (strcmp(argv[4],"1") && strcmp(argv[4],"2"))) return 2;
    unsigned ms=(unsigned)strtoul(argv[3],NULL,10),chips=argv[4][0]-'0';
    if (!ms || ms>600000) return 2;
    static uint8_t data[65543];
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    size_t n=fread(data,1,sizeof data,f);
    bool valid=!ferror(f) && n>=22 && n<sizeof data;
    if (fclose(f) || !valid) return 2;
    f=fopen(argv[2],"rb");
    if (!f) return 2;
    const maktabasauti_option_t opts[]={{"sample_rate","48000"},{"rmt.duration_ms",argv[3]},
        {"rmt.module_range",argv[5]},{"rmt.subsong.lines",argv[6]},{"rmt.subsong",argv[7]},
        {"rmt.write_timing",argv[8]},{"rmt.pokey_init","skctl64"},{"rmt.init_frame","on"}};
    maktabasauti_registry_t *registry=NULL;
    maktabasauti_decoder_t *d=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0};
    bool ok=false;
    if (maktabasauti_registry_create(NULL,&registry)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)!=MAKTABASAUTI_OK) goto done;
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=sizeof opts/sizeof *opts;
    if (maktabasauti_io_from_memory(data,n,NULL,&params.io)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_decoder_open(&params,&d)!=MAKTABASAUTI_OK) {
        params.io.close(params.io.user);
        goto done;
    }
    info.struct_size=sizeof info;
    if (maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK && info.sample_rate==48000 &&
        info.channels==chips && info.total_frames==ms*48u) ok=compare(d,f,ms,chips);
done:
    if (d) maktabasauti_decoder_close(d);
    if (registry) maktabasauti_registry_destroy(registry);
    return fclose(f) || !ok;
}
