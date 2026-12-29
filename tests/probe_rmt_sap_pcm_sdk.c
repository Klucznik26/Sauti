/* The external chip receives only absolute SAP bus events from the test
 * harness. The other side uses the public decoder on a packed RMT image. */
#include "maktabasauti/maktabasauti_codec.h"
#include "c012294.h"
#include "rmt_reference_pcm.h"
#include <stdlib.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;

#ifdef RMT_COMPARE_PLAYER
#include "sauti_decoder_rmt.h"
static SautiDecoder player;

static bool open_player(const uint8_t *data,size_t size,unsigned chips,unsigned frames,
                        const char *profile,int argc,char **argv)
{
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
    SautiRmtSong list[256];
    if (argc<2 || argc>257) return false;
    unsigned count=(unsigned)argc-1,selected;
    char extra;
    bool file_map=argc==2 && argv[1][0]=='@';
    if (sscanf(argv[0],"%u%c",&selected,&extra)!=1 || (!file_map && selected>=count)) return false;
    for (unsigned i=0;!file_map && i<count;i++) {
        unsigned a,b,line,duration;
        if (sscanf(argv[i+1],"%4x-%4x:%3u:%6u%c",&a,&b,&line,&duration,&extra)!=4 ||
            a>b || b>65535 || line>255 || (!duration && data[13]!=2) || duration>600000) return false;
        list[i]=(SautiRmtSong){a,b,line,duration};
    }
    SautiDecoder next={0};
    if (file_map) {
        char text[SAUTI_RMT_MAP_CAPACITY];
        FILE *map=fopen(argv[1]+1,"rb");
        if (!map) return false;
        size_t used=fread(text,1,sizeof text,map);
        bool valid=!ferror(map) && used && used<sizeof text && !memchr(text,0,used);
        if (fclose(map) || !valid) return false;
        text[used]=0;
        if (!sauti_legacy_decoder_open(&player,ops,1,data,size) ||
            !sauti_rmt_prepare_map_text(&player,text,&next)) return false;
        sauti_legacy_decoder_close(&player);
        player=next;
        count=sauti_rmt_subsongs(&player,NULL);
        if (selected>=count || strcmp(sauti_rmt_profile(&player),profile)) return false;
    } else if (data[13]==2) {
        if (!sauti_rmt_open_map(data,size,list,count,0,&player)) return false;
    } else {
        if (!sauti_legacy_decoder_open(&player,ops,1,data,size)) return false;
        if (!sauti_rmt_prepare_map(&player,list,count,0,&next)) return false;
        sauti_legacy_decoder_close(&player);
        player=next;
    }
    for (unsigned i=0;strcmp(sauti_rmt_profile(&player),profile);i++) {
        if (i>=3 || !sauti_rmt_prepare_next_profile(&player,&next)) return false;
        sauti_legacy_decoder_close(&player);
        player=next;
    }
    if (!sauti_rmt_prepare(&player,selected,&next)) return false;
    sauti_legacy_decoder_close(&player);
    player=next;
    unsigned current;
    return sauti_rmt_subsongs(&player,&current)==count && current==selected &&
           !strcmp(sauti_rmt_profile(&player),profile) && player.info.channels==chips &&
           player.info.sample_rate==48000 && player.info.total_frames==frames;
}

static bool player_matches(const int16_t *pcm,size_t n,unsigned chips)
{
    float samples[514];
    if (n>257 || sauti_legacy_decoder_read(&player,samples,n)!=n) return false;
    for (size_t i=0;i<n*chips;i++)
        if (samples[i]!=pcm[i]/32768.0f) return false;
    return true;
}
#endif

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

#ifdef RMT_COMPARE_STORES
/* Observe only sequential SDK reads. The adapter runs separately, and
 * the reference chip receives its own copy of the external bus trace. */
#include "../src/decoders/retro/atari8/atari8_core.h"
#include "../src/decoders/retro/atari8/atari8_pcm.h"
static FILE *bus;
static uint32_t elapsed,stop_clock;
static unsigned stores;
static bool observing,failed;

/* The left DAC is sampled once per quiet run, the right once per
 * subdivision. Preserve both pre-clock states until the PCM feed. */
static const Atari8Pokey *left;
static uint16_t state[2],digital[257*38][2];
static unsigned used,consumed;

