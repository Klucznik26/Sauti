#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_player.h"
#include "mpt_startup_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_memory.h"
#include "../src/decoders/retro/atari8/atari8_mpt_stack_play.h"
#include "../src/decoders/retro/atari8/atari8_mpt_startup_run.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void zero_page_storage(void)
{
    uint8_t initial[256];for(unsigned i=0;i<256;++i)initial[i]=(uint8_t)(i*17u+37u);
    Atari8MptZeroPage page;
    CHECK(atari8_mpt_zero_page_open_mode0(&page,initial,0x20e0)==ATARI8_MPT_OK);
    for(unsigned i=0;i<254;++i)CHECK(page.bytes[i]==initial[i]);
    CHECK(page.bytes[0xfe]==0xe0&&page.bytes[0xff]==0x20);
    Atari8MptZeroPage saved=page;
    CHECK(atari8_mpt_zero_page_mode0_sampler_init(&page,5,0xffff)==ATARI8_MPT_OK&&!memcmp(&page,&saved,sizeof page));
    CHECK(atari8_mpt_zero_page_mode0_sampler_init(&page,3,0)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&page,&saved,sizeof page));
    for(unsigned idle=0;idle<65536;++idle){
        page=saved;uint8_t expected[256];memcpy(expected,saved.bytes,256);
        expected[0xfa]=(uint8_t)idle;expected[0xfb]=(uint8_t)(idle>>8);
        CHECK(atari8_mpt_zero_page_mode0_sampler_init(&page,6,(uint16_t)idle)==ATARI8_MPT_OK);
        CHECK(!memcmp(page.bytes,expected,256));
    }
    CHECK(atari8_mpt_zero_page_open_mode0(&page,page.bytes,0x80ff)==ATARI8_MPT_OK);
    CHECK(page.bytes[0xfe]==0xff&&page.bytes[0xff]==0x80);
    uint8_t value=0xa5;
    CHECK(!atari8_mpt_zero_page_read(&page,0x100,&value)&&value==0xa5);
    CHECK(!atari8_mpt_zero_page_read(&page,0xffff,&value)&&value==0xa5);
    CHECK(!atari8_mpt_zero_page_read(&page,0,NULL));
    CHECK(atari8_mpt_zero_page_open_mode0(&page,NULL,0x1234)==ATARI8_MPT_OK);
    for(unsigned i=0;i<254;++i)CHECK(!page.bytes[i]);
    Atari8Mpt metadata={0};metadata.instruments[31].address=0x4567;
    Atari8MptInstrument values={0};values.envelopes[0].audctl=0x60;values.envelopes[0].offset=12;
    Atari8MptSequenceFrame control={0};control.channels[0].instrument=31;control.flags[0]=ATARI8_MPT_EVENT_NOTE;
    Atari8MptInstrumentFrame registers={0};registers.envelopes[0].active=true;
    CHECK(atari8_mpt_zero_page_play_state(&page,&metadata,&values,&control,&registers,1,0)==ATARI8_MPT_OK);
    CHECK(page.bytes[0xee]==0x67&&page.bytes[0xef]==0x45&&page.bytes[0xf0]==0x60&&page.bytes[0xf4]==12);
    puts("PASS: mode-0 zero page: copied/in-place cold image, 65536 idle pointers, all retained bytes, bank address, raw reads and atomic refusal");
}
static void stack_startup(void)
{
    uint8_t music[4096];size_t size=mpt_startup_music(music);Atari8Mpt module;Atari8MptEngine engine;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_open_mode0(&engine,&module,0,100)==ATARI8_MPT_OK);
    const uint8_t masks[]={1,2,4,64,128};unsigned cases=0;
    for(unsigned sp=0;sp<256;++sp)for(unsigned bits=0;bits<32;++bits){
        uint8_t initial[256];for(unsigned i=0;i<256;++i)initial[i]=(uint8_t)(i*13u+sp+bits);
        Atari8MptStack s;CHECK(atari8_mpt_stack_seed(&s,initial,(uint8_t)sp));
        Atari8MptStackContext c={0x500,5,(uint8_t)bits,(uint8_t)sp,0x20};
        for(unsigned b=0;b<5;++b)if(bits&(1u<<b))c.flags|=masks[b];
        Atari8MptEngineFrame frame={0};Atari8MptStack expected=s;
        const uint8_t pushed[]={5,0,(uint8_t)(c.flags|0x30u),c.a,c.x,c.y,0xd2,8};
        for(unsigned i=0;i<sizeof pushed;++i)expected.bytes[(uint8_t)(sp-i)]=pushed[i];
        CHECK(atari8_mpt_stack_mode0_play(&s,&c,&engine,&frame,0x503,0xd200)==ATARI8_MPT_OK);
        CHECK(!memcmp(&s,&expected,sizeof s));
        Atari8MptStack saved=s;frame.registers.envelopes[0].active=true;frame.registers.envelopes[0].action=8;
        CHECK(atari8_mpt_stack_mode0_play(&s,&c,&engine,&frame,0x503,0xd200)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
        c.flags|=8;frame.registers.envelopes[0].active=false;
        CHECK(atari8_mpt_stack_mode0_play(&s,&c,&engine,&frame,0x503,0xd200)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&s,&saved,sizeof s));
        for(unsigned command=0;command<=3;++command){
            s=saved;
            if(command==1){CHECK(atari8_mpt_stack_asap_init(&s,command,0xbcd)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));continue;}
            expected=s;expected.bytes[0xfe]=0xff;expected.bytes[0xff]=0xd1;expected.sp=0xff;
            if(command==2){expected.bytes[0xfc]=0x42;expected.bytes[0xfd]=0x0c;}
            CHECK(atari8_mpt_stack_asap_init(&s,command,0xbcd)==ATARI8_MPT_OK&&!memcmp(&s,&expected,sizeof s));
        }
        s=saved;expected=s;expected.bytes[sp]=0x0d;expected.bytes[(uint8_t)(sp-1u)]=1;expected.sp=(uint8_t)(sp-2u);
        CHECK(atari8_mpt_stack_mode0_sampler_init(&s,5,0xbcd)==ATARI8_MPT_OK&&!memcmp(&s,&expected,sizeof s));
        s=saved;CHECK(atari8_mpt_stack_mode0_sampler_init(&s,6,0xbcd)==ATARI8_MPT_OK&&!memcmp(&s,&saved,sizeof s));
        CHECK(atari8_mpt_stack_mode0_sampler_init(&s,3,0xbcd)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&s,&saved,sizeof s));
        ++cases;
    }
    printf("PASS: mode-0 stack: %u SP/flag contexts, wrapper residue, direct ASAP INIT vectors, INIT 5/6 without outer frame, late errors and decimal refusal\n",cases);
}
static void stop_policy(const Atari8MptStartup *source,const Atari8MptStartupFrame *boot,
    const Atari8MptBank *bank,bool ntsc,bool md2)
{
    Atari8MptPcm audio=source->audio;unsigned scanlines=ntsc?262u:312u;
    uint16_t play=(uint16_t)(source->resident.address+3u);
    if(!md2){
        Atari8MptMd1Player player;Atari8MptMd1Run run;Atari8MptMd1RunFrame frame,guard;
        CHECK(atari8_mpt_startup_md1_run(&player,&run,source,boot,bank,scanlines)==ATARI8_MPT_OK&&run.stop_before_outer_rts);
        run.music_stopped=true;run.sampler.mode=run.sampler.active=run.sampler.write_offset=0;
        run.sampler.pc=(uint16_t)(run.sampler.init_address+0x13au);
        player.sequence.playing=false;player.sequence.end_reason=ATARI8_MPT_ENDED_STOP;
        Atari8MptMd1Run saved=run;Atari8MptMd1Player held=player;Atari8MptPcm old=audio;
        memset(&frame,0xa5,sizeof frame);guard=frame;
        Atari8MptMd1PlaySchedule profile={{0,0,play,0,0,true},{bank,0x20e0},0};
        audio.end_cycle++;
        CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&run,&saved,sizeof run)&&!memcmp(&player,&held,sizeof held)&&!memcmp(&frame,&guard,sizeof frame));audio=old;
        run.sampler.flags|=8;
        CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_BAD_FORMAT);run=saved;
        for(unsigned n=0;n<2;++n){
            CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_EOF);
            CHECK(!memcmp(&run,&saved,sizeof run)&&!memcmp(&player,&held,sizeof held)&&!memcmp(&audio,&old,sizeof old)&&!memcmp(&frame,&guard,sizeof frame));
        }
        run.stop_before_outer_rts=false;
        CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_OK&&run.sampler.returned&&audio.end_cycle>old.cycle);
    }else{
        Atari8MptMd2Player player;Atari8MptMd2Run run;Atari8MptMd2RunFrame frame,guard;
        CHECK(atari8_mpt_startup_md2_run(&player,&run,source,boot,bank,scanlines,ntsc)==ATARI8_MPT_OK&&run.stop_before_outer_rts);
        run.music_stopped=true;run.sampler.mode=0;run.sampler.in_melody=false;
        run.sampler.pc=(uint16_t)(run.sampler.pair_address+71u);
        player.control.sequence.playing=false;player.control.sequence.end_reason=ATARI8_MPT_ENDED_STOP;
        Atari8MptMd2Run saved=run;Atari8MptMd2Player held=player;Atari8MptPcm old=audio;
        memset(&frame,0xa5,sizeof frame);guard=frame;
        Atari8MptMd2PlaySchedule profile={{0,0,play,0,0,true},{bank,0x20e0,0,0}};
        audio.end_cycle++;
        CHECK(atari8_mpt_md2_run_next(&run,&player,&audio,NULL,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&run,&saved,sizeof run)&&!memcmp(&player,&held,sizeof held)&&!memcmp(&frame,&guard,sizeof frame));audio=old;
        run.sampler.flags|=8;
        CHECK(atari8_mpt_md2_run_next(&run,&player,&audio,NULL,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_BAD_FORMAT);run=saved;
        for(unsigned n=0;n<2;++n){
            CHECK(atari8_mpt_md2_run_next(&run,&player,&audio,NULL,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_EOF);
            CHECK(!memcmp(&run,&saved,sizeof run)&&!memcmp(&player,&held,sizeof held)&&!memcmp(&audio,&old,sizeof old)&&!memcmp(&frame,&guard,sizeof frame));
        }
        run.stop_before_outer_rts=false;
        CHECK(atari8_mpt_md2_run_next(&run,&player,&audio,NULL,NULL,&profile,NULL,NULL,&frame)==ATARI8_MPT_OK&&run.sampler.returned&&audio.end_cycle>old.cycle);
    }
}
static void framed_prefix(void)
{
    uint8_t music[4096],cold[ATARI8_MPT_RESIDENT_SIZE];size_t size=mpt_startup_music(music);
    mpt_md1_fixture_resident(cold,0x503);Atari8Mpt module;
    for(unsigned profile=0;profile<3;++profile)for(unsigned ntsc=0;ntsc<2;++ntsc){
        CHECK(atari8_mpt_parse(music,size,profile==2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        Atari8MptStartupConfig c={&module,cold,sizeof cold,100,44100,0x500,0x20e0,0,
            profile==1?ATARI8_MPT_D15:ATARI8_MPT_D8,ATARI8_MPT_END_TRACK0,ntsc!=0,true,false};
        Atari8MptStartup out;
        CHECK(atari8_mpt_startup_prefix_open(&out,&c)==ATARI8_MPT_OK);
        CHECK(out.audio.cycle==3u*(ntsc?262u:312u)*114u&&out.first_service==out.audio.cycle+9u);
        CHECK(!out.audio.position&&!out.audio.end_position&&!out.audio.pcm.phase&&!out.audio.count);
        CHECK(out.pending.pc==0x500&&out.pending.a==(profile==2?6:5)&&out.pending.x==(profile==1)&&out.pending.y==2&&out.pending.flags==0x20);
        CHECK(!out.mode0.sequence.calls&&out.mode0.sequence.end_policy==ATARI8_MPT_END_TRACK0&&out.stack.sp==0xff);
        CHECK(out.stack.bytes[0xfc]==0x42&&out.stack.bytes[0xfd]==0x0c&&out.stack.bytes[0xfe]==0xff&&out.stack.bytes[0xff]==0xd1);
        CHECK(out.zero_page.bytes[0xfe]==0xe0&&out.zero_page.bytes[0xff]==0x20&&!out.resident.bytes[0x91b]);
        Atari8MptStartup saved=out;c.cold_size--;
        CHECK(atari8_mpt_startup_prefix_open(&out,&c)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&out,&saved,sizeof out));
        c.cold_size++;Atari8Mpt collision=module;collision.load_address=0x500;collision.end_address=0x600;c.module=&collision;
        CHECK(atari8_mpt_startup_prefix_open(&out,&c)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&out,&saved,sizeof out));
        Atari8MptStartup broken=out;broken.resident.bytes[0x91b]=1;Atari8MptStartup poisoned=broken;
        Atari8MptStartupFrame boot,guard;memset(&boot,0xa5,sizeof boot);guard=boot;
        CHECK(atari8_mpt_startup_first_queue(&broken,NULL,&boot)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&broken,&poisoned,sizeof broken)&&!memcmp(&boot,&guard,sizeof boot));
        CHECK(atari8_mpt_startup_first_queue(&out,NULL,&boot)==ATARI8_MPT_OK);
        CHECK(out.mode0.sequence.calls==1&&out.audio.position==0&&out.audio.cycle==saved.audio.cycle&&out.audio.end_cycle==boot.sampler.end_cycle);
        CHECK(out.resident.bytes[0x236]==2&&!boot.music_stopped);
        Atari8MptStartup queued=out;guard=boot;
        CHECK(atari8_mpt_startup_first_queue(&out,NULL,&boot)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&out,&queued,sizeof out)&&!memcmp(&boot,&guard,sizeof boot));
        uint8_t bytes[8224];size_t bank_size=mpt_md1_fixture_bank(bytes,2);Atari8MptBank bank;
        CHECK(atari8_mpt_bank_parse(bytes,bank_size,c.bank_variant,&bank)==ATARI8_MPT_OK);
        uint64_t ready;
        if(profile!=2){
            Atari8MptMd1Player player;Atari8MptMd1Exec exec;
            CHECK(atari8_mpt_startup_md1_sampler(&player,&exec,&out,&boot,&bank)==ATARI8_MPT_OK);
            CHECK(!(exec.flags&4u)&&exec.y==5&&exec.x==(profile==1)&&exec.pc==boot.sampler.next_address);
            ready=exec.cycle;Atari8MptMd1Player held=player;Atari8MptMd1Exec old=exec;Atari8MptStartupFrame bad=boot;bad.sampler_context.flags|=8;
            CHECK(atari8_mpt_startup_md1_sampler(&player,&exec,&out,&bad,&bank)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&player,&held,sizeof held)&&!memcmp(&exec,&old,sizeof old));
        }else{
            Atari8MptMd2Player player;Atari8MptMd2Exec exec;
            CHECK(atari8_mpt_startup_md2_sampler(&player,&exec,&out,&boot,&bank,ntsc!=0)==ATARI8_MPT_OK);
            CHECK(!(exec.flags&4u)&&exec.y==0&&exec.a==0xad&&exec.pc==boot.sampler.next_address);
            ready=exec.cycle;Atari8MptMd2Player held=player;Atari8MptMd2Exec old=exec;
            CHECK(atari8_mpt_startup_md2_sampler(&player,&exec,&out,&boot,&bank,ntsc==0)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&player,&held,sizeof held)&&!memcmp(&exec,&old,sizeof old));
        }
        uint64_t deadline=0;unsigned scanlines=ntsc?262u:312u;
        CHECK(atari8_mpt_startup_next_play(&out,scanlines,&deadline)==ATARI8_MPT_OK);
        CHECK(deadline==4u*scanlines*114u&&deadline!=out.first_service+scanlines*114u);
        if(profile!=2){
            Atari8MptMd1Player player;Atari8MptMd1Run run;
            CHECK(atari8_mpt_startup_md1_run(&player,&run,&out,&boot,&bank,scanlines)==ATARI8_MPT_OK);
            CHECK(run.next_play==deadline&&run.period==scanlines*114u&&!(run.sampler.flags&4u));
            Atari8MptMd1Player held=player;Atari8MptMd1Run prior=run;
            CHECK(atari8_mpt_startup_md1_run(&player,&run,&out,&boot,&bank,1)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&held,&player,sizeof held)&&!memcmp(&prior,&run,sizeof prior));
            for(unsigned flags=0;flags<256;++flags)if((flags&0x38u)==0x20u){
                Atari8MptMd1Exec entry=prior.sampler;entry.flags=(uint8_t)flags;
                entry.wsync_start[0]=entry.cycle;entry.wsync_end[0]=entry.cycle+80;
                entry.wsync_start[1]=entry.cycle+100;entry.wsync_end[1]=entry.cycle+194;
                entry.a=0x9b;entry.x=0xf3;entry.y=0x75;
                CHECK(atari8_mpt_md1_run_open_entry(&run,&entry,deadline,scanlines)==ATARI8_MPT_OK);
                CHECK(!memcmp(&run.sampler,&entry,sizeof entry));
                Atari8MptMd1Run saved_run=run;entry.flags|=8;
                CHECK(atari8_mpt_md1_run_open_entry(&run,&entry,deadline,scanlines)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&run,&saved_run,sizeof run));
            }
        }else{
            Atari8MptMd2Player player;Atari8MptMd2Run run;
            CHECK(atari8_mpt_startup_md2_run(&player,&run,&out,&boot,&bank,scanlines,ntsc!=0)==ATARI8_MPT_OK);
            CHECK(run.next_play==deadline&&run.period==scanlines*114u&&!(run.sampler.flags&4u));
            Atari8MptMd2Player held=player;Atari8MptMd2Run prior=run;
            CHECK(atari8_mpt_startup_md2_run(&player,&run,&out,&boot,&bank,1,ntsc!=0)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&held,&player,sizeof held)&&!memcmp(&prior,&run,sizeof prior));
        }
        Atari8MptStartup far=out;far.first_service=UINT64_MAX;uint64_t untouched=deadline;
        CHECK(atari8_mpt_startup_next_play(&far,scanlines,&untouched)==ATARI8_MPT_LIMIT&&untouched==deadline);
        CHECK(atari8_mpt_startup_next_play(&out,0,&untouched)==ATARI8_MPT_BAD_FORMAT&&untouched==deadline);
        int16_t one[1][2];size_t n;Atari8MptResult r;uint64_t total=0;
        do{r=atari8_mpt_pcm_read(&out.audio,one,1,&n);total+=n;}while(r==ATARI8_MPT_OK);
        CHECK(r==ATARI8_MPT_EOF&&out.audio.cycle==ready&&out.audio.position==total&&total>0);
        stop_policy(&out,&boot,&bank,ntsc!=0,profile==2);
    }
    Atari8MptPcm audio;CHECK(atari8_mpt_pcm_open(&audio,8000,false,true,false)==ATARI8_MPT_OK);
    Atari8MptPcm saved=audio;Atari8MptFramedInitFrame frame,guard;memset(&frame,0xa5,sizeof frame);guard=frame;
    CHECK(atari8_mpt_framed_init_queue(&audio,0,0x4000,0x500,1,false,&frame)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&audio,&saved,sizeof audio)&&!memcmp(&frame,&guard,sizeof frame));
    CHECK(atari8_mpt_framed_init_queue(&audio,5,0x4000,0x500,0,false,&frame)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&audio,&saved,sizeof audio)&&!memcmp(&frame,&guard,sizeof frame));
    uint64_t limit=UINT64_MAX-UINT64_MAX/(312u*114u)*(312u*114u);
    CHECK(atari8_mpt_framed_init_queue(&audio,0,0x4000,0x500,UINT64_MAX-limit,false,&frame)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&audio,&saved,sizeof audio)&&!memcmp(&frame,&guard,sizeof frame));
    puts("PASS: framed MD1/MD2 prefix: PAL/NTSC, three hardware frames, fresh PCM origin, pending Y=2/registers, owned known memories and atomic failures");
}
int main(void)
{
    zero_page_storage();stack_startup();framed_prefix();
    uint8_t music[4096],bytes[8224],dac[256],low[256]={0},high[256]={0};
    size_t size=mpt_startup_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    for(unsigned i=0;i<256;++i)dac[i]=(uint8_t)(i^0xa5u);
    Atari8MptMd2Tables tables={low,high,dac,256,256};
    Atari8MptBassTable bass={low,high,256};const uint8_t random[4]={1,2,3,4};
    const unsigned prefixes[]={0,1,3,5,7};unsigned cases=0;
    for(unsigned variant=ATARI8_MPT_MD1;variant<=ATARI8_MPT_MD2;++variant)
    for(unsigned p=0;p<sizeof prefixes/sizeof prefixes[0];++p){
        Atari8Mpt module;Atari8MptBank bank;Atari8MptEngine source;
        Atari8MptControlClock clock={0};
        CHECK(atari8_mpt_parse(music,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_engine_open_mode0(&source,&module,0,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&source.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];mpt_md1_fixture_resident(cold,0x503);
        cold[0x8a1]=0x45;cold[0x8a2]=0x0a;
        Atari8MptZeroPage zero_page;
        CHECK(atari8_mpt_zero_page_open_mode0(&zero_page,NULL,0x20e0)==ATARI8_MPT_OK);
        Atari8MptResident resident;
        CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&source.sequence)==ATARI8_MPT_OK);
        CHECK(!resident.bytes[0x91b]&&!resident.bytes[0x919]&&resident.bytes[0x6e3]==0x40&&resident.bytes[0x6e4]==0x0c);
        CHECK(!memcmp(resident.bytes+0x799,cold+0x799,3));
        for(unsigned n=0;n<prefixes[p];++n){
            Atari8MptSequence seq=source.sequence;Atari8MptControlTime time;Atari8MptEngineFrame frame;
            CHECK(atari8_mpt_mode0_control_clock_step(&seq,&clock,0x503,&time)==ATARI8_MPT_OK);
            Atari8MptEngine entry=source;
            CHECK(atari8_mpt_engine_step(&source,random,&bass,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_resident_mode0_play(&resident,&entry,&source,&frame,&clock)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_zero_page_mode0_play(&zero_page,&source,&frame)==ATARI8_MPT_OK);
            CHECK(!memcmp(&source.sequence,&seq,sizeof seq));
        }
        CHECK(clock.sample_owner==(prefixes[p]>=3?255:0));
        CHECK(clock.volume_level==(prefixes[p]==3?7:prefixes[p]>=5?15:0));
        Atari8MptEngine saved=source;Atari8MptControlClock bad=clock;bad.volume_level=16;
        Atari8MptZeroPage zp_saved=zero_page;Atari8MptEngineFrame invalid={0};
        invalid.control.channels[0].instrument=32; /* Late failure after channels 3..1. */
        CHECK(atari8_mpt_zero_page_mode0_play(&zero_page,&source,&invalid)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&zero_page,&zp_saved,sizeof zero_page));
        if(variant==ATARI8_MPT_MD1){
            CHECK(atari8_mpt_zero_page_mode0_sampler_init(&zero_page,5,0xd11)==ATARI8_MPT_OK);
            CHECK(!memcmp(&zero_page,&zp_saved,sizeof zero_page));
        }else{
            CHECK(atari8_mpt_zero_page_mode0_sampler_init(&zero_page,6,0xd11)==ATARI8_MPT_OK);
            CHECK(zero_page.bytes[0xfa]==0x11&&zero_page.bytes[0xfb]==0x0d);
            CHECK(zero_page.bytes[0xf9]==zp_saved.bytes[0xf9]&&zero_page.bytes[0xfc]==zp_saved.bytes[0xfc]);
        }
        if(variant==ATARI8_MPT_MD1){
            Atari8MptMd1Player out,guard;memset(&out,0xa5,sizeof out);guard=out;
            CHECK(atari8_mpt_md1_player_from_mode0(&out,&source,&bad,&bank)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&out,&guard,sizeof out));
            CHECK(atari8_mpt_md1_player_from_mode0(&out,&source,&clock,&bank)==ATARI8_MPT_OK);
            CHECK(!memcmp(&out.sequence,&source.sequence,sizeof out.sequence));
            CHECK(!memcmp(&out.instrument,&source.instrument,sizeof out.instrument));
            CHECK(!out.sampler.active&&out.sampler.channel==clock.sample_owner);
            for(unsigned ch=0;ch<4;++ch)CHECK(out.instrument_live[ch]==(prefixes[p]>=3));
        }else{
            Atari8MptMd2Player out,guard;memset(&out,0xa5,sizeof out);guard=out;
            Atari8MptWrite write={0x1234,0x55};
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&clock,&bank,0xd0f,NULL,&write)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&out,&guard,sizeof out)&&write.address==0x1234&&write.value==0x55);
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&bad,&bank,0xd0f,&tables,&write)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&out,&guard,sizeof out));
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&clock,&bank,0xd0f,&tables,&write)==ATARI8_MPT_OK);
            CHECK(!memcmp(&out.control.sequence,&source.sequence,sizeof out.control.sequence));
            CHECK(!memcmp(&out.instrument,&source.instrument,sizeof out.instrument));
            CHECK(out.control.volume_level==clock.volume_level&&out.control.volume_ready);
            CHECK(!memcmp(out.control.volume,dac+16u*clock.volume_level,16));
            CHECK(write.address==0xd207&&write.value==0x18&&out.control.sampler.melody.address==0xd0f);
            CHECK(!out.control.sampler.melody.step&&!out.control.sampler.drum.enabled);
            if(prefixes[p]==3){
                Atari8MptMd2PlayerFrame frame;
                CHECK(atari8_mpt_md2_player_step(&out,&tables,random,&bass,&frame)==ATARI8_MPT_OK);
                CHECK((frame.registers.audctl&0x60u)==0x60u);
                for(unsigned ch=2;ch<4;++ch)CHECK(!memcmp(&out.instrument.envelopes[ch],&source.instrument.envelopes[ch],sizeof out.instrument.envelopes[ch]));
                Atari8MptInstrument held=out.instrument;
                Atari8MptSequenceFrame stop={0};stop.stopped=true;Atari8MptInstrumentFrame cleared;
                CHECK(atari8_mpt_instrument_tick_md2(&out.instrument,&stop,NULL,NULL,&cleared)==ATARI8_MPT_OK);
                for(unsigned ch=0;ch<4;++ch)CHECK(!out.instrument.envelopes[ch].volume&&out.instrument.envelopes[ch].audctl==held.envelopes[ch].audctl&&!out.instrument.channels[ch].frequency);
            }
        }
        CHECK(!memcmp(&source,&saved,sizeof source));
        Atari8MptResident guard=resident;
        CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,3,0)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&resident,&guard,sizeof resident));
        for(unsigned x=0;x<256;++x){
            resident=guard;
            CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,variant==ATARI8_MPT_MD1?5:6,(uint8_t)x)==ATARI8_MPT_OK);
            CHECK(resident.bytes[0x232]==x&&resident.bytes[0x236]==0);
            CHECK(resident.bytes[0x91b]==(variant==ATARI8_MPT_MD1?1:2));
            CHECK(resident.bytes[0x919]==(variant==ATARI8_MPT_MD1?clock.sample_owner:2));
            CHECK(resident.bytes[0x8a1]==guard.bytes[0x8a1]&&resident.bytes[0x8a2]==guard.bytes[0x8a2]);
            CHECK(resident.bytes[0x100]==cold[0x100]);
            if(variant==ATARI8_MPT_MD1){
                const uint8_t nop[]={0xea,0xea,0xea},wsync[]={0x8d,0x0a,0xd4};
                CHECK(!memcmp(resident.bytes+0x799,(x&1u)?nop:wsync,3));
                CHECK(!memcmp(resident.bytes+0x7a6,(x&1u)?nop:wsync,3));
            }else CHECK(resident.bytes[0x838]==0xad&&resident.bytes[0x861]==0xad&&!resident.bytes[0x879]&&!resident.bytes[0x87f]);
            Atari8MptResident before=resident;
            CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,5,0)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&resident,&before,sizeof resident));
        }
        if(prefixes[p]){
            CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&source.sequence)==ATARI8_MPT_BAD_FORMAT);
        }
        Atari8MptEngine fresh;
        CHECK(atari8_mpt_engine_open_mode0(&fresh,&module,1,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&fresh.sequence)==ATARI8_MPT_OK);
        CHECK(resident.bytes[0x232]==1&&resident.bytes[0x916]==2);
        ++cases;
    }
    printf("PASS: mode-0 to MD1/MD2 handoff: %u histories, owner/live pointers, VOLSMP, held AUDCTL, STOP, policy/limit retention, source immutability and atomic errors; mode-0 resident/INIT patches for all 256 X values\n",cases);
    return 0;
}
