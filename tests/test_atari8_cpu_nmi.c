/* NMOS vector selection follows MAME's Visual6502-verified brk_imp bus
 * sequence (om6502.lst): latch selection after PC low, before status push.
 * No reference implementation code or external binaries are bundled. */
#include "../src/decoders/retro/atari8/atari8_cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {
    uint8_t ram[65536],value[16];uint16_t address[16];bool write[16];
    Atari8Cpu *cpu;unsigned count,rise,fall;
} Bus;
static void record(Bus *b,uint16_t address,uint8_t value,bool write)
{
    CHECK(b->count<16);unsigned i=b->count++;
    b->address[i]=address;b->value[i]=value;b->write[i]=write;
    if(b->rise&&b->cpu->cycles==b->rise)atari8_cpu_set_nmi(b->cpu,true);
    if(b->fall&&b->cpu->cycles==b->fall)atari8_cpu_set_nmi(b->cpu,false);
}
static uint8_t read_bus(void *user,uint16_t address)
{Bus *b=user;record(b,address,b->ram[address],false);return b->ram[address];}
static void write_bus(void *user,uint16_t address,uint8_t value)
{Bus *b=user;record(b,address,value,true);b->ram[address]=value;}
static void start(Bus *b,Atari8Cpu *c,bool brk,uint8_t flags)
{
    memset(b,0,sizeof *b);b->cpu=c;b->ram[0x20ff]=brk?0:0xea;
    b->ram[0xfffe]=0x34;b->ram[0xffff]=0x40;
    b->ram[0xfffa]=0x78;b->ram[0xfffb]=0x50;
    b->ram[0x4034]=b->ram[0x5078]=0x40; /* RTI */
    atari8_cpu_init(c,read_bus,write_bus,b,0x20ff);c->p=flags;
    if(!brk)atari8_cpu_set_irq(c,true);
}
int main(void)
{
    Bus b;Atari8Cpu c;unsigned cases=0;
    for(unsigned brk=0;brk<2;++brk)for(unsigned pulse=0;pulse<2;++pulse)
    for(unsigned flags=0;flags<4;++flags)for(unsigned when=1;when<=7;++when){
        uint8_t status=(uint8_t)(ATARI8_CPU_U|(flags&1u?ATARI8_CPU_D:0)|(flags&2u?ATARI8_CPU_C:0));
        start(&b,&c,brk!=0,status);b.rise=when;b.fall=pulse?when+1u:0;
        CHECK(atari8_cpu_step(&c)==7&&b.count==7&&c.sp==0xfa);
        bool hijacked=when<=4u;
        CHECK(c.pc==(hijacked?0x5078:0x4034)&&c.nmi_pending==!hijacked);
        uint16_t pc=brk?0x2101:0x20ff,vector=hijacked?0xfffa:0xfffe;
        const uint16_t addresses[]={0x20ff,brk?0x2100:0x20ff,0x1fd,0x1fc,0x1fb,vector,(uint16_t)(vector+1u)};
        for(unsigned i=0;i<7;++i)CHECK(b.address[i]==addresses[i]&&b.write[i]==(i>=2&&i<=4));
        CHECK(b.value[2]==(uint8_t)(pc>>8)&&b.value[3]==(uint8_t)pc);
        CHECK(b.value[4]==(uint8_t)(status|(brk?ATARI8_CPU_B:0)));
        CHECK(c.p==(uint8_t)(status|ATARI8_CPU_I)&&!c.irq_accepted&&!c.stopped);
        /* Consumed early NMI must not re-enter on a held line; a late
         * edge remains pending under the existing boundary-delivery API. */
        b.count=0;atari8_cpu_set_irq(&c,false);
        if(hijacked){
            CHECK(atari8_cpu_step(&c)==6&&c.pc==pc&&c.sp==0xfd);
            CHECK(!c.nmi_pending&&!(c.p&ATARI8_CPU_B));
            b.count=0;b.rise=b.fall=0;b.ram[pc]=0xea;
            CHECK(atari8_cpu_step(&c)==2&&c.pc==(uint16_t)(pc+1));
        }else{
            CHECK(atari8_cpu_step(&c)==7&&c.pc==0x5078&&c.sp==0xf7&&!c.nmi_pending);
            CHECK(b.address[5]==0xfffa&&b.address[6]==0xfffb);
        }
        ++cases;
    }
    /* Already pending NMI wins over IRQ and does not inherit BRK's B bit. */
    start(&b,&c,false,ATARI8_CPU_U);atari8_cpu_set_nmi(&c,true);
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x5078&&!c.nmi_pending&&!c.irq_accepted);
    CHECK(!(b.ram[0x1fb]&ATARI8_CPU_B));
    b.count=0;atari8_cpu_set_irq(&c,false);
    CHECK(atari8_cpu_step(&c)==6&&c.pc==0x20ff);
    b.count=0;CHECK(atari8_cpu_step(&c)==2&&c.pc==0x2100);
    /* A fresh assertion after lowering the line remains observable. */
    atari8_cpu_set_nmi(&c,false);atari8_cpu_set_nmi(&c,true);b.count=0;
    CHECK(atari8_cpu_step(&c)==7&&c.pc==0x5078);
    atari8_cpu_init(&c,read_bus,write_bus,&b,0x20ff);
    CHECK(!c.nmi_pending&&!c.nmi_line);
    printf("PASS: NMOS NMI vector selection: %u bus-edge cases, BRK/IRQ stack and both vector reads, pulse/held line, late pending, RTI, priority and reset\n",cases);
    return 0;
}
