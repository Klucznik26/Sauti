#include "../src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static size_t drain(Atari8MptPcm *s,int16_t pcm[1024][2],size_t chunk)
{
    size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+chunk<=1024);r=atari8_mpt_pcm_read(s,pcm+total,chunk,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);return total;
}
static void failure(Atari8MptMd1Player *s,Atari8MptPcm *audio,
    const Atari8MptBassTable *bass,const Atari8MptMd1PlaySchedule *schedule,Atari8MptResult expected)
{
    Atari8MptMd1Player saved=*s;Atari8MptPcm before=*audio;Atari8MptMd1PlayFrame out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md1_play_pcm_step(s,audio,bass,schedule,&out)==expected);
    CHECK(!memcmp(s,&saved,sizeof saved)&&!memcmp(audio,&before,sizeof before)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256];size_t bs=mpt_md1_fixture_bank(bytes,2);
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)(i+1);hi[i]=(uint8_t)(255u-i);}
    Atari8MptBassTable bass={lo,hi,256};const unsigned rates[]={8000,44100,192000};
    unsigned configs=0,stops=0,reads=0;uint64_t frames=0;
    for(unsigned variant=0;variant<2;++variant)for(unsigned mode=0;mode<2;++mode)
    for(unsigned timing=0;timing<3;++timing)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned rate=0;rate<3;++rate)for(unsigned nonlinear=0;nonlinear<2;++nonlinear){
        Atari8MptBank bank;Atari8Mpt module;size_t ms=mpt_md1_control_music(music,mode!=0);
        CHECK(atari8_mpt_bank_parse(bytes,bs,variant?ATARI8_MPT_D15:ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        Atari8MptMd1Player player[2];Atari8MptPcm audio[2];
        CHECK(atari8_mpt_md1_player_open(&player[0],&module,&bank,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_open(&audio[0],rates[rate],ntsc!=0,true,nonlinear!=0)==ATARI8_MPT_OK);
        Atari8MptMd1Player initial=player[0];Atari8MptPcm initial_audio=audio[0];
        player[1]=player[0];audio[1]=audio[0];
        Atari8MptMd1PlaySchedule schedule={{0,0,0x503,0x9ff,0xaff,timing==2},{&bank,0x30ff},timing==1?98u:0u};
        for(unsigned call=0;;++call){
            CHECK(call<64);schedule.play.entry_cycle=audio[0].cycle+13;
            if(player[0].sequence.playing){
                Atari8MptMd1PlaySchedule bad=schedule;bad.play.interval_end=schedule.play.entry_cycle+1;
                failure(&player[0],&audio[0],&bass,&bad,ATARI8_MPT_BAD_FORMAT);
                bad=schedule;bad.entry_stall=115;failure(&player[0],&audio[0],&bass,&bad,ATARI8_MPT_BAD_FORMAT);
                bad=schedule;bad.play.refresh=true;bad.entry_stall=1;
                failure(&player[0],&audio[0],&bass,&bad,ATARI8_MPT_UNSUPPORTED);
            }
            Atari8MptMd1Player before_player=player[0];Atari8MptPcm before_audio=audio[0];
            Atari8Core random_core=audio[0].core;uint64_t cursor=audio[0].cycle;
            Atari8MptMd1PlayFrame out[2];Atari8MptResult r=atari8_mpt_md1_play_pcm_step(&player[0],&audio[0],&bass,&schedule,&out[0]);
            CHECK(atari8_mpt_md1_play_pcm_step(&player[1],&audio[1],&bass,&schedule,&out[1])==r);
            if(r==ATARI8_MPT_EOF)break;
            CHECK(r==ATARI8_MPT_OK&&!memcmp(&out[0],&out[1],sizeof out[0]));
            unsigned call_reads=0;
            for(int ch=3;ch>=0;--ch)if(out[0].random_cycle[ch]){
                CHECK(out[0].random_cycle[ch]>=cursor&&out[0].random_cycle[ch]<out[0].first_write_cycle);
                while(cursor<out[0].random_cycle[ch]){atari8_core_step(&random_core,1);++cursor;}
                uint8_t value;CHECK(atari8_core_read(&random_core,0xd20a,&value)&&value==out[0].random[ch]);++reads;++call_reads;
            }
            if(call_reads){
                Atari8MptPcm exhausted=before_audio;exhausted.position=UINT64_MAX;
                failure(&before_player,&exhausted,&bass,&schedule,ATARI8_MPT_LIMIT);
                Atari8MptMd1PlaySchedule overflowing=schedule;
                uint64_t duration=out[0].return_cycle-schedule.play.entry_cycle;
                CHECK(duration>114u);
                uint64_t late=UINT64_MAX-duration+114u;
                late-=(late%114u+114u-schedule.play.entry_cycle%114u)%114u;
                overflowing.play.entry_cycle=late;
                failure(&before_player,&before_audio,&bass,&overflowing,ATARI8_MPT_LIMIT);
            }
            CHECK(out[0].first_write_cycle==out[0].writes[0].cycle&&out[0].return_cycle==audio[0].end_cycle);
            for(unsigned i=0;i<out[0].frame.music.write_count;++i){
                CHECK(out[0].writes[i].cycle<out[0].return_cycle);
                if(i)CHECK(out[0].writes[i].cycle>out[0].writes[i-1].cycle);
            }
            failure(&player[0],&audio[0],&bass,&schedule,ATARI8_MPT_BAD_FORMAT);
            int16_t pcm[2][1024][2];size_t n=drain(&audio[0],pcm[0],1),m=drain(&audio[1],pcm[1],257);
            CHECK(n==m&&!memcmp(pcm[0],pcm[1],n*sizeof pcm[0][0]));frames+=n;
            CHECK(!memcmp(&audio[0].core,&audio[1].core,sizeof audio[0].core)&&!memcmp(&audio[0].pcm,&audio[1].pcm,sizeof audio[0].pcm));
            stops+=out[0].frame.music.control.stopped;
        }
        player[0]=initial;audio[0]=initial_audio;player[0].sequence.call_limit=1;
        schedule.play.entry_cycle=0;schedule.play.interval_end=5000;
        Atari8MptMd1PlayFrame out;int16_t pcm[1024][2];
        CHECK(atari8_mpt_md1_play_pcm_step(&player[0],&audio[0],&bass,&schedule,&out)==ATARI8_MPT_OK&&audio[0].end_cycle==5000);
        (void)drain(&audio[0],pcm,257);schedule.play.entry_cycle=audio[0].cycle;schedule.play.interval_end=0;
        failure(&player[0],&audio[0],&bass,&schedule,ATARI8_MPT_LIMIT);
        player[0]=initial;audio[0]=initial_audio;schedule.play.entry_cycle=0;audio[0].position=UINT64_MAX;
        failure(&player[0],&audio[0],&bass,&schedule,ATARI8_MPT_LIMIT);
        audio[0]=initial_audio;schedule.play.entry_cycle=UINT64_MAX-8;
        failure(&player[0],&audio[0],&bass,&schedule,ATARI8_MPT_LIMIT);
        Atari8Mpt finite=module;finite.track_length[0]=2;
        CHECK(atari8_mpt_md1_player_open(&player[0],&finite,&bank,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&player[0].sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        audio[0]=initial_audio;
        for(unsigned call=0;;++call){
            CHECK(call<64);schedule.play.entry_cycle=audio[0].cycle;
            Atari8MptMd1Player before=player[0];Atari8MptPcm saved=audio[0];memset(&out,0xa5,sizeof out);Atari8MptMd1PlayFrame guard=out;
            Atari8MptResult r=atari8_mpt_md1_play_pcm_step(&player[0],&audio[0],&bass,&schedule,&out);
            if(r==ATARI8_MPT_EOF){CHECK(player[0].sequence.end_reason==ATARI8_MPT_ENDED_TRACK0&&!memcmp(&audio[0],&saved,sizeof saved)&&
                !memcmp(&out,&guard,sizeof out)&&!memcmp(&player[0].instrument,&before.instrument,sizeof before.instrument)&&
                !memcmp(&player[0].sampler,&before.sampler,sizeof before.sampler));break;}
            CHECK(r==ATARI8_MPT_OK);(void)drain(&audio[0],pcm,257);
        }
        ++configs;
    }
    CHECK(stops==configs&&reads);
    printf("PASS: native MD1 whole PLAY PCM: %u configurations, %llu frames, %u scalar-checked own RANDOM reads; D8/D15, PAL/exact NTSC, raw/refresh/RDY, chunking, STOP/finite EOF, idle tails and atomic errors\n",configs,(unsigned long long)frames,reads);
    return 0;
}
