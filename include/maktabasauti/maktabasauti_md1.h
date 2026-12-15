#ifndef MAKTABASAUTI_MD1_H
#define MAKTABASAUTI_MD1_H
#include "maktabasauti_codec.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Explicit original-MPT-2.4 MD1 resources for a custom codec registry.
 * No driver/sample file is supplied by the library. resident is the 2336-byte
 * cold original layout beginning at PLAY-3, already relocated for play_address.
 * bank is the complete D8 or D15 file (including its 32-byte header and trailing data).
 * Optional low_ram contains exactly 236 bytes for cold $00..$EB; otherwise zero.
 * Descriptor, resources and referenced bytes must remain immutable and alive
 * for future open calls. Each successful open owns copies: active decoders no
 * longer access resources/user_data, including on reset/seek. The descriptor
 * itself must outlive the registry and its decoders as required by the registry.
 * Owned zero page, stack, resident, wrapper and canonical module/bank bytes
 * supply memory reads. Other RAM/I/O reads return unsupported; this strict
 * profile does not invent a complete cold machine image. No external memory
 * callback is needed or accepted by this adapter.
 * No implicit subsongs, loop count, sample-bank lookup or default profile. */
typedef struct maktabasauti_md1_resources {
    uint32_t struct_size;
    const uint8_t *resident;
    size_t resident_size;
    const uint8_t *bank;
    size_t bank_size;
    const uint8_t *low_ram;
    size_t low_ram_size;
    uint16_t play_address,wrapper_address;
    uint32_t scanlines;
    uint64_t first_play_delay;
    uint32_t bank_format; /* Required: 8 (D8) or 15 (D15), never inferred. */
} maktabasauti_md1_resources_t;
/* Fill an application-owned descriptor named "md1-experimental". Register it
 * using maktabasauti_registry_add and select codec="md1-experimental" on open.
 * Validation errors leave *descriptor unchanged. No allocation or binary-code
 * execution. Initializer validates shape, not all original profile semantics;
 * open additionally validates module/bank/profile and memory placement.
 * Options: mpt.clock=pal|ntsc (required); sample_rate/mpt.sample_rate=8000..192000,
 * mpt.start_position=0..127, mpt.call_limit=1..1000000 (default 30000),
 * mpt.seek_limit_seconds (default 600), mpt.end=strict|track0, loop=off.
 * Refresh timing, nonlinear POKEY mix and DC blocking are enabled. The grid
 * scanlines/delay is explicit: this is not the complete ASAP dispatcher. */
MAKTABASAUTI_API maktabasauti_result_t MAKTABASAUTI_CALL maktabasauti_md1_codec_init(
    maktabasauti_codec_t *descriptor,const maktabasauti_md1_resources_t *resources);
#ifdef __cplusplus
}
#endif
#endif
