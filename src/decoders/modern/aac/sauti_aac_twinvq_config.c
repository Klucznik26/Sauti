/* ER TwinVQ ASC metadata, ISO/IEC 14496-3 1.6.2.1 and 4.4.1.
 * This does not select or enable an audio payload decoder. */
#include "sauti_aac_twinvq.h"
#include <string.h>

static int config_read(const uint8_t *data,size_t bits,size_t *pos,unsigned width,unsigned *out){
    if(*pos>bits||width>bits-*pos)return 0;
    unsigned value=0;
    for(unsigned i=0;i<width;i++,(*pos)++)value=(value<<1)|((data[*pos/8u]>>(7u-*pos%8u))&1u);
    *out=value;return 1;
}
int sauti_aac_twinvq_er_asc_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    SautiAacTwinVqErConfig *out){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    if(!data||!cursor||!out||*cursor>bit_count)return 0;
    size_t pos=*cursor;unsigned aot,index,channels,flag,depends,ext3;
    SautiAacTwinVqErConfig c;memset(&c,0,sizeof c);c.start_bit=pos;
#define READ(width,field) do{if(!config_read(data,bit_count,&pos,width,&field))return 0;}while(0)
    READ(5,aot);
    if(aot==31u){READ(6,aot);aot+=32u;}
    if(aot!=21u)return -1;
    READ(4,index);
    if(index==15u){
        unsigned rate;READ(24,rate);if(!rate)return 0;
        for(index=0;index<13u&&rates[index]!=rate;index++){}
        if(index==13u)return -1;
    }else if(index>=13u)return 0;
    READ(4,channels);if(channels>=8u)return 0;
    if(!channels||channels>2u)return -1;
    c.rate_index=index;c.sample_rate=rates[index];c.channels=channels;
    READ(1,flag);c.frame_samples=flag?960u:1024u;
    READ(1,depends);
    if(depends){unsigned delay;READ(14,delay);return -1;}
    READ(1,c.extension);
    /* AOT 21 has neither layerNr nor AAC resilience flags here. */
    if(c.extension){READ(1,ext3);if(ext3)return -1;}
    READ(2,c.ep_config);c.core_bits=pos;
    if(c.ep_config>=2u){
        if(!sauti_aac_ep_config_parse(data,bit_count,&pos,&c.protection,NULL,0,NULL,0))return 0;
        if(c.ep_config==3u){READ(1,c.direct_mapping);if(!c.direct_mapping)return -1;}
    }
#undef READ
    c.bits=pos;*out=c;*cursor=pos;return 1;
}
