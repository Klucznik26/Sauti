/* SILK decoder of Opus, integer arithmetic.  Written from RFC 6716 section 4.2 and the structure of the reference decoder (libopus 1.5.2, BSD-3-Clause; the constant tables come from it,
 * see sauti_opus_tables.c and docs/POCHODZENIE_DANYCH.md).  The arithmetic follows the reference operation by operation (the decoder is normative to the bit), the code is not a copy. */
#include "sauti_opus_silk.h"
#include "sauti_opus_tables.h"
#include <string.h>

#define MAX_FRAMES_PER_PACKET 3
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MIN_LPC_ORDER 10
#define SHELL_FRAME 16
#define LOG2_SHELL_FRAME 4
#define MAX_NB_SHELL_BLOCKS (MAX_FRAME_LENGTH/SHELL_FRAME)
#define SILK_MAX_PULSES 16
#define N_RATE_LEVELS 10
#define N_LEVELS_QGAIN 64
#define MAX_DELTA_GAIN_QUANT 36
#define MIN_DELTA_GAIN_QUANT (-4)
#define NLSF_QUANT_MAX_AMPLITUDE 4
#define QUANT_LEVEL_ADJUST_Q10 80
#define LTP_MEM_LENGTH_MS 20
#define SUB_FRAME_LENGTH_MS 5
#define TYPE_NO_VOICE_ACTIVITY 0
#define TYPE_UNVOICED 1
#define TYPE_VOICED 2
#define CODE_INDEPENDENTLY 0
#define CODE_INDEPENDENTLY_NO_LTP_SCALING 1
#define CODE_CONDITIONALLY 2
#define STEREO_QUANT_SUB_STEPS 5
#define STEREO_INTERP_LEN_MS 8
#define BWE_AFTER_LOSS_Q16 63570
#define CNG_BUF_MASK_MAX 255
#define CNG_GAIN_SMTH_Q16 4634
#define CNG_GAIN_SMTH_THRESHOLD_Q16 46396
#define CNG_NLSF_SMTH_Q16 16348
#define MAX_LPC_STABILIZE_ITERATIONS 16
#define MAX_PREDICTION_POWER_GAIN_INV_Q30 107374    /* 1e-4 * 2^30 */
#define RESAMPLER_MAX_BATCH_SIZE_MS 10
#define RESAMPLER_ORDER_FIR_12 8
#define PE_MIN_LAG_MS 2
#define PE_MAX_LAG_MS 18
#define PE_NB_CBKS_STAGE2_EXT 11
#define PE_NB_CBKS_STAGE2_10MS 3
#define PE_NB_CBKS_STAGE3_MAX 34
#define PE_NB_CBKS_STAGE3_10MS 12

/* ---- fixed point primitives (the 64-bit variants of the reference) ---- */
typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULWT(a,b) ((i32)(((i64)(a)*((b)>>16))>>16))
#define SMULWW(a,b) ((i32)(((i64)(a)*(b))>>16))
#define SMLAWW(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(c))>>16)))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define SMLABB(a,b,c) ADD32((a),SMULBB(b,c))
#define SMULTT(a,b) (((a)>>16)*((b)>>16))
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
#define RAND(seed) ADD32(907633515,MUL32(seed,196314165))
#define FIX_CONST(c,q) ((i32)((c)*((i64)1<<(q))+0.5))

static i32 add_sat32(i32 a,i32 b){
    u32 s=(u32)a+(u32)b;
    if((s&0x80000000u)==0)return ((a&b)&(i32)0x80000000)!=0?INT32_MIN:a+b;
    return ((a|b)&(i32)0x80000000)==0?INT32_MAX:a+b;
}
static i32 sub_sat32(i32 a,i32 b){
    if((((u32)a-(u32)b)&0x80000000u)==0)return (a&(b^(i32)0x80000000)&(i32)0x80000000)?INT32_MIN:(i32)((u32)a-(u32)b);
    return ((a^(i32)0x80000000)&b&(i32)0x80000000)?INT32_MAX:(i32)((u32)a-(u32)b);
}
static i32 lshift_sat32(i32 a,int s){return LSHIFT32(LIMIT(a,INT32_MIN>>s,INT32_MAX>>s),s);}
static i32 clz32(i32 x){return x?(i32)__builtin_clz((unsigned)x):32;}
static i32 ror32(i32 a,int rot){
    u32 x=(u32)a;
    if(rot==0)return a;
    if(rot<0){int m=-rot;return (i32)((x<<m)|(x>>(32-m)));}
    return (i32)((x<<(32-rot))|(x>>rot));
}

static i32 silk_log2lin(i32 in){
    i32 out,frac;
    if(in<0)return 0;
    if(in>=3967)return INT32_MAX;
    out=LSHIFT32(1,in>>7);
    frac=in&0x7F;
    if(in<2048)out=ADD32(out,MUL32(out,SMLAWB(frac,SMULBB(frac,128-frac),-174))>>7);
    else out=ADD32(out,MUL32(out>>7,SMLAWB(frac,SMULBB(frac,128-frac),-174)));
    return out;
}
static i32 sqrt_approx(i32 x){
    i32 y,lz,frac;
    if(x<=0)return 0;
    lz=clz32(x);
    frac=ror32(x,24-lz)&0x7f;
    y=(lz&1)?32768:46214;
    y>>=lz>>1;
    return SMLAWB(y,y,SMULBB(213,frac));
}
static i32 div32_varq(i32 a32,i32 b32,int qres){
    int a_headrm=clz32(ABS32(a32))-1,b_headrm=clz32(ABS32(b32))-1,lshift;
    i32 a_nrm=LSHIFT32(a32,a_headrm),b_nrm=LSHIFT32(b32,b_headrm);
    i32 b_inv=(INT32_MAX>>2)/(b_nrm>>16),result=SMULWB(a_nrm,b_inv);
    a_nrm=SUB32(a_nrm,LSHIFT32(SMMUL(b_nrm,result),3));
    result=SMLAWB(result,a_nrm,b_inv);
    lshift=29+a_headrm-b_headrm-qres;
    if(lshift<0)return lshift_sat32(result,-lshift);
    if(lshift<32)return result>>lshift;
    return 0;
}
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

/* ---- structures ---- */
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

static const NlsfCb CB_NB_MB={32,10,11796,356,sauti_silk_nlsf_cb1_nbmb_q8,sauti_silk_nlsf_cb1_nbmb_wght_q9,sauti_silk_nlsf_cb1_nbmb_icdf,sauti_silk_nlsf_pred_nbmb_q8,
                              sauti_silk_nlsf_cb2_nbmb_select,sauti_silk_nlsf_cb2_nbmb_icdf,sauti_silk_nlsf_delta_min_nbmb_q15};
static const NlsfCb CB_WB={32,16,9830,427,sauti_silk_nlsf_cb1_wb_q8,sauti_silk_nlsf_cb1_wb_wght_q9,sauti_silk_nlsf_cb1_wb_icdf,sauti_silk_nlsf_pred_wb_q8,
                           sauti_silk_nlsf_cb2_wb_select,sauti_silk_nlsf_cb2_wb_icdf,sauti_silk_nlsf_delta_min_wb_q15};

typedef struct {
    int8_t gains[MAX_NB_SUBFR];
    int8_t ltp_index[MAX_NB_SUBFR];
    int8_t nlsf[MAX_LPC_ORDER+1];
    i16 lag_index;
    int8_t contour_index,signal_type,quant_offset_type,nlsf_interp_q2,per_index,ltp_scale_index,seed;
} Indices;

typedef struct {
    i32 pitchl_q8;
    i16 ltp_coef_q14[LTP_ORDER];
    i16 prev_lpc_q12[MAX_LPC_ORDER];
    int last_frame_lost;
    i32 rand_seed;
    i16 rand_scale_q14;
    i32 conc_energy;
    int conc_energy_shift;
    i16 prev_ltp_scale_q14;
    i32 prev_gain_q16[2];
    int fs_khz,nb_subfr,subfr_length;
} Plc;

typedef struct {
    i32 exc_buf_q14[MAX_FRAME_LENGTH];
    i16 smth_nlsf_q15[MAX_LPC_ORDER];
    i32 synth_state[MAX_LPC_ORDER];
    i32 smth_gain_q16;
    i32 rand_seed;
    int fs_khz;
} Cng;

typedef struct {
    i32 s_iir[6];
    i16 s_fir[RESAMPLER_ORDER_FIR_12];
    i16 delay_buf[48];
    i32 batch_size;
    i32 inv_ratio_q16;
    int fs_in_khz,fs_out_khz,input_delay;
} Resampler;

