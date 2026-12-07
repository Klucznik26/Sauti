#ifndef SAUTI_AAC_EP_H
#define SAUTI_AAC_EP_H
/* MPEG-4 Audio EP primitives, ISO/IEC 14496-3:2001 with Cor.1:2002.
 * Protected audio integration remains separate from these primitives. */
#include <stddef.h>
#include <stdint.h>
/* Syntax classes are expanded by at most seven source frames before FEC. */
#define SAUTI_AAC_EP_MAX_SOURCE_CLASSES 63u
#define SAUTI_AAC_EP_MAX_CODING_CLASSES (7u*SAUTI_AAC_EP_MAX_SOURCE_CLASSES)
#define SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES (SAUTI_AAC_EP_MAX_CODING_CLASSES+2u)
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
 * Supported: interleave=0, <=65536 expanded sets, SRCPC/RS classes including
 * reordering. Class attributes <=16 bits use basic block codes; longer
 * attributes (up to 1326 bits) use terminated SRCPC, initial state/phase 0,
 * and CRC. Default is rate 8 (8/16), CRC-4; header_protection=1 selects
 * header_rate/header_crc instead. CRC is inverted on wire and checked after
 * Viterbi; ambiguous minima or CRC mismatch return 0. corrected_bits counts
 * coded-bit Hamming distance for SRCPC. Local buffers are bounded, no malloc.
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
/* Bit-length RS block with the zero alignment bits omitted on the wire
 * (ISO 14496-3:2001 1.8.4.7). data_bits includes any member CRC bits.
 * Layout returns exact transmitted bits and workspace (two encoded blocks).
 * 1 success, 0 invalid/overflow/overlapping layout outputs; outputs atomic. */
int sauti_aac_ep_rs_bits_layout(size_t data_bits,unsigned capability,
    size_t *wire_bits,size_t *scratch_bytes);
/* Read data bits then all parity octets at arbitrary MSB-first alignment.
 * Reinsert zero low bits of the final data octet before correction and
 * require them to remain zero afterwards. Output ceil(data_bits/8) bytes
 * with zero low padding. No header/CRC/interleave interpretation. No alloc.
 * Input, decoded, scratch, cursor and corrected_bytes must be disjoint.
 * Scratch may change on failure; all other outputs/input stay unchanged.
 * 1 success, 0 truncated/uncorrectable/nonzero restored padding, -1 bad
 * arguments/capacity/overflow. Empty blocks allow NULL buffers. */
int sauti_aac_ep_rs_bits_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t data_bits,unsigned capability,uint8_t *decoded,size_t decoded_capacity,
    uint8_t *scratch,size_t scratch_capacity,size_t *corrected_bytes);
typedef struct {
    SautiAacEpFrameHeader header;
    size_t end_bit,data_bytes,scratch_bytes,rs_groups,corrected_bytes,crc_checked;
    unsigned payload_checked;
} SautiAacEpRsFrame;
/* Decode one byte-length EP frame starting at *cursor in MSB-first input.
 * frame_bits is its exact length; bit_count includes accessible surroundings.
 * Start may have any bit alignment. Supported: block/SRCPC header, interleave=0,
 * one source frame, ONLY RS classes, optional sets,
 * reordering, joined RS groups, empty classes, and a final until_end class.
 * Resolves until_end by exact inversion of the final group's wire layout.
 * Output concatenates class information in ORIGINAL configuration order;
 * CRC/parity/stuffing are removed. CRC is checked after RS correction.
 * All CRC widths are accepted at capability 0 with no wire padding. With
 * positive capability, known-length groups may end in partial octets:
 * omitted zero bits are restored before RS and checked after correction.
 * Positive-capability until_end still requires a whole-octet group.
 * Class information remains byte-aligned. The mixed frame planner is shared.
 * Empty classes omit CRC even for other configured widths. This is class
 * data, not a decoded BSAC frame. crc_checked counts checked nonempty classes.
 * Query: payload=NULL, payload_capacity=0, scratch=NULL, scratch_capacity=0.
 * Returns requirements/header with payload_checked=0; checks header CRC,
 * but not RS payload/class CRC. Full decode: non-NULL payload (even for zero output), capacity
 * >=data_bytes, scratch capacity >=scratch_bytes; payload_checked=1 on success.
 * Scratch holds data_bytes + twice the largest encoded group. No allocation.
 * 1 success; 0 incomplete/malformed/uncorrectable frame; -1 invalid arguments,
 * overlap or capacity; -2 unsupported variant. Every failure preserves
 * cursor, result and payload; scratch may change. Success advances cursor
 * to end_bit. Used outputs/scratch must be disjoint from all inputs and each
 * other. Inputs stay immutable. Stuffing values are ignored, count checked.
 * RS beyond-capability miscorrections remain possible. No SRCPC decoding,
 * deinterleaving, codec-category mapping, audio synthesis or public epConfig
 * enablement is performed here. */
