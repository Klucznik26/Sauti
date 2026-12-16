#include "../src/decoders/retro/atari8/atari8_mpt_play_pcm.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static size_t drain(Atari8MptPcm *audio,int16_t pcm[8192][2],size_t chunk)
{
    size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+chunk<=8192);r=atari8_mpt_pcm_read(audio,pcm+total,chunk,&n);total+=n;}
    while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);return total;
}
static void failure(Atari8MptEngine *engine,Atari8MptControlClock *clock,
    Atari8MptPcm *audio,const Atari8MptPlaySchedule *schedule,Atari8MptResult expected)
{
    Atari8MptEngine saved=*engine;Atari8MptControlClock c=*clock;Atari8MptPcm a=*audio;
    Atari8MptPlayFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_play_pcm_step(engine,clock,audio,NULL,schedule,&out)==expected);
    CHECK(!memcmp(engine,&saved,sizeof saved)&&!memcmp(clock,&c,sizeof c)&&
        !memcmp(audio,&a,sizeof a)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t bytes[4096],tracks[4][8];const uint8_t pattern[]={0x40,10};
    const uint8_t *patterns[4]={pattern,pattern,pattern,pattern};const size_t sizes[4]={2,2,2,2};
    for(unsigned ch=0;ch<4;++ch){for(unsigned i=0;i<6;i+=2){tracks[ch][i]=(uint8_t)ch;tracks[ch][i+1]=0;}tracks[ch][6]=254;tracks[ch][7]=0;}
    size_t size=mpt_sequence_fixture(bytes,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
    uint8_t *p=bytes+(module.instruments[0].data-bytes);
    for(unsigned i=0;i<32;i+=2){p[i]=0xaf;p[i+1]=7;}p[40]=255;
    unsigned configurations=0,reads=0,stops=0;uint64_t frames=0;
    const unsigned rates[]={8000,44100,192000};
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned variant=0;variant<4;++variant)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned rate=0;rate<3;++rate)for(unsigned nonlinear=0;nonlinear<2;++nonlinear){
        module.variant=(Atari8MptVariant)variant;
        Atari8MptEngine e[2];Atari8MptControlClock clocks[2]={{0},{0}};Atari8MptPcm audio[2];
        for(unsigned j=0;j<2;++j){
            CHECK(atari8_mpt_engine_open_mode0(&e[j],&module,0,100)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_pcm_open(&audio[j],rates[rate],ntsc,true,nonlinear)==ATARI8_MPT_OK);
        }
        Atari8MptPlaySchedule schedule={0,1,0x503,0x9c6,0xa05,refresh!=0};
        failure(&e[0],&clocks[0],&audio[0],&schedule,ATARI8_MPT_BAD_FORMAT);
        for(unsigned call=0;;++call){
            CHECK(call<100);
            schedule.entry_cycle=audio[0].cycle+13u;
            schedule.interval_end=schedule.entry_cycle+(variant==ATARI8_MPT_MPD?156u:312u)*114u;
            if(e[0].sequence.playing){
                Atari8MptPlaySchedule short_interval=schedule;
                short_interval.interval_end=schedule.entry_cycle+1u;
                failure(&e[0],&clocks[0],&audio[0],&short_interval,ATARI8_MPT_BAD_FORMAT);
            }
            Atari8Core core=audio[0].core;uint64_t cursor=audio[0].cycle;
            Atari8MptPlayFrame out[2];
            Atari8MptResult r=atari8_mpt_play_pcm_step(&e[0],&clocks[0],&audio[0],NULL,&schedule,&out[0]);
            CHECK(atari8_mpt_play_pcm_step(&e[1],&clocks[1],&audio[1],NULL,&schedule,&out[1])==r);
            if(r==ATARI8_MPT_EOF)break;
            CHECK(r==ATARI8_MPT_OK&&!memcmp(out,out+1,sizeof out[0]));
            CHECK(out[0].return_cycle<=schedule.interval_end);
            for(int ch=3;ch>=0;--ch)if(out[0].random_cycle[ch]){
                while(cursor<out[0].random_cycle[ch]){atari8_core_step(&core,1);++cursor;}
                uint8_t random;CHECK(atari8_core_read(&core,0xd20a,&random)&&random==out[0].random[ch]);++reads;
            }
            failure(&e[0],&clocks[0],&audio[0],&schedule,ATARI8_MPT_BAD_FORMAT);
            int16_t pcm[2][8192][2];size_t n=drain(&audio[0],pcm[0],1),m=drain(&audio[1],pcm[1],257);
            CHECK(n==m&&!memcmp(pcm[0],pcm[1],n*sizeof pcm[0][0]));
            CHECK(!memcmp(&audio[0].core,&audio[1].core,sizeof core)&&
                !memcmp(&audio[0].pcm,&audio[1].pcm,sizeof audio[0].pcm));frames+=n;
            if(out[0].frame.control.stopped){CHECK(out[0].frame.write_count==9&&clocks[0].sample_owner==0);++stops;}
        }
        CHECK(!memcmp(&e[0],&e[1],sizeof e[0]));++configurations;
        /* Reopen after STOP/EOF reproduces the first queued call exactly. */
        Atari8MptPlayFrame first[2];schedule.entry_cycle=0;schedule.interval_end=0;
        for(unsigned j=0;j<2;++j){
            CHECK(atari8_mpt_engine_open_mode0(&e[j],&module,0,1)==ATARI8_MPT_OK);clocks[j]=(Atari8MptControlClock){0};
            CHECK(atari8_mpt_pcm_open(&audio[j],rates[rate],ntsc,true,nonlinear)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_play_pcm_step(&e[j],&clocks[j],&audio[j],NULL,&schedule,&first[j])==ATARI8_MPT_OK);
            int16_t pcm[8192][2];(void)drain(&audio[j],pcm,257);
        }
        CHECK(!memcmp(first,first+1,sizeof first[0]));
        schedule.entry_cycle=audio[0].cycle;failure(&e[0],&clocks[0],&audio[0],&schedule,ATARI8_MPT_LIMIT);
        CHECK(atari8_mpt_engine_open_mode0(&e[0],&module,0,1)==ATARI8_MPT_OK);clocks[0]=(Atari8MptControlClock){0};
        audio[0].cycle=audio[0].end_cycle=UINT64_MAX-8u;schedule.entry_cycle=audio[0].cycle;
        failure(&e[0],&clocks[0],&audio[0],&schedule,ATARI8_MPT_LIMIT);
    }
    CHECK(reads&&stops==configurations);
    printf("PASS: native MPT/MPD/MD1/MD2 mode-0 PLAY PCM: %u configurations, %llu frames, %u scalar-checked RANDOM reads, grid gaps, chunk/reset/STOP/EOF, rollback and overflow\n",
        configurations,(unsigned long long)frames,reads);return 0;
}
