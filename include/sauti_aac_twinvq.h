#ifndef SAUTI_AAC_TWINVQ_H
#define SAUTI_AAC_TWINVQ_H
/* TwinVQ (MPEG-4 Audio object type 7, ISO/IEC 14496-3 subpart 4), base layer: interleaved weighted vector quantisation of the MDCT spectrum with a Bark-scale envelope, an LPC
 * (LSP) spectral envelope, a harmonic (pitch) component, per-frame gain and band limiting; long term prediction (the version 1 LTP, long and short windows) and TNS work on the result and the
 * filter bank is the one of AAC.  One mode (the parameters do not depend on the bit rate): 1 or 2 channels, 8..96 kHz, 1024 or 960 lines.  The frame carries no mode header: the number of
 * bits per frame (= the length of the access unit) and the sampling frequency select the bandwidth.  Object type 7 is the default field order.  Object type 21 (ER TwinVQ) is selected
 * with sauti_aac_twinvq_set_er before the first frame: the same tools, the error-resilient field order, optional two byte-padded classes, and mono enhancement layers.  FEC of epConfig
 * 2/3 is not applied here.  The state and temporary frame workspace use the selected allocator.
 *
 * Output: interleaved float PCM (full scale +-1), `block` samples per channel and access unit. */
#include "sauti_aac_lc_frame.h"
#include "sauti_aac_ep.h"
#include "maktabasauti/maktabasauti.h"
#include <stddef.h>
#include <stdint.h>

/* Metadata only for ER TwinVQ (AOT 21), not protected or raw audio decoding.
 * Known indexed/explicit rates, mono/stereo, 1024/960 samples; no PCE, core
 * dependency or extensionFlag3. epConfig 0..3, including EP config and direct
 * mapping 1, are parsed. Reserved directMapping 0 returns -1.
 * bit_count is in BITS; *cursor can have any bit alignment. On success it
 * advances to bits, an absolute end position; core_bits ends just after
 * epConfig (start of EP config, when present). EP set/class arrays can be
 * extracted with sauti_aac_ep_config_parse starting there. protection is
 * zero when epConfig is 0/1. Trailing bits belong to the caller.
 * 1 parsed, 0 malformed/truncated/invalid arguments, -1 unsupported variant.
 * Cursor/output unchanged on failure. No allocation. Caller supplies
 * disjoint input, cursor and output. Public containers play epConfig 0 as one
 * access unit. Seekable MP4, including a fragmented file, also plays epConfig
 * 1 as two tracks. epConfig 2/3, layers and FEC stay on this metadata parser
 * and the internal decoder. */
typedef struct {
    unsigned rate_index,sample_rate,channels,frame_samples;
    unsigned extension,ep_config,direct_mapping;
    size_t start_bit,core_bits,bits;
    SautiAacEpConfig protection;
} SautiAacTwinVqErConfig;
int sauti_aac_twinvq_er_asc_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    SautiAacTwinVqErConfig *out);

typedef struct SautiAacTwinVq SautiAacTwinVq;

/* rate_index: ADTS sampling frequency index of the ASC; block: 1024 or 960; first_au_bytes: the length of the first access unit (selects the bandwidth for the whole stream, as the
 * reference decoder does).  NULL: unsupported parameters or no memory. */
SautiAacTwinVq *sauti_aac_twinvq_new(unsigned rate_index,unsigned channels,unsigned block,size_t first_au_bytes);
/* Same constructor, with an optional allocator. NULL selects libc.
 * Copies alloc/free/user; allocator->struct_size must include free.
 * The user context must outlive the state and all duplicates. Duplicates
 * use the same allocator. No realloc is required; free is never called
 * with NULL. Frame decoding uses one temporary allocation.
 * Optional reason distinguishes NO_MEMORY from invalid configuration. */
SautiAacTwinVq *sauti_aac_twinvq_new_with_allocator(unsigned rate_index,unsigned channels,unsigned block,size_t first_au_bytes,
    const maktabasauti_allocator_t *allocator,SautiAacReason *reason);
SautiAacTwinVq *sauti_aac_twinvq_dup(const SautiAacTwinVq *state);
/* ER TwinVQ (AOT 21). Set before the first frame. Ignored when state is NULL. */
void sauti_aac_twinvq_set_er(SautiAacTwinVq *state);
/* One layer of one frame. shape is NULL for a single buffer (AOT 7, or AOT 21 epConfig 0).
 * For epConfig 1, data is the class before the shape vectors and shape is the shape class.
 * Both classes are padded to a byte; the merged length is the one passed to the constructor. */
typedef struct {
    const uint8_t *data;
    size_t length;
    const uint8_t *shape;
    size_t shape_length;
} SautiAacTwinVqUnit;
/* Mono enhancement layer. frame_bytes is its merged frame (both classes together).
 * Layers are announced in order, before the frames that use them. 1 accepted, 0 refused.
 * A refusal leaves the announced layers unchanged. */
int sauti_aac_twinvq_add_layer(SautiAacTwinVq *state,size_t frame_bytes);
/* unit[0] is the base layer. nunits is at most one plus the number of announced layers.
 * 1 decoded, 0 failure. Atomic, including NO_MEMORY. pcm may be NULL (the state still advances). */
int sauti_aac_twinvq_decode_layers(SautiAacTwinVq *state,const SautiAacTwinVqUnit *unit,unsigned nunits,float *pcm,SautiAacReason *reason);
/* epConfig 1: merged base-frame size for which these two classes meet the syntax. 0 if none. */
size_t sauti_aac_twinvq_frame_bytes_classes(unsigned rate_index,unsigned channels,unsigned block,const uint8_t *esc0,size_t length0,const uint8_t *esc1,size_t length1);
/* Merged size of one enhancement layer. base_esc0 is the first byte of the base layer (window type). */
size_t sauti_aac_twinvq_layer_bytes_classes(const uint8_t *base_esc0,size_t length1);
void sauti_aac_twinvq_free(SautiAacTwinVq *state);
unsigned sauti_aac_twinvq_block(const SautiAacTwinVq *state);
unsigned sauti_aac_twinvq_channels(const SautiAacTwinVq *state);

/* One access unit -> PCM. 1 decoded, 0 failure (including NO_MEMORY in reason).
 * Atomic: on failure the state and `pcm` are unchanged. */
int sauti_aac_twinvq_decode(SautiAacTwinVq *state,const uint8_t *au,size_t length,float *pcm,SautiAacReason *reason);

/* The number of scalefactor bands of the coded range of a frame of the given window sequence (what the side information of the frame is sized by); for fixture generators. */
unsigned sauti_aac_twinvq_max_sfb(const SautiAacTwinVq *state,unsigned window_sequence);
/* Test hook: the spectra of the last decoded frame before long term prediction and TNS (doubles, `block` per channel), and its window sequence / shape. */
const double *sauti_aac_twinvq_last_spectrum(const SautiAacTwinVq *state,unsigned channel,unsigned *window_sequence,unsigned *window_shape);
#endif