int sauti_aac_ep_rs_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpRsFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity);
typedef struct {
    size_t end_bit,coded_bits,distance;
    unsigned final_state,final_phase;
} SautiAacEpSrcpcResult;
/* Fixed-rate SRCPC coding block. rate=0..24 means 8/(8+rate); phase=0..7
 * selects the first column of the MSB-first puncturing period. terminated
 * 0/1 adds four state-dependent input tail bits when set. Information bits
 * may include CRC. This primitive allows an explicit zero-information flush;
 * an EP framer must OMIT coding altogether for empty classes.
 * Layout: 1 success, 0 bad arguments/overflow. Distinct outputs are atomic.
 * Scratch is ceil(information_bits/8) + 2*(information_bits+tail_bits).
 * SIZE_MAX coded bits is reserved for the metric's unreachable sentinel. */
int sauti_aac_ep_srcpc_layout(size_t information_bits,unsigned rate,unsigned phase,
    unsigned terminated,size_t *coded_bits,size_t *scratch_bytes);
/* Hard-decision, minimum-Hamming-distance Viterbi decode of one fixed-rate
 * block. initial_state 0..15 packs m1 in bit 0 through m4 in bit 3; use 0
 * at the start of a new SRC encoding. A terminated block ends in state 0.
 * Input starts at *cursor, MSB first, with any bit alignment. Output is packed
 * MSB first, tail removed, unused final output bits zero. Scratch is supplied
 * by the caller; no allocation. final_phase includes the four tail steps.
 * 1 unique minimum found; 0 ambiguous minimum; -1 invalid/truncated/capacity
 * or overlapping used buffers. Every failure preserves cursor, result and
 * output; scratch may change. distance counts mismatched TRANSMITTED bits,
 * not corrected information bits or a guaranteed error-correction radius.
 * Outputs/scratch must be disjoint from input and each other. NULL input is
 * accepted only for bit_count=0; NULL output/scratch only for zero used sizes.
 * Does not check CRC, deinterleave, change rates at class boundaries, carry
 * competing paths across blocks, or integrate protected BSAC playback. */
int sauti_aac_ep_srcpc_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t information_bits,unsigned rate,unsigned phase,unsigned initial_state,unsigned terminated,
    uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity,
    SautiAacEpSrcpcResult *result);
typedef struct {
    size_t information_bits; /* includes any class CRC supplied by the framer */
    unsigned rate,terminated;
} SautiAacEpSrcpcSegment;
typedef struct {
    size_t information_bits,coded_bits,scratch_bytes;
    unsigned final_rate,final_phase;
} SautiAacEpSrcpcSequenceLayout;
typedef struct {
    SautiAacEpSrcpcResult block;
    unsigned final_rate;
} SautiAacEpSrcpcSequenceResult;
/* Up to SAUTI_AAC_EP_MAX_CODING_CLASSES (441) coding segments. Empty segments are omitted INCLUDING their tail.
 * initial_rate applies to the partial period starting at phase. A segment's
 * rate becomes effective only at column 0; until then the old mask is used.
 * The phase runs continuously, including tails; termination zeroes registers
 * without resetting this explicit puncturing schedule. Layout returns 1/0,
 * writes only on success and must not overlap segment metadata. NULL
 * segments is allowed only for segment_count=0; input metadata stays stable. */
int sauti_aac_ep_srcpc_sequence_layout(const SautiAacEpSrcpcSegment *segments,size_t segment_count,
    unsigned initial_rate,unsigned phase,SautiAacEpSrcpcSequenceLayout *layout);
/* Joint Viterbi over ALL segments, retaining competing paths at boundaries.
 * Concatenates information bits, removes all tails, zeroes final byte padding.
 * Same 1/0/-1 and atomicity rules as srcpc_decode; additionally used outputs
 * and scratch must not overlap segment metadata. Does not verify class CRC
 * or decode a complete EP frame. block.distance covers the entire sequence.
 * final_rate reports the last effective mask, which may differ from the last
 * requested rate if no new period began within that segment. */
int sauti_aac_ep_srcpc_sequence_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    const SautiAacEpSrcpcSegment *segments,size_t segment_count,unsigned initial_rate,unsigned phase,
    unsigned initial_state,uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity,
    SautiAacEpSrcpcSequenceResult *result);
