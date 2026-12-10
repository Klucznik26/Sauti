#include "../src/decoders/retro/atari8/atari8_mpt_instrument_clock.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void failure(const Atari8MptInstrument *s,const Atari8MptSequenceFrame *c,Atari8MptResult expected)
{
    Atari8MptInstrument saved=*s;Atari8MptSequenceFrame frame=*c;
    Atari8MptInstrumentTime out,guard;memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_instrument_clock(s,c,0x503,&out)==expected);
    CHECK(!memcmp(&out,&guard,sizeof out)&&!memcmp(s,&saved,sizeof saved)&&!memcmp(c,&frame,sizeof frame));
}
int main(void)
{
    uint8_t bytes[4096],tracks[4][8]={{0}};
    const uint8_t *patterns[4]={0};const size_t sizes[4]={0};
    size_t size=mpt_sequence_fixture(bytes,patterns,sizes,(const uint8_t (*)[8])tracks,1,1);
    Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
    Atari8MptInstrument s;CHECK(atari8_mpt_instrument_open(&s,&module)==ATARI8_MPT_OK);
    Atari8MptSequenceFrame c={0};Atari8MptInstrumentTime time;
    CHECK(atari8_mpt_instrument_clock(&s,&c,0x503,&time)==ATARI8_MPT_OK);
    /* Four empty instrument pointers: no envelope/modulation or RANDOM. */
    CHECK(time.first_write_cycle==209);
    for(unsigned ch=0;ch<4;++ch)CHECK(!time.random_cycle[ch]);
    module.variant=ATARI8_MPT_MD2;
    CHECK(atari8_mpt_instrument_clock(&s,&c,0x503,&time)==ATARI8_MPT_OK&&time.first_write_cycle==122);
    module.variant=ATARI8_MPT_MPT;
    /* Every active channel performs action 7. Timing needs no RANDOM input. */
    uint8_t *instrument=bytes+(module.instruments[0].data-bytes);
    instrument[1]=7;
    for(unsigned ch=0;ch<4;++ch){c.channels[ch].instrument_selected=true;c.flags[ch]=ATARI8_MPT_EVENT_NOTE;}
    for(unsigned phase=0;phase<256;++phase){
        Atari8MptInstrument saved=s;Atari8MptSequenceFrame frame=c;
        CHECK(atari8_mpt_instrument_clock(&s,&c,(uint16_t)(0x503+phase),&time)==ATARI8_MPT_OK);
        CHECK(time.random_cycle[3]>0&&time.random_cycle[3]<time.random_cycle[2]&&
            time.random_cycle[2]<time.random_cycle[1]&&time.random_cycle[1]<time.random_cycle[0]&&
            time.random_cycle[0]<time.first_write_cycle);
        CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&c,&frame,sizeof c));
        module.variant=ATARI8_MPT_MD2;
        CHECK(atari8_mpt_instrument_clock(&s,&c,(uint16_t)(0x503+phase),&time)==ATARI8_MPT_OK);
        CHECK(!time.random_cycle[3]&&!time.random_cycle[2]&&time.random_cycle[1]>0&&
            time.random_cycle[1]<time.random_cycle[0]&&time.random_cycle[0]<time.first_write_cycle);
        CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&c,&frame,sizeof c));
        module.variant=ATARI8_MPT_MPT;
    }
    /* Mode 1 executes all four channels, but physical pointers may have
     * been cleared by sample notes independently of sequence selections. */
    unsigned md1_cases=0;
    for(unsigned phase=0;phase<256;++phase)for(unsigned live=0;live<16;++live){
        Atari8MptInstrumentTime reference;Atari8MptSequenceFrame physical=c;
        for(unsigned ch=0;ch<4;++ch)physical.channels[ch].instrument_selected=(live&(1u<<ch))!=0;
        CHECK(atari8_mpt_instrument_clock(&s,&physical,(uint16_t)(0x503+phase),&reference)==ATARI8_MPT_OK);
        module.variant=ATARI8_MPT_MD1;Atari8MptInstrument saved=s;Atari8MptSequenceFrame kept=c;
        CHECK(atari8_mpt_md1_instrument_clock(&s,&c,(uint8_t)live,(uint16_t)(0x503+phase),&time)==ATARI8_MPT_OK);
        CHECK(!memcmp(&time,&reference,sizeof time)&&!memcmp(&s,&saved,sizeof s)&&!memcmp(&c,&kept,sizeof c));
        for(unsigned ch=0;ch<4;++ch)CHECK((time.random_cycle[ch]!=0)==((live&(1u<<ch))!=0));
        module.variant=ATARI8_MPT_MPT;++md1_cases;
    }
    Atari8MptInstrumentTime guard;memset(&time,0xa5,sizeof time);guard=time;
    CHECK(atari8_mpt_md1_instrument_clock(&s,&c,15,0x503,&time)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&time,&guard,sizeof time));
    module.variant=ATARI8_MPT_MD1;
    CHECK(atari8_mpt_md1_instrument_clock(&s,&c,16,0x503,&time)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&time,&guard,sizeof time));
    c.stopped=true;CHECK(atari8_mpt_md1_instrument_clock(&s,&c,0,0x503,&time)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&time,&guard,sizeof time));c.stopped=false;
    CHECK(atari8_mpt_md1_instrument_clock(NULL,&c,0,0x503,&time)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_md1_instrument_clock(&s,NULL,0,0x503,&time)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_md1_instrument_clock(&s,&c,0,0x503,NULL)==ATARI8_MPT_BAD_FORMAT);
    module.variant=ATARI8_MPT_MPT;
    printf("PASS: MD1 instrument clock: %u physical-pointer/code-phase cases, ordered RANDOM only for live instruments, mode-0/1 equivalence and atomic refusal\n",md1_cases);
    /* Sample channels retain unrelated instrument workspace in MD2. */
    module.variant=ATARI8_MPT_MD2;Atari8MptInstrument md2=s;
    md2.envelopes[2].module=md2.envelopes[3].module=NULL;
    md2.envelopes[2].offset=md2.envelopes[3].offset=33;
    CHECK(atari8_mpt_instrument_clock(&md2,&c,0x503,&time)==ATARI8_MPT_OK);
    CHECK(!time.random_cycle[2]&&!time.random_cycle[3]);module.variant=ATARI8_MPT_MPT;
    c.stopped=true;failure(&s,&c,ATARI8_MPT_UNSUPPORTED);c.stopped=false;
    module.variant=ATARI8_MPT_MD1;failure(&s,&c,ATARI8_MPT_UNSUPPORTED);module.variant=ATARI8_MPT_MPT;
    c.channels[2].instrument=32;failure(&s,&c,ATARI8_MPT_BAD_FORMAT);c.channels[2].instrument=0;
    s.envelopes[1].offset=33;failure(&s,&c,ATARI8_MPT_BAD_FORMAT);s.envelopes[1].offset=0;
    s.envelopes[0].module=NULL;failure(&s,&c,ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_instrument_clock(NULL,&c,0x503,&time)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_instrument_clock(&s,NULL,0x503,&time)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_instrument_clock(&s,&c,0x503,NULL)==ATARI8_MPT_BAD_FORMAT);
    puts("PASS: MPT/MPD/MD2 instrument clock: empty anchors, four/two RANDOM read ordering across 256 phases, ignored sample workspace, unsupported modes, bad state and input/output preservation");return 0;
}