uint16_t __real_atari8_pcm_pokey_dac(const Atari8Pokey *);
uint16_t __wrap_atari8_pcm_pokey_dac(const Atari8Pokey *p)
{
    if (observing) {
        if (!left) left=p;
        unsigned bits=atari8_pokey_level(p);
        for (unsigned i=0;i<4;i++) bits|=p->output[i]<<(6+i);
        for (unsigned i=0;i<2;i++) bits|=p->filter_latch[i]<<(10+i);
        state[p!=left]=(uint16_t)bits;
    }
    return __real_atari8_pcm_pokey_dac(p);
}

static unsigned reference_bits(const ad_pokey *p)
{
    unsigned bits=0;
    for (unsigned i=0;i<4;i++) {
        unsigned gate=p->out[i];
        bits|=gate<<(6+i);
        if (i<2) {
            gate^=p->highpass_latch[i];
            bits|=p->highpass_latch[i]<<(10+i);
        }
        if (gate || (p->AUDC[i]&16)) bits+=p->AUDC[i]&15;
    }
    return bits;
}

bool __real_atari8_pcm_feed_u16_run(Atari8Pcm *,const uint16_t *,uint32_t,double,int16_t *);
bool __wrap_atari8_pcm_feed_u16_run(Atari8Pcm *p,const uint16_t *levels,uint32_t clocks,double gain,int16_t *frame)
{
    if (observing) {
        elapsed+=clocks;
        if (clocks>sizeof digital/sizeof *digital-used) failed=true;
        else for (unsigned i=0;i<clocks;i++) memcpy(digital[used++],state,sizeof state);
    }
    return __real_atari8_pcm_feed_u16_run(p,levels,clocks,gain,frame);
}

bool __real_atari8_core_write(Atari8Core *,uint16_t,uint8_t);
bool __wrap_atari8_core_write(Atari8Core *p,uint16_t address,uint8_t value)
{
    if (observing && !failed) {
        Event e={0};
        if (!next_event(bus,&e,2,stop_clock) || e.clock!=elapsed ||
            address!=0xd200u+16u*e.chip+e.reg || value!=e.value) {
            fprintf(stderr,"PLAY store %u: expected %u %04X %02X, got %u %04X %02X\n",
                    stores,e.clock,0xd200u+16u*e.chip+e.reg,e.value,elapsed,address,value);
            failed=true;
        }
        stores++;
    }
    return __real_atari8_core_write(p,address,value);
}
#endif

static bool compare(maktabasauti_decoder_t *d,FILE *events,unsigned frames,unsigned chips,bool ntsc)
{
    const uint32_t init=114u*(ntsc?262u:312u);
    const uint32_t period=ntsc?3579545u:1773447u,step=ntsc?96000u:48000u;
    const uint32_t end=init+(uint32_t)(((uint64_t)frames*period+step-1)/step);
    const uint32_t target[]={0,frames/3,frames-1};
    int16_t saved[3][146]={{0}},pcm[514];
    ad_pokey p[2];
    RmtReferencePcm ref;
    reference_pcm_init(&ref,chips,48000,ntsc);
    for (unsigned i=0;i<chips;++i) {
        ad_pokey_init(&p[i],ntsc?1789773:1773447,48000);
        ad_pokey_write(&p[i],15,3);
        ad_pokey_write(&p[i],15,0);
        ad_pokey_advance(&p[i],64);
        ad_pokey_write(&p[i],15,3);
    }
#ifdef RMT_COMPARE_STORES
    elapsed=init;
    stop_clock=end;
    for (unsigned i=0;i<22;i++) {
        Event prefix={0};
        if (!next_event(bus,&prefix,chips,end) || prefix.clock>=init) return false;
    }
#endif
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
            if (index==got) {
                size_t n=frames-ref.frames;
                if (n>257) n=257;
#ifdef RMT_COMPARE_STORES
                if (consumed!=used) return false;
                consumed=used=0;
                left=NULL;
                observing=true;
#endif
                if (maktabasauti_decoder_read(d,pcm,n,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_OK || got!=n)
                    return false;
#ifdef RMT_COMPARE_STORES
                observing=false;
                if (failed) return false;
#endif
#ifdef RMT_COMPARE_PLAYER
                if (!player_matches(pcm,n,chips)) return false;
#endif
                index=0;
            }
#ifdef RMT_COMPARE_STORES
            if (consumed>=used) return false;
            for (unsigned i=0;i<chips;i++) {
                unsigned expected=reference_bits(&p[i]);
                if (digital[consumed][i]!=expected) {
                    fprintf(stderr,"digital clock %u chip %u: expected %03X, got %03X\n",
                            t-init,i,expected,digital[consumed][i]);
                    return false;
                }
            }
            consumed++;
#endif
            phase+=step;
            bool ready=phase>=period;
            const int16_t *actual=NULL;
            if (ready) {
                phase-=period;
                if (ref.frames>=frames) return false;
                actual=pcm+index++*chips;
                for (unsigned j=0;j<3;j++)
                    if (ref.frames>=target[j] && ref.frames-target[j]<73)
                        memcpy(saved[j]+(ref.frames-target[j])*chips,actual,chips*sizeof(*actual));
            }
            if (!reference_pcm_clock(&ref,t-init,level,ready,actual)) return false;
        }
        for (unsigned i=0;i<chips;i++) ad_pokey_advance(&p[i],1);
    }
