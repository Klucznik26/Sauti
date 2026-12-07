#include "../src/decoders/retro/atari8/atari8_mpt_md1.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void eof(Atari8MptMd1 *s)
{
    Atari8MptMd1 saved=*s; Atari8MptMd1Frame out,before;
    memset(&out,0xa5,sizeof out); before=out;
    CHECK(atari8_mpt_md1_next(s,&out)==ATARI8_MPT_EOF);
    CHECK(!memcmp(s,&saved,sizeof saved) && !memcmp(&out,&before,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt m; Atari8MptBank bank; Atari8MptMd1 s; Atari8MptMd1Frame out;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&m)==ATARI8_MPT_OK);
    uint64_t writes=0;
    for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
        size_t bank_size=mpt_md1_fixture_bank(bytes,16);
        CHECK(atari8_mpt_bank_parse(bytes,bank_size,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_open(&s,&m,&bank)==ATARI8_MPT_OK); eof(&s);
        for (unsigned note=0;note<64;++note) for (unsigned channel=0;channel<4;++channel) {
            unsigned sample=(note-1u)&15u;
            CHECK(atari8_mpt_md1_trigger(&s,(uint8_t)note,channel)==ATARI8_MPT_OK);
            CHECK(s.sample==sample && s.channel==channel && s.active && !s.low && !s.position);
            Atari8MptSpan span=bank.samples[sample];
            for (size_t i=0;i<span.size;++i) for (unsigned low=0;low<2;++low) {
                CHECK(atari8_mpt_md1_next(&s,&out)==ATARI8_MPT_OK);
                CHECK(out.address==0xd201+2*channel);
                CHECK(out.value==(uint8_t)(0x10u|(low ? span.data[i] : span.data[i]>>4)));
                CHECK(out.level==(low ? span.data[i]&15u : span.data[i]>>4));
                CHECK(out.last==(low && i+1==span.size)); ++writes;
            }
            CHECK(!s.active && s.position==span.size && s.channel==channel); eof(&s);
        }
    }
    CHECK(atari8_mpt_md1_trigger(&s,1,0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_next(&s,&out)==ATARI8_MPT_OK && s.low);
    CHECK(atari8_mpt_md1_trigger(&s,0,3)==ATARI8_MPT_OK && s.sample==15 && !s.low && !s.position);
    CHECK(atari8_mpt_md1_next(&s,&out)==ATARI8_MPT_OK && out.address==0xd207 && out.level==bank.samples[15].data[0]>>4);
    CHECK(atari8_mpt_md1_cancel(&s)==ATARI8_MPT_OK && s.channel==255); eof(&s);
    Atari8MptMd1 saved=s;
    CHECK(atari8_mpt_md1_trigger(&s,64,0)==ATARI8_MPT_OUT_OF_RANGE && !memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md1_trigger(&s,1,4)==ATARI8_MPT_OUT_OF_RANGE && !memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md1_open(&s,&m,NULL)==ATARI8_MPT_NEEDS_SAMPLES && !memcmp(&s,&saved,sizeof s));
    Atari8Mpt other=m; other.variant=ATARI8_MPT_MD2;
    CHECK(atari8_mpt_md1_open(&s,&other,&bank)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s));
    Atari8MptBank bad=bank; bad.samples[0].size=1;
    CHECK(atari8_mpt_md1_open(&s,&m,&bad)==ATARI8_MPT_OK); saved=s;
    CHECK(atari8_mpt_md1_trigger(&s,1,0)==ATARI8_MPT_BAD_FORMAT && !memcmp(&s,&saved,sizeof s));
    size_t bank_size=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bank_size,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_open(&s,&m,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_trigger(&s,1,0)==ATARI8_MPT_OK && s.active);
    CHECK(atari8_mpt_md1_trigger(&s,0,2)==ATARI8_MPT_OK && !s.active && s.channel==2); eof(&s);
    printf("PASS: MD1 D8/D15 sample stream: %llu writes, raw-note mapping, page ends, replacement, cancel and atomic errors\n",(unsigned long long)writes);
    return 0;
}
