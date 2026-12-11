#include "../decoders/retro/atari8/atari8_mpt_load.h"
void sauti_mpt_relocate_words(uint8_t *p,size_t count,uint16_t delta)
{
    for(size_t i=0;i<count;++i,p+=2){
        uint16_t value=(uint16_t)(p[0]|((unsigned)p[1]<<8));
        if(value){value=(uint16_t)(value+delta);p[0]=(uint8_t)value;p[1]=(uint8_t)(value>>8);}
    }
}
