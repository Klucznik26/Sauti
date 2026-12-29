#include "atari8_pokey.h"
#include "atari8_pokey_clock_kernel.h"
#include "atari8_pokey_receive_kernel.h"
#include "atari8_pokey_quiet_kernel.h"
static bool receive_held(const Atari8Pokey *p) {return (p->idle_receive_state&512u)!=0u;}
#include <string.h>
#include <stddef.h>
/* Index 2 of slow_filter_capture retains a low-source sample. The tag
 * survives sampling/cancellation until its waveform event retires, avoiding
 * a second sample on the later waveform deadline. No state layout change. */
#define LOW_FILTER_RETAINED 0x80u
/* Source and destination of the prefix copy are disjoint by construction. */
typedef char ClockUndoCapacity[(offsetof(Atari8Pokey,clock_undo)<=
    sizeof(((Atari8Pokey *)0)->clock_undo))?1:-1];

/* Each linked pair uses the low byte in the first channel. */
static bool linked(uint8_t ctl, unsigned ch)
{
    return (ctl & (ch < 2 ? 0x10 : 0x08)) != 0;
}

static bool fast(uint8_t ctl, unsigned ch)
{
    return (ctl & (ch < 2 ? 0x40 : 0x20)) != 0;
}

static bool low_linked(uint8_t ctl, unsigned ch)
{
    return !(ch & 1) && linked(ctl, ch);
}

/* Empirical phase classes for five- and six-clock Init holds, measured
 * against the optional c012294 reference. Bits correspond to the entry
 * phase, not to an assertion about the physical divider's internal state. */
static bool short_init_phase_in(unsigned phase, uint64_t low, uint64_t high)
{
    return phase<64u ? ((low>>phase)&1u)!=0 : ((high>>(phase-64u))&1u)!=0;
}

static unsigned short_init_15_delay(unsigned phase, unsigned hold)
{
    if (hold==6u)
        return short_init_phase_in(phase,UINT64_C(0xd875e7df80ab3116),UINT64_C(0x2726dc7a0d465)) ? 81u : 80u;
    if (short_init_phase_in(phase,UINT64_C(0x9061c79f00022004),UINT64_C(0x604987008041))) return 26u;
    if (short_init_phase_in(phase,UINT64_C(0x208a082001544229),UINT64_C(0x84920841288a))) return 81u;
    if (short_init_phase_in(phase,UINT64_C(0x4814204080a91112),UINT64_C(0x2122440a05424))) return 82u;
    return 80u;
}

static bool fast_timer(uint8_t ctl, unsigned ch)
{
    return fast(ctl, ch) && (!(ch & 1) || linked(ctl, ch));
}

/* Own physical chains are seeded from the existing deterministic running
 * clock contract; no reference phase/state feeds the implementation. */
static void source_clock_seed(Atari8Pokey *p)
{
    uint32_t a=31u,b=31u;
    unsigned ta=(p->phase28+25u)%28u,tb=(p->phase114+84u)%114u;
    for(unsigned i=0;i<ta;++i)a=atari8_pokey_source_clock_step(a,0)&16383u;
    for(unsigned i=0;i<tb;++i)b=atari8_pokey_source_clock_step(b,0)&16383u;
    p->source_clock_state=(uint16_t)((a&4127u)|(b&12256u));
    const unsigned periods[2]={28,114},phases[2]={p->phase28,p->phase114};
    for(unsigned i=0;i<2u;++i){
        unsigned d=(periods[i]-phases[i])%periods[i];
        p->source_clock_queue[i]=(uint8_t)(d&&d<=4u?1u<<(4u-d):!d?16u:0u);
    }
    p->source_clock_active=true;
}
static unsigned source_clock_distance(const Atari8Pokey *p,unsigned source,unsigned horizon)
{
    uint32_t state=p->source_clock_state;unsigned queue=p->source_clock_queue[source];
    for(unsigned j=1;j<=horizon;++j){
        uint32_t next=atari8_pokey_source_clock_step(state,!(p->skctl&3u));state=next&16383u;
        queue=((queue<<1)|((next>>(16u+source))&1u))&31u;
        if(queue&16u)return j;
    }
    return 0;
}

/* Master clocks until the selected modeled slow-timer edge. */
static unsigned slow_edge_distance(const Atari8Pokey *p, uint8_t ctl)
{
    unsigned period=(ctl&1u) ? 114u : 28u;
    if(p->source_clock_active&&!p->experimental_slow_irq){
        unsigned source=ctl&1u;
        /* Preserve long first/second gaps following partial Init. */
        return source_clock_distance(p,source,350u);
    }
    unsigned phase=(ctl&1u) ? p->phase114 : p->phase28;
    unsigned edge=p->experimental_slow_irq ? 3u : 0u;
    return (edge+period-phase)%period;
}

/* Counter units are selected clock ticks, or master cycles in fast mode.
 * The fast path includes the hardware's steady-state reload delay. */
static uint32_t reload(const Atari8Pokey *p, unsigned ch)
{
    if ((ch & 1) && linked(p->audctl, ch)) {
        uint32_t n = ((uint32_t)p->audf[ch] << 8) | p->audf[ch - 1];
        return n + (fast_timer(p->audctl, ch) ? 7u : 1u);
    }
    return (uint32_t)p->audf[ch] + (fast_timer(p->audctl, ch) ? 4u : 1u);
}

static bool filter_enabled(uint8_t ctl, unsigned ch)
{
    return (ctl & (ch == 0 ? 4u : 2u)) != 0;
}

/* Filter clocks are channels 3/4. A slow low timer keeps its direct
 * borrow-to-filter pipeline when paired; only the high clock uses the
 * separate carry pipeline. Fast linked clock channels retain their paths. */
static bool direct_filter_timing(const Atari8Pokey *p,unsigned filter)
{
    return (!(p->audctl&0x08u) || (filter==0u&&!fast_timer(p->audctl,2))) && !p->experimental_slow_irq &&
        ((p->skctl&3u)||p->source_clock_active) && (p->skctl&0x88u)!=0x88u;
}

/* Allow four clocks for an independent timer's mode-change pipeline. */
static bool filter_timing_ready(const Atari8Pokey *p, unsigned low)
{
    return (p->filter_timing_history[low]&15u)==15u;
}

/* Preserve the physical independent high count while its old low
 * borrow crosses another routing change. The aggregate linked countdown
 * already includes the carry which lands one clock before the waveform. */
static bool route_origin_borrow(Atari8Pokey *p, unsigned low, uint8_t old)
{
    unsigned origin=p->join_origin_high[low/2u], remaining=p->deferred_join_event[low];
    if (!origin || !remaining || (p->stimer_delay && !p->stimer_fresh) ||
        p->experimental_slow_irq) return false;
    unsigned raw=p->counter[low]-(fast_timer(old,low)?4u:0u);
    bool newfast=fast_timer(p->audctl,low);
    p->counter[low]=raw+(newfast?4u:0u);
    if (linked(p->audctl,low)) {
        /* On the reload clock the carry uses the routing then in force.
         * A carry already missed while unlinked cannot be counted later. */
        unsigned after=origin-(remaining>=2u?1u:0u);
        p->counter[low+1u]=(after-1u)*256u+raw+(newfast?7u:0u);
    } else p->counter[low+1u]=origin;
    p->borrow_skip_slow[low]=!newfast;
    p->borrow_skip_slow[low+1u]=!fast_timer(p->audctl,low+1u);
    return true;
}

static void restart_channels(Atari8Pokey *p, unsigned mask, bool reset_output)
{
    for (unsigned ch = 0; ch < 4; ++ch) {
        if (!(mask & (1u << ch))) continue;
        p->slow_pair_event[ch]=0;
        p->slow_join_high_pending[ch]=false;
        p->slow_join_origin_delay[ch/2u]=0;
        p->slow_high_delay[ch]=0;
        p->slow_fast_capture[ch]=false;
        p->counter[ch] = reload(p, ch);
        p->slow_reload_delay[ch] = 0;
        p->fast_borrow[ch] = 0;
        p->deferred_preserve_reset[ch] = false;
        p->deferred_join_event[ch] = 0;
        if(ch==2u)p->slow_filter_capture[2]=0;
        if (!(ch&1u)) {p->join_origin_high[ch/2u]=0;p->join_wrap_correction[ch/2u]=0;}
        p->join_late_low[ch] = false;
        p->join_pending_borrow[ch] = false;
        p->join_last_low[ch] = false;
        p->unjoin_wrap_low[ch] = false;
        p->unjoin_last_low[ch] = false;
        p->unjoin_capture_high[ch] = false;
        p->unjoin_delayed_high[ch] = 0;
        if (ch==3u && p->filter_unjoin_early) {
            p->slow_filter_capture[3]=0;
            p->filter_unjoin_early=false;
            p->filter_unjoin_arm=false;
        }
        p->join_preserve_low[ch] = false;
        p->stimer_fast_pending[ch] = false;
        p->borrow_skip_slow[ch] = false;
        p->fast_reload_valid[ch] = false;
        if (reset_output) p->output[ch] = 1;
    }
}

static void restart_timers(Atari8Pokey *p)
{
    restart_channels(p,15u,true);
}

static void receive_restart(Atari8Pokey *p)
{
    /* Receive tails now own any old low filter pulse. A retained
     * routing marker must not suppress a new pulse after release. */
    p->slow_filter_capture[2]=0;
    p->slow_reload_delay[2]=p->slow_reload_delay[3]=0;
    p->slow_join_high_pending[2]=p->slow_join_high_pending[3]=false;
    p->slow_join_origin_delay[1]=0;
    p->fast_borrow[2]=p->fast_borrow[3]=0;
    p->join_preserve_low[2]=p->join_preserve_low[3]=false;
    p->deferred_join_event[2]=0;
    p->join_origin_high[1]=0;
    p->deferred_preserve_reset[2]=false;
    p->join_last_low[2]=false;
    p->unjoin_wrap_low[2]=false;
    p->unjoin_last_low[2]=false; p->unjoin_delayed_high[3]=0;
    if (p->filter_unjoin_early) {
        p->slow_filter_capture[3]=0;
        p->filter_unjoin_early=false;
        p->filter_unjoin_arm=false;
    }
    p->unjoin_capture_high[3]=false;
    p->join_late_low[3]=false;
    p->join_pending_borrow[3]=false;
    p->stimer_fast_pending[2]=p->stimer_fast_pending[3]=false;
    p->borrow_skip_slow[2]=p->borrow_skip_slow[3]=false;
    p->counter[2] = reload(p, 2);
    p->counter[3] = reload(p, 3);
}

/* Convert the aggregate slow linked countdown to or from the two
 * independent 8-bit countdowns, preserving both timer phases. */
static bool relink_slow_timers(Atari8Pokey *p, unsigned low, uint8_t old, bool joining, bool fresh_selector)
{
    uint32_t lo=p->counter[low], hi=p->counter[low+1];
    if (p->experimental_slow_irq || p->stimer_delay || p->fast_borrow[low] ||
        p->fast_borrow[low+1] || (low==2u && receive_held(p)) ||
        !lo || lo>256u || !hi)
        return false;
    unsigned distance=slow_edge_distance(p,old);
    /* The physical slow pulse precedes the modeled edge by four clocks.
     * A fresh selector change retains that old pulse in the mux. Before a
     * simultaneous join it also belonged to the independent high timer. */
    bool selector_pulse=fresh_selector&&((old^p->audctl)&1u)&&
        distance>0u&&distance<=4u&&p->mux_active==5u&&
        p->mux_pipeline==(1u<<(distance-1u));
    bool pending=distance>0u&&distance<=4u&&
        (!((old^p->audctl)&1u)||selector_pulse)&&(p->skctl&3u)&&(p->skctl&0x88u)!=0x88u&&
        !p->initial_poly_delay&&(!p->mux_active||selector_pulse)&&!p->borrow_skip_slow[low]&&
        !p->borrow_skip_slow[low+1]&&!p->slow_high_delay[low+1]&&!p->slow_pair_event[low+1];
    for(unsigned ch=low;ch<=low+1u;++ch)
        if(p->slow_reload_delay[ch]||p->deferred_join_event[ch]||p->unjoin_delayed_high[ch]||
            p->join_pending_borrow[ch]||p->join_preserve_low[ch]||p->join_late_low[ch]||
            p->join_last_low[ch]||p->slow_fast_capture[ch]||p->unjoin_last_low[ch]||
            p->unjoin_wrap_low[ch])pending=false;
    bool counted=pending&&(joining||lo>1u);
    if (joining) {
        if (hi>256u) return false;
        p->counter[low+1]=(hi-1u)*256u+lo;
        if(pending) {
            p->slow_join_origin_high[low/2u]=(uint8_t)(hi-1u);
            p->slow_join_origin_delay[low/2u]=(uint8_t)distance;
            p->slow_join_origin_start[low/2u]=(uint8_t)distance;
        }
        /* An independent high borrow is already in flight. Its reload
         * still sees the new routing, but its output keeps the old deadline. */
        if(pending&&hi==1u) {
            p->counter[low+1]=1u;
            p->slow_join_high_pending[low+1]=true;
        }
        /* Before joining, this pulse counted the independent high byte
         * too. The delayed joined edge will only count the low byte. */
        if(counted&&hi>1u)p->counter[low+1]-=256u;
        /* The low reload gate has passed before this last-clock join.
         * Retain its independent reload instead of inventing a new carry. */
        if(pending&&hi>1u&&lo==1u&&distance==1u) {
            p->counter[low+1]=(hi-2u)*256u+(uint32_t)p->previous_audf[low]+2u;
            p->join_last_low[low]=true;
            p->join_last_freq[low]=p->previous_audf[low];
        }
    } else {
        if (hi<lo || (hi-lo)%256u || (hi-lo)/256u>=256u) return false;
        p->counter[low+1]=(hi-lo)/256u+1u;
        /* On the last propagation clock the low borrow has already
         * passed the pair reload stage. Separating the timers must not
         * replace its committed 8-bit wrap with an independent AUDF
         * reload. Earlier borrow clocks can still receive a pair reload. */
        if(pending&&distance==1u&&lo==1u)p->unjoin_wrap_low[low]=true;
        /* The old joined pulse did not count the high byte independently;
         * do not give it that pulse after separating the timers. */
        if(counted)p->borrow_skip_slow[low+1]=true;
        /* A committed low borrow loses its carry when the pair is split.
         * On the last propagation clock the high byte has already counted
         * that carry: preserve its terminal event (four clocks to IRQ/output)
         * or its decrement, but never count the old source pulse twice. */
        if(pending&&lo==1u) {
            p->borrow_skip_slow[low+1]=true;
            if(distance==1u) {
                if(p->counter[low+1]>1u)--p->counter[low+1];
                else {
                    p->counter[low+1]=(uint32_t)p->audf[low+1]+1u;
                    p->unjoin_delayed_high[low+1]=4u;
                    if(low==2u) {
                        /* The committed high borrow samples filter 2 one
                         * clock before its output, not after that output. */
                        if(filter_enabled(old,1)&&(p->filter_enabled_history[1]&1u))
                            p->slow_filter_capture[3]=2u;
                        p->filter_unjoin_early=true;
                    }
                }
            }
        }
    }
    return true;
}

/* A source-clock/divider write does not restart a joined pair. Fast low/high counts
 * include four/seven propagation clocks; slow counts are source ticks.
 * Preserve a source pulse in flight, wrapped low bytes, committed outputs
 * and the high reload's original AUDF sampling edge separately. Other
 * pending events and routing changes retain their dedicated paths below. */
