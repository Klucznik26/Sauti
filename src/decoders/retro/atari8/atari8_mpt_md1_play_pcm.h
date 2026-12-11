#ifndef ATARI8_MPT_MD1_PLAY_PCM_H
#define ATARI8_MPT_MD1_PLAY_PCM_H
#include "atari8_mpt_md1_player.h"
#include "atari8_mpt_play_pcm.h"
typedef struct {
    Atari8MptPlaySchedule play;
    Atari8MptMd1ControlProfile control;
    uint32_t entry_stall; /* Extra WSYNC delay beyond first two profile reads, 0..114. */
} Atari8MptMd1PlaySchedule;
typedef struct {
    Atari8MptMd1PlayerFrame frame;
    Atari8MptPcmEvent writes[10];
    uint64_t first_write_cycle,return_cycle,random_cycle[4];
    uint8_t random[4];
} Atari8MptMd1PlayFrame;
/* Private original mode-1 whole PLAY-to-PCM predictor. Pass drained mono
 * audio, explicit bank/header/bass addresses and an initialized MD1 player.
 * Predicts its own RANDOM reads using a hardware copy, all write edges and
 * RTS. Queues the call and optional idle tail. Player/audio/output commit
 * together; failures preserve all, finite EOF only publishes sequence end.
 * entry_stall comes from native clock_play_stall at a known checkpoint;
 * arbitrary IRQ/HALT/RDY are not inferred. Raw and headless refresh profiles
 * support this known entry RDY: map the first two reads and their delay,
 * then map remaining CPU cycles from the resulting refresh phase.
 * No observed timestamps/RANDOM, allocation, CPU,
 * automatic INIT/call grid/sampler interruption, whole-song seek/subsongs or
 * public decoder. Objects must be disjoint; borrowed inputs must outlive them. */
Atari8MptResult atari8_mpt_md1_play_pcm_step(Atari8MptMd1Player *player,
    Atari8MptPcm *audio,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *schedule,Atari8MptMd1PlayFrame *out);
#endif
