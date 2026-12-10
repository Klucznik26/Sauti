#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    Atari8MptInitFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_init_plan(0,0x4000,0x0bcd,0,NULL)==ATARI8_MPT_BAD_FORMAT);
    for(unsigned command=3;command<9;++command){
        CHECK(atari8_mpt_init_plan(command,0x4000,0x0bcd,0,&out)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&out,&guard,sizeof out));
    }
    unsigned cases=0;
    for(unsigned phase=0;phase<256;++phase)for(unsigned low=0;low<256;++low)for(unsigned command=0;command<3;++command){
        Atari8MptInitFrame plan;
        CHECK(atari8_mpt_init_plan(command,(uint16_t)(0x6000+low),(uint16_t)(0x3200+phase),0,&plan)==ATARI8_MPT_OK);
        uint64_t end=plan.end_cycle;
        CHECK(end>=1125u&&end<1600u);
        for(unsigned i=0;i<9;++i){
            CHECK(plan.writes[i].address==0xd208u-i&&!plan.writes[i].value);
            CHECK(plan.writes[i].cycle<end);
            if(i)CHECK(plan.writes[i].cycle-plan.writes[i-1].cycle>=10u&&plan.writes[i].cycle-plan.writes[i-1].cycle<=11u);
        }
        CHECK(atari8_mpt_init_plan(command,(uint16_t)(0x6000+low),(uint16_t)(0x3200+phase),UINT64_MAX-end,&plan)==ATARI8_MPT_OK&&plan.end_cycle==UINT64_MAX);
        CHECK(atari8_mpt_init_plan(command,(uint16_t)(0x6000+low),(uint16_t)(0x3200+phase),UINT64_MAX-end+1,&out)==ATARI8_MPT_LIMIT&&!memcmp(&out,&guard,sizeof out));
        ++cases;
    }
    const unsigned first[]={1254,1035,1041},end[]={1344,1125,1165};
    for(unsigned command=0;command<3;++command){
        CHECK(atari8_mpt_init_plan(command,0x4000,0x0bcd,0,&out)==ATARI8_MPT_OK);
        CHECK(out.writes[0].cycle==first[command]&&out.end_cycle==end[command]);
    }
    for(unsigned refresh=0;refresh<2;++refresh){
        Atari8MptResult (*queue)(Atari8MptPcm *,unsigned,uint16_t,uint16_t,uint64_t,Atari8MptInitFrame *)=
            refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue;
        Atari8MptPcm audio;CHECK(atari8_mpt_pcm_open(&audio,48000,false,true,false)==ATARI8_MPT_OK);
        Atari8MptPcm before=audio;out=guard;
        CHECK(queue(&audio,9,0x4000,0x0bcd,0,&out)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
        CHECK(queue(&audio,0,0x4000,0x0bcd,UINT64_MAX,&out)==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
        CHECK(queue(&audio,0,0x4000,0x0bcd,0,&out)==ATARI8_MPT_OK);
        before=audio;out=guard;
        CHECK(queue(&audio,2,0x4000,0x0bcd,2000,&out)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
        int16_t pcm[512][2];size_t n;
        CHECK(atari8_mpt_pcm_read(&audio,pcm,512,&n)==ATARI8_MPT_EOF&&n>0);
        before=audio;
        CHECK(queue(&audio,2,0x4000,0x0bcd,0,&out)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
        CHECK(queue(&audio,2,0x4000,0x0bcd,audio.cycle,&out)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_read(&audio,pcm,512,&n)==ATARI8_MPT_EOF);
    }
    printf("PASS: native MPT INIT: %u timing/overflow cases, standard call times, queue ownership and rollback\n",cases);return 0;
}
