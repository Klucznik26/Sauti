/* C equivalent of sauti_opus_celt_decode.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define OVERLAP 120
#define MAX_LM 3
#define MAX_N (SHORT_MDCT<<MAX_LM)
#define DECODE_BUFFER 2048
#define BITRES 3
#define COMB_MINPERIOD 15
#define SPREAD_NORMAL 2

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

static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}
static int band_width(int i){return sauti_opus_eband5ms[i+1]-sauti_opus_eband5ms[i];}

void sauti_opus_celt_unquant_coarse_asm(int start,int end,float *old,int intra,SautiOpusRange *rd,int C,int LM);
void sauti_opus_celt_unquant_fine_asm(int start,int end,float *old,const int *fine_quant,SautiOpusRange *rd,int C);
void sauti_opus_celt_unquant_finalise_asm(int start,int end,float *old,const int *fine_quant,const int *fine_priority,int bits_left,SautiOpusRange *rd,int C);
int sauti_opus_celt_compute_allocation_asm(int start,int end,const int *offsets,const int *cap,int alloc_trim,int *intensity,int *dual_stereo,int32_t total,int32_t *balance_out,
                                           int *pulses,int *ebits,int *fine_priority,int C,int LM,SautiOpusRange *rd);
void sauti_opus_celt_tf_decode_asm(int start,int end,int isTransient,int *tf_res,int LM,SautiOpusRange *rd);
void sauti_opus_celt_quant_all_bands_asm(int start,int end,float *X_,float *Y_,uint8_t *collapse_masks,const int *pulses,int shortBlocks,int spread,int dual_stereo,int intensity,
                            const int *tf_res,int32_t total_bits,int32_t balance,SautiOpusRange *rd,int LM,int codedBands,uint32_t *seed,int disable_inv);
void sauti_opus_celt_anti_collapse_asm(float *X_,const uint8_t *collapse_masks,int LM,int C,int size,int start,int end,const float *logE,const float *prev1logE,const float *prev2logE,const int *pulses,uint32_t seed);
void sauti_opus_celt_synthesis_asm(struct SautiOpusCelt *st,float *X,float *out_syn[2],const float *oldBandE,int start,int effEnd,int C,int CC,int isTransient,int LM,int silence);
void sauti_opus_celt_prefilter_fold_asm(struct SautiOpusCelt *st,int N);
void sauti_opus_celt_comb_asm(float *y,const float *x,int T0,int T1,int N,float g0,float g1,int tapset0,int tapset1,const float *window,int overlap);
void sauti_opus_celt_deemph_asm(const float *x,float *pcm,int n,int cc,int c,float *mem);

int sauti_opus_celt_decode_asm(struct SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int LM,unsigned stream_channels,float *pcm){
    int C=(int)stream_channels,CC=(int)st->channels;
    int M=1<<LM,N=M*SHORT_MDCT;
    int effEnd=end>NBANDS?NBANDS:end;
    float *decode_mem[2]={0},*out_syn[2]={0};
    st->start=start;
    st->end=end;
    int silence,isTransient=0,shortBlocks;
    int32_t total_bits,tell;
    float postfilter_gain=0;
    int postfilter_pitch=0,postfilter_tapset=0;
    if(C<1||C>2||LM<0||LM>MAX_LM||len<2||len>1275||start<0||end>NBANDS||start>=end)return 0;
    for(int c=0;c<CC;++c){
        decode_mem[c]=st->mem[c];
        out_syn[c]=decode_mem[c]+DECODE_BUFFER-N;
    }
    if(st->loss_duration==0)st->skip_plc=0;
    float *oldBandE=st->old_band_e,*oldLogE=st->old_log_e,*oldLogE2=st->old_log_e2,*backgroundLogE=st->background_log_e;
    if(C==1)for(int i=0;i<NBANDS;++i)if(oldBandE[NBANDS+i]>oldBandE[i])oldBandE[i]=oldBandE[NBANDS+i];
    total_bits=(int32_t)len*8;
    tell=sauti_opus_range_tell(rd);
    if(tell>=total_bits)silence=1;
    else if(tell==1)silence=sauti_opus_range_bit_logp(rd,15);
    else silence=0;
    if(silence){
        tell=(int32_t)len*8;
        rd->nbits_total+=tell-sauti_opus_range_tell(rd);
    }
    if(start==0&&tell+16<=total_bits){
        if(sauti_opus_range_bit_logp(rd,1)){
            static const uint8_t tapset_icdf[3]={2,1,0};
            int octave=(int)sauti_opus_range_uint(rd,6);
            postfilter_pitch=(16<<octave)+(int)sauti_opus_range_bits(rd,(unsigned)(4+octave))-1;
            int qg=(int)sauti_opus_range_bits(rd,3);
            if(sauti_opus_range_tell(rd)+2<=total_bits)postfilter_tapset=sauti_opus_range_icdf(rd,tapset_icdf,2);
            postfilter_gain=0.09375f*(float)(qg+1);
        }
        tell=sauti_opus_range_tell(rd);
    }
    if(LM>0&&tell+3<=total_bits){
        isTransient=sauti_opus_range_bit_logp(rd,3);
        tell=sauti_opus_range_tell(rd);
    }
    shortBlocks=isTransient?M:0;
    int intra_ener=tell+3<=total_bits?sauti_opus_range_bit_logp(rd,3):0;
    if(!intra_ener&&st->loss_duration!=0){
        for(int c=0;c<2;++c){
            float safety=0;
            int missing=imin(10,st->loss_duration>>LM);
            if(LM==0)safety=1.5f;else if(LM==1)safety=.5f;
            for(int i=start;i<end;++i){
                float *o=&oldBandE[c*NBANDS+i];
                float l1=oldLogE[c*NBANDS+i],l2=oldLogE2[c*NBANDS+i];
                if(*o<(l1>l2?l1:l2)){
                    float E0=*o,E1=l1,E2=l2;
                    float slope=E1-E0>.5f*(E2-E0)?E1-E0:.5f*(E2-E0);
                    float dec=(1+missing)*slope;
                    E0-=dec>0?dec:0;
                    *o=E0>-20.f?E0:-20.f;
                }else{
                    float m=*o<l1?*o:l1;
                    *o=m<l2?m:l2;
                }
                *o-=safety;
            }
        }
    }
    sauti_opus_celt_unquant_coarse_asm(start,end,oldBandE,intra_ener,rd,C,LM);
    int tf_res[NBANDS];
    sauti_opus_celt_tf_decode_asm(start,end,isTransient,tf_res,LM,rd);
    tell=sauti_opus_range_tell(rd);
    int spread_decision=SPREAD_NORMAL;
    if(tell+4<=total_bits)spread_decision=sauti_opus_range_icdf(rd,sauti_opus_spread_icdf,5);
    int cap[NBANDS];
    for(int i=0;i<NBANDS;++i){
        int n=band_width(i)<<LM;
        cap[i]=(sauti_opus_cache_caps[NBANDS*(2*LM+C-1)+i]+64)*C*n>>2;
    }
    int offsets[NBANDS];
    int dynalloc_logp=6;
    total_bits<<=BITRES;
    uint32_t tellf=sauti_opus_range_tell_frac(rd);
    for(int i=start;i<end;++i){
        int width=C*band_width(i)<<LM;
        int quanta=imin(width<<BITRES,imax(6<<BITRES,width));
        int loop_logp=dynalloc_logp,boost=0;
        while((int32_t)tellf+(loop_logp<<BITRES)<total_bits&&boost<cap[i]){
            int flag=sauti_opus_range_bit_logp(rd,(unsigned)loop_logp);
            tellf=sauti_opus_range_tell_frac(rd);
            if(!flag)break;
            boost+=quanta;
            total_bits-=quanta;
            loop_logp=1;
        }
        offsets[i]=boost;
        if(boost>0)dynalloc_logp=imax(2,dynalloc_logp-1);
    }
    int fine_quant[NBANDS],fine_priority[NBANDS],pulses[NBANDS];
    int alloc_trim=(int32_t)tellf+(6<<BITRES)<=total_bits?sauti_opus_range_icdf(rd,sauti_opus_trim_icdf,7):5;
    int32_t bits=(((int32_t)len*8)<<BITRES)-(int32_t)sauti_opus_range_tell_frac(rd)-1;
    int anti_collapse_rsv=isTransient&&LM>=2&&bits>=((LM+2)<<BITRES)?(1<<BITRES):0;
    bits-=anti_collapse_rsv;
    int intensity=0,dual_stereo=0;
    int32_t balance=0;
    int codedBands=sauti_opus_celt_compute_allocation_asm(start,end,offsets,cap,alloc_trim,&intensity,&dual_stereo,bits,&balance,pulses,fine_quant,fine_priority,C,LM,rd);
    sauti_opus_celt_unquant_fine_asm(start,end,oldBandE,fine_quant,rd,C);
    for(int c=0;c<CC;++c)memmove(decode_mem[c],decode_mem[c]+N,sizeof(float)*(size_t)(DECODE_BUFFER-N+OVERLAP));
    uint8_t collapse_masks[2*NBANDS];
    float X[2*MAX_N];
    memset(collapse_masks,0,sizeof(collapse_masks));
    memset(X,0,sizeof(float)*(size_t)(C*N));
    sauti_opus_celt_quant_all_bands_asm(start,end,X,C==2?X+N:NULL,collapse_masks,pulses,shortBlocks,spread_decision,dual_stereo,intensity,tf_res,(int32_t)len*(8<<BITRES)-anti_collapse_rsv,balance,rd,LM,codedBands,
                    &st->rng,CC==1);
    int anti_collapse_on=0;
    if(anti_collapse_rsv>0)anti_collapse_on=(int)sauti_opus_range_bits(rd,1);
    sauti_opus_celt_unquant_finalise_asm(start,end,oldBandE,fine_quant,fine_priority,(int)len*8-sauti_opus_range_tell(rd),rd,C);
    if(anti_collapse_on)sauti_opus_celt_anti_collapse_asm(X,collapse_masks,LM,C,N,start,end,oldBandE,oldLogE,oldLogE2,pulses,st->rng);
    if(silence)for(int i=0;i<C*NBANDS;++i)oldBandE[i]=-28.f;
    if(st->prefilter_and_fold)sauti_opus_celt_prefilter_fold_asm(st,N);
    sauti_opus_celt_synthesis_asm(st,X,out_syn,oldBandE,start,effEnd,C,CC,isTransient,LM,silence);
    for(int c=0;c<CC;++c){
        if(st->postfilter_period<COMB_MINPERIOD)st->postfilter_period=COMB_MINPERIOD;
        if(st->postfilter_period_old<COMB_MINPERIOD)st->postfilter_period_old=COMB_MINPERIOD;
        sauti_opus_celt_comb_asm(out_syn[c],out_syn[c],st->postfilter_period_old,st->postfilter_period,SHORT_MDCT,st->postfilter_gain_old,st->postfilter_gain,st->postfilter_tapset_old,
                    st->postfilter_tapset,st->window,OVERLAP);
        if(LM!=0)sauti_opus_celt_comb_asm(out_syn[c]+SHORT_MDCT,out_syn[c]+SHORT_MDCT,st->postfilter_period,postfilter_pitch,N-SHORT_MDCT,st->postfilter_gain,postfilter_gain,st->postfilter_tapset,
                             postfilter_tapset,st->window,OVERLAP);
    }
    st->postfilter_period_old=st->postfilter_period;
    st->postfilter_gain_old=st->postfilter_gain;
    st->postfilter_tapset_old=st->postfilter_tapset;
    st->postfilter_period=postfilter_pitch;
    st->postfilter_gain=postfilter_gain;
    st->postfilter_tapset=postfilter_tapset;
    if(LM!=0){
        st->postfilter_period_old=st->postfilter_period;
        st->postfilter_gain_old=st->postfilter_gain;
        st->postfilter_tapset_old=st->postfilter_tapset;
    }
    if(C==1)memcpy(&oldBandE[NBANDS],oldBandE,sizeof(float)*NBANDS);
    if(!isTransient){
        memcpy(oldLogE2,oldLogE,sizeof(float)*2*NBANDS);
        memcpy(oldLogE,oldBandE,sizeof(float)*2*NBANDS);
    }else for(int i=0;i<2*NBANDS;++i)if(oldBandE[i]<oldLogE[i])oldLogE[i]=oldBandE[i];
    float max_background_increase=(float)imin(160,st->loss_duration+M)*0.001f;
    for(int i=0;i<2*NBANDS;++i){
        float v=backgroundLogE[i]+max_background_increase;
        backgroundLogE[i]=v<oldBandE[i]?v:oldBandE[i];
    }
    for(int c=0;c<2;++c){
        for(int i=0;i<start;++i){oldBandE[c*NBANDS+i]=0;oldLogE[c*NBANDS+i]=oldLogE2[c*NBANDS+i]=-28.f;}
        for(int i=end;i<NBANDS;++i){oldBandE[c*NBANDS+i]=0;oldLogE[c*NBANDS+i]=oldLogE2[c*NBANDS+i]=-28.f;}
    }
    st->rng=rd->rng;
    for(int c=0;c<CC;++c)sauti_opus_celt_deemph_asm(out_syn[c],pcm,N,CC,c,&st->preemph_mem[c]);
    st->loss_duration=0;
    st->prefilter_and_fold=0;
    if(sauti_opus_range_tell(rd)>8*(int)len)return 0;
    return 1;
}
