#include "../src/decoders/retro/atari8/atari8_cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct { uint8_t ram[65536];Atari8Cpu *cpu;uint64_t rise,fall; } Bus;
static void edge(Bus *b)
{
    if(b->rise&&b->cpu->cycles==b->rise)atari8_cpu_set_irq(b->cpu,true);
    if(b->fall&&b->cpu->cycles==b->fall)atari8_cpu_set_irq(b->cpu,false);
}
static uint8_t read_bus(void *user,uint16_t address){Bus *b=user;edge(b);return b->ram[address];}
static void write_bus(void *user,uint16_t address,uint8_t value){Bus *b=user;edge(b);b->ram[address]=value;}
static void start(Bus *b,Atari8Cpu *c,uint8_t op)
{
    memset(b,0,sizeof(*b));memset(b->ram,0xea,sizeof b->ram);b->cpu=c;
    b->ram[0x200]=op;b->ram[0xfffe]=0;b->ram[0xffff]=0x40;
    atari8_cpu_init(c,read_bus,write_bus,b,0x200);c->p=ATARI8_CPU_U;
}
int main(void)
{
    Bus b;Atari8Cpu c;unsigned cases=0,opcodes=0;
    /* Place a timed IRQ on every actual bus cycle of each non-BRK opcode.
     * The separate ordinary CPU suite verifies instruction cycles/results. */
    for(unsigned op=1;op<256;++op){
        start(&b,&c,(uint8_t)op);unsigned cycles=atari8_cpu_step(&c);
        if(!cycles)continue;
        ++opcodes;
        for(unsigned when=1;when<=cycles;++when){
            start(&b,&c,(uint8_t)op);b.rise=when;
            CHECK(atari8_cpu_step(&c)==cycles);
            unsigned poll=((op&31u)==16u&&cycles==3u)?1u:cycles-1u;
            CHECK(c.irq_accepted==(when<=poll));
            if(c.irq_accepted){CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);}
            ++cases;
        }
    }
    /* CLI/PLP enabling IRQ must execute one more instruction, whereas RTI
     * restores I early enough for its own poll. SEI cannot revoke a poll. */
    for(unsigned plp=0;plp<2;++plp){
        start(&b,&c,plp?0x28:0x58);c.p|=ATARI8_CPU_I;
        b.ram[0x1fe]=ATARI8_CPU_U;atari8_cpu_set_irq(&c,true);
        CHECK(atari8_cpu_step(&c)==(plp?4u:2u)&&!c.irq_accepted);
        CHECK(atari8_cpu_step(&c)==2&&c.irq_accepted);
        CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    }
    start(&b,&c,0x78);b.rise=1;
    CHECK(atari8_cpu_step(&c)==2&&(c.p&ATARI8_CPU_I)&&c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    start(&b,&c,0x28);b.ram[0x1fe]=ATARI8_CPU_U|ATARI8_CPU_I;b.rise=3;
    CHECK(atari8_cpu_step(&c)==4&&(c.p&ATARI8_CPU_I)&&c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    start(&b,&c,0x40);c.p|=ATARI8_CPU_I;b.ram[0x1fe]=ATARI8_CPU_U;
    b.ram[0x1ff]=1;b.ram[0x100]=2;atari8_cpu_set_irq(&c,true);
    CHECK(atari8_cpu_step(&c)==6&&c.pc==0x201&&c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    start(&b,&c,0x40);b.ram[0x1fe]=ATARI8_CPU_U|ATARI8_CPU_I;b.rise=1;
    CHECK(atari8_cpu_step(&c)==6&&(c.p&ATARI8_CPU_I)&&!c.irq_accepted);
    /* A pulse sampled before the last cycle survives deassertion there. */
    start(&b,&c,0xad);b.rise=3;b.fall=4;
    CHECK(atari8_cpu_step(&c)==4&&!c.irq_line&&c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    atari8_cpu_init(&c,read_bus,write_bus,&b,0x200);
    CHECK(!c.irq_accepted&&!c.irq_history&&!c.stepping&&!c.irq_line);
    /* Same-page branch polls before its extra cycle, unlike page crossing. */
    for(unsigned when=1;when<=3;++when){
        start(&b,&c,0xd0);b.ram[0x201]=2;b.rise=when;
        CHECK(atari8_cpu_step(&c)==3&&c.pc==0x204&&c.irq_accepted==(when==1));
    }
    /* A final-cycle edge waits through the next NOP. */
    start(&b,&c,0xea);b.rise=2;
    CHECK(atari8_cpu_step(&c)==2&&!c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==2&&c.irq_accepted);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x4000);
    printf("PASS: NMOS IRQ polls: %u opcode bus-edge cases / %u opcodes, CLI/SEI/PLP/RTI, branch exception, late edges and sampled pulses\n",cases,opcodes);
    return 0;
}
