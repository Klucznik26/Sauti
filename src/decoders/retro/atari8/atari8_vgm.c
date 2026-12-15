/* VGM wire reference: vgmrips/vgmplay-legacy VGMPlay/vgmspec171.txt.
 * Independent implementation; common Sauti POKEY/PCM, no reference code. */
#include "atari8_vgm.h"
#include <string.h>
#include <math.h>

static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static uint32_t field(const uint8_t *p,size_t header,size_t offset)
{ return offset+4<=header ? le32(p+offset) : 0; }

/* Decode bounded POKEY/timing commands and skip only version-defined
 * reserved ranges. Other chip/undefined commands remain unsupported. */
static Atari8VgmResult command(const Atari8VgmInfo *info,size_t *pos,
    uint32_t *wait,unsigned *address,uint8_t *value)
{
    if (*pos>=info->end) return ATARI8_VGM_BAD_FORMAT;
    const uint8_t *p=info->data; uint8_t op=p[(*pos)++];
    *wait=0; *address=0;
    if (op==0x66) return ATARI8_VGM_EOF;
    if (op==0xbb) {
        if (info->end-*pos<2) return ATARI8_VGM_BAD_FORMAT;
        uint8_t reg=p[(*pos)++]; *value=p[(*pos)++];
        unsigned chip=reg>>7;
        if (chip && !info->dual_pokey) return ATARI8_VGM_UNSUPPORTED;
        reg&=0x7f;
        if (reg>15) return ATARI8_VGM_BAD_FORMAT;
        *address=0xd200u+chip*16u+reg;
    } else if (op==0x61) {
        if (info->end-*pos<2) return ATARI8_VGM_BAD_FORMAT;
        *wait=p[*pos]|(uint32_t)p[*pos+1]<<8; *pos+=2;
    } else if (op==0x62) *wait=735;
    else if (op==0x63) *wait=882;
    else if (op>=0x70 && op<=0x7f) *wait=(op&15u)+1u;
    else {
        /* VGM 1.61..1.71 reserved operand sizes, vgmspec171.txt. Payload
         * bytes have no command meaning, including BB, waits and EOF. */
        unsigned operands=op>=0x32&&op<=0x3e?1u:
            op>=0x40&&op<=0x4e?2u:
            ((op>=0xc9&&op<=0xcf)||(op>=0xd7&&op<=0xdf))?3u:
            op>=0xe2?4u:0u;
        if(!operands)return ATARI8_VGM_UNSUPPORTED;
        if(info->end-*pos<operands)return ATARI8_VGM_BAD_FORMAT;
        *pos+=operands;
    }
    return ATARI8_VGM_OK;
}