#ifdef RMT_COMPARE_STORES
    if (consumed!=used || elapsed!=end || stores!=writes || fgetc(bus)!=EOF || ferror(bus)) return false;
#endif
    if (ref.frames!=frames || before!=11*chips || !writes || index!=got ||
        maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&got)!=MAKTABASAUTI_EOF || got) return false;
#ifdef RMT_COMPARE_PLAYER
    float tail[2];
    if (sauti_legacy_decoder_read(&player,tail,1)) return false;
#endif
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
#ifdef RMT_COMPARE_PLAYER
        if (!sauti_legacy_decoder_seek(&player,target[j]) || !player_matches(pcm,n,chips)) return false;
#endif
    }
#ifdef RMT_COMPARE_STORES
    printf("digital %u %u\n",elapsed-init,chips);
#endif
    printf("%u %u %u\n",frames,before,writes);
    for (unsigned i=0;i<chips;i++) printf("%u %.9f\n",ref.peak[i],sqrt(ref.squares[i]/frames));
    return true;
}

int main(int argc,char **argv)
{
#ifdef RMT_COMPARE_STORES
    if (argc<12 || argc>75 || strcmp(argv[4],"2") || argv[10][0]!='@') return 2;
#elif defined(RMT_COMPARE_PLAYER)
    if (argc<11 && argc!=6 && argc!=7 && argc!=8) return 2;
#else
    if (argc!=9) return 2;
#endif
    bool legacy=argc>=6 && argc<=8;
    bool mapped=argc==7 || argc==8;
    if (argc==8 && argv[7][0]!='@') return 2;
    if (mapped && (!*argv[6] || strlen(argv[6])>3 || strspn(argv[6],"0123456789")!=strlen(argv[6]) ||
                   strtoul(argv[6],NULL,10)>255)) return 2;
    if (legacy && strcmp(argv[5],"--v0")) return 2;
    if (!*argv[3] || strlen(argv[3])>(legacy?8u:6u) || strspn(argv[3],"0123456789")!=strlen(argv[3]) ||
        (strcmp(argv[4],"1") && strcmp(argv[4],"2"))) return 2;
    unsigned length=(unsigned)strtoul(argv[3],NULL,10),chips=argv[4][0]-'0';
    if (!length || length>(legacy?28800000u:600000u)) return 2;
    unsigned frames=legacy ? length : length*48u;
    static uint8_t data[65543];
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    size_t n=fread(data,1,sizeof data,f);
    bool valid=!ferror(f) && n>=22 && n<sizeof data;
    if (fclose(f) || !valid) return 2;
    if (legacy && data[13]!=0) return 2;
    /* v2 must derive its length and region from metadata. The independent
     * reference clock is specified by the caller, never read from the SDK. */
    bool v2=data[13]==2;
    bool ntsc=v2 && !strcmp(argv[8],"ntsc-staggered");
    const char *timing=legacy || ntsc ? "staggered" : argv[8];
    f=fopen(argv[2],"rb");
    if (!f) return 2;
    /* Historical exports have no TIME. Require the exact SDK length,
     * without rounding to milliseconds or imposing a duration override. */
#ifdef RMT_COMPARE_STORES
    maktabasauti_option_t opts[72]=
#else
    const maktabasauti_option_t opts[]=
#endif
        {{"sample_rate","48000"},
        {"rmt.pokey_init","skctl64"},{"rmt.init_frame","on"},
        {"rmt.write_timing",timing},
        {legacy || v2?"rmt.reported_limit":"rmt.duration_ms",legacy || v2?"on":argv[3]},
        {mapped?"rmt.start_line":"rmt.module_range",mapped?argv[6]:(legacy?NULL:argv[5])},{"rmt.subsong.lines",legacy?NULL:argv[6]},
        {"rmt.subsong",legacy?NULL:argv[7]}};
    maktabasauti_registry_t *registry=NULL;
    maktabasauti_decoder_t *d=NULL;
    maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0};
    bool ok=false;
