#include "mpt_md2_run_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_stack.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_memory.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Filled only from --golden in the external original-player probe. */
static const Md2RunStats expected[10]={
{UINT64_C(0xad569cd49bdb01d1),UINT64_C(0xdc3f0c39cb5c1c07),UINT64_C(0x15f7589d8c549bfa),835,245,8,33485},
{UINT64_C(0x333b722f1085fe28),UINT64_C(0x7edf850ae1b3f1d3),UINT64_C(0x066ca6d5193bf480),141,245,8,33993},
{UINT64_C(0x320e420d7658673b),UINT64_C(0x68f1a598547d7858),UINT64_C(0xcabe99ffc295cc9b),6172,1895,8,253101},
{UINT64_C(0x95484129c5c3eb1e),UINT64_C(0x470ccd38fd6dd362),UINT64_C(0x08d9611b62f8af85),22584,1594,8,213499},
{UINT64_C(0x3bdc9bcfd25bdb98),UINT64_C(0xd2e457e530abf62d),UINT64_C(0x2afb3d0de748f24f),256,73,8,12332},
{UINT64_C(0xf5baf967ef1056d7),UINT64_C(0x0360ba36946859d5),UINT64_C(0xcf1414a02319af60),6447,462,8,62296},
{UINT64_C(0x831b79bc46d663db),UINT64_C(0x53ff41a753071703),UINT64_C(0x9324084987c85387),831,239,8,33961},
{UINT64_C(0x33aa4b01a397d7d6),UINT64_C(0x2dfcbde4b94348f9),UINT64_C(0x8ae031d1b6fc4b9c),6787,1890,8,253732},
{UINT64_C(0x5ae445014cecbd9c),UINT64_C(0xac34a1b60b3aee6c),UINT64_C(0x2efe45dfa97dd811),836,172,8,33903},
{UINT64_C(0x55c01fc187d6a4af),UINT64_C(0xcff77af7ed5f321c),UINT64_C(0xbd70bc9cc5204d8d),831,171,8,34042},
};
static const uint64_t expected_stack[10]={
UINT64_C(0x84cb380d5e6ac348),
UINT64_C(0xed6a0964686d4b04),
UINT64_C(0xdfd8ff4f9b46f4bc),
UINT64_C(0x942bd6a5af1e132c),
UINT64_C(0x55e036a895fb71f5),
UINT64_C(0xfb05ed927838d429),
UINT64_C(0x1995bd2cbaa0f943),
UINT64_C(0x80cc3d4425397013),
UINT64_C(0x7835bb49c1047726),
UINT64_C(0xde1b001d5d33cf62),
};
typedef struct {Md2RunGuest image;Atari8MptMd2ZeroPage zero_page;Atari8MptMd2Stack stack;const Atari8MptMd2Exec *sampler;} Memory;
static bool read_memory(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{
    const Memory *g=context;
    return atari8_mpt_md2_stack_read(&g->stack,address,value)||atari8_mpt_md2_zero_page_read(&g->zero_page,g->sampler,address,value)||
        md2_run_guest((void *)&g->image,address,cycle,value);
}
static void resident_guards(void)
{
    uint8_t music[4096],bytes[8224],cold[ATARI8_MPT_MD2_RESIDENT_SIZE];
    size_t ms=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;Atari8MptMd2Player player;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_player_open(&player,&module,&bank,0,128)==ATARI8_MPT_OK);
    for(unsigned i=0;i<sizeof cold;++i)cold[i]=(uint8_t)(13u*i+9u);
    cold[0]=0x4c;cold[1]=0xcd;cold[2]=0x0b;cold[3]=0xad;
    Atari8MptMd2Resident s;CHECK(atari8_mpt_md2_resident_open(&s,cold,sizeof cold,0x503,&player)==ATARI8_MPT_OK);
    CHECK(s.address==0x500&&s.bytes[0x294]==0&&s.bytes[0x295]==0x40&&s.bytes[0x8b3]==0xca&&s.bytes[0x8b7]==0x41);
    CHECK(s.bytes[0x6e3]==8&&s.bytes[0x6e4]==13&&s.bytes[0x915]==1&&s.bytes[0x919]==2&&s.bytes[0x91b]==2);
    Atari8MptMd2Exec e={0};e.pair_address=0xd2d;e.sampler.melody.step=0x1c1;e.sampler.melody.end_page=0x93;
    e.upper_write=true;e.lower_write=false;e.volume_address=0xb25;e.mode=2;
    const unsigned patch[]={0x838,0x861,0x879,0x87f,0x889,0x8a1,0x8a2,0x91b};
    const uint8_t expected[]={0x8d,0xad,0xc1,1,0x93,0x25,0x0b,2};
    for(unsigned i=0;i<sizeof expected;++i){uint8_t value=0;CHECK(atari8_mpt_md2_resident_read(&s,&e,(uint16_t)(0x500u+patch[i]),&value)&&value==expected[i]);}
    uint8_t value=0xa5;CHECK(!atari8_mpt_md2_resident_read(&s,&e,0x4ff,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_resident_read(&s,&e,0xe20,&value)&&value==0xa5);
    CHECK(atari8_mpt_md2_resident_read(&s,&e,0x600,&value)&&value==cold[0x100]);cold[0x100]^=1;
    CHECK(atari8_mpt_md2_resident_read(&s,&e,0x600,&value)&&value!=cold[0x100]);
    Atari8MptMd2Resident saved=s;
    CHECK(atari8_mpt_md2_resident_open(&s,s.bytes,sizeof s.bytes,0x503,&player)==ATARI8_MPT_OK&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md2_resident_open(&s,cold,sizeof cold-1u,0x503,&player)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    cold[0]^=1;CHECK(atari8_mpt_md2_resident_open(&s,cold,sizeof cold,0x503,&player)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));
    Atari8MptMd2PlayerFrame frame={0};frame.samples.music.channels[0].instrument=32;
    CHECK(atari8_mpt_md2_resident_play(&s,&player,&player,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    frame.samples.music.stopped=true;CHECK(atari8_mpt_md2_resident_play(&s,&player,&player,&frame)==ATARI8_MPT_OK&&!s.bytes[0x22e]);
    for(unsigned i=0x8bd;i<sizeof s.bytes;++i)CHECK(!s.bytes[i]);
}
static void stack_guards(void)
{
    uint8_t bytes[256];for(unsigned i=0;i<256;++i)bytes[i]=(uint8_t)(i^0x5a);
    Atari8MptMd2Stack s;
    for(unsigned sp=0;sp<256;++sp){
        CHECK(atari8_mpt_md2_stack_open(&s,bytes,(uint8_t)sp)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_stack_init_call(&s,2,0xbcd,0xffff)==ATARI8_MPT_OK&&s.sp==sp);
        for(unsigned i=0;i<256;++i){uint8_t expected=bytes[i];
            if(i==sp)expected=0xff;else if(i==(uint8_t)(sp-1u))expected=0xfe;
            else if(i==(uint8_t)(sp-2u))expected=0x0c;else if(i==(uint8_t)(sp-3u))expected=0x42;
            uint8_t actual;CHECK(atari8_mpt_md2_stack_read(&s,(uint16_t)(0x100u+i),&actual)&&actual==expected);}
    }
    Atari8MptMd2Stack saved=s;uint8_t value=0xa5;
    CHECK(!atari8_mpt_md2_stack_read(&s,0,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_stack_read(NULL,0x100,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_stack_read(&s,0x100,NULL));
    CHECK(atari8_mpt_md2_stack_init_call(&s,4,0xbcd,0xffff)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md2_stack_open(&s,s.bytes,s.sp)==ATARI8_MPT_OK&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md2_stack_open(&s,NULL,1)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_stack_enter(&s,0)==ATARI8_MPT_OK&&s.sp==0xff&&s.bytes[0]==0xff&&s.bytes[1]==0xff);
    Atari8MptMd2Exec e={0};e.pair_address=0xd2d;e.melody_address=0xd75;e.pc=0xd3b;e.cycle=100;
    Atari8MptMd2ExecFrame f={0};f.pc=e.pc;f.begin_cycle=100;f.end_cycle=106;
    CHECK(atari8_mpt_md2_stack_step(&s,&e,&f)==ATARI8_MPT_OK&&s.sp==0xfd&&s.bytes[0xff]==0x0d&&s.bytes[0xfe]==0x3d);
    e.in_melody=true;e.pc=0xda5;e.return_pc=0xd3e;f.pc=e.pc;
    saved=s;s.bytes[0xfe]^=1;Atari8MptMd2Stack poisoned=s;
    CHECK(atari8_mpt_md2_stack_step(&s,&e,&f)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&poisoned,sizeof s));
    s=saved;CHECK(atari8_mpt_md2_stack_step(&s,&e,&f)==ATARI8_MPT_OK&&s.sp==0xff);
    saved=s;f.begin_cycle=99;CHECK(atari8_mpt_md2_stack_step(&s,&e,&f)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    uint8_t dummy=0;Atari8Mpt module={0};module.variant=ATARI8_MPT_MD2;module.data=&dummy;Atari8MptMd2Player p={0};Atari8MptMd2PlayerFrame frame={0};
    p.control.sequence.module=p.instrument.module=&module;e.sampler.melody.module=&module;e.flags=0x20;e.in_melody=false;e.pc=e.pair_address;
    frame.registers.envelopes[0].active=true;frame.registers.envelopes[0].action=8;
    CHECK(atari8_mpt_md2_stack_play(&s,&e,&p,&frame,0x503,0x200)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
}
static void zero_page_guards(void)
{
    uint8_t bytes[256];for(unsigned i=0;i<256;++i)bytes[i]=(uint8_t)(i^0x5a);
    Atari8MptMd2ZeroPage s;CHECK(atari8_mpt_md2_zero_page_open(&s,bytes,0xbeef)==ATARI8_MPT_OK);
    Atari8MptMd2Exec e={0};e.sampler.drum.pages=0x93;e.sampler.drum.address=0x1234;
    e.sampler.melody.address=0xfedc;e.sampler.melody.fraction=0x77;
    const uint8_t tail[]={0x93,0x77,0xdc,0xfe,0x34,0x12,0xef,0xbe};
    for(unsigned i=0;i<256;++i){uint8_t value=0;CHECK(atari8_mpt_md2_zero_page_read(&s,&e,(uint16_t)i,&value));
        CHECK(value==(i>=0xf8u?tail[i-0xf8u]:bytes[i]));}
    uint8_t value=0xa5;CHECK(!atari8_mpt_md2_zero_page_read(&s,&e,256,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_zero_page_read(NULL,&e,0,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_zero_page_read(&s,NULL,0,&value)&&value==0xa5);
    CHECK(!atari8_mpt_md2_zero_page_read(&s,&e,0,NULL));
    Atari8MptMd2ZeroPage saved=s;Atari8MptMd2Player player={0};Atari8MptMd2PlayerFrame frame={0};
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    CHECK(atari8_mpt_md2_zero_page_open(&s,s.bytes,0xbeef)==ATARI8_MPT_OK&&!memcmp(&s,&saved,sizeof s));
    Atari8Mpt module={0};module.variant=ATARI8_MPT_MD2;module.instruments[1].address=0x4567;module.tracks[2].address=0x789a;
    player.control.sequence.module=player.instrument.module=&module;
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_OK);
    CHECK(!s.bytes[0xec]&&!s.bytes[0xed]&&!s.bytes[0xf0]&&!s.bytes[0xf1]);
    const unsigned retained[]={0xee,0xef,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7};
    for(unsigned i=0;i<sizeof retained/sizeof retained[0];++i)CHECK(s.bytes[retained[i]]==saved.bytes[retained[i]]);
    frame.samples.music.channels[1].instrument=1;frame.samples.music.channels[1].instrument_selected=true;
    frame.samples.music.flags[1]=ATARI8_MPT_EVENT_NOTE;frame.registers.envelopes[1].active=true;
    player.instrument.envelopes[1].offset=12;player.instrument.envelopes[1].audctl=0x24;
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_OK);
    CHECK(s.bytes[0xee]==0x67&&s.bytes[0xef]==0x45&&s.bytes[0xf5]==12&&s.bytes[0xf1]==0x24);
    saved=s;frame.samples.music.channels[0].instrument=32;
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    frame.samples.music.stopped=true;frame.samples.music.stop_channel=4;
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
    frame.samples.music.stop_channel=2;
    CHECK(atari8_mpt_md2_zero_page_play(&s,&player,&frame)==ATARI8_MPT_OK);
    CHECK(s.bytes[0xec]==0x9a&&s.bytes[0xed]==0x78&&!memcmp(s.bytes,saved.bytes,0xec)&&!memcmp(s.bytes+0xee,saved.bytes+0xee,18));
    CHECK(atari8_mpt_md2_zero_page_open(&s,NULL,0)==ATARI8_MPT_OK);
    for(unsigned i=0;i<256;++i)CHECK(!s.bytes[i]);
}
static void drain(Atari8MptPcm *audio,Md2RunStats *stats,unsigned chunk)
{
    int16_t pcm[37][2];size_t n;Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,pcm,chunk,&n);
        if(stats)for(size_t i=0;i<n;++i)md2_run_pcm(stats,pcm[i]);}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);
}
static void reject(Atari8MptMd2Run *s,Atari8MptMd2Player *p,Atari8MptPcm *a,
    const Atari8MptMd2Tables *tables,const Atari8MptMd2PlaySchedule *profile,Atari8MptResult result)
{
    Atari8MptMd2Run saved;Atari8MptMd2Player player;Atari8MptPcm audio;
    memcpy(&saved,s,sizeof saved);memcpy(&player,p,sizeof player);memcpy(&audio,a,sizeof audio);
    Atari8MptMd2RunFrame out,guard;memset(&out,0xa5,sizeof out);memcpy(&guard,&out,sizeof guard);
    Atari8MptResult actual=atari8_mpt_md2_run_next(s,p,a,tables,NULL,profile,NULL,NULL,&out);
    if(actual!=result)fprintf(stderr,"reject actual=%u expected=%u pc=%04x calls=%llu cycle=%llu/%llu end=%llu profile=%llu/%llu\n",
        actual,result,s->sampler.pc,(unsigned long long)p->control.sequence.calls,
        (unsigned long long)s->sampler.cycle,(unsigned long long)a->cycle,(unsigned long long)a->end_cycle,
        (unsigned long long)profile->play.entry_cycle,(unsigned long long)profile->play.interval_end);
    CHECK(actual==result);
    CHECK(!memcmp(s,&saved,sizeof saved)&&!memcmp(p,&player,sizeof player)&&
        !memcmp(a,&audio,sizeof audio)&&!memcmp(&out,&guard,sizeof out));
}
static void boundaries(const Atari8MptMd2Run *source,const Atari8MptMd2Player *player,
    const Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,const Atari8MptMd2PlaySchedule *profile)
{
    Atari8MptMd2Run s=*source;Atari8MptMd2Player p=*player;Atari8MptPcm a=*audio;Atari8MptMd2RunFrame out;
    s.next_play=s.sampler.cycle+10000u;s.sampler.pc=(uint16_t)(s.sampler.pair_address+11u);s.sampler.upper_write=false;
    a.core.pokey[0].phase114=110;a.core.pokey[0].pot_count=0;
    CHECK(atari8_mpt_md2_run_next(&s,&p,&a,tables,NULL,profile,NULL,NULL,&out)==ATARI8_MPT_OK);
    CHECK(s.sampler.a==1&&!out.instruction.has_write&&a.core.pokey[0].pot_count==0);
    drain(&a,NULL,37);CHECK(a.core.pokey[0].pot_count==1);
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned edge=0;edge<3;++edge){
        s=*source;p=*player;CHECK(atari8_mpt_pcm_open(&a,48000,ntsc!=0,true,false)==ATARI8_MPT_OK);
        uint64_t cycle=edge<2?220u+edge:(ntsc?262u:312u)*114u-7u;
        s.sampler.ntsc=ntsc!=0;s.sampler.cycle=a.cycle=a.end_cycle=cycle;s.next_play=cycle+10000u;
        s.sampler.in_melody=true;s.sampler.pc=(uint16_t)(s.sampler.melody_address+30u);
        s.sampler.return_pc=(uint16_t)(s.sampler.pair_address+17u);s.sampler.sampler.melody.address=0xd4fb;
        CHECK(atari8_mpt_md2_run_next(&s,&p,&a,tables,NULL,profile,NULL,NULL,&out)==ATARI8_MPT_OK);
        CHECK(s.sampler.a==(edge<2?edge:ntsc?131u:156u));
    }
    s=*source;p=*player;a=*audio;s.next_play=s.sampler.cycle+10000u;
    s.sampler.in_melody=true;s.sampler.pc=(uint16_t)(s.sampler.melody_address+30u);s.sampler.sampler.melody.address=0x200;
    reject(&s,&p,&a,tables,profile,ATARI8_MPT_UNSUPPORTED);
    Atari8MptMd2Run guard=*source;s=guard;
    CHECK(atari8_mpt_md2_run_open(&s,&source->sampler,source->dac_address,source->sampler.cycle-1u,37)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&guard,sizeof s));
}
static void failures(Atari8MptMd2Run *s,Atari8MptMd2Player *p,Atari8MptPcm *a,
    const Atari8MptMd2Tables *tables,const Atari8MptMd2PlaySchedule *profile)
{
    Atari8MptMd2PlaySchedule bad=*profile;bad.play.entry_cycle=1;
    reject(s,p,a,tables,&bad,ATARI8_MPT_BAD_FORMAT);bad=*profile;bad.play.interval_end=1;
    reject(s,p,a,tables,&bad,ATARI8_MPT_BAD_FORMAT);bad=*profile;bad.play.refresh=!bad.play.refresh;
    reject(s,p,a,tables,&bad,ATARI8_MPT_UNSUPPORTED);
    Atari8MptMd2Player p2=*p;p2.control.sequence.call_limit=p2.control.sequence.calls=1;
    reject(s,&p2,a,tables,profile,ATARI8_MPT_LIMIT);
    Atari8MptPcm overflow=*a;overflow.position=UINT64_MAX;overflow.pcm.phase=overflow.pcm.clock_units-1u;
    reject(s,p,&overflow,tables,profile,ATARI8_MPT_LIMIT);
    Atari8MptMd2Run far=*s;Atari8MptPcm end=*a;
    far.sampler.cycle=far.next_play=end.cycle=end.end_cycle=UINT64_MAX-1u;
    reject(&far,p,&end,tables,profile,ATARI8_MPT_LIMIT);
    far.next_play=UINT64_MAX;
    reject(&far,p,&end,tables,profile,ATARI8_MPT_LIMIT);
}
static Md2RunStats render(const Md2RunCase *c,unsigned chunk,bool finite)
{
    uint8_t music[4096],bytes[8224],lo[60],hi[60],dac[256],ram[65536]={0};
    size_t ms=finite?md2_run_finite_music(music):md2_run_music(music,0,c->partial),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;Atari8MptMd2Player p;Atari8MptPcm a;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    if(finite)module.track_length[0]=2;
    md2_run_tables(lo,hi,dac);Atari8MptMd2Tables tables={lo,hi,dac,60,256};
    memcpy(ram+0x4000,music+6,ms-6);memcpy(ram+0x30ff,bytes,32);
    for(unsigned i=0;i<bank.count;++i)memcpy(ram+bank.samples[i].address,bank.samples[i].data,bank.samples[i].size);

    CHECK(atari8_mpt_md2_player_open(&p,&module,&bank,0,128)==ATARI8_MPT_OK);
    if(finite)CHECK(atari8_mpt_sequence_set_end_policy(&p.control.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_open(&a,c->rate,c->ntsc!=0,true,c->nonlinear!=0)==ATARI8_MPT_OK);
    atari8_pcm_set_band_limited(&a.pcm,false);      /* the golden PCM comes from the plain integrator */
    CHECK(atari8_mpt_pcm_queue(&a,NULL,0,c->phase)==ATARI8_MPT_OK);drain(&a,NULL,37);
    const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){
        if(commands[i]==3){Atari8MptSamplerInitFrame out;CHECK(atari8_mpt_sampler_init_queue(&a,3,0x30,0xbcd,a.cycle,c->refresh!=0,&out)==ATARI8_MPT_OK);}
        else{Atari8MptInitFrame out;CHECK((c->refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&a,commands[i],0x4000,0xbcd,a.cycle,&out)==ATARI8_MPT_OK);}
        drain(&a,NULL,37);
    }
    Atari8MptMd2PcmProfile init_profile={0xbcd,0xa45,c->refresh!=0};Atari8MptSamplerInitFrame init;
    CHECK(atari8_mpt_md2_pcm_init(&p,&a,&tables,&init_profile,a.cycle,&init)==ATARI8_MPT_OK);drain(&a,NULL,37);
    /* POTGO supplies changing physical reads for disabled LDA D207. */
    CHECK(atari8_core_write(&a.core,0xd20b,0));
    Atari8MptMd2PairTiming timing={a.cycle,0xd2d,0xd75,0xa45,c->ntsc!=0,true,c->refresh!=0};Atari8MptMd2Exec e;
    CHECK(atari8_mpt_md2_exec_open(&e,&p.control.sampler,&timing)==ATARI8_MPT_OK);
    e.a=0xad;e.flags=0x26; /* Native INIT 6 from explicit input P=24h, X=Y=0. */
    Atari8MptMd2Run s;CHECK(atari8_mpt_md2_run_open(&s,&e,0xa45,a.cycle+c->delay,c->lines)==ATARI8_MPT_OK);
    Atari8MptMd2PlaySchedule profile={{0,0,0x503,0x9c6,0xa05,c->refresh!=0},{&bank,0x30ff,0xb45,0xb81}};
    Memory guest={0};guest.image.image=ram;guest.sampler=&s.sampler;
    CHECK(atari8_mpt_md2_stack_open(&guest.stack,NULL,0xfd)==ATARI8_MPT_OK);
    for(unsigned i=0;i<3;++i)CHECK(atari8_mpt_md2_stack_init_call(&guest.stack,commands[i],0xbcd,0xffff)==ATARI8_MPT_OK);
    guest.stack.sp=0xff;CHECK(atari8_mpt_md2_stack_enter(&guest.stack,0xffff)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_zero_page_open(&guest.zero_page,NULL,0x30ff)==ATARI8_MPT_OK);
    if(!finite&&chunk==1&&c==&md2_run_cases[0])boundaries(&s,&p,&a,&tables,&profile);
    if(c->partial){
        CHECK(atari8_mpt_md2_exec_drum_trigger(&s.sampler,0)==ATARI8_MPT_OK);
        s.sampler.sampler.drum.address=0x90ff;s.sampler.sampler.drum.pages=1;
        if(c->partial==2)CHECK(atari8_mpt_md2_melody_trigger(&s.sampler.sampler.melody,1,193)==ATARI8_MPT_OK);
        s.next_play=s.sampler.cycle+100000u;
        unsigned target=c->partial==1?0xd2d+45u:0xd75+43u;
        for(unsigned step=0;s.sampler.pc!=target;++step){Atari8MptMd2Exec entry=s.sampler;Atari8MptMd2RunFrame out;
            CHECK(step<1000&&atari8_mpt_md2_run_next(&s,&p,&a,&tables,NULL,&profile,read_memory,&guest,&out)==ATARI8_MPT_OK&&!out.is_music);
            CHECK(atari8_mpt_md2_stack_step(&guest.stack,&entry,&out.instruction)==ATARI8_MPT_OK);
            drain(&a,NULL,37);
        }
        if(c->partial==1)CHECK(s.sampler.upper_write&&!s.sampler.lower_write);
        else CHECK(s.sampler.in_melody&&s.sampler.y!=0);
        CHECK(atari8_mpt_md2_run_open(&s,&s.sampler,0xa45,s.sampler.cycle+c->delay,c->lines)==ATARI8_MPT_OK);
    }
    Md2RunStats stats=md2_run_stats();uint64_t first=s.next_play,stack_hash=UINT64_C(14695981039346656037);
    for(unsigned step=0;;++step){
        CHECK(step<100000);Atari8MptMd2RunFrame out,guard;memset(&out,0xa5,sizeof out);memcpy(&guard,&out,sizeof guard);
        Atari8MptMd2Run before;Atari8MptMd2Player old_player;Atari8MptPcm old_audio;
        if(finite){memcpy(&before,&s,sizeof s);memcpy(&old_player,&p,sizeof p);memcpy(&old_audio,&a,sizeof a);}
        if(!finite&&!stats.calls&&s.sampler.cycle>=s.next_play)failures(&s,&p,&a,&tables,&profile);
        /* Original cold start has one preliminary PLAY before row 0. */
        if(!finite&&stats.calls==1u&&s.sampler.cycle>=s.next_play)
            reject(&s,&p,&a,NULL,&profile,ATARI8_MPT_UNSUPPORTED);
        Atari8MptMd2Exec entry=s.sampler;Atari8MptMd2Player player_before=p;
        Atari8MptResult r=atari8_mpt_md2_run_next(&s,&p,&a,&tables,NULL,&profile,read_memory,&guest,&out);
        if(r==ATARI8_MPT_EOF){
            if(finite){CHECK(!s.music_stopped&&!s.sampler.returned&&!p.control.sequence.playing&&p.control.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0);
                CHECK(!memcmp(&s,&before,sizeof s)&&!memcmp(&a,&old_audio,sizeof a)&&!memcmp(&out,&guard,sizeof out));
                Atari8MptMd2Player rest;memcpy(&rest,&p,sizeof p);memcpy(&rest.control.sequence,&old_player.control.sequence,sizeof old_player.control.sequence);
                CHECK(!memcmp(&rest,&old_player,sizeof rest));
            }else CHECK(s.music_stopped&&s.sampler.returned);
            break;
        }
        if(r!=ATARI8_MPT_OK)fprintf(stderr,"run result=%u step=%u pc=%04x calls=%llu\n",r,step,s.sampler.pc,(unsigned long long)p.control.sequence.calls);
        CHECK(r==ATARI8_MPT_OK);
        CHECK((out.is_music?atari8_mpt_md2_stack_play(&guest.stack,&entry,&player_before,&out.music.frame,0x503,0x200):atari8_mpt_md2_stack_step(&guest.stack,&entry,&out.instruction))==ATARI8_MPT_OK);
        for(unsigned i=0;i<256;++i)stack_hash=md2_run_hash(stack_hash,guest.stack.bytes[i]);
        stack_hash=md2_run_hash(stack_hash,guest.stack.sp);
        if(out.is_music){CHECK(atari8_mpt_md2_zero_page_play(&guest.zero_page,&p,&out.music.frame)==ATARI8_MPT_OK);++stats.calls;CHECK(s.next_play==first+stats.calls*s.period);
            for(unsigned i=0;i<out.music.frame.write_count;++i)md2_run_event(&stats,out.music.writes[i].cycle,out.music.writes[i].address,out.music.writes[i].value);}
        else if(out.instruction.has_write)md2_run_event(&stats,out.end_cycle,out.instruction.address,out.instruction.value);
        md2_run_state(&stats,&s);
        if(a.count||a.end_cycle!=a.cycle)reject(&s,&p,&a,&tables,&profile,ATARI8_MPT_BAD_FORMAT);
        drain(&a,&stats,chunk);
    }
    if(!finite)CHECK(stack_hash==expected_stack[c-md2_run_cases]);
    stats.end=a.cycle;CHECK(stats.calls==p.control.sequence.calls&&stats.frames&&stats.writes);
    reject(&s,&p,&a,&tables,&profile,ATARI8_MPT_EOF);return stats;
}
int main(void)
{
    resident_guards();stack_guards();zero_page_guards();
    uint64_t frames=0,writes=0;
    CHECK(sizeof expected/sizeof expected[0]==sizeof md2_run_cases/sizeof md2_run_cases[0]);
    for(unsigned i=0;i<sizeof expected/sizeof expected[0];++i){
        Md2RunStats a=render(&md2_run_cases[i],1,false),b=render(&md2_run_cases[i],37,false);
        CHECK(!memcmp(&a,&b,sizeof a));
        if(memcmp(&a,&expected[i],sizeof a)){fprintf(stderr,"FAIL original golden case %u\n",i);return 1;}
        frames+=a.frames;writes+=a.writes;
    }
    Md2RunStats finite=render(&md2_run_cases[0],37,true);CHECK(finite.frames&&finite.calls);
    printf("PASS: automatic MD2 grid/PCM: 10 original-player goldens, %llu frames, %llu writes; chunks 1/37, reopen, full CPU context, own I/O, explicit STOP/RTS, finite EOF and atomic errors\n",(unsigned long long)frames,(unsigned long long)writes);
    return 0;
}
