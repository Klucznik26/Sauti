#ifndef ATARI8_MPT_ENGINE_H
#define ATARI8_MPT_ENGINE_H
#include "atari8_mpt_instrument.h"

typedef struct {
    uint16_t address;
    uint8_t value;
} Atari8MptWrite;
typedef struct {
    Atari8MptSequence sequence;
    Atari8MptInstrument instrument;
} Atari8MptEngine;
typedef struct {
    Atari8MptSequenceFrame control;
    Atari8MptInstrumentFrame registers;
    Atari8MptWrite writes[10];
    unsigned write_count;
    uint8_t bass_pitch; /* Y index used by the optional paired-bass lookup. */
} Atari8MptEngineFrame;

/* Combined MPT 2.4 step for unsampled MPT/MPD only. Borrows module/image.
 * The default open rejects MD1/MD2; see the explicit mode-0 open below.
 * Sequence, envelopes, frequency state and ordered writes commit together.
 * Missing RANDOM/bass inputs or malformed data leave state/output unchanged;
 * callers may supply inputs and retry the very same call. RANDOM bytes must
 * describe actual per-channel read times (no timing is inferred here).
 * A fresh engine may select an end policy through engine.sequence.
 * Natural EOF retains sequence end metadata without advancing instruments
 * or publishing output. Explicit stop produces nine descending zero writes;
 * normal calls produce ten writes, including SKCTL even for repeated values.
 * No allocation, I/O, CPU execution, POKEY application or PCM. The write list
 * preserves order, not bus-cycle timestamps; do not apply it at one instant
 * as though it were a cycle-accurate renderer. */
Atari8MptResult atari8_mpt_engine_open(Atari8MptEngine *s,
    const Atari8Mpt *module,unsigned start_position,uint64_t call_limit);
/* Explicit TYPSMP=0 engine, including MD1/MD2 before sampler INIT 5/6.
 * Does NOT enable samples or perform the transition into mode 1/2. All four
 * voices and instrument 31 are ordinary instruments in this state. Borrows
 * the original module unchanged; callers must preserve state when building
 * a future interruptible INIT/dispatcher, not reopen the song at transition. */
Atari8MptResult atari8_mpt_engine_open_mode0(Atari8MptEngine *s,
    const Atari8Mpt *module,unsigned start_position,uint64_t call_limit);
Atari8MptResult atari8_mpt_engine_step(Atari8MptEngine *s,
    const uint8_t random[4],const Atari8MptBassTable *bass,Atari8MptEngineFrame *out);
/* Relative bus cycles from the first POKEY write of this call for the
 * unmodified MPT 2.4 code layout. play_address is its actual PLAY address;
 * relocating the code may change branch timing. Paired-bass table addresses
 * also affect indexed page crossings. Patches that change code layout need a
 * different model. The first write's PLAY-relative time is unknown.
 * Offsets are transactional on failure and apply only to mode-0 engine frames. */
Atari8MptResult atari8_mpt_engine_write_offsets(const Atari8MptEngineFrame *frame,
    uint16_t play_address,uint16_t bass_low_address,uint16_t bass_high_address,uint16_t offsets[10]);
#endif
