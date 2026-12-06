#include "sauti_aac_ep.h"
#include <string.h>
static int read_bits(const uint8_t *data,size_t bits,size_t *pos,unsigned width,unsigned *out){
    if(*pos>bits||width>bits-*pos)return 0;
    unsigned value=0;
    for(unsigned i=0;i<width;i++){value=(value<<1)|((data[*pos/8u]>>(7u-*pos%8u))&1u);(*pos)++;}
    *out=value;return 1;
}
static int scan(const uint8_t *data,size_t bits,size_t start,SautiAacEpConfig *out,SautiAacEpSet *sets,SautiAacEpClass *classes){
    SautiAacEpConfig c;size_t pos=start;memset(&c,0,sizeof c);c.start_bit=start;
#define READ(n,field) do{if(!read_bits(data,bits,&pos,(n),&(field)))return 0;}while(0)
    READ(8,c.set_count);READ(2,c.interleave);READ(3,c.bit_stuffing);READ(3,c.concatenated_frames);
    if(c.interleave==3u||c.bit_stuffing>1u||!c.concatenated_frames)return 0;
    for(unsigned i=0;i<c.set_count;i++){
        SautiAacEpSet set;memset(&set,0,sizeof set);set.first_class=c.class_count;
        READ(6,set.class_count);
        for(unsigned j=0;j<set.class_count;j++){
            SautiAacEpClass cl;memset(&cl,0,sizeof cl);cl.output_order=j;
            READ(1,cl.length_escape);READ(1,cl.rate_escape);READ(1,cl.crclen_escape);
            if(c.concatenated_frames!=1u)READ(1,cl.concatenate);
            READ(2,cl.fec_type);if(cl.fec_type==3u)return 0;
            if(!cl.fec_type)READ(1,cl.termination);
            if(c.interleave==2u)READ(2,cl.interleave);
            if(cl.fec_type&&cl.interleave==2u)return 0;
            READ(1,cl.optional);
            if(cl.length_escape)READ(4,cl.length_bits);else READ(16,cl.length);
            if(!cl.rate_escape){READ(cl.fec_type?7u:5u,cl.rate);if(!cl.fec_type&&cl.rate>24u)return 0;}
            if(!cl.crclen_escape){READ(5,cl.crc);if(cl.crc>18u)return 0;}
            if(classes)classes[c.class_count+j]=cl;
        }
        READ(1,set.reordered);
        if(set.reordered)for(unsigned j=0;j<set.class_count;j++){
            unsigned order;READ(6,order);
            if(classes)classes[c.class_count+j].output_order=order;
        }
        c.class_count+=set.class_count;if(sets)sets[i]=set;
    }
    READ(1,c.header_protection);
    if(c.header_protection){READ(5,c.header_rate);READ(5,c.header_crc);if(c.header_rate>24u||c.header_crc>18u)return 0;}
    READ(7,c.rs_capability);
#undef READ
    c.bits=pos;*out=c;return 1;
}
int sauti_aac_ep_config_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    SautiAacEpConfig *out,SautiAacEpSet *sets,size_t set_capacity,SautiAacEpClass *classes,size_t class_capacity){
    SautiAacEpConfig c;
    if(!data||!cursor||!out||*cursor>bit_count||
       ((sets==NULL)!=(classes==NULL))||(!sets&&(set_capacity||class_capacity))||
       !scan(data,bit_count,*cursor,&c,NULL,NULL))return 0;
    if(sets){
        if(set_capacity<c.set_count||class_capacity<c.class_count)return 0;
        /* Validation precedes any writes to caller arrays. With stable,
         * nonoverlapping input the second traversal cannot fail. */
        if(!scan(data,bit_count,*cursor,&c,sets,classes))return 0;
    }
    *out=c;*cursor=c.bits;return 1;
}

