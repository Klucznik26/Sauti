#ifndef ATARI8_MPT_KERNELS_H
#define ATARI8_MPT_KERNELS_H
#include "atari8_mpt_instrument.h"
#include <stddef.h>
/* Byte-only shared layout: assert every NASM field and the complete extent. */
typedef char Atari8MptFrequencyLayout[(sizeof(Atari8MptFrequency)==9 &&
    offsetof(Atari8MptFrequency,frequency)==0 && offsetof(Atari8MptFrequency,pitch)==1 &&
    offsetof(Atari8MptFrequency,amount)==2 && offsetof(Atari8MptFrequency,phase)==3 &&
    offsetof(Atari8MptFrequency,offset)==4 && offsetof(Atari8MptFrequency,delay)==5 &&
    offsetof(Atari8MptFrequency,bank)==6 && offsetof(Atari8MptFrequency,mode)==7 &&
    offsetof(Atari8MptFrequency,transpose_phase)==8) ? 1 : -1];
/* Valid internal state: mode 0..7, bank 0/64/128/192; 256 borrowed bytes.
 * SysV x86-64 NASM by default, C only for PORTABLE=1/other architectures. */
void sauti_mpt_modulate(Atari8MptFrequency *s,const uint8_t tables[256],uint8_t call);
/* action 1..7 in command bits 0..7, parameter in bits 8..15; ch 0..3.
 * Returns this action's extra AUDCTL bits. RANDOM must be supplied by the
 * checked caller for action 7. Modulation counters remain unchanged. */
uint8_t sauti_mpt_action(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint16_t command,unsigned ch,uint8_t random);
/* Fixed instrument bytes 32/33 in setup low/high bytes. The checked caller
 * reads module bytes before entering ASM. All cached note parameters reset. */
void sauti_mpt_note(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint16_t setup);
/* One validated transpose byte, then delay/modulation. Regular CZEST+2 uses
 * the raw wrapped pitch OR bank, deliberately without a six-bit pitch mask. */
void sauti_mpt_transpose(Atari8MptFrequency *s,const uint8_t tables[256],
    uint8_t base,uint8_t transpose,uint8_t call);
/* Read-only source state; return a coupled channel's byte, including the
 * original SEC ADC carry-in. The checked caller stores it in channel +2. */
uint8_t sauti_mpt_filter(const Atari8MptFrequency *s,const uint8_t tables[256],uint8_t parameter);
/* Advance the settled shared RANDOM shift register without waveform clocks.
 * shared is 17 bits; mode 0=running long, 1=running short, 2=Init held.
 * Selection/feedback pipeline and first-clock reset delay must be settled
 * by the checked caller. Exact affine jump, O(log clocks), constant scratch.
 * No allocation, mutable tables, CPU extensions or physical power-up claim. */
uint32_t sauti_mpt_random_jump(uint32_t shared,uint64_t clocks,unsigned mode);
#endif
