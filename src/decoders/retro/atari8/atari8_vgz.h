#ifndef ATARI8_VGZ_H
#define ATARI8_VGZ_H
#include <stddef.h>
#include <stdint.h>
typedef enum { ATARI8_VGZ_OK=0,ATARI8_VGZ_BAD_FORMAT,ATARI8_VGZ_TRUNCATED,ATARI8_VGZ_LIMIT } Atari8VgzResult;
#define ATARI8_VGZ_WORKSPACE 32768u
/* RFC 1951/1952 gzip, including concatenated members. Caller-owned 32 KiB
 * window; no allocation or zlib dependency. NULL output/capacity 0 validates
 * and counts, still checking history, CRC32, FHCRC and each member's ISIZE.
 * Limit applies to combined output. On error written stays unchanged, while
 * workspace/output may change. All used input/output/work ranges disjoint.
 * Strict member framing: no trailing junk/zero padding after final member. */
Atari8VgzResult atari8_vgz_decode(const uint8_t *data,size_t size,
    uint8_t *out,size_t capacity,size_t limit,uint8_t *work,size_t work_size,size_t *written);
/* Private overlapping DEFLATE match kernel. Validated cursor <32768,
 * distance 1..32768 and count 3..258. Window writes wrap at 32 KiB. */
void sauti_vgz_match(uint8_t *window,size_t cursor,size_t distance,size_t count);
#endif
