#ifndef ATARI8_POKEY_QUIET_KERNEL_H
#define ATARI8_POKEY_QUIET_KERNEL_H
#include <stddef.h>
#include "atari8_pokey.h"
#include "atari8_pokey_clock_kernel.h"
/* Advance the chip through clocks on which no timer, filter, reset or
 * receiver pipeline has anything to do: only the noise generators, the
 * dividers, the counters and the history registers move. The audible level
 * is constant on such clocks. Returns the number of clocks done, 0..cycles;
 * the first clock which is not quiet is left untouched for the full model
 * in atari8_pokey.c. The result is bit-identical to that model
 * (tests/test_atari8_pokey_quiet.c). */
uint32_t sauti_pokey_quiet(Atari8Pokey *p,uint32_t cycles);

/* Offsets used by sauti_pokey_dac.asm; update both together. */
#define ATARI8_QUIET_OFFSET(field,at) typedef char Atari8QuietOffset_##field[offsetof(Atari8Pokey,field)==(at)?1:-1]
#if defined(SAUTI_POKEY_DAC_EXTERNAL)&&defined(__x86_64__)
ATARI8_QUIET_OFFSET(audf,0);
ATARI8_QUIET_OFFSET(audctl,8);
ATARI8_QUIET_OFFSET(skctl,9);
ATARI8_QUIET_OFFSET(initial_poly_delay,10);
ATARI8_QUIET_OFFSET(init_pending_pulse,13);
ATARI8_QUIET_OFFSET(mux_active,15);
ATARI8_QUIET_OFFSET(mux_block,16);
ATARI8_QUIET_OFFSET(same_clock_join,22);
ATARI8_QUIET_OFFSET(counter,32);
ATARI8_QUIET_OFFSET(slow_high_delay,48);
ATARI8_QUIET_OFFSET(slow_filter_capture,52);
ATARI8_QUIET_OFFSET(slow_pair_event,60);
ATARI8_QUIET_OFFSET(fast_borrow,64);
ATARI8_QUIET_OFFSET(deferred_join_event,80);
ATARI8_QUIET_OFFSET(unjoin_delayed_high,116);
ATARI8_QUIET_OFFSET(borrow_skip_slow,124);
ATARI8_QUIET_OFFSET(previous_audf,140);
ATARI8_QUIET_OFFSET(stimer_delay,153);
ATARI8_QUIET_OFFSET(stimer_irq_reset,154);
ATARI8_QUIET_OFFSET(experimental_slow_irq,172);
ATARI8_QUIET_OFFSET(irq_hold,183);
ATARI8_QUIET_OFFSET(filter_latch,188);
ATARI8_QUIET_OFFSET(filter_delay,192);
ATARI8_QUIET_OFFSET(filter_unjoin_arm,194);
ATARI8_QUIET_OFFSET(filter_fast_join_pending,196);
ATARI8_QUIET_OFFSET(filter_enabled_history,197);
ATARI8_QUIET_OFFSET(filter_timing_history,200);
ATARI8_QUIET_OFFSET(filter_early,208);
ATARI8_QUIET_OFFSET(phase28,216);
ATARI8_QUIET_OFFSET(phase114,220);
ATARI8_QUIET_OFFSET(pot_count,225);
ATARI8_QUIET_OFFSET(poly,228);
ATARI8_QUIET_OFFSET(poly_shared,236);
ATARI8_QUIET_OFFSET(poly_select_delay,240);
ATARI8_QUIET_OFFSET(poly_feedback_delay,241);
ATARI8_QUIET_OFFSET(noise_history,242);
ATARI8_QUIET_OFFSET(slow_join_origin_delay,251);
ATARI8_QUIET_OFFSET(idle_receive_state,256);
ATARI8_QUIET_OFFSET(receive_timer4_pulse,258);
ATARI8_QUIET_OFFSET(receive_wave_tail,259);
ATARI8_QUIET_OFFSET(source_clock_state,266);
ATARI8_QUIET_OFFSET(source_clock_queue,268);
ATARI8_QUIET_OFFSET(source_clock_active,270);
ATARI8_QUIET_OFFSET(clock_undo_valid,562);
#endif
/* State which must be zero; the NASM kernel tests the same
 * list. */
