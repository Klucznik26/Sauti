#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "../src/decoders/retro/atari8/atari8_antic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

typedef struct { uint64_t count; unsigned left, right; } Capture;
static void capture(void *ctx, const int16_t frame[2])
{
    Capture *c = ctx;
    ++c->count;
    c->left += frame[0] != 0;
    c->right += frame[1] != 0;
}

static void test_audio(bool stereo)
{
    Atari8Machine m;
    Capture out = {0};
    CHECK(atari8_machine_init(&m,false,stereo,48000,false,capture,&out));
    /* LDA #71; STA $D200; LDA #$AF; STA $D201;
       LDA #95; STA $D210; LDA #$A9; STA $D211;
       STA $D209; RTS. */
    static const uint8_t program[] = {
        0xa9,71,0x8d,0x00,0xd2,0xa9,0xaf,0x8d,0x01,0xd2,
        0xa9,95,0x8d,0x10,0xd2,0xa9,0xa9,0x8d,0x11,0xd2,
        0x8d,0x09,0xd2,0x60
    };
    CHECK(atari8_machine_load(&m,0x2000,program,sizeof(program)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_OK);
    CHECK(m.cpu.pc==0xffff && m.cpu.sp==0xfd);
    CHECK(m.cpu.cycles==34 && m.master_cycles==34);
    CHECK(m.core.pokey[0].audf[0]==(stereo?71:95));
    CHECK(m.core.pokey[0].audc[0]==(stereo?0xaf:0xa9));
    if (stereo) {
        CHECK(m.core.pokey[1].audf[0]==95);
        CHECK(m.core.pokey[1].audc[0]==0xa9);
    }
    CHECK(atari8_machine_idle(&m,1773447u-34u)==ATARI8_MACHINE_OK);
    CHECK(m.master_cycles==1773447u && m.cpu.cycles==34);
    CHECK(out.count==48000 && m.frames==out.count);
    CHECK(out.left>1000 && (stereo?out.right>1000:out.right==0));
    CHECK(atari8_machine_call(&m,0x2000,34)==ATARI8_MACHINE_OK);
    CHECK(m.cpu.cycles==68 && m.master_cycles==1773447u+34u);
}

static void test_bus_cycle(void)
{
    Atari8Machine m;
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    static const uint8_t program[]={0xa9,0x1f,0x8d,0x01,0xd2,0xad,0x0e,0xd2,0x60};
    CHECK(atari8_machine_load(&m,0x2000,program,sizeof(program)));
    m.cpu.pc=0x2000;
    CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
    CHECK(m.master_cycles==2 && m.core.pokey[0].audc[0]==0);
    CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
    CHECK(m.master_cycles==6 && m.core.pokey[0].audc[0]==0x1f);
    CHECK(m.pcm.area[0]==0); /* new level begins on the next cycle */
    CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
    CHECK(m.master_cycles==10 && m.cpu.a==0xff);
    CHECK(m.pcm.area[0]==4u*15u*48000u);
}

static void test_faults(void)
{
    Atari8Machine m;
    static const uint8_t loop[]={0x4c,0x00,0x20};
    CHECK(!atari8_machine_init(&m,false,false,0,false,NULL,NULL));
    CHECK(atari8_machine_init(&m,false,false,44100,true,NULL,NULL));
    CHECK(!atari8_machine_load(&m,0xffff,loop,sizeof(loop)));
    CHECK(!atari8_machine_load(&m,0xcfff,loop,sizeof(loop)));
    CHECK(atari8_machine_load(&m,0x2000,loop,sizeof(loop)));
    CHECK(atari8_machine_call(&m,0x2000,10)==ATARI8_MACHINE_BUDGET);
    CHECK(m.master_cycles==12);
    CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_BUDGET && m.master_cycles==12);
    CHECK(atari8_machine_init(&m,false,false,44100,true,NULL,NULL));
    static const uint8_t io[]={0xad,0x00,0xd4,0x60};
    CHECK(atari8_machine_load(&m,0x2000,io,sizeof(io)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_IO);
    CHECK(m.fault_address==0xd400 && !m.fault_write && m.master_cycles==4);
    CHECK(atari8_machine_init(&m,false,false,44100,true,NULL,NULL));
    static const uint8_t jam[]={0x02};
    CHECK(atari8_machine_load(&m,0x2000,jam,sizeof(jam)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_CPU_STOP);
    CHECK(m.cpu.jammed && m.master_cycles==1);
}

static void test_indexed_pokey_store(void)
{
    Atari8Machine m;
    CHECK(atari8_machine_init(&m,false,true,48000,false,NULL,NULL));
    /* Indexed STA performs a read of ALLPOT before writing AUDCTL,
     * and a POT read before writing AUDC. Neither must fault. */
    static const uint8_t code[] = {
        0xa2,8,0xa9,0x40,0x9d,0x00,0xd2,
        0xa2,1,0xa9,0xaf,0x9d,0x10,0xd2,0x60
    };
    CHECK(atari8_machine_load(&m,0x2000,code,sizeof(code)));
    CHECK(atari8_machine_call(&m,0x2000,24)==ATARI8_MACHINE_OK);
    CHECK(m.master_cycles==24 && m.core.pokey[0].audctl==0x40);
    CHECK(m.core.pokey[1].audc[0]==0xaf);
}
static void test_headless_video(void)
{
    Atari8Machine m;
    static const uint8_t code[] = {
        0xad,0x1f,0xd0,0x85,0x80, /* CONSOL */
        0xad,0x14,0xd0,0x85,0x81, /* PAL */
        0xad,0x10,0xd0,0x85,0x82, /* TRIG0 */
        0xa9,0x0a,0x8d,0x1f,0xd0,
        0xad,0x3f,0xd0,0x85,0x83, /* mirror */
        0xa9,0,0x8d,0x0e,0xd4,0x60
    };
    for (unsigned ntsc=0;ntsc<2;++ntsc) {
        CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        CHECK(atari8_machine_load(&m,0x2000,code,sizeof(code)));
        CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_OK);
        CHECK(m.ram[0x80]==7 && m.ram[0x81]==(ntsc?15:1));
        CHECK(m.ram[0x82]==1 && m.ram[0x83]==5);
    }
    static const uint8_t sync[]={0x8d,0x0a,0xd4,0xad,0x0b,0xd4,0x60};
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    CHECK(atari8_machine_load(&m,0x2000,sync,sizeof(sync)));
    CHECK(atari8_machine_idle(&m,114)==ATARI8_MACHINE_OK);
    CHECK(atari8_machine_call(&m,0x2000,200)==ATARI8_MACHINE_OK);
    CHECK(m.cpu.cycles==14 && m.master_cycles==228 && m.cpu.a==0);
    CHECK(m.frames==228u*48000u/1773447u);
    CHECK(atari8_machine_init(&m,true,false,48000,false,NULL,NULL));
    CHECK(atari8_machine_load(&m,0x2000,sync,sizeof(sync)));
    CHECK(atari8_machine_idle(&m,261u*114u)==ATARI8_MACHINE_OK);
    CHECK(atari8_machine_call(&m,0x2000,200)==ATARI8_MACHINE_OK);
    CHECK(m.cpu.a==130);
    static const uint8_t nmi[]={0xa9,0x40,0x8d,0x0e,0xd4,0x60};
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    CHECK(atari8_machine_load(&m,0x2000,nmi,sizeof(nmi)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_IO);
    CHECK(m.fault_address==0xd40e && m.fault_write && m.fault_value==0x40);
}
static void test_absent_expansion(void)
{
    Atari8Machine m;
    static const uint8_t code[]={
        0xad,0x06,0xd1,0x85,0x80, /* PBI read */
        0xa9,0x42,0x8d,0xff,0xd1, /* no device selected */
        0xad,0xff,0xd1,0x85,0x81,
        0xad,0x00,0xd5,0x85,0x82, /* no cartridge */
        0xad,0xff,0xd7,0x85,0x83,
        0xa9,0x55,0x8d,0x0d,0xd2, /* SEROUT */
        0x8d,0x1d,0xd2,0x60
    };
    CHECK(atari8_machine_init(&m,false,true,48000,false,NULL,NULL));
    CHECK(atari8_machine_load(&m,0x2000,code,sizeof(code)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_OK);
    for(unsigned i=0;i<4;++i) CHECK(m.ram[0x80+i]==0xff);
    CHECK(m.core.pokey[0].serout==0x55 && m.core.pokey[1].serout==0x55);
    CHECK(m.ram[0xd1ff]==0);
    static const uint8_t unsupported[]={0xa9,0x0b,0x8d,0x0f,0xd2,0x60};
    CHECK(atari8_machine_load(&m,0x2000,unsupported,sizeof(unsupported)));
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_IO);
    CHECK(m.fault_address==0xd20f && m.fault_write && m.fault_value==0x0b);
}
static void test_trace(void)
{
    Atari8Machine m;
    static const uint8_t code[]={0x4c,0,0};
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    CHECK(atari8_machine_load(&m,0x2000,code,sizeof(code)));
    CHECK(atari8_machine_call(&m,0x2000,200)==ATARI8_MACHINE_BUDGET);
    CHECK(m.entered_zero && m.first_zero.pc==0x2000);
    CHECK(m.first_zero.opcode==0x4c && m.first_zero.cycle==0);
    CHECK(m.first_zero.irq_vector==0 && !m.first_zero.irq);
    CHECK(m.trace_count==ATARI8_TRACE_SIZE);
    CHECK(m.trace[(m.trace_next+ATARI8_TRACE_SIZE-1)%ATARI8_TRACE_SIZE].pc==0);
}
typedef struct {
    unsigned instructions, writes;
    uint64_t last_cycle, write_cycle;
    uint16_t address;
    uint8_t value;
} Observer;

static void observe_instruction(void *context, const Atari8Trace *trace)
{
    Observer *o=context;
    CHECK(trace->pc==0x2000u || trace->pc==0x2002u || trace->pc==0x2005u);
    CHECK(trace->cycle>=o->last_cycle);
    o->last_cycle=trace->cycle;
    ++o->instructions;
}

static void observe_write(void *context, uint64_t cycle, uint16_t address, uint8_t value)
{
    Observer *o=context;
    ++o->writes;
    o->write_cycle=cycle;
    o->address=address;
    o->value=value;
}

static void test_observers(void)
{
    Atari8Machine m;
    Observer o={0};
    static const uint8_t code[]={0xa9,0xaf,0x8d,0x01,0xd2,0x60};
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    CHECK(!m.observe_instruction && !m.observe_pokey_write);
    CHECK(atari8_machine_load(&m,0x2000,code,sizeof(code)));
    m.observe_instruction=observe_instruction;
    m.observe_pokey_write=observe_write;
    m.observer_context=&o;
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_OK);
    CHECK(o.instructions==3 && o.writes==1);
    CHECK(o.address==0xd201 && o.value==0xaf && o.write_cycle==6);
    CHECK(o.last_cycle==6 && m.master_cycles==12 && m.core.pokey[0].audc[0]==0xaf);
    m.observe_instruction=NULL;
    m.observe_pokey_write=NULL;
    CHECK(atari8_machine_call(&m,0x2000,100)==ATARI8_MACHINE_OK);
    CHECK(o.instructions==3 && o.writes==1 && m.master_cycles==24);
}

/* Timing oracle: Altirra Hardware Reference 4.9 (no display DMA).
 * Cycle labels are physical bus slots; observers report their ending edge.
 * These expected positions are independent of the RDY implementation. */
static void test_wsync_rdy(void)
{
    const uint8_t store[]={0x8d,0x0a,0xd4,0x8d,0x01,0xd2};
    const uint8_t rmw[]={0xee,0x0a,0xd4,0x8d,0x01,0xd2};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc) for(unsigned w=0;w<114;++w) {
        Atari8Machine m;
        CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        CHECK(atari8_machine_load(&m,0x2000,store,sizeof store));
        CHECK(atari8_machine_idle(&m,114u+w-3u)==ATARI8_MACHINE_OK);
        m.cpu.pc=0x2000;m.cpu.a=0x1f;
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        CHECK(m.master_cycles==114u+w+1u && m.cpu.cycles==4);
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        CHECK(m.master_cycles==114u+(w<=103?108u:222u));
        CHECK(m.cpu.cycles==8 && m.cpu.pc==0x2006 && m.core.pokey[0].audc[0]==0x1f);
        CHECK(m.frames==m.master_cycles*48000u/m.pcm.clock_hz);
        /* Both writes of INC execute without RDY suspension. */
        CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        CHECK(atari8_machine_load(&m,0x2000,rmw,sizeof rmw));
        CHECK(atari8_machine_idle(&m,114u+w-4u)==ATARI8_MACHINE_OK);
        m.cpu.pc=0x2000;m.cpu.a=0x1f;
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        CHECK(m.master_cycles==114u+w+2u && m.cpu.cycles==6);
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        CHECK(m.master_cycles==114u+(w<=102?109u:w==103?222u:223u));
        CHECK(m.cpu.cycles==10 && m.cpu.pc==0x2006 && m.core.pokey[0].audc[0]==0x1f);
        cases+=2;
    }
    /* A refresh slot consumes the one free post-STA cycle: opcode waits. */
    for(unsigned ntsc=0;ntsc<2;++ntsc) {
        Atari8Machine m;
        CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        m.sap_host_scheduled=true;
        CHECK(atari8_machine_load(&m,0x2000,store,sizeof store));
        CHECK(atari8_machine_idle(&m,21)==ATARI8_MACHINE_OK);
        m.cpu.pc=0x2000;
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK && m.master_cycles==25);
        CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK && m.master_cycles==109);
        CHECK(m.refresh_stalls==1 && m.cpu.cycles==8);
        ++cases;
    }
    printf("PASS: WSYNC RDY: %u PAL/NTSC STA/RMW phase and refresh cases\n",cases);
}

