#include "../src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static size_t drain(Atari8MptPcm *s,int16_t pcm[1024][2],size_t chunk)
{
    size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+chunk<=1024);r=atari8_mpt_pcm_read(s,pcm+total,chunk,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);return total;
}
static void failure(Atari8MptMd2Player *s,Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,
    const Atari8MptBassTable *bass,const Atari8MptMd2PlaySchedule *schedule,Atari8MptResult expected)
{
    Atari8MptMd2Player before=*s;Atari8MptPcm saved=*audio;Atari8MptMd2PlayFrame out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md2_play_pcm_step(s,audio,tables,bass,schedule,&out)==expected);
    CHECK(!memcmp(s,&before,sizeof before)&&!memcmp(audio,&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256],dac[256];size_t bs=mpt_md1_fixture_bank(bytes,2);
    Atari8MptBank bank;CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)(i+1);hi[i]=(uint8_t)(255-i);dac[i]=(uint8_t)(0x10|(i&15u));}
    Atari8MptMd2Tables tables={lo,hi,dac,256,256};Atari8MptBassTable bass={lo,hi,256};
    const unsigned rates[]={8000,44100,192000};unsigned configs=0,stops=0,random_reads=0;uint64_t frames=0;
    for(unsigned mode=0;mode<2;++mode)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)for(unsigned nonlinear=0;nonlinear<2;++nonlinear){
        Atari8Mpt module;size_t ms=mpt_md2_player_music(music,mode!=0);
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
        Atari8MptMd2Player player[2];Atari8MptPcm audio[2];
        CHECK(atari8_mpt_md2_player_open(&player[0],&module,&bank,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_open(&audio[0],rates[rate],ntsc!=0,true,nonlinear!=0)==ATARI8_MPT_OK);
        Atari8MptMd2PcmProfile profile={0xbcd,0xaff,refresh!=0};Atari8MptSamplerInitFrame init;
        CHECK(atari8_mpt_md2_pcm_init(&player[0],&audio[0],&tables,&profile,0,&init)==ATARI8_MPT_OK);
        int16_t pcm[2][1024][2];(void)drain(&audio[0],pcm[0],257);
        Atari8MptMd2Player initial=player[0];Atari8MptPcm initial_audio=audio[0];
        player[1]=player[0];audio[1]=audio[0];
        Atari8MptMd2PlaySchedule schedule={{audio[0].cycle,0,0x503,0x9c6,0xa05,refresh!=0},{&bank,0x20ff,0x30ff,0x31ff}};
        for(unsigned call=0;;++call){
            CHECK(call<16);schedule.play.entry_cycle=audio[0].cycle+13;
            if(player[0].control.sequence.playing){
                Atari8MptMd2PlaySchedule short_call=schedule;short_call.play.interval_end=schedule.play.entry_cycle+1;
                failure(&player[0],&audio[0],&tables,&bass,&short_call,ATARI8_MPT_BAD_FORMAT);
            }
            if(call==1){
                failure(&player[0],&audio[0],NULL,&bass,&schedule,ATARI8_MPT_UNSUPPORTED);
                if(!mode)failure(&player[0],&audio[0],&tables,NULL,&schedule,ATARI8_MPT_UNSUPPORTED);
            }
            Atari8MptMd2PlayFrame out[2];Atari8MptResult r;
            r=atari8_mpt_md2_play_pcm_step(&player[0],&audio[0],&tables,&bass,&schedule,&out[0]);
            CHECK(atari8_mpt_md2_play_pcm_step(&player[1],&audio[1],&tables,&bass,&schedule,&out[1])==r);
            if(r==ATARI8_MPT_EOF)break;
            CHECK(r==ATARI8_MPT_OK&&!memcmp(&out[0],&out[1],sizeof out[0]));
            CHECK(out[0].writes[0].cycle==out[0].first_write_cycle&&out[0].return_cycle==audio[0].end_cycle);
            CHECK(!out[0].random_cycle[2]&&!out[0].random_cycle[3]);
            for(unsigned ch=0;ch<2;++ch)random_reads+=out[0].random_cycle[ch]!=0;
            for(unsigned i=0;i<out[0].frame.write_count;++i){
                CHECK(out[0].writes[i].cycle<out[0].return_cycle);
                if(i)CHECK(out[0].writes[i].cycle>out[0].writes[i-1].cycle);
            }
            failure(&player[0],&audio[0],&tables,&bass,&schedule,ATARI8_MPT_BAD_FORMAT);
            size_t n=drain(&audio[0],pcm[0],1),m=drain(&audio[1],pcm[1],257);
            CHECK(n==m&&!memcmp(pcm[0],pcm[1],n*sizeof pcm[0][0]));frames+=n;
            CHECK(!memcmp(&audio[0].core,&audio[1].core,sizeof audio[0].core)&&!memcmp(&audio[0].pcm,&audio[1].pcm,sizeof audio[0].pcm));
            if(out[0].frame.samples.music.stopped){CHECK(out[0].frame.write_count==9);++stops;}
        }
        CHECK(!memcmp(&player[0],&player[1],sizeof player[0]));
        player[0]=initial;audio[0]=initial_audio;player[0].control.sequence.call_limit=1;
        schedule.play.entry_cycle=audio[0].cycle;schedule.play.interval_end=schedule.play.entry_cycle+5000;
        Atari8MptMd2PlayFrame out;
        CHECK(atari8_mpt_md2_play_pcm_step(&player[0],&audio[0],&tables,&bass,&schedule,&out)==ATARI8_MPT_OK&&audio[0].end_cycle==schedule.play.interval_end);
        (void)drain(&audio[0],pcm[0],257);schedule.play.entry_cycle=audio[0].cycle;schedule.play.interval_end=0;
        failure(&player[0],&audio[0],&tables,&bass,&schedule,ATARI8_MPT_LIMIT);
        player[0]=initial;audio[0]=initial_audio;audio[0].position=UINT64_MAX;schedule.play.entry_cycle=audio[0].cycle;
        failure(&player[0],&audio[0],&tables,&bass,&schedule,ATARI8_MPT_LIMIT);
        audio[0]=initial_audio;schedule.play.entry_cycle=UINT64_MAX-8;
        failure(&player[0],&audio[0],&tables,&bass,&schedule,ATARI8_MPT_LIMIT);
        /* Finite end publishes only sequence metadata, never another PLAY. */
        Atari8Mpt finite=module;finite.track_length[0]=2;
        CHECK(atari8_mpt_md2_player_open(&player[0],&finite,&bank,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&player[0].control.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        Atari8MptWrite init_write;
        CHECK(atari8_mpt_md2_player_init_sampler(&player[0],0xd11,&tables,&init_write)==ATARI8_MPT_OK);
        audio[0]=initial_audio;
        for(unsigned call=0;;++call){
            CHECK(call<16);schedule.play.entry_cycle=audio[0].cycle;
            Atari8MptPcm saved=audio[0];Atari8MptInstrument instrument=player[0].instrument;Atari8MptMd2Sampler sample=player[0].control.sampler;
            memset(&out,0xa5,sizeof out);Atari8MptMd2PlayFrame guard=out;
            Atari8MptResult r=atari8_mpt_md2_play_pcm_step(&player[0],&audio[0],&tables,&bass,&schedule,&out);
            if(r==ATARI8_MPT_EOF){CHECK(player[0].control.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0&&
                !memcmp(&out,&guard,sizeof out)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&instrument,&player[0].instrument,sizeof instrument)&&!memcmp(&sample,&player[0].control.sampler,sizeof sample));break;}
            CHECK(r==ATARI8_MPT_OK);(void)drain(&audio[0],pcm[0],257);
        }
        ++configs;
    }
    CHECK(stops==configs&&random_reads);
    printf("PASS: native MD2 whole PLAY PCM: %u configurations, %llu frames, %u timed RANDOM reads; all writes/RTS, gaps/tails, chunking, STOP/finite EOF and atomic errors\n",configs,(unsigned long long)frames,random_reads);return 0;
}
