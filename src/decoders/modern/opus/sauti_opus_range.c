#include "sauti_opus_range.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Decoder bodies live in sauti_opus_range.asm (NASM) or
 * src/portable/sauti_opus_range_portable.c (PORTABLE=1 / MSan). */
_Static_assert(offsetof(SautiOpusRange, buf)==0, "buf");
_Static_assert(offsetof(SautiOpusRange, storage)==8, "storage");
_Static_assert(offsetof(SautiOpusRange, end_offs)==12, "end_offs");
_Static_assert(offsetof(SautiOpusRange, end_window)==16, "end_window");
_Static_assert(offsetof(SautiOpusRange, nend_bits)==20, "nend_bits");
_Static_assert(offsetof(SautiOpusRange, nbits_total)==24, "nbits_total");
_Static_assert(offsetof(SautiOpusRange, offs)==28, "offs");
_Static_assert(offsetof(SautiOpusRange, rng)==32, "rng");
_Static_assert(offsetof(SautiOpusRange, val)==36, "val");
_Static_assert(offsetof(SautiOpusRange, ext)==40, "ext");
_Static_assert(offsetof(SautiOpusRange, rem)==44, "rem");
_Static_assert(offsetof(SautiOpusRange, error)==48, "error");
_Static_assert(sizeof(SautiOpusRange)==56, "SautiOpusRange");

void *sauti_opus_mem_zalloc(const SautiOpusMem *mem,size_t size){
    void *p=mem&&mem->alloc?mem->alloc(mem->user,size?size:1):malloc(size?size:1);
    if(p)memset(p,0,size?size:1);
    return p;
}
void sauti_opus_mem_free(const SautiOpusMem *mem,void *ptr){
    if(!ptr)return;
    if(mem&&mem->release)mem->release(mem->user,ptr);else free(ptr);
}
