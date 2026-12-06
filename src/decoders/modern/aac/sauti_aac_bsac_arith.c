/* BSAC Q14 range decoding. Integer state is local to each layer; source
 * limits and malformed models are checked before any caller state changes. */
#include "sauti_aac_bsac.h"
#define TOTAL 16384u
#define NORMAL_MIN (UINT32_C(1)<<29)
#define NORMAL_MAX (UINT32_C(1)<<30)

void sauti_aac_bsac_arith_init(SautiAacBsacArith *s) {
    if (s) { s->value=0; s->range=1; s->pending=30; }
}
static int prepare(const SautiAacBsacArith *s,const uint8_t *data,size_t bits,
    const size_t *cursor,SautiAacBsacArith *next,size_t *position,uint32_t *unit) {
    uint32_t input=0;
    if (!s || !data || !cursor || bits>SIZE_MAX-7u || *cursor>bits ||
        s->pending>30u || !s->range || s->range>(NORMAL_MAX>>s->pending) ||
        s->value>=s->range || s->pending>bits-*cursor) return 0;
    *next=*s;
    if ((s->range<<s->pending)<NORMAL_MIN) return 0;
    *position=*cursor;
    for (unsigned i=0;i<s->pending;i++,(*position)++)
        input=(input<<1)|((data[*position/8u]>>(7u-*position%8u))&1u);
    next->value=(s->value<<s->pending)|input;
    next->range=s->range<<s->pending;
    *unit=next->range>>14;
    return 1;
}
static int narrow(SautiAacBsacArith *s,uint32_t unit,unsigned low,unsigned high) {
    uint32_t base=unit*low, width=unit*(high-low);
    if (!width || s->value<base || s->value-base>=width) return 0;
    s->value-=base;
    s->range=width;
    s->pending=0;
    for (uint32_t threshold=NORMAL_MIN;s->range<threshold;threshold>>=1) s->pending++;
    return 1;
}
int sauti_aac_bsac_arith_symbol(SautiAacBsacArith *s,const uint8_t *data,
    size_t bits,size_t *cursor,const uint16_t *cdf,unsigned count,unsigned *symbol) {
    SautiAacBsacArith next;
    size_t position;
    uint32_t unit;
    unsigned upper=TOTAL, selected=0;
    if (!cdf || !symbol || !count || count>512u || cdf[count-1u]) return 0;
    for (unsigned i=0;i<count;i++) {
        if (cdf[i]>upper) return 0;
        upper=cdf[i];
    }
    if (!prepare(s,data,bits,cursor,&next,&position,&unit)) return 0;
    while (selected<count && next.value<unit*cdf[selected]) selected++;
    if (selected==count || !narrow(&next,unit,cdf[selected],selected?cdf[selected-1u]:TOTAL)) return 0;
    *s=next; *cursor=position; *symbol=selected;
    return 1;
}
int sauti_aac_bsac_arith_binary(SautiAacBsacArith *s,const uint8_t *data,
    size_t bits,size_t *cursor,unsigned frequency_zero,unsigned *symbol) {
    SautiAacBsacArith next;
    size_t position;
    uint32_t unit;
    unsigned selected;
    if (!symbol || frequency_zero>TOTAL || !prepare(s,data,bits,cursor,&next,&position,&unit)) return 0;
    selected=next.value>=unit*frequency_zero;
    if (!narrow(&next,unit,selected?frequency_zero:0u,selected?TOTAL:frequency_zero)) return 0;
    *s=next; *cursor=position; *symbol=selected;
    return 1;
}
