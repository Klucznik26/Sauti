/* C equivalent of sauti_opus_silk_core.asm. PORTABLE=1 and MSan. */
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
#define SMMUL(a,b) ((i32)(((i64)(a)*(b))>>32))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define SUB32(a,b) ((i32)((u32)(a)-(u32)(b)))
#define MUL32(a,b) ((i32)((u32)(a)*(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define LIMIT(a,l1,l2) ((l1)>(l2)?((a)>(l1)?(l1):((a)<(l2)?(l2):(a))):((a)>(l2)?(l2):((a)<(l1)?(l1):(a))))
#define ABS32(a) ((a)>0?(a):-(a))
#define RAND(seed) ADD32(907633515,MUL32(seed,196314165))
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MAX_FRAMES_PER_PACKET 3
#define RESAMPLER_ORDER_FIR_12 8
#define TYPE_VOICED 2
#define QUANT_LEVEL_ADJUST_Q10 80
#define FIX_025_Q14 4096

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
    const void *nlsf_cb;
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

void sauti_opus_silk_lpc_analysis_filter_asm(i16 *out,const i16 *in,const i16 *B,i32 len,i32 d);

static i32 add_sat32(i32 a,i32 b){
    u32 s=(u32)a+(u32)b;
    if((s&0x80000000u)==0)return ((a&b)&(i32)0x80000000)!=0?INT32_MIN:a+b;
    return ((a|b)&(i32)0x80000000)==0?INT32_MAX:a+b;
}
static i32 lshift_sat32(i32 a,int s){return LSHIFT32(LIMIT(a,INT32_MIN>>s,INT32_MAX>>s),s);}
static i32 clz32(i32 x){return x?(i32)__builtin_clz((unsigned)x):32;}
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

void sauti_opus_silk_decode_core_asm(Dec *d,Ctrl *c,i16 *xq,const i16 *pulses){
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
            B[LTP_ORDER/2]=(i16)FIX_025_Q14;
            signal_type=TYPE_VOICED;
            c->pitchl[k]=d->lag_prev;
        }
        if(signal_type==TYPE_VOICED){
            lag=c->pitchl[k];
            if(k==0||(k==2&&interp_flag)){
                start_idx=d->ltp_mem_length-lag-d->lpc_order-LTP_ORDER/2;
                if(start_idx<=0)start_idx=1;
                if(k==2)memcpy(&d->out_buf[d->ltp_mem_length],xq,(size_t)(2*d->subfr_length)*sizeof(i16));
                sauti_opus_silk_lpc_analysis_filter_asm(&sltp[start_idx],&d->out_buf[start_idx+k*d->subfr_length],A,d->ltp_mem_length-start_idx,d->lpc_order);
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
