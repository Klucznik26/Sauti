#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static Atari8MptResult resume(Atari8MptMd1Clock *clock,const Atari8MptMd1 *stream,
    uint64_t entry,Atari8MptMd1HalfChange change,unsigned stage,const uint8_t *unmapped)
{
    if (stage>=3) return atari8_mpt_md1_clock_resume_sync(clock,stream,entry,change,
        stage==3 ? ATARI8_MD1_SYNC_AFTER_PATCH : ATARI8_MD1_SYNC_BEFORE_DAC);
    if (stage==2) return atari8_mpt_md1_clock_resume_prepared(clock,stream,entry,change);
    if (stage==1) return atari8_mpt_md1_clock_resume_loaded(clock,stream,entry,change);
    return atari8_mpt_md1_clock_resume_half(clock,stream,entry,change,unmapped);
}
/* Hardware phase equation: WSYNC write deadline 103, release at 105.
 * Argument is the ending edge of the first store, not its physical slot. */
static uint64_t expected_dac(uint64_t end,bool two)
{ return ((end+9u)/114u)*114u+105u+(two?118u:4u); }
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    const unsigned positions[]={0,1,254,255,511}; uint64_t writes=0; unsigned cases=0;
    for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
        Atari8MptBank bank; size_t bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        /* A store checkpoint can still carry RDY. No music, or one idle
         * cycle, must preserve that window rather than issuing another store. */
        for(unsigned point=0;point<2;++point) for(unsigned delay=0;delay<2;++delay) {
            Atari8MptMd1 stream; Atari8MptMd1Clock clock; Atari8MptMd1TimedFrame out;
            CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_trigger(&stream,2,0)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
            uint64_t high=out.cycle,checkpoint;
            Atari8MptMd1SyncPoint stage=point?ATARI8_MD1_SYNC_BEFORE_DAC:ATARI8_MD1_SYNC_AFTER_PATCH;
            CHECK(atari8_mpt_md1_clock_sync_boundary(&clock,&stream,stage,&checkpoint)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_resume_sync(&clock,&stream,checkpoint+delay,ATARI8_MD1_HALF_KEEP,stage)==ATARI8_MPT_OK);
            CHECK(clock.next_cycle==high+clock.period+(point&&delay?1u:0u));
        }
        for (unsigned loaded=0;loaded<5;++loaded) for (unsigned phase=0;phase<114;++phase) for (unsigned p=0;p<5;++p) for (unsigned action=0;action<5;++action) {
            Atari8MptMd1 stream; Atari8MptMd1Clock clock;
            CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
            unsigned owner=(phase+positions[p])&3u;
            CHECK(atari8_mpt_md1_trigger(&stream,2,owner)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open(&clock,&stream,0)==ATARI8_MPT_OK);
            Atari8MptMd1TimedFrame out;
            for (unsigned i=0;i<positions[p]*2+1;++i) CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
            uint64_t checkpoint;
            CHECK((loaded>=3 ? atari8_mpt_md1_clock_sync_boundary(&clock,&stream,
                    loaded==3 ? ATARI8_MD1_SYNC_AFTER_PATCH : ATARI8_MD1_SYNC_BEFORE_DAC,&checkpoint)
                : loaded==2 ? atari8_mpt_md1_clock_prepared_boundary(&clock,&stream,&checkpoint)
                : loaded ? atari8_mpt_md1_clock_loaded_boundary(&clock,&stream,&checkpoint)
                : atari8_mpt_md1_clock_half_boundary(&clock,&stream,&checkpoint))==ATARI8_MPT_OK && checkpoint==out.cycle+(loaded==4 ? (variant==ATARI8_MPT_D8 ? 113u : 17u)
                    : loaded==3 ? (variant==ATARI8_MPT_D8 ? 11u : 13u)
                    : loaded==2 ? 7u : (loaded ? 5u : 0u)));
            uint8_t y=(uint8_t)positions[p],packed=bank.samples[1].data[positions[p]],unmapped=0xab;
            Atari8MptMd1HalfChange change=ATARI8_MD1_HALF_KEEP;
            if (action==1) { CHECK(atari8_mpt_md1_cancel(&stream)==ATARI8_MPT_OK); change=ATARI8_MD1_HALF_CANCEL; }
            if (action>=2) {
                uint8_t note=action==2 ? 1 : (action==3 ? 2 : 0);
                CHECK(atari8_mpt_md1_trigger(&stream,note,(owner+1u)&3u)==ATARI8_MPT_OK);
                if (!loaded) packed=action==4 ? unmapped : bank.samples[note-1].data[y];
                change=ATARI8_MD1_HALF_TRIGGER;
            }
            Atari8MptMd1Clock saved=clock; Atari8MptMd1 before=stream;
            CHECK(resume(&clock,&stream,checkpoint-1,change,loaded,&unmapped)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&clock,&saved,sizeof clock) && !memcmp(&stream,&before,sizeof stream));
            CHECK(resume(&clock,&stream,UINT64_MAX,change,loaded,&unmapped)==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&clock,&saved,sizeof clock));
            uint64_t entry=checkpoint+(phase+114u-checkpoint%114u)%114u+228u;
            if (action==4 && !loaded) {
                CHECK(atari8_mpt_md1_clock_resume_half(&clock,&stream,entry,change,NULL)==ATARI8_MPT_UNSUPPORTED);
                CHECK(!memcmp(&clock,&saved,sizeof clock));
            }
            CHECK(resume(&clock,&stream,entry,change,loaded,&unmapped)==ATARI8_MPT_OK);
            uint64_t low_cycle=clock.next_cycle;
            if (loaded==4) CHECK(low_cycle==entry+5u);
            else {
                uint64_t sync=entry+(loaded==3 ? 4u : (variant==ATARI8_MPT_D8 ? 11u : 17u)
                    -(loaded==2 ? 7u : (loaded ? 5u : 0u)));
                CHECK(low_cycle==expected_dac(sync,loaded!=3 && variant==ATARI8_MPT_D8));
            }
            CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
            CHECK(out.cycle==low_cycle && out.write.address==0xd201+2*owner && out.write.value==(uint8_t)(packed|0x10u)); ++writes;
            if (action==0) CHECK(stream.position==positions[p]+1 && stream.active==(positions[p]+1<512));
            if (action==1) CHECK(stream.position==positions[p]+1 && !stream.active && stream.channel==255);
            if (action==2 || action==3) {
                CHECK(stream.position==(y==255 ? 256u : 0u));
                CHECK(stream.active==!(action==2 && y==255) && stream.channel==((owner+1u)&3u));
            }
            if (action==4) CHECK(!stream.active && stream.channel==((owner+1u)&3u));
            if (!stream.active) {
                bool direct=(action==0 || action==1) ? positions[p]+1==512 : action==2;
                CHECK(out.write.last && clock.finish_cycle==low_cycle+(direct ? 27u : (y==255 ? 31u : 18u)));
            } else {
                CHECK(!out.write.last);
                uint64_t boundary;
                CHECK(atari8_mpt_md1_clock_boundary(&clock,&stream,&boundary)==ATARI8_MPT_OK);
                CHECK(boundary==low_cycle+(y==255 ? 18u : 5u));
                uint64_t sync=boundary+(variant==ATARI8_MPT_D8 ? 41u : 47u)-(action>=2 ? 0u : 7u);
                CHECK(clock.next_cycle==expected_dac(sync,variant==ATARI8_MPT_D8));
                CHECK(clock.next_cycle%114u==109u);
                if (action>=2) {
                    CHECK(clock.fresh_entry);
                    unsigned sensitive=variant==ATARI8_MPT_D8 ? 74 : 68;
                    uint64_t again=boundary+(sensitive+114u-boundary%114u)%114u+114u;
                    Atari8MptMd1 fresh=stream; fresh.position=0; Atari8MptMd1Clock reference;
                    CHECK(atari8_mpt_md1_clock_open(&reference,&fresh,again)==ATARI8_MPT_OK);
                    CHECK(atari8_mpt_md1_clock_resume(&clock,&stream,again)==ATARI8_MPT_OK && clock.next_cycle==reference.next_cycle);
                }
                Atari8MptMd1 expected=stream; uint64_t first=clock.next_cycle,n=0;
                while (clock.remaining) {
                    Atari8MptMd1Frame frame; CHECK(atari8_mpt_md1_next(&expected,&frame)==ATARI8_MPT_OK);
                    CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&out)==ATARI8_MPT_OK);
                    CHECK(out.cycle==first+n*clock.period && out.write.address==frame.address && out.write.value==frame.value && out.write.last==frame.last);
                    ++n; ++writes;
                }
                CHECK(clock.finish_cycle==out.cycle+27u);
            }
            uint64_t sentinel=1234;
            saved=clock;
            CHECK(atari8_mpt_md1_clock_sync_boundary(&clock,&stream,(Atari8MptMd1SyncPoint)99,&sentinel)==ATARI8_MPT_BAD_FORMAT && sentinel==1234);
            CHECK(atari8_mpt_md1_clock_resume_sync(&clock,&stream,0,ATARI8_MD1_HALF_KEEP,(Atari8MptMd1SyncPoint)99)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&clock,&saved,sizeof clock));
            CHECK(atari8_mpt_md1_clock_sync_boundary(&clock,&stream,ATARI8_MD1_SYNC_BEFORE_DAC,&sentinel)==ATARI8_MPT_EOF && sentinel==1234);
            CHECK(atari8_mpt_md1_clock_half_boundary(&clock,&stream,&sentinel)==ATARI8_MPT_EOF && sentinel==1234); ++cases;
        }
    }
    printf("PASS: MD1 half-byte and WSYNC resume: cases=%u writes=%llu, old-channel tail, keep/retrigger/cancel/empty, page skips, fresh J7 and overflow\n",cases,(unsigned long long)writes);
    return 0;
}
