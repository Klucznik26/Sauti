#ifndef SAUTI_AAC_EP_H
#define SAUTI_AAC_EP_H
/* MPEG-4 Audio EP primitives, ISO/IEC 14496-3:2001 with Cor.1:2002.
 * These do not reconstruct EP frames or enable protected audio. */
#include <stddef.h>
#include <stdint.h>
typedef struct {
    unsigned length_escape,rate_escape,crclen_escape,concatenate,fec_type;
    unsigned termination,interleave,optional,length_bits,length,rate,crc,output_order;
} SautiAacEpClass;
typedef struct { unsigned first_class,class_count,reordered; } SautiAacEpSet;
typedef struct {
    unsigned set_count,class_count,interleave,bit_stuffing,concatenated_frames;
    unsigned header_protection,header_rate,header_crc;
    unsigned rs_capability; /* compatibility member: always zero; removed by Cor.1 */
    size_t start_bit,bits; /* absolute positions, bits is the first bit AFTER the config */
} SautiAacEpConfig;
/* MSB-first input, ceil(bit_count/8) accessible bytes. Starts at *cursor.
 * Summary query: both arrays NULL, both capacities zero. Full extraction:
 * supply both arrays with capacities >= the queried counts. No allocation.
 * 1 success, 0 malformed/truncated/reserved field/insufficient capacity.
 * All outputs and cursor are unchanged on failure. Buffers must not overlap
 * one another or input; input must stay unchanged throughout the call.
 * Raw CRC/rate selectors and class output order are retained. This validates
 * syntax and local reserved values, not RS chains/optional-set expansion or
 * a codec's class-to-category mapping. Cor.1 removes the old 7-bit SRS tail;
 * parsing ends immediately after header protection parameters. */
int sauti_aac_ep_config_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    SautiAacEpConfig *out,SautiAacEpSet *sets,size_t set_capacity,
    SautiAacEpClass *classes,size_t class_capacity);
/* Static (escape=0, selector 0..18) or in-band (escape=1, selector 0..7)
 * CRC length signaling. 1 success, 0 invalid; output unchanged on failure. */
int sauti_aac_ep_crc_width(unsigned escape,unsigned selector,unsigned *width);
typedef struct { unsigned width;uint32_t remainder; } SautiAacEpCrc;
/* Widths 0..16,24,32. Zero init, MSB first, no reflection or final XOR.
 * remainder is raw R(M(x)*x^width). Invert its width bits for transmission
 * (Cor.1:2002); update itself does not apply the transmission inversion.
 * Width 0 disables CRC. Plain assignment snapshots/branches a context. */
int sauti_aac_ep_crc_init(SautiAacEpCrc *state,unsigned width);
/* Input has ceil(bit_count/8) bytes. Process [start,start+length), including
 * non-byte-aligned or discontiguous pieces. NULL data only for zero length.
 * Bounds/state validated before reading; state unchanged on failure. */
int sauti_aac_ep_crc_update(SautiAacEpCrc *state,const uint8_t *data,size_t bit_count,size_t start,size_t length);
/* Payload followed immediately by width inverted wire CRC bits (Cor.1:2002).
 * 1 means a complete check
 * was performed, setting *valid to 0/1; 0 means invalid args/truncation and
 * leaves *valid unchanged. Width 0 succeeds with valid=1 (no detection).
 * These are CRC primitives: an EP frame parser must omit CRC for empty
 * classes and apply the frame layout and code-length recommendations. */
int sauti_aac_ep_crc_verify(const uint8_t *data,size_t bit_count,size_t start,size_t payload_bits,unsigned width,int *valid);
/* Basic header FEC for 1..16 information bits: threefold repetition (1..2),
 * shortened BCH(7,4), BCH(15,7), Golay(23,12), BCH(31,16).
 * Does not handle SRCPC (>16), interleaving, or a complete EP header.
 * Returns total packed codeword length and correction radius (1,1,2,3,3).
 * For repetition the radius is PER information bit, not for the whole field.
 * 1 success, 0 invalid arguments; outputs unchanged on failure, distinct
 * output objects required. */
int sauti_aac_ep_header_code(unsigned information_bits,unsigned *code_bits,unsigned *radius);
/* Packed MSB-first systematic codeword: information above parity, omitted
 * leading information bits zero. Bits above the codeword must be zero.
 * Repetition parity: two adjacent copies of each information bit, in the
 * same order as the information. For 2 bits the layout is ab|aabb.
 * 1 decoded; 0 no codeword within the radius; -1 invalid arguments.
 * On success writes information and number of corrected bits. Otherwise
 * both outputs remain unchanged. No allocation or mutable shared state.
 * Repetition corrects one error per triplet and reports the total (0..2).
 * Errors BEYOND the radius can miscorrect to another valid codeword;
 * success does not prove that the transmitted information was recovered. */
int sauti_aac_ep_header_decode(unsigned information_bits,uint32_t codeword,
    uint32_t *information,unsigned *corrected_bits);
/* Read one packed header field (information then parity) from MSB-first
 * input with ceil(bit_count/8) accessible bytes. Begins at *cursor; accepts
 * any bit alignment. Same result codes as decode; -1 also means truncation.
 * Cursor and both results change only on success. Output objects must be
 * distinct and must not overlap input. This performs no deinterleaving,
 * set selection or class interpretation. Zero-width fields must be omitted
 * by the caller; this function accepts only 1..16 information bits. */