typedef struct {
    SautiAacEpFrameHeader header;
    size_t end_bit,information_bits,data_bytes,scratch_bytes,coded_bits,distance,crc_checked;
    unsigned payload_checked,final_state,final_rate,final_phase;
} SautiAacEpSrcpcFrame;
/* Complete noninterleaved, single-source-frame EP variant with ONLY SRCPC
 * classes. Reads header, forms a joint sequence including class CRC, resolves
 * final until_end by exact inversion of its coded size, decodes and checks
 * CRC, then returns information bits in ORIGINAL configuration order.
 * Output is MSB-first with zero final padding; all CRC/tails/stuffing removed.
 * Every CRC width 0..16/24/32 is supported, including nonbyte information.
 * Empty classes omit CRC and tail, regardless of termination flag.
 * Query/full conventions and 1/0/-1/-2 results match rs_frame_decode. Query
 * checks header but not payload/CRC; payload_checked=0. Full requires a
 * non-NULL payload and caller scratch, publishes only after all checks.
 * Every failure preserves cursor, result and payload; scratch may change.
 * Input/metadata and used outputs/workspace must be disjoint and stable.
 * Frame length is a multiple of eight, start alignment arbitrary. Coding
 * starts at state/phase 0, using sequence_decode's explicit continuous phase.
 * No allocation, RS mixing, deinterleaving, source-frame concatenation,
 * codec-category mapping, audio synthesis or public epConfig enablement. */
int sauti_aac_ep_srcpc_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpSrcpcFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity);
typedef struct {
    SautiAacEpFrameHeader header;
    size_t end_bit,information_bits,data_bytes,scratch_bytes;
    size_t srcpc_coded_bits,srcpc_distance,rs_groups,corrected_bytes,crc_checked;
    unsigned payload_checked,final_state,final_rate,final_phase;
} SautiAacEpFrame;
/* Noninterleaved, single-source-frame EP, including mixed SRCPC and RS.
 * Classes appear on the wire in header processing order; RS type 2 chains
 * end at type 1. SRCPC classes form ONE joint sequence, omitting intervening
 * RS groups from its state/continuous puncturing schedule. Empty classes
 * omit CRC/FEC/tails. RS information must be byte-aligned. RS capability 0
 * supports any CRC width without wire padding. Positive-capability groups
 * with known lengths may omit final zero alignment bits; the same bit-RS
 * core restores/checks these bits. Positive-capability until_end groups
 * still require whole octets. Member CRCs may cross octet boundaries.
 * All CRC widths are supported for SRCPC. Final until_end is solved exactly
 * for either FEC. Output contains information in original configuration
 * order, MSB first, with zero padding of the final byte.
 * Query/full, atomicity, overlap and 1/0/-1/-2 rules match the dedicated
 * framers. Query validates header/layout, not payload/CRC; full requires a
 * non-NULL payload even when empty. No allocation; scratch may change on
 * failure. SRCPC starts at state/phase 0, with the explicit sequence API
 * schedule. No interleaving, source concatenation, codec mapping or public
 * epConfig enablement; external protected-PCM conformance remains untested. */
int sauti_aac_ep_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity);
/* One BIT-oriented recursive interleaver stage, ISO 1.8.4.8.1. X fills
 * the ragged matrix in row order; Y fills its remaining cells in column
 * order; the transmitted stream is read by columns. width is in bits,
 * nonzero, and may exceed the total length. x_bits+y_bits may be zero.
 * Produces separate packed MSB-first X/Y, with zero final byte padding.
 * No allocation/workspace. 1 success, 0 truncated input, -1 bad arguments,
 * size overflow, capacity or overlap. Failure preserves cursor and outputs.
 * Used outputs/cursor cannot overlap input or each other; NULL buffers are
 * allowed only for zero used sizes. This is not the RS octet placement
 * variant, a mode-1/2 frame planner, FEC or audio decoding. */
int sauti_aac_ep_interleave_split(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t x_bits,size_t y_bits,size_t width,
    uint8_t *x,size_t x_capacity,uint8_t *y,size_t y_capacity);
typedef struct { size_t x_bits,width; } SautiAacEpInterleaveStage;
/* Up to SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES (443) BIT stages, listed from outermost to innermost. At each stage
 * take X and recursively split the remaining Y. Output concatenates all X
 * streams followed by the final Y, bitwise, MSB first, zero final padding.
 * The caller supplies stage lengths/widths, not an EP config. No FEC/CRC,
 * mode planning, RS byte placement or automatic header extraction.
 * Layout returns 1/0, writes only on success, and cannot overlap metadata.
 * Workspace is 3*ceil(total_bits/8): staged output plus two alternating Y
 * buffers. All sizes are checked; a zero-stage schedule is the identity. */
