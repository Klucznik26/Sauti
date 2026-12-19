#include "atari8_mpt_md1_stream.h"
#include "atari8_mpt_init.h"
#include "atari8_mpt_md1_stack.h"
#include "atari8_mpt_md1_resident.h"
#include "atari8_mpt_startup_run.h"
#include <stdlib.h>
#include <string.h>
typedef struct {
    Atari8MptMd1Run run;
    Atari8MptMd1Player player;
    Atari8MptPcm audio;
    Atari8MptMd1ZeroPage zero_page;
    Atari8MptMd1Stack stack;
    Atari8MptMd1Resident resident;
    uint64_t position;
    Atari8MptResult status;
    bool eof,bootstrap_stopped;
} Playback;
struct Atari8MptMd1Stream {
    Atari8MptMd1Allocator allocator;
    Atari8MptMd1StreamConfig config;
    Atari8MptLoadPlan plan;
    Atari8Mpt module;
    Atari8MptBank bank;
    uint8_t *module_image,*bank_image,low[256],high[256],initial_low_ram[0xec];
    uint8_t cold[ATARI8_MPT_MD1_RESIDENT_SIZE];
    Playback playback;
};
static void *allocate(void *context,size_t size){(void)context;return malloc(size);}
static void release(void *context,void *p){(void)context;free(p);}
void atari8_mpt_md1_stream_close(Atari8MptMd1Stream *s)
{
    if(!s)return;
    Atari8MptMd1Allocator a=s->allocator;
    if(s->module_image)a.free(a.context,s->module_image);
    if(s->bank_image)a.free(a.context,s->bank_image);
    a.free(a.context,s);
}
static Atari8MptResult initialize(const Atari8MptMd1Stream *s,Playback *out)
{
    Playback next={0};const Atari8MptMd1StreamConfig *c=&s->config;
    if(c->framed_startup){
        Atari8MptStartupConfig config={&s->module,s->cold,sizeof s->cold,c->call_limit,
            c->rate,(uint16_t)(c->play_address-3u),s->plan.bank_address,c->start_position,
            s->bank.variant,c->end_policy,c->ntsc,c->dc_block,c->nonlinear};
        Atari8MptStartup startup;Atari8MptStartupFrame first;
        Atari8MptResult r=atari8_mpt_startup_prefix_open(&startup,&config);
        if(r!=ATARI8_MPT_OK)return r;
        memcpy(startup.zero_page.bytes,s->initial_low_ram,0xecu);
        Atari8MptBassTable bass={s->cold+0x4c6u,s->cold+0x505u,256};
        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);
        if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_startup_md1_run(&next.player,&next.run,&startup,&first,&s->bank,c->scanlines);
        if(r!=ATARI8_MPT_OK)return r;
        next.audio=startup.audio;next.resident=startup.resident;
        next.zero_page=startup.zero_page;next.stack=startup.stack;
        next.bootstrap_stopped=first.music_stopped;
        *out=next;return ATARI8_MPT_OK;
    }
    Atari8MptResult r=atari8_mpt_md1_player_open(&next.player,&s->module,&s->bank,c->start_position,c->call_limit);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&next.player.sequence,c->end_policy);
    if(r!=ATARI8_MPT_OK)return r;
    if(c->resident){r=atari8_mpt_md1_resident_open(&next.resident,s->cold,sizeof s->cold,
        c->play_address,&next.player);if(r!=ATARI8_MPT_OK)return r;}
    r=atari8_mpt_pcm_open(&next.audio,c->rate,c->ntsc,c->dc_block,c->nonlinear);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_md1_stack_open(&next.stack,NULL,0xfd);if(r!=ATARI8_MPT_OK)return r;
    const unsigned commands[]={0,3,2,5};
    for(unsigned i=0;i<4;++i){
        unsigned cmd=commands[i];
        if(cmd==3||cmd==5){
            Atari8MptSamplerInitFrame frame;
            uint8_t x=cmd==3?(uint8_t)(s->plan.bank_address>>8):(s->bank.variant==ATARI8_MPT_D15);
            r=atari8_mpt_sampler_init_queue(&next.audio,cmd,x,c->init_address,next.audio.cycle,c->refresh,&frame);
        }else{
            Atari8MptInitFrame frame;
            r=(c->refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(
                &next.audio,cmd,s->module.load_address,c->init_address,next.audio.cycle,&frame);
        }
        if(r!=ATARI8_MPT_OK)return r;
        int16_t scratch[256][2];size_t n;
        do{r=atari8_mpt_pcm_read(&next.audio,scratch,256,&n);}while(r==ATARI8_MPT_OK);
        if(r!=ATARI8_MPT_EOF)return r;
        r=cmd==5?atari8_mpt_md1_stack_sampler(&next.stack,c->init_address,0xffff):
            atari8_mpt_md1_stack_init_call(&next.stack,cmd,c->init_address,0xffff);
        if(r!=ATARI8_MPT_OK)return r;
    }
    if(c->first_play_delay>UINT64_MAX-next.audio.cycle)return ATARI8_MPT_LIMIT;
    r=atari8_mpt_md1_run_open(&next.run,&s->bank,c->init_address,next.audio.cycle,
        next.audio.cycle+c->first_play_delay,c->scanlines,c->refresh);
    if(r!=ATARI8_MPT_OK)return r;
    next.run.sampler.flags|=atari8_mpt_init_overflow(s->module.load_address);
    r=atari8_mpt_md1_zero_page_open(&next.zero_page,s->initial_low_ram,s->plan.bank_address);
    if(r!=ATARI8_MPT_OK)return r;
    *out=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stream_open(Atari8MptMd1Stream **out,
    const Atari8Mpt *module,const Atari8MptBank *bank,
    const Atari8MptMd1StreamConfig *config,const Atari8MptMd1Allocator *allocator)
{
    if(!out||!module||!config||!config->bass.low||!config->bass.high||
       !config->bass.count||config->bass.count>256u||!config->scanlines||config->scanlines>65535u||
       (allocator&&(!allocator->alloc||!allocator->free))||
       (config->resident?config->resident_size!=ATARI8_MPT_MD1_RESIDENT_SIZE:config->resident_size!=0))return ATARI8_MPT_BAD_FORMAT;
    if(module->variant!=ATARI8_MPT_MD1)return ATARI8_MPT_UNSUPPORTED;
    if(config->play_address<0x203u||
       (config->framed_startup?config->wrapper_address!=0xd200u:
        (config->wrapper_address<0x200u||(uint32_t)config->wrapper_address+15u>config->play_address-3u))||
       (uint32_t)config->play_address+0x6cau!=config->init_address||
       (uint32_t)config->init_address+0x13cu>0xf00u||
       (uint32_t)config->bass_low_address+256u>0xf00u||
       (uint32_t)config->bass_high_address+256u>0xf00u)return ATARI8_MPT_UNSUPPORTED;
    if(config->framed_startup&&(!config->resident||!config->refresh||
       config->first_play_delay||config->guest_read))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptLoadPlan plan;Atari8MptResult r=atari8_mpt_load_plan(module,bank,&plan);
    if(r!=ATARI8_MPT_OK)return r;
    if(config->resident){
        uint32_t first=config->play_address-3u,last=first+ATARI8_MPT_MD1_RESIDENT_SIZE;
        if(last>0xd000u||(first<=plan.module_end&&plan.module_address<last)||
           (first<(uint32_t)plan.bank_address+plan.bank_file_size&&plan.bank_address<last)||
           config->bass.count!=256u||config->bass_low_address!=(uint32_t)config->play_address+0x4c3u||
           config->bass_high_address!=(uint32_t)config->play_address+0x502u||
           memcmp(config->bass.low,config->resident+0x4c6,256)||memcmp(config->bass.high,config->resident+0x505,256))
            return ATARI8_MPT_UNSUPPORTED;
    }
    Atari8MptMd1Allocator a={NULL,allocate,release};if(allocator)a=*allocator;
    Atari8MptMd1Stream *s=a.alloc(a.context,sizeof *s);if(!s)return ATARI8_MPT_LIMIT;
    memset(s,0,sizeof *s);s->allocator=a;s->plan=plan;s->config=*config;
    if(config->resident){memcpy(s->cold,config->resident,sizeof s->cold);s->config.resident=s->cold;}
    if(config->initial_low_ram)memcpy(s->initial_low_ram,config->initial_low_ram,0xecu);
    s->config.initial_low_ram=s->initial_low_ram;
    memcpy(s->low,config->bass.low,config->bass.count);memcpy(s->high,config->bass.high,config->bass.count);
    s->config.bass.low=s->low;s->config.bass.high=s->high;
    s->module_image=a.alloc(a.context,plan.module_file_size);
    if(!s->module_image){r=ATARI8_MPT_LIMIT;goto fail;}
    s->bank_image=a.alloc(a.context,plan.bank_file_size);
    if(!s->bank_image){r=ATARI8_MPT_LIMIT;goto fail;}
    size_t size;
    r=atari8_mpt_module_image(module,plan.module_address,s->module_image,plan.module_file_size,&size);
    if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_parse(s->module_image,size,ATARI8_MPT_MD1,&s->module);if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_bank_image(bank,plan.bank_page,s->bank_image,plan.bank_file_size,&size);if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_bank_parse(s->bank_image,size,bank->variant,&s->bank);if(r!=ATARI8_MPT_OK)goto fail;
    r=initialize(s,&s->playback);if(r!=ATARI8_MPT_OK)goto fail;
    *out=s;return ATARI8_MPT_OK;
fail:
    atari8_mpt_md1_stream_close(s);return r;
}
typedef struct {const Atari8MptMd1Stream *stream;const Playback *playback;} Guest;
static bool read_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{
    const Guest *g=context;const Atari8MptMd1StreamConfig *c=&g->stream->config;
    if(c->guest_read)return c->guest_read(c->guest_context,address,cycle,out);
    if(atari8_mpt_md1_zero_page_read(&g->playback->zero_page,
        &g->playback->run.sampler,address,out))return true;
    if(atari8_mpt_md1_stack_read(&g->playback->stack,address,out))return true;
    if(c->resident&&atari8_mpt_md1_resident_read(&g->playback->resident,
        &g->playback->run.sampler,address,out))return true;
    if(c->framed_startup&&(address&0xff00u)==0xd200u){
        if(cycle<g->playback->audio.cycle||cycle==UINT64_MAX)return false;
        Atari8Core core=g->playback->audio.core;uint64_t left=cycle+1u-g->playback->audio.cycle;
        while(left){uint32_t n=left>UINT32_MAX?UINT32_MAX:(uint32_t)left;atari8_core_step(&core,n);left-=n;}
        return atari8_core_read(&core,address,out);
    }
    if(!c->framed_startup&&atari8_mpt_wrapper_read(c->play_address,c->wrapper_address,address,out))return true;
    if(atari8_mpt_image_read(&g->stream->plan,g->stream->module_image,
        g->stream->bank_image,address,out))return true;
    /* ASAP clears RAM before loading. This framed profile declares the
     * untouched RAM explicitly; loaded images/projections above take priority.
     * Device space is never included in this backing store. */
    if(c->framed_startup&&address>=0x200u&&address<0xd000u){*out=0;return true;}
    return false;
}
static Atari8MptResult read_frames(const Atari8MptMd1Stream *s,Playback *p,
    int16_t (*out)[2],size_t capacity,size_t *produced)
{
    *produced=0;if(!capacity)return ATARI8_MPT_OK;
    if(p->status!=ATARI8_MPT_OK)return p->status;
    const Atari8MptMd1StreamConfig *c=&s->config;
    Atari8MptMd1PlaySchedule profile={{0,0,c->play_address,c->bass_low_address,
        c->bass_high_address,c->refresh},{&s->bank,s->plan.bank_address},0};
    while(!p->eof){
        size_t n;Atari8MptResult r=atari8_mpt_pcm_read(&p->audio,out+*produced,capacity-*produced,&n);
        *produced+=n;p->position+=n;
        if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF){p->status=r;return r;}
        if(*produced==capacity)return ATARI8_MPT_OK;
        if(r==ATARI8_MPT_EOF){
            if(p->bootstrap_stopped){p->eof=true;break;}
            Atari8MptMd1RunFrame frame;
            Playback next=*p;Guest guest={s,&next};
            r=atari8_mpt_md1_run_next(&next.run,&next.player,&next.audio,&c->bass,&profile,
                read_guest,&guest,&frame);
            if(r==ATARI8_MPT_OK){
                if(frame.is_music){
                    r=atari8_mpt_md1_zero_page_play(&next.zero_page,&next.player,&frame.music.frame);
                    if(r==ATARI8_MPT_OK&&c->resident)r=atari8_mpt_md1_resident_play(&next.resident,
                        &p->player,&next.player,&frame.music.frame);
                    if(r==ATARI8_MPT_OK)r=atari8_mpt_md1_stack_play(&next.stack,&p->run.sampler,
                        &p->player,&frame.music.frame,c->play_address,c->wrapper_address);
                }else r=atari8_mpt_md1_stack_step(&next.stack,&p->run.sampler,&frame.instruction);
            }
            if(r==ATARI8_MPT_EOF){next.eof=true;*p=next;break;}
            if(r!=ATARI8_MPT_OK){p->status=r;return r;}
            *p=next;
        }
    }
    return ATARI8_MPT_EOF;
}
Atari8MptResult atari8_mpt_md1_stream_read(Atari8MptMd1Stream *s,
    int16_t (*out)[2],size_t capacity,size_t *produced)
{
    if(produced)*produced=0;
    if(!s||!produced||(capacity&&!out)||capacity>SIZE_MAX/sizeof(*out))return ATARI8_MPT_BAD_FORMAT;
    return read_frames(s,&s->playback,out,capacity,produced);
}
uint64_t atari8_mpt_md1_stream_tell(const Atari8MptMd1Stream *s){return s?s->playback.position:0;}
Atari8MptResult atari8_mpt_md1_stream_reset(Atari8MptMd1Stream *s)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Playback next;Atari8MptResult r=initialize(s,&next);if(r==ATARI8_MPT_OK)s->playback=next;return r;
}
Atari8MptResult atari8_mpt_md1_stream_seek(Atari8MptMd1Stream *s,uint64_t frame)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Playback next;Atari8MptResult r=initialize(s,&next);if(r!=ATARI8_MPT_OK)return r;
    int16_t scratch[512][2];
    while(next.position<frame){
        uint64_t left=frame-next.position;size_t n;
        r=read_frames(s,&next,scratch,left>512u?512u:(size_t)left,&n);
        if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF)return r;
        if(r==ATARI8_MPT_EOF&&next.position<frame)return ATARI8_MPT_OUT_OF_RANGE;
    }
    s->playback=next;return ATARI8_MPT_OK;
}
