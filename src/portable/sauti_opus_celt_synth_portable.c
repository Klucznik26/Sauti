/* C equivalent of sauti_opus_celt_synth.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include <stdint.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define OVERLAP 120
#define MAX_LM 3
#define MAX_N (SHORT_MDCT<<MAX_LM)
#define DECODE_BUFFER 2048
#define SIG_SAT 300000000.0f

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

void sauti_opus_celt_imdct_asm(const MdctSize *ms,unsigned n,const float *in,float *out,const float *window,int overlap,int stride);
void sauti_opus_celt_denorm_asm(const float *X,float *freq,const float *bandLogE,int start,int end,int M,int silence);
void sauti_opus_celt_comb_asm(float *y,const float *x,int T0,int T1,int N,float g0,float g1,int tapset0,int tapset1,const float *window,int overlap);

void sauti_opus_celt_synthesis_asm(struct SautiOpusCelt *st,float *X,float *out_syn[2],const float *oldBandE,int start,int effEnd,int C,int CC,int isTransient,int LM,int silence){
    int M=1<<LM,N=SHORT_MDCT<<LM,B,NB,shift;
    float freq[MAX_N],freq2[MAX_N];
    if(isTransient){B=M;NB=SHORT_MDCT;shift=MAX_LM;}
    else{B=1;NB=SHORT_MDCT<<LM;shift=MAX_LM-LM;}
    unsigned n=1920u>>shift;
    if(CC==2&&C==1){
        sauti_opus_celt_denorm_asm(X,freq,oldBandE,start,effEnd,M,silence);
        for(int b=0;b<B;++b)sauti_opus_celt_imdct_asm(&st->mdct[shift],n,&freq[b],out_syn[0]+NB*b,st->window,OVERLAP,B);
        for(int b=0;b<B;++b)sauti_opus_celt_imdct_asm(&st->mdct[shift],n,&freq[b],out_syn[1]+NB*b,st->window,OVERLAP,B);
    }else if(CC==1&&C==2){
        sauti_opus_celt_denorm_asm(X,freq,oldBandE,start,effEnd,M,silence);
        sauti_opus_celt_denorm_asm(X+N,freq2,oldBandE+NBANDS,start,effEnd,M,silence);
        for(int i=0;i<N;++i)freq[i]=.5f*freq[i]+.5f*freq2[i];
        for(int b=0;b<B;++b)sauti_opus_celt_imdct_asm(&st->mdct[shift],n,&freq[b],out_syn[0]+NB*b,st->window,OVERLAP,B);
    }else{
        for(int c=0;c<CC;++c){
            sauti_opus_celt_denorm_asm(X+c*N,freq,oldBandE+c*NBANDS,start,effEnd,M,silence);
            for(int b=0;b<B;++b)sauti_opus_celt_imdct_asm(&st->mdct[shift],n,&freq[b],out_syn[c]+NB*b,st->window,OVERLAP,B);
        }
    }
    for(int c=0;c<CC;++c)for(int i=0;i<N;++i){
        float v=out_syn[c][i];
        out_syn[c][i]=v>SIG_SAT?SIG_SAT:v<-SIG_SAT?-SIG_SAT:v;
    }
}

void sauti_opus_celt_prefilter_fold_asm(struct SautiOpusCelt *st,int N){
    float etmp[OVERLAP];
    for(unsigned c=0;c<st->channels;++c){
        float *dm=st->mem[c];
        sauti_opus_celt_comb_asm(etmp,dm+DECODE_BUFFER-N,st->postfilter_period_old,st->postfilter_period,OVERLAP,-st->postfilter_gain_old,-st->postfilter_gain,st->postfilter_tapset_old,
                    st->postfilter_tapset,NULL,0);
        for(int i=0;i<OVERLAP/2;++i)dm[DECODE_BUFFER-N+i]=st->window[i]*etmp[OVERLAP-1-i]+st->window[OVERLAP-i-1]*etmp[i];
    }
}
