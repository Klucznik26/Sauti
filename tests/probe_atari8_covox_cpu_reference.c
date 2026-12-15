/* Independent CPU instruction/write-slot oracle. Raw/no-refresh profile,
 * silent POKEYs, explicit cold RAM, not the complete ASAP dispatcher. */
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "covox_cpu_oracle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {ABS,ABSX,ABSY,INDX,INDY};
typedef struct {uint8_t opcode,mode,rmw;} Form;
static const Form forms[]={
    {0x8d,ABS,0},{0x8e,ABS,0},{0x8c,ABS,0},{0x9d,ABSX,0},{0x99,ABSY,0},
    {0x81,INDX,0},{0x91,INDY,0},{0x8f,ABS,0},{0x83,INDX,0},
    {0x0e,ABS,1},{0x2e,ABS,1},{0x4e,ABS,1},{0x6e,ABS,1},{0xce,ABS,1},{0xee,ABS,1},
    {0x1e,ABSX,1},{0x3e,ABSX,1},{0x5e,ABSX,1},{0x7e,ABSX,1},{0xde,ABSX,1},{0xfe,ABSX,1},
    {0x0f,ABS,1},{0x2f,ABS,1},{0x4f,ABS,1},{0x6f,ABS,1},{0xcf,ABS,1},{0xef,ABS,1},
    {0x1f,ABSX,1},{0x3f,ABSX,1},{0x5f,ABSX,1},{0x7f,ABSX,1},{0xdf,ABSX,1},{0xff,ABSX,1},
    {0x1b,ABSY,1},{0x3b,ABSY,1},{0x5b,ABSY,1},{0x7b,ABSY,1},{0xdb,ABSY,1},{0xfb,ABSY,1},
    {0x03,INDX,1},{0x23,INDX,1},{0x43,INDX,1},{0x63,INDX,1},{0xc3,INDX,1},{0xe3,INDX,1},
    {0x13,INDY,1},{0x33,INDY,1},{0x53,INDY,1},{0x73,INDY,1},{0xd3,INDY,1},{0xf3,INDY,1}
};
typedef struct {
    Atari8Machine *m;Atari8CpuRead read;Atari8CpuWrite write;
    CovoxCpuWrite writes[4];int32_t levels[4][2];unsigned count,frames;int16_t frame[2];
} Bus;
static uint8_t read_bus(void *context,uint16_t address)
{Bus *b=context;return b->read(b->m,address);}
static void write_bus(void *context,uint16_t address,uint8_t value)
{
    Bus *b=context;b->write(b->m,address,value);
    if((address&0xff00u)==0xd600u){CHECK(b->count<4);
        b->writes[b->count]=(CovoxCpuWrite){(unsigned)b->m->master_cycles,address,value};
        memcpy(b->levels[b->count++],b->m->covox_level,sizeof b->levels[0]);}
}
static void pcm(void *context,const int16_t frame[2])
{Bus *b=context;++b->frames;memcpy(b->frame,frame,sizeof b->frame);}
static int32_t level(uint8_t value)
{int n=((int)value-128)*131070;return (n+(n<0?-511:511))/1023;}
static uint64_t cases,rmw_cases,native_writes,reference_writes,missing_dummy;
static void one(Atari8Machine *m,Bus *bus,void *oracle,unsigned fi,unsigned offset,
                unsigned phase,unsigned old,unsigned carry,unsigned index)
{
    Form form=forms[fi];CovoxCpuCase in={0};CovoxCpuResult reference;
    in.target=(uint16_t)(0xd600u+offset);in.pc=(phase&1u)?0x20fdu:0x2000u;
    in.phase=phase;in.old=(uint8_t)old;in.carry=(uint8_t)carry;in.a=(uint8_t)(old^0xa5u);
    in.x=(uint8_t)index;in.y=(uint8_t)((form.mode==ABSY||form.mode==INDY)?index:index^0xc3u);
    uint16_t base=(uint16_t)(in.target-(form.mode==ABSX?in.x:(form.mode==ABSY||form.mode==INDY)?in.y:0u));
    in.code[0]=form.opcode;in.code[1]=(uint8_t)base;in.code[2]=(uint8_t)(base>>8);
    if(form.mode==INDX||form.mode==INDY){in.indirect=1;in.code[1]=0xff;in.code[2]=0;
        in.zp=(uint8_t)(0xffu+(form.mode==INDX?in.x:0u));in.pointer=form.mode==INDX?in.target:base;}
    covox_cpu_oracle_run(oracle,&in,&reference);
    /* POKEYs are silent and IRQ-disabled throughout. Seed the zero-level
     * prehistory's fractional phase without emulating idle CPU/scheduler. */
    CHECK(atari8_pcm_init(&m->pcm,m->core.pokey[0].clock_hz,48000,2,false));
    m->pcm.phase=(uint32_t)((uint64_t)phase*m->pcm.cycle_units%m->pcm.clock_units);
    Atari8Pcm expected=m->pcm;m->master_cycles=phase;m->frames=0;m->status=ATARI8_MACHINE_OK;
    m->sap_covox_writes=m->sap_covox_edges=0;memset(m->covox,128,4);memset(m->covox_level,0,sizeof m->covox_level);
    bus->count=bus->frames=0;atari8_cpu_init(&m->cpu,read_bus,write_bus,bus,in.pc);
    m->cpu.a=in.a;m->cpu.x=in.x;m->cpu.y=in.y;m->cpu.sp=0xfd;m->cpu.p=(uint8_t)(ATARI8_CPU_U|ATARI8_CPU_I|carry);
    memcpy(m->ram+in.pc,in.code,3);m->ram[in.target]=in.old;
    if(in.indirect){m->ram[in.zp]=(uint8_t)in.pointer;m->ram[(in.zp+1u)&255u]=(uint8_t)(in.pointer>>8);}
    CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
    if(m->master_cycles!=phase+reference.cycles||!reference.count||bus->count!=(form.rmw?2u:1u)){
        fprintf(stderr,"opcode=%02x target=%04x phase=%u native=%llu/%u ASAP=%u/%u\n",form.opcode,in.target,phase,(unsigned long long)m->master_cycles,bus->count,reference.cycles,reference.count);exit(1);}
    CHECK(m->cpu.pc==reference.pc&&m->cpu.a==reference.a&&m->cpu.x==reference.x&&m->cpu.y==reference.y&&m->cpu.sp==reference.sp);
    CHECK(m->ram[in.target]==in.old&&reference.ram==in.old);
    CHECK(reference.count<=bus->count);unsigned extra=bus->count-reference.count;
    for(unsigned i=0;i<reference.count;++i){CovoxCpuWrite a=bus->writes[i+extra],b=reference.writes[i];
        CHECK(a.cycle==b.cycle&&a.address==b.address&&a.value==b.value);}
    unsigned side=(offset%4u==0||offset%4u==3)?0u:1u;
    for(unsigned i=0;i<bus->count;++i){CHECK(bus->writes[i].address==in.target);
        CHECK(bus->levels[i][side]==level(bus->writes[i].value)&&bus->levels[i][1u-side]==0);}
    if(form.rmw){CHECK(bus->writes[0].cycle==phase+reference.cycles-1u&&bus->writes[0].value==in.old);++rmw_cases;}
    else CHECK(extra==0);
    CHECK(extra==0||(form.rmw&&extra==1));missing_dummy+=extra;
    /* Consume the old level during every bus slot, then one slot of the
     * final latch. The signed PCM arithmetic has its own independent model. */
    int32_t mixed[2]={0};unsigned events=0,frames=0;int16_t frame[2]={0};uint8_t latch=128;unsigned edges=0;
    for(unsigned tick=1;tick<=reference.cycles+1u;++tick){
        if(atari8_pcm_feed_s32(&expected,mixed,frame))++frames;
        while(events<bus->count&&bus->writes[events].cycle==phase+tick){
            uint8_t value=bus->writes[events++].value;edges+=latch!=value;latch=value;mixed[side]=level(value);}
    }
    CHECK(atari8_machine_idle(m,1)==ATARI8_MACHINE_OK);
    CHECK(m->pcm.phase==expected.phase&&!memcmp(m->pcm.area,expected.area,sizeof expected.area));
    CHECK(bus->frames==frames&&(!frames||!memcmp(bus->frame,frame,sizeof frame)));
    CHECK(m->covox[offset%4u]==latch&&m->sap_covox_edges==edges&&m->sap_covox_writes==bus->count);
    ++cases;native_writes+=bus->count;reference_writes+=reference.count;
}
int main(void)
{
    const unsigned values[]={0,127,128,255},indices[]={0,1,255},targets[]={0,3,61,254};
    void *oracle=covox_cpu_oracle_new();CHECK(oracle);
    Atari8Machine *m=malloc(sizeof *m);CHECK(m);
    for(unsigned ntsc=0;ntsc<2;++ntsc){
        Bus bus={0};bus.m=m;CHECK(atari8_machine_init(m,ntsc,true,48000,false,pcm,&bus));
        bus.read=m->cpu.read;bus.write=m->cpu.write;m->sap_covox=true;m->sap_continuous=true;m->nonlinear_mix=true;
        for(unsigned offset=0;offset<256;++offset)for(unsigned fi=0;fi<sizeof forms/sizeof forms[0];++fi)
        for(unsigned vi=0;vi<4;++vi)for(unsigned c=0;c<2;++c)for(unsigned ix=0;ix<3;++ix)
            one(m,&bus,oracle,fi,offset,(offset+fi+17u*vi+31u*c+37u*ix)%114u,values[vi],c,indices[ix]);
        for(unsigned ti=0;ti<4;++ti)for(unsigned fi=0;fi<sizeof forms/sizeof forms[0];++fi)
        for(unsigned phase=0;phase<114;++phase)for(unsigned c=0;c<2;++c)
            one(m,&bus,oracle,fi,targets[ti],phase,values[phase%4u],c,indices[phase%3u]);
    }
    free(m);covox_cpu_oracle_free(oracle);
    printf("PASS: COVOX CPU oracle: %llu cases, %llu RMW, %llu native/%llu ASAP writes; %llu missing ASAP dummy writes retained natively; 51 forms, all mirrors, raw phases, page crossing/ZP wrap, cached levels and pending PCM\n",(unsigned long long)cases,(unsigned long long)rmw_cases,(unsigned long long)native_writes,(unsigned long long)reference_writes,(unsigned long long)missing_dummy);
    return 0;
}