static void test_vcount_phase(void)
{
    unsigned reads=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc) {
        unsigned lines=ntsc?262u:312u,frame=lines*114u;
        uint8_t expected[312u*114u]={0};
        /* Independent reference waveform: 228 slots per value, transition
         * three slots before the corresponding even scanline starts. */
        for(unsigned value=1;value<lines/2u;++value)
            memset(expected+value*228u-3u,(int)value,228u);
        expected[frame-3u]=(uint8_t)(lines/2u);
        expected[frame-2u]=expected[frame-1u]=0;
        Atari8Machine m;CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        for(unsigned cycle=0;cycle<frame*2u;++cycle) {
            uint16_t address=(uint16_t)(0xd40bu+16u*(cycle%16u));
            CHECK(m.cpu.read(m.cpu.bus,address)==expected[cycle%frame]);
            CHECK(m.master_cycles==cycle+1u && m.status==ATARI8_MACHINE_OK);
            ++reads;
        }
        const uint64_t edges[]={UINT64_MAX,UINT64_MAX-1u,UINT64_MAX-114u};
        for(unsigned i=0;i<3;++i)CHECK(atari8_antic_vcount(edges[i],ntsc)!=255u &&
            atari8_antic_vcount(edges[i],ntsc)==expected[edges[i]%frame]);
    }
    printf("PASS: VCOUNT: %u bus reads, all mirrors, PAL/NTSC full-frame phases and rollover\n",reads);
}

