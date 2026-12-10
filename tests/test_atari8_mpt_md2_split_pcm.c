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
static void failure(Atari8MptMd2Player *s,Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    Atari8MptMd2PairBoundary *boundary,const uint8_t *guest,bool resume,Atari8MptResult expected)
{
    Atari8MptMd2Player saved=*s;Atari8MptPcm before=*audio;Atari8MptMd2PairBoundary kept=*boundary;
    Atari8MptMd2TimedHalf out,guard;memset(&out,0xa5,sizeof out);guard=out;
    Atari8MptResult r=resume?atari8_mpt_md2_pcm_resume(s,audio,profile,guest,true,boundary,&out):
        atari8_mpt_md2_pcm_begin(s,audio,profile,guest,boundary,&out);
    CHECK(r==expected&&!memcmp(s,&saved,sizeof saved)&&!memcmp(audio,&before,sizeof before)&&
        !memcmp(boundary,&kept,sizeof kept)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256],dac[256];size_t ms=mpt_md2_player_music(music,false),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)(i+1);hi[i]=(uint8_t)(255-i);dac[i]=(uint8_t)(0x10|(i&15u));}
    Atari8MptMd2Tables tables={lo,hi,dac,256,256};Atari8MptBassTable bass={lo,hi,256};
    const unsigned rates[]={8000,44100,192000};unsigned configs=0,stops=0,retries=0;uint64_t frames=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned nonlinear=0;nonlinear<2;++nonlinear)for(unsigned change=0;change<4;++change){
        Atari8MptMd2Player s;Atari8MptPcm audio;Atari8MptMd2PcmProfile profile={0xbcd,0xaff,refresh!=0};
        CHECK(atari8_mpt_md2_player_open(&s,&module,&bank,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_open(&audio,rates[rate],ntsc!=0,true,nonlinear!=0)==ATARI8_MPT_OK);
        Atari8MptSamplerInitFrame init;CHECK(atari8_mpt_md2_pcm_init(&s,&audio,&tables,&profile,0,&init)==ATARI8_MPT_OK);
        int16_t pcm[1024][2],flat_pcm[1024][2];(void)drain(&audio,pcm,17);
        CHECK(atari8_mpt_md2_melody_trigger(&s.control.sampler.melody,0,128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_drum_trigger(&s.control.sampler.drum,1)==ATARI8_MPT_OK);
        s.control.sampler.drum.address=0x91ff;s.control.sampler.drum.pages=1;
        Atari8MptMd2Player flat=s;Atari8MptPcm flat_audio=audio;Atari8MptMd2TimedPair pair;
        if(!change)CHECK(atari8_mpt_md2_pcm_pair(&flat,&flat_audio,&profile,NULL,true,&pair)==ATARI8_MPT_OK);
        Atari8MptMd2PairBoundary boundary={0};Atari8MptMd2TimedHalf first,last;
        failure(&s,&audio,&profile,&boundary,NULL,true,ATARI8_MPT_BAD_FORMAT);
        CHECK(atari8_mpt_md2_pcm_begin(&s,&audio,&profile,NULL,&boundary,&first)==ATARI8_MPT_OK);
        CHECK(boundary.pending&&first.write_count==2&&first.writes[1].address==0xd205);
        failure(&s,&audio,&profile,&boundary,NULL,false,ATARI8_MPT_BAD_FORMAT);
        failure(&s,&audio,&profile,&boundary,NULL,true,ATARI8_MPT_BAD_FORMAT);
        size_t n=drain(&audio,pcm,1);
        failure(&s,&audio,&profile,&boundary,NULL,false,ATARI8_MPT_BAD_FORMAT);
        const uint8_t guest=0xbc;const uint8_t *external=NULL;
        if(change==1){
            CHECK(atari8_mpt_md2_melody_trigger(&s.control.sampler.melody,1,384)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_drum_trigger(&s.control.sampler.drum,0)==ATARI8_MPT_OK);
        }else if(change==2){
            CHECK(atari8_mpt_md2_melody_trigger(&s.control.sampler.melody,15,384)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_drum_trigger(&s.control.sampler.drum,15)==ATARI8_MPT_OK);
            failure(&s,&audio,&profile,&boundary,NULL,true,ATARI8_MPT_UNSUPPORTED);external=&guest;++retries;
        }else if(change==3){
            /* Real native STOP between halves: its clears must precede the
             * still-in-flight second melodic DAC write and final RTS. */
            s.control.sequence.next_position=1;s.control.sequence.row=module.pattern_rows;s.control.sequence.timer=1;
            Atari8MptMd2PlaySchedule schedule={{audio.cycle,0,0x503,0x9c6,0xa05,refresh!=0},{&bank,0x2000,0xb45,0xb81}};
            Atari8MptMd2PlayFrame play;
            CHECK(atari8_mpt_md2_play_pcm_step(&s,&audio,&tables,&bass,&schedule,&play)==ATARI8_MPT_OK&&play.frame.samples.music.stopped);
            n+=drain(&audio,pcm+n,17);CHECK(!audio.core.pokey[0].audc[2]);++stops;
        }
        if(change==1||change==2){
            s.control.volume_level=5;for(unsigned i=0;i<16;++i)s.control.volume[i]=(uint8_t)(0x10|(15u-i));
            profile.volume_address=0x30ff;
            CHECK(atari8_mpt_pcm_queue(&audio,NULL,0,audio.cycle+113)==ATARI8_MPT_OK);n+=drain(&audio,pcm+n,17);
        }
        Atari8MptMd2PcmProfile wrong=profile;wrong.refresh=!wrong.refresh;
        failure(&s,&audio,&wrong,&boundary,external,true,ATARI8_MPT_BAD_FORMAT);
        wrong=profile;++wrong.init_address;failure(&s,&audio,&wrong,&boundary,external,true,ATARI8_MPT_BAD_FORMAT);
        Atari8MptPcm before=audio;audio.position=UINT64_MAX;audio.pcm.phase=audio.pcm.clock_units-1u;
        failure(&s,&audio,&profile,&boundary,external,true,ATARI8_MPT_LIMIT);audio=before;
        audio.cycle=audio.end_cycle=UINT64_MAX-8;
        failure(&s,&audio,&profile,&boundary,external,true,ATARI8_MPT_LIMIT);audio=before;
        CHECK(atari8_mpt_md2_pcm_resume(&s,&audio,&profile,external,change!=3,&boundary,&last)==ATARI8_MPT_OK);
        CHECK(!boundary.pending&&last.writes[last.write_count-1].address==0xd205);
        failure(&s,&audio,&profile,&boundary,external,true,ATARI8_MPT_BAD_FORMAT);
        n+=drain(&audio,pcm+n,17);failure(&s,&audio,&profile,&boundary,external,true,ATARI8_MPT_BAD_FORMAT);
        if(change==3)CHECK(last.write_count==1&&last.writes[0].value==0x12&&audio.core.pokey[0].audc[2]==0x12);
        if(!change){
            size_t m=drain(&flat_audio,flat_pcm,17);
            CHECK(n==m&&!memcmp(pcm,flat_pcm,n*sizeof pcm[0])&&!memcmp(&s,&flat,sizeof s));
            CHECK(!memcmp(&audio.core,&flat_audio.core,sizeof audio.core)&&!memcmp(&audio.pcm,&flat_audio.pcm,sizeof audio.pcm));
            CHECK(pair.next_cycle==last.next_cycle&&pair.pair.write_count==first.write_count+last.write_count);
        }
        frames+=n;++configs;
    }
    printf("PASS: native MD2 split PCM: %u configurations, %llu frames, %u STOP tails, %u missing-byte retries; whole-pair equality, retrigger/DAC/delay, checkpoint ownership and late rollback\n",configs,(unsigned long long)frames,stops,retries);return 0;
}
