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
    unsigned header_protection,header_rate,header_crc,rs_capability;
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
 * a codec's class-to-category mapping. Includes mandatory 7-bit SRS field. */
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
/* Basic cyclic header FEC for 3..16 information bits: shortened BCH(7,4),
 * BCH(15,7), Golay(23,12), BCH(31,16). Does not handle repetition (1..2),
 * SRCPC (>16), interleaving, or reading a complete EP header.
 * Returns total packed codeword length and correction radius (1,2,3,3).
 * 1 success, 0 invalid arguments; outputs unchanged on failure, distinct
 * output objects required. */
int sauti_aac_ep_header_code(unsigned information_bits,unsigned *code_bits,unsigned *radius);
/* Packed MSB-first systematic codeword: information above parity, omitted
 * leading information bits zero. Bits above the codeword must be zero.
 * 1 decoded; 0 no codeword within the radius; -1 invalid arguments.
 * On success writes information and number of corrected bits. Otherwise
 * both outputs remain unchanged. No allocation or mutable shared state.
 * Errors BEYOND the radius can miscorrect to another valid codeword;
 * success does not prove that the transmitted information was recovered. */
int sauti_aac_ep_header_decode(unsigned information_bits,uint32_t codeword,
    uint32_t *information,unsigned *corrected_bits);
#endif