static void test_irq_pad_acknowledgement(void)
{
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned stereo=0;stereo<2;++stereo)
    for(unsigned profile=0;profile<3;++profile){
        Atari8Machine m;CHECK(atari8_machine_init(&m,ntsc!=0,stereo!=0,48000,true,NULL,NULL));
        m.sap_host_scheduled=profile==1;m.sap_continuous=profile==2;
        CHECK(atari8_core_write(&m.core,0xd200,7)&&atari8_core_write(&m.core,0xd201,0xaf)&&
              atari8_core_write(&m.core,0xd208,0x40)&&atari8_core_write(&m.core,0xd209,0)&&
              atari8_core_write(&m.core,0xd20e,1));
        unsigned t;for(t=0;t<1000&&!m.cpu.irq_line;++t)CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK);
        CHECK(t<1000&&m.cpu.irq_line);
        /* Commit through the actual timed CPU bus and its sync_irq path. */
        m.cpu.write(m.cpu.bus,0xd20e,0);uint8_t status;
        CHECK(m.status==ATARI8_MACHINE_OK&&atari8_core_read(&m.core,0xd20e,&status)&&status==255);
        CHECK(m.cpu.irq_line&&atari8_core_irq(&m.core));
        CHECK(atari8_machine_idle(&m,0)==ATARI8_MACHINE_OK&&m.cpu.irq_line);
        CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK&&!m.cpu.irq_line&&!atari8_core_irq(&m.core));
        ++cases;
    }
    printf("PASS: CPU bus IRQ acknowledgement: %u PAL/NTSC mono/stereo strict/SAP-host/SAP-continuous cases; immediate IRQST clear, pin and CPU line held through write, release at next clock\n",cases);
}

int main(void)
{
    test_audio(false); test_audio(true); test_bus_cycle(); test_faults();
    test_indexed_pokey_store(); test_headless_video(); test_absent_expansion();
    test_trace(); test_observers(); test_wsync_rdy(); test_vcount_phase();
    test_irq_pad_acknowledgement();
    puts("PASS: experimental Atari8 CPU/RAM/POKEY machine");
    return 0;
}