typedef struct {
    i32 prev_gain_q16;
    i32 exc_q14[MAX_FRAME_LENGTH];
    i32 slpc_q14_buf[MAX_LPC_ORDER];
    i16 out_buf[MAX_FRAME_LENGTH+2*MAX_SUB_FRAME_LENGTH];
    int lag_prev;
    int8_t last_gain_index;
    int fs_khz;
    i32 fs_api_hz;
    int nb_subfr,frame_length,subfr_length,ltp_mem_length,lpc_order;
    i16 prev_nlsf_q15[MAX_LPC_ORDER];
    int first_frame_after_reset;
    const uint8_t *pitch_lag_low_bits_icdf,*pitch_contour_icdf;
    int frames_decoded,frames_per_packet;
    int ec_prev_signal_type;
    i16 ec_prev_lag_index;
    int vad_flags[MAX_FRAMES_PER_PACKET];
    int lbrr_flag;
    int lbrr_flags[MAX_FRAMES_PER_PACKET];
    Resampler resampler;
    const NlsfCb *nlsf_cb;
    Indices indices;
    Cng cng;
    int loss_cnt,prev_signal_type;
    Plc plc;
} Dec;

typedef struct {
    int pitchl[MAX_NB_SUBFR];
    i32 gains_q16[MAX_NB_SUBFR];
    i16 pred_coef_q12[2][MAX_LPC_ORDER];
    i16 ltp_coef_q14[LTP_ORDER*MAX_NB_SUBFR];
    int ltp_scale_q14;
} Ctrl;

struct SautiOpusSilk {
    SautiOpusMem mem;
    int has_mem;
    Dec ch[2];
    i16 pred_prev_q13[2],s_mid[2],s_side[2];
    int channels_api,channels_internal,prev_decode_only_middle;
};

/* ---- LPC helpers ---- */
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

static void nlsf_unpack(i16 *ec_ix,uint8_t *pred_q8,const NlsfCb *cb,int cb1_index){
    const uint8_t *sel=&cb->ec_sel[cb1_index*cb->order/2];
    for(int i=0;i<cb->order;i+=2){
        uint8_t entry=*sel++;
        ec_ix[i]=(i16)SMULBB((entry>>1)&7,2*NLSF_QUANT_MAX_AMPLITUDE+1);
        pred_q8[i]=cb->pred_q8[i+(entry&1)*(cb->order-1)];
        ec_ix[i+1]=(i16)SMULBB((entry>>5)&7,2*NLSF_QUANT_MAX_AMPLITUDE+1);
        pred_q8[i+1]=cb->pred_q8[i+((entry>>4)&1)*(cb->order-1)+1];
    }
}

static void nlsf_decode(i16 *nlsf_q15,const int8_t *indices,const NlsfCb *cb){
    uint8_t pred_q8[MAX_LPC_ORDER];
    i16 ec_ix[MAX_LPC_ORDER],res_q10[MAX_LPC_ORDER];
    nlsf_unpack(ec_ix,pred_q8,cb,indices[0]);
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

static void bwexpander(i16 *ar,int d,i32 chirp_q16){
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

static i32 lpc_inverse_pred_gain(const i16 *a_q12,int order){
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

static void nlsf2a(i16 *a_q12,const i16 *nlsf,int d){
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
    for(int i=0;lpc_inverse_pred_gain(a_q12,d)==0&&i<MAX_LPC_STABILIZE_ITERATIONS;i++){
        bwexpander_32(a32,d,65536-LSHIFT32(2,i));
        for(int k=0;k<d;k++)a_q12[k]=(i16)RSHIFT_ROUND(a32[k],16+1-12);
    }
}

static void lpc_analysis_filter(i16 *out,const i16 *in,const i16 *B,i32 len,i32 d){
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

static void sum_sqr_shift(i32 *energy,int *shift,const i16 *x,int len){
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

/* ---- parameters from the bit stream ---- */
static void shell_decode_split(i16 *c1,i16 *c2,SautiOpusRange *rd,int p,const uint8_t *table){
    if(p>0){
        c1[0]=(i16)sauti_opus_range_icdf(rd,&table[sauti_silk_shell_code_table_offsets[p]],8);
        c2[0]=(i16)(p-c1[0]);
    }else{c1[0]=0;c2[0]=0;}
}
static void shell_decoder(i16 *p0,SautiOpusRange *rd,int p4){
    i16 p3[2],p2[4],p1[8];
    shell_decode_split(&p3[0],&p3[1],rd,p4,sauti_silk_shell_code_table3);
    shell_decode_split(&p2[0],&p2[1],rd,p3[0],sauti_silk_shell_code_table2);
    shell_decode_split(&p1[0],&p1[1],rd,p2[0],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[0],&p0[1],rd,p1[0],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[2],&p0[3],rd,p1[1],sauti_silk_shell_code_table0);
    shell_decode_split(&p1[2],&p1[3],rd,p2[1],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[4],&p0[5],rd,p1[2],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[6],&p0[7],rd,p1[3],sauti_silk_shell_code_table0);
    shell_decode_split(&p2[2],&p2[3],rd,p3[1],sauti_silk_shell_code_table2);
    shell_decode_split(&p1[4],&p1[5],rd,p2[2],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[8],&p0[9],rd,p1[4],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[10],&p0[11],rd,p1[5],sauti_silk_shell_code_table0);
    shell_decode_split(&p1[6],&p1[7],rd,p2[3],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[12],&p0[13],rd,p1[6],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[14],&p0[15],rd,p1[7],sauti_silk_shell_code_table0);
}

static void decode_signs(SautiOpusRange *rd,i16 *pulses,int length,int signal_type,int quant_offset_type,const int *sum_pulses){
    uint8_t icdf[2]={0,0};
    i16 *q=pulses;
    const uint8_t *icdf_ptr=&sauti_silk_sign_icdf[7*(quant_offset_type+(signal_type<<1))];
    length=(length+SHELL_FRAME/2)>>LOG2_SHELL_FRAME;
    for(int i=0;i<length;i++){
        int p=sum_pulses[i];
        if(p>0){
            icdf[0]=icdf_ptr[MINI(p&0x1F,6)];
            for(int j=0;j<SHELL_FRAME;j++)if(q[j]>0)q[j]=(i16)(q[j]*(sauti_opus_range_icdf(rd,icdf,8)*2-1));
        }
        q+=SHELL_FRAME;
    }
}

static void decode_pulses(SautiOpusRange *rd,i16 *pulses,int signal_type,int quant_offset_type,int frame_length){
    int sum_pulses[MAX_NB_SHELL_BLOCKS],nlshifts[MAX_NB_SHELL_BLOCKS];
    int rate_level=sauti_opus_range_icdf(rd,sauti_silk_rate_levels_icdf[signal_type>>1],8);
    int iter=frame_length>>LOG2_SHELL_FRAME;
    if(iter*SHELL_FRAME<frame_length)iter++;
    const uint8_t *cdf=sauti_silk_pulses_per_block_icdf[rate_level];
    for(int i=0;i<iter;i++){
        nlshifts[i]=0;
        sum_pulses[i]=sauti_opus_range_icdf(rd,cdf,8);
        while(sum_pulses[i]==SILK_MAX_PULSES+1){
            nlshifts[i]++;
            sum_pulses[i]=sauti_opus_range_icdf(rd,sauti_silk_pulses_per_block_icdf[N_RATE_LEVELS-1]+(nlshifts[i]==10),8);
        }
    }
    for(int i=0;i<iter;i++){
        if(sum_pulses[i]>0)shell_decoder(&pulses[i*SHELL_FRAME],rd,sum_pulses[i]);
        else memset(&pulses[i*SHELL_FRAME],0,SHELL_FRAME*sizeof(i16));
    }
    for(int i=0;i<iter;i++){
        if(nlshifts[i]>0){
            int nls=nlshifts[i];
            i16 *ptr=&pulses[i*SHELL_FRAME];
            for(int k=0;k<SHELL_FRAME;k++){
                int abs_q=ptr[k];
                for(int j=0;j<nls;j++){
                    abs_q=(int)((unsigned)abs_q<<1);
                    abs_q+=sauti_opus_range_icdf(rd,sauti_silk_lsb_icdf,8);
                }
                ptr[k]=(i16)abs_q;
            }
            sum_pulses[i]|=nls<<5;
        }
    }
    decode_signs(rd,pulses,frame_length,signal_type,quant_offset_type,sum_pulses);
}

static void decode_indices(Dec *d,SautiOpusRange *rd,int frame_index,int decode_lbrr,int cond_coding){
    int i,k,ix;
    int decode_absolute_lag,delta_lag;
    i16 ec_ix[MAX_LPC_ORDER];
    uint8_t pred_q8[MAX_LPC_ORDER];
    Indices *x=&d->indices;
    if(decode_lbrr||d->vad_flags[frame_index])ix=sauti_opus_range_icdf(rd,sauti_silk_type_offset_vad_icdf,8)+2;
    else ix=sauti_opus_range_icdf(rd,sauti_silk_type_offset_no_vad_icdf,8);
    x->signal_type=(int8_t)(ix>>1);
    x->quant_offset_type=(int8_t)(ix&1);
    if(cond_coding==CODE_CONDITIONALLY)x->gains[0]=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_delta_gain_icdf,8);
    else{
        x->gains[0]=(int8_t)(sauti_opus_range_icdf(rd,sauti_silk_gain_icdf[x->signal_type],8)<<3);
        x->gains[0]=(int8_t)(x->gains[0]+sauti_opus_range_icdf(rd,sauti_silk_uniform8_icdf,8));
    }
    for(i=1;i<d->nb_subfr;i++)x->gains[i]=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_delta_gain_icdf,8);
    x->nlsf[0]=(int8_t)sauti_opus_range_icdf(rd,&d->nlsf_cb->cb1_icdf[(x->signal_type>>1)*d->nlsf_cb->nvectors],8);
    nlsf_unpack(ec_ix,pred_q8,d->nlsf_cb,x->nlsf[0]);
    for(i=0;i<d->nlsf_cb->order;i++){
        ix=sauti_opus_range_icdf(rd,&d->nlsf_cb->ec_icdf[ec_ix[i]],8);
        if(ix==0)ix-=sauti_opus_range_icdf(rd,sauti_silk_nlsf_ext_icdf,8);
        else if(ix==2*NLSF_QUANT_MAX_AMPLITUDE)ix+=sauti_opus_range_icdf(rd,sauti_silk_nlsf_ext_icdf,8);
        x->nlsf[i+1]=(int8_t)(ix-NLSF_QUANT_MAX_AMPLITUDE);
    }
    if(d->nb_subfr==MAX_NB_SUBFR)x->nlsf_interp_q2=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_nlsf_interp_icdf,8);
    else x->nlsf_interp_q2=4;
    if(x->signal_type==TYPE_VOICED){
        decode_absolute_lag=1;
        if(cond_coding==CODE_CONDITIONALLY&&d->ec_prev_signal_type==TYPE_VOICED){
            delta_lag=(i16)sauti_opus_range_icdf(rd,sauti_silk_pitch_delta_icdf,8);
            if(delta_lag>0){
                delta_lag-=9;
                x->lag_index=(i16)(d->ec_prev_lag_index+delta_lag);
                decode_absolute_lag=0;
            }
        }
        if(decode_absolute_lag){
            x->lag_index=(i16)((i16)sauti_opus_range_icdf(rd,sauti_silk_pitch_lag_icdf,8)*(d->fs_khz>>1));
            x->lag_index=(i16)(x->lag_index+(i16)sauti_opus_range_icdf(rd,d->pitch_lag_low_bits_icdf,8));
        }
        d->ec_prev_lag_index=x->lag_index;
        x->contour_index=(int8_t)sauti_opus_range_icdf(rd,d->pitch_contour_icdf,8);
        x->per_index=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_ltp_per_index_icdf,8);
        for(k=0;k<d->nb_subfr;k++){
            const uint8_t *tab=x->per_index==0?sauti_silk_ltp_gain_icdf_0:x->per_index==1?sauti_silk_ltp_gain_icdf_1:sauti_silk_ltp_gain_icdf_2;
            x->ltp_index[k]=(int8_t)sauti_opus_range_icdf(rd,tab,8);
        }
        if(cond_coding==CODE_INDEPENDENTLY)x->ltp_scale_index=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_ltpscale_icdf,8);
        else x->ltp_scale_index=0;
    }
    d->ec_prev_signal_type=x->signal_type;
    x->seed=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_uniform4_icdf,8);
}

