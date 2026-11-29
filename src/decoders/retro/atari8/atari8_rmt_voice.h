#ifndef ATARI8_RMT_VOICE_H
#define ATARI8_RMT_VOICE_H

#include "atari8_rmt.h"

/* Experimental register-producing voice. The caller supplies the effective
 * 0..15 volume, including tracker/envelope scaling and volume slide. This
 * implementation supports direct frequency, DAC, standard distortions and
 * approximate pure/bass tuning; other effects remain unsupported. */
typedef struct {
    Atari8RmtEnvelopeCursor envelope;
    uint8_t frequency, note, frequency_shift;
    uint8_t table_offset, table_value, table_ticks;
    uint8_t effect_delay, vibrato_phase;
    uint8_t porta_current, porta_target, porta_speed, porta_counter, porta_depth;
    uint8_t channel; /* physical POKEY channel, 0..3 */
    bool effects_enabled, inhibit_linked;
} Atari8RmtVoice;

typedef struct {
    uint8_t audf, audc, audf_low;
    bool linked, filter;
} Atari8RmtVoiceOutput;

Atari8RmtResult atari8_rmt_voice_init(Atari8RmtVoice *voice,
                                       const Atari8RmtInstrument *instrument);
Atari8RmtResult atari8_rmt_voice_init_note(Atari8RmtVoice *voice,
                                            const Atari8RmtInstrument *instrument,
                                            uint8_t note);
/* Approximate C3-based equal-temperament pure-tone tuning. This is derived
 * from the NTSC POKEY clock and may differ from classic RMT tuning tables. */
Atari8RmtResult atari8_rmt_equal_pure_frequency(uint8_t note, uint8_t *audf);
/* Approximate bass C/E tuning from POKEY divider constraints; this is not
 * a reproduction of a classic driver's tuning table. */
Atari8RmtResult atari8_rmt_approx_bass_frequency(uint8_t note,
                                                    uint8_t distortion,
                                                    uint8_t *audf);
Atari8RmtResult atari8_rmt_approx_bass16_frequency(uint8_t note, uint16_t *audf);
/* Each call consumes one envelope tick. Returns UNSUPPORTED without changing
 * the voice or output if a step needs an unimplemented effect or distortion. */
Atari8RmtResult atari8_rmt_voice_tick(Atari8RmtVoice *voice,
                                       uint8_t effective_volume,
                                       Atari8RmtVoiceOutput *output);

#endif
