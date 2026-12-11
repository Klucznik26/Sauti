#include "atari8_mpt_load.h"
#include <string.h>
static void put(uint8_t *p,uint16_t value){p[0]=(uint8_t)value;p[1]=(uint8_t)(value>>8);}
static bool partial_overlap(const uint8_t *source,size_t size,const uint8_t *out,size_t count)
{
    if(source==out)return false;
    uintptr_t a=(uintptr_t)source,b=(uintptr_t)out;
    return b>=a?b-a<size:a-b<count;
}
static Atari8MptResult module_view(const Atari8Mpt *s,Atari8Mpt *out)
{return !s?ATARI8_MPT_BAD_FORMAT:atari8_mpt_parse(s->data,s->size,s->variant,out);}
static Atari8MptResult bank_view(const Atari8MptBank *s,Atari8MptBank *out,
    const uint8_t **data,size_t *size)
{
    if(!s||!s->count||s->count>16u||!s->samples[0].data)return ATARI8_MPT_BAD_FORMAT;
    size_t count=32;
    for(unsigned i=0;i<s->count;++i){if(s->samples[i].size>65568u-count)return ATARI8_MPT_LIMIT;count+=s->samples[i].size;}
    if(s->trailing_bytes>65568u-count)return ATARI8_MPT_LIMIT;
    count+=s->trailing_bytes;const uint8_t *p=s->samples[0].data-32;
    Atari8MptResult r=atari8_mpt_bank_parse(p,count,s->variant,out);
    if(r==ATARI8_MPT_OK){*data=p;*size=count;}return r;
}
Atari8MptResult atari8_mpt_module_image(const Atari8Mpt *source,uint16_t address,
    uint8_t *out,size_t capacity,size_t *written)
{
    if(!out||!written)return ATARI8_MPT_BAD_FORMAT;
    Atari8Mpt m;Atari8MptResult r=module_view(source,&m);if(r!=ATARI8_MPT_OK)return r;
    size_t size=(size_t)m.end_address-m.load_address+7u;
    if(size>capacity||(uint32_t)address+size-6u>65536u)return ATARI8_MPT_LIMIT;
    if(partial_overlap(m.data,m.size,out,size))return ATARI8_MPT_BAD_FORMAT;
    uint8_t tracks[4u*508u];size_t used=0;
    for(unsigned ch=0;ch<4;++ch){size_t n=m.track_length[ch],copy=m.tracks[ch].size;
        if(copy>n)copy=n;
        memcpy(tracks+used,m.tracks[ch].data,copy);memset(tracks+used+copy,255,n-copy);used+=n;}
    size_t tail=0x1d0u+used,physical=tail+m.data_bias;
    /* The parser establishes these bounds before any destination write. */
    if(tail>size||physical>m.size||size-tail>m.size-physical)return ATARI8_MPT_BAD_FORMAT;
    memmove(out,m.data,0x1d0u);memmove(out+tail,m.data+physical,size-tail);
    memcpy(out+0x1d0u,tracks,used);out[0]=out[1]=255;
    put(out+2,address);put(out+4,(uint16_t)(address+size-7u));
    uint16_t delta=(uint16_t)(address-m.load_address);
    sauti_mpt_relocate_words(out+6,96,delta);
    for(unsigned ch=0;ch<4;++ch){uint16_t p=(uint16_t)(m.tracks[ch].address+delta);
        out[0x1c6u+ch]=(uint8_t)p;out[0x1cau+ch]=(uint8_t)(p>>8);}
    *written=size;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_bank_image(const Atari8MptBank *source,uint8_t page,
    uint8_t *out,size_t capacity,size_t *written)
{
    if(!out||!written)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptBank b;const uint8_t *data;size_t size;
    Atari8MptResult r=bank_view(source,&b,&data,&size);if(r!=ATARI8_MPT_OK)return r;
    Atari8MptSpan last=b.samples[b.count-1u];
    unsigned pages=(unsigned)((last.address+last.size)/256u)-b.first_page;
    if(!page||(unsigned)page+pages>255u)return ATARI8_MPT_OUT_OF_RANGE;
    if(capacity<size)return ATARI8_MPT_LIMIT;
    if(partial_overlap(data,size,out,size))return ATARI8_MPT_BAD_FORMAT;
    memmove(out,data,size);
    for(unsigned i=0;i<32;++i)if(out[i])out[i]=(uint8_t)(out[i]-b.first_page+page);
    *written=size;return ATARI8_MPT_OK;
}
bool atari8_mpt_image_read(const Atari8MptLoadPlan *p,
    const uint8_t *module,const uint8_t *bank,uint16_t address,uint8_t *value)
{
    if(!p||!module||!value||p->module_file_size<6u)return false;
    size_t payload=p->module_file_size-6u;
    if(payload>65536u-p->module_address)return false;
    if(p->has_bank){
        if(!bank||!p->bank_file_size||p->bank_file_size>65536u-p->bank_address)return false;
        if(payload&&p->module_address<(uint32_t)p->bank_address+p->bank_file_size&&
            p->bank_address<(uint32_t)p->module_address+payload)return false;
    }
    if(address>=p->module_address&&(size_t)(address-p->module_address)<payload){
        *value=module[6u+address-p->module_address];return true;
    }
    if(p->has_bank&&address>=p->bank_address&&
        (size_t)(address-p->bank_address)<p->bank_file_size){
        *value=bank[address-p->bank_address];return true;
    }
    return false;
}
static bool bank_fits(unsigned page,unsigned pages,size_t size,unsigned module,unsigned end)
{
    if(page<16u||page+pages>255u)return false;
    uint32_t first=page*256u-32u,last=first+(uint32_t)size;
    return last<=0xd000u&&(last<=module||first>end);
}
Atari8MptResult atari8_mpt_load_plan(const Atari8Mpt *source,
    const Atari8MptBank *bank,Atari8MptLoadPlan *out)
{
    if(!out)return ATARI8_MPT_BAD_FORMAT;
    Atari8Mpt m;Atari8MptResult r=module_view(source,&m);if(r!=ATARI8_MPT_OK)return r;
    Atari8MptBundle pair;r=atari8_mpt_bind(&m,bank,&pair);if(r!=ATARI8_MPT_OK)return r;
    Atari8MptLoadPlan plan={0};size_t payload=(size_t)m.end_address-m.load_address+1u;
    if(payload>0xc000u)return ATARI8_MPT_LIMIT;
    unsigned base=m.load_address>=0x1000u&&m.end_address<0xd000u?m.load_address:0x1000u;
    plan.module_address=(uint16_t)base;plan.module_end=(uint16_t)(base+payload-1u);
    plan.module_file_size=payload+6u;plan.normalized_tracks=m.padded_tracks;
    for(unsigned ch=0;ch<4;++ch)if(m.track_length[ch]>m.tracks[ch].size)
        plan.synthesized_track_bytes+=m.track_length[ch]-m.tracks[ch].size;
    if(bank){
        Atari8MptBank b;const uint8_t *data;size_t size;
        r=bank_view(bank,&b,&data,&size);if(r!=ATARI8_MPT_OK)return r;
        (void)data;if(size>0xd020u)return ATARI8_MPT_LIMIT;
        Atari8MptSpan last=b.samples[b.count-1u];
        unsigned pages=(unsigned)((last.address+last.size)/256u)-b.first_page;
        const unsigned candidates[]={b.first_page,16u,(unsigned)((0xd020u-size)/256u)};
        unsigned page=0;
        for(unsigned i=0;i<3;++i)if(bank_fits(candidates[i],pages,size,base,plan.module_end)){page=candidates[i];break;}
        if(!page)return ATARI8_MPT_LIMIT;
        plan.bank_address=(uint16_t)(page*256u-32u);plan.bank_page=(uint8_t)page;
        plan.bank_file_size=size;plan.has_bank=true;
    }
    *out=plan;return ATARI8_MPT_OK;
}
