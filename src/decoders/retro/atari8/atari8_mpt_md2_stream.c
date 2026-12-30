#include "atari8_mpt_md2_stream.h"
#include "atari8_mpt_md2_stack.h"
#include "atari8_mpt_md2_memory.h"
#include "atari8_mpt_md2_pcm.h"
#include "atari8_mpt_startup_run.h"
#include <stdlib.h>
#include <string.h>
typedef struct {
    Atari8MptMd2Run run;
    Atari8MptMd2Player player;
    Atari8MptPcm audio;
    Atari8MptMd2ZeroPage zero_page;
    Atari8MptMd2Stack stack;
    Atari8MptMd2Resident resident;
    uint64_t position;
    Atari8MptResult status;
    bool eof,bootstrap_stopped;
} Playback;
struct Atari8MptMd2Stream {
    Atari8MptMd2Allocator allocator;
    Atari8MptMd2StreamConfig config;
    Atari8MptLoadPlan plan;
    Atari8Mpt module;
    Atari8MptBank bank;
    uint8_t *module_image,*bank_image,cold[ATARI8_MPT_MD2_RESIDENT_SIZE],low_ram[0xec];
    Playback playback;
};
static void *allocate(void *context,size_t size){(void)context;return malloc(size);}
static void release(void *context,void *pointer){(void)context;free(pointer);}
static uint16_t address(const Atari8MptMd2Stream *s,unsigned original)
{return (uint16_t)(s->config.play_address+original-0x503u);}
static Atari8MptMd2Tables tables(const Atari8MptMd2Stream *s,const Playback *p)
{
    Atari8MptMd2Tables t={p->resident.bytes+0x645,p->resident.bytes+0x681,s->cold+0x545,256,256};return t;
}
void atari8_mpt_md2_stream_close(Atari8MptMd2Stream *s)
{
    if(!s)return;
    Atari8MptMd2Allocator a=s->allocator;
    if(s->module_image)a.free(a.context,s->module_image);
    if(s->bank_image)a.free(a.context,s->bank_image);
    a.free(a.context,s);
}
static Atari8MptResult drain(Atari8MptPcm *audio)
{
    int16_t scratch[256][2];size_t n;Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,scratch,256,&n);}while(r==ATARI8_MPT_OK);
    return r==ATARI8_MPT_EOF?ATARI8_MPT_OK:r;
}
static Atari8MptResult initialize(const Atari8MptMd2Stream *s,Playback *out)
{
    const Atari8MptMd2StreamConfig *c=&s->config;Playback next={0};
    if(c->framed_startup){
        Atari8MptStartupConfig config={&s->module,s->cold,sizeof s->cold,c->call_limit,
            c->rate,(uint16_t)(c->play_address-3u),s->plan.bank_address,c->start_position,
            s->bank.variant,c->end_policy,c->ntsc,c->dc_block,c->nonlinear};
        Atari8MptStartup startup;Atari8MptStartupFrame first;
        Atari8MptResult r=atari8_mpt_startup_prefix_open(&startup,&config);
        if(r!=ATARI8_MPT_OK)return r;
        memcpy(startup.zero_page.bytes,s->low_ram,0xecu);
        Atari8MptBassTable bass={s->cold+0x4c6u,s->cold+0x505u,256};
        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);
        if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_startup_md2_run(&next.player,&next.run,&startup,&first,&s->bank,c->scanlines,c->ntsc);
        if(r!=ATARI8_MPT_OK)return r;
        next.audio=startup.audio;next.resident=startup.resident;
        next.zero_page=startup.zero_page;next.stack=startup.stack;
        next.bootstrap_stopped=first.music_stopped;
        *out=next;return ATARI8_MPT_OK;
    }
    Atari8MptResult r=atari8_mpt_md2_player_open(&next.player,&s->module,&s->bank,c->start_position,c->call_limit);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&next.player.control.sequence,c->end_policy);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_md2_resident_open(&next.resident,s->cold,sizeof s->cold,c->play_address,&next.player);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_pcm_open(&next.audio,c->rate,c->ntsc,c->dc_block,c->nonlinear);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_md2_stack_open(&next.stack,NULL,0xfd);if(r!=ATARI8_MPT_OK)return r;
    uint16_t init=address(s,0xbcd);const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){unsigned cmd=commands[i];
        if(cmd==3){Atari8MptSamplerInitFrame frame;r=atari8_mpt_sampler_init_queue(&next.audio,3,(uint8_t)(s->plan.bank_address>>8),init,next.audio.cycle,c->refresh,&frame);}
        else{Atari8MptInitFrame frame;r=(c->refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&next.audio,cmd,s->module.load_address,init,next.audio.cycle,&frame);}
        if(r!=ATARI8_MPT_OK)return r;
        r=drain(&next.audio);if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_md2_stack_init_call(&next.stack,cmd,init,0xffff);if(r!=ATARI8_MPT_OK)return r;
    }
    Atari8MptMd2Tables t=tables(s,&next);Atari8MptMd2PcmProfile profile={init,address(s,0xa45),c->refresh};Atari8MptSamplerInitFrame frame;
    r=atari8_mpt_md2_pcm_init(&next.player,&next.audio,&t,&profile,next.audio.cycle,&frame);if(r!=ATARI8_MPT_OK)return r;
    r=drain(&next.audio);if(r!=ATARI8_MPT_OK)return r;
    next.stack.sp=0xff;r=atari8_mpt_md2_stack_enter(&next.stack,0xffff);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_md2_zero_page_open(&next.zero_page,NULL,s->plan.bank_address);if(r!=ATARI8_MPT_OK)return r;
    memcpy(next.zero_page.bytes,s->low_ram,sizeof s->low_ram);
    Atari8MptMd2PairTiming timing={next.audio.cycle,address(s,0xd2d),address(s,0xd75),address(s,0xa45),c->ntsc,true,c->refresh};
    Atari8MptMd2Exec entry;r=atari8_mpt_md2_exec_open(&entry,&next.player.control.sampler,&timing);if(r!=ATARI8_MPT_OK)return r;
    entry.a=0xad;entry.flags=(uint8_t)(0x26u|atari8_mpt_init_overflow(s->module.load_address));
    if(c->first_play_delay>UINT64_MAX-entry.cycle)return ATARI8_MPT_LIMIT;
    r=atari8_mpt_md2_run_open(&next.run,&entry,address(s,0xa45),entry.cycle+c->first_play_delay,c->scanlines);if(r!=ATARI8_MPT_OK)return r;
    *out=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stream_open(Atari8MptMd2Stream **out,const Atari8Mpt *module,
    const Atari8MptBank *bank,const Atari8MptMd2StreamConfig *c,const Atari8MptMd2Allocator *allocator)
{
    if(!out||!module||!c||!c->resident||c->resident_size!=ATARI8_MPT_MD2_RESIDENT_SIZE||!c->call_limit||
       !c->scanlines||c->scanlines>65535u||c->play_address<0x203u||
       (c->framed_startup?c->wrapper_address!=0xd200u:
        (c->wrapper_address<0x200u||(uint32_t)c->wrapper_address+15u>c->play_address-3u))||
       (allocator&&(!allocator->alloc||!allocator->free)))return ATARI8_MPT_BAD_FORMAT;
    if(module->variant!=ATARI8_MPT_MD2)return ATARI8_MPT_UNSUPPORTED;
    if(c->framed_startup&&(!c->refresh||c->first_play_delay))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptLoadPlan plan;Atari8MptResult r=atari8_mpt_load_plan(module,bank,&plan);if(r!=ATARI8_MPT_OK)return r;
    uint32_t first=c->play_address-3u,last=first+ATARI8_MPT_MD2_RESIDENT_SIZE;
    if(last>0xd000u||(first<=plan.module_end&&plan.module_address<last)||
       (first<(uint32_t)plan.bank_address+plan.bank_file_size&&plan.bank_address<last)||
       (c->wrapper_address<=plan.module_end&&plan.module_address<(uint32_t)c->wrapper_address+15u)||
       (c->wrapper_address<(uint32_t)plan.bank_address+plan.bank_file_size&&plan.bank_address<(uint32_t)c->wrapper_address+15u))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Allocator a={NULL,allocate,release};if(allocator)a=*allocator;
    Atari8MptMd2Stream *s=a.alloc(a.context,sizeof *s);if(!s)return ATARI8_MPT_LIMIT;
    memset(s,0,sizeof *s);s->allocator=a;s->plan=plan;s->config=*c;
    memcpy(s->cold,c->resident,sizeof s->cold);s->config.resident=s->cold;
    if(c->initial_low_ram)memcpy(s->low_ram,c->initial_low_ram,sizeof s->low_ram);
    s->config.initial_low_ram=s->low_ram;
    s->module_image=a.alloc(a.context,plan.module_file_size);if(!s->module_image){r=ATARI8_MPT_LIMIT;goto fail;}
    s->bank_image=a.alloc(a.context,plan.bank_file_size);if(!s->bank_image){r=ATARI8_MPT_LIMIT;goto fail;}
    size_t size;r=atari8_mpt_module_image(module,plan.module_address,s->module_image,plan.module_file_size,&size);if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_parse(s->module_image,size,ATARI8_MPT_MD2,&s->module);if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_bank_image(bank,plan.bank_page,s->bank_image,plan.bank_file_size,&size);if(r!=ATARI8_MPT_OK)goto fail;
    r=atari8_mpt_bank_parse(s->bank_image,size,ATARI8_MPT_D8,&s->bank);if(r!=ATARI8_MPT_OK)goto fail;
    r=initialize(s,&s->playback);if(r!=ATARI8_MPT_OK)goto fail;
    *out=s;return ATARI8_MPT_OK;
fail:atari8_mpt_md2_stream_close(s);return r;
}
typedef struct {const Atari8MptMd2Stream *stream;const Playback *playback;} Guest;
static bool read_guest(void *context,uint16_t a,uint64_t cycle,uint8_t *value)
{
    const Guest *g=context;const Atari8MptMd2Stream *s=g->stream;const Playback *p=g->playback;
    if(atari8_mpt_md2_zero_page_read(&p->zero_page,&p->run.sampler,a,value)||
       atari8_mpt_md2_stack_read(&p->stack,a,value)||atari8_mpt_md2_resident_read(&p->resident,&p->run.sampler,a,value)||
       atari8_mpt_image_read(&s->plan,s->module_image,s->bank_image,a,value))return true;
    if(!s->config.framed_startup&&atari8_mpt_wrapper_read(s->config.play_address,s->config.wrapper_address,a,value))return true;
    switch(a&0xff1fu){
    case 0xd014:*value=s->config.ntsc?15:1;break;
    case 0xd01f:*value=7;break;
    case 0xd40f:case 0xd41f:*value=(uint8_t)(0x1fu|((s->config.refresh&&cycle+1u>=248u*114u)?0x40u:0));break;
    default:
        /* The drum pointer advances even with its DAC stores disabled.
         * It can cross $D000 and wrap. The framed song bus uses cleared
         * backing RAM after overlays and device reads (POKEY and VCOUNT
         * were handled by the run loop). Never mask missing ZP/stack state. */
        if(s->config.framed_startup&&a<0x200u)return false;
        *value=0;break;
    }
    return true;
}
static Atari8MptResult read_frames(const Atari8MptMd2Stream *s,Playback *p,int16_t (*out)[2],size_t capacity,size_t *produced)
{
    *produced=0;if(!capacity)return ATARI8_MPT_OK;if(p->status!=ATARI8_MPT_OK)return p->status;
    const Atari8MptMd2StreamConfig *c=&s->config;
    Atari8MptBassTable bass={s->cold+0x4c6,s->cold+0x505,256};
    Atari8MptMd2PlaySchedule profile={{0,0,c->play_address,address(s,0x9c6),address(s,0xa05),c->refresh},
        {&s->bank,s->plan.bank_address,address(s,0xb45),address(s,0xb81)}};
    while(!p->eof){
        size_t n;Atari8MptResult r=atari8_mpt_pcm_read(&p->audio,out+*produced,capacity-*produced,&n);
        *produced+=n;p->position+=n;if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF){p->status=r;return r;}
        if(*produced==capacity)return ATARI8_MPT_OK;
        if(r==ATARI8_MPT_EOF){
            if(p->bootstrap_stopped){p->eof=true;break;}
            Playback next=*p;Atari8MptMd2Exec entry=next.run.sampler;Atari8MptMd2Player before=next.player;Atari8MptMd2RunFrame frame;
            Atari8MptMd2Tables t=tables(s,&next);Guest guest={s,&next};
            r=atari8_mpt_md2_run_next(&next.run,&next.player,&next.audio,&t,&bass,&profile,read_guest,&guest,&frame);
            if(r==ATARI8_MPT_OK){
                if(frame.is_music){
                    r=atari8_mpt_md2_zero_page_play(&next.zero_page,&next.player,&frame.music.frame);
                    if(r==ATARI8_MPT_OK)r=atari8_mpt_md2_resident_play(&next.resident,&before,&next.player,&frame.music.frame);
                    if(r==ATARI8_MPT_OK)r=atari8_mpt_md2_stack_play(&next.stack,&entry,&before,&frame.music.frame,c->play_address,c->wrapper_address);
                }else r=atari8_mpt_md2_stack_step(&next.stack,&entry,&frame.instruction);
            }
            if(r==ATARI8_MPT_EOF){next.eof=true;*p=next;break;}
            if(r!=ATARI8_MPT_OK){p->status=r;return r;}
            *p=next;
        }
    }
    return ATARI8_MPT_EOF;
}
Atari8MptResult atari8_mpt_md2_stream_read(Atari8MptMd2Stream *s,int16_t (*out)[2],size_t capacity,size_t *produced)
{
    if(produced)*produced=0;
    if(!s||!produced||(capacity&&!out)||capacity>SIZE_MAX/sizeof(*out))return ATARI8_MPT_BAD_FORMAT;
    return read_frames(s,&s->playback,out,capacity,produced);
}
uint64_t atari8_mpt_md2_stream_tell(const Atari8MptMd2Stream *s){return s?s->playback.position:0;}
Atari8MptResult atari8_mpt_md2_stream_reset(Atari8MptMd2Stream *s)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Playback next;Atari8MptResult r=initialize(s,&next);if(r==ATARI8_MPT_OK)s->playback=next;return r;
}
Atari8MptResult atari8_mpt_md2_stream_seek(Atari8MptMd2Stream *s,uint64_t target)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Playback next;Atari8MptResult r=initialize(s,&next);if(r!=ATARI8_MPT_OK)return r;
    int16_t scratch[512][2];
    while(next.position<target){uint64_t left=target-next.position;size_t n;
        r=read_frames(s,&next,scratch,left>512u?512u:(size_t)left,&n);
        if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF)return r;
        if(r==ATARI8_MPT_EOF&&next.position<target)return ATARI8_MPT_OUT_OF_RANGE;
    }
    s->playback=next;return ATARI8_MPT_OK;
}
