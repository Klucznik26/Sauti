#include "atari8_dac_reference.h"
#include "../src/decoders/retro/atari8/atari8_mpt_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_sampler.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static size_t render(Atari8MptPcm *s,int16_t out[128][2],size_t step)
{
    size_t total=0;
    for(;;){
        size_t got=999;CHECK(total+step<=128);
        Atari8MptResult r=atari8_mpt_pcm_read(s,out+total,step,&got);total+=got;
        if(r==ATARI8_MPT_EOF)break;
        CHECK(r==ATARI8_MPT_OK&&got==step);
    }
    CHECK(s->cycle==s->end_cycle&&s->position==s->end_position&&s->index==s->count);
    return total;
}
static size_t reference(Atari8Core *core,Atari8Pcm *pcm,bool nonlinear,
    uint64_t start,uint64_t end,const Atari8MptPcmEvent *events,size_t n,int16_t out[128][2])
{
    size_t i=0,total=0;
    /* Events at the seed cycle happen before its next integration interval. */
    while(i<n&&events[i].cycle==start){CHECK(atari8_core_write(core,events[i].address,events[i].value));i++;}
    for(uint64_t cycle=start;cycle<end;){
        uint8_t level[2];int16_t frame[2];atari8_core_levels(core,level);bool ready;
        if(nonlinear){uint16_t analog[2]={atari8_test_dac(&core->pokey[0]),core->stereo?atari8_test_dac(&core->pokey[1]):0};ready=atari8_pcm_feed_u16(pcm,analog,frame);}
        else ready=atari8_pcm_feed(pcm,level,frame);
        atari8_core_step(core,1);++cycle;
        while(i<n&&events[i].cycle==cycle){CHECK(atari8_core_write(core,events[i].address,events[i].value));i++;}
        if(ready){CHECK(total<128);out[total][0]=frame[0];out[total++][1]=frame[1];}
    }
    CHECK(i==n);return total;
}
static void md2_pcm(void)
{
    uint8_t music[4096],bytes[8224],volume[16];size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<16;i++)volume[i]=(uint8_t)(0x10u|i);
    const uint32_t rates[]={8000,44100,48000,192000};unsigned cases=0;uint64_t total_frames=0;
    for(unsigned rate=0;rate<4;rate++)for(unsigned ntsc=0;ntsc<2;ntsc++)
        for(unsigned dc=0;dc<2;dc++)for(unsigned nonlinear=0;nonlinear<2;nonlinear++){
            Atari8MptMd2Sampler sample;CHECK(atari8_mpt_md2_sampler_open(&sample,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_trigger(&sample.melody,0,256)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_drum_trigger(&sample.drum,1)==ATARI8_MPT_OK);
            Atari8MptPcm pcm;CHECK(atari8_mpt_pcm_open(&pcm,rates[rate],ntsc!=0,dc!=0,nonlinear!=0)==ATARI8_MPT_OK);
            Atari8Core core=pcm.core;Atari8Pcm scalar=pcm.pcm;
            Atari8MptMd2PairTiming timing={0,0x32f1,0x3339,0x30ff,ntsc!=0,true,false};
            unsigned stops=0,drum_ends=0;bool audible=false;
            for(unsigned pair=0;pair<520;pair++){
                Atari8MptMd2TimedPair f;CHECK(atari8_mpt_md2_sampler_next_timed(&sample,volume,NULL,&timing,&f)==ATARI8_MPT_OK);
                Atari8MptPcmEvent events[4];for(unsigned i=0;i<f.pair.write_count;i++)
                    events[i]=(Atari8MptPcmEvent){f.cycles[i],f.pair.writes[i].address,f.pair.writes[i].value};
                CHECK(atari8_mpt_pcm_queue(&pcm,events,f.pair.write_count,f.next_cycle)==ATARI8_MPT_OK);
                int16_t expected[128][2],actual[128][2];
                size_t n=reference(&core,&scalar,nonlinear!=0,timing.entry_cycle,f.next_cycle,events,f.pair.write_count,expected);
                size_t got=render(&pcm,actual,1u+pair%17u);CHECK(got==n&&!memcmp(expected,actual,n*sizeof actual[0]));
                CHECK(!memcmp(&pcm.core,&core,sizeof core)&&!memcmp(&pcm.pcm,&scalar,sizeof scalar));
                for(size_t i=0;i<n;i++){audible|=actual[i][0]!=0;CHECK(!actual[i][1]);}
                total_frames+=n;timing.entry_cycle=f.next_cycle;
                stops+=f.pair.melody[0].stopped+f.pair.melody[1].stopped;drum_ends+=f.pair.drum.ended;
            }
            CHECK(stops==1&&drum_ends==1&&audible&&!sample.drum.enabled&&!sample.melody.step);
            ++cases;
        }
    printf("PASS: native MD2 sampler PCM: %u configurations, %llu frames, fractional batch tails, scalar cycle trace, end DAC/drum and 8..192 kHz\n",cases,(unsigned long long)total_frames);
}
static void guards(void)
{
    Atari8MptPcm s,saved;CHECK(atari8_mpt_pcm_open(&s,8000,false,true,true)==ATARI8_MPT_OK);saved=s;
    CHECK(atari8_mpt_pcm_open(&s,7999,false,true,true)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));
    Atari8MptPcmEvent good[]={{0,0xd205,0x1f},{114,0xd207,0x18},{228,0xd205,0x10}};
    Atari8MptPcmEvent bad[3];
    for(unsigned which=0;which<5;which++){
        memcpy(bad,good,sizeof bad);size_t n=3;uint64_t end=300;
        if(which==0)bad[1].cycle=0;
        if(which==1)bad[1].address=0x2000;
        if(which==2)end=200;
        if(which==3)n=ATARI8_MPT_PCM_EVENTS+1u;
        const Atari8MptPcmEvent *p=which==4?NULL:bad;
        CHECK(atari8_mpt_pcm_queue(&s,p,n,end)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    }
    CHECK(atari8_mpt_pcm_queue(&s,good,3,300)==ATARI8_MPT_OK);saved=s;
    CHECK(atari8_mpt_pcm_queue(&s,NULL,0,301)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    size_t got=999;int16_t out[128][2];
    CHECK(atari8_mpt_pcm_read(&s,NULL,0,&got)==ATARI8_MPT_OK&&!got&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_pcm_read(&s,NULL,1,&got)==ATARI8_MPT_BAD_FORMAT&&!got&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_pcm_read(&s,out,SIZE_MAX,&got)==ATARI8_MPT_BAD_FORMAT&&!got&&!memcmp(&s,&saved,sizeof s));
    CHECK(render(&s,out,3)==1);saved=s;
    CHECK(atari8_mpt_pcm_read(&s,out,1,&got)==ATARI8_MPT_EOF&&!got&&!memcmp(&s,&saved,sizeof s));
    /* Retain fractional/DC/device state through an empty gap and snapshot. */
    Atari8MptPcm seeded;CHECK(atari8_mpt_pcm_seed(&seeded,&s.core,&s.pcm,s.cycle,s.nonlinear)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_queue(&s,NULL,0,414)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_queue(&seeded,NULL,0,414)==ATARI8_MPT_OK);
    int16_t again[128][2];size_t n=render(&s,out,1),m=render(&seeded,again,1);
    CHECK(n==m&&!memcmp(out,again,n*sizeof out[0])&&!memcmp(&s.pcm,&seeded.pcm,sizeof s.pcm));
    s.position=UINT64_MAX;saved=s;
    CHECK(atari8_mpt_pcm_queue(&s,NULL,0,s.cycle+1773447u)==ATARI8_MPT_LIMIT&&!memcmp(&s,&saved,sizeof s));
    puts("PASS: MPT timed PCM queue guards, atomic refusal, current-cycle writes, empty gaps and seed history");
}
int main(void){guards();md2_pcm();return 0;}
