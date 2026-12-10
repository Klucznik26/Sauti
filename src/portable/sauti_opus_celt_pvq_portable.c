/* C equivalent of sauti_opus_celt_pvq.asm. PORTABLE=1 and MSan. */
#include <math.h>
#include "../decoders/modern/opus/sauti_opus_range.h"

#define SPREAD_NONE 0

static void unext(uint32_t *u,unsigned len,uint32_t u0){
    unsigned j=1;
    do{
        uint32_t u1=u[j]+u[j-1]+u0;
        u[j-1]=u0;
        u0=u1;
    }while(++j<len);
    u[j-1]=u0;
}
static void uprev(uint32_t *u,unsigned n,uint32_t u0){
    unsigned j=1;
    do{
        uint32_t u1=u[j]-u[j-1]-u0;
        u[j-1]=u0;
        u0=u1;
    }while(++j<n);
    u[j-1]=u0;
}
static uint32_t pvq_row(unsigned n,unsigned k,uint32_t *u){
    unsigned len=k+2;
    u[0]=0;
    u[1]=1;
    for(unsigned i=2;i<len;++i)u[i]=(i<<1)-1;
    for(unsigned i=2;i<n;++i)unext(u+1,k+1,1);
    return u[k]+u[k+1];
}
static float pvq_decode(int *y,int n,int k,SautiOpusRange *rd){
    uint32_t u[160];
    uint32_t idx=sauti_opus_range_uint(rd,pvq_row((unsigned)n,(unsigned)k,u));
    float yy=0;
    int j=0;
    do{
        uint32_t p=u[k+1];
        int s=-(idx>=p);
        idx-=p&(uint32_t)s;
        int yj=k;
        p=u[k];
        while(p>idx)p=u[--k];
        idx-=p;
        yj-=k;
        int val=(yj+s)^s;
        y[j]=val;
        yy+=(float)(val*val);
        uprev(u,(unsigned)k+2,0);
    }while(++j<n);
    return yy;
}
void sauti_opus_celt_exp_rotation_asm(float *X,int len,int dir,int stride,int K,int spread);

unsigned sauti_opus_celt_alg_unquant_asm(float *X,int N,int K,int spread,int B,SautiOpusRange *rd,float gain){
    int iy[256];
    float yy=pvq_decode(iy,N,K,rd);
    float g=gain/sqrtf(yy);
    for(int i=0;i<N;++i)X[i]=g*(float)iy[i];
    sauti_opus_celt_exp_rotation_asm(X,N,-1,B,K,spread);
    if(B<=1)return 1;
    int N0=N/B;
    unsigned cm=0;
    for(int i=0;i<B;++i){
        unsigned tmp=0;
        for(int j=0;j<N0;++j)tmp|=(unsigned)iy[i*N0+j];
        cm|=(tmp!=0)<<i;
    }
    return cm;
}