static bool convert_linked_clock_counts(Atari8Pokey *p,unsigned low,uint8_t old,uint8_t value)
{
    uint8_t clock_bit=low?0x20u:0x40u;
    uint32_t lo=p->counter[low],hi=p->counter[low+1u];
    /* Routing the other pair in this write cannot restart this one.
     * Each clock bit has its pair's link bit two positions below it. */
    unsigned routing_change=(old^value)&(clock_bit|(clock_bit>>2)|1u);
    bool divider_change=routing_change==(clock_bit|1u);
    unsigned distance=slow_edge_distance(p,divider_change&&!fast(old,low)?old:value);
    if(divider_change&&!fast(old,low)&&p->mux_active){
        distance=0;
        for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
        if(!distance)distance=(old&1u)?114u:28u;
    }
    /* A queued old-divider pulse remains authoritative after a selector
     * change. Convert its committed borrow separately from the fresh carry. */
    unsigned origin_delay=p->slow_join_origin_delay[low/2u];
    if(!fast(old,low)&&linked(old,low)&&origin_delay&&!p->stimer_delay &&
       !p->experimental_slow_irq&&(p->skctl&3u)&&!p->initial_poly_delay &&
       !(low==2u&&receive_held(p))) {
        distance=origin_delay;
        if(p->slow_join_high_pending[low+1u]) {
            p->counter[low]=lo==1u?260u:lo+3u;
            p->counter[low+1u]=distance;
            if(lo==1u) {
                p->deferred_join_event[low]=(uint8_t)distance;
                p->deferred_preserve_reset[low]=true;
            }
            if(distance==1u) {
                p->fast_reload_capture[low+1u]=p->previous_audf[low];
                p->fast_reload_high[low+1u]=p->previous_audf[low+1u];
                p->fast_reload_valid[low+1u]=true;
            }
            p->slow_join_high_pending[low+1u]=false;
            p->slow_join_origin_delay[low/2u]=0;
            p->stimer_fast_pending[low+1u]=true;
            return true;
        }
        if(p->join_last_low[low]) {
            p->counter[low]=(unsigned)p->join_last_freq[low]+5u;
            p->counter[low+1u]=hi+6u;
            p->join_last_low[low]=false;
            p->deferred_join_event[low]=(uint8_t)distance;
            p->deferred_preserve_reset[low]=true;
            p->slow_join_origin_delay[low/2u]=0;
            return true;
        }
    }
    /* Phase zero is just after the selected pulse. The step loop advances
     * the phase before testing the next edge, one full period away. */
    if(!distance)distance=(value&1u)?114u:28u;
    /* A new source edge still inside the selector cannot count yet. */
    if(divider_change && fast(old,low) && distance<=4u)distance+=(value&1u)?114u:28u;
    if((routing_change!=clock_bit && !divider_change) || !linked(old,low) || !(p->skctl&3u) ||
        p->experimental_slow_irq || p->stimer_delay || (p->mux_active && p->mux_pipeline && !origin_delay && !(divider_change && p->mux_active==5u)) || p->initial_poly_delay ||
        (low==2u&&receive_held(p)))return false;
    /* These paths change only the source clock of an already joined pair;
     * independent borrows and routing changes keep their separate handling. */
    for(unsigned ch=low;ch<=low+1u;++ch)
        if(p->fast_borrow[ch]||p->slow_reload_delay[ch]||p->join_pending_borrow[ch]||
           p->join_preserve_low[ch]||p->join_late_low[ch]||p->join_last_low[ch]||
           p->unjoin_last_low[ch]||p->unjoin_wrap_low[ch]||p->unjoin_capture_high[ch])return false;
    if(p->slow_high_delay[low]||p->slow_pair_event[low]||p->deferred_join_event[low+1u]||
       p->unjoin_delayed_high[low]||p->slow_fast_capture[low])return false;
    if(!fast(old,low)&&p->borrow_skip_slow[low]&&p->borrow_skip_slow[low+1u]&&
        !p->slow_high_delay[low+1u]&&!p->deferred_join_event[low]&&
        !p->slow_pair_event[low+1u]&&!p->unjoin_delayed_high[low+1u]&&!p->slow_fast_capture[low+1u]&&
        lo>=1u&&lo<=256u&&hi>=lo&&(hi-lo)%256u==0u){
        /* Reload already masked the queued slow pulse. Convert the held
         * counts, without counting that pulse again or restarting the pair. */
        p->counter[low]=lo+4u;p->counter[low+1u]=hi+7u;
        p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=false;
        return true;
    }
    /* A retained high borrow has equal waveform/reload countdowns. A
     * native slow carry below uses a one-clock offset instead; do not
     * reinterpret it as a carry retained across an earlier clock write. */
    unsigned slow_carry=p->slow_high_delay[low+1u];
    if(!fast(old,low)&&(p->deferred_join_event[low]||
        (slow_carry&&p->slow_pair_event[low+1u]==slow_carry))&&
        lo>=1u&&lo<=256u&&slow_carry<=7u&&
        !p->unjoin_delayed_high[low+1u]&&!p->slow_fast_capture[low+1u]&&
        !p->fast_borrow[low]&&!p->fast_borrow[low+1u]&&
        (!slow_carry?(hi>=lo&&(hi-lo)%256u==0u):
         (slow_carry!=1u||(hi>=lo&&(hi-lo)%256u==0u)))){
        p->counter[low]=lo+4u;
        p->counter[low+1u]=slow_carry?slow_carry:hi+7u;
        if(slow_carry==1u){
            /* The penultimate clock already sampled both AUDF bytes. */
            p->fast_reload_capture[low+1u]=(uint8_t)(lo-1u);
            p->fast_reload_high[low+1u]=(uint8_t)((hi-lo)/256u);
            p->fast_reload_valid[low+1u]=true;
        }
        p->slow_high_delay[low+1u]=0;p->slow_pair_event[low+1u]=0;
        p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=false;
        p->stimer_fast_pending[low+1u]=p->counter[low+1u]<=4u;
        return true;
    }
    /* Return to slow while a previously retained high event is still due.
     * Its reload must stay on the original sampling/output clocks. */
    unsigned retained=p->unjoin_delayed_high[low+1u];
    if(fast(old,low)&&!slow_carry&&!p->slow_pair_event[low+1u]&&
        !p->deferred_join_event[low]&&retained>=1u&&retained<=3u&&lo>=4u&&hi>=lo+3u&&
        (hi-lo-3u)%256u==0u){
        p->counter[low]=lo-4u;p->counter[low+1u]=hi-7u;
        p->slow_high_delay[low+1u]=(uint8_t)retained;
        p->slow_pair_event[low+1u]=p->slow_fast_capture[low+1u]?(uint8_t)retained:0;
        p->unjoin_delayed_high[low+1u]=0;p->slow_fast_capture[low+1u]=false;
        if(low==2u)p->filter_unjoin_early=false;
        if(distance<=4u)p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=true;
        return true;
    }
    /* The low byte wrapped before fast selection, but its output is still
     * pending. Fast clocks since selection reduce the wrapped count without
     * changing that output deadline; a terminal high carry follows it. */
    unsigned delayed=p->deferred_join_event[low];
    if(fast(old,low)&&!slow_carry&&!p->slow_pair_event[low+1u]&&!retained&&
        !p->slow_fast_capture[low+1u]&&delayed>=1u&&delayed<=4u&&
        lo>=delayed+256u&&lo<=delayed+259u&&
        hi>=delayed+3u&&(hi-delayed-3u)%256u==0u){
        p->counter[low]=lo-4u;
        p->counter[low+1u]=hi>7u?hi-7u:65536u-(7u-hi);
        if(distance<=4u)p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=true;
        if(hi==delayed+3u){
            p->slow_high_delay[low+1u]=(uint8_t)hi;p->slow_pair_event[low+1u]=(uint8_t)hi;
            if(low==2u&&hi==4u&&filter_enabled(old,1))p->slow_filter_capture[3]=2u;
        }
        return true;
    }
    unsigned carry=p->slow_high_delay[low+1u];
    bool resume=!fast(old,low)&&carry>=1u&&carry<=3u&&
        p->slow_pair_event[low+1u]==carry-1u&&lo>=1u&&lo<=256u&&
        hi>=lo&&(hi-lo)%256u==0u&&(hi-lo)/256u<256u;
    for(unsigned ch=low;ch<=low+1u;++ch)
        if(p->fast_borrow[ch]||(!resume&&p->slow_high_delay[ch])||p->slow_reload_delay[ch]||
            p->borrow_skip_slow[ch]||p->deferred_join_event[ch]||p->unjoin_delayed_high[ch]||
            p->join_pending_borrow[ch]||p->join_preserve_low[ch]||p->join_late_low[ch]||
            p->join_last_low[ch]||(!resume&&p->slow_pair_event[ch])||p->slow_fast_capture[ch]||
            p->unjoin_last_low[ch]||p->unjoin_wrap_low[ch])return false;
    if(resume){
        /* The slow low event has already reached its output. Retire the
         * committed high event once, sampling both bytes on its original
         * penultimate clock under the newly selected fast mode. */
        p->counter[low]=lo+4u;p->counter[low+1u]=hi+7u;
        p->slow_high_delay[low+1u]=0;p->slow_pair_event[low+1u]=0;
        p->unjoin_delayed_high[low+1u]=(uint8_t)carry;
        p->slow_fast_capture[low+1u]=carry>=2u;
        if(low==2u)p->filter_unjoin_early=true;
        return true;
    }
    if(fast(old,low)){
        /* Low output has retired, high borrow is still in flight. Its
         * sampled bytes (at one clock remaining) must not be read again. */
        /* The low byte may have spent fewer fast clocks in the borrow
         * pipeline after a short slow-clock excursion. */
        if(hi>=1u&&hi<=3u&&(lo>=hi+253u&&lo<=hi+256u)&&(hi!=1u||p->fast_reload_valid[low+1u])){
            if(hi==1u){
                p->counter[low]=(uint32_t)p->fast_reload_capture[low+1u]+1u;
                p->counter[low+1u]=((uint32_t)p->fast_reload_high[low+1u]<<8)+p->fast_reload_capture[low+1u]+1u;
            }else{
                p->counter[low]=lo-4u;p->counter[low+1u]=65536u-(7u-hi);
                p->slow_pair_event[low+1u]=(uint8_t)hi;
            }
            p->slow_high_delay[low+1u]=(uint8_t)hi;
            p->fast_reload_valid[low+1u]=false;
            /* A reload masks the slow pulse selected before this write. */
            if(distance<=4u)p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=true;
            if(low==2u&&hi==3u&&filter_enabled(old,1)&&(p->filter_enabled_history[1]&3u)==3u)
                p->slow_filter_capture[3]=1u;
            return true;
        }
        if(lo>=1u&&lo<=4u&&hi>=lo+3u&&(hi-lo-3u)%256u==0u&&
            (hi-lo-3u)/256u<256u){
            /* The raw low byte has already wrapped and counted during
             * part of the four-clock borrow-to-output pipeline. */
            p->counter[low]=256u-(4u-lo);
            p->counter[low+1u]=hi>7u?hi-7u:65536u-(7u-hi);
            p->deferred_join_event[low]=(uint8_t)lo;
            p->deferred_preserve_reset[low]=true;
            if(distance<=4u)p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=true;
            if(hi==lo+3u){
                /* The terminal high carry samples the pair on its
                 * penultimate clock, independently of the low event. */
                p->slow_high_delay[low+1u]=(uint8_t)hi;
                p->slow_pair_event[low+1u]=(uint8_t)hi;
                /* At four clocks remaining the raw high borrow has
                 * already started; its filter sample is still owed. */
                if(low==2u && hi==4u && filter_enabled(old,1))
                    p->slow_filter_capture[3]=2u;
            }
            return true;
        }
        if(lo<=4u||lo>260u||hi<lo+3u||(hi-lo-3u)%256u||
            (hi-lo-3u)/256u>=256u)return false;
        p->counter[low]=lo-(distance<=4u?3u:4u);p->counter[low+1u]=hi-(distance<=4u?6u:7u);
    }else{
        if(!lo||lo>256u||hi<lo||(hi-lo)%256u||(hi-lo)/256u>=256u)return false;
        if(distance<=4u){
            /* This slow pulse has already counted in the physical pair,
             * but has not reached our delayed slow edge. Switching to fast
             * must keep that decrement. A low-byte borrow (lo==1) wraps
             * independently of its retained output and high carry. */
            if(lo==1u){
                /* The raw low byte has wrapped; its output remains due at
                 * distance. A terminal high byte follows three clocks later. */
                p->counter[low]=260u;
                p->counter[low+1u]=hi==1u?distance+3u:hi+6u;
                p->deferred_join_event[low]=(uint8_t)distance;
                p->deferred_preserve_reset[low]=true;
                p->stimer_fast_pending[low+1u]=p->counter[low+1u]<=4u;
                return true;
            }
            --lo;--hi;
        }
        p->counter[low]=lo+4u;p->counter[low+1u]=hi+7u;
    }
    return true;
}

/* Preserve a queued old pulse and the committed low filter deadline
 * separately from the newly selected source's steady-state phase. */
static bool convert_linked_clock(Atari8Pokey *p,unsigned low,uint8_t old,uint8_t value)
{
    uint8_t bit=low?0x20u:0x40u;
    bool returning=((old^value)&(bit|(bit>>2)|1u))==(bit|1u) && fast(old,low);
    unsigned prior=slow_edge_distance(p,old);
    bool ok=convert_linked_clock_counts(p,low,old,value);
    if(ok && returning && prior>0u && prior<=4u)
        p->borrow_skip_slow[low]=p->borrow_skip_slow[low+1u]=true;
    if(ok&&returning&&low==2u&&p->deferred_join_event[2]>=1u&&
       p->deferred_join_event[2]<=4u&&filter_enabled(p->audctl,0)&&
       (p->filter_enabled_history[0]&3u)==3u)
        p->slow_filter_capture[2]=(uint8_t)(LOW_FILTER_RETAINED+
            (p->deferred_join_event[2]>2u?p->deferred_join_event[2]-2u:0u));
    return ok;
}

/* Right-shifting representations of the documented polynomial sequences.
 * The long generator shares its state between both selectable lengths. */
static void clock_noise(Atari8Pokey *p, bool initializing)
{
    static const uint8_t width[] = {4, 5};
    static const uint8_t tap[] = {1, 2};

    for (unsigned i = 0; i < 2; ++i) {
        uint32_t s = p->poly[i];
        uint32_t feedback = initializing ? 1u : ((s ^ (s >> tap[i])) & 1u);
        s = (s >> 1) | (feedback << (width[i] - 1));
        p->poly[i] = s;
        unsigned bit = (s & 1u) ^ 1u;
        p->noise_history[i] =
            (uint8_t)(((unsigned)p->noise_history[i] << 1 | bit) & (i==1u ? 31u : 15u));
    }
    /* The shared generator retains both portions across mode changes.
     * Register writes reach the shift chain one clock later; its selected
     * feedback path has an additional one-clock state. See the POKEY
     * noise-generator description in the Altirra Hardware Reference and
     * tests/probe_atari8_pokey_poly_reference.c for differential checks. */
    uint32_t s=p->poly_shared;
    uint8_t visible=(uint8_t)(s>>8), extension=(uint8_t)s;
    unsigned feedback=1u^(((visible>>5)^visible)&1u);
    unsigned select=p->poly_select_delay;
    unsigned top=initializing ? 0u :
        (select ? (feedback & p->poly_feedback_delay) : (extension&1u));
    uint8_t next_visible=(uint8_t)((visible>>1)|(((s>>16)&1u)<<7));
    uint8_t next_extension=(uint8_t)((extension>>1)|(feedback<<7));
    p->poly_shared=(top<<16)|((uint32_t)next_visible<<8)|next_extension;
    p->poly_feedback_delay=(uint8_t)select;
    p->poly_select_delay=(uint8_t)((p->audctl>>7)&1u);
    p->noise_history[2]=(uint8_t)(((unsigned)p->noise_history[2]<<1 | ((visible>>1)&1u))&15u);
}

