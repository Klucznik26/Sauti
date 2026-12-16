#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {int16_t frames[8192][2];size_t n;unsigned opcodes;} Output;
static void capture(void *context,const int16_t frame[2])
{Output *o=context;CHECK(o->n<8192);memcpy(o->frames[o->n++],frame,2*sizeof *frame);}
static void instruction(void *context,const Atari8Trace *t)
{
    Output *o=context;static const uint8_t bytes[]={8,0x48,0x8a,0x48,0x98,0x48,0x20,0,0x21,0x68,0xa8,0x68,0xaa,0x68,0x40};
    if(t->pc>=0xd200&&t->pc<=0xd20e){CHECK(t->opcode==bytes[t->pc-0xd200]);o->opcodes|=1u<<(t->pc-0xd200);}
}
static size_t fixture(uint8_t *p,char type,bool ntsc,bool stereo,bool player)
{
    int n=snprintf((char *)p,512,"SAP\r\nTYPE %c\r\nINIT 2000\r\n%sFASTPLAY 2\r\nTIME 00:00.040\r\n%s%s",
        type,player?"PLAYER 2100\r\n":"",ntsc?"NTSC\r\n":"",stereo?"STEREO\r\n":"");CHECK(n>0&&n<256);
    uint8_t *q=p+n;const uint8_t root[]={0xff,0xff,0,0x20,2,0x20,0x4c,0,0x20};memcpy(q,root,sizeof root);q+=sizeof root;
    static const uint8_t body[]={8,0x68,0x85,0x80,0xba,0x86,0x81,0xa9,0x1f,0x8d,1,0xd2,
        0xa9,0x55,0xa2,0x66,0xa0,0x77,0xf8,0x38,0x60};
    const uint8_t segment[]={0,0x21,(uint8_t)(sizeof body-1),0x21};memcpy(q,segment,4);q+=4;memcpy(q,body,sizeof body);q+=sizeof body;
    return (size_t)(q-p);
}
static void setup(Atari8Sapb *s,Output *o,const uint8_t *p,size_t n,uint32_t rate,bool masked)
{
    memset(o,0,sizeof *o);
    CHECK(atari8_sapb_open_model(s,p,n,0,rate,capture,o,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
    CHECK(s->stack_service&&s->frame_restart);s->machine.cpu.a=0x29;s->machine.cpu.x=0x34;s->machine.cpu.y=0x56;
    s->machine.cpu.p=ATARI8_CPU_U|ATARI8_CPU_D|ATARI8_CPU_V|ATARI8_CPU_C|(masked?ATARI8_CPU_I:0);
    s->machine.observe_instruction=instruction;s->machine.observer_context=o;
}

typedef struct {Atari8Machine *m;unsigned entries;uint8_t pending,enabled,p,sp;} BoundaryObserver;
static void boundary_entry(void *context,const Atari8Trace *t)
{
    BoundaryObserver *o=context;if(t->pc!=0x2100)return;
    ++o->entries;o->pending=o->m->core.pokey[0].irq_pending;
    o->enabled=o->m->core.pokey[0].irq_enable;o->p=t->p;o->sp=t->sp;
}
static void accepted_boundaries(Atari8Sapb *s,Output *out)
{
    static const uint8_t flags[]={ATARI8_CPU_C,ATARI8_CPU_D|ATARI8_CPU_V,
        ATARI8_CPU_N|ATARI8_CPU_Z,ATARI8_CPU_C|ATARI8_CPU_D|ATARI8_CPU_N|ATARI8_CPU_V|ATARI8_CPU_Z};
    static const uint8_t player[]={8,0x68,0x85,0x80,0xba,0x86,0x81,
        0xa9,0,0x8d,0x0e,0xd2,0xe6,0x83,0xa9,0x99,0xa2,0x88,0xa0,0x77,0x60};
    unsigned cases=0;
    for(unsigned sei=0;sei<2;++sei)for(unsigned pulse=0;pulse<2;++pulse)
    for(unsigned sp=0;sp<256;++sp)for(unsigned f=0;f<4;++f){
        uint8_t image[512];size_t n=fixture(image,'D',((sp+f+sei+pulse)&1u)!=0,false,true);
        setup(s,out,image,n,48000,false);Atari8Machine *m=&s->machine;
        CHECK(atari8_machine_load(m,0x2100,player,sizeof player));
        m->ram[0x2200]=0x40;m->ram[0xfffe]=0;m->ram[0xffff]=0x22;
        m->core.pokey[0].audf[0]=255;m->core.pokey[0].counter[0]=256;
        m->core.pokey[0].irq_enable=m->core.pokey[0].irq_pending=1;
        m->cpu.irq_line=true;m->cpu.irq_accepted=false;
        m->cpu.sp=(uint8_t)sp;m->cpu.pc=0x2300;
        uint8_t original_p=ATARI8_CPU_U|flags[f];
        m->cpu.p=original_p|(sei?0:ATARI8_CPU_I);
        if(sei){m->ram[0x2300]=0x78;m->ram[0x2301]=0x4c;m->ram[0x2302]=0;m->ram[0x2303]=0x20;}
        else{
            m->ram[0x2300]=0x40;
            m->ram[0x100u|((sp+1u)&255u)]=original_p;
            m->ram[0x100u|((sp+2u)&255u)]=0;m->ram[0x100u|((sp+3u)&255u)]=0x20;
        }
        m->master_cycles=(sp*3u+f*17u+sei*11u+pulse*5u)%114u;
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK&&m->cpu.irq_accepted);
        CHECK((m->cpu.p&ATARI8_CPU_I)==(sei?ATARI8_CPU_I:0));
        /* An accepted pulse remains committed even if the source falls
         * before the host deadline. No source-level test may replace it. */
        if(pulse)m->core.pokey[0].irq_pending=0;
        BoundaryObserver o={0};o.m=m;m->observe_instruction=boundary_entry;m->observer_context=&o;
        s->next_deadline=m->master_cycles;
        CHECK(atari8_sapb_interval(s)==ATARI8_SAPB_OK&&!s->abandoned_calls);
        CHECK(o.entries==1&&(o.p&ATARI8_CPU_I)&&o.enabled==1&&o.pending==(pulse?0:1));
        CHECK(o.sp==(uint8_t)(sp-(sei?11u:8u))&&m->ram[0x81]==o.sp&&m->ram[0x83]==1);
        CHECK(m->cpu.sp==(uint8_t)(sp+(sei?0u:3u))&&m->cpu.a==0x29&&m->cpu.x==0x34&&m->cpu.y==0x56);
        CHECK(m->cpu.p==(uint8_t)(original_p|(sei?ATARI8_CPU_I:0)));
        CHECK(!m->core.pokey[0].irq_enable&&!m->core.pokey[0].irq_pending);
        ++cases;
    }
    printf("PASS: accepted IRQ before SAP service: %u RTI/SEI, held/pulse, all-SP cases, inherited flags, source preservation, guest acknowledgement and complete return\n",cases);
}

int main(void)
{
    uint8_t p[512];Atari8Sapb *s=malloc(sizeof *s),*again=malloc(sizeof *again);Output *a=malloc(sizeof *a),*b=malloc(sizeof *b);CHECK(s&&again&&a&&b);
    static const uint32_t rates[]={8000,48000,192000};unsigned cases=0;uint64_t frames=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned stereo=0;stereo<2;++stereo)for(unsigned r=0;r<3;++r)for(unsigned masked=0;masked<2;++masked){
        size_t n=fixture(p,'D',ntsc!=0,stereo!=0,true);setup(s,a,p,n,rates[r],masked!=0);CHECK(atari8_sapb_enable_declared_eof(s));
        Atari8SapbResult result;do{result=atari8_sapb_interval(s);}while(result==ATARI8_SAPB_OK);
        CHECK(result==ATARI8_SAPB_EOF&&a->n==(uint64_t)rates[r]*40/1000);
        CHECK(!s->abandoned_calls&&s->continuous_player_calls>1&&s->machine.cpu.sp==0xff);
        CHECK(s->machine.cpu.a==0x29&&s->machine.cpu.x==0x34&&s->machine.cpu.y==0x56);
        CHECK(s->machine.cpu.p==(ATARI8_CPU_U|ATARI8_CPU_D|ATARI8_CPU_V|ATARI8_CPU_C|(masked?ATARI8_CPU_I:0)));
        CHECK((s->machine.ram[0x80]&ATARI8_CPU_I)==(masked?ATARI8_CPU_I:0));CHECK(s->machine.ram[0x81]==0xf7&&a->opcodes==0x7e7f);
        setup(again,b,p,n,rates[r],masked!=0);CHECK(atari8_sapb_enable_declared_eof(again));
        do{result=atari8_sapb_interval(again);}while(result==ATARI8_SAPB_OK);
        CHECK(result==ATARI8_SAPB_EOF&&a->n==b->n&&!memcmp(a->frames,b->frames,a->n*sizeof a->frames[0]));frames+=a->n;++cases;
    }
    /* Device data reads and writes must retain ordinary POKEY behavior. */
    CHECK(atari8_machine_init(&s->machine,false,false,48000,true,NULL,NULL));s->machine.sap_continuous=true;
    s->machine.cpu.pc=0x2000;CHECK(atari8_machine_sap_service(&s->machine,0x2100));
    static const uint8_t io[]={0xad,0,0xd2,0x85,0x80,0xad,8,0xd2,0x85,0x81,0xa9,0xaf,0x8d,1,0xd2,0x60};
    CHECK(atari8_machine_load(&s->machine,0x2400,io,sizeof io));CHECK(atari8_machine_call(&s->machine,0x2400,1000)==ATARI8_MACHINE_OK);
    CHECK(s->machine.ram[0x80]==228&&s->machine.ram[0x81]==0&&s->machine.core.pokey[0].audc[0]==0xaf);
    CHECK(s->machine.ram[0xd200]==0&&s->machine.ram[0xd201]==0);
    /* Real pending IRQ is not cleared or masked by service injection. The
     * acknowledging handler returns to the wrapper, preserving A/P. */
    size_t n=fixture(p,'D',false,false,true);setup(s,a,p,n,48000,false);
    static const uint8_t irq[]={0x48,0xa9,0,0x8d,0x0e,0xd2,0xe6,0x82,0x68,0x40};
    CHECK(atari8_machine_load(&s->machine,0x2200,irq,sizeof irq));s->machine.ram[0xfffe]=0;s->machine.ram[0xffff]=0x22;
    s->machine.core.pokey[0].irq_enable=s->machine.core.pokey[0].irq_pending=1;
    CHECK(atari8_sapb_interval(s)==ATARI8_SAPB_OK&&s->machine.ram[0x82]==1);
    CHECK(!(s->machine.ram[0x80]&ATARI8_CPU_I)&&s->machine.cpu.sp==0xff&&!s->abandoned_calls);
    CHECK(!s->machine.core.pokey[0].irq_pending);
    /* Nonreturning service retains its frames; JAM is still a fault. */
    setup(s,a,p,n,48000,false);static const uint8_t hang[]={0x4c,0,0x21};CHECK(atari8_machine_load(&s->machine,0x2100,hang,sizeof hang));
    for(unsigned j=1;j<=4;++j){CHECK(atari8_sapb_interval(s)==ATARI8_SAPB_OK);CHECK(s->abandoned_calls==j&&s->machine.cpu.sp==(uint8_t)(255-8*j));}
    setup(s,a,p,n,48000,false);s->machine.ram[0x2100]=2;CHECK(atari8_sapb_interval(s)==ATARI8_SAPB_RUNTIME&&s->machine.status==ATARI8_MACHINE_CPU_STOP);
    CHECK(atari8_sapb_open_model(s,p,n,0,48000,NULL,NULL,false,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_UNSUPPORTED);
    n=fixture(p,'B',false,false,true);CHECK(atari8_sapb_open_model(s,p,n,0,48000,NULL,NULL,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_UNSUPPORTED);
    n=fixture(p,'D',false,false,false);CHECK(atari8_sapb_open_model(s,p,n,0,48000,NULL,NULL,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_UNSUPPORTED);
    CHECK(!atari8_machine_sap_service(NULL,0x2100));
    accepted_boundaries(s,a);
    free(s);free(again);free(a);free(b);
    printf("PASS: experimental SAP-D stack service: %u configurations, %llu PCM frames, trace bytes, actual IRQ, I inheritance, live stacks, fresh replay/EOF and device isolation\n",cases,(unsigned long long)frames);return 0;
}
