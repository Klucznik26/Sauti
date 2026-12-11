/* C equivalent of sauti_opus_silk_plc.asm. PORTABLE=1 and MSan. */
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
#define SMULTT(a,b) (((a)>>16)*((b)>>16))
#define SMMUL(a,b) ((i32)(((i64)(a)*(b))>>32))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define SUB32(a,b) ((i32)((u32)(a)-(u32)(b)))
#define MUL32(a,b) ((i32)((u32)(a)*(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define LIMIT(a,l1,l2) ((l1)>(l2)?((a)>(l1)?(l1):((a)<(l2)?(l2):(a))):((a)>(l2)?(l2):((a)<(l1)?(l1):(a))))
#define MINI(a,b) ((a)<(b)?(a):(b))
#define MAXI(a,b) ((a)>(b)?(a):(b))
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
#define TYPE_NO_VOICE_ACTIVITY 0
#define PLC_BWE_COEF 64881
#define V_PITCH_GAIN_START_MIN_Q14 11469
#define V_PITCH_GAIN_START_MAX_Q14 15565
#define MAX_PITCH_LAG_MS 18
#define RAND_BUF_SIZE 128
#define RAND_BUF_MASK 127
#define LOG2_INV_LPC_GAIN_HIGH_THRES 3
#define LOG2_INV_LPC_GAIN_LOW_THRES 8
#define PITCH_DRIFT_FAC_Q16 655
#define CNG_BUF_MASK_MAX 255
#define CNG_GAIN_SMTH_Q16 4634
#define CNG_GAIN_SMTH_THRESHOLD_Q16 46396
#define CNG_NLSF_SMTH_Q16 16348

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

void sauti_opus_silk_sum_sqr_shift_asm(i32 *energy,int *shift,const i16 *x,int len);
void sauti_opus_silk_bwexpander_asm(i16 *ar,int d,i32 chirp_q16);
void sauti_opus_silk_lpc_analysis_filter_asm(i16 *out,const i16 *in,const i16 *B,i32 len,i32 d);
i32 sauti_opus_silk_lpc_inverse_pred_gain_asm(const i16 *a_q12,int order);
void sauti_opus_silk_nlsf2a_asm(i16 *a_q12,const i16 *nlsf,int d);

static i32 add_sat32(i32 a,i32 b){
    u32 s=(u32)a+(u32)b;
    if((s&0x80000000u)==0)return ((a&b)&(i32)0x80000000)!=0?INT32_MIN:a+b;
    return ((a|b)&(i32)0x80000000)==0?INT32_MAX:a+b;
}
static i32 lshift_sat32(i32 a,int s){return LSHIFT32(LIMIT(a,INT32_MIN>>s,INT32_MAX>>s),s);}
static i32 clz32(i32 x){return x?(i32)__builtin_clz((unsigned)x):32;}
static i32 ror32(i32 a,int rot){
    u32 x=(u32)a;
    if(rot==0)return a;
    if(rot<0){int m=-rot;return (i32)((x<<m)|(x>>(32-m)));}
    return (i32)((x<<(32-rot))|(x>>rot));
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

void sauti_opus_silk_plc_reset_asm(Dec *d){
    d->plc.pitchl_q8=LSHIFT32(d->frame_length,8-1);
    d->plc.prev_gain_q16[0]=1<<16;
    d->plc.prev_gain_q16[1]=1<<16;
    d->plc.subfr_length=20;
    d->plc.nb_subfr=2;
}

void sauti_opus_silk_cng_reset_asm(Dec *d){
    i32 step=32767/(d->lpc_order+1),acc=0;
    for(int i=0;i<d->lpc_order;i++){
        acc+=step;
        d->cng.smth_nlsf_q15[i]=(i16)acc;
    }
    d->cng.smth_gain_q16=0;
    d->cng.rand_seed=3176576;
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
    sauti_opus_silk_sum_sqr_shift_asm(&energy1,&shift1,exc_buf,d->subfr_length);
    sauti_opus_silk_sum_sqr_shift_asm(&energy2,&shift2,&exc_buf[d->subfr_length],d->subfr_length);
    if((energy1>>shift2)<(energy2>>shift1))rand_ptr=&d->exc_q14[MAXI(0,(p->nb_subfr-1)*p->subfr_length-RAND_BUF_SIZE)];
    else rand_ptr=&d->exc_q14[MAXI(0,p->nb_subfr*p->subfr_length-RAND_BUF_SIZE)];
    rand_scale_q14=p->rand_scale_q14;
    harm_gain_q15=harm_att_q15[MINI(1,d->loss_cnt)];
    if(d->prev_signal_type==TYPE_VOICED)rand_gain_q15=rand_att_v_q15[MINI(1,d->loss_cnt)];
    else rand_gain_q15=rand_att_uv_q15[MINI(1,d->loss_cnt)];
    sauti_opus_silk_bwexpander_asm(p->prev_lpc_q12,d->lpc_order,PLC_BWE_COEF);
    memcpy(a_q12,p->prev_lpc_q12,(size_t)d->lpc_order*sizeof(i16));
    if(d->loss_cnt==0){
        rand_scale_q14=1<<14;
        if(d->prev_signal_type==TYPE_VOICED){
            for(int i=0;i<LTP_ORDER;i++)rand_scale_q14=(i16)(rand_scale_q14-B[i]);
            rand_scale_q14=(i16)MAXI(3277,rand_scale_q14);
            rand_scale_q14=(i16)(SMULBB(rand_scale_q14,p->prev_ltp_scale_q14)>>14);
        }else{
            i32 inv_gain_q30_l=sauti_opus_silk_lpc_inverse_pred_gain_asm(p->prev_lpc_q12,d->lpc_order);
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
    sauti_opus_silk_lpc_analysis_filter_asm(&sltp[idx],&d->out_buf[idx],a_q12,d->ltp_mem_length-idx,d->lpc_order);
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

void sauti_opus_silk_plc_asm(Dec *d,Ctrl *c,i16 *frame,int lost){
    if(d->fs_khz!=d->plc.fs_khz){
        sauti_opus_silk_plc_reset_asm(d);
        d->plc.fs_khz=d->fs_khz;
    }
    if(lost){
        plc_conceal(d,c,frame);
        d->loss_cnt++;
    }else plc_update(d,c);
}

void sauti_opus_silk_plc_glue_frames_asm(Dec *d,i16 *frame,int length){
    Plc *p=&d->plc;
    if(d->loss_cnt){
        sauti_opus_silk_sum_sqr_shift_asm(&p->conc_energy,&p->conc_energy_shift,frame,length);
        p->last_frame_lost=1;
    }else{
        if(p->last_frame_lost){
            i32 energy;
            int energy_shift;
            sauti_opus_silk_sum_sqr_shift_asm(&energy,&energy_shift,frame,length);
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

void sauti_opus_silk_cng_asm(Dec *d,Ctrl *c,i16 *frame,int length){
    Cng *g=&d->cng;
    i32 cng_sig[MAX_FRAME_LENGTH+MAX_LPC_ORDER];
    i16 a_q12[MAX_LPC_ORDER];
    if(d->fs_khz!=g->fs_khz){
        sauti_opus_silk_cng_reset_asm(d);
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
        sauti_opus_silk_nlsf2a_asm(a_q12,g->smth_nlsf_q15,d->lpc_order);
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
