#ifndef ATARI8_MPT_STANDARD_H
#define ATARI8_MPT_STANDARD_H
#include "atari8_mpt_resident.h"
/* Paired-bass pitches of the original MPT 2.4 driver, all 256 readable bytes. */
void atari8_mpt_standard_bass(uint8_t low[256],uint8_t high[256]);
/* Its memory image at $0500 for the MD1/MD2 samplers, without program code. */
void atari8_mpt_standard_resident(uint8_t out[ATARI8_MPT_RESIDENT_SIZE]);
/* Module header check without any option; instruments are not followed. */
bool atari8_mpt_plain_module(const uint8_t *data,size_t size);
/* Zeroes pointers to instruments that were never saved in the file. */
void atari8_mpt_drop_outside_instruments(uint8_t *data,size_t size);
#endif
