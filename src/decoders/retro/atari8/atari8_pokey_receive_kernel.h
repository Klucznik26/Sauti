#ifndef ATARI8_POKEY_RECEIVE_KERNEL_H
#define ATARI8_POKEY_RECEIVE_KERNEL_H
#include <stdint.h>
/* Idle-high receive only: ten-bit state, reset 2. Flags: completed T4 pulse
 * bit0, async enable bit1, internal receive clock bit2. Request and hold
 * belong to distinct phases; no external byte source or serial IRQ. */
uint32_t sauti_pokey_receive_idle_step(uint32_t state,uint32_t flags);
static inline uint32_t atari8_pokey_receive_idle_c(uint32_t state,uint32_t flags)
{
    unsigned history=(state>>2)&63u,enable=(flags>>1)&1u;
    unsigned before=enable&&(((state>>8)&1u)||(history&32u));
    unsigned toggle=((flags>>2)&1u)&&(((state^flags)&1u)||before);
    unsigned clock=(flags&4u)?toggle:1u;
    unsigned after=enable&&(before||(history&16u));
    unsigned edge=((state>>1)&1u)&&!clock;
    history=((history<<1)|edge)&63u;
    return toggle|(clock<<1)|(history<<2)|(after<<8)|(before<<9);
}

static inline uint32_t atari8_pokey_receive_idle_step(uint32_t state,uint32_t flags)
{
#ifdef SAUTI_POKEY_DAC_EXTERNAL
    return sauti_pokey_receive_idle_step(state,flags);
#else
    return atari8_pokey_receive_idle_c(state,flags);
#endif
}
#endif
