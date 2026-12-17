/* Independent scalar counterpart for the new custom-profile NASM kernel. */
#include "../decoders/retro/atari8/atari8_lzss_custom.h"
bool sauti_lzss_custom_match(Atari8LzssCustomMatch *out,uint32_t word,
    unsigned offset,unsigned length,unsigned minimum)
{
    if(!out||offset>12||length<2||length>16||minimum<1||minimum>16||offset+length>16)return false;
    unsigned total=offset+length,position,code,max_length=1u<<length;
    if(total<=8){
        if(word>255)return false;
        position=word>>length;code=word&(max_length-1u);
        if(position>=(1u<<offset))return false;
    }else if(total<=12){
        if(offset>8||word>4095)return false;
        unsigned low=8u-offset;
        position=(word&255u)>>low;
        code=(word&((1u<<low)-1u))|((word>>8)<<low);
        if(code>=max_length)return false;
    }else{
        if(word>65535)return false;
        position=word&((1u<<offset)-1u);code=word>>offset;
        if(!code){if(total!=16)return false;code=max_length;}
        if(code>max_length)return false;
        --code;
    }
    out->position=(uint16_t)position;out->length=code+minimum;return true;
}