static inline uint32_t atari8_pokey_quiet_word(const void *bytes)
{
    const uint8_t *b=(const uint8_t *)bytes;
    return (uint32_t)b[0]|b[1]|b[2]|b[3];
}
static inline bool atari8_pokey_quiet_state(const Atari8Pokey *p)
{
    uint32_t pending=(uint32_t)p->initial_poly_delay|p->init_pending_pulse|p->mux_active|
        atari8_pokey_quiet_word(p->mux_block)|atari8_pokey_quiet_word(p->slow_high_delay)|
        atari8_pokey_quiet_word(p->slow_filter_capture)|atari8_pokey_quiet_word(p->slow_pair_event)|
        atari8_pokey_quiet_word(p->fast_borrow)|atari8_pokey_quiet_word(p->deferred_join_event)|
        atari8_pokey_quiet_word(p->unjoin_delayed_high)|p->stimer_delay|p->stimer_irq_reset|
        p->experimental_slow_irq|p->filter_delay[0]|p->filter_delay[1]|p->filter_unjoin_arm|
        p->filter_fast_join_pending|p->receive_wave_tail[0]|p->receive_wave_tail[1]|
        p->slow_join_origin_delay[0]|p->slow_join_origin_delay[1];
    if (pending || p->idle_receive_state!=2u || (p->skctl&0x30u) || !(p->skctl&3u)) return false;
    /* A disabled filter forces its latch high: already done, or not quiet. */
    return ((p->audctl&4u) || p->filter_latch[0]) && ((p->audctl&2u) || p->filter_latch[1]);
}
static inline uint32_t atari8_pokey_quiet_c(Atari8Pokey *p,uint32_t cycles)
{
    if (!cycles || !atari8_pokey_quiet_state(p)) return 0;
    const uint8_t ctl=p->audctl;
    const bool fast[4]={(ctl&0x40u)!=0,(ctl&0x50u)==0x50u,(ctl&0x20u)!=0,(ctl&0x28u)==0x28u};
    const unsigned direct=(p->skctl&0x88u)!=0x88u;
    const unsigned timing[2]={direct&&((ctl&0x28u)!=0x28u),direct&&!(ctl&8u)};
    uint32_t done=0;
    for (;done<cycles;++done) {
        bool tick28,tick114;
        if (p->source_clock_active) {
            tick28=(p->source_clock_queue[0]&8u)!=0; tick114=(p->source_clock_queue[1]&8u)!=0;
        } else { tick28=p->phase28==27u; tick114=p->phase114==113u; }
        const bool slow=(ctl&1u) ? tick114 : tick28;
        if (slow && (atari8_pokey_quiet_word(p->borrow_skip_slow))) break;
        unsigned ch;
        for (ch=0;ch<4u;++ch) {
            /* Fast timers capture and commit within the last five clocks.
             * A slow high timer samples its filter ahead of its last tick. */
            int32_t least=fast[ch] ? 5 : (ctl&6u) ? 2 : slow ? 1 : INT32_MIN;
            if ((int32_t)p->counter[ch]<=least) break;
        }
        if (ch<4u) break;
        for (ch=0;ch<4u;++ch) p->counter[ch]-=(uint32_t)(fast[ch]||slow);
        for (unsigned i=0;i<2u;++i) {
            p->filter_timing_history[i]=(p->filter_timing_history[i]<<1)|timing[i];
            p->filter_enabled_history[i]=(uint8_t)((p->filter_enabled_history[i]<<1)|((ctl>>(2u-i))&1u));
        }
        uint32_t a=p->poly[0],b=p->poly[1],s=p->poly_shared;
        a=(a>>1)|(((a^(a>>1))&1u)<<3); b=(b>>1)|(((b^(b>>2))&1u)<<4);
        p->poly[0]=a; p->poly[1]=b;
        p->noise_history[0]=(uint8_t)(((p->noise_history[0]<<1)|(~a&1u))&15u);
        p->noise_history[1]=(uint8_t)(((p->noise_history[1]<<1)|(~b&1u))&31u);
        p->noise_history[2]=(uint8_t)(((p->noise_history[2]<<1)|((s>>9)&1u))&15u);
        /* 17 bits: shift, new bit 7 from the feedback, new bit 16. Bit 7
         * takes over what a plain shift would move there from bit 8. */
        uint32_t feedback=1u^(((s>>13)^(s>>8))&1u);
        uint32_t top=p->poly_select_delay ? feedback&p->poly_feedback_delay : s&1u;
        p->poly_shared=(top<<16)|((s>>1)&0xff7fu)|(feedback<<7);
        p->poly_feedback_delay=p->poly_select_delay;
        p->poly_select_delay=(uint8_t)(ctl>>7);
        if (p->source_clock_active) {
            uint32_t next=atari8_pokey_source_clock_c(p->source_clock_state,0);
            p->source_clock_state=(uint16_t)(next&16383u);
            for (unsigned i=0;i<2u;++i)
                p->source_clock_queue[i]=(uint8_t)(((p->source_clock_queue[i]<<1)|((next>>(16u+i))&1u))&31u);
        }
        if (++p->phase28==28u || tick28) p->phase28=0;
        if (++p->phase114==114u || tick114) p->phase114=0;
        if (p->pot_count<228u && ((p->skctl&4u) || tick114)) ++p->pot_count;
    }
    if (done) {
        p->receive_timer4_pulse=false; p->irq_hold=false; p->clock_undo_valid=false;
        p->same_clock_join=0; p->filter_early=0;
        for (unsigned ch=0;ch<4u;++ch) p->previous_audf[ch]=p->audf[ch];
    }
    return done;
}
static inline uint32_t atari8_pokey_quiet(Atari8Pokey *p,uint32_t cycles)
{
#ifdef SAUTI_POKEY_DAC_EXTERNAL
    return sauti_pokey_quiet(p,cycles);
#else
    return atari8_pokey_quiet_c(p,cycles);
#endif
}
#endif
