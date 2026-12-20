#ifndef MPT_MD2_ORDER_BOUNDARY_ORACLE_H
#define MPT_MD2_ORDER_BOUNDARY_ORACLE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Independent raw-file boundary check, following ASAP ParseMptSong's
 * distinction between a jump-only cycle and a time-progressing pattern.
 * No native parser, sequence state or order kernel supplies the answer.
 * raw_order is the original player's byte cursor, not a position index. */
static bool md2_reference_jump_cycle(const uint8_t *data,size_t size,unsigned raw_order)
{
    if(!data||size<0x1ccu||(raw_order&1u)||raw_order>254u)return false;
    unsigned load=data[2]|(unsigned)data[3]<<8;
    unsigned first=data[0x1c6]|(unsigned)data[0x1ca]<<8;
    unsigned last=data[0x1c7]|(unsigned)data[0x1cb]<<8;
    if(first<load||last<first)return false;
    size_t offset=6u+first-load;
    unsigned logical=last-first,position=raw_order/2u;
    bool seen[128]={false};
    for(;;){
        unsigned pair=position*2u;
        if(position>=128u||pair+1u>=logical)return false;
        if(seen[position])return true;
        seen[position]=true;
        if(offset>size||pair+1u>=size-offset)return false;
        unsigned pattern=data[offset+pair],argument=data[offset+pair+1u];
        if(pattern!=0xffu||argument>=128u)return false;
        position=argument;
    }
}
#endif
