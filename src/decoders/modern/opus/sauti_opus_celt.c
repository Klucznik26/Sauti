/* CELT decoder of Opus, float arithmetic, written from RFC 6716 section 4.3 and the structure of the reference decoder (libopus 1.5.2, BSD-3-Clause; only the constant tables come
 * from it, see sauti_opus_tables.c and docs/POCHODZENIE_DANYCH.md).  Standard mode only: 48 kHz, frames of 120 << lm samples, 21 bands. */
#include "sauti_opus_celt.h"
#include "sauti_opus_tables.h"
#include <math.h>
#ifdef SAUTI_OPUS_DEBUG
#include <stdio.h>
#endif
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
static int ilog32(uint32_t v){int n=0;while(v){++n;v>>=1;}return n;}
static float fexp2(float x){return (float)exp(0.6931471805599453094*(double)x);}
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

static uint32_t lcg_rand(uint32_t seed){return 1664525u*seed+1013904223u;}

/* ---- inverse MDCT ---- */
static void fft_rec(const Cx *in,size_t istride,Cx *out,unsigned n,const Cx *tw,unsigned n0){
    if(n==1){out[0]=in[0];return;}
    unsigned p=(n%4==0)?4:(n%2==0)?2:(n%3==0)?3:5;
    unsigned m=n/p;
    for(unsigned q=0;q<p;++q)fft_rec(in+q*istride,istride*p,out+q*m,m,tw,n0);
    Cx t[5],o[5];
    unsigned step=n0/n;
    for(unsigned k=0;k<m;++k){
        for(unsigned q=0;q<p;++q){
            Cx w=tw[(size_t)q*k*step%n0],v=out[q*m+k];
            t[q].r=v.r*w.r-v.i*w.i;
            t[q].i=v.r*w.i+v.i*w.r;
        }
        for(unsigned r=0;r<p;++r){
            Cx s=t[0];
            for(unsigned q=1;q<p;++q){
                Cx w=tw[(size_t)(((size_t)q*r*m)%n)*step%n0];
                s.r+=t[q].r*w.r-t[q].i*w.i;
                s.i+=t[q].r*w.i+t[q].i*w.r;
            }
            o[r]=s;
        }
        for(unsigned r=0;r<p;++r)out[r*m+k]=o[r];
    }
}

/* in: N/2 coefficients at in[stride*k]; out: receives N/2 + overlap/2 .. samples as in the reference layout (see the decoder: the first overlap/2 samples of `out` hold the tail of the
 * previous block and are combined by the windowed mirror). */
