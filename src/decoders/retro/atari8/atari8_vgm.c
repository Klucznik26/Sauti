/* VGM wire reference: vgmrips/vgmplay-legacy VGMPlay/vgmspec171.txt.
 * Independent implementation; common Sauti POKEY/PCM, no reference code. */
#include "atari8_vgm.h"
#include <string.h>
#include <math.h>

static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
/* Header bytes overlapped by command data or the extra header are zero.
 * Retain a field's present low bytes even when its high bytes overlap. */
static uint32_t field(const uint8_t *p,size_t header,size_t offset)
{
    if (offset>=header) return 0;
    size_t count=header-offset; if (count>4) count=4;
    uint32_t value=0;
    for (size_t i=0;i<count;++i) value|=(uint32_t)p[offset+i]<<(i*8);
    return value;
}

/* Lists have independent offsets relative to their pointer fields. Validate
 * the entire list, including unused chip entries, before reading any entry. */
static Atari8VgmResult extra_table(const uint8_t *p,size_t start,size_t pointer,
    size_t width,size_t *table,unsigned *count)
{
    uint32_t rel=le32(p+pointer);
    *table=0; *count=0;
    if (!rel) return ATARI8_VGM_OK;
    uint64_t pos=(uint64_t)pointer+rel;
    if (pos>=start) return ATARI8_VGM_BAD_FORMAT;
    unsigned n=p[(size_t)pos++];
    if ((uint64_t)n*width>start-pos) return ATARI8_VGM_BAD_FORMAT;
    *table=(size_t)pos; *count=n;
    return ATARI8_VGM_OK;
}
static Atari8VgmResult extra_header(const uint8_t *p,Atari8VgmInfo *info,size_t *header)
{
    uint32_t rel=field(p,info->start,0xbc);
    *header=info->start;
    if (!rel) return ATARI8_VGM_OK;
    if (info->version<0x170) return ATARI8_VGM_UNSUPPORTED;
    uint64_t x=(uint64_t)0xbc+rel;
    if (x<0xc0 || x>info->start || info->start-x<4) return ATARI8_VGM_BAD_FORMAT;
    size_t base=(size_t)x; uint32_t size=le32(p+base);
    if (size<4 || size>info->start-base) return ATARI8_VGM_BAD_FORMAT;
    *header=base;
    for (unsigned kind=0;kind<2;++kind) {
        if (size<(kind?12u:8u)) continue;
        size_t table; unsigned count;
        Atari8VgmResult r=extra_table(p,info->start,base+4u+4u*kind,
            kind?4u:5u,&table,&count);
        if (r!=ATARI8_VGM_OK) return r;
        bool seen[2]={false,false};
        for (unsigned i=0;i<count;++i) {
            const uint8_t *entry=p+table+i*(kind?4u:5u);
            if (entry[0]!=0x1e) continue; /* POKEY, no linked subdevice. */
            if (!kind) {
                if (!info->dual_pokey || seen[1]) continue;
                uint32_t clock=le32(entry+1);
                if (clock&0x80000000u) return ATARI8_VGM_UNSUPPORTED;
                clock&=0x3fffffffu;
                if (clock<192000 || clock>20000000) return ATARI8_VGM_UNSUPPORTED;
                info->second_clock_hz=clock; seen[1]=true;
            } else {
                unsigned chip=entry[1]&1u;
                if ((chip && !info->dual_pokey) || seen[chip]) continue;
                unsigned value=entry[2]|(unsigned)entry[3]<<8;
                unsigned base_volume=info->dual_pokey?128u:256u;
                info->chip_volume[chip]=(uint16_t)(value&0x8000u ?
                    (base_volume*(value&0x7fffu)+128u)>>8 : value);
                seen[chip]=true;
            }
        }
    }
    return ATARI8_VGM_OK;
}

/* Decode bounded POKEY/timing commands and skip only version-defined
 * reserved ranges. Other chip/undefined commands remain unsupported. */
