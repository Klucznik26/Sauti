#ifndef ATARI8_MPT_MD2_DRUM_H
#define ATARI8_MPT_MD2_DRUM_H
#include "atari8_mpt.h"
typedef struct {
    const Atari8Mpt *module;
    const Atari8MptBank *bank;
    uint16_t address;
    uint8_t pages;
    bool enabled;
} Atari8MptMd2Drum;
typedef struct {
    uint16_t sample_address;
    uint8_t upper,lower;
    bool write_upper,write_lower,ended;
} Atari8MptMd2DrumFrame;
/* Private uninterrupted MD2 drum byte pair (K2/K4), not song timing/PCM.
 * Open is neutral and emits no original INIT register write.
 * Borrows immutable MD2+D8. Instrument&15 selects a bank slot. Nonempty
 * trigger resets address/pages and enables writes; empty trigger clears
 * only the address high byte and disables writes, retaining low byte/pages.
 * Each pair advances the pointer even while disabled. The final byte writes
 * its upper nibble but disables the lower STA before it can reach $D207.
 * No EOF or fabricated final zero is emitted. Values are valid only when
 * the corresponding write flag is set; lower preserves the packed upper bits.
 * Disabled guest RAM/POKEY reads and intervening K6/VCOUNT/music are outside
 * this core. Trigger is at a pair boundary; no mid-pair callback modeled.
 * Errors leave state/output unchanged. State/output must be distinct. */
Atari8MptResult atari8_mpt_md2_drum_open(Atari8MptMd2Drum *s,
    const Atari8Mpt *module,const Atari8MptBank *bank);
Atari8MptResult atari8_mpt_md2_drum_trigger(Atari8MptMd2Drum *s,unsigned instrument);
Atari8MptResult atari8_mpt_md2_drum_next(Atari8MptMd2Drum *s,Atari8MptMd2DrumFrame *out);
#endif
