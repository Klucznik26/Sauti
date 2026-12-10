/* CELT decoder of Opus, float arithmetic, written from RFC 6716 section 4.3 and the structure of the reference decoder (libopus 1.5.2, BSD-3-Clause; only the constant tables come
 * from it, see sauti_opus_tables.c and docs/POCHODZENIE_DANYCH.md).  Standard mode only: 48 kHz, frames of 120 << lm samples, 21 bands. */
#include "sauti_opus_celt.h"
#include "sauti_opus_tables.h"
#include <math.h>
#ifdef SAUTI_OPUS_DEBUG
#include <stdio.h>
#endif
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define OVERLAP 120
#define MAX_LM 3
#define MAX_N (SHORT_MDCT<<MAX_LM)
#define DECODE_BUFFER 2048
#define BITRES 3
#define MAX_FINE_BITS 8
#define MAX_PERIOD 1024
#define COMB_MINPERIOD 15
#define SIG_SCALE 32768.0f
#define SIG_SAT 300000000.0f
#define QTHETA_OFFSET 4
#define QTHETA_OFFSET_TWOPHASE 16
#define LOG_MAX_PSEUDO 6
#define SPREAD_NONE 0
#define SPREAD_LIGHT 1
#define SPREAD_NORMAL 2
#define SPREAD_AGGRESSIVE 3
#define EPSILON 1e-15f

typedef struct {float r,i;} Cx;

typedef struct {
    unsigned n4;          /* points of the complex transform */
    float *trig;          /* N/2 entries cos(2 pi (i + 1/8) / N) */
    Cx *tw;               /* exp(-2 pi i k / n4) */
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
    MdctSize mdct[MAX_LM+1];   /* index = shift */
    float mem[2][DECODE_BUFFER+OVERLAP];
    float lpc[2][24];
};

/* ---- helpers ---- */
static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}
static uint32_t lcg_rand(uint32_t seed){return 1664525u*seed+1013904223u;}

/* Inverse MDCT, de-emphasis, comb, bands, spreading, PLC, PVQ, energy, allocation, theta, quant_band, anti-collapse and pitch search live in NASM (PORTABLE=1: src/portable). */
void sauti_opus_celt_imdct_asm(const MdctSize *ms,unsigned n,const float *in,float *out,const float *window,int overlap,int stride);
void sauti_opus_celt_deemph_asm(const float *x,float *pcm,int n,int cc,int c,float *mem);
void sauti_opus_celt_comb_asm(float *y,const float *x,int T0,int T1,int N,float g0,float g1,int tapset0,int tapset1,const float *window,int overlap);
void sauti_opus_celt_renorm_asm(float *X,int N,float gain);
void sauti_opus_celt_denorm_asm(const float *X,float *freq,const float *bandLogE,int start,int end,int M,int silence);
void sauti_opus_celt_lpc_asm(float *lpc,const float *ac,int p);
void sauti_opus_celt_autocorr_asm(const float *x,float *ac,const float *window,int overlap,int lag,int n);
void sauti_opus_celt_fir_asm(const float *x,const float *num,float *y,int N,int ord);
void sauti_opus_celt_iir_asm(const float *x,const float *den,float *y_out,int N,int ord,float *mem);
void sauti_opus_celt_unquant_coarse_asm(int start,int end,float *old,int intra,SautiOpusRange *rd,int C,int LM);
void sauti_opus_celt_unquant_fine_asm(int start,int end,float *old,const int *fine_quant,SautiOpusRange *rd,int C);
void sauti_opus_celt_unquant_finalise_asm(int start,int end,float *old,const int *fine_quant,const int *fine_priority,int bits_left,SautiOpusRange *rd,int C);
int sauti_opus_celt_compute_allocation_asm(int start,int end,const int *offsets,const int *cap,int alloc_trim,int *intensity,int *dual_stereo,int32_t total,int32_t *balance_out,
                                           int *pulses,int *ebits,int *fine_priority,int C,int LM,SautiOpusRange *rd);
