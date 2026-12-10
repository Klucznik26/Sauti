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
    uint64_t writes=0;
    for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
        size_t bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
        for (unsigned phase=0;phase<114;++phase) for (unsigned channel=0;channel<4;++channel)
            for (unsigned note=1;note<=2;++note) {
                CHECK(atari8_mpt_md1_trigger(&stream,(uint8_t)note,channel)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md1_clock_open(&clock,&stream,phase)==ATARI8_MPT_OK);
                CHECK(clock.period==(variant==ATARI8_MPT_D8 ? 228 : 114));
                uint64_t total=bank.samples[note-1].size*2u,first=clock.next_cycle;
                CHECK(first>phase && first%114u==109 && clock.finish_cycle==first+(total-1)*clock.period+27u);
                for (uint64_t i=0;i<total;++i) {
                    Atari8MptMd1TimedFrame frame;
                    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&frame)==ATARI8_MPT_OK);
                    CHECK(frame.cycle==first+i*clock.period && frame.write.address==0xd201+2*channel);
                    CHECK(frame.write.last==(i+1==total)); ++writes;
                }
                Atari8MptMd1Clock saved=clock; Atari8MptMd1 before=stream;
                Atari8MptMd1TimedFrame out,old; memset(&out,0xa5,sizeof out); old=out;
                CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream) && !memcmp(&out,&old,sizeof out));
            }
    }
    CHECK(atari8_mpt_md1_trigger(&stream,1,0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
    uint64_t shift=(UINT64_MAX-clock.finish_cycle)/114u*114u;
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,shift)==ATARI8_MPT_OK);
    Atari8MptMd1Clock saved=clock;
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,shift+114u)==ATARI8_MPT_LIMIT && !memcmp(&clock,&saved,sizeof clock));
    Atari8MptMd1TimedFrame out,old; memset(&out,0xa5,sizeof out); old=out;
    CHECK(atari8_mpt_md1_next(&stream,&out.write)==ATARI8_MPT_OK);
    Atari8MptMd1 before=stream;
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_UNSUPPORTED && !memcmp(&clock,&saved,sizeof clock));
    out=old;
    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&stream,&before,sizeof stream) && !memcmp(&clock,&saved,sizeof clock) && !memcmp(&out,&old,sizeof out));
    CHECK(atari8_mpt_md1_cancel(&stream)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,123)==ATARI8_MPT_OK && !clock.remaining && clock.finish_cycle==136);
    saved=clock;
    CHECK(atari8_mpt_md1_clock_open(&clock,&stream,UINT64_MAX-12u)==ATARI8_MPT_LIMIT && !memcmp(&clock,&saved,sizeof clock));
    printf("PASS: MD1 continuous clock: %llu timed writes, 114 entry phases, D8/D15, page ends, EOF, interruption guards and overflow\n",(unsigned long long)writes);
    return 0;
}
