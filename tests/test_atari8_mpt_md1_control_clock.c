#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "mpt_md1_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void failure(Atari8MptSequence *seq,Atari8MptMd1ControlClock *clock,
    const Atari8MptMd1ControlProfile *profile,Atari8MptResult expected)
{
    Atari8MptSequence saved=*seq;Atari8MptMd1ControlClock old=*clock;
    Atari8MptControlTime out,guard;memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md1_control_clock_step(seq,clock,0x503,profile,&out)==expected);
    CHECK(!memcmp(seq,&saved,sizeof saved)&&!memcmp(clock,&old,sizeof old)&&!memcmp(&out,&guard,sizeof out));
}
static uint64_t scalar_reads(uint64_t at,bool refresh,bool pending,uint64_t start,uint64_t release)
{
    for(unsigned read=0;read<2;++read){
        for(;;){
            unsigned h=(unsigned)(at%114u);
            if((pending&&at>=start&&at<release)||
                (refresh&&h>=25u&&h<=57u&&(h-25u)%4u==0)){++at;continue;}
            break;
        }
        ++at;
    }
    return at;
}
static void entry_stalls(const Atari8Mpt *module,const Atari8MptBank *bank)
{
    unsigned cases=0;
    for(unsigned variant=0;variant<2;++variant)for(unsigned phase=0;phase<114;++phase)
    for(unsigned refresh=0;refresh<2;++refresh){
        Atari8MptBank selected=*bank;selected.variant=variant?ATARI8_MPT_D15:ATARI8_MPT_D8;
        Atari8MptMd1 stream;Atari8MptMd1Clock clock;Atari8MptMd1TimedFrame write;
        CHECK(atari8_mpt_md1_open(&stream,module,&selected)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_trigger(&stream,1,2)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_clock_open_timed(&clock,&stream,phase,refresh!=0)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&write)==ATARI8_MPT_OK);
        for(unsigned point=0;point<2;++point){
            uint64_t boundary;CHECK(atari8_mpt_md1_clock_sync_boundary(&clock,&stream,(Atari8MptMd1SyncPoint)point,&boundary)==ATARI8_MPT_OK);
            uint64_t h=(boundary-1u)%114u;
            uint64_t start=boundary+1u,release=boundary-1u-h+105u+(h>=104u?114u:0u);
            for(unsigned delay=0;delay<128;++delay){
                uint32_t out=999;uint64_t entry=boundary+delay;
                uint64_t actual=scalar_reads(entry,refresh!=0,!(point==0&&variant),start,release);
                uint64_t baseline=scalar_reads(entry,refresh!=0,false,0,0);
                uint32_t expected=(uint32_t)(actual-baseline);
                CHECK(atari8_mpt_md1_clock_play_stall(&clock,&stream,(Atari8MptMd1SyncPoint)point,entry,&out)==ATARI8_MPT_OK&&out==expected);++cases;
            }
            uint32_t out=999;
            CHECK(atari8_mpt_md1_clock_play_stall(&clock,&stream,(Atari8MptMd1SyncPoint)point,boundary-1u,&out)==ATARI8_MPT_BAD_FORMAT&&out==999);
            CHECK(atari8_mpt_md1_clock_play_stall(&clock,&stream,(Atari8MptMd1SyncPoint)2,boundary,&out)==ATARI8_MPT_BAD_FORMAT&&out==999);
            CHECK(atari8_mpt_md1_clock_play_stall(NULL,&stream,(Atari8MptMd1SyncPoint)point,boundary,&out)==ATARI8_MPT_BAD_FORMAT&&out==999);
        }
    }
    printf("PASS: MD1 PLAY entry RDY: %u D8/D15 raw/refresh phase/checkpoint/delay cases, scalar bus arbitration, one free read and window expiry, atomic errors\n",cases);
}