static void gains_dequant(i32 *gain_q16,const int8_t *ind,int8_t *prev_ind,int conditional,int nb_subfr){
    const i32 OFFSET=(2*128)/6+16*128,INV_SCALE_Q16=(65536*(((88-2)*128)/6))/(N_LEVELS_QGAIN-1);
    for(int k=0;k<nb_subfr;k++){
        if(k==0&&!conditional)*prev_ind=(int8_t)MAXI(ind[k],*prev_ind-16);
        else{
            int ind_tmp=ind[k]+MIN_DELTA_GAIN_QUANT;
            int threshold=2*MAX_DELTA_GAIN_QUANT-N_LEVELS_QGAIN+*prev_ind;
            if(ind_tmp>threshold)*prev_ind=(int8_t)(*prev_ind+LSHIFT32(ind_tmp,1)-threshold);
            else *prev_ind=(int8_t)(*prev_ind+ind_tmp);
        }
        *prev_ind=(int8_t)LIMIT(*prev_ind,0,N_LEVELS_QGAIN-1);
        gain_q16[k]=silk_log2lin(MINI(SMULWB(INV_SCALE_Q16,*prev_ind)+OFFSET,3967));
    }
}

static void decode_pitch(i16 lag_index,int8_t contour_index,int *pitch_lags,int fs_khz,int nb_subfr){
    const int8_t *cb;
    int cbk_size;
    if(fs_khz==8){
        if(nb_subfr==MAX_NB_SUBFR){cb=&sauti_silk_cb_lags_stage2[0][0];cbk_size=PE_NB_CBKS_STAGE2_EXT;}
        else{cb=&sauti_silk_cb_lags_stage2_10ms[0][0];cbk_size=PE_NB_CBKS_STAGE2_10MS;}
    }else{
        if(nb_subfr==MAX_NB_SUBFR){cb=&sauti_silk_cb_lags_stage3[0][0];cbk_size=PE_NB_CBKS_STAGE3_MAX;}
        else{cb=&sauti_silk_cb_lags_stage3_10ms[0][0];cbk_size=PE_NB_CBKS_STAGE3_10MS;}
    }
    int min_lag=PE_MIN_LAG_MS*fs_khz,max_lag=PE_MAX_LAG_MS*fs_khz,lag=min_lag+lag_index;
    for(int k=0;k<nb_subfr;k++){
        pitch_lags[k]=lag+cb[k*cbk_size+contour_index];
        pitch_lags[k]=LIMIT(pitch_lags[k],min_lag,max_lag);
    }
}

static void decode_parameters(Dec *d,Ctrl *c,int cond_coding){
    i16 nlsf_q15[MAX_LPC_ORDER],nlsf0_q15[MAX_LPC_ORDER];
    gains_dequant(c->gains_q16,d->indices.gains,&d->last_gain_index,cond_coding==CODE_CONDITIONALLY,d->nb_subfr);
    nlsf_decode(nlsf_q15,d->indices.nlsf,d->nlsf_cb);
    nlsf2a(c->pred_coef_q12[1],nlsf_q15,d->lpc_order);
    if(d->first_frame_after_reset==1)d->indices.nlsf_interp_q2=4;
    if(d->indices.nlsf_interp_q2<4){
        for(int i=0;i<d->lpc_order;i++)nlsf0_q15[i]=(i16)(d->prev_nlsf_q15[i]+((d->indices.nlsf_interp_q2*(nlsf_q15[i]-d->prev_nlsf_q15[i]))>>2));
        nlsf2a(c->pred_coef_q12[0],nlsf0_q15,d->lpc_order);
    }else memcpy(c->pred_coef_q12[0],c->pred_coef_q12[1],(size_t)d->lpc_order*sizeof(i16));
    memcpy(d->prev_nlsf_q15,nlsf_q15,(size_t)d->lpc_order*sizeof(i16));
    if(d->loss_cnt){
        bwexpander(c->pred_coef_q12[0],d->lpc_order,BWE_AFTER_LOSS_Q16);
        bwexpander(c->pred_coef_q12[1],d->lpc_order,BWE_AFTER_LOSS_Q16);
    }
    if(d->indices.signal_type==TYPE_VOICED){
        decode_pitch(d->indices.lag_index,d->indices.contour_index,c->pitchl,d->fs_khz,d->nb_subfr);
        const int8_t *cbk=d->indices.per_index==0?&sauti_silk_ltp_vq_0[0][0]:d->indices.per_index==1?&sauti_silk_ltp_vq_1[0][0]:&sauti_silk_ltp_vq_2[0][0];
        for(int k=0;k<d->nb_subfr;k++){
            int ix=d->indices.ltp_index[k];
            for(int i=0;i<LTP_ORDER;i++)c->ltp_coef_q14[k*LTP_ORDER+i]=(i16)LSHIFT32(cbk[ix*LTP_ORDER+i],7);
        }
        c->ltp_scale_q14=sauti_silk_ltpscales_q14[d->indices.ltp_scale_index];
    }else{
        memset(c->pitchl,0,(size_t)d->nb_subfr*sizeof(int));
        memset(c->ltp_coef_q14,0,(size_t)(LTP_ORDER*d->nb_subfr)*sizeof(i16));
        d->indices.per_index=0;
        c->ltp_scale_q14=0;
    }
}

