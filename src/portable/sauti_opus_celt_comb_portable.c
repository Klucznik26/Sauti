/* C equivalent of sauti_opus_celt_comb.asm. PORTABLE=1 and MSan. */
#include <string.h>

#define COMB_MINPERIOD 15
#define SIG_SAT 300000000.0f

void sauti_opus_celt_comb_asm(float *y,const float *x,int T0,int T1,int N,float g0,float g1,int tapset0,int tapset1,const float *window,int overlap){
    static const float gains[3][3]={{0.3066406250f,0.2170410156f,0.1296386719f},{0.4638671875f,0.2680664062f,0.f},{0.7998046875f,0.1000976562f,0.f}};
    if(g0==0&&g1==0){
        if(x!=y)memmove(y,x,sizeof(float)*(size_t)N);
        return;
    }
    if(T0<COMB_MINPERIOD)T0=COMB_MINPERIOD;
    if(T1<COMB_MINPERIOD)T1=COMB_MINPERIOD;
    float g00=g0*gains[tapset0][0],g01=g0*gains[tapset0][1],g02=g0*gains[tapset0][2];
    float g10=g1*gains[tapset1][0],g11=g1*gains[tapset1][1],g12=g1*gains[tapset1][2];
    float x1=x[-T1+1],x2=x[-T1],x3=x[-T1-1],x4=x[-T1-2],x0;
    if(g0==g1&&T0==T1&&tapset0==tapset1)overlap=0;
    int i;
    for(i=0;i<overlap;++i){
        x0=x[i-T1+2];
        float f=window[i]*window[i];
        float v=x[i]+((1.f-f)*g00)*x[i-T0]+((1.f-f)*g01)*(x[i-T0+1]+x[i-T0-1])+((1.f-f)*g02)*(x[i-T0+2]+x[i-T0-2])
               +(f*g10)*x2+(f*g11)*(x1+x3)+(f*g12)*(x0+x4);
        y[i]=v>SIG_SAT?SIG_SAT:v<-SIG_SAT?-SIG_SAT:v;
        x4=x3;x3=x2;x2=x1;x1=x0;
    }
    if(g1==0){
        if(x!=y)memmove(y+overlap,x+overlap,sizeof(float)*(size_t)(N-overlap));
        return;
    }
    x4=x[i-T1-2];x3=x[i-T1-1];x2=x[i-T1];x1=x[i-T1+1];
    for(;i<N;++i){
        x0=x[i-T1+2];
        float v=x[i]+g10*x2+g11*(x1+x3)+g12*(x0+x4);
        y[i]=v>SIG_SAT?SIG_SAT:v<-SIG_SAT?-SIG_SAT:v;
        x4=x3;x3=x2;x2=x1;x1=x0;
    }
}
