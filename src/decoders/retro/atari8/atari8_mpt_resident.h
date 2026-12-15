#ifndef ATARI8_MPT_RESIDENT_H
#define ATARI8_MPT_RESIDENT_H
#include "atari8_mpt_instrument.h"
#define ATARI8_MPT_RESIDENT_SIZE 0x920u
typedef struct {uint8_t bytes[ATARI8_MPT_RESIDENT_SIZE];uint16_t address;} Atari8MptResident;
/* Shared original MPT 2.4 resident layout. Explicit cold bytes, never a
 * bundled player or arbitrary-code interpreter. INIT 0/3/2/5 (MD1) or
 * 0/3/2/6 (MD2); d15 selects MD1's six NOP/WSYNC patch bytes. */
Atari8MptResult atari8_mpt_resident_open(Atari8MptResident *s,const uint8_t *cold,
    size_t size,uint16_t play,const Atari8MptSequence *fresh,bool d15);
/* Successful completed PLAY only. live describes the actual instrument
 * pointers, independently of sequence selection (MD1 sample ownership).
 * Objects must be disjoint; errors preserve the resident image. */
Atari8MptResult atari8_mpt_resident_play(Atari8MptResident *s,
    const Atari8MptSequence *before,const Atari8MptInstrument *before_instrument,
    const Atari8MptSequence *after,const Atari8MptInstrument *after_instrument,
    const Atari8MptSequenceFrame *control,const Atari8MptInstrumentFrame *registers,uint8_t live);
bool atari8_mpt_resident_read(const Atari8MptResident *s,uint16_t address,uint8_t *value);
/* Explicit preserving host profile, not inferred guest RAM. */
bool atari8_mpt_wrapper_read(uint16_t play,uint16_t wrapper,uint16_t address,uint8_t *value);
#endif