/* ---- excitation to speech ---- */
static void decode_core(Dec *d,Ctrl *c,i16 *xq,const i16 *pulses){
    int i,k,lag=0,start_idx,sltp_buf_idx,interp_flag,signal_type;
    i16 a_q12_tmp[MAX_LPC_ORDER];
    i16 sltp[MAX_FRAME_LENGTH];
    i32 sltp_q15[MAX_FRAME_LENGTH+MAX_FRAME_LENGTH];
    i32 res_q14[MAX_SUB_FRAME_LENGTH];
    i32 slpc_q14[MAX_SUB_FRAME_LENGTH+MAX_LPC_ORDER];
    i32 ltp_pred_q13,lpc_pred_q10,gain_q10,inv_gain_q31,gain_adj_q16,rand_seed,offset_q10;
    i32 *pexc=d->exc_q14,*pres;
    i16 *pxq=xq;
    offset_q10=sauti_silk_quant_offsets_q10[d->indices.signal_type>>1][d->indices.quant_offset_type];
    interp_flag=d->indices.nlsf_interp_q2<(1<<2);
    rand_seed=d->indices.seed;
    for(i=0;i<d->frame_length;i++){
        rand_seed=RAND(rand_seed);
        d->exc_q14[i]=LSHIFT32((i32)pulses[i],14);
        if(d->exc_q14[i]>0)d->exc_q14[i]-=QUANT_LEVEL_ADJUST_Q10<<4;
        else if(d->exc_q14[i]<0)d->exc_q14[i]+=QUANT_LEVEL_ADJUST_Q10<<4;
        d->exc_q14[i]+=offset_q10<<4;
        if(rand_seed<0)d->exc_q14[i]=-d->exc_q14[i];
        rand_seed=ADD32(rand_seed,pulses[i]);
    }
    memcpy(slpc_q14,d->slpc_q14_buf,MAX_LPC_ORDER*sizeof(i32));
    sltp_buf_idx=d->ltp_mem_length;
    for(k=0;k<d->nb_subfr;k++){
        pres=res_q14;
        const i16 *A=c->pred_coef_q12[k>>1];
        memcpy(a_q12_tmp,A,(size_t)d->lpc_order*sizeof(i16));
        i16 *B=&c->ltp_coef_q14[k*LTP_ORDER];
        signal_type=d->indices.signal_type;
        gain_q10=c->gains_q16[k]>>6;
        inv_gain_q31=inverse32_varq(c->gains_q16[k],47);
        if(c->gains_q16[k]!=d->prev_gain_q16){
            gain_adj_q16=div32_varq(d->prev_gain_q16,c->gains_q16[k],16);
            for(i=0;i<MAX_LPC_ORDER;i++)slpc_q14[i]=SMULWW(gain_adj_q16,slpc_q14[i]);
        }else gain_adj_q16=(i32)1<<16;
        d->prev_gain_q16=c->gains_q16[k];
        if(d->loss_cnt&&d->prev_signal_type==TYPE_VOICED&&d->indices.signal_type!=TYPE_VOICED&&k<MAX_NB_SUBFR/2){
            memset(B,0,LTP_ORDER*sizeof(i16));
            B[LTP_ORDER/2]=(i16)FIX_CONST(0.25,14);
            signal_type=TYPE_VOICED;
            c->pitchl[k]=d->lag_prev;
        }
        if(signal_type==TYPE_VOICED){
            lag=c->pitchl[k];
            if(k==0||(k==2&&interp_flag)){
                start_idx=d->ltp_mem_length-lag-d->lpc_order-LTP_ORDER/2;
                if(start_idx<=0)start_idx=1;           /* corrupt data: the reference asserts */
                if(k==2)memcpy(&d->out_buf[d->ltp_mem_length],xq,(size_t)(2*d->subfr_length)*sizeof(i16));
                lpc_analysis_filter(&sltp[start_idx],&d->out_buf[start_idx+k*d->subfr_length],A,d->ltp_mem_length-start_idx,d->lpc_order);
                if(k==0)inv_gain_q31=LSHIFT32(SMULWB(inv_gain_q31,c->ltp_scale_q14),2);
                for(i=0;i<lag+LTP_ORDER/2;i++)sltp_q15[sltp_buf_idx-i-1]=SMULWB(inv_gain_q31,sltp[d->ltp_mem_length-i-1]);
            }else if(gain_adj_q16!=(i32)1<<16){
                for(i=0;i<lag+LTP_ORDER/2;i++)sltp_q15[sltp_buf_idx-i-1]=SMULWW(gain_adj_q16,sltp_q15[sltp_buf_idx-i-1]);
            }
        }
        if(signal_type==TYPE_VOICED){
            const i32 *pred_lag=&sltp_q15[sltp_buf_idx-lag+LTP_ORDER/2];
            for(i=0;i<d->subfr_length;i++){
                ltp_pred_q13=2;
                ltp_pred_q13=SMLAWB(ltp_pred_q13,pred_lag[0],B[0]);
                ltp_pred_q13=SMLAWB(ltp_pred_q13,pred_lag[-1],B[1]);
                ltp_pred_q13=SMLAWB(ltp_pred_q13,pred_lag[-2],B[2]);
                ltp_pred_q13=SMLAWB(ltp_pred_q13,pred_lag[-3],B[3]);
                ltp_pred_q13=SMLAWB(ltp_pred_q13,pred_lag[-4],B[4]);
                pred_lag++;
                pres[i]=ADD32(pexc[i],LSHIFT32(ltp_pred_q13,1));
                sltp_q15[sltp_buf_idx]=LSHIFT32(pres[i],1);
                sltp_buf_idx++;
            }
        }else pres=pexc;
        for(i=0;i<d->subfr_length;i++){
            lpc_pred_q10=d->lpc_order>>1;
            for(int j=0;j<d->lpc_order;j++)lpc_pred_q10=SMLAWB(lpc_pred_q10,slpc_q14[MAX_LPC_ORDER+i-1-j],a_q12_tmp[j]);
            slpc_q14[MAX_LPC_ORDER+i]=add_sat32(pres[i],lshift_sat32(lpc_pred_q10,4));
            {
                i32 v=RSHIFT_ROUND(SMULWW(slpc_q14[MAX_LPC_ORDER+i],gain_q10),8);
                pxq[i]=(i16)SAT16(v);
            }
        }
        memcpy(slpc_q14,&slpc_q14[d->subfr_length],MAX_LPC_ORDER*sizeof(i32));
        pexc+=d->subfr_length;
        pxq+=d->subfr_length;
    }
    memcpy(d->slpc_q14_buf,slpc_q14,MAX_LPC_ORDER*sizeof(i32));
}

/* ---- packet loss concealment (RFC 6716 section 4.2.8) ---- */
#define PLC_BWE_COEF FIX_CONST(0.99,16)
#define V_PITCH_GAIN_START_MIN_Q14 11469
#define V_PITCH_GAIN_START_MAX_Q14 15565
#define MAX_PITCH_LAG_MS 18
#define RAND_BUF_SIZE 128
#define RAND_BUF_MASK (RAND_BUF_SIZE-1)
#define LOG2_INV_LPC_GAIN_HIGH_THRES 3
#define LOG2_INV_LPC_GAIN_LOW_THRES 8
#define PITCH_DRIFT_FAC_Q16 655

static void plc_reset(Dec *d){
    d->plc.pitchl_q8=LSHIFT32(d->frame_length,8-1);
    d->plc.prev_gain_q16[0]=1<<16;
    d->plc.prev_gain_q16[1]=1<<16;
    d->plc.subfr_length=20;
    d->plc.nb_subfr=2;
}

static void plc_update(Dec *d,const Ctrl *c){
    Plc *p=&d->plc;
    i32 ltp_gain_q14=0,tmp_gain;
    d->prev_signal_type=d->indices.signal_type;
    if(d->indices.signal_type==TYPE_VOICED){
        for(int j=0;j*d->subfr_length<c->pitchl[d->nb_subfr-1];j++){
            if(j==d->nb_subfr)break;
            tmp_gain=0;
            for(int i=0;i<LTP_ORDER;i++)tmp_gain+=c->ltp_coef_q14[(d->nb_subfr-1-j)*LTP_ORDER+i];
            if(tmp_gain>ltp_gain_q14){
                ltp_gain_q14=tmp_gain;
                memcpy(p->ltp_coef_q14,&c->ltp_coef_q14[(d->nb_subfr-1-j)*LTP_ORDER],LTP_ORDER*sizeof(i16));
                p->pitchl_q8=LSHIFT32(c->pitchl[d->nb_subfr-1-j],8);
            }
        }
        memset(p->ltp_coef_q14,0,LTP_ORDER*sizeof(i16));
        p->ltp_coef_q14[LTP_ORDER/2]=(i16)ltp_gain_q14;
        if(ltp_gain_q14<V_PITCH_GAIN_START_MIN_Q14){
            i32 tmp=LSHIFT32(V_PITCH_GAIN_START_MIN_Q14,10),scale_q10=tmp/MAXI(ltp_gain_q14,1);
            for(int i=0;i<LTP_ORDER;i++)p->ltp_coef_q14[i]=(i16)(SMULBB(p->ltp_coef_q14[i],scale_q10)>>10);
        }else if(ltp_gain_q14>V_PITCH_GAIN_START_MAX_Q14){
            i32 tmp=LSHIFT32(V_PITCH_GAIN_START_MAX_Q14,14),scale_q14=tmp/MAXI(ltp_gain_q14,1);
            for(int i=0;i<LTP_ORDER;i++)p->ltp_coef_q14[i]=(i16)(SMULBB(p->ltp_coef_q14[i],scale_q14)>>14);
        }
    }else{
        p->pitchl_q8=LSHIFT32(SMULBB(d->fs_khz,18),8);
        memset(p->ltp_coef_q14,0,LTP_ORDER*sizeof(i16));
    }
    memcpy(p->prev_lpc_q12,c->pred_coef_q12[1],(size_t)d->lpc_order*sizeof(i16));
    p->prev_ltp_scale_q14=(i16)c->ltp_scale_q14;
    memcpy(p->prev_gain_q16,&c->gains_q16[d->nb_subfr-2],2*sizeof(i32));
    p->subfr_length=d->subfr_length;
    p->nb_subfr=d->nb_subfr;
}

