#ifndef ATARI8_MPT_MD2_MELODY_H
#define ATARI8_MPT_MD2_MELODY_H
#include "atari8_mpt.h"
typedef struct {
    const Atari8Mpt *module;
    const Atari8MptBank *bank;
    uint16_t address,step;
    uint8_t fraction,end_page;
    bool triggered; /* Ready after a note trigger or explicit sampler INIT. */
} Atari8MptMd2Melody;
typedef struct {
    uint16_t sample_address;
    uint8_t value,level,nibble;
    bool stopped,external;
} Atari8MptMd2MelodyFrame;
/* Private MD2+D8 melodic K6 core, not a song player or PCM renderer.
 * Borrows immutable parsed inputs. Open is neutral, not original INIT.
 * Trigger takes instrument 0..31 (slot=instrument&15) and an explicit
 * 8.8-byte address increment, not a guessed note/frequency conversion.
 * Empty slots freeze at guest address zero; they are not fabricated silence.
 * Each next advances BEFORE reading. Fraction bit 7 chooses the nibble.
 * volume[16] is the caller's current DAC lookup, not a scaling approximation.
 * On crossing the end page, original K6 clears the increment and returns
 * that page as raw DAC value, without a sample read or volume lookup.
 * Subsequent calls read the frozen address (possibly the next bank sample).
 * Missing bank memory requires the exact external_byte; otherwise UNSUPPORTED.
 * nibble is meaningful only when !stopped. value targets AUDC3 ($D205), but
 * this core does not emit a timed hardware write or declare stream EOF.
 * Errors leave state/output unchanged. State/output must be distinct. */
Atari8MptResult atari8_mpt_md2_melody_open(Atari8MptMd2Melody *s,
    const Atari8Mpt *module,const Atari8MptBank *bank);
Atari8MptResult atari8_mpt_md2_melody_trigger(Atari8MptMd2Melody *s,
    unsigned instrument,uint16_t step);
Atari8MptResult atari8_mpt_md2_melody_next(Atari8MptMd2Melody *s,
    const uint8_t volume[16],const uint8_t *external_byte,Atari8MptMd2MelodyFrame *out);
#endif