static Atari8VgmResult command(const Atari8VgmInfo *info,size_t *pos,
    uint32_t *wait,unsigned *address,uint8_t *value)
{
    if (*pos>=info->end) return ATARI8_VGM_BAD_FORMAT;
    const uint8_t *p=info->data; uint8_t op=p[(*pos)++];
    *wait=0; *address=0;
    if (op==0x00) return ATARI8_VGM_OK; /* Defined one-byte NOP, no time/write. */
    if (op==0x66) return ATARI8_VGM_EOF;
    if (op==0x67) {
        /* POKEY has no data-bank consumer. Skip opaque blocks without
         * interpreting payload bytes as commands or allocating a bank.
         * Bit 31 identifies the second ROM/RAM chip, not payload size. */
        if (info->end-*pos<6u || p[*pos]!=0x66) return ATARI8_VGM_BAD_FORMAT;
        uint32_t length=le32(p+*pos+2u)&UINT32_C(0x7fffffff);
        *pos+=6u;
        if (length>info->end-*pos) return ATARI8_VGM_BAD_FORMAT;
        *pos+=length;
        return ATARI8_VGM_OK;
    }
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
    if (end>size || start<0xb3 || start>=end) return ATARI8_VGM_BAD_FORMAT;
    uint32_t clock=field(p,(size_t)start,0xb0);
    if (clock&0x80000000u) return ATARI8_VGM_UNSUPPORTED;
    bool dual=(clock&0x40000000u)!=0; clock&=0x3fffffffu;
    if (clock<192000 || clock>20000000) return ATARI8_VGM_UNSUPPORTED;
    Atari8VgmInfo info={.data=p,.start=(size_t)start,.end=(size_t)end,
        .clock_hz=clock,.second_clock_hz=dual?clock:0,.version=version,
        .dual_pokey=dual,.volume_modifier=p[0x7c],
        .chip_volume={dual?128:256,dual?128:0}};
    size_t header;
    Atari8VgmResult extra=extra_header(p,&info,&header);
    if (extra!=ATARI8_VGM_OK) return extra;
    static const unsigned clocks[]={0xc,0x10,0x2c,0x30,0x38,0x40,0x44,0x48,0x4c,
        0x50,0x54,0x58,0x5c,0x60,0x64,0x68,0x6c,0x70,0x74,0x80,0x84,0x88,0x8c,
        0x90,0x98,0x9c,0xa0,0xa4,0xa8,0xac,0xb4,0xb8,0xc0,0xc4,0xc8,0xcc,
        0xd0,0xd8,0xdc,0xe0};
    for (size_t i=0;i<sizeof clocks/sizeof clocks[0];++i)
        if (field(p,header,clocks[i])) return ATARI8_VGM_UNSUPPORTED;
    uint64_t loop=le32(p+0x1c);
    if (loop) {
        loop+=0x1c;
        if (loop<start || loop>=end) return ATARI8_VGM_BAD_FORMAT;
    }
    info.loop=(size_t)loop;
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
    s->core.pokey[0].clock_hz=s->info.clock_hz;
    s->core.pokey[1].clock_hz=s->info.second_clock_hz;
    s->offset=s->info.start;
    int modifier=s->info.volume_modifier;
    if(modifier>192)modifier-=256;
    if(modifier==-63)modifier=-64;
    s->gain=exp2((double)modifier/32.0);
    unsigned base=s->info.dual_pokey?128u:256u;
    for (unsigned chip=0;chip<2;++chip)
        s->lane_gain[chip]=s->gain*s->info.chip_volume[chip]/base;
    s->gain=s->lane_gain[0];
    s->separate=s->info.dual_pokey &&
        (s->info.clock_hz!=s->info.second_clock_hz ||
         s->info.chip_volume[0]!=s->info.chip_volume[1]);
    memset(s->lane,0,sizeof s->lane);
    if (s->separate) for (unsigned chip=0;chip<2;++chip) {
        s->lane[chip].offset=s->info.start;
        s->lane[chip].loops_left=s->extra_loops;
        if (!atari8_pcm_init_clock(&s->lane[chip].pcm,
            s->core.pokey[chip].clock_hz,rate,1,true)) return false;
        atari8_pcm_set_band_limited(&s->lane[chip].pcm,true);
    }
    s->ticks=s->cycle=s->until=s->position=0; s->terminal=ATARI8_VGM_OK;
    s->loops_left=s->extra_loops;
    s->length=s->infinite ? UINT64_MAX :
        (s->info.ticks+(uint64_t)s->extra_loops*s->info.loop_ticks)*rate/44100u;
    if (!atari8_pcm_init_clock(&s->pcm,s->info.clock_hz,rate,s->info.dual_pokey ? 2u : 1u,true)) return false;
    atari8_pcm_set_band_limited(&s->pcm,true); return true;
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
    s->lane[0].loops_left=s->lane[1].loops_left=loops;
    s->length=(s->info.ticks+(uint64_t)loops*s->info.loop_ticks)*s->pcm.rate/44100u;
    return ATARI8_VGM_OK;
}
Atari8VgmResult atari8_vgm_set_infinite(Atari8Vgm *s)
{
    if (!s || !s->info.data || s->position || s->cycle || s->offset!=s->info.start ||
        s->terminal!=ATARI8_VGM_OK) return ATARI8_VGM_BAD_FORMAT;
    if (!s->info.loop || !s->info.loop_ticks) return ATARI8_VGM_UNSUPPORTED;
    s->infinite=true; s->extra_loops=s->loops_left=0; s->length=UINT64_MAX;
    s->lane[0].loops_left=s->lane[1].loops_left=0;
    return ATARI8_VGM_OK;
}
/* No CPU couples VGM chips. Replay their common command timeline separately
 * so neither chip's oscillator or sample integrator is quantized to the
 * other clock. Native loops retain both independent filter histories. */
