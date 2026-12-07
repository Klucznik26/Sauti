#ifndef ATARI8_MPT_MD2_CONTROL_H
#define ATARI8_MPT_MD2_CONTROL_H
#include "atari8_mpt_sequence.h"
#include "atari8_mpt_md2_sampler.h"
typedef struct {
    const uint8_t *pitch_low,*pitch_high,*dac;
    size_t pitch_count,dac_size; /* <=256 pitch entries; 16 DAC rows of 16 bytes. */
} Atari8MptMd2Tables;
typedef struct {
    Atari8MptSequence sequence;
    Atari8MptMd2Sampler sampler;
    uint8_t volume[16],volume_level;
    bool volume_ready;
} Atari8MptMd2Control;
typedef struct {
    Atari8MptSequenceFrame music;
    bool melody_triggered,drum_triggered,volume_updated;
    uint8_t volume_level;
} Atari8MptMd2ControlFrame;
/* Private MD2 note/volume controller, not the normal-instrument/PCM engine.
 * Borrows immutable module/bank. Caller supplies driver-specific pitch bytes
 * and all 256 DAC bytes when required; no guessed tuning or volume curve.
 * Channel 3 notes trigger percussion, then channel 2 notes trigger melody
 * using the final raw 8-bit transposed pitch. Instrument changes without a
 * note retain both cursors. Every processed channel-2 row (including FE)
 * selects DAC row attenuation^15. First non-stop step initializes DAC row 0.
 * Missing/short tables roll back sequence, both voices, volume and output.
 * Explicit STOP is reported, retaining sample state/DAC: this layer does
 * not decide whether a sampler pair is already in flight. Finite EOF commits
 * only sequence end metadata. Caller must schedule/stop pairs appropriately.
 * No original INIT/idle voice, channel-0/1 instrument writes, bus timing,
 * callbacks within a pair, PCM or public registration is implemented.
 * State/output must be distinct. Table inputs need remain valid for the call. */
Atari8MptResult atari8_mpt_md2_control_open(Atari8MptMd2Control *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit);
Atari8MptResult atari8_mpt_md2_control_step(Atari8MptMd2Control *s,
    const Atari8MptMd2Tables *tables,Atari8MptMd2ControlFrame *out);
Atari8MptResult atari8_mpt_md2_control_pair(Atari8MptMd2Control *s,
    const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out);
#endif