static void plc_conceal(Dec *d,Ctrl *c,i16 *frame){
    static const i16 harm_att_q15[2]={32440,31130},rand_att_v_q15[2]={31130,26214},rand_att_uv_q15[2]={32440,29491};
    Plc *p=&d->plc;
    i32 sltp_q14[MAX_FRAME_LENGTH+MAX_FRAME_LENGTH];
    i16 sltp[MAX_FRAME_LENGTH];
    i16 a_q12[MAX_LPC_ORDER],exc_buf[2*MAX_SUB_FRAME_LENGTH];
    i32 prev_gain_q10[2],energy1,energy2,rand_seed,harm_gain_q15,rand_gain_q15,inv_gain_q30,lpc_pred_q10,ltp_pred_q12;
    int shift1,shift2,lag,idx,sltp_buf_idx;
    i16 rand_scale_q14;
    i16 *B=p->ltp_coef_q14;
    const i32 *rand_ptr;
    i32 *slpc;
    prev_gain_q10[0]=p->prev_gain_q16[0]>>6;
    prev_gain_q10[1]=p->prev_gain_q16[1]>>6;
    if(d->first_frame_after_reset)memset(p->prev_lpc_q12,0,sizeof(p->prev_lpc_q12));
    for(int k=0;k<2;k++)for(int i=0;i<d->subfr_length;i++){
        i32 v=SMULWW(d->exc_q14[i+(k+d->nb_subfr-2)*d->subfr_length],prev_gain_q10[k])>>8;
        exc_buf[k*d->subfr_length+i]=(i16)SAT16(v);
    }
    sum_sqr_shift(&energy1,&shift1,exc_buf,d->subfr_length);
    sum_sqr_shift(&energy2,&shift2,&exc_buf[d->subfr_length],d->subfr_length);
    if((energy1>>shift2)<(energy2>>shift1))rand_ptr=&d->exc_q14[MAXI(0,(p->nb_subfr-1)*p->subfr_length-RAND_BUF_SIZE)];
    else rand_ptr=&d->exc_q14[MAXI(0,p->nb_subfr*p->subfr_length-RAND_BUF_SIZE)];
    rand_scale_q14=p->rand_scale_q14;
    harm_gain_q15=harm_att_q15[MINI(1,d->loss_cnt)];
    if(d->prev_signal_type==TYPE_VOICED)rand_gain_q15=rand_att_v_q15[MINI(1,d->loss_cnt)];
    else rand_gain_q15=rand_att_uv_q15[MINI(1,d->loss_cnt)];
    bwexpander(p->prev_lpc_q12,d->lpc_order,PLC_BWE_COEF);
    memcpy(a_q12,p->prev_lpc_q12,(size_t)d->lpc_order*sizeof(i16));
    if(d->loss_cnt==0){
        rand_scale_q14=1<<14;
        if(d->prev_signal_type==TYPE_VOICED){
            for(int i=0;i<LTP_ORDER;i++)rand_scale_q14=(i16)(rand_scale_q14-B[i]);
            rand_scale_q14=(i16)MAXI(3277,rand_scale_q14);
            rand_scale_q14=(i16)(SMULBB(rand_scale_q14,p->prev_ltp_scale_q14)>>14);
        }else{
            i32 inv_gain_q30_l=lpc_inverse_pred_gain(p->prev_lpc_q12,d->lpc_order);
            i32 down=MINI((i32)1<<30>>LOG2_INV_LPC_GAIN_HIGH_THRES,inv_gain_q30_l);
            down=MAXI((i32)1<<30>>LOG2_INV_LPC_GAIN_LOW_THRES,down);
            down=LSHIFT32(down,LOG2_INV_LPC_GAIN_HIGH_THRES);
            rand_gain_q15=SMULWB(down,rand_gain_q15)>>14;
        }
    }
    rand_seed=p->rand_seed;
    lag=RSHIFT_ROUND(p->pitchl_q8,8);
    sltp_buf_idx=d->ltp_mem_length;
    idx=d->ltp_mem_length-lag-d->lpc_order-LTP_ORDER/2;
    if(idx<=0)idx=1;
    lpc_analysis_filter(&sltp[idx],&d->out_buf[idx],a_q12,d->ltp_mem_length-idx,d->lpc_order);
    inv_gain_q30=inverse32_varq(p->prev_gain_q16[1],46);
    inv_gain_q30=MINI(inv_gain_q30,INT32_MAX>>1);
    for(int i=idx+d->lpc_order;i<d->ltp_mem_length;i++)sltp_q14[i]=SMULWB(inv_gain_q30,sltp[i]);
    for(int k=0;k<d->nb_subfr;k++){
        const i32 *pred_lag=&sltp_q14[sltp_buf_idx-lag+LTP_ORDER/2];
        for(int i=0;i<d->subfr_length;i++){
            ltp_pred_q12=2;
            ltp_pred_q12=SMLAWB(ltp_pred_q12,pred_lag[0],B[0]);
            ltp_pred_q12=SMLAWB(ltp_pred_q12,pred_lag[-1],B[1]);
            ltp_pred_q12=SMLAWB(ltp_pred_q12,pred_lag[-2],B[2]);
            ltp_pred_q12=SMLAWB(ltp_pred_q12,pred_lag[-3],B[3]);
            ltp_pred_q12=SMLAWB(ltp_pred_q12,pred_lag[-4],B[4]);
            pred_lag++;
            rand_seed=RAND(rand_seed);
            idx=(rand_seed>>25)&RAND_BUF_MASK;
            sltp_q14[sltp_buf_idx]=LSHIFT32(SMLAWB(ltp_pred_q12,rand_ptr[idx],rand_scale_q14),2);
            sltp_buf_idx++;
        }
        for(int j=0;j<LTP_ORDER;j++)B[j]=(i16)(SMULBB(harm_gain_q15,B[j])>>15);
        rand_scale_q14=(i16)(SMULBB(rand_scale_q14,rand_gain_q15)>>15);
        p->pitchl_q8=SMLAWB(p->pitchl_q8,p->pitchl_q8,PITCH_DRIFT_FAC_Q16);
        p->pitchl_q8=MINI(p->pitchl_q8,LSHIFT32(SMULBB(MAX_PITCH_LAG_MS,d->fs_khz),8));
        lag=RSHIFT_ROUND(p->pitchl_q8,8);
    }
    slpc=&sltp_q14[d->ltp_mem_length-MAX_LPC_ORDER];
    memcpy(slpc,d->slpc_q14_buf,MAX_LPC_ORDER*sizeof(i32));
    for(int i=0;i<d->frame_length;i++){
        lpc_pred_q10=d->lpc_order>>1;
        for(int j=0;j<d->lpc_order;j++)lpc_pred_q10=SMLAWB(lpc_pred_q10,slpc[MAX_LPC_ORDER+i-j-1],a_q12[j]);
        slpc[MAX_LPC_ORDER+i]=add_sat32(slpc[MAX_LPC_ORDER+i],lshift_sat32(lpc_pred_q10,4));
        {
            i32 v=RSHIFT_ROUND(SMULWW(slpc[MAX_LPC_ORDER+i],prev_gain_q10[1]),8);
            v=SAT16(v);
            frame[i]=(i16)SAT16(v);
        }
    }
    memcpy(d->slpc_q14_buf,&slpc[d->frame_length],MAX_LPC_ORDER*sizeof(i32));
    p->rand_seed=rand_seed;
    p->rand_scale_q14=rand_scale_q14;
    for(int i=0;i<MAX_NB_SUBFR;i++)c->pitchl[i]=lag;
}

static void plc(Dec *d,Ctrl *c,i16 *frame,int lost){
    if(d->fs_khz!=d->plc.fs_khz){
        plc_reset(d);
        d->plc.fs_khz=d->fs_khz;
    }
    if(lost){
        plc_conceal(d,c,frame);
        d->loss_cnt++;
    }else plc_update(d,c);
}

static void plc_glue_frames(Dec *d,i16 *frame,int length){
    Plc *p=&d->plc;
    if(d->loss_cnt){
        sum_sqr_shift(&p->conc_energy,&p->conc_energy_shift,frame,length);
        p->last_frame_lost=1;
    }else{
        if(p->last_frame_lost){
            i32 energy;
            int energy_shift;
            sum_sqr_shift(&energy,&energy_shift,frame,length);
            if(energy_shift>p->conc_energy_shift)p->conc_energy>>=energy_shift-p->conc_energy_shift;
            else if(energy_shift<p->conc_energy_shift)energy>>=p->conc_energy_shift-energy_shift;
            if(energy>p->conc_energy){
                i32 frac_q24,lz,gain_q16,slope_q16;
                lz=clz32(p->conc_energy)-1;
                p->conc_energy=LSHIFT32(p->conc_energy,lz);
                energy>>=MAXI(24-lz,0);
                frac_q24=p->conc_energy/MAXI(energy,1);
                gain_q16=LSHIFT32(sqrt_approx(frac_q24),4);
                slope_q16=((i32)(1<<16)-gain_q16)/length;
                slope_q16=LSHIFT32(slope_q16,2);
                for(int i=0;i<length;i++){
                    frame[i]=(i16)SMULWB(gain_q16,frame[i]);
                    gain_q16+=slope_q16;
                    if(gain_q16>(i32)1<<16)break;
                }
            }
        }
        p->last_frame_lost=0;
    }
}