void sauti_opus_celt_tf_decode_asm(int start,int end,int isTransient,int *tf_res,int LM,SautiOpusRange *rd);
static void imdct(const MdctSize *ms,unsigned n,const float *in,float *out,const float *window,int overlap,int stride){
    sauti_opus_celt_imdct_asm(ms,n,in,out,window,overlap,stride);
}

static int mdct_init(SautiOpusCelt *st,MdctSize *ms,unsigned n){
    const SautiOpusMem *am=st->has_mem?&st->mem_alloc:NULL;
    unsigned n4=n/4;
    ms->n4=n4;
    ms->trig=sauti_opus_mem_zalloc(am,sizeof(float)*(n/2));
    ms->tw=sauti_opus_mem_zalloc(am,sizeof(Cx)*n4);
    if(!ms->trig||!ms->tw)return 0;
    for(unsigned i=0;i<n/2;++i)ms->trig[i]=(float)cos(2*3.14159265358979323846*((double)i+0.125)/(double)n);
    for(unsigned k=0;k<n4;++k){
        double a=-2*3.14159265358979323846*(double)k/(double)n4;
        ms->tw[k].r=(float)cos(a);
        ms->tw[k].i=(float)sin(a);
    }
    return 1;
}

/* ---- PVQ (RFC 6716 section 4.3.4.1) lives in sauti_opus_celt_pvq.asm ---- */
static void renormalise_vector(float *X,int N,float gain){
    sauti_opus_celt_renorm_asm(X,N,gain);
}

/* ---- allocation (RFC 6716 section 4.3.3) ---- */
static const int16_t *eb(void){return sauti_opus_eband5ms;}
static int band_width(int i){return eb()[i+1]-eb()[i];}

static int compute_allocation(int start,int end,const int *offsets,const int *cap,int alloc_trim,int *intensity,int *dual_stereo,int32_t total,int32_t *balance_out,
                              int *pulses,int *ebits,int *fine_priority,int C,int LM,SautiOpusRange *rd){
    return sauti_opus_celt_compute_allocation_asm(start,end,offsets,cap,alloc_trim,intensity,dual_stereo,total,balance_out,pulses,ebits,fine_priority,C,LM,rd);
}

/* ---- band energies (RFC 6716 section 4.3.2) live in sauti_opus_celt_energy.asm ---- */
static void unquant_coarse_energy(int start,int end,float *old,int intra,SautiOpusRange *rd,int C,int LM){
    sauti_opus_celt_unquant_coarse_asm(start,end,old,intra,rd,C,LM);
}
static void unquant_fine_energy(int start,int end,float *old,const int *fine_quant,SautiOpusRange *rd,int C){
    sauti_opus_celt_unquant_fine_asm(start,end,old,fine_quant,rd,C);
}
static void unquant_energy_finalise(int start,int end,float *old,const int *fine_quant,const int *fine_priority,int bits_left,SautiOpusRange *rd,int C){
    sauti_opus_celt_unquant_finalise_asm(start,end,old,fine_quant,fine_priority,bits_left,rd,C);
}

/* ---- band shapes (RFC 6716 section 4.3.4) ---- */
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
unsigned sauti_opus_celt_quant_band_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill);
unsigned sauti_opus_celt_quant_band_stereo_asm(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill);
void sauti_opus_celt_anti_collapse_asm(float *X_,const uint8_t *collapse_masks,int LM,int C,int size,int start,int end,const float *logE,const float *prev1logE,const float *prev2logE,const int *pulses,uint32_t seed);

static unsigned quant_band(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill){
    return sauti_opus_celt_quant_band_asm(ctx,X,N,b,B,lowband,LM,lowband_out,gain,lowband_scratch,fill);
}

static unsigned quant_band_stereo(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill){
    return sauti_opus_celt_quant_band_stereo_asm(ctx,X,Y,N,b,B,lowband,LM,lowband_out,lowband_scratch,fill);
}