Atari8VgmResult atari8_vgm_parse(const uint8_t *p,size_t size,Atari8VgmInfo *out)
{
    if (!p || !out || size<0xb4 || memcmp(p,"Vgm ",4)) return ATARI8_VGM_BAD_FORMAT;
    if (size>8u*1024u*1024u) return ATARI8_VGM_LIMIT;
    uint32_t version=le32(p+8);
    if (version!=0x161 && version!=0x170 && version!=0x171) return ATARI8_VGM_UNSUPPORTED;
    uint64_t end=(uint64_t)le32(p+4)+4, start=(uint64_t)le32(p+0x34)+0x34;
    if (end>size || start<0xb4 || start>=end) return ATARI8_VGM_BAD_FORMAT;
    uint32_t clock=le32(p+0xb0);
    if (clock&0x80000000u) return ATARI8_VGM_UNSUPPORTED;
    bool dual=(clock&0x40000000u)!=0; clock&=0x3fffffffu;
    if (clock<192000 || clock>20000000) return ATARI8_VGM_UNSUPPORTED;
    static const unsigned clocks[]={0xc,0x10,0x2c,0x30,0x38,0x40,0x44,0x48,0x4c,
        0x50,0x54,0x58,0x5c,0x60,0x64,0x68,0x6c,0x70,0x74,0x80,0x84,0x88,0x8c,
        0x90,0x98,0x9c,0xa0,0xa4,0xa8,0xac,0xb4,0xb8,0xc0,0xc4,0xc8,0xcc,
        0xd0,0xd8,0xdc,0xe0};
    for (size_t i=0;i<sizeof clocks/sizeof clocks[0];++i)
        if (field(p,(size_t)start,clocks[i])) return ATARI8_VGM_UNSUPPORTED;
    if (field(p,(size_t)start,0xbc)) return ATARI8_VGM_UNSUPPORTED;
    uint64_t loop=le32(p+0x1c);
    if (loop) {
        loop+=0x1c;
        if (loop<start || loop>=end) return ATARI8_VGM_BAD_FORMAT;
    }
    Atari8VgmInfo info={.data=p,.start=(size_t)start,.end=(size_t)end,
        .clock_hz=clock,.version=version,.loop=(size_t)loop,.dual_pokey=dual,.volume_modifier=p[0x7c]};
    Atari8Core validation; atari8_core_reset(&validation,false,dual);
    size_t pos=info.start; bool wrote=false,loop_found=false;
    uint64_t loop_start=0; unsigned loop_command=0;
    for (unsigned count=0;count<2000000;++count) {
        if (loop && pos==loop) {
            loop_found=true; loop_start=info.ticks; loop_command=count;
        }
        uint32_t wait; unsigned address; uint8_t value=0;
        Atari8VgmResult r=command(&info,&pos,&wait,&address,&value);
        if (r==ATARI8_VGM_EOF) {
            uint32_t declared=le32(p+0x18);
            if (declared && declared!=info.ticks) return ATARI8_VGM_BAD_FORMAT;
            uint32_t declared_loop=le32(p+0x20);
            if (loop && !loop_found) return ATARI8_VGM_BAD_FORMAT;
            info.commands=count+1;
            if (loop) {
                info.loop_ticks=info.ticks-loop_start;
                info.loop_commands=info.commands-loop_command;
            }
            if (declared_loop && declared_loop!=info.loop_ticks) return ATARI8_VGM_BAD_FORMAT;
            if (!wrote) return ATARI8_VGM_UNSUPPORTED;
            info.end=pos; *out=info; return ATARI8_VGM_OK;
        }
        if (r!=ATARI8_VGM_OK) return r;
        if (address) {
            if (!atari8_core_write(&validation,(uint16_t)address,value)) return ATARI8_VGM_UNSUPPORTED;
            wrote=true;
        }
        info.ticks+=wait;
        if (info.ticks>UINT64_C(44100)*3600) return ATARI8_VGM_LIMIT;
    }
    return ATARI8_VGM_LIMIT;
}

