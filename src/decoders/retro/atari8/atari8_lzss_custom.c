/* Independent custom token decoder; external compressor is only an oracle. */
#include "atari8_lzss_custom.h"
#include <string.h>
bool atari8_lzss_custom_profile(Atari8LzssCustomProfile *out,unsigned offset,unsigned length,unsigned minimum)
{
    if(!out||offset>12||length<2||length>16||minimum<1||minimum>16||offset+length>16)return false;
    unsigned total=offset+length,wire=total<=8?8:total<=12?12:16;
    if(wire==12&&offset>8)return false;
    Atari8LzssCustomProfile p={(uint16_t)(1u<<offset),(uint8_t)offset,(uint8_t)length,(uint8_t)minimum,(uint8_t)wire};
    *out=p;return true;
}
Atari8Lzss16Result atari8_lzss_custom_open(Atari8LzssCustom *s,const uint8_t *data,size_t size,
    uint64_t limit,const Atari8LzssCustomProfile *p,bool legacy,uint8_t *history,size_t capacity)
{
    Atari8LzssCustomProfile checked;
    if(!s||!data||!p||!history||!limit||size<(legacy?1u:10u)||
       !atari8_lzss_custom_profile(&checked,p->offset_bits,p->length_bits,p->min_match)||
       p->window!=checked.window||p->wire_bits!=checked.wire_bits||capacity<9u*p->window)return ATARI8_LZSS16_BAD_FORMAT;
    Atari8LzssCustom next={0};next.data=data;next.size=size;next.offset=1;next.history=history;
    next.frame_limit=limit;next.profile=checked;next.legacy=legacy;next.skip=data[0];
    for(int reg=8;reg>=0;--reg){
        if(legacy&&(!reg||!(next.skip&(1u<<(8-reg)))))continue;
        if(next.offset==size)return ATARI8_LZSS16_BAD_FORMAT;
        next.values[reg]=data[next.offset++];
    }
    if(!legacy){
        for(unsigned reg=0;reg<9;++reg)history[reg*p->window+p->window-1u]=next.values[reg];
        next.history_size=1;
    }
    *s=next;return ATARI8_LZSS16_OK;
}
static bool byte(Atari8LzssCustom *s,uint8_t *out)
{if(s->offset>=s->size)return false;*out=s->data[s->offset++];return true;}
Atari8Lzss16Result atari8_lzss_custom_set_frames(Atari8LzssCustom *s,uint64_t frames)
{
    if(!s||!s->data||s->frames||s->terminal!=ATARI8_LZSS16_OK||!frames||frames>s->frame_limit)return ATARI8_LZSS16_BAD_FORMAT;
    s->expected_frames=frames;return ATARI8_LZSS16_OK;
}
static bool decode(Atari8LzssCustom *s)
{
    unsigned mask=s->profile.window-1u;
    for(int reg=8;reg>=0;--reg){
        if(reg&&(s->skip&(1u<<(8-reg))))continue;
        if(!s->remaining[reg]){
            if(!s->flag_mask){if(!byte(s,&s->flags))return false;s->flag_mask=1;}
            bool literal=(s->flags&s->flag_mask)!=0;s->flag_mask=(uint8_t)(s->flag_mask<<1);
            uint8_t first;if(!byte(s,&first))return false;
            if(literal){s->values[reg]=first;continue;}
            uint32_t word=first;
            if(s->profile.wire_bits==16){uint8_t high;if(!byte(s,&high))return false;word|=(uint32_t)high<<8;}
            else if(s->profile.wire_bits==12){
                unsigned nibble;
                if(s->half_pending){nibble=s->half_byte;s->half_pending=false;}
                else{uint8_t pair;if(!byte(s,&pair))return false;nibble=pair&15u;s->half_byte=pair>>4;s->half_pending=true;}
                word|=(uint32_t)nibble<<8;
            }
            Atari8LzssCustomMatch match;
            if(!sauti_lzss_custom_match(&match,word,s->profile.offset_bits,s->profile.length_bits,s->profile.min_match))return false;
            s->source[reg]=match.position;s->remaining[reg]=match.length;
        }
        s->source[reg]=(uint16_t)((s->source[reg]+1u)&mask);
        unsigned distance=(s->cursor-s->source[reg])&mask;if(!distance)distance=s->profile.window;
        if(distance>s->history_size)return false;
        s->values[reg]=s->history[reg*s->profile.window+s->source[reg]];--s->remaining[reg];
    }
    s->cursor=(uint16_t)((s->cursor+1u)&mask);
    if(s->history_size<s->profile.window)++s->history_size;
    if(!s->expected_frames&&s->offset==s->size)
        for(unsigned reg=0;reg<9;++reg)if(s->remaining[reg])return false;
    return true;
}
Atari8Lzss16Result atari8_lzss_custom_next(Atari8LzssCustom *s,uint8_t values[9])
{
    if(!s||!values||!s->data||!s->history)return ATARI8_LZSS16_BAD_FORMAT;
    if(s->terminal!=ATARI8_LZSS16_OK)return s->terminal;
    if((s->expected_frames&&s->frames==s->expected_frames)||(!s->expected_frames&&s->frames&&s->offset==s->size))return s->terminal=ATARI8_LZSS16_EOF;
    if(s->frames==s->frame_limit)return s->terminal=ATARI8_LZSS16_LIMIT;
    Atari8LzssCustom next=*s;bool decoded=next.frames||next.legacy;
    if(decoded&&!decode(&next))return s->terminal=ATARI8_LZSS16_BAD_FORMAT;
    ++next.frames;
    if(next.expected_frames&&next.frames==next.expected_frames){
        if(next.offset!=next.size)return s->terminal=ATARI8_LZSS16_BAD_FORMAT;
        for(unsigned reg=0;reg<9;++reg)if(next.remaining[reg])return s->terminal=ATARI8_LZSS16_BAD_FORMAT;
    }
    /* Only nine history cells can change in one frame. Commit after every
     * token/bound/EOF check; no 36 KiB history copy per frame is needed. */
    if(decoded)for(unsigned reg=0;reg<9;++reg)
        if(!reg||!(s->skip&(1u<<(8-reg))))s->history[reg*s->profile.window+s->cursor]=next.values[reg];
    *s=next;memcpy(values,s->values,9);return ATARI8_LZSS16_OK;
}
