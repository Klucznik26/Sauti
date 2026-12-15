#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include "sap_covox_fixture.h"
#include <stdlib.h>
#include <limits.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {int16_t frames[8192][2];size_t count;} Capture;
static void capture(void *context,const int16_t frame[2])
{Capture *c=context;CHECK(c->count<8192);memcpy(c->frames[c->count++],frame,2*sizeof *frame);}
static int16_t rounded(double x)
{return x>=32767?32767:x<=-32768?-32768:(int16_t)(x>=0?x+0.5:x-0.5);}
/* Independent rational-time area model. No production PCM feed is used to
 * compute the expected values, including negative areas and final clipping. */
static void signed_integrator(void)
{
    const unsigned rates[]={8000,44100,192000};
    const int32_t values[]={INT32_MIN,-131070,-65535,-32799,0,32544,65535,131070,INT32_MAX};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned ri=0;ri<3;++ri)
    for(unsigned dc=0;dc<2;++dc)for(unsigned channels=1;channels<=2;++channels){
        Atari8Pcm p;CHECK(ntsc?atari8_pcm_init_ntsc_exact(&p,rates[ri],channels,dc):atari8_pcm_init(&p,1773447,rates[ri],channels,dc));
        uint32_t phase=0;int64_t area[2]={0};double previous[2]={0},state[2]={0};
        for(unsigned cycle=0;cycle<18000;++cycle){
            int32_t in[2]={values[(cycle/71u)%9u],values[(cycle/43u+4u)%9u]};int16_t got[2]={123,456},expected[2]={0};
            unsigned used=p.clock_units-phase;if(used>p.cycle_units)used=p.cycle_units;
            for(unsigned ch=0;ch<channels;++ch)area[ch]+=(int64_t)in[ch]*used;
            phase+=used;bool ready=phase==p.clock_units;
            if(ready){
                for(unsigned ch=0;ch<channels;++ch){
                    double x=(double)area[ch]*32767.0/((double)p.clock_units*65535.0),y=x;
                    if(dc){double alpha=(double)rates[ri]/(rates[ri]+125.66370614359173);y=alpha*(state[ch]+x-previous[ch]);state[ch]=y;previous[ch]=x;}
                    expected[ch]=rounded(y);area[ch]=(int64_t)in[ch]*(p.cycle_units-used);
                }
                phase=p.cycle_units-used;
            }
            CHECK(atari8_pcm_feed_s32(&p,in,got)==ready&&p.phase==phase);
            if(ready)CHECK(got[0]==expected[0]&&got[1]==expected[1]);
            else CHECK(got[0]==123&&got[1]==456);
        }
        ++cases;
    }
    printf("PASS: signed PCM: %u configurations, 432000 clocks, full int32 inputs, fractional PAL/NTSC, DC, clipping\n",cases);
}
static void bus(void)
{
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned nonlinear=0;nonlinear<2;++nonlinear)
    for(unsigned tone=0;tone<4;++tone)for(unsigned profile=0;profile<2;++profile){
        Atari8Machine m;Capture c={0};CHECK(atari8_machine_init(&m,ntsc,true,48000,false,capture,&c));
        m.console_latch=tone==3?0:8;
        m.sap_host_scheduled=profile==0;m.sap_continuous=profile==1;m.sap_covox=true;m.nonlinear_mix=nonlinear;
        for(unsigned i=0;i<4;++i)CHECK(m.covox[i]==128);
        for(unsigned ch=0;ch<2;++ch)for(unsigned v=0;v<(tone==3?4u:tone*2u);++v)CHECK(atari8_core_write(&m.core,(uint16_t)(0xd201+16*ch+2*v),0x1f));
        Atari8Pcm expected=m.pcm;uint8_t dac[4]={128,128,128,128};unsigned writes=0,edges=0;
        Capture ref={0};
        for(unsigned cycle=0;cycle<12000;++cycle){
            int32_t levels[2];
            for(unsigned ch=0;ch<2;++ch){int sum=(int)dac[ch?1:0]+dac[ch?2:3]-256;
                unsigned level=tone==3?60u:tone*30u;
                int scaled=sum*131070;levels[ch]=(nonlinear?atari8_pokey_curve[level]:(int32_t)level*65535/60)+(tone==3?8738:0)+(scaled+(scaled<0?-511:511))/1023;}
            int16_t frame[2];if(atari8_pcm_feed_s32(&expected,levels,frame))capture(&ref,frame);
            unsigned h=cycle%114u;
            if(cycle%17u==0&&!(profile==0&&h>=25&&h<=57&&(h-25)%4==0)){
                unsigned reg=(cycle/17u)%4u;uint8_t value=(uint8_t)(cycle/17u);
                uint16_t address=(uint16_t)(0xd600u+4u*((cycle/68u)%64u)+reg);
                m.ram[address]=0x5a;m.cpu.write(m.cpu.bus,address,value);++writes;edges+=dac[reg]!=value;dac[reg]=value;
                CHECK(m.ram[address]==0x5a); /* DAC latch is not a RAM write. */
            }else CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK);
            CHECK(m.master_cycles==cycle+1u&&m.status==ATARI8_MACHINE_OK);
            CHECK(!memcmp(m.covox,dac,4)&&m.pcm.phase==expected.phase&&m.pcm.area[0]==expected.area[0]&&m.pcm.area[1]==expected.area[1]);
        }
        CHECK(c.count==ref.count&&!memcmp(c.frames,ref.frames,c.count*sizeof c.frames[0]));
        CHECK(m.sap_covox_writes==writes&&m.sap_covox_edges==edges);
        for(unsigned mirror=0;mirror<256;++mirror){uint16_t address=(uint16_t)(0xd600+mirror);
            m.ram[address]=(uint8_t)(mirror^0x5a);CHECK(m.cpu.read(m.cpu.bus,address)==(uint8_t)(mirror^0x5a));}
        CHECK(!memcmp(m.covox,dac,4)&&m.sap_covox_writes==writes&&m.sap_covox_edges==edges);++cases;
    }
    Atari8Machine disabled;CHECK(atari8_machine_init(&disabled,false,false,48000,false,NULL,NULL));
    disabled.cpu.write(disabled.cpu.bus,0xd600,1);CHECK(disabled.status==ATARI8_MACHINE_OK&&!disabled.sap_covox_writes&&disabled.covox[0]==128);
    printf("PASS: COVOX bus/mix: %u configurations, 384000 clocks, mirrors, channel sums, old-level write slot, midpoint, POKEY/GTIA peaks and opt-in isolation\n",cases);
}
static void headers(void)
{
    uint8_t bytes[512];size_t size=sap_covox_fixture(bytes,'B',0,false,true);
    Atari8SapbInfo info,before;memset(&before,0xa5,sizeof before);info=before;
    char *tag=strstr((char *)bytes,"COVOX D600");CHECK(tag);
    tag[9]='1';CHECK(atari8_sapb_parse(bytes,size,&info)==ATARI8_SAPB_UNSUPPORTED&&!memcmp(&info,&before,sizeof info));
    tag[9]='G';CHECK(atari8_sapb_parse(bytes,size,&info)==ATARI8_SAPB_BAD_FORMAT&&!memcmp(&info,&before,sizeof info));
    tag[9]='0';size_t offset=(size_t)(tag-(char *)bytes);memmove(bytes+offset+12,bytes+offset,size-offset);memcpy(bytes+offset,"COVOX D600\r\n",12);
    CHECK(atari8_sapb_parse(bytes,size+12,&info)==ATARI8_SAPB_BAD_FORMAT&&!memcmp(&info,&before,sizeof info));
    puts("PASS: COVOX header guards: unsupported address, malformed number, duplicate tag, atomic errors");
}
static void streams(const char *directory)
{
    unsigned cases=0;const char types[]="BCDS";const unsigned rates[]={8000,48000};
    for(unsigned type=0;type<4;++type)for(unsigned dac=0;dac<4;++dac)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned sound=0;sound<2;++sound){
        uint8_t bytes[512];size_t size=sap_covox_fixture(bytes,types[type],dac,ntsc,sound);CHECK(size);
        if(directory){char path[1024];CHECK(snprintf(path,sizeof path,"%s/%c-%u-%u-%u.sap",directory,types[type],dac,ntsc,sound)>0);
            FILE *f=fopen(path,"wb");CHECK(f&&fwrite(bytes,1,size,f)==size&&!fclose(f));}
        Atari8SapbInfo info;CHECK(atari8_sapb_parse(bytes,size,&info)==ATARI8_SAPB_OK&&info.covox&&info.stereo);
        for(unsigned ri=0;ri<2;++ri){
            Atari8SapStream *s=NULL;CHECK(atari8_sap_stream_open(&s,bytes,size,-1,rates[ri],true,false)==ATARI8_SAPB_OK);
            CHECK(atari8_sap_stream_info(s)->channels==2&&atari8_sap_stream_info(s)->selected_song==1);
            int16_t pcm[4096][2],again[4096][2];size_t total=0,n;
            Atari8SapbResult r;do{r=atari8_sap_stream_read(s,pcm+total,37,&n);total+=n;CHECK(total<=4096);}while(r==ATARI8_SAPB_OK);
            CHECK(r==ATARI8_SAPB_EOF&&total==rates[ri]*80u/1000u);
            unsigned active=0,side=(dac==0||dac==3)?0u:1u;
            for(size_t i=0;i<total;++i){CHECK(pcm[i][1u-side]==0);active+=pcm[i][side]!=0;}
            CHECK(sound?active>total/2u:!active);
            CHECK(atari8_sap_stream_reset(s)==ATARI8_SAPB_OK);
            CHECK(atari8_sap_stream_read(s,again,total,&n)==ATARI8_SAPB_OK&&n==total&&!memcmp(pcm,again,total*sizeof pcm[0]));
            size_t target=total/2;CHECK(atari8_sap_stream_seek(s,target)==ATARI8_SAPB_OK);
            CHECK(atari8_sap_stream_read(s,again,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm+target,again,n*sizeof pcm[0]));
            CHECK(atari8_sap_stream_seek(s,total+1)==ATARI8_SAPB_BAD_FORMAT&&atari8_sap_stream_tell(s)==target+37);
            CHECK(atari8_sap_stream_read(s,again,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm+target+37,again,n*sizeof pcm[0]));
            atari8_sap_stream_close(s);++cases;
        }
    }
    printf("PASS: COVOX streams: %u configurations, B/C/D/S, D600 header stereo, DAC routing/mirrors, two rates, PAL/NTSC, midpoint silence, reset/seek/failed seek and TIME EOF\n",cases);
}
int main(int argc,char **argv){CHECK(argc==1||argc==2);signed_integrator();bus();headers();streams(argc==2?argv[1]:NULL);return 0;}