#ifdef RMT_COMPARE_PLAYER
#ifdef RMT_COMPARE_STORES
    if (data[13]!=1 || !open_player(data,n,chips,frames,timing,2,argv+9)) goto done;
    for (int i=11;i<argc;i++) {
        char *eq=strchr(argv[i],'=');
        if (!eq || eq==argv[i] || !eq[1]) goto done;
        *eq=0;
        opts[i-3]=(maktabasauti_option_t){argv[i],eq+1};
    }
    bus=fopen(argv[2],"rb");
    if (!bus) goto done;
#else
    if (argc==8) {
        /* Historical map indexes correspond to pattern lines, and the
         * adapter must obtain its profile from the map without cycling F8. */
        if (!open_player(data,n,chips,frames,timing,2,argv+6)) goto done;
    } else if (legacy) {
        const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
        SautiDecoder next={0};
        if (!sauti_legacy_decoder_open(&player,ops,1,data,n) ||
            !sauti_rmt_prepare_next_profile(&player,&next)) goto done;
        sauti_legacy_decoder_close(&player);
        player=next;
        /* Compare adapter selection by map index with SDK selection by line. */
        if (mapped) {
            uint16_t first=data[2]+256u*data[3],last=data[4]+256u*data[5];
            SautiRmtSong songs[]={{first,last,0,0},{first,last,(uint8_t)strtoul(argv[6],NULL,10),0}};
            if (!sauti_rmt_prepare_map(&player,songs,2,0,&next)) goto done;
            sauti_legacy_decoder_close(&player);
            player=next;
            if (!sauti_rmt_prepare(&player,1,&next)) goto done;
            sauti_legacy_decoder_close(&player);
            player=next;
        }
        unsigned selected=999;
        if (sauti_rmt_subsongs(&player,&selected)!=(mapped?2u:1u) || selected!=(unsigned)mapped ||
            strcmp(sauti_rmt_profile(&player),"staggered") ||
            player.info.channels!=chips || player.info.sample_rate!=48000 ||
            player.info.total_frames!=frames) goto done;
    } else if (!open_player(data,n,chips,frames,timing,argc-9,argv+9)) goto done;
#endif
#endif
    if (maktabasauti_registry_create(NULL,&registry)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)!=MAKTABASAUTI_OK) goto done;
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=legacy?(mapped?6:5):sizeof opts/sizeof *opts;
#ifdef RMT_COMPARE_STORES
    params.option_count=(unsigned)argc-3;
#endif
    if (maktabasauti_io_from_memory(data,n,NULL,&params.io)!=MAKTABASAUTI_OK) goto done;
    if (maktabasauti_decoder_open(&params,&d)!=MAKTABASAUTI_OK) {
        params.io.close(params.io.user);
        goto done;
    }
    info.struct_size=sizeof info;
    if (maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK && info.sample_rate==48000 &&
        info.channels==chips && info.total_frames==frames) ok=compare(d,f,frames,chips,ntsc);
done:
#ifdef RMT_COMPARE_STORES
    if (bus) fclose(bus);
#endif
#ifdef RMT_COMPARE_PLAYER
    sauti_legacy_decoder_close(&player);
#endif
    if (d) maktabasauti_decoder_close(d);
    if (registry) maktabasauti_registry_destroy(registry);
    return fclose(f) || !ok;
}