static void quant_all_bands(int start,int end,float *X_,float *Y_,uint8_t *collapse_masks,const int *pulses,int shortBlocks,int spread,int dual_stereo,int intensity,
                            const int *tf_res,int32_t total_bits,int32_t balance,SautiOpusRange *rd,int LM,int codedBands,uint32_t *seed,int disable_inv){
    const int16_t *eBands=sauti_opus_eband5ms;
    int M=1<<LM,B=shortBlocks?M:1;
    int C=Y_!=NULL?2:1;
    int norm_offset=M*eBands[start];
    float norm_store[2*MAX_N];
    float *norm=norm_store,*norm2=norm+M*eBands[NBANDS-1]-norm_offset;
    float *lowband_scratch=X_+M*eBands[NBANDS-1-0];
    int lowband_offset=0,update_lowband=1;
    BandCtx ctx;
    ctx.rd=rd;
    ctx.intensity=intensity;
    ctx.seed=*seed;
    ctx.spread=spread;
    ctx.disable_inv=disable_inv;
    (void)B;
    for(int i=start;i<end;++i){
        int32_t tell,remaining_bits;
        int b,N,effective_lowband=-1,tf_change;
        unsigned x_cm,y_cm;
        int last=i==end-1;
        ctx.i=i;
        float *X=X_+M*eBands[i],*Y=Y_?Y_+M*eBands[i]:NULL;
        N=M*eBands[i+1]-M*eBands[i];
        tell=(int32_t)sauti_opus_range_tell_frac(rd);
        if(i!=start)balance-=tell;
        remaining_bits=total_bits-tell-1;
        ctx.remaining_bits=remaining_bits;
        if(i<=codedBands-1){
            int32_t curr_balance=balance/imin(3,codedBands-i);
            b=imax(0,imin(16383,imin(remaining_bits+1,pulses[i]+curr_balance)));
        }else b=0;
        if((M*eBands[i]-N>=M*eBands[start]||i==start+1)&&(update_lowband||lowband_offset==0))lowband_offset=i;
        if(i==start+1){
            int n1=M*(eBands[start+1]-eBands[start]),n2=M*(eBands[start+2]-eBands[start+1]);
            memmove(&norm[n1],&norm[2*n1-n2],sizeof(float)*(size_t)(n2-n1));
            if(dual_stereo)memmove(&norm2[n1],&norm2[2*n1-n2],sizeof(float)*(size_t)(n2-n1));
        }
        tf_change=tf_res[i];
        ctx.tf_change=tf_change;
        float *scratch=lowband_scratch;
        if(last)scratch=NULL;
        if(lowband_offset!=0&&(spread!=SPREAD_AGGRESSIVE||B>1||tf_change<0)){
            effective_lowband=imax(0,M*eBands[lowband_offset]-norm_offset-N);
            int fold_start=lowband_offset;
            while(M*eBands[--fold_start]>effective_lowband+norm_offset);
            int fold_end=lowband_offset-1;
            while(++fold_end<i&&M*eBands[fold_end]<effective_lowband+norm_offset+N);
            x_cm=y_cm=0;
            int fold_i=fold_start;
            do{
                x_cm|=collapse_masks[fold_i*C+0];
                y_cm|=collapse_masks[fold_i*C+C-1];
            }while(++fold_i<fold_end);
        }else x_cm=y_cm=(1u<<B)-1;
        if(dual_stereo&&i==intensity){
            dual_stereo=0;
            for(int j=0;j<M*eBands[i]-norm_offset;++j)norm[j]=.5f*(norm[j]+norm2[j]);
        }
        if(dual_stereo){
            x_cm=quant_band(&ctx,X,N,b/2,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,1.f,scratch,(int)x_cm);
            y_cm=quant_band(&ctx,Y,N,b/2,B,effective_lowband!=-1?norm2+effective_lowband:NULL,LM,last?NULL:norm2+M*eBands[i]-norm_offset,1.f,scratch,(int)y_cm);
        }else{
            if(Y!=NULL)x_cm=quant_band_stereo(&ctx,X,Y,N,b,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,scratch,(int)(x_cm|y_cm));
            else x_cm=quant_band(&ctx,X,N,b,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,1.f,scratch,(int)(x_cm|y_cm));
            y_cm=x_cm;
        }
#ifdef SAUTI_OPUS_DEBUG
        if(getenv("OPUSDBG")){double sx=0;for(int jj=0;jj<N;jj++)sx+=X[jj]*(jj+1);fprintf(stderr,"B i=%d N=%d b=%d tf=%d cm=%x rem=%d sx=%.5f\n",i,N,b,tf_change,x_cm,ctx.remaining_bits,sx);}
#endif
        collapse_masks[i*C+0]=(uint8_t)x_cm;
        collapse_masks[i*C+C-1]=(uint8_t)y_cm;
        balance+=pulses[i]+tell;
        update_lowband=b>(N<<BITRES);
    }
    *seed=ctx.seed;
}