/* ---- comfort noise ---- */
static void cng_reset(Dec *d){
    i32 step=32767/(d->lpc_order+1),acc=0;
    for(int i=0;i<d->lpc_order;i++){
        acc+=step;
        d->cng.smth_nlsf_q15[i]=(i16)acc;
    }
    d->cng.smth_gain_q16=0;
    d->cng.rand_seed=3176576;
}

static void cng(Dec *d,Ctrl *c,i16 *frame,int length){
    Cng *g=&d->cng;
    i32 cng_sig[MAX_FRAME_LENGTH+MAX_LPC_ORDER];
    i16 a_q12[MAX_LPC_ORDER];
    if(d->fs_khz!=g->fs_khz){
        cng_reset(d);
        g->fs_khz=d->fs_khz;
    }
    if(d->loss_cnt==0&&d->prev_signal_type==TYPE_NO_VOICE_ACTIVITY){
        for(int i=0;i<d->lpc_order;i++)g->smth_nlsf_q15[i]=(i16)(g->smth_nlsf_q15[i]+SMULWB((i32)d->prev_nlsf_q15[i]-(i32)g->smth_nlsf_q15[i],CNG_NLSF_SMTH_Q16));
        i32 max_gain=0;
        int subfr=0;
        for(int i=0;i<d->nb_subfr;i++)if(c->gains_q16[i]>max_gain){max_gain=c->gains_q16[i];subfr=i;}
        memmove(&g->exc_buf_q14[d->subfr_length],g->exc_buf_q14,(size_t)(d->nb_subfr-1)*(size_t)d->subfr_length*sizeof(i32));
        memcpy(g->exc_buf_q14,&d->exc_q14[subfr*d->subfr_length],(size_t)d->subfr_length*sizeof(i32));
        for(int i=0;i<d->nb_subfr;i++){
            g->smth_gain_q16+=SMULWB(c->gains_q16[i]-g->smth_gain_q16,CNG_GAIN_SMTH_Q16);
            if(SMULWW(g->smth_gain_q16,CNG_GAIN_SMTH_THRESHOLD_Q16)>c->gains_q16[i])g->smth_gain_q16=c->gains_q16[i];
        }
    }
    if(d->loss_cnt){
        i32 gain_q16=SMULWW(d->plc.rand_scale_q14,d->plc.prev_gain_q16[1]),gain_q10;
        if(gain_q16>=(1<<21)||g->smth_gain_q16>(1<<23)){
            gain_q16=SMULTT(gain_q16,gain_q16);
            gain_q16=SUB32(SMULTT(g->smth_gain_q16,g->smth_gain_q16),LSHIFT32(gain_q16,5));
            gain_q16=LSHIFT32(sqrt_approx(gain_q16),16);
        }else{
            gain_q16=SMULWW(gain_q16,gain_q16);
            gain_q16=SUB32(SMULWW(g->smth_gain_q16,g->smth_gain_q16),LSHIFT32(gain_q16,5));
            gain_q16=LSHIFT32(sqrt_approx(gain_q16),8);
        }
        gain_q10=gain_q16>>6;
        {
            int exc_mask=CNG_BUF_MASK_MAX;
            i32 seed=g->rand_seed;
            while(exc_mask>length)exc_mask>>=1;
            for(int i=0;i<length;i++){
                seed=RAND(seed);
                cng_sig[MAX_LPC_ORDER+i]=g->exc_buf_q14[(seed>>24)&exc_mask];
            }
            g->rand_seed=seed;
        }
        nlsf2a(a_q12,g->smth_nlsf_q15,d->lpc_order);
        memcpy(cng_sig,g->synth_state,MAX_LPC_ORDER*sizeof(i32));
        for(int i=0;i<length;i++){
            i32 lpc_pred_q10=d->lpc_order>>1;
            for(int j=0;j<d->lpc_order;j++)lpc_pred_q10=SMLAWB(lpc_pred_q10,cng_sig[MAX_LPC_ORDER+i-1-j],a_q12[j]);
            cng_sig[MAX_LPC_ORDER+i]=add_sat32(cng_sig[MAX_LPC_ORDER+i],lshift_sat32(lpc_pred_q10,4));
            {
                i32 v=RSHIFT_ROUND(SMULWW(cng_sig[MAX_LPC_ORDER+i],gain_q10),8);
                v=SAT16(v);
                i32 sum=(i32)frame[i]+v;
                frame[i]=(i16)SAT16(sum);
            }
        }
        memcpy(g->synth_state,&cng_sig[length],MAX_LPC_ORDER*sizeof(i32));
    }else memset(g->synth_state,0,(size_t)d->lpc_order*sizeof(i32));
}

/* ---- one frame ---- */
static void decode_frame(Dec *d,SautiOpusRange *rd,i16 *out,int lost_flag,int cond_coding){
    Ctrl c;
    int L=d->frame_length,mv_len;
    c.ltp_scale_q14=0;
    memset(c.ltp_coef_q14,0,sizeof(c.ltp_coef_q14));
    memset(c.pitchl,0,sizeof(c.pitchl));
    if(lost_flag==SAUTI_SILK_DECODE_NORMAL||(lost_flag==SAUTI_SILK_DECODE_LBRR&&d->lbrr_flags[d->frames_decoded]==1)){
        i16 pulses[(MAX_FRAME_LENGTH+SHELL_FRAME-1)&~(SHELL_FRAME-1)];
        decode_indices(d,rd,d->frames_decoded,lost_flag,cond_coding);
        decode_pulses(rd,pulses,d->indices.signal_type,d->indices.quant_offset_type,d->frame_length);
        decode_parameters(d,&c,cond_coding);
        decode_core(d,&c,out,pulses);
        mv_len=d->ltp_mem_length-d->frame_length;
        memmove(d->out_buf,&d->out_buf[d->frame_length],(size_t)mv_len*sizeof(i16));
        memcpy(&d->out_buf[mv_len],out,(size_t)d->frame_length*sizeof(i16));
        plc(d,&c,out,0);
        d->loss_cnt=0;
        d->prev_signal_type=d->indices.signal_type;
        d->first_frame_after_reset=0;
    }else{
        plc(d,&c,out,1);
        mv_len=d->ltp_mem_length-d->frame_length;
        memmove(d->out_buf,&d->out_buf[d->frame_length],(size_t)mv_len*sizeof(i16));
        memcpy(&d->out_buf[mv_len],out,(size_t)d->frame_length*sizeof(i16));
    }
    cng(d,&c,out,L);
    plc_glue_frames(d,out,L);
    d->lag_prev=c.pitchl[d->nb_subfr-1];
}

/* ---- resampler to 48 kHz (up2 IIR followed by the 12 phase FIR) ---- */
static const i16 UP2_HQ_0[3]={1746,14986,-26453},UP2_HQ_1[3]={6854,25769,-9994};

static void up2_hq(i32 *S,i16 *out,const i16 *in,i32 len){
    for(i32 k=0;k<len;k++){
        i32 in32=LSHIFT32((i32)in[k],10),Y,X,o1,o2;
        Y=SUB32(in32,S[0]);X=SMULWB(Y,UP2_HQ_0[0]);o1=ADD32(S[0],X);S[0]=ADD32(in32,X);
        Y=SUB32(o1,S[1]);X=SMULWB(Y,UP2_HQ_0[1]);o2=ADD32(S[1],X);S[1]=ADD32(o1,X);
        Y=SUB32(o2,S[2]);X=SMLAWB(Y,Y,UP2_HQ_0[2]);o1=ADD32(S[2],X);S[2]=ADD32(o2,X);
        {i32 v=RSHIFT_ROUND(o1,10);out[2*k]=(i16)SAT16(v);}
        Y=SUB32(in32,S[3]);X=SMULWB(Y,UP2_HQ_1[0]);o1=ADD32(S[3],X);S[3]=ADD32(in32,X);
        Y=SUB32(o1,S[4]);X=SMULWB(Y,UP2_HQ_1[1]);o2=ADD32(S[4],X);S[4]=ADD32(o1,X);
        Y=SUB32(o2,S[5]);X=SMLAWB(Y,Y,UP2_HQ_1[2]);o1=ADD32(S[5],X);S[5]=ADD32(o2,X);
        {i32 v=RSHIFT_ROUND(o1,10);out[2*k+1]=(i16)SAT16(v);}
    }
}