static void clock_waveform(Atari8Pokey *p, unsigned ch)
{
    if(ch==3u)p->receive_timer4_pulse=true;
    uint8_t mode = p->audc[ch];
    /* The poly5 gating path adds one clock beyond the channel delay. */
    if (!(mode & 0x80) && !((p->noise_history[1] >> (ch+1u)) & 1u))
        return;
    if (mode & 0x20) {
        p->output[ch] ^= 1;
    } else {
        unsigned poly = (mode & 0x40) ? 0 : 2;
        p->output[ch] = (uint8_t)((p->noise_history[poly] >> ch) & 1u);
    }
}

void atari8_pokey_reset(Atari8Pokey *p, bool ntsc)
{
    memset(p, 0, sizeof(*p));
    p->initial_poly_delay = true;
    p->idle_receive_state=2u;
    p->clock_hz = ntsc ? 1789773u : 1773447u;
    /* Deterministic playback reset, not physical power-up state. */
    p->skctl = 3;
    p->pot_count = 228;
    p->poly[0] = 15u;
    p->poly[1] = 31u;
    p->poly_shared = 0x100ffu;
    p->filter_latch[0] = p->filter_latch[1] = 1;
    for (unsigned ch = 0; ch < 4; ++ch)
        p->counter[ch] = 1;
}