static void anti_collapse(float *X_,const uint8_t *collapse_masks,int LM,int C,int size,int start,int end,const float *logE,const float *prev1logE,const float *prev2logE,
                          const int *pulses,uint32_t seed){
    sauti_opus_celt_anti_collapse_asm(X_,collapse_masks,LM,C,size,start,end,logE,prev1logE,prev2logE,pulses,seed);
}

/* ---- synthesis ---- */
static void denormalise_bands(const float *X,float *freq,const float *bandLogE,int start,int end,int M,int silence){
    sauti_opus_celt_denorm_asm(X,freq,bandLogE,start,end,M,silence);
}

static void synthesis(SautiOpusCelt *st,float *X,float *out_syn[2],const float *oldBandE,int start,int effEnd,int C,int CC,int isTransient,int LM,int silence){
    int M=1<<LM,N=SHORT_MDCT<<LM,B,NB,shift;
    float freq[MAX_N],freq2[MAX_N];
    if(isTransient){B=M;NB=SHORT_MDCT;shift=MAX_LM;}
    else{B=1;NB=SHORT_MDCT<<LM;shift=MAX_LM-LM;}
    unsigned n=1920u>>shift;
    if(CC==2&&C==1){
        denormalise_bands(X,freq,oldBandE,start,effEnd,M,silence);
        for(int b=0;b<B;++b)imdct(&st->mdct[shift],n,&freq[b],out_syn[0]+NB*b,st->window,OVERLAP,B);
        for(int b=0;b<B;++b)imdct(&st->mdct[shift],n,&freq[b],out_syn[1]+NB*b,st->window,OVERLAP,B);
    }else if(CC==1&&C==2){
        denormalise_bands(X,freq,oldBandE,start,effEnd,M,silence);
        denormalise_bands(X+N,freq2,oldBandE+NBANDS,start,effEnd,M,silence);
        for(int i=0;i<N;++i)freq[i]=.5f*freq[i]+.5f*freq2[i];
        for(int b=0;b<B;++b)imdct(&st->mdct[shift],n,&freq[b],out_syn[0]+NB*b,st->window,OVERLAP,B);
    }else{
        for(int c=0;c<CC;++c){
            denormalise_bands(X+c*N,freq,oldBandE+c*NBANDS,start,effEnd,M,silence);
            for(int b=0;b<B;++b)imdct(&st->mdct[shift],n,&freq[b],out_syn[c]+NB*b,st->window,OVERLAP,B);
        }
    }
    for(int c=0;c<CC;++c)for(int i=0;i<N;++i){
        float v=out_syn[c][i];
        out_syn[c][i]=v>SIG_SAT?SIG_SAT:v<-SIG_SAT?-SIG_SAT:v;
    }
}

