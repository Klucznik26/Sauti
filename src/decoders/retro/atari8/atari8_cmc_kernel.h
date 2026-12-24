#ifndef ATARI8_CMC_KERNEL_H
#define ATARI8_CMC_KERNEL_H
#include "atari8_cmc.h"
/* NASM x86-64 uses fixed offsets: voice bytes are checked here. */
typedef char Atari8CmcVoiceLayout[(sizeof(Atari8CmcVoice)==20 && offsetof(Atari8CmcVoice,first)==6 &&
    offsetof(Atari8CmcVoice,alternate)==8 && offsetof(Atari8CmcVoice,step)==10 &&
    offsetof(Atari8CmcVoice,volume)==11 && offsetof(Atari8CmcVoice,fade)==12 &&
    offsetof(Atari8CmcVoice,tick)==13 && offsetof(Atari8CmcVoice,envelope)==14 &&
    offsetof(Atari8CmcVoice,state)==15 && offsetof(Atari8CmcVoice,position)==16 &&
    offsetof(Atari8CmcVoice,wait)==17 && offsetof(Atari8CmcVoice,pattern)==18 &&
    offsetof(Atari8CmcVoice,number)==19 && offsetof(Atari8CmcPitch,bass)==256 &&
    offsetof(Atari8CmcPitch,wide)==512) ? 1 : -1];
/* Start a note (0..63). `block` is module + $94, at least 256 readable bytes. */
void sauti_cmc_note(Atari8CmcVoice *voice,const uint8_t *block,const Atari8CmcPitch *pitch,uint8_t note);
/* One pattern row. `memory` has 65536 bytes, `address` is the module address. */
void sauti_cmc_row(Atari8CmcVoice *voice,const uint8_t *memory,uint16_t address,const Atari8CmcPitch *pitch);
/* One envelope step. `block` is module + $130, at least 256 readable bytes.
 * Low byte: frequency, next byte: tone bits, bit 16: the alternate sound plays. */
uint32_t sauti_cmc_voice(Atari8CmcVoice *voice,const uint8_t *block);
/* Three voices of one chip to nine registers; `level` 0..15 is the side volume. */
void sauti_cmc_chip(Atari8CmcVoice voice[3],const uint8_t *block,uint8_t level,uint8_t registers[9]);
/* Side volume applied to a channel volume, both 0..15. */
uint8_t sauti_cmc_level(uint8_t level,uint8_t volume);
#endif
