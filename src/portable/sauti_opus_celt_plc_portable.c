/* C equivalent of sauti_opus_celt_plc.asm. PORTABLE=1 and MSan. */
#include <string.h>

#define DECODE_BUFFER 2048
#define OVERLAP 120
#define MAX_N 960
#define CELT_LPC_ORDER 24

void sauti_opus_celt_lpc_asm(float *lpc,const float *ac,int p){
    float error=ac[0];
    memset(lpc,0,sizeof(float)*(size_t)p);
    if(ac[0]>1e-10f){
        for(int i=0;i<p;++i){
            float rr=0;
            for(int j=0;j<i;++j)rr+=lpc[j]*ac[i-j];
            rr+=ac[i+1];
            float r=-rr/error;
            lpc[i]=r;
            for(int j=0;j<((i+1)>>1);++j){
                float t1=lpc[j],t2=lpc[i-1-j];
                lpc[j]=t1+r*t2;
                lpc[i-1-j]=t2+r*t1;
            }
            error=error-r*r*error;
            if(error<=.001f*ac[0])break;
        }
    }
}

void sauti_opus_celt_autocorr_asm(const float *x,float *ac,const float *window,int overlap,int lag,int n){
    float xx[DECODE_BUFFER];
    const float *xp=x;
    int fastN=n-lag;
    if(overlap){
        for(int i=0;i<n;++i)xx[i]=x[i];
        for(int i=0;i<overlap;++i){xx[i]=x[i]*window[i];xx[n-i-1]=x[n-i-1]*window[i];}
        xp=xx;
    }
    for(int k=0;k<=lag;++k){
        float a=0,d=0;
        for(int j=0;j<fastN;++j)a+=xp[j]*xp[j+k];
        for(int i=k+fastN;i<n;++i)d+=xp[i]*xp[i-k];
        ac[k]=a+d;
    }
}

void sauti_opus_celt_fir_asm(const float *x,const float *num,float *y,int N,int ord){
    for(int i=0;i<N;++i){
        float sum=x[i];
        for(int j=0;j<ord;++j)sum+=num[ord-j-1]*x[i+j-ord];
        y[i]=sum;
    }
}

void sauti_opus_celt_iir_asm(const float *x,const float *den,float *y_out,int N,int ord,float *mem){
    float rden[CELT_LPC_ORDER],y[MAX_N+OVERLAP+CELT_LPC_ORDER];
    int i;
    for(i=0;i<ord;++i)rden[i]=den[ord-i-1];
    for(i=0;i<ord;++i)y[i]=-mem[ord-i-1];
    for(;i<N+ord;++i)y[i]=0;
    for(i=0;i<N-3;i+=4){
        float sum[4];
        for(int k=0;k<4;++k){
            sum[k]=x[i+k];
            for(int j=0;j<ord;++j)sum[k]+=rden[j]*y[i+k+j];
        }
        y[i+ord]=-sum[0];
        y_out[i]=sum[0];
        sum[1]+=y[i+ord]*den[0];
        y[i+ord+1]=-sum[1];
        y_out[i+1]=sum[1];
        sum[2]+=y[i+ord+1]*den[0];
        sum[2]+=y[i+ord]*den[1];
        y[i+ord+2]=-sum[2];
        y_out[i+2]=sum[2];
        sum[3]+=y[i+ord+2]*den[0];
        sum[3]+=y[i+ord+1]*den[1];
        sum[3]+=y[i+ord]*den[2];
        y[i+ord+3]=-sum[3];
        y_out[i+3]=sum[3];
    }
    for(;i<N;++i){
        float sum=x[i];
        for(int j=0;j<ord;++j)sum-=rden[j]*y[i+j];
        y[i+ord]=sum;
        y_out[i]=sum;
    }
    for(i=0;i<ord;++i)mem[i]=y_out[N-i-1];
}
