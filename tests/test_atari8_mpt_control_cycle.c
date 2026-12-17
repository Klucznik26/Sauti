#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)

/* Independent test algorithm: keep every complete sequence state and find
 * the first exact recurrence. Production uses constant-memory Brent, not
 * this table. Normalization excludes only the two administrative counters. */
static Atari8MptControlCycle history(const Atari8Mpt *module,unsigned start,Atari8MptEndPolicy policy)
{
    Atari8MptSequence *seen=calloc(4096,sizeof *seen),state;
    Atari8MptControlCycle result={0};CHECK(seen);
    CHECK(atari8_mpt_sequence_open(&state,module,start,UINT64_MAX)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&state,policy)==ATARI8_MPT_OK);
    for(unsigned calls=0;calls<4096;++calls){
        Atari8MptSequence key=state;key.calls=key.call_limit=0;
        for(unsigned i=0;i<calls;++i)if(!memcmp(&seen[i],&key,sizeof key)){
            result.intro_calls=i;result.loop_calls=calls-i;free(seen);return result;
        }
        seen[calls]=key;
        Atari8MptSequenceFrame frame;
        Atari8MptResult r=atari8_mpt_sequence_step(&state,&frame);
        if(r!=ATARI8_MPT_OK && r!=ATARI8_MPT_EOF)
            fprintf(stderr,"history error=%u calls=%llu row=%u position=%u\n",(unsigned)r,
                (unsigned long long)state.calls,state.row,state.next_position);
        CHECK(r==ATARI8_MPT_OK || r==ATARI8_MPT_EOF);
        if(!state.playing){result.end_calls=state.calls;result.end_reason=state.end_reason;free(seen);return result;}
    }
    CHECK(0);free(seen);return result;
}
static void same_result(const Atari8MptControlCycle *a,const Atari8MptControlCycle *b)
{
    CHECK(a->intro_calls==b->intro_calls&&a->loop_calls==b->loop_calls&&
          a->end_calls==b->end_calls&&a->end_reason==b->end_reason);
}
static void matrix(void)
{
    unsigned cases=0;
    for(unsigned variant=0;variant<4;++variant)for(unsigned mode=0;mode<7;++mode)
    for(unsigned policy=0;policy<2;++policy){
        uint8_t p0[]={0x40,12,0xfe,0xfe,0xfe},p1[]={0xc2,0xd3,25,0xfe,0xfe,0xfe};
        const uint8_t *patterns[]={p0,p1,NULL,NULL};
        const size_t sizes[]={sizeof p0,sizeof p1,0,0};
        uint8_t tracks[4][8];
        for(unsigned ch=0;ch<4;++ch){
            const uint8_t base[]={0,0,1,7,0xff,1,0xfe,0};memcpy(tracks[ch],base,8);
            if(mode==1)tracks[ch][5]=0; /* Loop returns to the intro pattern. */
            if(mode==2)tracks[ch][4]=0xfe; /* Explicit STOP, no track0 boundary. */
            if(mode==3)tracks[ch][5]=3; /* Jump to a STOP. */
            if(mode==4)tracks[ch][2]=2; /* Missing pattern retains latches/byte skip. */
            if(mode==5)tracks[ch][0]=tracks[ch][2]=2;
        }
        if(mode==6){p0[0]=0xc0;p0[1]=0xd1;p1[0]=0xc0;} /* Spacing and tempo changes. */
        uint8_t bytes[4096];size_t size=mpt_sequence_fixture(bytes,patterns,sizes,
            (const uint8_t (*)[8])tracks,3,2);
        Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        const unsigned starts[]={0,1};
        for(unsigned i=0;i<2;++i){
            Atari8Mpt before=module;uint8_t saved[4096];memcpy(saved,bytes,sizeof saved);
            Atari8MptControlCycle expected=history(&module,starts[i],(Atari8MptEndPolicy)policy),actual;
            CHECK(atari8_mpt_analyze_control(&module,starts[i],(Atari8MptEndPolicy)policy,16384,&actual)==ATARI8_MPT_OK);
            same_result(&actual,&expected);
            CHECK(!memcmp(&module,&before,sizeof module)&&!memcmp(bytes,saved,sizeof saved));
            ++cases;
        }
    }
    printf("PASS: MPT/MPD/MD1/MD2 control cycles: %u exact full-history cases\n",cases);
}
static void finite_and_errors(void)
{
    const uint8_t p[]={0xfe},*patterns[]={p,p,p,p};const size_t sizes[]={1,1,1,1};
    uint8_t tracks[4][8]={{0}};
    for(unsigned ch=0;ch<4;++ch)tracks[ch][2]=0xfe;
    uint8_t bytes[4096];size_t size=mpt_sequence_fixture(bytes,patterns,sizes,
        (const uint8_t (*)[8])tracks,1,2);
    Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
    Atari8MptControlCycle result={11,22,33,ATARI8_MPT_ENDED_STOP},saved=result;
    CHECK(atari8_mpt_analyze_control(NULL,0,ATARI8_MPT_END_STRICT,10,&result)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&result,&saved,sizeof result));
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,0,&result)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,1000001,&result)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_analyze_control(&module,0,(Atari8MptEndPolicy)2,10,&result)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_analyze_control(&module,128,ATARI8_MPT_END_STRICT,10,&result)==ATARI8_MPT_OUT_OF_RANGE);
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,10,NULL)==ATARI8_MPT_BAD_FORMAT);
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,1,&result)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&result,&saved,sizeof result));
    Atari8MptControlCycle expected=history(&module,0,ATARI8_MPT_END_STRICT);
    CHECK(expected.end_reason==ATARI8_MPT_ENDED_STOP&&expected.end_calls==3);
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,expected.end_calls-1,&result)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&result,&saved,sizeof result));
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,expected.end_calls,&result)==ATARI8_MPT_OK);
    same_result(&result,&expected);
    /* A finite container boundary is discovered without one extra PLAY. */
    module.track_length[0]=2;
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_TRACK0,2,&result)==ATARI8_MPT_OK);
    CHECK(result.end_calls==2&&result.end_reason==ATARI8_MPT_ENDED_TRACK0&&!result.loop_calls);
    /* Pure order jump cycle and invalid pattern prefix leave output intact. */
    result=saved;module.track_length[0]=258;
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_TRACK0,10,&result)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&result,&saved,sizeof result));
    module.track_length[0]=8;
    /* Immutable bytes are changed through their owner below. */
    bytes[module.tracks[0].data-bytes]=0xff;bytes[module.tracks[0].data-bytes+1]=0;
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,10,&result)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&result,&saved,sizeof result));
    bytes[module.tracks[0].data-bytes]=64;
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,10,&result)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&result,&saved,sizeof result));
    bytes[module.tracks[0].data-bytes]=0xff;bytes[module.tracks[0].data-bytes+1]=1;module.track_length[0]=2;
    CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,10,&result)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&result,&saved,sizeof result));
}
static void raw_timers(void)
{
    const uint8_t bytes[]={0xbf,0xc3,12,0xfe},*patterns[]={bytes,NULL,NULL,NULL};
    const size_t sizes[]={sizeof bytes,0,0,0};
    const uint8_t tracks[4][8]={{0,0,0xff,0},{0,0,0xff,0},{0,0,0xff,0},{0,0,0xff,0}};
    const uint8_t tempos[]={0,1,128,255};unsigned cases=0;
    for(unsigned variant=0;variant<4;++variant)for(unsigned t=0;t<4;++t)for(unsigned rows=0;rows<=2;++rows){
        uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,(uint8_t)rows,tempos[t]);
        Atari8Mpt module;CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        Atari8MptControlCycle expected=history(&module,0,ATARI8_MPT_END_STRICT),actual;
        CHECK(expected.loop_calls>0);
        CHECK(atari8_mpt_analyze_control(&module,0,ATARI8_MPT_END_STRICT,16384,&actual)==ATARI8_MPT_OK);
        same_result(&actual,&expected);++cases;
    }
    printf("PASS: control-cycle raw byte timers and spacing: %u exact history cases\n",cases);
}
int main(void)
{matrix();raw_timers();finite_and_errors();puts("PASS: control-cycle finite boundaries, immutable input, transactional errors");return 0;}
