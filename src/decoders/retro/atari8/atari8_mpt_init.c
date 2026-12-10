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
