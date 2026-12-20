#ifndef ATARI8_MPT_FINITE_REFERENCE_H
#define ATARI8_MPT_FINITE_REFERENCE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Test-only raw load-segment oracle. Track pointers come from file bytes,
 * and cursor from original player RAM; no native parser/order result.
 * Merely locates a reserved token: caller must also establish a completed
 * PLAY prefix and the exact pre-order boundary. This is not a guest STOP. */
static inline bool atari8_mpt_reference_reserved_track0(const uint8_t *data,
    size_t size,unsigned cursor)
{
    if(!data||size<0x1ccu||(cursor&1u)||cursor>254u)return false;
    unsigned load=data[2]|(unsigned)data[3]<<8;
    unsigned first=data[0x1c6]|(unsigned)data[0x1ca]<<8;
    unsigned last=data[0x1c7]|(unsigned)data[0x1cb]<<8;
    if(first<load||last<first)return false;
    size_t offset=6u+first-load;
    unsigned position=cursor/2u;
    bool seen[128]={false};
    for(;;){
        unsigned pair=position*2u;
        if(position>=128u||seen[position]||pair+1u>=last-first||
           offset>size||pair+1u>=size-offset)return false;
        seen[position]=true;
        unsigned pattern=data[offset+pair],argument=data[offset+pair+1u];
        if(pattern>=64u&&pattern<254u)return true;
        if(pattern!=255u||argument>=128u)return false;
        position=argument;
    }
}
#endif