static Atari8VgmResult lane_next(Atari8Vgm *s,unsigned chip,int16_t *out)
{
    Atari8VgmLane *lane=&s->lane[chip];
    uint32_t clock=s->core.pokey[chip].clock_hz;
    for (;;) {
        while (lane->cycle==lane->until) {
            uint32_t wait; unsigned address; uint8_t value=0;
            Atari8VgmResult r=command(&s->info,&lane->offset,&wait,&address,&value);
            if (r==ATARI8_VGM_EOF && (s->infinite || lane->loops_left)) {
                if (!s->infinite) --lane->loops_left;
                lane->offset=s->info.loop; continue;
            }
            if (r!=ATARI8_VGM_OK) return r;
            if (address && ((address>>4)&1u)==chip &&
                !atari8_core_write(&s->core,(uint16_t)address,value))
                return ATARI8_VGM_UNSUPPORTED;
            if (lane->ticks>(UINT64_MAX-44099u)/clock-wait) return ATARI8_VGM_LIMIT;
            lane->ticks+=wait;
            lane->until=(lane->ticks*clock+44099u)/44100u;
        }
        uint16_t analog[2]={atari8_pcm_pokey_dac(&s->core.pokey[chip]),0}; int16_t frame[2];
        bool ready=atari8_pcm_feed_u16_gain(&lane->pcm,analog,s->lane_gain[chip],frame);
        atari8_pokey_step(&s->core.pokey[chip],1); ++lane->cycle;
        if (ready) { *out=frame[0]; return ATARI8_VGM_OK; }
    }
}
Atari8VgmResult atari8_vgm_next(Atari8Vgm *s,int16_t out[2])
{
    if (!s || !out || !s->info.data) return ATARI8_VGM_BAD_FORMAT;
    if (s->terminal!=ATARI8_VGM_OK) return s->terminal;
    if (s->position==s->length) { s->terminal=ATARI8_VGM_EOF; return s->terminal; }
    if (s->separate) {
        int16_t frame[2];
        for (unsigned chip=0;chip<2;++chip) {
            Atari8VgmResult r=lane_next(s,chip,&frame[chip]);
            if (r!=ATARI8_VGM_OK) { s->terminal=r; return r; }
        }
        memcpy(out,frame,sizeof frame); ++s->position;
        return ATARI8_VGM_OK;
    }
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
        uint16_t analog[2]={atari8_pcm_pokey_dac(&s->core.pokey[0]),s->info.dual_pokey ? atari8_pcm_pokey_dac(&s->core.pokey[1]) : 0};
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
