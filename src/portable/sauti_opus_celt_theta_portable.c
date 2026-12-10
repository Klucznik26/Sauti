/* C equivalent of sauti_opus_celt_theta.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>

#define BITRES 3
#define QTHETA_OFFSET 4
#define QTHETA_OFFSET_TWOPHASE 16

typedef struct {
    int i,intensity,spread,tf_change,disable_inv;
    SautiOpusRange *rd;
    int32_t remaining_bits;
    uint32_t seed;
} BandCtx;

typedef struct {int inv,imid,iside,delta,itheta,qalloc;} SplitCtx;

static int imin(int a,int b){return a<b?a:b;}
static int ilog32(uint32_t v){int n=0;while(v){++n;v>>=1;}return n;}
static int frac_mul16(int a,int b){return (16384+a*b)>>15;}

static uint32_t isqrt32(uint32_t v){
    uint32_t r=0;
    int bshift=(ilog32(v)-1)>>1;
    uint32_t b=1u<<bshift;
    do{
        uint32_t t=((r<<1)+b)<<bshift;
        if(t<=v){v-=t;r+=b;}
        b>>=1;
    }while(bshift-->0);
    return r;
}

static int16_t bitexact_cos(int16_t x){
    int32_t tmp=(4096+((int32_t)x*x))>>13;
    int16_t x2=(int16_t)tmp;
    x2=(int16_t)((32767-x2)+frac_mul16(x2,(-7651+frac_mul16(x2,(8277+frac_mul16(-626,x2))))));
    return (int16_t)(1+x2);
}

static int bitexact_log2tan(int isin,int icos){
    int lc=ilog32((uint32_t)icos),ls=ilog32((uint32_t)isin);
    icos<<=15-lc;
    isin<<=15-ls;
    return (ls-lc)*(1<<11)+frac_mul16(isin,frac_mul16(isin,-2597)+7932)-frac_mul16(icos,frac_mul16(icos,-2597)+7932);
}

int sauti_opus_celt_compute_qn_asm(int N,int b,int offset,int pulse_cap,int stereo){
    static const int16_t exp2_table8[8]={16384,17866,19483,21247,23170,25267,27554,30048};
    int N2=2*N-1;
    if(stereo&&N==2)N2--;
    int qb=(b+N2*offset)/N2;
    qb=imin(b-pulse_cap-(4<<BITRES),qb);
    qb=imin(8<<BITRES,qb);
    if(qb<(1<<BITRES>>1))return 1;
    int qn=exp2_table8[qb&7]>>(14-(qb>>BITRES));
    return (qn+1)>>1<<1;
}

void sauti_opus_celt_compute_theta_asm(BandCtx *ctx,SplitCtx *sctx,int N,int *b,int B,int B0,int LM,int stereo,int *fill){
    int qn,itheta=0,delta,imid,iside,inv=0;
    SautiOpusRange *rd=ctx->rd;
    int i=ctx->i;
    int pulse_cap=sauti_opus_logn400[i]+LM*(1<<BITRES);
    int offset=(pulse_cap>>1)-(stereo&&N==2?QTHETA_OFFSET_TWOPHASE:QTHETA_OFFSET);
    qn=sauti_opus_celt_compute_qn_asm(N,*b,offset,pulse_cap,stereo);
    if(stereo&&i>=ctx->intensity)qn=1;
    uint32_t tell=sauti_opus_range_tell_frac(rd);
    if(qn!=1){
        if(stereo&&N>2){
            int p0=3,x,x0=qn/2,ft=p0*(x0+1)+x0;
            int fs=(int)sauti_opus_range_decode(rd,(unsigned)ft);
            if(fs<(x0+1)*p0)x=fs/p0;else x=x0+1+(fs-(x0+1)*p0);
            sauti_opus_range_update(rd,(unsigned)(x<=x0?p0*x:(x-1-x0)+(x0+1)*p0),(unsigned)(x<=x0?p0*(x+1):(x-x0)+(x0+1)*p0),(unsigned)ft);
            itheta=x;
        }else if(B0>1||stereo){
            itheta=(int)sauti_opus_range_uint(rd,(uint32_t)qn+1);
        }else{
            int fs,fl,ft=((qn>>1)+1)*((qn>>1)+1);
            int fm=(int)sauti_opus_range_decode(rd,(unsigned)ft);
            if(fm<((qn>>1)*((qn>>1)+1)>>1)){
                itheta=((int)isqrt32(8*(uint32_t)fm+1)-1)>>1;
                fs=itheta+1;
                fl=itheta*(itheta+1)>>1;
            }else{
                itheta=(2*(qn+1)-(int)isqrt32(8*(uint32_t)(ft-fm-1)+1))>>1;
                fs=qn+1-itheta;
                fl=ft-((qn+1-itheta)*(qn+2-itheta)>>1);
            }
            sauti_opus_range_update(rd,(unsigned)fl,(unsigned)(fl+fs),(unsigned)ft);
        }
        itheta=(int)((int32_t)itheta*16384/qn);
    }else if(stereo){
        if(*b>2<<BITRES&&ctx->remaining_bits>2<<BITRES)inv=sauti_opus_range_bit_logp(rd,2);
        else inv=0;
        if(ctx->disable_inv)inv=0;
        itheta=0;
    }
    int qalloc=(int)(sauti_opus_range_tell_frac(rd)-tell);
    *b-=qalloc;
    if(itheta==0){
        imid=32767;
        iside=0;
        *fill&=(1<<B)-1;
        delta=-16384;
    }else if(itheta==16384){
        imid=0;
        iside=32767;
        *fill&=((1<<B)-1)<<B;
        delta=16384;
    }else{
        imid=bitexact_cos((int16_t)itheta);
        iside=bitexact_cos((int16_t)(16384-itheta));
        delta=frac_mul16((N-1)<<7,bitexact_log2tan(iside,imid));
    }
    sctx->inv=inv;
    sctx->imid=imid;
    sctx->iside=iside;
    sctx->delta=delta;
    sctx->itheta=itheta;
    sctx->qalloc=qalloc;
}
