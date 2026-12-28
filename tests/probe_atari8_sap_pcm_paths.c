/* Diagnostic PAL mono SAP B only. Feed both lanes of an external ASAP
 * mixer from a single native run. Never feed its outputs back to Sauti. */
#include "atari8_sapb.h"
#include "rational.c"
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"PCM path failure at %d\n",__LINE__);exit(2);} } while(0)
static Atari8Sapb sap;
static PokeyPair mixer,replay,frozen;
static int init_poly;
static uint64_t origin;
static void finish_replay(int cycles)
{
    PokeyPair_EndFrame(&replay,cycles);
    for(int i=0;i<4;i++){
        PokeyChannel_EndFrame(&replay.basePokey.channels[i],cycles);
        PokeyChannel_EndFrame(&replay.extraPokey.channels[i],cycles);
    }
    origin+=cycles;
}
static int ticks,previous,level;
static size_t native_count,reference_count,limit;
static int16_t (*frames)[7];
static void write_event(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    (void)context;
    REQUIRE(cycle>=origin);
    if(!frames){
        while(cycle-origin>=312*114)finish_replay(312*114);
    }else REQUIRE(cycle-origin==(uint64_t)ticks);
    int offset=(int)(cycle-origin);
    bool release=!frames&&(address&15)==15&&replay.basePokey.init&&(value&3);
    PokeyPair_Poke(&replay,address&15,value,offset);
    /* Preserve an explicit SKCTL reseed, but omit EndFrame advances. */
    if(release)init_poly=replay.basePokey.polyIndex;
    if(frames){
        PokeyPair_Poke(&frozen,address&15,value,offset);
        PokeyPair_Poke(&frozen,(address&15)|16,value,offset);
    }
    PokeyPair_Poke(&replay,(address&15)|16,value,offset);
}
bool __real_atari8_machine_init(Atari8Machine *,bool,bool,uint32_t,bool,Atari8MachineSink,void *);
bool __wrap_atari8_machine_init(Atari8Machine *m,bool ntsc,bool stereo,uint32_t rate,
                                bool dc,Atari8MachineSink sink,void *context)
{
    REQUIRE(m==&sap.machine&&!stereo&&!ntsc&&rate==44100);
    if(!__real_atari8_machine_init(m,ntsc,stereo,rate,dc,sink,context))return false;
    m->observe_pokey_write=write_event;
    return true;
}
static void start_audio(void)
{
    uint64_t end=sap.machine.master_cycles;
    while(end-origin>=312*114)finish_replay(312*114);
    if(end>origin)finish_replay((int)(end-origin));
    /* Preserve oscillators, discard INIT audio and restart the sample clock.
     * The primary follows ASAP's INIT mute. The second runs continuously. */
    Pokey_Mute(&replay.basePokey,0);
    replay.sampleOffset=replay.remainder=0;
    for(int i=0;i<2;++i){
        Pokey *p=i?&replay.extraPokey:&replay.basePokey;
        p->trailing=p->deltaBufferLength;
        Pokey_StartFrame(p);
        Pokey_AddExternalDelta(p,&replay,0,p->sumDACOutputs);
        /* Clone the complete post-INIT state except for the polynomial
         * phase. Each chip retains its own allocated delta buffer. */
        Pokey *q=i?&frozen.extraPokey:&frozen.basePokey;
        int *buffer=q->deltaBuffer;
        REQUIRE(buffer&&p->deltaBufferLength==q->deltaBufferLength);
        *q=*p;
        q->deltaBuffer=buffer;
        memcpy(buffer,p->deltaBuffer,p->deltaBufferLength*sizeof *buffer);
        q->polyIndex=init_poly;
    }
}
static void capture(void *ctx,const int16_t frame[2])
{
    (void)ctx;
    if(native_count<limit)frames[native_count++][0]=frame[0];
}
static void store_pair(PokeyPair *pair,int n,int column)
{
    uint8_t bytes[4*1024];
    REQUIRE(pair->readySamplesEnd==n);
    REQUIRE(PokeyPair_Generate(pair,bytes,0,n,ASAPSampleFormat_S16_L_E)==n);
    for(int i=0;i<n&&reference_count+i<limit;++i)
        for(int ch=0;ch<2;++ch){
            const uint8_t *b=bytes+4*i+2*ch;
            frames[reference_count+i][column+ch]=(int16_t)(b[0]+256*b[1]);
        }
    PokeyPair_StartFrame(pair);
}
static void flush_block(void)
{
    int n=PokeyPair_EndFrame(&mixer,ticks);
    REQUIRE(n>0&&n<=1024);
    finish_replay(ticks);
    PokeyPair_EndFrame(&frozen,ticks);
    for(int i=0;i<4;i++){
        PokeyChannel_EndFrame(&frozen.basePokey.channels[i],ticks);
        PokeyChannel_EndFrame(&frozen.extraPokey.channels[i],ticks);
    }
    store_pair(&mixer,n,1);
    store_pair(&replay,n,3);
    store_pair(&frozen,n,5);
    reference_count+=(size_t)n<limit-reference_count?(size_t)n:limit-reference_count;
    ticks=0;
}
uint16_t __real_atari8_pcm_pokey_dac(const Atari8Pokey *);
uint16_t __wrap_atari8_pcm_pokey_dac(const Atari8Pokey *p)
{
    uint16_t dac=__real_atari8_pcm_pokey_dac(p);
    if(!frames)return dac; /* INIT is outside the PCM timeline. */
    REQUIRE(p==&sap.machine.core.pokey[0]&&(sap.machine.console_latch&8u));
    /* ASAP discards 14 low bits of each delta. Quantize absolute values
     * first to avoid accumulating rounding errors on falling edges. */
    int next=(dac*4092+32767)/65535;
    Pokey_AddExternalDelta(&mixer.basePokey,&mixer,ticks,(next-previous)*16384);
    previous=next;
    uint8_t levels[2];
    atari8_core_levels(&sap.machine.core,levels);
    REQUIRE(levels[0]<=60);
    if(levels[0]!=level)Pokey_AddDelta(&mixer.extraPokey,&mixer,ticks,levels[0]-level,false);
    level=levels[0];
    if(++ticks==312*114)flush_block();
    return dac;
}
int main(int argc,char **argv)
{
    static uint8_t data[1024*1024];
    REQUIRE(argc==4);
    FILE *f=fopen(argv[1],"rb");REQUIRE(f);
    size_t size=fread(data,1,sizeof data,f);
    REQUIRE(fgetc(f)==EOF&&!ferror(f)&&!fclose(f));
    PokeyPair_Construct(&replay);
    PokeyPair_Initialize(&replay,false,true,44100);
    PokeyPair_Construct(&frozen);
    PokeyPair_Initialize(&frozen,false,true,44100);
    init_poly=replay.basePokey.polyIndex;
    Pokey_Mute(&replay.basePokey,15);
    Pokey_Mute(&replay.extraPokey,0);
    REQUIRE(atari8_sapb_open_mode(&sap,data,size,atoi(argv[2]),44100,capture,NULL,false)==ATARI8_SAPB_OK);
    REQUIRE(sap.info.type=='B'&&!sap.info.stereo&&!sap.info.ntsc&&!sap.machine.sap_covox);
    limit=strtoul(argv[3],NULL,10);
    REQUIRE(limit>=44100&&limit<=44100*300);
    start_audio();
    fprintf(stderr,"init_cycles=%llu advanced=%d frozen=%d\n",
            (unsigned long long)origin,replay.basePokey.polyIndex,init_poly);
    frames=calloc(limit,sizeof *frames);REQUIRE(frames);
    PokeyPair_Construct(&mixer);
    PokeyPair_Initialize(&mixer,false,true,44100);
    while(native_count<limit)REQUIRE(atari8_sapb_interval(&sap)==ATARI8_SAPB_OK&&!sap.missed_intervals);
    if(reference_count<limit)flush_block();
    REQUIRE(reference_count==limit&&fwrite(frames,sizeof *frames,limit,stdout)==limit);
    PokeyPair_Destruct(&frozen);
    PokeyPair_Destruct(&replay);
    PokeyPair_Destruct(&mixer);
    free(frames);
    return fflush(stdout)!=0;
}
