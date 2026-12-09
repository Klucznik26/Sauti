#ifndef SAUTI_YM_LHA_NATIVE_H
#define SAUTI_YM_LHA_NATIVE_H
#include <stddef.h>
#include <stdint.h>
/* Native, bounded single-member LHA reader for YM. Initial scope: level 0,
 * -lh5- (compressed) or -lh0- (stored), mandatory member CRC16.
 * 1 = recognized and valid header, 0 = not LHA, -1 = rejected LHA.
 * size() does not decompress. decode() additionally verifies the payload,
 * CRC16 and raw YM signature. Caller supplies separate output storage;
 * discard output after failure. The YM decoder validates the song itself. */
int sauti_ym_lha_size(const uint8_t *src,size_t src_size,size_t *raw_size);
int sauti_ym_lha_decode(const uint8_t *src,size_t src_size,uint8_t *dst,size_t dst_size);
#endif
