/* Optional external AcidSAP hardware assertions by Avery Lee. No upstream
 * code/binary is bundled. Run the unmodified measurement section after
 * screen/OS setup, including original assertions and the supplied IRQ stub.
 * firstirqst is a diagnostic of the first exact Acid800 XEX assertion;
 * the legacy default currently fails it (early IRQST after STIMER).
 * fastirqst runs all 28 non-serial assertions with delayed STIMER enabled.
 * slowinit preserves the runway/IRQ tests and four IRQST checks after init.
 * fastdispatch executes the original timer-based INX sled/IRQ handlers;
 * the preceding serial-complete IRQEN tests are outside its scope. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
int main(int argc,char **argv)
{
    CHECK(argc==3&&(!strcmp(argv[2],"timers")||!strcmp(argv[2],"granularity")||!strcmp(argv[2],"firstirqst")||!strcmp(argv[2],"fastirqst")||!strcmp(argv[2],"slowinit")||!strcmp(argv[2],"fastdispatch")));
    bool fastdispatch=!strcmp(argv[2],"fastdispatch");
    bool slowinit=!strcmp(argv[2],"slowinit");
    bool fastirqst=!strcmp(argv[2],"fastirqst");
    bool firstirqst=fastirqst||!strcmp(argv[2],"firstirqst");
    bool granularity=!strcmp(argv[2],"granularity");
    FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
    CHECK(n>=2&&n<65536&&!fseek(f,0,SEEK_SET));uint8_t *data=malloc((size_t)n);
    CHECK(data&&fread(data,1,(size_t)n,f)==(size_t)n&&!fclose(f));
    Atari8SapbInfo info={0};
    if(firstirqst)CHECK(word(data)==65535); /* Original Acid800 XEX, not AcidSAP. */
    else{
        CHECK(atari8_sapb_parse(data,(size_t)n,&info)==ATARI8_SAPB_OK);
        CHECK(info.type=='D'&&info.init==0x2000);
    }
    unsigned cases=0,minimum=255,maximum=0;uint64_t total_handlers=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned phase=0;phase<114;++phase){
        Atari8Machine m;CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        size_t pos=info.binary_offset;
        while(pos<(size_t)n){
            CHECK((size_t)n-pos>=4);unsigned first=word(data+pos),last=word(data+pos+2);pos+=4;
            if(first==65535){pos-=2;continue;}
            CHECK(last>=first&&(size_t)n-pos>=last+1u-first);
            CHECK(atari8_machine_load(&m,(uint16_t)first,data+pos,last+1u-first));pos+=last+1u-first;
        }
        /* Identify the separately built original layout, not arbitrary SAPs.
         * $430D/$4322/$4349 are original library pass/failure entry points. */
        if(slowinit)CHECK(m.ram[0x2007]==0xa2&&m.ram[0x2009]==0xa9&&m.ram[0x200a]==0xea&&
            m.ram[0x201b]==0x20&&m.ram[0x201e]==0x20&&m.ram[0x212e]==0xa9&&m.ram[0x212f]==1);
        if(fastirqst)CHECK(m.ram[0x2bed]==0xc9&&!m.ram[0x2bee]&&m.ram[0x2c28]==0xa0);
        if(firstirqst)CHECK(m.ram[0x201d]==0xa9&&m.ram[0x201e]==0x40&&
            m.ram[0x204c]==0xc9&&m.ram[0x204d]==1&&m.ram[0x204e]==0xf0&&m.ram[0x204f]==0x38);
        else if(!slowinit&&!fastdispatch)CHECK(m.ram[0x200d]==0xa9&&m.ram[0x200e]==(granularity?0x40:0)&&
            m.ram[0x200f]==0x8d&&m.ram[0x2010]==(granularity?8:1)&&m.ram[0x2011]==0xd2&&
            m.ram[0x430d]==0x20&&m.ram[0x4322]==0x20);
        if(granularity||slowinit||fastdispatch){
            static const uint8_t stub[]={0xd8,0x6c,0x16,0x02};
            CHECK(!memcmp(m.ram+0x4430,stub,sizeof stub));
            if(granularity)CHECK(m.ram[0x2085]==0xa9&&m.ram[0x2090]==0x40);
            else if(slowinit)CHECK(m.ram[0x2329]==0x48&&m.ram[0x233a]==0x40);
            /* _testInit normally installs this original CLD/JMP(VIMIRQ)
             * stub. Bypass its screen setup, not the IRQ dispatch code. */
            m.ram[0xfffe]=0x30;m.ram[0xffff]=0x44;
        }else if(!firstirqst&&!fastdispatch)CHECK(m.ram[0x20e6]==0xa0&&m.ram[0x20e7]==0x20);
        if(slowinit){m.core.pokey[0].experimental_stimer=true;m.core.pokey[0].experimental_slow_irq=true;}
        if(fastdispatch){
            CHECK(m.ram[0x20fa]==0xa9&&m.ram[0x20fb]==8&&m.ram[0x215d]==0xc9&&m.ram[0x215e]==6&&
                m.ram[0x21e7]==0x68&&m.ram[0x21ed]==0x68);
            CHECK(atari8_pokey_write(&m.core.pokey[0],15,3));
        }
        if(fastirqst||fastdispatch)m.core.pokey[0].experimental_stimer=true;
        m.sap_host_scheduled=true;m.sap_continuous=true;m.count_only=true;
        m.cpu.pc=fastdispatch?0x20fa:slowinit?0x2007:(firstirqst?0x201d:0x200d);m.cpu.p|=ATARI8_CPU_I;
        CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);
        static const uint16_t passed[]={
            0x2088,0x20e5,0x2142,0x219e,0x2203,0x2264,0x22c5,0x2325,
            0x2388,0x23ec,0x244d,0x24b5,0x253b,0x25b2,0x262d,0x26a9,
            0x2730,0x27b1,0x282d,0x28aa,0x293e,0x29c7,0x2a46,0x2ac6,
            0x2b20,0x2b7a,0x2bcb,0x2c28};
        static const uint16_t init_passed[]={0x2081,0x20b3,0x20f8,0x212e,0x219b,0x21fd,0x226e,0x22cd};
        unsigned handlers=0,assertions=0,dispatches=0;
        uint64_t stimer_cycle=0;
        while(m.cpu.pc!=(firstirqst?(fastirqst?0x2c28:0x2088):0x430d)){
            if(firstirqst?(m.cpu.pc==0x1e0d||m.cpu.pc==0x1e34):(m.cpu.pc==0x4322||m.cpu.pc==0x4349)){
                fprintf(stderr,"Acid %s ntsc=%u phase=%u A=%02x X=%u handlers=%u cycle=%llu\n",
                    argv[2],ntsc,phase,m.cpu.a,m.cpu.x,handlers,(unsigned long long)m.master_cycles);
                fprintf(stderr,"assertion=%u last PC=%04x\n",assertions+1u,
                    m.trace[(m.trace_next+ATARI8_TRACE_SIZE-1u)%ATARI8_TRACE_SIZE].pc);CHECK(false);
            }
            if(slowinit&&m.cpu.pc==0x201b)m.cpu.pc=0x2021; /* screen/OS calls only */
            CHECK(m.master_cycles<2000000);
            if(fastdispatch&&(m.cpu.pc==0x21e7||m.cpu.pc==0x21ed)){
                CHECK(handlers<2u&&m.cpu.pc==(handlers?0x21ed:0x21e7));++handlers;
            }
            if(fastdispatch&&m.cpu.irq_accepted){
                CHECK(dispatches<2u&&stimer_cycle);
                uint64_t delta=m.master_cycles+1u-stimer_cycle;
                CHECK(dispatches?(delta==18u||delta==20u):delta==19u);++dispatches;
            }
            bool timer_write=fastdispatch&&(m.cpu.pc==0x211c||m.cpu.pc==0x2147);
            if((granularity&&m.cpu.pc==0x2085)||(slowinit&&m.cpu.pc==0x2329))++handlers;
            CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
            if(timer_write)stimer_cycle=m.master_cycles;
            if(fastdispatch&&m.cpu.pc==(assertions?0x21ce:0x2192)){
                CHECK(assertions<2u);++assertions;
            }
            if(firstirqst&&assertions<28u&&m.cpu.pc==passed[assertions])++assertions;
            if(slowinit&&assertions<8u&&m.cpu.pc==init_passed[assertions])++assertions;
        }
        if(fastdispatch){CHECK(handlers==2u&&dispatches==2u&&assertions==2u&&m.ram[0xc8]==6&&
            (m.ram[0xc9]==5||m.ram[0xc9]==6));total_handlers+=handlers;}
        if(slowinit){CHECK(assertions==8u&&handlers==4u);total_handlers+=handlers;}
        if(firstirqst)CHECK(assertions==(fastirqst?28u:1u));
        if(granularity){
            CHECK(handlers==m.cpu.x&&handlers>=39u&&handlers<49u);
            if(handlers<minimum)minimum=handlers;
            if(handlers>maximum)maximum=handlers;
            total_handlers+=handlers;
        }
        ++cases;
    }
    free(data);
    if(fastdispatch)printf("PASS: original AcidSAP fast timer dispatch: %u PAL/NTSC entry phases, %u original assertions, %llu IRQ dispatches, original INX sled/handlers and delayed STIMER\n",cases,cases*2u,(unsigned long long)total_handlers);
    else if(slowinit)printf("PASS: original AcidSAP slow init: %u PAL/NTSC entry phases, %u original IRQ/IRQST assertions, %llu IRQ dispatches, delayed STIMER/slow IRQ\n",cases,cases*8u,(unsigned long long)total_handlers);
    else if(fastirqst)printf("PASS: original Acid800 fast IRQST: %u PAL/NTSC entry phases, %u original assertions, delayed STIMER, AUDF capture and retrigger cancellation\n",cases,cases*28u);
    else if(firstirqst)printf("PASS: original Acid800 first fast IRQST assertion: %u PAL/NTSC entry phases, not asserted at STIMER+23 clocks\n",cases);
    else if(granularity)printf("PASS: original AcidSAP fast timer granularity: %u PAL/NTSC entry phases, %u..%u IRQs per window / %llu total, original IRQ dispatch and assertions\n",
        cases,minimum,maximum,(unsigned long long)total_handlers);
    else printf("PASS: original AcidSAP timer IRQ flags: %u PAL/NTSC entry phases, three original assertions each (timers 1/2 and no stray IRQs)\n",cases);
    return 0;
}
