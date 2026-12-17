#ifndef ATARI8_MPT_H
#define ATARI8_MPT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    ATARI8_MPT_MPT, ATARI8_MPT_MPD, ATARI8_MPT_MD1, ATARI8_MPT_MD2,
    ATARI8_MPT_D8, ATARI8_MPT_D15
} Atari8MptVariant;
typedef enum {
    ATARI8_MPT_OK=0, ATARI8_MPT_BAD_FORMAT, ATARI8_MPT_UNSUPPORTED,
    ATARI8_MPT_LIMIT, ATARI8_MPT_NEEDS_SAMPLES, ATARI8_MPT_OUT_OF_RANGE,
    ATARI8_MPT_EOF
} Atari8MptResult;
typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t address;
} Atari8MptSpan;
/* Explicit immutable guest bytes, not a zero-fill/repair policy. */
typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t address;
} Atari8MptInstrumentMemory;
typedef struct {
    const uint8_t *data; size_t size;
    Atari8MptVariant variant;
    uint16_t load_address,end_address,call_scanlines;
    uint8_t pattern_rows,tempo,sample_channels;
    bool padded_tracks;
    size_t data_bias; /* Extra physical bytes from historical padded-track save. */
    const uint8_t *frequency_tables; /* Four 64-byte lookup banks from the module. */
    Atari8MptSpan tracks[4],instruments[32],patterns[64];
    size_t track_length[4]; /* Logical bytes, excluding historical save padding. */
    Atari8MptInstrumentMemory instrument_memory; /* Optional borrowed external instrument bytes. */
} Atari8Mpt;
typedef struct {
    Atari8MptVariant variant;
    unsigned count;
    uint8_t first_page;
    size_t trailing_bytes;
    Atari8MptSpan samples[16]; /* Packed 4-bit values, two per byte. */
} Atari8MptBank;
typedef struct {
    Atari8Mpt module;
    Atari8MptBank bank;
    bool has_bank;
} Atari8MptBundle;

/* Layout foundation, not a PCM player or an effect/instrument validator.
 * Inputs are borrowed immutable images. Success does not establish that
 * all track commands/instruments can be played. Variant is explicit:
 * MPT/MPD/MD1/MD2 are not reliably distinguishable by content alone.
 * Failed operations leave output unchanged. No allocation or file I/O. */
Atari8MptResult atari8_mpt_variant(const char *extension,Atari8MptVariant *out);
Atari8MptResult atari8_mpt_parse(const uint8_t *data,size_t size,
    Atari8MptVariant variant,Atari8Mpt *out);
/* Opt-in MPT/MPD only. External instrument pointers require >=48 bytes in
 * this immutable borrowed window. Module bytes/pointers remain unchanged.
 * Window must exclude zero page/stack, I/O and the complete module image;
 * the player additionally rejects overlap with its original driver layout.
 * Pattern/track pointers retain strict validation. No relocation or owner
 * is supplied for this view: caller keeps module and memory alive through
 * playback/reset/seek. NULL memory is exactly the legacy strict parser. */
Atari8MptResult atari8_mpt_parse_instruments(const uint8_t *data,size_t size,
    Atari8MptVariant variant,const Atari8MptInstrumentMemory *memory,Atari8Mpt *out);
/* Full readable instrument suffix, not merely its next-pointer span.
 * Also checks the source view before exposing a byte count. */
size_t atari8_mpt_instrument_available(const Atari8Mpt *module,unsigned instrument);
Atari8MptResult atari8_mpt_bank_parse(const uint8_t *data,size_t size,
    Atari8MptVariant variant,Atari8MptBank *out);
/* D8/D15 are bank components of this family, not new replay families.
 * MD1 requires D8 or D15; MD2 requires D8. MPT/MPD take no sample bank.
 * Only pair compatibility is checked; sample-trigger semantics are pending. */
Atari8MptResult atari8_mpt_bind(const Atari8Mpt *module,const Atari8MptBank *bank,
    Atari8MptBundle *out);
/* Bounded raw track entry. Do not yet interpret the two bytes as effects. */
Atari8MptResult atari8_mpt_track_entry(const Atari8Mpt *module,unsigned channel,
    unsigned position,uint8_t *pattern,uint8_t *argument);
/* Structural entry points in track order. This does not measure duration,
 * validate pattern execution or infer a restart point. Output is atomic. */
typedef struct {
    unsigned count;
    uint8_t positions[128];
} Atari8MptSongs;
Atari8MptResult atari8_mpt_songs(const Atari8Mpt *module,Atari8MptSongs *out);
/* Original CZEST lookup: bank 0..3, pitch wraps to six bits. This is the
 * module's raw frequency byte, not an inferred tuning or a rendered note. */
Atari8MptResult atari8_mpt_frequency(const Atari8Mpt *module,unsigned bank,
    uint8_t pitch,uint8_t *frequency);
#endif
