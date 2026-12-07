#ifndef ATARI8_MPT_PATTERN_KERNEL_H
#define ATARI8_MPT_PATTERN_KERNEL_H
#include "atari8_mpt_sequence.h"
#include <stddef.h>
typedef char Atari8MptPatternLayout[(sizeof(Atari8MptChannel)==11 &&
    offsetof(Atari8MptChannel,pattern)==0 && offsetof(Atari8MptChannel,transpose)==1 &&
    offsetof(Atari8MptChannel,order_position)==2 && offsetof(Atari8MptChannel,instrument)==3 &&
    offsetof(Atari8MptChannel,note)==4 && offsetof(Atari8MptChannel,pitch)==5 &&
    offsetof(Atari8MptChannel,attenuation)==6 && offsetof(Atari8MptChannel,spacing)==7 &&
    offsetof(Atari8MptChannel,skip)==8 && offsetof(Atari8MptChannel,offset)==9 &&
    offsetof(Atari8MptChannel,instrument_selected)==10 &&
    ATARI8_MPT_OK==0 && ATARI8_MPT_BAD_FORMAT==1 && ATARI8_MPT_LIMIT==3 &&
    ATARI8_MPT_EVENT_NOTE==1 && ATARI8_MPT_EVENT_INSTRUMENT==2 && ATARI8_MPT_EVENT_VOLUME==4 &&
    ATARI8_MPT_EVENT_SPACING==8 && ATARI8_MPT_EVENT_TEMPO==16 &&
    ATARI8_MPT_EVENT_BREAK==32 && ATARI8_MPT_EVENT_NO_NOTE==64) ? 1 : -1];
/* Checked MPT 2.4 pattern row. globals is exactly {row,timer,tempo}.
 * Caller supplies distinct valid channel/globals/flags and immutable pattern
 * bytes through the module end (not the next pattern pointer). NULL pattern
 * means absent: OK with no changes. Reads at most 256 tokens using a byte
 * cursor; bounds failure or an unterminated chain changes no caller state.
 * Existing flag bits are retained. Does not advance skip/row or execute
 * instruments, sample triggers, order jumps or bus timing. SysV x86-64 NASM;
 * the portable C equivalent is also the differential-test reference. */
Atari8MptResult sauti_mpt_pattern(Atari8MptChannel *s,const uint8_t *pattern,
    size_t available,uint8_t globals[3],uint8_t rows,uint8_t *flags);
#endif
