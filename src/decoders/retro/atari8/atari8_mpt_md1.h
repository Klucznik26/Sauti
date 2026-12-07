#ifndef ATARI8_MPT_MD1_H
#define ATARI8_MPT_MD1_H
#include "atari8_mpt.h"
typedef struct {
    const Atari8Mpt *module;
    const Atari8MptBank *bank;
    size_t position;
    uint8_t sample,channel;
    bool low,active;
} Atari8MptMd1;
typedef struct {
    uint16_t address;
    uint8_t value,level;
    bool last;
} Atari8MptMd1Frame;
/* MD1's one-voice packed sample stream, with a required D8/D15 bank.
 * Borrows parsed immutable module/bank/images. MPT/MPD/MD2 unsupported.
 * Caller triggers only when the music player processes instrument 31;
 * raw note (0..63), NOT transposed pitch, selects (note-1)&15.
 * A trigger replaces the previous voice. An unused slot is a valid inactive
 * trigger, not a missing-bank workaround. Channel ownership survives EOF.
 * Each next emits one AUDC write: upper nibble first, then original packed
 * byte OR 10 (preserve its upper bits), with normalized level separately.
 * End holds the last DAC value; EOF/cancel emits no extra zero write.
 * No allocation, I/O, clock, PCM, automatic note/ownership control or MD2
 * pitch/rate processing. Caller must schedule reads/writes; D8 and D15
 * share packing, not playback timing. Failed operations/EOF preserve output
 * and state. Open starts neutral, not a model of driver startup registers. */
Atari8MptResult atari8_mpt_md1_open(Atari8MptMd1 *s,
    const Atari8Mpt *module,const Atari8MptBank *bank);
Atari8MptResult atari8_mpt_md1_trigger(Atari8MptMd1 *s,uint8_t note,unsigned channel);
Atari8MptResult atari8_mpt_md1_next(Atari8MptMd1 *s,Atari8MptMd1Frame *out);
Atari8MptResult atari8_mpt_md1_cancel(Atari8MptMd1 *s);
#endif