static void imdct(const MdctSize *ms,unsigned n,const float *in,float *out,const float *window,int overlap,int stride){
    int N=(int)n,N2=N>>1,N4=N>>2;
    const float *t=ms->trig;
    Cx z[480]={{0,0}},f[480];
    const float *xp1=in,*xp2=in+(size_t)stride*(size_t)(N2-1);
    for(int i=0;i<N4;++i){
        float yr=xp2[0]*t[i]+xp1[0]*t[N4+i];
        float yi=xp1[0]*t[i]-xp2[0]*t[N4+i];
        z[i].r=yi;
        z[i].i=yr;
        xp1+=2*stride;
        xp2-=2*stride;
    }
    fft_rec(z,1,f,(unsigned)N4,ms->tw,(unsigned)N4);
    float *yp0=out+(overlap>>1);
    for(int i=0;i<N4;++i){yp0[2*i]=f[i].r;yp0[2*i+1]=f[i].i;}
    float *yp1=out+(overlap>>1)+N2-2;
    for(int i=0;i<((N4+1)>>1);++i){
        float re=yp0[1],im=yp0[0];
        float t0=t[i],t1=t[N4+i];
        float yr=re*t0+im*t1,yi=re*t1-im*t0;
        re=yp1[1];
        im=yp1[0];
        yp0[0]=yr;
        yp1[1]=yi;
        t0=t[N4-i-1];
        t1=t[N2-i-1];
        yr=re*t0+im*t1;
        yi=re*t1-im*t0;
        yp1[0]=yr;
        yp0[1]=yi;
        yp0+=2;
        yp1-=2;
    }
    float *xq=out+overlap-1,*yq=out;
    const float *w1=window,*w2=window+overlap-1;
    for(int i=0;i<overlap/2;++i){
        float x1=*xq,x2=*yq;
        *yq++=*w2*x2-*w1*x1;
        *xq--=*w1*x2+*w2*x1;
        ++w1;
        --w2;
    }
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

/* ---- PVQ (RFC 6716 section 4.3.4.1) ---- */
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
/* Decodes the pulse vector with `k` pulses in `n` dimensions; returns the energy sum(y^2). */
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
static void exp_rotation(float *X,int len,int dir,int stride,int K,int spread){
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
static unsigned alg_unquant(float *X,int N,int K,int spread,int B,SautiOpusRange *rd,float gain){
    int iy[256];
    float yy=pvq_decode(iy,N,K,rd);
    float g=gain/sqrtf(yy);
    for(int i=0;i<N;++i)X[i]=g*(float)iy[i];
    exp_rotation(X,N,-1,B,K,spread);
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
static void renormalise_vector(float *X,int N,float gain){
    float e=EPSILON;
    for(int i=0;i<N;++i)e+=X[i]*X[i];
    float g=gain/sqrtf(e);
    for(int i=0;i<N;++i)X[i]*=g;
}

/* ---- allocation (RFC 6716 section 4.3.3) ---- */
static int get_pulses(int i){return i<8?i:(8+(i&7))<<((i>>3)-1);}
static const int16_t *eb(void){return sauti_opus_eband5ms;}
static int band_width(int i){return eb()[i+1]-eb()[i];}

static int bits2pulses(int band,int LM,int bits){
    LM++;
    const uint8_t *cache=sauti_opus_cache_bits+sauti_opus_cache_index[LM*NBANDS+band];
    int lo=0,hi=cache[0];
    bits--;
    for(int i=0;i<LOG_MAX_PSEUDO;++i){
        int mid=(lo+hi+1)>>1;
        if((int)cache[mid]>=bits)hi=mid;else lo=mid;
    }
    if(bits-(lo==0?-1:(int)cache[lo])<=(int)cache[hi]-bits)return lo;
    return hi;
}
static int pulses2bits(int band,int LM,int pulses){
    LM++;
    const uint8_t *cache=sauti_opus_cache_bits+sauti_opus_cache_index[LM*NBANDS+band];
    return pulses==0?0:cache[pulses]+1;
}

static int compute_allocation(int start,int end,const int *offsets,const int *cap,int alloc_trim,int *intensity,int *dual_stereo,int32_t total,int32_t *balance_out,
                              int *pulses,int *ebits,int *fine_priority,int C,int LM,SautiOpusRange *rd){
    int len=NBANDS;
    int skip_start=start;
    int bits1[NBANDS],bits2[NBANDS],thresh[NBANDS],trim_offset[NBANDS];
    if(total<0)total=0;
    int skip_rsv=total>=1<<BITRES?1<<BITRES:0;
    total-=skip_rsv;
    int intensity_rsv=0,dual_stereo_rsv=0;
    if(C==2){
        intensity_rsv=sauti_opus_log2_frac[end-start];
        if(intensity_rsv>total)intensity_rsv=0;
        else{
            total-=intensity_rsv;
            dual_stereo_rsv=total>=1<<BITRES?1<<BITRES:0;
            total-=dual_stereo_rsv;
        }
    }
    for(int j=start;j<end;++j){
        thresh[j]=imax(C<<BITRES,(3*band_width(j)<<LM<<BITRES)>>4);
        trim_offset[j]=C*band_width(j)*(alloc_trim-5-LM)*(end-j-1)*(1<<(LM+BITRES))>>6;
        if(band_width(j)<<LM==1)trim_offset[j]-=C<<BITRES;
    }
    int lo=1,hi=11-1;
    do{
        int done=0,psum=0,mid=(lo+hi)>>1;
        for(int j=end;j-->start;){
            int N=band_width(j);
            int bitsj=C*N*sauti_opus_band_allocation[mid*len+j]<<LM>>2;
            if(bitsj>0)bitsj=imax(0,bitsj+trim_offset[j]);
            bitsj+=offsets[j];
            if(bitsj>=thresh[j]||done){
                done=1;
                psum+=imin(bitsj,cap[j]);
            }else if(bitsj>=C<<BITRES)psum+=C<<BITRES;
        }
        if(psum>total)hi=mid-1;else lo=mid+1;
    }while(lo<=hi);
    hi=lo--;
    for(int j=start;j<end;++j){
        int N=band_width(j);
        int bits1j=C*N*sauti_opus_band_allocation[lo*len+j]<<LM>>2;
        int bits2j=hi>=11?cap[j]:C*N*sauti_opus_band_allocation[hi*len+j]<<LM>>2;
        if(bits1j>0)bits1j=imax(0,bits1j+trim_offset[j]);
        if(bits2j>0)bits2j=imax(0,bits2j+trim_offset[j]);
        if(lo>0)bits1j+=offsets[j];
        bits2j+=offsets[j];
        if(offsets[j]>0)skip_start=j;
        bits2j=imax(0,bits2j-bits1j);
        bits1[j]=bits1j;
        bits2[j]=bits2j;
    }
    /* interpolation between the two allocation vectors */
    int alloc_floor=C<<BITRES;
    int stereo=C>1;
    int logM=LM<<BITRES;
    int lo2=0,hi2=1<<6;
    int psum;
    for(int i=0;i<6;++i){
        int mid=(lo2+hi2)>>1;
        psum=0;
        int done=0;
        for(int j=end;j-->start;){
            int tmp=bits1[j]+(mid*bits2[j]>>6);
            if(tmp>=thresh[j]||done){
                done=1;
                psum+=imin(tmp,cap[j]);
            }else if(tmp>=alloc_floor)psum+=alloc_floor;
        }
        if(psum>total)hi2=mid;else lo2=mid;
    }
    psum=0;
    int done=0;
    for(int j=end;j-->start;){
        int tmp=bits1[j]+(lo2*bits2[j]>>6);
        if(tmp<thresh[j]&&!done){
            if(tmp>=alloc_floor)tmp=alloc_floor;else tmp=0;
        }else done=1;
        tmp=imin(tmp,cap[j]);
        pulses[j]=tmp;
        psum+=tmp;
    }
    int codedBands;
    for(codedBands=end;;codedBands--){
        int j=codedBands-1;
        if(j<=skip_start){
            total+=skip_rsv;
            break;
        }
        int left=total-psum;
        int percoeff=left/(eb()[codedBands]-eb()[start]);
        left-=(eb()[codedBands]-eb()[start])*percoeff;
        int rem=imax(left-(eb()[j]-eb()[start]),0);
        int bw=eb()[codedBands]-eb()[j];
        int band_bits=pulses[j]+percoeff*bw+rem;
        if(band_bits>=imax(thresh[j],alloc_floor+(1<<BITRES))){
            if(sauti_opus_range_bit_logp(rd,1))break;
            psum+=1<<BITRES;
            band_bits-=1<<BITRES;
        }
        psum-=pulses[j]+intensity_rsv;
        if(intensity_rsv>0)intensity_rsv=sauti_opus_log2_frac[j-start];
        psum+=intensity_rsv;
        if(band_bits>=alloc_floor){
            psum+=alloc_floor;
            pulses[j]=alloc_floor;
        }else pulses[j]=0;
    }
    if(intensity_rsv>0)*intensity=start+(int)sauti_opus_range_uint(rd,(uint32_t)(codedBands+1-start));
    else *intensity=0;
    if(*intensity<=start){
        total+=dual_stereo_rsv;
        dual_stereo_rsv=0;
    }
    if(dual_stereo_rsv>0)*dual_stereo=sauti_opus_range_bit_logp(rd,1);
    else *dual_stereo=0;
    int left=total-psum;
    int percoeff=left/(eb()[codedBands]-eb()[start]);
    left-=(eb()[codedBands]-eb()[start])*percoeff;
    for(int j=start;j<codedBands;++j)pulses[j]+=percoeff*band_width(j);
    for(int j=start;j<codedBands;++j){
        int tmp=imin(left,band_width(j));
        pulses[j]+=tmp;
        left-=tmp;
    }
    int balance=0;
    int j;
    for(j=start;j<codedBands;++j){
        int N0=band_width(j),N=N0<<LM;
        int bit=pulses[j]+balance;
        int excess;
        if(N>1){
            excess=imax(bit-cap[j],0);
            pulses[j]=bit-excess;
            int den=C*N+((C==2&&N>2&&!*dual_stereo&&j<*intensity)?1:0);
            int NClogN=den*(sauti_opus_logn400[j]+logM);
            int offset=(NClogN>>1)-den*21;
            if(N==2)offset+=den<<BITRES>>2;
            if(pulses[j]+offset<den*2<<BITRES)offset+=NClogN>>2;
            else if(pulses[j]+offset<den*3<<BITRES)offset+=NClogN>>3;
            ebits[j]=imax(0,pulses[j]+offset+(den<<(BITRES-1)));
            ebits[j]=(ebits[j]/den)>>BITRES;
            if(C*ebits[j]>(pulses[j]>>BITRES))ebits[j]=pulses[j]>>stereo>>BITRES;
            ebits[j]=imin(ebits[j],MAX_FINE_BITS);
            fine_priority[j]=ebits[j]*(den<<BITRES)>=pulses[j]+offset;
            pulses[j]-=C*ebits[j]<<BITRES;
        }else{
            excess=imax(0,bit-(C<<BITRES));
            pulses[j]=bit-excess;
            ebits[j]=0;
            fine_priority[j]=1;
        }
        if(excess>0){
            int extra_fine=imin(excess>>(stereo+BITRES),MAX_FINE_BITS-ebits[j]);
            ebits[j]+=extra_fine;
            int extra_bits=extra_fine*C<<BITRES;
            fine_priority[j]=extra_bits>=excess-balance;
            excess-=extra_bits;
        }
        balance=excess;
    }
    *balance_out=balance;
    for(;j<end;++j){
        ebits[j]=pulses[j]>>stereo>>BITRES;
        pulses[j]=0;
        fine_priority[j]=ebits[j]<1;
    }
    return codedBands;
}

/* ---- band energies (RFC 6716 section 4.3.2) ---- */
static int laplace_decode(SautiOpusRange *rd,unsigned fs,int decay){
    int val=0;
    unsigned fl,fm=sauti_opus_range_decode_bin(rd,15);
    fl=0;
    if(fm>=fs){
        val++;
        fl=fs;
        unsigned ft=32768-32-fs;
        fs=(ft*(uint32_t)(16384-decay)>>15)+1;
        while(fs>1&&fm>=fl+2*fs){
            fs*=2;
            fl+=fs;
            fs=(((fs-2)*(uint32_t)decay)>>15);
            fs+=1;
            val++;
        }
        if(fs<=1){
            int di=(int)((fm-fl)>>1);
            val+=di;
            fl+=2*(unsigned)di;
        }
        if(fm<fl+fs)val=-val;else fl+=fs;
    }
    sauti_opus_range_update(rd,fl,fl+fs<32768?fl+fs:32768,32768);
    return val;
}

static void unquant_coarse_energy(int start,int end,float *old,int intra,SautiOpusRange *rd,int C,int LM){
    static const uint8_t small_energy_icdf[3]={2,1,0};
    static const float pred_coef[4]={29440/32768.f,26112/32768.f,21248/32768.f,16384/32768.f};
    static const float beta_coef[4]={30147/32768.f,22282/32768.f,12124/32768.f,6554/32768.f};
    const uint8_t *prob_model=sauti_opus_e_prob_model[LM][intra];
    float prev[2]={0,0},coef,beta;
    if(intra){coef=0;beta=4915/32768.f;}
    else{beta=beta_coef[LM];coef=pred_coef[LM];}
    int32_t budget=(int32_t)rd->storage*8;
    for(int i=start;i<end;++i){
        for(int c=0;c<C;++c){
            int qi;
            int32_t tell=sauti_opus_range_tell(rd);
            if(budget-tell>=15){
                int pi=2*imin(i,20);
                qi=laplace_decode(rd,(unsigned)prob_model[pi]<<7,prob_model[pi+1]<<6);
            }else if(budget-tell>=2){
                qi=sauti_opus_range_icdf(rd,small_energy_icdf,2);
                qi=(qi>>1)^-(qi&1);
            }else if(budget-tell>=1)qi=-sauti_opus_range_bit_logp(rd,1);
            else qi=-1;
            float q=(float)qi;
            float *o=&old[i+c*NBANDS];
            if(*o<-9.f)*o=-9.f;
            float tmp=coef*(*o)+prev[c]+q;
            *o=tmp;
            prev[c]=prev[c]+q-beta*q;
        }
    }
}
static void unquant_fine_energy(int start,int end,float *old,const int *fine_quant,SautiOpusRange *rd,int C){
    for(int i=start;i<end;++i){
        if(fine_quant[i]<=0)continue;
        for(int c=0;c<C;++c){
            int q2=(int)sauti_opus_range_bits(rd,(unsigned)fine_quant[i]);
            float offset=((float)q2+.5f)*(float)(1<<(14-fine_quant[i]))*(1.f/16384)-.5f;
            old[i+c*NBANDS]+=offset;
        }
    }
}
static void unquant_energy_finalise(int start,int end,float *old,const int *fine_quant,const int *fine_priority,int bits_left,SautiOpusRange *rd,int C){
    for(int prio=0;prio<2;++prio){
        for(int i=start;i<end&&bits_left>=C;++i){
            if(fine_quant[i]>=MAX_FINE_BITS||fine_priority[i]!=prio)continue;
            for(int c=0;c<C;++c){
                int q2=(int)sauti_opus_range_bits(rd,1);
                float offset=((float)q2-.5f)*(float)(1<<(14-fine_quant[i]-1))*(1.f/16384);
                old[i+c*NBANDS]+=offset;
                bits_left--;
            }
        }
    }
}

/* ---- band shapes (RFC 6716 section 4.3.4) ---- */
typedef struct {
    int i,intensity,spread,tf_change,disable_inv;
    SautiOpusRange *rd;
    int32_t remaining_bits;
    uint32_t seed;
} BandCtx;

typedef struct {int inv,imid,iside,delta,itheta,qalloc;} SplitCtx;

static void haar1(float *X,int N0,int stride){
    N0>>=1;
    for(int i=0;i<stride;++i)for(int j=0;j<N0;++j){
        float t1=.70710678f*X[stride*2*j+i],t2=.70710678f*X[stride*(2*j+1)+i];
        X[stride*2*j+i]=t1+t2;
        X[stride*(2*j+1)+i]=t1-t2;
    }
}
static void deinterleave_hadamard(float *X,int N0,int stride,int hadamard){
    float tmp[MAX_N];
    int N=N0*stride;
    if(hadamard){
        const int *ordery=sauti_opus_ordery+stride-2;
        for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[ordery[i]*N0+j]=X[j*stride+i];
    }else for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[i*N0+j]=X[j*stride+i];
    memcpy(X,tmp,sizeof(float)*(size_t)N);
}
static void interleave_hadamard(float *X,int N0,int stride,int hadamard){
    float tmp[MAX_N];
    int N=N0*stride;
    if(hadamard){
        const int *ordery=sauti_opus_ordery+stride-2;
        for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[j*stride+i]=X[ordery[i]*N0+j];
    }else for(int i=0;i<stride;++i)for(int j=0;j<N0;++j)tmp[j*stride+i]=X[i*N0+j];
    memcpy(X,tmp,sizeof(float)*(size_t)N);
}

static int compute_qn(int N,int b,int offset,int pulse_cap,int stereo){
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

static void compute_theta(BandCtx *ctx,SplitCtx *sctx,int N,int *b,int B,int B0,int LM,int stereo,int *fill){
    int qn,itheta=0,delta,imid,iside,inv=0;
    SautiOpusRange *rd=ctx->rd;
    int i=ctx->i;
    int pulse_cap=sauti_opus_logn400[i]+LM*(1<<BITRES);
    int offset=(pulse_cap>>1)-(stereo&&N==2?QTHETA_OFFSET_TWOPHASE:QTHETA_OFFSET);
    qn=compute_qn(N,*b,offset,pulse_cap,stereo);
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

static unsigned quant_band_n1(BandCtx *ctx,float *X,float *Y,float *lowband_out){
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

static unsigned quant_partition(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float gain,int fill){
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
        compute_theta(ctx,&sctx,N,&b,B,B0,LM,0,&fill);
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
            cm=quant_partition(ctx,X,N,mbits,B,lowband,LM,gain*mid,fill);
            rebalance=mbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=0)sbits+=rebalance-(3<<BITRES);
            cm|=quant_partition(ctx,Y,N,sbits,B,next_lowband2,LM,gain*side,fill>>B)<<(B0>>1);
        }else{
            cm=quant_partition(ctx,Y,N,sbits,B,next_lowband2,LM,gain*side,fill>>B)<<(B0>>1);
            rebalance=sbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=16384)mbits+=rebalance-(3<<BITRES);
            cm|=quant_partition(ctx,X,N,mbits,B,lowband,LM,gain*mid,fill);
        }
    }else{
        int q=bits2pulses(i,LM,b);
        int curr_bits=pulses2bits(i,LM,q);
        ctx->remaining_bits-=curr_bits;
        while(ctx->remaining_bits<0&&q>0){
            ctx->remaining_bits+=curr_bits;
            q--;
            curr_bits=pulses2bits(i,LM,q);
            ctx->remaining_bits-=curr_bits;
        }
#ifdef SAUTI_OPUS_DEBUG
        if(getenv("OPUSDBG"))fprintf(stderr,"L i=%d N=%d b=%d q=%d LM=%d B=%d gain=%.5f\n",i,N,b,q,LM,B,(double)gain);
#endif
        if(q!=0){
            int K=get_pulses(q);
            cm=alg_unquant(X,N,K,ctx->spread,B,ctx->rd,gain);
        }else{
            unsigned cm_mask=(unsigned)((1UL<<B)-1);
            fill&=(int)cm_mask;
#ifdef SAUTI_OPUS_DEBUG
            if(getenv("OPUSDBG"))fprintf(stderr,"Z fill=%x lb=%d seed=%u lb0=%.5f\n",fill,lowband!=NULL,ctx->seed,lowband?(double)lowband[0]:0.0);
#endif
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
                renormalise_vector(X,N,gain);
            }
        }
    }
    return cm;
}

static unsigned quant_band(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill){
    static const uint8_t bit_interleave_table[16]={0,1,1,1,2,3,3,3,2,3,3,3,2,3,3,3};
    static const uint8_t bit_deinterleave_table[16]={0x00,0x03,0x0C,0x0F,0x30,0x33,0x3C,0x3F,0xC0,0xC3,0xCC,0xCF,0xF0,0xF3,0xFC,0xFF};
    int N0=N,N_B=N,N_B0,B0=B,time_divide=0,recombine=0;
    unsigned cm;
    int tf_change=ctx->tf_change;
    int longBlocks=B0==1;
    N_B/=B;
    if(N==1)return quant_band_n1(ctx,X,NULL,lowband_out);
    if(tf_change>0)recombine=tf_change;
    if(lowband_scratch&&lowband&&(recombine||((N_B&1)==0&&tf_change<0)||B0>1)){
        memcpy(lowband_scratch,lowband,sizeof(float)*(size_t)N);
        lowband=lowband_scratch;
    }
    for(int k=0;k<recombine;++k){
        if(lowband)haar1(lowband,N>>k,1<<k);
        fill=bit_interleave_table[fill&0xF]|bit_interleave_table[fill>>4]<<2;
    }
    B>>=recombine;
    N_B<<=recombine;
    while((N_B&1)==0&&tf_change<0){
        if(lowband)haar1(lowband,N_B,B);
        fill|=fill<<B;
        B<<=1;
        N_B>>=1;
        time_divide++;
        tf_change++;
    }
    B0=B;
    N_B0=N_B;
    if(B0>1){
        if(lowband)deinterleave_hadamard(lowband,N_B>>recombine,B0<<recombine,longBlocks);
    }
    cm=quant_partition(ctx,X,N,b,B,lowband,LM,gain,fill);
    if(B0>1)interleave_hadamard(X,N_B>>recombine,B0<<recombine,longBlocks);
    N_B=N_B0;
    B=B0;
    for(int k=0;k<time_divide;++k){
        B>>=1;
        N_B<<=1;
        cm|=cm>>B;
        haar1(X,N_B,B);
    }
    for(int k=0;k<recombine;++k){
        cm=bit_deinterleave_table[cm];
        haar1(X,N0>>k,1<<k);
    }
    B<<=recombine;
    if(lowband_out){
        float n=sqrtf((float)N0);
        for(int j=0;j<N0;++j)lowband_out[j]=n*X[j];
    }
    cm&=(1u<<B)-1;
    return cm;
}

static void stereo_merge(float *X,float *Y,float mid,int N){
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

static unsigned quant_band_stereo(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill){
    SplitCtx sctx;
    unsigned cm;
    int orig_fill,mbits,sbits;
    if(N==1)return quant_band_n1(ctx,X,Y,lowband_out);
    orig_fill=fill;
    compute_theta(ctx,&sctx,N,&b,B,B,LM,1,&fill);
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
        cm=quant_band(ctx,x2,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,orig_fill);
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
            cm=quant_band(ctx,X,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,fill);
            rebalance=mbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=0)sbits+=rebalance-(3<<BITRES);
            cm|=quant_band(ctx,Y,N,sbits,B,NULL,LM,NULL,side,NULL,fill>>B);
        }else{
            cm=quant_band(ctx,Y,N,sbits,B,NULL,LM,NULL,side,NULL,fill>>B);
            rebalance=sbits-(rebalance-ctx->remaining_bits);
            if(rebalance>3<<BITRES&&itheta!=16384)mbits+=rebalance-(3<<BITRES);
            cm|=quant_band(ctx,X,N,mbits,B,lowband,LM,lowband_out,1.f,lowband_scratch,fill);
        }
        stereo_merge(X,Y,mid,N);
    }
    if(inv)for(int j=0;j<N;++j)Y[j]=-Y[j];
    return cm;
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
    for(int i=start;i<end;++i){
        int N0=band_width(i);
        int depth=(1+pulses[i])/N0>>LM;
        float thresh=.5f*fexp2(-.125f*(float)depth);
        float sqrt_1=1.f/sqrtf((float)(N0<<LM));
        for(int c=0;c<C;++c){
            float prev1=prev1logE[c*NBANDS+i],prev2=prev2logE[c*NBANDS+i];
            if(C==1){
                if(prev1logE[NBANDS+i]>prev1)prev1=prev1logE[NBANDS+i];
                if(prev2logE[NBANDS+i]>prev2)prev2=prev2logE[NBANDS+i];
            }
            float Ediff=logE[c*NBANDS+i]-(prev1<prev2?prev1:prev2);
            if(Ediff<0)Ediff=0;
            float r=2.f*fexp2(-Ediff);
            if(LM==3)r*=1.41421356f;
            if(thresh<r)r=thresh;
            r=r*sqrt_1;
            float *X=X_+c*size+(sauti_opus_eband5ms[i]<<LM);
            int renormalize=0;
            for(int k=0;k<1<<LM;++k){
                if(!(collapse_masks[i*C+c]&1<<k)){
                    for(int j=0;j<N0;++j){
                        seed=lcg_rand(seed);
                        X[(j<<LM)+k]=(seed&0x8000)?r:-r;
                    }
                    renormalize=1;
                }
            }
            if(renormalize)renormalise_vector(X,N0<<LM,1.f);
        }
    }
}

