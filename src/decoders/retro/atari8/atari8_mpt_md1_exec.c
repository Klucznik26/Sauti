#include "atari8_mpt_md1_exec.h"
#include "atari8_cpu_clock.h"
enum { C=1,Z=2,I=4,D=8,B=16,U=32,N=128 };
static void nz(Atari8MptMd1Exec *s,uint8_t value)
{s->flags=(uint8_t)((s->flags&~(N|Z))|(value&N)|(value?0u:Z));}
static bool tick(Atari8MptMd1Exec *s,bool reading)
{
    for(;;){
        uint64_t end=s->cycle;
        if(reading)for(unsigned i=0;i<2;++i)
            if(s->cycle>=s->wsync_start[i]&&s->cycle<s->wsync_end[i]&&s->wsync_end[i]>end)
                end=s->wsync_end[i];
        if(end>s->cycle){s->cycle=end;continue;}
        uint64_t delta=s->refresh?sauti_atari8_cpu_clocks((uint32_t)(s->cycle%114u),1):1;
        if(s->cycle>UINT64_MAX-delta)return false;
        if(delta>1u){s->cycle+=delta-1u;continue;}
        ++s->cycle;return true;
    }
}
static bool bus(Atari8MptMd1Exec *s,unsigned count,unsigned writes)
{for(unsigned i=0;i<count;++i)if(!tick(s,(writes&(1u<<i))==0))return false;return true;}
static bool sync_write(Atari8MptMd1Exec *s)
{
    uint64_t write=s->cycle-1u,base=write-write%114u;
    uint64_t delta=105u+(write%114u>=104u?114u:0u);
    if(s->cycle==UINT64_MAX||base>UINT64_MAX-delta)return false;
    s->wsync_start[1]=s->wsync_start[0];s->wsync_end[1]=s->wsync_end[0];
    s->wsync_start[0]=s->cycle+1u;
    s->wsync_end[0]=base+delta;return true;
}
static bool bank_valid(const Atari8MptBank *b)
{
    if(!b||b->count>16u||(b->variant!=ATARI8_MPT_D8&&b->variant!=ATARI8_MPT_D15))return false;
    for(unsigned i=0;i<b->count;++i){Atari8MptSpan span=b->samples[i];
        if(!span.data||!span.size||(span.size&255u)||(span.address&255u)||span.size>65536u-span.address)return false;}
    return true;
}
static bool valid(const Atari8MptMd1Exec *s)
{return s&&s->bank&&s->bank->count<=16u&&
    (s->bank->variant==ATARI8_MPT_D8||s->bank->variant==ATARI8_MPT_D15)&&
    (s->flags&(D|B|U))==U&&s->active<=2u&&s->mode<=1u&&s->write_offset<=6u&&!(s->write_offset&1u);}