#define CLOCK_UNDO_PROFILE_MASK 3u
#define CLOCK_UNDO_STIMER 0x80u
static bool write_register(Atari8Pokey *p,uint8_t reg,uint8_t value);
bool atari8_pokey_write(Atari8Pokey *p, uint8_t reg, uint8_t value)
{
    uint8_t profile=(uint8_t)(p->experimental_stimer|(p->experimental_slow_irq<<1));
    unsigned changed=p->audctl^value,route_changed=changed&~6u;
    bool link_undo=p->clock_undo_valid&&
        (p->clock_undo_bit==0x08u||p->clock_undo_bit==0x10u)&&
        profile==(p->clock_undo_profile&CLOCK_UNDO_PROFILE_MASK);
    bool inverse_filters=link_undo&&((value^p->clock_undo_ctl)&~6u)==0u&&
        route_changed==p->clock_undo_bit;
    if(p->clock_undo_valid&&reg==8u&&profile==(p->clock_undo_profile&CLOCK_UNDO_PROFILE_MASK)&&
       ((value==p->clock_undo_ctl&&changed==p->clock_undo_bit)||inverse_filters)){
        /* Filter-only writes do not clock timers or latches. Restore the
         * old routing representation and apply the final filter enables. */
        bool reset_link=(p->clock_undo_profile&CLOCK_UNDO_STIMER)!=0;
        memcpy(p,p->clock_undo,offsetof(Atari8Pokey,clock_undo));
        p->clock_undo_valid=false;
        /* An intervening same-clock strobe also belongs to this physical
         * timer state. Reapply it before the final filter enables. */
        if(reset_link)write_register(p,9,0);
        return value==p->audctl||write_register(p,reg,value);
    }
    if(reg==9u&&link_undo&&p->experimental_stimer){
        /* No clock or other accepted register write intervened. STIMER's
         * value is ignored and repeated strobes on this clock coalesce. */
        bool ok=write_register(p,reg,value);
        if(ok)p->clock_undo_profile|=CLOCK_UNDO_STIMER;
        return ok;
    }
    bool keep=reg==8u&&link_undo&&route_changed==0u;
    bool save_link=(route_changed==0x10u&&(p->audctl&0x40u))||
                   (route_changed==0x08u&&(p->audctl&0x20u));
    /* An unclocked STIMER strobe is part of the saved state. An
     * inverse link write must retain that reset, not discard it. */
    bool fresh_link=save_link&&p->experimental_stimer&&p->stimer_fresh&&p->stimer_delay==4u;
    bool save=reg==8u&&!p->initial_poly_delay&&(!p->stimer_delay||fresh_link)&&
        !p->experimental_slow_irq&&(p->skctl&3u)&&!(p->skctl&0xf8u)&&
        (((changed==0x40u||changed==0x41u)&&(p->audctl&0x10u))||
         ((changed==0x20u||changed==0x21u)&&(p->audctl&0x08u))||save_link);
    if(save){
        memcpy(p->clock_undo,p,offsetof(Atari8Pokey,clock_undo));
        p->clock_undo_ctl=p->audctl;
        p->clock_undo_bit=(uint8_t)(save_link?route_changed:changed);
        p->clock_undo_profile=profile;
    }
    bool ok=write_register(p,reg,value);
    /* Other accepted writes invalidate the snapshot; rejected writes and
     * filter-only AUDCTL writes leave an eligible link inverse intact. */
    if(ok)p->clock_undo_valid=save||keep;
    return ok;
}
static bool write_register(Atari8Pokey *p,uint8_t reg,uint8_t value)
{
    if (reg < 8) {
        unsigned ch = reg / 2;
        if (!(reg & 1)) {
            p->audf[ch] = value;
        } else {
            p->audc[ch] = value;
        }
        return true;
    }
    if (reg == 8) {
        if (p->audctl != value) {
            uint8_t old = p->audctl, changed = old ^ value;
            unsigned compound_low_borrow[2]={0,0},compound_high_count[2]={0,0};
            unsigned compound_raw_low[2]={0,0},compound_raw_high[2]={0,0};
            bool compound_reload_low[2]={false,false};
            bool compound_terminal_high[2]={false,false};
            for(unsigned low=0;low<4u;low+=2u){
                unsigned link_bit=low?8u:16u,clock_bit=low?32u:64u;
                if((old&link_bit)&&!(old&clock_bit)&&!(value&link_bit)&&(value&clock_bit)&&
                   !p->experimental_slow_irq&&!p->stimer_delay&&
                   p->slow_high_delay[low+1u]==1u&&!p->slow_pair_event[low+1u])
                    compound_terminal_high[low/2u]=true;
            }
            for(unsigned low=0;low<4u;low+=2u){
                unsigned link_bit=low?8u:16u,clock_bit=low?32u:64u;
                if((old&link_bit)&&!(old&clock_bit)&&!(value&link_bit)&&(value&clock_bit)&&
                   !p->experimental_slow_irq&&!p->stimer_delay&&!p->slow_join_origin_delay[low/2u]&&
                   p->slow_high_delay[low+1u]&&p->slow_pair_event[low+1u])
                    compound_reload_low[low/2u]=true;
            }
            for(unsigned low=0;low<4u;low+=2u){
                unsigned link_bit=low?8u:16u,clock_bit=low?32u:64u;
                unsigned lo=p->counter[low],hi=p->counter[low+1u];
                if((old&link_bit)&&!(old&clock_bit)&&!(value&link_bit)&&(value&clock_bit)&&
                   !p->experimental_slow_irq&&!p->stimer_delay&&!p->slow_join_origin_delay[low/2u]&&
                   !p->fast_borrow[low]&&!p->fast_borrow[low+1u]&&!p->deferred_join_event[low]&&
                   !p->unjoin_delayed_high[low+1u]&&p->slow_high_delay[low+1u]<=1u&&
                   !p->borrow_skip_slow[low]&&!p->borrow_skip_slow[low+1u]&&
                   (slow_edge_distance(p,old)>4u||lo>1u)&&lo>=1u&&lo<=256u&&hi>=lo&&(hi-lo)%256u==0u){
                    compound_raw_low[low/2u]=lo;
                    compound_raw_high[low/2u]=(hi-lo)/256u+1u;
                }
            }
            bool compound_high_carry[2]={false,false};
            for(unsigned low=0;low<4u;low+=2u){
                unsigned link_bit=low?8u:16u,clock_bit=low?32u:64u;
                if((old&link_bit)&&!(old&clock_bit)&&!(value&link_bit)&&(value&clock_bit)&&
                   p->slow_join_origin_delay[low/2u]&&p->counter[low]==1u&&
                   !p->experimental_slow_irq&&!p->stimer_delay)
                {
                    unsigned delay=p->slow_join_origin_delay[low/2u];
                    unsigned origin=(unsigned)p->slow_join_origin_high[low/2u]+1u;
                    compound_low_borrow[low/2u]=delay;
                    compound_high_count[low/2u]=origin;
                    compound_high_carry[low/2u]=delay==1u&&delay<p->slow_join_origin_start[low/2u]&&origin>1u;
                }
            }
            /* Unlinking changes the filter path, not the deadline of a
             * raw borrow already propagating through the fast low timer. */
            unsigned retained_low_filter=0;
            bool retain_joining=(old&0x28u)==0x20u&&(value&0x28u)==0x28u;
            bool retain_clock=(old&0x28u)==0x28u&&(value&0x28u)==0x08u;
            if((((old&0x28u)==0x28u&&(value&0x28u)==0x20u)||retain_joining||retain_clock)&&
               !p->experimental_slow_irq&&!receive_held(p)&&p->counter[2]>=1u&&p->counter[2]<=4u&&
               (!p->stimer_delay||p->stimer_fast_pending[2]))
                retained_low_filter=p->counter[2];
            uint8_t same_clock=p->same_clock_join;
            p->same_clock_join=0;
            bool mux_pending_before=p->mux_active!=0;
            /* The old source pulse two clocks away has not passed the
             * selector when the slow clock is changed during Init. */
            if ((changed&1u) && !(p->skctl&3u) && p->init_pending_pulse==6u)
                p->init_pending_pulse=0;
            /* Edges that already entered the selector survive a write.
             * The sixth-clock Init edge is still controlled by the mux. */
            if ((changed&1u) && !(p->skctl&3u) && p->mux_held) {
                /* Switching back on the Init entry clock cancels the two
                 * adjacent queued edges. The older edge can still advance
                 * an independent counter without causing a borrow. */
                if (!p->init_hold_clocks && p->mux_active==6u && (p->mux_pipeline&48u)==48u) {
                    p->mux_init_credit=true;
                    p->mux_pipeline&=(uint8_t)~48u;
                } else
                    p->mux_pipeline&=(uint8_t)~32u;
            }
            if ((changed&1u) && (p->skctl&3u) && !p->experimental_slow_irq) {
                if (!p->mux_active) {
                    unsigned d=slow_edge_distance(p,old);
                    p->mux_pipeline=(uint8_t)(d && d<=5u ? (1u<<(d-1u)) : 0u);
                }
                p->mux_active=5u;
            }
            p->audctl = value;
            /* Channel 3 clocks filter 1; changing its clock invalidates
             * that pipeline. Source clock changes preserve filter samples. */
            if (changed&0x08u) {
                p->filter_timing_history[1]=0;
                /* Pairing slow timers does not change the low clock's
                 * already committed filter pulse. */
                if ((old|value)&0x20u) p->filter_timing_history[0]=0;
            }
            else if (changed&0x20u) p->filter_timing_history[0]=0;
            /* STIMER has captured AUDF at T+3; its T+4 reload uses the
             * clock mode selected on that final clock. */
            if (p->experimental_stimer && p->stimer_delay==1u) {
                for (unsigned ch=0;ch<4;ch+=2) {
                    if (linked(old,ch)!=linked(value,ch)) {
                        /* STIMER sampled both AUDF bytes before this write.
                         * Re-encode those values for the newly selected
                         * routing and clock without sampling them again. */
                        bool oldfast=fast_timer(old,ch), newfast=fast_timer(value,ch);
                        uint32_t low=p->stimer_reload[ch]-(oldfast ? 4u : 1u);
                        uint32_t high=linked(old,ch) ?
                            (p->stimer_reload[ch+1]-(oldfast ? 7u : 1u)-low)/256u :
                            p->stimer_reload[ch+1]-1u;
                        p->stimer_reload[ch]=low+(newfast ? 4u : 1u);
                        p->stimer_reload[ch+1]=linked(value,ch) ?
                            high*256u+low+(newfast ? 7u : 1u) : high+1u;
                    }
                    if (!linked(old,ch) && !linked(value,ch) &&
                        fast_timer(old,ch)!=fast_timer(value,ch)) {
                        if (fast_timer(value,ch)) p->stimer_reload[ch]+=3u;
                        else p->stimer_reload[ch]-=3u;
                    }
                }
            }
            /* A masked queued pulse must stay masked when its joined pair
             * returns to fast clocking; the converter consumes that credit. */
            if (changed&1u) for(unsigned c=0;c<4u;++c){
                unsigned low=c&~1u;
                uint8_t cb=low?0x20u:0x40u,lb=low?0x08u:0x10u;
                bool held=(changed&cb)&&!(old&cb)&&(value&cb)&&
                    (old&value&lb)&&!(changed&lb);
                if(!held)p->borrow_skip_slow[c]=false;
            }
            /* Changes to one pair do not reset the independent pair. */
            bool pending_slow_wrap_at_write[4]={false};
            for (unsigned c=1;c<4;c+=2)
                pending_slow_wrap_at_write[c]=p->slow_pair_event[c]!=0;
            unsigned affected=0;
            for (unsigned ch=0;ch<4;ch+=2) {
                uint8_t clock_bit=ch ? 0x20u : 0x40u;
                uint8_t link_bit=ch ? 0x08u : 0x10u;
                /* Before the old source pulse retires, an inverse link
                 * write must recover the physical independent count. Only
                 * a carry which has already crossed the gate survives. */
                unsigned origin_delay=p->slow_join_origin_delay[ch/2u];
                if ((changed&link_bit) && !(value&link_bit) && !(changed&clock_bit) &&
                    !(old&clock_bit) && origin_delay) {
                    unsigned origin=(unsigned)p->slow_join_origin_high[ch/2u]+1u;
                    bool carried=origin_delay==1u && origin_delay<p->slow_join_origin_start[ch/2u] &&
                        p->counter[ch]==1u && origin>1u;
                    p->counter[ch+1u]=carried ? origin-2u : origin;
                    if(carried) {
                        p->unjoin_wrap_low[ch]=true;
                        p->borrow_skip_slow[ch+1u]=true;
                        if(origin==2u) {
                            p->counter[ch+1u]=(unsigned)p->audf[ch+1u]+1u;
                            p->unjoin_delayed_high[ch+1u]=4u;
                            p->unjoin_capture_high[ch+1u]=true;
                            if(ch==2u) {
                                if(filter_enabled(old,1)&&(p->filter_enabled_history[1]&1u))
                                    p->slow_filter_capture[3]=2u;
                                p->filter_unjoin_early=true;
                            }
                        }
                    }
                    p->slow_join_origin_delay[ch/2u]=0;
                    p->slow_join_high_pending[ch+1u]=false;
                    p->join_last_low[ch]=false;
                    continue;
                }
                if ((changed&(link_bit|clock_bit|1u)) && route_origin_borrow(p,ch,old)) continue;
                if ((changed&link_bit) &&
                    (((old|value)&clock_bit) ||
                     !relink_slow_timers(p,ch,old,(value&link_bit)!=0,!mux_pending_before))) {
                    unsigned distance=slow_edge_distance(p,old);
                    if ((value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq &&
                        (!p->stimer_delay||p->stimer_fast_pending[ch+1]) &&
                        p->unjoin_delayed_high[ch+1]>=2u) {
                        /* Resume the event in the linked timer pipeline;
                         * keeping the independent countdown would fire it
                         * twice and reload the low byte one clock early. */
                        p->counter[ch+1]=p->unjoin_delayed_high[ch+1];
                        p->unjoin_capture_high[ch+1]=false;
                        p->unjoin_delayed_high[ch+1]=0;
                        p->borrow_skip_slow[ch+1]=false;
                        p->fast_reload_valid[ch+1]=false;
                    } else if ((value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        !p->borrow_skip_slow[ch+1] && p->counter[ch+1]==1u && distance>=1u && distance<=4u &&
                        p->counter[ch]>0u) {
                        /* The slow high timer has already begun its final
                         * borrow. It still reloads the newly joined pair. */
                        p->join_late_low[ch+1]=p->counter[ch]==1u && distance==4u &&
                            p->previous_audf[ch]<=1u;
                        p->counter[ch+1]=distance;
                        p->stimer_fast_pending[ch+1]=true;
                        p->join_pending_borrow[ch+1]=true;
                        if (p->counter[ch]==1u) {
                            /* The low event was already committed before
                             * the join and retains its captured reload. */
                            p->join_last_low[ch]=true;
                            p->join_last_freq[ch]=p->previous_audf[ch];
                        }
                        p->join_preserve_low[ch+1]=distance==1u;
                        if (distance==1u && p->counter[ch]==1u) {
                            /* Both borrows complete now: the pair reload
                             * captures the frequency from the prior clock. */
                            p->join_preserve_low[ch+1]=false;
                            p->fast_reload_capture[ch+1]=p->previous_audf[ch];
                            p->fast_reload_high[ch+1]=p->previous_audf[ch+1];
                            p->fast_reload_valid[ch+1]=true;
                        }
                    } else if ((value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        !p->borrow_skip_slow[ch+1] && distance>=1u && distance<=4u &&
                        p->counter[ch+1]>=2u && p->counter[ch+1]<=256u && p->counter[ch]>=1u) {
                        /* A slow edge already in flight consumes one high
                         * count after the timers are joined. Preserve an
                         * independent low reload already in its last clock. */
                        if (p->counter[ch]==1u) {
                            p->join_last_low[ch]=true;
                            p->join_last_freq[ch]=p->previous_audf[ch];
                            p->counter[ch+1]=(p->counter[ch+1]-2u)*256u+
                                p->join_last_freq[ch]+8u;
                        } else p->counter[ch+1]=(p->counter[ch+1]-2u)*256u+p->counter[ch]+3u;
                    } else if ((value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        p->counter[ch+1] && p->counter[ch+1]<=256u && p->counter[ch]>=1u &&
                        (p->borrow_skip_slow[ch+1] || distance==0u || distance>4u)) {
                        /* A masked slow edge cannot reload the high timer
                         * after it rejoins the fast pair. */
                        p->borrow_skip_slow[ch+1]=false;
                        /* Combine the independent high count with the
                         * remaining phase of the fast low timer. */
                        if (p->counter[ch]==1u) {
                            /* The independent low event is already due. Its
                             * captured reload completes before the low byte
                             * begins wrapping as part of the joined pair. */
                            p->join_last_low[ch]=true;
                            p->join_last_freq[ch]=p->previous_audf[ch];
                            p->counter[ch+1]=(p->counter[ch+1]-1u)*256u+
                                p->join_last_freq[ch]+8u;
                        } else
                            p->counter[ch+1]=(p->counter[ch+1]-1u)*256u+p->counter[ch]+3u;
                    } else if (!(value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        !p->unjoin_delayed_high[ch+1] &&
                        p->counter[ch+1]>=2u && p->counter[ch+1]<=4u &&
                        (p->counter[ch]>p->counter[ch+1] ||
                         (p->join_pending_borrow[ch+1] && p->counter[ch]>=1u))) {
                        /* The high event is already in flight; the low byte
                         * continues independently without a fresh reload,
                         * including after a brief join on a pending borrow. */
                        /* If its event was already committed while linked,
                         * the low byte wraps once after the separation. */
                        p->unjoin_wrap_low[ch]=p->join_pending_borrow[ch+1] &&
                            p->counter[ch]==1u;
                        p->join_pending_borrow[ch+1]=false;
                        p->join_late_low[ch+1]=false;
                        p->join_preserve_low[ch+1]=false;
                        p->unjoin_capture_high[ch+1]=true;
                        p->unjoin_delayed_high[ch+1]=(uint8_t)p->counter[ch+1];
                        p->counter[ch+1]=(uint32_t)p->audf[ch+1]+1u;
                        p->borrow_skip_slow[ch+1]=distance>0u &&
                            distance<=p->unjoin_delayed_high[ch+1]+3u;
                    } else if (!(value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        !p->unjoin_delayed_high[ch+1] && p->counter[ch+1]==1u &&
                        p->fast_reload_valid[ch+1]) {
                        /* The pair has captured both AUDF bytes; complete
                         * its reload and high event after unlinking. */
                        if (p->join_pending_borrow[ch+1] && p->counter[ch]==1u) {
                            /* Both events finish now; retain the captured
                             * low frequency for its independent reload. */
                            p->fast_reload_capture[ch]=p->fast_reload_capture[ch+1];
                            p->fast_reload_valid[ch]=true;
                        } else p->counter[ch]=(uint32_t)p->fast_reload_capture[ch+1]+5u;
                        p->counter[ch+1]=(uint32_t)p->fast_reload_high[ch+1]+1u;
                        p->unjoin_delayed_high[ch+1]=1u;
                        p->join_pending_borrow[ch+1]=false;
                        p->join_late_low[ch+1]=false;
                        p->join_preserve_low[ch+1]=false;
                        p->fast_reload_valid[ch+1]=false;
                        p->borrow_skip_slow[ch+1]=distance>0u && distance<=4u;
                    } else if (!(value&link_bit) && (old&clock_bit) && !(changed&clock_bit) &&
                        !p->experimental_slow_irq && !p->stimer_delay &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1] &&
                        !p->borrow_skip_slow[ch+1] && !p->deferred_join_event[ch] &&
                        !p->join_pending_borrow[ch+1] && !p->join_preserve_low[ch+1] &&
                        !p->join_last_low[ch] && !p->unjoin_last_low[ch] && !p->unjoin_delayed_high[ch+1] &&
                        p->counter[ch]>=1u && p->counter[ch+1]>=p->counter[ch]+3u &&
                        (p->counter[ch+1]-p->counter[ch]-3u)%256u==0u &&
                        (p->counter[ch+1]-p->counter[ch]-3u)/256u<256u) {
                        /* Separate the aggregate high count without changing
                         * the fast low timer's current phase. */
                        if (p->counter[ch]==1u) {
                            p->unjoin_last_low[ch]=true;
                            if (p->counter[ch+1]==4u) {
                                /* The in-flight high event captures its AUDF
                                 * on the penultimate clock after separation. */
                                p->unjoin_delayed_high[ch+1]=4u;
                                p->unjoin_capture_high[ch+1]=true;
                            }
                        }
                        p->counter[ch+1]=(p->counter[ch+1]-p->counter[ch]-3u)/256u+1u;
                        /* The imminent slow edge began before unlinking or
                         * overlaps the pending high-timer reload. */
                        p->borrow_skip_slow[ch+1]=distance>0u &&
                            (distance<=4u || (p->unjoin_delayed_high[ch+1] && distance<=7u));
                    } else affected|=3u<<ch;
                }
                if ((changed&link_bit) && !(value&link_bit) && !(changed&clock_bit) &&
                    !(old&clock_bit) && p->slow_pair_event[ch+1u]) {
                    /* The pair reload has not yet reached the low timer.
                     * Unlinking preserves its wrapped 8-bit count. */
                    p->counter[ch]=256u;
                }
                if (changed&(link_bit|clock_bit)) p->slow_pair_event[ch+1u]=0;
                if (!(changed&clock_bit)) continue;
                bool old_capture_valid=p->fast_reload_valid[ch];
                uint8_t old_capture=p->fast_reload_capture[ch];
                p->fast_reload_valid[ch]=false;
                if ((old|value)&link_bit) {
                    if((same_clock&(1u<<(ch/2u))) || !convert_linked_clock(p,ch,old,value))
                        affected|=3u<<ch; /* pending/routing transitions remain separate */
                } else if (!p->fast_borrow[ch]) {
                    unsigned distance=slow_edge_distance(p,value);
                    /* In either direction only the old divider could
                     * have a pulse in flight before this write. */
                    if (changed&1u) distance=slow_edge_distance(p,old);
                    bool in_flight=distance>0u && distance<=4u;
                    if (value&clock_bit) {
                        bool masked=p->borrow_skip_slow[ch];
                        p->borrow_skip_slow[ch]=false;
                        if (!masked && p->counter[ch]==1u && in_flight) {
                            /* Preserve a slow underflow already in flight. */
                            p->fast_borrow[ch]=(uint8_t)distance;
                            p->fast_borrow_real[ch]=true;
                            p->fast_borrow_capture[ch]=p->previous_audf[ch];
                        } else {
                            p->counter[ch]+=(!masked && in_flight) ? 3u : 4u;
                        }
                    } else if (p->counter[ch]>4u) {
                        p->counter[ch]-=in_flight ? 3u : 4u;
                    } else {
                        /* The pending fast borrow, including its first
                         * clock, completes even after selecting slow. */
                        p->fast_borrow[ch]=(uint8_t)p->counter[ch];
                        p->fast_borrow_real[ch]=!p->experimental_stimer || !p->stimer_delay || p->stimer_fast_pending[ch];
                        p->fast_borrow_capture[ch]=p->counter[ch]==1u&&old_capture_valid ? old_capture : p->audf[ch];
                        p->counter[ch]=1u; /* replaced at borrow completion */
                    }
                }
            }
            /* AUDCTL does not reset waveform latches. Remaining counter
             * restarts for fast linked transitions are approximate. */
            if (affected) {
                uint8_t pending[4]={0}, pending_high[4]={0}, fast_to_slow[4]={0}, wrap_to_slow[4]={0};
                uint32_t high_to_slow[4]={0}, undo_low[4]={0}, undo_high[4]={0};
                uint32_t split_low[4]={0}, split_high[4]={0}, wrap_high[4]={0};
                for (unsigned ch=0;ch<4;ch+=2) {
                    uint32_t lo=p->counter[ch], hi=p->counter[ch+1u];
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq && hi>=2u && hi<=3u &&
                        lo>=hi+253u && lo<=hi+256u && !p->deferred_join_event[ch] &&
                        !p->unjoin_delayed_high[ch+1u]) {
                        /* Low output already retired; its wrapped count
                         * continues. The high borrow samples AUDF on its
                         * original penultimate clock after the split. */
                        split_low[ch]=lo-4u;
                        split_high[ch]=(uint32_t)p->audf[ch+1u]+1u;
                        pending_high[ch+1u]=(uint8_t)hi;
                    }
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq && hi==1u && lo>=254u && lo<=257u &&
                        p->fast_reload_valid[ch+1u] && !p->deferred_join_event[ch] &&
                        !p->unjoin_delayed_high[ch+1u]) {
                        /* The pair already sampled both AUDF bytes. Keep
                         * that reload and the high output due next clock;
                         * neither may be replaced by this clock's AUDF. */
                        split_low[ch]=(uint32_t)p->fast_reload_capture[ch+1u]+1u;
                        split_high[ch]=(uint32_t)p->fast_reload_high[ch+1u]+1u;
                        pending_high[ch+1u]=1u;
                    }
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq && lo>4u && lo<=260u &&
                        hi>=lo+3u && (hi-lo-3u)%256u==0u && (hi-lo-3u)/256u<256u &&
                        !p->deferred_join_event[ch] && !p->unjoin_delayed_high[ch+1u]) {
                        /* Split a nonterminal fast pair into independent
                         * slow counts. A slow pulse already in flight still
                         * belongs to the old routing, not either new timer.
                         * The queued old pulse is masked after conversion,
                         * including a simultaneous divider selection. */
                        split_low[ch]=lo-4u;
                        split_high[ch]=(hi-lo-3u)/256u+1u;
                    }
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq && lo==1u && hi>=260u &&
                        (hi-4u)%256u==0u && (hi-4u)/256u<=256u &&
                        !p->deferred_join_event[ch] && !p->unjoin_delayed_high[ch+1u])
                        /* The committed low event wraps the joined byte;
                         * the independent high byte keeps its own phase. */
                        wrap_high[ch]=(hi-4u)/256u;
                    if ((same_clock&(1u<<(ch/2u))) && (affected&(1u<<ch)) &&
                        linked(old,ch) && fast_timer(old,ch) && !linked(value,ch) &&
                        !fast_timer(value,ch) && !(changed&1u) && !p->stimer_delay) {
                        /* No timer clock has elapsed since the join. */
                        undo_low[ch]=p->same_clock_low[ch/2u];
                        undo_high[ch]=p->same_clock_high[ch/2u];
                    }
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq &&
                        p->counter[ch]==1u && p->counter[ch+1u]==4u)
                        wrap_to_slow[ch]=1u;
                    if ((affected&(1u<<ch)) && linked(old,ch) && fast_timer(old,ch) &&
                        !linked(value,ch) && !fast_timer(value,ch) && !p->stimer_delay &&
                        !p->experimental_slow_irq &&
                        p->counter[ch]>=2u && p->counter[ch]<=4u)
                    {
                        uint32_t low=p->counter[ch], high=p->counter[ch+1u];
                        unsigned distance=slow_edge_distance(p,value);
                        /* The source mux may still carry an old-divider
                         * pulse; the new divider phase cannot replace it. */
                        if((changed&1u)&&p->mux_active){
                            distance=0;
                            for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
                        }
                        fast_to_slow[ch]=(uint8_t)low;
                        /* The high byte retains its joined phase while
                         * the pending slow edge completes after separation. */
                        if (distance>=2u && distance<=4u && high>=low+3u &&
                            (high-low-3u)%256u==0u && (high-low-3u)/256u<255u)
                            high_to_slow[ch]=(high-low-3u)/256u+2u;
                        /* Split the independent high byte away from the
                         * pending pulse, or mask its distance-one pulse
                         * below while the already-started low borrow runs. */
                        if ((distance<=1u || distance>4u) && high>=low+3u &&
                            (high-low-3u)%256u==0u && (high-low-3u)/256u<256u)
                            high_to_slow[ch]=(high-low-3u)/256u+1u;
                    }
                }
                bool preserve[4]={false}, skip_high[4]={false};
                for (unsigned ch=0;ch<4;ch+=2) if ((affected&(1u<<ch)) && p->stimer_delay) {
                    unsigned distance=slow_edge_distance(p,old);
                    if(linked(old,ch)&&linked(value,ch)&&fast_timer(old,ch)&&!fast_timer(value,ch)&&
                       p->stimer_fast_pending[ch+1u]&&p->counter[ch+1u]>=1u&&
                       p->counter[ch+1u]<=p->stimer_delay){
                        pending_high[ch+1u]=(uint8_t)p->counter[ch+1u];
                        p->stimer_high_from_linked[ch/2u]=true;
                        skip_high[ch+1u]=true;
                    }
                    if (!p->stimer_pair_mode_change[ch/2u] &&
                        !linked(old,ch) && linked(value,ch) && fast_timer(old,ch) &&
                        p->counter[ch+1u]==1u && !p->borrow_skip_slow[ch+1u] &&
                        distance>=1u && distance<=4u && distance<=p->stimer_delay) {
                        /* A slow high edge already in flight still clocks
                         * during the STIMER reset window. */
                        pending_high[ch+1u]=(uint8_t)distance;
                    }
                    if (!p->stimer_pair_mode_change[ch/2u] && linked(old,ch) &&
                        !linked(value,ch) && distance>0u && distance<=4u &&
                        distance<=p->stimer_delay)
                        skip_high[ch+1u]=true;
                    if (!p->stimer_pair_mode_change[ch/2u] && linked(old,ch) &&
                        !linked(value,ch) && fast_timer(old,ch) &&
                        p->stimer_fast_pending[ch+1u] && p->counter[ch+1u]>=1u &&
                        p->counter[ch+1u]<=p->stimer_delay) {
                        /* A high event committed by the joined pair keeps
                         * its remaining clocks through the STIMER window. */
                        pending_high[ch+1u]=(uint8_t)p->counter[ch+1u];
                        p->stimer_high_from_linked[ch/2u]=true;
                        skip_high[ch+1u]=distance>0u && distance<=pending_high[ch+1u]+3u;
                    }
                    if (linked(old,ch) && !linked(value,ch) && p->slow_high_delay[ch+1u]) {
                        pending_high[ch+1u]=p->slow_high_delay[ch+1u];
                        p->stimer_high_from_linked[ch/2u]=true;
                    }
                    if (p->stimer_high_from_linked[ch/2u] && p->unjoin_delayed_high[ch+1u] &&
                        p->unjoin_delayed_high[ch+1u]<=p->stimer_delay)
                        pending_high[ch+1u]=p->unjoin_delayed_high[ch+1u];
                    if (p->stimer_pair_mode_change[ch/2u] && linked(old,ch) && !linked(value,ch) &&
                        p->unjoin_delayed_high[ch+1u] && p->unjoin_delayed_high[ch+1u]<=p->stimer_delay) {
                        /* A pending slow high event survives the second
                         * routing change; mask its overlapping slow edge. */
                        pending_high[ch+1u]=p->unjoin_delayed_high[ch+1u];
                        skip_high[ch+1u]=distance>0u && distance<=pending_high[ch+1u]+3u;
                    }
                    p->stimer_pair_mode_change[ch/2u]=true;
                    pending[ch]=p->deferred_join_event[ch];
                    preserve[ch]=p->deferred_preserve_reset[ch];
                    if (!pending[ch] && p->stimer_fast_pending[ch] &&
                        p->counter[ch]>=1u && p->counter[ch]<=p->stimer_delay) {
                        /* A fast event committed before STIMER survives a
                         * routing change up to the final reset clock. */
                        pending[ch]=(uint8_t)p->counter[ch];
                        preserve[ch]=true;
                    }
                }
                if (!p->stimer_delay) {
                    for (unsigned ch=0;ch<4;ch+=2) {
                        if ((affected&(1u<<ch)) && linked(old,ch) && !fast_timer(old,ch) &&
                            pending_slow_wrap_at_write[ch+1u] && p->slow_high_delay[ch+1u])
                            pending_high[ch+1u]=p->slow_high_delay[ch+1u];
                    }
                }
                /* Convert counts owed by the independent slow timers.
                 * Borrow events already in flight survive the clock change. */
                uint32_t carry_low[2]={0,0}, carry_high[2]={0,0};
                unsigned distance=slow_edge_distance(p,old);
                for (unsigned ch=0;ch<4;ch+=2) {
                    bool initial=p->initial_poly_delay && p->counter[ch]==1u &&
                        p->counter[ch+1u]==1u && !p->output[ch] && !p->output[ch+1u];
                    bool pending=distance>=2u && distance<=4u;
                    if ((initial || (!p->initial_poly_delay && !mux_pending_before &&
                         (distance>4u || distance<=1u || pending))) &&
                        (p->skctl&3u) && !p->experimental_slow_irq && !p->stimer_delay &&
                        !linked(old,ch) && !fast_timer(old,ch) && linked(value,ch) && fast_timer(value,ch) &&
                        p->counter[ch]>=1u && p->counter[ch]<=256u &&
                        p->counter[ch+1u]>=1u && p->counter[ch+1u]<=256u &&
                        !p->borrow_skip_slow[ch] && !p->borrow_skip_slow[ch+1u] &&
                        !p->fast_borrow[ch] && !p->fast_borrow[ch+1u]) {
                        carry_low[ch/2u]=p->counter[ch];
                        carry_high[ch/2u]=p->counter[ch+1u];
                        if (!p->initial_poly_delay && distance==1u &&
                            !p->deferred_join_event[ch] && !p->unjoin_delayed_high[ch+1u] &&
                            !p->slow_high_delay[ch+1u]) {
                            p->same_clock_join|=(uint8_t)(1u<<(ch/2u));
                            p->same_clock_low[ch/2u]=(uint16_t)p->counter[ch];
                            p->same_clock_high[ch/2u]=(uint16_t)p->counter[ch+1u];
                        }
                    }
                }
                uint8_t retained_capture=p->slow_filter_capture[2];
                uint8_t retained_high_capture=p->slow_filter_capture[3];
                bool retained_high_sampled=p->filter_unjoin_early;
                bool retained_high_arm=p->filter_unjoin_arm;
                restart_channels(p,affected,false);
                /* A retained high waveform likewise keeps the fact that
                 * its filter sample was already taken (or canceled). */
                if(pending_high[3]&&retained_high_sampled){
                    p->slow_filter_capture[3]=retained_high_capture;
                    p->filter_unjoin_early=true;
                    p->filter_unjoin_arm=retained_high_arm;
                }
                /* A preserved low borrow keeps its already sampled filter
                 * event when this write only re-encodes the timer state. */
                if(pending[2]&&(retained_capture&LOW_FILTER_RETAINED))
                    p->slow_filter_capture[2]=retained_capture;
                for (unsigned ch=0;ch<4;ch+=2) if (wrap_high[ch]) {
                    /* Three fast clocks have already advanced the wrapped
                     * low byte before its waveform event reaches output. */
                    /* Distance zero leaves a full period until the next
                     * slow pulse. At one the arriving slow pulse consumes
                     * one low count, but must not consume the high byte.
                     * Divider changes use the actual selector queue. */
                    unsigned d=slow_edge_distance(p,value);
                    if((changed&1u)&&p->mux_active){
                        d=0;for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){d=j+1u;break;}
                    }
                    p->counter[ch]=d==1u?254u:253u;
                    /* Old-routing source pulses do not advance the high
                     * byte that has just become independent. */
                    if(d>0u&&d<=4u)p->borrow_skip_slow[ch+1u]=true;
                    if(d>1u&&d<=4u)p->borrow_skip_slow[ch]=true;
                    p->counter[ch+1u]=wrap_high[ch];
                    p->deferred_join_event[ch]=1u;
                    /* Its fast filter pulse already retired before this
                     * retained waveform; do not generate another sample. */
                    if (ch==2u) p->filter_early|=1u;
                }
                for (unsigned ch=0;ch<4;ch+=2) if (split_low[ch]) {
                    p->counter[ch]=split_low[ch];
                    p->counter[ch+1u]=split_high[ch];
                    unsigned d=slow_edge_distance(p,value);
                    if((changed&1u)&&p->mux_active){
                        d=0;for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){d=j+1u;break;}
                    }
                    if(d>0u&&d<=4u)p->borrow_skip_slow[ch]=p->borrow_skip_slow[ch+1u]=true;
                }
                for (unsigned ch=0;ch<4;ch+=2) if (undo_low[ch]) {
                    p->counter[ch]=undo_low[ch];
                    p->counter[ch+1u]=undo_high[ch];
                }
                for (unsigned ch=0;ch<4;ch+=2) if (wrap_to_slow[ch]) {
                    unsigned distance=slow_edge_distance(p,value);
                    if((changed&1u)&&p->mux_active){
                        distance=0;for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
                        p->mux_block[ch+1u]=8u;
                    }
                    /* The low byte wraps while both committed output
                     * events continue after separating the timers. Three
                     * fast clocks have advanced the wrapped low byte. */
                    /* An already consumed source edge (distance zero) is
                     * as far away as the next full divider period. At one,
                     * the arriving edge consumes one low count. */
                    p->counter[ch]=distance==1u ? 254u : 253u;
                    /* These old source pulses preceded the write; reload
                     * also masks high pulses still propagating afterward. */
                    if (distance>=2u && distance<=4u) p->borrow_skip_slow[ch]=true;
                    if (distance>=1u && distance<=7u) p->borrow_skip_slow[ch+1u]=true;
                    p->deferred_join_event[ch]=1u;
                    /* Its fast filter pulse already retired before this
                     * retained waveform; do not generate another sample. */
                    if (ch==2u) p->filter_early|=1u;
                    p->unjoin_delayed_high[ch+1u]=4u;
                    p->unjoin_capture_high[ch+1u]=true;
                    if (ch==2u && !p->slow_filter_capture[3]) {
                        /* Keep the committed high filter deadline, and do
                         * not invent a pulse for a newly enabled filter. */
                        /* Use the sampled enable, not an intermediate
                         * AUDCTL value written without an intervening clock. */
                        if (p->filter_enabled_history[1]&1u) {
                            if (filter_enabled(value,1)) p->slow_filter_capture[3]=2u;
                            else p->filter_unjoin_arm=true; /* check next clock */
                        }
                        p->filter_unjoin_early=true;
                    }
                }
                for (unsigned ch=0;ch<4;ch+=2) if (fast_to_slow[ch]) {
                    /* A low borrow already started on the fast clock still
                     * completes after both routing and clock are changed. */
                    if (high_to_slow[ch]) p->counter[ch+1u]=high_to_slow[ch];
                    p->fast_borrow[ch]=fast_to_slow[ch];
                    p->fast_borrow_real[ch]=true;
                    p->fast_borrow_capture[ch]=p->audf[ch];
                    /* The coincident slow pulse belongs to old routing,
                     * not the newly independent high timer. */
                    unsigned high_edge=slow_edge_distance(p,value);
                    if((changed&1u)&&p->mux_active){
                        high_edge=0;
                        for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){high_edge=j+1u;break;}
                    }
                    if(high_edge==1u && high_to_slow[ch])
                        p->borrow_skip_slow[ch+1u]=true;
                }
                for (unsigned ch=0;ch<4;ch+=2) if (carry_low[ch/2u]) {
                    if (!p->initial_poly_delay && distance>=2u && distance<=4u) {
                        /* The old slow low borrow is already committed;
                         * a following STIMER cannot cancel its waveform. */
                        if(carry_low[ch/2u]==1u)p->stimer_fast_pending[ch]=true;
                        if(carry_high[ch/2u]==1u)p->stimer_fast_pending[ch+1u]=true;
                        if (ch==2u && carry_high[ch/2u]==1u && distance==2u && filter_enabled(value,1) &&
                            (p->filter_enabled_history[1]&15u)==15u)
                            p->filter_fast_join_pending=true;
                        if (carry_low[ch/2u]==1u && carry_high[ch/2u]==1u) {
                            p->counter[ch]=distance; p->counter[ch+1u]=distance;
                        } else if (carry_high[ch/2u]==1u) {
                            p->counter[ch]=carry_low[ch/2u]+3u;
                            p->counter[ch+1u]=distance;
                        } else if (carry_low[ch/2u]==1u) {
                            /* With one high count left after the old slow
                             * pulse, the retained low carry ends the pair.
                             * Otherwise its low byte wraps while that old
                             * low waveform event remains in flight. */
                            if (carry_high[ch/2u]==2u) {
                                /* The logical borrow assumes four fast
                                 * count edges; this old slow waveform has
                                 * only distance edges before completion. */
                                p->join_wrap_correction[ch/2u]=(uint8_t)(4u-distance);
                                p->counter[ch]=distance;
                                p->counter[ch+1u]=distance+3u;
                            } else {
                                /* 256 raw counts plus the output pipeline;
                                 * the earlier waveform keeps its own deadline. */
                                p->join_origin_high[ch/2u]=(uint8_t)(carry_high[ch/2u]-1u);
                                p->counter[ch]=260u;
                                p->deferred_join_event[ch]=(uint8_t)distance;
                                p->counter[ch+1u]=(carry_high[ch/2u]-2u)*256u+7u;
                                /* At distance two, the filter's sampling
                                 * clock is next; later cases arm it in step. */
                                if (ch==2u&&distance==2u&&filter_enabled(value,0)&&
                                   (p->filter_enabled_history[0]&3u)==3u) {
                                    p->filter_sample[0]=p->output[0];p->filter_delay[0]=1u;
                                }
                            }
                        } else {
                            /* Both independent counters have already seen
                             * the slow pulse, without generating a borrow. */
                            p->counter[ch]=carry_low[ch/2u]+3u;
                            p->counter[ch+1u]=(carry_high[ch/2u]-2u)*256u+carry_low[ch/2u]+6u;
                        }
                    } else {
                        uint32_t lo=carry_low[ch/2u], hi=carry_high[ch/2u];
                        /* The slow pulse has already counted, but its output is still in flight. */
                        if (!p->initial_poly_delay && distance==1u) {
                            lo=lo>1u ? lo-1u : (uint32_t)p->previous_audf[ch]+1u;
                            hi=hi>1u ? hi-1u : (uint32_t)p->previous_audf[ch+1u]+1u;
                        }
                        p->counter[ch]=lo+4u;
                        p->counter[ch+1u]=(hi-1u)*256u+lo+7u;
                    }
                }
                for (unsigned ch=0;ch<4;ch+=2) {
                    unsigned high=ch+1u, delay=pending_high[high];
                    if (!p->stimer_delay && pending_slow_wrap_at_write[high] && delay &&
                        linked(value,ch) && fast_timer(value,ch)) {
                        /* The committed slow pair reload reaches the newly
                         * selected fast counters after the remaining delay. */
                        p->counter[ch]+=delay; p->counter[high]+=delay;
                        p->slow_fast_capture[high]=delay>=2u;
                    }
                }
                for (unsigned ch=0;ch<4;ch+=2) if (pending[ch]) {
                    p->deferred_join_event[ch]=pending[ch];
                    p->deferred_preserve_reset[ch]=preserve[ch];
                    /* A retained waveform and a delivered slow pulse can
                     * be the same old borrow; retire it only once. */
                    unsigned edge=slow_edge_distance(p,value);
                    if(p->mux_active){
                        edge=0;for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){edge=j+1u;break;}
                    }
                    if(!fast_timer(value,ch)&&edge==pending[ch])p->borrow_skip_slow[ch]=true;
                }
                if (!p->initial_poly_delay && distance==1u) {
                    for (unsigned ch=0;ch<4;ch+=2) if (carry_low[ch/2u]) {
                        if (carry_low[ch/2u]==1u) p->deferred_join_event[ch]=1u;
                        if (carry_high[ch/2u]==1u) p->unjoin_delayed_high[ch+1u]=1u;
                    }
                }
                for (unsigned ch=1;ch<4;ch+=2) {
                    if (pending_high[ch]) {
                        p->unjoin_delayed_high[ch]=pending_high[ch];
                        /* A high borrow with one clock left already passed
                         * its filter sampling edge. Enabling the filter now
                         * must not create another sample at the output. */
                        if(ch==3u&&split_low[ch-1u])
                            p->filter_unjoin_early=true;
                        if (split_low[ch-1u] && pending_high[ch]>=2u) {
                            p->unjoin_capture_high[ch]=true;
                            /* Both queued old and newly selected raw pulses
                             * can overlap the retained high reload. */
                            if(changed&1u)p->mux_block[ch]=(uint8_t)(pending_high[ch]+4u);
                            /* Preserve the sample two clocks before the
                             * high output, rather than sampling again later. */
                            if(ch==3u){
                                /* A one-clock-old enable has not reached
                                 * this retained sampling gate yet. */
                                if(pending_high[ch]>2u&&
                                   (p->filter_enabled_history[1]&3u)==3u&&filter_enabled(value,1))
                                    p->slow_filter_capture[3]=(uint8_t)(pending_high[ch]-2u);
                                p->filter_unjoin_early=true;
                            }
                            unsigned d=slow_edge_distance(p,value);
                            if((changed&1u)&&p->mux_active){
                                d=0;for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){d=j+1u;break;}
                            }
                            if(d>0u&&d<=pending_high[ch]+3u)p->borrow_skip_slow[ch]=true;
                        }
                    }
                    if (skip_high[ch]) p->borrow_skip_slow[ch]=true;
                }
            }
            if((old&0x28u)==0x28u&&(value&0x28u)==0x20u&&
               !p->experimental_slow_irq&&p->unjoin_delayed_high[3]){
                unsigned delay=p->unjoin_delayed_high[3];
                /* Capture on the old fast path, then latch one clock
                 * before its waveform. A four-clock borrow just started. */
                unsigned history=delay>=4u?1u:3u;
                if(delay>2u&&(p->filter_enabled_history[1]&history)==history)
                    p->slow_filter_capture[3]=(uint8_t)(delay-2u);
                p->filter_unjoin_early=true;
            }
            for(unsigned low=0;low<4u;low+=2u)if(compound_low_borrow[low/2u]){
                p->fast_borrow[low]=(uint8_t)compound_low_borrow[low/2u];
                p->fast_borrow_real[low]=true;
                p->fast_borrow_capture[low]=p->previous_audf[low];
                unsigned origin=compound_high_count[low/2u];
                bool carry=compound_high_carry[low/2u];
                p->counter[low+1u]=carry?origin-2u:origin;
                if(carry){
                    /* The linked low byte already wrapped at the carry;
                     * splitting cannot reload it from the independent AUDF. */
                    p->fast_borrow_capture[low]=255u;
                    p->unjoin_wrap_low[low]=false;
                    p->borrow_skip_slow[low+1u]=true;
                    if(origin==2u){
                        p->counter[low+1u]=(unsigned)p->audf[low+1u]+1u;
                        p->unjoin_delayed_high[low+1u]=4u;
                        p->unjoin_capture_high[low+1u]=true;
                        if(low==2u){
                            if(filter_enabled(old,1)&&(p->filter_enabled_history[1]&1u))
                                p->slow_filter_capture[3]=2u;
                            p->filter_unjoin_early=true;
                        }
                    }
                }
            }
            for(unsigned low=0;low<4u;low+=2u)if(compound_raw_low[low/2u]){
                /* Four pipeline clocks remain on the fast low byte.
                 * A queued old pulse already decreased the low count
                 * and must not reach the newly independent high byte. */
                unsigned d=slow_edge_distance(p,old);
                bool pending=d>0u&&d<=4u;
                p->counter[low]=compound_raw_low[low/2u]+(pending?3u:4u);
                p->counter[low+1u]=compound_raw_high[low/2u];
                if(pending)p->borrow_skip_slow[low+1u]=true;
            }
            for(unsigned low=0;low<4u;low+=2u)if(compound_reload_low[low/2u]){
                /* A split while the high reload is in flight leaves the
                 * low byte wrapped; it cannot load the former pair's AUDF. */
                p->counter[low]=260u;
                p->unjoin_wrap_low[low]=false;
            }
            for(unsigned low=0;low<4u;low+=2u)if(compound_terminal_high[low/2u]){
                /* Preserve the already committed deadline while changing
                 * the future period. Its AUDF capture has already retired. */
                p->unjoin_delayed_high[low+1u]=1u;
                p->unjoin_capture_high[low+1u]=false;
                p->slow_high_delay[low+1u]=0;
                p->slow_pair_event[low+1u]=0;
                if(low==2u)p->filter_unjoin_early=true;
            }
            /* The marker also remembers completed/canceled captures, so
             * the old waveform cannot invent a second filter pulse. */
            if(retained_low_filter&&!p->slow_filter_capture[2]){
                unsigned history=retained_low_filter>=4u?1u:3u;
                unsigned delay=retained_low_filter>2u&&
                    (p->filter_enabled_history[0]&history)==history ? retained_low_filter-2u : 0u;
                p->slow_filter_capture[2]=(uint8_t)(LOW_FILTER_RETAINED+delay);
                if((retain_joining||retain_clock)&&retained_low_filter==2u&&filter_enabled(old,0)&&
                   filter_enabled(value,0)&&(p->filter_enabled_history[0]&3u)==3u){
                    /* Its sample is due on the next clock, before the next
                     * waveform transition. Joining cannot erase that pulse. */
                    p->filter_sample[0]=p->output[0];p->filter_delay[0]=1u;
                }
            }
        }
        return true;
    }
    if (reg == 9) {
        /* An old borrow already in flight wins a coincident waveform reset. */
        for (unsigned low=0;low<4;low+=2)
            if (p->join_origin_high[low/2u]) p->deferred_preserve_reset[low]=true;
        p->same_clock_join=0;
        /* A timer reset replaces the counter state that owed this edge. */
        if (!(p->skctl&3u)) p->mux_init_credit=false;
        if (p->experimental_stimer) {
            /* A retained future high carry is not yet a committed borrow.
             * STIMER suppresses it; the final four output clocks survive. */
            for(unsigned ch=1;ch<4;ch+=2)if(p->slow_high_delay[ch]>4u){
                p->slow_high_delay[ch]=0;p->slow_pair_event[ch]=0;
            }
            /* A write on the following cycle hits the same reset strobe. */
            if (p->stimer_delay!=3u) {
                if (p->stimer_delay && !p->experimental_slow_irq) {
                    unsigned distance=slow_edge_distance(p,p->audctl);
                    /* A slow edge whose pipeline overlaps the earlier
                     * reset is masked when a later STIMER extends it. */
                    if (distance>p->stimer_delay && distance<=4u)
                        for (unsigned ch=0;ch<4;++ch)
                            if (!fast_timer(p->audctl,ch)) p->borrow_skip_slow[ch]=true;
                }
                /* A retrigger extends the counter reset, but cannot erase
                 * the earlier strobe's write+4 IRQ cancellation edge.
                 * Repeated writes on this same clock coalesce. */
                p->stimer_irq_reset|=8u;
                p->stimer_fresh=!p->stimer_delay||p->stimer_fresh;
                p->stimer_delay=4;
                p->stimer_high_from_linked[0]=p->stimer_high_from_linked[1]=false;
                p->stimer_pair_mode_change[0]=p->stimer_pair_mode_change[1]=false;
            }
        } else
            restart_timers(p);
        return true;
    }
    if (reg == 10) {
        /* SKREST: no keyboard/serial errors exist in headless playback. */
        return true;
    }
    if (reg == 11) {
        /* POTGO: all disconnected inputs run to the timeout. */
        if (p->skctl & 3u)
            p->pot_count = 0;
        return true;
    }
    if (reg == 12)
        return true; /* unused write */
    if (reg == 13) {
        /* SEROUT holding register. Headless sink with no SIO device.
         * Serial transfer timing and serial IRQs are not modeled;
         * SKCTL serial/two-tone modes remain explicitly unsupported. */
        p->serout = value;
        return true;
    }
    if (reg == 14) {
        /* Only the three timer sources are implemented. */
        if (value & 0xf8)
            return false;
        /* IRQST acknowledgement is immediate, unlike the physical pad.
         * Multiple writes without a clock cannot shorten this hold. */
        p->irq_hold=atari8_pokey_irq(p);
        p->irq_enable = value;
        /* Disabling a source acknowledges its pending interrupt. */
        p->irq_pending &= value;
        return true;
    }
    if (reg == 15) {
        /* Support the force-break two-tone mode with the serial clock
         * disabled. Other serial modes remain unsupported. */
        /* Clock select 010 ($20..$27), without two-tone: the disconnected
         * serial output does not modulate audio. Init and fast-pot bits
         * retain their ordinary meaning. No serial IRQ/device is modeled. */
        /* Asynchronous receive with the serial input held idle high.
         * Timer4 and the receive sampling stages decide when timers 3/4
         * enter/leave hold; the register write alone is not a reset.
         * Only mode 001 is supported; no external byte source or serial IRQ. */
        if ((value & 0x78u) != 0 && (value & 0xf8u) != 0x88u &&
            (value & 0x78u) != 0x10u && (value & 0xf8u) != 0x20u)
            return false;
        if(!p->source_clock_active&&!p->experimental_slow_irq&&(p->skctl&3u)&&!(value&3u))
            source_clock_seed(p);
        p->same_clock_join=0;
        bool was_initializing=!(p->skctl&3u);
        if (!was_initializing && !(value&3u) && !p->experimental_slow_irq) {
            /* Slow pulses due within two raw clocks, as well as pulses
             * already in the output pipeline, can finish under Init. */
            unsigned distance=slow_edge_distance(p,p->audctl);
            p->init_pending_pulse=(uint8_t)(distance>0u && distance<=6u ? distance : 0u);
            /* Preserve in-flight edges when Init freezes the divider phases.
             * Same-clock selector/Init interactions are still approximate. */
            if (p->mux_active) {
                if (p->mux_active==5u && distance!=6u) {
                    p->mux_init_credit=(p->mux_pipeline&16u)!=0;
                    p->mux_pipeline&=15u;
                }
                if (distance==6u) p->mux_pipeline|=32u;
                p->init_pending_pulse=0;
                p->mux_held=true;
                p->mux_active=6u;
            }
        }
        if (!was_initializing && !(value&3u)) p->init_entry_phase114=p->phase114;
        p->skctl = value;
        if(p->source_clock_active)p->init_pending_pulse=0;
        if (!was_initializing && !(value&3u)) p->init_hold_clocks=0;
        if (was_initializing && (value&3u) && p->init_hold_clocks>=5u && p->mux_init_credit)
            for (unsigned ch=0;ch<4u;++ch)
                if (!fast_timer(p->audctl,ch) && !linked(p->audctl,ch) && p->counter[ch]>1u)
                    --p->counter[ch];
        if (was_initializing && (value&3u)) p->mux_init_credit=false;
        if (was_initializing && (value&3u) && !p->experimental_slow_irq && !p->source_clock_active) {
            /* The 64 kHz chain settles after five Init clocks; the 15 kHz
             * chain needs seven. Include waveform propagation in each phase. */
            if (p->init_hold_clocks>=5u) p->phase28=3u;
            if (p->init_hold_clocks>=7u) p->phase114=30u;
            else if (p->init_hold_clocks>=5u)
                p->phase114=(uint8_t)(110u-short_init_15_delay(p->init_entry_phase114,p->init_hold_clocks));
        }
        if (!(value & 3u) && !p->source_clock_active) {
            memset(p->slow_reload_delay,0,sizeof(p->slow_reload_delay));
            memset(p->borrow_skip_slow,0,sizeof(p->borrow_skip_slow));
        }
        if (!(value & 3u) && !p->source_clock_active) {
            /* Approximate initial prescaler phase; first pulses after
             * release at 19 and 78 cycles, excluding timer pipelines. */
            p->phase28 = 9;
            p->phase114 = 36;
        }
        if(was_initializing&&(value&3u)&&p->source_clock_active){
            unsigned a=source_clock_distance(p,0u,350u),b=source_clock_distance(p,1u,350u);
            if(a)p->phase28=(28u-a%28u)%28u;
            if(b)p->phase114=(114u-b%114u)%114u;
        }
        return true;
    }
    return false;
}

