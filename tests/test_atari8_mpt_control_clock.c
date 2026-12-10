#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void failure(Atari8MptSequence *seq,Atari8MptControlClock *clock,Atari8MptResult expected)
{
    Atari8MptSequence before=*seq;Atari8MptControlClock saved=*clock;Atari8MptControlTime out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_control_clock_step(seq,clock,0x0503,&out)==expected);
    CHECK(!memcmp(seq,&before,sizeof before)&&!memcmp(clock,&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t bytes[4096];const uint8_t pattern[]={0x40,7,0xfe},*patterns[]={pattern,pattern,pattern,pattern};
    const size_t sizes[]={3,3,3,3};unsigned calls=0;
    for(unsigned variant=0;variant<2;++variant)for(unsigned stop=0;stop<2;++stop){
        uint8_t tracks[4][8];for(unsigned ch=0;ch<4;++ch)for(unsigned i=0;i<8;i+=2){tracks[ch][i]=(uint8_t)ch;tracks[ch][i+1]=0;}
        if(stop)for(unsigned ch=0;ch<4;++ch)tracks[ch][2]=254;
        size_t size=mpt_sequence_fixture(bytes,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
        Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        Atari8MptSequence seq;CHECK(atari8_mpt_sequence_open(&seq,&module,0,100)==ATARI8_MPT_OK);
        if(!stop)CHECK(atari8_mpt_sequence_set_end_policy(&seq,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        Atari8MptControlClock clock={0};
        for(;;){
            Atari8MptSequence expected=seq,before=seq;Atari8MptSequenceFrame frame;
            Atari8MptControlTime out,guard;memset(&out,0xa5,sizeof out);guard=out;Atari8MptControlClock saved=clock;
            Atari8MptResult r=atari8_mpt_sequence_step(&expected,&frame);
            CHECK(atari8_mpt_control_clock_step(&seq,&clock,0x0503,&out)==r);
            CHECK(!memcmp(&seq,&expected,sizeof seq));
            if(r==ATARI8_MPT_EOF){CHECK(!memcmp(&clock,&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));break;}
            CHECK(r==ATARI8_MPT_OK&&!memcmp(&out.control,&frame,sizeof frame));
            CHECK(out.cycles>0&&out.cycles<10000&&out.stop_entry==frame.stopped);
            if(before.calls==0)CHECK(out.cycles==324);
            if(frame.flags[0]&ATARI8_MPT_EVENT_NOTE)CHECK(clock.sample_owner==255);
            if(frame.stopped)CHECK(out.cycles==92&&clock.sample_owner==0);
            ++calls;
        }
        failure(&seq,&clock,ATARI8_MPT_EOF);
        CHECK(atari8_mpt_sequence_open(&seq,&module,0,1)==ATARI8_MPT_OK);clock.sample_owner=4;
        failure(&seq,&clock,ATARI8_MPT_BAD_FORMAT);clock.sample_owner=0;
        Atari8MptControlTime out;CHECK(atari8_mpt_control_clock_step(&seq,&clock,0x0503,&out)==ATARI8_MPT_OK);
        failure(&seq,&clock,ATARI8_MPT_LIMIT);
        module.variant=ATARI8_MPT_MD1;failure(&seq,&clock,ATARI8_MPT_UNSUPPORTED);
    }
    printf("PASS: MPT/MPD control clock: %u sequence-equal calls, prefix anchors, note/stop ownership, finite EOF and transactional failures\n",calls);return 0;
}
