/* Local-module control-cycle evidence, not an analog PCM or duration oracle. */
#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned number(const char *text,unsigned max)
{
    CHECK(text&&*text);unsigned n=0;
    while(*text){unsigned digit=(unsigned char)*text++-'0';CHECK(digit<10&&digit<=max&&n<=(max-digit)/10);n=n*10+digit;}
    return n;
}
static uint8_t *load(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
    CHECK(n>0&&n<=1024*1024&&!fseek(f,0,SEEK_SET));
    uint8_t *data=malloc((size_t)n);CHECK(data&&fread(data,1,(size_t)n,f)==(size_t)n&&!fclose(f));
    *size=(size_t)n;return data;
}
static void advance(Atari8MptSequence *state,uint64_t count)
{
    Atari8MptSequenceFrame frame;
    for(uint64_t i=0;i<count;++i)CHECK(atari8_mpt_sequence_step(state,&frame)==ATARI8_MPT_OK);
}
static void state_equal(Atari8MptSequence a,Atari8MptSequence b)
{
    a.calls=b.calls=0;
    CHECK(!memcmp(&a,&b,sizeof a));
}
int main(int argc,char **argv)
{
    if(argc!=6&&argc!=8){fprintf(stderr,"usage: probe MODULE VARIANT START END_POLICY BUDGET [INSTRUMENT_ADDRESS INSTRUMENT_FILE]\n");return 2;}
    unsigned variant=number(argv[2],3),start=number(argv[3],127),policy=number(argv[4],1),budget=number(argv[5],1000000);
    size_t size;uint8_t *data=load(argv[1],&size),*extra=NULL;
    Atari8MptInstrumentMemory memory={0};
    if(argc==8){memory.address=(uint16_t)number(argv[6],65535);extra=load(argv[7],&memory.size);memory.data=extra;}
    Atari8Mpt module;CHECK(atari8_mpt_parse_instruments(data,size,(Atari8MptVariant)variant,extra?&memory:NULL,&module)==ATARI8_MPT_OK);
    Atari8MptControlCycle result;
    Atari8MptResult r=atari8_mpt_analyze_control(&module,start,(Atari8MptEndPolicy)policy,budget,&result);
    if(r!=ATARI8_MPT_OK){printf("control result=%u\n",(unsigned)r);free(extra);free(data);return 1;}
    Atari8MptSequence state;CHECK(atari8_mpt_sequence_open(&state,&module,start,UINT64_MAX)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&state,(Atari8MptEndPolicy)policy)==ATARI8_MPT_OK);
    if(result.loop_calls){
        CHECK(!result.end_calls&&result.end_reason==ATARI8_MPT_ENDED_NONE);
        advance(&state,result.intro_calls);Atari8MptSequence next=state;
        advance(&next,result.loop_calls);state_equal(state,next);
        /* Verify every event and state through two more complete periods. */
        for(unsigned period=0;period<2;++period)for(uint64_t i=0;i<result.loop_calls;++i){
            Atari8MptSequenceFrame a,b;
            CHECK(atari8_mpt_sequence_step(&state,&a)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_sequence_step(&next,&b)==ATARI8_MPT_OK);
            a.call=b.call=0;CHECK(!memcmp(&a,&b,sizeof a));state_equal(state,next);
        }
    }else{
        CHECK(!result.intro_calls&&result.end_reason!=ATARI8_MPT_ENDED_NONE);
        advance(&state,result.end_calls);
        Atari8MptSequenceFrame frame;
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_EOF);
        CHECK(!state.playing&&state.calls==result.end_calls&&state.end_reason==result.end_reason);
    }
    printf("PASS: control intro=%llu loop=%llu end=%llu reason=%u; full states/events replayed, no PCM-period claim\n",
        (unsigned long long)result.intro_calls,(unsigned long long)result.loop_calls,
        (unsigned long long)result.end_calls,(unsigned)result.end_reason);
    free(extra);free(data);return 0;
}