bool atari8_pokey_read(const Atari8Pokey *p, uint8_t reg, uint8_t *value)
{
    if (!value)
        return false;
    if (reg < 8) {
        *value = p->pot_count;
        return true;
    }
    if (reg == 8) {
        *value = p->pot_count < 228 ? 0xff : 0;
        return true;
    }
    if (reg == 9 || reg == 11 || reg == 12 || reg == 13 || reg == 15) {
        /* Headless keyboard/serial idle and unused register reads.
         * Indexed NMOS stores may perform dummy reads here. */
        *value = 0xff;
        return true;
    }
    if (reg == 10) {
        /* RANDOM reads the same eight bits in both modes. */
        *value = (uint8_t)~(p->poly_shared>>8);
        return true;
    }
    if (reg == 14) {
        /* IRQST is active low; reading does not acknowledge. */
        *value = (uint8_t)~p->irq_pending;
        return true;
    }
    return false;
}

bool atari8_pokey_irq(const Atari8Pokey *p)
{
    return p->irq_pending != 0 || p->irq_hold;
}

/* Every clock through the complete model, without the quiet shortcut. */
void atari8_pokey_step_full(Atari8Pokey *p, uint32_t cycles)
{
    while (cycles--) {
        p->receive_timer4_pulse=false;
        /* The serial selector takes Timer4's pulse, not the separate audio
         * tail. STIMER can cancel that pulse while the audio still retires. */
        bool receive_stimer_suppressed=p->experimental_stimer&&
            (p->stimer_delay==1u||(p->stimer_irq_reset&1u));
        p->irq_hold=false;
        p->clock_undo_valid=false;
        if (p->filter_unjoin_arm) {
            /* An immediate re-enable keeps the committed sample; a full
             * clock with the filter disabled cancels that sample. */
            if (filter_enabled(p->audctl,1)) p->slow_filter_capture[3]=2u;
            p->filter_unjoin_arm=false;
        }
        /* A retained high carry enters its raw borrow on this clock.
         * Sample two clocks later, then latch one before the waveform. */
        if(p->slow_pair_event[3] && p->slow_high_delay[3]==5u && filter_enabled(p->audctl,1))
            p->slow_filter_capture[3]=3u;
        p->same_clock_join=0;
        /* An early latch sample belongs only to the next timer event. */
        uint8_t filter_early=p->filter_early;
        p->filter_early=0;
        /* Track filter-clock routing stability. STIMER and changes to
         * source channels do not invalidate a committed filter pulse. */
        for (unsigned low=0;low<2u;++low)
            p->filter_timing_history[low]=(p->filter_timing_history[low]<<1) |
                direct_filter_timing(p,low);
        /* A disabled filter forces its latch high on the next clock.
         * Otherwise approximate filter propagation by two full cycles. */
        for (unsigned ch = 0; ch < 2; ++ch) {
            if (!filter_enabled(p->audctl,ch)) {
                p->filter_latch[ch]=1;
                p->filter_delay[ch]=0;
                /* Disabling cancels a sample still in the borrow pipeline,
                 * even if the filter is re-enabled before its deadline. */
                if(ch==1u)p->slow_filter_capture[3]=0;
                else if(p->slow_filter_capture[2])p->slow_filter_capture[2]=LOW_FILTER_RETAINED;
            } else if (p->filter_delay[ch] && --p->filter_delay[ch] == 0)
                p->filter_latch[ch] = p->filter_sample[ch];
        }
        /* Capture both bytes on the penultimate clock of a committed slow
         * pair reload after switching that pair to the fast clock. */
        for (unsigned ch=1;ch<4;ch+=2) if (p->slow_fast_capture[ch] && p->unjoin_delayed_high[ch]==2u) {
            p->counter[ch-1u]=(uint32_t)p->audf[ch-1u]+4u+2u;
            p->counter[ch]=((uint32_t)p->audf[ch]<<8)+p->audf[ch-1u]+7u+2u;
            p->slow_fast_capture[ch]=false;
        }
        /* This event captures the high AUDF on its penultimate clock. */
        for (unsigned ch=1;ch<4;ch+=2) {
            if (p->unjoin_capture_high[ch] && p->unjoin_delayed_high[ch]==2u) {
                p->counter[ch]=(uint32_t)p->audf[ch]+1u;
                p->unjoin_capture_high[ch]=false;
            }
        }
        /* A committed slow pair reload samples both AUDF bytes on the
         * penultimate clock, not when the low timer first wraps. */
        for (unsigned ch=1;ch<4;ch+=2) {
            if (p->slow_pair_event[ch] && p->slow_high_delay[ch]==2u &&
                !p->stimer_delay && linked(p->audctl,ch) && !fast_timer(p->audctl,ch)) {
                p->counter[ch-1u]=(uint32_t)p->audf[ch-1u]+1u;
                p->counter[ch]=((uint32_t)p->audf[ch]<<8)+p->audf[ch-1u]+1u;
                /* Do not apply a source pulse already in flight to the
                 * newly captured count. Capture runs before this tick, so
                 * five positions include the reload's coincident pulse. */
                unsigned distance=slow_edge_distance(p,p->audctl);
                if(p->mux_active){
                    distance=0;
                    for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
                }
                if(distance>0u&&distance<=5u)
                    p->borrow_skip_slow[ch-1u]=p->borrow_skip_slow[ch]=true;
            }
            if (p->slow_pair_event[ch]) --p->slow_pair_event[ch];
        }
        for (unsigned ch=0;ch<4u;++ch) if (p->mux_block[ch]) --p->mux_block[ch];
        bool initializing = !(p->skctl & 3u);
        if (initializing && p->init_hold_clocks<7u) ++p->init_hold_clocks;
        /* Once Init has settled, a just-selected old edge can have advanced
         * an independent slow counter without producing a borrow. Short Init
         * timing is still approximate, so leave that path unchanged. */
        if (initializing && p->init_hold_clocks==7u && p->mux_init_credit) {
            for (unsigned ch=0;ch<4u;++ch)
                if (!fast_timer(p->audctl,ch) && !linked(p->audctl,ch) && p->counter[ch]>1u)
                    --p->counter[ch];
            p->mux_init_credit=false;
        }
        /* At deterministic reset the long chain retains its held state for
         * the first running clock. The short polynomial chains already use
         * their running phase; preserve only the long chain's state. */
        uint32_t previous_shared=p->poly_shared;
        clock_noise(p, initializing);
        if (p->initial_poly_delay && !initializing) p->poly_shared=previous_shared;
        p->initial_poly_delay=false;
        bool tick28=false,tick114=false;
        if(p->source_clock_active&&!p->experimental_slow_irq){
            uint32_t next=atari8_pokey_source_clock_step(p->source_clock_state,initializing);
            p->source_clock_state=(uint16_t)(next&16383u);
            for(unsigned i=0;i<2u;++i)
                p->source_clock_queue[i]=(uint8_t)(((p->source_clock_queue[i]<<1)|((next>>(16u+i))&1u))&31u);
            tick28=(p->source_clock_queue[0]&16u)!=0;
            tick114=(p->source_clock_queue[1]&16u)!=0;
            if(!initializing){if(++p->phase28==28u)p->phase28=0;if(++p->phase114==114u)p->phase114=0;}
            if(tick28)p->phase28=0;
            if(tick114)p->phase114=0;
        }else{
            tick28 = !initializing && ++p->phase28 == 28;
            tick114 = !initializing && ++p->phase114 == 114;
            if(tick28)p->phase28=0;
            if(tick114)p->phase114=0;
        }
        if (!initializing && p->pot_count < 228 &&
            ((p->skctl & 4u) || tick114))
            ++p->pot_count;
        bool slow_tick = (p->audctl & 1) ? tick114 : tick28;
        /* Model the five clocks between selecting a divider pulse and the
         * effective timer edge. New writes do not discard queued pulses. */
        bool mux_processing=p->mux_active && !p->experimental_slow_irq;
        if (mux_processing) {
            slow_tick=(p->mux_pipeline&1u)!=0;
            p->mux_pipeline>>=1;
            if (!initializing) {
                unsigned d=slow_edge_distance(p,p->audctl);
                if (d==5u) p->mux_pipeline|=16u;
            }
            if (!--p->mux_active) p->mux_held=false;
        }
        if (p->init_pending_pulse && !--p->init_pending_pulse) slow_tick=true;
        if (p->experimental_slow_irq) {
            /* Separate effective slow counter tick from the polynomial
             * clock and its IRQ observation. Calibrated to bridge
             * measurements; not an assertion of internal silicon phase. */
            slow_tick = !initializing &&
                ((p->audctl & 1) ? p->phase114==3u : p->phase28==3u);
            static const uint8_t masks[4]={1,2,0,4};
            for (unsigned ch=0;ch<4;++ch) {
                if (p->slow_reload_delay[ch] && --p->slow_reload_delay[ch]==0)
                    p->counter[ch]=reload(p,ch);
                if (p->slow_irq_delay[ch] && --p->slow_irq_delay[ch]==0)
                    p->irq_pending |= p->irq_enable & masks[ch];
            }
        }
        /* STIMER sets the waveform latch at T+2. Do this before timer
         * events on the same clock, so an already pending event survives. */
        uint8_t pre_stimer_output[2]={p->output[0],p->output[1]};
        if (p->stimer_delay==3u)
            for (unsigned ch=0;ch<4;++ch) p->output[ch]=1;
        /* The low reload retires one clock before its waveform. Routing at
         * this clock decides whether the high byte sees the retained carry. */
        for (unsigned low=0;low<4;low+=2) {
            if (!p->join_origin_high[low/2u] || p->deferred_join_event[low]!=2u) continue;
            if (linked(p->audctl,low)) --p->join_origin_high[low/2u];
            else {
                p->counter[low]=(uint32_t)p->audf[low]+(fast_timer(p->audctl,low)?6u:1u);
                if (!fast_timer(p->audctl,low)) {
                    p->borrow_skip_slow[low]=true;
                    /* Mask both the old queued waveform edge and a new
                     * divider edge whose raw pulse overlapped the reload. */
                    p->mux_block[low]=5u;
                }
            }
        }
        /* A low borrow can remain in flight when the high reload wins. */
        bool deferred[4]={false,false,false,false};
        for (unsigned i=0;i<4;i+=2)
            if (p->deferred_join_event[i] && !--p->deferred_join_event[i]) deferred[i]=true;
        bool timer2_pulse = false;
        /* Filter sampling precedes simultaneous waveform transitions. */
        uint8_t before_output[2]={p->output[0],p->output[1]};
        /* This filter pulse was committed before the slow-to-fast join.
         * Sample before this clock's timer transitions, even though routing
         * has already changed to the joined mode. */
        if (p->filter_fast_join_pending) {
            if (filter_enabled(p->audctl,1)) {
                p->filter_latch[1]=before_output[1];
                p->filter_delay[1]=0;
            }
            p->filter_fast_join_pending=false;
        }
        for (unsigned ch = 0; ch < 4; ++ch) {
            if (ch >= 2 && receive_held(p)) {
                p->counter[ch] = reload(p, ch);
                continue; /* no asynchronous start bit on idle SIO */
            }
            bool completed_fast_borrow=false;
            if (p->fast_borrow[ch]) {
                if (--p->fast_borrow[ch]) {
                    p->fast_borrow_capture[ch]=p->audf[ch];
                    continue;
                }
                /* The reload samples AUDF one clock before the output
                 * event, even if AUDCTL changed during the borrow. */
                p->counter[ch]=(uint32_t)p->fast_borrow_capture[ch]+
                    (fast_timer(p->audctl,ch) ? 4u : 1u);
                if (!fast_timer(p->audctl,ch)) {
                    unsigned period=(p->audctl&1u) ? 114u : 28u;
                    unsigned phase=(p->audctl&1u) ? p->phase114 : p->phase28;
                    unsigned tick=p->experimental_slow_irq ? 3u : 0u;
                    unsigned distance=p->source_clock_active&&!p->experimental_slow_irq?
                        slow_edge_distance(p,p->audctl):(tick+period-phase)%period;
                    /* Reload also masks an old-divider pulse still in
                     * the mux queue after a simultaneous divider change. */
                    bool new_edge=distance>0u&&distance<=3u&&
                        (!mux_processing||distance>p->mux_active);
                    p->borrow_skip_slow[ch]=new_edge ||
                        (mux_processing && (p->mux_pipeline&7u));
                    /* Only actual mux deliveries consume a skip credit.
                     * Mask every queued pulse overlapping this reload,
                     * without retaining a credit for an omitted new edge. */
                    if(mux_processing&&!linked(p->audctl,ch)&&p->mux_block[ch]<4u)
                        p->mux_block[ch]=4u;
                }
                /* A canceled event still reloads, but cannot toggle the latch. */
                if (!p->fast_borrow_real[ch]) continue;
                completed_fast_borrow=true;
            } else {
                if (!fast_timer(p->audctl, ch)) {
                    if (!slow_tick) continue;
                    if (p->borrow_skip_slow[ch]) {
                        p->borrow_skip_slow[ch]=false;
                        if (mux_processing && (p->mux_pipeline&1u) && !linked(p->audctl,ch) &&
                            p->mux_block[ch]<4u)
                            p->mux_block[ch]=4u;
                        continue;
                    }
                    if (p->mux_block[ch] && !linked(p->audctl,ch)) continue;
                }
                if (p->experimental_stimer && fast_timer(p->audctl,ch) &&
                    p->counter[ch]==5u && !p->stimer_delay)
                    p->stimer_fast_pending[ch]=true;
                /* The fast timer captures AUDF one clock before its modeled
                 * output event; a linked high timer captures both bytes. */
                if (fast_timer(p->audctl,ch) &&
                    (!linked(p->audctl,ch) || (ch&1u)) &&
                    p->counter[ch]==2u) {
                    p->fast_reload_capture[ch]=p->audf[linked(p->audctl,ch) ? ch-1u : ch];
                    p->fast_reload_high[ch]=p->audf[ch];
                    p->fast_reload_valid[ch]=true;
                }
                if (--p->counter[ch] != 0) continue;
                if (!fast_timer(p->audctl,ch) && !linked(p->audctl,ch) && !p->experimental_slow_irq)
                    p->mux_block[ch]=4u;
                if (low_linked(p->audctl, ch) || p->unjoin_last_low[ch] || p->unjoin_wrap_low[ch]) {
                    p->unjoin_wrap_low[ch]=false;
                    if (p->unjoin_last_low[ch]) {
                        if (p->counter[ch+1]>1u) --p->counter[ch+1];
                        else p->counter[ch+1]=(uint32_t)p->audf[ch+1]+1u;
                        p->unjoin_last_low[ch]=false;
                    }
                    /* No individual reload: the low byte wraps until the
                     * high timer expires and reloads the whole pair. */
                    if (p->join_last_low[ch]) {
                        p->counter[ch]=(uint32_t)p->join_last_freq[ch]+(fast_timer(p->audctl,ch)?4u:1u);
                        p->join_last_low[ch]=false;
                    } else p->counter[ch] = 256u+(fast_timer(p->audctl,ch)?p->join_wrap_correction[ch/2u]:0u);
                    p->join_wrap_correction[ch/2u]=0;
                } else {
                    p->counter[ch] = fast_timer(p->audctl,ch) &&
                        p->fast_reload_valid[ch] ?
                        (linked(p->audctl,ch) ?
                         ((uint32_t)p->fast_reload_high[ch]<<8) +
                         p->fast_reload_capture[ch]+7u :
                         (uint32_t)p->fast_reload_capture[ch]+4u) : reload(p,ch);
                    /* The pre-join borrow sampled AUDF on the prior clock. */
                    if(p->slow_join_high_pending[ch])
                        p->counter[ch]=((uint32_t)p->previous_audf[ch]<<8)+
                            p->previous_audf[ch-1u]+1u;
                    bool captured=p->fast_reload_valid[ch];
                    p->fast_reload_valid[ch]=false;
                    /* The normal slow path samples the prior clock; the
                     * experimental IRQ path keeps its separate T+2 model. */
                    if (!fast_timer(p->audctl,ch) && !linked(p->audctl,ch) &&
                        (p->skctl & 0x88u)!=0x88u) {
                        if (p->experimental_slow_irq)
                            p->slow_reload_delay[ch]=2;
                        else
                            p->counter[ch]=(uint32_t)p->previous_audf[ch]+1u;
                    }
                    if ((ch & 1u) && linked(p->audctl, ch)) {
                        if (!completed_fast_borrow && slow_tick && !fast_timer(p->audctl,ch) && !p->experimental_slow_irq &&
                            !p->stimer_delay && p->counter[ch-1u]==256u)
                            if(!p->slow_join_high_pending[ch])p->slow_pair_event[ch]=2u;
                        /* Only the final two modeled borrow clocks survive
                         * this pair reload during STIMER. */
                        if (p->join_pending_borrow[ch] && p->stimer_delay && p->stimer_delay!=4u &&
                            p->stimer_fast_pending[ch-1] && p->counter[ch-1] &&
                            p->counter[ch-1]<=2u && !p->join_preserve_low[ch])
                            p->deferred_join_event[ch-1]=(uint8_t)p->counter[ch-1];
                        if (p->join_preserve_low[ch]) {
                            /* Joining on the last clock preserves the low
                             * countdown and captures the prior high AUDF. */
                            p->counter[ch]=((uint32_t)p->previous_audf[ch]<<8)+
                                p->counter[ch-1]+3u;
                            p->join_preserve_low[ch]=false;
                        } else if(p->slow_join_high_pending[ch]) {
                            /* A join on the last clock is too late to
                             * reload the independent low byte. */
                            if(p->slow_join_origin_start[ch/2u]==1u && p->counter[ch-1u]!=256u)
                                p->counter[ch]=((uint32_t)p->previous_audf[ch]<<8)+p->counter[ch-1u];
                            else p->counter[ch-1u]=(unsigned)p->previous_audf[ch-1u]+1u;
                        } else {
                            p->counter[ch - 1] = fast_timer(p->audctl,ch) && captured ?
                                (uint32_t)p->fast_reload_capture[ch]+4u : reload(p, ch - 1);
                        }
                        /* A minimum-period low timer has already entered
                         * its event pipeline as the pair reloads. */
                        p->stimer_fast_pending[ch-1]=
                            (p->join_pending_borrow[ch] && p->stimer_delay &&
                             (p->stimer_fast_pending[ch-1] ||
                              (p->join_late_low[ch] && p->stimer_delay==3u))) ||
                            (!p->stimer_delay && fast_timer(p->audctl,ch) && p->counter[ch-1]<=4u);
                        if (p->join_late_low[ch] && p->stimer_delay==3u)
                            p->deferred_join_event[ch-1]=2u;
                        p->join_late_low[ch]=false;
                        p->join_pending_borrow[ch]=false;
                    }
                }
            }
            if (p->experimental_stimer && p->stimer_delay && fast_timer(p->audctl,ch) &&
                !p->stimer_fast_pending[ch] && !completed_fast_borrow)
                continue;
            p->stimer_fast_pending[ch]=!p->stimer_delay && fast_timer(p->audctl,ch) &&
                p->counter[ch]<=4u;
            /* Timer 1, 2 and 4 map to bits 0, 1 and 2.
             * This milestone latches on the modeled timer event;
             * actual IRQ propagation and STIMER latency are pending. */
            if ((ch&1u) && linked(p->audctl,ch) && !fast_timer(p->audctl,ch) &&
                !p->experimental_slow_irq && !completed_fast_borrow && !p->slow_join_high_pending[ch]) {
                /* The linked high borrow reaches the waveform and IRQ
                 * three clocks after the low timer event. */
                /* Its raw high borrow starts one clock before the low
                 * waveform edge. Only the first clock of a fresh STIMER
                 * can carry a borrow committed before the reset. A later
                 * low waveform survives, but cannot start a new high one. */
                if(p->experimental_stimer&&p->stimer_delay&&
                    !(p->stimer_delay==4u&&p->stimer_fresh))continue;
                p->slow_high_delay[ch]=4u;
                if (ch==3u && filter_enabled(p->audctl,1) && (p->filter_enabled_history[1]&1u))
                    p->slow_filter_capture[ch]=2u;
                continue;
            }
            p->slow_join_high_pending[ch]=false;
            static const uint8_t timer_irq[4] = {1, 2, 0, 4};
            if (p->experimental_slow_irq && !completed_fast_borrow && !fast_timer(p->audctl,ch)) {
                if (timer_irq[ch])
                    p->slow_irq_delay[ch]=(uint8_t)(((ch&1u) &&
                        linked(p->audctl,ch))?6u:3u);
            } else if (!(p->experimental_stimer && (p->stimer_delay==1u||(p->stimer_irq_reset&1u))))
                /* Each accepted reset wins its write+4 IRQ edge, even
                 * if a later strobe extends the counter reset. A committed
                 * waveform still survives. Acid800 AUDF1=8: +12 cancels,
                 * +13 survives. */
                p->irq_pending |= p->irq_enable & timer_irq[ch];
            if (ch == 1) timer2_pulse = true;
            clock_waveform(p, ch);
            if (ch >= 2 && !(ch==2u&&p->slow_filter_capture[2]) &&
                !(linked(p->audctl,ch) && fast_timer(p->audctl,ch) &&
                             !p->experimental_slow_irq) &&
                !(filter_early & (1u<<(ch-2u))) && filter_enabled(p->audctl,ch-2u) &&
                (p->filter_enabled_history[ch-2u]&15u)==15u) {
                p->filter_sample[ch - 2] = before_output[ch - 2];
                p->filter_delay[ch - 2] = 2;
            }
            if(ch==2u&&!deferred[2]&&!p->deferred_join_event[2])p->slow_filter_capture[2]=0;
        }
        for (unsigned ch=1;ch<4;ch+=2) {
            if (!p->slow_high_delay[ch] || --p->slow_high_delay[ch]) continue;
            /* Every accepted STIMER wins its write+4 IRQ edge, including
             * a strobe superseded by a retrigger. The committed wave remains. */
            if(!(p->experimental_stimer&&(p->stimer_delay==1u||(p->stimer_irq_reset&1u))))
                p->irq_pending |= p->irq_enable & (ch==1u ? 2u : 4u);
            if (ch==1u) timer2_pulse=true;
            clock_waveform(p,ch);
        }
        if(p->slow_filter_capture[2]>LOW_FILTER_RETAINED&&
           --p->slow_filter_capture[2]==LOW_FILTER_RETAINED&&filter_enabled(p->audctl,0)){
            p->filter_sample[0]=p->output[0];p->filter_delay[0]=1u;
        }
        if (p->slow_filter_capture[3] && !--p->slow_filter_capture[3] && filter_enabled(p->audctl,1)) {
            /* The filter samples channel 2 before the high waveform event. */
            p->filter_sample[1]=p->output[1]; p->filter_delay[1]=1u;
        }
        for (unsigned ch=0;ch<4;ch+=2) if (deferred[ch]) {
            if (ch==0 && !(p->experimental_stimer&&(p->stimer_delay==1u||(p->stimer_irq_reset&1u))))
                p->irq_pending |= p->irq_enable & 1u;
            /* STIMER wins when its latch reset coincides with this event. */
            if (p->stimer_delay!=3u || p->deferred_preserve_reset[ch]) clock_waveform(p,ch);
            p->deferred_preserve_reset[ch]=false;
            if (ch==2 && !p->slow_filter_capture[2] && !p->join_origin_high[1] && !(linked(p->audctl,ch) && fast_timer(p->audctl,ch) &&
                          !p->experimental_slow_irq) &&
                !(filter_early&1u) && filter_enabled(p->audctl,0)) {
                p->filter_sample[0]=before_output[0]; p->filter_delay[0]=2;
            }
        }
        if(deferred[2]||(!p->deferred_join_event[2]&&
           !(p->slow_filter_capture[2]&&((fast_timer(p->audctl,2)&&p->counter[2]>=1u&&p->counter[2]<=4u)||
             (p->fast_borrow[2]&&p->fast_borrow_real[2])))))
            p->slow_filter_capture[2]=0;
        for (unsigned low=0;low<4;low+=2)
            if (deferred[low]) p->join_origin_high[low/2u]=0;
        for (unsigned ch=1;ch<4;ch+=2) {
            if (!p->unjoin_delayed_high[ch] || --p->unjoin_delayed_high[ch]) continue;
            /* STIMER cancels IRQ on its strobe edge, including a retained
             * high borrow. Its waveform event still completes. */
            if(!(p->experimental_stimer&&(p->stimer_delay==1u||(p->stimer_irq_reset&1u))))
                p->irq_pending |= p->irq_enable & (ch==1u ? 2u : 4u);
            if (ch==1u) timer2_pulse=true;
            clock_waveform(p,ch);
            /* A high waveform retained by a clock switch survives STIMER,
             * but the reset masks its new filter-clock borrow. A routing
             * change during reset retains its separately committed sample. */
            if (ch==3u && !p->filter_unjoin_early &&
                (!p->stimer_delay || p->stimer_pair_mode_change[1]) &&
                !(filter_early&2u) && filter_enabled(p->audctl,1)) {
                p->filter_sample[1]=before_output[1];
                p->filter_delay[1]=2;
            }
            if (ch==3u) p->filter_unjoin_early=false;
        }
        if (p->join_origin_high[1] && p->deferred_join_event[2]==2u &&
            filter_enabled(p->audctl,0) && (p->filter_enabled_history[0]&3u)==3u) {
            p->filter_sample[0]=p->output[0]; p->filter_delay[0]=1u;
        }
        /* Fast linked channel 3 samples filter 1 before its raw output,
         * just as channel 4 does below. A borrow already committed before
         * STIMER retains its filter deadline through the reset window. */
        if (!p->slow_filter_capture[2] && linked(p->audctl,2) && fast_timer(p->audctl,2) && !p->experimental_slow_irq &&
            (!p->stimer_delay || p->stimer_fast_pending[2]) &&
            (p->counter[2]==2u || p->deferred_join_event[2]==2u) && filter_enabled(p->audctl,0) &&
            (p->filter_enabled_history[0]&3u)==3u) {
            p->filter_sample[0]=p->output[0]; p->filter_delay[0]=1u;
        }
        /* A fast linked channel 4 clocks filter 2 before its waveform
         * event. The source is sampled after the current timer events. */
        if (linked(p->audctl,3) && fast_timer(p->audctl,3) && !p->experimental_slow_irq &&
            (!p->stimer_delay || p->stimer_fast_pending[3]) && p->counter[3]==2u &&
            filter_enabled(p->audctl,1) &&
            (p->filter_enabled_history[1]&3u)==3u) {
            p->filter_sample[1]=p->output[1]; p->filter_delay[1]=1u;
        }
        /* Force-break selects the zero tone: timer 2 resynchronizes
         * timer 1 without an extra waveform or IRQ event. Reload timer
         * 1 after both timers have been evaluated for this cycle.
         * This is a steady-state approximation, not the silicon's
         * reset propagation pipeline. */
        if (timer2_pulse && (p->skctl & 0x88u) == 0x88u) {
            p->counter[0] = reload(p, 0);
            p->fast_borrow[0] = 0;
            p->stimer_fast_pending[0] = false;
            p->borrow_skip_slow[0] = false;
        }
        for (unsigned ch=0;ch<2u;++ch)
            p->filter_enabled_history[ch]=(uint8_t)((p->filter_enabled_history[ch]<<1) |
                                                     filter_enabled(p->audctl,ch));
        /* A committed slow filter edge can sample from the first STIMER
         * clock through the waveform reset; the final reload masks it. */
        if (p->stimer_delay!=1u && !receive_held(p)) {
            for (unsigned ch=0;ch<2u;++ch) {
                if (!direct_filter_timing(p,ch)) continue;
                unsigned high=ch+2u;
                /* An independent clock retains its committed sample through
                 * STIMER, regardless of the source clock or pairing. */
                bool committed=p->fast_borrow[high]==1u && p->fast_borrow_real[high];
                bool next=committed || (!p->fast_borrow[high] && (fast_timer(p->audctl,high) ?
                    p->counter[high]==1u : ((p->mux_active ? (p->mux_pipeline&1u)!=0u :
                    (p->source_clock_active ? (p->source_clock_queue[p->audctl&1u]&8u)!=0u :
                    ((p->audctl&1u) ? p->phase114==113u : p->phase28==27u))) &&
                    p->counter[high]==1u && !p->borrow_skip_slow[high])));
                /* A disable at any point in the in-flight filter pulse
                 * cancels that pulse, even if it is re-enabled in time. */
                if ((filter_timing_ready(p,ch) || committed) && filter_enabled(p->audctl,ch) &&
                    (p->filter_enabled_history[ch]&15u)==15u && next) {
                    p->filter_latch[ch]=p->stimer_delay==3u ? pre_stimer_output[ch] : before_output[ch];
                    p->filter_delay[ch]=0;
                    p->filter_early|=(uint8_t)(1u<<ch);
                }
            }
        }
        /* Capture only borrows that really entered the audio pipeline.
         * STIMER's reload below may replace counter/pending bookkeeping;
         * that replacement must not invent an old pulse at receive hold. */
        unsigned receive_pending_tail[2]={0,0};
        if(!receive_held(p)&&(p->skctl&16u)) {
            unsigned distance=slow_edge_distance(p,p->audctl);
            if(p->mux_active) {
                distance=0;
                for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
            }
            for(unsigned ch=2;ch<4u;++ch) {
                unsigned remaining=p->fast_borrow[ch];
                if(ch==2u&&p->deferred_join_event[ch])remaining=p->deferred_join_event[ch];
                if(ch==3u&&p->unjoin_delayed_high[ch])remaining=p->unjoin_delayed_high[ch];
                if(ch==3u&&p->slow_high_delay[ch])remaining=p->slow_high_delay[ch];
                if(!remaining) {
                    if(fast_timer(p->audctl,ch)&&p->counter[ch]<=4u&&
                       (!p->stimer_delay||p->stimer_fast_pending[ch]))remaining=p->counter[ch];
                    else if(!fast_timer(p->audctl,ch)&&p->counter[ch]==1u&&distance<=4u)remaining=distance;
                }
                receive_pending_tail[ch-2u]=remaining;
            }
        }
        /* Experimental pipeline for isolated STIMER writes. Existing
         * timers run until the reset; retain the AUDF values at T+3.
         * This still approximates pending borrow/IRQ cancellation,
         * linked reloads, slow-clock edge ordering and two-tone. */
        for(unsigned pair=0;pair<2u;++pair)
            if(p->slow_join_origin_delay[pair])--p->slow_join_origin_delay[pair];
        memcpy(p->previous_audf,p->audf,sizeof(p->previous_audf));
        p->stimer_irq_reset>>=1;
        if (p->stimer_delay) {
            p->stimer_fresh=false;
            --p->stimer_delay;
            if (p->stimer_delay==1) {
                for (unsigned ch=0;ch<4;++ch)
                    p->stimer_reload[ch]=reload(p,ch);
            } else if (!p->stimer_delay) {
                p->stimer_high_from_linked[0]=p->stimer_high_from_linked[1]=false;
                p->stimer_pair_mode_change[0]=p->stimer_pair_mode_change[1]=false;
                for (unsigned ch=0;ch<4;++ch) {
                    p->counter[ch]=p->stimer_reload[ch];
                    p->slow_join_high_pending[ch]=false;
                    p->slow_join_origin_delay[ch/2u]=0;
                    if(!(ch&1u))p->join_wrap_correction[ch/2u]=0;
                    p->stimer_fast_pending[ch]=fast_timer(p->audctl,ch) &&
                        p->counter[ch]<=4u;
                    p->slow_reload_delay[ch]=0;
                    p->fast_borrow[ch]=0;
                    p->join_preserve_low[ch]=false;
                    p->join_last_low[ch]=false;
                    p->unjoin_wrap_low[ch]=false;
                    p->unjoin_capture_high[ch]=false;
                    p->join_late_low[ch]=false;
                    p->join_pending_borrow[ch]=false;
                    unsigned distance=slow_edge_distance(p,p->audctl);
                    /* STIMER must mask a queued old-clock pulse, rather than
                     * an edge of the newly selected source that never entered. */
                    if (p->mux_active) {
                        distance=0;
                        for (unsigned j=0;j<5u;++j) if (p->mux_pipeline&(1u<<j)) {
                            distance=j+1u;
                            break;
                        }
                    }
                    p->borrow_skip_slow[ch]=!p->experimental_slow_irq &&
                        !fast_timer(p->audctl,ch) && distance>0u && distance<=3u;
                    p->fast_reload_valid[ch]=false;
                }
            }
        }
        for(unsigned i=0;i<2u;++i) {
            unsigned remaining=p->receive_wave_tail[i];
            if(!remaining)continue;
            if(!filter_enabled(p->audctl,i))p->receive_wave_filter[i]=false;
            if(remaining==2u&&p->receive_wave_filter[i]) {
                p->filter_latch[i]=before_output[i];p->filter_delay[i]=0;
                p->receive_wave_filter[i]=false;
            }
            if(--p->receive_wave_tail[i])continue;
            bool old_pulse=p->receive_timer4_pulse;
            clock_waveform(p,i+2u);
            if(i==1u) {
                if(p->receive_wave_irq[i]) {
                    if(!(p->experimental_stimer&&(p->stimer_delay==1u||(p->stimer_irq_reset&1u))))
                        p->irq_pending|=p->irq_enable&4u;
                } else p->receive_timer4_pulse=old_pulse;
            }
        }
        if(receive_stimer_suppressed)p->receive_timer4_pulse=false;
        if(p->idle_receive_state!=2u || (p->skctl&0x30u)) {
            bool held=receive_held(p);
            unsigned flags=(p->receive_timer4_pulse?1u:0u)|((p->skctl&16u)?2u:0u)|((p->skctl&48u)?4u:0u);
            p->idle_receive_state=(uint16_t)atari8_pokey_receive_idle_step(p->idle_receive_state,flags);
            if(held!=receive_held(p)) {
                if(!held) {
                    for(unsigned ch=2;ch<4u;++ch) {
                        unsigned remaining=receive_pending_tail[ch-2u];
                        if(remaining<=4u) {
                            unsigned i=ch-2u;p->receive_wave_tail[i]=(uint8_t)remaining;
                            p->receive_wave_irq[i]=ch==3u&&remaining==1u;
                            p->receive_wave_filter[i]=remaining>1u&&filter_enabled(p->audctl,i)&&
                                ((p->filter_enabled_history[i]>>(4u-remaining))&1u);
                        }
                    }
                }
                receive_restart(p);
                p->slow_high_delay[2]=p->slow_high_delay[3]=0;
                p->slow_pair_event[2]=p->slow_pair_event[3]=0;
                if(!receive_held(p)) {
                    /* Release rearms after this clock's timer tick. */
                    for(unsigned ch=2;ch<4u;++ch)if(fast_timer(p->audctl,ch))++p->counter[ch];
                    unsigned distance=slow_edge_distance(p,p->audctl);
                    if(p->mux_active) {
                        distance=0;
                        for(unsigned j=0;j<5u;++j)if(p->mux_pipeline&(1u<<j)){distance=j+1u;break;}
                    }
                    if(distance>0u&&distance<=4u)
                        for(unsigned ch=2;ch<4u;++ch)if(!fast_timer(p->audctl,ch))p->borrow_skip_slow[ch]=true;
                }
            }
        }
    }
}

void atari8_pokey_step(Atari8Pokey *p, uint32_t cycles)
{
    while (cycles) {
        cycles-=atari8_pokey_quiet(p,cycles);
        if (cycles) { atari8_pokey_step_full(p,1); --cycles; }
    }
}

uint8_t atari8_pokey_level(const Atari8Pokey *p)
{
    unsigned level = 0;
    for (unsigned ch = 0; ch < 4; ++ch) {
        uint8_t bit = p->output[ch];
        if (ch < 2)
            bit ^= p->filter_latch[ch];
        if ((p->audc[ch] & 0x10) || bit)
            level += p->audc[ch] & 0x0f;
    }
    return (uint8_t)level;
}
