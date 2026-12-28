/* Diagnostic PAL mono SAP B only. Feed both lanes of an external ASAP
 * mixer from a single native run. Never feed its outputs back to Sauti. */
#include "atari8_sapb.h"
#include "rational.c"
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"PCM path failure at %d\n",__LINE__);exit(2);} } while(0)
static Atari8Sapb sap;
static PokeyPair mixer;
static int ticks,previous,level;
static size_t native_count,reference_count,limit;
static int16_t (*frames)[3];
static void capture(void *ctx,const int16_t frame[2])
{
    (void)ctx;
    if(native_count<limit)frames[native_count++][0]=frame[0];
}
static void flush_block(void)
{
    uint8_t bytes[4*1024];
    int n=PokeyPair_EndFrame(&mixer,ticks);
    REQUIRE(n>0&&n<=1024);
    REQUIRE(PokeyPair_Generate(&mixer,bytes,0,n,ASAPSampleFormat_S16_L_E)==n);
    for(int i=0;i<n&&reference_count<limit;++i,++reference_count)
        for(int ch=0;ch<2;++ch){
            const uint8_t *b=bytes+4*i+2*ch;
            frames[reference_count][ch+1]=(int16_t)(b[0]+256*b[1]);
        }
    PokeyPair_StartFrame(&mixer);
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
    REQUIRE(atari8_sapb_open_mode(&sap,data,size,atoi(argv[2]),44100,capture,NULL,false)==ATARI8_SAPB_OK);
    REQUIRE(sap.info.type=='B'&&!sap.info.stereo&&!sap.info.ntsc&&!sap.machine.sap_covox);
    limit=strtoul(argv[3],NULL,10);
    REQUIRE(limit>=44100&&limit<=44100*300);
    frames=calloc(limit,sizeof *frames);REQUIRE(frames);
    PokeyPair_Construct(&mixer);
    PokeyPair_Initialize(&mixer,false,true,44100);
    while(native_count<limit)REQUIRE(atari8_sapb_interval(&sap)==ATARI8_SAPB_OK&&!sap.missed_intervals);
    if(reference_count<limit)flush_block();
    REQUIRE(reference_count==limit&&fwrite(frames,sizeof *frames,limit,stdout)==limit);
    PokeyPair_Destruct(&mixer);
    free(frames);
    return fflush(stdout)!=0;
}
