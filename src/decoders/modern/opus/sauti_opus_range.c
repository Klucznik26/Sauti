#include "sauti_opus_range.h"
#include <stdlib.h>
#include <string.h>

#define SYM_BITS 8u
#define SYM_MAX 255u
#define CODE_BITS 32
#define CODE_TOP (1u<<(CODE_BITS-1))
#define CODE_BOT (CODE_TOP>>SYM_BITS)
#define CODE_EXTRA ((CODE_BITS-2)%SYM_BITS+1)
#define UINT_BITS 8u

static int ilog32(uint32_t v){int n=0;while(v){++n;v>>=1;}return n;}

static int read_front(SautiOpusRange *rd){return rd->offs<rd->storage?rd->buf[rd->offs++]:0;}
static int read_back(SautiOpusRange *rd){return rd->end_offs<rd->storage?rd->buf[rd->storage-++rd->end_offs]:0;}

static void normalize(SautiOpusRange *rd){
    while(rd->rng<=CODE_BOT){
        rd->nbits_total+=SYM_BITS;
        rd->rng<<=SYM_BITS;
        int sym=rd->rem;
        rd->rem=read_front(rd);
        sym=(sym<<SYM_BITS|rd->rem)>>(SYM_BITS-CODE_EXTRA);
        rd->val=((rd->val<<SYM_BITS)+(SYM_MAX&~(unsigned)sym))&(CODE_TOP-1);
    }
}

void sauti_opus_range_init(SautiOpusRange *rd,const uint8_t *buf,uint32_t size){
    rd->buf=buf;
    rd->storage=size;
    rd->end_offs=0;
    rd->end_window=0;
    rd->nend_bits=0;
    rd->nbits_total=CODE_BITS+1-((CODE_BITS-CODE_EXTRA)/SYM_BITS)*SYM_BITS;
    rd->offs=0;
    rd->rng=1u<<CODE_EXTRA;
    rd->rem=read_front(rd);
    rd->val=rd->rng-1-(unsigned)(rd->rem>>(SYM_BITS-CODE_EXTRA));
    rd->ext=0;
    rd->error=0;
    normalize(rd);
}

unsigned sauti_opus_range_decode(SautiOpusRange *rd,unsigned total){
    rd->ext=rd->rng/total;
    unsigned s=rd->val/rd->ext;
    return total-(s+1<total?s+1:total);
}

unsigned sauti_opus_range_decode_bin(SautiOpusRange *rd,unsigned bits){
    rd->ext=rd->rng>>bits;
    unsigned s=rd->val/rd->ext;
    unsigned full=1u<<bits;
    return full-(s+1<full?s+1:full);
}

void sauti_opus_range_update(SautiOpusRange *rd,unsigned low,unsigned high,unsigned total){
    uint32_t s=rd->ext*(total-high);
    rd->val-=s;
    rd->rng=low>0?rd->ext*(high-low):rd->rng-s;
    normalize(rd);
}

int sauti_opus_range_bit_logp(SautiOpusRange *rd,unsigned logp){
    uint32_t r=rd->rng,d=rd->val,s=r>>logp;
    int ret=d<s;
    if(!ret)rd->val=d-s;
    rd->rng=ret?s:r-s;
    normalize(rd);
    return ret;
}

int sauti_opus_range_icdf(SautiOpusRange *rd,const uint8_t *icdf,unsigned ftb){
    uint32_t s=rd->rng,d=rd->val,t,r=s>>ftb;
    int ret=-1;
    do{t=s;s=r*icdf[++ret];}while(d<s);
    rd->val=d-s;
    rd->rng=t-s;
    normalize(rd);
    return ret;
}

int sauti_opus_range_icdf16(SautiOpusRange *rd,const uint16_t *icdf,unsigned ftb){
    uint32_t s=rd->rng,d=rd->val,t,r=s>>ftb;
    int ret=-1;
    do{t=s;s=r*icdf[++ret];}while(d<s);
    rd->val=d-s;
    rd->rng=t-s;
    normalize(rd);
    return ret;
}

uint32_t sauti_opus_range_bits(SautiOpusRange *rd,unsigned bits){
    uint32_t window=rd->end_window;
    int available=rd->nend_bits;
    if((unsigned)available<bits){
        do{
            window|=(uint32_t)read_back(rd)<<available;
            available+=SYM_BITS;
        }while(available<=32-(int)SYM_BITS);
    }
    uint32_t ret=window&((1u<<bits)-1u);
    window>>=bits;
    available-=(int)bits;
    rd->end_window=window;
    rd->nend_bits=available;
    rd->nbits_total+=(int)bits;
    return ret;
}

uint32_t sauti_opus_range_uint(SautiOpusRange *rd,uint32_t total){
    uint32_t ft=total-1;
    int ftb=ilog32(ft);
    if(ftb>(int)UINT_BITS){
        ftb-=(int)UINT_BITS;
        unsigned top=(unsigned)(ft>>ftb)+1;
        unsigned s=sauti_opus_range_decode(rd,top);
        sauti_opus_range_update(rd,s,s+1,top);
        uint32_t t=(uint32_t)s<<ftb|sauti_opus_range_bits(rd,(unsigned)ftb);
        if(t<=ft)return t;
        rd->error=1;
        return ft;
    }
    unsigned s=sauti_opus_range_decode(rd,(unsigned)total);
    sauti_opus_range_update(rd,s,s+1,(unsigned)total);
    return s;
}

int sauti_opus_range_tell(const SautiOpusRange *rd){return rd->nbits_total-ilog32(rd->rng);}

uint32_t sauti_opus_range_tell_frac(const SautiOpusRange *rd){
    static const unsigned correction[8]={35733,38967,42495,46340,50535,55109,60097,65535};
    uint32_t nbits=(uint32_t)rd->nbits_total<<3;
    int l=ilog32(rd->rng);
    uint32_t r=rd->rng>>(l-16);
    unsigned b=(r>>12)-8;
    b+=r>correction[b];
    l=(l<<3)+(int)b;
    return nbits-(uint32_t)l;
}

void *sauti_opus_mem_zalloc(const SautiOpusMem *mem,size_t size){
    void *p=mem&&mem->alloc?mem->alloc(mem->user,size?size:1):malloc(size?size:1);
    if(p)memset(p,0,size?size:1);
    return p;
}
void sauti_opus_mem_free(const SautiOpusMem *mem,void *ptr){
    if(!ptr)return;
    if(mem&&mem->release)mem->release(mem->user,ptr);else free(ptr);
}
