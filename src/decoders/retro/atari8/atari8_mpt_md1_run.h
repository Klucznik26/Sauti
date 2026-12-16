#ifndef ATARI8_MPT_MD1_RUN_H
#define ATARI8_MPT_MD1_RUN_H
#include "atari8_mpt_md1_exec.h"
#include "atari8_mpt_memory.h"
#include "atari8_mpt_md1_play_pcm.h"
/* Private cold MPT 2.4 MD1 zero page. Initial low RAM $00..$EB is
 * immutable and owned. $EC..$FF is projected from completed native PLAY
 * and the live sampler; this does not model stack, driver code or I/O. */
typedef Atari8MptZeroPage Atari8MptMd1ZeroPage;
Atari8MptResult atari8_mpt_md1_zero_page_open(Atari8MptMd1ZeroPage *s,
    const uint8_t *initial_low_ram,uint16_t bank_header);
Atari8MptResult atari8_mpt_md1_zero_page_play(Atari8MptMd1ZeroPage *s,
    const Atari8MptMd1Player *player,const Atari8MptMd1PlayerFrame *frame);
bool atari8_mpt_md1_zero_page_read(const Atari8MptMd1ZeroPage *s,
    const Atari8MptMd1Exec *sampler,uint16_t address,uint8_t *out);
typedef struct {
    Atari8MptMd1Exec sampler;
    uint64_t next_play,period;
    bool music_stopped;
    bool stop_before_outer_rts; /* Logical STOP boundary; legacy default false. */
} Atari8MptMd1Run;
typedef struct {
    Atari8MptMd1ExecFrame instruction;
    Atari8MptMd1PlayFrame music;
    uint64_t entry_cycle,end_cycle;
    bool is_music;
} Atari8MptMd1RunFrame;
/* Private MD1 instruction-boundary callback grid and continuous PCM.
 * Call after native INIT 0/3/2/5, with drained mono audio at J7 entry.
 * first_play/scanlines define an explicit host profile; calls preserve CPU
 * sampler registers with the exec wrapper timing. A due request waits only
 * for completion of the current instruction (including pending RDY).
 * Deadlines stay on the original grid; overdue calls run before the next
 * sampler instruction. No pin-level IRQ or complete ASAP event-dispatch claim.
 * next queues one sampler instruction or complete wrapper/PLAY interval;
 * drain it before the next operation. template entry/interval/stall must be
 * zero; refresh and bank must match. Only this run owns the physical sampler:
 * do not use player_next_sample or the seven-checkpoint bridge concurrently.
 * Explicit STOP drains in-flight sampler code through K1 RTS by default.
 * stop_before_outer_rts selects logical EOF before that final RTS instead;
 * all prior sampler instructions/PCM must still be drained. Finite music
 * EOF only publishes sequence EOF and returns at the current checkpoint;
 * caller controls further sampler draining. Immutable inputs are borrowed.
 * Guest reads have the exec contract. Errors preserve all mutable objects
 * and output; objects/callback inputs must not alias. No seek/public adapter. */
Atari8MptResult atari8_mpt_md1_run_open(Atari8MptMd1Run *s,
    const Atari8MptBank *bank,uint16_t init,uint64_t entry,
    uint64_t first_play,unsigned scanlines,bool refresh);
/* Adopt a live instruction boundary without rebuilding registers, pending
 * WSYNC windows, sample cursors or flags. Same explicit host grid as open;
 * first_play must not precede entry. Both source and output are disjoint. */
Atari8MptResult atari8_mpt_md1_run_open_entry(Atari8MptMd1Run *s,
    const Atari8MptMd1Exec *entry,uint64_t first_play,unsigned scanlines);
Atari8MptResult atari8_mpt_md1_run_next(Atari8MptMd1Run *s,
    Atari8MptMd1Player *player,Atari8MptPcm *audio,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *profile,Atari8MptMd1GuestRead read,void *context,
    Atari8MptMd1RunFrame *out);
#endif
