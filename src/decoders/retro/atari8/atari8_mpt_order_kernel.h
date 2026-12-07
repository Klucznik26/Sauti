#ifndef ATARI8_MPT_ORDER_KERNEL_H
#define ATARI8_MPT_ORDER_KERNEL_H
#include "atari8_mpt_pattern_kernel.h" /* Shared 11-byte voice layout. */
typedef char Atari8MptOrderResults[(ATARI8_MPT_UNSUPPORTED==2 && ATARI8_MPT_OUT_OF_RANGE==5) ? 1 : -1];
/* Resolve one channel's order, with io={position,stopped}. Position must be
 * 0..127; invalid input returns BAD_FORMAT. Logical bytes are checked first.
 * In padded saves an entry starting beyond physical bytes reads FF/FF;
 * a physically incomplete pair otherwise returns OUT_OF_RANGE. No reads
 * into another track. NULL data is allowed only if no byte is needed.
 * Normal success updates pattern/transpose/order_position, clears skip and
 * cursor, and commits io={resolved_position,0}. Stop changes ONLY io[1] to 1;
 * the caller then stops the whole sequence. Errors preserve channel AND io.
 * Per-call 128-bit visited set rejects cycles without elapsed music time.
 * Caller supplies valid distinct objects and immutable physical bytes.
 * SysV x86-64 NASM; portable C is fallback/reference. No allocation or I/O. */
Atari8MptResult sauti_mpt_order(Atari8MptChannel *s,const uint8_t *track,
    size_t physical,size_t logical,bool padded,uint8_t io[2]);
#endif
