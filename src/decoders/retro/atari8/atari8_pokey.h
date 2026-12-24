#ifndef ATARI8_POKEY_H
#define ATARI8_POKEY_H

#include <stdbool.h>
#include <stdint.h>

/* Experimental internal interface, not the public MaktabaSauti API. */
typedef struct {
    uint8_t audf[4], audc[4], audctl, skctl;
    bool initial_poly_delay; /* long noise chain retains reset for one clock */
    uint8_t init_entry_phase114; /* phase before Init resets the divider */
    uint8_t init_hold_clocks; /* saturates when the slow clock chains settle */
    uint8_t init_pending_pulse; /* slow pulse already in flight at Init */
    uint8_t mux_pipeline; /* selected slow edges, bit 0 is due next */
    uint8_t mux_active;   /* clocks for which the queue overrides the phase */
    uint8_t mux_block[4]; /* independent slow reload masks adjacent edges */
    bool mux_held;        /* queue retained across entry to Init */
    bool mux_init_credit; /* pending selector edge for settled Init */
    uint8_t same_clock_join; /* slow-to-fast joins since the last clock */
    uint16_t same_clock_low[2], same_clock_high[2];
    uint32_t counter[4];
    uint8_t slow_high_delay[4]; /* slow high pipeline, including retained fast carry */
    uint8_t slow_filter_capture[4]; /* [3]: high sample countdown; [2]: tagged retained low sample */
    bool slow_fast_capture[4]; /* pending slow-pair reload after fast switch */
    uint8_t slow_pair_event[4]; /* linked high carry/reload pending or recently begun */
    /* Remaining fast-timer borrow cycles when switching to slow clock. */
    uint8_t fast_borrow[4];
    uint8_t fast_borrow_capture[4];
    bool fast_borrow_real[4]; /* event was not suppressed by STIMER */
    bool deferred_preserve_reset[4]; /* event precedes the STIMER strobe */
    uint8_t deferred_join_event[4]; /* in-flight low event across pair reload */
    /* Physical high counts while a pre-join low borrow is in flight.
     * Unlike the linked aggregate, these do not assume that its carry lands. */
    uint8_t join_origin_high[2];
    uint8_t join_wrap_correction[2]; /* fast counts retained from old slow borrow */
    bool join_late_low[4]; /* short low reload overlaps a high borrow */
    bool join_pending_borrow[4]; /* high borrow captured when joining */
    bool join_last_low[4]; /* independent low event pending at join */
    uint8_t join_last_freq[4]; /* frequency captured before the join */
    bool unjoin_wrap_low[4]; /* joined low event already in flight */
    bool unjoin_last_low[4]; /* last low borrow still belongs to the pair */
    bool unjoin_capture_high[4]; /* capture frequency for a pending event */
    uint8_t unjoin_delayed_high[4]; /* high event already in flight */
    bool join_preserve_low[4]; /* one-clock join: retain low timer phase */
    bool borrow_skip_slow[4]; /* slow edge already masked by a fast reload */
    uint8_t fast_reload_capture[4];
    uint8_t fast_reload_high[4];
    bool fast_reload_valid[4];
    uint8_t previous_audf[4]; /* frequency observed on the prior clock */
    /* Opt-in STIMER timing experiment; not the default playback model.
     * Waveform reset is at T+2; reload is captured at T+3, applied at T+4. */
    bool stimer_high_from_linked[2]; /* high event originated before unlinking */
    bool stimer_pair_mode_change[2]; /* routing changed during this strobe */
    bool experimental_stimer;
    bool stimer_fast_pending[4]; /* event already in the fast timer pipeline */
    uint8_t stimer_delay;
    uint8_t stimer_irq_reset; /* IRQ reset deadlines, including overwritten STIMER strobes */
    bool stimer_fresh; /* first clock before an accepted strobe has begun holding timers */
    uint32_t stimer_reload[4];
    /* Experimental slow timer IRQ timing, in bridge-observed cycles.
     * IRQEN masks IRQST immediately; pad acknowledgement is separate. */
    bool experimental_slow_irq;
    uint8_t slow_irq_delay[4];
    uint8_t slow_reload_delay[4]; /* unlinked slow AUDF capture */
    uint8_t irq_enable, irq_pending; /* active-high internal masks */
    bool irq_hold; /* IRQEN clears IRQST now; asserted pad falls on next clock */
    uint8_t output[4]; /* raw waveform flip-flops */
    uint8_t filter_latch[2], filter_sample[2], filter_delay[2];
    bool filter_unjoin_arm; /* sample pending until first clock after separation */
    bool filter_unjoin_early; /* pending high event has passed filter sampling */
    bool filter_fast_join_pending; /* channel 4's committed filter sample */
    uint8_t filter_enabled_history[2];
    uint32_t filter_timing_history[2]; /* independent routing histories */
    uint8_t filter_early; /* latch was sampled for the next timer event */
    uint32_t clock_hz;
    uint32_t phase28, phase114;
    uint8_t serout; /* headless transmit holding register */
    uint8_t pot_count; /* headless disconnected-input scan */
    uint32_t poly[2]; /* 4- and 5-bit generators */
    uint32_t poly_shared; /* combined 9/17-bit generator */
    uint8_t poly_select_delay, poly_feedback_delay;
    uint8_t noise_history[3]; /* channel delays; poly5 gate has one extra stage */
    /* A high borrow started before a slow join keeps its direct output
     * deadline; it must not acquire the new pair's carry delay. */
    bool slow_join_high_pending[4];
    /* Original independent high count minus one (including count 256).
     * Delay/start distinguish an old source pulse from a committed carry
     * when another routing write arrives before its modeled edge. */
    uint8_t slow_join_origin_high[2];
    uint8_t slow_join_origin_delay[2], slow_join_origin_start[2];
    /* Idle-high receiver: private FSM and separately retained audio tails. */
    uint16_t idle_receive_state;
    bool receive_timer4_pulse;
    uint8_t receive_wave_tail[2];
    bool receive_wave_irq[2], receive_wave_filter[2];
    /* Physical divider chains, activated on explicit Init. Each queue holds
     * the four-clock source-to-timer pipeline plus its delivered pulse. */
    uint16_t source_clock_state;
    uint8_t source_clock_queue[2];
    bool source_clock_active;
    /* State before a joined source/divider write, valid only until a clock or
     * another accepted write. Capacity is checked against the state prefix. */
    uint8_t clock_undo[288];
    uint8_t clock_undo_ctl,clock_undo_bit,clock_undo_profile;
    bool clock_undo_valid;
} Atari8Pokey;

void atari8_pokey_reset(Atari8Pokey *p, bool ntsc);
/* Unsupported writes return false without changing state. */
bool atari8_pokey_write(Atari8Pokey *p, uint8_t reg, uint8_t value);
/* Read register map; non-audio inputs use a headless idle model. */
bool atari8_pokey_read(const Atari8Pokey *p, uint8_t reg, uint8_t *value);
/* Physical timer IRQ signal, distinct from the IRQST register. IRQEN
 * acknowledgement clears status now, but releases an asserted pad on the
 * next master clock. Reads and step(0) do not advance that boundary. */
bool atari8_pokey_irq(const Atari8Pokey *p);
void atari8_pokey_step(Atari8Pokey *p, uint32_t cycles);
/* Same result, slower: the reference for the quiet-clock kernel. */
void atari8_pokey_step_full(Atari8Pokey *p, uint32_t cycles);
/* Linear digital level 0..60, not PCM. */
uint8_t atari8_pokey_level(const Atari8Pokey *p);
#endif
