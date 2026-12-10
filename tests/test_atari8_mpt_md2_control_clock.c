#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    uint8_t bytes[4096],samples[8224];size_t size=mpt_md2_player_music(bytes,false),bs=mpt_md1_fixture_bank(samples,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(samples,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    unsigned calls=0,drums=0,melodies=0,stops=0;
    for(unsigned phase=0;phase<256;++phase)for(unsigned pitch=0;pitch<256;++pitch){
        /* Track transpose is raw 8-bit, including wrap at note+transpose. */
        bytes[module.tracks[2].data-bytes+1]=(uint8_t)pitch;
        Atari8MptSequence seq;CHECK(atari8_mpt_sequence_open(&seq,&module,0,128)==ATARI8_MPT_OK);
        Atari8MptMd2ControlProfile profile={&bank,(uint16_t)(0x20ffu-phase),(uint16_t)(0x30ffu-phase),(uint16_t)(0x31ffu-phase)};
        for(unsigned call=0;;++call){
            CHECK(call<16);Atari8MptSequence before=seq,expected=seq;Atari8MptSequenceFrame frame;
            Atari8MptResult r=atari8_mpt_sequence_step(&expected,&frame);
            Atari8MptMd2ControlTime out,guard;memset(&out,0xa5,sizeof out);guard=out;
            CHECK(atari8_mpt_md2_control_clock_step(&seq,(uint16_t)(0x503+phase),&profile,&out)==r);
            CHECK(!memcmp(&seq,&expected,sizeof seq));
            if(r==ATARI8_MPT_EOF){CHECK(!memcmp(&out,&guard,sizeof out));break;}
            CHECK(r==ATARI8_MPT_OK&&!memcmp(&out.prefix.control,&frame,sizeof frame));
            CHECK(out.prefix.cycles>0&&out.prefix.cycles<10000&&out.prefix.stop_entry==frame.stopped);
            CHECK((out.drum_write_cycle!=0)==((frame.flags[3]&ATARI8_MPT_EVENT_NOTE)!=0));
            if(out.drum_write_cycle){CHECK(out.drum_write_cycle<out.prefix.cycles);++drums;}
            melodies+=(frame.flags[2]&ATARI8_MPT_EVENT_NOTE)!=0;stops+=frame.stopped;calls++;
            /* Missing bank or incompatible bank cannot consume a call. */
            seq=before;Atari8MptMd2ControlProfile invalid=profile;invalid.bank=NULL;
            Atari8MptMd2ControlTime kept=guard;
            CHECK(atari8_mpt_md2_control_clock_step(&seq,0x503,&invalid,&guard)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&seq,&before,sizeof seq)&&!memcmp(&guard,&kept,sizeof kept));
            seq=expected;
        }
    }
    Atari8MptSequence seq;CHECK(atari8_mpt_sequence_open(&seq,&module,0,1)==ATARI8_MPT_OK);
    Atari8MptMd2ControlProfile profile={&bank,0x2000,0x3000,0x3100};Atari8MptMd2ControlTime out;
    CHECK(atari8_mpt_md2_control_clock_step(&seq,0x503,&profile,&out)==ATARI8_MPT_OK&&out.prefix.cycles==324);
    Atari8MptSequence saved=seq;Atari8MptMd2ControlTime guard=out;
    CHECK(atari8_mpt_md2_control_clock_step(&seq,0x503,&profile,&out)==ATARI8_MPT_LIMIT&&!memcmp(&seq,&saved,sizeof seq)&&!memcmp(&out,&guard,sizeof out));
    module.variant=ATARI8_MPT_MPT;
    CHECK(atari8_mpt_md2_control_clock_step(&seq,0x503,&profile,&out)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&seq,&saved,sizeof seq));
    module.variant=ATARI8_MPT_MD2;Atari8Mpt finite=module;finite.track_length[0]=2;
    CHECK(atari8_mpt_sequence_open(&seq,&finite,0,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&seq,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for(unsigned i=0;;++i){
        CHECK(i<16);guard=out;
        Atari8MptResult r=atari8_mpt_md2_control_clock_step(&seq,0x503,&profile,&out);
        if(r==ATARI8_MPT_EOF){CHECK(seq.end_reason==ATARI8_MPT_ENDED_TRACK0&&!memcmp(&out,&guard,sizeof out));break;}
        CHECK(r==ATARI8_MPT_OK&&!out.prefix.stop_entry);
    }
    printf("PASS: native MD2 control prefix: %u sequence-equal calls, %u drum edges, %u melodic notes, %u stops; all code/header/pitch phases and transposition wraps, EOF/limit and atomic refusals\n",calls,drums,melodies,stops);return 0;
}