static i16 *iir_fir_interpol(i16 *out,const i16 *buf,i32 max_index_q16,i32 index_increment_q16){
    for(i32 index=0;index<max_index_q16;index+=index_increment_q16){
        i32 table_index=SMULWB(index&0xFFFF,12);
        const i16 *bp=&buf[index>>16];
        i32 r=SMULBB(bp[0],sauti_silk_resampler_frac_fir12[table_index][0]);
        r=SMLABB(r,bp[1],sauti_silk_resampler_frac_fir12[table_index][1]);
        r=SMLABB(r,bp[2],sauti_silk_resampler_frac_fir12[table_index][2]);
        r=SMLABB(r,bp[3],sauti_silk_resampler_frac_fir12[table_index][3]);
        r=SMLABB(r,bp[4],sauti_silk_resampler_frac_fir12[11-table_index][3]);
        r=SMLABB(r,bp[5],sauti_silk_resampler_frac_fir12[11-table_index][2]);
        r=SMLABB(r,bp[6],sauti_silk_resampler_frac_fir12[11-table_index][1]);
        r=SMLABB(r,bp[7],sauti_silk_resampler_frac_fir12[11-table_index][0]);
        {i32 v=RSHIFT_ROUND(r,15);*out++=(i16)SAT16(v);}
    }
    return out;
}

static void iir_fir(Resampler *S,i16 *out,const i16 *in,i32 inLen){
    i16 buf[2*MAX_FS_KHZ*RESAMPLER_MAX_BATCH_SIZE_MS+RESAMPLER_ORDER_FIR_12];
    i32 n_in;
    memcpy(buf,S->s_fir,RESAMPLER_ORDER_FIR_12*sizeof(i16));
    for(;;){
        n_in=MINI(inLen,S->batch_size);
        up2_hq(S->s_iir,&buf[RESAMPLER_ORDER_FIR_12],in,n_in);
        out=iir_fir_interpol(out,buf,LSHIFT32(n_in,16+1),S->inv_ratio_q16);
        in+=n_in;
        inLen-=n_in;
        if(inLen>0)memcpy(buf,&buf[n_in<<1],RESAMPLER_ORDER_FIR_12*sizeof(i16));
        else break;
    }
    memcpy(S->s_fir,&buf[n_in<<1],RESAMPLER_ORDER_FIR_12*sizeof(i16));
}

static int resampler_init(Resampler *S,int fs_in_hz){
    int rate_id;
    memset(S,0,sizeof(*S));
    if(fs_in_hz!=8000&&fs_in_hz!=12000&&fs_in_hz!=16000)return 0;
    rate_id=((fs_in_hz>>12)-(fs_in_hz>16000))-1;
    S->input_delay=sauti_silk_resampler_delay_dec[rate_id][4];
    S->fs_in_khz=fs_in_hz/1000;
    S->fs_out_khz=48;
    S->batch_size=S->fs_in_khz*RESAMPLER_MAX_BATCH_SIZE_MS;
    S->inv_ratio_q16=LSHIFT32((LSHIFT32(fs_in_hz,14+1))/48000,2);
    while(SMULWW(S->inv_ratio_q16,48000)<LSHIFT32(fs_in_hz,1))S->inv_ratio_q16++;
    return 1;
}

static void resample(Resampler *S,i16 *out,const i16 *in,i32 inLen){
    i32 n=S->fs_in_khz-S->input_delay;
    memcpy(&S->delay_buf[S->input_delay],in,(size_t)n*sizeof(i16));
    iir_fir(S,out,S->delay_buf,S->fs_in_khz);
    iir_fir(S,&out[S->fs_out_khz],&in[n],inLen-S->fs_in_khz);
    memcpy(S->delay_buf,&in[inLen-S->input_delay],(size_t)S->input_delay*sizeof(i16));
}

/* ---- decoder state ---- */
static void dec_reset(Dec *d){
    memset(d,0,sizeof(*d));
    d->first_frame_after_reset=1;
    d->prev_gain_q16=65536;
    cng_reset(d);
    plc_reset(d);
}

static int set_fs(Dec *d,int fs_khz,i32 fs_api_hz){
    int frame_length;
    d->subfr_length=SUB_FRAME_LENGTH_MS*fs_khz;
    frame_length=d->nb_subfr*d->subfr_length;
    if(d->fs_khz!=fs_khz||d->fs_api_hz!=fs_api_hz){
        if(!resampler_init(&d->resampler,fs_khz*1000))return 0;
        d->fs_api_hz=fs_api_hz;
    }
    if(d->fs_khz!=fs_khz||frame_length!=d->frame_length){
        if(fs_khz==8)d->pitch_contour_icdf=d->nb_subfr==MAX_NB_SUBFR?sauti_silk_pitch_contour_nb_icdf:sauti_silk_pitch_contour_10ms_nb_icdf;
        else d->pitch_contour_icdf=d->nb_subfr==MAX_NB_SUBFR?sauti_silk_pitch_contour_icdf:sauti_silk_pitch_contour_10ms_icdf;
        if(d->fs_khz!=fs_khz){
            d->ltp_mem_length=LTP_MEM_LENGTH_MS*fs_khz;
            if(fs_khz==8||fs_khz==12){d->lpc_order=MIN_LPC_ORDER;d->nlsf_cb=&CB_NB_MB;}
            else{d->lpc_order=MAX_LPC_ORDER;d->nlsf_cb=&CB_WB;}
            d->pitch_lag_low_bits_icdf=fs_khz==16?sauti_silk_uniform8_icdf:fs_khz==12?sauti_silk_uniform6_icdf:sauti_silk_uniform4_icdf;
            d->first_frame_after_reset=1;
            d->lag_prev=100;
            d->last_gain_index=10;
            d->prev_signal_type=TYPE_NO_VOICE_ACTIVITY;
            memset(d->out_buf,0,sizeof(d->out_buf));
            memset(d->slpc_q14_buf,0,sizeof(d->slpc_q14_buf));
        }
        d->fs_khz=fs_khz;
        d->frame_length=frame_length;
    }
    return 1;
}

/* ---- stereo ---- */
static void stereo_decode_pred(SautiOpusRange *rd,i32 *pred_q13){
    int n,ix[2][3];
    n=sauti_opus_range_icdf(rd,sauti_silk_stereo_pred_joint_icdf,8);
    ix[0][2]=n/5;
    ix[1][2]=n-5*ix[0][2];
    for(n=0;n<2;n++){
        ix[n][0]=sauti_opus_range_icdf(rd,sauti_silk_uniform3_icdf,8);
        ix[n][1]=sauti_opus_range_icdf(rd,sauti_silk_uniform5_icdf,8);
    }
    for(n=0;n<2;n++){
        ix[n][0]+=3*ix[n][2];
        i32 low=sauti_silk_stereo_pred_quant_q13[ix[n][0]];
        i32 step=SMULWB(sauti_silk_stereo_pred_quant_q13[ix[n][0]+1]-low,FIX_CONST(0.5/STEREO_QUANT_SUB_STEPS,16));
        pred_q13[n]=SMLABB(low,step,2*ix[n][1]+1);
    }
    pred_q13[0]-=pred_q13[1];
}

static void stereo_ms_to_lr(SautiOpusSilk *s,i16 *x1,i16 *x2,const i32 *pred_q13,int fs_khz,int frame_length){
    i32 pred0,pred1,delta0,delta1,denom,sum,diff;
    memcpy(x1,s->s_mid,2*sizeof(i16));
    memcpy(x2,s->s_side,2*sizeof(i16));
    memcpy(s->s_mid,&x1[frame_length],2*sizeof(i16));
    memcpy(s->s_side,&x2[frame_length],2*sizeof(i16));
    pred0=s->pred_prev_q13[0];
    pred1=s->pred_prev_q13[1];
    denom=(i32)(1<<16)/(STEREO_INTERP_LEN_MS*fs_khz);
    delta0=RSHIFT_ROUND(SMULBB(pred_q13[0]-s->pred_prev_q13[0],denom),16);
    delta1=RSHIFT_ROUND(SMULBB(pred_q13[1]-s->pred_prev_q13[1],denom),16);
    int n;
    for(n=0;n<STEREO_INTERP_LEN_MS*fs_khz;n++){
        pred0+=delta0;
        pred1+=delta1;
        sum=LSHIFT32(ADD32(x1[n]+(i32)x1[n+2],LSHIFT32(x1[n+1],1)),9);
        sum=SMLAWB(LSHIFT32((i32)x2[n+1],8),sum,pred0);
        sum=SMLAWB(sum,LSHIFT32((i32)x1[n+1],11),pred1);
        {i32 v=RSHIFT_ROUND(sum,8);x2[n+1]=(i16)SAT16(v);}
    }
    pred0=pred_q13[0];
    pred1=pred_q13[1];
    for(n=STEREO_INTERP_LEN_MS*fs_khz;n<frame_length;n++){
        sum=LSHIFT32(ADD32(x1[n]+(i32)x1[n+2],LSHIFT32(x1[n+1],1)),9);
        sum=SMLAWB(LSHIFT32((i32)x2[n+1],8),sum,pred0);
        sum=SMLAWB(sum,LSHIFT32((i32)x1[n+1],11),pred1);
        {i32 v=RSHIFT_ROUND(sum,8);x2[n+1]=(i16)SAT16(v);}
    }
    s->pred_prev_q13[0]=(i16)pred_q13[0];
    s->pred_prev_q13[1]=(i16)pred_q13[1];
    for(n=0;n<frame_length;n++){
        sum=x1[n+1]+(i32)x2[n+1];
        diff=x1[n+1]-(i32)x2[n+1];
        x1[n+1]=(i16)SAT16(sum);
        x2[n+1]=(i16)SAT16(diff);
    }
}

