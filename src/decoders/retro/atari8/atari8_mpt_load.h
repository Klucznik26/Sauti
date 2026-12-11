#ifndef ATARI8_MPT_LOAD_H
#define ATARI8_MPT_LOAD_H
#include "atari8_mpt.h"
typedef struct {
    uint16_t module_address,module_end,bank_address;
    uint8_t bank_page;
    size_t module_file_size,bank_file_size,synthesized_track_bytes;
    bool has_bank,normalized_tracks;
} Atari8MptLoadPlan;
/* Private standard MPT 2.4 memory placement. Parsed immutable images are
 * borrowed. Reserve $0000..$0EFF for the driver/workspace and $D000..$FFFF
 * for I/O/ROM; module starts at >=$1000. A sample header precedes its page-
 * aligned data by 32 bytes. Keep original addresses when safe, otherwise
 * rebase the module to $1000 and/or place the bank low or below $D000.
 * Includes bank trailing bytes in collision checks; no module/bank overlaps.
 * MPT/MPD require no bank; MD1 D8/D15 and MD2 D8 retain bind's validation.
 * No allocation, I/O, guest RAM initialization or audio execution. */
Atari8MptResult atari8_mpt_load_plan(const Atari8Mpt *module,
    const Atari8MptBank *bank,Atari8MptLoadPlan *out);
/* Produce a canonical single-segment file at an explicit new address.
 * Instrument/pattern aliases and nulls are retained. Historical equal-size
 * track saves are compacted to logical track lengths; missing logical track
 * bytes are FF-filled as in ASAP's native-module transfer. This is format
 * normalization, not an audio/driver validity claim. Bank copies preserve
 * trailing bytes. Inputs must be parsed views of complete original images.
 * Exact in-place operation or disjoint destination/input is supported;
 * partial overlap is rejected. All validation precedes mutation, so errors
 * preserve the destination and written count. Views/output/count must not
 * otherwise alias. Caller reparses successful copies to own their views. */
Atari8MptResult atari8_mpt_module_image(const Atari8Mpt *source,uint16_t address,
    uint8_t *destination,size_t capacity,size_t *written);
Atari8MptResult atari8_mpt_bank_image(const Atari8MptBank *source,uint8_t first_page,
    uint8_t *destination,size_t capacity,size_t *written);
/* Physical read from complete canonical file images at the plan's addresses.
 * Module payload excludes its six-byte file header. The complete bank image
 * includes its 32-byte sample header and trailing input bytes. Images remain
 * immutable/borrowed and must contain the plan's stated sizes. Reject range
 * wrap, overlap, missing images and holes without modifying *value. No CPU,
 * zero page, implicit RAM, stack or I/O model is added here. */
bool atari8_mpt_image_read(const Atari8MptLoadPlan *plan,
    const uint8_t *module_image,const uint8_t *bank_image,
    uint16_t address,uint8_t *value);
/* Internal LE word kernel. Nulls remain zero; nonzero words add delta
 * modulo 65536. The caller validates the actual relocation range. */
void sauti_mpt_relocate_words(uint8_t *words,size_t count,uint16_t delta);
#endif