int main(void)
{
    uint8_t music[4096],bytes[2][8224],lo[256],hi[256];Atari8MptBank banks[2];
    for(unsigned b=0;b<2;++b){size_t n=mpt_md1_fixture_bank(bytes[b],b?16:2);
        CHECK(atari8_mpt_bank_parse(bytes[b],n,ATARI8_MPT_D8,&banks[b])==ATARI8_MPT_OK);}
    for(unsigned i=0;i<256;++i){lo[i]=(uint8_t)i;hi[i]=(uint8_t)(255u-i);}
    Atari8MptBassTable bass={lo,hi,256};const uint8_t random[4]={1,2,3,4};
    uint64_t calls=0,cycles=0,triggers=0,cancels=0,stops=0;
    Atari8Mpt module;
    for(unsigned phase=0;phase<256;++phase)for(unsigned header=0;header<256;++header){
        size_t n=mpt_md1_control_music(music,(phase&1u)!=0);
        /* Vary setup-bank page crossings and transposition independently
         * of sample selection, which always uses the untransposed note. */
        unsigned off=(music[6]|(unsigned)music[7]<<8)-0x4000+6;
        music[off+33]=(uint8_t)((header&3u)<<4);
        for(unsigned ch=0;ch<4;++ch)music[0x1d1+ch*8]=(uint8_t)(phase+header+ch*11u);
        CHECK(atari8_mpt_parse(music,n,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        Atari8MptBank bank=banks[header&1u];bank.variant=(header&2u)?ATARI8_MPT_D15:ATARI8_MPT_D8;
        Atari8MptMd1Player player;CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,128)==ATARI8_MPT_OK);
        Atari8MptSequence seq=player.sequence;Atari8MptMd1ControlClock clock={0};
        Atari8MptMd1ControlProfile profile={&bank,(uint16_t)(0x20ffu+header)};
        for(unsigned call=0;;++call){
            CHECK(call<64);Atari8MptMd1PlayerFrame frame;Atari8MptControlTime out;
            memset(&out,0xa5,sizeof out);Atari8MptControlTime guard=out;
            Atari8MptResult expected=atari8_mpt_md1_player_step(&player,random,&bass,&frame);
            Atari8MptResult r=atari8_mpt_md1_control_clock_step(&seq,&clock,(uint16_t)(0x503+phase),&profile,&out);
            CHECK(r==expected&&!memcmp(&seq,&player.sequence,sizeof seq));
            if(r==ATARI8_MPT_EOF){CHECK(!memcmp(&out,&guard,sizeof out));break;}
            CHECK(r==ATARI8_MPT_OK&&!memcmp(&out.control,&frame.music.control,sizeof out.control));
            CHECK(out.cycles>0&&out.cycles<10000&&out.stop_entry==frame.music.control.stopped);
            CHECK(clock.sample_owner==player.sampler.channel&&clock.live_instruments==frame.live_instruments);
            triggers+=frame.triggered!=0;cancels+=frame.cancelled!=0;stops+=out.stop_entry;
            cycles+=out.cycles;++calls;
        }
    }
    entry_stalls(&module,&banks[0]);
    Atari8MptSequence seq;Atari8MptMd1ControlClock clock={0};Atari8MptControlTime out;
    Atari8MptMd1ControlProfile profile={&banks[0],0x3000};
    CHECK(atari8_mpt_sequence_open(&seq,&module,0,1)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_control_clock_step(&seq,&clock,0x503,&profile,&out)==ATARI8_MPT_OK);
    failure(&seq,&clock,&profile,ATARI8_MPT_LIMIT);
    Atari8MptMd1ControlProfile bad=profile;bad.bank=NULL;failure(&seq,&clock,&bad,ATARI8_MPT_BAD_FORMAT);
    clock.sample_owner=4;failure(&seq,&clock,&profile,ATARI8_MPT_BAD_FORMAT);clock.sample_owner=0;
    clock.live_instruments=16;failure(&seq,&clock,&profile,ATARI8_MPT_BAD_FORMAT);clock.live_instruments=0;
    module.variant=ATARI8_MPT_MPT;failure(&seq,&clock,&profile,ATARI8_MPT_UNSUPPORTED);module.variant=ATARI8_MPT_MD1;
    Atari8MptBank incompatible=banks[0];incompatible.variant=ATARI8_MPT_D15+1;bad.bank=&incompatible;
    failure(&seq,&clock,&bad,ATARI8_MPT_UNSUPPORTED);
    Atari8Mpt finite=module;finite.track_length[0]=2;
    CHECK(atari8_mpt_sequence_open(&seq,&finite,0,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&seq,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);clock=(Atari8MptMd1ControlClock){0};
    for(unsigned i=0;;++i){
        CHECK(i<64);Atari8MptMd1ControlClock kept=clock;Atari8MptControlTime guard=out;
        Atari8MptResult r=atari8_mpt_md1_control_clock_step(&seq,&clock,0x503,&profile,&out);
        if(r==ATARI8_MPT_EOF){CHECK(seq.end_reason==ATARI8_MPT_ENDED_TRACK0&&!memcmp(&clock,&kept,sizeof kept)&&!memcmp(&out,&guard,sizeof out));break;}
        CHECK(r==ATARI8_MPT_OK&&!out.stop_entry);
    }
    printf("PASS: MD1 control prefix: %llu calls / %llu cycles, %llu sample-trigger calls, %llu cancellations, %llu stops; all code/header phases, D8/D15, empty/full banks, transpose/setup banks, sequence/owner/liveness equality, finite EOF and atomic errors\n",
        (unsigned long long)calls,(unsigned long long)cycles,(unsigned long long)triggers,(unsigned long long)cancels,(unsigned long long)stops);
    return 0;
}
