#ifndef ATARI8_MPT_MD2_PLAY_PCM_H
#define ATARI8_MPT_MD2_PLAY_PCM_H
#include "atari8_mpt_md2_player.h"
#include "atari8_mpt_play_pcm.h"
typedef struct {
    Atari8MptPlaySchedule play;
    Atari8MptMd2ControlProfile control;
} Atari8MptMd2PlaySchedule;
typedef struct {
    Atari8MptMd2PlayerFrame frame;
    Atari8MptPcmEvent writes[9];
    uint64_t first_write_cycle,return_cycle,random_cycle[4];
    uint8_t random[4];
} Atari8MptMd2PlayFrame;
/* Private original MPT 2.4 mode-2 whole PLAY-to-PCM predictor. Pass drained
 * mono audio and a player initialized after INIC8, with owner channel 2.
 * Borrows actual pitch/DAC/bass tables; control.bank must be the player's
 * bank. Predicts early percussion, normal POKEY writes, own timed RANDOM
 * and RTS, optionally including headless refresh. All offsets are mapped
 * from the same PLAY entry, not by accumulating rounded instruction times.
 * No observed CPU timestamp/RANDOM/hardware state is required. interval_end
 * zero drains to RTS; nonzero may add idle tail but must cover the call.
 * Native player, audio and output commit together. Errors preserve all;
 * finite EOF may only publish sequence end metadata. Objects must be disjoint.
 * No allocation, automatic song INIT/PLAY/IRQ, arbitrary sampler interruption,
 * video DMA, song seek/length/subsong discovery or public MD2 adapter.
 * Caller must preserve/resume the separately timed sampler around PLAY. */
Atari8MptResult atari8_mpt_md2_play_pcm_step(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,
    const Atari8MptBassTable *bass,const Atari8MptMd2PlaySchedule *schedule,
    Atari8MptMd2PlayFrame *out);
#endif
