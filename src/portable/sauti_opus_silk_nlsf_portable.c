/* C equivalent of sauti_opus_silk_nlsf.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>
#include <limits.h>

typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULWW(a,b) ((i32)(((i64)(a)*(b))>>16))
#define SMLAWW(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(c))>>16)))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define SMMUL(a,b) ((i32)(((i64)(a)*(b))>>32))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define SUB32(a,b) ((i32)((u32)(a)-(u32)(b)))
#define MUL32(a,b) ((i32)((u32)(a)*(u32)(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define RSHIFT_ROUND64(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define LIMIT(a,l1,l2) ((l1)>(l2)?((a)>(l1)?(l1):((a)<(l2)?(l2):(a))):((a)>(l2)?(l2):((a)<(l1)?(l1):(a))))
#define MINI(a,b) ((a)<(b)?(a):(b))
#define MAXI(a,b) ((a)>(b)?(a):(b))
#define ABS32(a) ((a)>0?(a):-(a))
#define FIX_CONST(c,q) ((i32)((c)*((i64)1<<(q))+0.5))
#define MAX_LPC_ORDER 16
#define NLSF_QUANT_MAX_AMPLITUDE 4
#define MAX_LPC_STABILIZE_ITERATIONS 16
#define MAX_PREDICTION_POWER_GAIN_INV_Q30 107374

typedef struct {
    i16 nvectors,order,quant_step_q16,inv_quant_step_q6;
    const uint8_t *cb1_nlsf_q8;
    const i16 *cb1_wght_q9;
    const uint8_t *cb1_icdf;
    const uint8_t *pred_q8;
    const uint8_t *ec_sel;
    const uint8_t *ec_icdf;
    const i16 *delta_min_q15;
} NlsfCb;

static i32 sub_sat32(i32 a,i32 b){
    if((((u32)a-(u32)b)&0x80000000u)==0)return (a&(b^(i32)0x80000000)&(i32)0x80000000)?INT32_MIN:(i32)((u32)a-(u32)b);
    return ((a^(i32)0x80000000)&b&(i32)0x80000000)?INT32_MAX:(i32)((u32)a-(u32)b);
}
static i32 lshift_sat32(i32 a,int s){return LSHIFT32(LIMIT(a,INT32_MIN>>s,INT32_MAX>>s),s);}
static i32 clz32(i32 x){return x?(i32)__builtin_clz((unsigned)x):32;}
static i32 inverse32_varq(i32 b32,int qres){
    int b_headrm=clz32(ABS32(b32))-1,lshift;
    i32 b_nrm=LSHIFT32(b32,b_headrm),b_inv=(INT32_MAX>>2)/(b_nrm>>16),result=LSHIFT32(b_inv,16);
    i32 err=LSHIFT32(((i32)1<<29)-SMULWB(b_nrm,b_inv),3);
    result=SMLAWW(result,err,b_inv);
    lshift=61-b_headrm-qres;
    if(lshift<=0)return lshift_sat32(result,-lshift);
    if(lshift<32)return result>>lshift;
    return 0;
}

static void insertion_sort_all_i16(i16 *a,int L){
    for(int i=1;i<L;++i){
        int value=a[i],j;
        for(j=i-1;j>=0&&value<a[j];j--)a[j+1]=a[j];
        a[j+1]=(i16)value;
    }
}

static void nlsf_stabilize(i16 *nlsf,const i16 *dmin,int L){
    int i,I=0,k,loops;
    for(loops=0;loops<20;loops++){
        i32 min_diff=nlsf[0]-dmin[0],diff;
        I=0;
        for(i=1;i<=L-1;i++){
            diff=nlsf[i]-(nlsf[i-1]+dmin[i]);
            if(diff<min_diff){min_diff=diff;I=i;}
        }
        diff=(1<<15)-(nlsf[L-1]+dmin[L]);
        if(diff<min_diff){min_diff=diff;I=L;}
        if(min_diff>=0)return;
        if(I==0)nlsf[0]=dmin[0];
        else if(I==L)nlsf[L-1]=(i16)((1<<15)-dmin[L]);
        else{
            i32 min_center=0,max_center=1<<15;
            for(k=0;k<I;k++)min_center+=dmin[k];
            min_center+=dmin[I]>>1;
            for(k=L;k>I;k--)max_center-=dmin[k];
            max_center-=dmin[I]>>1;
            i16 center=(i16)LIMIT(RSHIFT_ROUND((i32)nlsf[I-1]+(i32)nlsf[I],1),min_center,max_center);
            nlsf[I-1]=(i16)(center-(dmin[I]>>1));
            nlsf[I]=(i16)(nlsf[I-1]+dmin[I]);
        }
    }
    insertion_sort_all_i16(nlsf,L);
    nlsf[0]=(i16)MAXI(nlsf[0],dmin[0]);
    for(i=1;i<L;i++){
        i32 s=nlsf[i-1]+dmin[i];
        s=SAT16(s);
        nlsf[i]=(i16)MAXI(nlsf[i],s);
    }
    nlsf[L-1]=(i16)MINI(nlsf[L-1],(1<<15)-dmin[L]);
    for(i=L-2;i>=0;i--)nlsf[i]=(i16)MINI(nlsf[i],nlsf[i+1]-dmin[i+1]);
}

void sauti_opus_silk_nlsf_unpack_asm(i16 *ec_ix,uint8_t *pred_q8,const NlsfCb *cb,int cb1_index){
    const uint8_t *sel=&cb->ec_sel[cb1_index*cb->order/2];
    for(int i=0;i<cb->order;i+=2){
        uint8_t entry=*sel++;
        ec_ix[i]=(i16)SMULBB((entry>>1)&7,2*NLSF_QUANT_MAX_AMPLITUDE+1);
        pred_q8[i]=cb->pred_q8[i+(entry&1)*(cb->order-1)];
        ec_ix[i+1]=(i16)SMULBB((entry>>5)&7,2*NLSF_QUANT_MAX_AMPLITUDE+1);
        pred_q8[i+1]=cb->pred_q8[i+((entry>>4)&1)*(cb->order-1)+1];
    }
}

void sauti_opus_silk_nlsf_decode_asm(i16 *nlsf_q15,const int8_t *indices,const NlsfCb *cb){
    uint8_t pred_q8[MAX_LPC_ORDER];
    i16 ec_ix[MAX_LPC_ORDER],res_q10[MAX_LPC_ORDER];
    sauti_opus_silk_nlsf_unpack_asm(ec_ix,pred_q8,cb,indices[0]);
    {
        i32 out_q10=0,pred_q10;
        for(int i=cb->order-1;i>=0;i--){
            pred_q10=(i32)(SMULBB(out_q10,(i16)pred_q8[i])>>8);
            out_q10=LSHIFT32(indices[1+i],10);
            if(out_q10>0)out_q10-=FIX_CONST(0.1,10);
            else if(out_q10<0)out_q10+=FIX_CONST(0.1,10);
            out_q10=SMLAWB(pred_q10,out_q10,cb->quant_step_q16);
            res_q10[i]=(i16)out_q10;
        }
    }
    const uint8_t *elem=&cb->cb1_nlsf_q8[indices[0]*cb->order];
    const i16 *wght=&cb->cb1_wght_q9[indices[0]*cb->order];
    for(int i=0;i<cb->order;i++){
        i32 tmp=ADD32(LSHIFT32(res_q10[i],14)/wght[i],LSHIFT32((i16)elem[i],7));
        nlsf_q15[i]=(i16)LIMIT(tmp,0,32767);
    }
    nlsf_stabilize(nlsf_q15,cb->delta_min_q15,cb->order);
}

void sauti_opus_silk_bwexpander_asm(i16 *ar,int d,i32 chirp_q16){
    i32 minus_one=chirp_q16-65536;
    for(int i=0;i<d-1;i++){
        ar[i]=(i16)RSHIFT_ROUND(MUL32(chirp_q16,ar[i]),16);
        chirp_q16+=RSHIFT_ROUND(MUL32(chirp_q16,minus_one),16);
    }
    ar[d-1]=(i16)RSHIFT_ROUND(MUL32(chirp_q16,ar[d-1]),16);
}

static void bwexpander_32(i32 *ar,int d,i32 chirp_q16){
    i32 minus_one=chirp_q16-65536;
    for(int i=0;i<d-1;i++){
        ar[i]=SMULWW(chirp_q16,ar[i]);
        chirp_q16+=RSHIFT_ROUND(MUL32(chirp_q16,minus_one),16);
    }
    ar[d-1]=SMULWW(chirp_q16,ar[d-1]);
}

static void lpc_fit(i16 *a_qout,i32 *a_qin,int qout,int qin,int d){
    int i,k,idx=0;
    i32 maxabs,absval,chirp_q16;
    for(i=0;i<10;i++){
        maxabs=0;
        for(k=0;k<d;k++){
            absval=ABS32(a_qin[k]);
            if(absval>maxabs){maxabs=absval;idx=k;}
        }
        maxabs=RSHIFT_ROUND(maxabs,qin-qout);
        if(maxabs>32767){
            maxabs=MINI(maxabs,163838);
            chirp_q16=FIX_CONST(0.999,16)-(LSHIFT32(maxabs-32767,14)/((maxabs*(idx+1))>>2));
            bwexpander_32(a_qin,d,chirp_q16);
        }else break;
    }
    if(i==10){
        for(k=0;k<d;k++){
            i32 v=RSHIFT_ROUND(a_qin[k],qin-qout);
            a_qout[k]=(i16)SAT16(v);
            a_qin[k]=LSHIFT32((i32)a_qout[k],qin-qout);
        }
    }else for(k=0;k<d;k++)a_qout[k]=(i16)RSHIFT_ROUND(a_qin[k],qin-qout);
}

i32 sauti_opus_silk_lpc_inverse_pred_gain_asm(const i16 *a_q12,int order){
    i32 a_qa[24],dc=0,inv_gain_q30,rc_q31,rc_mult1,rc_mult2,tmp1,tmp2;
    const i32 QA=24,A_LIMIT=FIX_CONST(0.99975,24);
    int k,n,mult2q;
    for(k=0;k<order;k++){
        dc+=a_q12[k];
        a_qa[k]=LSHIFT32((i32)a_q12[k],QA-12);
    }
    if(dc>=4096)return 0;
    inv_gain_q30=1<<30;
    for(k=order-1;k>0;k--){
        if(a_qa[k]>A_LIMIT||a_qa[k]<-A_LIMIT)return 0;
        rc_q31=-LSHIFT32(a_qa[k],31-QA);
        rc_mult1=SUB32(1<<30,SMMUL(rc_q31,rc_q31));
        inv_gain_q30=LSHIFT32(SMMUL(inv_gain_q30,rc_mult1),2);
        if(inv_gain_q30<MAX_PREDICTION_POWER_GAIN_INV_Q30)return 0;
        mult2q=32-clz32(ABS32(rc_mult1));
        rc_mult2=inverse32_varq(rc_mult1,mult2q+30);
        for(n=0;n<(k+1)>>1;n++){
            i64 tmp64;
            tmp1=a_qa[n];
            tmp2=a_qa[k-n-1];
            tmp64=RSHIFT_ROUND64((i64)sub_sat32(tmp1,(i32)RSHIFT_ROUND64((i64)tmp2*rc_q31,31))*rc_mult2,mult2q);
            if(tmp64>INT32_MAX||tmp64<INT32_MIN)return 0;
            a_qa[n]=(i32)tmp64;
            tmp64=RSHIFT_ROUND64((i64)sub_sat32(tmp2,(i32)RSHIFT_ROUND64((i64)tmp1*rc_q31,31))*rc_mult2,mult2q);
            if(tmp64>INT32_MAX||tmp64<INT32_MIN)return 0;
            a_qa[k-n-1]=(i32)tmp64;
        }
    }
    if(a_qa[0]>A_LIMIT||a_qa[0]<-A_LIMIT)return 0;
    rc_q31=-LSHIFT32(a_qa[0],31-QA);
    rc_mult1=SUB32(1<<30,SMMUL(rc_q31,rc_q31));
    inv_gain_q30=LSHIFT32(SMMUL(inv_gain_q30,rc_mult1),2);
    if(inv_gain_q30<MAX_PREDICTION_POWER_GAIN_INV_Q30)return 0;
    return inv_gain_q30;
}

static void nlsf2a_find_poly(i32 *out,const i32 *cLSF,int dd){
    out[0]=LSHIFT32(1,16);
    out[1]=-cLSF[0];
    for(int k=1;k<dd;k++){
        i32 ftmp=cLSF[2*k];
        out[k+1]=SUB32(LSHIFT32(out[k-1],1),(i32)RSHIFT_ROUND64((i64)ftmp*out[k],16));
        for(int n=k;n>1;n--)out[n]=ADD32(out[n],SUB32(out[n-2],(i32)RSHIFT_ROUND64((i64)ftmp*out[n-1],16)));
        out[1]=SUB32(out[1],ftmp);
    }
}

void sauti_opus_silk_nlsf2a_asm(i16 *a_q12,const i16 *nlsf,int d){
    static const uint8_t ordering16[16]={0,15,8,7,4,11,12,3,2,13,10,5,6,9,14,1};
    static const uint8_t ordering10[10]={0,9,6,3,4,5,8,1,2,7};
    const uint8_t *ordering=d==16?ordering16:ordering10;
    i32 cos_lsf[24],P[13],Q[13],a32[24];
    int dd=d>>1;
    for(int k=0;k<d;k++){
        i32 f_int=nlsf[k]>>(15-7),f_frac=nlsf[k]-LSHIFT32(f_int,15-7);
        i32 cos_val=sauti_silk_lsf_cos_tab_q12[f_int],delta=sauti_silk_lsf_cos_tab_q12[f_int+1]-cos_val;
        cos_lsf[ordering[k]]=RSHIFT_ROUND(ADD32(LSHIFT32(cos_val,8),MUL32(delta,f_frac)),20-16);
    }
    nlsf2a_find_poly(P,&cos_lsf[0],dd);
    nlsf2a_find_poly(Q,&cos_lsf[1],dd);
    for(int k=0;k<dd;k++){
        i32 ptmp=ADD32(P[k+1],P[k]),qtmp=SUB32(Q[k+1],Q[k]);
        a32[k]=SUB32(-qtmp,ptmp);
        a32[d-k-1]=SUB32(qtmp,ptmp);
    }
    lpc_fit(a_q12,a32,12,16+1,d);
    for(int i=0;sauti_opus_silk_lpc_inverse_pred_gain_asm(a_q12,d)==0&&i<MAX_LPC_STABILIZE_ITERATIONS;i++){
        bwexpander_32(a32,d,65536-LSHIFT32(2,i));
        for(int k=0;k<d;k++)a_q12[k]=(i16)RSHIFT_ROUND(a32[k],16+1-12);
    }
}

void sauti_opus_silk_lpc_analysis_filter_asm(i16 *out,const i16 *in,const i16 *B,i32 len,i32 d){
    for(i32 ix=d;ix<len;ix++){
        const i16 *p=&in[ix-1];
        i32 o12=SMULBB(p[0],B[0]);
        for(int j=1;j<d;j++)o12=ADD32(o12,SMULBB(p[-j],B[j]));
        o12=SUB32(LSHIFT32((i32)p[1],12),o12);
        i32 o=RSHIFT_ROUND(o12,12);
        out[ix]=(i16)SAT16(o);
    }
    memset(out,0,(size_t)d*sizeof(i16));
}

void sauti_opus_silk_sum_sqr_shift_asm(i32 *energy,int *shift,const i16 *x,int len){
    int i,shft=31-clz32(len);
    i32 nrg=len;
    u32 t;
    for(i=0;i<len-1;i+=2){
        t=(u32)SMULBB(x[i],x[i]);
        t=(u32)ADD32((i32)t,SMULBB(x[i+1],x[i+1]));
        nrg=(i32)((u32)nrg+(t>>shft));
    }
    if(i<len){t=(u32)SMULBB(x[i],x[i]);nrg=(i32)((u32)nrg+(t>>shft));}
    shft=MAXI(0,shft+3-clz32(nrg));
    nrg=0;
    for(i=0;i<len-1;i+=2){
        t=(u32)SMULBB(x[i],x[i]);
        t=(u32)ADD32((i32)t,SMULBB(x[i+1],x[i+1]));
        nrg=(i32)((u32)nrg+(t>>shft));
    }
    if(i<len){t=(u32)SMULBB(x[i],x[i]);nrg=(i32)((u32)nrg+(t>>shft));}
    *shift=shft;
    *energy=nrg;
}
