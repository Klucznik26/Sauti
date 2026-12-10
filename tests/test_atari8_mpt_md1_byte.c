#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
/* Hardware phase equation: WSYNC write deadline 103, release at 105.
 * Argument is the ending edge of the first store, not its physical slot. */
static uint64_t expected_dac(uint64_t end,bool two)
{ return ((end+9u)/114u)*114u+105u+(two?118u:4u); }
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    const unsigned positions[]={1,255,256,512}; unsigned cases=0; uint64_t writes=0;
    for (unsigned mode=ATARI8_MPT_D8;mode<=ATARI8_MPT_D15;++mode) {
        Atari8MptBank bank; size_t bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)mode,&bank)==ATARI8_MPT_OK);
        for (unsigned phase=0;phase<114;++phase) for (unsigned p=0;p<4;++p) for (unsigned action=0;action<5;++action) {
            Atari8MptMd1 stream; Atari8MptMd1Clock clock; Atari8MptMd1TimedFrame out;
            CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_trigger(&stream,2,phase&3u)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
            uint64_t boundary=1234;
            CHECK(atari8_mpt_md1_clock_byte_boundary(&clock,&stream,&boundary)==ATARI8_MPT_UNSUPPORTED && boundary==1234);
            for (unsigned i=0;i<positions[p]*2;++i) CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_byte_boundary(&clock,&stream,&boundary)==ATARI8_MPT_OK && boundary==out.cycle);
            Atari8MptMd1HalfChange change=ATARI8_MD1_HALF_KEEP;
            if (action==1) { CHECK(atari8_mpt_md1_cancel(&stream)==ATARI8_MPT_OK); change=ATARI8_MD1_HALF_CANCEL; }
            if (action>=2) {
                CHECK(atari8_mpt_md1_trigger(&stream,action==2 ? 1 : action==3 ? 2 : 0,(phase+1)&3u)==ATARI8_MPT_OK);
                change=ATARI8_MD1_HALF_TRIGGER;
            }
            Atari8MptMd1Clock saved=clock; Atari8MptMd1 before=stream;
            CHECK(atari8_mpt_md1_clock_resume_byte(&clock,&stream,boundary-1,change)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream));
            CHECK(atari8_mpt_md1_clock_resume_byte(&clock,&stream,UINT64_MAX,change)==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream));
            CHECK(atari8_mpt_md1_clock_resume_byte(&clock,&stream,boundary+500,(Atari8MptMd1HalfChange)99)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream));
            uint64_t entry=boundary+(phase+114u-boundary%114u)%114u+228u;
            CHECK(atari8_mpt_md1_clock_resume_byte(&clock,&stream,entry,change)==ATARI8_MPT_OK);
            bool page=!(positions[p]&255u);
            if (action==0) CHECK(stream.position==positions[p] && stream.active==(positions[p]<512));
            if (action==1) CHECK(stream.position==positions[p] && !stream.active && stream.channel==255);
            if (action==2 || action==3) CHECK(stream.position==(page ? 256u : 0u) && stream.active==!(page && action==2));
            if (action==4) CHECK(!stream.active && stream.position==0);
            if (stream.active) {
                uint64_t sync=entry+(page ? 18u : 5u)+(mode==ATARI8_MPT_D8 ? 41u : 47u)-(action>=2 ? 0u : 7u);
                uint64_t first=expected_dac(sync,mode==ATARI8_MPT_D8),n=0;
                CHECK(clock.next_cycle==first);
                Atari8MptMd1 expected=stream;
                while (clock.remaining) {
                    Atari8MptMd1Frame frame; CHECK(atari8_mpt_md1_next(&expected,&frame)==ATARI8_MPT_OK);
                    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
                    CHECK(out.cycle==first+n*clock.period && out.write.address==frame.address && out.write.value==frame.value && out.write.last==frame.last);
                    ++n; ++writes;
                }
                CHECK(clock.finish_cycle==out.cycle+27u);
            } else {
                bool direct=(action==0 || action==1) ? positions[p]==512 : action==2;
                CHECK(!clock.remaining && clock.finish_cycle==entry+(direct ? 27u : page ? 31u : 18u));
                Atari8MptMd1TimedFrame sentinel; memset(&sentinel,0xa5,sizeof sentinel); out=sentinel;
                saved=clock; before=stream;
                CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream) && !memcmp(&out,&sentinel,sizeof out));
            }
            ++cases;
        }
    }
    printf("PASS: MD1 post-lower-STA resume: cases=%u writes=%llu, pending INY/page, retrigger/cancel/empty, final byte and transactional failures\n",cases,(unsigned long long)writes);
    return 0;
}
