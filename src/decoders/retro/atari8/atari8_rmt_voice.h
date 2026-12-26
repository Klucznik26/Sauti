#ifndef ATARI8_RMT_VOICE_H
#define ATARI8_RMT_VOICE_H

#include "atari8_rmt.h"

enum {
    ATARI8_RMT_TUNING_PURE=1u, ATARI8_RMT_TUNING_BASS_C=2u,
    ATARI8_RMT_TUNING_BASS_E=4u, ATARI8_RMT_TUNING_BASS16=8u,
    ATARI8_RMT_TUNING_DISPATCH=16u, ATARI8_RMT_TUNING_PER_DISTORTION=32u,
    ATARI8_RMT_TUNING_SILENT8=64u, ATARI8_RMT_TUNING_SILENT16=128u,
    ATARI8_RMT_TUNING_PER_DISTORTION16=256u,
    ATARI8_RMT_COMMAND7_AUDCTL=512u,
    ATARI8_RMT_HOLD_LINKED_VOICE=1024u,
    ATARI8_RMT_MUTE_LINKED_DAC=2048u,
    ATARI8_RMT_LINKED_FILTER_PRIORITY=4096u,
    ATARI8_RMT_FAST_DISTORTIONS=8192u,
    ATARI8_RMT_TUNING_ODD_DISTORTION=16384u,
    ATARI8_RMT_TUNING_AUDCTL_DISTORTION=32768u,
    ATARI8_RMT_LOW_UNMODULATED=65536u,
    ATARI8_RMT_FILTER_ODD=131072u,
    ATARI8_RMT_PRESERVE_FILTER_VOICE=262144u,
    ATARI8_RMT_LOW_INVALID_DIRECT=524288u,
    ATARI8_RMT_TUNING_OVERFLOW=1048576u,
    ATARI8_RMT_TUNING_ALL=2097151u
};
/* Optional caller-supplied AUDF tables and replay convention. Tables are
 * independent; missing tables retain the built-in approximation. These are
 * data, not executable tracker code. The command-7 flag selects a distinct
 * player convention; RMT v1 itself does not identify that convention.
 * HOLD_LINKED_VOICE preserves the borrowed voice's replay state while a
 * neighboring joined bass uses its channel; MUTE_LINKED_DAC selects whether
 * that joined bass also mutes an otherwise audible volume-only channel.
 * LINKED_FILTER_PRIORITY selects joined bass over a conflicting filter. */
typedef struct {
    unsigned present;
    uint8_t pure[61], bass_c[61], bass_e[61];
    uint16_t bass16[61];
    /* One byte per even tracker distortion 0..14. High nibble selects
     * frequency (0 pure, 1 bass C, 2 bass E, 3 linked bass/C fallback,
     * 4 linked bass/pure fallback); low nibble
     * supplies the AUDC high nibble. Linked bass falls back to C on a low
     * channel or when an envelope filter takes priority. */
    uint8_t dispatch[8];
    uint8_t fast_distortion_mask; /* enable fast clock on low channels */
    uint8_t odd_distortion_mask;
    uint8_t odd_distortion[8][61];
    uint8_t distortion_audctl[2][8]; /* physical channels 0 and 2 */
    uint8_t low_unmodulated_mask;
    uint8_t filter_odd_mask;
    uint8_t low_invalid_direct_mask, low_invalid_direct[8];
    uint8_t overflow_mask, overflow[8][195]; /* tracker notes 61..255 */
    /* Optional individual 8-bit AUDF tables, keyed by original tracker
     * distortion. A set bit overrides the shared 8-bit table for that code. */
    uint8_t per_distortion_mask;
    uint8_t per_distortion[8][61];
    /* Joined-channel tables override bass16 for the selected distortion. */
    uint8_t per_distortion16_mask;
    uint16_t per_distortion16[8][61];
    /* Optional out-of-range silent-note dividers. A set silent16_mask bit
     * keeps the linked pair active on that distortion for an invalid note. */
    uint8_t silent8[8], silent16_mask;
    uint16_t silent16[8];
} Atari8RmtTuning;
bool atari8_rmt_tuning_valid(const Atari8RmtTuning *tuning);

/* Experimental register-producing voice. The caller supplies the effective
 * 0..15 volume, including tracker/envelope scaling and volume slide. This
 * implementation supports direct frequency, DAC, standard distortions and
 * approximate pure/bass tuning; other effects remain unsupported. */
typedef struct {
    Atari8RmtEnvelopeCursor envelope;
    uint8_t frequency, note, track_note, resolved_note, frequency_shift, filter_shift, audctl;
    uint8_t table_offset, table_value, table_ticks;
    uint8_t effect_delay, vibrato_phase;
    uint8_t porta_current, porta_target, porta_speed, porta_counter, porta_depth;
    uint8_t channel; /* physical POKEY channel, 0..3 */
    bool effects_enabled, inhibit_linked, filter_already_enabled;
    const Atari8RmtTuning *tuning; /* borrowed immutable data */
} Atari8RmtVoice;

/* Internal tick on a non-null working copy. Discard it on error.
 * Returns the signed vibrato contribution (-2..2) or the error sentinel. */
enum { ATARI8_RMT_MODULATION_ERROR=3 };
int atari8_rmt_modulate(Atari8RmtVoice *next);

typedef struct {
    uint8_t audf, audc, audf_low, filter_offset;
    bool linked, filter, fast_clock, low_unmodulated;
    uint8_t extra_audctl;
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
