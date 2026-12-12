#include "atari8_mpt_md2_exec.h"
#include "atari8_antic.h"
#include "atari8_cpu_clock.h"
enum { C=1,Z=2,D=8,U=32,V=64,N=128 };
static void nz(Atari8MptMd2Exec *s,uint8_t value)
{s->flags=(uint8_t)((s->flags&~(N|Z))|(value&N)|(value?0u:Z));}
static void compare(Atari8MptMd2Exec *s,uint8_t value,uint8_t operand)
{s->flags=(uint8_t)((s->flags&~C)|(value>=operand?C:0));nz(s,(uint8_t)(value-operand));}
static void adc(Atari8MptMd2Exec *s,uint8_t operand)
{
    unsigned sum=s->a+operand+(s->flags&C);uint8_t previous=s->a;
    s->a=(uint8_t)sum;
    s->flags=(uint8_t)((s->flags&~(C|V))|(sum>255u?C:0)|
        ((~(previous^operand)&(previous^s->a)&128u)?V:0));
    nz(s,s->a);
}
static void lsr(Atari8MptMd2Exec *s)
{s->flags=(uint8_t)((s->flags&~C)|(s->a&1u));s->a>>=1;nz(s,s->a);}
static bool valid(const Atari8MptMd2Exec *s)
{
    return s&&s->sampler.melody.module&&s->sampler.melody.bank&&
        s->sampler.melody.module==s->sampler.drum.module&&
        s->sampler.melody.bank==s->sampler.drum.bank&&
        s->sampler.melody.module->variant==ATARI8_MPT_MD2&&
        s->sampler.melody.bank->variant==ATARI8_MPT_D8&&
        s->sampler.melody.bank->count&&s->sampler.melody.bank->count<=16u&&
        (s->flags&(D|U))==U&&(s->mode==0u||s->mode==2u);
}
static bool bus(Atari8MptMd2Exec *s,unsigned count)
{
    uint64_t delta=s->refresh?sauti_atari8_cpu_clocks((uint32_t)(s->cycle%114u),count):count;
    if(s->cycle>UINT64_MAX-delta)return false;
    s->cycle+=delta;return true;
}
static bool branch(Atari8MptMd2Exec *s,uint16_t target,bool taken)
{
    uint16_t next=(uint16_t)(s->pc+2u);
    if(!bus(s,2u+(taken?1u+((next>>8)!=(target>>8)):0u)))return false;
    s->pc=taken?target:next;return true;
}
static Atari8MptResult byte(Atari8MptMd2Exec *s,uint16_t address,
    Atari8MptMd2GuestRead read,void *context,uint8_t *out,bool io)
{
    if(!io)for(unsigned i=0;i<s->sampler.melody.bank->count;++i){
        Atari8MptSpan span=s->sampler.melody.bank->samples[i];
        if(address>=span.address&&(size_t)(address-span.address)<span.size){
            if(!span.data)return ATARI8_MPT_BAD_FORMAT;
            *out=span.data[address-span.address];return ATARI8_MPT_OK;
        }
    }
    return read&&read(context,address,s->cycle-1u,out)?ATARI8_MPT_OK:ATARI8_MPT_UNSUPPORTED;
}
Atari8MptResult atari8_mpt_md2_exec_open(Atari8MptMd2Exec *s,
    const Atari8MptMd2Sampler *sampler,const Atari8MptMd2PairTiming *timing)
{
    if(!s||!sampler||!timing)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Exec next={0};next.sampler=*sampler;next.flags=U;
    next.cycle=timing->entry_cycle;next.pc=next.pair_address=timing->pair_address;
    next.melody_address=timing->melody_address;next.volume_address=timing->volume_address;
    next.refresh=timing->refresh;next.ntsc=timing->ntsc;next.mode=timing->repeat?2:0;
    next.upper_write=next.lower_write=sampler->drum.enabled;
    if(!valid(&next))return ATARI8_MPT_BAD_FORMAT;
    if(!sampler->melody.triggered)return ATARI8_MPT_UNSUPPORTED;
    for(unsigned i=0;i<sampler->melody.bank->count;++i){
        Atari8MptSpan span=sampler->melody.bank->samples[i];
        if(!span.data||!span.size||(span.size&255u)||(span.address&255u)||
           span.size>65536u-span.address)return ATARI8_MPT_BAD_FORMAT;
    }
    if((uint32_t)next.pair_address+72u>65536u||
       (uint32_t)next.melody_address+49u>65536u||
       (uint32_t)next.volume_address+16u>65536u)return ATARI8_MPT_UNSUPPORTED;
    unsigned pair=next.pair_address,melody=next.melody_address;
    if(pair<melody+49u&&melody<pair+72u)return ATARI8_MPT_BAD_FORMAT;
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_exec_drum_trigger(Atari8MptMd2Exec *s,unsigned instrument)
{
    if(!valid(s)||s->returned)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Exec next=*s;
    Atari8MptResult r=atari8_mpt_md2_drum_trigger(&next.sampler.drum,instrument);
    if(r!=ATARI8_MPT_OK)return r;
    next.upper_write=next.lower_write=next.sampler.drum.enabled;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_exec_pause(Atari8MptMd2Exec *s,uint64_t end)
{
    if(!valid(s)||s->returned||end<s->cycle)return ATARI8_MPT_BAD_FORMAT;
    s->cycle=end;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_exec_step(Atari8MptMd2Exec *s,
    const uint8_t volume[16],Atari8MptMd2GuestRead read,void *context,
    Atari8MptMd2ExecFrame *out)
{
    if(!valid(s)||!volume||!out)return ATARI8_MPT_BAD_FORMAT;
    if(s->returned)return ATARI8_MPT_EOF;
    Atari8MptMd2Exec n=*s;Atari8MptMd2ExecFrame f={0};
    f.pc=s->pc;f.begin_cycle=s->cycle;
    Atari8MptMd2Melody *m=&n.sampler.melody;Atari8MptMd2Drum *d=&n.sampler.drum;
    unsigned offset=(uint16_t)(s->pc-(s->in_melody?s->melody_address:s->pair_address));
    unsigned cycles=0,length=0;uint8_t value=0;Atari8MptResult r;
    if(s->in_melody){
        switch(offset){
        case 0:cycles=2;length=1;break;
        case 1:case 5:case 7:case 11:case 17:case 32:cycles=3;length=2;break;
        case 3:case 9:case 19:case 40:case 46:cycles=2;length=2;break;
        case 13:if(!branch(&n,(uint16_t)(s->melody_address+30u),!(s->flags&C)))return ATARI8_MPT_LIMIT;break;
        case 15:cycles=5;length=2;break;
        case 21:if(!branch(&n,(uint16_t)(s->melody_address+30u),!(s->flags&Z)))return ATARI8_MPT_LIMIT;break;
        case 23:case 26:cycles=4;length=3;break;
        case 29:case 48:cycles=6;break;
        case 30:cycles=5u+(((unsigned)m->address&255u)+s->y>255u);length=2;break;
        case 34:if(!branch(&n,(uint16_t)(s->melody_address+40u),(s->flags&N)!=0))return ATARI8_MPT_LIMIT;break;
        case 36:case 37:case 38:case 39:case 42:cycles=2;length=1;break;
        case 43:if(s->y>=16u)return ATARI8_MPT_BAD_FORMAT;cycles=4u+((s->volume_address&255u)+s->y>255u);length=3;break;
        default:return ATARI8_MPT_BAD_FORMAT;
        }
        if(cycles&&!bus(&n,cycles))return ATARI8_MPT_LIMIT;
        switch(offset){
        case 0:n.flags&=(uint8_t)~C;break;
        case 1:n.a=m->fraction;nz(&n,n.a);break;
        case 3:adc(&n,(uint8_t)m->step);break;
        case 5:m->fraction=n.a;break;
        case 7:n.a=(uint8_t)m->address;nz(&n,n.a);break;
        case 9:adc(&n,(uint8_t)(m->step>>8));break;
        case 11:m->address=(uint16_t)((m->address&0xff00u)|n.a);break;
        case 15:m->address=(uint16_t)(m->address+256u);nz(&n,(uint8_t)(m->address>>8));break;
        case 17:n.a=(uint8_t)(m->address>>8);nz(&n,n.a);break;
        case 19:compare(&n,n.a,m->end_page);break;
        case 23:m->step=(uint16_t)((m->step&0xff00u)|n.y);break;
        case 26:m->step=(uint16_t)((m->step&255u)|((unsigned)n.y<<8));break;
        case 29:case 48:n.pc=s->return_pc;n.in_melody=false;break;
        case 30:r=byte(&n,(uint16_t)(m->address+n.y),read,context,&n.a,false);if(r!=ATARI8_MPT_OK)return r;nz(&n,n.a);break;
        case 32:n.flags=(uint8_t)((n.flags&~(N|V|Z))|(m->fraction&(N|V))|((n.a&m->fraction)?0u:Z));break;
        case 36:case 37:case 38:case 39:lsr(&n);break;
        case 40:n.a&=15u;nz(&n,n.a);break;
        case 42:n.y=n.a;nz(&n,n.y);break;
        case 43:n.a=volume[n.y];nz(&n,n.a);break;
        case 46:n.y=0;nz(&n,n.y);break;
        default:break;
        }
    }else{
        switch(offset){
        case 0:case 11:case 17:case 22:case 25:case 42:case 45:case 52:case 58:case 63:case 66:cycles=4;length=3;break;
        case 3:case 28:cycles=5u+((d->address&255u)+s->y>255u);length=2;break;
        case 5:case 6:case 7:case 8:cycles=2;length=1;break;
        case 9:case 40:case 48:case 50:cycles=2;length=2;break;
        case 14:case 55:cycles=6;break;
        case 20:case 61:if(!branch(&n,(uint16_t)(s->pair_address+offset-3u),(s->flags&Z)!=0))return ATARI8_MPT_LIMIT;break;
        case 30:case 34:case 36:cycles=5;length=2;break;
        case 32:case 38:if(!branch(&n,(uint16_t)(s->pair_address+50u),!(s->flags&Z)))return ATARI8_MPT_LIMIT;break;
        case 69:if(!branch(&n,s->pair_address,!(s->flags&Z)))return ATARI8_MPT_LIMIT;break;
        case 71:cycles=6;break;
        default:return ATARI8_MPT_BAD_FORMAT;
        }
        if(cycles&&!bus(&n,cycles))return ATARI8_MPT_LIMIT;
        switch(offset){
        case 0:case 25:n.x=(uint8_t)atari8_antic_vcount(n.cycle-1u,n.ntsc);nz(&n,n.x);break;
        case 3:case 28:r=byte(&n,(uint16_t)(d->address+n.y),read,context,&n.a,false);if(r!=ATARI8_MPT_OK)return r;nz(&n,n.a);break;
        case 5:case 6:case 7:case 8:lsr(&n);break;
        case 9:case 50:n.a|=0x10u;nz(&n,n.a);break;
        case 11:case 52:
            if(offset==11?s->upper_write:s->lower_write){f.address=0xd207;f.value=n.a;f.has_write=true;}
            else {r=byte(&n,0xd207,read,context,&n.a,true);if(r!=ATARI8_MPT_OK)return r;nz(&n,n.a);}break;
        case 14:case 55:n.return_pc=(uint16_t)(s->pc+3u);n.pc=s->melody_address;n.in_melody=true;break;
        case 17:case 58:value=(uint8_t)atari8_antic_vcount(n.cycle-1u,n.ntsc);compare(&n,n.x,value);break;
        case 22:case 63:f.address=0xd205;f.value=n.a;f.has_write=true;break;
        case 30:d->address=(uint16_t)((d->address&0xff00u)|((d->address+1u)&255u));nz(&n,(uint8_t)d->address);break;
        case 34:d->address=(uint16_t)(d->address+256u);nz(&n,(uint8_t)(d->address>>8));break;
        case 36:--d->pages;nz(&n,d->pages);break;
        case 40:n.a=0xad;nz(&n,n.a);break;
        case 42:n.lower_write=false;d->enabled=n.upper_write;break;
        case 45:n.upper_write=false;d->enabled=false;break;
        case 48:n.a=8;nz(&n,n.a);break;
        case 66:n.a=n.mode;nz(&n,n.a);break;
        case 71:n.pc=0xffff;n.returned=true;break;
        default:break;
        }
    }
    if(length)n.pc=(uint16_t)(s->pc+length);
    f.end_cycle=n.cycle;*s=n;*out=f;return ATARI8_MPT_OK;
}