Atari8MptResult atari8_mpt_md1_exec_open(Atari8MptMd1Exec *s,
    const Atari8MptBank *bank,uint16_t init,uint64_t entry,bool refresh)
{
    if(!s||!bank_valid(bank))return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Exec next={0};next.bank=bank;next.init_address=init;next.pc=(uint16_t)(init+0xb3u);
    next.cycle=entry;next.refresh=refresh;next.a=1;next.x=bank->variant==ATARI8_MPT_D15;next.y=5;
    next.flags=(uint8_t)(U|I|(next.x?C:0));next.mode=1;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_exec_trigger(Atari8MptMd1Exec *s,uint8_t note,unsigned channel)
{
    if(!valid(s)||s->returned)return ATARI8_MPT_BAD_FORMAT;
    if(note>=64u||channel>=4u)return ATARI8_MPT_OUT_OF_RANGE;
    unsigned sample=(note-1u)&15u;Atari8MptMd1Exec next=*s;
    next.pointer_page=next.end_page=0;
    if(sample<s->bank->count){Atari8MptSpan span=s->bank->samples[sample];
        next.pointer_page=(uint8_t)(span.address>>8);next.end_page=(uint8_t)((span.address+span.size)>>8);}
    next.active=next.pointer_page||next.end_page?1u:0u;next.write_offset=(uint8_t)(2u*channel);
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_exec_cancel(Atari8MptMd1Exec *s)
{if(!valid(s)||s->returned)return ATARI8_MPT_BAD_FORMAT;s->active=0;return ATARI8_MPT_OK;}
Atari8MptResult atari8_mpt_md1_exec_stop(Atari8MptMd1Exec *s)
{if(!valid(s)||s->returned)return ATARI8_MPT_BAD_FORMAT;s->active=s->mode=s->write_offset=0;return ATARI8_MPT_OK;}
Atari8MptResult atari8_mpt_md1_exec_pause(Atari8MptMd1Exec *s,uint64_t end)
{if(!valid(s)||s->returned||end<s->cycle)return ATARI8_MPT_BAD_FORMAT;s->cycle=end;return ATARI8_MPT_OK;}
Atari8MptResult atari8_mpt_md1_exec_call_entry(const Atari8MptMd1Exec *s,uint64_t *out)
{
    if(!valid(s)||s->returned||!out)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Exec next=*s;
    if(!bus(&next,3,4)||!bus(&next,3,4)||!bus(&next,2,0)||!bus(&next,3,4)||
       !bus(&next,2,0)||!bus(&next,3,4)||!bus(&next,6,24))return ATARI8_MPT_LIMIT;
    *out=next.cycle;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_exec_call_return(const Atari8MptMd1Exec *s,
    uint64_t cycle,uint64_t *out)
{
    if(!valid(s)||s->returned||!out||cycle<s->cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Exec next=*s;next.cycle=cycle;
    if(!bus(&next,4,0)||!bus(&next,2,0)||!bus(&next,4,0)||!bus(&next,2,0)||
       !bus(&next,4,0)||!bus(&next,6,0))return ATARI8_MPT_LIMIT;
    *out=next.cycle;return ATARI8_MPT_OK;
}
static Atari8MptResult sample_read(Atari8MptMd1Exec *s,Atari8MptMd1GuestRead read,void *ctx)
{
    uint16_t address=(uint16_t)(((unsigned)s->pointer_page<<8)|s->y);uint8_t value;
    for(unsigned i=0;i<s->bank->count;++i){Atari8MptSpan span=s->bank->samples[i];
        if(address>=span.address&&(size_t)(address-span.address)<span.size){
            value=span.data[address-span.address];s->a=value;nz(s,value);return ATARI8_MPT_OK;}}
    if(!read||!read(ctx,address,s->cycle-1u,&value))return ATARI8_MPT_UNSUPPORTED;
    s->a=value;nz(s,value);return ATARI8_MPT_OK;
}
static bool branch(Atari8MptMd1Exec *s,uint16_t target,bool taken)
{
    uint16_t following=(uint16_t)(s->pc+2u);
    unsigned cycles=2u+(taken?1u+((following>>8)!=(target>>8)):0u);
    if(!bus(s,cycles,0))return false;
    s->pc=taken?target:following;return true;
}
Atari8MptResult atari8_mpt_md1_exec_step(Atari8MptMd1Exec *s,
    Atari8MptMd1GuestRead read,void *context,Atari8MptMd1ExecFrame *out)
{
    if(!valid(s)||!out)return ATARI8_MPT_BAD_FORMAT;
    if(s->returned)return ATARI8_MPT_EOF;
    Atari8MptMd1Exec next=*s;Atari8MptMd1ExecFrame frame={0};frame.pc=s->pc;frame.begin_cycle=s->cycle;
    uint16_t j7=(uint16_t)(s->init_address+0xb3u),offset=(uint16_t)(s->pc-j7);
    unsigned length=0,cycles=0,writes=0;bool d15=s->bank->variant==ATARI8_MPT_D15;
    switch(offset){
    case 0:cycles=4;length=3;break; /* LDA CZYSMP */
    case 3:if(!branch(&next,(uint16_t)(j7-29u),(s->flags&Z)!=0))return ATARI8_MPT_LIMIT;break;
    case 5:cycles=2;length=2;break;
    case 7:if(!branch(&next,(uint16_t)(j7+14u),(s->flags&Z)==0))return ATARI8_MPT_LIMIT;break;
    case 9:cycles=2;length=2;break;
    case 11:cycles=6;writes=48;length=3;break;
    case 14:case 34:cycles=5;length=2;break;
    case 16:cycles=4;length=3;break;
    case 19:case 20:case 21:case 22:cycles=2;length=1;break;
    case 23:case 36:cycles=2;length=2;break;
    case 25:case 38:cycles=d15?2:4;writes=d15?0:8;length=d15?1:3;break;
    case 26:case 27:case 39:case 40:
        if(!d15)return ATARI8_MPT_BAD_FORMAT;
        cycles=2;length=1;break;
    case 28:case 41:cycles=4;writes=8;length=3;break;
    case 31:case 44:cycles=5;writes=16;length=3;break;
    case 47:cycles=2;length=1;break;
    case 48:if(!branch(&next,j7,(s->flags&Z)==0))return ATARI8_MPT_LIMIT;break;
    case 50:cycles=5;writes=24;length=2;break;
    case 52:case 54:cycles=3;length=2;break;
    case 56:if(!branch(&next,j7,(s->flags&Z)==0))return ATARI8_MPT_LIMIT;break;
    case 58:cycles=4;writes=8;length=3;break;
    case 61:case 65507u:cycles=6;break; /* J7/J5 RTS -> K1 return */
    case 127:cycles=6;writes=24;break; /* K1 JSR: read/read/read/write/write/read */
    case 130:cycles=4;length=3;break;
    case 133:if(!branch(&next,(uint16_t)(j7+127u),(s->flags&Z)==0))return ATARI8_MPT_LIMIT;break;
    case 135:cycles=6;break; /* K1 outer RTS */
    default:return ATARI8_MPT_BAD_FORMAT;
    }
    if(cycles&&!bus(&next,cycles,writes))return ATARI8_MPT_LIMIT;
    if(length)next.pc=(uint16_t)(next.pc+length);
    switch(offset){
    case 0:next.a=next.active;nz(&next,next.a);break;
    case 5:{uint8_t value=(uint8_t)(next.a-1u);nz(&next,value);next.flags=(uint8_t)((next.flags&~C)|(next.a>=1u?C:0u));break;}
    case 9:next.y=0;nz(&next,0);break;
    case 11:++next.active;nz(&next,next.active);break;
    case 14:case 34:{Atari8MptResult r=sample_read(&next,read,context);if(r!=ATARI8_MPT_OK)return r;break;}
    case 16:next.x=next.write_offset;nz(&next,next.x);break;
    case 19:case 20:case 21:case 22:
        next.flags=(uint8_t)((next.flags&~C)|(next.a&C));next.a>>=1;nz(&next,next.a);break;
    case 23:case 36:next.a|=0x10;nz(&next,next.a);break;
    case 25:case 38:if(d15)break; /* D8 WSYNC, D15 first NOP */
        /* fall through */
    case 28:case 41:
        if(!sync_write(&next))return ATARI8_MPT_LIMIT;
        break;
    case 31:case 44:
        if(next.x>6u||(next.x&1u))return ATARI8_MPT_BAD_FORMAT;
        frame.has_write=true;frame.address=(uint16_t)(0xd201u+next.x);frame.value=next.a;break;
    case 47:++next.y;nz(&next,next.y);break;
    case 50:++next.pointer_page;nz(&next,next.pointer_page);break;
    case 52:next.a=next.pointer_page;nz(&next,next.a);break;
    case 54:{uint8_t value=(uint8_t)(next.a-next.end_page);nz(&next,value);
        next.flags=(uint8_t)((next.flags&~C)|(next.a>=next.end_page?C:0u));break;}
    case 58:next.active=next.y;break;
    case 61:case 65507u:next.pc=(uint16_t)(j7+130u);break;
    case 127:next.pc=j7;break;
    case 130:next.a=next.mode;nz(&next,next.a);break;
    case 135:next.returned=true;break;
    default:break;
    }
    frame.end_cycle=next.cycle;*s=next;*out=frame;return ATARI8_MPT_OK;
}
