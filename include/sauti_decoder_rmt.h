#ifndef SAUTI_DECODER_RMT_H
#define SAUTI_DECODER_RMT_H
#include "sauti_decoder.h"
extern const SautiDecoderOps sauti_decoder_rmt_ops;
/* Inspect a failed open for RMX1 entries requiring explicit lines. */
int sauti_rmt_needs_map(const uint8_t *data,size_t size);
/* Zero-based selection. Only the known prefix is exposed for partial maps.
 * prepare opens a separate decoder borrowing the same immutable module. */
unsigned sauti_rmt_subsongs(const SautiDecoder *decoder,unsigned *selected);
int sauti_rmt_prepare(const SautiDecoder *decoder,unsigned index,SautiDecoder *out);
/* Optional external song order. Use the complete v0/v1 music segment
 * or one member of a packed single-segment v1 file (inclusive addresses).
 * For v2 use the same full music segment throughout. The SDK validates
 * the complete line list against RMX1 SONGS and indexes TIME by map entry.
 * The decoder copies the list (1..256 entries). A zero duration keeps the
 * normal duration policy. Entries are opened on selection, so an invalid
 * target leaves the current stream intact. The audio layout must match. */
typedef struct {
    uint16_t first,last;
    uint8_t line;
    uint32_t duration_ms;
} SautiRmtSong;
/* On success out borrows data and owns a copy of the map. */
int sauti_rmt_open_map(const uint8_t *data,size_t size,const SautiRmtSong *songs,
                       unsigned count,unsigned selected,SautiDecoder *out);
int sauti_rmt_prepare_map(const SautiDecoder *decoder,const SautiRmtSong *songs,
                          unsigned count,unsigned selected,SautiDecoder *out);
/* NUL-terminated .rmtmap, up to 256 CRLF rows and an optional profile=
 * header. Opens entry zero. No header preserves the current profile on
 * prepare and uses the default on initial open. Optional rmt.* driver
 * lines follow the profile and replace any prior map's tuning. Switching
 * songs or timing preserves the driver. Failure leaves out intact. */
#define SAUTI_RMT_DRIVER_CAPACITY 10240u
#define SAUTI_RMT_MAP_CAPACITY (256u*26u+22u+SAUTI_RMT_DRIVER_CAPACITY+1u)
int sauti_rmt_open_map_text(const uint8_t *data,size_t size,const char *text,SautiDecoder *out);
int sauti_rmt_prepare_map_text(const SautiDecoder *decoder,const char *text,SautiDecoder *out);
/* Stable display label, NULL outside RMT. A profile change prepares
 * a fresh stream at the beginning of the same subsong. */
const char *sauti_rmt_profile(const SautiDecoder *decoder);
int sauti_rmt_prepare_next_profile(const SautiDecoder *decoder,SautiDecoder *out);
/* Returns zero on cancellation or failure. Callback must not reenter. */
int sauti_rmt_seek_interruptible(SautiDecoder *decoder,uint64_t frame,
                                 int (*cancel)(void *),void *user);
#endif
