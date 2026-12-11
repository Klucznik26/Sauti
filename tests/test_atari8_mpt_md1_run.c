#include "../src/decoders/retro/atari8/atari8_mpt_md1_run.h"
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {uint64_t hash,frames,calls,writes,steps,end;} Result;
static void drain(Atari8MptPcm *audio,size_t capacity,Result *result)
{
    int16_t pcm[37][2];size_t n;Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,pcm,capacity,&n);
        for(size_t i=0;i<n;++i){result->hash^=(uint16_t)pcm[i][0];result->hash*=UINT64_C(1099511628211);
            result->hash^=(uint16_t)pcm[i][1];result->hash*=UINT64_C(1099511628211);}
        result->frames+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);
}
static void reject(Atari8MptMd1Run *s,Atari8MptMd1Player *p,Atari8MptPcm *a,
    const Atari8MptBassTable *bass,const Atari8MptMd1PlaySchedule *profile,Atari8MptResult expected)
{
    Atari8MptMd1Run state=*s;Atari8MptMd1Player player=*p;Atari8MptPcm audio=*a;Atari8MptMd1RunFrame out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md1_run_next(s,p,a,bass,profile,NULL,NULL,&out)==expected);
    CHECK(!memcmp(&state,s,sizeof state)&&!memcmp(&player,p,sizeof player)&&!memcmp(&audio,a,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
}
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{(void)cycle;if(address>=256u)return false;*out=((const uint8_t *)context)[address];return true;}
static Result render(const Atari8Mpt *module,const Atari8MptBank *bank,
    const Atari8MptBassTable *bass,unsigned period,bool refresh,size_t capacity)
{
    uint8_t ram[256];for(unsigned i=0;i<256;++i)ram[i]=(uint8_t)(i^0x9bu);
    Atari8MptMd1Player player;Atari8MptPcm audio;Atari8MptMd1Run state;Result result={UINT64_C(14695981039346656037),0,0,0,0,0};
    CHECK(atari8_mpt_md1_player_open(&player,module,bank,0,64)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_open(&audio,48000,false,true,false)==ATARI8_MPT_OK);
    const unsigned commands[]={0,3,2,5};
    for(unsigned i=0;i<4;++i){unsigned cmd=commands[i];
        if(cmd==3||cmd==5){Atari8MptSamplerInitFrame frame;CHECK(atari8_mpt_sampler_init_queue(&audio,cmd,
            cmd==3?0x30:(bank->variant==ATARI8_MPT_D15),0xbcd,audio.cycle,refresh,&frame)==ATARI8_MPT_OK);}
        else{Atari8MptInitFrame frame;CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,cmd,module->load_address,0xbcd,audio.cycle,&frame)==ATARI8_MPT_OK);}
        drain(&audio,capacity,&result);
    }
    CHECK(atari8_mpt_md1_run_open(&state,bank,0xbcd,audio.cycle,audio.cycle+17u,period,refresh)==ATARI8_MPT_OK);
    Atari8MptMd1PlaySchedule profile={{0,0,0x503,0x9ff,0xaff,refresh},{bank,0x3000},0};
    Atari8MptMd1PlaySchedule bad=profile;bad.play.refresh=!refresh;reject(&state,&player,&audio,bass,&bad,ATARI8_MPT_UNSUPPORTED);
    bad=profile;bad.play.entry_cycle=1;reject(&state,&player,&audio,bass,&bad,ATARI8_MPT_BAD_FORMAT);
    bad=profile;bad.entry_stall=1;reject(&state,&player,&audio,bass,&bad,ATARI8_MPT_BAD_FORMAT);
    uint64_t deadline=state.next_play;
    for(unsigned i=0;;++i){
        CHECK(i<1000000&&state.next_play==deadline);Atari8MptMd1RunFrame frame;
        uint64_t entry=state.sampler.cycle;bool due=!state.music_stopped&&entry>=deadline;
        Atari8MptResult r=atari8_mpt_md1_run_next(&state,&player,&audio,bass,&profile,guest,ram,&frame);
        if(r==ATARI8_MPT_EOF){CHECK(state.sampler.returned&&state.music_stopped);break;}
        CHECK(r==ATARI8_MPT_OK&&frame.end_cycle==state.sampler.cycle&&audio.end_cycle==frame.end_cycle);
        CHECK(frame.is_music==due);if(frame.is_music)deadline+=(uint64_t)period*114u;
        ++result.steps;result.calls+=frame.is_music;result.writes+=!frame.is_music&&frame.instruction.has_write;
        if(i==0){reject(&state,&player,&audio,bass,&profile,ATARI8_MPT_BAD_FORMAT);}
        drain(&audio,capacity,&result);
    }
    reject(&state,&player,&audio,bass,&profile,ATARI8_MPT_EOF);result.end=audio.cycle;return result;
}
static void finite_eof(const Atari8MptBank *bank,const Atari8MptBassTable *bass)
{
    const uint8_t row[]={0x7f,1,0xfe},*patterns[]={row,row,row,row};
    const size_t sizes[]={sizeof row,sizeof row,sizeof row,sizeof row};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,1,2);
    Atari8Mpt module;CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    Atari8MptMd1Player player;Atari8MptPcm audio;Atari8MptMd1Run state;
    CHECK(atari8_mpt_md1_player_open(&player,&module,bank,0,9)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&player.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_open(&audio,48000,false,true,false)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_run_open(&state,bank,0xbcd,0,0,1,false)==ATARI8_MPT_OK);
    Atari8MptMd1PlaySchedule profile={{0,0,0x503,0x9ff,0xaff,false},{bank,0x3000},0};
    Atari8MptPcm exhausted=audio;exhausted.position=UINT64_MAX;exhausted.pcm.phase=exhausted.pcm.clock_units-1u;
    reject(&state,&player,&exhausted,bass,&profile,ATARI8_MPT_LIMIT);
    Atari8MptMd1Run late=state;Atari8MptPcm far=audio;
    late.sampler.cycle=late.next_play=far.cycle=far.end_cycle=UINT64_MAX-50u;
    reject(&late,&player,&far,bass,&profile,ATARI8_MPT_LIMIT);
    for(unsigned i=0;;++i){
        CHECK(i<10000);Atari8MptMd1Run saved=state;Atari8MptMd1Player before=player;Atari8MptPcm prior=audio;
        Atari8MptMd1RunFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
        Atari8MptResult r=atari8_mpt_md1_run_next(&state,&player,&audio,bass,&profile,NULL,NULL,&out);
        if(r==ATARI8_MPT_EOF){
            CHECK(!player.sequence.playing&&player.sequence.calls==8u&&player.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0);
            CHECK(!state.sampler.returned&&!state.music_stopped);
            CHECK(!memcmp(&state,&saved,sizeof saved)&&!memcmp(&audio,&prior,sizeof prior)&&!memcmp(&out,&guard,sizeof out));
            Atari8MptMd1Player other=player;other.sequence=before.sequence;CHECK(!memcmp(&other,&before,sizeof before));break;
        }
        CHECK(r==ATARI8_MPT_OK);Result ignored={0};drain(&audio,37,&ignored);
    }
    reject(&state,&player,&audio,bass,&profile,ATARI8_MPT_EOF);
}
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256];size_t ms=mpt_md1_control_music(music,false),bs=mpt_md1_fixture_bank(bytes,2);
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)(i+1u);hi[i]=(uint8_t)(255u-i);}
    Atari8MptBassTable bass={lo,hi,256};unsigned cases=0;uint64_t frames=0,writes=0,calls=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned period=37;period<=312;period+=275){
        Atari8Mpt module;Atari8MptBank bank;CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        Result a=render(&module,&bank,&bass,period,refresh!=0,1),b=render(&module,&bank,&bass,period,refresh!=0,37);
        CHECK(a.hash==b.hash&&a.frames==b.frames&&a.calls==b.calls&&a.steps==b.steps&&a.end==b.end&&a.writes==b.writes);
        CHECK(a.frames&&a.calls&&a.writes);frames+=a.frames;calls+=a.calls;writes+=a.writes;++cases;
    }
    Atari8MptBank bank;CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    finite_eof(&bank,&bass);
    Atari8MptMd1Run state,saved;memset(&state,0xa5,sizeof state);saved=state;
    CHECK(atari8_mpt_md1_run_open(&state,&bank,0xbcd,1,0,312,false)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&saved,&state,sizeof state));
    CHECK(atari8_mpt_md1_run_open(&state,&bank,0xbcd,0,0,0,false)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&saved,&state,sizeof state));
    printf("PASS: native automatic MD1 callback PCM: %u configurations, %llu calls, %llu DAC writes, %llu frames; chunk/reopen equality, explicit grid, STOP/finite EOF and atomic errors\n",
        cases,(unsigned long long)calls,(unsigned long long)writes,(unsigned long long)frames);
    return 0;
}
