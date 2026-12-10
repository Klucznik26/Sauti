/* Independent bounded gzip/DEFLATE decoder. Numeric code alphabets and
 * framing from RFC 1951/1952; no external implementation is linked/copied. */
#include "atari8_vgz.h"
#include <stdbool.h>
#include <string.h>
typedef struct {
    const uint8_t *data;size_t size,pos;
    uint8_t hold,left;Atari8VgzResult error;
} Bits;
typedef struct { uint16_t count[16],symbol[288];unsigned max; } Huff;
typedef struct {
    uint8_t *out,*work;size_t capacity,limit,total,member;
    uint32_t crc;Atari8VgzResult error;
} Output;
static unsigned bits(Bits *s,unsigned n)
{
    unsigned value=0;
    for(unsigned i=0;i<n;i++){
        if(!s->left){
            if(s->pos==s->size){s->error=ATARI8_VGZ_TRUNCATED;return 0;}
            s->hold=s->data[s->pos++];s->left=8;
        }
        value|=(unsigned)(s->hold&1u)<<i;s->hold>>=1;--s->left;
    }
    return value;
}
static bool build(Huff *h,const uint8_t *lengths,unsigned n,bool single,bool empty)
{
    memset(h,0,sizeof *h);unsigned used=0;int left=1;
    for(unsigned i=0;i<n;i++){
        unsigned len=lengths[i];if(len>15)return false;
        if(len){h->count[len]++;used++;if(len>h->max)h->max=len;}
    }
    if(!used)return empty;
    for(unsigned len=1;len<=15;len++){left=left*2-h->count[len];if(left<0)return false;}
    if(left && !(single&&used==1&&h->count[1]==1))return false;
    unsigned offset[16]={0};for(unsigned len=1;len<15;len++)offset[len+1]=offset[len]+h->count[len];
    for(unsigned i=0;i<n;i++)if(lengths[i])h->symbol[offset[lengths[i]]++]=(uint16_t)i;
    return true;
}
static int symbol(Bits *s,const Huff *h)
{
    unsigned code=0,first=0,index=0;
    for(unsigned len=1;len<=h->max;len++){
        code=(code<<1)|bits(s,1);if(s->error)return -1;
        if(code>=first && code-first<h->count[len])return h->symbol[index+code-first];
        index+=h->count[len];first=(first+h->count[len])<<1;
    }
    s->error=ATARI8_VGZ_BAD_FORMAT;return -1;
}
static uint32_t crc_byte(uint32_t crc,uint8_t byte)
{
    crc^=byte;
    for(unsigned i=0;i<8;i++)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    return crc;
}
static bool emit(Output *s,uint8_t byte)
{
    if(s->total==s->limit || (s->out&&s->total==s->capacity)){
        s->error=ATARI8_VGZ_LIMIT;return false;
    }
    if(s->out)s->out[s->total]=byte;
    s->work[s->total&32767u]=byte;s->crc=crc_byte(s->crc,byte);
    ++s->total;++s->member;return true;
}
static bool tables(Bits *s,unsigned type,Huff *lit,Huff *dist)
{
    uint8_t lengths[320]={0};
    if(type==1){
        for(unsigned i=0;i<288;i++)lengths[i]=(uint8_t)(i<144?8:i<256?9:i<280?7:8);
        if(!build(lit,lengths,288,false,false))return false;
        memset(lengths,5,32);return build(dist,lengths,32,false,false);
    }
    unsigned nl=257u+bits(s,5),nd=1u+bits(s,5),nc=4u+bits(s,4);
    if(s->error||nl>286u)return false;
    static const uint8_t order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    uint8_t code_lengths[19]={0};for(unsigned i=0;i<nc;i++)code_lengths[order[i]]=(uint8_t)bits(s,3);
    Huff code;if(s->error||!build(&code,code_lengths,19,false,false))return false;
    unsigned i=0,total=nl+nd;
    while(i<total){
        int v=symbol(s,&code);if(v<0)return false;
        if(v<16){lengths[i++]=(uint8_t)v;continue;}
        unsigned repeat;uint8_t value=0;
        if(v==16){if(!i)return false;value=lengths[i-1];repeat=3u+bits(s,2);}
        else if(v==17)repeat=3u+bits(s,3);
        else repeat=11u+bits(s,7);
        if(s->error||repeat>total-i)return false;
        while(repeat--)lengths[i++]=value;
    }
    return lengths[256] && build(lit,lengths,nl,true,false) && build(dist,lengths+nl,nd,true,true);
}
static bool deflate(Bits *s,Output *out)
{
    static const uint16_t length_base[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t length_bits[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t distance_base[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t distance_bits[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    unsigned last;
    do{
        last=bits(s,1);unsigned type=bits(s,2);if(s->error)return false;
        if(type==0){
            s->left=0;unsigned n=bits(s,16),inverse=bits(s,16);
            if(s->error||((n^inverse)!=65535u))return false;
            while(n--){uint8_t b=(uint8_t)bits(s,8);if(s->error||!emit(out,b))return false;}
        }else{
            Huff lit,dist;if(type==3||!tables(s,type,&lit,&dist))return false;
            for(;;){
                int v=symbol(s,&lit);if(v<0)return false;
                if(v==256)break;
                if(v<256){if(!emit(out,(uint8_t)v))return false;continue;}
                if(v>285)return false;
                unsigned length=length_base[v-257]+bits(s,length_bits[v-257]);
                int d=symbol(s,&dist);if(d<0||d>=30)return false;
                unsigned distance=distance_base[d]+bits(s,distance_bits[d]);
                if(s->error||distance>out->member)return false;
                if(length>out->limit-out->total || (out->out&&length>out->capacity-out->total)){
                    out->error=ATARI8_VGZ_LIMIT;return false;
                }
                size_t start=out->total;
                sauti_vgz_match(out->work,start&32767u,distance,length);
                for(unsigned i=0;i<length;i++)if(!emit(out,out->work[(start+i)&32767u]))return false;
            }
        }
    }while(!last);
    s->left=0;return true;
}
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
Atari8VgzResult atari8_vgz_decode(const uint8_t *data,size_t size,
    uint8_t *out,size_t capacity,size_t limit,uint8_t *work,size_t work_size,size_t *written)
{
    if(!data||!work||work_size<ATARI8_VGZ_WORKSPACE||!written||(!out&&capacity))return ATARI8_VGZ_BAD_FORMAT;
    if(!size)return ATARI8_VGZ_TRUNCATED;
    Bits reader={data,size,0,0,0,ATARI8_VGZ_OK};Output output={out,work,capacity,limit,0,0,0,ATARI8_VGZ_OK};
    while(reader.pos<size){
        size_t start=reader.pos;if(size-start<10u)return ATARI8_VGZ_TRUNCATED;
        const uint8_t *h=data+start;unsigned flags=h[3];
        if(h[0]!=31||h[1]!=139||h[2]!=8||(flags&224u))return ATARI8_VGZ_BAD_FORMAT;
        reader.pos+=10;
        if(flags&4u){
            if(size-reader.pos<2)return ATARI8_VGZ_TRUNCATED;
            unsigned n=data[reader.pos]|(unsigned)data[reader.pos+1]<<8;reader.pos+=2;
            if(n>size-reader.pos)return ATARI8_VGZ_TRUNCATED;
            reader.pos+=n;
        }
        for(unsigned flag=8;flag<=16;flag*=2)if(flags&flag){
            while(reader.pos<size&&data[reader.pos])++reader.pos;
            if(reader.pos==size)return ATARI8_VGZ_TRUNCATED;
            ++reader.pos;
        }
        if(flags&2u){
            if(size-reader.pos<2)return ATARI8_VGZ_TRUNCATED;
            uint32_t crc=0xffffffffu;for(size_t i=start;i<reader.pos;i++)crc=crc_byte(crc,data[i]);
            unsigned stored=data[reader.pos]|(unsigned)data[reader.pos+1]<<8;
            if(((crc^0xffffffffu)&65535u)!=stored)return ATARI8_VGZ_BAD_FORMAT;
            reader.pos+=2;
        }
        output.member=0;output.crc=0xffffffffu;
        if(!deflate(&reader,&output))return output.error?output.error:reader.error?reader.error:ATARI8_VGZ_BAD_FORMAT;
        if(size-reader.pos<8u)return ATARI8_VGZ_TRUNCATED;
        if(le32(data+reader.pos)!=(output.crc^0xffffffffu)||le32(data+reader.pos+4)!=(uint32_t)output.member)
            return ATARI8_VGZ_BAD_FORMAT;
        reader.pos+=8;
    }
    *written=output.total;return ATARI8_VGZ_OK;
}