int sauti_aac_ep_header_read(const uint8_t *data,size_t bit_count,size_t *cursor,
    unsigned information_bits,uint32_t *information,unsigned *corrected_bits);
typedef struct {
    unsigned source_class; /* absolute index in the configuration class array */
    unsigned information_bits,until_end,rate,crc_bits;
    unsigned fec_type; /* 0 SRCPC, 1 RS end/independent, 2 RS continued */
} SautiAacEpFrameClass;
typedef struct {
    unsigned expanded_set_count,set_index,source_set,class_count;
    unsigned stuffing_bits,corrected_bits;
    size_t start_bit,bits; /* bits is the absolute position AFTER the header */
} SautiAacEpFrameHeader;
/* Decode ep_header(), including choice_of_pred and class_attrib protection.
 * Configuration and arrays come from config_parse; capacities describe their
 * accessible elements. Optional classes expand lazily in Cor.1:2002 order:
 * all present first; local set-index bit k suppresses optional class k.
 * Npred=ceil(log2(expanded count)); a single set has no selection bits.
 * Supported: interleave=0, <=65536 expanded sets, <=16 bits
 * in each protected part, SRCPC/RS classes, including reordering.
 * Every reordered set must specify a permutation of 0..class_count-1.
 * Results follow encoded attribute/payload traversal: class_output_order[j]
 * with absent optional classes omitted. source_class retains the original
 * configuration index; no payload is moved into audio-decoder output order.
 * rate is the SRCPC index 0..24 (denominator=8+rate) for fec_type=0,
 * or RS correctable bytes 0..127 for fec_type=1/2. crc_bits is the
 * resolved width. until_end leaves information_bits=0 for later resolution.
 * Known RS information lengths must be byte-aligned. Each RS chain in
 * processing order consists of zero or more type-2 classes followed by
 * type 1, all with equal resolved rates. Invalid active chains return 0.
 * This reads no class payload or trailing stuffing and performs no SRCPC/RS.
 * 1 success; 0 truncated/uncorrectable/invalid in-band header; -1 invalid
 * arguments/configuration/capacity; -2 unsupported variant. Every failure
 * preserves cursor, header and output array. Outputs must not overlap any
 * inputs or each other; inputs must stay stable. No allocation.
 * Summary query: frame_classes=NULL and frame_capacity=0. Full extraction:
 * frame_capacity >= resulting header.class_count (at most 63).
 * Like header_decode, successful FEC may miscorrect beyond its capability. */
int sauti_aac_ep_frame_header_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpFrameHeader *header,
    SautiAacEpFrameClass *frame_classes,size_t frame_capacity);
/* Correct ONE shortened MPEG-4 EP RS word, in place. GF(256), primitive
 * x^8+x^4+x^3+x^2+1, roots alpha^1..alpha^(2*capability).
 * Wire layout: m data bytes then 2*capability parity bytes; lowest polynomial
 * coefficient is first in BOTH sections (Cor.1:2002, 1.8.4.7). Omitted zeros
 * pad the END of the information to 255-2*capability bytes.
 * capability 1..127: 2*capability < length <=255. capability 0 disables
 * checking and accepts length 0..255 (NULL word only if length=0).
 * 1 valid/corrected; 0 no acceptable correction found; -1 invalid arguments.
 * On success writes corrected_bytes (0..capability). Every failure preserves
 * the entire word and corrected_bytes. Output must not overlap word.
 * No allocation, shared mutable state, erasure input or class splitting.
 * Beyond capability, errors can miscorrect to another valid word; success
 * is not a guarantee of recovering the original. Class CRC is separate.
 * For multipart classes, collect each part with its parity first: the wire
 * stores ALL class data before the parity sections of successive parts. */
int sauti_aac_ep_rs_decode(uint8_t *word,size_t length,unsigned capability,unsigned *corrected_bytes);
/* Multipart RS class layout: data then successive parts' parity sections.
 * Each data part has at most 255-2*capability bytes. capability=0 disables
 * parity; empty classes have no parts/parity for any valid capability.
 * 1 success, 0 invalid capability/pointers/size overflow; both distinct
 * outputs unchanged on failure. No buffers are accessed. */
int sauti_aac_ep_rs_class_layout(size_t data_bytes,unsigned capability,size_t *wire_bytes,size_t *parts);
/* Correct a complete deinterleaved RS class (or concatenated RS group), using
 * its known data length and layout above. wire_bytes must match exactly.
 * Caller supplies scratch_capacity >= wire_bytes; used scratch, wire, and
 * corrected_bytes must not overlap. No internal allocation. Scratch may be
 * modified on failure; wire and corrected_bytes change ONLY on success.
 * Empty/disabled classes need no scratch and succeed with zero corrections.
 * 1 success, 0 uncorrectable part, -1 bad arguments/size/overlap/capacity.
 * Reports total changed data AND parity bytes across all parts. Same
 * beyond-capability miscorrection limits as rs_decode, per part. Does not
 * interpret an EP header, check class CRC, deinterleave or split BSAC frames. */
int sauti_aac_ep_rs_class_decode(uint8_t *wire,size_t wire_bytes,size_t data_bytes,
    unsigned capability,uint8_t *scratch,size_t scratch_capacity,size_t *corrected_bytes);
#endif
