/* CELT decoder of Opus, float arithmetic, written from RFC 6716 section 4.3 and the structure of the reference decoder (libopus 1.5.2, BSD-3-Clause; only the constant tables come
 * from it, see sauti_opus_tables.c and docs/POCHODZENIE_DANYCH.md).  Standard mode only: 48 kHz, frames of 120 << lm samples, 21 bands. */
#include "sauti_opus_celt.h"
#include <stddef.h>

#define NBANDS 21
#define OVERLAP 120
#define MAX_LM 3
#define DECODE_BUFFER 2048

typedef struct {float r,i;} Cx;

typedef struct {
    unsigned n4;
    float *trig;
    Cx *tw;
} MdctSize;

struct SautiOpusCelt {
    SautiOpusMem mem_alloc;
    int has_mem;
    unsigned channels;
    int start,end;
    uint32_t rng;
    int postfilter_period,postfilter_period_old,postfilter_tapset,postfilter_tapset_old;
    float postfilter_gain,postfilter_gain_old;
    float preemph_mem[2];
    int loss_duration,skip_plc,last_pitch_index,prefilter_and_fold;
    float old_band_e[2*NBANDS],old_log_e[2*NBANDS],old_log_e2[2*NBANDS],background_log_e[2*NBANDS];
    float window[OVERLAP];
    MdctSize mdct[MAX_LM+1];
    float mem[2][DECODE_BUFFER+OVERLAP];
    float lpc[2][24];
};

_Static_assert(sizeof(MdctSize)==24,"MdctSize");
_Static_assert(offsetof(struct SautiOpusCelt,has_mem)==24,"has_mem");
_Static_assert(offsetof(struct SautiOpusCelt,channels)==28,"channels");
_Static_assert(offsetof(struct SautiOpusCelt,rng)==40,"rng");
_Static_assert(offsetof(struct SautiOpusCelt,preemph_mem)==68,"preemph");
_Static_assert(offsetof(struct SautiOpusCelt,old_log_e)==260,"old_log_e");
_Static_assert(offsetof(struct SautiOpusCelt,old_log_e2)==428,"old_log_e2");
_Static_assert(offsetof(struct SautiOpusCelt,window)==764,"window");
_Static_assert(offsetof(struct SautiOpusCelt,mdct)==1248,"mdct");
_Static_assert(offsetof(struct SautiOpusCelt,mem)==1344,"mem");
_Static_assert(offsetof(struct SautiOpusCelt,lpc)==18688,"lpc");
_Static_assert(sizeof(struct SautiOpusCelt)==18880,"SautiOpusCelt");

/* BandCtx / SplitCtx layout is the NASM ABI for quant_band*. */
typedef struct {
    int i,intensity,spread,tf_change,disable_inv;
    SautiOpusRange *rd;
    int32_t remaining_bits;
    uint32_t seed;
} BandCtx;
typedef struct {int inv,imid,iside,delta,itheta,qalloc;} SplitCtx;
_Static_assert(offsetof(BandCtx,i)==0,"BandCtx.i");
_Static_assert(offsetof(BandCtx,intensity)==4,"BandCtx.intensity");
_Static_assert(offsetof(BandCtx,disable_inv)==16,"BandCtx.disable_inv");
_Static_assert(offsetof(BandCtx,rd)==24,"BandCtx.rd");
_Static_assert(offsetof(BandCtx,remaining_bits)==32,"BandCtx.remaining_bits");
_Static_assert(offsetof(BandCtx,seed)==36,"BandCtx.seed");
_Static_assert(sizeof(BandCtx)==40,"BandCtx");
_Static_assert(sizeof(SplitCtx)==24,"SplitCtx");

SautiOpusCelt *sauti_opus_celt_new_asm(unsigned channels,const SautiOpusMem *mem);
void sauti_opus_celt_free_asm(SautiOpusCelt *st);
void sauti_opus_celt_reset_asm(SautiOpusCelt *st);
const float *sauti_opus_celt_window_asm(const SautiOpusCelt *st);
int sauti_opus_celt_conceal_asm(SautiOpusCelt *st,int LM,float *pcm);
int sauti_opus_celt_decode_asm(SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int LM,unsigned stream_channels,float *pcm);

SautiOpusCelt *sauti_opus_celt_new(unsigned channels,const SautiOpusMem *mem){
    return sauti_opus_celt_new_asm(channels,mem);
}
void sauti_opus_celt_free(SautiOpusCelt *st){
    sauti_opus_celt_free_asm(st);
}
void sauti_opus_celt_reset(SautiOpusCelt *st){
    sauti_opus_celt_reset_asm(st);
}
const float *sauti_opus_celt_window(const SautiOpusCelt *st){
    return sauti_opus_celt_window_asm(st);
}
int sauti_opus_celt_conceal(SautiOpusCelt *st,int LM,float *pcm){
    return sauti_opus_celt_conceal_asm(st,LM,pcm);
}
int sauti_opus_celt_decode(SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int LM,unsigned stream_channels,float *pcm){
    return sauti_opus_celt_decode_asm(st,rd,len,start,end,LM,stream_channels,pcm);
}
