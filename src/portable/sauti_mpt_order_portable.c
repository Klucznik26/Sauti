/* Portable equivalent/reference for the independent NASM order resolver. */
#include "../decoders/retro/atari8/atari8_mpt_order_kernel.h"
Atari8MptResult sauti_mpt_order(Atari8MptChannel *s,const uint8_t *p,
    size_t physical,size_t logical,bool padded,uint8_t io[2])
{
    unsigned position=io[0];
    if (position>=128) return ATARI8_MPT_BAD_FORMAT;
    bool seen[128]={false};
    for (;;) {
        if (seen[position]) return ATARI8_MPT_LIMIT;
        seen[position]=true;
        if (position>=logical/2) return ATARI8_MPT_BAD_FORMAT;
        unsigned offset=position*2;
        if (padded && offset>=physical) { io[1]=1; return ATARI8_MPT_OK; }
        if (offset+1u>=physical) return ATARI8_MPT_OUT_OF_RANGE;
        if (!p) return ATARI8_MPT_BAD_FORMAT;
        uint8_t pattern=p[offset],argument=p[offset+1];
        if (pattern==0xfe || (pattern==0xff && argument>=128)) {
            io[1]=1; return ATARI8_MPT_OK;
        }
        if (pattern==0xff) { position=argument; continue; }
        if (pattern>=64) return ATARI8_MPT_UNSUPPORTED;
        s->pattern=pattern; s->transpose=argument; s->order_position=(uint8_t)position;
        s->offset=s->skip=0; io[0]=(uint8_t)position; io[1]=0;
        return ATARI8_MPT_OK;
    }
}
