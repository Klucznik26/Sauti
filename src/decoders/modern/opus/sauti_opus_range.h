#ifndef SAUTI_OPUS_RANGE_H
#define SAUTI_OPUS_RANGE_H
/* Range decoder of Opus (RFC 6716 section 4.1): a byte oriented arithmetic decoder that reads symbols from the front of the frame and raw bits from the back.  It is the same for the
 * SILK and CELT layers.  Reading past the end of the frame yields zero bytes (the normative behaviour); `error` is set when a value is out of range.
 * Bodies are NASM (`sauti_opus_range.asm`); C glue is allocators only. PORTABLE=1 uses src/portable/sauti_opus_range_portable.c. */
#include <stddef.h>
#include <stdint.h>

/* Memory of the decoder objects: a host allocator (all memory of a MaktabaSauti module goes through the host).  alloc returns zeroed or unzeroed memory (the user zeroes); NULL members select malloc/free. */
typedef struct {
    void *(*alloc)(void *user,size_t size);
    void (*release)(void *user,void *ptr);
    void *user;
} SautiOpusMem;
void *sauti_opus_mem_zalloc(const SautiOpusMem *mem,size_t size);
void sauti_opus_mem_free(const SautiOpusMem *mem,void *ptr);

typedef struct {
    const uint8_t *buf;
    uint32_t storage;
    uint32_t end_offs;
    uint32_t end_window;
    int nend_bits;
    int nbits_total;
    uint32_t offs;
    uint32_t rng;
    uint32_t val;
    uint32_t ext;
    int rem;
    int error;
} SautiOpusRange;

void sauti_opus_range_init(SautiOpusRange *rd,const uint8_t *buf,uint32_t size);
unsigned sauti_opus_range_decode(SautiOpusRange *rd,unsigned total);
unsigned sauti_opus_range_decode_bin(SautiOpusRange *rd,unsigned bits);
void sauti_opus_range_update(SautiOpusRange *rd,unsigned low,unsigned high,unsigned total);
int sauti_opus_range_bit_logp(SautiOpusRange *rd,unsigned logp);
/* Inverse cumulative distribution tables: icdf[k] = (total - cumulative frequency up to and including symbol k), total = 1<<ftb, the last entry 0. */
int sauti_opus_range_icdf(SautiOpusRange *rd,const uint8_t *icdf,unsigned ftb);
int sauti_opus_range_icdf16(SautiOpusRange *rd,const uint16_t *icdf,unsigned ftb);
uint32_t sauti_opus_range_uint(SautiOpusRange *rd,uint32_t total);
uint32_t sauti_opus_range_bits(SautiOpusRange *rd,unsigned bits);
/* Bits consumed so far: whole bits, and in 1/8 bit units. */
int sauti_opus_range_tell(const SautiOpusRange *rd);
uint32_t sauti_opus_range_tell_frac(const SautiOpusRange *rd);
#endif
