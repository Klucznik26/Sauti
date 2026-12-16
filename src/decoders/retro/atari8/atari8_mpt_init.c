#include "atari8_mpt_init.h"
#include "atari8_cpu_clock.h"
static unsigned cross(uint16_t base,int after,int target)
{ return ((uint16_t)(base+after)>>8)!=((uint16_t)(base+target)>>8); }
static unsigned indexed(uint16_t address,unsigned index)
{ return (address&255u)+index>255u; }
Atari8MptResult atari8_mpt_init_plan(unsigned command,uint16_t module_address,
    uint16_t init_address,uint64_t entry,Atari8MptInitFrame *out)
{
    if(!out)return ATARI8_MPT_BAD_FORMAT;
    if(command>2u)return ATARI8_MPT_UNSUPPORTED;
    /* Dispatch includes both indexed INIT jump-table reads. */
    unsigned cycles=31u+indexed((uint16_t)(init_address-16u),command)+
        indexed((uint16_t)(init_address-8u),command);
    if(command==0){
        unsigned low=module_address&255u;
        cycles+=68u;
        cycles+=low+64u>255u?4u:3u+cross(init_address,53,54);
        low=(low+64u)&255u;
        cycles+=low+128u>255u?4u:3u+cross(init_address,68,69);
        uint16_t tracks=(uint16_t)(module_address+448u);
        cycles+=139u+9u*cross(init_address,90,81);
        for(unsigned x=0;x<10;++x)cycles+=indexed(tracks,x);
        cycles+=6u; /* DEC tempo */
    }else if(command==2)cycles+=6u; /* JSR clear */
    /* Clear 99 bytes of native player variables, then first POKEY STA. */
    cycles+=1004u+98u*cross(init_address,106,100);
    unsigned spacing=10u+cross(init_address,114,108);
    unsigned end=cycles+8u*spacing+10u+(command==2?34u:0u);
    if(entry>UINT64_MAX-end)return ATARI8_MPT_LIMIT;
    Atari8MptInitFrame frame={0};frame.end_cycle=entry+end;
    for(unsigned i=0;i<9;++i)
        frame.writes[i]=(Atari8MptPcmEvent){entry+cycles+i*spacing,(uint16_t)(0xd208u-i),0};
    *out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_init_queue(Atari8MptPcm *audio,unsigned command,
    uint16_t module_address,uint16_t init_address,uint64_t entry,Atari8MptInitFrame *out)
{
    if(!audio||!out||entry<audio->cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptInitFrame frame;
    Atari8MptResult r=atari8_mpt_init_plan(command,module_address,init_address,entry,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcm next=*audio;
    r=atari8_mpt_pcm_queue(&next,frame.writes,9,frame.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *audio=next;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_init_queue_refresh(Atari8MptPcm *audio,unsigned command,
    uint16_t module_address,uint16_t init_address,uint64_t entry,Atari8MptInitFrame *out)
{
    if(!audio||!out||entry<audio->cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptInitFrame frame;
    Atari8MptResult r=atari8_mpt_init_plan(command,module_address,init_address,0,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    uint32_t phase=(uint32_t)(entry%114u);
    uint64_t end=sauti_atari8_cpu_clocks(phase,(uint32_t)frame.end_cycle);
    if(entry>UINT64_MAX-end)return ATARI8_MPT_LIMIT;
    for(unsigned i=0;i<9;++i)
        frame.writes[i].cycle=entry+sauti_atari8_cpu_clocks(phase,(uint32_t)frame.writes[i].cycle);
    frame.end_cycle=entry+end;
    Atari8MptPcm next=*audio;
    r=atari8_mpt_pcm_queue(&next,frame.writes,9,frame.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *audio=next;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_sampler_init_plan(unsigned command,uint8_t x,
    uint16_t init,uint64_t entry,bool refresh,Atari8MptSamplerInitFrame *out)
{
    if(!out)return ATARI8_MPT_BAD_FORMAT;
    if(command!=3&&command!=5&&command!=6&&command!=7)return ATARI8_MPT_UNSUPPORTED;
    unsigned dispatch=31u+indexed((uint16_t)(init-16u),command)+indexed((uint16_t)(init-8u),command);
    unsigned cycles=dispatch;Atari8MptSamplerInitFrame result={0};
    if(command==3)cycles+=20u; /* Load/store bank pointer, RTS. */
    else if(command==7)cycles+=22u; /* Clear mode/active, owner=$ff, RTS. */
    else if(command==5){
        /* Clear active; X>>1 carries D8/D15 into NOPY; set MD1; JSR J7.
         * NOPY's taken BCC crosses a page in some relocated layouts. */
        cycles+=18u+((x&1u)?34u:39u+cross(init,0xf3,0x108))+6u+6u;
        result.boundary=ATARI8_MPT_INIT_MD1_J7;
        result.next_address=(uint16_t)(init+0xb3u);
    }else{
        cycles+=46u; /* Mode/owner, D207, idle pointer, patches, zero step. */
        result.boundary=ATARI8_MPT_INIT_MD2_K2;
        result.next_address=(uint16_t)(init+0x160u);
        result.write_count=1;result.write.address=0xd207;result.write.value=0x18;
    }
    uint32_t phase=(uint32_t)(entry%114u);
    uint64_t duration=refresh?sauti_atari8_cpu_clocks(phase,cycles):cycles;
    if(entry>UINT64_MAX-duration)return ATARI8_MPT_LIMIT;
    result.end_cycle=entry+duration;
    if(result.write_count){
        unsigned offset=dispatch+16u;
        result.write.cycle=entry+(refresh?sauti_atari8_cpu_clocks(phase,offset):offset);
    }
    *out=result;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_sampler_init_queue(Atari8MptPcm *audio,unsigned command,
    uint8_t x,uint16_t init,uint64_t entry,bool refresh,Atari8MptSamplerInitFrame *out)
{
    if(!audio||!out||entry<audio->cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSamplerInitFrame frame;
    Atari8MptResult r=atari8_mpt_sampler_init_plan(command,x,init,entry,refresh,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcm next=*audio;
    r=atari8_mpt_pcm_queue(&next,&frame.write,frame.write_count,frame.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *audio=next;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_framed_init_queue(Atari8MptPcm *audio,unsigned command,
    uint16_t module,uint16_t player,uint64_t entry,bool ntsc,Atari8MptFramedInitFrame *out)
{
    if(!audio||!out||entry<audio->cycle||player<0x200u||
       (uint32_t)player+0x920u>0xd000u)return ATARI8_MPT_BAD_FORMAT;
    uint64_t period=(ntsc?262u:312u)*114u;
    if(entry%period)return ATARI8_MPT_BAD_FORMAT;
    if(command!=0&&command!=2&&command!=3)return ATARI8_MPT_UNSUPPORTED;
    if(entry>UINT64_MAX-period)return ATARI8_MPT_LIMIT;
    uint16_t init=(uint16_t)(player+0x6cdu);
    Atari8MptFramedInitFrame frame={0};uint64_t raw_end;
    if(command==3){
        Atari8MptSamplerInitFrame raw;
        Atari8MptResult r=atari8_mpt_sampler_init_plan(3,0,init,0,false,&raw);
        if(r!=ATARI8_MPT_OK)return r;
        raw_end=raw.end_cycle;
    }else{
        Atari8MptInitFrame raw;
        Atari8MptResult r=atari8_mpt_init_plan(command,module,init,0,&raw);
        if(r!=ATARI8_MPT_OK)return r;
        frame.write_count=9;raw_end=raw.end_cycle;
        for(unsigned i=0;i<9;++i){
            frame.writes[i]=raw.writes[i];
            frame.writes[i].cycle=entry+sauti_atari8_cpu_clocks(0,(uint32_t)raw.writes[i].cycle+3u);
        }
    }
    frame.return_cycle=entry+sauti_atari8_cpu_clocks(0,(uint32_t)raw_end+3u);
    frame.end_cycle=entry+period;
    if(frame.return_cycle>frame.end_cycle)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptPcm next=*audio;
    Atari8MptResult r=atari8_mpt_pcm_queue(&next,frame.writes,frame.write_count,frame.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *audio=next;*out=frame;return ATARI8_MPT_OK;
}
