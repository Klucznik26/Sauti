/* Authored MD1 sampler instruction fragments versus the generic CPU.
 * Tests actual instruction boundaries, not pin-level IRQ entry or ASAP PCM.
 * No player code, module or external reference is bundled. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_exec.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while(0)
typedef struct { unsigned count; uint64_t cycle; uint16_t address; uint8_t value; } Write;
static void observe(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Write *w=context;++w->count;w->cycle=cycle;w->address=address;w->value=value;}

static uint64_t exercise(unsigned variant,bool ntsc,bool refresh,uint64_t begin,
                         unsigned channel,uint8_t value,unsigned *steps)
{
    /* D8: two STA WSYNC. D15: three NOP, then STA WSYNC.
     * Both continue with STA AUDC1,X at J7+31. These are authored opcode
     * encodings of the declared private sampler profile, not cold INIT. */
    static const uint8_t d8[]={0x8d,0x0a,0xd4,0x8d,0x0a,0xd4,0x9d,0x01,0xd2};
    static const uint8_t d15[]={0xea,0xea,0xea,0x8d,0x0a,0xd4,0x9d,0x01,0xd2};
    const uint16_t first=0x0c99,last=0x0ca2;
    Atari8MptBank bank={0};bank.variant=(Atari8MptVariant)variant;
    Atari8MptMd1Exec sampler;
    CHECK(atari8_mpt_md1_exec_open(&sampler,&bank,0x0bcd,begin,refresh)==ATARI8_MPT_OK);
    sampler.pc=first;sampler.a=value;sampler.x=(uint8_t)(2u*channel);sampler.y=148;sampler.flags=0x21;
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m);
    CHECK(atari8_machine_init(m,ntsc,false,48000,false,NULL,NULL));
    m->count_only=true;m->sap_host_scheduled=refresh;m->sap_continuous=true;
    CHECK(atari8_machine_load(m,first,variant==ATARI8_MPT_D8?d8:d15,sizeof d8));
    CHECK(atari8_machine_idle(m,begin)==ATARI8_MACHINE_OK);
    m->cpu.pc=first;m->cpu.a=sampler.a;m->cpu.x=sampler.x;m->cpu.y=sampler.y;m->cpu.p=sampler.flags;
    Write write={0};m->observe_pokey_write=observe;m->observer_context=&write;
    uint64_t store_begin=0,store_end=0;
    unsigned count=0;
    while(sampler.pc!=last){
        uint16_t pc=sampler.pc;Atari8MptMd1ExecFrame frame;
        CHECK(++count<=5);
        CHECK(atari8_mpt_md1_exec_step(&sampler,NULL,NULL,&frame)==ATARI8_MPT_OK);
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        CHECK(sampler.cycle==m->master_cycles&&sampler.pc==m->cpu.pc);
        CHECK(sampler.a==m->cpu.a&&sampler.x==m->cpu.x&&sampler.y==m->cpu.y&&sampler.flags==m->cpu.p);
        if(pc==0x0c9f){
            store_begin=frame.begin_cycle;store_end=frame.end_cycle;
            CHECK(frame.has_write&&write.count==1&&write.cycle==store_end);
            CHECK(frame.address==write.address&&frame.value==write.value);
            CHECK(write.address==0xd201u+2u*channel&&write.value==value);
        }else CHECK(!frame.has_write&&!write.count);
    }
    CHECK(store_end>store_begin&&m->cpu.cycles==(variant==ATARI8_MPT_D8?13u:15u));
    if(begin==213326u){
        /* Independently execute the three-instruction fragment at the
         * recorded D8 phase. Deadline 213408 is inside the held STA;
         * there is no intervening instruction boundary to admit PLAY. */
        CHECK(variant==ATARI8_MPT_D8&&refresh&&!ntsc&&channel==2&&value==0x14);
        CHECK(store_begin==213403u&&store_end==213517u);
        CHECK(store_begin<213408u&&store_end>213408u);
    }
    *steps+=count;
    free(m);return store_end-store_begin;
}
int main(void)
{
    unsigned cases=0,steps=0,held=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned phase=0;phase<114;++phase)for(unsigned channel=0;channel<4;++channel)
    for(unsigned value=0;value<2;++value){
        uint64_t elapsed=exercise(variant,ntsc!=0,refresh!=0,114u+phase,channel,value?0x1f:0x10,&steps);
        held+=elapsed>5u;++cases;
    }
    CHECK(cases==7296&&held>0);
    CHECK(exercise(ATARI8_MPT_D8,false,true,213326u,2,0x14,&steps)==114u);
    printf("PASS: MD1 WSYNC instruction boundaries: %u D8/D15 PAL/NTSC raw/refresh phase/channel/value cases, %u instructions, %u held STA; generic CPU agrees; recorded D8 STA spans 213403..213517 across deadline 213408\n",cases,steps,held);
    return 0;
}
