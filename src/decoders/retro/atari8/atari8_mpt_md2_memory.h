#ifndef ATARI8_MPT_MD2_MEMORY_H
#define ATARI8_MPT_MD2_MEMORY_H
#include "atari8_mpt_md2_run.h"
#include "atari8_mpt_memory.h"
typedef Atari8MptZeroPage Atari8MptMd2ZeroPage;
/* Private MPT 2.4 MD2 zero page after fresh INIT 0/3/2/6. Copy the
 * explicit cold RAM image (NULL means a defined all-zero cold image).
 * Musical/executor initialization remains the caller's responsibility and
 * must agree with the supplied initial workspace.
 * Sampler-owned F8..FD are read from the current instruction executor,
 * so split pointer/fraction/page updates remain observable. FE/FF hold
 * the actual bank header address. No driver, stack, implicit whole RAM,
 * I/O, allocation or public decoder is provided. */
Atari8MptResult atari8_mpt_md2_zero_page_open(Atari8MptMd2ZeroPage *s,
    const uint8_t initial[256],uint16_t bank_header);
/* Apply only a successful completed PLAY frame, in chronological order.
 * Instrument channels 0/1 update zero page; sample channels 2/3 do not.
 * STOP retains all zero-page workspace except the last order pointer.
 * EOF/error calls must not apply a frame. Objects must be disjoint;
 * validation errors preserve the state. */
Atari8MptResult atari8_mpt_md2_zero_page_play(Atari8MptMd2ZeroPage *s,
    const Atari8MptMd2Player *player,const Atari8MptMd2PlayerFrame *frame);
/* Pure read at an instruction boundary; unknown addresses preserve *out.
 * The executor must match the PLAY history used to update this zero page. */
bool atari8_mpt_md2_zero_page_read(const Atari8MptMd2ZeroPage *s,
    const Atari8MptMd2Exec *sampler,uint16_t address,uint8_t *out);
#endif
