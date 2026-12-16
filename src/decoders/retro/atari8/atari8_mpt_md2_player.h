#ifndef ATARI8_MPT_MD2_PLAYER_H
#define ATARI8_MPT_MD2_PLAYER_H
#include "atari8_mpt_md2_control.h"
#include "atari8_mpt_engine.h"
#include "atari8_mpt_control_clock.h"
typedef struct {
    Atari8MptMd2Control control;
    Atari8MptInstrument instrument;
} Atari8MptMd2Player;
typedef struct {
    Atari8MptMd2ControlFrame samples;
    Atari8MptInstrumentFrame registers;
    Atari8MptWrite writes[9];
    unsigned write_count;
} Atari8MptMd2PlayerFrame;
/* Private untimed MD2 PLAY model. Stages notes, DAC, normal instruments and
 * output together. Normal order: SKCTL, four AUDF, AUDC0/1, AUDCTL (8 writes).
 * A drum trigger (even an empty slot) precedes these with D207=18.
 * AUDC2/3 otherwise belong to the paired sampler, even before its first note.
 * Explicit STOP publishes nine descending zero writes but retains sample
 * cursors/DAC; caller must stop scheduling pairs. Finite EOF commits only
 * sequence end metadata, leaving output/instruments/samples unchanged.
 * Borrows immutable module/bank. Caller provides actual pitch/DAC/bass and
 * per-channel RANDOM inputs as needed. State/output must be distinct.
 * Sampler entry is explicit below. No full module INIT, pair interruption,
 * cycle timing or song PCM. */
Atari8MptResult atari8_mpt_md2_player_open(Atari8MptMd2Player *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit);
/* Complete cold INIT 6 after explicit mode-0 PLAYs. Preserves sequence,
 * instruments and the VOLSMP row retained by the matching mode-0 clock.
 * Initializes the idle voice/disabled drum and returns D207=18, as below.
 * Does not reopen the song, render/queue audio, patch RAM/stack, or schedule
 * the dispatcher. Borrows module/bank; inputs/output must be disjoint.
 * Missing DAC data or bad inputs leave source, output and write unchanged.
 * Cold sample RAM is zero; warm mode-2 re-entry uses init_sampler instead. */
Atari8MptResult atari8_mpt_md2_player_from_mode0(Atari8MptMd2Player *s,
    const Atari8MptEngine *source,const Atari8MptControlClock *clock,
    const Atari8MptBank *bank,uint16_t idle_address,
    const Atari8MptMd2Tables *tables,Atari8MptWrite *write);
Atari8MptResult atari8_mpt_md2_player_step(Atari8MptMd2Player *s,
    const Atari8MptMd2Tables *tables,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptMd2PlayerFrame *out);
/* Model INIC8 entry up to K2, with a returned untimed D207=18 write.
 * idle_address is the actual guest address of the resident idle byte
 * (RESSMP+1), not a hardcoded relocation or an invented sample slot.
 * Initializes the fresh DAC row 0 from tables; on re-entry preserves the
 * selected/copied DAC map. Preserves fraction/end page and drum cursor/pages;
 * sets melody pointer to idle, increment to zero and disables drum stores.
 * Sequence and instruments do not advance. Missing fresh DAC data leaves
 * state/write untouched. Supply actual guest bytes to control_pair while
 * melody reads the idle address outside the bank. This does not reset the
 * song, apply POKEY writes, or enter/run the sampler loop. */
Atari8MptResult atari8_mpt_md2_player_init_sampler(Atari8MptMd2Player *s,
    uint16_t idle_address,const Atari8MptMd2Tables *tables,Atari8MptWrite *write);
#endif
