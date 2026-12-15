#include "../src/decoders/retro/atari8/atari8_mpt_md1_exec.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void reject(Atari8MptMd1Exec *s,Atari8MptResult expected)
{
    Atari8MptMd1Exec saved=*s;Atari8MptMd1ExecFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md1_exec_step(s,NULL,NULL,&out)==expected);
    CHECK(!memcmp(s,&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));
}
static bool read_byte(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{(void)cycle;CHECK(address==5);*value=*(const uint8_t *)context;return true;}
int main(void)
{
    uint8_t music[4096],bytes[8224];size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    unsigned cases=0;uint64_t writes=0,instructions=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned phase=0;phase<114;++phase)
    for(unsigned sample=0;sample<2;++sample){
        Atari8Mpt module;Atari8MptBank bank;Atari8MptMd1 stream;Atari8MptMd1Clock clock;Atari8MptMd1Exec state;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_open(&stream,&module,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_trigger(&stream,(uint8_t)(sample+1u),sample)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_clock_open_timed(&clock,&stream,phase,refresh!=0)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_exec_open(&state,&bank,0xbcd,phase,refresh!=0)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_exec_trigger(&state,(uint8_t)(sample+1u),sample)==ATARI8_MPT_OK);
        for(unsigned step=0;;++step){
            CHECK(step<20000);Atari8MptMd1ExecFrame frame;
            CHECK(atari8_mpt_md1_exec_step(&state,NULL,NULL,&frame)==ATARI8_MPT_OK);++instructions;
            if(frame.has_write){Atari8MptMd1TimedFrame expected;
                CHECK(atari8_mpt_md1_clock_next(&clock,&stream,&expected)==ATARI8_MPT_OK);
                CHECK(frame.end_cycle==expected.cycle&&frame.address==expected.write.address&&frame.value==expected.write.value);++writes;}
            if(!state.active){CHECK(!clock.remaining&&state.cycle<clock.finish_cycle);
                CHECK(atari8_mpt_md1_exec_step(&state,NULL,NULL,&frame)==ATARI8_MPT_OK);
                CHECK(state.cycle==clock.finish_cycle&&state.pc==(uint16_t)(state.init_address+0x135u));break;}
        }
        CHECK(atari8_mpt_md1_exec_stop(&state)==ATARI8_MPT_OK);
        while(!state.returned){Atari8MptMd1ExecFrame frame;CHECK(atari8_mpt_md1_exec_step(&state,NULL,NULL,&frame)==ATARI8_MPT_OK);CHECK(!frame.has_write);}
        reject(&state,ATARI8_MPT_EOF);++cases;
    }
    Atari8MptBank bank;CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    Atari8MptMd1Exec state,saved;CHECK(atari8_mpt_md1_exec_open(&state,&bank,0xbcd,0,false)==ATARI8_MPT_OK);saved=state;
    CHECK(atari8_mpt_md1_exec_trigger(&state,64,0)==ATARI8_MPT_OUT_OF_RANGE&&!memcmp(&saved,&state,sizeof state));
    state.pc=(uint16_t)(state.init_address+0xb3u+14u);state.active=1;
    reject(&state,ATARI8_MPT_UNSUPPORTED);
    uint8_t byte=0xad;Atari8MptMd1ExecFrame frame;
    CHECK(atari8_mpt_md1_exec_step(&state,read_byte,&byte,&frame)==ATARI8_MPT_OK&&state.a==byte);
    state=saved;state.cycle=UINT64_MAX;reject(&state,ATARI8_MPT_LIMIT);
    state=saved;state.pc++;reject(&state,ATARI8_MPT_BAD_FORMAT);
    state=saved;state.flags=4;reject(&state,ATARI8_MPT_BAD_FORMAT);
    /* Full binary P is needed by preserving callbacks and future stack
     * reads. NOP must preserve every valid bit; no partial flag encoding. */
    Atari8MptBank d15=bank;d15.variant=ATARI8_MPT_D15;
    unsigned valid_flags=0;
    for(unsigned flags=0;flags<256;++flags){
        Atari8MptMd1Exec check=saved;check.bank=&d15;check.flags=(uint8_t)flags;
        check.pc=(uint16_t)(check.init_address+0xb3u+25u);
        if((flags&0x38u)!=0x20u)reject(&check,ATARI8_MPT_BAD_FORMAT);
        else{
            CHECK(atari8_mpt_md1_exec_step(&check,NULL,NULL,&frame)==ATARI8_MPT_OK);
            CHECK(check.flags==flags);++valid_flags;
        }
    }
    CHECK(valid_flags==32);
    state=saved;state.pc=(uint16_t)(state.init_address+0xb3u+31u);state.x=7;reject(&state,ATARI8_MPT_BAD_FORMAT);
    state=saved;state.cycle=12;saved=state;
    CHECK(atari8_mpt_md1_exec_pause(&state,11)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&saved,&state,sizeof state));
    printf("PASS: native MD1 instruction executor: %u bursts, %llu instructions, %llu DAC edges vs existing independent burst clock; D8/D15, all raw/refresh phases, finite stop, explicit missing RAM and atomic errors\n",
        cases,(unsigned long long)instructions,(unsigned long long)writes);
    return 0;
}
