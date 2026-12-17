#ifndef MAKTABASAUTI_MPT_H
#define MAKTABASAUTI_MPT_H
#include "maktabasauti_codec.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Optional immutable guest memory for external MPT/MPD instruments in the
 * explicit MPT 2.4 profile. No memory, driver or implicit zero-fill supplied
 * by the library. Existing mpt.profile/variant/clock/bass options still apply.
 * Descriptor/resources/bytes remain alive and immutable for future opens.
 * Successful opens own copies of the module and these bytes: active streams
 * do not access resources again during read/reset/seek/close.
 * Window excludes zero page/stack and $D000..$D7FF, does not wrap at 64K,
 * and must not overlap the module, original driver [PLAY-3,PLAY-3+$920),
 * or supplied bass tables. Each external nonzero instrument pointer needs
 * 48 readable bytes in this window. Pattern/track pointers remain strict.
 * The built-in descriptor remains strict and uses no external memory. */
typedef struct {
    uint32_t struct_size;
    const uint8_t *instrument_data;
    size_t instrument_size;
    uint16_t instrument_address;
} maktabasauti_mpt_resources_t;
maktabasauti_result_t MAKTABASAUTI_CALL maktabasauti_mpt_codec_init(
    maktabasauti_codec_t *out,const maktabasauti_mpt_resources_t *resources);
#ifdef __cplusplus
}
#endif
#endif
