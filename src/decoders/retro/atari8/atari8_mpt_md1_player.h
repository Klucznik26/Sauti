#ifndef ATARI8_MPT_MD1_PLAYER_H
#define ATARI8_MPT_MD1_PLAYER_H
#include "atari8_mpt_engine.h"
#include "atari8_mpt_md1.h"
#include "atari8_mpt_control_clock.h"
typedef struct {
    Atari8MptSequence sequence;
    Atari8MptInstrument instrument;
    Atari8MptMd1 sampler;
    bool instrument_live[4];
} Atari8MptMd1Player;
typedef struct {
    Atari8MptEngineFrame music;
    uint8_t triggered,cancelled,live_instruments,suppressed_audc;
} Atari8MptMd1PlayerFrame;
/* MD1 music+sample controller. Requires D8/D15; borrows all parsed inputs.
 * One step consumes one music callback. Notes are processed 3->0; instrument
 * 31 triggers the raw-note sample and clears that channel's live instrument
 * pointer. Selection without a note restores the pointer without retrigger.
 * A conventional note cancels sample ownership only on the owning channel
 * and only with a live instrument. EOF/empty samples retain ownership.
 * Normal AUDC writes to the owner are suppressed even when sample is inactive.
 * Initial owner is channel 0, matching INIT followed by MD1 mode. Explicit
 * stop clears live pointers and stops sampling; finite EOF adds no tick.
 * Entire music/controller/instrument step commits together; missing inputs
 * or malformed data allow retry without consuming a note or sample cursor.
 * music.control retains sequence intent; live_instruments describes actual
 * pointers. music.registers.audc is an envelope contribution, not the held
 * hardware latch for a suppressed channel. writes is the ordered write list.
 * This step is untimed; write_time below predicts its raw write tail.
 * No automatic sample clock, PCM, MD2 or public adapter.
 * Caller schedules next_sample between music steps. It can drain a pending
 * sample after finite music EOF; explicit stop instead disables it. A clock
 * interrupted after upper STA can still emit one in-flight lower write:
 * sampler.active alone is not the clock's event-EOF condition. */
Atari8MptResult atari8_mpt_md1_player_open(Atari8MptMd1Player *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit);
/* Complete cold INIT 5 after explicit mode-0 PLAYs, without reopening the
 * song. Retains sequence/end policy/limits, all instruments and live pointers,
 * and KANSMP from the corresponding mode-0 clock. Sampling starts inactive.
 * Borrows source module and bank; source/clock/output must be disjoint and
 * describe the same mode-0 history. This does not schedule instructions,
 * patch resident RAM/stack, queue audio, or copy/advance the POKEY state.
 * Errors leave output/source unchanged. Not a warm mode-1 re-entry API. */
Atari8MptResult atari8_mpt_md1_player_from_mode0(Atari8MptMd1Player *s,
    const Atari8MptEngine *source,const Atari8MptControlClock *clock,
    const Atari8MptBank *bank);
Atari8MptResult atari8_mpt_md1_player_step(Atari8MptMd1Player *s,
    const uint8_t random[4],const Atari8MptBassTable *bass,Atari8MptMd1PlayerFrame *out);
Atari8MptResult atari8_mpt_md1_player_next_sample(Atari8MptMd1Player *s,Atari8MptMd1Frame *out);
typedef struct {
    uint16_t offsets[10]; /* Ending bus edges relative to this call's first write. */
    uint16_t return_offset; /* RTS completion relative to the first write. */
    uint16_t stop_first_cycle; /* INIC2->first clear; zero for normal PLAY. */
} Atari8MptMd1WriteTime;
/* Original mode-1 write tail, including owner-dependent AUDC suppression,
 * paired-bass indexed penalties, branch relocation and STOP clears/RTS.
 * Normal first write is SKCTL: obtain PLAY->SKCTL from the control and
 * instrument clocks. STOP first write follows INIC2 by stop_first_cycle.
 * Raw CPU cycles only; no refresh/RDY/IRQ, RANDOM, PCM or state mutation.
 * Requires a genuine MD1 player frame; invalid lists/masks preserve output. */
Atari8MptResult atari8_mpt_md1_player_write_time(const Atari8MptMd1PlayerFrame *frame,
    uint16_t play_address,uint16_t bass_low_address,uint16_t bass_high_address,
    Atari8MptMd1WriteTime *out);
#endif
