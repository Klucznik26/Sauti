#ifndef SAUTI_DECODER_RMT_H
#define SAUTI_DECODER_RMT_H
#include "sauti_decoder.h"
extern const SautiDecoderOps sauti_decoder_rmt_ops;
/* Zero-based selection. Only the known prefix is exposed for partial maps.
 * prepare opens a separate decoder borrowing the same immutable module. */
unsigned sauti_rmt_subsongs(const SautiDecoder *decoder,unsigned *selected);
int sauti_rmt_prepare(const SautiDecoder *decoder,unsigned index,SautiDecoder *out);
#endif
