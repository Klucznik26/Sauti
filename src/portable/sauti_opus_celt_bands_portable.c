/* C equivalent of sauti_opus_celt_bands.asm. PORTABLE=1 and MSan. */
#include <math.h>
#include <string.h>
#include "../decoders/modern/opus/sauti_opus_tables.h"

#define SHORT_MDCT 120
#define EPSILON 1e-15f

static float fexp2(float x){return (float)exp(0.6931471805599453094*(double)x);}

void sauti_opus_celt_haar1_asm(float *X,int N0,int stride){
    N0>>=1;
    for(int i=0;i<stride;++i)for(int j=0;j<N0;++j){
        float t1=.70710678f*X[stride*2*j+i],t2=.70710678f*X[stride*(2*j+1)+i];
        X[stride*2*j+i]=t1+t2;
        X[stride*(2*j+1)+i]=t1-t2;
    }
}

void sauti_opus_celt_renorm_asm(float *X,int N,float gain){
    float e=EPSILON;
    for(int i=0;i<N;++i)e+=X[i]*X[i];
    float g=gain/sqrtf(e);
    for(int i=0;i<N;++i)X[i]*=g;
}

void sauti_opus_celt_denorm_asm(const float *X,float *freq,const float *bandLogE,int start,int end,int M,int silence){
    int N=M*SHORT_MDCT,bound=M*sauti_opus_eband5ms[end];
    if(silence){bound=0;start=end=0;}
    float *f=freq;
    const float *x=X+M*sauti_opus_eband5ms[start];
    for(int i=0;i<M*sauti_opus_eband5ms[start];++i)*f++=0;
    for(int i=start;i<end;++i){
        int j=M*sauti_opus_eband5ms[i],band_end=M*sauti_opus_eband5ms[i+1];
        float lg=bandLogE[i]+sauti_opus_emeans[i];
        float g=fexp2(lg<32.f?lg:32.f);
        do *f++=*x++*g;while(++j<band_end);
    }
    for(int i=bound;i<N;++i)freq[i]=0;
}

void sauti_opus_celt_stereo_merge_asm(float *X,float *Y,float mid,int N){
    float xp=0,side=0;
    for(int j=0;j<N;++j){xp+=Y[j]*X[j];side+=Y[j]*Y[j];}
    xp=mid*xp;
    float mid2=mid;
    float El=mid2*mid2+side-2*xp,Er=mid2*mid2+side+2*xp;
    if(Er<6e-4f||El<6e-4f){
        memcpy(Y,X,sizeof(float)*(size_t)N);
        return;
    }
    float lgain=1.f/sqrtf(El),rgain=1.f/sqrtf(Er);
    for(int j=0;j<N;++j){
        float l=mid*X[j],r=Y[j];
        X[j]=lgain*(l-r);
        Y[j]=rgain*(l+r);
    }
}