/* ---- API ---- */
SautiOpusSilk *sauti_opus_silk_new(const SautiOpusMem *mem){
    SautiOpusSilk *s=sauti_opus_mem_zalloc(mem,sizeof(*s));
    if(!s)return NULL;
    if(mem){s->mem=*mem;s->has_mem=1;}
    sauti_opus_silk_reset(s);
    return s;
}
void sauti_opus_silk_free(SautiOpusSilk *s){
    if(!s)return;
    SautiOpusMem m=s->mem;
    int hm=s->has_mem;
    sauti_opus_mem_free(hm?&m:NULL,s);
}
void sauti_opus_silk_reset(SautiOpusSilk *s){
    for(int n=0;n<2;n++)dec_reset(&s->ch[n]);
    memset(s->pred_prev_q13,0,sizeof(s->pred_prev_q13));
    memset(s->s_mid,0,sizeof(s->s_mid));
    memset(s->s_side,0,sizeof(s->s_side));
    s->prev_decode_only_middle=0;
    s->channels_api=s->channels_internal=0;
}

int sauti_opus_silk_decode(SautiOpusSilk *s,const SautiSilkControl *ctl,int lost_flag,int new_packet,SautiOpusRange *rd,i16 *pcm,int *samples){
    int n,i,decode_only_middle=0,has_side,stereo_to_mono,nch=ctl->channels_internal;
    i32 ms_pred_q13[2]={0,0},ns_dec=0;
    Dec *ch=s->ch;
    i16 tmp_store[2][MAX_FRAME_LENGTH+2];
    i16 *tmp[2]={tmp_store[0],tmp_store[1]};
    i16 out2[960];
    if(nch<1||nch>2||ctl->channels_api<1||ctl->channels_api>2)return 0;
    if(new_packet)for(n=0;n<nch;n++)ch[n].frames_decoded=0;
    if(nch>s->channels_internal)dec_reset(&ch[1]);
    stereo_to_mono=nch==1&&s->channels_internal==2&&ctl->internal_rate_hz==1000*ch[0].fs_khz;
    if(ch[0].frames_decoded==0){
        for(n=0;n<nch;n++){
            int fs_khz_dec;
            switch(ctl->payload_ms){
            case 0:case 10:ch[n].frames_per_packet=1;ch[n].nb_subfr=2;break;
            case 20:ch[n].frames_per_packet=1;ch[n].nb_subfr=4;break;
            case 40:ch[n].frames_per_packet=2;ch[n].nb_subfr=4;break;
            case 60:ch[n].frames_per_packet=3;ch[n].nb_subfr=4;break;
            default:return 0;
            }
            fs_khz_dec=(ctl->internal_rate_hz>>10)+1;
            if(fs_khz_dec!=8&&fs_khz_dec!=12&&fs_khz_dec!=16)return 0;
            if(!set_fs(&ch[n],fs_khz_dec,48000))return 0;
        }
    }
    if(ctl->channels_api==2&&nch==2&&(s->channels_api==1||s->channels_internal==1)){
        memset(s->pred_prev_q13,0,sizeof(s->pred_prev_q13));
        memset(s->s_side,0,sizeof(s->s_side));
        ch[1].resampler=ch[0].resampler;
    }
    s->channels_api=ctl->channels_api;
    s->channels_internal=nch;
    if(lost_flag!=SAUTI_SILK_PACKET_LOST&&ch[0].frames_decoded==0){
        for(n=0;n<nch;n++){
            for(i=0;i<ch[n].frames_per_packet;i++)ch[n].vad_flags[i]=sauti_opus_range_bit_logp(rd,1);
            ch[n].lbrr_flag=sauti_opus_range_bit_logp(rd,1);
        }
        for(n=0;n<nch;n++){
            memset(ch[n].lbrr_flags,0,sizeof(ch[n].lbrr_flags));
            if(ch[n].lbrr_flag){
                if(ch[n].frames_per_packet==1)ch[n].lbrr_flags[0]=1;
                else{
                    int sym=sauti_opus_range_icdf(rd,ch[n].frames_per_packet==2?sauti_silk_lbrr_flags2_icdf:sauti_silk_lbrr_flags3_icdf,8)+1;
                    for(i=0;i<ch[n].frames_per_packet;i++)ch[n].lbrr_flags[i]=(sym>>i)&1;
                }
            }
        }
        if(lost_flag==SAUTI_SILK_DECODE_NORMAL){
            for(i=0;i<ch[0].frames_per_packet;i++){
                for(n=0;n<nch;n++){
                    if(ch[n].lbrr_flags[i]){
                        i16 pulses[MAX_FRAME_LENGTH+SHELL_FRAME];
                        int cond;
                        if(nch==2&&n==0){
                            stereo_decode_pred(rd,ms_pred_q13);
                            if(ch[1].lbrr_flags[i]==0)decode_only_middle=sauti_opus_range_icdf(rd,sauti_silk_stereo_only_mid_icdf,8);
                        }
                        cond=(i>0&&ch[n].lbrr_flags[i-1])?CODE_CONDITIONALLY:CODE_INDEPENDENTLY;
                        decode_indices(&ch[n],rd,i,1,cond);
                        decode_pulses(rd,pulses,ch[n].indices.signal_type,ch[n].indices.quant_offset_type,ch[n].frame_length);
                    }
                }
            }
        }
    }
    if(nch==2){
        if(lost_flag==SAUTI_SILK_DECODE_NORMAL||(lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[0].lbrr_flags[ch[0].frames_decoded]==1)){
            stereo_decode_pred(rd,ms_pred_q13);
            if((lost_flag==SAUTI_SILK_DECODE_NORMAL&&ch[1].vad_flags[ch[0].frames_decoded]==0)||(lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[1].lbrr_flags[ch[0].frames_decoded]==0))
                decode_only_middle=sauti_opus_range_icdf(rd,sauti_silk_stereo_only_mid_icdf,8);
            else decode_only_middle=0;
        }else for(n=0;n<2;n++)ms_pred_q13[n]=s->pred_prev_q13[n];
    }
    if(nch==2&&decode_only_middle==0&&s->prev_decode_only_middle==1){
        memset(ch[1].out_buf,0,sizeof(ch[1].out_buf));
        memset(ch[1].slpc_q14_buf,0,sizeof(ch[1].slpc_q14_buf));
        ch[1].lag_prev=100;
        ch[1].last_gain_index=10;
        ch[1].prev_signal_type=TYPE_NO_VOICE_ACTIVITY;
        ch[1].first_frame_after_reset=1;
    }
    tmp[1]=tmp_store[1];
    if(lost_flag==SAUTI_SILK_DECODE_NORMAL)has_side=!decode_only_middle;
    else has_side=!s->prev_decode_only_middle||(nch==2&&lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[1].lbrr_flags[ch[1].frames_decoded]==1);
    for(n=0;n<nch;n++){
        if(n==0||has_side){
            int frame_index=ch[0].frames_decoded-n,cond;
            if(frame_index<=0)cond=CODE_INDEPENDENTLY;
            else if(lost_flag==SAUTI_SILK_DECODE_LBRR)cond=ch[n].lbrr_flags[frame_index-1]?CODE_CONDITIONALLY:CODE_INDEPENDENTLY;
            else if(n>0&&s->prev_decode_only_middle)cond=CODE_INDEPENDENTLY_NO_LTP_SCALING;
            else cond=CODE_CONDITIONALLY;
            decode_frame(&ch[n],rd,&tmp[n][2],lost_flag,cond);
            ns_dec=ch[n].frame_length;
        }else memset(&tmp[n][2],0,(size_t)ch[0].frame_length*sizeof(i16));
        ch[n].frames_decoded++;
    }
    if(ns_dec==0)ns_dec=ch[0].frame_length;
    if(ctl->channels_api==2&&nch==2){
        stereo_ms_to_lr(s,tmp[0],tmp[1],ms_pred_q13,ch[0].fs_khz,(int)ns_dec);
    }else{
        memcpy(tmp[0],s->s_mid,2*sizeof(i16));
        memcpy(s->s_mid,&tmp[0][ns_dec],2*sizeof(i16));
    }
    *samples=(int)(ns_dec*48000/(ch[0].fs_khz*1000));
    for(n=0;n<(ctl->channels_api<nch?ctl->channels_api:nch);n++){
        i16 *dst=ctl->channels_api==2?out2:pcm;
        resample(&ch[n].resampler,dst,&tmp[n][1],(i32)ns_dec);
        if(ctl->channels_api==2)for(i=0;i<*samples;i++)pcm[n+2*i]=dst[i];
    }
    if(ctl->channels_api==2&&nch==1){
        if(stereo_to_mono){
            resample(&ch[1].resampler,out2,&tmp[0][1],(i32)ns_dec);
            for(i=0;i<*samples;i++)pcm[1+2*i]=out2[i];
        }else for(i=0;i<*samples;i++)pcm[1+2*i]=pcm[2*i];
    }
    if(lost_flag==SAUTI_SILK_PACKET_LOST){
        for(i=0;i<nch;i++)ch[i].last_gain_index=10;
    }else s->prev_decode_only_middle=decode_only_middle;
    return 1;
}
