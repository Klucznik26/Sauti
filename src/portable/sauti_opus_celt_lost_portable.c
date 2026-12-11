/* C equivalent of sauti_opus_celt_lost.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define OVERLAP 120
#define MAX_LM 3
#define MAX_N (SHORT_MDCT<<MAX_LM)
#define DECODE_BUFFER 2048
#define MAX_PERIOD 1024
#define CELT_LPC_ORDER 24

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
static uint32_t lcg_rand(uint32_t seed){return 1664525u*seed+1013904223u;}
static int band_width(int i){return sauti_opus_eband5ms[i+1]-sauti_opus_eband5ms[i];}

void sauti_opus_celt_renorm_asm(float *X,int N,float gain);
void sauti_opus_celt_synthesis_asm(struct SautiOpusCelt *st,float *X,float *out_syn[2],const float *oldBandE,int start,int effEnd,int C,int CC,int isTransient,int LM,int silence);
void sauti_opus_celt_prefilter_fold_asm(struct SautiOpusCelt *st,int N);
int sauti_opus_celt_plc_pitch_search_asm(float *const decode_mem[2],int C);
void sauti_opus_celt_lpc_asm(float *lpc,const float *ac,int p);
void sauti_opus_celt_autocorr_asm(const float *x,float *ac,const float *window,int overlap,int lag,int n);
void sauti_opus_celt_fir_asm(const float *x,const float *num,float *y,int N,int ord);
void sauti_opus_celt_iir_asm(const float *x,const float *den,float *y_out,int N,int ord,float *mem);

void sauti_opus_celt_decode_lost_asm(struct SautiOpusCelt *st,int N,int LM){
    int C=(int)st->channels;
    float *decode_mem[2]={0},*out_syn[2]={0};
    float *oldBandE=st->old_band_e,*backgroundLogE=st->background_log_e;
    int start=st->start,loss_duration=st->loss_duration,noise_based;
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
        if(st->prefilter_and_fold)sauti_opus_celt_prefilter_fold_asm(st,N);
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
            sauti_opus_celt_renorm_asm(X+boffs,blen,1.f);
        }
        st->rng=seed;
        sauti_opus_celt_synthesis_asm(st,X,out_syn,oldBandE,start,effEnd,C,C,0,LM,0);
        st->prefilter_and_fold=0;
        st->skip_plc=1;
    }else{
        int exc_length,pitch_index;
        float fade=1.f;
        float exc_store[MAX_PERIOD+CELT_LPC_ORDER],fir_tmp[MAX_PERIOD];
        float *exc=exc_store+CELT_LPC_ORDER;
        const float *window=st->window;
        if(loss_duration==0)st->last_pitch_index=pitch_index=sauti_opus_celt_plc_pitch_search_asm(decode_mem,C);
        else{pitch_index=st->last_pitch_index;fade=.8f;}
        exc_length=imin(2*pitch_index,MAX_PERIOD);
        for(int c=0;c<C;++c){
            float decay,attenuation,S1=0,*buf=decode_mem[c];
            int extrapolation_offset,extrapolation_len,j;
            for(int i=0;i<MAX_PERIOD+CELT_LPC_ORDER;++i)exc[i-CELT_LPC_ORDER]=buf[DECODE_BUFFER-MAX_PERIOD-CELT_LPC_ORDER+i];
            if(loss_duration==0){
                float ac[CELT_LPC_ORDER+1];
                sauti_opus_celt_autocorr_asm(exc,ac,window,OVERLAP,CELT_LPC_ORDER,MAX_PERIOD);
                ac[0]*=1.0001f;
                for(int i=1;i<=CELT_LPC_ORDER;++i)ac[i]-=ac[i]*(0.008f*0.008f)*(float)i*(float)i;
                sauti_opus_celt_lpc_asm(st->lpc[c],ac,CELT_LPC_ORDER);
            }
            sauti_opus_celt_fir_asm(exc+MAX_PERIOD-exc_length,st->lpc[c],fir_tmp,exc_length,CELT_LPC_ORDER);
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
                sauti_opus_celt_iir_asm(buf+DECODE_BUFFER-N,st->lpc[c],buf+DECODE_BUFFER-N,extrapolation_len,CELT_LPC_ORDER,lpc_mem);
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
