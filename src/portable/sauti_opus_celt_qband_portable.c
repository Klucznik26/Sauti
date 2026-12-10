/* C equivalent of sauti_opus_celt_qband.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <math.h>
#include <string.h>
#include <stdint.h>

#define NBANDS 21
#define BITRES 3

typedef struct {
    int i,intensity,spread,tf_change,disable_inv;
    SautiOpusRange *rd;
    int32_t remaining_bits;
    uint32_t seed;
} BandCtx;
typedef struct {int inv,imid,iside,delta,itheta,qalloc;} SplitCtx;

static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}
static uint32_t lcg_rand(uint32_t seed){return 1664525u*seed+1013904223u;}
static int get_pulses(int i){return i<8?i:(8+(i&7))<<((i>>3)-1);}

void sauti_opus_celt_compute_theta_asm(BandCtx *ctx,SplitCtx *sctx,int N,int *b,int B,int B0,int LM,int stereo,int *fill);
int sauti_opus_celt_bits2pulses_asm(int band,int LM,int bits);
int sauti_opus_celt_pulses2bits_asm(int band,int LM,int pulses);
unsigned sauti_opus_celt_alg_unquant_asm(float *X,int N,int K,int spread,int B,SautiOpusRange *rd,float gain);
void sauti_opus_celt_renorm_asm(float *X,int N,float gain);
void sauti_opus_celt_haar1_asm(float *X,int N0,int stride);
void sauti_opus_celt_deinterleave_hadamard_asm(float *X,int N0,int stride,int hadamard);
void sauti_opus_celt_interleave_hadamard_asm(float *X,int N0,int stride,int hadamard);
void sauti_opus_celt_stereo_merge_asm(float *X,float *Y,float mid,int N);

unsigned sauti_opus_celt_quant_band_n1_asm(BandCtx *ctx,float *X,float *Y,float *lowband_out);
unsigned sauti_opus_celt_quant_partition_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float gain,int fill);
unsigned sauti_opus_celt_quant_band_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill);
unsigned sauti_opus_celt_quant_band_stereo_asm(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill);

unsigned sauti_opus_celt_quant_band_n1_asm(BandCtx *ctx,float *X,float *Y,float *lowband_out){
    float *x=X;
    int stereo=Y!=NULL;
    for(int c=0;c<1+stereo;++c){
        int sign=0;
        if(ctx->remaining_bits>=1<<BITRES){
            sign=(int)sauti_opus_range_bits(ctx->rd,1);
            ctx->remaining_bits-=1<<BITRES;
        }
        x[0]=sign?-1.f:1.f;
        x=Y;
    }
    if(lowband_out)lowband_out[0]=X[0];
    return 1;
}

unsigned sauti_opus_celt_quant_partition_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float gain,int fill){
    int i=ctx->i,B0=B;
    unsigned cm=0;
    const uint8_t *cache=sauti_opus_cache_bits+sauti_opus_cache_index[(LM+1)*NBANDS+i];
    if(LM!=-1&&b>cache[cache[0]]+12&&N>2){
        SplitCtx sctx;
        float *Y;
        N>>=1;
        Y=X+N;
        LM-=1;
        if(B==1)fill=(fill&1)|(fill<<1);
        B=(B+1)>>1;
        sauti_opus_celt_compute_theta_asm(ctx,&sctx,N,&b,B,B0,LM,0,&fill);
        float mid=(1.f/32768)*(float)sctx.imid,side=(1.f/32768)*(float)sctx.iside;
        int delta=sctx.delta,itheta=sctx.itheta;
        if(B0>1&&(itheta&0x3fff)){
            if(itheta>8192)delta-=delta>>(4-LM);
            else delta=imin(0,delta+(N<<BITRES>>(5-LM)));
        }
        int mbits=imax(0,imin(b,(b-delta)/2)),sbits=b-mbits;
        ctx->remaining_bits-=sctx.qalloc;
        float *next_lowband2=lowband?lowband+N:NULL;
        int32_t rebalance=ctx->remaining_bits;
        if(mbits>=sbits){
            cm=sauti_opus_celt_quant_partition_asm(ctx,X,N,mbits,B,lowband,LM,gain*mid,fill);
            rebalance=mbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=0)sbits+=rebalance-(3<<BITRES);
            cm|=sauti_opus_celt_quant_partition_asm(ctx,Y,N,sbits,B,next_lowband2,LM,gain*side,fill>>B)<<(B0>>1);
        }else{
            cm=sauti_opus_celt_quant_partition_asm(ctx,Y,N,sbits,B,next_lowband2,LM,gain*side,fill>>B)<<(B0>>1);
            rebalance=sbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=16384)mbits+=rebalance-(3<<BITRES);
            cm|=sauti_opus_celt_quant_partition_asm(ctx,X,N,mbits,B,lowband,LM,gain*mid,fill);
        }
    }else{
        int q=sauti_opus_celt_bits2pulses_asm(i,LM,b);
        int curr_bits=sauti_opus_celt_pulses2bits_asm(i,LM,q);
        ctx->remaining_bits-=curr_bits;
        while(ctx->remaining_bits<0&&q>0){
            ctx->remaining_bits+=curr_bits;
            q--;
            curr_bits=sauti_opus_celt_pulses2bits_asm(i,LM,q);
            ctx->remaining_bits-=curr_bits;
        }
        if(q!=0){
            int K=get_pulses(q);
            cm=sauti_opus_celt_alg_unquant_asm(X,N,K,ctx->spread,B,ctx->rd,gain);
        }else{
            unsigned cm_mask=(unsigned)((1UL<<B)-1);
            fill&=(int)cm_mask;
            if(!fill){
                memset(X,0,sizeof(float)*(size_t)N);
            }else{
                if(lowband==NULL){
                    for(int j=0;j<N;++j){
                        ctx->seed=lcg_rand(ctx->seed);
                        X[j]=(float)((int32_t)ctx->seed>>20);
                    }
                    cm=cm_mask;
                }else{
                    for(int j=0;j<N;++j){
                        ctx->seed=lcg_rand(ctx->seed);
                        float tmp=(ctx->seed&0x8000)?(1.0f/256):-(1.0f/256);
                        X[j]=lowband[j]+tmp;
                    }
                    cm=(unsigned)fill;
                }
                sauti_opus_celt_renorm_asm(X,N,gain);
            }
        }
    }
    return cm;
}

unsigned sauti_opus_celt_quant_band_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill){
    static const uint8_t bit_interleave_table[16]={0,1,1,1,2,3,3,3,2,3,3,3,2,3,3,3};
    static const uint8_t bit_deinterleave_table[16]={0x00,0x03,0x0C,0x0F,0x30,0x33,0x3C,0x3F,0xC0,0xC3,0xCC,0xCF,0xF0,0xF3,0xFC,0xFF};
    int N0=N,N_B=N,N_B0,B0=B,time_divide=0,recombine=0;
    unsigned cm;
    int tf_change=ctx->tf_change;
    int longBlocks=B0==1;
    N_B/=B;
    if(N==1)return sauti_opus_celt_quant_band_n1_asm(ctx,X,NULL,lowband_out);
    if(tf_change>0)recombine=tf_change;
    if(lowband_scratch&&lowband&&(recombine||((N_B&1)==0&&tf_change<0)||B0>1)){
        memcpy(lowband_scratch,lowband,sizeof(float)*(size_t)N);
        lowband=lowband_scratch;
    }
    for(int k=0;k<recombine;++k){
        if(lowband)sauti_opus_celt_haar1_asm(lowband,N>>k,1<<k);
        fill=bit_interleave_table[fill&0xF]|bit_interleave_table[fill>>4]<<2;
    }
    B>>=recombine;
    N_B<<=recombine;
    while((N_B&1)==0&&tf_change<0){
        if(lowband)sauti_opus_celt_haar1_asm(lowband,N_B,B);
        fill|=fill<<B;
        B<<=1;
        N_B>>=1;
        time_divide++;
        tf_change++;
    }
    B0=B;
    N_B0=N_B;
    if(B0>1){
        if(lowband)sauti_opus_celt_deinterleave_hadamard_asm(lowband,N_B>>recombine,B0<<recombine,longBlocks);
    }
    cm=sauti_opus_celt_quant_partition_asm(ctx,X,N,b,B,lowband,LM,gain,fill);
    if(B0>1)sauti_opus_celt_interleave_hadamard_asm(X,N_B>>recombine,B0<<recombine,longBlocks);
    N_B=N_B0;
    B=B0;
    for(int k=0;k<time_divide;++k){
        B>>=1;
        N_B<<=1;
        cm|=cm>>B;
        sauti_opus_celt_haar1_asm(X,N_B,B);
    }
    for(int k=0;k<recombine;++k){
        cm=bit_deinterleave_table[cm];
        sauti_opus_celt_haar1_asm(X,N0>>k,1<<k);
    }
    B<<=recombine;
    if(lowband_out){
        float n=sqrtf((float)N0);
        for(int j=0;j<N0;++j)lowband_out[j]=n*X[j];
    }
    cm&=(1u<<B)-1;
    return cm;
}

unsigned sauti_opus_celt_quant_band_stereo_asm(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill){
    SplitCtx sctx;
    unsigned cm;
    int orig_fill,mbits,sbits;
    if(N==1)return sauti_opus_celt_quant_band_n1_asm(ctx,X,Y,lowband_out);
    orig_fill=fill;
    sauti_opus_celt_compute_theta_asm(ctx,&sctx,N,&b,B,B,LM,1,&fill);
    int inv=sctx.inv,delta=sctx.delta,itheta=sctx.itheta,qalloc=sctx.qalloc;
    float mid=(1.f/32768)*(float)sctx.imid,side=(1.f/32768)*(float)sctx.iside;
    if(N==2){
        int sign=0;
        mbits=b;
        sbits=0;
        if(itheta!=0&&itheta!=16384)sbits=1<<BITRES;
        mbits-=sbits;
        int c=itheta>8192;
        ctx->remaining_bits-=qalloc+sbits;
        float *x2=c?Y:X,*y2=c?X:Y;
        if(sbits)sign=(int)sauti_opus_range_bits(ctx->rd,1);
        sign=1-2*sign;
        cm=sauti_opus_celt_quant_band_asm(ctx,x2,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,orig_fill);
        y2[0]=-sign*x2[1];
        y2[1]=sign*x2[0];
        X[0]=mid*X[0];
        X[1]=mid*X[1];
        Y[0]=side*Y[0];
        Y[1]=side*Y[1];
        float tmp=X[0];
        X[0]=tmp-Y[0];
        Y[0]=tmp+Y[0];
        tmp=X[1];
        X[1]=tmp-Y[1];
        Y[1]=tmp+Y[1];
    }else{
        int32_t rebalance;
        mbits=imax(0,imin(b,(b-delta)/2));
        sbits=b-mbits;
        ctx->remaining_bits-=qalloc;
        rebalance=ctx->remaining_bits;
        if(mbits>=sbits){
            cm=sauti_opus_celt_quant_band_asm(ctx,X,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,fill);
            rebalance=mbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=0)sbits+=rebalance-(3<<BITRES);
            cm|=sauti_opus_celt_quant_band_asm(ctx,Y,N,sbits,B,NULL,LM,NULL,side,NULL,fill>>B);
        }else{
            cm=sauti_opus_celt_quant_band_asm(ctx,Y,N,sbits,B,NULL,LM,NULL,side,NULL,fill>>B);
            rebalance=sbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=16384)mbits+=rebalance-(3<<BITRES);
            cm|=sauti_opus_celt_quant_band_asm(ctx,X,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,fill);
        }
        sauti_opus_celt_stereo_merge_asm(X,Y,mid,N);
    }
    if(inv)for(int j=0;j<N;++j)Y[j]=-Y[j];
    return cm;
}
