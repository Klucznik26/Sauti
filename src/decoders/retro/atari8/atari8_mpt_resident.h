#ifndef ATARI8_MPT_RESIDENT_H
#define ATARI8_MPT_RESIDENT_H
#include "atari8_mpt_instrument.h"
#include "atari8_mpt_engine.h"
#include "atari8_mpt_control_clock.h"
#define ATARI8_MPT_RESIDENT_SIZE 0x920u
typedef struct {uint8_t bytes[ATARI8_MPT_RESIDENT_SIZE];uint16_t address;} Atari8MptResident;
/* Shared original MPT 2.4 resident layout. Explicit cold bytes, never a
 * bundled player or arbitrary-code interpreter. INIT 0/3/2/5 (MD1) or
 * 0/3/2/6 (MD2); d15 selects MD1's six NOP/WSYNC patch bytes. */
Atari8MptResult atari8_mpt_resident_open(Atari8MptResident *s,const uint8_t *cold,
    size_t size,uint16_t play,const Atari8MptSequence *fresh,bool d15);
/* Explicit cold INIT 0/3/2, BEFORE INIT 5/6. Keeps TYPSMP/KANSMP=0,
 * cold sampler instructions and INIT 2's saved X/start position. Same image
 * validation/ownership contract as open; no sampler, zero page or stack. */
Atari8MptResult atari8_mpt_resident_open_mode0(Atari8MptResident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptSequence *fresh);
/* Apply one successful completed mode-0 PLAY, including all four channels'
 * action operands, actual instrument pointers, owner and VOLSMP history.
 * before/after/frame/clock must represent the same successful call. */
Atari8MptResult atari8_mpt_resident_mode0_play(Atari8MptResident *s,
    const Atari8MptEngine *before,const Atari8MptEngine *after,
    const Atari8MptEngineFrame *frame,const Atari8MptControlClock *clock);
/* Complete cold INIT 5/6 from the mode-0 boundary; Y is explicitly zero.
 * Retains previous PLAY's resident data/VOLSMP, patches only INIT operands
 * and the selected sampler. x bit 0 selects MD1 D8/D15. Does not update ZP,
 * stack, CPU or audio. A failed operation preserves every byte. */
Atari8MptResult atari8_mpt_resident_mode0_sampler_init(Atari8MptResident *s,
    unsigned command,uint8_t x);
/* Same physical transition with explicit saved Y (ASAP retains Y=2 from
 * INIT 2). The legacy entry above keeps its declared Y=0 contract. */
Atari8MptResult atari8_mpt_resident_mode0_sampler_init_regs(Atari8MptResident *s,
    unsigned command,uint8_t x,uint8_t y);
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
