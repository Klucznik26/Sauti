#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd1 stream; Atari8MptMd1Clock clock;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    const unsigned pauses[]={1,255,256,511}; uint64_t writes=0; unsigned cases=0;
    for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
        size_t bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        for (unsigned phase=0;phase<114;++phase) for (unsigned p=0;p<4;++p) {
            CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_trigger(&stream,2,phase&3u)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
            Atari8MptMd1TimedFrame out;
            for (unsigned i=0;i<pauses[p]*2;++i) CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
            uint64_t boundary;
            CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&boundary)==ATARI8_MPT_OK);
            CHECK(boundary==out.cycle+((pauses[p]&255u) ? 5u : 18u));
            Atari8MptMd1Clock saved=clock;
            CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,boundary-1)==ATARI8_MPT_UNSUPPORTED && !memcmp(&clock,&saved,sizeof clock));
            CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,UINT64_MAX)==ATARI8_MPT_LIMIT && !memcmp(&clock,&saved,sizeof clock));
            uint64_t entry=boundary+(phase+114u-boundary%114u)%114u+228u;
            CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,entry)==ATARI8_MPT_OK);
            CHECK(clock.remaining==(bank.samples[1].size-pauses[p])*2u);
            Atari8MptMd1 expected=stream; uint64_t first=clock.next_cycle,n=0;
            CHECK(first>entry && first%114u==109);
            while (clock.remaining) {
                Atari8MptMd1Frame frame;
                CHECK(atari8_mpt_md1_next(&expected,&frame)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
                CHECK(out.write.address==frame.address && out.write.value==frame.value && out.write.last==frame.last);
                CHECK(out.cycle==first+n*clock.period); ++n; ++writes;
            }
            CHECK(clock.finish_cycle==out.cycle+27u && stream.position==bank.samples[1].size);
            uint64_t sentinel=1234;
            CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&sentinel)==ATARI8_MPT_EOF && sentinel==1234); ++cases;
        }
    }
    CHECK(atari8_mpt_md1_trigger(&stream,2,0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
    Atari8MptMd1TimedFrame out;
    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
    Atari8MptMd1Clock saved=clock; uint64_t boundary=1234;
    CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&boundary)==ATARI8_MPT_UNSUPPORTED && boundary==1234);
    CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,out.cycle+1000)==ATARI8_MPT_UNSUPPORTED && !memcmp(&clock,&saved,sizeof clock));
    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&boundary)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_trigger(&stream,1,2)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,boundary+500)==ATARI8_MPT_OK && clock.remaining==512);
    for (unsigned i=0;i<2;++i) CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK && out.write.address==0xd205);
    CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&boundary)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_cancel(&stream)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,boundary+500)==ATARI8_MPT_OK && !clock.remaining && clock.finish_cycle==boundary+513);
    printf("PASS: MD1 J7 pause/resume: cases=%u tail_writes=%llu, phases/page edges, retrigger/cancel, guards and overflow\n",cases,(unsigned long long)writes);
    return 0;
}
