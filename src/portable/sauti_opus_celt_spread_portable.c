/* C equivalent of sauti_opus_celt_spread.asm. PORTABLE=1 and MSan. */
#include <math.h>
#include <string.h>
#include "../decoders/modern/opus/sauti_opus_tables.h"

#define SPREAD_NONE 0
#define MAX_N 960

static void exp_rotation1(float *X,int len,int stride,float c,float s){
    float ms=-s;
    float *p=X;
    for(int i=0;i<len-stride;++i){
        float x1=p[0],x2=p[stride];
        p[stride]=c*x2+s*x1;
        *p++=c*x1+ms*x2;
    }
    p=&X[len-2*stride-1];
    for(int i=len-2*stride-1;i>=0;--i){
        float x1=p[0],x2=p[stride];
        p[stride]=c*x2+s*x1;
        *p--=c*x1+ms*x2;
    }
}

void sauti_opus_celt_exp_rotation_asm(float *X,int len,int dir,int stride,int K,int spread){
    static const int spread_factor[3]={15,10,5};
    if(2*K>=len||spread==SPREAD_NONE)return;
    int factor=spread_factor[spread-1];
    float gain=(float)len/(float)(len+factor*K);
    float theta=0.5f*gain*gain;
    float c=(float)cos(0.5*3.14159265358979323846*theta),s=(float)cos(0.5*3.14159265358979323846*(1.0-theta));
    int stride2=0;
    if(len>=8*stride){
        stride2=1;
        while((stride2*stride2+stride2)*stride+(stride>>2)<len)stride2++;
    }
    len/=stride;
    for(int i=0;i<stride;++i){
        if(dir<0){
            if(stride2)exp_rotation1(X+i*len,len,stride2,s,c);
            exp_rotation1(X+i*len,len,1,c,s);
        }else{
            exp_rotation1(X+i*len,len,1,c,-s);
            if(stride2)exp_rotation1(X+i*len,len,stride2,s,-c);
        }
    }
}

void sauti_opus_celt_deinterleave_hadamard_asm(float *X,int N0,int stride,int hadamard){
    float tmp[MAX_N];
    int N=N0*stride;
    if(hadamard){
        const int *ordery=sauti_opus_ordery+stride-2;
        for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[ordery[i]*N0+j]=X[j*stride+i];
    }else for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[i*N0+j]=X[j*stride+i];
    memcpy(X,tmp,sizeof(float)*(size_t)N);
}

void sauti_opus_celt_interleave_hadamard_asm(float *X,int N0,int stride,int hadamard){
    float tmp[MAX_N];
    int N=N0*stride;
    if(hadamard){
        const int *ordery=sauti_opus_ordery+stride-2;
        for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[j*stride+i]=X[ordery[i]*N0+j];
    }else for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[j*stride+i]=X[i*N0+j];
    memcpy(X,tmp,sizeof(float)*(size_t)N);
}