static void comb_filter(float *y,const float *x,int T0,int T1,int N,float g0,float g1,int tapset0,int tapset1,const float *window,int overlap){
    sauti_opus_celt_comb_asm(y,x,T0,T1,N,g0,g1,tapset0,tapset1,window,overlap);
}

static void tf_decode(int start,int end,int isTransient,int *tf_res,int LM,SautiOpusRange *rd){
    sauti_opus_celt_tf_decode_asm(start,end,isTransient,tf_res,LM,rd);
}

/* ---- packet loss concealment (RFC 6716 section 4.4) ---- */
#define CELT_LPC_ORDER 24

static void celt_lpc(float *lpc,const float *ac,int p){
    sauti_opus_celt_lpc_asm(lpc,ac,p);
}

/* autocorrelation of x[0..n) for lags 0..lag, the first and last `overlap` samples weighted by the window.  The sums are split like the reference does (the bulk, then the tail) so that
 * the rounding is the same: the concealment filters are sensitive to it. */
static void celt_autocorr(const float *x,float *ac,const float *window,int overlap,int lag,int n){
    sauti_opus_celt_autocorr_asm(x,ac,window,overlap,lag,n);
}

static void celt_fir(const float *x,const float *num,float *y,int N,int ord){
    sauti_opus_celt_fir_asm(x,num,y,N,ord);
}

static void celt_iir(const float *x,const float *den,float *y_out,int N,int ord,float *mem){
    sauti_opus_celt_iir_asm(x,den,y_out,N,ord,mem);
}

int sauti_opus_celt_plc_pitch_search_asm(float *const decode_mem[2],int C);
static int celt_plc_pitch_search(float *const decode_mem[2],int C){
    return sauti_opus_celt_plc_pitch_search_asm(decode_mem,C);
}

static void prefilter_and_fold(SautiOpusCelt *st,int N){
    float etmp[OVERLAP];
    for(unsigned c=0;c<st->channels;++c){
        float *dm=st->mem[c];
        comb_filter(etmp,dm+DECODE_BUFFER-N,st->postfilter_period_old,st->postfilter_period,OVERLAP,-st->postfilter_gain_old,-st->postfilter_gain,st->postfilter_tapset_old,
                    st->postfilter_tapset,NULL,0);
        for(int i=0;i<OVERLAP/2;++i)dm[DECODE_BUFFER-N+i]=st->window[i]*etmp[OVERLAP-1-i]+st->window[OVERLAP-i-1]*etmp[i];
    }
}