static bool reset(Atari8Vgm *s,uint32_t rate)
{
    atari8_core_reset(&s->core,false,s->info.dual_pokey);
    s->core.pokey[0].clock_hz=s->core.pokey[1].clock_hz=s->info.clock_hz;
    s->offset=s->info.start;
    int modifier=s->info.volume_modifier;
    if(modifier>192)modifier-=256;
    if(modifier==-63)modifier=-64;
    s->gain=exp2((double)modifier/32.0);
    s->ticks=s->cycle=s->until=s->position=0; s->terminal=ATARI8_VGM_OK;
    s->loops_left=s->extra_loops;
    s->length=s->infinite ? UINT64_MAX :
        (s->info.ticks+(uint64_t)s->extra_loops*s->info.loop_ticks)*rate/44100u;
    return atari8_pcm_init_clock(&s->pcm,s->info.clock_hz,rate,s->info.dual_pokey ? 2u : 1u,true);
}
Atari8VgmResult atari8_vgm_open(Atari8Vgm *s,const uint8_t *p,size_t size,uint32_t rate)
{
    if (!s) return ATARI8_VGM_BAD_FORMAT;
    Atari8Vgm next={0};
    Atari8VgmResult r=atari8_vgm_parse(p,size,&next.info);
    if (r!=ATARI8_VGM_OK) return r;
    if (!reset(&next,rate)) return ATARI8_VGM_UNSUPPORTED;
    next.seek_limit=(uint64_t)rate*600u;
    *s=next; return ATARI8_VGM_OK;
}
Atari8VgmResult atari8_vgm_set_loops(Atari8Vgm *s,uint32_t loops)
{
    if (!s || !s->info.data || s->position || s->cycle || s->offset!=s->info.start ||
        s->terminal!=ATARI8_VGM_OK) return ATARI8_VGM_BAD_FORMAT;
    if (loops && (!s->info.loop || !s->info.loop_ticks)) return ATARI8_VGM_UNSUPPORTED;
    if (loops>1000000u || s->info.ticks+(uint64_t)loops*s->info.loop_ticks>UINT64_C(44100)*3600 ||
        s->info.commands+(uint64_t)loops*s->info.loop_commands>2000000u) return ATARI8_VGM_LIMIT;
    s->infinite=false;
    s->extra_loops=s->loops_left=loops;
    s->length=(s->info.ticks+(uint64_t)loops*s->info.loop_ticks)*s->pcm.rate/44100u;
    return ATARI8_VGM_OK;
}
Atari8VgmResult atari8_vgm_set_infinite(Atari8Vgm *s)
{
    if (!s || !s->info.data || s->position || s->cycle || s->offset!=s->info.start ||
        s->terminal!=ATARI8_VGM_OK) return ATARI8_VGM_BAD_FORMAT;
    if (!s->info.loop || !s->info.loop_ticks) return ATARI8_VGM_UNSUPPORTED;
    s->infinite=true; s->extra_loops=s->loops_left=0; s->length=UINT64_MAX;
    return ATARI8_VGM_OK;
}
Atari8VgmResult atari8_vgm_next(Atari8Vgm *s,int16_t out[2])
{
    if (!s || !out || !s->info.data) return ATARI8_VGM_BAD_FORMAT;
    if (s->terminal!=ATARI8_VGM_OK) return s->terminal;
    if (s->position==s->length) { s->terminal=ATARI8_VGM_EOF; return s->terminal; }
    for (;;) {
        while (s->cycle==s->until) {
            uint32_t wait; unsigned address; uint8_t value=0;
            Atari8VgmResult r=command(&s->info,&s->offset,&wait,&address,&value);
            if (r==ATARI8_VGM_EOF && (s->infinite || s->loops_left)) {
                if (!s->infinite) --s->loops_left;
                s->offset=s->info.loop;
                continue;
            }
            if (r!=ATARI8_VGM_OK) { s->terminal=r; return r; }
            if (address && !atari8_core_write(&s->core,(uint16_t)address,value)) {
                s->terminal=ATARI8_VGM_UNSUPPORTED; return s->terminal;
            }
            if (s->ticks>(UINT64_MAX-44099u)/s->info.clock_hz-wait) {
                s->terminal=ATARI8_VGM_LIMIT; return s->terminal;
            }
            s->ticks+=wait;
            /* Quantize cumulative event time upward once, not every wait.
             * Carry the fraction implicitly so short waits cannot drift. */
            s->until=(s->ticks*s->info.clock_hz+44099u)/44100u;
        }
        uint8_t level[2]; atari8_core_levels(&s->core,level);
        uint16_t analog[2]={atari8_pokey_curve[level[0]],s->info.dual_pokey ? atari8_pokey_curve[level[1]] : 0};
        bool ready=atari8_pcm_feed_u16_gain(&s->pcm,analog,s->gain,out);
        atari8_core_step(&s->core,1); ++s->cycle;
        if (ready) { ++s->position; return ATARI8_VGM_OK; }
    }
}
void atari8_vgm_set_seek_limit(Atari8Vgm *s,uint64_t max_frames)
{
    if (s) s->seek_limit=max_frames;
}
Atari8VgmResult atari8_vgm_seek(Atari8Vgm *s,uint64_t position)
{
    if (!s || !s->info.data || position>s->length) return ATARI8_VGM_BAD_FORMAT;
    if (position>s->seek_limit) return ATARI8_VGM_LIMIT;
    Atari8Vgm next=*s;
    if (position<next.position || next.terminal!=ATARI8_VGM_OK)
        if (!reset(&next,s->pcm.rate)) return ATARI8_VGM_UNSUPPORTED;
    int16_t out[2];
    while (next.position<position) {
        Atari8VgmResult r=atari8_vgm_next(&next,out);
        if (r!=ATARI8_VGM_OK) return r;
    }
    next.terminal=ATARI8_VGM_OK; *s=next; return ATARI8_VGM_OK;
}
