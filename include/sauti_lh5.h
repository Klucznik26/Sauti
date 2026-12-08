#ifndef SAUTI_LH5_H
#define SAUTI_LH5_H
#include <stddef.h>
#include <stdint.h>
/* Raw -lh5- payload, not the LHA container. Caller supplies separate buffers.
 * Returns 1 on exact output length, 0 on invalid/unsupported data.
 * Output is undefined after failure. Nonempty output only; limits 16/32 MiB. */
int sauti_lh5_decode(const uint8_t *src,size_t src_size,uint8_t *dst,size_t dst_size);
uint16_t sauti_lha_crc16(const uint8_t *data,size_t size);
#endif
