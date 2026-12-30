#ifndef MAKTABASAUTI_MD2_H
#define MAKTABASAUTI_MD2_H
#include "maktabasauti_codec.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Explicit original-MPT-2.4 MD2 resources for a custom codec registry.
 * No driver/sample file is supplied by the library. resident is the 2336-byte
 * cold original layout beginning at PLAY-3, already relocated for play_address.
 * bank is the complete D8 file (including its 32-byte header and trailing data).
 * Optional low_ram contains exactly 236 bytes for cold $00..$EB; otherwise zero.
 * Descriptor, resources and referenced bytes must remain immutable and alive
 * for future open calls. Each successful open owns copies: active decoders no
 * longer access resources/user_data, including on reset/seek. The descriptor
 * itself must outlive the registry and its decoders as required by the registry.
 * No implicit subsongs, loop count, sample-bank lookup or default profile. */
typedef struct maktabasauti_md2_resources {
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
} maktabasauti_md2_resources_t;
/* Fill an application-owned descriptor named "md2-experimental". Register it
 * using maktabasauti_registry_add and select codec="md2-experimental" on open.
 * Validation errors leave *descriptor unchanged. No allocation or binary-code
 * execution. Initializer validates shape, not all original profile semantics;
 * open additionally validates module/bank/profile and memory placement.
 * Options: mpt.clock=pal|ntsc (required); sample_rate/mpt.sample_rate=8000..192000,
 * mpt.start_position=0..127, mpt.call_limit=1..1000000 (default 30000),
 * mpt.subsong=0..127 selects a structural entry index instead of
 * mpt.start_position; supplying both is invalid. Tags mpt.songs,
 * mpt.subsong and mpt.start_position are owned numeric metadata. A raw
 * interior position has no subsong index. Unsupported discovery leaves
 * raw-position playback available, with unavailable count/index tags.
 * mpt.seek_limit_seconds (default 600), mpt.end=strict|track0, loop=off.
 * mpt.startup=legacy|framed (default legacy). Framed requires resources
 * wrapper_address=$D200 and first_play_delay=0; scanlines still supplies the
 * explicit period anchored to the frame origin after three full INIT frames.
 * It retains first PLAY/INIT PCM and ends STOP before the outer RTS.
 * Reads at $0200..$FFFF use cleared backing memory after loaded images,
 * dynamic overlays and modeled device reads, including when the idle
 * percussion pointer crosses $D000. This profile has no system ROM.
 * Legacy requires its wrapper below PLAY-3 and retains its prior behavior.
 * No struct layout/version change; older callers keep the same default.
 * Refresh timing, nonlinear POKEY mix and DC blocking are enabled. The grid
 * scanlines/delay is explicit: this is not the complete ASAP dispatcher. */
MAKTABASAUTI_API maktabasauti_result_t MAKTABASAUTI_CALL maktabasauti_md2_codec_init(
    maktabasauti_codec_t *descriptor,const maktabasauti_md2_resources_t *resources);
#ifdef __cplusplus
}
#endif
#endif