static void celt_decode_lost(SautiOpusCelt *st,int N,int LM){
    int C=(int)st->channels;
    float *decode_mem[2]={0},*out_syn[2]={0};
    float *oldBandE=st->old_band_e,*oldLogE=st->old_log_e,*backgroundLogE=st->background_log_e;
    int start=st->start,loss_duration=st->loss_duration,noise_based;
    (void)oldLogE;
    for(int c=0;c<C;++c){
        decode_mem[c]=st->mem[c];
        out_syn[c]=decode_mem[c]+DECODE_BUFFER-N;
    }
    noise_based=loss_duration>=40||start!=0||st->skip_plc;
    if(noise_based){
        float X[2*MAX_N];
        uint32_t seed;
        int end=st->end,effEnd=imax(start,imin(end,NBANDS));
        float decay;
        for(int c=0;c<C;++c)memmove(decode_mem[c],decode_mem[c]+N,sizeof(float)*(size_t)(DECODE_BUFFER-N+OVERLAP));
        if(st->prefilter_and_fold)prefilter_and_fold(st,N);
        decay=loss_duration==0?1.5f:.5f;
        for(int c=0;c<C;++c)for(int i=start;i<end;++i){
            float v=oldBandE[c*NBANDS+i]-decay;
            oldBandE[c*NBANDS+i]=backgroundLogE[c*NBANDS+i]>v?backgroundLogE[c*NBANDS+i]:v;
        }
        seed=st->rng;
        memset(X,0,sizeof(float)*(size_t)(C*N));
        for(int c=0;c<C;++c)for(int i=start;i<effEnd;++i){
            int boffs=N*c+(sauti_opus_eband5ms[i]<<LM),blen=band_width(i)<<LM;
            for(int j=0;j<blen;++j){
                seed=lcg_rand(seed);
                X[boffs+j]=(float)((int32_t)seed>>20);
            }
            renormalise_vector(X+boffs,blen,1.f);
        }
        st->rng=seed;
        synthesis(st,X,out_syn,oldBandE,start,effEnd,C,C,0,LM,0);
        st->prefilter_and_fold=0;
        st->skip_plc=1;
    }else{
        int exc_length,pitch_index;
        float fade=1.f;
        float exc_store[MAX_PERIOD+CELT_LPC_ORDER],fir_tmp[MAX_PERIOD];
        float *exc=exc_store+CELT_LPC_ORDER;
        const float *window=st->window;
        if(loss_duration==0)st->last_pitch_index=pitch_index=celt_plc_pitch_search(decode_mem,C);
        else{pitch_index=st->last_pitch_index;fade=.8f;}
#ifdef SAUTI_OPUS_DEBUG
        if(getenv("OPUSDBG"))fprintf(stderr,"PLC pitch=%d loss=%d\n",pitch_index,loss_duration);
#endif
        exc_length=imin(2*pitch_index,MAX_PERIOD);
        for(int c=0;c<C;++c){
            float decay,attenuation,S1=0,*buf=decode_mem[c];
            int extrapolation_offset,extrapolation_len,j;
            for(int i=0;i<MAX_PERIOD+CELT_LPC_ORDER;++i)exc[i-CELT_LPC_ORDER]=buf[DECODE_BUFFER-MAX_PERIOD-CELT_LPC_ORDER+i];
            if(loss_duration==0){
                float ac[CELT_LPC_ORDER+1];
                celt_autocorr(exc,ac,window,OVERLAP,CELT_LPC_ORDER,MAX_PERIOD);
                ac[0]*=1.0001f;
                for(int i=1;i<=CELT_LPC_ORDER;++i)ac[i]-=ac[i]*(0.008f*0.008f)*(float)i*(float)i;
#ifdef SAUTI_OPUS_DEBUG
                if(getenv("OPUSDBG")){fprintf(stderr,"PLC ac");for(int q=0;q<=CELT_LPC_ORDER;q++)fprintf(stderr," %.9g",ac[q]);fprintf(stderr,"\n");}
#endif
                celt_lpc(st->lpc[c],ac,CELT_LPC_ORDER);
#ifdef SAUTI_OPUS_DEBUG
                if(getenv("OPUSDBG")){double sl=0;for(int q=0;q<CELT_LPC_ORDER;q++)sl+=st->lpc[c][q]*(q+1);fprintf(stderr,"PLC lpc c=%d sum=%.8f ac0=%.3f ac1=%.3f\n",c,sl,ac[0],ac[1]);}
#endif
            }
            celt_fir(exc+MAX_PERIOD-exc_length,st->lpc[c],fir_tmp,exc_length,CELT_LPC_ORDER);
            memcpy(exc+MAX_PERIOD-exc_length,fir_tmp,sizeof(float)*(size_t)exc_length);
            {
                float E1=1,E2=1;
                int decay_length=exc_length>>1;
                for(int i=0;i<decay_length;++i){
                    float e=exc[MAX_PERIOD-decay_length+i];
                    E1+=e*e;
                    e=exc[MAX_PERIOD-2*decay_length+i];
                    E2+=e*e;
                }
                E1=E1<E2?E1:E2;
                decay=sqrtf(E1/E2);
#ifdef SAUTI_OPUS_DEBUG
                if(getenv("OPUSDBG"))fprintf(stderr,"PLC decay=%.6f E1=%.3f E2=%.3f\n",decay,E1,E2);
#endif
            }
            memmove(buf,buf+N,sizeof(float)*(size_t)(DECODE_BUFFER-N));
            extrapolation_offset=MAX_PERIOD-pitch_index;
            extrapolation_len=N+OVERLAP;
            attenuation=fade*decay;
            for(int i=j=0;i<extrapolation_len;++i,++j){
                float tmp;
                if(j>=pitch_index){j-=pitch_index;attenuation=attenuation*decay;}
                buf[DECODE_BUFFER-N+i]=attenuation*exc[extrapolation_offset+j];
                tmp=buf[DECODE_BUFFER-MAX_PERIOD-N+extrapolation_offset+j];
                S1+=tmp*tmp;
            }
            {
                float lpc_mem[CELT_LPC_ORDER];
                for(int i=0;i<CELT_LPC_ORDER;++i)lpc_mem[i]=buf[DECODE_BUFFER-N-1-i];
                celt_iir(buf+DECODE_BUFFER-N,st->lpc[c],buf+DECODE_BUFFER-N,extrapolation_len,CELT_LPC_ORDER,lpc_mem);
            }
            {
                float S2=0;
                for(int i=0;i<extrapolation_len;++i){float tmp=buf[DECODE_BUFFER-N+i];S2+=tmp*tmp;}
                if(!(S1>0.2f*S2)){
                    for(int i=0;i<extrapolation_len;++i)buf[DECODE_BUFFER-N+i]=0;
                }else if(S1<S2){
                    float ratio=sqrtf((S1+1)/(S2+1));
                    for(int i=0;i<OVERLAP;++i){
                        float tmp_g=1.f-window[i]*(1.f-ratio);
                        buf[DECODE_BUFFER-N+i]*=tmp_g;
                    }
                    for(int i=OVERLAP;i<extrapolation_len;++i)buf[DECODE_BUFFER-N+i]*=ratio;
                }
            }
        }
        st->prefilter_and_fold=1;
    }
    st->loss_duration=imin(10000,loss_duration+(1<<LM));
}

