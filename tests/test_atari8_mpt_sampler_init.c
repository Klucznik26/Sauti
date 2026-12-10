#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    const unsigned commands[]={3,5,6,7},cycles[]={51,100,77,53};unsigned cases=0;
    Atari8MptSamplerInitFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
    for(unsigned command=0;command<10;++command)if(command!=3&&command!=5&&command!=6&&command!=7){
        CHECK(atari8_mpt_sampler_init_plan(command,0,0xbcd,0,false,&out)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&out,&guard,sizeof out));
    }
    CHECK(atari8_mpt_sampler_init_plan(3,0,0xbcd,0,false,NULL)==ATARI8_MPT_BAD_FORMAT);
    for(unsigned c=0;c<4;++c){
        CHECK(atari8_mpt_sampler_init_plan(commands[c],0,0xbcd,0,false,&out)==ATARI8_MPT_OK);
        CHECK(out.end_cycle==cycles[c]);
        if(commands[c]==6)CHECK(out.write.cycle==47&&out.write_count==1&&out.next_address==0xd2d);
        if(commands[c]==5)CHECK(out.next_address==0xc80&&out.boundary==ATARI8_MPT_INIT_MD1_J7);
    }
    CHECK(atari8_mpt_sampler_init_plan(5,255,0xbcd,0,false,&out)==ATARI8_MPT_OK&&out.end_cycle==95);
    for(unsigned phase=0;phase<256;++phase)for(unsigned x=0;x<256;++x)for(unsigned c=0;c<4;++c){
        Atari8MptSamplerInitFrame plan;
        CHECK(atari8_mpt_sampler_init_plan(commands[c],(uint8_t)x,(uint16_t)(0x3200+phase),0,false,&plan)==ATARI8_MPT_OK);
        CHECK(plan.end_cycle>=51&&plan.end_cycle<=103&&plan.write_count==(commands[c]==6));
        uint64_t duration=plan.end_cycle;
        CHECK(atari8_mpt_sampler_init_plan(commands[c],(uint8_t)x,(uint16_t)(0x3200+phase),UINT64_MAX-duration,false,&plan)==ATARI8_MPT_OK&&plan.end_cycle==UINT64_MAX);
        out=guard;CHECK(atari8_mpt_sampler_init_plan(commands[c],(uint8_t)x,(uint16_t)(0x3200+phase),UINT64_MAX-duration+1,false,&out)==ATARI8_MPT_LIMIT&&!memcmp(&out,&guard,sizeof out));
        ++cases;
    }
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned c=0;c<4;++c){
        Atari8MptPcm audio;CHECK(atari8_mpt_pcm_open(&audio,48000,false,true,false)==ATARI8_MPT_OK);
        CHECK(atari8_core_write(&audio.core,0xd200,7)&&atari8_core_write(&audio.core,0xd201,0xaf));
        Atari8MptPcm before=audio;out=guard;
        CHECK(atari8_mpt_sampler_init_queue(&audio,4,0,0xbcd,0,refresh!=0,&out)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
        CHECK(atari8_mpt_sampler_init_queue(&audio,commands[c],0,0xbcd,UINT64_MAX,refresh!=0,&out)==ATARI8_MPT_LIMIT&&!memcmp(&audio,&before,sizeof audio));
        CHECK(atari8_mpt_sampler_init_queue(&audio,commands[c],0,0xbcd,0,refresh!=0,&out)==ATARI8_MPT_OK);
        before=audio;Atari8MptSamplerInitFrame saved=out;
        CHECK(atari8_mpt_sampler_init_queue(&audio,commands[c],1,0xbcd,1000,refresh!=0,&out)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&audio,&before,sizeof audio)&&!memcmp(&out,&saved,sizeof out));
        int16_t pcm[32][2];size_t n;
        CHECK(atari8_mpt_pcm_read(&audio,pcm,32,&n)==ATARI8_MPT_EOF&&n);
        CHECK(audio.core.pokey[0].audc[0]==0xaf); /* No fabricated clear. */
        before=audio;
        CHECK(atari8_mpt_sampler_init_queue(&audio,commands[c],0,0xbcd,0,refresh!=0,&out)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&audio,&before,sizeof audio));
        CHECK(atari8_mpt_sampler_init_queue(&audio,commands[c],1,0xbcd,audio.cycle,refresh!=0,&out)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_read(&audio,pcm,32,&n)==ATARI8_MPT_EOF);
    }
    printf("PASS: native sampler INIT 3/5/6/7: %u timing/overflow cases; MD1/MD2 loop boundaries, retained latches, PCM queue and atomic refusal\n",cases);return 0;
}