/* ---- synthesis ---- */
static void denormalise_bands(const float *X,float *freq,const float *bandLogE,int start,int end,int M,int silence){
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

static void tf_decode(int start,int end,int isTransient,int *tf_res,int LM,SautiOpusRange *rd){
    int curr=0,tf_changed=0,logp=isTransient?2:4;
    uint32_t budget=rd->storage*8,tell=(uint32_t)sauti_opus_range_tell(rd);
    int tf_select_rsv=LM>0&&tell+(uint32_t)logp+1<=budget;
    budget-=(uint32_t)tf_select_rsv;
    for(int i=start;i<end;++i){
        if(tell+(uint32_t)logp<=budget){
            curr^=sauti_opus_range_bit_logp(rd,(unsigned)logp);
            tell=(uint32_t)sauti_opus_range_tell(rd);
            tf_changed|=curr;
        }
        tf_res[i]=curr;
        logp=isTransient?4:5;
    }
    int tf_select=0;
    if(tf_select_rsv&&sauti_opus_tf_select[LM][4*isTransient+0+tf_changed]!=sauti_opus_tf_select[LM][4*isTransient+2+tf_changed])tf_select=sauti_opus_range_bit_logp(rd,1);
    for(int i=start;i<end;++i)tf_res[i]=sauti_opus_tf_select[LM][4*isTransient+2*tf_select+tf_res[i]];
}

/* ---- packet loss concealment (RFC 6716 section 4.4) ---- */
#define PLC_PITCH_LAG_MAX 720
#define PLC_PITCH_LAG_MIN 100
#define CELT_LPC_ORDER 24

static void celt_lpc(float *lpc,const float *ac,int p){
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

/* autocorrelation of x[0..n) for lags 0..lag, the first and last `overlap` samples weighted by the window.  The sums are split like the reference does (the bulk, then the tail) so that
 * the rounding is the same: the concealment filters are sensitive to it. */
static void celt_autocorr(const float *x,float *ac,const float *window,int overlap,int lag,int n){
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

static void celt_fir(const float *x,const float *num,float *y,int N,int ord){
    for(int i=0;i<N;++i){
        float sum=x[i];
        for(int j=0;j<ord;++j)sum+=num[ord-j-1]*x[i+j-ord];
        y[i]=sum;
    }
}

static void celt_iir(const float *x,const float *den,float *y_out,int N,int ord,float *mem){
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

static void find_best_pitch(const float *xcorr,const float *y,int len,int max_pitch,int *best_pitch){
    float Syy=1,best_num[2]={-1,-1},best_den[2]={0,0};
    best_pitch[0]=0;
    best_pitch[1]=1;
    for(int j=0;j<len;++j)Syy+=y[j]*y[j];
    for(int i=0;i<max_pitch;++i){
        if(xcorr[i]>0){
            float x16=xcorr[i]*1e-12f,num=x16*x16;
            if(num*best_den[1]>best_num[1]*Syy){
                if(num*best_den[0]>best_num[0]*Syy){
                    best_num[1]=best_num[0];best_den[1]=best_den[0];best_pitch[1]=best_pitch[0];
                    best_num[0]=num;best_den[0]=Syy;best_pitch[0]=i;
                }else{
                    best_num[1]=num;best_den[1]=Syy;best_pitch[1]=i;
                }
            }
        }
        Syy+=y[i+len]*y[i+len]-y[i]*y[i];
        if(Syy<1)Syy=1;
    }
}

static void pitch_downsample(float *const x[2],float *x_lp,int len,int C){
    float ac[5],lpc[4],lpc2[5],tmp=1.f,c1=.8f;
    for(int i=1;i<len>>1;++i)x_lp[i]=.25f*x[0][2*i-1]+.25f*x[0][2*i+1]+.5f*x[0][2*i];
    x_lp[0]=.25f*x[0][1]+.5f*x[0][0];
    if(C==2){
        for(int i=1;i<len>>1;++i)x_lp[i]+=.25f*x[1][2*i-1]+.25f*x[1][2*i+1]+.5f*x[1][2*i];
        x_lp[0]+=.25f*x[1][1]+.5f*x[1][0];
    }
    celt_autocorr(x_lp,ac,NULL,0,4,len>>1);
    ac[0]*=1.0001f;
    for(int i=1;i<=4;++i)ac[i]-=ac[i]*(.008f*(float)i)*(.008f*(float)i);
    celt_lpc(lpc,ac,4);
    for(int i=0;i<4;++i){tmp=.9f*tmp;lpc[i]=lpc[i]*tmp;}
    lpc2[0]=lpc[0]+.8f;
    lpc2[1]=lpc[1]+c1*lpc[0];
    lpc2[2]=lpc[2]+c1*lpc[1];
    lpc2[3]=lpc[3]+c1*lpc[2];
    lpc2[4]=c1*lpc[3];
    {
        float m0=0,m1=0,m2=0,m3=0,m4=0;
        for(int i=0;i<len>>1;++i){
            float sum=x_lp[i];
            sum+=lpc2[0]*m0;sum+=lpc2[1]*m1;sum+=lpc2[2]*m2;sum+=lpc2[3]*m3;sum+=lpc2[4]*m4;
            m4=m3;m3=m2;m2=m1;m1=m0;m0=x_lp[i];
            x_lp[i]=sum;
        }
    }
}

static int pitch_search(const float *x_lp,const float *y,int len,int max_pitch){
    float x_lp4[DECODE_BUFFER/4],y_lp4[DECODE_BUFFER/4+64],xcorr[DECODE_BUFFER/4];
    int best_pitch[2]={0,0},lag=len+max_pitch,offset;
    for(int j=0;j<len>>2;++j)x_lp4[j]=x_lp[2*j];
    for(int j=0;j<lag>>2;++j)y_lp4[j]=y[2*j];
    for(int i=0;i<max_pitch>>2;++i){
        float sum=0;
        for(int j=0;j<len>>2;++j)sum+=x_lp4[j]*y_lp4[i+j];
        xcorr[i]=sum;
    }
    find_best_pitch(xcorr,y_lp4,len>>2,max_pitch>>2,best_pitch);
    for(int i=0;i<max_pitch>>1;++i){
        xcorr[i]=0;
        if(abs(i-2*best_pitch[0])>2&&abs(i-2*best_pitch[1])>2)continue;
        float sum=0;
        for(int j=0;j<len>>1;++j)sum+=x_lp[j]*y[i+j];
        xcorr[i]=sum<-1.f?-1.f:sum;
    }
    find_best_pitch(xcorr,y,len>>1,max_pitch>>1,best_pitch);
    if(best_pitch[0]>0&&best_pitch[0]<(max_pitch>>1)-1){
        float a=xcorr[best_pitch[0]-1],b=xcorr[best_pitch[0]],c=xcorr[best_pitch[0]+1];
        if(c-a>.7f*(b-a))offset=1;
        else if(a-c>.7f*(b-c))offset=-1;
        else offset=0;
    }else offset=0;
    return 2*best_pitch[0]-offset;
}

static int celt_plc_pitch_search(float *const decode_mem[2],int C){
    float lp_pitch_buf[DECODE_BUFFER>>1];
    int pitch_index;
    pitch_downsample(decode_mem,lp_pitch_buf,DECODE_BUFFER,C);
    pitch_index=pitch_search(lp_pitch_buf+(PLC_PITCH_LAG_MAX>>1),lp_pitch_buf,DECODE_BUFFER-PLC_PITCH_LAG_MAX,PLC_PITCH_LAG_MAX-PLC_PITCH_LAG_MIN);
    return PLC_PITCH_LAG_MAX-pitch_index;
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
    float *decode_mem[2],*out_syn[2];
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
    for(int c=0;c<CC;++c){
        float m=st->preemph_mem[c];
        for(int j=0;j<N;++j){
            float tmp=out_syn[c][j]+m;
            m=0.8500061035f*tmp;
            pcm[j*CC+c]=tmp*(1.f/SIG_SCALE);
        }
        st->preemph_mem[c]=m;
    }
    return 1;
}

int sauti_opus_celt_decode(SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int LM,unsigned stream_channels,float *pcm){
    int C=(int)stream_channels,CC=(int)st->channels;
    int M=1<<LM,N=M*SHORT_MDCT;
    int effEnd=end>NBANDS?NBANDS:end;
    float *decode_mem[2],*out_syn[2];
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
    /* de-emphasis */
    for(int c=0;c<CC;++c){
        float m=st->preemph_mem[c];
        for(int j=0;j<N;++j){
            float tmp=out_syn[c][j]+m;
            m=0.8500061035f*tmp;
            pcm[j*CC+c]=tmp*(1.f/SIG_SCALE);
        }
        st->preemph_mem[c]=m;
    }
    st->loss_duration=0;
    st->prefilter_and_fold=0;
    if(sauti_opus_range_tell(rd)>8*(int)len)return 0;
    return 1;
}
