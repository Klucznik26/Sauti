/* Portable twin and differential reference of sauti_cmc.asm. */
#include "../decoders/retro/atari8/atari8_cmc_kernel.h"

uint8_t sauti_cmc_level(uint8_t level,uint8_t volume)
{
    static const uint8_t exact[8][3]={{3,3,0},{4,5,2},{12,8,7},{12,9,8},{12,10,9},{12,13,11},{13,4,4},{13,5,5}};
    for (unsigned i=0;i<8;++i) if (exact[i][0]==level && exact[i][1]==volume) return exact[i][2];
    return (uint8_t)((2u*level*volume+15u)/30u);
}

void sauti_cmc_note(Atari8CmcVoice *v,const uint8_t *block,const Atari8CmcPitch *pitch,uint8_t note)
{
    static const uint8_t tone[4]={0x80,0xa0,0x20,0x40};
    unsigned type,first,second,high;
    for (unsigned i=0;i<6;++i) v->instrument[i]=block[(6u*v->number+i)&255u];
    v->step=v->tick=v->fade=0; v->envelope=(uint8_t)(8u*v->number);
    type=v->instrument[1]&7u; first=(note+(v->instrument[2]>>4))&255u; high=v->instrument[0]>>4;
    if (type==7) {
        v->first=pitch->wide[(2u*first)&255u]; second=pitch->wide[(2u*first+1u)&255u];
    } else {
        const uint8_t *table=type==3 ? pitch->bass : pitch->normal;
        v->first=table[first]; second=table[(first+(v->instrument[2]&15u))&255u];
    }
    if (type!=5 && second==v->first) --second;
    v->second=(uint8_t)second; v->alternate_tone=tone[v->instrument[0]&3u];
    v->alternate=pitch->normal[high==13 ? 48u : high==14 ? 55u : high==15 ? 62u : (high+first)&255u];
}

void sauti_cmc_row(Atari8CmcVoice *v,const uint8_t *memory,uint16_t address,const Atari8CmcPitch *pitch)
{
    unsigned low,high;
    if (v->wait) { --v->wait; return; }
    if (v->state || v->pattern>=0x40u) return;
    low=memory[(address+0x14u+v->pattern)&0xffffu]; high=memory[(address+0x54u+v->pattern)&0xffffu];
    if (high==0xffu) return;
    for (;;) {
        uint8_t x=memory[(low+256u*high+v->position)&0xffffu];
        if (x>=0xc0u) return;
        ++v->position;
        if (x<0x40u) {
            v->number=x;
            if (v->position<0x80u) continue;
        } else if (x<0x80u) sauti_cmc_note(v,memory+((address+0x94u)&0xffffu),pitch,x&63u);
        else v->wait=x&63u;
        return;
    }
}

uint32_t sauti_cmc_voice(Atari8CmcVoice *v,const uint8_t *block)
{
    unsigned frequency=v->first,tone=v->instrument[1]&0xe0u,alternate=0;
    uint8_t slide=(uint8_t)(((v->instrument[1]>>4)&1u)-((v->instrument[1]>>3)&1u));
    if (v->step<15) {
        uint8_t pair=block[(size_t)v->envelope+v->step/2u];
        v->volume=(v->step&1u) ? pair>>4 : pair&15u;
    } else if (v->step==15 && v->fade && !--v->fade) {
        if (v->volume) --v->volume;
        v->fade=v->instrument[3];
    }
    if ((v->instrument[1]&7u)==1 && (v->tick&((uint8_t)(v->first-1u)==v->second ? 4u : 1u))) {
        frequency=v->second;
        if (frequency==255u) v->volume=0;
    }
    if (v->step<15 && (v->instrument[4u+(v->step>>3)]&(0x80u>>(v->step&7u)))) {
        frequency=v->alternate; tone=v->alternate_tone; alternate=0x10000u;
    }
    if (v->step<15 && ++v->step==15) v->fade=v->instrument[3];
    if ((v->state&0x80u) && !v->volume) v->state=0x40u;
    ++v->tick; v->first=(uint8_t)(v->first+slide);
    if (v->second!=255u) v->second=(uint8_t)(v->second+slide);
    return frequency|(tone<<8)|alternate;
}

void sauti_cmc_chip(Atari8CmcVoice voice[3],const uint8_t *block,uint8_t level,uint8_t registers[9])
{
    /* Voice for each POKEY channel; bit 7 silences it. */
    static const uint8_t route[5][4]={{0,1,2,0x83},{0,1,2,3},{1,0,2,0x83},{1,0,2,3},{1,2,0x80,3}};
    unsigned type=voice[0].instrument[1]&7u,line=type>=4 ? type-3u : 0,control=type==7 ? 0x28u : type>=5 ? 2u : 0;
    uint8_t frequency[4],tone[4],volume[4];
    frequency[3]=(uint8_t)(voice[0].second-(type==5 || type==6));
    for (int i=2;i>=0;--i) {
        uint32_t x=sauti_cmc_voice(voice+i,block);
        frequency[i]=(uint8_t)x; tone[i]=(uint8_t)(x>>8);
        if (!i && x>>16) { line=control=0; frequency[3]=voice[0].alternate; }
        if (level!=15) voice[i].volume=sauti_cmc_level(level,voice[i].volume);
        volume[i]=voice[i].volume;
    }
    tone[3]=tone[0]; volume[3]=volume[0];
    for (unsigned i=0;i<4;++i) {
        unsigned from=route[line][i];
        registers[2u*i]=frequency[from&3u];
        registers[2u*i+1u]=(from&0x80u) ? 0 : (uint8_t)(volume[from]|tone[from]);
    }
    registers[8]=(uint8_t)control;
}
