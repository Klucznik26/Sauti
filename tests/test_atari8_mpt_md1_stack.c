#include "../src/decoders/retro/atari8/atari8_mpt_md1_stack.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    uint8_t bytes[8224],seed[256];Atari8MptBank bank;
    size_t size=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,size,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<256;++i)seed[i]=(uint8_t)(i*73u+19u);
    for(unsigned sp=0;sp<256;++sp){
        Atari8MptMd1Stack stack,before;uint8_t value=0x5a;
        CHECK(atari8_mpt_md1_stack_open(&stack,seed,(uint8_t)sp)==ATARI8_MPT_OK);
        for(unsigned i=0;i<256;++i){CHECK(atari8_mpt_md1_stack_read(&stack,(uint16_t)(0x100u+i),&value));CHECK(value==seed[i]);}
        before=stack;
        value=0x5a;
        CHECK(!atari8_mpt_md1_stack_read(&stack,0xff,&value));
        CHECK(!atari8_mpt_md1_stack_read(&stack,0x200,&value));
        CHECK(!atari8_mpt_md1_stack_read(&stack,0x100,NULL));
        CHECK(value==0x5a);
        CHECK(atari8_mpt_md1_stack_init_call(&stack,5,0xbcd,0xffff)==ATARI8_MPT_UNSUPPORTED);
        CHECK(atari8_mpt_md1_stack_sampler(&stack,0xbcd,0x1234)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&stack,&before,sizeof stack));
        for(unsigned i=0;i<3;++i){const unsigned cmds[]={0,3,2};
            CHECK(atari8_mpt_md1_stack_init_call(&stack,cmds[i],0xbcd,0xffff)==ATARI8_MPT_OK&&stack.sp==sp);}
        CHECK(atari8_mpt_md1_stack_sampler(&stack,0xbcd,0xffff)==ATARI8_MPT_OK);
        CHECK(stack.sp==(uint8_t)(sp-4u)&&stack.bytes[sp]==0xff&&stack.bytes[(uint8_t)(sp-1u)]==0xfe);
        Atari8MptMd1Exec entry;Atari8MptMd1ExecFrame frame={0};
        CHECK(atari8_mpt_md1_exec_open(&entry,&bank,0xbcd,0,false)==ATARI8_MPT_OK);
        entry.pc=(uint16_t)(entry.init_address+0xb3u+61u);frame.pc=entry.pc;frame.end_cycle=6;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_OK&&stack.sp==(uint8_t)(sp-2u));
        entry.pc=(uint16_t)(entry.init_address+0xb3u+127u);frame.pc=entry.pc;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_OK&&stack.sp==(uint8_t)(sp-4u));
        entry.pc=(uint16_t)(entry.init_address+0xb3u+61u);frame.pc=entry.pc;
        stack.bytes[(uint8_t)(stack.sp+1u)]^=1;before=stack;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&stack,&before,sizeof stack));
        stack.bytes[(uint8_t)(stack.sp+1u)]^=1;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_OK);
        entry.pc=(uint16_t)(entry.init_address+0xb3u+135u);frame.pc=entry.pc;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_OK&&stack.sp==sp);
        before=stack;frame.begin_cycle=frame.end_cycle;
        CHECK(atari8_mpt_md1_stack_step(&stack,&entry,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&stack,&before,sizeof stack));
    }
    puts("PASS: native MD1 stack: all 256 SP phases, 65536 physical reads, INIT/K1/RTS wrap, corrupt returns and atomic errors");
    return 0;
}