int sauti_aac_ep_crc_width(unsigned escape,unsigned selector,unsigned *width){
    static const unsigned in_band[8]={0,6,8,10,12,14,16,32};
    if(!width||escape>1u||selector>(escape?7u:18u))return 0;
    *width=escape?in_band[selector]:selector<=16u?selector:selector==17u?24u:32u;return 1;
}
static int crc_parameters(unsigned width,uint32_t *mask,uint32_t *polynomial){
    /* Lower coefficients, highest term implicit; ISO 1.8.4.5 + Cor.1:2002. */
    static const uint32_t polynomials[19]={0,0x1,0x3,0x3,0xd,0x15,0x2f,0x45,0x7,
        0x127,0x233,0x41b,0x80f,0x10f5,0x202d,0x4cc5,0x1021,0x800063,0x04c11db7};
    unsigned index;
    if(width<=16u)index=width;else if(width==24u)index=17u;else if(width==32u)index=18u;else return 0;
    *mask=width==32u?UINT32_MAX:((UINT32_C(1)<<width)-1u);
    *polynomial=polynomials[index];return 1;
}
int sauti_aac_ep_crc_init(SautiAacEpCrc *state,unsigned width){
    uint32_t mask,polynomial;
    if(!state||!crc_parameters(width,&mask,&polynomial))return 0;
    state->width=width;state->remainder=0;return 1;
}
int sauti_aac_ep_crc_update(SautiAacEpCrc *state,const uint8_t *data,size_t bit_count,size_t start,size_t length){
    uint32_t mask,polynomial;
    if(!state||(!data&&length)||start>bit_count||length>bit_count-start||
       !crc_parameters(state->width,&mask,&polynomial)||(state->remainder&~mask))return 0;
    uint32_t remainder=state->remainder;
    if(state->width)for(size_t i=0;i<length;i++){
        size_t bit=start+i;
        unsigned feedback=(remainder>>(state->width-1u))^((data[bit/8u]>>(7u-bit%8u))&1u);
        remainder=(remainder<<1)&mask;
        if(feedback&1u)remainder^=polynomial;
    }
    state->remainder=remainder;return 1;
}
int sauti_aac_ep_crc_verify(const uint8_t *data,size_t bit_count,size_t start,size_t payload_bits,unsigned width,int *valid){
    SautiAacEpCrc c;
    if(!valid||start>bit_count||payload_bits>bit_count-start||width>bit_count-start-payload_bits||
       (!data&&(payload_bits||width))||!sauti_aac_ep_crc_init(&c,width)||
       !sauti_aac_ep_crc_update(&c,data,bit_count,start,payload_bits))return 0;
    uint32_t expected=0;
    for(unsigned i=0;i<width;i++){
        size_t bit=start+payload_bits+i;
        expected=(expected<<1)|((data[bit/8u]>>(7u-bit%8u))&1u);
    }
    *valid=expected==(c.remainder^(width==32u?UINT32_MAX:((UINT32_C(1)<<width)-1u)));return 1;
}

/* Generator polynomials include their leading term. Golay's spurious x^3
 * in the 2001 edition is removed by Cor.1:2002, subclause 1.8.4.3. */
static int header_parameters(unsigned bits,unsigned *parity,unsigned *radius,uint32_t *polynomial){
    if(bits<3u||bits>16u)return 0;
    if(bits<=4u){*parity=3;*radius=1;*polynomial=0xb;}
    else if(bits<=7u){*parity=8;*radius=2;*polynomial=0x1d1;}
    else if(bits<=12u){*parity=11;*radius=3;*polynomial=0xae3;}
    else {*parity=15;*radius=3;*polynomial=0x8faf;}
    return 1;
}
int sauti_aac_ep_header_code(unsigned information_bits,unsigned *code_bits,unsigned *radius){
    unsigned parity,t;uint32_t polynomial;
    if(!code_bits||!radius||code_bits==radius||
       !header_parameters(information_bits,&parity,&t,&polynomial))return 0;
    *code_bits=information_bits+parity;*radius=t;return 1;
}
static uint32_t header_syndrome(uint32_t word,unsigned bits,unsigned parity,uint32_t polynomial){
    for(unsigned i=bits;i>parity;i--)if(word&(UINT32_C(1)<<(i-1u)))word^=polynomial<<(i-1u-parity);
    return word;
}
int sauti_aac_ep_header_decode(unsigned information_bits,uint32_t codeword,
    uint32_t *information,unsigned *corrected_bits){
    unsigned parity,t;uint32_t polynomial;
    if(!information||!corrected_bits||(void *)information==(void *)corrected_bits||
       !header_parameters(information_bits,&parity,&t,&polynomial))return -1;
    unsigned n=information_bits+parity;
    if(codeword>>n)return -1;
    uint32_t target=header_syndrome(codeword,n,parity,polynomial),error=0,single[31];
    unsigned corrected=0;
    if(target){
        /* Enumerate bounded-weight error syndromes, not candidate messages.
         * At most 4991 nonzero patterns; a 31-entry local table suffices.
         * Searching only transmitted bits enforces shortening automatically. */
        for(unsigned i=0;i<n;i++)single[i]=header_syndrome(UINT32_C(1)<<i,n,parity,polynomial);
        for(unsigned i=0;i<n;i++)if(single[i]==target){error=UINT32_C(1)<<i;corrected=1;goto found;}
        if(t>=2u)for(unsigned i=0;i<n;i++)for(unsigned j=i+1u;j<n;j++)
            if((single[i]^single[j])==target){error=(UINT32_C(1)<<i)|(UINT32_C(1)<<j);corrected=2;goto found;}
        if(t>=3u)for(unsigned i=0;i<n;i++)for(unsigned j=i+1u;j<n;j++)for(unsigned k=j+1u;k<n;k++)
            if((single[i]^single[j]^single[k])==target){error=(UINT32_C(1)<<i)|(UINT32_C(1)<<j)|(UINT32_C(1)<<k);corrected=3;goto found;}
        return 0;
    }
found:
    *information=(codeword^error)>>parity;*corrected_bits=corrected;return 1;
}
