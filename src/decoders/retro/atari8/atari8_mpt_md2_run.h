#ifndef ATARI8_MPT_MD2_RUN_H
#define ATARI8_MPT_MD2_RUN_H
#include "atari8_mpt_md2_exec.h"
#include "atari8_mpt_md2_play_pcm.h"
typedef struct {
    Atari8MptMd2Exec sampler;
    uint64_t next_play,period;
    uint16_t dac_address;
    bool music_stopped;
    bool stop_before_outer_rts; /* Logical STOP boundary; legacy default false. */
} Atari8MptMd2Run;
typedef struct {
    Atari8MptMd2ExecFrame instruction;
    Atari8MptMd2PlayFrame music;
    uint64_t entry_cycle,end_cycle;
    bool is_music;
} Atari8MptMd2RunFrame;
/* Private original MPT 2.4 MD2 instruction-boundary callback grid.
 * entry is an initialized executor at a known instruction boundary; its
 * registers are not reset/imported by this operation. P must be binary,
 * canonical B-clear status. dac_address is the first of 16 DAC rows.
 * first_play/scanlines define an explicit host grid, not pin-level IRQ or
 * the complete ASAP dispatcher. A request waits for the current instruction;
 * overdue callbacks run before the next sampler instruction. All refresh
 * times use the existing NASM/portable CPU clock kernel.
 * The preserving wrapper is PHP/PHA/TXA/PHA/TYA/PHA/JSR followed by
 * PLA/TAY/PLA/TAX/PLA/RTI; host return-PC pushes have no modeled cycles.
 * Stack RAM remains external. No song INIT, ownership, seek or public codec.
 * State/output must be disjoint; inputs and callback context are borrowed. */
Atari8MptResult atari8_mpt_md2_run_open(Atari8MptMd2Run *s,
    const Atari8MptMd2Exec *entry,uint16_t dac_address,
    uint64_t first_play,unsigned scanlines);
/* One instruction or complete wrapper/PLAY interval is queued into drained
 * mono audio; drain before next. profile entry/interval must be zero and
 * code/bank/refresh/clock must match the sampler. Own current cursors feed
 * PLAY, whose note triggers/DAC row update resume the saved CPU context.
 * Separate drum opcodes survive non-triggering PLAY, including mixed STA/LDA.
 * STOP stops further callbacks and by default drains through K2 RTS;
 * stop_before_outer_rts instead returns logical EOF before that final RTS
 * after all earlier instruction/PCM queues have drained;
 * finite EOF publishes only sequence end metadata at the due checkpoint.
 * Other errors preserve all state/output, including the grid and PCM queue.
 * The known idle byte, POKEY reads and VCOUNT mirrors are resolved internally
 * at their physical bus time. Other out-of-bank reads require a pure guest
 * callback; absent RAM is never replaced with silence or zero. */
Atari8MptResult atari8_mpt_md2_run_next(Atari8MptMd2Run *s,
    Atari8MptMd2Player *player,Atari8MptPcm *audio,
    const Atari8MptMd2Tables *tables,const Atari8MptBassTable *bass,
    const Atari8MptMd2PlaySchedule *profile,
    Atari8MptMd2GuestRead read,void *context,Atari8MptMd2RunFrame *out);
#endif
