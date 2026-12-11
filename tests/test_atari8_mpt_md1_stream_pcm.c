#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream_pcm.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void drain(Atari8MptPcm *audio)
{
    int16_t pcm[37][2];size_t n;Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,pcm,37,&n);}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);
}
static void reject(unsigned operation,Atari8MptResult expected,Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *schedule,Atari8MptMd1PcmPoint point)
{
    Atari8MptMd1PcmStream state=*s;Atari8MptMd1Player player=*p;Atari8MptPcm audio=*a;
    union {Atari8MptMd1PlayFrame play;Atari8MptMd1PcmSlice slice;Atari8MptSamplerInitFrame init;uint64_t cycle;} out,guard;
    memset(&out,0xa5,sizeof out);guard=out;Atari8MptResult r;
    switch(operation){
    case 0:r=atari8_mpt_md1_stream_pcm_next(s,p,a,&out.slice);break;
    case 1:r=atari8_mpt_md1_stream_pcm_park(s,p,a,point,&out.cycle);break;
    case 2:r=atari8_mpt_md1_stream_pcm_play(s,p,a,bass,schedule,NULL,&out.play);break;
    case 3:r=atari8_mpt_md1_stream_pcm_loop(s,p,a,0xbcd,&out.cycle);break;
    default:r=atari8_mpt_md1_stream_pcm_init(s,p,a,0xbcd,a->cycle,&out.init);break;
    }
    if(r!=expected)fprintf(stderr,"operation=%u point=%u cycle=%llu result=%u expected=%u\n",operation,(unsigned)point,(unsigned long long)audio.cycle,(unsigned)r,(unsigned)expected);
    CHECK(r==expected&&!memcmp(s,&state,sizeof state)&&!memcmp(p,&player,sizeof player)&&
        !memcmp(a,&audio,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256];size_t ms=mpt_md1_control_music(music,true),bs=mpt_md1_fixture_bank(bytes,2);
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)(i+1);hi[i]=(uint8_t)(255u-i);}
    Atari8MptBassTable bass={lo,hi,256};unsigned cases=0,parks=0,loops=0,stops=0,late_retries=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned point=ATARI8_MD1_PCM_J7;point<=ATARI8_MD1_PCM_BYTE;++point)
    for(unsigned refresh=0;refresh<2;++refresh){
        Atari8Mpt module;Atari8MptBank bank;Atari8MptMd1Player player;Atari8MptPcm audio;Atari8MptMd1PcmStream state={0};
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_open(&audio,192000,false,true,false)==ATARI8_MPT_OK);
        Atari8MptSamplerInitFrame init;CHECK(atari8_mpt_md1_stream_pcm_init_timed(&state,&player,&audio,0xbcd,0,refresh!=0,&init)==ATARI8_MPT_OK);
        reject(0,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,NULL,(Atari8MptMd1PcmPoint)point);drain(&audio);
        bool stop=false;
        for(unsigned call=0;!stop;++call){
            CHECK(call<64);Atari8MptMd1PlaySchedule schedule={{audio.cycle,0,0x503,0x9ff,0xaff,refresh!=0},{&bank,0x3000},0};
            Atari8MptMd1PlaySchedule bad=schedule;bad.play.refresh=!schedule.play.refresh;
            reject(2,ATARI8_MPT_UNSUPPORTED,&state,&player,&audio,&bass,&bad,(Atari8MptMd1PcmPoint)point);
            bad=schedule;bad.entry_stall=1;
            reject(2,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,&bad,(Atari8MptMd1PcmPoint)point);
            Atari8MptPcm exhausted=audio;exhausted.position=UINT64_MAX;exhausted.pcm.phase=exhausted.pcm.clock_units-1;
            reject(2,ATARI8_MPT_LIMIT,&state,&player,&exhausted,&bass,&schedule,(Atari8MptMd1PcmPoint)point);
            Atari8MptMd1Player preview=player;Atari8MptMd1PlayerFrame predicted;const uint8_t zero[4]={0};
            CHECK(atari8_mpt_md1_player_step(&preview,zero,&bass,&predicted)==ATARI8_MPT_OK);
            if(state.point==ATARI8_MD1_PCM_HALF&&predicted.triggered&&!preview.sampler.active){
                reject(2,ATARI8_MPT_UNSUPPORTED,&state,&player,&audio,&bass,&schedule,(Atari8MptMd1PcmPoint)point);++late_retries;
            }
            Atari8MptMd1PlayFrame frame;const uint8_t guest=0x9b;
            CHECK(atari8_mpt_md1_stream_pcm_play(&state,&player,&audio,&bass,&schedule,&guest,&frame)==ATARI8_MPT_OK);
            CHECK(state.clock.refresh==(refresh!=0));
            stop=frame.frame.music.control.stopped;stops+=stop;drain(&audio);
            reject(2,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,&schedule,(Atari8MptMd1PcmPoint)point);
            for(unsigned step=0;;++step){
                CHECK(step<2048);Atari8MptMd1PcmSlice slice;
                if(state.clock.remaining){exhausted=audio;exhausted.position=UINT64_MAX;exhausted.pcm.phase=exhausted.pcm.clock_units-1;
                    reject(0,ATARI8_MPT_LIMIT,&state,&player,&exhausted,&bass,NULL,(Atari8MptMd1PcmPoint)point);}
                Atari8MptResult r=atari8_mpt_md1_stream_pcm_next(&state,&player,&audio,&slice);
                if(r==ATARI8_MPT_EOF){
                    reject(0,ATARI8_MPT_EOF,&state,&player,&audio,&bass,NULL,(Atari8MptMd1PcmPoint)point);
                    if(stop)break;
                    uint64_t cycle;CHECK(atari8_mpt_md1_stream_pcm_loop(&state,&player,&audio,0xbcd,&cycle)==ATARI8_MPT_OK);
                    ++loops;drain(&audio);break;
                }
                CHECK(r==ATARI8_MPT_OK);drain(&audio);
                reject(1,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,NULL,ATARI8_MD1_PCM_ENTRY);
                if(!stop&&slice.has_write){
                    uint64_t cycle;r=atari8_mpt_md1_stream_pcm_park(&state,&player,&audio,(Atari8MptMd1PcmPoint)point,&cycle);
                    if(r==ATARI8_MPT_OK){++parks;drain(&audio);
                        reject(0,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,NULL,(Atari8MptMd1PcmPoint)point);
                        reject(1,ATARI8_MPT_BAD_FORMAT,&state,&player,&audio,&bass,NULL,(Atari8MptMd1PcmPoint)point);break;}
                    CHECK(r==ATARI8_MPT_UNSUPPORTED||r==ATARI8_MPT_EOF);
                }
            }
        }
        uint64_t cycle;CHECK(atari8_mpt_md1_stream_pcm_loop(&state,&player,&audio,0xbcd,&cycle)==ATARI8_MPT_OK);drain(&audio);
        Atari8MptMd1PlaySchedule ended={{audio.cycle,0,0x503,0x9ff,0xaff,refresh!=0},{&bank,0x3000},0};
        reject(2,ATARI8_MPT_EOF,&state,&player,&audio,&bass,&ended,(Atari8MptMd1PcmPoint)point);
        ++cases;
    }
    CHECK(stops==cases&&parks&&loops&&late_retries);
    printf("PASS: native MD1 stream PCM: %u configurations, %u checkpoints, %u K1 loops, %u missing-byte retries; INIT, raw/refresh, all seven resume points, STOP tails, queue ownership and atomic late queue/argument failures\n",cases,parks,loops,late_retries);
    return 0;
}
