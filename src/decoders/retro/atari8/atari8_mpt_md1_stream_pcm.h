#ifndef ATARI8_MPT_MD1_STREAM_PCM_H
#define ATARI8_MPT_MD1_STREAM_PCM_H
#include "atari8_mpt_md1_play_pcm.h"
#include "atari8_mpt_md1_clock.h"
#include "atari8_mpt_init.h"
typedef enum {
    ATARI8_MD1_PCM_ENTRY, ATARI8_MD1_PCM_J7, ATARI8_MD1_PCM_HALF,
    ATARI8_MD1_PCM_LOADED, ATARI8_MD1_PCM_PREPARED,
    ATARI8_MD1_PCM_AFTER_PATCH, ATARI8_MD1_PCM_BEFORE_DAC, ATARI8_MD1_PCM_BYTE
} Atari8MptMd1PcmPoint;
typedef struct {
    Atari8MptMd1Clock clock;
    uint64_t checkpoint_cycle;
    Atari8MptMd1PcmPoint point;
    bool parked;
} Atari8MptMd1PcmStream;
typedef struct {
    Atari8MptMd1TimedFrame sample;
    uint64_t end_cycle;
    bool has_write;
} Atari8MptMd1PcmSlice;
/* Private continuous mono bridge; default init uses raw clocks. INIT 5 clears sample activity,
 * selects the bank's D8/D15 patch and parks before the first J7 opcode.
 * Start with an initialized player and drained audio. No CPU/hardware import.
 * next queues one DAC edge, or the final no-write tail through J7 RTS.
 * park queues the gap from the last DAC to a known instruction checkpoint;
 * ENTRY is established by init/loop. Drain each queue before proceeding.
 * play runs native PLAY and rebinds the interrupted sampler in one commit,
 * deriving pending WSYNC RDY and trigger/cancel/keep from native state.
 * schedule.entry_stall must be zero; interval_end may add an explicit delay
 * before resumption. init_timed selects optional headless refresh; every
 * PLAY must match that profile. All seven checkpoints, K1 loops and pending
 * entry RDY preserve it. Only HALF can require an exact guest byte for
 * an unmapped read after an empty trigger; NULL never fabricates that byte.
 * loop queues the original mode-1 K1 backedge/JSR after a drained J7 RTS
 * and parks at the next J7 entry. Caller must retain mode 1 in guest code.
 * Caller preserves original A/X/Y/P around PLAY and schedules calls.
 * No arbitrary-PC IRQ, automatic grid, song
 * seek/subsongs/length or public adapter. Immutable bank/module are borrowed;
 * all mutable objects/output must be disjoint. Errors preserve all; finite
 * PLAY EOF publishes only sequence end and leaves the checkpoint parked. */
Atari8MptResult atari8_mpt_md1_stream_pcm_init(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *player,Atari8MptPcm *audio,uint16_t init_address,
    uint64_t entry,Atari8MptSamplerInitFrame *out);
Atari8MptResult atari8_mpt_md1_stream_pcm_init_timed(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *player,Atari8MptPcm *audio,uint16_t init_address,
    uint64_t entry,bool refresh,Atari8MptSamplerInitFrame *out);
Atari8MptResult atari8_mpt_md1_stream_pcm_next(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *player,Atari8MptPcm *audio,Atari8MptMd1PcmSlice *out);
Atari8MptResult atari8_mpt_md1_stream_pcm_loop(Atari8MptMd1PcmStream *s,
    const Atari8MptMd1Player *player,Atari8MptPcm *audio,
    uint16_t init_address,uint64_t *out);
Atari8MptResult atari8_mpt_md1_stream_pcm_park(Atari8MptMd1PcmStream *s,
    const Atari8MptMd1Player *player,Atari8MptPcm *audio,
    Atari8MptMd1PcmPoint point,uint64_t *out);
Atari8MptResult atari8_mpt_md1_stream_pcm_play(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *player,Atari8MptPcm *audio,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *schedule,const uint8_t *unmapped_byte,
    Atari8MptMd1PlayFrame *out);
#endif
