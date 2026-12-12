#ifndef ATARI8_MPT_MD2_RESIDENT_H
#define ATARI8_MPT_MD2_RESIDENT_H
#include "atari8_mpt_md2_run.h"
#define ATARI8_MPT_MD2_RESIDENT_SIZE 0x920u
typedef struct {uint8_t bytes[ATARI8_MPT_MD2_RESIDENT_SIZE];uint16_t address;} Atari8MptMd2Resident;
/* Private original MPT 2.4 resident-memory profile, not a CPU interpreter.
 * Supply the explicit cold image [PLAY-3, PLAY-3+$920), including declared
 * initial workspace. No driver binary/tables are bundled or synthesized.
 * The profile must have the original instruction/data layout, relocated as
 * a whole. A basic entry signature is checked, not arbitrary-code validity.
 * Copies inputs, applies fresh INIT 0/3/2/6 changes for an initialized MD2
 * player with zero calls. Module/bank/CPU initialization is still external.
 * Exact in-place image input is allowed; other objects must be disjoint.
 * Errors preserve state. This adds neither allocation nor a public ABI. */
Atari8MptResult atari8_mpt_md2_resident_open(Atari8MptMd2Resident *s,
    const uint8_t *cold,size_t size,uint16_t play_address,const Atari8MptMd2Player *fresh);
/* Apply only a successful completed PLAY, in chronological order. Caller
 * stages this with the player, stack, zero page and PCM. STOP clears the
 * original resident workspace, retaining code patches/table data. */
Atari8MptResult atari8_mpt_md2_resident_play(Atari8MptMd2Resident *s,
    const Atari8MptMd2Player *before,const Atari8MptMd2Player *after,
    const Atari8MptMd2PlayerFrame *frame);
/* Pure physical read. Instruction-owned sampler patches are overlaid from
 * the current executor, including partially written increment/opcodes.
 * Unknown addresses or mismatched code preserve *value. No fallback RAM. */
bool atari8_mpt_md2_resident_read(const Atari8MptMd2Resident *s,
    const Atari8MptMd2Exec *sampler,uint16_t address,uint8_t *value);
#endif
