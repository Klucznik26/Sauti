#include "atari8_lzss_pull.h"
#include <string.h>
Atari8LzssPullResult atari8_lzss_pull_open(Atari8LzssPull *s,uint64_t frames,
    uint64_t input_limit,unsigned bits,bool legacy,uint64_t expected)
{
    if(!s||!frames||!input_limit||input_limit==UINT64_MAX||expected>frames||(bits!=8&&bits!=12&&bits!=16))return ATARI8_LZSS_PULL_BAD_FORMAT;
    Atari8LzssPull next={0};next.frame_limit=frames;next.input_limit=input_limit;
    next.bits=bits;next.legacy=legacy;next.expected=expected;next.window=ATARI8_LZSS_PULL_WINDOW;*s=next;return ATARI8_LZSS_PULL_OK;
}
Atari8LzssPullResult atari8_lzss_pull_open_vuplayer(Atari8LzssPull *s,uint64_t frames,
    uint64_t input_limit,unsigned bits,unsigned channels,uint64_t expected)
{
    if(channels>2)return ATARI8_LZSS_PULL_BAD_FORMAT;
    Atari8LzssPullResult r=atari8_lzss_pull_open(s,frames,input_limit,bits,false,expected);
    if(r==ATARI8_LZSS_PULL_OK){s->vuplayer=true;s->channels=channels;s->window=ATARI8_LZSS_PULL_WINDOW_VUPLAYER;}
    return r;
}
static Atari8LzssPullResult fill(Atari8LzssPull *s,Atari8LzssPullRead read,void *context)
{
    size_t consumed=s->started?s->decoder.offset:0;
    if(consumed){memmove(s->bytes,s->bytes+consumed,s->used-consumed);s->used-=consumed;s->decoder.offset=0;}
    while(!s->eof&&s->used<s->window){
        uint8_t probe;bool limit=s->input_bytes==s->input_limit;
        size_t capacity=s->window-s->used;
        if(capacity>s->input_limit-s->input_bytes)capacity=(size_t)(s->input_limit-s->input_bytes);
        int64_t n=read(context,limit?&probe:s->bytes+s->used,limit?1u:capacity);
        if(n==-1)return ATARI8_LZSS_PULL_WOULD_BLOCK;
        if(n<0||(uint64_t)n>(limit?1u:capacity))return ATARI8_LZSS_PULL_IO;
        if(!n){s->eof=true;break;}
        if(limit){++s->input_bytes;return ATARI8_LZSS_PULL_LIMIT;}
        s->used+=(size_t)n;s->input_bytes+=(uint64_t)n;
    }
    return ATARI8_LZSS_PULL_OK;
}
Atari8LzssPullResult atari8_lzss_pull_next(Atari8LzssPull *s,
    Atari8LzssPullRead read,void *context,uint8_t *registers)
{
    if(!s||!read||!registers||!s->input_limit)return ATARI8_LZSS_PULL_BAD_FORMAT;
    if(s->terminal!=ATARI8_LZSS_PULL_OK)return s->terminal;
    Atari8LzssPullResult r=fill(s,read,context);
    if(r!=ATARI8_LZSS_PULL_OK){if(r!=ATARI8_LZSS_PULL_WOULD_BLOCK)s->terminal=r;return r;}
    if(!s->started){
        Atari8Lzss16Result opened=s->vuplayer?
            atari8_lzss16_open_vuplayer(&s->decoder,s->bytes,s->used,s->frame_limit,s->bits,s->channels):
            atari8_lzss16_open_version(&s->decoder,s->bytes,s->used,s->frame_limit,s->bits,s->legacy);
        if(opened!=ATARI8_LZSS16_OK){s->terminal=ATARI8_LZSS_PULL_BAD_FORMAT;return s->terminal;}
        if(s->expected&&atari8_lzss16_set_frames(&s->decoder,s->expected)!=ATARI8_LZSS16_OK){s->terminal=ATARI8_LZSS_PULL_BAD_FORMAT;return s->terminal;}
        s->started=true;
        r=fill(s,read,context);
        if(r!=ATARI8_LZSS_PULL_OK){if(r!=ATARI8_LZSS_PULL_WOULD_BLOCK)s->terminal=r;return r;}
    }
    s->decoder.data=s->bytes;s->decoder.size=s->used;
    Atari8Lzss16Result result=atari8_lzss16_next(&s->decoder,registers);
    switch(result){
    case ATARI8_LZSS16_OK:return ATARI8_LZSS_PULL_OK;
    case ATARI8_LZSS16_EOF:s->terminal=ATARI8_LZSS_PULL_EOF;break;
    case ATARI8_LZSS16_LIMIT:s->terminal=ATARI8_LZSS_PULL_LIMIT;break;
    default:s->terminal=ATARI8_LZSS_PULL_BAD_FORMAT;break;
    }
    return s->terminal;
}
