#ifndef ATARI8_MPT_MD1_RESIDENT_H
#define ATARI8_MPT_MD1_RESIDENT_H
#include "atari8_mpt_md1_run.h"
#include "atari8_mpt_resident.h"
#define ATARI8_MPT_MD1_RESIDENT_SIZE ATARI8_MPT_RESIDENT_SIZE
typedef Atari8MptResident Atari8MptMd1Resident;
/* Explicit original MPT 2.4 cold image [PLAY-3, PLAY-3+$920), relocated
 * as a whole; no player/tables are bundled or executed. Copies the image
 * and applies fresh INIT 0/3/2/5 for a zero-call initialized MD1 player.
 * D8/D15 determines six patch bytes. Entry signature is checked, not
 * arbitrary binary-code validity. Exact in-place cold input is allowed. */
Atari8MptResult atari8_mpt_md1_resident_open(Atari8MptMd1Resident *s,const uint8_t *cold,
    size_t size,uint16_t play,const Atari8MptMd1Player *fresh);
/* Apply with the player, zero page, stack and PCM in one staged commit. */
Atari8MptResult atari8_mpt_md1_resident_play(Atari8MptMd1Resident *s,
    const Atari8MptMd1Player *before,const Atari8MptMd1Player *after,const Atari8MptMd1PlayerFrame *frame);
/* Current instruction-owned WSKSMP/CZYSMP/TYPSMP overlaid from sampler.
 * Unknown/mismatched addresses preserve *value. No implicit RAM. */
bool atari8_mpt_md1_resident_read(const Atari8MptMd1Resident *s,
    const Atari8MptMd1Exec *sampler,uint16_t address,uint8_t *value);
#endif
