#include "../src/decoders/retro/atari8/atari8_mpt_md2_exec.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{(void)context;(void)cycle;*value=address==0xd207?228:0xbc;return true;}
static void reject(Atari8MptMd2Exec *s,const uint8_t volume[16],Atari8MptResult expected)
{
    Atari8MptMd2Exec saved=*s;Atari8MptMd2ExecFrame out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md2_exec_step(s,volume,NULL,NULL,&out)==expected);
    CHECK(!memcmp(s,&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));
}
int main(void)
{
    uint8_t music[4096],bytes[8224],volume[16];
    size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<16;++i)volume[i]=(uint8_t)(0x10u|i);
    const uint16_t code[]={0xd2d,0x32e5,0x33d1};
    unsigned cases=0;uint64_t instructions=0,writes=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned layout=0;layout<3;++layout)for(unsigned edge=0;edge<2;++edge)for(unsigned phase=0;phase<114;++phase)
    for(unsigned variant=0;variant<5;++variant){
        Atari8MptMd2Sampler sample;
        CHECK(atari8_mpt_md2_sampler_open(&sample,&module,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_melody_trigger(&sample.melody,variant==3?31u:0u,variant==1?449u:128u)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_drum_trigger(&sample.drum,variant==3?31u:0u)==ATARI8_MPT_OK);
        if(variant==2){sample.melody.address=0x91ff;sample.melody.end_page=0x93;sample.drum.address=(uint16_t)(bank.samples[0].address+bank.samples[0].size-1u);sample.drum.pages=1;}
        if(variant==4u){sample.melody.address=0xffff;sample.melody.end_page=0;sample.melody.step=256;
            sample.drum.address=0xffff;sample.drum.pages=0;sample.drum.enabled=false;}
        Atari8MptMd2PairTiming timing={phase+(edge?((ntsc?262u:312u)-1u)*114u:0u),code[layout],(uint16_t)(code[layout]+72u),0x30ff,ntsc!=0,(phase&1u)!=0,refresh!=0};
        Atari8MptMd2Exec state;
        CHECK(atari8_mpt_md2_exec_open(&state,&sample,&timing)==ATARI8_MPT_OK);
        const uint8_t external[]={0xbc,0xbc};Atari8MptMd2TimedPair expected;
        CHECK(atari8_mpt_md2_sampler_next_timed(&sample,volume,external,&timing,&expected)==ATARI8_MPT_OK);
        unsigned count=0;
        for(unsigned step=0;;++step){
            CHECK(step<5000);Atari8MptMd2ExecFrame out;
            CHECK(atari8_mpt_md2_exec_step(&state,volume,guest,NULL,&out)==ATARI8_MPT_OK);++instructions;
            if(out.has_write){CHECK(count<expected.pair.write_count);
                CHECK(out.address==expected.pair.writes[count].address&&out.value==expected.pair.writes[count].value&&out.end_cycle==expected.cycles[count]);++count;++writes;}
            if(state.returned||(!state.in_melody&&state.pc==timing.pair_address))break;
        }
        CHECK(count==expected.pair.write_count&&state.cycle==expected.next_cycle);
        CHECK(!memcmp(&state.sampler,&sample,sizeof sample));++cases;
    }
    Atari8MptMd2Sampler sample;CHECK(atari8_mpt_md2_sampler_open(&sample,&module,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_melody_trigger(&sample.melody,31,0)==ATARI8_MPT_OK);
    Atari8MptMd2PairTiming timing={0,0xd2d,0xd75,0xa45,false,true,false};Atari8MptMd2Exec s;
    CHECK(atari8_mpt_md2_exec_open(&s,&sample,&timing)==ATARI8_MPT_OK);
    s.pc+=3;reject(&s,volume,ATARI8_MPT_UNSUPPORTED);
    s.pc=timing.pair_address;s.cycle=UINT64_MAX;reject(&s,volume,ATARI8_MPT_LIMIT);
    s.cycle=0;s.pc++;reject(&s,volume,ATARI8_MPT_BAD_FORMAT);
    s.pc=timing.pair_address;s.flags=8;reject(&s,volume,ATARI8_MPT_BAD_FORMAT);
    s.flags=32;s.returned=true;reject(&s,volume,ATARI8_MPT_EOF);
    s.returned=false;s.pc=timing.pair_address;Atari8MptMd2Exec saved=s;
    CHECK(atari8_mpt_md2_exec_drum_trigger(&s,32)==ATARI8_MPT_OUT_OF_RANGE&&!memcmp(&s,&saved,sizeof s));
    s.cycle=19;saved=s;
    CHECK(atari8_mpt_md2_exec_pause(&s,18)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md2_exec_pause(&s,1234)==ATARI8_MPT_OK&&s.cycle==1234);
    s.pc=(uint16_t)(timing.pair_address+11u);s.upper_write=false;
    reject(&s,volume,ATARI8_MPT_UNSUPPORTED);
    Atari8MptMd2ExecFrame out;
    CHECK(atari8_mpt_md2_exec_step(&s,volume,guest,NULL,&out)==ATARI8_MPT_OK&&s.a==228&&!out.has_write);
    saved=s;Atari8MptMd2PairTiming bad=timing;bad.melody_address=bad.pair_address;
    CHECK(atari8_mpt_md2_exec_open(&s,&sample,&bad)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    bad=timing;bad.volume_address=0xfff1;
    CHECK(atari8_mpt_md2_exec_open(&s,&sample,&bad)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));
    printf("PASS: MD2 instruction sampler: %u pairs, %llu instructions, %llu DAC writes vs existing timed pair; PAL/NTSC, raw/refresh, every phase, relocated branches/table, end/empty reads and atomic errors\n",cases,(unsigned long long)instructions,(unsigned long long)writes);
    return 0;
}
