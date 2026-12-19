/* CPU writes commit after their final bus tick. Raw profile, no refresh;
 * this checks the observer/POKEY clock convention, not analog fidelity. */
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static unsigned writes;
static uint64_t stamp;
static uint16_t written_address;
static uint8_t written_value;
static void observe(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    (void)context;++writes;stamp=cycle;written_address=address;written_value=value;
}
int main(void)
{
    /* Absolute A/X/Y, absolute indexed X/Y, (zp,X), (zp),Y.
     * Counts are full NMOS instruction lengths, including the write. */
    const uint8_t opcodes[]={0x8d,0x8e,0x8c,0x9d,0x99,0x81,0x91};
    const unsigned cycles[]={4,4,4,5,5,6,6};
    Atari8Machine *m=malloc(sizeof *m);CHECK(m);unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned pair=0;pair<2;++pair)
    for(unsigned phase=0;phase<114;++phase)for(unsigned form=0;form<7;++form){
        CHECK(atari8_machine_init(m,ntsc!=0,true,48000,false,NULL,NULL));
        CHECK(atari8_machine_idle(m,phase)==ATARI8_MACHINE_OK);
        uint16_t target=(uint16_t)(0xd202u+pair*16u);
        uint16_t base=(uint16_t)(target-(form>=3u?1u:0u));
        m->ram[0x2000]=opcodes[form];m->ram[0x2001]=(uint8_t)base;m->ram[0x2002]=(uint8_t)(base>>8);
        if(form>=5u){
            unsigned zp=form==5u?0u:255u;
            uint16_t pointer=form==5u?target:base;
            m->ram[0x2001]=255;m->ram[zp]=(uint8_t)pointer;m->ram[(zp+1u)&255u]=(uint8_t)(pointer>>8);
        }
        m->cpu.pc=0x2000;m->cpu.a=0x35;m->cpu.x=m->cpu.y=1;
        m->observe_pokey_write=observe;writes=0;
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        CHECK(writes==1 && stamp==phase+cycles[form] && m->master_cycles==stamp);
        CHECK(written_address==target && written_value==(form==1u||form==2u?1u:0x35u));
        CHECK(m->core.pokey[pair].audf[1]==written_value);
        ++cases;
    }
    free(m);
    printf("PASS: POKEY CPU write-clock convention: %u raw PAL/NTSC cases, both chips, 114 phases, seven store forms; observer and register commit at completed instruction cycle\n",cases);
    return 0;
}