int sauti_aac_ep_interleave_layout(size_t total_bits,const SautiAacEpInterleaveStage *stages,
    size_t stage_count,size_t *scratch_bytes);
/* Same 1/0/-1 and atomicity rules as split. Full output/cursor/used workspace
 * must be disjoint from input, stage metadata and each other. Workspace may
 * change on failure; output and cursor remain untouched. */
int sauti_aac_ep_interleave_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t total_bits,const SautiAacEpInterleaveStage *stages,size_t stage_count,
    uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity);
/* RS octet placement of a single recursive interleaver stage. The first
 * eight rows of column b contain the MSB-first bits of X byte b; remaining
 * cells contain Y in column order. Width equals x_bytes, total bits are
 * 8*x_bytes+y_bits. Empty X is omitted (identity Y), not a zero-width matrix.
 * Same 1/0/-1, capacity, overlap and atomicity rules as bit split, no workspace.
 * This handles whole octets only; no omitted padding of nonbyte RS symbols,
 * no FEC/CRC and no automatic frame planning. */
int sauti_aac_ep_interleave_rs_split(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t x_bytes,size_t y_bits,uint8_t *x,size_t x_capacity,uint8_t *y,size_t y_capacity);
/* Mixed BIT/RS-octet schedule. rs_columns points to stage_count flags 0/1;
 * NULL means all bit stages. A flagged stage requires x_bits divisible by
 * eight and width=x_bits/8, or width=1 for empty X (omitted). Bit widths keep
 * their original semantics. Stage order, output, workspace and result codes
 * match the bit APIs. Layout is atomic and its output must not overlap
 * stages/flags. Decode outputs/cursor/used workspace must also be disjoint
 * from flags. No allocation, FEC, header parsing or EP mode-1/2 planning. */
int sauti_aac_ep_interleave_mixed_layout(size_t total_bits,const SautiAacEpInterleaveStage *stages,
    const uint8_t *rs_columns,size_t stage_count,size_t *scratch_bytes);
int sauti_aac_ep_interleave_mixed_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t total_bits,const SautiAacEpInterleaveStage *stages,const uint8_t *rs_columns,size_t stage_count,
    uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity);
typedef struct {
    SautiAacEpFrameHeader header;
    size_t end_bit,header_bits,body_bits,body_bytes,class_bits,scratch_bytes;
} SautiAacEpInterleavedHeader;
/* Header layers of interleave modes 1/2, given the exact byte-length frame
 * (frame_bits is a multiple of eight; input start may be unaligned). Undo
 * choice-of-set interleaving, correct it, then undo/correct class attributes
 * using the selected optional/reordered set. Block header matrix width is
 * the codeword length; SRCPC attributes use width 28. Existing FEC/CRC and
 * class validation rules apply. Does NOT deinterleave or decode class data.
 * body is the remaining Y after BOTH header layers, INCLUDING trailing
 * stuffing; class_bits excludes that stuffing. header_bits is the sum of
 * coded header lengths, and header.bits=start_bit+header_bits is a LOGICAL
 * flat-header position, not a physical boundary in the interleaved input.
 * Success advances cursor to end_bit (the whole frame is consumed).
 * Query: body=NULL, body_capacity=0; scratch is still REQUIRED. The same
 * scratch requirement applies to query/full: twice frame_bits/8 bytes.
 * Scratch may change on any failure. All other outputs/cursor are atomic.
 * Full: non-NULL body even for empty output, capacity >= body_bytes; packed
 * MSB-first with zero final padding. Optional frame_classes query is NULL/0.
 * All used outputs/workspace must be disjoint from input/config/sets/classes
 * and each other; the body span checked is its supplied capacity, and
 * the class-array span checked is min(capacity,63) elements.
 * Layout returns 1/0; parse returns 1 success, 0 bad/truncated/FEC/CRC header,
 * -1 bad arguments/config/capacity/overlap, -2 unsupported variant. No heap,
 * class FEC/CRC, until_end resolution, frame concatenation or audio mapping. */
int sauti_aac_ep_interleaved_header_layout(size_t frame_bits,size_t *scratch_bytes);
int sauti_aac_ep_interleaved_header_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t frame_bits,const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpInterleavedHeader *result,
    SautiAacEpFrameClass *frame_classes,size_t frame_capacity,
    uint8_t *body,size_t body_capacity,uint8_t *scratch,size_t scratch_capacity);