/* ---- decoder ---- */
void sauti_opus_celt_reset(SautiOpusCelt *st){
    unsigned ch=st->channels;
    memset(&st->rng,0,(size_t)((char*)st->window-(char*)&st->rng));
    memset(st->mem,0,sizeof(st->mem));
    memset(st->lpc,0,sizeof(st->lpc));
    for(int i=0;i<2*NBANDS;++i)st->old_log_e[i]=st->old_log_e2[i]=-28.f;
    st->channels=ch;
}

SautiOpusCelt *sauti_opus_celt_new(unsigned channels,const SautiOpusMem *mem){
    if(channels<1||channels>2)return NULL;
    SautiOpusCelt *st=sauti_opus_mem_zalloc(mem,sizeof(*st));
    if(!st)return NULL;
    if(mem){st->mem_alloc=*mem;st->has_mem=1;}
    st->channels=channels;
    for(int i=0;i<OVERLAP;++i){
        double s=sin(0.5*3.14159265358979323846*((double)i+.5)/OVERLAP);
        st->window[i]=(float)sin(0.5*3.14159265358979323846*s*s);
    }
    for(int shift=0;shift<=MAX_LM;++shift)if(!mdct_init(st,&st->mdct[shift],1920u>>shift)){sauti_opus_celt_free(st);return NULL;}
    sauti_opus_celt_reset(st);
    return st;
}

void sauti_opus_celt_free(SautiOpusCelt *st){
    if(!st)return;
    const SautiOpusMem *am=st->has_mem?&st->mem_alloc:NULL;
    for(int i=0;i<=MAX_LM;++i){sauti_opus_mem_free(am,st->mdct[i].trig);sauti_opus_mem_free(am,st->mdct[i].tw);}
    sauti_opus_mem_free(am,st);
}

const float *sauti_opus_celt_window(const SautiOpusCelt *st){return st->window;}

