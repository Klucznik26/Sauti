#ifndef ATARI8_MPT_MD1_PLAYER_H
#define ATARI8_MPT_MD1_PLAYER_H
#include "atari8_mpt_engine.h"
#include "atari8_mpt_md1.h"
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
 * No native bus timing, automatic sample clock, PCM, MD2 or public adapter.
 * Caller schedules next_sample between music steps. It can drain a pending
 * sample after finite music EOF; explicit stop instead disables it. A clock
 * interrupted after upper STA can still emit one in-flight lower write:
 * sampler.active alone is not the clock's event-EOF condition. */
Atari8MptResult atari8_mpt_md1_player_open(Atari8MptMd1Player *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit);
Atari8MptResult atari8_mpt_md1_player_step(Atari8MptMd1Player *s,
    const uint8_t random[4],const Atari8MptBassTable *bass,Atari8MptMd1PlayerFrame *out);
Atari8MptResult atari8_mpt_md1_player_next_sample(Atari8MptMd1Player *s,Atari8MptMd1Frame *out);
#endif
