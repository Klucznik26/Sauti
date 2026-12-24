#include "../src/decoders/retro/atari8/atari8_mpt_md1_pcm.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void eof(Atari8MptMd1Pcm *s)
{
    Atari8MptMd1Pcm saved=*s; int16_t out[2]={1234,-2345};
    CHECK(atari8_mpt_md1_pcm_next(s,out)==ATARI8_MPT_EOF && out[0]==1234 && out[1]==-2345);
    CHECK(!memcmp(s,&saved,sizeof saved));
}
int main(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    const uint32_t rates[]={8000,44100,48000,192000}; uint64_t frames=0; unsigned cases=0;
    Atari8MptMd1Pcm s;
    for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
        Atari8MptBank bank; size_t bs=mpt_md1_fixture_bank(bytes,2);
        memset(bytes+32,0xf0,256); memset(bytes+32+256,0x0f,512);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        for (unsigned r=0;r<4;++r) for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned dc=0;dc<2;++dc) for(unsigned refresh=0;refresh<2;++refresh) {
            for (unsigned note=1;note<=2;++note) {
                unsigned ch=(r+ntsc+dc+note)&3u;
                CHECK(atari8_mpt_md1_pcm_open_timed(&s,&module,&bank,(uint8_t)note,ch,rates[r],ntsc!=0,dc!=0,refresh!=0)==ATARI8_MPT_OK);
                CHECK(s.clock.refresh==(refresh!=0));
                CHECK(s.length==s.end_cycle*s.pcm.cycle_units/s.pcm.clock_units && s.length>0);
                int16_t *gold=malloc((size_t)s.length*sizeof *gold); CHECK(gold);
                Atari8Pcm reference; CHECK(ntsc ? atari8_pcm_init_ntsc_exact(&reference,rates[r],1,dc!=0)
                    : atari8_pcm_init(&reference,1773447,rates[r],1,dc!=0));
                atari8_pcm_set_band_limited(&reference,dc!=0);
                /* Scalar volume-only trace: no chip or native renderer used. */
                uint64_t first=s.pending.cycle,event=first,nibble=0,count=0; uint8_t level[2]={0,0}; bool nonzero=false;
                Atari8MptSpan span=bank.samples[note-1]; unsigned period=variant==ATARI8_MPT_D8 ? 228 : 114;
                for (uint64_t cycle=1;cycle<=s.end_cycle;++cycle) {
                    int16_t expected[2];
                    if (atari8_pcm_feed(&reference,level,expected)) {
                        int16_t actual[2]; CHECK(atari8_mpt_md1_pcm_next(&s,actual)==ATARI8_MPT_OK);
                        CHECK(actual[0]==expected[0] && !actual[1]);
                        gold[count++]=actual[0]; nonzero|=actual[0]!=0;
                    }
                    if (cycle==event && nibble<span.size*2u) {
                        uint8_t packed=span.data[nibble/2]; level[0]=(nibble&1u) ? packed&15u : packed>>4;
                        ++nibble;
                        event=first+nibble*period+
                            (refresh && variant==ATARI8_MPT_D15 && !(nibble&1u) && ((nibble/2u)&255u)?1u:0);
                    }
                }
                CHECK(count==s.length && nonzero && s.cycle==s.end_cycle && !s.has_pending && !s.stream.active);
                CHECK(!memcmp(&s.pcm,&reference,sizeof reference));
                CHECK(s.core.pokey[0].audc[ch]==(uint8_t)(span.data[span.size-1]|0x10u)); eof(&s);
                if (rates[r]==44100) {
                    const uint64_t positions[]={0,s.length/2,s.length-1,s.length};
                    for (unsigned i=0;i<4;++i) {
                        CHECK(atari8_mpt_md1_pcm_seek(&s,positions[i])==ATARI8_MPT_OK && s.position==positions[i]);
                        CHECK(s.clock.refresh==(refresh!=0));
                        for (unsigned j=0;j<20 && s.position<s.length;++j) {
                            uint64_t pos=s.position; int16_t actual[2];
                            CHECK(atari8_mpt_md1_pcm_next(&s,actual)==ATARI8_MPT_OK && actual[0]==gold[pos] && !actual[1]);
                        }
                    }
                    eof(&s);
                }
                frames+=count; ++cases; free(gold);
            }
            CHECK(atari8_mpt_md1_pcm_open_timed(&s,&module,&bank,0,3,rates[r],ntsc!=0,dc!=0,refresh!=0)==ATARI8_MPT_OK);
            CHECK(s.end_cycle==13 && s.length==13u*(uint64_t)s.pcm.cycle_units/s.pcm.clock_units);
            while (s.position<s.length) { int16_t actual[2]; CHECK(atari8_mpt_md1_pcm_next(&s,actual)==ATARI8_MPT_OK && !actual[0] && !actual[1]); }
            CHECK(s.cycle==13); eof(&s); ++cases;
        }
    }
    Atari8MptBank bank; size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_pcm_open(&s,&module,&bank,1,0,48000,false,true)==ATARI8_MPT_OK);
    Atari8MptMd1Pcm saved=s;
    CHECK(atari8_mpt_md1_pcm_open(&s,&module,&bank,1,0,7999,false,true)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md1_pcm_open(&s,&module,NULL,1,0,48000,false,true)==ATARI8_MPT_NEEDS_SAMPLES && !memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md1_pcm_seek(&s,s.length+1)==ATARI8_MPT_BAD_FORMAT && !memcmp(&s,&saved,sizeof s));
    ++s.clock.expected.position; /* Inject a queue failure after some cycles. */
    for (;;) {
        saved=s; int16_t out[2]={1234,-2345};
        Atari8MptResult result=atari8_mpt_md1_pcm_next(&s,out);
        if (result==ATARI8_MPT_OK) continue;
        CHECK(result==ATARI8_MPT_BAD_FORMAT && out[0]==1234 && out[1]==-2345 && !memcmp(&s,&saved,sizeof s)); break;
    }
    printf("PASS: MD1 sample PCM: cases=%u frames=%llu, scalar trace, raw/refresh, PAL/exact NTSC, rates/DC, seek/reset, tails/EOF and atomic failures\n",
        cases,(unsigned long long)frames);
    return 0;
}
