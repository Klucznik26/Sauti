/* Portable fallback and differential-test reference for the NASM kernel. */
#include "../decoders/retro/atari8/atari8_mpt_kernels.h"
static uint8_t triangle(Atari8MptFrequency *s)
{
    s->phase=(uint8_t)(s->phase+((s->amount&0x80u) ? -1 : 1));
    if (s->phase==s->amount) s->amount^=255u;
    return s->phase;
}
void sauti_mpt_modulate(Atari8MptFrequency *s,const uint8_t tables[256],uint8_t call)
{
    uint8_t delta;
    switch (s->mode) {
    case 0:
        delta=(call&2u) ? ((call&4u) ? (uint8_t)(0u-s->amount) : s->amount) : 0;
        s->offset=delta; s->frequency=(uint8_t)(s->frequency+delta); break;
    case 1:
        s->offset=(uint8_t)(0u-s->amount); s->frequency=(uint8_t)(s->frequency-s->amount); break;
    case 2:
        s->offset=s->phase; s->frequency=(uint8_t)(s->frequency+s->phase);
        s->phase=(uint8_t)(s->phase+s->amount); break;
    case 3: case 5:
        s->pitch=(uint8_t)(s->mode==3 ? s->pitch-s->phase : s->pitch+s->phase);
        s->frequency=tables[(s->pitch&63u)|s->bank];
        s->phase=(uint8_t)(s->phase+s->amount); break;
    case 4:
        s->offset=(uint8_t)(0u-s->phase); s->frequency=(uint8_t)(s->frequency-s->phase);
        s->phase=(uint8_t)(s->phase+s->amount); break;
    case 6:
        s->offset=triangle(s); s->frequency=(uint8_t)(s->frequency+s->offset); break;
    case 7:
        s->pitch=(uint8_t)(s->pitch+triangle(s));
        s->frequency=tables[(s->pitch&63u)|s->bank]; break;
    }
}
uint8_t sauti_mpt_action(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint16_t command,unsigned ch,uint8_t random)
{
    uint8_t parameter=(uint8_t)(command>>8);
    switch (command&255u) {
    case 1: s->frequency=parameter; break;
    case 2: s->frequency=(uint8_t)(s->frequency+parameter); break;
    case 3:
        s->pitch=(uint8_t)(base+parameter);
        s->frequency=tables[(s->pitch&63u)|s->bank]; break;
    case 4:
        s->frequency=parameter; return ch==0 ? 0x40u : (ch==2 ? 0x20u : 0);
    case 5: s->frequency=parameter; return 0x80;
    case 6: s->frequency=parameter; return 1;
    case 7: s->frequency=parameter&random; break;
    }
    return 0;
}
void sauti_mpt_note(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint16_t setup)
{
    s->amount=setup&15u; s->mode=(setup>>4)&7u;
    s->delay=(setup>>6)&60u; s->bank=(setup>>6)&0xc0u;
    s->phase=s->offset=s->transpose_phase=0; s->pitch=base;
    s->frequency=tables[(base&63u)|s->bank];
}
void sauti_mpt_transpose(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint8_t transpose,uint8_t call)
{
    s->pitch=(uint8_t)(base+transpose);
    s->transpose_phase=(s->transpose_phase+1u)&3u;
    s->frequency=tables[s->pitch|s->bank];
    if (s->delay) --s->delay;
    else sauti_mpt_modulate(s,tables,call);
}
uint8_t sauti_mpt_filter(const Atari8MptFrequency *s,const uint8_t tables[256],uint8_t parameter)
{
    uint8_t pitch=(uint8_t)(s->pitch+parameter);
    return (uint8_t)(tables[(pitch&63u)|s->bank]+s->offset+1u);
}

static uint32_t random_map(const uint32_t columns[18],uint32_t vector)
{
    uint32_t result=0;
    for(unsigned i=0;vector;++i,vector>>=1)if(vector&1u)result^=columns[i];
    return result;
}
uint32_t sauti_mpt_random_jump(uint32_t shared,uint64_t clocks,unsigned mode)
{
    uint32_t columns[18],squared[18],state=(shared&0x1ffffu)|0x20000u;
    /* Bit 17 supplies the affine constant; map basis vectors with their
     * actual constant bit, rather than forcing it for every column. */
    for(unsigned i=0;i<18;++i){
        uint32_t v=1u<<i,feedback=((v>>17)^(v>>8)^(v>>13))&1u;
        uint32_t top=mode==0?(v&1u):mode==1?feedback:0;
        columns[i]=((v>>1)&0xff7fu)|(feedback<<7)|(top<<16)|(v&0x20000u);
    }
    while(clocks){
        if(clocks&1u)state=random_map(columns,state);
        clocks>>=1;if(!clocks)break;
        for(unsigned i=0;i<18;++i)squared[i]=random_map(columns,columns[i]);
        for(unsigned i=0;i<18;++i)columns[i]=squared[i];
    }
    return state&0x1ffffu;
}
