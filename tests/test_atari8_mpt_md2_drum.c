#include "../src/decoders/retro/atari8/atari8_mpt_md2_drum.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    uint64_t writes=0; unsigned cases=0;
    for (unsigned count=2;count<=16;count+=14) {
        Atari8MptBank bank; size_t bs=mpt_md1_fixture_bank(bytes,count);
        CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        for (unsigned instrument=0;instrument<32;++instrument) {
            Atari8MptMd2Drum s; CHECK(atari8_mpt_md2_drum_open(&s,&module,&bank)==ATARI8_MPT_OK);
            s.address=0x567b; s.pages=0xa5;
            CHECK(atari8_mpt_md2_drum_trigger(&s,instrument)==ATARI8_MPT_OK);
            unsigned slot=instrument&15u;
            size_t length=slot<count ? bank.samples[slot].size : 0;
            CHECK(s.address==(length ? bank.samples[slot].address : 0x7b) && s.pages==(length ? length/256 : 0xa5));
            for (size_t j=0;j<length+3;++j) {
                uint16_t address=s.address; uint8_t pages=s.pages; Atari8MptMd2DrumFrame frame;
                CHECK(atari8_mpt_md2_drum_next(&s,&frame)==ATARI8_MPT_OK);
                CHECK(frame.sample_address==address && s.address==(uint16_t)(address+1u));
                CHECK(s.pages==(uint8_t)(pages-((address&255u)==255u)));
                CHECK(frame.write_upper==(j<length) && frame.write_lower==(j+1<length) && frame.ended==(length && j+1==length));
                if (frame.write_upper) { CHECK(frame.upper==(uint8_t)((bank.samples[slot].data[j]>>4)|0x10u)); ++writes; }
                if (frame.write_lower) { CHECK(frame.lower==(uint8_t)(bank.samples[slot].data[j]|0x10u)); ++writes; }
            }
            Atari8MptMd2Drum saved=s;
            CHECK(atari8_mpt_md2_drum_trigger(&s,32)==ATARI8_MPT_OUT_OF_RANGE && !memcmp(&s,&saved,sizeof s));
            CHECK(atari8_mpt_md2_drum_next(&s,NULL)==ATARI8_MPT_BAD_FORMAT && !memcmp(&s,&saved,sizeof s));
            ++cases;
        }
        Atari8MptMd2Drum s; CHECK(atari8_mpt_md2_drum_open(&s,&module,&bank)==ATARI8_MPT_OK);
        for (unsigned j=0;j<65536;++j) {
            Atari8MptMd2DrumFrame f;
            CHECK(atari8_mpt_md2_drum_next(&s,&f)==ATARI8_MPT_OK && !f.write_upper && !f.write_lower);
        }
        CHECK(s.address==0 && s.pages==0);
    }
    printf("PASS: MD2 drum pairs: cases=%u writes=%llu, final lower suppressed, empty trigger retention, disabled cursor wrap, atomic errors\n",cases,(unsigned long long)writes);
    return 0;
}