int sauti_opus_celt_conceal(SautiOpusCelt *st,int LM,float *pcm){
    int N=SHORT_MDCT<<LM,CC=(int)st->channels;
    float *out_syn[2];
    if(LM<0||LM>MAX_LM)return 0;
    for(int c=0;c<CC;++c)out_syn[c]=st->mem[c]+DECODE_BUFFER-N;
    celt_decode_lost(st,N,LM);
    for(int c=0;c<CC;++c)sauti_opus_celt_deemph_asm(out_syn[c],pcm,N,CC,c,&st->preemph_mem[c]);
    return 1;
}

int sauti_opus_celt_decode(SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int LM,unsigned stream_channels,float *pcm){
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
    unquant_coarse_energy(start,end,oldBandE,intra_ener,rd,C,LM);
    int tf_res[NBANDS];
    tf_decode(start,end,isTransient,tf_res,LM,rd);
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
    int codedBands=compute_allocation(start,end,offsets,cap,alloc_trim,&intensity,&dual_stereo,bits,&balance,pulses,fine_quant,fine_priority,C,LM,rd);
    unquant_fine_energy(start,end,oldBandE,fine_quant,rd,C);
    for(int c=0;c<CC;++c)memmove(decode_mem[c],decode_mem[c]+N,sizeof(float)*(size_t)(DECODE_BUFFER-N+OVERLAP));
    uint8_t collapse_masks[2*NBANDS];
    float X[2*MAX_N];
    memset(collapse_masks,0,sizeof(collapse_masks));
    memset(X,0,sizeof(float)*(size_t)(C*N));
    quant_all_bands(start,end,X,C==2?X+N:NULL,collapse_masks,pulses,shortBlocks,spread_decision,dual_stereo,intensity,tf_res,(int32_t)len*(8<<BITRES)-anti_collapse_rsv,balance,rd,LM,codedBands,
                    &st->rng,CC==1);
    int anti_collapse_on=0;
    if(anti_collapse_rsv>0)anti_collapse_on=(int)sauti_opus_range_bits(rd,1);
    unquant_energy_finalise(start,end,oldBandE,fine_quant,fine_priority,(int)len*8-sauti_opus_range_tell(rd),rd,C);
#ifdef SAUTI_OPUS_DEBUG
    fprintf(stderr,"frame silence=%d trans=%d intra=%d pf=%d/%.3f/%d spread=%d coded=%d inten=%d dual=%d acr=%d acon=%d trim=%d\n",silence,isTransient,intra_ener,postfilter_pitch,postfilter_gain,postfilter_tapset,spread_decision,codedBands,intensity,dual_stereo,anti_collapse_rsv,anti_collapse_on,alloc_trim);
#endif
    if(anti_collapse_on)anti_collapse(X,collapse_masks,LM,C,N,start,end,oldBandE,oldLogE,oldLogE2,pulses,st->rng);
    if(silence)for(int i=0;i<C*NBANDS;++i)oldBandE[i]=-28.f;
    if(st->prefilter_and_fold)prefilter_and_fold(st,N);
    synthesis(st,X,out_syn,oldBandE,start,effEnd,C,CC,isTransient,LM,silence);
    for(int c=0;c<CC;++c){
        if(st->postfilter_period<COMB_MINPERIOD)st->postfilter_period=COMB_MINPERIOD;
        if(st->postfilter_period_old<COMB_MINPERIOD)st->postfilter_period_old=COMB_MINPERIOD;
        comb_filter(out_syn[c],out_syn[c],st->postfilter_period_old,st->postfilter_period,SHORT_MDCT,st->postfilter_gain_old,st->postfilter_gain,st->postfilter_tapset_old,
                    st->postfilter_tapset,st->window,OVERLAP);
        if(LM!=0)comb_filter(out_syn[c]+SHORT_MDCT,out_syn[c]+SHORT_MDCT,st->postfilter_period,postfilter_pitch,N-SHORT_MDCT,st->postfilter_gain,postfilter_gain,st->postfilter_tapset,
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