typedef struct {
    SautiAacEpFrame frame;
    size_t query_scratch_bytes;
} SautiAacEpInterleavedFrame;
/* Complete interleave MODE 1/2 frame, single source frame, SRCPC and RS
 * classes/groups. Resolves lengths (including final until_end), derives all
 * bit/RS interleaver stages, then uses the shared mixed-FEC/CRC payload decoder.
 * RS type-2 chains form one encoded RS block for interleaving.
 * Mode 2 requires the same interleave switch for all members of each RS
 * group; mixed controls return -2. Mode 2 honors switches 0 (outside), 1 (class
 * width), 2 (width 28, SRCPC only), and 3 (concatenated inside the layers).
 * RS/CRC alignment follows frame_decode. RS octet matrices (mode 1 or
 * mode-2 switch 1) additionally require whole-octet encoded groups, even
 * at capability 0. Mode-2 switches 0/3 allow bit-length capability-0 groups.
 * Empty classes emit no FEC/tails and no interleaving step.
 * Layout returns 1/0 and supplies the minimum QUERY workspace: 3*frame_bits/8,
 * frame_bits a multiple of eight. Query requires that workspace and uses
 * payload=NULL/capacity=0; it checks the header/layout, not class FEC/CRC.
 * Query's frame.scratch_bytes is the workspace required for full decoding,
 * including header buffers, derived interleaving and payload FEC. Full needs
 * a non-NULL payload even for empty output, capacity >= frame.data_bytes.
 * Result output is MSB-first in original class order; CRC/tails/stuffing are
 * stripped and final byte padding zeroed. Same 1/0/-1/-2 and atomicity rules
 * as frame_decode, except scratch is required for query too. Scratch may
 * change on failure; result/payload/cursor are unchanged. Supplied payload
 * and scratch capacity spans must be disjoint from all inputs and outputs.
 * Success advances cursor to frame.end_bit; frame.header.bits is the logical
 * flat-header position documented by interleaved_header_parse. No heap,
 * source-frame concatenation, BSAC category mapping or epConfig enablement. */
int sauti_aac_ep_interleaved_frame_layout(size_t frame_bits,size_t *query_scratch_bytes);
int sauti_aac_ep_interleaved_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t frame_bits,const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpInterleavedFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity);
typedef struct {
    SautiAacEpFrame frame;
    size_t source_frame_bits,source_frame_bytes;
    unsigned source_frames,expanded_classes;
} SautiAacEpConcatFrame;
/* EP containing 2..7 source frames, using one selected static
 * set for all frames. No length/rate/CRC escapes are permitted in ANY set;
 * violation returns -1. concatenate=1 protects all copies of a class with
 * one CRC/FEC, concatenate=0 protects each copy independently. Up to 441
 * restructured coding classes (63 source classes x 7 frames). RS chains are
 * supported when ALL active members have concatenate=1; chains containing
 * independent copies return -2. Mode 2 also requires a common interleave
 * switch throughout each RS group. Modes 0/1/2 are supported; existing
 * RS/CRC alignment rules of frame_decode/interleaved_frame_decode apply.
 * Bounded C99 VLAs hold metadata on the stack, proportional to the
 * active coding-class count; payload/FEC data stays in caller workspace.
 * After FEC/CRC, output is in source-frame order, each frame byte-aligned
 * with zero padding, classes in original configuration order. Each frame
 * has source_frame_bits information bits and source_frame_bytes bytes.
 * Noninterleaved known-length RS groups support omitted final zero bits;
 * nonbyte positive-capability groups with interleaving remain unsupported.
 * frame.data_bytes includes padding separately for every source frame;
 * frame.information_bits counts only information. header describes original
 * classes; expanded_classes is the number of restructured coding classes.
 * Mode-0 query/full conventions match frame_decode (NULL/0 buffers for query).
 * Modes 1/2 query requires payload=NULL/0 AND scratch >=3*frame_bits/8.
 * concat_frame_layout reports the minimum query scratch (0 for mode 0);
 * query frame.scratch_bytes reports the full decode requirement.
 * Query validates header/layout, not class FEC/CRC. Full requires non-NULL
 * payload even when empty. Scratch includes staged class-major output and
 * FEC workspace; no heap. On failure only scratch may change. Supplied
 * capacity spans must be disjoint from all inputs and outputs. No source
 * codec/category mapping, PCM synthesis or public epConfig enablement. */
int sauti_aac_ep_concat_frame_layout(size_t frame_bits,unsigned interleave,size_t *query_scratch_bytes);
int sauti_aac_ep_concat_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpConcatFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity);
#endif
